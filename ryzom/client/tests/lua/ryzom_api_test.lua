-- Covers: ryzom_api.lua (RyzomApi). Run from any folder: lua ryzom/client/tests/lua/ryzom_api_test.lua

local folder = arg[0]:match("^(.*)/[^/]*$") or "."
local data = folder .. "/../../data/gamedev/interfaces_v3/"

------------------------------------------------------------------------------------------------------------
-- What the client gives

local now = 1000
nltime = { getLocalTime = function() return now end }

function encodeURLParam(text)
	return (text:gsub("[^A-Za-z0-9]", function(char) return ("%%%02x"):format(char:byte()) end))
end

local page = { browsed = {}, rendered = {}, cleaned = 0 }
function page:browse(url) table.insert(self.browsed, url) end
function page:renderHtml(html) table.insert(self.rendered, html) end
function page:clearUndoRedo() self.cleaned = self.cleaned + 1 end

local pageExists = true
function getUI(id)
	assert(id == "ui:interface:ryzom_api:html")
	return pageExists and page or nil
end

local actions = {}
function runAH(caller, handler, params)
	assert(caller == nil)
	table.insert(actions, handler .. " " .. params)
end

dofile(data .. "json.lua")
dofile(data .. "base64.lua")
dofile(data .. "ryzom_api.lua")

------------------------------------------------------------------------------------------------------------

local failures, checks = 0, 0
local function equal(name, value, expected)
	checks = checks + 1
	if value ~= expected then
		failures = failures + 1
		print("FAILED: " .. name .. "\n    expected: " .. tostring(expected) .. "\n    got:      " .. tostring(value))
	end
end

local answers = {}
local function callback(name)
	return function(answer, problem)
		table.insert(answers, { name = name, answer = answer, problem = problem })
	end
end

-- The answer as the API writes it
local function receive(number, json)
	local load = loadstring or load
	assert(load("\nlocal __CURRENT_WINDOW__=\"id\" \nRyzomApi:onAnswer(" .. number .. ", [==[" .. json .. "]==])"))()
end

-- Nothing starts before the tick, then one call at a time
RyzomApi:get("/ryzom/v1/profile", { player = "O'Neil & co", known = "abc" }, callback("first"))
RyzomApi:get("/ryzom/v1/profile", nil, callback("second"))
equal("no call before the tick", #page.browsed, 0)
RyzomApi:loop()
RyzomApi:loop()
equal("one call at a time", #page.browsed, 1)
equal("url with parameters", page.browsed[1],
	"https://api.ryzom.com/ryzom/v1/profile?format=lua&request=1&known=abc&player=O%27Neil%20%26%20co")
equal("no way back to the calls", page.cleaned, 1)

-- An answer, as PHP writes the special characters
receive(1, [[{"player":"Bob","own":false,"title":"\u003Cb\u003E \"x\" \u00e9\u4e2d \/ ]] .. "\\n" .. [[","version":"1"}]])
equal("callback called", #answers, 1)
equal("its call", answers[1].name, "first")
equal("text decoded", answers[1].answer.title, "<b> \"x\" é中 / \n")
equal("boolean decoded", answers[1].answer.own, false)
equal("no problem", answers[1].problem, nil)
equal("the next call waits for the tick", #page.browsed, 1)

RyzomApi:loop()
equal("url without parameters", page.browsed[2], "https://api.ryzom.com/ryzom/v1/profile?format=lua&request=2")

-- The same answer twice, then an error of the API
receive(1, [[{"player":"Late"}]])
equal("late answer ignored", #answers, 1)
receive(2, [[{"type":"about:blank","title":"Not Found","status":404,"detail":"This player does not exist."}]])
equal("problem received", #answers, 2)
equal("no answer with a problem", answers[2].answer, nil)
equal("status of the problem", answers[2].problem.status, 404)
receive(2, [[{"player":"Twice"}]])
equal("second answer ignored", #answers, 2)

-- No answer
RyzomApi:get("/ryzom/v1/profile", {}, callback("third"))
RyzomApi:get("/ryzom/v1/profile", {}, callback("fourth"))
RyzomApi:loop()
now = now + 14999
RyzomApi:loop()
equal("still waiting", #answers, 2)
now = now + 1
RyzomApi:loop()
equal("timeout", answers[3] and answers[3].problem.reason, "timeout")
equal("the next call starts", #page.browsed, 4)
receive(3, [[{"player":"Late"}]])
equal("answer after the timeout ignored", #answers, 3)
receive(4, "not json")
equal("unreadable answer", answers[4] and answers[4].problem.reason, "unreadable")

-- A call made by a callback
RyzomApi:get("/a", {}, function() RyzomApi:get("/b", {}, callback("inner")) end)
RyzomApi:loop()
receive(5, "{}")
equal("no call while the answer runs", #page.browsed, 5)
RyzomApi:loop()
receive(6, "{}")
equal("call of a callback", answers[5] and answers[5].name, "inner")

-- A callback that fails does not block the queue
RyzomApi:get("/a", {}, function() error("on purpose") end)
RyzomApi:get("/b", {}, callback("after an error"))
RyzomApi:loop()
equal("the error is not hidden", pcall(receive, 7, "{}"), false)
RyzomApi:loop()
receive(8, "{}")
equal("queue still alive", answers[6] and answers[6].name, "after an error")

-- A call that nobody waits for any more
local first, second = RyzomApi:get("/a", {}, callback("sent")), RyzomApi:get("/b", {}, callback("cancelled"))
RyzomApi:loop()
RyzomApi:cancel(first)
RyzomApi:cancel(second)
RyzomApi:cancel(nil)
local browsed = #page.browsed
receive(RyzomApi.lastNumber, "{}")
RyzomApi:loop()
equal("not sent, unless it already was", answers[7].name .. #answers .. (#page.browsed - browsed), "sent70")
RyzomApi.lastNumber, page.browsed[#page.browsed], answers[7] = RyzomApi.lastNumber - 1, nil, nil

-- A post
local texts = { biography = "&lt;b&gt; é \" ' <lua>\n\\ [b]x[/b]", fullname = "", avatar = "https://a.b/c?d=1&e=2" }
RyzomApi:post("/app/v1/profile", texts, callback("post"))
RyzomApi:loop()
equal("a post does not browse", #page.browsed, 8)
equal("a post renders a form", #page.rendered, 1)
local action, sent = page.rendered[1]:match('^<html><body><form method="post" action="([^"]*)">'
	.. '<input type="hidden" name="data" value="([A-Za-z0-9+/=]*)">'
	.. '<input type="submit" name="send" value="1"></form></body></html>$')
equal("action of the form", action, "https://api.ryzom.com/app/v1/profile?format=lua&amp;request=9")
local decoded = Json.decode(base64.decode(sent or ""))
for name, text in pairs(texts) do
	equal("field " .. name, decoded[name], text)
end
equal("the form is sent", actions[1], "html_submit_form name=ui:interface:ryzom_api:html|button=0")
receive(9, [[{"type":"about:blank","title":"Bad Request","status":400,"field":"fullname","reason":"too_long"}]])
equal("reason of a refusal", answers[7].problem.reason, "too_long")
equal("field of a refusal", answers[7].problem.field, "fullname")

-- Without its page
pageExists = false
RyzomApi:get("/a", {}, callback("no page"))
RyzomApi:loop()
equal("no page", answers[8] and answers[8].problem.reason, "timeout")

if failures > 0 then
	print(failures .. " FAILED of " .. checks)
	os.exit(1)
end
print("OK: " .. checks .. " checks")
