#!/usr/bin/env python3
"""Tests of the Nexus outposts monitor against a local fake server.

Covers: monitor_outposts.py, log_follower.py
"""

import hashlib
import http.server
import json
import os
import queue
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import urllib.parse

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", "..", "..", ".."))
SCRIPT = os.path.join(HERE, "..", "monitor_outposts.py")
PYNEL = os.path.join(ROOT, "nel", "tools", "pynel")
sys.path.insert(0, PYNEL)

from pynel.log_follower import LogFollower

TOKEN = "s3cret-%-token"
WAIT = 10.0
QUIET = 0.5


def outpost(name):
	"""Return a line the monitor must send."""
	return "2026/12/22 INF : Outpost {} attacked".format(name)


class FakeApp(http.server.ThreadingHTTPServer):
	"""Record the requests, answer with `statuses` then 200."""

	def __init__(self):
		super().__init__(("127.0.0.1", 0), Handler)
		self.requests = queue.Queue()
		self.statuses = []
		self.default = 200
		self.answers = []
		self.paths = []


class Handler(http.server.BaseHTTPRequestHandler):
	"""Handler of FakeApp."""

	def do_POST(self):
		body = self.rfile.read(int(self.headers["Content-Length"])).decode("ascii")
		form = {k: v[0] for k, v in urllib.parse.parse_qs(body).items()}
		status = self.server.statuses.pop(0) if self.server.statuses else self.server.default
		self.server.paths.append(self.path)
		self.server.requests.put((status, form))
		self.send_response(status)
		if 300 <= status < 400:
			self.send_header("Location", "/elsewhere")
		answer = self.server.answers.pop(0) if self.server.answers else b"ok"
		self.send_header("Content-Length", str(len(answer)))
		self.end_headers()
		self.wfile.write(answer)

	def do_GET(self):
		self.server.paths.append(self.path)
		self.send_error(404)

	def log_message(self, *args):
		pass


