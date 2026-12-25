-- BBCode:toHtml(text): the HTML of a text written in bbCode by a player.
--
-- The whole text is escaped first. Then only the tags listed here write HTML, from fixed models whose values are checked:
-- nothing that a player types can become an element or an attribute. The result is made for a group html with
-- trusted="false", which is the second protection.
--
-- The tags and their rules are those of the web pages (ryzom-api, common/bbCode.php).

if BBCode == nil then
	BBCode = {}
end

-- Limits: a text made to freeze the client is shown as it was typed beyond them.
BBCode.MaxDepth = 30
BBCode.MaxElements = 2000
BBCode.MaxTagLength = 2100

BBCode.TextColor = "#d0d0d0"
BBCode.AddressColor = "#888888"

-- The only site whose links can be clicked.
BBCode.LinkHost = "app.ryzom.com"

local FONT_SIZES = {
	["1"] = 9, ["xx-small"] = 9,
	["2"] = 10, ["x-small"] = 10,
	["3"] = 13, ["small"] = 13,
	["4"] = 16, ["medium"] = 16,
	["5"] = 18, ["large"] = 18,
	["6"] = 24, ["x-large"] = 24,
	["7"] = 32, ["xx-large"] = 32
}
local DEFAULT_FONT_SIZE = 16

-- The tags inside these ones are not read.
local LITERAL_TAGS = {
	noparse = true, code = true, url = true, img = true, profile = true,
	mail = true, page = true, forum = true, topic = true, post = true, wiki = true, time = true, date = true
}

-- One line break around these tags, and inside them, is not shown: they already start a new line.
local BLOCK_TAGS = {
	h1 = true, h2 = true, h3 = true, h4 = true, h5 = true, h6 = true,
	quote = true, list = true, p = true, table = true, center = true, spoiler = true, pre = true, code = true
}

local ESCAPED = { ["&"] = "&amp;", ["<"] = "&lt;", [">"] = "&gt;", ['"'] = "&quot;", ["'"] = "&#39;" }
local UNESCAPED = { ["&amp;"] = "&", ["&lt;"] = "<", ["&gt;"] = ">", ["&quot;"] = '"', ["&#39;"] = "'" }

------------------------------------------------------------------------------------------------------------
-- Texts

function BBCode:escape(text)
	return (text:gsub("[&<>\"']", ESCAPED))
end

local function unescape(text)
	return (text:gsub("&[a-z#0-9]+;", UNESCAPED))
end

-- The patterns of this file read a text once, whatever it holds: "%s+$" would read a long blank again from each of its characters.
local function trim(text)
	text = text:gsub("^%s+", "")
	return text:sub(1, text:find("%S%s*$") or 0)
end

-- Without the blanks and at most one line break
local function trimStart(text)
	text = text:gsub("^[ \t]+", "")
	return (text:gsub("^\n", ""))
end

local function trimEnd(text)
	local last, lineBreak = #text, false
	while last > 0 do
		local char = text:sub(last, last)
		if char == "\n" and not lineBreak then
			lineBreak = true
		elseif char ~= " " and char ~= "\t" then
			break
		end
		last = last - 1
	end
	return text:sub(1, last)
end

-- The brackets of a text that is not read must not be taken for the ones of a list
local function hideBrackets(text)
	return (text:gsub("%[", "&#91;"):gsub("%]", "&#93;"))
end

local function urlEncode(text)
	return (text:gsub("[^A-Za-z0-9_.~-]", function(char)
		return string.format("%%%02X", char:byte())
	end))
end

local function withoutQuotes(text)
	return (text:gsub("^&quot;", ""):gsub("&quot;$", ""):gsub("^&#39;", ""):gsub("&#39;$", ""))
end

------------------------------------------------------------------------------------------------------------
-- Values of the attributes: checked, or nil

local function checkedColor(value)
	value = trim(value)
	if value:match("^[A-Za-z]+$") or value:match("^#[A-Fa-f0-9]+$") then
		return value
	end
	return nil
end

local function checkedLength(value)
	return value:match("^%d%d?%d?%d?%%?$") or value:match("^%d%d?%d?%d?px$")
