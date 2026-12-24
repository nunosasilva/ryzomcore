-- Covers: ui_links.lua, api_binding.lua, with the edit box of widgets.xml. Run from any folder: lua ryzom/client/tests/lua/api_binding_test.lua

local folder = arg[0]:match("^(.*)/[^/]*$") or "."
local data = folder .. "/../../data/gamedev/interfaces_v3/"
dofile(folder .. "/fake_interface.lua")
dofile(folder .. "/fake_emojis.lua")

------------------------------------------------------------------------------------------------------------
-- What the client gives

i18n = { get = function(key) return "{" .. key .. "}" end }
function getClientCfg() return "en" end

local time = 100000
nltime = { getLocalTime = function() return time end }

local logs, actions, calls = {}, {}, {}
function debugInfo(text) table.insert(logs, text) end
function runAH(caller, handler, params) table.insert(actions, handler .. " " .. params .. " from " .. caller.id) end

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

Format = { upper = function(self, value, answer) return value:upper() .. "/" .. tostring(answer.level) end }
function getProblem(text, problem) return problem.status .. ": " .. text end

dofile(data .. "bbcode.lua")
dofile(data .. "ui_links.lua")
dofile(data .. "api_binding.lua")

FakeInterface.load({ data .. "widgets.xml", [[
<interface_config>
	<group id="win">
		<api endpoint="/api/v1/thing" save="/app/v1/thing" params="player=Bob|empty=" autostart="1"
			links="waiting > view.show; missing > view.hide; loaded > view.show; saved > form.hide; saved > view.show; error > broken.show; click > view.hide">
			<group id="thing">
				<view type="text" id="status" api="status" />
				<view type="text" id="broken" active="false" />
				<group id="view" active="false">
					<view type="text" id="name" api="fullname | name" api_wait="12" />
					<view type="text" id="player" api="nickname|player" api_wait="5" />
					<view type="text" id="level" api="level" api_format="Format:upper" />
					<view type="text" id="lines" api="lines" multi_line="true" />
					<group type="emoji_text" id="many" api="lines" />
					<view type="bitmap" id="picture" api="picture" api_wait="wait.tga" />
					<group type="html" id="page" api="page" api_format="bbcode" api_wait="40" />
					<group type="html" id="raw" api="page" />
					<ctrl style="text_button_16" id="edit" onclick_l="play" params_l="sound" links="click > view.hide; click > form.show" />
				</group>
				<group id="form" active="false">
					<instance template="edit_box_widget" id="name" api="name" links="enter > api.save; change > broken.hide" />
					<instance template="edit_box_widget" id="page" api="page" />
					<ctrl style="text_button_16" id="save" links="click > api.save" />
					<ctrl style="text_button_16" id="cancel" links="click > api.load; click > form.hide; click > view.show" />
					<ctrl style="text_button_16" id="other" links="click > nobody.show; click > view:name.hide; load > api.load; click > api.show" />
				</group>
			</group>
		</api>
	</group>
	<group id="second">
		<api endpoint="http://somewhere.else/" save="/app/v1/other">
			<view type="text" id="status" api="status" api_format="getProblem" />
			<view type="text" id="name" api="name" links="click > name.hide" />
			<ctrl style="text_button_16" id="load" links="click > api.load" />
			<ctrl style="text_button_16" id="save" links="click > api.save" />
		</api>
		<view type="text" id="outside" api="name" />
	</group>
</interface_config>
]] }, { "win", "second" })

------------------------------------------------------------------------------------------------------------

local failures, checks = 0, 0
local function equal(name, value, expected)
	checks = checks + 1
	if value ~= expected then
		failures = failures + 1
		print("FAILED: " .. name .. "\n    expected: " .. tostring(expected) .. "\n    got:      " .. tostring(value))
	end
end

local W = "ui:interface:win:thing:"
local function get(id) return getUI(W .. id) end
local function html(id) return rawget(get(id), "html") end
local function click(id) FakeInterface.act(W .. id, "click") end

local function shown()
	local text = ""
	for _, id in ipairs({ "status", "broken", "view", "form" }) do
		text = text .. (get(id).active and id .. " " or "")
	end
	return text
end

