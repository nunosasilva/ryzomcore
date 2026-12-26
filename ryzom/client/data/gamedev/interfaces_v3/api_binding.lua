-- <api endpoint="/api/v1/..." save="/app/v1/..." params="player=..." autostart="1" links="...">: the answer of the API goes
-- in the elements that it holds, each one names its field: api="name", api="fullname|player" (the first one that is not
-- empty), api="status" (the error). An element without any value is hidden, except an edit box.
--
-- api_wait="15": what an element shows before the first answer, instead of being hidden: that many signs that nobody can
-- read, or for a bitmap a picture (name or web address), kept until the one of the answer is downloaded. A parameter of
-- the call that is a field too (the player) is shown at once.
--
-- api_format="bbcode" (HTML block), or the name of a function: function(value, answer) returns the text to show. The one of
-- the status is given the text and the problem of ryzom_api.lua.
--
-- The client calls openBlock, addElement and closeBlock while it reads the XML (api_parser.cpp), and onDraw at each frame.

if ApiBinding == nil then
	ApiBinding = {
		blocks = {}, -- id of the group that shows the block -> block
		opened = {}, -- the blocks that are being read
		answers = {}, -- last answer of each address, until the client leaves the game
		OpeningTime = 500 -- milliseconds without being drawn: the window was closed
	}
end

------------------------------------------------------------------------------------------------------------
-- Reading of the XML

local function isTrue(text)
	return text == "1" or text == "true"
end

local function readParams(text)
	local params = {}
	for name, value in (text or ""):gmatch("([%w_]+)=([^|]*)") do
		params[name] = value
	end
	return params
end

-- Only the server of the API is called: an address is a path.
local function readAddress(text, path)
	if text and not text:find("^/") then
		debugInfo(path .. ": the address '" .. text .. "' does not start with /")
		return nil
	end
	return text
end

function ApiBinding:openBlock(attributes)
	table.insert(self.opened, {
		endpoint = readAddress(attributes.endpoint, attributes.path),
		save = readAddress(attributes.save, attributes.path),
		params = readParams(attributes.params),
		autostart = isTrue(attributes.autostart),
		links = UILinks:parseApi(attributes.links, attributes.path),
		elements = {}
	})
end

function ApiBinding:closeBlock(attributes)
	local block = table.remove(self.opened)
	block.path = attributes.path
	self.blocks[block.path] = block
end

local function getKind(attributes)
	if attributes.type == "edit_box" or (attributes.template or ""):find("^edit_box_widget") then
		return "edit_box"
	end
	return attributes.type
end

