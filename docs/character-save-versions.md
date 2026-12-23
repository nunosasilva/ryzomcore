# Character save versions

A character save holds a `VERSION` number. When the EGS loads a save, `CCharacterVersionAdapter::adaptCharacterFromVersion` (`ryzom/server/src/entities_game_service/player_manager/character_version_adapter.cpp`) runs every `adaptToVersionN` step above that number, in order. The next save is written with `currentVersionNumber()`, so each step runs once per character. It is called by the `PERSISTENT_POST_APPLY` of `CCharacter` (`persistent_player_data.cpp`).

To add a step: declare and write `adaptToVersionN`, add its `case` (no `break`), its line in the version history, and raise `currentVersionNumber()`.

## Version 30: old web app urls of the items

`http(s)://atys.ryzom.com/start/<app>.php` becomes `https://app.ryzom.com/<app>/index.php` in the custom text of the items; the query is kept, any other url is left as it is. It covers every inventory of the character (`INVENTORIES::NUM_INVENTORY`: bag, pets, equipment...) and the player room.

Not covered, as they are not inventories of the character: the guild chests and the items on sale in the shops.
