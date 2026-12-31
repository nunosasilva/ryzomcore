-- The windows of the GMs (gm_player.xml, gm_guild.xml): asks the server for their sections, fills the tabs with the answers
-- and asks back before each action. The server decides what a GM may see and do, the client only switches buttons off.
-- The names of players come and go with their shard, "Aniro(Atys)", and are shown without it on the GM's own shard.

if GmWindow == nil then
	GmWindow = {
		subjects = {}, -- by window (player, account, guild, search): what it shows
		requests = {}, -- by number: what is asked and not answered yet
		order = 0, -- the last opening
		question = nil -- the action that the GM is asked about
	}
end

-- a request without an answer after this many milliseconds is reported
local ANSWER_TIMEOUT = 15000
-- slots of a page of items (UI:TEMP:GM_INV_PLAYER, UI:TEMP:GM_INV_GUILD)
local PAGE_SLOTS = 100
local INVENTORY_BAG = 4 -- INVENTORIES::bag
local DEFAULT_MINUTES, MAX_MINUTES = 10, 30 * 24 * 60
-- 255 255 255 60, as the database holds it
local SELECTED = 0x3CFFFFFF
local ONLINE_COLOR, OFFLINE_COLOR = "155 224 122 255", "255 165 0 255"

local FIRST_TAB = { player = "overview", account = "characters", guild = "overview", search = "result" }
local TITLES = { player = "uiRAP_CharName", account = "uiGmAccount", guild = "uiGuild", search = "uittInventorySearch" }
local ITEMS = { player = "UI:TEMP:GM_INV_PLAYER", guild = "UI:TEMP:GM_INV_GUILD" }
local INVENTORIES = { player = "items:inventories", guild = "items:chests:inventories" }
local TABLES = {
	player = { "skills", "fame", "missions", "animals", "history" },
	account = { "characters" },
	guild = { "members", "history" },
	search = { "result" }
}
local LINES = {
	player = { "name", "username", "state", "penalty", "title", "race", "position", "hp", "sap", "sta", "focus", "money", "guild" },
	guild = { "leader", "members", "money", "created", "cult", "civilisation", "outpost" }
}
local PLAYER_TABS, HISTORY_TAB = 8, 7
local PENALTIES = { mute = "uiGmMuted", muteUniverse = "uiGmUniverseMuted", root = "uiGmRooted" }
local STATES = { on = "uiGuildMemberOnline", off = "uiOffline", between = "uiGmBetween", abroad = "uiGmAbroad" }
local ANIMAL_STATES = {
	following = "uiGmFollowing", mounted = "uiGmMounted", landscape = "uiGmWaiting", stable = "uiStable", bag = "uitabBag",
	dead = "hide_n_hype_dead", away = "uiGmAway"
}
local GRADES = { "Member", "Officer", "HighOfficer" }

-- where: the box of the button. minutes: it needs a duration. row: the action works on the selected row.
-- text: the text of the question, else it is made of the label.
local ACTIONS = {
	player = {
		mute = { where = "commands:lines:chat", minutes = true, label = "uiGmMute", text = "uiGmAskMute", reason = true },
		unmute = { where = "commands:lines:chat", label = "uiGmUnmute" },
		muteUniverse = { where = "commands:lines:universe", minutes = true, label = "uiGmMute", detail = "uiUNIVERSE", text = "uiGmAskMuteUniverse", reason = true },
		unmuteUniverse = { where = "commands:lines:universe", label = "uiGmUnmute", detail = "uiUNIVERSE" },
		root = { where = "commands:lines:move", minutes = true, label = "uiGmRoot", text = "uiGmAskRoot", reason = true },
		unroot = { where = "commands:lines:move", label = "uiGmUnroot" },
		teleport = { where = "commands:lines:place", label = "uiGmGoTo" },
		summon = { where = "commands:lines:place", label = "uiGmSummon" },
		dismiss = { where = "commands:lines:place", label = "uiGmSendBack" },
		rename = { where = "commands:lines:name", label = "uittRename", edit = true },
		kick = { where = "commands:lines:connection", label = "uiMK_Kick_1", text = "uiGmAskKick", reason = true },
		advanceMission = { where = "missions:buttons", row = "missions", label = "uiGmAdvanceStep" },
		failMission = { where = "missions:buttons", row = "missions", label = "uiGmFail" },
		removeMission = { where = "missions:buttons", row = "missions", label = "uiRemove" },
		feedAnimal = { where = "animals:buttons", row = "animals", label = "uiGmFeed" },
		allowSummon = { where = "animals:buttons", row = "animals", label = "uiGmAllowSummon" },
		teleportToAnimal = { where = "animals:buttons", row = "animals", label = "uiGmGoTo" }
	},
	guild = {
		rename = { where = "overview:buttons", label = "uittRename", edit = true },
		description = { where = "overview:buttons", label = "uiGmEditDescription", edit = true, mayBeEmpty = true },
		leader = { where = "members:buttons", row = "members", label = "uiGmMakeLeader", reason = true },
		grade = { where = "members:buttons", row = "members", label = "uiGmChangeRank" },
		remove = { where = "members:buttons", row = "members", label = "uiRemove", reason = true },
		add = { where = "members:new", label = "uiPeopleAdd" }
	}
}

