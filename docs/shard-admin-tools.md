# Shard admin tools (`shard_admin.py`)

`ryzom/server/tools/shard_admin.py` sends admin commands to the running
shard through its admin service (AS). It replaces the PHP tools of
`ryzom/server/www/tools/` that used `libs/admin_modules_itf.php`:

| Command | Replaces |
|---|---|
| `kick_all` | `manage_shard.php kick_them_all` |
| `stop_egs` | `manage_shard.php stopEgs` |
| `broadcast <live\|dev> [message...]` | `broadcast.php <live\|dev> [message...]` |
| `connected [--raw]` | `get_connected_players.php [raw]` |
| `get <command words...>` | `getfromshard.php <command words...>` |
| `send <command words...>` | `sendtoshard.php <command words...>` |

Not ported: `manage_shard.php` `open`, `lock`, `open players`, `stopped`,
`test`, the `server_open_status` file and the RocketChat/Zulip messages
(the open/lock state goes through the server status API of `me`).

## Requirements

Python 3, standard library only, run as the shard user. It uses `pynel`
(`nel/tools/pynel`, the Python port of `nel_message.php` and
`admin_modules_itf.php`) from the same ryzom-core checkout: the script
finds it from its real path (`/srv/shard/tools` is a link to
`ryzom/server/tools`), no `pip install` needed. It reads no configuration
file.

## Connection

Same values as the PHP: `127.0.0.1`, port `46700` (`ASWebPort` of the AS,
`cfg_creator/templates/admin_service.cfg`), socket timeout 10 s. One TCP
connection per command, as `queryShard` did. Each command is a `SCMD`
(service command) or `CCMD` (control command) message with the service
alias and the command line; the tool then waits for the `CMDR` answer
(service alias + result text).

## Commands

- `kick_all`: sends `displayPlayers` to `egs`, then
  `disconnectPlayer <user id>` to `egs` for each `Player:` line (the EGS
  saves the active character then disconnects the player), and prints
  `<Name(Shard)> has been kicked!` for each one. Exit code 0.
- `stop_egs`: sends the control command `stopService` for `egs` (`CCMD`).
  Exit code 0.
- `broadcast live [message...]`: sends
  `broadcast repeat=11 every=60 <message>` to `egs` (default message: the
  de/en/fr/es "the shard will go down in $minutes$ minutes" text of
  `broadcast.php`), then prints an empty line and `60`.
- `broadcast dev [message...]`: sends
  `broadcast during=60 every=5 <message>` (default:
  `@{F00F}The Shard will reboot soon@{FFFF}.`), then prints an empty line
  and `6`.
  Contract kept from `broadcast.php`: the LAST line of the output is the
  delay in seconds the stop script waits. Exit code 0.
- `connected`: sends `displayPlayers` to `egs` and parses the `Player:`
  lines. Players connected: prints the number and the names of the players
  with privileges (`Name(priv)`), then of the other players, exit code 0.
  None (or the AS cannot be reached): prints `No players connected!`, exit
  code 1. Contract kept from `get_connected_players.php`: the stop script
  uses the exit code. The output is plain text (the PHP printed HTML).
- `connected --raw`: names only, space-separated, exit code always 0 (the
  `raw` mode of the PHP).

- `get <command words...>`: sends the words, joined with spaces, as a
  service command to `egs` and waits for the answer. It prints the result
  exactly like `getfromshard.php`: the PHP built
  `trim("===[ Service EGS returned ]===\n" . trim(result) . "\n\n")` and
  printed it without its first two lines, i.e. the result (PHP-trimmed)
  without its first line, lines joined with `\n`, no trailing newline.
  Callers that cut fields from it (`| cut -d" " -f4`) get the same text.
  Nothing is printed when the AS does not answer. Exit code 0.
- `send <command words...>`: sends the words, joined with spaces, as a
  service command to `egs` and closes the connection without waiting for
  the answer (`queryShard(..., '', false)`: `$waitCallback = false`), like
  `sendtoshard.php`. Prints nothing. Exit code 0.

Errors (AS not reachable, no answer) are printed on stderr and do not
change the exit codes above, as in the PHP (its calls were silenced with
`@`); pynel itself prints `Can't connect to the callback server ...` on
stdout.

## EGS ark commands for missions and web tools

The EGS commands used by the ark/web tools through `get` and `send` are
defined with `NLMISC_COMMAND` in
`ryzom/server/src/entities_game_service/mission_manager/missions_commands.cpp`.

- `resetInventory <uid> <inventory>`: deletes every item of an inventory of
  an online character (the character must be entered). `<inventory>` is a
  text name and only `bag`, `pet_animal1` .. `pet_animal7` and
  `player_room` are accepted; any other name (equipment, hotbar, handling,
  temporary, guild, unknown) prints `ERR: Invalid inventory`. The command
  closes the exchange of the character, unlocks the locked items, then
  deletes every item but the pet tickets. Worn and held items of the bag are taken off first
  (equipment and hotbar are views of the bag). Prints `OK`, or
  `ERR: Inventory not found` when the inventory does not exist (for
  example a character without a room). Pet tickets
  (`PET_ANIMAL_TICKET` family) are kept: a pet keeps a pointer on its
  ticket.
