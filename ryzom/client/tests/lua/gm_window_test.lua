-- Covers: gm_window.lua, gm_player.xml, gm_guild.xml. Run from any folder: lua ryzom/client/tests/lua/gm_window_test.lua

local folder = arg[0]:match("^(.*)/[^/]*$") or "."
local data = folder .. "/../../data/gamedev/interfaces_v3/"
dofile(folder .. "/fake_interface.lua")

------------------------------------------------------------------------------------------------------------
-- What the client gives

local texts = {
	uiGmStepOf = "%s of %s", uiGmMembersOf = "%s of %s, %s online", uiGmTimeLeft = "%s, %s left (%s)", uiGmMinutes = "min", hide_n_hype_dead = "dead",
	uiGmAsOf = "As of %s", uiGmOfflineSave = "Offline, saved %s", uiGmAskMute = "Mute %s for %s minutes?",
	uiGmAskMuteUniverse = "Mute %s in Universe for %s minutes?", uiGmAskRoot = "Root %s for %s minutes?", uiGmAskKick = "Kick %s?",
	uiGmAskRemove = "Remove %s (%s) from %s?", uiGmAskLeader = "Make %s leader of %s?", uiGmOldLeader = "%s becomes a plain member.",
	uiGuildMember = "Member", uiGuildOfficer = "Officer", uiGuildHighOfficer = "High Officer", uiFame_tribe_keepers = "Keepers",
	uiFameKami = "Kami", uiFameKaravan = "Karavan", uiFameMarauders = "Marauder"
}
function string.toUtf8(text) return text end
i18n = {
	get = function(key) return texts[key] or "{" .. key .. "}" end,
	hasTranslation = function(key) return texts[key] ~= nil end
}

local time = 100000
nltime = { getLocalTime = function() return time end }
function getTimestampHuman() return "14:05:12" end

local sent, database, actions, dynStrings = {}, {}, {}, {}
local topWindow
function sendGmRequest(window, action, subject, value, reason)
	table.insert(sent, { window = window, action = action, subject = subject, value = value, reason = reason })
	return #sent
end
function setDbProp(name, value) database[name] = value end
function runAH(_, handler, params) table.insert(actions, handler .. " " .. params) end
function runExpr(expression) return "<" .. expression .. ">" end
function setTopWindow(window) topWindow = window.id end
local onDraw = {}
function setOnDraw(window, script) onDraw[window.id] = script end
function isDynStringAvailable(id) return dynStrings[id] ~= nil end
function getDynString(id) return dynStrings[id] or "" end
function getSkillIdFromName(name) return name end
function getSkillLocalizedName(id) return "skill " .. id end
function removeShardFromName(name) return (name:gsub("%(Atys%)$", "")) end

game = {}
local shownMap
function game:animalShowTooltipMapAt(id, x, y, name) shownMap = table.concat({ id, x, y, name }, " ") end

dofile(data .. "gm_window.lua")
FakeInterface.load({ data .. "widgets.xml", data .. "gm_player.xml", data .. "gm_guild.xml" }, { "gm_player", "gm_account", "gm_search", "gm_question", "gm_guild" })

------------------------------------------------------------------------------------------------------------

local failures, checks = 0, 0
local function equal(name, value, expected)
	checks = checks + 1
	if value ~= expected then
		failures = failures + 1
		print("FAILED: " .. name .. "\n    expected: " .. tostring(expected) .. "\n    got:      " .. tostring(value))
	end
end

local PLAYER = "ui:interface:gm_player:content:page:"
local GUILD = "ui:interface:gm_guild:content:page:"
local QUESTION = "ui:interface:gm_question:content:page:"
local LONG = ("Дракон é"):rep(40)

