# Target infos sent to the web apps

`CCharacter::getTargetInfos()` (`entities_game_service/player_manager/character.cpp`) describes the target of a player in one string of fields separated by `|`. It is sent:

- in the URL of the web apps opened by the EGS (`CCharacter::sendUrl()`): `&target_infos=...`, or in place of `$(target)` when the URL holds a `$(...)` marker;
- by the EGS command `getTarget <uid>`.

Without a target, the string is `?`.

## Fields

| Index | NPC (`n`), creature (`c`) | Player (`p`) | Forage source (`s`) |
|---|---|---|---|
| 0 | entity id | entity id | entity id |
| 1 | `n` or `c` | `p` | `s` |
| 2 | name (`PET#<slot>:<pets>` for a pet of the player) | name | distance |
| 3 | distance | `g` if same guild, else `0` | x |
| 4 | x | `t` if same team, else `0` | y |
| 5 | y | distance | material sheet |
| 6 | z | x | quantity |
| 7 | heading | y | quality |
| 8 | cell | z | max quality |
| 9 | sheet | heading | time to live |
| 10 | race | cell | `1` if prospected, else `0` |
| 11 | gender | sheet | |
| 12 | title (NPC only, empty for a creature) | race | |
| 13 | name of the rider | gender | |

## Title of an NPC

The primitives hold the title in the name of the bot, after a `$`: `Xaribus Pytis$gn_kami_sentinel$`. The title sent is all that follows the first `$`, so it ends with a `$` when the primitive does (`gn_kami_sentinel$`).

`CAIAliasTranslator` (`mission_manager/ai_alias_translator.*`) keeps two tables:

- alias to name (`_BotIdsToNames`, read by `getNPCNameFromAlias()`): the full name of the primitive, title included. A caller that wants the name alone cuts it at the first `$`;
- name to aliases (`_BotNamesToIds`): the key is the lowercased name, without the title.

The names sent to the IOS (`sendAliasToIOS()`) have no title.
