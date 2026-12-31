-- For the tests: the elements of an interface XML, made from the real files. FakeInterface.load(files) reads the templates
-- and the groups; getUI(id) then gives the elements, with only the Lua properties that the client has for their type: a
-- wrong id gives nil and an unknown property is an error, as in the client. The tag <api> and the attributes "api" and "links"
-- call ApiBinding, as api_parser.cpp does; FakeInterface.draw() and FakeInterface.act(id, trigger) then play the
-- player, changeValue(name) the database, and runProc(id) a <proc>.

FakeInterface = { templates = {}, root = nil, blocks = {}, links = {}, procs = {}, caller = nil }

local PROPERTIES = {
	emoji_text = { text = "" },
	view = { active = true, x = 0, y = 0, w = 0, h = 0 },
	text = { text = "", hardtext = "", color = "" },
	bitmap = { texture = "", color = "" },
	button = { frozen = false, pushed = false },
	text_button = { frozen = false, pushed = false, hardtext = "" },
	container = { opened = false, title = "", localize = true },
	edit_box = { input_string = "", cursor_pos = 0 },
	tab = { selection = 0 },
	combo_box = { selection = -1 }
}

local function unescape(text)
	return (text:gsub("&lt;", "<"):gsub("&gt;", ">"):gsub("&quot;", '"'):gsub("&amp;", "&"))
end

