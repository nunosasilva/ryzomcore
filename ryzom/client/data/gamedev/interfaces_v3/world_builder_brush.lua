-- The world builder's brush: held down, the left button spreads shapes over a circle around the pointer and along its way
-- (CWorldBuilder's strokes and CWorldBuilderBrush). This file has its block in the shapes panel, the shapes it mixes and
-- how many more fit, and it puts a stroke's shapes into the scene. world_builder.lua loads before it.

local T, isEffect, shownFile, clamp, sortedKeys, groupSize, option, enableButton = WorldBuilder.text, WorldBuilder.isEffect,
	WorldBuilder.shownFile, WorldBuilder.clamp, WorldBuilder.sortedKeys, WorldBuilder.groupSize, WorldBuilder.option, WorldBuilder.enableButton

-- the most shapes of one stroke, which is one step of the undo
local StrokeShapes = 200
-- The brush's own limits: the most shapes of a group, the most new ones of one save and the most of a scene. Ark has no
-- such numbers, it refuses what its memory does not hold. Single placing and duplicating do not ask.
local GroupShapes, NewShapes, SceneShapes = 5000, 2000, 10000

local Brush = "ui:interface:world_builder_shapes:content:brush:"
local Values = Brush.."values:"
local BrushLeaf = "UI:SAVE:WORLD_BUILDER:BRUSH_"

-- The number fields of the block: how many of the saved leaf's units (world_builder.xml) are one of the field's, the
-- least and the greatest value, and what an emptied field takes; a leaf of -1 is the automatic value of the first two.
local Automatic = -1
-- the automatic width in spacings: the circle holds about ten shapes
local WidthSpacings = 4
local Fields = {
	spacing = {units = 100, low = 0.1, high = 1000, start = Automatic},
	width = {units = 100, low = 0, high = 100, start = Automatic},
	size_from = {units = 1, low = 1, high = 10000, start = 80},
	size_to = {units = 1, low = 1, high = 10000, start = 120},
	turn_from = {units = 1, low = -3600, high = 3600, start = 0},
	turn_to = {units = 1, low = -3600, high = 3600, start = 360}
}

-- the text each field shows, so one being typed in is not written over; a reload of the interface empties the fields
WorldBuilder.brushTexts = {}

-- The name without the number, or the letter a to h after a "_" or "-", that numbers the shapes of one kind:
-- fy_s2_palmtree_a and fy_s2_palmtree_b, ge_mission_snowman01 and ge_mission_snowman02. Only one is cut, so the parts of
-- two numbered buildings stay apart.
local function kindOf(file)
	local name, extension = file:lower():match("^(.-)(%.?[^.]*)$")
	return (name:match("^(.-)[_-]?%d+$") or name:match("^(.-)[_-][a-h]$") or name)..extension
end

-- the brush sets no effects: many of them cost light, sound and frames
function WorldBuilder:isBrushShape(file)
	return not isEffect(file)
end

-- the shapes of the palette of the same kind that can be placed, the file itself included, as a set
function WorldBuilder:relatedShapes(file)
	local kind = kindOf(file)
	local related = {[file] = true}
	for _, category in ipairs(self:categories()) do
		for _, other in ipairs(category.files) do
			if kindOf(other) == kind and self:isBrushShape(other) and self:isPlaceable(other) then
				related[other] = true
			end
		end
	end
	return related
end

-- how many more shapes the group takes, and the text of the limit that is reached first
function WorldBuilder:shapeRoom(group)
	local inScene = 0
	for _, entry in pairs(SceneEditor.Groups) do
		inScene = inScene + groupSize(entry.props)
	end
	local new = 0
	for _, k in pairs(SceneEditor:groupSlots(group)) do
		-- a row whose shape another interface took keeps its slot (SceneEditor:keepLostShape)
		local shape = SceneEditor.Shapes[SceneEditor.Groups[group][k]]
		if shape and shape.modified == "added" then
			new = new + 1
		end
	end
	local room, limit, key = GroupShapes - groupSize(SceneEditor.Groups[group].props), GroupShapes, "uiWbBrushGroupFull"
	if NewShapes - new < room then
		room, limit, key = NewShapes - new, NewShapes, "uiWbBrushSaveFull"
	end
	if SceneShapes - inScene < room then
		room, limit, key = SceneShapes - inScene, SceneShapes, "uiWbBrushSceneFull"
	end
	return math.max(room, 0), string.format(T(key), limit)
end

-- the same for one stroke of the brush
function WorldBuilder:strokeRoom(group)
	local room, limit = self:shapeRoom(group)
	if StrokeShapes < room then
		return StrokeShapes, string.format(T("uiWbBrushStrokeFull"), StrokeShapes)
	end
	return room, limit
end

-- The spacing the brush gives a shape by itself: its width, and for one that spreads over its foot, as a tree, twice the
-- foot, but at most half the width, so the crowns meet. nil when the client cannot load the shape.
local function ownSpacing(file)
	local width, foot = getWorldBuilderShapeWidth(file)
	if width and foot < width / 2 then
		return math.min(foot * 2, width / 2)
	end
	return width
end

-- The marked shapes that can be placed here, or the armed one alone, and the widest spacing; the others are left out,
-- which counts while a shape is armed. An armed effect is placed without the brush (applyBrush), so it is not left out.
function WorldBuilder:mixShapes()
	local mix, widest, left = {}, 0, 0
	for _, file in ipairs(sortedKeys(self.marked)) do
		local spacing = self:isBrushShape(file) and self:isPlaceable(file) and ownSpacing(file)
		if spacing then
			table.insert(mix, file)
			widest = math.max(widest, spacing)
		elseif self.placing and file ~= self.placing then
			left = left + 1
		end
	end
	if #mix == 0 and self.placing and self:isBrushShape(self.placing) then
		mix, widest = {self.placing}, ownSpacing(self.placing) or 0
	end
	if left ~= self.brushLeftOut then
		self.brushLeftOut = left
		if left > 0 then
			self:showMessage(string.format(T("uiWbBrushLeftOut"), left))
		end
	end
	self.brushMix = mix
	self.brushSpacing = math.max(widest, Fields.spacing.low)
end

-- a field's value and whether it is the automatic one
function WorldBuilder:brushValue(id)
	local saved = getDbProp(BrushLeaf..id:upper())
	if saved ~= Automatic or Fields[id].start ~= Automatic then
		return saved / Fields[id].units, false
	end
	return id == "spacing" and self.brushSpacing or math.min(self:brushValue("spacing") * WidthSpacings, Fields.width.high), true
end

-- the client's brush as the panel shows it, off while no shape is armed; an effect is placed by a click, one at a time
function WorldBuilder:applyBrush()
	if not (self.brushOn and self.placing and self:isBrushShape(self.placing)) then
		setWorldBuilderBrush()
		return
	end
	local values = {}
	for _, id in ipairs({"spacing", "width", "size_from", "size_to", "turn_from", "turn_to"}) do
		values[id] = self:brushValue(id)
	end
	setWorldBuilderBrush(self.brushMix, values.spacing, values.width, values.size_from / 100, values.size_to / 100,
		values.turn_from, values.turn_to, getDbProp(BrushLeaf.."TILTS") == 1)
end

function WorldBuilder:toggleBrush()
	self.brushOn = not self.brushOn
	if self.brushOn and self.placing then
		for file in pairs(self:relatedShapes(self.placing)) do
			self.marked[file] = true
		end
	end
	self:showStatusMessage()
	self:showPalette()
end

function WorldBuilder:toggleBrushTilts()
	setDbProp(BrushLeaf.."TILTS", 1 - getDbProp(BrushLeaf.."TILTS"))
	self:showBrush()
end

-- Keep size and Keep rotation, for the shapes a click places: the brush has numbers of its own, so they rest while it is on
local function showKeep(self, id)
	local kept = not self.brushOn and option(id:upper())
	getUI(Brush.."switch:"..id..":on").active = kept
	enableButton(Brush.."switch:"..id, not self.brushOn)
	return kept
end

-- they stand beside Brush, and under it where a language's texts are too long for one row
local function placeKeep(self)
	local switch, brush, size = getUI(Brush.."switch"), getUI(Brush.."switch:toggle"), getUI(Brush.."switch:keep_size")
	-- the panel may not have been laid out yet
	switch:updateCoords()
	-- the xml's places are those of one row
	self.keepX, self.switchHeight = self.keepX or size.x, self.switchHeight or switch.h
	local row = brush.w + size.w + getUI(Brush.."switch:keep_rotation").w + 2 * self.keepX
	local under = row > getUI("ui:interface:world_builder_shapes").w + getUI(Brush:sub(1, -2)).w
	size.x = under and -brush.w or self.keepX
	size.y = under and -size.h or 0
	switch.h = self.switchHeight + (under and size.h or 0)
	getUI(Values:sub(1, -2)).y = -switch.h
end

function WorldBuilder:toggleKeep(id)
	local leaf = "UI:SAVE:WORLD_BUILDER:"..id:upper()
	setDbProp(leaf, 1 - getDbProp(leaf))
	self:showBrush()
end

-- Enter, or the keyboard left the field: a number counts, an emptied field starts again, anything else brings the last
-- value back
function WorldBuilder:applyBrushField(id)
	local field = Fields[id]
	local text = getUI(Values..id..":field:eb").input_string:match("^%s*(.-)%s*$")
	local number = self:decimalPoint(text)
	local value = number and tonumber(number)
	if number == nil then
		self:showUnclear(text)
	elseif text == "" then
		setDbProp(BrushLeaf..id:upper(), field.start)
	elseif value and text ~= self.brushTexts[id] then
		value = clamp(value, field.low, field.high)
		setDbProp(BrushLeaf..id:upper(), math.floor(value * field.units + 0.5))
	end
	self.brushTexts[id] = nil
	self:showBrush()
end

-- the automatic value stands in grey in an empty field
function WorldBuilder:showBrushHint(id)
	getUI(Values..id..":hint").active = getUI(Values..id..":field:eb").input_string == ""
end

-- The block with the brush's state, which the client takes too. y: where it starts in the panel; returns where the
-- shape list goes on. The sort mode has its hint there, and with no shape in hand no brush.
function WorldBuilder:showBrush(y)
	local block = getUI(Brush:sub(1, -2))
	local values = getUI(Values:sub(1, -2))
	block.y = y or block.y
	block.active = not self.sorting
	getUI("ui:interface:world_builder_shapes:content:sort").active = self.sorting == true
	if self.sorting then
		return self:showSortHint(block.y)
	end
	placeKeep(self)
	getUI(Brush.."switch:toggle:on").active = self.brushOn == true
	setWorldBuilderKeep(showKeep(self, "keep_size"), showKeep(self, "keep_rotation"))
	values.active = self.brushOn == true
	block.h = getUI(Brush.."switch").h + (self.brushOn and values.h or 0)
	if self.brushOn then
		self:mixShapes()
		local names = {}
		for _, file in ipairs(self.brushMix) do
			table.insert(names, shownFile(file))
		end
		names = table.concat(names, ", ")
		getUI(Values.."mix").text = #self.brushMix > 0 and string.format(T("uiWbBrushMix"), #self.brushMix, names) or T("uiWbBrushPick")
		getUI(Values.."names").tooltip = names
		for id in pairs(Fields) do
			local value, automatic = self:brushValue(id)
			local text = string.format("%g", value)
			if automatic then
				getUI(Values..id..":hint").text = #self.brushMix > 0 and string.format("%.2f", value) or "—"
				text = ""
			end
			if text ~= self.brushTexts[id] then
				self.brushTexts[id] = text
				getUI(Values..id..":field:eb").input_string = text
			end
			self:showBrushHint(id)
		end
		getUI(Values.."tilts:toggle:on").active = getDbProp(BrushLeaf.."TILTS") == 1
		self:showBrushRoom()
	end
	self:applyBrush()
	return block.y - block.h
end

-- what still fits, which every edit changes
function WorldBuilder:showBrushRoom()
	if not self.brushOn then
		return
	end
	local group = self:editGroup()
	local text = T("uiWbNoEditGroup")
	if group and SceneEditor.Groups[group] then
		local room, limit = self:strokeRoom(group)
		text = string.format(T("uiWbBrushRoom"), room).." "..limit
	end
	getUI(Values.."room").text = text
end

-- The client's calls (CWorldBuilder), in the order they come. The left button went down on the world with the brush on:
function WorldBuilder:startStroke()
	local refusal = self:placeRefusal(self.placing)
	if refusal then
		self:showMessage(T(refusal))
		return
	end
	local group = self:editGroup()
	local room, limit = self:strokeRoom(group)
	if room == 0 then
		self:showMessage(limit)
		return
	end
	self.strokeLimit = limit
	-- what changed while another stroke was held did not reach the client
	self:applyBrush()
	startWorldBuilderStroke(group, room)
end

-- the group the armed shape may be placed into, asked each frame of a stroke
function WorldBuilder:strokeGroup(file)
	return self:placeRefusal(file) == nil and self:editGroup() or ""
end

function WorldBuilder:strokeFull()
	self:showMessage(self.strokeLimit)
end

-- the stroke ended without its shapes, though the player did not end it
function WorldBuilder:strokeLost()
	self:showMessage(T(self.placing and self:placeRefusal(self.placing) or "uiWbBrushLost"))
end

-- the stroke ended: its shapes go into the group in edit. onWorld, onGround: the pointer was over the world and over
-- ground at all.
function WorldBuilder:placeStroke(onWorld, onGround)
	local stroke = getWorldBuilderStroke()
	if #stroke == 0 then
		if onWorld then
			self:showMessage(T(onGround and "uiWbBrushTooClose" or "uiWbNoSurface"))
		end
		return
	end
	local group = self:editGroup()
	local room, limit = self:strokeRoom(group)
	local ids, poses, files = {}, {}, {}
	for n, shape in ipairs(stroke) do
		if n > room then
			break
		end
		local pos = shape.pos
		local id = self:createNewShape(self:newRecord(group, {file = shape.file, pos = {pos.x, pos.y, pos.z}, rot = {0, 0, 0}, setup = {}}))
		if id then
			table.insert(ids, id)
			poses[n] = id
			files[shape.file] = true
		end
	end
	if #ids > 0 then
		poseWorldBuilderStroke(poses)
		for _, id in ipairs(ids) do
			self:takeNewPose(id)
		end
		self:updateForm()
		worldBuilderAddedShapes(ids)
		self:addRecent(sortedKeys(files))
	end
	if #stroke > room then
		self:showMessage(limit)
	end
end
