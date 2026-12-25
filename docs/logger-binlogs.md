# What the game binlogs hold

The logger service (LGS) writes the events sent by the EGS and the IOS in `.binlog` files. How to read them (`loadLogs`, `queryLogs`, the query language): `ryzom/server/src/logger_service/README.md`. This page says what is in them. They have nothing to do with the binary logs of MariaDB.

[MEASURED] by reading the code (2026-12-23); no real `.binlog` file was read.

## Events really logged

Every event has a date; the entries that open and close a context do not (stored as 0 and ~0).

| Topic | Events | Content |
|---|---|---|
| Connections | `Player_Connect`, `Player_Disconnect` | user id, address of the client; crash or not at the disconnection |
| Characters | `Character_Create`, `_Delete`, `_Select`, `_LevelUp`, `_UpdateSP`, `_LearnPhrase`, `_AddKnownBrick`, `_RemoveKnownBrick` | user id, character and name (create, delete, select); skill and level; old and new SP; phrase; brick |
| Items | `Item_Create`, `_Delete`, `_Move`, `_PutInSaleStore`, `_RemoveFromSaleStore`, `_ExchangeWithChar`, `_ExchangeWithNPC`, `_FailedAddBoughtItem` | character; item id, except for the two exchange events, which hold only the two parties; sheet, stack size and quality (create, delete); source and destination inventory (move) |
| Chat | `Chat_Chat`, `Chat_Tell` | sender, recipients and the text IN CLEAR, private messages included |
| Client admin commands | `Command_Exec`, `Command_ExecOnTarget` | command, arguments, target. Commands open to the players (`teamInvite`, `guildInvite`, ...) are in it too, not only the GM ones |
| Outposts | `Outpost_Challenge`, `Outpost_BuyOption` | outpost, guilds, option |
| Ring | `Ring_EnterSession`, `Ring_LeaveSession` | character, session id |

The item events are tied to a context that names the character and the reason (`TLogContext_Item_*`): craft, forage, quarter or loot, mission, buy, sell, exchange, destroy, GM command, ... The character events have theirs (`TLogContext_Character_*`), the client admin commands too (`TLogContext_Command_ExecCtx`). The query option `full_context` extracts all the logs of the same context.

## Not logged

- `Item_Money` (dappers), `Item_UpdateQuantity` (stack size changes) and `Command_TPOutsideNewbieland`: defined, but their calls in the EGS are commented out.
- `Character_XPGain`: only a commented out call is left, the event has no definition any more.
- `Outpost_ChallengeWin` and `Outpost_ChallengeLost`: defined, never called.
- An item event raised without a character context: it is dropped (`TLogNoContext_Item` marks the places where this is expected).
- The client admin commands forwarded to another service, and those that do not take the entity id (`AddEId` false in `AdminCommandsInit`, e.g. `motd`, `broadcast`).

## Retention

The LGS deletes only its `minutely_*` files:

- while it runs, every hour, after it has written the `hourly_*` file from the logs in memory;
- when a client registers and no other is connected (its log definitions replace the current ones), after it has written the `hourly_*` file in the same way (`registerClient`);
- at startup, after it has rebuilt an `hourly_*` file from the `minutely_*` files left by a crash or a kill (`consolidatePreviousFiles`): each file is loaded in its own storage, in the order of the dates of their names, and merged with the others (`CLogStorage::mergeLogs`).

It never deletes an `hourly_*.binlog`: without a purge outside the service, the client addresses and the private messages are kept forever.
