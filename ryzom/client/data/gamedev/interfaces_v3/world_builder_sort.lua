-- The sort mode of the world builder's shape list ("Sort list" in its right click menu): a category goes to another place
-- by its name, the marked shapes into another category. No shape is taken in hand meanwhile. world_builder.lua loads
-- before it and has the list, its categories and the pointer's drags (WorldBuilder:followDrag).

local AllShapes, Favourites, Recent, clamp, placeOf, shownFile, sortedKeys, T = WorldBuilder.AllShapes, WorldBuilder.Favourites,
	WorldBuilder.Recent, WorldBuilder.clamp, WorldBuilder.placeOf, WorldBuilder.shownFile, WorldBuilder.sortedKeys, WorldBuilder.text

local Panel = "ui:interface:world_builder_shapes:content"
local List = Panel..":shape_list"
local Hint = Panel..":sort"
local Rows = List..":text_list"
-- what a drag shows: the category the shapes go into, the line a category goes to, the name at the pointer
local Target, Line, Label = Panel..":sort_target", Panel..":sort_line", Panel..":sort_label"
-- a press that moves no more than this many pixels is a click (CWorldBuilder::ClickPixels)
local ClickPixels = 4
-- a drag this close to the list's upper or lower edge, or past it, scrolls the list by this many pixels in a second
local ScrollEdge, ScrollSpeed = 24, 400
-- the name stands this far beside and under the pointer
local LabelX, LabelY = 14, 18

function WorldBuilder:toggleSorting()
	if self.sorting then
		self:endSorting()
	-- the panel may go while its menu is open
	elseif getUI("ui:interface:world_builder_shapes").active then
		self.sorting = true
		self.marked = {}
		self:showPalette()
	end
end

-- A drag under way goes without effect; the button is still down, so the next press starts the next one. The list has its
-- shapes again and stands where it stood.
local function endDrag(self)
	local offset = self.listOffset
	self.drag, self.drop, self.listOffset = nil
	for _, view in ipairs({Target, Line, Label}) do
		getUI(view).active = false
	end
	if offset then
		self:showPalette()
		getUI(Rows).ofsy = offset
	end
end

-- also the builder's close (onClose)
function WorldBuilder:leaveSorting()
	if self.sorting then
		endDrag(self)
		self.sorting = nil
		self.marked, self.lastMarked = {}, nil
	end
end

function WorldBuilder:endSorting()
	self:leaveSorting()
	self:showPalette()
end

-- Esc (CWorldBuilder::cancelSorting): the drag under way goes, or the mode; false when it was not on
function WorldBuilder:cancelSorting()
	if self.drop then
		endDrag(self)
	elseif self.sorting then
		self:endSorting()
	else
		return false
	end
	return true
end

-- The hint with its "Done sorting" stands in the place of the brush block (showBrush), from y on; returns where the list
-- goes on. The xml's height is the one without the text.
function WorldBuilder:showSortHint(y)
	local hint, text = getUI(Hint), getUI(Hint..":text")
	self.sortHintHeight = self.sortHintHeight or hint.h
	hint.y = y
	text:updateCoords()
	hint.h = self.sortHintHeight + text.h
	return y - hint.h
end

-- A click marks the shape, in the category it was clicked in, or takes the mark away; with Shift all from the one clicked
-- before to this one are marked.
function WorldBuilder:markShape(i)
	local from
	for k, file in ipairs(isShiftDown() and self.paletteRows or {}) do
		if file == self.lastMarked and self.paletteKeys[k] == self.lastMarkedKey then
			from = k
		end
	end
	local file, key = self.paletteRows[i], self.paletteKeys[i]
	if from then
		for k = math.min(from, i), math.max(from, i) do
			self.marked[self.paletteRows[k]] = self.paletteKeys[k]
		end
	else
		self.marked[file] = self.marked[file] ~= key and key or nil
	end
	self.lastMarked, self.lastMarkedKey = file, key
	self:showPalette()
end

-- With the categories made anew (WorldBuilder:categories): a shape that left the category it is marked in is no longer marked.
function WorldBuilder:dropLostMarks()
	local kept = {}
	for _, category in ipairs(self.categoryList) do
		for _, file in ipairs(category.files) do
			if self.marked[file] == category.key then
				kept[file] = category.key
			end
		end
	end
	self.marked = kept
end

-- the heads a drag shows from the list's top down, each with its upper and lower edge
local function shownHeads(self)
	local cells = getUI(Rows..":GLA:TABLE0")
	local heads = {}
	for n, row in ipairs(sortedKeys(self.categoryRows)) do
		local head = cells:getGroup(row - 1)
		heads[n] = {key = self.categoryRows[row], top = head.y_real + head.h_real, bottom = head.y_real}
	end
	return heads
end

-- the list's row with the category's head; a search leaves out one without a hit
local function headRow(self, key)
	for row, shown in pairs(self.categoryRows) do
		if shown == key then
			return row
		end
	end
end

-- where the category goes at y: between the two heads over and under the nearest gap in sight, nil beside its own place
local function gapAt(self, key, y)
	local list = getUI(List)
	local heads = shownHeads(self)
	local gap
	for n = 1, #heads + 1 do
		local over, under = heads[n - 1], heads[n]
		local edge = under and under.top or over.bottom
		if edge >= list.y_real and edge <= list.y_real + list.h_real and (gap == nil or math.abs(edge - y) < math.abs(gap.y - y)) then
			gap = {y = edge, over = over and over.key, under = under and under.key}
		end
	end
	return gap and gap.over ~= key and gap.under ~= key and gap or nil
end

