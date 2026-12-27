-- The colours of the groups in the world builder's scene tree: a field before the name, for the groups of Ark's scene and
-- the builder groups, which a click changes, and a light background of all their rows. They are kept for the character on
-- this computer only: those of Ark's groups with the shape list's data (loadShapeData), that of a builder group with its
-- group (CWorldBuilder::setGroupColor). Before the field an arrow folds the rows of a group or decor layer, which is kept
-- for the character, too (saveView). world_builder.lua loads before it.

local T, link, colored, layerKey = WorldBuilder.text, WorldBuilder.link, WorldBuilder.colored, WorldBuilder.layerKey

-- The files keep the number of a colour here, so an entry keeps its place. The ten are as different as they get from each
-- other, from the colours of the tree's texts and from the panels, also for a red-green blind player. The third is the
-- colour of the background, dark enough for each text of the tree.
local Colors = {
	{"uiWbColorYellow", "#ffff33", "#5e5e13"},
	{"uiWbColorOlive", "#999900", "#484800"},
	{"uiWbColorBrown", "#996633", "#573a1d"},
	{"uiWbColorDarkRed", "#990033", "#7c0029"},
	{"uiWbColorPink", "#ff3399", "#7f194c"},
	{"uiWbColorLightPink", "#ffccff", "#614e61"},
	{"uiWbColorPurple", "#9900cc", "#67008a"},
	{"uiWbColorBlue", "#6699ff", "#2f4675"},
	{"uiWbColorTurquoise", "#00ffcc", "#00624f"},
	{"uiWbColorTeal", "#006666", "#004545"}
}
-- the opacity of the background under a group's head and under its other rows
local HeadOpacity, RowOpacity = "99", "4d"
-- a group without a colour
local NoColor = "#5a646c"

-- The field before a group's name, a link to its colours; color: the number of its colour, 0 without one.
local function field(color, action)
	return link(colored("■", Colors[color] and Colors[color][2] or NoColor), action, T("uittWbGroupColor")).."&nbsp;"
end

WorldBuilder.ColorField = "■ "

-- the rows of a group on the background of its colour (listRow); head and rest return their html
function WorldBuilder:tinted(color, head, rest)
	local tint = Colors[color] and Colors[color][3]
	self.rowTint = tint and tint..HeadOpacity
	local html = head()
	self.rowTint = tint and tint..RowOpacity
	html = html..rest()
	self.rowTint = nil
	return html
end

function WorldBuilder:builderGroupField(i)
	return field(self.objects[i].color, "WorldBuilder:chooseBuilderGroupColor("..i..")")
end

-- Ark's row of a group of the scene, the name of its colour: a group deleted and added again under its name is another one
local function arkRow(name)
	local props = SceneEditor.Groups[name].props
	return SceneEditor.GroupIds[name] or props.groupId
end

function WorldBuilder:arkGroupColor(i)
	local row = arkRow(self.arkGroups[i])
	local record = row and self.shapeData.groupColors[row]
	return record and record.color or 0
end

-- without a row the group is not in Ark's list yet, and its field has no colours to choose from
function WorldBuilder:arkGroupField(i)
	return field(self:arkGroupColor(i), arkRow(self.arkGroups[i]) and "WorldBuilder:chooseArkGroupColor("..i..")" or "")
end

function WorldBuilder:chooseBuilderGroupColor(i)
	local group = self.objects[i].group
	self:chooseColor(function(color)
		setWorldBuilderGroupColor(group, color)
	end)
end

function WorldBuilder:chooseArkGroupColor(i)
	local scene, row = tonumber(SceneEditor.sceneId), arkRow(self.arkGroups[i])
	self:chooseColor(function(color)
		self.shapeData.groupColors[row] = color > 0 and {scene = scene, color = color} or nil
		self:saveShapeData()
		self:refresh()
	end)
end

function WorldBuilder:chooseColor(action)
	self.setColor = action
	local menu = self.emptyMenu(140)
	for i, color in ipairs(Colors) do
		menu:addLine(i18n.get(color[1]), "lua", "WorldBuilder.setColor("..i..")", "wb_color_"..i)
		local r, g, b = color[2]:match("(%x%x)(%x%x)(%x%x)")
		menu:setUserGroupLeft(i - 1, createGroupInstance("menu_row_icon", "ui:interface:world_builder_menu:wb_color_"..i, {id = "color", sizeref = "",
			icon_texture = "blank.tga", icon_color = string.format("%d %d %d 255", tonumber(r, 16), tonumber(g, 16), tonumber(b, 16))}))
	end
	menu:addLine(i18n.get("uiWbColorNone"), "lua", "WorldBuilder.setColor(0)", "wb_color_0")
	launchContextMenuInGame("ui:interface:world_builder_menu")
