# Lua in the interface

Read [README.md](README.md) first.

## Files

`<lua file="my_window.lua"/>` runs the file during the second pass of the parser, in the order of the document. An error in a file of the client is fatal (`nlerror`): the client does not start (one in an add-on is only logged, see below). Put the functions in a global table named after the window:

```lua
if MyWindow == nil then
	MyWindow = {}
end

function MyWindow:onActive()
	getUI("ui:interface:my_window:content:label").hardtext = "uiMyWindowText"
end

-- VERSION --
RYZOM_MY_WINDOW_VERSION = 335
```

The number of the `-- VERSION --` block is compared with the one in `check_lua_versions.lua`, for the files listed there.

## Files of an add-on

A Lua file cannot open or write files itself (there is no `io` in a released client). While the in-game interface loads, each Lua file that the .xml of an add-on in `uiaddon/<name>/` loads gets a storage as its `...`:

```lua
local storage = ...
if not storage then return end -- a client from before this

local text, err = storage.read("state.json")
if text == nil and err == nil then
	-- no such file yet
	text = "{}"
	local ok, why = storage.write("state.json", text)
	if not ok then displaySystemInfo(why, "SYS") end
elseif err then
	-- the file is there but cannot be read: do not write over it
	displaySystemInfo(err, "SYS")
end
```

The files lie in `uiaddon/<name>/saved/`, from which the client itself loads no Lua, no interface file and no picture. The functions raise no error, they return `nil` and a message.

| Function | Result |
|---|---|
| `storage.read(name)` | The text, `nil` without a message when there is no such file. |
| `storage.write(name, text)` | True. Replaces the whole file, in one step. |
| `storage.remove(name)` | True, also when there is no such file. |
| `storage.list()` | A table of the names. |
| `storage.path()` | The path of `saved/`, to show it to the player. |

- Names: a-z, 0-9, `_` and `-`, starting with a letter or digit, up to 64 characters, then `.txt` or `.json`; capitals become small. Names of Windows devices (`con`, `nul`, ...) are refused. Texts are UTF-8 without zero bytes, a byte order mark is left out when reading, up to 8 MB each, 32 MB and 50 files for an add-on.
- A client from before this has no storage: an add-on that shall run there too tests `storage` for `nil`.
- The Lua file must lie in the folder of the .xml or below it, and the `<lua>` not in a template. An .xml directly in `uiaddon/`, in `user/` or in a .bnp gets a storage whose functions all fail.
- A Lua file that is loaded again with `/loadui` or `/luaReload` (needs `AllowDebugLua`) gets a storage whose functions all fail. It gets a new one when the interface is loaded again, at the next login or after a change of the character.
- A Lua file that is closed, empty, not readable or on a network path (`//host/...`) is skipped with a warning, also one that is missing or ends with an error if the .xml or the Lua file lies below `uiaddon/`, or in a template or a text that a script had parsed. An error in a script of the client itself still ends it, also when it needs what a replaced file no longer defines. Lua files are text: precompiled ones (`luac`, `string.dump`) are refused like a file with an error.

## Elements

| Code | Result |
|---|---|
| `getUI("ui:interface:win:content")` | The element, `nil` when it does not exist (with a second argument `false`: no message). |
| `getUICaller()` | The element whose handler runs this code. |
| `group.child` | The child with this id. `group["my-id"]` for other characters. |
| `elem.parent` | The parent. |
| `elem.prop`, `elem.prop = v` | A Lua property of [elements.md](elements.md). Reading an unknown one gives `nil`, **writing** it is an error. A child whose id is a property name is hidden by the property: use `group:find("id")`. |
| `elem.isNil` | True when the element was deleted: test it on a kept reference. |
| `group.Env` | A Lua table attached to the group, for your own values. |
| `group:find("id")` | A direct child (view, then ctrl, then group), even when its id is a property name. |

## Creating elements at runtime

Only from a template with `keep="true"`. The parameter table takes **strings only**, keys and values: a number is accepted by Lua's `isString`, a boolean is dropped with a warning.

