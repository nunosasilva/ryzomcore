#!/usr/bin/env python3
"""Send the Nexus outpost lines of a log file to app.

Usage: monitor_outposts.py <log file>

Each line is POSTed with the token [shard] nexus_token of shard.ini. A failed
line is retried until it is accepted, and the position in the log is saved, so
that a restart goes on where it stopped. The log may be missing (the shard is
stopped): it is waited for, and the new file is read from its start.

It prints one short line per event of a fight: the time in the log and the
answer of app. A line that app ignores (empty answer) prints nothing, a line
that is refused or cannot be sent is printed whole.

The MONITOR_OUTPOSTS_* environment variables are for the tests only.
"""

import configparser
import hashlib
import http.client
import json
import os
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from functools import partial

from pynel.log_follower import LogFollower

p = partial(print, flush=True)

URL = os.environ.get("MONITOR_OUTPOSTS_URL", "https://app.ryzom.com/app_arcc/check_nexus_outposts.php")
STATE_PATH = os.environ.get("MONITOR_OUTPOSTS_STATE", "/srv/shard/cache/monitor_outposts.json")
INI_PATH = os.environ.get("MONITOR_OUTPOSTS_INI", "/etc/ryzom/shard.ini")
TIMEOUT = float(os.environ.get("MONITOR_OUTPOSTS_TIMEOUT", "60"))
RETRY_MIN = float(os.environ.get("MONITOR_OUTPOSTS_RETRY_MIN", "5"))
RETRY_MAX = float(os.environ.get("MONITOR_OUTPOSTS_RETRY_MAX", "60"))
TOKEN_WAIT = float(os.environ.get("MONITOR_OUTPOSTS_TOKEN_WAIT", "60"))
SAVE_INTERVAL = float(os.environ.get("MONITOR_OUTPOSTS_SAVE_INTERVAL", "10"))
# Head saved by the first version (2026-12-22) for every log of NeL: their first line is empty. It identifies nothing.
BLANK_HEAD = hashlib.sha256(b"\n").hexdigest()


def log_time(line):
	"""Return the time at the start of a log line, or an empty string."""
	found = re.match(r"\d{4}/\d\d/\d\d (\d\d:\d\d:\d\d) ", line)
	return found.group(1) if found else ""


class NoRedirect(urllib.request.HTTPRedirectHandler):
	"""Never follow a redirect: the token would go with it."""

	def redirect_request(self, req, fp, code, msg, headers, newurl):
		return None


class State(object):
	"""Position in the log, kept in STATE_PATH."""

	def __init__(self, path):
		self.path = path
		self.saved_at = 0.0
		self.failed = False

	def load(self):
		"""Return the saved ((device, inode, offset), head), or None if there is none to use."""
		try:
			with open(self.path, "r", encoding="utf-8") as f:
				data = json.load(f)
			position = tuple(data[key] for key in ("device", "inode", "offset"))
			if not all(type(value) is int and value >= 0 for value in position):
				raise ValueError("not a position")
			head = data.get("head")
			if head is not None and not isinstance(head, str):
				raise ValueError("not a hash")
			if head == BLANK_HEAD:
				head = None
		except FileNotFoundError:
			return None
		except (OSError, ValueError, KeyError, TypeError) as e:
			p("Damaged state file {} ({}), starting at the end of the log".format(self.path, type(e).__name__))
			return None
		return position, head

	def save(self, position, head):
		"""Write the position and the head of its file (LogFollower.head()), atomically."""
		self.saved_at = time.monotonic()
		tmp = self.path + ".tmp"
		try:
			with open(tmp, "w", encoding="utf-8") as f:
				json.dump(dict(zip(("device", "inode", "offset"), position), head=head), f)
				f.flush()
				os.fsync(f.fileno())
			os.replace(tmp, self.path)
		except OSError as e:
			if not self.failed:
				p("Cannot write state file {}: {}".format(self.path, e.strerror))
			self.failed = True
			return
		if self.failed:
			p("State file written again")
		self.failed = False

	def save_sometimes(self, follower):
		"""Save the position of the follower if the last save is old enough."""
		if time.monotonic() - self.saved_at >= SAVE_INTERVAL:
			self.save(follower.position(), follower.head())