-- the head under y whose category takes a marked shape: All shapes and Recent take none, and each has its own already
local function targetAt(self, y)
	for _, head in ipairs(shownHeads(self)) do
		if y <= head.top and y > head.bottom and head.key ~= AllShapes and head.key ~= Recent then
			for _, key in pairs(self.marked) do
				if key ~= head.key then
					return head
				end
			end
		end
	end
end

-- a view of the panel from the interface's left and top on
local function showAt(view, left, top)
	local panel = getUI(Panel)
	view.active = true
	view.x, view.y = left - panel.x_real, top - panel.y_real - panel.h_real
end

local function scrollBy(step)
	local rows = getUI(Rows)
	rows.ofsy = clamp(rows.ofsy + step, 0, math.max(rows.h_real - rows.max_h_real, 0))
end

local function scrollAtEdge(y, seconds)
	local list = getUI(List)
	local step = math.ceil(seconds * ScrollSpeed)
	if y > list.y_real + list.h_real - ScrollEdge then
		step = -step
	elseif y >= list.y_real + ScrollEdge then
		step = 0
	end
	scrollBy(step)
end

-- What a press on the list starts (WorldBuilder:gripAt): the drag, and its drop, which goes where the list showed it last.
-- A shape takes the other marked ones along when it is marked. Under a drag the list has the heads of all categories alone
-- (listOffset, treeHtml), as each may be a target and open ones would push the others far away. A search leaves categories
-- out, so none is moved then.
function WorldBuilder:dragFromList(x, y)
	local row = self:paletteRowAt(x, y)
	local i, key = self.shapeRows[row], self.categoryRows[row]
	if i == nil and (key == nil or self.searching) then
		return
	end
	local file = self.paletteRows[i]
	key = key or self.paletteKeys[i]
	-- the row the head of its category had before the drag, the height of a row and where the pointer was last
	local from, high, last
	local target, gap, time
	return function(dx, dy)
		if time == nil then
			if math.max(math.abs(dx), math.abs(dy)) <= ClickPixels then
				return
			end
			time = nltime.getLocalTime()
			-- the search box would take the Esc that ends the drag
			resetCaptureKeyboard()
			if file == nil then
				self.current = key
			elseif self.marked[file] ~= key then
				self.marked = {[file] = key}
			end
			-- drawn anew, the list has no link left that takes the release for a click; its rows have their places in the
			-- next frame
			self.listOffset = getUI(Rows).ofsy
			from = headRow(self, key)
			self:showPalette()
			return
		end
		local now = nltime.getLocalTime()
		local px, py = x + dx, y + dy
		local list = getUI(List)
		local over = px >= list.x_real and px < list.x_real + list.w_real
		if high == nil then
			-- the head of the category it comes from goes under the pointer
			for _, head in ipairs(shownHeads(self)) do
				high = head.top - head.bottom
				if head.key == key then
					scrollBy(py - head.bottom - math.floor(high / 2))
				end
			end
		elseif over then
			scrollAtEdge(py, (now - time) / 1000)
		end
		time = now
		py = clamp(py, list.y_real + 1, list.y_real + list.h_real)
		last = py
		target = file and over and targetAt(self, py) or nil
		gap = not file and over and gapAt(self, key, py) or nil
		local light, line, label = getUI(Target), getUI(Line), getUI(Label)
		light.active, line.active = false, false
		if target then
			local top, bottom = math.min(target.top, list.y_real + list.h_real), math.max(target.bottom, list.y_real)
			showAt(light, list.x_real, top)
			light.w, light.h = list.w_real, top - bottom
		elseif gap then
			showAt(line, list.x_real, gap.y + 1)
			line.w = list.w_real
		end
		local count = #sortedKeys(self.marked)
		local category = self:categoryOf(key)
		getUI(Label..":text").text = file and (count > 1 and string.format(T("uiWbSelectedCount"), count) or shownFile(file)) or category and category.name or ""
		showAt(label, px + LabelX, math.max(py - LabelY, list.y_real + label.h_real))
	end, function()
		local list, offset = getUI(List), self.listOffset
		endDrag(self)
		if target then
			self:moveMarked(target.key)
		elseif gap then
			self:moveCategory(key, gap)
		end
		local row = headRow(self, key)
		if target and row then
			-- the category they come from stays where it was, and its last row in sight when it got short
			local after = self.treeEnd + 1
			for head in pairs(self.categoryRows) do
				if head > row then
					after = math.min(after, head)
				end
			end
			getUI(Rows).ofsy = math.min(offset + (row - from) * high, (after - 2) * high)
		elseif gap and row then
			-- its head stays under the pointer
			getUI(Rows).ofsy = math.floor((row - 0.5) * high) - (list.y_real + list.h_real - last)
		end
	end
end

-- Favourites and the lists the client makes keep a shape that is dragged out of them, and a favourite stays in its category.
-- The category may have left the list since it was shown (Ark's catalogue).
function WorldBuilder:moveMarked(key)
	local target = self:categoryOf(key)
	if target == nil then
		return
	end
	for file, from in pairs(self.marked) do
		local category = self:categoryOf(from)
		if key == Favourites then
			self.shapeData.favourites[file] = true
		elseif from ~= key then
			self:addFile(target, file)
			if category and category.kind ~= "special" then
				self:removeFile(category, file)
			end
		end
	end
	self.marked = {}
	self.current = key
	self:dataChanged()
end

function WorldBuilder:moveCategory(key, gap)
	local keys = self.categoryKeys
	local place = placeOf(keys, key)
	if place and placeOf(keys, gap.under or gap.over) then
		table.remove(keys, place)
		table.insert(keys, gap.under and placeOf(keys, gap.under) or placeOf(keys, gap.over) + 1, key)
		self.shapeData.order = keys
		self:dataChanged()
	end
end
