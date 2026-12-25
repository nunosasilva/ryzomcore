# `<api>`, links and texts of the players

A window that shows data of [ryzom-openapi](https://api.ryzom.com) without a script: the XML names the address and the fields. Everything here is in `ryzom_api.xml`, read before the windows that use it.

```xml
<api endpoint="/api/v1/profile" save="/app/v1/profile" params="player=#player" autostart="1" links="loaded > view.show; saved > form.hide">
	<group type="vbox" id="page">
		<view type="text" id="message" multi_line="true" api="status" />
		<view type="text" id="name" api="fullname|player" api_wait="10" />
		<instance template="edit_box_widget" id="fullname" api="fullname" prompt="" />
		<ctrl style="text_button_16" id="save" hardtext="uiSaveUI" links="click > api.save" />
	</group>
</api>
```

The tag is transparent: its children are those of the group around it. One `<api>` may hold another one, for a second address.

## `<api>`

| Attribute | Value |
|---|---|
| `endpoint`, `save` | address to read, address to save. It starts with `/`: only the server of the API is called, any other address is refused |
| `params` | parameters of the reading, `name=value\|name=value`; an empty value is not sent |
| `autostart` | `1`: read when the group appears on the screen |
| `links` | [links](#links) of the answers |

- **Reading**: at each opening, one call. The last answer of each address is kept until the client is closed and shown at once; the call then sends its `version` in `known`, and the API answers `{"same": true}` when nothing has changed.
- **Before the first answer**, the elements with `api_wait` show their signs, the others are hidden.
- **When the reading fails**, what is known stays on the screen, with the error in `status`.
- **When the player opens something else**, the reading that waits is not sent any more; an answer that arrives too late is ignored. The answer of a reading never replaces what was typed in an edit box.
- **Saving**: all the edit boxes of the block, in one call. The answer is the new data. When it is refused, what was typed stays in the form.

## On the elements inside

| Attribute | Value |
|---|---|
| `api` | field of the answer that goes in the text, the picture, the edit box or the HTML block. `api="a\|b"`: the first one that is not empty. `api="status"`: the error. An element without any value is hidden, except an edit box |
| `api_format` | `bbcode` on a `html` group; else the name of a Lua function, `Object:method` or `function`, called with `(value, answer)`: it returns the text to show. The one of `status` gets the text and the problem |
| `api_wait` | what is shown before the first answer: a number of signs that nobody can read (letters of the Tifinagh, which the font of the client has), or for a `bitmap` a picture, name or web address, which also stays when the one of the answer cannot be downloaded |

A picture must have an `http(s)` address in the answer: another value would be the name of a file of the client. It keeps its proportions (`keep_ratio`). A parameter of the call that is a field too, as `player`, is shown at once.

## Links

`links="click > view.hide; click > form.show"`, on any element: `trigger > target.call`, run in their order, then what the element runs itself (`onclick_l`...).

- Triggers of an element: `click`; `enter`, `change` on an edit box.
- Triggers of `<api>`: `waiting` (nothing is known yet), `loaded`, `saved`, `error`, `missing` (an error, and nothing to show).
- Calls: `show`, `hide` on the `id` of an element; `load`, `save` on `api`, the block around the element. `load` also gives back to the edit boxes what they had before.
- The target is looked for in the group of the element, then in the ones around it. `box:id` when several elements have the same `id`.

A wrong link gives a line in the log and is left out.

## From Lua

| Call | What it does |
|---|---|
| `ApiBinding:setParams(path, { player = name })` | other parameters for a block. What was shown and typed is lost, the block is read again when it is drawn |
| `ApiBinding:prepare(path)` | reads the blocks of this group before they are on the screen |
| `ApiBinding:refresh(path)` | writes again the elements of this group, without any call: for an `api_format` that reads the game |
| `RyzomApi:get(path, params, callback)` | one call, without `<api>`. Returns the call |
| `RyzomApi:cancel(call)` | the call is not sent, unless it already was |
| `RyzomApi:post(path, data, callback)` | sends a table of texts |
| `BBCode:toPage(text)`, `BBCode:toHtml(text)` | HTML of a whole text of a player, of a piece of it |

`path` is the id of the group that is the first child of `<api>`.

`callback(answer, problem)`: `answer` is `nil` when the call failed; `problem` is then the error of the API (`status`, `title`, `detail`, `field`, `reason`), or only `{ reason = "timeout" }` (15 seconds), `{ reason = "unreadable" }`.

The calls are made one after the other by a hidden page (`ui:interface:ryzom_api:html`), one start at each server tick. The client identifies its character as it does for the web pages of a trusted domain; how the API checks it is written in ryzom-openapi, `docs/ingame-auth.md`. The data of a `post` is JSON in base64, because the client decodes twice the entities of a form.

## Text of a player

Never give a text of a player to a trusted page. Two protections, both needed:

1. `BBCode` escapes the whole text, then only its own list of tags writes HTML, from fixed models whose values are checked.
2. `<group type="html" trusted="false" link_target="ui:interface:webig:content:html">` ([elements.md](elements.md#html)): the page runs no Lua and no action handler, uses no template, and its links do not carry the identity of the player.

Tags: `b i u s p pre code noparse color size center list table quote spoiler lang url profile h1` to `h6`. The ones that need the web server (`img mail page forum topic post wiki time date`) show their text only. Only the links to `https://app.ryzom.com` can be clicked, another address is written as text.

Languages of `toPage`: `[fr]` starts a part in French, up to the next language (`en fr de es ru`). What is before the first one is always shown, then one language: the one of the client, else English, else the first one with a text.

A text made to freeze the client (more than 30 levels, 2000 elements) is shown as it was typed beyond the limits.

## Emojis

`:alien:` or 👽 is drawn as the chat of the player draws it (picture, font or text):

- in `<group type="emoji_text">` ([elements.md](elements.md#emoji_text)) and in the bbCode, except in a link and in a block of code. A `<view type="text">` and an edit box show the text as it is;
- `<instance template="emoji_button" field="..."/>` opens the picker for an edit box;
- `save` sends `:alien:` for a 👽 typed: the tables of the web apps refuse the characters of four bytes. An emoji made of several ones is cut in pieces, and a piece that is no emoji alone (the hair of 👨‍🦲, the letters of the flag of England) stays as a character, so the API refuses the text. The picker writes names, it never has this problem.

`getEmoji(name)` and `emojisToNames(text, all)`: [lua.md](lua.md).

## Code and tests

- `api_parser.cpp`: two modules of the XML parser. `<api>` calls `ApiBinding:openBlock` and `closeBlock`; the attributes `api` and `links` call `addElement`, which answers the attributes to change. A module of the stage `EachChild` is given each child of a group before it is parsed.
- `api_binding.lua`, `ui_links.lua`, `ryzom_api.lua`, `bbcode.lua`.
- `ryzom/client/tests/lua/`: `api_binding_test.lua`, `ryzom_api_test.lua`, `bbcode_test.lua`, `profile_test.lua`, `json_test.lua`. Run them from any folder with `lua ryzom/client/tests/lua/<name>`; `fake_interface.lua` reads the real XML files.

## Limits

- The attributes are read with the XML: a change of `api`, `links` or `api_wait` needs a restart. `/luaReload` is enough for the Lua.
- `api` and `links` are not read on the root of a template that Lua creates (`createGroupInstance`); they are on what it holds.
- A `view` cannot be clicked: put `links` on a group around it.
- An `<api>` that holds no group is known by the group around it: only one of this kind in a group.
- The answers are kept in memory only: after a start of the client, the first opening waits for the API.
- One call at a time: several `<api>` in a window are read one after the other.