local function parse(text)
	text = text:gsub("<!%-%-.-%-%->", ""):gsub("<%?.-%?>", "")
	text = text:gsub('"[^"]*"', function(value) return (value:gsub(">", "&gt;")) end)
	local root = { tag = "", attributes = {}, children = {} }
	local stack = { root }
	for closing, tag, attributes, empty in text:gmatch("<(/?)([%w_]+)([^<>]-)(/?)>") do
		if closing == "/" then
			assert(table.remove(stack).tag == tag, tag)
		else
			local node = { tag = tag, attributes = {}, children = {} }
			for name, value in attributes:gmatch('([%w_]+)%s*=%s*"([^"]*)"') do
				node.attributes[name] = unescape(value)
			end
			table.insert(stack[#stack].children, node)
			if empty == "" then
				table.insert(stack, node)
			end
		end
	end
	assert(#stack == 1, "element not closed")
	return root.children[1]
end

local Element = {}

local Group = {}

function Group:find(id)
	return rawget(self, "children")[id]
end

function Group:getNumGroups()
	return #rawget(self, "groups")
end

function Group:getGroup(index)
	return rawget(self, "groups")[index + 1]
end

function Group:addGroup(group)
	local id = rawget(group, "attributes").id
	assert(rawget(self, "children")[id] == nil, "same id twice: " .. id)
	rawget(self, "children")[id] = group
	table.insert(rawget(self, "groups"), group)
end

function Group:delGroup(group)
	rawget(self, "children")[rawget(group, "attributes").id] = nil
	for i, child in ipairs(rawget(self, "groups")) do
		if child == group then
			table.remove(rawget(self, "groups"), i)
		end
	end
end

function Group:resetTexts()
	rawset(self, "texts", {})
end

function Group:addText(text)
	table.insert(rawget(self, "texts"), text)
end

function Element:renderHtml(html)
	assert(rawget(self, "type") == "html")
	rawset(self, "html", html)
end

local run

-- Shows the group of a tab and hides those of the others, then runs the script of its button
local function selectTab(tab, selection)
	for id, button in pairs(rawget(tab, "children")) do
		local attributes = rawget(button, "attributes")
		local index = tonumber(id:match("^tab(%d+)$"))
		local parent = rawget(tab, "id")
		local group
		while attributes.group and not group do
			parent = assert(parent:match("^(.*):[^:]*$"), "no group " .. attributes.group)
			group = getUI(parent .. ":" .. attributes.group)
		end
		if group then
			group.active = index == selection
		end
	end
	local button = rawget(tab, "children")["tab" .. selection]
	run(rawget(button, "attributes").params_l, button)
end

-- element:method(), element.property, element.child
local meta = {
	__index = function(self, name)
		local value = rawget(self, "properties")[name]
		if value ~= nil then
			return value
		end
		return Element[name] or rawget(self, "tag") == "group" and Group[name] or rawget(self, "children")[name]
	end,
	__newindex = function(self, name, value)
		local old = rawget(self, "properties")[name]
		assert(old ~= nil, rawget(self, "id") .. " has no property " .. name)
		assert(type(old) == type(value), rawget(self, "id") .. "." .. name .. " cannot be a " .. type(value))
		rawget(self, "properties")[name] = value
		local attributes = rawget(self, "attributes")
		if name == "selection" and rawget(self, "type") == "tab" then
			selectTab(self, value)
		elseif name == "active" and old and not value and attributes.on_deactive == "lua" then
			run(attributes.on_deactive_params, self)
		end
	end
}

local function replaceParameters(node, parameters)
	local copy = { tag = node.tag, attributes = {}, children = {} }
	for name, value in pairs(node.attributes) do
		copy.attributes[name] = value:gsub("#([%a_][%w_]*)", function(parameter)
			return assert(parameters[parameter], "no parameter " .. parameter)
		end)
	end
	for _, child in ipairs(node.children) do
		table.insert(copy.children, replaceParameters(child, parameters))
	end
	return copy
end

local build, add

-- The attributes that ApiBinding wants on an element
local function bind(parent, node)
	if node.attributes.api == nil and node.attributes.links == nil then
		return
	end
	local attributes = { tag = node.tag, path = rawget(parent, "id") .. ":" .. tostring(node.attributes.id) }
	for name, value in pairs(node.attributes) do attributes[name] = value end
	for name, value in pairs(ApiBinding:addElement(attributes)) do node.attributes[name] = value end
end

local function addBlock(parent, node)
	local attributes = { tag = "api", path = rawget(parent, "id") }
	for name, value in pairs(node.attributes) do attributes[name] = value end
	ApiBinding:openBlock(attributes)
	local groups = rawget(parent, "groups")
	local first = #groups + 1
	for _, child in ipairs(node.children) do
		add(parent, child)
	end
	local shown = groups[first] or parent
	ApiBinding:closeBlock({ tag = "api", path = rawget(shown, "id") })
	table.insert(FakeInterface.blocks, rawget(shown, "id"))
end

add = function(parent, node)
	if node.tag == "api" then
		addBlock(parent, node)
		return
	end
	if node.tag == "link" then
		table.insert(FakeInterface.links, { parent = parent, attributes = node.attributes })
		return
	end
	bind(parent, node)
	if node.tag == "instance" then
		local template = assert(FakeInterface.templates[node.attributes.template], "no template " .. node.attributes.template)
		local parameters = {}
		for name, value in pairs(template.attributes) do parameters[name] = value end
		for name, value in pairs(node.attributes) do parameters[name] = value end
		for _, child in ipairs(template.children) do
			add(parent, replaceParameters(child, parameters))
		end
	elseif node.tag == "group" or node.tag == "ctrl" or node.tag == "view" then
		local element = build(node, rawget(parent, "id"))
		local children = rawget(parent, "children")
		local id = node.attributes.id
		assert(id and children[id] == nil, "no id or same id twice: " .. tostring(id) .. " in " .. rawget(parent, "id"))
		children[id] = element
		if node.tag == "group" then
			table.insert(rawget(parent, "groups"), element)
		end
	end
end

build = function(node, parentId)
	local type = node.attributes.type or (node.attributes.style and "text_button") or "group"
	local element = {
		id = parentId .. ":" .. tostring(node.attributes.id), tag = node.tag, type = type, attributes = node.attributes,
		children = {}, groups = {}, properties = {}
	}
	for _, properties in ipairs({ PROPERTIES.view, PROPERTIES[type] or {} }) do
		for name, value in pairs(properties) do element.properties[name] = value end
	end
	for name, value in pairs(element.properties) do
		local attribute = node.attributes[name]
		if attribute then
			if _G.type(value) == "boolean" then
				element.properties[name] = attribute == "true"
			elseif _G.type(value) == "number" then
				element.properties[name] = tonumber(attribute) or 0
			else
				element.properties[name] = attribute
			end
		end
	end
	setmetatable(element, meta)
	for _, child in ipairs(node.children) do
		add(element, child)
	end
	if node.attributes.scroll == "true" then
		element.children.scroll_bar = setmetatable({
			id = element.id .. ":scroll_bar", tag = "ctrl", type = "scroll", attributes = {}, children = {}, groups = {}, properties = { value = 0 }
		}, meta)
	end
	return element
end

local function read(file)
	local handle = assert(io.open(file, "rb"))
	local text = handle:read("*a")
	handle:close()
	return parse(text)
end

-- files: every file that holds a template or a window needed, or its text; windows: ids of the windows to build
function FakeInterface.load(files, windows)
	local groups = {}
	for _, file in ipairs(files) do
		for _, node in ipairs((file:find("^%s*<") and parse(file) or read(file)).children) do
			if node.tag == "template" then
				FakeInterface.templates[node.attributes.name] = node
			elseif node.tag == "group" then
				groups[node.attributes.id] = node
			elseif node.tag == "proc" then
				FakeInterface.procs[node.attributes.id] = node
			end
		end
	end
	FakeInterface.root = setmetatable({
		id = "ui:interface", tag = "group", type = "group", attributes = {}, children = {}, groups = {}, properties = {}
	}, meta)
	for _, id in ipairs(windows) do
		add(FakeInterface.root, assert(groups[id], "no window " .. id))
	end
end

function getUI(id)
	assert(id:sub(1, 13) == "ui:interface:", id)
	local element = FakeInterface.root
	for name in id:sub(14):gmatch("[^:]+") do
		element = element and element:find(name)
	end
	return element
end

-- An instance of a template that is not in the interface yet (addGroup)
function createGroupInstance(name, parentId, parameters)
	local template = assert(FakeInterface.templates[name], "no template " .. name)
	assert(template.attributes.keep == "true", name .. " is not kept")
	local all = {}
	for _, values in ipairs({ template.attributes, parameters }) do
		for key, value in pairs(values) do all[key] = value end
	end
	return build(replaceParameters(template.children[1], all), parentId)
end

function getUICaller()
	return FakeInterface.caller
end

local function isShown(id)
	while id ~= "ui:interface" do
		if not getUI(id).active then
			return false
		end
		id = id:match("^(.*):[^:]*$")
	end
	return true
end

-- One frame: the blocks <api> that are on the screen
function FakeInterface.draw()
	for _, id in ipairs(FakeInterface.blocks) do
		if isShown(id) then
			ApiBinding:onDraw(id)
		end
	end
end

run = function(script, caller)
	local before = FakeInterface.caller
	FakeInterface.caller = caller
	assert((loadstring or load)(script))()
	FakeInterface.caller = before
end

-- A value of the database changes: the scripts of the links that depend on it
function FakeInterface.changeValue(name)
	for _, link in ipairs(FakeInterface.links) do
		if link.attributes.action == "lua" and (link.attributes.expr or ""):find("@" .. name .. ")", 1, true) then
			run(link.attributes.params, link.parent)
		end
	end
end

-- The scripts of a <proc>
function FakeInterface.runProc(id)
	for _, action in ipairs(FakeInterface.procs[id].children) do
		if action.attributes.handler == "lua" then
			run(action.attributes.params, nil)
		end
	end
end

-- What the player does on an element: "click", "enter" or "change"
function FakeInterface.act(id, trigger)
	assert(isShown(id), id .. " is hidden")
	local element = getUI(id)
	local parentId, index = id:match("^(.*):tab(%d+)$")
	if rawget(element, "properties").frozen then
		return
	elseif parentId and rawget(getUI(parentId), "type") == "tab" then
		getUI(parentId).selection = tonumber(index)
		return
	end
	local names = rawget(element, "tag") == "group" and { click = { "group_onclick_l", "group_params_l" } } or { click = { "onclick_l", "params_l" }, over = { "onover", "params_over" } }
	names.enter, names.change = { "onenter", "params" }, { "onchange", "onchange_params" }
	local attributes = rawget(element, "attributes")
	assert(attributes[names[trigger][1]] == "lua", id .. " runs no script")
	run(attributes[names[trigger][2]], element)
end
