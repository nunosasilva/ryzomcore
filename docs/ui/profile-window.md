# The profile of a player

A native window, without any web page: `profile.xml` and `profile.lua`. It reads and saves through ryzom-openapi (`docs/profile.md` there: addresses, fields, errors). It is also the model of a window made of [boxes](boxes.md) and [`<api>`](api.md).

| Where | Who | What |
|---|---|---|
| tab "Info" of the identity window (`info_player.xml`) | the player connected | his profile, that he can change |
| window `ui:interface:profile_player` | any player, from the friend list or the target window | read only, one window used again for each player |

Both are the template `profile`: `player` (empty: the one connected), `own` (the feathers of the name and of the title), `title` (function that writes the title), `on_title` (what a click on it runs).

## What it does

- **Opening**: `show_hide profile|pname=<name>|ptype=1`, the call that already opened the web page, now runs `Profile:open(name)`; asked again for the same player, it closes the window. The other types (NPC) and `web=1` still open the web page.
- **Reading**: at each opening, one call for the profile and one for the note. A profile that was already read is shown at once. The profile of the player connected is read when the identity window opens, before the tab is clicked (`ApiBinding:prepare` in the `proc` of `info_player.xml`), and not while the game loads: the client opens and closes this window itself then.
- **Before the answer**: the name is known; the title and the biography are signs; the default avatar is in the place of the picture. The note and the lines (birthday, parents, married with, children) are hidden, and stay so without a value.
- **Title**: the game knows the one of the player connected before the API does. `UI:VARIABLES:PLAYER_TITLE` changes each time that the game gives his title a new text; a `<link>` on it writes the title again (`Profile:getOwnTitle`). For another player, the client translates `title_id` (`getTitleName`), and the text of the API is used when it does not know it.
- **Changing**: the feather of the name shows the form, with an emoji button for each text. The one of the title opens the catalog of titles.
- **Note**: what the player connected wrote about this one in app_notes. Private, read only.
- **Rewards**: a button for the groups `DEV SGM GM SEM EM EG` opens the web page, which checks the rights again.
- **Biography**: bbCode of a player in a page that is never trusted. Its links open in the web window.

The texts are the keys `uiProfile*`, kept on the translation site, not in this repository.

## Limits

- One window for the other players: no two profiles side by side.
- The avatar is downloaded from the address that its player typed: the host of the picture sees the IP address of who looks at it.
- The achievements of the web page are not there.
- A mod that has its own `widgets.xml` (SyUI) needs the styles of a page and `emoji_button` in it: without them the profile is not shown.
- The very first time, before the default avatar was ever downloaded, a missing picture is still the red cross.

## Tests

`lua ryzom/client/tests/lua/profile_test.lua`: the real XML and Lua, with the answers of the API played by the test.