-- Returns the attributes to change
function ApiBinding:addElement(attributes)
	local changes = UILinks:addElement(attributes)
	if attributes.api == nil then
		return changes
	end

	local block = self.opened[#self.opened]
	if block == nil then
		debugInfo(attributes.path .. ": api=\"" .. attributes.api .. "\" outside of any <api>")
		return changes
	end

	local element = {
		path = attributes.path,
		field = attributes.api,
		format = attributes.api_format,
		wait = attributes.api_wait,
		kind = getKind(attributes),
		lines = isTrue(attributes.multi_line) or attributes.type == "emoji_text"
	}
	table.insert(block.elements, element)
	if element.kind == "bitmap" then
		changes.keep_ratio = "true"
		changes.placeholder = element.wait -- also when the picture of the answer cannot be downloaded
	elseif element.kind == "edit_box" then
		-- the templates run the ones of the chat and of the search
		changes.onenter = changes.onenter or attributes.onenter or ""
		changes.onchange = changes.onchange or attributes.onchange or ""
	elseif element.kind ~= "html" then
		changes.localize = "false" -- a text of a player that starts with "ui" is not the name of a text of the client
	end
	return changes
end

------------------------------------------------------------------------------------------------------------
-- Values

function ApiBinding:translate(key)
	local text = i18n.get(key)
	return type(text) == "string" and text or text:toUtf8()
end

local function getText(value)
	if value == nil or value == false or type(value) == "table" or type(value) == "function" then
		return ""
	end
	return value == true and "1" or tostring(value)
end

-- format: "Object:method" or "function"
local function runFormat(format, value, answer)
	local object, method = format:match("^([%w_]+):([%w_]+)$")
	if object then
		return _G[object][method](_G[object], value, answer)
	end
	return _G[format](value, answer)
end

local function getValue(element, answer)
	local value = ""
	for name in element.field:gmatch("[^|%s]+") do
		if not value:find("%S") then
			value = getText(answer[name])
		end
	end
	if element.format and element.format ~= "bbcode" and next(answer) then
		value = getText(runFormat(element.format, value, answer))
	end
	return value:find("%S") and value or ""
end

local function getEditBox(element)
	local box = getUI(element.path, false)
	-- the edit box is in the group of its template
	return box and box.input_string == nil and box:find("eb") or box
end

local WRITERS = {
	-- the API gives a web address: anything else would be the name of a file of the client
	bitmap = function(ui, value)
		ui.texture = value
	end,
	html = function(ui, value, element)
		ui:renderHtml(element.format == "bbcode" and BBCode:toPage(value) or BBCode:escape(value):gsub("\n", "<br>"))
	end
}

local function write(element, value)
	local ui = getUI(element.path, false)
	if ui == nil then
		return
	end
	if element.kind == "bitmap" and not value:find("^[hH][tT][tT][pP][sS]?://") then
		value = ""
	end
	ui.active = value ~= ""
	if value == "" then
		return
	end
	if WRITERS[element.kind] then
		WRITERS[element.kind](ui, value, element)
	else
		ui.text = element.lines and value or value:gsub("%s+", " ")
	end
end

-- Signs of the texts that wait: letters of the Tifinagh, that the font of the client has
local SIGNS = {}
for sign in ("ⴲⵙⵣⵥⵟⴻⵀⵁⵛⵝⵞⵡⵢⴳⴵⵌⵎⵓⵔⵖ"):gmatch("[\194-\244][\128-\191]*") do
	table.insert(SIGNS, sign)
end

local function getSigns(count)
	local signs, word = {}, math.random(2, 8)
	for _ = 1, count do
		if word == 0 then
			table.insert(signs, " ")
			word = math.random(2, 8)
		end
		table.insert(signs, SIGNS[math.random(#SIGNS)])
		word = word - 1
	end
	return table.concat(signs)
end

local function writeWait(element)
	local ui = getUI(element.path, false)
	if ui == nil then
		return
	end
	ui.active = true
	if element.kind == "bitmap" then
		ui.texture = element.wait
	elseif element.kind == "html" then
		ui:renderHtml('<font color="#6f8a92">' .. getSigns(tonumber(element.wait) or 0) .. "</font>")
	else
		ui.text = getSigns(tonumber(element.wait) or 0)
	end
end

------------------------------------------------------------------------------------------------------------
-- Block

function ApiBinding:setStatus(block, text, problem)
	for _, element in ipairs(block.elements) do
		if element.field == "status" then
			write(element, problem and element.format and runFormat(element.format, text, problem) or text)
		end
	end
end

-- What was typed in an edit box is kept, unless "all" is true.
function ApiBinding:fill(block, answer, all)
	for _, element in ipairs(block.elements) do
		if element.kind == "edit_box" then
			local box = getEditBox(element)
			if box and (all or box.input_string == (element.filled or "")) then
				-- the web pages save the line breaks as "\r\n"
				element.filled = getValue(element, answer):gsub("\r", "")
				box.input_string = element.filled
			end
		elseif element.field ~= "status" then
			write(element, getValue(element, answer))
		end
	end
end

-- Nothing is known yet
function ApiBinding:wait(block)
	self:setStatus(block, "")
	for _, element in ipairs(block.elements) do
		if element.kind ~= "edit_box" and element.field ~= "status" then
			local value = getValue(element, block.params)
			if value == "" and element.wait then
				writeWait(element)
			else
				write(element, value)
			end
		end
	end
	UILinks:run(block.links, block.path, "waiting")
end

function ApiBinding:isEdited(block)
	for _, element in ipairs(block.elements) do
		local box = element.kind == "edit_box" and getEditBox(element)
		if box and box.input_string ~= (element.filled or "") then
			return true
		end
	end
	return false
end

-- The nearest block around an element
function ApiBinding:getBlock(path)
	for parent in UILinks:parents(path .. ":") do
		if self.blocks[parent] then
			return self.blocks[parent]
		end
	end
	return nil
end

-- The boxes that scroll go back to their top
local function scrollToTop(block)
	for _, element in ipairs(block.elements) do
		for parent in UILinks:parents(element.path) do
			local bar = parent:find(block.path, 1, true) == 1 and getUI(parent .. ":scroll_bar", false)
			if bar then
				bar.value = 0
			end
		end
	end
end

-- The answer of the reading in progress is not wanted any more
local function stopReading(block)
	RyzomApi:cancel(block.reading)
	block.reading = nil
end

-- For a script: other parameters, for the block of this group. What was shown and typed is lost; the next time that the
-- block is drawn is an opening.
function ApiBinding:setParams(path, params)
	local block = self.blocks[path]
	block.params = params
	stopReading(block)
	block.shown = nil
	block.drawn = nil
	self:fill(block, {}, true)
	self:setStatus(block, "")
	scrollToTop(block)
end

------------------------------------------------------------------------------------------------------------
-- Calls

local function getAddress(block)
	local params = {}
	for name, value in pairs(block.params) do
		if value ~= "" then
			table.insert(params, name .. "=" .. value)
		end
	end
	table.sort(params)
	return (block.endpoint or "") .. "?" .. table.concat(params, "&")
end

-- For a script or a <link>: writes again the elements of this group, without any call. Their formats may read the game.
function ApiBinding:refresh(path)
	local block = self:getBlock(path)
	local answer = block and self.answers[getAddress(block)]
	for _, element in ipairs(answer and block.elements or {}) do
		if element.path:find(path .. ":", 1, true) == 1 and element.kind ~= "edit_box" and element.field ~= "status" then
			write(element, getValue(element, answer))
		end
	end
end

function ApiBinding:read(block)
	local address = getAddress(block)
	local known = self.answers[address]
	if known == nil then
		self:wait(block)
	elseif block.shown ~= address then
		self:fill(block, known)
		self:setStatus(block, "")
		UILinks:run(block.links, block.path, "loaded")
	end
	block.shown = address

	-- the API sends again only what has changed
	local params = { known = known and known.version }
	for name, value in pairs(block.params) do
		params[name] = value ~= "" and value or nil
	end
	stopReading(block)
	local reading
	reading = RyzomApi:get(block.endpoint, params, function(answer, problem)
		if block.reading == reading then
			block.reading = nil
			self:onRead(block, address, answer, problem)
		end
	end)
	block.reading = reading
end

function ApiBinding:onRead(block, address, answer, problem)
	if answer then
		if not answer.same then
			self.answers[address] = answer
		end
		self:fill(block, self.answers[address] or {})
		self:setStatus(block, "")
		UILinks:run(block.links, block.path, "loaded")
		return
	end

	if problem.status == 404 then
		self.answers[address] = nil
	end
	-- after another error, what is known stays shown
	if self.answers[address] == nil then
		self:fill(block, {})
		UILinks:run(block.links, block.path, "missing")
	end
	self:onProblem(block, problem)
end

function ApiBinding:onProblem(block, problem)
	self:setStatus(block, getText(problem.detail or problem.title or problem.reason), problem)
	UILinks:run(block.links, block.path, "error")
end

function ApiBinding:save(block)
	local data = {}
	for _, element in ipairs(block.elements) do
		local box = element.kind == "edit_box" and getEditBox(element)
		if box then
			-- the tables of the web apps have no room for a character of four bytes
			data[element.field] = emojisToNames(box.input_string, false)
		end
	end

	local address = getAddress(block)
	block.saving = true
	self:setStatus(block, "")
	RyzomApi:post(block.save, data, function(answer, problem)
		block.saving = false
		if answer then
			self.answers[address] = answer
			self:fill(block, answer, true)
			UILinks:run(block.links, block.path, "saved")
		else
			-- what was typed stays in the form
			self:onProblem(block, problem)
		end
	end)
end

------------------------------------------------------------------------------------------------------------
-- Events

-- Calls of the links: "load" also gives back to the edit boxes what they had before.
function ApiBinding:call(path, name)
	local block = self:getBlock(path)
	if block == nil or block[name == "save" and "save" or "endpoint"] == nil then
		debugInfo(path .. ": nothing to " .. name .. " around it")
	elseif block.saving then
		return
	elseif name == "save" then
		self:save(block)
	else
		self:fill(block, self.answers[getAddress(block)] or {}, true)
		self:read(block)
	end
end

-- The player does something: the answer of a reading in progress would change what is in front of him.
function ApiBinding:onEvent(path)
	local block = self:getBlock(path)
	if block then
		stopReading(block)
	end
end

-- Unless a form that was not saved waits in the block, or the same reading is already in progress
function ApiBinding:open(block)
	if block.autostart and block.endpoint and not block.saving and not block.reading and not self:isEdited(block) then
		self:read(block)
	end
end

-- The block is on the screen. When it was not just before, it is read.
function ApiBinding:onDraw(path)
	local block, now = self.blocks[path], nltime.getLocalTime()
	local opening = block.drawn == nil or now - block.drawn > self.OpeningTime
	block.drawn = now
	if opening then
		self:open(block)
	end
end

-- For a script: reads this block, then the ones that it holds, before they are on the screen
function ApiBinding:prepare(path)
	local paths = {}
	for id in pairs(self.blocks) do
		if (id .. ":"):find(path .. ":", 1, true) == 1 then
			table.insert(paths, id)
		end
	end
	table.sort(paths)
	for _, id in ipairs(paths) do
		self:open(self.blocks[id])
	end
end