```lua
-- a line in a list
local list = getUI("ui:interface:my_window:content:list")
local line = createGroupInstance("my_line", list.id, { id = "line_1", text = "Hello" })
if line ~= nil then list:addChild(line) end

-- in a normal group: group:addGroup(line)

-- a whole window: no <tree> needed, shown at once
local win = createRootGroupInstance("webig_browser", "my_browser", { w = "480", h = "400" })
```

- `createGroupInstance(template, parentId, params)` returns a group that is **not attached**: add it with `list:addChild` or `group:addGroup`. The template must hold a group.
- `createUIElement` does the same for a template whose root is a ctrl.
- `parseInterfaceFromString(xml)` parses a whole `<interface_config>` text. Returns true or false.
- Remove: `list:delChild(line)`, `list:clear()`, `group:delGroup(elem)`, `deleteUI(elem)`.

## Events

| Code | Effect |
|---|---|
| `setOnDraw(group, "code")` | Runs the code each time the group is drawn, so at each frame while it is visible: keep it light. `""` stops it. |
| `addOnDbChange(group, "PATH1,PATH2", "code")` | Runs the code when a value changes. `removeOnDbChange(group, "PATH1,PATH2")` stops it. |
| `<link expr="depends(@UI:VARIABLES:PLAYER_TITLE)" action="lua" params="..."/>` | In the XML: runs the code when the title of the player connected changes. |
| `runAH(elem, "handler", "params")` | An [action handler](action-handlers.md). |
| `runExpr("expr")`, `runFct("name", args...)` | An [expression](expressions.md), a function of the expressions. |

## Database

`getDbProp("UI:...")` returns a number, 0 when the entry does not exist. `setDbProp("UI:...", number)`; an unknown entry is only logged, `SERVER:` and `LOCAL:` raise an error (except `LOCAL:R2`). `addDbProp(path, default)` creates an entry, `delDbProp(path)` removes it. `getDefine("name")` gives a `%define`. A `UI:SAVE:...` entry declared in XML by `<variable>` is saved with the interface of the player.

## Texts

`i18n.get("uiKey")` translates. `messageBox("text")`, `validMessageBox("text", "ahOk", "paramsOk", "ahCancel", "paramsCancel", "ui:interface")` (six arguments, the last one is the root of the interface), `displaySystemInfo("text", "SYS")`. The strings are UTF-8; the `ucstring` type and the `uc_*` properties are only for old code.

## Libraries

`RyzomApi`, `ApiBinding`, `BBCode`: the calls to ryzom-openapi and the texts of the players, see [api.md](api.md). `nlfile.getFilename`, `nlfile.getExtension`, `nlfile.getFilenameWithoutExtension`; `nltime.getPreciseLocalTime`, `nltime.getSecondsSince1970`, `nltime.getLocalTime`; `CRGBA(r, g, b, a)`, `CVector2f(x, y)`, `SNode()` (a node of a `tree`). `openDoc`, `launchProgram` and `shellExecute` are deliberately not available.

## JSON from the web

A script cannot open a file or a connection itself. `webGet` reads one JSON text from a trusted domain of the client (`WebIgTrustedDomains`, and the web server of the shard), for the data that change more often than the client: a list, a table of ryzom-openapi (`https://api.ryzom.com/api/v1/data`).

```lua
local ok, why = webGet("https://api.ryzom.com/api/v1/data/maps", function(text, problem)
	if text == nil then
		-- problem.reason: "network", "timeout", "status" (with problem.status), "type" or "size"
		return
	end
	local decoded, maps = pcall(Json.decode, text)
	if decoded and type(maps) == "table" then
		-- use maps
	end
end)
if not ok then displaySystemInfo(why, "SYS") end
```

