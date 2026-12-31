#############################################
#  _______________________________
#  \______   \__    ___/\____    /
#   |       _/ |    |     /     /
#   |    |   \ |    |    /     /_
#   |____|_  / |____|   /_______ \
#          \/                   \/
#
# RyTransZulip - with delicious M.A.R.G.U.E.Z
# Copyright (C) 2025 Nuneo (nuno@troispetits.net)
# This program is free software (GPLv3): read https://www.gnu.org/licenses/gpl-3.0.en.html for more details
#
# CSR bot: commands written in ONE channel of Zulip (/rename, /help)
#
# Settings, all in /etc/ryzom/rtz.ini (the bot is a service of the RTZ agent):
# - [zulip] site, csr_email, csr_key: the Zulip account of the bot
# - [zulip] csr_stream: the only channel whose messages are commands. A direct message or a message of any
#   other channel is ignored: every player has a Zulip account and could write to the bot. Without it the bot stops.
# - [zulip] csr_log_stream, csr_log_topic: where a registered rename is told (default: 🚨 CSR Logs, 📯 Commands)
# - [db_ring] (read only) and [db_webig]: host, user, pass, and name (default: ring_live, webig)
#

import time
import configparser
import mysql.connector
import zulip
from zulip_service import ZulipClient

CONFIG_FILE = "/etc/ryzom/rtz.ini"

class DB:

	def __init__(self, config, db, name):
		self.config = config
		self.db_section = db
		self.name = config.get(db, "name", fallback=name)
		self.db = None
		self.connect()

	def connect(self):
		try:
			self.db = mysql.connector.connect(
				host=self.config[self.db_section]["host"],
				user=self.config[self.db_section]["user"],
				passwd=self.config[self.db_section]["pass"],
				database=self.name)
			print("MySQL Database connection successful")
		except mysql.connector.Error as err:
			print(f"Connection error: '{err}'")

	def ensureConnection(self):
		try:
			if self.db is None:
				raise mysql.connector.Error("No database connection")
			self.db.ping(reconnect=True, attempts=3, delay=1)
		except mysql.connector.Error:
			self.connect()
		return self.db is not None

	def query(self, sql, values=()):
		"""Return all rows, or None on error"""
		if not self.ensureConnection():
			return None
		try:
			cursor = self.db.cursor()
			cursor.execute(sql, values)
			return cursor.fetchall()
		except mysql.connector.Error as err:
			print("Error", err)
		return None

	def exec(self, sql, values=()):
		if not self.ensureConnection():
			return False
		try:
			cursor = self.db.cursor()
			cursor.execute(sql, values)
			self.db.commit()
		except mysql.connector.Error as err:
			print("Error", err)
			return False
		return True