end

local function checkedSpan(value)
	return value:match("^%d%d?$")
end

local function oneOf(...)
	local values = {}
	for _, value in ipairs({...}) do
		values[value] = value
	end
	return function(value)
		return values[value:lower()]
	end
end

local CELL_ATTRIBUTES = {
	width = checkedLength,
	height = checkedLength,
	align = oneOf("left", "center", "right"),
	valign = oneOf("top", "middle", "bottom"),
	bgcolor = checkedColor,
	colspan = checkedSpan,
	rowspan = checkedSpan
}

-- The address when the client may open it, else nil. It is given to the action handler "browse": no blank, no "|".
local function checkedAddress(address)
	if #address > BBCode.MaxTagLength then
		return nil
	end
	local scheme, host, rest = address:match("^([A-Za-z]+)://([A-Za-z0-9.-]+)(.*)$")
	if scheme == nil or scheme:lower() ~= "https" or host:lower() ~= BBCode.LinkHost then
		return nil
	end
	if not (rest == "" or rest:match("^[/?#]")) or rest:match("[%s%c|\\]") then
		return nil
	end
	-- a page that sends elsewhere
	if rest:lower():match("%?.*redirect") then
		return nil
	end
	return "https://" .. BBCode.LinkHost .. rest
end

------------------------------------------------------------------------------------------------------------
-- HTML of the tags. The texts received are already HTML.

local function color(value, html)
	return '<font color="' .. (checkedColor(value) or BBCode.TextColor) .. '">' .. html .. '</font>'
end

local function link(address, html)
	return '<a href="' .. BBCode:escape(address) .. '">' .. html .. '</a>'
end

local function frame(title, html)
	local head = ""
	if title ~= "" then
		head = '<tr><td bgcolor="#000000" style="border: 1px solid #888888; padding: 3px 5px">'
			.. color(BBCode.TextColor, title) .. '</td></tr>'
	end
	return '<table width="98%" cellpadding="0" cellspacing="0">' .. head
		.. '<tr><td bgcolor="#555555" style="border: 1px solid #888888; padding: 3px 10px">'
		.. color(BBCode.TextColor, html) .. '</td></tr></table>'
end