- `webGet(url, callback [, options])` returns true, or `nil` and a message when the call is refused at once; it raises no error. The callback is called later, once, from the loop of the interface: `callback(text, nil)` or `callback(nil, problem)`. It is not called when the interface is loaded again meanwhile (change of character, `/loadui`).
- Only a GET, only `https://`, only the name of a trusted host: no port, no login, no `#`, and no space or character that is not ASCII (encode a value with `encodeURLParam`). A redirection is not followed: it is a "status".
- Only an answer with the status 200 and the type `application/json` is given, up to 8 MB. Anything else is not loaded and its text is not given, also the text of an error of the server.
- The text is data. It is not run (no `<lua>`, no `text/lua`) and not written to a file. Decode it with `Json.decode` under `pcall`, and check what it holds: never give it to `load`.
- No cookie is sent or kept. With `{ identity = true }` as options the address gets what a page of a trusted domain gets (`shardid`, `name`, `cid`, `authkey`...), so the server knows the character; without a character connected the call is refused. Ask for it only when the server needs it.
- Four requests run at the same time, 32 more wait, the next one is refused. A request ends after 30 seconds ("timeout").
- For the calls of ryzom-openapi as the character (`/ryzom/v1`, `/app/v1`), use `RyzomApi`, see [api.md](api.md).

## All the functions

The arguments are the ones checked by the code, when a script could find them; `(...)`: read the function. A function of `elem` type wants an element, not an id.

### Generic functions (`CLuaIHM`)

| Function | Arguments checked by the code | Note |
|---|---|---|
| `setOnDraw` | `(element, string)` |  |
| `getOnDraw` | `(element)` |  |
| `setCaptureKeyboard` | `(element)` |  |
| `resetCaptureKeyboard` | `()` |  |
| `setTopWindow` | `(element)` |  |
| `addOnDbChange` | `(element, string, string)` |  |
| `removeOnDbChange` | `(element, string)` |  |
| `getUIId` | `(element)` |  |
| `runAH` | `(element, string, string)` |  |
| `deleteUI` | `(element)` |  |
| `deleteReflectable` | `(arg1)` |  |
| `getWindowSize` | `()` |  |
| `getTextureSize` | `(string)` |  |
| `disableModalWindow` | `()` |  |
| `concatString` | `(...)` |  |
| `tableToString` | `(table)` |  |
| `getCurrentWindowUnder` | `(...)` |  |
| `runExpr` | `(string)` |  |
| `runFct` | `(...)` |  |
| `runCommand` | `(...)` | params: "command name", param1, param2 ... return true or false |
| `getPathContent` | `(...)` |  |

### Client functions (`CLuaIHMRyzom`)

