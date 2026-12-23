# Expressions, links and database

Read [README.md](README.md) first.

## Expressions

Used by `<link expr>`, `cond`, the `value` of the handler `set`, `value_from_code`, `runExpr`.

| Form | Meaning |
|---|---|
| `12`, `1.5`, `true`, `'text'` | Literals. Strings in **simple quotes**, with the escapes of C. |
| `@UI:SAVE:X` | Value of a database entry; of a branch: 0, but the link watches it. |
| `@A:B[C:D]` | Indirection: the value of `C:D` is appended to `A:B`. |
| `fct(expr, expr)` | A function. There is no operator: `add(1,2)`, `not(eq(@UI:X,3))`. |
| `lua:code` | The result of a Lua expression. In a link, nothing is watched: use `depends`. |

An expression that fails (unknown function, wrong type) logs a warning and gives nothing.

## Links

```xml
<link expr="gt(@UI:VARIABLES:MY_COUNT,0)" target="content:list:active" />
<link expr="@UI:SAVE:MY_WINDOW:TAB" target="content:bar:value,content:text:x" />
<link expr="depends(@UI:VARIABLES:MY_COUNT)" action="lua" params="myWindow:refresh()" />
```

Evaluated again each time an entry named in `expr` changes. `target`: `element:property`, several with commas, relative to the group that holds the link, else a full id; the property is a Lua property of [elements.md](elements.md). `@PATH` as a target writes a database entry. `action`, `params`, `cond`: a handler run at each change. A link must come **after** its targets in the file.

## Database

| Branch | Content |
|---|---|
| `SERVER:` | Written by the server only. |
| `LOCAL:` | Written by the client code and the server only (except `LOCAL:R2`). |
| `UI:SAVE:` | Saved with the interface of the player. |
| `UI:VARIABLES:`, `UI:TEMP:` | Free, lost at the end of the session. |

Declare an entry with `<variable entry="UI:SAVE:MY_WINDOW:TAB" type="sint32" value="0"/>`. Types: `sint64`, `sint32`, `float`/`double`, `bool`, `rgba`, `hotspot`. The saved value replaces the default at login.

## Functions

| Function | Result |
|---|---|
| `add(a, b)`, `sub(a, b)`, `mul(a, b)`, `div(a, b)`, `mod(a, b)`, `abs(a)` | Numbers, at most two arguments: `add(a, add(b, c))` for three. `div`, `mod` and `abs` give a double. |
| `min(a, b, ...)`, `max(a, b, ...)` | The smallest, the largest. |
| `eq`, `ne`, `lt`, `le`, `gt`, `ge` `(a, b)` | Two numbers, or two strings. |
| `and(a, ...)`, `or(a, ...)`, `not(a)` | Booleans. All the arguments are evaluated. |
| `ifthenelse(cond, a, b)` | `b` can be left out: false. |
| `switch(n, a0, a1, ...)` | The argument number `n`, from 0. Out of range: fails. |
| `str(a, ...)` | Text of the arguments, joined. |
| `int(a)`, `identity(a)` | Conversion to an integer; the value itself. |
| `depends(@A, @B, ...)` | 0: only to watch the entries. |
| `getprop('ui:interface:win:x')` | A property of an element. |
| `oldvalue(@A)` | Previous value of an entry. |
| `dbcount('A:B$:C')` | Number of entries `A:B0:C`, `A:B1:C`... until one is missing or 0. |
| `getbit(value, bit)`, `band`, `bor`, `bxor`, `bnot`, `shl`, `shr`, `sal`, `sar` | Bits. |
| `extSign8To64(a)`, `extSign11To64(a)` | Sign extension. |
| `makeRGB(r, g, b, a)`, `intToColor(n)`, `getRed`, `getGreen`, `getBlue`, `getAlpha` `(color)` | Colours. `a` can be left out. |
| `ilinear(t, from, to)` | `from + t * (to - from)`. |
| `rand()`, `rand(min, max)` | Random number. |
| `secondsToTimeString(s)`, `secondsToTimeStringShort(s)` | Duration as a text. |
| `localize('uiKey')` | Translation. |
| `isFinalVersion()` | |
| `lua('code')` | Same as `lua:code`. |

## Functions of the client

### action_handler_phrase.cpp

| Function | Arguments | Note from the code |
|---|---|---|
| `getSPhraseName` | 0 | Get the UC name of a phraseId |
| `isPhraseMenuNotExecuting` |  |  |