------------------------------------------------------------------------------------------------------------
-- Texts

local function T(key)
	return i18n.get(key):toUtf8()
end

-- The text of a value of the server, the value itself when this client does not know it
local function getName(keys, value)
	return keys[value] and T(keys[value]) or value
end

local function digits(number)
	return type(number) == "string" and number or string.format("%.0f", number)
end

local function thousands(number)
	return (digits(number):reverse():gsub("(%d%d%d)", "%1,"):reverse():gsub("^(%-?),", "%1"))
end

local function date(time, format)
	return time == 0 and "" or os.date(format or "%d/%m/%Y", time)
end

local function guildId(id)
	return string.format("(%.0f:%.0f)", math.floor(id / 1048576), id % 1048576)
end

local function minutesLeft(seconds)
	return string.format("%.0f ", math.ceil(seconds / 60)) .. T("uiGmMinutes")
end

local function isBlank(text)
	return text:find("%S") == nil
end

local function getWindow(kind)
	return getUI("ui:interface:gm_" .. kind)
end

local function getPart(kind, path)
	return getUI("ui:interface:gm_" .. kind .. ":content:page:" .. path)
end

local function getBody(kind, path)
	return getPart(kind, "main:body:" .. path)
end

-- The dynamic strings come after the answer that names them.
local function setText(subject, view, value)
	if type(value) == "table" then
		if isDynStringAvailable(value.string_id) then
			value = getDynString(value.string_id):toUtf8()
		else
			subject.strings[view.id] = { view = view, id = value.string_id }
			value = ""
		end
	end
	view.text = value
end

-- What the questions say of a cell
local function getText(value)
	return type(value) == "table" and getDynString(value.string_id):toUtf8() or value
end

local function isKnown(value)
	return type(value) ~= "table" or isDynStringAvailable(value.string_id)
end

local function getLabel(action)
	return T(action.label) .. (action.detail and " (" .. T(action.detail) .. ")" or "")
end

------------------------------------------------------------------------------------------------------------
-- The cells of a row, by section, and whether the last one says that somebody is online. A cell of two texts has a link
-- first.

local ROWS = {}

function ROWS.skills(row)
	return { getSkillLocalizedName(getSkillIdFromName(row[1])):toUtf8(), digits(row[2]), digits(row[3]) }
end

function ROWS.fame(row)
	local tribe, civilisation = "uiFame_" .. row[1], "uiFame" .. row[1]:sub(1, 1):upper() .. row[1]:sub(2)
	-- the Marauders have the fame of the black Kami
	if row[1] == "black_kami" then
		civilisation = "uiFameMarauders"
	end
	local name = i18n.hasTranslation(tribe) and T(tribe) or i18n.hasTranslation(civilisation) and T(civilisation) or row[1]
	return { name, digits(row[2]) }
end

function ROWS.missions(row)
	return { row[2], row[3], row[7] == 2 and T("uiFailure") or string.format(T("uiGmStepOf"), digits(row[4]), digits(row[5])) }
end

local function getAnimalName(row)
	-- the slots after the fourth are named after the zigs
	if row[3] == "pet" and row[1] < 4 then
		return T("uiPet") .. " " .. digits(row[1] + 1)
	end
	return T((row[3] == "packer" and "uiPATitlePacker" or "uiPATitleMount") .. digits(row[1] + 1))
end

-- An animal in a bag or not in the world has none
local function hasPlace(row)
	return row[7] ~= 0
end

function ROWS.animals(row)
	local food = row[6] > 0 and string.format("%.0f %%", 100 * row[5] / row[6]) or ""
	local state = getName(ANIMAL_STATES, row[4]):gsub("^%l", string.upper)
	if row[9] ~= "" then
		state = state .. " - " .. (row[4] == "stable" and "" or "~") .. row[9]
	end
	return { getAnimalName(row), state, food }
end

function ROWS.history(row, subject, kind)
	-- what is done to a member is in the history of the player too, and the missions of a guild are in its own
	local action = ACTIONS[kind][row[4]] or ACTIONS.guild[row[4]] or ACTIONS.player[row[4]]
	local text = action and getLabel(action) or row[4]
	if row[5] ~= "" then
		text = text .. ", " .. row[5]
	end
	if row[3] ~= subject.name then
		text = text .. " (" .. removeShardFromName(row[3]) .. ")"
	end
	return { date(row[1], "%d/%m/%Y %H:%M"), removeShardFromName(row[2]), text, row[6] }
end

local function getLastOnline(online, time)
	return online == 1 and T("uiGuildMemberOnline") or date(time)
end