-- The last call, then forgets it
local function lastCall()
	local call = table.remove(calls)
	equal("one call at a time", #calls, 0)
	return call or {}
end

local function draw(milliseconds)
	time = time + milliseconds
	FakeInterface.draw()
end

local function reopen()
	draw(1000)
	return lastCall()
end

local THING = { version = "v1", name = "bob", fullname = "", level = 12, lines = "a\nb", picture = "https://host/a.png", page = "[b]x[/b] <i>" }

local function thing(changes)
	local answer = {}
	for name, value in pairs(THING) do answer[name] = value end
	for name, value in pairs(changes or {}) do answer[name] = value end
	return answer
end

------------------------------------------------------------------------------------------------------------
-- What is wrong in the XML is written in the log, and left out

table.sort(logs)
equal("logs", table.concat(logs, "\n"), table.concat({
	"ui:interface:second: the address 'http://somewhere.else/' does not start with /",
	"ui:interface:second:name: wrong link 'click > name.hide'",
	"ui:interface:second:outside: api=\"name\" outside of any <api>",
	"ui:interface:win: wrong link ' click > view.hide'",
	"ui:interface:win:thing:form:other: wrong link ' click > api.show'",
	"ui:interface:win:thing:form:other: wrong link ' load > api.load'"
}, "\n"))
logs = {}

------------------------------------------------------------------------------------------------------------
-- Opening

FakeInterface.draw()
local call = lastCall()
equal("address", call.path, "/api/v1/thing")
equal("player", call.params.player, "Bob")
equal("an empty parameter is not sent", call.params.empty, nil)
equal("nothing is known yet", call.params.known, nil)

-- the signs of a text that waits: how many, and what is left without them and their spaces
local function signs(text)
	local rest, count = text:gsub("\226[\180\181][\128-\191]", "")
	return count .. rest:gsub(" ", "")
end
equal("the page is there before the answer", shown(), "view ")
equal("signs in place of a text", signs(get("view:name").text), "12")
equal("signs in words", tostring(get("view:name").text:find(" ") ~= nil) .. tostring(get("view:name").text:find("^ ") or get("view:name").text:find(" $") or get("view:name").text:find("  ")), "truenil")
equal("signs in a page", signs(html("view:page")), '40<fontcolor="#6f8a92"></font>')
equal("picture that waits", get("view:picture").texture, "wait.tga")
equal("what the call says is known", get("view:player").text, "Bob")
equal("hidden without api_wait", tostring(get("view:lines").active) .. tostring(get("view:many").active) .. tostring(get("view:raw").active), "falsefalsefalse")
equal("nothing in the form", get("form:name:eb").input_string, "")
draw(16)
equal("one reading for one opening", #calls, 0)

call.callback(thing())
equal("loaded", shown(), "view ")
equal("the first field that is not empty", get("view:name").text, "bob")
equal("format", get("view:level").text, "12/12")
equal("lines are kept with multi_line", get("view:lines").text, "a\nb")
equal("and in a text with emojis", get("view:many").text, "a\nb")
equal("picture", get("view:picture").texture, "https://host/a.png")
equal("BBCode", html("view:page"), BBCode:toPage(THING.page))
equal("plain text in a page", html("view:raw"), "[b]x[/b] &lt;i&gt;")
equal("form", get("form:name:eb").input_string, "bob")

------------------------------------------------------------------------------------------------------------
-- Links, form

click("view:edit")
equal("edit", shown(), "form ")
equal("what the button ran itself", table.concat(actions, ","), "play sound from " .. W .. "view:edit")

get("form:name:eb").input_string = "bill"
click("form:cancel")
equal("cancel", shown() .. get("form:name:eb").input_string, "view bob")
lastCall().callback({ same = true })
equal("nothing new", shown() .. get("view:name").text, "view bob")

click("view:edit")
get("form:name:eb").input_string = "bill"
click("form:save")
call = lastCall()
equal("save", call.path .. " " .. call.data.name .. " " .. call.data.page, "/app/v1/thing bill " .. THING.page)
click("form:save")
click("form:cancel")
equal("nothing during a saving", #calls, 0)
get("form").active, get("view").active = true, false
call.callback(nil, { status = 422, title = "Refused", detail = "Too long" })
equal("refused", shown() .. get("status").text, "status broken form Too long")
equal("what was typed is kept", get("form:name:eb").input_string, "bill")

FakeInterface.act(W .. "form:name:eb", "change")
equal("change", shown(), "status form ")
FakeInterface.act(W .. "form:name:eb", "enter")
lastCall().callback(thing({ name = "bill", version = "v2" }))
equal("saved", shown() .. get("view:name").text, "view bill")

click("view:edit")
click("form:other")
equal("box:id, and an unknown element", tostring(get("view:name").active) .. table.concat(logs), "false" .. W .. "form:other: no element 'nobody'")
click("form:cancel")
call = lastCall()
draw(1000)
equal("opened again during a reading: the same one goes on", #calls, 0)
call.callback({ same = true })

------------------------------------------------------------------------------------------------------------
-- Opened again

call = reopen()
equal("the version known", call.params.known, "v2")
equal("what is known is shown at once", shown() .. get("view:name").text, "view bill")
call.callback(nil, { status = 500, title = "Broken" })
equal("an error keeps what is known", shown() .. get("status").text .. get("view:name").text, "status broken view Brokenbill")

call = reopen()
click("view:edit")
get("form:name:eb").input_string = "typed"
call.callback(thing({ name = "late" }))
equal("a click stops the reading in progress", get("form:name:eb").input_string .. get("view:name").text, "typedbill")
draw(1000)
equal("nothing is read while a form is edited", #calls, 0)
get("form:name:eb").input_string = "bill"

call = reopen()
get("form:name:eb").input_string = "typed"
call.callback(thing({ name = "late", page = "new" }))
equal("typed during a reading", get("form:name:eb").input_string .. " " .. get("form:page:eb").input_string, "typed new")
get("form:name:eb").input_string = "bill"

draw(1000)
call = lastCall()
call.callback(nil, { status = 404, reason = "unknown" })
equal("unknown", shown() .. get("status").text .. tostring(get("view:name").active), "status broken form unknownfalse")
call = reopen()
equal("forgotten", call.params.known, nil)
equal("waits again, without the error", shown() .. signs(get("view:name").text), "broken view form 12")
call.callback(thing({ name = "", page = "" }))
equal("no sign left without a value", tostring(get("view:name").active) .. tostring(get("view:page").active), "falsefalse")
call = reopen()
equal("what is known never waits", tostring(get("view:name").active), "false")
call.callback(thing())

------------------------------------------------------------------------------------------------------------
-- Read before it is on the screen, written again without any call

getUI("ui:interface:win").active = false
ApiBinding:prepare("ui:interface:wi")
equal("another window whose name starts the same", #calls, 0)
ApiBinding:prepare("ui:interface:win")
lastCall().callback(thing({ level = 1 }))
getUI("ui:interface:win").active = true
equal("ready", get("view:level").text, "1/1")

THING.level = "changed"
local upper = Format.upper
function Format:upper(value) return "now " .. value end
get("view:name").text = "not this one"
ApiBinding:refresh(W .. "view:level")
equal("only what is inside the group", get("view:level").text, "1/1")
ApiBinding:refresh("ui:interface:win:thing:view")
equal("written again", get("view:level").text .. get("view:name").text .. #calls, "now 1bob0")
ApiBinding:refresh("ui:interface:second")
equal("nothing known yet", getUI("ui:interface:second:name").text, "")
Format.upper = upper
THING.level = 12

------------------------------------------------------------------------------------------------------------
-- Values

local function value(changes, id)
	local block = ApiBinding.blocks["ui:interface:win:thing"]
	ApiBinding:fill(block, thing(changes), true)
	return get(id)
end

equal("spaces are nothing", value({ name = "  " }, "view:name").active, false)
equal("lines in one line", value({ name = "a\r\n b" }, "view:name").text, "a b")
equal("a list is not a text", value({ name = { 1 } }, "view:name").active, false)
equal("false is nothing", value({ name = false }, "view:name").active, false)
equal("true", value({ name = true }, "view:name").text, "1")
equal("only web pictures", value({ picture = "skin.tga" }, "view:picture").active, false)
equal("line breaks of the web", value({ page = "a\r\nb" }, "form:page:eb").input_string, "a\nb")

------------------------------------------------------------------------------------------------------------
-- Another player: nothing of the previous one stays

ApiBinding:setParams("ui:interface:win:thing", { player = "Zed" })
equal("emptied", tostring(get("view:name").active) .. get("form:name:eb").input_string .. #calls, "false0")
equal("his page", reopen().params.player, "Zed")

------------------------------------------------------------------------------------------------------------
-- A block without autostart nor address

logs = {}
draw(1000)
table.remove(calls)
FakeInterface.act("ui:interface:second:load", "click")
equal("no address", #calls .. table.concat(logs), "0ui:interface:second:load: nothing to load around it")
FakeInterface.act("ui:interface:second:save", "click")
equal("only an address to save", lastCall().path, "/app/v1/other")
ApiBinding.blocks["ui:interface:second"].saving = false

ApiBinding.blocks["ui:interface:second"].endpoint = "/api/v1/other"
FakeInterface.act("ui:interface:second:load", "click")
lastCall().callback(nil, { status = 429, title = "Too many" })
equal("text of the problem", getUI("ui:interface:second:status").text, "429: Too many")

print(failures == 0 and "OK: " .. checks .. " checks" or "FAILED: " .. failures .. " of " .. checks)
os.exit(failures == 0 and 0 or 1)