### bot_chat_page_trade.cpp

| Function | Arguments | Note from the code |
|---|---|---|
| `getBonusOnResale` | 2 |  |
| `getPriceWithFame` | 2 |  |

### group_skills.cpp

| Function | Arguments | Note from the code |
|---|---|---|
| `getSkillBaseText` | 2 | Get the skill buf text |

### interface_expr_user_fct_game.cpp

| Function | Arguments | Note from the code |
|---|---|---|
| `cansit` |  |  |
| `getAnimalInventoryStateText` | 1 | <getAnimalInventoryStateText> Expecting 1 args. |
| `getBotChatBuyFilter` | 2 | <getBotChatBuyFilter> requires 2 arg |
| `getBotChatBuyFilterMPIcon` | 1 | <getBotChatBuyFilterMPIcon> requires 1 arg |
| `getBotChatBuyFilterMPText` | 1 | <getBotChatBuyFilterMPText> requires 1 arg |
| `getBotChatItemSheetForItemType` | 1 | <getBotChatItemSheetForItemType> requires 1 arg |
| `getChatWin` | 1 | <getChatWin> Expecting 1 args. |
| `getClientActionTypeColor` | 1 | Get the ryzom action color by its Enum |
| `getClientActionTypeText` | 1 | Get the ryzom action Text by its Enum |
| `getCompassText` | 1 | Get the compass text by its id |
| `getDateText` | 1 | Get the ryzom date by its ryzom day |
| `getDifficultyText` | 1 |  |
| `getEquipmentSlot` | 1 | <getEquipmentSlot> Expecting 1 args. |
| `getFactionIndex` | 1 | <getFactionIndex> Expecting 1 args. |
| `getInventorySlot` | 1 | <getInventorySlot> Expecting 1 args. |
| `getKey` | 2 or more | <getKey> Expecting 2 or 3 args. |
| `getLightLevel` | 0 | <getLightLevel> Expecting 0 args. |
| `getMissionSmallIcon` | 1 |  |
| `getOutpostBuildingDesc` | 1 | <getOutpostBuildingDesc> requires 1 arg (int=sheet) |
| `getOutpostBuildingName` | 1 | <getOutpostBuildingName> requires 1 arg (int=sheet) |
| `getOutpostDesc` | 1 | <getOutpostName> requires 1 arg (int=sheet) |
| `getOutpostName` | 1 | <getOutpostName> requires 1 arg (int=sheet) |
| `getOutpostPeriod` | 5 | <getOutpostPeriod> requires 5 arg |
| `getPactText` | 1 | Get the compass text by its id |
| `getRoleId` | 1 | <getRoleId> Expecting 1 args. |
| `getSmoothServerTick` | 1 | convert a serverTick in smoothServerTick |
| `getSquadCost` | 1 | <getSquadCost> requires 1 arg (int=sheet) |
| `getSquadDesc` | 1 | <getSquadDesc> requires 1 arg (int=sheet) |
| `getSquadName` | 1 | <getSquadName> requires 1 arg (int=sheet) |
| `getVSIndex` | 2 | <getVSIndex> Expecting 2 args. |
| `getVirtualDesktop` | 0 | <getVirtualDesktop> Expecting 0 args. |
| `is2HandItem` | 1 | true if the sheetId define a 2Hand item |
| `isAnimalStatusAlive` | 1 | <isAnimalStatusAlive> Expecting 1 args. |
| `isAnimalStatusDead` | 1 | <isAnimalStatusDead> Expecting 1 args. |
| `isAnimalStatusInBag` | 1 | <isAnimalStatusInStable> Expecting 1 args. |
| `isAnimalStatusInStable` | 1 | <isAnimalStatusInStable> Expecting 1 args. |
| `isAnimalStatusPresent` | 1 | <isAnimalStatusPresent> Expecting 1 args. |
| `isCareerActive` | 1 | <isCareerActive> Expecting 1 args. |
| `isCharSelSlotEmpty` | 1 | Get for the character selection if the specified slot is empty or not |
| `isCharSelSlotHasEditSession` | 1 | Get for the character selection if the specified character is in a ring session or not |
| `isCharSelSlotInRingSession` | 1 | Get for the character selection if the specified character is in a ring session or not |
| `isCtrlLaunchModalMacro` | 0 | <isCtrlLaunchModalMacro> Expecting 0 args. |
| `isDBInitInProgress` |  |  |
| `isOpen` | 1 | test if an interface element is open (uses its id) |
| `isPeopleActive` | 1 | <isPeopleActive> Expecting 1 args. |
| `isQuitBrick` | 1 | <isQuitBrick> requires 1 arg |
| `isSkillAtMax` | 2 | <getAnimalInventoryStateText> Expecting 2 args. |
| `isUserEntityDead` | 0 | <isUserEntityDead> Expecting 0 args. |
| `strToIntFlag` | 1 | <strToIntFlag> Expecting 1 args. |