-- Cuts at the separator, only between the elements: a piece never holds half of one. The last piece holds what is left when
-- there are too many of them.
local function split(html, separator, state)
	local pieces = {}
	local start, position, depth = 1, 1, 0
	local stops = "[<&\1%" .. separator:sub(1, 1) .. "]"
	while state.elements < BBCode.MaxElements do
		position = html:find(depth == 0 and stops or "<", position)
		if position == nil then
			break
		end
		local char = html:sub(position, position)
		if char == "<" then
			depth = depth + (html:sub(position + 1, position + 1) == "/" and -1 or 1)
			position = html:find(">", position, true) + 1
		elseif char == "\1" then
			position = html:find("\2", position, true) + 1
		elseif html:sub(position, position + #separator - 1) == separator then
			table.insert(pieces, html:sub(start, position - 1))
			state.elements = state.elements + 1
			position = position + #separator
			start = position
		elseif char == "&" then
			position = select(2, html:find("^&[a-z#0-9]+;", position)) + 1
		else
			position = position + 1
		end
	end
	table.insert(pieces, html:sub(start))
	return pieces
end

local function list(html, state)
	local items = split(html, "[*]", state)
	if #items == 1 then
		return html
	end
	local parts = { trim(items[1]), "<ul>" }
	for i = 2, #items do
		table.insert(parts, "<li>" .. trim(items[i]) .. "</li>")
	end
	table.insert(parts, "</ul>")
	return table.concat(parts)
end

-- A cell may start with its attributes: "#width=50%,align=right the text"
local function cell(html)
	local attributes = { valign = "middle" }
	local definition, rest = html:match("^#([^ <]*) ?(.*)$")
	if definition ~= nil and #definition <= BBCode.MaxTagLength then
		for name, value in definition:gmatch("([^,=]+)=([^,]*)") do
			local key = trim(name):lower()
			local check = CELL_ATTRIBUTES[key]
			attributes[key] = check and check(withoutQuotes(value)) or attributes[key]
		end
		html = rest
	end
	if attributes.align == nil then
		local before, after = html:sub(1, 1) == " ", html:sub(-1) == " "
		attributes.align = before and (after and "center" or "right") or "left"
	end

	local result = "<td"
	for _, name in ipairs({ "width", "height", "align", "valign", "bgcolor", "colspan", "rowspan" }) do
		if attributes[name] then
			result = result .. " " .. name .. '="' .. attributes[name] .. '"'
		end
	end
	return result .. ">" .. html .. "</td>"
end

local function tableOf(attributes, html, state)
	local value = type(attributes) == "table" and attributes or {}
	local function checked(name, check, default)
		return value[name] and check(value[name]) or default
	end
	local function separator(name, default)
		return value[name] and value[name] ~= "" and value[name] or default
	end

	local background = checked("bgcolor", checkedColor, nil)
	local parts = {
		'<table width="', checked("width", checkedLength, "100%"), '" border="', checked("border", checkedSpan, "0"),
		'" cellpadding="0" cellspacing="0"', background and ' bgcolor="' .. background .. '"' or "", ">"
	}
	for _, line in ipairs(split(html, separator("seprow", "\n"), state)) do
		if line ~= "" then
			table.insert(parts, "<tr>")
			for _, text in ipairs(split(line, separator("sepcol", "|"), state)) do
				if text ~= "" then
					table.insert(parts, cell(text))
				end
			end
			table.insert(parts, "</tr>")
		end
	end
	table.insert(parts, "</table>")
	return table.concat(parts)
end

local function url(attribute, content)
	local typed = type(attribute) == "string" and withoutQuotes(attribute) or ""
	if typed == "" then
		typed = content
	end
	local text = hideBrackets(content ~= "" and content or typed)
	local address = checkedAddress(trim(unescape(typed)))
	if address then
		return link(address, text)
	end
	if trim(typed) == trim(content) or content == "" then
		return text
	end
	return text .. " " .. color(BBCode.AddressColor, "(" .. hideBrackets(typed) .. ")")
end

-- [lang=fr]: only for these players. [lang=~fr,de]: for all but these ones. [lang=|]fr|text: the language is in the text.
local function lang(attribute, html)
	local wanted = type(attribute) == "string" and attribute:lower() or ""
	local own = BBCode:getLanguage()
	if wanted:sub(1, 1) == "~" then
		return ("," .. wanted:sub(2) .. ","):find("," .. own .. ",", 1, true) and "" or html
	end
	if wanted:sub(1, 1) == "|" then
		local inText, rest = html:match("^([^|<]*)|(.*)$")
		if inText then
			wanted, html = trim(inText):lower(), rest
		end
	end
	return (wanted == "" or wanted == own) and html or ""
end

local FORMATS = {
	b = function(_, html) return "<strong>" .. html .. "</strong>" end,
	i = function(_, html) return "<em>" .. html .. "</em>" end,
	u = function(_, html) return "<u>" .. html .. "</u>" end,
	s = function(_, html) return "<del>" .. html .. "</del>" end,
	p = function(_, html) return "<p>" .. html .. "</p>" end,
	pre = function(_, html) return "<pre>" .. html .. "</pre>" end,
	code = function(_, text) return "<pre>" .. hideBrackets(text) .. "</pre>" end,
	noparse = function(_, text) return hideBrackets(text) end,
	color = function(attribute, html)
		if type(attribute) ~= "string" or attribute == "" then
			return html
		end
		return color(withoutQuotes(attribute), html)
	end,
	size = function(attribute, html)
		local size = type(attribute) == "string" and FONT_SIZES[withoutQuotes(attribute):lower()] or DEFAULT_FONT_SIZE
		return '<font size="' .. size .. '">' .. html .. "</font>"
	end,
	center = function(_, html)
		return '<table width="100%" cellpadding="0" cellspacing="0"><tr><td align="center" valign="middle">' .. html .. "</td></tr></table>"
	end,
	list = function(_, html, state) return list(html, state) end,
	table = tableOf,
	quote = function(attribute, html)
		return frame(type(attribute) == "table" and table.concat(attribute, " ") or withoutQuotes(attribute), html)
	end,
	spoiler = function(attribute, html)
		local title = type(attribute) == "table" and table.concat(attribute, " ") or withoutQuotes(attribute)
		return frame("Spoiler" .. (title ~= "" and ": " .. title or ""), html)
	end,
	lang = lang,
	url = url,
	profile = function(_, text)
		local name = trim(unescape(text))
		if name == "" then
			return ""
		end
		return link("https://" .. BBCode.LinkHost .. "/app_profile/?ptype=1&pname=" .. urlEncode(name), hideBrackets(text))
	end
}
for level = 1, 6 do
	FORMATS["h" .. level] = function(attribute, html)
		if type(attribute) == "table" and attribute.color then
			html = color(attribute.color, html)
		end
		return "<h" .. level .. ">" .. html .. "</h" .. level .. ">"
	end
end
-- These ones need the server, or would load a picture: only their text is shown.
for _, tag in ipairs({ "img", "mail", "page", "forum", "topic", "post", "wiki", "time", "date" }) do
	FORMATS[tag] = function(_, text) return hideBrackets(text) end
end

------------------------------------------------------------------------------------------------------------
-- Reading of the text

-- "name", "name=value" or "name key=value key=value": the name, and the value or the table of the values
local function readTag(definition)
	local name, kind, rest = definition:match("^([A-Za-z0-9_]*)([= ]?)(.*)$")
	if name == "" or (kind == "" and rest ~= "") then
		return nil
	end
	if kind ~= " " then
		return name:lower(), rest
	end
	local attributes = {}
	for word in rest:gmatch("[^ ]+") do
		local key, value = word:match("^([^=]*)=(.*)$")
		if key then
			attributes[key:lower()] = withoutQuotes(value)
		else
			table.insert(attributes, withoutQuotes(word))
		end
	end
	return name:lower(), attributes
end

local Reader = {}
Reader.__index = Reader

function Reader:addText(text)
	if self.afterBlock then
		text = trimStart(text)
	end
	self.afterBlock = false
	local parts = self.stack[#self.stack].parts
	parts[#parts + 1] = text
end

-- A text of the player. ":name:" becomes "\1image\2", that "split" never cuts: toHtml writes the element at the end.
function Reader:addTyped(text)
	local parts, start = {}, 1
	local colon = text:find(":", 1, true)
	while colon and self.elements < BBCode.MaxElements do
		local last = text:find(":", colon + 1, true)
		if last == nil then
			break
		end
		local character, image = getEmoji(text:sub(colon + 1, last - 1))
		if character then
			table.insert(parts, text:sub(start, colon - 1) .. (image and "\1" .. image .. "\2" or character))
			self.elements = self.elements + 1
			start = last + 1
			last = text:find(":", start, true)
		end
		colon = last
	end
	self:addText(table.concat(parts) .. text:sub(start))
end

function Reader:open(tag, attributes, typed)
	table.insert(self.stack, { tag = tag, attributes = attributes, typed = typed, parts = {} })
	self.opened[tag] = (self.opened[tag] or 0) + 1
	self.elements = self.elements + 1
	self.afterBlock = false
end

function Reader:pop()
	local top = table.remove(self.stack)
	self.opened[top.tag] = self.opened[top.tag] - 1
	return top, table.concat(top.parts)
end

-- The tag at the top was never closed: it stays as it was typed
function Reader:giveUp()
	local top, html = self:pop()
	self.afterBlock = false
	self:addText(top.typed .. html)
end

function Reader:write(tag, attributes, html)
	local block = BLOCK_TAGS[tag]
	if block then
		html = trimEnd(trimStart(html))
		local parts = self.stack[#self.stack].parts
		if #parts > 0 then
			parts[#parts] = trimEnd(parts[#parts])
		end
	end
	self.afterBlock = false
	self:addText(FORMATS[tag](attributes, html, self))
	self.afterBlock = block
end

function Reader:close(tag)
	while self.stack[#self.stack].tag ~= tag do
		self:giveUp()
	end
	local top, html = self:pop()
	self:write(tag, top.attributes, html)
end

-- The position of the next closing tag, nil when there is none. Each text is searched only once for each tag.
function Reader:findClosing(tag, position)
	if self.neverClosed[tag] then
		return nil
	end
	local first, last = self.lower:find("[/" .. tag .. "]", position, true)
	if first == nil then
		self.neverClosed[tag] = true
	end
	return first, last
end

function Reader:read(text)
	local position, size = 1, #text
	local bracket
	while position <= size do
		local first = text:find("[", position, true)
		if first == nil then
			break
		end
		if bracket == nil or bracket < first then
			bracket = text:find("]", first, true)
			if bracket == nil then
				break
			end
		end
		if first > position then
			self:addTyped(text:sub(position, first - 1))
		end

		local typed = bracket - first < BBCode.MaxTagLength and text:sub(first, bracket) or ""
		local closing, definition = typed:match("^%[(/?)([^\n]*)%]$")
		local tag, attributes
		if definition then
			tag, attributes = readTag(definition)
		end

		if tag == nil or FORMATS[tag] == nil then
			-- not a tag, or not one of ours
			self:addText("[")
			position = first + 1
		elseif closing == "/" then
			if (self.opened[tag] or 0) > 0 then
				self:close(tag)
			else
				self:addText(typed)
			end
			position = bracket + 1
		elseif #self.stack > BBCode.MaxDepth or self.elements >= BBCode.MaxElements then
			self:addText(typed)
			position = bracket + 1
		elseif LITERAL_TAGS[tag] then
			local contentEnd, last = self:findClosing(tag, bracket + 1)
			if contentEnd then
				self.elements = self.elements + 1
				self:write(tag, attributes, text:sub(bracket + 1, contentEnd - 1))
				position = last + 1
			else
				self:addText(typed)
				position = bracket + 1
			end
		else
			self:open(tag, attributes, typed)
			position = bracket + 1
		end
	end
	if position <= size then
		self:addTyped(text:sub(position))
	end
	while #self.stack > 1 do
		self:giveUp()
	end
	return table.concat(self.stack[1].parts)
end

------------------------------------------------------------------------------------------------------------

-- Language of the player, in two letters
function BBCode:getLanguage()
	return tostring(getClientCfg("LanguageCode")):lower()
end

function BBCode:toHtml(text)
	text = text:gsub("\r\n", "\n"):gsub("%c", function(char)
		return (char == "\n" or char == "\t") and char or ""
	end)
	text = self:escape(emojisToNames(text, true))
	local reader = setmetatable({
		stack = { { parts = {} } }, opened = {}, elements = 0, neverClosed = {}, afterBlock = false, lower = text:lower()
	}, Reader)
	return (reader:read(text):gsub("\n", "<br>"):gsub("\1([^\2]*)\2", '<img src="%1" style="width: 1.2em; height: 1.2em">'))
end

local LANGUAGES = { en = true, fr = true, de = true, es = true, ru = true }

-- A whole text written by a player. "[fr]..." starts a part in French, up to the next language. What is written before the
-- first language is always shown, then one language: the one of the client, else English, else the first with a text.
function BBCode:toPage(text)
	local parts, start = { { code = "" } }, 1
	for from, code, to in text:gmatch("()%[(%a%a)%]%s?()") do
		code = code:lower()
		if LANGUAGES[code] then
			parts[#parts].text = text:sub(start, from - 1)
			table.insert(parts, { code = code })
			start = to
		end
	end
	parts[#parts].text = text:sub(start)

	local filled, first = {}, nil
	for _, part in ipairs(parts) do
		if part.code ~= "" and part.text:find("%S") then
			filled[part.code] = true
			first = first or part.code
		end
	end
	local own = self:getLanguage()
	local shown = filled[own] and own or filled.en and "en" or first

	local page = {}
	for _, part in ipairs(parts) do
		if part.code == "" or part.code == shown then
			table.insert(page, "[lang]" .. part.text .. "[/lang]")
		end
	end
	return self:toHtml(table.concat(page))
end
