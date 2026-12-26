-- Covers: profile.lua, profile.xml, and the tab "Info" of info_player.xml. Run from any folder: lua ryzom/client/tests/lua/profile_test.lua

local folder = arg[0]:match("^(.*)/[^/]*$") or "."
local data = folder .. "/../../data/gamedev/interfaces_v3/"
dofile(folder .. "/fake_interface.lua")
dofile(folder .. "/fake_emojis.lua")

------------------------------------------------------------------------------------------------------------
-- What the client gives

function getClientCfg() return "fr" end
i18n = { get = function(key) return key == "uiProfileTooLong" and "<%s> too long" or "{" .. key .. "}" end }

local time = 100000
nltime = { getLocalTime = function() return time end }

local privileges, ownTitle = nil, "Refugee"
function getPlayerPrivs() if privileges then return privileges end end
function getPlayerTitle() return ownTitle end
function getTitleName(id, women)
	assert(women == false)
	return id == "homin" and "Homin" or "<NotExist:" .. id .. ">"
end

local topWindow, actions, logs, calls = nil, {}, {}, {}
function setTopWindow(window) topWindow = window.id end
function runAH(caller, handler, params) table.insert(actions, handler .. " " .. params) end
function debugInfo(text) table.insert(logs, text) end

RyzomApi = {}
function RyzomApi:get(path, params, callback)
	table.insert(calls, { path = path, params = params, callback = callback })
	return calls[#calls]
end
function RyzomApi:cancel(call)
	for i = #calls, 1, -1 do
		if calls[i] == call then table.remove(calls, i) end
	end
end
function RyzomApi:post(path, texts, callback) table.insert(calls, { path = path, data = texts, callback = callback }) end

dofile(data .. "bbcode.lua")
dofile(data .. "ui_links.lua")
dofile(data .. "api_binding.lua")
dofile(data .. "profile.lua")
FakeInterface.load({ data .. "widgets.xml", data .. "profile.xml", data .. "info_player.xml" }, { "info_player_skills", "profile_player" })

------------------------------------------------------------------------------------------------------------

local failures, checks = 0, 0
local function equal(name, value, expected)
	checks = checks + 1
	if value ~= expected then
		failures = failures + 1
		print("FAILED: " .. name .. "\n    expected: " .. tostring(expected) .. "\n    got:      " .. tostring(value))
	end
end

local OWN = "ui:interface:info_player_skills:content:webinfos:profile:"
local OTHER = "ui:interface:profile_player:content:profile:"
local TAB = "ui:interface:info_player_skills:content:webinfos"

local function shown(profile)
	local text = ""
	for _, id in ipairs({ "message", "view", "form" }) do
		text = text .. (getUI(profile .. id).active and id .. " " or "")
	end
	return text
end

local function lines(profile)
	local text = ""
	for _, id in ipairs({ "notes:note", "body:infos:birthday", "body:infos:parents", "body:infos:marriedwith", "body:infos:childrens" }) do
		local line = getUI(profile .. "view:" .. id)
		text = text .. (line.active and line.text or "-") .. " "
	end
	return text
end

-- One frame after a while: a window that opens is read
local function draw()
	time = time + 1000
	FakeInterface.draw()
end

-- The window stays on the screen
local function wait(milliseconds)
	for _ = 1, milliseconds / 100 do
		time = time + 100
		FakeInterface.draw()
	end
end

local function lastCall()
	local call = table.remove(calls)
	equal("one call at a time", #calls, 0)
	return call or {}
end

local function profile(changes)
	local answer = {
		player = "Bob", version = "v1", fullname = "", avatar = "", avatar_url = "https://host/Bob.png",
		title_id = "homin", title = "Old title", birthday = "", parents = "", marriedwith = "", childrens = "", biography = ""
	}
	for name, value in pairs(changes or {}) do answer[name] = value end
	return answer
end

-- The page is shown: its note is read. Returns what was asked.
local function readNote(answer, problem)
	wait(100)
	local call = lastCall()
	equal("address of the note", call.path, "/ryzom/v1/profile/note")
	call.callback(answer, problem)
	return call.params
end

equal("nothing wrong in the XML", table.concat(logs, "\n"), "")

------------------------------------------------------------------------------------------------------------
-- The player connected

local prepared = 0
RingPlayerInfo = { initRingStatPlayer = function() prepared = prepared + 1 end }

-- The window opens on another tab: the calls that are ready, the page then its note
local function openWindow()
	FakeInterface.runProc("progression_proc_active")
	local note, page = table.remove(calls), table.remove(calls)
	equal("two calls for a window", #calls, 0)
	return page or {}, note or {}
end

getUI("ui:interface:info_player_skills").active = true
getUI(TAB).active = false
game = {}
FakeInterface.runProc("progression_proc_active")
equal("nothing is read while the game loads", #calls, 0)
game.InGameDbInitialized = true
local call, note = openWindow()
equal("the rest of the opening is done", prepared, 2)
equal("address", call.path .. " " .. note.path, "/api/v1/profile /ryzom/v1/profile/note")
equal("the identity says who he is, and whose note it is", tostring(call.params.player) .. tostring(note.params.player), "nilnil")
FakeInterface.runProc("progression_proc_active")
getUI(TAB).active = true
draw()
equal("no other call while the first one is in progress", #calls, 0)

-- the signs in a text that waits
local function signs(ui)
	local _, count = (rawget(ui, "html") or ui.text):gsub("\226[\180\181][\128-\191]", "")
	return ui.active and count or "-"
end
local HEAD = "view:head:names:"
equal("the page is there before the answer", shown(OWN) .. lines(OWN), "view - - - - - ")
equal("name, title of the game, biography", signs(getUI(OWN .. HEAD .. "name")) .. " " .. getUI(OWN .. HEAD .. "titles:title").text .. " " .. signs(getUI(OWN .. "view:body:biography")), "10 Refugee 130")
equal("avatar that waits", getUI(OWN .. "view:head:avatar").texture, "https://app.ryzom.com/app_profile/favicon.png")

call.callback(profile({ birthday = "Tria", childrens = "Zoe", biography = "[b]x[/b]" }))
equal("page", shown(OWN), "view ")
note.callback({ player = "Bob", version = "n1", note = "" })
equal("empty lines are hidden", lines(OWN), "- Tria - - Zoe ")
equal("name of the character without a full name", getUI(OWN .. "view:head:names:name").text, "Bob")
equal("title given by the game", getUI(OWN .. "view:head:names:titles:title").text, "Refugee")
equal("avatar", getUI(OWN .. "view:head:avatar").texture, "https://host/Bob.png")
equal("biography", rawget(getUI(OWN .. "view:body:biography"), "html"), BBCode:toPage("[b]x[/b]"))
equal("buttons", tostring(getUI(OWN .. "view:head:names:edit").active) .. tostring(getUI(OWN .. "view:head:names:edit_title").active) .. tostring(getUI(OWN .. "view:head:rewards").active), "truetruefalse")

ArkMissionCatalog = { window_id = "ui:interface:profile_player" }
function ArkMissionCatalog:OpenCat(name) self.opened = name end
FakeInterface.act(OWN .. "view:head:names:titles", "click")
equal("catalog of the titles", ArkMissionCatalog.opened .. " " .. topWindow, "title ui:interface:profile_player")
FakeInterface.act(OWN .. "view:head:names:edit_title", "click")
equal("catalog again, by the button", topWindow, "ui:interface:profile_player")
getUI("ui:interface:profile_player").active = false

FakeInterface.act(OWN .. "view:head:names:edit", "click")
equal("form", shown(OWN), "form ")
equal("no emoji in an address", tostring(getUI(OWN .. "form:fields:lines:line_avatar:buttons").active) .. tostring(getUI(OWN .. "form:fields:lines:line_parents:buttons").active), "falsetrue")
local FIELDS = { "fullname", "avatar", "birthday", "parents", "marriedwith", "childrens", "biography" }
local function box(field) return getUI(OWN .. "form:fields:" .. (field == "biography" and "" or "lines:line_" .. field .. ":") .. field .. ":eb") end
for _, field in ipairs(FIELDS) do
	box(field).input_string = field == "parents" and "👽 & co" or field
end
FakeInterface.act(OWN .. "form:buttons:save", "click")
call = lastCall()
equal("save", call.path, "/app/v1/profile")
local sent = {}
for name, value in pairs(call.data) do table.insert(sent, name .. "=" .. value) end
table.sort(sent)
equal("fields", table.concat(sent, " "), "avatar=avatar biography=biography birthday=birthday childrens=childrens fullname=fullname "
	.. "marriedwith=marriedwith parents=:alien: & co")

call.callback(nil, { status = 422, reason = "too_long", field = "childrens", detail = "for the developers" })
equal("refused", shown(OWN) .. getUI(OWN .. "message").text, "message form <{uiProfileChildren}> too long")
FakeInterface.act(OWN .. "form:buttons:save", "click")
lastCall().callback(profile({ fullname = "Bob the Great", version = "v2" }))
equal("saved", shown(OWN) .. getUI(OWN .. "view:head:names:name").text, "view Bob the Great")

FakeInterface.act(OWN .. "view:head:names:edit", "click")
box("fullname").input_string = "Bobby"
wait(600)
FakeInterface.act(OWN .. "form:buttons:cancel", "click")
equal("cancel", shown(OWN) .. box("fullname").input_string, "view Bob the Great")
lastCall().callback({ same = true })
equal("version of the note", readNote({ same = true }).known, "n1")

-- closed with the form open and nothing typed
FakeInterface.act(OWN .. "view:head:names:edit", "click")
ownTitle = "Hero"
draw()
call = lastCall()
equal("version known", call.params.known, "v2")
call.callback({ same = true })
equal("opened again on the page, with the new title", shown(OWN) .. getUI(OWN .. "view:head:names:titles:title").text, "view Hero")
readNote(nil, { reason = "timeout" })
equal("a note that is not read says nothing", shown(OWN) .. lines(OWN), "view - - - - - ")

-- the game changes the title while the page is on the screen
ownTitle = "Legend"
FakeInterface.changeValue("UI:VARIABLES:PLAYER_TITLE")
equal("the title follows the game, without any call", getUI(OWN .. "view:head:names:titles:title").text .. #calls, "Legend0")
equal("the page stays", shown(OWN) .. getUI(OWN .. "view:head:names:name").text, "view Bob the Great")

-- opened again on another tab, and the answers come before the player goes to the page
getUI(TAB).active = false
time = time + 1000
call, note = openWindow()
equal("versions known", call.params.known .. note.params.known, "v2n1")
call.callback(profile({ fullname = "Bob the Greatest", version = "v3" }))
note.callback({ same = true })
getUI(TAB).active = true
draw()
equal("nothing to wait for", shown(OWN) .. getUI(OWN .. "view:head:names:name").text, "view Bob the Greatest")
for _ = 1, 2 do
	table.remove(calls, 1).callback({ same = true })
end

-- a form that waits is not read again
FakeInterface.act(OWN .. "view:head:names:edit", "click")
box("fullname").input_string = "Typed"
FakeInterface.runProc("progression_proc_active")
equal("only the note, the form waits", #calls .. calls[1].path, "1/ryzom/v1/profile/note")
lastCall().callback({ same = true })
FakeInterface.act(OWN .. "form:buttons:cancel", "click")
lastCall().callback({ same = true })
getUI(TAB).active = false

------------------------------------------------------------------------------------------------------------
-- Titles

ownTitle = ""
equal("own title of the API", Profile:getOwnTitle("Old title", { title_id = "homin" }), "Homin")
equal("no title", Profile:getOwnTitle("", { version = "v1" }), "{uiProfileNoTitle}")
equal("title that the game has not given yet", Profile:getOwnTitle("", { player = "" }), "")
ownTitle = "<NotExist:x>"
equal("own title unknown to the client", Profile:getOwnTitle("Old title", { title_id = "x" }), "Old title")
equal("title in the language of the client", Profile:getTitle("Old title", { title_id = "homin" }), "Homin")
equal("title unknown to the client", Profile:getTitle("Old title", { title_id = "x" }), "Old title")
equal("title without a name", Profile:getTitle("Old title", { title_id = "" }), "Old title")

------------------------------------------------------------------------------------------------------------
-- Problems

local function problem(changes) return Profile:getProblemText("text", changes) end
equal("unknown player", problem({ status = 404 }), "{uiProfileUnknown}")
equal("no answer", problem({ reason = "timeout" }), "{uiProfileUnavailable}")
equal("wrong characters", problem({ status = 422, reason = "bad_chars", field = "parents" }), "{uiProfileBadChars}")
equal("unknown field", problem({ status = 422, reason = "too_long", field = "color" }), "<?> too long")

------------------------------------------------------------------------------------------------------------
-- Another player

Profile:open("Zed")
draw()
call = lastCall()
equal("player", call.params.player, "Zed")
equal("window", tostring(getUI("ui:interface:profile_player").active) .. " " .. topWindow, "true ui:interface:profile_player")
equal("page of another before the answer", shown(OTHER) .. lines(OTHER) .. getUI(OTHER .. HEAD .. "name").text, "view - - - - - Zed")
equal("his title and his biography", signs(getUI(OTHER .. HEAD .. "titles:title")) .. " " .. signs(getUI(OTHER .. "view:body:biography")), "15 130")
call.callback(profile({ player = "Zed" }))
equal("whose note", readNote({ player = "Zed", version = "n2", note = "Owes me 3 kamis" }).player, "Zed")
equal("page of another", shown(OTHER) .. lines(OTHER), "view Owes me 3 kamis - - - - ")
equal("no sign left without a biography", signs(getUI(OTHER .. "view:body:biography")), "-")
equal("his title", getUI(OTHER .. "view:head:names:titles:title").text, "Homin")
equal("read only", tostring(getUI(OTHER .. "view:head:names:edit").active) .. tostring(getUI(OTHER .. "view:head:names:edit_title").active) .. tostring(getUI(OTHER .. "view:head:rewards").active), "falsefalsefalse")
FakeInterface.act(OTHER .. "view:head:names:titles", "click")

privileges = ":GM:"
getUI(OTHER .. "view:body:scroll_bar").value = 300
Profile:open("Ghost")
equal("from the top", getUI(OTHER .. "view:body:scroll_bar").value, 0)
equal("the previous one is not shown", shown(OTHER), "")
equal("nor his note", lines(OTHER), "- - - - - ")
draw()
lastCall().callback(nil, { status = 404 })
equal("unknown one", shown(OTHER) .. getUI(OTHER .. "message").text, "message {uiProfileUnknown}")

Profile:open("Zed")
draw()
equal("already known", shown(OTHER) .. lastCall().params.known, "view v1")
equal("note already known", readNote({ same = true }).known .. lines(OTHER), "n2Owes me 3 kamis - - - - ")
FakeInterface.act(OTHER .. "view:head:rewards", "click")
equal("rewards", table.concat(actions, ","), "show_hide profile|pname=Zed|ptype=1|web=1")
Profile:open("zed")
equal("closed by the same button", getUI("ui:interface:profile_player").active, false)

-- several players in a row: only the last one is asked, then his note
for _, name in ipairs({ "Ann", "Ben", "Cid" }) do
	Profile:open(name)
	wait(200)
end
equal("only the last player is asked", #calls .. calls[1].params.player .. calls[2].params.player .. calls[1].path .. calls[2].path, "2CidCid/api/v1/profile/ryzom/v1/profile/note")
table.remove(calls).callback({ player = "Cid", version = "n3", note = "" })
lastCall().callback(profile({ player = "Cid" }))
equal("and shown", getUI(OTHER .. HEAD .. "name").text .. shown(OTHER), "Cidview ")
Profile:open("Cid")

for groups, given in pairs({ [":EG:"] = true, [":EM:"] = true, [":SEM:"] = true, [":GM:"] = true, [":SGM:"] = true, [":OBSERVER:DEV:"] = true, [":VG:"] = false, [":DEVX:"] = false, [""] = false }) do
	privileges = groups
	Profile:open("Zed")
	equal("rewards for " .. groups, getUI(OTHER .. "view:head:rewards").active, given)
	Profile:open("Zed")
end

print(failures == 0 and "OK: " .. checks .. " checks" or "FAILED: " .. failures .. " of " .. checks)
os.exit(failures == 0 and 0 or 1)