function ROWS.characters(row, subject)
	local guild = row[3] ~= 0 and { row[4], guildId(row[3]) } or { "", T("uiNoGuild") }
	return { { removeShardFromName(row[2]), "(" .. digits(row[1]) .. ")" }, guild, getLastOnline(row[5], subject.lastOnline[row[1]] or row[6]) }, row[5] == 1
end

function ROWS.members(row, subject)
	return { { removeShardFromName(row[2]), "" }, row[3], date(row[4]), getLastOnline(row[5], subject.lastOnline[row[1]] or row[6]) }, row[5] == 1
end

function ROWS.result(row)
	local account = row[3] ~= 0 and row[4] .. " (" .. digits(row[3]) .. ")" or ""
	return { { removeShardFromName(row[2]), "" }, account, row[5], T(row[6] == 1 and "uiGuildMemberOnline" or "uiOffline") }, row[6] == 1
end

------------------------------------------------------------------------------------------------------------
-- Requests

-- name: the one the GM saw when he was asked about an action, the server refuses it when it is another one by now
function GmWindow:send(kind, action, value, reason, name)
	local subject = self.subjects[kind]
	local target = kind == "search" and subject.name or digits(subject.id) .. "\t" .. (name or subject.name)
	local request = sendGmRequest(kind, action, target, value, reason)
	self.requests[request] = { window = kind, time = nltime.getLocalTime() }
	return self.requests[request]
end

-- Asks for a section. Only the newest answer of a section counts.
function GmWindow:load(kind, section, value)
	for number, request in pairs(self.requests) do
		if request.window == kind and request.section == section then
			self.requests[number] = nil
		end
	end
	local request = self:send(kind, section, value or "", "")
	request.section = section
	request.answers = {}
	if section == "characters" or section == "members" then
		-- the new dates come with the list, before or after it
		self.subjects[kind].lastOnline = {}
	end
end

-- /playerinfo without a target: the window waits for a text
local function isEmptySearch(kind, subject)
	return kind == "search" and subject.name == ""
end

function GmWindow:loadTab(kind)
	local subject = self.subjects[kind]
	if subject.tab == "items" then
		self:load(kind, "items", digits(subject.inventory))
	elseif subject.tab ~= "commands" and not isEmptySearch(kind, subject) then
		self:load(kind, subject.tab)
	end
end

function GmWindow:refresh(kind)
	local subject = self.subjects[kind]
	subject.notice = nil
	if subject.tab ~= "overview" and FIRST_TAB[kind] == "overview" then
		self:load(kind, "overview")
	end
	self:loadTab(kind)
	self:showNote(kind)
end

------------------------------------------------------------------------------------------------------------
-- Answers (gm_window.cpp)

function GmWindow:onOpen(order, kind, id, name)
	if order > self.order then
		self.order = order
		self:open(kind, id, name)
	end
end

function GmWindow:onSection(number, name, section, part, parts, rows, items)
	local request = self.requests[number]
	if request == nil or request.answers == nil then
		return
	end
	-- the dates of a list come with its number, and the parts of both in any order
	local received = request.answers[section] or { count = 0 }
	request.answers[section] = received
	if received[part] == nil then
		received.count = received.count + 1
	end
	received[part] = { rows = rows, items = items }
	if received.count < parts then
		-- a long list takes its time, only a pause is no answer
		request.time = nltime.getLocalTime()
		return
	end
	local answer = { rows = {}, items = {}, time = getTimestampHuman("%H:%M:%S") }
	for i = 0, parts - 1 do
		for _, row in ipairs(received[i].rows) do table.insert(answer.rows, row) end
		for _, item in ipairs(received[i].items) do table.insert(answer.items, item) end
	end
	request.answers[section] = nil

	local kind = request.window
	local subject = self.subjects[kind]
	request.answered = request.answered or section == request.section
	-- a part can be lost of the list and of its dates
	if request.answered and next(request.answers) == nil then
		request.time, request.late = nil, nil
		if subject.notice == "uiGmNoAnswer" and not self:isLate(kind) then
			subject.notice = nil
		end
	end
	if section == "lastOnline" then
		for _, row in ipairs(answer.rows) do
			subject.lastOnline[row[1]] = row[2]
		end
		self:showLastOnline(kind, request.section)
		self:showNote(kind)
		return
	end
	subject.name = name
	self:keep(kind, section, answer)
	self:show(kind, section)
	if section == "overview" and subject.fields.deleted then
		self:showOverview(kind)
	end
end

-- True when a section is missing for too long
function GmWindow:isLate(kind)
	for _, request in pairs(self.requests) do
		if request.window == kind and request.late then
			return true
		end
	end
	return false
end

