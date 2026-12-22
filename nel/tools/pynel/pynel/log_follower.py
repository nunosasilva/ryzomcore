#!/usr/bin/env python3
# Copyright (C) 2026  Nuno Gonçalves (Ulukyn) <nuno@troispetits.net>
# Copyright (C) 2026  Claude Sonnet 5 (Anthropic) <noreply@anthropic.com>
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as
# published by the Free Software Foundation, either version 3 of the
# License, or (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

"""Tail a log file like `tail -F`, surviving rotation, truncation and delete/recreate.

Handles the two logrotate strategies:
  - copytruncate: same inode, file truncated back to 0 -- detected by the
    on-disk size dropping below the current read position, reopens from
    the start of the (same) file.
  - create/rename (default): a new file appears at the same path with a
    different inode -- detected via stat, reopens the new file from the
    start.

Also survives the file being briefly missing during rotation (waits for it
to reappear instead of raising).

Usage:
	from pynel.log_follower import LogFollower
	for line in LogFollower("/var/log/foo.log"):
		if "ERROR" in line:
			...

To resume where a previous run stopped, give `start` and save position():
	follower = LogFollower("/var/log/foo.log", start=(device, inode, offset), start_head=head)
	for line in follower:
		...
		device, inode, offset = follower.position()
		head = follower.head()
"""

import hashlib
import os
import time

try:
	import pyinotify
	_HAVE_INOTIFY = True
except ImportError:
	_HAVE_INOTIFY = False


