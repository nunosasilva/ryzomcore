# Covers: csr_bot.py (which messages are commands, /rename, the answers)
# Needs no network and no other package. Run: python3 -m unittest discover -s tests (in the folder of rytranszulip)

import os
import sys
import tempfile
import types
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# ryzom_service.py writes its output files in the current folder when it is imported
os.chdir(tempfile.mkdtemp(prefix="rtz-tests-"))


def module(name, **content):
	# Kept when another test of the same run already made it
	if name not in sys.modules:
		sys.modules[name] = types.ModuleType(name)
		sys.modules[name].__dict__.update(content)
	return sys.modules[name]


module("zulip", Client=object)
module("mysql").connector = module("mysql.connector", Error=Exception)
module("pymemcache", serde=types.SimpleNamespace(pickle_serde=None))
module("pymemcache.client")
module("pymemcache.client.base", Client=dict)
try:
	import requests  # noqa: F401
except ImportError:
	errors = {name: type(name, (Exception,), {}) for name in ("Timeout", "SSLError", "ConnectionError", "ChunkedEncodingError")}
	module("requests", exceptions=types.SimpleNamespace(**errors))

from csr_bot import CsrBot  # noqa: E402

STREAM = "Support Team"
BOT = "csr-bot@chat.ryzom.com"


class FakeZulip():
	queue_id = "q"

	def __init__(self):
		self.sent = []
		self.reactions = []

	def send_message(self, request):
		self.sent.append((request["type"], request["to"], request["topic"], request["content"]))
		return {"result": "success", "id": 100 + len(self.sent)}

	def add_reaction(self, request):
		self.reactions.append((request["message_id"], request["emoji_name"]))
		return {"result": "success"}


class FakeRing():
	def __init__(self, *names):
		self.names = set(names)

	def query(self, sql, values=()):
		return [(0,)] if values[0] in self.names else []


class FakeWebig():
	def __init__(self):
		self.rows = []

	def exec(self, sql, values=()):
		self.rows.append(values)
		return True


def bot():
	b = CsrBot.__new__(CsrBot)
	b.reply = ""
	b.email = BOT
	b.stream = STREAM
	b.log_stream = "🚨 CSR Logs"
	b.log_topic = "📯 Commands"
	b.zulip = FakeZulip()
	b.db_ring = FakeRing("Oldname", "Taken")
	b.db_webig = FakeWebig()
	return b


def event(content, kind="stream", to=STREAM, sender="agent@chat.ryzom.com", message_id=7):
	return {"type": "message", "message": {
		"id": message_id, "type": kind, "display_recipient": to, "subject": "🎫 Renames", "content": content, "sender_email": sender}}


class CsrBotTest(unittest.TestCase):
	def test_rename_in_the_channel(self):
		b = bot()
		b.checkMessages(event("/rename Oldname Newname"))
		self.assertEqual(b.db_webig.rows, [("agent", "Oldname", "rnm Newname")])
		self.assertEqual(b.zulip.reactions, [(7, "hourglass")])
		self.assertEqual([(kind, to, topic) for kind, to, topic, _ in b.zulip.sent], [("stream", "🚨 CSR Logs", "📯 Commands")])

	def test_direct_message_is_ignored(self):
		b = bot()
		players = [{"email": "player@ig.ryzom.com"}, {"email": BOT}]
		b.checkMessages(event("/rename Oldname Newname", kind="private", to=players, sender="player@ig.ryzom.com"))
		b.checkMessages(event("/rename Oldname Newname", kind="direct", to=players, sender="player@ig.ryzom.com"))
		self.assertEqual((b.db_webig.rows, b.zulip.sent, b.zulip.reactions), ([], [], []))

	def test_other_channel_is_ignored(self):
		b = bot()
		for to in ("universe", "support team", "Support Team 2", ""):
			b.checkMessages(event("/rename Oldname Newname", to=to))
		self.assertEqual((b.db_webig.rows, b.zulip.sent, b.zulip.reactions), ([], [], []))

	def test_message_without_type_is_ignored(self):
		b = bot()
		ev = event("/rename Oldname Newname")
		del ev["message"]["type"]
		b.checkMessages(ev)
		self.assertEqual((b.db_webig.rows, b.zulip.sent, b.zulip.reactions), ([], [], []))

	def test_own_message_is_ignored(self):
		b = bot()
		b.checkMessages(event("/help", sender="CSR-Bot@chat.ryzom.com"))
		self.assertEqual((b.zulip.sent, b.zulip.reactions), ([], []))

	def test_answer_goes_to_the_same_topic(self):
		b = bot()
		b.checkMessages(event("/rename Unknown Newname"))
		self.assertEqual(b.db_webig.rows, [])
		self.assertEqual(b.zulip.reactions, [(7, "wrong_way")])
		kind, to, topic, content = b.zulip.sent[0]
		self.assertEqual((kind, to, topic), ("stream", STREAM, "🎫 Renames"))
		self.assertIn("Unknown", content)

	def test_name_already_used(self):
		b = bot()
		b.checkMessages(event("/rename Oldname Taken"))
		self.assertEqual(b.db_webig.rows, [])
		self.assertIn("already used", b.zulip.sent[0][3])

	def test_answer_does_not_repeat_the_one_before(self):
		b = bot()
		b.checkMessages(event("/rename Unknown Newname"))
		b.checkMessages(event("/rename Oldname Taken", message_id=8))
		self.assertNotIn("Unknown", b.zulip.sent[1][3])

	def test_plain_text_is_no_command(self):
		b = bot()
		b.checkMessages(event("please rename Oldname"))
		self.assertEqual((b.db_webig.rows, b.zulip.sent, b.zulip.reactions), ([], [], []))


if __name__ == "__main__":
	unittest.main()