function GmWindow:keep(kind, section, answer)
	local subject = self.subjects[kind]
	if section == "overview" then
		-- the first cell is the name of the field, penalties and outposts have several rows
		subject.fields, subject.penalties, subject.outposts, subject.may = {}, {}, {}, {}
		for _, row in ipairs(answer.rows) do
			subject.fields[row[1]] = row
			if row[1] == "penalty" then
				table.insert(subject.penalties, row)
			elseif row[1] == "outpost" then
				table.insert(subject.outposts, row)
			end
		end
		for i = 2, #(subject.fields.may or {}) do
			subject.may[subject.fields.may[i]] = true
		end
	elseif section == "result" then
		local last = answer.rows[#answer.rows]
		subject.more = last ~= nil and last[1] == "more"
		if subject.more then
			table.remove(answer.rows)
		end
	elseif section == "members" then
		table.sort(answer.rows, function(a, b) return a[2]:lower() < b[2]:lower() end)
	end
	subject.sections[section] = answer
end

-- True when the details of the item are still wanted
function GmWindow:onItem(number)
	local wanted = self.requests[number] ~= nil
	self.requests[number] = nil
	return wanted
end

-- An action is done or refused, or a section is refused. The server tells the GM in his system messages how it went.
-- name: the action or section, empty when he has no right to the windows at all
function GmWindow:onResult(number, ok, name)
	if not ok and name == "" then
		self:closeAll()
		return
	end
	local request = self.requests[number]
	if request == nil then
		return
	end
	self.requests[number] = nil
	if request.section == nil then
		self:refresh(request.window)
	end
	if not ok then
		self.subjects[request.window].notice = "uiGmRefused"
		self:showNote(request.window)
		self:showFoot(request.window)
	end
end

-- Each frame of a window: the requests that take too long, and the strings that have come
function GmWindow:onDraw(kind)
	local subject = self.subjects[kind]
	if subject == nil then
		return
	end
	for _, request in pairs(self.requests) do
		if request.window == kind and request.time and nltime.getLocalTime() - request.time > ANSWER_TIMEOUT then
			request.time = nil
			-- an action without an answer matters more than a section
			if request.section == nil then
				subject.notice = "uiGmResultUnknown"
			else
				request.late = true
				if subject.notice ~= "uiGmResultUnknown" then
					subject.notice = "uiGmNoAnswer"
				end
			end
			self:showNote(kind)
			self:showFoot(kind)
		end
	end
	for id, missing in pairs(subject.strings) do
		if isDynStringAvailable(missing.id) then
			missing.view.text = getDynString(missing.id):toUtf8()
			subject.strings[id] = nil
			self:updateButtons(kind)
		end
	end
end

------------------------------------------------------------------------------------------------------------
-- Windows

-- Shows a player, an account, a guild or a search in its window, whatever it showed before
function GmWindow:open(kind, id, name)
	self:forget(kind)
	self.subjects[kind] = {
		id = id, name = name, tab = FIRST_TAB[kind], sections = {}, lastOnline = {}, strings = {}, may = {},
		inventory = kind == "player" and INVENTORY_BAG or 0, worn = false, page = 0
	}
	local window = getWindow(kind)
	window.localize = false
	window.active = true
	setOnDraw(window, "GmWindow:onDraw('" .. kind .. "')")
	setTopWindow(window)
	if kind == "player" then
		for i = 0, PLAYER_TABS - 1 do
			getPart(kind, "tabs:tab" .. i).frozen = false
		end
		for _, penalty in ipairs({ "chat", "universe", "move" }) do
			getBody(kind, "commands:lines:" .. penalty .. ":minutes:eb").input_string = tostring(DEFAULT_MINUTES)
		end
	elseif kind == "guild" then
		getBody(kind, "members:new:player:eb").input_string = ""
	elseif kind == "search" then
		local box = getPart(kind, "search:text:eb")
		box.input_string = name
		box.cursor_pos = #name
		if name == "" then
			runAH(nil, "set_keyboard_focus", "target=" .. box.id)
		end
	end
	if ITEMS[kind] then
		getPart(kind, "tabs").selection = 0
		getBody(kind, INVENTORIES[kind]).selection = 0
	end
	self:loadTab(kind)
	self:show(kind)
end

function GmWindow:search()
	local text = getPart("search", "search:text:eb").input_string:match("^%s*(.-)%s*$")
	if text ~= "" then
		self:open("search", 0, text)
	end
end

-- Empties a window before it shows somebody else. What is still on its way for it is dropped.
function GmWindow:forget(kind)
	if self.subjects[kind] == nil then
		return
	end
	self.subjects[kind] = nil
	for number, request in pairs(self.requests) do
		if request.window == kind then
			self.requests[number] = nil
		end
	end
	self:closeQuestionOf(kind)
	for _, section in ipairs(TABLES[kind]) do
		self:clearRows(kind, section)
	end
	for _, line in ipairs(LINES[kind] or {}) do
		getBody(kind, "overview:lines:" .. line).active = false
	end
	if ITEMS[kind] then
		self:showSlots(kind, {}, 0)
	end
	if kind == "guild" then
		self:showGuildHead("", "", "0")
	end
end

function GmWindow:closeAll()
	for kind in pairs(FIRST_TAB) do
		if self.subjects[kind] then
			self:forget(kind)
			getWindow(kind).active = false
		end
	end
end

-- Another shard or character: the opening numbers start again
function GmWindow:reset()
	self:closeAll()
	self.requests = {}
	self.order = 0
end

function GmWindow:selectTab(kind, tab)
	local subject = self.subjects[kind]
	if subject and subject.tab ~= tab then
		subject.tab = tab
		-- the items have no time in the window, old ones would look like those of now
		subject.sections.items = nil
		-- the overview too: the state and the actions belong to what the tab shows
		self:refresh(kind)
		self:show(kind)
	end
end

function GmWindow:selectInventory(kind, inventory, worn)
	local subject = self.subjects[kind]
	if subject and (subject.inventory ~= inventory or subject.worn ~= worn) then
		subject.inventory, subject.worn, subject.page = inventory, worn, 0
		subject.sections.items = nil
		self:refresh(kind)
		self:show(kind)
	end
end

function GmWindow:turnPage(kind, step)
	self.subjects[kind].page = self.subjects[kind].page + step
	self:showItems(kind)
end

function GmWindow:openItem(kind, caller)
	local subject = self.subjects[kind]
	local item = subject.slots[subject.page * PAGE_SLOTS + tonumber(caller.id:match("(%d+)$"))]
	if item then
		self:load(kind, "item", digits(subject.inventory) .. "\t" .. digits(item.slot) .. "\t" .. item.id)
	end
end

-- The names in the tables and overviews: a player, a guild or an account
function GmWindow:openLink(caller)
	local kind, path = caller.id:match("^ui:interface:gm_(%a+):content:page:main:body:(.*)$")
	local subject = self.subjects[kind]
	local section, index, column = path:match("^(%a+):rows:r(%d+):c(%d)$")
	if section == nil then
		local fields = subject.fields
		if path == "overview:lines:username" then
			self:open("account", fields.uid[2], fields.username[2])
		elseif path == "overview:lines:guild" then
			self:open("guild", fields.guild[2], fields.guild[3])
		else
			self:open("player", fields.leader[2], fields.leader[3])
		end
		return
	end
	local row = subject.sections[section].rows[tonumber(index)]
	if section == "characters" and column == "2" then
		if row[3] ~= 0 then
			self:open("guild", row[3], row[4])
		end
	else
		self:open("player", row[1], row[2])
	end
end

-- The mouse is on the marker of an animal
function GmWindow:showAnimalMap(caller)
	local index = caller.id:match(":rows:r(%d+):")
	local row = self.subjects.player.sections.animals.rows[tonumber(index)]
	game:animalShowTooltipMapAt("gm" .. index, row[7], row[8], getAnimalName(row))
end

-- The missions, animals and members: the buttons under the table work on the selected one
function GmWindow:selectRow(caller)
	local kind, section, index = caller.id:match("^ui:interface:gm_(%a+):.*:(%a+):rows:r(%d+)")
	local subject = self.subjects[kind]
	local rows = getBody(kind, section .. ":rows").id .. ":r"
	if subject.selected then
		setDbProp(rows .. subject.selected .. ":bgcolor", 0)
	end
	subject.selected = tonumber(index)
	setDbProp(rows .. index .. ":bgcolor", SELECTED)
	self:updateButtons(kind)
end

------------------------------------------------------------------------------------------------------------
-- Content

-- section: the one that has new content, nil when the window shows another tab
function GmWindow:show(kind, section)
	local subject = self.subjects[kind]
	local title = T(TITLES[kind])
	if kind ~= "search" then
		title = title .. ": " .. removeShardFromName(subject.name) .. (kind == "account" and " (" .. digits(subject.id) .. ")" or "")
	end
	getWindow(kind).title = title
	if section == nil or section == subject.tab then
		if subject.tab == "overview" then
			self:showOverview(kind)
		elseif subject.tab == "items" then
			self:showItems(kind)
		elseif subject.tab ~= "commands" then
			self:showRows(kind, subject.tab)
		end
	end
	self:showNote(kind)
	self:showFoot(kind)
	self:updateButtons(kind)
end

-- What the GM has to know about all that the window shows, and how his last request went
function GmWindow:showNote(kind)
	local subject = self.subjects[kind]
	local fields = subject.fields or {}
	local texts = {}
	if fields.deleted then
		table.insert(texts, T("uiGmDeleted"))
	elseif fields.saved and fields.state[2] == "off" then
		table.insert(texts, string.format(T("uiGmOfflineSave"), date(fields.saved[2], "%d/%m/%Y %H:%M")))
	elseif fields.state and fields.state[2] ~= "on" then
		table.insert(texts, getName(STATES, fields.state[2]))
	end
	if fields.team then
		table.insert(texts, T("uiGmTeamGuild"))
	elseif fields.proxy then
		table.insert(texts, T("uiGmProxyGuild"))
	end
	if kind == "search" and subject.sections.result and #subject.sections.result.rows == 0 then
		table.insert(texts, T("uiTargetErrorCmd"))
	end
	if subject.more then
		table.insert(texts, T("uiGmMoreResults"))
	end
	if subject.notice then
		table.insert(texts, T(subject.notice))
	end
	local text = getPart(kind, "note:text")
	text.text = table.concat(texts, "\n")
	text.active = #texts > 0
end

function GmWindow:showFoot(kind)
	local subject = self.subjects[kind]
	local answer = subject.sections[subject.tab]
	local left, right = "", ""
	if isEmptySearch(kind, subject) then
		left = T("uiGmSearchHint")
	elseif answer == nil then
		if subject.tab ~= "commands" and subject.notice == nil then
			left = T("uiLoading")
		end
	elseif subject.tab == "history" then
		left = T("uiGmNewestFirst")
	elseif subject.tab == "items" then
		left, right = T("uiGmClickItem"), T("uiGmViewOnly")
		if subject.fields and kind == "guild" then
			left = T("uiMoney") .. ": " .. thousands(subject.fields.money[2])
		end
	elseif kind == "account" then
		left = T("uiGmClickCharacter")
	elseif kind == "search" then
		left = T("uiGmSearchHint")
	else
		left = string.format(T("uiGmAsOf"), answer.time)
	end
	getPart(kind, "main:foot:left").text = left
	getPart(kind, "main:foot:right").text = right
end

function GmWindow:showLine(kind, id, text, link)
	local line = getBody(kind, "overview:lines:" .. id)
	line.active = text ~= nil
	if text then
		line:find("text").text = text
		if link then
			line:find("link").text = link
		end
	end
end

function GmWindow:showOverview(kind)
	local subject = self.subjects[kind]
	local fields = subject.fields
	if fields == nil then
		return
	end
	if kind == "guild" then
		self:showGuild(subject, fields)
	else
		self:showPlayer(subject, fields)
	end
end

local function pair(row)
	return row and digits(row[2]) .. " / " .. digits(row[3])
end

function GmWindow:showPlayer(subject, fields)
	if fields.deleted then
		for i = 0, PLAYER_TABS - 1 do
			getPart("player", "tabs:tab" .. i).frozen = i ~= HISTORY_TAB
		end
		getPart("player", "tabs").selection = HISTORY_TAB
		return
	end

	local penalties = {}
	for _, row in ipairs(subject.penalties) do
		table.insert(penalties, string.format(T("uiGmTimeLeft"), getName(PENALTIES, row[2]), minutesLeft(row[3]), removeShardFromName(row[4])))
	end
	self:showLine("player", "name", removeShardFromName(subject.name) .. " (" .. digits(subject.id) .. ")")
	self:showLine("player", "username", fields.username and "(" .. digits(fields.uid[2]) .. ")", fields.username and fields.username[2])
	self:showLine("player", "state", getName(STATES, fields.state[2]))
	getBody("player", "overview:lines:state:text").color = fields.state[2] == "on" and ONLINE_COLOR or OFFLINE_COLOR
	self:showLine("player", "penalty", #penalties > 0 and table.concat(penalties, "\n") or nil)
	self:showLine("player", "title", fields.title and fields.title[2])
	self:showLine("player", "race", fields.race and fields.race[2] .. ", " .. fields.gender[2])
	self:showLine("player", "position", fields.position and digits(fields.position[2]) .. ", " .. digits(fields.position[3]))
	for _, score in ipairs({ "hp", "sap", "sta", "focus" }) do
		self:showLine("player", score, pair(fields[score]))
	end
	self:showLine("player", "money", fields.money and thousands(fields.money[2]))
	self:showLine("player", "guild", fields.guild and guildId(fields.guild[2]) .. ", " .. fields.guild[4], fields.guild and fields.guild[3])
end

function GmWindow:showGuildHead(name, description, icon)
	getBody("guild", "overview:head:names:name").text = name
	getBody("guild", "overview:head:names:description").text = description
	-- the icon has more bits than a number of Lua
	runAH(nil, "set", "dblink=UI:TEMP:GM_GUILD:ICON|value=" .. icon)
end

function GmWindow:showGuild(subject, fields)
	self:showGuildHead(subject.name .. " " .. guildId(subject.id), fields.description[2], digits(fields.icon[2]))
	local outposts = {}
	for _, row in ipairs(subject.outposts) do
		table.insert(outposts, runExpr("getOutpostName(" .. digits(row[2]) .. ")"))
	end
	self:showLine("guild", "leader", fields.leader and "", fields.leader and removeShardFromName(fields.leader[3]))
	self:showLine("guild", "members", string.format(T("uiGmMembersOf"), digits(fields.members[2]), digits(fields.members[3]), digits(fields.members[4])))
	self:showLine("guild", "money", thousands(fields.money[2]))
	self:showLine("guild", "created", date(fields.created[2]))
	self:showLine("guild", "cult", fields.cult[2])
	self:showLine("guild", "civilisation", fields.civilisation[2])
	-- another shard does not tell its outposts
	self:showLine("guild", "outpost", #outposts > 0 and table.concat(outposts, ", ") or not fields.proxy and T("uiGuildInfoCharge2") or nil)
end

function GmWindow:clearRows(kind, section)
	local box = getBody(kind, section .. ":rows")
	for i = box:getNumGroups() - 1, 0, -1 do
		box:delGroup(box:getGroup(i))
	end
end

function GmWindow:showRows(kind, section)
	local subject = self.subjects[kind]
	local box = getBody(kind, section .. ":rows")
	subject.selected = nil
	subject.strings = {}
	self:clearRows(kind, section)
	if subject.sections[section] == nil then
		return
	end
	for i, row in ipairs(subject.sections[section].rows) do
		local group = createGroupInstance("gm_row_" .. section, box.id, { id = "r" .. i })
		box:addGroup(group)
		local cells, online = ROWS[section](row, subject, kind)
		for column, value in ipairs(cells) do
			local cell = group:find("c" .. column)
			if type(value) == "table" and value.string_id == nil then
				cell:find("link").text = value[1]
				value = value[2]
			end
			setText(subject, cell:find("text"), value)
		end
		if online then
			group:find("c" .. #cells):find("text").color = ONLINE_COLOR
		end
		if section == "animals" then
			group:find("map").active = hasPlace(row)
		end
	end
end

-- The dates come after the rows, which stay as they are: one can be selected by now
function GmWindow:showLastOnline(kind, section)
	local subject = self.subjects[kind]
	if section ~= subject.tab or subject.sections[section] == nil then
		return
	end
	for i, row in ipairs(subject.sections[section].rows) do
		local cells = ROWS[section](row, subject, kind)
		getBody(kind, section .. ":rows:r" .. i .. ":c" .. #cells .. ":text").text = cells[#cells]
	end
end

-- Writes a page of the slots into the database of the list
function GmWindow:showSlots(kind, slots, page)
	for i = 0, PAGE_SLOTS - 1 do
		local item = slots[page * PAGE_SLOTS + i]
		local slot = ITEMS[kind] .. ":" .. i .. ":"
		setDbProp(slot .. "QUALITY", item and item.quality or 0)
		setDbProp(slot .. "QUANTITY", item and item.quantity or 0)
		setDbProp(slot .. "WEIGHT", item and item.weight or 0)
		setDbProp(slot .. "USER_COLOR", item and item.color or 0)
		setDbProp(slot .. "NAMEID", item and item.name or 0)
		setDbProp(slot .. "ENCHANT", item and item.enchant or 0)
		setDbProp(slot .. "RM_CLASS_TYPE", item and item.rm_class or 0)
		setDbProp(slot .. "RM_FABER_STAT_TYPE", item and item.rm_stat or 0)
		setDbProp(slot .. "SHEET", item and item.sheet or 0)
	end
end

function GmWindow:showItems(kind)
	local subject = self.subjects[kind]
	local answer = subject.sections.items
	local count = answer and answer.rows[1][1] or 0
	subject.slots = {}
	if subject.worn then
		-- what is worn lies in the bag too
		count = 0
		for _, item in ipairs(answer and answer.items or {}) do
			if item.worn then
				subject.slots[count] = item
				count = count + 1
			end
		end
	else
		for _, item in ipairs(answer and answer.items or {}) do
			subject.slots[item.slot] = item
		end
	end
	self:showSlots(kind, subject.slots, subject.page)

	local pages = math.ceil(count / PAGE_SLOTS)
	local pager = getBody(kind, "items:pages")
	pager.active = pages > 1
	pager:find("text").text = string.format("%.0f / %.0f", subject.page + 1, pages)
	pager:find("previous").frozen = subject.page == 0
	pager:find("next").frozen = subject.page + 1 >= pages
	if kind == "guild" then
		for column, line in ipairs({ "view", "put", "take" }) do
			local grade = getBody(kind, "items:lines:" .. line)
			grade.active = answer ~= nil
			grade:find("text").text = answer and answer.rows[1][column + 1] or ""
		end
	end
end

------------------------------------------------------------------------------------------------------------
-- Actions

local function getMinutes(action)
	return tonumber(getBody("player", action.where .. ":minutes:eb").input_string) or 0
end

function GmWindow:isPossible(kind, name)
	local subject = self.subjects[kind]
	local action = ACTIONS[kind][name]
	if not subject.may[name] or action.row and (subject.tab ~= action.row or subject.selected == nil) then
		return false
	end
	local row = action.row and subject.sections[action.row].rows[subject.selected]
	-- the question has to name the mission
	if action.row == "missions" and not isKnown(row[2]) then
		return false
	end
	if action.row == "missions" and row[7] ~= 0 and name ~= "removeMission" then
		return false
	end
	if name == "teleportToAnimal" then
		return hasPlace(row)
	elseif action.row == "animals" and row[4] == "dead" then
		return false
	end
	if action.minutes then
		local minutes = getMinutes(action)
		return minutes >= 1 and minutes <= MAX_MINUTES
	end
	return name ~= "add" or not isBlank(getBody("guild", "members:new:player:eb").input_string)
end

function GmWindow:updateButtons(kind)
	if self.subjects[kind] == nil then
		return
	end
	for name, action in pairs(ACTIONS[kind] or {}) do
		getBody(kind, action.where .. ":" .. name).frozen = not self:isPossible(kind, name)
	end
end

-- The question and the value of an action, both for what is shown now
function GmWindow:describe(kind, name)
	local subject = self.subjects[kind]
	local action = ACTIONS[kind][name]
	local target = removeShardFromName(subject.name)
	local row = action.row and subject.sections[action.row].rows[subject.selected]
	if action.minutes then
		local minutes = getMinutes(action)
		return string.format(T(action.text), target, digits(minutes)), digits(minutes * 60)
	elseif action.text then
		return string.format(T(action.text), target), ""
	elseif action.row == "missions" then
		return T(action.label) .. ": " .. getText(row[2]) .. " (" .. target .. ")?", digits(row[1]) .. "\t" .. digits(row[6])
	elseif action.row == "animals" then
		return T(action.label) .. ": " .. getAnimalName(row) .. " (" .. target .. ")?", digits(row[1]) .. "\t" .. digits(row[2])
	elseif action.row == "members" then
		local member = removeShardFromName(row[2])
		local value = digits(row[1]) .. "\t" .. row[2]
		if name == "remove" then
			return string.format(T("uiGmAskRemove"), member, row[3], target), value
		elseif name == "leader" then
			local leader = subject.fields.leader
			local text = string.format(T("uiGmAskLeader"), member, target)
			if leader then
				text = text .. "\n" .. string.format(T("uiGmOldLeader"), removeShardFromName(leader[3]))
			end
			return text, value .. "\t" .. (leader and digits(leader[2]) or "0")
		end
		return T(action.label) .. ": " .. member .. " (" .. target .. ")?", value
	elseif name == "add" then
		local player = getBody("guild", "members:new:player:eb").input_string
		return T(action.label) .. ": " .. player .. " (" .. target .. ")?", player
	end
	return getLabel(action) .. ": " .. target .. "?", ""
end

function GmWindow:ask(kind, name)
	if not self:isPossible(kind, name) then
		return
	end
	local subject = self.subjects[kind]
	local action = ACTIONS[kind][name]
	local text, value = self:describe(kind, name)
	self.question = { window = kind, name = name, value = value, subject = subject.name }

	getPart("question", "text").text = text
	getPart("question", "value").active = action.edit == true
	local old = name == "description" and subject.fields.description[2] or name == "rename" and removeShardFromName(subject.name) or ""
	getPart("question", "value:eb").input_string = old
	local grades = getPart("question", "grade")
	grades.active = name == "grade"
	if grades.active then
		local current = subject.sections.members.rows[subject.selected][3]
		grades:resetTexts()
		grades.selection = 0
		for i, grade in ipairs(GRADES) do
			local label = T("uiGuild" .. grade)
			grades:addText(label)
			if label == current then
				grades.selection = i - 1
			end
		end
	end
	getPart("question", "reason").active = action.reason == true
	getPart("question", "reason:edit:eb").input_string = ""
	getPart("question", "buttons:confirm").hardtext = action.label
	local window = getWindow("question")
	window.title = action.label
	window.active = true
	setTopWindow(window)
	self:updateQuestion()
end

function GmWindow:isAnswered()
	local action = ACTIONS[self.question.window][self.question.name]
	if action.reason and isBlank(getPart("question", "reason:edit:eb").input_string) then
		return false
	end
	return not action.edit or action.mayBeEmpty or not isBlank(getPart("question", "value:eb").input_string)
end

function GmWindow:updateQuestion()
	if self.question then
		getPart("question", "buttons:confirm").frozen = not self:isAnswered()
	end
end

function GmWindow:confirm()
	if self.question == nil or not self:isAnswered() then
		return
	end
	local question = self.question
	local action = ACTIONS[question.window][question.name]
	local value = question.value
	if action.edit then
		value = getPart("question", "value:eb").input_string
	elseif question.name == "grade" then
		value = value .. "\t" .. GRADES[getPart("question", "grade").selection + 1]
	end
	self:send(question.window, question.name, value, action.reason and getPart("question", "reason:edit:eb").input_string or "", question.subject)
	self:closeQuestion()
end

function GmWindow:closeQuestion()
	self.question = nil
	getWindow("question").active = false
end

function GmWindow:closeQuestionOf(kind)
	if self.question and self.question.window == kind then
		self:closeQuestion()
	end
end
