#############################################
# RyTransZulip
# This program is free software (GPLv3): read https://www.gnu.org/licenses/gpl-3.0.en.html for more details
#
# Links to Zulip uploads in a message sent to the game.
#
# The game is not logged in to Zulip, so a /user_uploads/ link only shows the login page there. In a message
# that goes to the game:
#  - an IMAGE (png, jpg, jpeg, gif, webp) becomes a signed link that the nginx of Zulip serves without login
#    until it expires: https://<zulip>/game-image/<expires>/<signature>/<path_id>, shown by the client as
#    "(image: <name>)[<url>]" (the client shows only the title of a link written that way);
#  - any other file (and every upload when no secret is set) becomes a short hint to open Zulip outside
#    the game: nothing but images can be fetched without login.
#
# The signature is the one of the nginx module secure_link:
#   base64url(md5("<expires>/<path_id> <secret>")) without "=" padding,
# path_id as nginx decodes it (percent-decoding, UTF-8). The secret is shared with the nginx of Zulip only
# ([zulip] game_image_secret of rtz.ini; made on the Zulip server, see kamitemple docs/chat.md).
# SVG is never an image here: it can carry scripts.
#

import base64
import hashlib
import re
from time import time
from urllib.parse import unquote

IMAGE_EXTENSIONS = ("png", "jpg", "jpeg", "gif", "webp")
DEFAULT_DAYS = 7
MIN_SECRET_LENGTH = 32

# A Zulip upload path: <realm id>/<1-2 hex>/<24 random url-safe chars>/<file name> (zerver/lib/upload/local.py)
PATH_ID_RE = re.compile(r"^[0-9]{1,6}/[0-9a-f]{1,2}/[A-Za-z0-9_-]{24}/[^/\[\]()\"'\s]+$")


def sign(path_id, expires, secret):
	digest = hashlib.md5(f"{expires}/{path_id} {secret}".encode("utf-8")).digest()
	return base64.urlsafe_b64encode(digest).decode("ascii").rstrip("=")


def expiry(days, now=None):
	# Rounded up to the next day: the same image gets the same link all day long
	now = int(time() if now is None else now)
	return (now // 86400 + days + 1) * 86400


def clean_title(title):
	# The client ends the title of "(title)[url]" at the first ")" or "["
	return re.sub(r"[()\[\]]", "", title).strip()


class GameUploadLinks():
	def __init__(self, base_url, secret=None, days=DEFAULT_DAYS):
		self.base_url = base_url.rstrip("/")
		self.host = re.sub(r"^https?://", "", self.base_url)
		self.secret = secret if secret and len(secret) >= MIN_SECRET_LENGTH else None
		self.days = days if isinstance(days, int) and 0 < days <= 30 else DEFAULT_DAYS
		base = re.escape(self.base_url)
		# [alt](/user_uploads/...) or [alt](<base>/user_uploads/...), with or without the "!" of an image;
		# else a bare <base>/user_uploads/... (only links of OUR Zulip: the nginx can serve no other)
		self.pattern = re.compile(
			r"!?\[(?P<alt>[^\]]*)]\((?:" + base + r")?/user_uploads/(?P<path>[^)\s]+)\)"
			r"|(?<![\w/])" + base + r"/user_uploads/(?P<bare>[^\s)\]\"']+)")

	def convert(self, text, now=None):
		if not text:
			return text
		expires = None

		def repl(match):
			nonlocal expires
			encoded = match.group("path") or match.group("bare")
			path_id = unquote(encoded.split("?")[0].split("#")[0])
			name = path_id.rsplit("/", 1)[-1]
			title = clean_title(match.group("alt") or "") or clean_title(name) or "file"
			if not PATH_ID_RE.match(path_id):
				return self.hint(title)
			extension = name.rsplit(".", 1)[-1].lower() if "." in name else ""
			if extension not in IMAGE_EXTENSIONS or not self.secret:
				return self.hint(title)
			if expires is None:
				expires = expiry(self.days, now)
			url_path = encoded.split("?")[0].split("#")[0]
			return f"(image: {title})[{self.base_url}/game-image/{expires}/{sign(path_id, expires, self.secret)}/{url_path}]"

		return self.pattern.sub(repl, text)

	def hint(self, title):
		return f"[file: {title} - use {self.host} outside the Ryzom client to check the uploaded file]"