class CsrBot():

	def __init__(self):
		super().__init__()
		self.reply = ""
		self.config = configparser.ConfigParser(interpolation=None)
		self.config.read(CONFIG_FILE)
		self.base_url = self.config["zulip"]["site"]
		self.email = self.config.get("zulip", "csr_email", fallback="").strip()
		self.stream = self.config.get("zulip", "csr_stream", fallback="").strip()
		self.log_stream = self.config.get("zulip", "csr_log_stream", fallback="🚨 CSR Logs").strip()
		self.log_topic = self.config.get("zulip", "csr_log_topic", fallback="📯 Commands").strip()
		if not self.email or not self.config.get("zulip", "csr_key", fallback="").strip():
			raise SystemExit("No [zulip] csr_email or csr_key in "+CONFIG_FILE+": the bot has no Zulip account")
		if not self.stream:
			raise SystemExit("No [zulip] csr_stream in "+CONFIG_FILE+": the bot does not know which channel may give commands")

		self.db_ring = DB(self.config, "db_ring", "ring_live")
		self.db_webig = DB(self.config, "db_webig", "webig")

		while True:
			try:
				self.zulip = ZulipClient(email=self.email, api_key=self.config["zulip"]["csr_key"].strip(), site=self.base_url)
			except Exception as e:
				print("Error Zulip server", self.config["zulip"]["site"])
				print(e)
				print("Retrying...")
				time.sleep(1)
			else:
				break
		print("Connected! to", self.base_url, "!")
		print("Commands are read in the channel", self.stream, "only")

	def isCommandMessage(self, message):
		"""True for a message of the channel of the commands, written by someone else than the bot"""
		if message.get("type") != "stream":
			return False
		if message.get("display_recipient") != self.stream:
			return False
		return (message.get("sender_email") or "").lower() != self.email.lower()

	def send_message(self, channel, topic, content):
		channel_type = "stream"
		if channel[0] == "@":
			channel = channel[1:]
			channel_type = "private"

		request = {
			"type": channel_type,
			"to": channel,
			"topic": topic,
			"content": content,
			"local_id": "csr-bot",
			"queue_id": self.zulip.queue_id,
		}
		try:
			result = self.zulip.send_message(request)
		except Exception as e:
			print("Error sending message", e)
			return None
		if not isinstance(result, dict):
			return None
		if result.get("result") == "success":
			return result.get("id")
		if result.get("result") == "error":
			print("Error sending message", result.get("msg", ""))
			return -1
		return None

	def react_message(self, message_id, emoji):
		request = {
			"message_id": message_id,
			"emoji_name": emoji,
		}
		try:
			result = self.zulip.add_reaction(request)
		except Exception as e:
			print("Error sending reaction", e)
			return None
		if not isinstance(result, dict):
			return None
		if result.get("result") == "success":
			return message_id
		if result.get("result") == "error":
			print("Error sending reaction", result.get("msg", ""))
			return -1
		return None

	def call_rename(self, sender, args):
		"""**Rename a player:** /rename `player` `new_name`
:small_blue_diamond: **`player`** : the name of the char
:small_blue_diamond: **`new_name`** : the new name"""
		if len(args) < 2:
			return "warning"
		char_name = args[0]
		new_name = args[1]

		char = self.db_ring.query("SELECT last_played_date FROM characters WHERE char_name = %s LIMIT 1", (char_name,))
		if char is None:
			self.reply += ":warning: Database error, try again later"
			return "wrong_way"
		if char:
			char2 = self.db_ring.query("SELECT last_played_date FROM characters WHERE char_name = %s LIMIT 1", (new_name,))
			if char2 is None:
				self.reply += ":warning: Database error, try again later"
				return "wrong_way"
			if not char2:
				if not self.db_webig.exec("INSERT INTO player_login_commands (`agent`, `player`, `command`) VALUES (%s, %s, %s)", (sender, char_name, "rnm "+new_name)):
					self.reply += ":warning: Database error, rename not registered"
					return "wrong_way"
				self.send_message(self.log_stream, self.log_topic, "@**"+sender+"** ask for a rename of player **"+char_name+"** to "+new_name+" at connection!")
			else:
				self.reply += ":warning: The name **"+new_name+"** already used, player need choose another"
				return "wrong_way"
		else:
			self.reply += ":warning: The player **"+char_name+"** doesn\'t exists"
			return "wrong_way"

		return "hourglass"


	def checkMessages(self, event):
		message = event.get("message")
		if not isinstance(message, dict):
			return
		missing = [key for key in ("id", "display_recipient", "subject", "content", "sender_email") if key not in message]
		if missing:
			print(f"Zulip message {message.get('id')} without {', '.join(missing)}, skipped")
			return
		if not self.isCommandMessage(message):
			return
		# The answer of a command must not carry the one of the command before
		self.reply = ""
		channel = message["display_recipient"]
		topic = message["subject"]
		content = (message["content"] or "").strip()
		sender = (message["sender_email"] or "").split("@")[0]
		if len(content) >= 2 and content[0] == "/":
			args = content[1:].split(" ")
			command = args[0]
			args = args[1:]
			emoji_name = ""
			print(f"{sender} send command: {command}")
			if hasattr(self, "call_"+command):
				func = getattr(self, "call_"+command)
				emoji_name = func(sender, args)
				if emoji_name == "warning":
					self.reply += ":warning: Invalid usage of command **"+command+"**\n"
					args = [command]+args
					command = "help"

			if not emoji_name:
				if command == "help" or command == "?":
					skip = False
					if args:
						if hasattr(self, "call_"+args[0]):
							func = getattr(self, "call_"+args[0])
							self.reply += "```quote\n"+(func.__doc__ or "")+"\n```"
							skip = True
						else:
							self.reply += ":warning: Command **"+args[0]+"** not found\n"
							emoji_name = "face_with_raised_eyebrow"
					if not skip:
						self.reply += """```quote
**:place_holder: Available commands:**
:small_blue_diamond: **`rename`** : Rename a player (/rename <player> <new_name>)
:small_blue_diamond: **`wait`** : Wait for connexion of a player (/wait <reason to wait>)
```"""

				else:
					emoji_name = "interrobang"

			if self.reply:
				self.send_message(channel, topic, self.reply)

			if emoji_name:
				self.react_message(message["id"], emoji_name)

	def run(self):
		print("Fetching Zulip messages")
		self.zulip.registerMessages()
		self.zulip.manageMessages(self.checkMessages)

if __name__ == "__main__":
	csrbot = CsrBot()
	csrbot.run()
