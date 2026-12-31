#!/usr/bin/env python3
# Watches the folder of systemd-coredump (/var/lib/systemd/coredump). For every dump of a service of this shard: writes the gdb backtrace to
# <shard root>/crashs/ and sends it to Zulip with ryzom-notify.
#
#   monitor_coredumps.py <folder of the dumps>
#
# Runs as the user of the shard, without sudo:
# - it only takes the dumps of its OWN user (the uid in the file name) whose program is in <shard root>/sbin;
# - it needs the right to READ them: systemd-coredump gives it by itself to a normal user, for a system user something else must (on the Ryzom servers:
#   the unit shard-coredump-acl of kamitemple). A dump that cannot be read yet is tried again at the next round;
# - it never deletes a dump: systemd-coredump does (MaxUse=, KeepFree= of coredump.conf, and systemd-tmpfiles by age). A dump is handled once: its
#   backtrace file in crashs/ says so, also after a restart of this script.
# Settings: [shard] path, name and (optional) emoji of /etc/ryzom/shard.ini. Needs gdb, and zstd (or lz4, xz) for a compressed dump.

import configparser
import glob
import os
import re
import subprocess
import sys
import time
from datetime import datetime

NOTIFY = "/usr/local/sbin/ryzom-notify"
STREAM = "📈 MONITORING"
# Seconds between two looks at the folder
POLL_INTERVAL = 5
# Seconds given to gdb for one backtrace
GDB_TIMEOUT = 900
# Zulip refuses a message over 10000 characters: the backtrace sent is cut, the file in crashs/ has all of it
MAX_BACKTRACE = 9000

# core.<comm>.<uid>.<boot id>.<pid>.<time in microseconds>[.zst]: the fields are read from the END, <comm> is chosen by the process and may hold dots
CORE_RE = re.compile(r"^core\.(?P<comm>.+)\.(?P<uid>[0-9]+)\.[0-9a-f]{32}\.(?P<pid>[0-9]+)\.(?P<time>[0-9]+)(?P<ext>\.zst|\.lz4|\.xz)?$")
DECOMPRESS = {".zst": ["zstd", "-dc"], ".lz4": ["lz4", "-dc"], ".xz": ["xz", "-dc"]}

config = configparser.ConfigParser()
# SHARD_INI: another settings file (tests)
config.read(os.environ.get("SHARD_INI", "/etc/ryzom/shard.ini"))
# Root of the shard (/srv/shard), from shard.ini: this script runs through the symbolic link tools -> the clone, so its own path is not the shard root
SHARD_ROOT = config["shard"]["path"]
SHARD_NAME = config.get("shard", "name", fallback="shard")
SHARD_EMOJI = config.get("shard", "emoji", fallback="")
TOPIC = (SHARD_EMOJI + " " + SHARD_NAME.title() + " - 💔 Crashs").strip()
CRASHS = os.path.join(SHARD_ROOT, "crashs")

# Names of the dumps that need no other look (done, not ours, or failed), and of those already reported as unreadable
ignored = set()
waiting = set()


def say(*words):
	print(*words)
	sys.stdout.flush()


def send_notif(message):
	"""One message to the crash topic of this shard. ryzom-notify is silent without its settings and never fails."""
	try:
		subprocess.run([os.environ.get("RYZOM_NOTIFY", NOTIFY), STREAM + ":" + TOPIC, message], timeout=60)
	except (OSError, subprocess.SubprocessError) as exc:
		say("Notification not sent:", exc)


def find_binary(comm):
	"""The program of <shard root>/sbin the dump comes from: the kernel keeps the first 15 characters of its name. None when it is not one of ours."""
	try:
		names = [name for name in os.listdir(os.path.join(SHARD_ROOT, "sbin")) if name[:15] == comm]
	except OSError:
		return None
	return names[0] if len(names) == 1 else None


def backtrace(name, binary, ext):
	"""The output of gdb (bt) for this dump. A compressed dump is first unpacked next to the backtraces, and that copy is always removed."""
	source = os.path.join(DUMPS, name)
	core = source
	try:
		if ext:
			core = os.path.join(CRASHS, "." + name + ".core")
			with open(source, "rb") as src, open(core, "wb") as dst:
				subprocess.run(DECOMPRESS[ext], stdin=src, stdout=dst, check=True)
		result = subprocess.run(["gdb", "-nx", "-batch", "-iex", "set debuginfod enabled off", "-ex", "bt", os.path.join(SHARD_ROOT, "sbin", binary), core],
			stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace", timeout=GDB_TIMEOUT)
		return result.stdout
	finally:
		if core != source and os.path.exists(core):
			os.remove(core)


def handle(name):
	"""Handles one file of the folder. Returns False when it must be tried again later (not readable yet)."""
	match = CORE_RE.match(name)
	if not match or int(match["uid"]) != os.getuid():
		return True
	binary = find_binary(match["comm"])
	if not binary:
		say("Not a program of", os.path.join(SHARD_ROOT, "sbin") + ":", name)
		return True
	date = datetime.fromtimestamp(int(match["time"]) / 1000000).strftime("%Y-%m-%d_%H-%M-%S")
	if glob.glob(os.path.join(CRASHS, glob.escape(date) + "_*." + match["pid"] + ".log")):
		return True
	if not os.access(os.path.join(DUMPS, name), os.R_OK):
		if name not in waiting:
			waiting.add(name)
			say("Core Dump:", name, "(not readable yet, waiting for the read right)")
		return False

	say("Core Dump:", name)
	say("Getting backtrace with gdb of", binary, "...")
	output = backtrace(name, binary, match["ext"])
	# An AI service is named after its instance (-Nais_fyros), read from the command line gdb prints
	logname = binary
	instance = re.search(r"^Core was generated by `.* -N(\S+?)['\s]", output, re.MULTILINE)
	if instance and re.fullmatch(r"[A-Za-z0-9_-]+", instance[1]):
		logname = binary + "_" + instance[1]
	with open(os.path.join(CRASHS, date + "_" + logname + "." + match["pid"] + ".log"), "w") as f:
		f.write(output)
	# The frames only (from "#0"), cut to what Zulip accepts
	frames = output[output.find("\n#0") + 1:] if "\n#0" in output else output
	if len(frames) > MAX_BACKTRACE:
		frames = frames[:MAX_BACKTRACE] + "\n[...]"
	send_notif("Crash of **" + logname + "**\n```\n" + frames.rstrip("\n") + "\n```\n")
	return True


def monitor():
	say("Monitoring Core dumps of %s in %s ..." % (os.path.join(SHARD_ROOT, "sbin"), os.path.abspath(DUMPS)))
	os.makedirs(CRASHS, exist_ok=True)
	while True:
		try:
			names = sorted(os.listdir(DUMPS))
		except OSError as exc:
			names = []
			if "folder" not in waiting:
				waiting.add("folder")
				say("Cannot read", DUMPS + ":", exc)
		for name in names:
			if name in ignored:
				continue
			try:
				done = handle(name)
			except Exception as exc:
				# A dump that fails once fails again: said, then left alone
				say("FAILED:", name + ":", repr(exc))
				done = True
			if done:
				ignored.add(name)
		if ONCE:
			return
		time.sleep(POLL_INTERVAL)


if __name__ == "__main__":
	if len(sys.argv) < 2:
		sys.exit("usage: monitor_coredumps.py <folder of the dumps>")
	DUMPS = sys.argv[1]
	# --once: one look at the folder, then exit (tests)
	ONCE = "--once" in sys.argv[2:]
	monitor()
