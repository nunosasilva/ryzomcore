-- RyzomApi:get(path, params, callback), RyzomApi:post(path, data, callback): calls to ryzom-openapi as the character
-- connected in game (the client identifies itself, as it does for the web pages of a trusted domain).
--
-- The API answers in Lua, always with the same single call: RyzomApi:onAnswer(<number of the call>, <json>).
--
-- callback(answer, problem): "answer" is the decoded answer, nil when the call failed. "problem" is then the error of the
-- API (status, title, detail; field and reason for a refused field), or only { reason = "timeout" } without an answer,
-- { reason = "unreadable" } for an answer that is not understood.

if RyzomApi == nil then
	RyzomApi = {
		Host = "https://api.ryzom.com",
		-- A hidden page of its own: the queue of WebQueue can be blocked by any other page.
		HtmlId = "ui:interface:ryzom_api:html",
		Timeout = 15000, -- milliseconds
		queue = {},
		current = nil,
		lastNumber = 0
	}
end

function RyzomApi:get(path, params, callback)
	local call = { path = path, params = params or {}, callback = callback }
	table.insert(self.queue, call)
	return call
end

-- A call given by get that nobody waits for any more: it is not sent, unless it already was
function RyzomApi:cancel(call)
	for i = #self.queue, 1, -1 do
		if self.queue[i] == call then
			table.remove(self.queue, i)
		end
	end
end

-- data: a table of texts. It is sent as one field, the JSON in base64: the client decodes the entities of a form twice, a
-- text of a player that holds "&lt;" would be changed.
function RyzomApi:post(path, data, callback)
	table.insert(self.queue, { path = path, params = {}, data = data, callback = callback })
end

function RyzomApi:getUrl(call)
	local names = {}
	for name in pairs(call.params) do
		table.insert(names, name)
	end
	table.sort(names)

	local url = self.Host .. call.path .. "?format=lua&request=" .. call.number
	for _, name in ipairs(names) do
		url = url .. "&" .. encodeURLParam(name) .. "=" .. encodeURLParam(tostring(call.params[name]))
	end
	return url
end

function RyzomApi:start(call)
	local html = getUI(self.HtmlId, false)
	if html == nil then
		self:finish(call, nil, { reason = "timeout" })
		return
	end

	self.lastNumber = self.lastNumber + 1
	call.number = self.lastNumber
	call.startTime = nltime.getLocalTime()
	self.current = call

	local url = self:getUrl(call)
	if call.data == nil then
		html:browse(url)
	else
		local action = url:gsub("&", "&amp;")
		html:renderHtml('<html><body><form method="post" action="' .. action .. '">'
			.. '<input type="hidden" name="data" value="' .. base64.encode(Json.encode(call.data)) .. '">'
			.. '<input type="submit" name="send" value="1"></form></body></html>')
		runAH(nil, "html_submit_form", "name=" .. self.HtmlId .. "|button=0")
	end
	html:clearUndoRedo()
end

function RyzomApi:finish(call, answer, problem)
	if self.current == call then
		self.current = nil
	end
	if call.callback then
		call.callback(answer, problem)
	end
end

-- Called by the answer of the API. A late answer, whose call is over, is ignored.
function RyzomApi:onAnswer(number, json)
	local call = self.current
	if call == nil or call.number ~= number then
		return
	end

	local decoded, answer = pcall(Json.decode, json)
	if not decoded or type(answer) ~= "table" then
		self:finish(call, nil, { reason = "unreadable" })
	elseif type(answer.type) == "string" and type(answer.status) == "number" then
		self:finish(call, nil, answer)
	else
		self:finish(call, answer, nil)
	end
end

-- Run at each server tick. A call starts only here, never while the page that would load it is running an answer.
function RyzomApi:loop()
	if self.current and nltime.getLocalTime() - self.current.startTime >= self.Timeout then
		self:finish(self.current, nil, { reason = "timeout" })
	end
	if self.current == nil and self.queue[1] then
		self:start(table.remove(self.queue, 1))
	end
end