| Function | Arguments checked by the code | Note |
|---|---|---|
| `getUI` | `(...)` | params: "ui:interface:...". return: CInterfaceElement*  (nil if error), an additionnal boolean parameter |
| `validMessageBox` | `(string, string, string, string, string, string)` |  |
| `getUICaller` | `(...)` |  |
| `getIndexInDB` | `(element)` |  |
| `createGroupInstance` | `(string, string, table)` | params : param 1 = template name, |
| `createRootGroupInstance` | `(string, string, table)` | params : param 1 = template name, |
| `createUIElement` | `(string, string, table)` | params : param 1 = template name, |
| `launchContextMenuInGame` | `(string)` |  |
| `parseInterfaceFromString` | `(string)` | params : intreface script |
| `updateAllLocalisedElements` | `()` |  |
| `getTimestampHuman` | `(string)` |  |
| `formatUI` | `(...)` |  |
| `formatDB` | `(...)` |  |
| `dumpUI` | `(element)` |  |
| `setKeyboardContext` | `(...)` |  |
| `breakPoint` | `(...)` |  |
| `setTextFormatTaged` | `(element, string)` |  |
| `initEmotesMenu` | `(string, string)` |  |
| `getEmotesList` | `(...)` |  |
| `hideAllWindows` | `(...)` |  |
| `hideAllNonSavableWindows` | `(...)` |  |
| `getDesktopIndex` | `(...)` |  |
| `setLuaBreakPoint` | `(string, number)` | set a breakpoint in lua external debugger (file, line) |
| `getMainPageURL` | `()` |  |
| `setNewsAtProgress` | `(...)` |  |
| `getCharSlot` | `()` |  |
| `getShardId` | `()` |  |
| `getServerSeason` | `()` | get the last season sent by the server |
| `computeCurrSeason` | `()` |  |
| `getAutoSeason` | `()` |  |
| `enableModalWindow` | `(element, string)` |  |
| `getPlayerPos` | `()` |  |
| `getGroundAtMouse` | `(...)` |  |
| `moveCam` | `(number, number, number)` |  |
| `setCamMode` | `(boolean)` |  |
| `getMousePos` | `(...)` |  |
| `getMouseDown` | `(...)` |  |
| `getMouseMiddleDown` | `(...)` |  |
| `getMouseRightDown` | `(...)` |  |
| `isShiftDown` | `(...)` |  |
| `isCtrlDown` | `(...)` |  |
| `isTabDown` | `(...)` |  |
| `getShapeIdAt` | `(number, number)` |  |
| `getPlayerFront` | `()` |  |
| `getPlayerDirection` | `()` |  |
| `getPlayerGender` | `()` |  |
| `getPlayerName` | `()` |  |
| `getPlayerTitleRaw` | `()` |  |
| `getPlayerTitle` | `()` | text of the title of the player connected; `UI:VARIABLES:PLAYER_TITLE` changes each time that it does |
| `getTitleName` | `(string, boolean)` | name of a title in the language of the client: id of the title, for a woman |
| `getEmoji` | `(string)` | character and picture of an emoji, from its name without the colons. No picture when the chat uses the font, `nil` for an unknown name or when the chat shows the names |
| `emojisToNames` | `(string, boolean)` | the emojis of a text as `:name:`; `false`: only those that have a character of four bytes |
| `getPlayerTag` | `(number)` |  |
| `getPlayerMode` | `()` |  |
| `getPlayerPrivs` | `(...)` |  |
| `getTargetPos` | `()` |  |
| `getTargetFront` | `()` |  |
| `getTargetDirection` | `()` |  |
| `getTargetGender` | `()` |  |
| `getTargetName` | `()` |  |
| `getTargetTitleRaw` | `()` |  |
| `getTargetTitle` | `()` |  |
| `getTargetTag` | `(number)` |  |
| `getTargetMode` | `()` |  |
| `moveToTarget` | `(string)` |  |
| `addSearchPathUser` | `(...)` |  |
| `displaySystemInfo` | `(string, string)` |  |
| `displayChatMessage` | `(...)` |  |
| `disableContextHelpForControl` | `(element)` |  |
| `disableContextHelp` | `()` |  |
| `setWeatherValue` | `(...)` |  |
| `getWeatherValue` | `()` |  |
| `getRyzomTime` | `()` |  |
| `getContinentSheet` | `()` |  |
| `getCompleteIslands` | `()` |  |
| `displayBubble` | `(number, string, table)` |  |
| `getIslandId` | `(string)` | TEMP |
| `getClientCfgVar` | `(string)` |  |
| `isPlayerFreeTrial` | `()` |  |
| `isPlayerNewbie` | `()` |  |
| `isInRingMode` | `()` |  |
| `isPlayerPrivilege` | `(...)` |  |
| `getUserRace` | `()` |  |
| `getSheet2idx` | `(string, number)` |  |
| `getTargetSlot` | `(...)` |  |
| `setTargetAsInterlocutor` | `(...)` |  |
| `unsetTargetAsInterlocutor` | `(...)` |  |
| `getSlotDataSetId` | `(number)` |  |
| `addShape` | `(...)` |  |
| `moveShape` | `(number, string, string, string)` |  |
| `rotateShape` | `(number, string, string, string)` |  |
| `getShapePos` | `(number)` |  |
| `getShapeScale` | `(number)` |  |
| `getShapeRot` | `(number)` |  |
| `getShapeColPos` | `(number)` |  |
| `getShapeColScale` | `(number)` |  |
| `getShapeColOrient` | `(number)` |  |
| `deleteShape` | `(number)` |  |
| `setupShape` | `(number, table)` |  |
| `removeLandMarks` | `(...)` |  |
| `addLandMark` | `(...)` |  |
| `updateUserLandMarks` | `(...)` |  |
| `delArkPoints` | `(...)` |  |
| `addRespawnPoint` | `(...)` |  |
| `centerMap` | `(...)` |  |
| `setArkPowoOptions` | `(...)` |  |
| `getActualMapZoom` | `(...)` |  |
| `setActualMapZoom` | `(...)` |  |
| `saveUserChannels` | `(...)` |  |
| `readUserChannels` | `(...)` |  |
| `getMaxDynChan` | `(...)` |  |
| `scrollElement` | `(...)` | return none (nil if error) |
| `loadTextures` | `(...)` |  |

