-- links="click > view.hide; click > form.show", on any element: what it runs, without a script. An element knows nothing
-- of the others: a link names a trigger, then the call of another element, or of the <api> around it.
--
-- Triggers: click, enter, change (edit boxes); waiting (nothing is known yet), loaded, saved, error, missing (an error, and
-- nothing to show) (<api>).
-- Calls: show, hide on the id of an element, "box:id" when several have the same; load, save on "api".

if UILinks == nil then
	UILinks = {
		-- id of the element -> { links, handler, params }
		owners = {}
	}
end

local ELEMENT_CALLS = { show = true, hide = true }
local API_CALLS = { load = true, save = true }
local API_TRIGGERS = { waiting = true, loaded = true, saved = true, error = true, missing = true }

-- Attributes that hold the event of a trigger, for each tag
local BUTTON = { click = { "onclick_l", "params_l" } }
local GROUP = {
	click = { "group_onclick_l", "group_params_l" },
	enter = { "onenter", "params" },
	change = { "onchange", "onchange_params" }
}
local INSTANCE = { click = BUTTON.click, enter = GROUP.enter, change = GROUP.change }
local EVENTS = { view = {}, ctrl = BUTTON, group = GROUP, instance = INSTANCE }

-- Reads links="...". "triggers" holds the ones that exist here. What is wrong is written in the log, and left out.
function UILinks:parse(text, triggers, path)
	local links = {}
	for part in (text or ""):gmatch("[^;]+") do
		local trigger, target, call = part:match("^%s*([%w_]+)%s*>%s*([%w_:]+)%.([%w_]+)%s*$")
		local calls = target == "api" and API_CALLS or ELEMENT_CALLS
		if triggers[trigger or ""] and calls[call] then
			table.insert(links, { trigger = trigger, target = target, call = call })
		elseif part:find("%S") then
			debugInfo(path .. ": wrong link '" .. part .. "'")
		end
	end
	return links
end

function UILinks:parseApi(text, path)
	return self:parse(text, API_TRIGGERS, path)
end

-- attributes: the ones of an element that has links. Returns the attributes that run them at each event; what the element
-- ran itself is run after its links.
function UILinks:addElement(attributes)
	local events, changes = EVENTS[attributes.tag] or {}, {}
	local owner = { links = self:parse(attributes.links, events, attributes.path), after = {} }
	self.owners[attributes.path] = owner
	for _, link in ipairs(owner.links) do
		local handler, params = events[link.trigger][1], events[link.trigger][2]
		owner.after[link.trigger] = { attributes[handler] or "", attributes[params] or "" }
		changes[handler] = "lua"
		changes[params] = "UILinks:onEvent('" .. attributes.path .. "', '" .. link.trigger .. "')"
	end
	return changes
end

function UILinks:onEvent(path, trigger)
	local caller, owner = getUICaller(), self.owners[path]
	ApiBinding:onEvent(path)
	self:run(owner.links, path, trigger)
	local after = owner.after[trigger]
	if after[1] ~= "" then
		runAH(caller, after[1], after[2])
	end
end

function UILinks:run(links, path, trigger)
	for _, link in ipairs(links) do
		if link.trigger == trigger then
			if link.target == "api" then
				ApiBinding:call(path, link.call)
			else
				local element = self:find(link.target, path)
				if element then
					element.active = link.call == "show"
				else
					debugInfo(path .. ": no element '" .. link.target .. "'")
				end
			end
		end
	end
end

-- The parents of an element, from the nearest one to its window
function UILinks:parents(path)
	return function()
		path = path:match("^(ui:[^:]+:.+):[^:]*$")
		return path
	end
end

local function search(group, id)
	local found = group:find(id)
	for i = 0, group:getNumGroups() - 1 do
		found = found or search(group:getGroup(i), id)
	end
	return found
end

-- The nearest element of that id: in the group of "path", then in the ones around it. "box:id": the one that is in "box".
function UILinks:find(id, path)
	for parent in self:parents(path .. ":") do
		local element = getUI(parent, false)
		if element and element.find == nil then
			element = nil
		end
		for part in id:gmatch("[^:]+") do
			element = element and search(element, part)
		end
		if element then
			return element
		end
	end
	return nil
end