### interface_expr_user_fct_items.cpp

| Function | Arguments | Note from the code |
|---|---|---|
| `canAfford` | 5 | Test if player can afford an item |
| `copySheet` | 2 | param 0 = pointer on a sheet, param 1 = pointer on dest sheet. |
| `getArmoursWeight` |  |  |
| `getBranchSheetCategory` | 3 | "getBranchSheetCategory() : return the types of items that are contained in a branch (with the enum CDBCtrlSheet::TSheetCategory |
| `getBulkStr` | 2 | return bulk/bulkmax |
| `getChestMaxBulk` | 2 | <getChestMaxBulk> 2 arguments expected : (dbPath, chest) |
| `getDraggedSheet` |  | Get ptr object on the current dragged sheet |
| `getGuildInvSlotCounts` | 3 | <getInvSlotCounts> 3 argument expected : (dbPath, init, count) |
| `getInvSlotCounts` | 1 | <getInvSlotCounts> 1 argument expected : (dbPath) |
| `getItemBranchsWeight` | 3 | <getItemBranchsWeight> 3 arguments expected : (dbBranchPath, startBranchIndex, numBranch) |
| `getItemTranslatedName` | 1 |  |
| `getItemsBulk` | 3 | <getItemBulk> 3 arguments expected : (dbPath, startItemIndex, numItems) |
| `getItemsWeight` | 3 | getItemsWeight(basePath)" : Get the sum of all item weight in the given db path. |
| `getJewelryWeight` |  |  |
| `getMenuItemSheet` |  | Get ptr object on the last sheet that trigerred menu. |
| `getSeedsWeight` |  |  |
| `getSelectedItemPrice` |  | Get the price of the current selected item (should come from bot inventory) |
| `getSelectedSheet` |  | Get ptr object on the current selected sheet |
| `getSelectionGroupIdFromName` | 1 | get the id of a selection group from its name |
| `getSelectionGroupNameFromId` | 1 | get the name of a selection group from its id |
| `getSheetFromId` | 1 | Get a sheet from its id in the interface |
| `getSheetID` |  | From a pointer on a sheet,  get its sheetID |
| `getSheetIndex` |  | From a pointer on a sheet, get its index in the parent sheet list |
| `getSheetName` |  | From a pointer on a sheet, or a sheet ID, get its name |
| `getSheetQuality` |  | From a pointer on a sheet, retrieve its quality |
| `getSheetQuantity` |  | From a pointer on a sheet, retrieve its quantity |
| `getSheetSelectionGroup` |  | From a pointer on a sheet, get its selection group name |
| `isAnimalTicket` |  | From a pointer on a sheet or a sheet ID, test if an item is a ticket for an animal |
| `isBrick` | 1 |  |
| `isPact` | 1 |  |
| `isPlainItem` |  | From a pointer on a sheet or a sheet ID, test if an item is a plain item (not a teleport, not a brick, not a pact) |
| `isRangeWeapon` |  | From a pointer on a sheet or a sheet ID, test if the item is a ranged weapon |
| `isRoomLeftFor` | 1 | From a sheet ID, test if there's room for it in the inventory |
| `isStackable` |  | From a pointer on a sheet or a sheet ID, tells if an item is stackable |
| `isTeleport` |  | From a pointer on a sheet or a sheet ID, test if an item is a teleport item |

### lua_ihm_ryzom.cpp

| Function | Arguments | Note from the code |
|---|---|---|
| `lua` | 1 | Allow also to call script from expression |

### macrocmd_key.cpp

| Function | Arguments | Note from the code |
|---|---|---|
| `canDeleteKey` | 1 | <canDeleteKey> requires 1 arg |
| `canEditKey` | 1 | <canEditKey> requires 1 arg |

### people_interraction.cpp

| Function | Arguments | Note from the code |
|---|---|---|
| `getNumUserChatLeft` |  | INTERFACE FUNCTIONS |