### Typed functions (luabind)

These check the type of each argument: a missing or wrong one is a Lua error.

| Function | Signature | Note |
|---|---|---|
| `messageBox` | `(string text) -> void / string text, string masterGroup -> void / string text, string masterGroup, int caseMode -> void` |  |
| `messageBoxWithHelp` | `(string text) -> void / string text, string masterGroup -> void / string text, string masterGroup, int caseMode -> void` |  |
| `getDbProp` | `(string dbProp) -> sint32` | return 0 if not found. |
| `getDbProp64` | `(string dbProp) -> sint64` | return 0 if not found. |
| `setDbProp` | `(string dbProp, sint32 value) -> void` |  |
| `setDbProp64` | `(string dbProp, sint64 value) -> void` |  |
| `addDbProp` | `(string dbProp, sint32 value) -> void` |  |
| `delDbProp` | `(string dbProp) -> void` |  |
| `getDbRGBA` | `(string dbProp) -> string` | empty string if not found |
| `setDbRGBA` | `(string dbProp, CRGBA color) -> void` | the db prop is created if not present |
| `debugInfo` | `(string cstDbg) -> void` |  |
| `rawDebugInfo` | `(string dbg) -> void` |  |
| `dumpCallStack` | `(int startStackLevel) -> void` |  |
| `getDefine` | `(string def) -> string` |  |
| `setContextHelpText` | `(string text) -> void` |  |
| `replacePvpEffectParam` | `(string str, sint32 parameter) -> string` |  |
| `secondsSince1970ToHour` | `(sint32 seconds) -> sint32` |  |
| `pauseBGDownloader` | `() -> void` |  |
| `unpauseBGDownloader` | `() -> void` |  |
| `requestBGDownloaderPriority` | `(uint priority) -> void` |  |
| `getBGDownloaderPriority` | `() -> sint` |  |
| `loadBackground` | `(string bg) -> void` |  |
| `getPatchLastErrorMessage` | `() -> string` |  |
| `getPlayerSelectedSlot` | `() -> uint32` |  |
| `isInGame` | `() -> bool` |  |
| `isPlayerSlotNewbieLand` | `(uint32 slot) -> bool` |  |
| `renameCharacterFiles` | `(string oldName, string newName) -> bool` |  |
| `getSheetLocalizedName` | `(string sheet) -> string` |  |
| `getSheetLocalizedDesc` | `(string sheet) -> string` |  |
| `getSkillIdFromName` | `(string def) -> sint32` |  |
| `getSkillLocalizedName` | `(sint32 skillId) -> string` |  |
| `getMaxSkillValue` | `(sint32 skillId) -> sint32` |  |
| `getBaseSkillValueMaxChildren` | `(sint32 skillId) -> sint32` |  |
| `getMagicResistChance` | `(bool elementalSpell, sint32 casterSpellLvl, sint32 victimResistLvl) -> sint32` |  |
| `getDodgeParryChance` | `(sint32 attLvl, sint32 defLvl) -> sint32` |  |
| `browseNpcWebPage` | `(string htmlId, string urlIn, bool addParameters, double timeout) -> void` |  |
| `clearHtmlUndoRedo` | `(string htmlId) -> void` |  |
| `getDynString` | `(sint32 dynStringId) -> string` |  |
| `isDynStringAvailable` | `(sint32 dynStringId) -> bool` |  |
| `getSrvString` | `(sint32 stringId) -> string` |  |
| `isSrvStringAvailable` | `(sint32 stringId) -> bool` |  |
| `isFullyPatched` | `() -> bool` |  |
| `getSheetType` | `(string sheet) -> string` |  |
| `getSheetShape` | `(string sheet) -> string` |  |
| `getCharacterSheetScale` | `(string sheet) -> float` |  |
| `getSheetFamily` | `(string sheet) -> string` |  |
| `getSheetName` | `(uint32 sheetId) -> string` |  |
| `getFameIndex` | `(string factionName) -> sint32` |  |
| `getFameName` | `(sint32 fameIndex) -> string` |  |
| `getFameDBIndex` | `(sint32 fameIndex) -> sint32` | convert from the fame index |
| `getFirstTribeFameIndex` | `() -> sint32` | fame index of the 1st tribe |
| `getNbTribeFameIndex` | `() -> sint32` | number of tribe fame index (which are contiguous) |
| `getClientCfg` | `(string varName) -> string` |  |
| `sendMsgToServer` | `(string sMsg) -> void` |  |
| `sendMsgToServerPvpTag` | `(bool pvpTag) -> void` |  |
| `sendMsgToServerAutoPact` | `(bool bval) -> void` |  |
| `sendMsgToServerUseItem` | `(sint32 slot) -> void` |  |
| `isGuildQuitAvailable` | `() -> bool` |  |
| `sortGuildMembers` | `() -> void` |  |
| `getNbGuildMembers` | `() -> sint32` |  |
| `getGuildMemberName` | `(sint32 nMemberId) -> string` |  |
| `getGuildMemberGrade` | `(sint32 nMemberId) -> string` |  |
| `isR2Player` | `(string sheet) -> bool` |  |
| `getR2PlayerRace` | `(string sheet) -> string` |  |
| `isR2PlayerMale` | `(string sheet) -> bool` |  |
| `getCharacterSheetSkel` | `(string sheet, bool isMale) -> string` |  |
| `getSheetId` | `(string itemName) -> sint32` |  |
| `getCharacterSheetRegionForce` | `(string sheet) -> sint` |  |
| `getCharacterSheetRegionLevel` | `(string sheet) -> sint` |  |
| `setChar3dDBfromVPX` | `(string branch, string people, string vpa, string vpb, string vpc) -> float` |  |
| `setChar3dDBfromServerDB` | `(string branch) -> void` |  |
| `getRefHeightScale` | `(string people, string vpa) -> float` |  |
| `getRegionByAlias` | `(uint32 alias) -> string` |  |
| `getGroundZ` | `(float x, float y) -> float` |  |
| `tell` | `(string player, string msg) -> void` |  |
| `isRingAccessPointInReach` | `() -> bool` |  |
| `updateTooltipCoords` | `() -> void` |  |
| `isCtrlKeyDown` | `() -> bool` |  |
| `encodeURLUnicodeParam` | `(string text) -> string` |  |
| `encodeURLParam` | `(string text) -> string` |  |
| `encodeToHexa` | `(string text) -> string` |  |
| `decodeFromHexa` | `(string text) -> string` |  |
| `getPlayerLevel` | `() -> sint32` | get max level among player skills (magi, combat, crafting ,foraging) |
| `getPlayerVpa` | `() -> uint64` |  |
| `getPlayerVpb` | `() -> uint64` |  |
| `getPlayerVpc` | `() -> uint64` |  |
| `getPlayerVpaHex` | `() -> string` |  |
| `getPlayerVpbHex` | `() -> string` |  |
| `getPlayerVpcHex` | `() -> string` |  |
| `getTargetLevel` | `() -> sint32` | get current, precise level of the selected target, or -1 if there's no such selected target |
| `getTargetForceRegion` | `() -> sint32` | get 'force region' for current target, or -1 if there's no selected target |
| `getTargetLevelForce` | `() -> sint32` | get 'level force' for current target, or -1 if there's no selected target |
| `getTargetSheet` | `() -> string` | get the name of the target sheet (like 'zoha2old.creature') |
| `getTargetVpaHex` | `() -> string` |  |
| `getTargetVpbHex` | `() -> string` |  |
| `getTargetVpcHex` | `() -> string` |  |
| `updateVpa` | `() -> void` |  |
| `getTargetVpa` | `() -> uint64` |  |
| `getTargetVpb` | `() -> uint64` |  |
| `getTargetVpc` | `() -> uint64` |  |
| `isTargetNPC` | `() -> bool` |  |
| `isTargetPlayer` | `() -> bool` |  |
| `isTargetUser` | `() -> bool` |  |
| `isPlayerInPVPMode` | `() -> bool` |  |
| `isTargetInPVPMode` | `() -> bool` |  |