-- The last request: its number and what the server got
local function last()
	local request = sent[#sent]
	return #sent, request.window .. "/" .. request.action .. "/" .. request.subject:gsub("\t", "|") .. "/" .. request.value:gsub("\t", "|") .. "/" .. request.reason
end

local function request()
	return select(2, last())
end

-- The newest request of this section
local function numberOf(section)
	for i = #sent, 1, -1 do
		if sent[i].action == section then
			return i
		end
	end
end

local function answer(section, name, rows, items)
	GmWindow:onSection(numberOf(section), name, section, 0, 1, rows or {}, items or {})
end

local function drawAll()
	for id, script in pairs(onDraw) do
		if getUI(id).active then
			load(script)()
		end
	end
end

local function row(path, columns)
	local cells = {}
	for i = 1, columns do
		local cell = getUI(path .. ":c" .. i)
		table.insert(cells, (cell:find("link") and cell:find("link").text .. "+" or "") .. cell:find("text").text)
	end
	return table.concat(cells, " | ")
end

local function note(window)
	local text = getUI(window .. "note:text")
	return text.active and text.text or ""
end

local function may(...)
	return { "may", ... }
end

local function clickTab(window, index)
	FakeInterface.act(window .. "tabs:tab" .. index, "click")
end

local day = os.date("%d/%m/%Y", 1735070400)

local order = 0
local function open(kind, id, name)
	order = order + 1
	GmWindow:onOpen(order, kind, id, name)
end

local function overview(...)
	return {
		{ "uid", 12345 }, { "username", "aniro77" }, { "state", "on" }, { "penalty", "mute", 331, "Merrin(Atys)" }, { "penalty", "root", 60, "Tolv(Leanon)" },
		{ "title", "Refugee" }, { "race", "Matis" }, { "gender", "Female" }, { "position", 17275, -32925 }, { "hp", 2150, 2150 }, { "sap", 1800, 1900 },
		{ "sta", 1950, 1950 }, { "focus", 2000, 2000 }, { "money", 1254300 }, { "guild", 105906281, "Sunrise Company", "Officer" }, may(...)
	}
end

------------------------------------------------------------------------------------------------------------
-- Overview

open("player", 30390, "Aniro(Atys)")
equal("the window is open", getUI("ui:interface:gm_player").active, true)
equal("it is on top", topWindow, "ui:interface:gm_player")
equal("its title has no shard", getUI("ui:interface:gm_player").title, "{uiRAP_CharName}: Aniro")
equal("the overview is asked with the full name", request(), "player/overview/30390|Aniro(Atys)//")
equal("it says that it loads", getUI(PLAYER .. "main:foot:left").text, "{uiLoading}")
equal("one request", #sent, 1)

answer("overview", "Aniro(Atys)", overview("mute", "unmute", "teleport", "rename", "kick", "advanceMission", "feedAnimal"))
local lines = PLAYER .. "main:body:overview:lines:"
equal("name and id", getUI(lines .. "name:text").text, "Aniro (30390)")
equal("username", getUI(lines .. "username:link").text .. " " .. getUI(lines .. "username:text").text, "aniro77 (12345)")
equal("penalties", getUI(lines .. "penalty:text").text, "{uiGmMuted}, 6 min left (Merrin)\n{uiGmRooted}, 1 min left (Tolv(Leanon))")
equal("race", getUI(lines .. "race:text").text, "Matis, Female")
equal("position", getUI(lines .. "position:text").text, "17275, -32925")
equal("sap", getUI(lines .. "sap:text").text, "1800 / 1900")
equal("money", getUI(lines .. "money:text").text, "1,254,300")
equal("the guild with shard and number", getUI(lines .. "guild:link").text .. " " .. getUI(lines .. "guild:text").text, "Sunrise Company (101:105), Officer")
equal("time of the data", getUI(PLAYER .. "main:foot:left").text, "As of 14:05:12")
equal("no note", note(PLAYER), "")

-- the account is not for this GM, the player is offline
FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
answer("overview", "Aniro(Atys)", { { "state", "off" }, { "saved", 1735070400 }, { "title", "Refugee" }, may("rename") })
equal("no username", getUI(lines .. "username").active, false)
equal("no penalty", getUI(lines .. "penalty").active, false)
equal("the save is named", note(PLAYER), "Offline, saved " .. os.date("%d/%m/%Y %H:%M", 1735070400))
FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
answer("overview", "Aniro(Atys)", { { "state", "abroad" }, may("rename") })
equal("on another shard", note(PLAYER), "{uiGmAbroad}")
FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
answer("overview", "Aniro(Atys)", { { "uid", 12345 }, { "state", "frozen" }, { "penalty", "blind", 60, "Merrin(Atys)" }, may() })
equal("an unknown state", getUI(lines .. "state:text").text .. "; " .. note(PLAYER), "frozen; frozen")
equal("an unknown penalty", getUI(lines .. "penalty:text").text, "blind, 1 min left (Merrin)")
equal("an account without its name", getUI(lines .. "username").active, false)
FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
answer("overview", "Aniro(Atys)", overview("mute"))

------------------------------------------------------------------------------------------------------------
-- Tabs, late answers, parts

clickTab(PLAYER, 1)
equal("the skills are asked", request(), "player/skills/30390|Aniro(Atys)//")
equal("the tab is shown", getUI(PLAYER .. "main:body:skills").active, true)
equal("the overview is hidden", getUI(PLAYER .. "main:body:overview").active, false)
local old = last()
FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
equal("refresh asks for the overview too", sent[#sent - 1].action .. " " .. sent[#sent].action, "overview skills")
GmWindow:onSection(old, "Aniro(Atys)", "skills", 0, 1, { { "sf", 1, 1 } }, {})
local skills = getUI(PLAYER .. "main:body:skills:rows")
equal("the answer of an older request is dropped", skills:getNumGroups(), 0)
answer("skills", "Aniro(Atys)", { { "sf", 215, 210 }, { "sm", 180, 180 } })
equal("rows", skills:getNumGroups(), 2)
equal("a skill", row(PLAYER .. "main:body:skills:rows:r1", 3), "skill sf | 215 | 210")
GmWindow:onSection(numberOf("overview"), "Aniro(Atys)", "overview", 0, 1, overview("mute"), {})

clickTab(PLAYER, 2)
equal("another tab asks for the overview too", sent[#sent - 1].action .. " " .. sent[#sent].action, "overview fame")
answer("overview", "Aniro(Atys)", overview("mute"))
local number = last()
GmWindow:onSection(number, "Aniro(Atys)", "fame", 2, 3, { { "tribe_keepers", 5 }, { "black_kami", -100 } }, {})
GmWindow:onSection(number, "Aniro(Atys)", "fame", 0, 3, { { "kami", 41 } }, {})
GmWindow:onSection(number, "Aniro(Atys)", "fame", 0, 3, { { "kami", 41 } }, {})
local fame = getUI(PLAYER .. "main:body:fame:rows")
equal("nothing before all parts are there", fame:getNumGroups(), 0)
time = time + 15001
drawAll()
equal("a part that does not come counts as no answer", note(PLAYER), "{uiGmNoAnswer}")
GmWindow:onSection(number, "Aniro(Atys)", "fame", 1, 3, { { "karavan", -35 } }, {})
equal("the parts in their order", row(PLAYER .. "main:body:fame:rows:r1", 2) .. "; " .. row(PLAYER .. "main:body:fame:rows:r2", 2) .. "; " .. row(PLAYER .. "main:body:fame:rows:r3", 2),
	"Kami | 41; Karavan | -35; Keepers | 5")
equal("the fame of the black Kami is that of the Marauders", row(PLAYER .. "main:body:fame:rows:r4", 2), "Marauder | -100")
equal("a late answer takes the note away", note(PLAYER), "")

FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
answer("overview", "Aniro(Atys)", overview("mute"))
number = last()
for part = 0, 1 do
	time = time + 10000
	GmWindow:onSection(number, "Aniro(Atys)", "fame", part, 3, { { "kami", part } }, {})
	drawAll()
end
equal("a long list may take longer in all", note(PLAYER), "")
time = time + 15001
drawAll()
equal("but it may not stop", note(PLAYER), "{uiGmNoAnswer}")
GmWindow:onSection(number, "Aniro(Atys)", "fame", 2, 3, { { "kami", 2 } }, {})

FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
local lateOverview = last() - 1
time = time + 15001
drawAll()
GmWindow:onSection(lateOverview, "Aniro(Atys)", "overview", 0, 1, overview("mute"), {})
equal("the other section is still missing", note(PLAYER), "{uiGmNoAnswer}")

FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
time = time + 15001
drawAll()
equal("no answer", note(PLAYER), "{uiGmNoAnswer}")
FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
equal("refresh works again", note(PLAYER) .. request(), "player/fame/30390|Aniro(Atys)//")
answer("fame", "Aniro(Atys)", { { "tribe_unknown", 3 } })
equal("an unknown faction", row(PLAYER .. "main:body:fame:rows:r1", 2), "tribe_unknown | 3")
FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
answer("fame", "Aniro(Atys)", {})
equal("an empty list", fame:getNumGroups(), 0)

GmWindow:onResult(numberOf("overview"), false, "overview")
equal("a refused section", note(PLAYER), "{uiGmRefused}")
equal("the window stays open", getUI("ui:interface:gm_player").active, true)

------------------------------------------------------------------------------------------------------------
-- Missions: strings that come later, the selected row, the buttons

clickTab(PLAYER, 0)
answer("overview", "Aniro(Atys)", overview("advanceMission", "feedAnimal", "mute", "rename", "kick", "unmuteUniverse"))
clickTab(PLAYER, 3)
local missions = PLAYER .. "main:body:missions:"
answer("missions", "Aniro(Atys)", { { 77, { string_id = 5 }, "<b>Lixie</b>", 2, 4, 3, 0 }, { 78, "Hunt", "{uiGuild}", 1, 1, 1, 0 }, { 79, "Done", "", 1, 1, 0, 1 } })
equal("a string that is not there yet", row(missions .. "rows:r1", 3), " | <b>Lixie</b> | 2 of 4")
equal("text of players is not translated", row(missions .. "rows:r2", 3), "Hunt | {uiGuild} | 1 of 1")
dynStrings[5] = "Deliver the resin"
drawAll()
equal("the string came", row(missions .. "rows:r1", 3), "Deliver the resin | <b>Lixie</b> | 2 of 4")
equal("no row, no action", getUI(missions .. "buttons:advanceMission").frozen, true)
clickTab(PLAYER, 0)
clickTab(PLAYER, 3)
answer("missions", "Aniro(Atys)", { { 80, { string_id = 6 }, "", 1, 1, 1, 0 } })
FakeInterface.act(missions .. "rows:r1", "click")
equal("a mission without its name yet cannot be asked about", getUI(missions .. "buttons:advanceMission").frozen, true)
dynStrings[6] = "Hunt the yubo"
drawAll()
equal("the name came, the button is on", getUI(missions .. "buttons:advanceMission").frozen, false)
answer("missions", "Aniro(Atys)", { { 77, { string_id = 5 }, "<b>Lixie</b>", 2, 4, 3, 0 }, { 78, "Hunt", "{uiGuild}", 1, 1, 1, 0 }, { 79, "Done", "", 1, 1, 0, 1 } })
FakeInterface.act(missions .. "rows:r3", "click")
equal("a finished mission cannot advance", getUI(missions .. "buttons:advanceMission").frozen, true)
FakeInterface.act(missions .. "rows:r2", "click")
FakeInterface.act(missions .. "rows:r1", "click")
equal("only one row is marked", database[missions .. "rows:r1:bgcolor"] .. " " .. database[missions .. "rows:r2:bgcolor"], 0x3CFFFFFF .. " 0")
equal("the action is possible", getUI(missions .. "buttons:advanceMission").frozen, false)
equal("an action that the server does not allow", getUI(missions .. "buttons:removeMission").frozen, true)
local count = #sent
FakeInterface.act(missions .. "buttons:advanceMission", "click")
equal("nothing is sent before the question", #sent, count)
equal("the question", getUI(QUESTION .. "text").text, "{uiGmAdvanceStep}: Deliver the resin (Aniro)?")
equal("it needs no reason", tostring(getUI(QUESTION .. "reason").active) .. tostring(getUI(QUESTION .. "buttons:confirm").frozen), "falsefalse")
FakeInterface.act(QUESTION .. "buttons:confirm", "click")
equal("the action", request(), "player/advanceMission/30390|Aniro(Atys)/77|3/")
equal("the question is closed", getUI("ui:interface:gm_question").active, false)
GmWindow:onResult(last(), true, "advanceMission")
equal("overview and section load again", sent[#sent - 1].action .. " " .. sent[#sent].action, "overview missions")
answer("missions", "Aniro(Atys)", { { 79, "Done", "", 3, 3, 0, 2 } })
equal("a mission that failed", row(missions .. "rows:r1", 3), "Done |  | {uiFailure}")
FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
answer("missions", "Aniro(Atys)", {})
equal("after the reload no row is selected", getUI(missions .. "buttons:advanceMission").frozen, true)

------------------------------------------------------------------------------------------------------------
-- Commands: duration and reason

clickTab(PLAYER, 6)
count = #sent
local commands = PLAYER .. "main:body:commands:lines:"
equal("a tab without a section asks nothing", #sent, count)
equal("ten minutes at first", getUI(commands .. "chat:minutes:eb").input_string, "10")
for _, minutes in ipairs({ "", "0", "43201" }) do
	getUI(commands .. "chat:minutes:eb").input_string = minutes
	FakeInterface.act(commands .. "chat:minutes:eb", "change")
	equal("no duration: " .. minutes, getUI(commands .. "chat:mute").frozen, true)
	FakeInterface.act(commands .. "chat:minutes:eb", "enter")
	equal("nor with the enter key: " .. minutes, getUI("ui:interface:gm_question").active, false)
end
getUI(commands .. "chat:minutes:eb").input_string = "43200"
FakeInterface.act(commands .. "chat:minutes:eb", "change")
FakeInterface.act(commands .. "chat:mute", "click")
equal("the question names player and duration", getUI(QUESTION .. "text").text, "Mute Aniro for 43200 minutes?")
equal("no reason, no action", getUI(QUESTION .. "buttons:confirm").frozen, true)
getUI(QUESTION .. "reason:edit:eb").input_string = "   "
FakeInterface.act(QUESTION .. "reason:edit:eb", "enter")
equal("blanks are no reason", #sent, count)
getUI(QUESTION .. "reason:edit:eb").input_string = "Insults, привет"
FakeInterface.act(QUESTION .. "reason:edit:eb", "change")
equal("a reason", getUI(QUESTION .. "buttons:confirm").frozen, false)
-- the field changes while the question is open
getUI(commands .. "chat:minutes:eb").input_string = "1"
FakeInterface.act(QUESTION .. "buttons:confirm", "click")
equal("what was asked is sent", request(), "player/mute/30390|Aniro(Atys)/2592000/Insults, привет")
time = time + 15001
drawAll()
equal("the result is unknown", note(PLAYER), "{uiGmResultUnknown}")

FakeInterface.act(commands .. "universe:unmuteUniverse", "click")
equal("a question of the label", getUI(QUESTION .. "text").text, "{uiGmUnmute} ({uiUNIVERSE}): Aniro?")
FakeInterface.act(QUESTION .. "buttons:cancel", "click")
count = #sent
GmWindow:confirm()
equal("cancel sends nothing", #sent, count)

-- the World Builder hides the windows for a while
FakeInterface.act(commands .. "connection:kick", "click")
getUI("ui:interface:gm_guild").active = true
getUI("ui:interface:gm_guild").active = false
equal("another window that closes leaves the question", getUI("ui:interface:gm_question").active, true)
getUI("ui:interface:gm_player").active = false
equal("a hidden window takes its question along", getUI("ui:interface:gm_question").active, false)
count = #sent
GmWindow:confirm()
equal("which then does nothing", #sent, count)
getUI("ui:interface:gm_player").active = true
equal("shown again it has its content", getUI(lines .. "name:text").text, "Aniro (30390)")
FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
equal("and loads again", request(), "player/overview/30390|Aniro(Atys)//")

FakeInterface.act(commands .. "name:rename", "click")
equal("rename starts with the name", getUI(QUESTION .. "value:eb").input_string, "Aniro")
getUI(QUESTION .. "value:eb").input_string = "Kaelis"
FakeInterface.act(QUESTION .. "value:eb", "enter")
equal("the new name", request(), "player/rename/30390|Aniro(Atys)/Kaelis/")
GmWindow:onResult(last(), false, "rename")
equal("a refused action", note(PLAYER), "{uiGmRefused}")
equal("its window stays open", getUI("ui:interface:gm_player").active, true)
answer("overview", "Kaelis(Atys)", overview("kick", "feedAnimal", "teleportToAnimal"))
equal("the name of the answer counts", getUI("ui:interface:gm_player").title, "{uiRAP_CharName}: Kaelis")
FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
equal("and is sent", request(), "player/overview/30390|Kaelis(Atys)//")

------------------------------------------------------------------------------------------------------------
-- Items

clickTab(PLAYER, 4)
local items = PLAYER .. "main:body:items:"
equal("the bag", request(), "player/items/30390|Kaelis(Atys)/4/")
local function item(slot, id, worn)
	return { slot = slot, id = id, sheet = 1000 + slot, quality = 250, quantity = 3, weight = 12, color = -1, name = 0, enchant = 0, rm_class = 0, rm_stat = 0, worn = worn }
end
answer("items", "Kaelis(Atys)", { { 500 } }, { item(0, "18446744073709551615", true), item(120, "9007199254740993", false) })
equal("a slot", database["UI:TEMP:GM_INV_PLAYER:0:SHEET"], 1000)
equal("an empty slot", database["UI:TEMP:GM_INV_PLAYER:20:SHEET"], 0)
equal("pages", getUI(items .. "pages:text").text, "1 / 5")
equal("no page before the first", getUI(items .. "pages:previous").frozen, true)
FakeInterface.act(items .. "pages:next", "click")
equal("the second page", database["UI:TEMP:GM_INV_PLAYER:20:SHEET"] .. " " .. database["UI:TEMP:GM_INV_PLAYER:0:SHEET"], "1120 0")
GmWindow:openItem("player", { id = items .. "slots:20" })
equal("the item with all digits", request(), "player/item/30390|Kaelis(Atys)/4|120|9007199254740993/")
equal("its details are wanted once", tostring(GmWindow:onItem(last())) .. tostring(GmWindow:onItem(last())), "truefalse")
count = #sent
GmWindow:openItem("player", { id = items .. "slots:21" })
equal("an empty slot has no details", #sent, count)
FakeInterface.act(items .. "inventories:tab1", "click")
answer("items", "Kaelis(Atys)", { { 500 } }, { item(7, "1", false), item(9, "2", true) })
equal("only what is worn", database["UI:TEMP:GM_INV_PLAYER:0:SHEET"] .. " " .. database["UI:TEMP:GM_INV_PLAYER:1:SHEET"], "1009 0")
GmWindow:openItem("player", { id = items .. "slots:0" })
equal("a worn item has its slot of the bag", request(), "player/item/30390|Kaelis(Atys)/4|9|2/")
FakeInterface.act(items .. "inventories:tab6", "click")
equal("the first animal", request(), "player/items/30390|Kaelis(Atys)/5/")
equal("the page is empty until the answer", database["UI:TEMP:GM_INV_PLAYER:0:SHEET"], 0)
answer("items", "Kaelis(Atys)", { { 0 } })
equal("no pages without slots", getUI(items .. "pages").active, false)
answer("items", "Kaelis(Atys)", { { 500 } }, { item(0, "1", false) })
clickTab(PLAYER, 5)
clickTab(PLAYER, 4)
equal("the items of before are gone until the answer", database["UI:TEMP:GM_INV_PLAYER:0:SHEET"], 0)

------------------------------------------------------------------------------------------------------------
-- Animals, history

clickTab(PLAYER, 5)
answer("animals", "Kaelis(Atys)", { { 0, 555, "mount", "following", 80, 100, 17275, -32925, "Davae" }, { 1, 556, "packer", "stable", 0, 0, 1700, -3300, "Fairhaven" },
	{ 2, 557, "pet", "flying", 1, 2, 3, 4, "" }, { 3, 558, "mount", "away", 1, 2, 0, 0, "" }, { 4, 559, "pet", "dead", 0, 2, 1800, -3400, "Avendale" } })
equal("an animal", row(PLAYER .. "main:body:animals:rows:r1", 3), "{uiPATitleMount1} | {uiGmFollowing} - ~Davae | 80 %")
equal("an animal in the stable", row(PLAYER .. "main:body:animals:rows:r2", 3), "{uiPATitlePacker2} | {uiStable} - Fairhaven | ")
equal("an unknown state of an animal", row(PLAYER .. "main:body:animals:rows:r3", 3), "{uiPet} 3 | Flying | 50 %")
equal("an animal that is not in the world", row(PLAYER .. "main:body:animals:rows:r4", 3), "{uiPATitleMount4} | {uiGmAway} | 50 %")
equal("a dead animal near a town", row(PLAYER .. "main:body:animals:rows:r5", 3), "{uiPATitleMount5} | Dead - ~Avendale | 0 %")
local animals = PLAYER .. "main:body:animals:"
equal("a marker for an animal in the world", getUI(animals .. "rows:r1:map").active, true)
equal("no marker for an animal without a place", getUI(animals .. "rows:r4:map").active, false)
FakeInterface.act(animals .. "rows:r2:map", "over")
equal("the marker shows the map", shownMap, "gm2 1700 -3300 {uiPATitlePacker2}")
equal("no way to an animal before one is selected", getUI(animals .. "buttons:teleportToAnimal").frozen, true)
FakeInterface.act(animals .. "rows:r4", "click")
equal("no way to an animal without a place", getUI(animals .. "buttons:teleportToAnimal").frozen, true)
FakeInterface.act(animals .. "rows:r5", "click")
equal("a dead animal is not fed", getUI(animals .. "buttons:feedAnimal").frozen, true)
equal("a way to a dead animal", getUI(animals .. "buttons:teleportToAnimal").frozen, false)
FakeInterface.act(animals .. "rows:r2:map", "click")
FakeInterface.act(animals .. "buttons:teleportToAnimal", "click")
equal("the way to an animal is asked", getUI(QUESTION .. "text").text, "{uiGmGoTo}: {uiPATitlePacker2} (Kaelis)?")
FakeInterface.act(QUESTION .. "buttons:confirm", "click")
equal("the server gets the slot and the ticket", request(), "player/teleportToAnimal/30390|Kaelis(Atys)/1|556/")
clickTab(PLAYER, 7)
answer("history", "Kaelis(Atys)", { { 1735070400, "Merrin(Atys)", "Aniro(Atys)", "mute", "600", "Insults" }, { 0, "Tolv", "Kaelis(Atys)", "oldThing", "", LONG },
	{ 0, "Tolv", "Kaelis(Atys)", "leader", "Sunrise Company (101:105)", "" } })
equal("a line with the old name", row(PLAYER .. "main:body:history:rows:r1", 4), os.date("%d/%m/%Y %H:%M", 1735070400) .. " | Merrin | {uiGmMute}, 600 (Aniro) | Insults")
equal("an unknown action and a long reason", row(PLAYER .. "main:body:history:rows:r2", 4), " | Tolv | oldThing | " .. LONG)
equal("a guild action", row(PLAYER .. "main:body:history:rows:r3", 4), " | Tolv | {uiGmMakeLeader}, Sunrise Company (101:105) | ")

------------------------------------------------------------------------------------------------------------
-- Another player in the same window

FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
old = numberOf("history")
clickTab(PLAYER, 6)
FakeInterface.act(commands .. "connection:kick", "click")
equal("the kick is asked", getUI(QUESTION .. "text").text, "Kick Kaelis?")
open("player", 5, LONG)
equal("the question about the other player is closed", getUI("ui:interface:gm_question").active, false)
GmWindow:onSection(old, "Kaelis(Atys)", "history", 0, 1, { { 0, "a", "b", "c", "", "" } }, {})
equal("a late answer does not fill it", getUI(PLAYER .. "main:body:history:rows"):getNumGroups(), 0)
equal("the first tab again", getUI(PLAYER .. "main:body:overview").active, true)
equal("the overview is empty", getUI(lines .. "title").active, false)
equal("a long name", getUI("ui:interface:gm_player").title, "{uiRAP_CharName}: " .. LONG)
GmWindow:onOpen(order - 1, "player", 6, "Older")
equal("an older opening does not count", request(), "player/overview/5|" .. LONG .. "//")

answer("overview", LONG, overview("mute"))
clickTab(PLAYER, 1)
FakeInterface.act(PLAYER .. "main:foot:refresh", "click")
GmWindow:onSection(last() - 1, LONG, "overview", 0, 1, { { "deleted" } }, {})
equal("a deleted character has only its history", getUI(PLAYER .. "main:body:history").active, true)
equal("it is asked", request(), "player/history/5|" .. LONG .. "//")
equal("the other tabs are off", tostring(getUI(PLAYER .. "tabs:tab0").frozen) .. tostring(getUI(PLAYER .. "tabs:tab7").frozen), "truefalse")
equal("it says so", note(PLAYER), "{uiGmDeleted}")

------------------------------------------------------------------------------------------------------------
-- Account, search and guild

open("player", 30390, "Aniro(Atys)")
clickTab(PLAYER, 7)
GmWindow:onSection(numberOf("overview"), "Aniro(Atys)", "overview", 0, 1, overview(), {})
equal("the tabs are on again, also when the overview comes on another tab", getUI(PLAYER .. "tabs:tab0").frozen, false)
clickTab(PLAYER, 0)
FakeInterface.act(lines .. "username", "click")
equal("the account", request(), "account/characters/12345|aniro77//")
local ACCOUNT = "ui:interface:gm_account:content:page:"
answer("characters", "aniro77", { { 30390, "Aniro(Atys)", 105906281, "Sunrise Company", 1, 0 }, { 30391, "Tessil(Leanon)", 0, "", 0, 0 } })
GmWindow:onSection(numberOf("characters"), "aniro77", "lastOnline", 0, 1, { { 30391, 1735070400 } }, {})
equal("a character", row(ACCOUNT .. "main:body:characters:rows:r1", 3), "Aniro+(30390) | Sunrise Company+(101:105) | {uiGuildMemberOnline}")
equal("who is online is marked", getUI(ACCOUNT .. "main:body:characters:rows:r1:c3:text").color .. "|" .. getUI(ACCOUNT .. "main:body:characters:rows:r2:c3:text").color, "155 224 122 255|")
equal("another shard, no guild", row(ACCOUNT .. "main:body:characters:rows:r2", 3), "Tessil(Leanon)+(30391) | +{uiNoGuild} | " .. day)
count = #sent
FakeInterface.act(ACCOUNT .. "main:body:characters:rows:r2:c2", "click")
equal("no guild to open", #sent, count)
FakeInterface.act(ACCOUNT .. "main:body:characters:rows:r2:c1", "click")
equal("a character of the account", request(), "player/overview/30391|Tessil(Leanon)//")
FakeInterface.act(ACCOUNT .. "main:body:characters:rows:r1:c2", "click")
equal("its guild", request(), "guild/overview/105906281|Sunrise Company//")

local SEARCH = "ui:interface:gm_search:content:page:"
open("search", 0, "ani")
equal("the search sends its text", request(), "search/result/ani//")
answer("result", "ani", { { 1, "Aniro(Atys)", 12345, "aniro77", "Sunrise Company", 1 }, { 2, "Anisia(Leanon)", 0, "", "", 0 }, { "more" } })
equal("a result", row(SEARCH .. "main:body:result:rows:r1", 4), "Aniro+ | aniro77 (12345) | Sunrise Company | {uiGuildMemberOnline}")
equal("a hidden account", row(SEARCH .. "main:body:result:rows:r2", 4), "Anisia(Leanon)+ |  |  | {uiOffline}")
equal("there are more", note(SEARCH), "{uiGmMoreResults}")
equal("the mark is no row", getUI(SEARCH .. "main:body:result:rows"):getNumGroups(), 2)
FakeInterface.act(SEARCH .. "main:foot:refresh", "click")
answer("result", "ani", {})
equal("nothing found", note(SEARCH), "{uiTargetErrorCmd}")
equal("only the title", getUI("ui:interface:gm_search").title, "{uittInventorySearch}")
equal("the text stands below the title", getUI(SEARCH .. "search:text:eb").input_string, "ani")
getUI(SEARCH .. "search:text:eb").input_string = " bor "
FakeInterface.act(SEARCH .. "search:start", "click")
equal("a new text is searched", request(), "search/result/bor//")
equal("without the spaces", getUI(SEARCH .. "search:text:eb").input_string, "bor")
local before = #sent
getUI(SEARCH .. "search:text:eb").input_string = " "
FakeInterface.act(SEARCH .. "search:start", "click")
equal("an empty text is not searched", #sent, before)
getUI(SEARCH .. "search:text:eb").input_string = "bo"
FakeInterface.act(SEARCH .. "search:text:eb", "enter")
equal("the cursor stays behind the text", getUI(SEARCH .. "search:text:eb").cursor_pos, 2)
before = #sent
open("search", 0, "")
equal("without a text nothing is searched", #sent, before)
equal("the field waits for a text", actions[#actions], "set_keyboard_focus target=" .. SEARCH .. "search:text:eb")
equal("the field is empty", getUI(SEARCH .. "search:text:eb").input_string, "")
equal("what can be searched", getUI(SEARCH .. "main:foot:left").text, "{uiGmSearchHint}")
equal("no note", note(SEARCH), "")
FakeInterface.act(SEARCH .. "main:foot:refresh", "click")
equal("nothing to refresh", #sent, before)
open("account", 12345, "")
equal("an account without a name is loaded", request(), "account/characters/12345|//")

local function guildOverview(...)
	return {
		{ "icon", "576460752303423487" }, { "description", "Traders" }, { "leader", 9, "Kaelis(Atys)" }, { "members", 5, 256, 2 }, { "money", 12480000 },
		{ "created", 1735070400 }, { "cult", "Kami" }, { "civilisation", "Tryker" }, may(...)
	}
end
answer("overview", "Sunrise Company", guildOverview("leader", "grade", "remove", "add", "description", "rename"))
equal("the icon with all bits", actions[#actions], "set dblink=UI:TEMP:GM_GUILD:ICON|value=576460752303423487")
equal("the guild", getUI(GUILD .. "main:body:overview:head:names:name").text, "Sunrise Company (101:105)")
equal("its members", getUI(GUILD .. "main:body:overview:lines:members:text").text, "5 of 256, 2 online")
equal("no outpost", getUI(GUILD .. "main:body:overview:lines:outpost:text").text, "{uiGuildInfoCharge2}")
FakeInterface.act(GUILD .. "main:body:overview:buttons:description", "click")
equal("the old description", getUI(QUESTION .. "value:eb").input_string, "Traders")
getUI(QUESTION .. "value:eb").input_string = ""
FakeInterface.act(QUESTION .. "value:eb", "enter")
equal("a description may be empty", request(), "guild/description/105906281|Sunrise Company//")

clickTab(GUILD, 1)
local members = GUILD .. "main:body:members:"
local membersRequest = numberOf("members")
answer("members", "Sunrise Company", { { 9, "Kaelis(Atys)", "Leader", 1735070400, 0, 0 }, { 8, "Borvan(Atys)", "Officer", 1735070400, 1, 0 } })
equal("sorted by name", row(members .. "rows:r1", 4), "Borvan+ | Officer | " .. day .. " | {uiGuildMemberOnline}")
FakeInterface.act(members .. "rows:r1", "click")
GmWindow:onSection(membersRequest, "Sunrise Company", "lastOnline", 1, 2, { { 9, 1735070400 } }, {})
equal("no dates before all parts are there", row(members .. "rows:r2", 4), "Kaelis+ | Leader | " .. day .. " | ")
GmWindow:onSection(membersRequest, "Sunrise Company", "lastOnline", 0, 2, { { 8, 1735070400 } }, {})
equal("the last connection comes later", row(members .. "rows:r2", 4), "Kaelis+ | Leader | " .. day .. " | " .. day)
equal("who is online has no date", row(members .. "rows:r1", 4), "Borvan+ | Officer | " .. day .. " | {uiGuildMemberOnline}")
equal("the selected member stays selected", database[members .. "rows:r1:bgcolor"] .. tostring(getUI(members .. "buttons:leader").frozen), 0x3CFFFFFF .. "false")
FakeInterface.act(GUILD .. "main:foot:refresh", "click")
membersRequest = numberOf("members")
local two = { { 9, "Kaelis(Atys)", "Leader", 1735070400, 0, 0 }, { 8, "Borvan(Atys)", "Officer", 1735070400, 1, 0 } }
GmWindow:onSection(membersRequest, "Sunrise Company", "members", 0, 2, { two[1] }, {})
GmWindow:onSection(membersRequest, "Sunrise Company", "lastOnline", 0, 1, { { 9, 1735156800 } }, {})
equal("dates do not complete a list that lost a part", row(members .. "rows:r2", 4), "Kaelis+ | Leader | " .. day .. " | " .. os.date("%d/%m/%Y", 1735156800))
FakeInterface.act(GUILD .. "main:foot:refresh", "click")
answer("members", "Sunrise Company", two)
equal("the old dates are gone until the new ones come", row(members .. "rows:r2", 4), "Kaelis+ | Leader | " .. day .. " | ")
FakeInterface.act(GUILD .. "main:foot:refresh", "click")
membersRequest = numberOf("members")
GmWindow:onSection(membersRequest, "Sunrise Company", "lastOnline", 0, 1, { { 9, 1735070400 } }, {})
GmWindow:onSection(membersRequest, "Sunrise Company", "members", 0, 1, two, {})
equal("the dates may come before the list", row(members .. "rows:r2", 4), "Kaelis+ | Leader | " .. day .. " | " .. day)
FakeInterface.act(GUILD .. "main:foot:refresh", "click")
membersRequest = numberOf("members")
GmWindow:onSection(membersRequest, "Sunrise Company", "members", 1, 2, { two[1] }, {})
GmWindow:onSection(membersRequest, "Sunrise Company", "lastOnline", 0, 1, { { 9, 1735070400 } }, {})
GmWindow:onSection(membersRequest, "Sunrise Company", "members", 0, 2, { two[2] }, {})
equal("and between its parts", row(members .. "rows:r2", 4), "Kaelis+ | Leader | " .. day .. " | " .. day)
FakeInterface.act(members .. "rows:r1", "click")
FakeInterface.act(members .. "buttons:leader", "click")
equal("the old leader is named", getUI(QUESTION .. "text").text, "Make Borvan leader of Sunrise Company?\nKaelis becomes a plain member.")
getUI(QUESTION .. "reason:edit:eb").input_string = "Own request"
FakeInterface.act(QUESTION .. "reason:edit:eb", "change")
FakeInterface.act(QUESTION .. "buttons:confirm", "click")
equal("the leader that the GM saw is sent", request(), "guild/leader/105906281|Sunrise Company/8|Borvan(Atys)|9/Own request")
FakeInterface.act(members .. "buttons:grade", "click")
equal("the rank he has", getUI(QUESTION .. "grade").selection, 1)
getUI(QUESTION .. "grade").selection = 2
FakeInterface.act(QUESTION .. "buttons:confirm", "click")
equal("the new rank", request(), "guild/grade/105906281|Sunrise Company/8|Borvan(Atys)|HighOfficer/")
FakeInterface.act(members .. "buttons:remove", "click")
equal("who is removed", getUI(QUESTION .. "text").text, "Remove Borvan (Officer) from Sunrise Company?")
FakeInterface.act(QUESTION .. "buttons:cancel", "click")
equal("nobody to add", getUI(members .. "new:add").frozen, true)
getUI(members .. "new:player:eb").input_string = "Élodie"
FakeInterface.act(members .. "new:player:eb", "change")
FakeInterface.act(members .. "new:add", "click")
FakeInterface.act(QUESTION .. "buttons:confirm", "click")
equal("a new member", request(), "guild/add/105906281|Sunrise Company/Élodie/")
FakeInterface.act(members .. "rows:r2:c1", "click")
equal("a member in the player window", request(), "player/overview/9|Kaelis(Atys)//")

clickTab(GUILD, 3)
answer("history", "Sunrise Company", { { 0, "Tolv", "Sunrise Company", "advanceMission", "Trade 12: failed", "" } })
equal("the missions of a guild are in its history", row(GUILD .. "main:body:history:rows:r1", 4), " | Tolv | {uiGmAdvanceStep}, Trade 12: failed | ")

clickTab(GUILD, 2)
equal("the first chest", request(), "guild/items/105906281|Sunrise Company/0/")
answer("items", "Sunrise Company", { { 500, "Member", "Officer", "High Officer" } }, { item(3, "4", false) })
equal("the chest", database["UI:TEMP:GM_INV_GUILD:3:SHEET"] .. getUI(GUILD .. "main:body:items:lines:take:text").text, "1003High Officer")
equal("money of the guild", getUI(GUILD .. "main:foot:left").text, "{uiMoney}: 12,480,000")
FakeInterface.act(GUILD .. "main:body:items:chests:inventories:tab19", "click")
equal("the last chest", request(), "guild/items/105906281|Sunrise Company/19/")

open("guild", 105906282, "Atys Team")
equal("nothing is left of the guild before", getUI(GUILD .. "main:body:overview:head:names:name").text, "")
local rows = guildOverview()
table.insert(rows, { "team", 1 })
table.insert(rows, { "outpost", 4711 })
answer("overview", "Atys Team", rows)
equal("a Team guild", note(GUILD), "{uiGmTeamGuild}")
equal("its outpost", getUI(GUILD .. "main:body:overview:lines:outpost:text").text, "<getOutpostName(4711)>")
equal("no button works", getUI(GUILD .. "main:body:overview:buttons:rename").frozen, true)
open("guild", 209715201, "Far Away")
rows = guildOverview()
table.insert(rows, { "proxy", 1 })
answer("overview", "Far Away", rows)
equal("nobody knows its outposts here", getUI(GUILD .. "main:body:overview:lines:outpost").active, false)
equal("a guild of another shard", note(GUILD), "{uiGmProxyGuild}")

open("guild", 105906281, "Sunrise Company")
answer("overview", "Sunrise Company", guildOverview())
clickTab(GUILD, 1)
number = numberOf("members")
answer("overview", "Sunrise Company", guildOverview())
GmWindow:onSection(number, "Sunrise Company", "members", 0, 2, { two[1] }, {})
GmWindow:onSection(number, "Sunrise Company", "lastOnline", 0, 1, { { 9, 1735156800 } }, {})
time = time + 15001
drawAll()
equal("a list that lost a part is reported, whatever came after", note(GUILD), "{uiGmNoAnswer}")
GmWindow:onSection(number, "Sunrise Company", "members", 1, 2, { two[2] }, {})
equal("until the part comes after all", note(GUILD), "")

open("guild", 105906281, "Sunrise Company")
answer("overview", "Sunrise Company", guildOverview())
clickTab(GUILD, 1)
number = numberOf("members")
answer("overview", "Sunrise Company", guildOverview())
GmWindow:onSection(number, "Sunrise Company", "lastOnline", 0, 2, { { 9, 1735156800 } }, {})
GmWindow:onSection(number, "Sunrise Company", "members", 0, 1, two, {})
time = time + 15001
drawAll()
equal("dates that lost a part are reported too", note(GUILD), "{uiGmNoAnswer}")
GmWindow:onSection(number, "Sunrise Company", "lastOnline", 1, 2, {}, {})
equal("until they are complete", note(GUILD), "")

clickTab(GUILD, 1)
number = numberOf("members")
answer("overview", "Sunrise Company", guildOverview())
GmWindow:onSection(number, "Sunrise Company", "members", 0, 1, two, {})
GmWindow:onSection(number, "Sunrise Company", "lastOnline", 0, 2, { { 9, 1735156800 } }, {})
time = time + 15001
drawAll()
equal("also when they come after the list", note(GUILD), "{uiGmNoAnswer}")
GmWindow:onSection(number, "Sunrise Company", "lastOnline", 1, 2, {}, {})
equal("until they are complete too", note(GUILD), "")

------------------------------------------------------------------------------------------------------------
-- Many rows, repeated opening, no right, another shard

for i = 1, 100 do
	open("guild", i, "Guild " .. i)
	answer("overview", "Guild " .. i, guildOverview("add"))
	clickTab(GUILD, 1)
	rows = {}
	for j = 1, i == 100 and 300 or 3 do
		table.insert(rows, { j, string.format("Member%03d", j), "Member", 0, 1, 0 })
	end
	answer("members", "Guild " .. i, rows)
	if i < 100 then
		getUI("ui:interface:gm_guild").active = false
	end
end
equal("300 rows", getUI(members .. "rows"):getNumGroups(), 300)
equal("the last one", row(members .. "rows:r300", 4), "Member300+ | Member |  | {uiGuildMemberOnline}")

local waiting = 0
for _, pending in pairs(GmWindow.requests) do
	waiting = waiting + (pending.window == "guild" and 1 or 0)
end
equal("the requests of the guilds before are gone", waiting, 2)

GmWindow:onResult(1, false, "")
for _, id in ipairs({ "gm_player", "gm_account", "gm_guild", "gm_search", "gm_question" }) do
	equal("no right closes " .. id, getUI("ui:interface:" .. id).active, false)
end
equal("and empties the list", getUI(members .. "rows"):getNumGroups(), 0)
equal("nothing is awaited", next(GmWindow.requests), nil)

open("player", 7, "Orvo(Atys)")
number = last()
GmWindow:reset()
equal("another character closes the window", getUI("ui:interface:gm_player").active, false)
GmWindow:onSection(number, "Orvo(Atys)", "overview", 0, 1, overview(), {})
equal("an answer from before", getUI(lines .. "title").active, false)
GmWindow:onOpen(1, "player", 8, "Fenn(Atys)")
equal("the opening numbers start again", request(), "player/overview/8|Fenn(Atys)//")

print(failures == 0 and "OK: " .. checks .. " checks" or "FAILED: " .. failures .. " of " .. checks)
os.exit(failures == 0 and 0 or 1)