end

WorldBuilder.FoldArrow = "▾ "

local function sceneKey(key)
	return (tonumber(SceneEditor.sceneId) or 0).."|"..key
end

-- What a group is folded under, by scene: one of Ark's under its row, as its colour, the others under their name. kind:
-- "ark" with its place in arkGroups, "recent" for the recent changes, else i is the pivot of a builder group or the first
-- object of a decor layer.
local function foldKey(self, kind, i)
	if kind == "recent" then
		return "0|recent"
	elseif kind == "ark" then
		local row = arkRow(self.arkGroups[i])
		return row and sceneKey("ark|"..row)
	end
	local key = layerKey(self.objects[i])
	return self.objects[i].type == "pivot" and sceneKey(key) or "0|"..key
end

-- folded without a scene holds in every scene until it is changed in one
local function everyScene(key)
	return "0|"..key:match("|(.*)")
end

local function isKeyFolded(self, key)
	return (self.folded[key] or self.folded[everyScene(key)]) == true
end

local function foldKeyed(self, key, folded)
	self.folded[everyScene(key)] = nil
	self.folded[key] = folded or nil
	self:saveView()
	self:refresh()
end

-- the name of a group Ark only shows, nil for any other head
local function onlyShown(self, kind, i)
	local name = kind == "ark" and self.arkGroups[i]
	return name and not SceneEditor.Groups[name].props.edit and name or nil
end

-- The rows of a group Ark only shows are folded in each opening of the scene until the arrow or the player's own Show
-- (groupAction) unfolds them
function WorldBuilder:unfoldShown(name, unfolded)
	self.unfolded[name] = unfolded and (SceneEditor.openId or 0) or nil
end

function WorldBuilder:isFolded(kind, i)
	local shown = onlyShown(self, kind, i)
	if shown then
		return self.unfolded[shown] ~= (SceneEditor.openId or 0)
	end
	local key = foldKey(self, kind, i)
	return key ~= nil and isKeyFolded(self, key)
end

function WorldBuilder:foldArrow(kind, i)
	local folds = onlyShown(self, kind, i) or foldKey(self, kind, i)
	return link(self:isFolded(kind, i) and "▸" or "▾", folds and "WorldBuilder:toggleFolded('"..kind.."', "..tostring(i)..")" or "", T("uittWbFoldRows")).."&nbsp;"
end

function WorldBuilder:toggleFolded(kind, i)
	local shown = onlyShown(self, kind, i)
	if shown then
		self:unfoldShown(shown, self:isFolded(kind, i))
		self:refresh()
	else
		foldKeyed(self, foldKey(self, kind, i), not self:isFolded(kind, i))
	end
end

-- A builder group made or deleted is not folded under its name, one renamed is as it was under the old one, which keeps
-- its folding for the undo.
function WorldBuilder:takeFolding(name, old)
	local key = sceneKey("pivot|"..name)
	local folded = old ~= nil and isKeyFolded(self, sceneKey("pivot|"..old))
	if isKeyFolded(self, key) ~= folded then
		foldKeyed(self, key, folded)
	end
end

-- whether the selection has objects in the group of object, or of a builder group's pivot, and whether the last one is
function WorldBuilder:selectionIn(object)
	local key = layerKey(object)
	local holds, last = false, false
	for i, selected in ipairs(self.selection) do
		if layerKey(selected) == key or object.type == "pivot" and selected.builder_group == object.group then
			holds, last = true, i == #self.selection
		end
	end
	return holds, last
end

-- After Ark's whole list of the scene's groups (onGroupIds): the colour and the folding of a group deleted there go.
-- Before the builder was open, which reads the file, the next list does it.
function WorldBuilder:dropGroupColors()
	if self.shapeData == nil then
		return
	end
	local listed = {}
	for _, row in pairs(SceneEditor.GroupIds) do
		listed[row] = true
	end
	local scene, dropped = tonumber(SceneEditor.sceneId), false
	for row, record in pairs(self.shapeData.groupColors) do
		if record.scene == scene and not listed[row] then
			self.shapeData.groupColors[row] = nil
			dropped = true
		end
	end
	if dropped then
		self:saveShapeData()
	end
	dropped = false
	for key in pairs(self.folded) do
		local row = key:match("^"..scene.."|ark|(%d+)$")
		if row and not listed[tonumber(row)] then
			self.folded[key] = nil
			dropped = true
		end
	end
	if dropped then
		self:saveView()
	end
end
