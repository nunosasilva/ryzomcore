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

"""Shard admin commands sent to the admin service (AS) of the running shard.

Python replacement of the PHP tools of ryzom/server/www/tools/ that used
libs/admin_modules_itf.php: manage_shard.php (kick_them_all, stopEgs),
broadcast.php, get_connected_players.php, getfromshard.php and
sendtoshard.php. See docs/shard-admin-tools.md.

Python 3 standard library only, plus pynel (nel/tools/pynel of this same
repository, found from the real path of this file, no pip needed).
"""

import os
import re
import sys
import argparse
import struct

# pynel lives in <repo>/nel/tools/pynel; this file is <repo>/ryzom/server/tools/shard_admin.py
# (realpath: /srv/shard/tools is a link to the tools folder of the ryzom-core checkout).
_REPO_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.realpath(__file__)))))
_PYNEL_DIR = os.path.join(_REPO_ROOT, "nel", "tools", "pynel")
if os.path.isdir(os.path.join(_PYNEL_DIR, "pynel")):
	sys.path.insert(0, _PYNEL_DIR)

from pynel import nel_message  # noqa: E402
from pynel.admin_modules_itf import CAdminServiceWeb  # noqa: E402

# Same values as the PHP (querySelectedShard: 'localhost', '46700'; nel_message.php: $SockTimeOut = 10).
# 46700 is ASWebPort of the admin service (cfg_creator/templates/admin_service.cfg).
AS_HOST = "127.0.0.1"
AS_PORT = 46700
SOCK_TIMEOUT = 10

# broadcast.php: default messages, EGS command prefix and the delay printed on the last line.
# The `\n` and `$minutes$` are sent as is to the EGS (single-quoted PHP strings).
BROADCAST_LIVE_MESSAGE = (
	r"@{F00F}[de]Der Server wird in $minutes$ Minuten heruntergefahren.\n@{FF0F}Findet eine sichere Stelle und logt aus."
	r"[en]The shard will go down in $minutes$ minutes.\n@{FF0F}Please find a safe location and log out."
	r"[fr]Le serveur va redémarrer dans $minutes$ minutes.\n@{FF0F}Merci de vous déconnecter en lieu sûr."
	r"[es]El servidor se cerrará en $minutes$ minutos.\n@{FF0F}Por favor, encuentre un lugar seguro y cierre la sesión."
)
BROADCAST_DEV_MESSAGE = "@{F00F}The Shard will reboot soon@{FFFF}."
BROADCAST = {
	# variant: (EGS command prefix, default message, delay in seconds printed on the last line)
	"live": ("broadcast repeat=11 every=60 ", BROADCAST_LIVE_MESSAGE, 60),
	"dev": ("broadcast during=60 every=5 ", BROADCAST_DEV_MESSAGE, 6),
}

# One line of the EGS command displayPlayers (entities_game_service.cpp), as parsed by
# parseDisplayPlayers of admin_modules_itf.php. Priv is `'<priv>'`, possibly with escaped quotes.
DISPLAY_PLAYERS_RE = re.compile(
	r"^Player: ([0-9]+) Name: ([^ ]+) ID: (\(0x[0-9A-Za-z]+:[0-9A-Za-z]+:[0-9A-Za-z]+:[0-9A-Za-z]+\))"
	r" FE: [0-9]+ Sheet: [a-z]+\.race_stats - [0-9]+ Priv: ([^ ]*) Pos: ([0-9]+),(-[0-9]+),([0-9-]+) Session: [0-9]01"
)


def _debug(message):
	frame = sys._getframe(1)
	print(f"(IA_AGENT_DEBUG) (shard_admin) ({os.path.basename(__file__)}:{frame.f_lineno}) {message}", file=sys.stderr)


def query_shard(service, command, wait_callback=True, is_control=False):
	"""Send one command to a service through the AS, like queryShard of admin_modules_itf.php.

	One connection per command. Returns (status, result): status is True when the command was
	sent without waiting, or when the AS returned its result (result is then the whole text).
	"""
	nel_message.SOCK_TIMEOUT = SOCK_TIMEOUT
	admin = CAdminServiceWeb()
	admin.command_return_data = ""
	status = not wait_callback
	sent = False
	if not admin.connect(AS_HOST, AS_PORT):
		_debug(f"connect {AS_HOST}:{AS_PORT} failed for {service}:{command}")
		return False, ""
	try:
		if is_control:
			sent = admin.control_cmd(service, command)
		else:
			sent = admin.service_cmd(service, command)
		if sent and wait_callback and admin.wait_callback():
			status = True
	except (OSError, UnicodeDecodeError, IndexError, ValueError, struct.error) as e:
		print(f"Error while querying {service}:{command}: {e}", file=sys.stderr)
		status = False
	finally:
		admin.close()
	_debug(f"query {service}:{command} control={is_control} sent={sent} status={status} result_len={len(admin.command_return_data)}")
	return status, admin.command_return_data


def parse_display_players(result):
	"""Return [(user_id, name, priv)] from the output of displayPlayers.

	name has its `(Shard)` suffix removed; priv is '' for a player without privileges.
	"""
	players = []
	for line in result.split("\n"):
		match = DISPLAY_PLAYERS_RE.match(line.strip())
		if not match:
			continue
		name = match.group(2).split("(")[0]
		priv = match.group(4).replace("\\", "").strip("'")
		players.append((match.group(1), name, priv))
	return players