class Sender(object):
	"""POST lines to app, retrying until each one gets an answer for it."""

	def __init__(self):
		self.opener = urllib.request.build_opener(NoRedirect)
		self.error = None
		self.token_missing = False

	def read_token(self):
		"""Return the token of INI_PATH, or an empty string."""
		config = configparser.ConfigParser(interpolation=None)
		try:
			config.read(INI_PATH, encoding="utf-8")
			return config.get("shard", "nexus_token", fallback="").strip("\"")
		except (configparser.Error, UnicodeError):
			# The text of these errors may quote the token.
			return ""

	def wait_token(self):
		"""Block until there is a token, and return it."""
		while True:
			token = self.read_token()
			if token:
				if self.token_missing:
					p("Token found")
					self.token_missing = False
				return token
			if not self.token_missing:
				p("No [shard] nexus_token in {}, nothing is sent until there is one".format(INI_PATH))
				self.token_missing = True
			time.sleep(TOKEN_WAIT)

	def post(self, token, line):
		"""Do one request. Return (status, answer), status being None without HTTP answer."""
		data = urllib.parse.urlencode({
			"token": token,
			"id": hashlib.sha256(line.encode("utf-8")).hexdigest(),
			"line": line,
		}).encode("ascii")
		try:
			try:
				with self.opener.open(URL, data, timeout=TIMEOUT) as response:
					status, answer = response.status, response.read()
			except urllib.error.HTTPError as e:
				with e:
					status, answer = e.code, e.read()
		except (OSError, http.client.HTTPException) as e:
			status, answer = None, "{}: {}".format(type(e).__name__, getattr(e, "reason", e)).encode("utf-8")
		return status, answer.decode("utf-8", errors="replace").replace(token, "***")

	def send(self, line):
		"""Send a line, return once app accepted (200) or refused (400) it."""
		delay = RETRY_MIN
		while True:
			status, answer = self.post(self.wait_token(), line)
			if status in (200, 400):
				break
			error = answer if status is None else "HTTP {}".format(status)
			if error != self.error:
				p("Cannot send, retrying: {}: {}".format(error, line))
				self.error = error
			time.sleep(delay)
			delay = min(delay * 2, RETRY_MAX)
		if self.error is not None:
			p("Sending works again")
			self.error = None
		if status == 400:
			p("Line refused (400), skipped: {}: {}".format(answer.strip(), line))
		elif answer.strip():
			p("{} {}".format(log_time(line), answer.strip()).strip())


def end_position(path):
	"""Return the position following the last complete line of `path`."""
	with open(path, "rb") as f:
		st = os.fstat(f.fileno())
		end = st.st_size
		while end > 0:
			start = max(0, end - 4096)
			f.seek(start)
			found = f.read(end - start).rfind(b"\n")
			if found >= 0:
				end = start + found + 1
				break
			end = start
	return st.st_dev, st.st_ino, end


def follow(logfilename, state):
	"""Return a LogFollower starting at the saved position.

	Without one: at the end of the log, or at the start of the log to come.
	"""
	# No file has the inode 0: the follower reads the log from its start.
	nowhere = (0, 0, 0)
	saved = state.load()
	if saved is None:
		try:
			position, head = end_position(logfilename), None
		except FileNotFoundError:
			position, head = nowhere, None
			state.save(position, head)
	else:
		position, head = saved
	follower = LogFollower(logfilename, start=position, start_head=head,
		on_missing=lambda: p("No log file {}, waiting for it".format(logfilename)))
	if saved is None:
		state.save(follower.position(), follower.head())
	if follower.start_status == "rotated":
		p("Log rotated while stopped, finishing {} first".format(follower.start_file))
	elif follower.start_status == "truncated":
		p("Log smaller than the saved position, reading {} from its start".format(follower.start_file))
	elif follower.start_status == "missing" and position != nowhere:
		p("Saved log file not found, reading {} from its start".format(logfilename))
	return follower


def main():
	"""Follow the log given as argument and send its outpost lines."""
	logfilename = sys.argv[1]
	state = State(STATE_PATH)
	follower = follow(logfilename, state)
	sender = Sender()
	sender.wait_token()
	p("Follow errors in {}".format(logfilename))

	# The follower only gives complete lines.
	for line in follower:
		if " : Outpost " in line or "setOutpostLevel" in line:
			sender.send(line.rstrip("\r\n"))
			state.save(follower.position(), follower.head())
		else:
			state.save_sometimes(follower)


if __name__ == "__main__":
	main()