class MonitorTest(unittest.TestCase):

	def setUp(self):
		tmp = tempfile.TemporaryDirectory()
		self.addCleanup(tmp.cleanup)
		self.dir = tmp.name
		self.log = os.path.join(self.dir, "egs.log")
		self.state = os.path.join(self.dir, "state.json")
		self.ini = os.path.join(self.dir, "shard.ini")
		self.output = os.path.join(self.dir, "output.txt")
		self.write(self.log, "old line\n" + outpost("past") + "\n")
		self.set_token(TOKEN)
		self.app = FakeApp()
		thread = threading.Thread(target=self.app.serve_forever, args=(0.05,), daemon=True)
		thread.start()
		self.addCleanup(self.app.server_close)
		self.addCleanup(self.app.shutdown)
		self.proc = None
		self.addCleanup(self.stop)

	def write(self, path, text, mode="a"):
		with open(path, mode, encoding="utf-8", newline="") as f:
			f.write(text)

	def set_token(self, token):
		self.write(self.ini, "[shard]\n" + ("nexus_token = \"{}\"\n".format(token) if token else ""), "w")

	def start(self):
		env = dict(os.environ, PYTHONPATH=PYNEL, no_proxy="127.0.0.1", PYTHONDONTWRITEBYTECODE="1",
			MONITOR_OUTPOSTS_URL="http://127.0.0.1:{}/check".format(self.app.server_address[1]),
			MONITOR_OUTPOSTS_STATE=self.state, MONITOR_OUTPOSTS_INI=self.ini,
			MONITOR_OUTPOSTS_TIMEOUT="5", MONITOR_OUTPOSTS_RETRY_MIN="0.05",
			MONITOR_OUTPOSTS_RETRY_MAX="0.2", MONITOR_OUTPOSTS_TOKEN_WAIT="0.05",
			MONITOR_OUTPOSTS_SAVE_INTERVAL="0")
		with open(self.output, "a") as out:
			self.proc = subprocess.Popen([sys.executable, SCRIPT, self.log], env=env, stdout=out, stderr=out)

	def stop(self):
		if self.proc is not None:
			self.proc.terminate()
			self.proc.wait(WAIT)
			self.proc = None

	def printed(self):
		with open(self.output, encoding="utf-8") as f:
			return f.read()

	def wait_until(self, condition):
		end = time.monotonic() + WAIT
		while not condition():
			if time.monotonic() > end:
				self.fail("timeout, output:\n" + self.printed())
			time.sleep(0.02)

	def saved_offset(self):
		try:
			with open(self.state) as f:
				return json.load(f)["offset"]
		except FileNotFoundError:
			return None

	def wait_saved_end(self):
		self.wait_until(lambda: self.saved_offset() == os.path.getsize(self.log))

	def start_ready(self):
		self.start()
		self.wait_until(lambda: "Follow errors" in self.printed())

	def received(self):
		"""Return the next (status, form) received."""
		try:
			return self.app.requests.get(timeout=WAIT)
		except queue.Empty:
			self.fail("no request, output:\n" + self.printed())

	def assert_sent(self, line, status=200):
		got, form = self.received()
		self.assertEqual((got, form["line"]), (status, line))
		self.assertEqual(form["token"], TOKEN)
		self.assertEqual(form["id"], hashlib.sha256(line.encode("utf-8")).hexdigest())

	def assert_quiet(self):
		time.sleep(QUIET)
		self.assertTrue(self.app.requests.empty())

	def test_first_start_sends_only_new_matching_lines(self):
		self.start_ready()
		self.wait_saved_end()
		self.write(self.log, "noise\n" + outpost("Ébène") + "\r\nx setOutpostLevel 3\n")
		self.assert_sent(outpost("Ébène"))
		self.assert_sent("x setOutpostLevel 3")
		self.assert_quiet()
		self.wait_saved_end()
		self.assertNotIn(TOKEN, self.printed())

	def test_outage_then_recovery(self):
		self.app.statuses = [503, 503, 503, 302]
		self.start_ready()
		self.write(self.log, outpost("a") + "\n" + outpost("b") + "\n")
		for status in (503, 503, 503, 302, 200):
			self.assert_sent(outpost("a"), status)
		self.assert_sent(outpost("b"))
		self.wait_saved_end()
		self.assertEqual(self.printed().count("HTTP 503"), 1)
		self.assertEqual(self.printed().count("HTTP 302"), 1)
		self.assertEqual(self.printed().count("Sending works again"), 1)
		self.assertEqual(set(self.app.paths), {"/check"})

	def test_network_error_keeps_the_position(self):
		# Close the server: the connection is refused.
		self.app.shutdown()
		self.app.server_close()
		self.start_ready()
		offset = self.saved_offset()
		self.write(self.log, outpost("a") + "\n")
		self.wait_until(lambda: "Cannot send" in self.printed())
		time.sleep(QUIET)
		self.assertEqual(self.printed().count("Cannot send"), 1)
		self.assertIn(outpost("a"), self.printed())
		self.assertEqual(self.saved_offset(), offset)

	def test_403_is_retried(self):
		self.app.default = 403
		self.start_ready()
		offset = self.saved_offset()
		self.write(self.log, outpost("a") + "\n")
		self.assert_sent(outpost("a"), 403)
		self.assert_sent(outpost("a"), 403)
		self.assertEqual(self.saved_offset(), offset)
		self.assertNotIn(TOKEN, self.printed())

	def test_400_is_skipped(self):
		self.app.statuses = [400]
		self.start_ready()
		self.write(self.log, outpost("a") + "\n" + outpost("b") + "\n")
		self.assert_sent(outpost("a"), 400)
		self.assert_sent(outpost("b"))
		self.assert_quiet()
		self.assertIn("refused (400), skipped: ok: " + outpost("a"), self.printed())

	def test_prints_one_short_line_per_event(self):
		self.app.answers = [b"", "outpost_nexus_01: attacked by \"Ébène\"\n".encode("utf-8"), b"no time"]
		self.start_ready()
		before = self.printed()
		dated = "2026/12/22 04:17:21 INF 4028980864 EGS-140 outpost.cpp 1 f : Outpost outpost_nexus_01: "
		for line in (dated + "ignored", dated + "Challenged by Ébène", "x setOutpostLevel 3"):
			self.write(self.log, line + "\n")
			self.assert_sent(line)
		self.wait_saved_end()
		self.assertEqual(self.printed()[len(before):],
			"04:17:21 outpost_nexus_01: attacked by \"Ébène\"\nno time\n")

	def test_stop_and_resume(self):
		self.start_ready()
		self.write(self.log, outpost("a") + "\n")
		self.assert_sent(outpost("a"))
		self.wait_saved_end()
		self.stop()
		self.write(self.log, outpost("b") + "\n")
		self.start()
		self.assert_sent(outpost("b"))
		self.assert_quiet()

	def test_rotation_while_stopped(self):
		self.start_ready()
		self.stop()
		self.write(self.log, outpost("a") + "\n")
		os.rename(self.log, os.path.join(self.dir, "egs001.log"))
		self.write(self.log, outpost("b") + "\n")
		self.start()
		self.assert_sent(outpost("a"))
		self.assert_sent(outpost("b"))
		self.assert_quiet()
		self.assertIn("rotated while stopped", self.printed())
		self.wait_saved_end()

	def test_rotated_file_not_found(self):
		self.start_ready()
		self.stop()
		# Keep the old inode used, out of the folder of the log.
		other = tempfile.TemporaryDirectory(dir=self.dir)
		self.addCleanup(other.cleanup)
		os.rename(self.log, os.path.join(other.name, "egs.log"))
		self.write(self.log, outpost("b") + "\n")
		self.start()
		self.assert_sent(outpost("b"))
		self.assertIn("not found", self.printed())

	def test_truncated_while_stopped(self):
		self.start_ready()
		self.stop()
		self.write(self.log, outpost("t") + "\n", "w")
		self.start()
		self.assert_sent(outpost("t"))
		self.assertIn("smaller than the saved position", self.printed())

	def test_rotation_while_running(self):
		self.start_ready()
		os.rename(self.log, os.path.join(self.dir, "egs001.log"))
		self.write(os.path.join(self.dir, "egs001.log"), outpost("a") + "\n")
		self.assert_sent(outpost("a"))
		self.write(self.log, outpost("b") + "\n")
		self.assert_sent(outpost("b"))
		self.assert_quiet()

	def test_incomplete_line(self):
		line = outpost("é").encode("utf-8")
		cut = line.index("é".encode("utf-8")) + 1
		with open(self.log, "ab") as f:
			f.write(b"begun")
		self.start_ready()
		self.assertEqual(self.saved_offset(), os.path.getsize(self.log) - len("begun"))
		with open(self.log, "ab", buffering=0) as f:
			f.write(b"\n" + line[:cut])
			self.assert_quiet()
			self.assertEqual(self.saved_offset(), os.path.getsize(self.log) - cut)
			f.write(line[cut:] + b"\n")
		self.assert_sent(outpost("é"))

	def test_missing_token(self):
		self.set_token("")
		self.start()
		self.wait_until(lambda: "nexus_token" in self.printed())
		self.write(self.log, outpost("a") + "\n")
		self.assert_quiet()
		self.assertIsNone(self.proc.poll())
		self.assertEqual(self.printed().count("nexus_token"), 1)
		self.set_token(TOKEN)
		self.assert_sent(outpost("a"))

	def test_damaged_state(self):
		self.write(self.state, "{broken")
		self.start_ready()
		self.assertIn("Damaged state file", self.printed())
		self.wait_saved_end()
		self.assert_quiet()


	def test_log_deleted_while_running(self):
		self.start_ready()
		os.remove(self.log)
		self.wait_until(lambda: "No log file" in self.printed())
		time.sleep(QUIET)
		self.assertIsNone(self.proc.poll())
		self.write(self.log, outpost("a") + "\n")
		self.assert_sent(outpost("a"))
		self.assert_quiet()
		self.assertEqual(self.printed().count("No log file"), 1)
		self.wait_saved_end()

	def test_no_log_at_start_with_state(self):
		self.start_ready()
		self.stop()
		os.remove(self.log)
		self.start()
		self.wait_until(lambda: "No log file" in self.printed())
		time.sleep(QUIET)
		self.assertIsNone(self.proc.poll())
		self.write(self.log, outpost("a") + "\n")
		self.assert_sent(outpost("a"))
		self.assert_quiet()
		self.assertEqual(self.printed().count("No log file"), 1)

	def test_first_start_without_log(self):
		os.remove(self.log)
		self.start()
		self.wait_until(lambda: "No log file" in self.printed())
		self.write(self.log, outpost("a") + "\n")
		self.assert_sent(outpost("a"))
		self.assert_quiet()
		self.assertNotIn("not found", self.printed())

	def test_restarted_before_the_first_log(self):
		os.remove(self.log)
		self.start()
		self.wait_until(lambda: "No log file" in self.printed())
		self.stop()
		self.write(self.log, outpost("a") + "\n")
		self.start()
		self.assert_sent(outpost("a"))

	def reuse_inode(self, text):
		"""Stop, then give the saved inode new content, as a new file reusing it."""
		self.start_ready()
		self.write(self.log, outpost("a") + "\n")
		self.assert_sent(outpost("a"))
		self.wait_saved_end()
		self.stop()
		self.write(self.log, text, "w")
		self.start()

	def test_reused_inode_smaller_file(self):
		self.reuse_inode(outpost("n") + "\n")
		self.assert_sent(outpost("n"))

	def test_reused_inode_bigger_file(self):
		self.reuse_inode(outpost("n") + "\n" + "noise\n" * 100 + outpost("m") + "\n")
		self.assert_sent(outpost("n"))
		self.assert_sent(outpost("m"))
		self.assert_quiet()
		self.assertIn("not found", self.printed())

	def test_reused_inode_of_a_nel_log(self):
		# Every log of NeL starts with an empty line, then its date.
		self.write(self.log, "\nLog Starting [2026/12/22 01:00:00]\n", "w")
		self.reuse_inode("\nLog Starting [2026/12/22 02:00:00]\n" + outpost("n") + "\n" + "noise\n" * 100 + outpost("m") + "\n")
		self.assert_sent(outpost("n"))
		self.assert_sent(outpost("m"))
		self.assert_quiet()
		self.assertIn("not found", self.printed())

	def test_state_of_the_first_version_is_resumed(self):
		self.write(self.log, "\nLog Starting [2026/12/22 01:00:00]\n" + outpost("old") + "\n", "w")
		st = os.stat(self.log)
		self.write(self.state, json.dumps({"device": st.st_dev, "inode": st.st_ino, "offset": st.st_size,
			"head": hashlib.sha256(b"\n").hexdigest()}))
		self.write(self.log, outpost("a") + "\n")
		self.start()
		self.assert_sent(outpost("a"))
		self.assert_quiet()
		self.assertNotIn("not found", self.printed())
		self.wait_saved_end()
		with open(self.state) as f:
			self.assertEqual(json.load(f)["head"], hashlib.sha256(b"Log Starting [2026/12/22 01:00:00]\n").hexdigest())


class LogFollowerTest(unittest.TestCase):

	def test_without_start_reads_as_before(self):
		with tempfile.TemporaryDirectory() as folder:
			path = os.path.join(folder, "a.log")
			with open(path, "w") as f:
				f.write("one\npart")
			follower = LogFollower(path, from_start=True)
			lines = iter(follower)
			self.assertEqual(next(lines), "one\n")
			self.assertEqual(next(lines), "part")
			self.assertIsNone(follower.position())
			lines.close()


if __name__ == "__main__":
	unittest.main()