def cmd_kick_all(args):
	# manage_shard.php kick_them_all: displayPlayers, then disconnectPlayer <user id> for each player.
	status, result = query_shard("egs", "displayPlayers")
	if not status:
		print("Cannot get the players from the EGS", file=sys.stderr)
		return 0
	for line in result.split("\n"):
		fields = line.strip().split(" ")
		if fields[0] == "Player:" and len(fields) > 3:
			query_shard("egs", "disconnectPlayer " + fields[1])
			print(fields[3] + " has been kicked!")
	return 0


def cmd_stop_egs(args):
	# manage_shard.php stopEgs: control command stopService on the EGS.
	status, result = query_shard("egs", "stopService", is_control=True)
	if not status:
		print("No answer from the AS to stopService of the EGS", file=sys.stderr)
	return 0


def cmd_broadcast(args):
	# broadcast.php: the LAST line of the output is the delay in seconds read by the stop script.
	prefix, default_message, delay = BROADCAST[args.variant]
	message = " ".join(args.message) or default_message
	status, result = query_shard("egs", prefix + message)
	if not status:
		print("No answer from the AS to the broadcast", file=sys.stderr)
	print()
	print(delay)
	return 0


def php_trim(text):
	# PHP trim(): strips " \t\n\r\0\x0B" only (str.strip() would strip more).
	return text.strip(" \t\n\r\0\x0b")


def cmd_get(args):
	# getfromshard.php: the PHP result was trim("===[ Service <ALIAS> returned ]===\n" . trim(result) . "\n\n");
	# it printed it without its first two lines, joined by "\n", with no trailing newline. Nothing if no answer.
	status, result = query_shard("egs", " ".join(args.words))
	if status:
		data = php_trim("===[ Service EGS returned ]===\n" + php_trim(result) + "\n\n")
		sys.stdout.write("\n".join(data.split("\n")[2:]))
	return 0


def cmd_send(args):
	# sendtoshard.php: queryShard('egs', ..., '', false): the command is sent without waiting for the answer.
	query_shard("egs", " ".join(args.words), wait_callback=False)
	return 0


def cmd_connected(args):
	# get_connected_players.php: exit code 0 = players connected (printed), 1 = none.
	# --raw: names only, space-separated, exit code always 0 (the `raw` argument of the PHP).
	status, result = query_shard("egs", "displayPlayers")
	players = parse_display_players(result) if status else []
	_debug(f"connected: status={status} players={len(players)}")
	priv_users = [(name, priv) for _, name, priv in players if priv]
	users = [name for _, name, priv in players if not priv]
	if args.raw:
		if players:
			print(" ".join([name for name, _ in priv_users] + users))
		return 0
	if not players:
		print("No players connected!")
		return 1
	print(f"{len(priv_users)} users with privileges")
	print(" ".join(f"{name}({priv})" for name, priv in priv_users))
	print(f"{len(users)} users")
	print(" ".join(users))
	return 0


def main(argv=None):
	parser = argparse.ArgumentParser(
		description="Send admin commands to the running shard through its admin service "
		f"({AS_HOST}:{AS_PORT}). Replaces the PHP tools manage_shard.php (kick_them_all, stopEgs), "
		"broadcast.php, get_connected_players.php, getfromshard.php and sendtoshard.php.")
	sub = parser.add_subparsers(dest="command", metavar="<command>")
	sub.required = True

	p = sub.add_parser("kick_all", help="disconnect every connected player (EGS disconnectPlayer), print who was kicked")
	p.set_defaults(func=cmd_kick_all)

	p = sub.add_parser("stop_egs", help="stop the EGS (control command stopService)")
	p.set_defaults(func=cmd_stop_egs)

	p = sub.add_parser("broadcast", help="broadcast the shutdown message to the players; "
		"the last line of the output is the delay in seconds to wait (live: 60, dev: 6)")
	p.add_argument("variant", choices=sorted(BROADCAST), help="live: repeat=11 every=60; dev: during=60 every=5")
	p.add_argument("message", nargs="*", help="message to send instead of the default one")
	p.set_defaults(func=cmd_broadcast)

	p = sub.add_parser("connected", help="list the connected players; exit code 0 = players connected, 1 = none")
	p.add_argument("--raw", action="store_true", help="names only, space-separated, exit code always 0")
	p.set_defaults(func=cmd_connected)

	p = sub.add_parser("get", help="send a command to the EGS and print its result without its first line "
		"(getfromshard.php); nothing printed if the AS does not answer")
	p.add_argument("words", nargs=argparse.REMAINDER, help="EGS command and its arguments, joined with spaces")
	p.set_defaults(func=cmd_get)

	p = sub.add_parser("send", help="send a command to the EGS without waiting for its result (sendtoshard.php)")
	p.add_argument("words", nargs=argparse.REMAINDER, help="EGS command and its arguments, joined with spaces")
	p.set_defaults(func=cmd_send)

	args = parser.parse_args(argv)
	return args.func(args)


if __name__ == "__main__":
	sys.exit(main())