class LogFollower(object):
	"""Iterable yielding new lines appended to `path`, like `tail -F`.

	Uses inotify to wake up as soon as new data is available when pyinotify
	is installed, otherwise falls back to polling every `poll_interval`
	seconds.

	With `start`, a (device, inode, offset) as returned by position(), reading
	resumes there (`from_start` is ignored) and the file is opened at once.
	`start_status` then says what was found:
	  - "resumed": `path` is still that file, reading goes on at `offset`.
	  - "rotated": that file now has another name in the folder of `path`
	    (given by `start_file`), it is finished first, then `path` is read
	    from its start.
	  - "truncated": that file is smaller than `offset`, it is read from its
	    start.
	  - "missing": that file is not found, `path` is read from its start.
	An inode number may be reused by a new file: with `start_head`, a value of
	head(), a file whose first line that is not blank differs is not the saved
	one ("missing").
	`on_missing` is called once each time `path` is found to be absent; it is
	then waited for, and read from its start.
	In this mode only complete lines are yielded, so position() never points
	inside a line. An unterminated last line of a rotated file is dropped.
	"""

	_INOTIFY_MASK = None
	if _HAVE_INOTIFY:
		_INOTIFY_MASK = (pyinotify.IN_MODIFY | pyinotify.IN_MOVE_SELF |
			pyinotify.IN_ATTRIB | pyinotify.IN_DELETE_SELF)

	def __init__(self, path, from_start=False, poll_interval=0.05, wait_interval=0.2, start=None,
			start_head=None, on_missing=None):
		self.path = path
		self.from_start = from_start
		self.poll_interval = poll_interval
		self.wait_interval = wait_interval
		self._fp = None
		self._st = None
		self._offset = None
		self.start_status = None
		self.start_file = None
		self.on_missing = on_missing
		self._missing_told = False
		self._head = None
		if start is not None:
			self._open_at(*start, head=start_head)

	def position(self):
		"""Return the (device, inode, offset) following the last line yielded.

		Only available when `start` was given, None otherwise.
		"""
		if self._offset is None:
			return None
		return self._st.st_dev, self._st.st_ino, self._offset

	def head(self):
		"""Return the sha256 of the first line of the file being read that is not blank.

		The logs of NeL all start with an empty line, then "Log Starting [date]".
		None while that line is incomplete, or when `start` was not given.
		"""
		if self._offset is None:
			return None
		if self._head is None:
			start = os.pread(self._fp.fileno(), 65536, 0)
			full = len(start) == 65536
			start = start.lstrip()
			end = start.find(b"\n")
			if end >= 0:
				start = start[:end + 1]
			if end >= 0 or full:
				self._head = hashlib.sha256(start).hexdigest()
		return self._head

	def _tell_missing(self):
		"""Call on_missing, once until `path` is opened again."""
		if not self._missing_told and self.on_missing is not None:
			self.on_missing()
		self._missing_told = True

	def _find_file(self, device, inode):
		"""Return the name of the file (device, inode), `path` or a neighbour, or None."""
		folder = os.path.dirname(self.path) or "."
		names = [self.path]
		try:
			names += [os.path.join(folder, name) for name in os.listdir(folder)]
		except OSError:
			pass
		for name in names:
			try:
				st = os.stat(name)
			except OSError:
				continue
			if st.st_dev == device and st.st_ino == inode and os.path.isfile(name):
				return name
		return None

	def _open_binary(self, name, offset):
		"""Open `name` at `offset`, in binary so that offsets are exact."""
		self._fp = open(name, "rb")
		self._st = os.fstat(self._fp.fileno())
		self._offset = offset
		self._head = None
		self._fp.seek(offset)

	def _open_new(self):
		"""Wait for `path` and open it at its start."""
		while True:
			if not os.path.isfile(self.path):
				self._tell_missing()
			self._wait_for_file()
			try:
				self._open_binary(self.path, 0)
			except FileNotFoundError:
				continue
			self._missing_told = False
			return

	def _open_at(self, device, inode, offset, head=None):
		"""Open the file of a saved position and set start_status (see the class)."""
		name = self._find_file(device, inode)
		if name is not None:
			try:
				self._open_binary(name, offset)
			except OSError:
				name = None
			else:
				size = self._st.st_size
				truncated = name == self.path and size < offset
				# It may have been renamed between the search and the open, or
				# be a new file which got the same inode.
				if (self._st.st_dev != device or self._st.st_ino != inode or
						(not truncated and head is not None and self.head() != head)):
					self._fp.close()
					name = None
		if name is None:
			self._open_new()
			self.start_status = "missing"
			self.start_file = self.path
			return
		self.start_file = name
		if self._st.st_size < offset:
			self._offset = 0
			self._fp.seek(0)
			self.start_status = "truncated"
		elif name != self.path:
			self.start_status = "rotated"
		else:
			self.start_status = "resumed"

	def _wait_for_file(self):
		"""Block until the file exists and is openable (e.g. right after rotation)."""
		while True:
			if os.path.isfile(self.path):
				try:
					with open(self.path, "rb"):
						return
				except OSError:
					pass
			time.sleep(self.wait_interval)

	def _open(self, from_start):
		self._wait_for_file()
		self._fp = open(self.path, "r", encoding="utf-8", errors="replace", buffering=1)
		self._st = os.fstat(self._fp.fileno())
		self._fp.seek(0, os.SEEK_SET if from_start else os.SEEK_END)

	@staticmethod
	def _same_file(st_a, st_b):
		return st_a.st_ino == st_b.st_ino and st_a.st_dev == st_b.st_dev

	def _need_reopen(self):
		"""Return (reopen: bool, cur_stat: os.stat_result or None)."""
		try:
			cur = os.stat(self.path)
		except FileNotFoundError:
			return True, None
		if not self._same_file(self._st, cur):
			return True, cur
		try:
			pos = self._fp.tell()
		except (OSError, ValueError):
			pos = 0
		if cur.st_size < pos:
			return True, cur
		return False, cur

	def _setup_inotify(self):
		if not _HAVE_INOTIFY:
			return None, None
		try:
			wm = pyinotify.WatchManager()
			class _Handler(pyinotify.ProcessEvent):
				def process_default(self, event):
					pass  # only used to wake up the poll loop faster
			notifier = pyinotify.Notifier(wm, _Handler())
			wm.add_watch(self.path, self._INOTIFY_MASK, quiet=True)
			return wm, notifier
		except Exception:
			return None, None

	def _rewatch(self, wm):
		"""Move the inotify watch to the file now at `path`."""
		if wm is not None:
			try:
				wm.rm_watch(list(wm.watches.values()))
				wm.add_watch(self.path, self._INOTIFY_MASK, quiet=True)
			except Exception:
				pass

	def _wait_for_data(self, notifier):
		"""Sleep until the file may have new data."""
		if notifier:
			notifier.process_events()
			time.sleep(self.poll_interval)
			if notifier.check_events(timeout=int(self.poll_interval * 1000)):
				notifier.read_events()
		else:
			time.sleep(self.poll_interval)

	def _close(self, notifier):
		"""Close the file and stop inotify."""
		try:
			self._fp.close()
		except OSError:
			pass
		if notifier:
			try:
				notifier.stop()
			except Exception:
				pass

	def _iter_positioned(self):
		"""Iterate from the saved position, complete lines only."""
		wm, notifier = self._setup_inotify()
		try:
			while True:
				line = self._fp.readline()
				if line.endswith(b"\n"):
					self._offset = self._fp.tell()
					yield line.decode("utf-8", errors="replace")
					continue
				# Nothing, or the beginning of a line: read it again later.
				self._fp.seek(self._offset)

				reopen, cur = self._need_reopen()
				# While `path` is missing, keep reading the old file.
				if cur is None:
					self._tell_missing()
				elif reopen:
					if not self._same_file(self._st, cur):
						# Lines written since the last read come first.
						line = self._fp.readline()
						self._fp.seek(self._offset)
						if line.endswith(b"\n"):
							continue
					self._fp.close()
					self._open_new()
					self._rewatch(wm)
					continue

				if cur is not None:
					self._missing_told = False
				self._wait_for_data(notifier)
		finally:
			self._close(notifier)

	def __iter__(self):
		if self._offset is not None:
			yield from self._iter_positioned()
			return
		self._open(self.from_start)
		wm, notifier = self._setup_inotify()
		try:
			while True:
				line = self._fp.readline()
				if line:
					yield line
					continue

				reopen, cur = self._need_reopen()
				if reopen:
					try:
						self._fp.close()
					except OSError:
						pass
					self._open(from_start=True)
					self._rewatch(wm)
					continue

				self._wait_for_data(notifier)
		finally:
			self._close(notifier)
