-- World builder panels (world_builder.xml: toolbar, shapes, scene and properties column, status bar), the shape
-- palette and the requests to Ark. Picking, gizmo and undo are in the client (CWorldBuilder); this file keeps the
-- SceneEditor tables (sceneedit.lua) up to date.

-- A reload of the scripts keeps the table, also one of an older version of this file: each field it lacks starts here.
-- The snap check boxes are UI:SAVE:WORLD_BUILDER leaves (world_builder.xml); the steps are numbers, which the leaves
-- cannot hold, so they start again each session.
WorldBuilder = WorldBuilder or {}
WorldBuilder.moveStep = WorldBuilder.moveStep or 1
WorldBuilder.rotateStep = WorldBuilder.rotateStep or 0
WorldBuilder.objects = WorldBuilder.objects or {}
-- a reload makes the fields of a link anew, empty (showLinks); linkRow: the row whose link they show
WorldBuilder.linkRow = nil
-- the text and value of each number field, by part and axis
WorldBuilder.shown = WorldBuilder.shown or {}
WorldBuilder.arkGroups = WorldBuilder.arkGroups or {}
-- the conflicts as the scene panel lists them (resolveConflict)
WorldBuilder.shownConflicts = WorldBuilder.shownConflicts or {}
WorldBuilder.paletteRows = WorldBuilder.paletteRows or {}
-- the keys of the palette's categories the client makes itself
local AllShapes, Favourites, Recent, ClientFiles = "*all", "*favourites", "*recent", "*client"
-- the palette's marked shapes, in the sort mode each with its category's key, the current category and the page
WorldBuilder.marked = WorldBuilder.marked or {}
WorldBuilder.current = WorldBuilder.current or AllShapes
WorldBuilder.page = WorldBuilder.page or 1
-- the scene tree's page of each layer and builder group (pagedRows)
WorldBuilder.layerPages = WorldBuilder.layerPages or {}
WorldBuilder.lowerNames = WorldBuilder.lowerNames or {}
WorldBuilder.infoFrames = WorldBuilder.infoFrames or 0
-- the requests waiting for Ark's pages (queueBrowse)
WorldBuilder.browseQueue = WorldBuilder.browseQueue or {}
-- by group, what each save stored for the reload after it (onGroupRevs)
WorldBuilder.savedRevs = WorldBuilder.savedRevs or {}
-- by the group's row in Ark and by db_id: the links Ark stored, until a load read after them comes (restoreLinks)
WorldBuilder.storedLinks = WorldBuilder.storedLinks or {}
-- by linkKey: the links typed that Ark has not stored yet. sent: once at least; failed: refused, not answered or not
-- complete, so it goes again only from its fields
WorldBuilder.newLinks = WorldBuilder.newLinks or {}
-- by group Ark only shows: the opening of the scene its rows are unfolded in (unfoldShown)
WorldBuilder.unfolded = WorldBuilder.unfolded or {}
-- by group: true for a Show to ask again as rows of an older answer were refused (keepRows), "queued" once it waits
-- (refreshMarked); a Show or a Hide or Edit asked and not answered yet. flagsUnknown: by file, the flags a refused or
-- lost request may have switched, hidden until the next catalogue (onArkRefused, requestLost).
WorldBuilder.refreshGroups = WorldBuilder.refreshGroups or {}
WorldBuilder.showAsked = WorldBuilder.showAsked or {}
WorldBuilder.hideAsked = WorldBuilder.hideAsked or {}
WorldBuilder.flagsUnknown = WorldBuilder.flagsUnknown or {}
-- by page id: how Ark's wrapper saw the scene part of the page end (arkPages: ran, replayed, stale, err, applied,
-- expect) and that the page ran to Ark's end marker (arkPageRanAt), both cleared at each send (SceneEditor:postTo);
-- arkNonce: the nonce of each page's last send, which the wrapper takes as this client's own request; arkNonceSend:
-- the number of that send among all of them (arkSends), which orders Ark's sessions (SceneEditor:takeEpoch)
WorldBuilder.arkPages = WorldBuilder.arkPages or {}
WorldBuilder.arkPageRanAt = WorldBuilder.arkPageRanAt or {}
WorldBuilder.arkNonce = WorldBuilder.arkNonce or {}
WorldBuilder.arkNonceSend = WorldBuilder.arkNonceSend or {}
WorldBuilder.arkSends = WorldBuilder.arkSends or 0

-- shape rows of the palette tree rendered per page: an html list of thousands of links is slow to render
local PaletteLines = 200
-- the recently placed shapes kept, newest first
local RecentShapes = 20
-- an unanswered request to Ark counts as lost after this many milliseconds
local ArkRequestTimeout = 15000
-- a scene tree row, as high as its eye button and the list's cell padding make it (ico_visibility.tga); the rows
-- without an eye keep to it (treeRow)
local TreeRowHeight = 27
-- a text row of the properties list: a line of the list's font with a little room
local InfoRowHeight = 18
-- the scene tree's least height on a short screen: its title and group row (the scene list's y -30 and h -64) and
-- four rows
local SceneTreeMinHeight = 64 + 4 * TreeRowHeight
-- the space between the panels of a column and between the blocks of the properties
local PanelGap = 8
local BlockGap = 10
-- under this interface height the team tools start folded
local ShortScreen = 900
-- the space between the toolbar's two rows on a narrow screen
local ToolbarRowGap = 5
-- frames onDraw measures the properties list after it was drawn, and again after its height changed: the html lays its
-- rows out in the next frame, with columns that may still wrap a label then
local InfoLayoutFrames = 2
-- tree rows of one layer or builder group on a page: a box select over a town selects thousands
local LayerLines = 200
-- the name of the object shown keeps this from the panel's edges, and the copy sign behind it takes this
-- (world_builder.xml)
local NameInset = 10
local CopySign = 24
-- how long the copy sign stays lit after its click, in milliseconds
local CopiedTime = 600
-- the gap between two rows of the scene panel's buttons
local SceneButtonGap = 2
-- the steps the toolbar offers, in meters and degrees; 0 degrees: a rotation goes without steps
local MoveSteps = {0.1, 0.25, 0.5, 1, 2, 5, 10}
local RotateSteps = {0, 5, 15, 30, 45, 90}
-- the pivot list's entries, by UI:TEMP:WORLD_BUILDER:PIVOT_MODE
local Pivots = {{"center", "uiWbPivotCenter"}, {"last", "uiWbPivotLast"}, {"custom", "uiWbPivotCustom"}}
-- the cursor position in the status bar follows the pointer this often, in milliseconds
local CursorInterval = 250
-- the amber of the selection and of its text, a label's grey and the light of a chip and a marked row
local Selected, SelectedText, Label, Light = "#e8a33a", "#ffd79a", "#8f9aa3", "#ffffff1a"
-- the text and the frame of a chip that is the next step, on that amber, and the sentence about it (nextStep)
local StepText, StepFrame, StepSentence = "#14181c", "#fff4d6", "#ffffff"
-- the colour of the group's name in the status bar, with unsaved changes and without
local UnsavedColor, SavedColor = "255 215 154 255", "143 154 163 255"
-- the new and the changed shapes of the group in edit in the scene tree
local New, Changed = "#59c264", "#75d9ff"
-- the shape rows under their category header
local ShapeIndent = 12
-- what a list row takes beside its name and its right edge: the bar, the cell's padding, the space before the name and
-- a gap after it (listRow)
local RowFrame = 14
-- a chip's height, which leaves a gap to the chips of the next row, its room beside the text on each side, the gap after
-- it and the size of its icon (chips)
local ChipHeight = 20
local ChipInset = 5
local ChipGap = 4
local ChipIcon = 18
-- the width and height of a row's eye (ico_visibility.tga, ico_visibility_off.tga)
local EyeSize = 24
-- the scene editor's page on the shard's web server (WebIgMainDomain), as Ark's own pages link it
local ArkPath = "/app_arcc/"
local ArkSceneEditorPath = ArkPath.."index.php?action=mSceneEditor"

local function T(key)
	return i18n.get(key):toUtf8()
end

local function escape(text)
	return (tostring(text):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;"):gsub('"', "&quot;"))
end

-- the browse handler splits a link action at "&&" and "&", so an action carries row indexes and ids, never a name.
-- title: the text at the pointer, which the html shows for links only.
local function link(label, action, title)
	return '<a href="ah:lua:'..escape(action)..'"'..(title and ' title="'..escape(title)..'"' or "")..'>'..label..'</a>'
end

local function colored(html, color)
	return "<font color='"..color.."'>"..html.."</font>"
end

local function warning(html)
	return colored(html, "#ff6060")
end

-- lighter on the background of a group's colour (WorldBuilder:tinted)
local function grey(html)
	return colored(html, WorldBuilder.rowTint and Label or "#808080")
end

-- a text's width in the lists' font, measured by the view no one sees (world_builder.xml)
local function textWidth(text)
	local view = getUI("ui:interface:world_builder:content:measure:text")
	view.text = text
	view:updateCoords()
	return view.w
end

-- The text as it fits the width, cut with a "…" at its end, not inside a UTF-8 character: a name has no space to wrap
-- at, and the html table grows to its widest word and clips every row.
local function fitted(text, width)
	if textWidth(text) <= width then
		return text
	end
	local function start(bytes)
		while bytes > 0 and text:find("^[\128-\191]", bytes + 1) do
			bytes = bytes - 1
		end
		return text:sub(1, bytes)
	end
	local low, high = 0, #text - 1
	while low < high do
		local middle = math.ceil((low + high) / 2)
		if textWidth(start(middle).."…") <= width then
			low = middle
		else
			high = middle - 1
		end
	end
	return start(low).."…"
end

-- a name for a list row, a link with an action or plain text; one that is cut shows whole at the pointer
local function cutName(name, width, action)
	local cut = fitted(name, width)
	if cut == name and not action then
		return escape(name)
	end
	return link(escape(cut), action or "", cut ~= name and name)
end

-- a name in one line of a window; the control over it (world_builder_whole) shows a cut one whole at the pointer
local function showName(view, name, width)
	local cut = fitted(name, width)
	getUI(view).text = cut
	getUI(view.."_whole").tooltip = cut ~= name and name or ""
end

local function isEffect(file)
	return file:lower():find("%.ps$") ~= nil
end

-- a file as the lists name it: nearly every one is a shape, so only the others keep their ending. An effect says that it
-- is one, as a shape may have its name: ge_feudecamp is the wood as a shape and the fire as an effect.
local function shownFile(file)
	if isEffect(file) then
		return string.format(T("uiWbEffectName"), file:sub(1, -4))
	end
	return file:lower():find("%.shape$") and file:sub(1, -7) or file
end

-- the file of a row of the scene; a stored row that did not load may have none (SceneEditor:addFromDb)
local function rowFile(shape_id)
	local file = SceneEditor.Shapes[shape_id].file
	return type(file) == "string" and file or ""
end

-- whether the instance of that id is still the one of its row
local function isLoaded(shape_id)
	local shape = SceneEditor.Shapes[shape_id]
	return shape ~= nil and shape.stamp == getShapeStamp(shape_id)
end

-- the number of a group's shapes: of a group shown the rows the client has, of a hidden one those of Ark's last answer
local function groupSize(props)
	if not props.show then
		return props.stored or 0
	end
	local size = 0
	for _, rows in ipairs({props.slots, props.skipped or {}}) do
		for _ in pairs(rows) do
			size = size + 1
		end
	end
	return size
end

-- the same as the group's name shows it, nothing for 0, which Ark also gives for a group it cannot read
local function sizeText(props)
	local size = groupSize(props)
	return size > 0 and " ("..size..")" or ""
end

-- how many of the deleted rows (SceneEditor:mergeRows) the player deleted: a lost instance (keepLostShape) is none
local function deletedCount(props, deleted)
	local lost = {}
	for _, db_id in ipairs(props.lost or {}) do
		lost[db_id] = true
	end
	local count = 0
	for _, row in ipairs(deleted) do
		if not lost[tonumber(row:match("^%d+"))] then
			count = count + 1
		end
	end
	return count
end

local function message(key)
	WorldBuilder:showMessage(T(key))
end

-- A line that advises Reload for an unloaded place: outside the window scene Ark loads no group into edit
-- (SceneEditor:editGroup), so it advises opening the scene in Ark again
local function unloadedKey(key)
	return SceneEditor:isWindowScene() and key or "uiWbPlaceUnloadedOpenArk"
end

-- edits of the context menu
local Edits = {
	{"uiWbDelete", "runAH(nil, 'world_builder_edit', 'delete')"}, {"uiWbDuplicate", "WorldBuilder:duplicate()"},
	{"uiWbDrop", "runAH(nil, 'world_builder_edit', 'drop')"}, {"uiWbBring", "runAH(nil, 'world_builder_edit', 'bring')"},
	{"uiWbParent", "runAH(nil, 'world_builder_edit', 'parent')"}, {"uiWbUnparent", "runAH(nil, 'world_builder_edit', 'unparent')"},
	{"uiWbFocus", "runAH(nil, 'world_builder_edit', 'focus')"}, {"uiWbHide", "runAH(nil, 'world_builder_edit', 'hide')"},
	{"uiWbReset", "runAH(nil, 'world_builder_edit', 'reset')"}, {"uiWbCreateGroup", "WorldBuilder:createGroup()"}
}

-- pivot and layer entries of the context menu, after the edits
local PivotEdits = {
	{"uiWbSetPivot", "runAH(nil, 'world_builder_edit', 'set_pivot')"}, {"uiWbMovePivot", "runAH(nil, 'world_builder_edit', 'move_pivot')"},
	{"uiWbSelectGroup", "runAH(nil, 'world_builder_edit', 'select_layer')"}
}

-- the tool names of the status bar, by UI:TEMP:WORLD_BUILDER:GIZMO_MODE
local Tools = {[0] = "uiWbToolMove", [1] = "uiWbToolRotate", [2] = "uiWbToolScale", [3] = "uiWbToolSelect"}
-- while UI:TEMP:WORLD_BUILDER:COLLISION is set
local CollisionTools = {[0] = "uiWbToolColMove", [1] = "uiWbToolColRotate", [2] = "uiWbToolColScale", [3] = "uiWbToolSelect"}

local function eye(visible, action)
	return link("<img src='"..(visible and "ico_visibility.tga" or "ico_visibility_off.tga").."' />", action)
end

-- A row's actions as flat chips in the look of the panel buttons, so they do not read as list entries, side by side in
-- one line: each {label, action, title of a shortened label, warns, marked as the next step (nextStep), icon in place of
-- the label, which is its tooltip then}; eyeHtml: the row's eye, in a cell of the row after them (listRow). Returns the
-- html and its width.
local function chips(list, eyeHtml)
	local html, width = "", 0
	for _, chip in ipairs(list) do
		local label = escape(chip[1])
		if chip.icon then
			label = "<img src='"..chip.icon.."' width='"..ChipIcon.."' height='"..ChipIcon.."' title=\""..label.."\" />"
		elseif chip.warns then
			label = warning(label)
		end
		local light, style = Light, "padding:0px "..ChipInset.."px"
		if chip.marked then
			label = colored(label, StepText)
			light, style = Selected, "border:1px solid "..StepFrame..";padding:0px "..(ChipInset - 1).."px"
		end
		html = html.."<td bgcolor='"..light.."' height='"..ChipHeight.."' nowrap style='"..style.."'>"..
			link(label, chip[2], chip[3]).."</td><td width='"..ChipGap.."'></td>"
		width = width + (chip.icon and ChipIcon or textWidth(chip[1])) + 2 * ChipInset + ChipGap
	end
	if html ~= "" then
		html = "<table cellspacing='0' cellpadding='0'><tr>"..html.."</tr></table>"
	end
	if eyeHtml then
		html, width = html.."</td><td width='"..EyeSize.."'>"..eyeHtml, width + EyeSize
	end
	return html, width
end

local function vector(v)
	return string.format("%.2f %.2f %.2f", v.x, v.y, v.z)
end

-- a vector's three values, each with the colour of its axis on the left
local Axes = {{"x", "#e05555"}, {"y", "#59c264"}, {"z", "#4f8ef7"}}
-- the rows of the number fields, in the order getWorldBuilderTransform and getWorldBuilderCollision give them
local TransformParts = {"pos", "rot", "scale"}
local CollisionParts = {"col_pos", "col_size", "col_rot"}
-- the fields of each row: the collision turns around z only
local XYZ = {"x", "y", "z"}
local RowAxes = {pos = XYZ, rot = XYZ, scale = XYZ, col_pos = XYZ, col_size = XYZ, col_rot = {"z"}}
-- the size of several objects in percent, and the one number and the percentage of one object (WorldBuilder:hasOneScale)
local PercentAxes = {"x"}
local OneScaleAxes = {"x", "y"}
-- the rows of a size (WorldBuilder:inPercent)
local SizeRows = {scale = true, col_size = true}

-- a collision heading in degrees: Ark's text view prints it in radians with three decimals, 0.057 degrees apart
local HeadingFormat = "%.1f"
-- numbers of several objects this close are one value: half of the last digit shown
local ValueMatch = 0.005
local HeadingMatch = 0.05
-- axes of a scale this close are even, as for the collision (TransformMatch in world_builder.cpp)
local ScaleMatch = 0.001
-- a value of the properties in which the selected objects differ
local Mixed = "—"

-- two decimals without trailing zeros, so a world position fits its cell
local function number(value, format)
	local text = string.format(format or "%.2f", value):gsub("0+$", ""):gsub("%.$", "")
	return text == "-0" and "0" or text
end

-- the four panels of world_builder.xml; Window is the right column
local Panels = {"world_builder_toolbar", "world_builder_shapes", "world_builder", "world_builder_status"}
local Toolbar = "ui:interface:world_builder_toolbar:content:"
local Shapes = "ui:interface:world_builder_shapes:content:"
local Window = "ui:interface:world_builder:content:"
local Properties = Window.."properties_body:"
local Status = "ui:interface:world_builder_status:content:"
local ArkRequest = SceneEditor.RequestId
local Question = "ui:interface:world_builder_question"
local Help = "ui:interface:world_builder_help"
-- the columns' layout leaves (world_builder.xml), by side; inner is the direction of the column's edge to the world,
-- more what the column starts wider than its xml width where the screen has room: a group's name stands beside its chips
local LayoutLeaf = "UI:SAVE:WORLD_BUILDER:LAYOUT_"
local Columns = {LEFT = {id = "ui:interface:world_builder_shapes", inner = 1, more = 0},
	RIGHT = {id = "ui:interface:world_builder", inner = -1, more = 64}}
-- the rows of the scene panel that name a group, a new one of Ark's scene and the builder group of the selection, and what
-- takes the name (takeName)
local NamingRows = {new_group = "addGroup", place = "groupSelection"}
-- the next step (nextStep): its sentence, its button with the mark world_builder_step, and how long that one's frame
-- takes to fade and come back, in milliseconds
local StepTexts = {open = "uiWbStepOpen", ark = "uiWbStepArk", add = "uiWbStepAdd", name = "uiWbStepName", edit = "uiWbNoEditGroup", place = "uiWbStepPlace"}
local StepButtons = {open = Window.."actions:scene:open_ark", add = Window.."new_group:rest:add_group"}
local StepPulse = 2000

local function clamp(value, low, high)
	return math.max(low, math.min(value, high))
end

local function rowPath(part)
	return Properties.."transform:"..(part:find("^col_") and "collision:" or "")..part
end

-- The html rows of the properties line up with the number fields (world_builder_axes): the labels end where the
-- fields start and a vector's values stand under them. Measured when the list is drawn: the list's text starts
-- inside its frame (world_builder_list).
local columns
local function measureColumns()
	local x = getUI(rowPath("pos")..":x")
	local inset = getUI(Properties.."info:list:text_list").x_real - getUI(Window.."properties_body").x_real
	columns = {label = x.x - inset, field = x.w, step = getUI(rowPath("pos")..":y").x - x.x}
end

local Rows = "<table width='100%' cellspacing='0' cellpadding='0'>"

local function row(label, value)
	return "<tr><td width='"..columns.label.."' height='"..InfoRowHeight.."' nowrap>"..colored(label, Label).."</td><td>"..value.."</td></tr>"
end

-- a label wider than the label column takes the whole row, so it does not widen the column of the others
local function wideRow(label, value)
	return "<tr><td colspan='2' height='"..InfoRowHeight.."' nowrap>"..colored(label, Label).."&nbsp;&nbsp;"..value.."</td></tr>"
end

-- an axis left out (the heading has z only) keeps its column empty
local function axes(v)
	local html = "<table cellspacing='0' cellpadding='0'><tr>"
	for i, axis in ipairs(Axes) do
		if i > 1 then
			html = html.."<td width='"..(columns.step - columns.field).."'></td>"
		end
		local value = v[axis[1]]
		if value then
			html = html.."<td width='2' bgcolor='"..axis[2].."'></td><td width='"..(columns.field - 2).."' bgcolor='#ffffff0f'>&nbsp;"..value.."</td>"
		else
			html = html.."<td width='"..columns.field.."'></td>"
		end
	end
	return html.."</tr></table>"
end

local function option(name)
	return getDbProp("UI:SAVE:WORLD_BUILDER:"..name) == 1
end

-- links read as list entries
local LinkStyle = "a{color:#dfe5ea;text-decoration:none}"
-- a list of listRow rows: without spacing the amber of a selected row is not striped
local ListTable = "<style>"..LinkStyle.." tr.sel a{color:"..SelectedText.."}</style>"..
	"<table width='100%' cellspacing='0' cellpadding='1'>"

-- A list row, selected in amber with a bar on its left, with an optional control on its right edge. The palette's
-- rows pass marked as true or false: a marked row is lit, and the previewed row keeps the amber light only while it
-- is marked, so the marks stay visible. Bar, indent, text and control are cells of the row's own table, so the lists
-- keep one column and a wrapped text keeps its indent. A row with a control, also an empty one, keeps to one line: its
-- name was cut for it (rowWidth). height: the row's least height. Without another light it has the one of its group's
-- colour (WorldBuilder:tinted).
local function listRow(html, selected, right, marked, indent, height)
	local bar = selected and Selected or "transparent"
	if selected then
		html = colored(html, SelectedText)
	end
	local light = (selected and marked ~= false) and Selected.."47" or marked and Light or WorldBuilder.rowTint
	return "<tr"..(selected and " class='sel'" or "")..(light and " bgcolor='"..light.."'" or "").."><td><table width='100%' cellspacing='0' cellpadding='0'><tr>"..
		"<td width='3' valign='top'"..(height and " height='"..height.."'" or "").." bgcolor='"..bar.."'></td><td width='"..(4 + (indent or 0)).."'></td><td"..(right and " nowrap" or "")..">"..html.."</td><td align='right'>"..(right or "").."</td></tr></table></td></tr>"
end

-- A row of the scene tree, as high with chips or without a control as with an eye. A text that wraps takes whole rows, so
-- the list does not end inside one (layoutColumn); three of its lines fit in two. anchor: the row a pick scrolls to. The
-- list goes to the place of its first cell, so listRow keeps that one at the row's top. id: what the row stands for
-- (sceneRowAt); marked: as listRow's.
local function treeRow(html, selected, right, anchor, id, marked)
	-- measured as it is shown (escape)
	local text = html:gsub("<[^>]*>", ""):gsub("&quot;", '"'):gsub("&lt;", "<"):gsub("&gt;", ">"):gsub("&amp;", "&")
	local lines = right and 1 or math.max(math.ceil(textWidth(text) / WorldBuilder.sceneRow), 1)
	local row = listRow(html, selected, right, marked, nil, EyeSize + (lines - 1) * TreeRowHeight)
	if id then
		row = row:gsub("<td", "<td id='"..id.."'", 1)
	end
	return anchor and "<tr id='wbsel'"..row:sub(#"<tr" + 1) or row
end

-- The width a name has in a list's row (listRow) with nothing beside it, from the places in world_builder.xml: the list
-- may not have been laid out in its column yet
local function rowWidth(column, id)
	local list = column..":content:"..id
	return getUI(column).w + getUI(list).w + getUI(list..":black").w + getUI(list..":text_list").w - RowFrame
end

-- a name in the properties, cut to the column of the values
local function nameRow(label, name)
	return row(label, cutName(name, rowWidth("ui:interface:world_builder", "properties_body:info:list") - columns.label))
end

-- the ways out under a line of the scene tree, as chips
local function chipRow(list)
	local html = chips(list)
	return treeRow(html)
end

-- A group's head row in the scene tree: the arrow that folds its rows, the field with its colour, its name and the number
-- of its shapes, then its actions and eye (chips). kind: "ark" with its place in arkGroups, or "decor", which has no
-- field, with its first object. object: the first of its rows, without which it has no arrow. Folded it is marked while the
-- selection is in its rows.
local function headRow(self, kind, i, name, size, actions, eyeHtml, object)
	local arrow = object and self:foldArrow(kind, i) or ""
	local field = kind == "ark" and self:arkGroupField(i) or ""
	local html, width = chips(actions, eyeHtml)
	width = width + textWidth(size) + (object and textWidth(self.FoldArrow) or 0) + (field ~= "" and textWidth(self.ColorField) or 0)
	local holds, last
	if object and self:isFolded(kind, i) then
		holds, last = self:selectionIn(object)
	end
	return treeRow(arrow..field..cutName(name, self.sceneRow - width)..grey(size), holds, html, last, kind.."_"..i, false)
end

-- the last row of a list shown in pages: which of its total rows are shown and the links to the pages beside it. turn:
-- the call that turns the page, up to its step; height: as listRow's.
local function pageRow(first, lines, total, turn, height)
	local last = math.min(first + lines, total)
	return listRow((first > 0 and link(T("uiWbPagePrevious"), turn.."-1)").." " or "")..string.format(T("uiWbPageRows"), first + 1, last, total)..
		(last < total and " "..link(T("uiWbPageNext"), turn.."1)") or ""), false, nil, nil, nil, height)
end

local function fillCombo(id, texts)
	local combo = getUI(Toolbar..id)
	combo:resetTexts()
	for _, text in ipairs(texts) do
		local entry = ucstring()
		entry:fromUtf8(text)
		combo:addText(entry)
	end
end

-- fills the list with the steps and returns the entry of the one set
local function fillSteps(id, steps, unit, set)
	local texts = {}
	local entry
	for i, step in ipairs(steps) do
		texts[i] = step == 0 and T("uiWbRotateFree") or step.." "..T(unit)
		if step == set then
			entry = i - 1
		end
	end
	fillCombo(id, texts)
	return entry
end

-- A selection set here runs the combo's on_change, setSteps or setPivot. The first setSteps reads the rotate
-- list before it is set, the second both, so both lists and entries are made first.
local function showSteps(self)
	local move = fillSteps("move_step", MoveSteps, "uiWbMeters", self.moveStep)
	local rotate = fillSteps("rotate_step", RotateSteps, "uiWbDegrees", self.rotateStep)
	getUI(Toolbar.."move_step").selection = move
	getUI(Toolbar.."rotate_step").selection = rotate
	local texts = {}
	for i, pivot in ipairs(Pivots) do
		texts[i] = string.format(T("uiWbPivotEntry"), T(pivot[2]))
	end
	fillCombo("pivots:pivot", texts)
	getUI(Toolbar.."pivots:pivot").selection = getDbProp("UI:TEMP:WORLD_BUILDER:PIVOT_MODE")
end

-- the key the selection marks rows by
local function objectKey(object)
	return object.type.."|"..object.group.."|"..vector(object.place).."|"..object.index
end

-- the scene group or the decor .ig of an object, and a builder group of its pivot
local function layerKey(object)
	return object.type.."|"..object.group
end

-- the builder's context menu, emptied for new lines; launchContextMenuInGame shows it
local function emptyMenu(width)
	local menu = getUI("ui:interface:world_builder_menu")
	menu:setMinW(width)
	menu:updateCoords()
	menu = menu:getRootMenu()
	menu:reset()
	return menu
end

-- SceneEditor:init comes with Ark's scene page; before it there is no address for a request
function WorldBuilder:hasArk()
	return SceneEditor.baseUrl ~= nil
end

function WorldBuilder:onOpen()
	setOnDraw(getUI("ui:interface:world_builder"), "WorldBuilder:onDraw()")
	showSteps(self)
	self:applySnap()
	self:showTeamTools()
	-- the scene list has its colours and folded groups from there
	if self.shapeData == nil then
		self:loadShapeData()
	end
	self:showPanels(true)
	-- a hidden group reads w and h 0
	self:applyLayout()
	self.widthChanged = nil
	self.redraw = true
	-- files copied into the user folder since the last opening
	self.userFiles = nil
	self.categoryList = nil
	setOnDraw(getUI("ui:interface:world_builder_shapes"), "WorldBuilder:fillShapes()")
	setOnDraw(getUI("ui:interface:world_builder_status"), "WorldBuilder:showCursor()")
	self:showShapes()
end

-- A shape needs a group in edit to go into: without one the shapes' panel is away, and what was under way in it ends as
-- with the builder's close.
function WorldBuilder:showShapes()
	local panel = getUI("ui:interface:world_builder_shapes")
	local shown = self:editGroup() ~= nil
	if shown == panel.active then
		return
	end
	if shown then
		setOnDraw(panel, "WorldBuilder:fillShapes()")
	else
		self:disarmPlacing()
		self:leaveSorting()
	end
	panel.active = shown
end

-- the first layout after login gives the lists a negative height, and the scroll bar turns that into an offset
-- that only a layout with a real height and an empty list clears
function WorldBuilder:fillShapes()
	if getUI(Shapes.."shape_list").h_real <= 0 then
		return
	end
	setOnDraw(getUI("ui:interface:world_builder_shapes"), "")
	-- onSearch would start the hits of a search still typed at the top again
	if self.unsearched and getUI(Shapes.."search:eb").input_string:find("%S") then
		self:showPalette()
	else
		self:onSearch()
	end
end

function WorldBuilder:showCursor()
	local now = nltime.getLocalTime()
	if self.cursorTime and now - self.cursorTime < CursorInterval then
		return
	end
	self.cursorTime = now
	self:nextArkRequest()
	local x, y, z = getWorldBuilderPlacePos()
	getUI(Status.."status_cursor").hardtext = x and string.format(T("uiWbCursor"), string.format("%.1f / %.1f / %.1f", x, y, z)) or ""
end

-- each team tool needs its own action; without the team panel the scene tree takes its height
function WorldBuilder:showTeamTools()
	local tools = {move_character = "MoveCharacter", edit_decor = "EditDecor", export_decor = "ExportDecor", clear_decor = "ExportDecor"}
	local folded = self:teamToolsFolded()
	local any = false
	for id, action in pairs(tools) do
		local allowed = worldBuilderAllows(action)
		getUI(Window.."team:"..id).active = allowed and not folded
		any = any or allowed
	end
	local team = getUI(Window.."team")
	-- the xml's height is the unfolded one; a hidden group reads 0
	self.teamHeight = self.teamHeight or team.h
	team.active = any
	-- folded to its head: as high as a closed game window, or down to the head's line on the glass
	local line = getUI(Window.."team:team_title_line")
	local head = option("WINDOW_STYLE") and 1 - line.y or getUI(Window.."team:frame:ryzom:header").h
	team.h = folded and head or self.teamHeight
	line.active = not folded
	getUI(Window.."team:team_fold").texture = folded and "W_arrow_right_2.tga" or "W_arrow_down_2.tga"
	self:layoutColumn()
end

-- not folded or unfolded yet: folded on a short screen, where the scene tree needs the room
function WorldBuilder:teamToolsFolded()
	local folded = getDbProp("UI:SAVE:WORLD_BUILDER:TEAM_FOLDED")
	if folded < 0 then
		return getUI("ui:interface").h < ShortScreen
	end
	return folded == 1
end

function WorldBuilder:foldTeamTools(folded)
	setDbProp("UI:SAVE:WORLD_BUILDER:TEAM_FOLDED", folded and 1 or 0)
	self:showTeamTools()
end

-- Another window style (UI:SAVE:WORLD_BUILDER:WINDOW_STYLE) while the builder is open: the folded team tools have
-- another height and the scene list another width, which its names are cut to (refresh). onOpen does both for a closed one.
function WorldBuilder:onWindowStyle()
	if getUI("ui:interface:world_builder").active then
		self.redraw = true
		self:showTeamTools()
	end
end

-- Clear empties the character's list; the client keeps a backup of its file
function WorldBuilder:clearDecor()
	self:confirm(T("uiWbConfirmClearDecor"), function()
		runAH(nil, "world_builder_edit", "clear_decor")
	end)
end

-- the room of the properties' head and margins around their blocks (properties_body's max_h)
local function propertiesFrame()
	return -getUI(Window.."properties_body").max_h
end

-- The properties' height for all their blocks, or less where they were dragged lower (LAYOUT_PROPERTIES_H)
local function propertiesHeight()
	local height = getUI(Window.."properties_body").h + propertiesFrame()
	local dragged = getDbProp(LayoutLeaf.."PROPERTIES_H")
	return dragged > 0 and math.min(dragged, height) or height
end

-- Team tools and properties from the bottom up; the scene tree takes the rest. On a short screen the properties give
-- way and scroll, so the tree keeps its title, its buttons and four rows.
function WorldBuilder:layoutColumn()
	local team = getUI(Window.."team")
	local below = team.active and team.h + PanelGap or 0
	local properties = getUI(Window.."properties_panel")
	self.columnHeight = getUI("ui:interface:world_builder").h_real
	-- the name field of a new group and the scene's buttons take from the list (placeSceneList)
	local room = self.columnHeight - below - PanelGap - SceneTreeMinHeight - (self.sceneListTaken or 0)
	local height = math.max(math.min(propertiesHeight(), room), propertiesFrame())
	-- what the tree's rows leave over
	properties.h = height + (room - height) % TreeRowHeight
	properties.y = below
	getUI(Window.."scene_panel").h = -(below + properties.h + PanelGap)
end

-- The blocks of the properties under each other with a gap and the block's line between them, the list as high as
-- its rows (onDraw measures them); the panel takes the height of all (layoutColumn)
function WorldBuilder:layoutProperties()
	local y = 0
	for _, id in ipairs({"name", "transform", "links"}) do
		local block = getUI(Properties..id)
		if block.active then
			block.y = y
			y = y - block.h - BlockGap
		end
	end
	local info = getUI(Properties.."info")
	local list = getUI(Properties.."info:list")
	-- the xml's place is the one under the line; the first block has the panel's head over it
	self.infoListY = self.infoListY or list.y
	getUI(Properties.."info:line").active = y < 0
	list.y = y < 0 and self.infoListY or 0
	list.h = self.infoHeight or 0
	info.y = y
	info.h = list.h - list.y
	getUI(Window.."properties_body").h = info.h - y
	self:layoutColumn()
end

-- the y of a column's place under the toolbar and its second row, from which its LAYOUT leaf counts
function WorldBuilder:columnTop(side)
	return self.columnPlaces[side].y - (self.toolbarShift or 0)
end

-- The columns at their places, moved and widened by the LAYOUT leaves and kept on the screen; the leaves keep what the
-- screen allows. A column the player did not move goes up to the toolbar's height where it stays clear of the toolbar,
-- otherwise under it, which is its xml place. Its lower edge stays over the status bar.
function WorldBuilder:applyLayout()
	local screen = getUI("ui:interface")
	local toolbar = getUI("ui:interface:world_builder_toolbar")
	self.columnPlaces = self.columnPlaces or {}
	for side, column in pairs(Columns) do
		local group = getUI(column.id)
		local place = self.columnPlaces[side] or {x = group.x, y = group.y, w = group.w, h = group.h}
		self.columnPlaces[side] = place
		local dx, dy = getDbProp(LayoutLeaf..side.."_X"), getDbProp(LayoutLeaf..side.."_Y")
		-- by default at most a third of the screen, by hand up to its half
		local usual = place.w + clamp(math.floor(screen.w / 3) - place.w, 0, column.more)
		local w = clamp(usual + getDbProp(LayoutLeaf..side.."_W"), place.w, math.floor(screen.w / 2))
		-- the right column is placed from the screen's right edge
		local left = column.inner > 0 and 0 or w - screen.w
		local x = clamp(place.x + dx, left, left + screen.w - w)
		-- the column is as high as the screen less its h (sizeref h)
		local top, bottom = self:columnTop(side), place.y - place.h
		local y
		if dx ~= 0 or dy ~= 0 then
			y = clamp(top + dy, top - bottom, 0)
			dy = y - top
		else
			-- not measured before the toolbar's first frame (wrapToolbar)
			local clear = self.toolbarWidth and column.inner * place.x + w + PanelGap <= (screen.w - self.toolbarWidth) / 2
			y = clear and toolbar.y or top
		end
		-- the names in the lists are cut to the new width (onDraw); fillShapes draws those of a hidden column
		self.widthChanged = self.widthChanged or group.active and group.w ~= w
		group.w, group.x, group.y, group.h = w, x, y, y - bottom
		setDbProp(LayoutLeaf..side.."_W", w - usual)
		setDbProp(LayoutLeaf..side.."_X", x - place.x)
		setDbProp(LayoutLeaf..side.."_Y", dy)
	end
	-- another width wraps the list's rows again
	self.infoFrames = InfoLayoutFrames
	self:layoutColumn()
	self:layoutHelp()
end

-- the toolbar's edit tools, Save and Close after its snaps, or in a second row under its modes
local function placeToolbarRows(self, wrap)
	local toolbar = getUI("ui:interface:world_builder_toolbar")
	local modes = getUI(Toolbar.."modes")
	local edits = getUI(Toolbar.."edits")
	if wrap then
		edits:setParentPos(modes)
		edits:setPosRef("BL TL")
	else
		edits:setParentPos(getUI(Toolbar.."sep_snaps"))
		edits:setPosRef("MR ML")
	end
	local second = wrap and modes.h + ToolbarRowGap or 0
	edits.x = wrap and 0 or self.toolbarPlace.x
	edits.y = wrap and -ToolbarRowGap or 0
	toolbar.h = self.toolbarPlace.h + second
	getUI("ui:interface:world_builder_toolbar:content").h = self.toolbarPlace.content + second
	self.toolbarWrapped = wrap
end

-- The toolbar's width in one row with the tools that come and go (Save, the slope's and the pivot's) all shown, so the
-- columns beside it do not jump with them. What they take now is read from the places of the last layout, as the
-- toolbar's width is.
local function widestToolbar()
	local width = getUI("ui:interface:world_builder_toolbar").w_real
	for id, after in pairs({save_ark = "reset_layout", align_slope = "snap_pivots"}) do
		-- a text tool is as wide as its text with the same inset on both sides
		local text, following = getUI(Toolbar..id..":text"), getUI(Toolbar..after)
		width = width + text.w + 2 * text.x - (following.x_real - following.x - getUI(Toolbar..id).x_real)
	end
	local pivots = getUI(Toolbar.."pivots")
	return width + getUI(Toolbar.."pivots:pivot").w + getUI(Toolbar.."pivots:move_pivot").x + getUI(Toolbar.."edits:undo").w - pivots.w_real
end

-- The toolbar in two rows when one is wider than the screen less its top margin on each side; the columns then
-- start under it. A new screen width lays the toolbar out in one row to measure it in the next frame, the columns
-- stay meanwhile; Save hiding keeps two rows until then, so the columns do not jump with it.
function WorldBuilder:wrapToolbar()
	local screen = getUI("ui:interface").w
	local toolbar = getUI("ui:interface:world_builder_toolbar")
	-- the xml's place is the one in one row
	self.toolbarPlace = self.toolbarPlace or {x = getUI(Toolbar.."edits").x, h = toolbar.h, content = getUI("ui:interface:world_builder_toolbar:content").h}
	-- an interface reload put the toolbar back in one row
	if self.toolbarWrapped and toolbar.h == self.toolbarPlace.h then
		self.toolbarWrapped = false
		self.toolbarScreen = nil
	end
	if screen ~= self.toolbarScreen then
		-- another scale draws the font in other widths, which the lists' names are cut to
		self.widthChanged = self.widthChanged or self.toolbarScreen ~= nil
		self.toolbarScreen = screen
		-- the columns and the help are placed again, also when the toolbar keeps its width
		self.toolbarWidth = nil
		placeToolbarRows(self, false)
		return
	end
	local wrap = self.toolbarWrapped or toolbar.w_real > screen + 2 * toolbar.y
	if wrap ~= self.toolbarWrapped then
		placeToolbarRows(self, wrap)
	end
	local shift = wrap and toolbar.h - self.toolbarPlace.h or 0
	local width = wrap and screen or widestToolbar()
	if shift ~= (self.toolbarShift or 0) or width ~= self.toolbarWidth then
		self.toolbarShift, self.toolbarWidth = shift, width
		self:applyLayout()
	end
end

function WorldBuilder:resetLayout()
	for _, leaf in ipairs({"LEFT_X", "LEFT_Y", "LEFT_W", "RIGHT_X", "RIGHT_Y", "RIGHT_W", "PROPERTIES_H"}) do
		setDbProp(LayoutLeaf..leaf, 0)
	end
	setDbProp("UI:SAVE:WORLD_BUILDER:TEAM_FOLDED", -1)
	self:applyLayout()
	self:showTeamTools()
end

local function inside(element, x, y)
	return element.active and x >= element.x_real and x < element.x_real + element.w_real and y > element.y_real and y <= element.y_real + element.h_real
end

-- The drag a press at x, y starts: a column's inner edge widens it, its head and that of the help move them, the edge
-- over the properties sets their height, and the sort mode drags the palette's rows. Returns what the pointer's move from
-- x, y does, or nil, and in the sort mode what the release does. The press point decides, as the pointer may have left
-- the grip by the first frame that sees the press; a window under the pointer that covers the press point was over the
-- column there.
function WorldBuilder:gripAt(x, y)
	local window = getCurrentWindowUnder()
	local function pressed(id)
		return inside(getUI(id), x, y) and not (window and window.id ~= id and inside(window, x, y))
	end
	if pressed(Help) and inside(getUI(Help..":content:move_grip"), x, y) then
		local help = getUI(Help)
		local hx, hy = help.x, help.y
		return function(dx, dy)
			help.x, help.y = hx + dx, hy + dy
		end
	end
	for side, column in pairs(Columns) do
		if pressed(column.id) then
			local content = column.id..":content:"
			if inside(getUI(content.."width_grip"), x, y) then
				local w = getDbProp(LayoutLeaf..side.."_W")
				return function(dx)
					setDbProp(LayoutLeaf..side.."_W", w + column.inner * dx)
				end
			end
			if side == "LEFT" and self.sorting then
				local drag, drop = self:dragFromList(x, y)
				if drag then
					return drag, drop
				end
			end
			if inside(getUI(content.."move_grip"), x, y) then
				local cx, cy = getDbProp(LayoutLeaf..side.."_X"), getDbProp(LayoutLeaf..side.."_Y")
				-- beside the toolbar the column stands over the place its leaf counts from (applyLayout)
				local from = getUI(column.id).y - self:columnTop(side)
				return function(dx, dy)
					local mx, my = cx + dx, from + dy
					if dx == 0 and dy == 0 then
						my = cy
					elseif mx == 0 and my == 0 then
						-- both 0 would be the default place, not the one it was dragged to
						my = -1
					end
					setDbProp(LayoutLeaf..side.."_X", mx)
					setDbProp(LayoutLeaf..side.."_Y", my)
				end
			end
			if side == "RIGHT" and inside(getUI(Window.."properties_grip"), x, y) then
				local h = getUI(Window.."properties_panel").h
				return function(_, dy)
					-- dragged up to all their blocks they follow the blocks again (0)
					local wanted = math.max(h + dy, propertiesFrame())
					setDbProp(LayoutLeaf.."PROPERTIES_H", wanted < getUI(Window.."properties_body").h + propertiesFrame() and wanted or 0)
				end
			end
		end
	end
end

-- A press on a grip starts a drag that the frames follow until the button is up; the LAYOUT leaves keep the result
function WorldBuilder:followDrag()
	local down, x, y, other = getPointerDown()
	if not down then
		-- another button was pressed in the drag, and nothing was let go
		if self.drop and other then
			self:cancelSorting()
		elseif self.drop then
			self.drop()
		end
		self.drag = nil
		self.pressed = other and self.pressed
		return
	end
	if self.drag then
		local mx, my = getMousePos()
		self.drag(mx - x, my - y)
		self:applyLayout()
	elseif not self.pressed then
		self.pressed = true
		self.drag, self.drop = self:gripAt(x, y)
	end
end

-- the window lost the focus, and the release of the button does not come (CWorldBuilder::handleEvent), or the builder closes
function WorldBuilder:leaveDrag()
	if self.drop then
		self:cancelSorting()
	end
	self.drag = nil
end

-- Ark's two hidden pages, the scene panel and ark_refresh, take one request at a time between them: a second browse
-- in the frame of the first would replace its url (CGroupHTML::doBrowse), and a Show sent after a later Hide of its
-- group would show it again
local function arkBusy()
	return isWorldBuilderBrowsing(SceneEditor.HtmlId) or isWorldBuilderBrowsing(SceneEditor.RefreshId)
end

-- a waiting spawn runs once the opening it was asked in is left; a newer opening keeps it in its slot until that one is
-- left in turn
local function spawnMayGo(open)
	return SceneEditor.openId == nil or SceneEditor.openId == open
end

-- entry: the page, send, which returns whether it browsed, and what it is for (removing, show, spawn). It waits until
-- both pages are idle; one asked by an opening that ended (another scene, Ark's _Exit) is dropped, a spawn excepted
-- (spawnMayGo). first: it goes before all that wait.
function WorldBuilder:queueBrowse(entry, first)
	entry.base, entry.open = SceneEditor.baseUrl, SceneEditor.openId
	table.insert(self.browseQueue, first and 1 or #self.browseQueue + 1, entry)
	local text = self:sendQueuedBrowses()
	if text then
		self:showArkText(text)
	end
end

-- Sends what waits while both pages are idle, and returns the text of a panel page NeL ended at once
-- (CGroupHTML::browse), whose end CWorldBuilder::update never sees. With nothing out or waiting, the requests that
-- load the group in edit again have all loaded, and the builder takes changes again (CWorldBuilder::canChange).
function WorldBuilder:sendQueuedBrowses()
	local text
	while #self.browseQueue > 0 and not arkBusy() do
		local entry = table.remove(self.browseQueue, 1)
		local due = entry.base == SceneEditor.baseUrl and entry.open == SceneEditor.openId
		if entry.spawn then
			due = spawnMayGo(entry.open)
		end
		-- what an earlier answer loaded into edit, also Ark's opening, is none of this request's
		self.editLoaded = nil
		if due and entry.send() and not arkBusy() then
			if entry.page == SceneEditor.HtmlId then
				text = self:onArkPage() or text
			elseif entry.page == SceneEditor.RefreshId then
				text = self:onRefreshPage() or text
			end
		end
	end
	if #self.browseQueue == 0 and not arkBusy() then
		SceneEditor.ReloadAsked = nil
	end
	return text
end

-- CWorldBuilder::update saw one of Ark's pages end, also while the builder is closed. The window is drawn after the
-- next request went out, so Save shows the state the lock is in.
function WorldBuilder:onPageEnd(page)
	if page == ArkRequest then
		self:nextArkRequest(true)
		return
	end
	local held = SceneEditor.ReloadAsked
	local text
	if page == SceneEditor.HtmlId then
		text = self:onArkPage()
	elseif page == SceneEditor.RefreshId then
		text = self:onRefreshPage()
	end
	self:refreshMarked()
	text = self:sendQueuedBrowses() or text
	if text or (held and not SceneEditor.ReloadAsked) then
		self:showArkText(text or "")
	end
	self:closeSaved()
end

-- Every browse of Ark's scene panel goes here, so that its end can tell whether Ark said anything (onArkPage).
-- request is the queue's entry and says what the browse is for. removing: the group of a Remove, whose question onArkPage
-- answers; set when its browse goes out, so the end of an earlier page does not take it. hide, edit: the group of a Hide
-- (hideWaits) or an Edit (editWaits), whose hideAsked ends with its page, also a refused one. opening: the url of an
-- opening the player confirmed (confirmOpening), whose answer opens without asking again. show: the group a Show is for,
-- whose mark only the group's addGroup ends, so a cut or failed page keeps it with its retry, and whose cut page says so.
-- asked: the waiting save a Reload's question was about (askReload): a save sent since in its place keeps the Reload from
-- going. restore: the group a Cancel or Reload loads in edit again, whose builder pivots go back to their loaded poses
-- with it. cancel: the group of a Cancel, whose edit load ends its conflicts (onGroupRevs). adding: the name typed for a
-- new group, which goes back to its field when Ark did not create the group (onArkPage).
function WorldBuilder:browseArk(url, request)
	request = request or {}
	request.page = SceneEditor.HtmlId
	request.send = function()
		if request.asked and SceneEditor.PendingSave and SceneEditor.PendingSave ~= request.asked then
			debugInfo("World builder: a Reload asked about another save is not sent")
			SceneEditor.ReloadAsked = nil
			return false
		end
		self.arkAnswered = nil
		self.arkBase = SceneEditor.baseUrl
		self.removing = request.removing
		self.hiding = request.hide or request.edit
		self.editOut = request.edit
		self.openingConfirmed = request.opening
		self.showing = request.show
		-- marked only for a request that goes, so a question answered no or a Reload not sent asks nothing
		if request.restore then
			worldBuilderRestoreAsked(request.restore, true)
		end
		self.restoring = request.restore
		self.cancelling = request.cancel
		-- the scene Reload (browseSceneReload) keeps the fingerprints of a save through its reset (SceneEditor:reset)
		self.sceneReloading = url:find("reset_scene=1", 1, true) ~= nil
		-- Ark's answer to an added group may have stored it also when it is cut (onArkPage)
		self.arkChange = request.adding ~= nil
		self.adding = request.adding and {name = request.adding, sent = SceneEditor.GroupIds, known = SceneEditor.GroupIds, open = SceneEditor.openId}
		-- a post NeL ends with an error (the timeout) keeps the form on the page, which onArkPage tells from Ark's
		SceneEditor.PanelPost = SceneEditor:postTo(SceneEditor.HtmlId, url)
		return true
	end
	self:queueBrowse(request)
end

-- Ark's opening of a scene (open), which resets the editor: with unsaved work the player is asked first, and the yes
-- sends Ark's request (url) again from the scene panel, whose answer opens without asking. A question for an opening
-- that ended meanwhile sends nothing.
function WorldBuilder:confirmOpening(open, url)
	if self.openingConfirmed == url or not self:wouldLoseWork() then
		self.openingConfirmed = nil
		open()
		return
	end
	local asked = SceneEditor.openId
	self:confirm(T("uiWbConfirmOpening"), function()
		if SceneEditor.openId ~= asked then
			return
		end
		SceneEditor.ReloadAsked = true
		self.redraw = true
		self:browseArk(url, {opening = url})
	end)
end

-- a request of this kind (a field of browseArk's request) waits in the queue; group: only one for that group
function WorldBuilder:isQueued(kind, group)
	for _, entry in ipairs(self.browseQueue) do
		if entry[kind] and (group == nil or entry[kind] == group) then
			return true
		end
	end
	return false
end

-- a Hide of the group asked after the request whose reply is read now: the group an Edit left stays hidden
function WorldBuilder:hideWaits(group)
	return self:isQueued("hide", group)
end

-- an Edit of the group out or waiting: its answer loads the group in edit
function WorldBuilder:editWaits(group)
	return self.editOut == group or self:isQueued("edit", group)
end

-- a Remove out or waiting: its question form would take a save's submit (CGroupHTML::submitForm)
function WorldBuilder:removeWaits()
	return self.removing ~= nil or self:isQueued("removing")
end

-- the readable text of one of Ark's pages, nil for a page without any
local function pageText(page)
	-- a page cut inside its Lua has no end tag; the head only holds the title, "Ark" or NeL's "ERROR"
	local text = page:gsub("<lua>.-</lua>", ""):gsub("<lua>.*", ""):gsub("<head>.-</head>", "")
	text = text:gsub("<[^>]*>", " "):gsub("&nbsp;", " "):gsub("&lt;", "<"):gsub("&gt;", ">")
	-- htmlspecialchars writes the quote as &#039;
	text = text:gsub("&quot;", '"'):gsub("&#0*39;", "'"):gsub("&amp;", "&"):gsub("%s+", " "):match("^ ?(.-) ?$")
	if text ~= "" then
		return text
	end
end

-- Ark's text of its last reply leads the scene panel and goes to the status bar; "" only draws the panel again. Ark
-- writes it as html for the old editor's page (htmlspecialchars, font tags).
function WorldBuilder:arkStatus(message)
	self.arkAnswered = true
	self:showArkText(pageText(message) or "")
end

-- Whether Ark's answer to a new group brought it: it comes shown, while a refusal registers a group the client did not
-- know as hidden (mSceneEditor's displayGroups). known: the scene's groups as listed before the answer (onGroupIds).
local function groupCreated(known)
	for name, id in pairs(SceneEditor.GroupIds) do
		local group = SceneEditor.Groups[name]
		if known[name] ~= id and group and group.props.show and not group.props.edit then
			return true
		end
	end
	return false
end

local function isTypedName(adding, name)
	return name:gsub("%W", ""):lower() == adding.name:gsub("%W", ""):lower()
end

-- The group Ark made of an Add group, whose name Ark may have cut or cleaned: the one new row in its answer, between
-- several the one with the typed letters and digits. nil when that is not clear, as another player may add groups too.
local function createdGroup(adding)
	local made, named = {}, {}
	for name, id in pairs(SceneEditor.GroupIds) do
		if adding.known[name] ~= id then
			table.insert(isTypedName(adding, name) and named or made, name)
		end
	end
	local name = #named < 2 and (named[1] or #made == 1 and made[1]) or nil
	return name and SceneEditor.Groups[name] and SceneEditor.Groups[name].props.show and name or nil
end

local function isListedSinceSent(adding)
	for name, id in pairs(SceneEditor.GroupIds) do
		if adding.sent[name] ~= id and isTypedName(adding, name) then
			return true
		end
	end
	return false
end

-- Whether the reply read now did what its request asked: loaded a group into edit, showed, hid, removed or added one,
-- or loaded the scene again. A scene loaded again without the group that was in edit is a refused edit.
function WorldBuilder:requestDone()
	local shown = self.showing or self.refreshShowing
	local hidden = not self.editOut and SceneEditor.Groups[self.hiding]
	return self.editLoaded ~= nil or (self.sceneReloadReset and not self.restoring)
		or (shown and not self.showAsked[shown])
		or (hidden and not hidden.props.show)
		or (self.removed and SceneEditor.Groups[self.removed] == nil)
		or (self.adding and groupCreated(self.adding.known))
end

-- The text of Ark's reply (SceneEditor:get_html). One of a reply that did what was asked only names the group, which the
-- scene tree shows; it ends the text before it. The text of a refusal says why.
function WorldBuilder:arkReply(message)
	if message ~= "" and self:requestDone() then
		-- the builder's own refresh of a group keeps the reason of a refusal before it
		if not self.refreshShowing then
			self:clearArkText()
		end
		message = ""
	end
	self:arkStatus(message)
end

function WorldBuilder:showArkText(message)
	if message ~= "" then
		self.arkMessage = message
		self:setStatusMessage(message)
	end
	-- Ark's reply may call get_html several times: the panel is drawn once, in the next frame (onDraw)
	self.redraw = true
end

-- drops Ark's text of the reply or the scene before (SceneEditor:reset), also from the status bar, and there the note of
-- a change (updateForm); a newer message stays
function WorldBuilder:clearArkText()
	-- a character switch resets the scene too (endCharacterSession), maybe without the window
	local status = getUI(Status.."status_message", false)
	if status and (status.text == self.arkMessage or status.text == T("uiWbUpdated")) then
		self:setStatusMessage("")
	end
	self.arkMessage = nil
end

-- Ark's Reset scene (actionSaveShapes reset_scene): the scene is loaded again
local function resetSceneUrl()
	return SceneEditor.baseUrl.."_SaveShapes&reset_scene=1&scene_id="..SceneEditor.sceneId
end

-- A browse of Ark's scene panel ended; returns the text for the panel, "" to draw it again, nil for nothing. The end of
-- a save's post with no reply naming it leaves the save unconfirmed. A page without get_html (Ark's own forms and
-- error pages) is not shown, so its text goes to the panel instead. Ark's Remove asks with a form of its own, which is
-- sent once the player confirmed; its reply removes the group only while it is the row asked about.
function WorldBuilder:onArkPage()
	local posted = SceneEditor.PanelPost
	SceneEditor.PanelPost = nil
	self.openingConfirmed = nil
	-- a merge save's reply has loaded what it loads: a later load of the group is not its own (readSceneEditor)
	worldBuilderMergeReplyEnded()
	-- a Cancel whose page brought no edit load of its group keeps the conflicts
	self.cancelling = nil
	-- a scene Reload whose reset ran without the group's edit pass leaves fingerprints no later load may check against;
	-- one Ark refused before any reset keeps them for the next Reload
	if self.sceneReloading and self.sceneReloadReset then
		self.savedRevs = {}
	end
	self.sceneReloading = nil
	self.sceneReloadReset = nil
	self.editOut = nil
	if self.hiding then
		local group, asked = self.hiding, self.hideAsked[self.hiding]
		self.hiding = nil
		-- a Hide whose answer a newer one overtook (keepRows) stays asked and is sent again by refreshMarked, outside
		-- the browse queue's sending. A Hide or Edit Ark refused leaves the group shown, maybe with the rows of an
		-- older answer keepRows let pass while it was asked: they are asked again.
		local shapes = SceneEditor.Groups[group]
		local shown = shapes and shapes.props.show and not shapes.props.edit
		if self:hideWaits(group) or self:editWaits(group) then
			-- a later one of the group still goes: what is asked now is that one's
		elseif shown and asked == "overtaken" then
			self.hideAsked[group] = "again"
		else
			self.hideAsked[group] = nil
			if shown then
				self:markRefresh(group)
			end
		end
	end
	-- a Cancel or Reload whose page loaded no edit of its group (refused, cut) drops nothing, so its restore goes
	if self.restoring and self.editLoaded ~= self.restoring then
		worldBuilderRestoreAsked(self.restoring, false)
	end
	self.restoring = nil
	self.editLoaded = nil
	local adding = self.adding
	self.adding = nil
	-- the next step waited for this answer
	self.redraw = self.redraw or adding ~= nil
	if adding and adding.open == SceneEditor.openId then
		-- an answer that a newer list overtook did not run, and the new row may be another player's
		local page = self.arkPages[SceneEditor.HtmlId]
		local ran = page and page.ran
		if ran and groupCreated(adding.known) then
			self.added = {name = createdGroup(adding), open = adding.open}
		elseif ran and not groupCreated(adding.sent) or not isListedSinceSent(adding) then
			-- showSceneTools puts it back into the field
			self.refused = adding
		end
	end
	local showing, changing = self.showing, self.arkChange
	self.showing = nil
	self.arkChange = nil
	local save = SceneEditor.PendingSave
	if save and save.sent then
		save.sent = nil
		return self:onSaveUnconfirmed()
	end
	local page = getUI(SceneEditor.HtmlId).html
	-- the refreshes and local redraws call get_html too: it answers for this page only when the page ran Lua
	local lua = page:find("<lua>", 1, true) ~= nil
	local answered = self.arkAnswered and lua
	self.arkAnswered = nil
	local removing = self.removing
	self.removing = nil
	self.removed = nil
	-- the question is for the opening and the group's row asked about: once Ark opened the scene again, the name is
	-- another group's or its Edit was asked meanwhile, its form is not sent
	if removing and page:find("_DelGroup", 1, true) then
		if removing.open ~= SceneEditor.openId then
			return
		end
		if removing.id ~= SceneEditor.GroupIds[removing.name] or not self:isRemovable(removing.name) then
			return T("uiWbArkRefused")
		end
		-- the deletion's answer is this panel's next page, which Ark's wrapper notes anew
		self.arkPages[SceneEditor.HtmlId] = nil
		self.arkPageRanAt[SceneEditor.HtmlId] = nil
		runAH(nil, "html_submit_form", "name="..SceneEditor.HtmlId.."|button=0")
		-- a question cut before its button posts nothing (CGroupHTML::takeSubmit)
		if not isWorldBuilderBrowsing(SceneEditor.HtmlId) then
			return T("uiWbArkAnswerBroken")
		end
		self.arkChange = true
		self.removed = removing.name
		return
	end
	local outcome = self:pageOutcome(SceneEditor.HtmlId, page)
	if outcome == "replayed" and adding and self.refused == adding then
		return T("uiWbArkRefused")
	elseif outcome then
		return self:outcomeText(outcome, showing, changing)
	end
	-- a page that only ran Lua, such as Ark's exit, has nothing to say; one asked by an opening that ended says it to
	-- no one. The page's url does not tell: a form Ark sends (Remove) posts to an address not built on baseUrl.
	local text = pageText(page)
	-- a post NeL ended with an error (the timeout) or could not send leaves the form browseArk posted, or the question
	-- of Remove's form posted from it
	if page == posted or page:find("_DelGroup", 1, true) then
		text = T("uiWbArkNoAnswer")
	end
	if not answered and (text or not lua) and self.arkBase == SceneEditor.baseUrl then
		return text or T("uiWbArkPageUnshown")
	elseif answered then
		-- the reply drew the panel while the page still loaded: Save is offered again only now that the page ended
		return ""
	end
end

-- The page of Ark's show_group requests (showGroupAgain) or of a spawn asked again (runSkippedSpawn) ended; returns
-- the text for the panel as onArkPage does. A cut or failed spawn goes back to its slot once, unless Ark parked
-- another one meanwhile, and goes again from refreshMarked.
function WorldBuilder:onRefreshPage()
	local showing, spawn = self.refreshShowing, self.refreshSpawn
	self.refreshShowing = nil
	self.refreshSpawn = nil
	local outcome = self:pageOutcome(SceneEditor.RefreshId, getUI(SceneEditor.RefreshId).html)
	if spawn and (outcome == "broken" or outcome == "failed") then
		-- its text advises no Reload, so it has no variant outside the window scene
		if spawn.retried then
			return T("uiWbArkAnswerBroken")
		end
		if SceneEditor.SkippedSpawnUrl == nil then
			SceneEditor.SkippedSpawnUrl = spawn.url
			SceneEditor.SpawnRetry = spawn
		else
			debugInfo("World builder: a cut spawn is not asked again, Ark parked another one")
		end
		return
	end
	if outcome then
		return self:outcomeText(outcome, showing)
	end
end

-- How the scene part of the page on Ark's panel ended, as Ark's wrapper noted it (arkPages): nil when it ran, for a
-- page with no scene part; "replayed" when it applied nothing (a page
-- sent again, or one whose replies were all refused); "broken" when nothing of it ran; "failed" when a part ran and
-- another did not. A page Ark's wrapper wrote begins its Lua with --arkE1 on a line of its own, which no Lua string of
-- a group name or row can hold; one with neither an entry nor Ark's end marker was cut before the wrapper's code. Ark
-- marks every answer on the refresh page, so an unmarked one there is NeL's or the web server's error page.
function WorldBuilder:pageOutcome(panel, page)
	local entry = self.arkPages[panel]
	if entry == nil then
		if not self.arkPageRanAt[panel] and (panel == SceneEditor.RefreshId or page:find("<lua>%-%-arkE1\r?\n")) then
			return "broken"
		end
		return nil
	end
	if entry.err then
		-- the statements before the error ran: the text only goes to the log
		if entry.err ~= "incomplete" then
			debugInfo("World builder: Ark's page failed: "..tostring(entry.err))
		end
		return (entry.err == "incomplete" and not entry.applied) and "broken" or "failed"
	end
	-- a part whose main block never ran (NeL goes on after a Lua compile error)
	if entry.expect then
		return entry.applied and "failed" or "broken"
	end
	if entry.ran then
		return nil
	end
	if entry.replayed or entry.stale then
		return "replayed"
	end
end

-- The text of a page outcome: a cut Show leaves its group hidden, as the Show emptied it when it was asked, and a cut
-- answer to an added or removed group may still have changed Ark. showing: the group of a Show; changing: an Add group
-- or a Remove. Outside the window scene there is no Reload scene (reloadScene) to advise.
function WorldBuilder:outcomeText(outcome, showing, changing)
	if outcome == "broken" then
		return T((showing and "uiWbShowAnswerBroken") or (changing and "uiWbArkMayHaveChanged") or "uiWbArkAnswerBroken")
	elseif outcome == "failed" then
		return T(SceneEditor:isWindowScene() and "uiWbArkAnswerFailed" or "uiWbArkAnswerFailedArk")
	end
end

-- A nonce for each send of the builder's own requests to Ark: Ark's wrapper takes a page that carries one of them as an
-- answer to this client (arkNonce), and Ark carries it through the links and forms of its pages. 16 lower case hex
-- digits, 8 of the local time and 8 random, drawn in two halves since Lua 5.1's math.random takes an int bound; each
-- page keeps the one of its last send only.
function WorldBuilder:newNonce(panel)
	local nonce = string.format("%08x%04x%04x", math.floor(nltime.getLocalTime()) % 0x100000000, math.random(0, 0xffff),
		math.random(0, 0xffff))
	if self.arkNonce[panel] then
		self.arkNonceSend[self.arkNonce[panel]] = nil
	end
	self.arkSends = self.arkSends + 1
	self.arkNonce[panel] = nonce
	self.arkNonceSend[nonce] = self.arkSends
	return nonce
end

function WorldBuilder:showPanels(visible)
	for _, id in ipairs(Panels) do
		getUI("ui:interface:"..id).active = visible
	end
end

-- a save that Ark still answers, or that waits for its turn
local function isUnderWay(save)
	return save.out or WorldBuilder:isQueued("save", save)
end

-- whether Save has something to send now: the changes of the group in edit, or a save Ark did not take in yet
function WorldBuilder:canSaveNow()
	local save = SceneEditor.PendingSave
	if save then
		return not save.tooLarge and self:ownsSave(save) and not self:removeWaits()
	end
	readWorldBuilderScene()
	return SceneEditor:saveRows() ~= nil
end

-- the group in edit in the status bar and in the question at the close
local function editText(group, modified)
	local text = string.format(T("uiWbArkGroup"), group)
	return modified and text.." "..T("uiWbUnsavedChanges") or text
end

-- The close button, /builder and its key. The team opens the builder again as it was left, so it is asked only about
-- work that can be saved. A player's window opens again only with Ark's start, which resets the scene
-- (SceneEditor:reset), so closing ends the scene's window and their unsaved changes go with it; the reset need not say
-- so again.
function WorldBuilder:close()
	self:leaveDrag()
	-- a value typed into a box that keeps the keyboard over the click is unsaved work too
	self:applyTyping()
	self.closing = nil
	local save = SceneEditor.PendingSave
	local canSave = self:canSaveNow()
	if not worldBuilderAllows("OpenAnywhere") then
		self:confirmLoss(function() self:closePlayerWindow() end, canSave)
	elseif canSave and not (save and isUnderWay(save)) then
		self:confirm(editText(save and save.group or SceneEditor.LastEditedGroup, true), function() self:closeWindow() end)
		self:offerSave()
	else
		self:closeWindow()
	end
end

function WorldBuilder:closeWindow()
	if worldBuilderAllows("OpenAnywhere") then
		runAH(nil, "world_builder", "close")
	else
		self:closePlayerWindow()
	end
end

-- Save of the question at the close: the builder closes once Ark has stored it (closeSaved)
function WorldBuilder:saveAndClose()
	local save = SceneEditor.PendingSave
	if save == nil then
		SceneEditor:saveMerge()
	elseif not isUnderWay(save) then
		SceneEditor:sendPendingSave()
	end
	self.closing = SceneEditor.PendingSave
	if self.closing then
		-- NeL may have ended its page at once (sendQueuedBrowses)
		self:closeSaved()
	elseif self.lastStored and not self:hasOpenChanges() then
		-- Ark answered a save under way while the question was open
		self:closeWindow()
	end
end

-- A page of Ark's ended: with the save stored and no other change open the builder closes, while a link waits on; refused,
-- unanswered or with conflicts it stays open under Ark's message
function WorldBuilder:closeSaved()
	local save = self.closing
	if save == nil or (SceneEditor.PendingSave == save and isUnderWay(save)) then
		return
	end
	self.closing = nil
	if save.stored and not self:hasOpenChanges() then
		self:closeWindow()
	end
end

-- action runs at once without unsaved work or waiting conflicts; with them after a question, and only for the scene
-- asked about. canSave: the question offers to save first
function WorldBuilder:confirmLoss(action, canSave)
	if not self:wouldLoseWork() then
		action()
		return
	end
	local scene = resetSceneUrl()
	self:confirm(T("uiWbConfirmLoss"), function()
		if scene == resetSceneUrl() then
			action()
		end
	end)
	if canSave then
		self:offerSave()
	end
end

-- remove_shapes of Ark's pages and other interfaces (CWorldBuilder::removeShapes): whether the group in edit keeps its
-- shapes, as they hold unsaved changes. ReloadAsked is the yes to a question that gave them up.
function WorldBuilder:keepsEditShapes()
	local group = self:editGroup()
	return group ~= nil and not isWorldBuilderGroupStale(group) and not SceneEditor.ReloadAsked and self:hasUnsavedWork()
end

-- the player asked for the removal (Ark's Clear Scene) and the group in edit kept its shapes: the yes takes them too. A
-- question open already keeps its place, and a waiting save comes first.
function WorldBuilder:askRemoveShapes()
	if SceneEditor.PendingSave then
		self:showMessage(T("uiWbSavePending"))
	elseif self.confirmed == nil then
		local group = self:editGroup()
		local load = SceneEditor.Groups[group].props.load
		self:confirm(string.format(T("uiWbConfirmRemoveShapes"), group), function()
			-- loaded again since, the group is Ark's version
			if SceneEditor.Groups[group] and SceneEditor.Groups[group].props.load == load then
				removeWorldBuilderEditShapes()
				SceneEditor.Groups[group].props.modified = false
				SceneEditor.HaveUpdate = nil
			end
		end)
	end
end

-- Ark's spawn that waited for the work dropped now (mSceneEditor.php spawnLua) goes, as Ark's _Exit sends it, and
-- before the group in edit asks for its rows: show_group skips a group shown already. Ark asks it again
-- (SkippedSpawnUrl), reading the scene as it is now. Returns whether the spawn waits for its page. retried: the spawn's
-- page was cut once (onRefreshPage); it goes before the Shows that wait for it, and a second cut lets them go.
-- The spawn stays in its slot until its request goes: an entry whose turn comes takes what the slot holds then, so one
-- Ark parked meanwhile goes in its place, one asked twice goes once, and one dropped with its character never.
function WorldBuilder:runSkippedSpawn(retried)
	if SceneEditor.SkippedSpawnUrl == nil or self:hasUnsavedWork() then
		return false
	end
	self:queueBrowse({page = SceneEditor.RefreshId, spawn = true, send = function()
		local url = SceneEditor.SkippedSpawnUrl
		if url == nil then
			return false
		end
		SceneEditor.SkippedSpawnUrl = nil
		SceneEditor.SpawnRetry = nil
		self.refreshShowing = nil
		-- Ark's answer reads open without a nil test, once SkippedSpawnId is its own: with another opening there it puts
		-- the spawn back in the slot. What empties refreshSpawn while the page is out empties SkippedSpawnId first.
		self.refreshSpawn = {url = url, retried = retried, open = SceneEditor.openId}
		SceneEditor:postTo(SceneEditor.RefreshId, url)
		return true
	end}, retried)
	return true
end

-- The work of a scene window that ends drops. The group in edit leaves the window as another group's edit leaves it
-- (SceneEditor:editGroup): Ark's rows show it again with its actions and collisions. A save Ark did not answer is not
-- lost but unconfirmed, as Ark may have stored it: it no longer holds Ark's spawns (hasUnsavedWork), and one still
-- waiting for its turn is posted once (sendPendingSave) before show_group asks for the rows.
local function dropWindowWork()
	local group = WorldBuilder:editGroup()
	local save = SceneEditor.PendingSave
	if save and not WorldBuilder:ownsSave(save) then
		save = nil
	end
	if save then
		save.left = true
		worldBuilderSaveDropped(save.save_id)
	end
	SceneEditor.HaveUpdate = nil
	SceneEditor.PendingSave = nil
	-- before the spawn that waited for them; SceneEditor:closeWindow drops them for Ark's _Exit and Powo's quit
	worldBuilderDropConflicts(tostring(SceneEditor.sceneId))
	-- a reset spawn that named the group showed it with the rows from before the save; one that left it out hid it.
	-- A spawn asked again is decided after its page ended: the queue sends the next entry only then.
	local function showAgain()
		local props = group and SceneEditor.Groups[group] and SceneEditor.Groups[group].props
		if props and (props.edit or (save and props.show ~= false)) then
			WorldBuilder:showGroupAgain(group)
		end
		return false
	end
	if WorldBuilder:runSkippedSpawn() then
		WorldBuilder:queueBrowse({send = showAgain})
	else
		showAgain()
	end
end

function WorldBuilder:closePlayerWindow()
	if SceneEditor.PendingSave then
		displaySystemInfo(i18n.get("uiWbSaveUnconfirmedLeft"), "SYS")
	end
	-- the window's drag and conflicts no longer hold the spawn that waited for them (hasUnsavedWork)
	SceneEditor.windowScene = nil
	dropWindowWork()
	runAH(nil, "world_builder", "close")
end

function WorldBuilder:onClose()
	-- a question still open is the top modal; its close cancels it, so its action never runs on a closed builder
	if self.confirmed then
		disableModalWindow()
	end
	self.closing = nil
	self.placing = nil
	self:leaveSorting()
	for row in pairs(NamingRows) do
		self:closeNaming(row)
	end
	-- what the close did not apply (CWorldBuilder::close) is for a selection that is gone
	self.leaving = nil
	self:showPanels(false)
	getUI(Help).active = false
	-- the borders are the builder's; the game has no switch for them
	if self.collisionsShown then
		self:showCollisions(false)
	end
end

function WorldBuilder:applySnap()
	setWorldBuilderSnap(option("GRID"), self.moveStep, self.rotateStep, option("FOLLOW_GROUND"), option("ALIGN_SLOPE"),
		option("SNAP_PIVOTS"), option("SNAP_VERTICES"))
end

function WorldBuilder:setSteps()
	self.moveStep = MoveSteps[getUI(Toolbar.."move_step").selection + 1]
	self.rotateStep = RotateSteps[getUI(Toolbar.."rotate_step").selection + 1]
	self:applySnap()
	self:showStatus()
end

-- also run by the link on UI:TEMP:WORLD_BUILDER:PIVOT_MODE, before the list has its entries
function WorldBuilder:setPivot()
	runAH(nil, "world_builder_gizmo", "pivot="..Pivots[getUI(Toolbar.."pivots:pivot").selection + 1][1])
end

-- the client passes the fly speed on open and on every wheel notch with the right button held
function WorldBuilder:setFlySpeed(speed)
	getUI(Status.."speed").hardtext = string.format(T("uiWbFlySpeed"), string.format("%.1f", speed))
end

------------------------------------------------------------------------------------------------------------
-- status bar

-- the message line; it is cleared on open and when the selection changes, but not by the refresh of the
-- action that set it
function WorldBuilder:setStatusMessage(text)
	self.statusMessage = text
	self.messageNew = text ~= ""
	self.refusalShown = nil
	self:showStatusMessage()
end

-- without a message the line shows the hint: with a shape in hand how it is placed
function WorldBuilder:showStatusMessage()
	local hint = "uiWbStatusHint"
	if self.placing then
		hint = self.brushOn and self:isBrushShape(self.placing) and "uiWbBrushHint" or "uiWbPlaceHint"
	end
	getUI(Status.."status_message").text = self.statusMessage ~= "" and self.statusMessage or T(hint)
end

-- Ark took a flag or link change, or sent the guild list, after a refusal: the refusal leaves the status bar, a newer
-- message stays
function WorldBuilder:clearRefusal()
	if self.refusalShown then
		self:setStatusMessage("")
	end
end

-- the system info keeps a message the one-line status bar cuts off or the next one replaces
function WorldBuilder:showMessage(text)
	self:setStatusMessage(text)
	self.warningNew = false
	local info = ucstring()
	info:fromUtf8(text)
	displaySystemInfo(info, "SYS")
end

-- the builder's warning about the edit under way (CWorldBuilder::displayWarning)
function WorldBuilder:showWarning(text)
	self:showMessage(text)
	self.warningNew = true
end

function WorldBuilder:showStatus()
	local ui = getUI(Status.."status_info", false)
	if ui == nil then
		return
	end
	local step = ""
	if option("GRID") then
		step = " | "..self.moveStep.." "..T("uiWbMeters")
	end
	if self.rotateStep > 0 then
		step = step.." | "..self.rotateStep.." "..T("uiWbDegrees")
	end
	local tools = getDbProp("UI:TEMP:WORLD_BUILDER:COLLISION") == 1 and CollisionTools or Tools
	ui.hardtext = string.format(T("uiWbStatus"), self.selectedCount or 0, T(tools[getDbProp("UI:TEMP:WORLD_BUILDER:GIZMO_MODE")]))..step
	-- a player's group is the one the builder read last frame: Ark's reset or removeGroup may have dropped its
	-- table since
	local group = self:editGroup()
	local text = ""
	local modified = false
	if group and SceneEditor.Groups[group] then
		modified = SceneEditor.Groups[group].props.modified
		text = editText(group, modified)
		-- every teleport ends a player's scene window, also one within the island (onTeleportClose)
		if modified and not worldBuilderAllows("OpenAnywhere") and not (self.catalog and self.catalog.canAnyIsland) then
			text = text.." "..T("uiWbTeleportDiscards")
		end
	end
	ui = getUI(Status.."status_group")
	ui.hardtext = text
	ui.color = modified and UnsavedColor or SavedColor
	self:showBrushRoom()
end

------------------------------------------------------------------------------------------------------------
-- SceneEditor records

-- The record addFromDb decodes, with the values the live instance has now.
function WorldBuilder:shapeRecord(id)
	local shape = SceneEditor.Shapes[id]
	-- modified stays "added" for a shape Ark has not stored, also through a delete and its undo
	local record = {file = shape.file, group = shape.group, db_id = shape.db_id, modified = shape.modified, setup = {}}
	-- move and rot entries are steps setupShape would apply again on top of the position and rotation below. Ark
	-- stores only plain values in a setup (cleanShapes); a table, as an older row may hold, stays in the stored row.
	for k, v in pairs(shape.setup or {}) do
		if type(v) ~= "table" and not (k:find("^move ") or k:find("^rot ")) then
			record.setup[k] = v
		end
	end
	record.pos = SceneEditor:get_vector(getShapePos(id))
	record.rot = SceneEditor:get_vector(getShapeRot(id))
	local scaleX, scaleY, scaleZ = getShapeScale(id)
	local colX, colY, colZ = getShapeColPos(id)
	local colSizeX, colSizeY, colSizeZ = getShapeColScale(id)
	record.setup["scale x"] = scaleX
	record.setup["scale y"] = scaleY
	record.setup["scale z"] = scaleZ
	record.setup["col pos x"] = record.pos[1] + colX
	record.setup["col pos y"] = record.pos[2] + colY
	record.setup["col pos z"] = record.pos[3] + colZ
	record.setup["col size x"] = colSizeX
	record.setup["col size y"] = colSizeY
	record.setup["col size z"] = colSizeZ
	record.setup["col orientation"] = getShapeColOrient(id)
	return record
end

-- Same call as addFromDb for a group in edit; nil when the shape cannot be created (addShape gives -1), so the
-- scene never holds a shape the save would read as zeros. A player builds only into the group in edit and only
-- with files Ark's catalogue lets them place, except a restored shape Ark loaded (its stored file stays allowed).
function WorldBuilder:createShape(record, restore)
	local editGroup = getWorldBuilderEditGroup()
	if editGroup and (record.group ~= editGroup or not (restore or self:isPlaceable(record.file))) then
		message("uiWbShapeFailed")
		return nil
	end
	local id = SceneEditor:addStoredShape(record.file, record.pos, "", "", record.setup["textures"] or "")
	-- nil without a scene
	if id == nil or id < 0 then
		message("uiWbShapeFailed")
		return nil
	end
	rotateShape(id, tostring(record.rot[1]), tostring(record.rot[2]), tostring(record.rot[3]))
	-- url and context stay in the record only, as the instance runs an url as Lua on a click and a scene file can carry
	-- any; a restored shape has the ones Ark stored. The client reads a key up to a zero byte, so only keys of letters
	-- and spaces, as setupInstance knows them, pass.
	local setup = {}
	for k, v in pairs(record.setup) do
		if (restore or k ~= "url" and k ~= "context") and k:find("^[%a ]+$") then
			setup[k] = v
		end
	end
	setupShape(id, setup)
	record.stamp = getShapeStamp(id)
	SceneEditor:changed()
	SceneEditor:keepLostShape(id)
	SceneEditor.Shapes[id] = record
	SceneEditor:addToGroup(record.group, record.db_id, id)
	return id
end

-- marks the group as changed, for the Save link and the warnings on leaving
function WorldBuilder:markModified(group, id)
	local shape = SceneEditor.Shapes[id]
	if shape and shape.modified ~= "added" then
		shape.modified = "modified"
	end
	-- marked even while a shape is missing: a delete has already happened, and a group reload would bring the shape
	-- back; Save waits for the missing shapes (SceneEditor:saveRows)
	SceneEditor.Groups[group].props.modified = true
	SceneEditor.HaveUpdate = true
end

-- once per finished action, whose caller draws the window next (CWorldBuilder::onChange): the message only, so a
-- refresh builds the merge rows once per action
function WorldBuilder:updateForm()
	if SceneEditor.HaveUpdate and self:hasArk() then
		-- Ark's text was about the state before; the scene tree counts the changes
		self.arkMessage = nil
		-- a warning of the action itself (a collision that keeps its size) keeps the status bar
		if not self.warningNew then
			self:setStatusMessage(T("uiWbUpdated"))
		end
	end
end

function WorldBuilder:shapeEdited(id)
	local shape = SceneEditor.Shapes[id]
	if shape then
		self:markModified(shape.group, id)
	end
end

-- Called by the builder for delete and undo; returns the record that restoreShape takes back.
function WorldBuilder:removeShape(id)
	local record = self:shapeRecord(id)
	-- json writes 3 decimals: the numbers go along in full as text too, so the undo puts back the values the shape had
	record.exact = {}
	for _, part in ipairs({"pos", "rot", "setup"}) do
		record.exact[part] = {}
		for k, v in pairs(record[part]) do
			if type(v) == "number" then
				record.exact[part][k] = SceneEditor:numberText(v)
			end
		end
	end
	-- written before the shape goes: a record Json cannot write must not cost the shape
	local json = Json.encode(record)
	SceneEditor:changed()
	SceneEditor:deleteShape(id, record.group)
	-- the undo's restore gives it a new place (SceneEditor:addToGroup)
	local slots = SceneEditor:groupSlots(record.group)
	SceneEditor.Groups[record.group][slots[record.db_id]] = nil
	slots[record.db_id] = nil
	self:markModified(record.group, nil)
	return json
end

-- Called by the builder for undo and redo. Only a group in edit takes the shape: the builder finds the shapes of those
-- only, so its redo can remove it again, and a shape not created keeps its record in the step.
function WorldBuilder:restoreShape(json)
	local record = Json.decode(json)
	local group = SceneEditor.Groups[record.group]
	-- a row of the same db_id loaded again meanwhile would be posted twice, and one put into a group whose shapes an
	-- unload took would stand there alone
	if group == nil or not group.props.edit or isWorldBuilderGroupStale(record.group) or SceneEditor:findShape(record.group, record.db_id) then
		message("uiWbShapeFailed")
		return
	end
	-- Json writes every number with decimals; the id goes to Ark and the scene file as an integer
	record.db_id = math.floor(record.db_id)
	-- a reload counts the group's shapes anew, and the next new one must not take this db_id
	local props = group.props
	props.count = math.max(props.count, record.db_id)
	-- the record is the one removeShape returned, so a stored shape comes back with the file Ark has for it
	local loaded = SceneEditor.LoadedShapes[record.group]
	local stored = loaded and loaded[record.db_id]
	for part, values in pairs(record.exact) do
		for k, text in pairs(values) do
			record[part][k] = tonumber(text)
		end
	end
	record.exact = nil
	-- Ark stored another link while the shape was gone (onShapeLink)
	local links = stored and self.storedLinks[props.groupId]
	if links and links[record.db_id] then
		record.setup.context, record.setup.url = links[record.db_id].context, links[record.db_id].url
	end
	local id = self:createShape(record, stored ~= nil and stored.record.file == record.file)
	if id then
		self:markModified(record.group, id)
	end
end

-- the Ark group in edit, which Cancel loads again
local function arkEditGroup()
	for name, group in pairsByKeys(SceneEditor.Groups) do
		if group.props.edit then
			return name
		end
	end
end

-- a player's one group, nil while Ark has none of theirs in edit
function WorldBuilder:editGroup()
	local playerGroup = getWorldBuilderEditGroup()
	if playerGroup then
		return playerGroup ~= "" and playerGroup or nil
	end
	return SceneEditor.LastEditedGroup or arkEditGroup()
end

-- The group's count takes the db_id once the shape is created (createNewShape), so a shape that fails uses up no id.
function WorldBuilder:newRecord(group, record)
	record.group = group
	record.db_id = SceneEditor.Groups[group].props.count + 1
	record.modified = "added"
	return record
end

-- The file names Ark stores (mSceneEditor.php cleanShapes); any other stays only on the row that has it already
local function isArkFileName(file)
	local name = file:lower()
	return name:find("^[a-z0-9_.%-]+%.shape$") ~= nil or name:find("^[a-z0-9_.%-]+%.ps$") ~= nil
end

-- where the collision's middle is and its two level sides, in meters of the shape's file; nothing for a shape without a
-- size of its own (world_builder_collisions.lua)
function WorldBuilder:collisionSize(file)
	local size = self.CollisionSizes[file:lower()]
	if size then
		return size[3], size[4], size[1], size[2]
	end
end

-- The collision of a new shape, which addShape made as large as the whole mesh, around the shape's place and without the
-- size the file gives its shape.
local function setNewCollision(id, record)
	fitWorldBuilderPlaced(id)
	if WorldBuilder.CollisionSizes[record.file:lower()] == false then
		setupShape(id, {["col pos x"] = 0})
	end
end

-- Creates a shape placed or duplicated now and keeps its pose for a reset, as it has no stored row; the undo of its
-- delete creates it again through restoreShape, which keeps that pose. The poses go with the group table, whose
-- db_ids are given again after a reload (sceneedit.lua addFromDb).
-- Also returns whether the shape lost a mirror.
function WorldBuilder:createNewShape(record)
	-- a copy of a shape stored under an older rule: Ark would refuse the whole save
	if not isArkFileName(record.file) then
		message("uiWbFileName")
		return nil
	end
	-- the old editor mirrored a shape by a scale below 0: Ark keeps that of a stored shape, and refuses a new one
	-- (mSceneEditor.php cleanShapes)
	local unmirrored = false
	for _, axis in ipairs({"scale x", "scale y", "scale z"}) do
		local scale = record.setup[axis]
		if scale and scale <= 0 then
			record.setup[axis] = scale < 0 and -scale or 1
			unmirrored = true
		end
	end
	local id = self:createShape(record)
	if id then
		-- nor is one of a file that is mirrored itself
		local scaleX, scaleY, scaleZ = getShapeScale(id)
		if math.min(scaleX, scaleY, scaleZ) < 0 then
			setupShape(id, {["scale x"] = math.abs(scaleX), ["scale y"] = math.abs(scaleY), ["scale z"] = math.abs(scaleZ)})
		end
		-- a copy has the collision of its original, and an effect starts with it off (placeShape)
		if record.setup["col pos x"] == nil then
			setNewCollision(id, record)
		end
		local props = SceneEditor.Groups[record.group].props
		props.count = record.db_id
		props.newPoses = props.newPoses or {}
		self:takeNewPose(id)
		self:markModified(record.group, id)
	end
	return id, unmirrored
end

-- the pose a new shape has now is the one Reset goes back to
function WorldBuilder:takeNewPose(id)
	local shape = SceneEditor.Shapes[id]
	SceneEditor.Groups[shape.group].props.newPoses[shape.db_id] = SceneEditor:shapePose(id)
end

-- The builder's history no longer holds the new shape, which is gone (CWorldBuilder::forgetDroppedShapes): true when
-- it was one placed since the last save, whose pose then goes
function WorldBuilder:forgetNewShape(group, db_id)
	local poses = SceneEditor.Groups[group] and SceneEditor.Groups[group].props.newPoses
	if poses == nil or poses[db_id] == nil then
		return false
	end
	poses[db_id] = nil
	return true
end

-- The pose a reset goes back to (SceneEditor:shapePose); nothing for a shape without one, such as one added through
-- Ark's own shape list. A saved new shape is loaded again as a stored row.
local function startPoseOf(id)
	local shape = SceneEditor.Shapes[id]
	if shape == nil then
		return
	end
	local loaded = SceneEditor.LoadedShapes[shape.group]
	local pose = loaded and loaded[shape.db_id] and loaded[shape.db_id].pose
	if pose == nil then
		local poses = SceneEditor.Groups[shape.group].props.newPoses
		pose = poses and poses[shape.db_id]
	end
	return pose
end

-- position, rotation and scale (nine numbers)
function WorldBuilder:startPose(id)
	local pose = startPoseOf(id)
	if pose then
		return pose.pos[1], pose.pos[2], pose.pos[3], pose.rot[1], pose.rot[2], pose.rot[3], pose.scale[1], pose.scale[2], pose.scale[3]
	end
end

-- the collision: offset from the shape, size and orientation (seven numbers)
function WorldBuilder:startCollision(id)
	local pose = startPoseOf(id)
	if pose then
		return pose.colPos[1], pose.colPos[2], pose.colPos[3], pose.colSize[1], pose.colSize[2], pose.colSize[3], pose.colOrient[1]
	end
end

-- the button calls this directly, so it asks for the rights and the state itself
function WorldBuilder:duplicate()
	-- the copies take the pose a value typed into a box gives
	self:applyTyping()
	readWorldBuilderScene()
	if not (worldBuilderAllows("EditScene") and canEditWorldBuilder()) then
		return
	end
	local ids, anyUnmirrored = {}, false
	-- the source of each copy: the copies of a builder group become a group of their own
	local copies = {}
	for _, object in ipairs(getWorldBuilderObjects(true, true)) do
		if object.type == "scene" and object.shape_id >= 0 then
			local id, unmirrored = self:createNewShape(self:newRecord(object.group, self:shapeRecord(object.shape_id)))
			if id then
				anyUnmirrored = anyUnmirrored or unmirrored
				table.insert(ids, id)
				copies[id] = object.shape_id
			end
		end
	end
	-- the message first: worldBuilderAddedShapes draws the window
	if #ids > 0 then
		if anyUnmirrored then
			self:showWarning(T("uiWbCopyNotMirrored"))
		end
		self:updateForm()
		worldBuilderAddedShapes(ids, copies)
	end
end

-- Why the file cannot be placed now, as a message key, nil when it can. The group comes before the rights: a player's
-- group missing or stale already takes the right to place (CWorldBuilder::allows), whose text would not say why.
function WorldBuilder:placeRefusal(file)
	local group = self:editGroup()
	-- after a continent change the group's shapes are not loaded, so a new one could not be saved with them; a group
	-- Ark no longer has takes nothing but Discard
	if group and SceneEditor.Groups[group] and isWorldBuilderGroupStale(group) then
		return unloadedKey("uiWbPlaceReload")
	end
	if group == nil or SceneEditor.Groups[group] == nil or group == self.editGroupGone then
		return "uiWbNoEditGroup"
	end
	if not worldBuilderAllows("PlaceFromPalette") then
		return "uiWbNotAllowed"
	end
	-- a save waiting for Ark, or a reload asked
	if not canEditWorldBuilder() then
		return "uiWbArkBusy"
	end
	if not isArkFileName(file) then
		return "uiWbFileName"
	end
	if not self:isPlaceable(file) then
		return "uiWbNotPlaceable"
	end
	return nil
end

function WorldBuilder:placeShape(file)
	local refusal = self:placeRefusal(file)
	if refusal then
		message(refusal)
		return
	end
	local group = self:editGroup()
	local x, y, z = getWorldBuilderPlacePos()
	if x == nil then
		message("uiWbNoSurface")
		return
	end
	-- an effect has no body, and a box around its flames and smoke would stop the players: its collision starts off, as the
	-- Off button leaves it (isCollisionOff in world_builder.cpp)
	local setup = isEffect(file) and {["col pos x"] = 0} or {}
	local id = self:createNewShape(self:newRecord(group, {file = file, pos = {x, y, z}, rot = {0, 0, 0}, setup = setup}))
	if id then
		poseWorldBuilderPlaced(id)
		self:takeNewPose(id)
		self:updateForm()
		worldBuilderAddedShapes({id})
		self:addRecent({file})
	end
end

------------------------------------------------------------------------------------------------------------
-- Ark's scene: merge save replies

-- Ark's group actions (actionSaveShapes): edit_group loads the group into edit, also as Reload and Cancel, which drop
-- the changes; editGroup alone would drop the loaded shapes (sceneedit.lua). request: the removing, asked, restore and
-- cancel of browseArk; the id of a Remove names the group's row (del_group).
function WorldBuilder:groupAction(param, name, request)
	request = request or {}
	request.edit = param == "edit_group" and name or nil
	request.hide = param == "hide_group" and name or nil
	request.show = param == "show_group" and name or nil
	-- the reply loads the group in edit again (SceneEditor:editGroup, showGroupAgain): a change made before it would
	-- be lost, so the builder takes none until Ark's pages have loaded (sendQueuedBrowses). Set before the request,
	-- which may end at once; the panel takes back the reloads it offers.
	local group = SceneEditor.Groups[name]
	if request.edit or (request.hide and group and group.props.edit) then
		SceneEditor.ReloadAsked = true
		self.redraw = true
	end
	-- a Show of the group still waiting would come after this, and one asked again (keepRows) too
	if request.edit or request.hide then
		for i = #self.browseQueue, 1, -1 do
			if self.browseQueue[i].show == name then
				table.remove(self.browseQueue, i)
			end
		end
		self.refreshGroups[name] = nil
		self.showAsked[name] = nil
		self.hideAsked[name] = param
	elseif request.show then
		self.showAsked[name] = true
		self:unfoldShown(name, true)
	end
	local id = request.removing and "&group_id="..math.floor(request.removing.id) or ""
	self:browseArk(SceneEditor.baseUrl.."_SaveShapes&"..param.."="..encodeURLParam(name)..id, request)
end

-- a link of the scene panel: the group by its row, so the name needs no quoting in the link
function WorldBuilder:arkGroupAction(i, param)
	local name = self.arkGroups[i]
	if name == nil then
		return
	end
	-- the change of a value typed meanwhile may take back what the panel offered
	self:applyTyping()
	local group = SceneEditor.Groups[name]
	-- after its read of the scene, which may turn conflicts waiting
	local unsaved = self:hasUnsavedWork()
	local offered = false
	for _, action in ipairs(group and self:groupActions(i, name, group.props, unsaved, getWorldBuilderConflicts()) or {}) do
		offered = offered or action.param == param
	end
	if not offered then
		return
	end
	if param ~= "del_group" then
		self:groupAction(param, name)
	else
		-- Ark's question comes as a page of its own, which onArkPage answers; the removal is for the group's row and
		-- the opening asked about, also when Ark opens the scene again while the question is open
		local open, id = SceneEditor.openId, SceneEditor.GroupIds[name]
		self:confirm(string.format(T("uiWbConfirmRemoveGroup"), name..sizeText(group.props)), function()
			if open == SceneEditor.openId and id == SceneEditor.GroupIds[name] and self:isRemovable(name) then
				self:groupAction(param, name, {removing = {open = open, name = name, id = id}})
			end
		end)
	end
end

-- Cancel of the scene panel: Ark loads the group in edit again (edit_group), which drops its changes, and those of a
-- group left in edit before it (SceneEditor:editGroup). Its conflicts end with that load, which Ark may refuse.
function WorldBuilder:cancelEdit()
	if SceneEditor.ReloadAsked then
		return
	end
	local name = arkEditGroup()
	-- Ark has nothing to load for a group a refused save found gone, and a save left without reload has nothing to keep
	if name and name == self.editGroupGone then
		self:askDiscardGroup()
	elseif name and SceneEditor.HaveUpdate and SceneEditor.PendingSave == nil then
		local names = {name}
		local left = SceneEditor.LastEditedGroup
		if left and left ~= name then
			table.insert(names, left)
		end
		local conflicts = self:groupConflicts(name)
		self:confirmDiscard(names, function()
			-- an answer of Ark while the question was open: Cancel is asked again where it still applies
			if SceneEditor.ReloadAsked or self.editGroupGone == name or self:groupConflicts(name) ~= conflicts then
				self.redraw = true
				self:cancelEdit()
			elseif arkEditGroup() == name and SceneEditor.HaveUpdate and SceneEditor.PendingSave == nil then
				self:groupAction("edit_group", name, {restore = name, cancel = name})
			end
		end)
	end
end

-- getWorldBuilderConflicts also lists those of scenes left
local function isShownConflict(conflict)
	return tonumber(conflict.scene) == tonumber(SceneEditor.sceneId)
end

-- the open and waiting conflicts of the group, as text that changes with them. conflicts: getWorldBuilderConflicts when
-- the caller has read it
function WorldBuilder:groupConflicts(name, conflicts)
	local text = ""
	for _, conflict in ipairs(conflicts or getWorldBuilderConflicts()) do
		if conflict.group == name and isShownConflict(conflict) then
			text = text..conflict.db_id..(conflict.waiting and "w " or " ")
		end
	end
	return text
end

-- The groups among names with changes Ark does not have: rows a save would post, a lost instance not counted as a
-- deletion (keepLostShape), an open or waiting conflict, or rows that cannot be compared (mergeRows). A save Ark
-- acknowledged leaves no rows (onSaveMerge), nor does a place unloaded with no save holding its rows: its changes went
-- with its shapes. A conflict holds the player's version, which no save stored, in either case. A value typed and not
-- applied does not count.
function WorldBuilder:unsavedGroups(names)
	local unsaved = {}
	for _, name in ipairs(names) do
		local group = SceneEditor.Groups[name]
		local held = SceneEditor.PendingSave ~= nil and SceneEditor.PendingSave.group == name
		local changed = self:groupConflicts(name) ~= ""
		if group and self.saveReceived ~= name and (held or not isWorldBuilderGroupStale(name)) then
			local rows, deleted = SceneEditor:mergeRows(name)
			changed = changed or held or rows == nil or #rows + deletedCount(group.props, deleted) > 0
		end
		if changed then
			table.insert(unsaved, name)
		end
	end
	return unsaved
end

-- Cancel, Discard, Drop and a Reload that drops a blocked group ask before they drop unsaved changes, naming the
-- groups; discard runs at once without any, and after the yes only for the opening and the group tables asked about
function WorldBuilder:confirmDiscard(names, discard)
	local unsaved = self:unsavedGroups(names)
	if #unsaved == 0 then
		discard()
		return
	end
	local open, loads = SceneEditor.openId, {}
	for _, name in ipairs(names) do
		loads[name] = SceneEditor.Groups[name] and SceneEditor.Groups[name].props.load or false
	end
	self:confirm(T("uiWbConfirmDiscardChanges").."\n"..table.concat(unsaved, ", "), function()
		if open ~= SceneEditor.openId then
			return
		end
		for _, name in ipairs(names) do
			if (SceneEditor.Groups[name] and SceneEditor.Groups[name].props.load or false) ~= loads[name] then
				return
			end
		end
		discard()
	end)
end

-- the Discard chip and Cancel of a group Ark deleted
function WorldBuilder:askDiscardGroup()
	local group = self.editGroupGone
	if group == nil then
		return
	end
	local conflicts = self:groupConflicts(group)
	self:confirmDiscard({group}, function()
		-- an answer of Ark while the question was open: Discard is asked again where it still applies
		if self.editGroupGone ~= group or self:groupConflicts(group) ~= conflicts then
			self.redraw = true
			self:askDiscardGroup()
		else
			self:discardGroup()
		end
	end)
end

-- A Reload ends the waiting save, whatever its state, so it asks first; the yes passes the save asked about, which the
-- Reload's send checks again (browseArk). A group Drop left blocked asks as Cancel does.
function WorldBuilder:askReload(name, reload)
	local save = SceneEditor.PendingSave
	if save == nil then
		if SceneEditor.DropBlocked and SceneEditor.DropBlocked == name then
			self:confirmDiscard({name}, function() reload(nil) end)
		else
			reload(nil)
		end
		return
	end
	local open = SceneEditor.openId
	self:confirm(T("uiWbConfirmDiscardChanges").."\n"..save.group, function()
		if open == SceneEditor.openId then
			reload(save)
		end
	end)
end

-- Ark deletes a group for everyone who may edit the scene. Remove names the row Ark lists; shapes of an older row shown
-- under the name are not that group. The group in edit has changes to lose, and so has one with a conflict, also a
-- waiting one, which holds the player's version of one of its rows.
function WorldBuilder:isRemovable(name, conflicts)
	local group, id = SceneEditor.Groups[name], SceneEditor.GroupIds[name]
	return SceneEditor:isWindowScene() and group ~= nil and id ~= nil and (group.props.groupId or id) == id
		and not group.props.edit and not self:editWaits(name) and self:groupConflicts(name, conflicts) == ""
end

-- after a teleport, an unload or an unconfirmed save Ark loads the group in edit again: the hold ends, the shapes
-- are those stored
function WorldBuilder:reloadEditGroup()
	local name = self:editGroup()
	-- a second reload while one is out would queue behind it (groupAction)
	if name and not SceneEditor.ReloadAsked then
		self:askReload(name, function(asked)
			if not SceneEditor.ReloadAsked then
				self:groupAction("edit_group", name, {asked = asked, restore = name})
			end
		end)
	end
end

-- Leave scene drops unsaved changes and conflicts: with them it asks first, for the scene asked about
function WorldBuilder:leaveScene()
	self:applyTyping()
	self:confirmLoss(function() SceneEditor:leaveScene() end)
end

-- Reload scene loads every group again from Ark (actionSaveShapes reset_scene) and drops all unsaved changes. It only
-- touches the caller's own view, so players have it too; the group in edit goes back into edit in the same reply
-- (edit_group), which the reload alone would end.
function WorldBuilder:reloadScene()
	if not SceneEditor:isWindowScene() then
		return
	end
	-- the scene asked about, also when Ark opens another one while the question is open
	local url = resetSceneUrl()
	self:confirm(T("uiWbConfirmReloadScene"), function()
		-- a player's teleport or death may have ended the scene's window while the question was open, and a Save
		-- clicked meanwhile may still wait behind a page, its button not drawn again: the reset would end that save
		if url ~= resetSceneUrl() or not SceneEditor:isWindowScene() or SceneEditor.ReloadAsked then
			return
		end
		if SceneEditor.PendingSave then
			self:setStatusMessage(T("uiWbSavePending"))
			return
		end
		self:browseSceneReload(url)
	end)
end

function WorldBuilder:browseSceneReload(url)
	local name = arkEditGroup()
	SceneEditor.ReloadAsked = true
	self.redraw = true
	self:browseArk(name and url.."&edit_group="..encodeURLParam(name) or url, {restore = name})
end

-- a place left behind took the shapes of every shown group (CWorldBuilder::clearShapes), and its changes are gone
-- already. Ark's reset shows every group: the hidden ones are hidden again after it, in the order of the queue. The
-- reset would end a waiting save (SceneEditor:reset), whose own Reload (reloadEditGroup) is its way on. guarded: from
-- the line of the shown groups, which may stand beside a group in edit whose unsaved work the reset would drop too.
function WorldBuilder:reloadUnloadedScene(guarded)
	if not SceneEditor:isWindowScene() then
		self:reloadEditGroup()
		return
	end
	if guarded and self:hasUnsavedWork() then
		message("uiWbReloadUnsaved")
		return
	end
	if SceneEditor.PendingSave or SceneEditor.ReloadAsked then
		return
	end
	self:askReload(arkEditGroup(), function()
		if SceneEditor.PendingSave or SceneEditor.ReloadAsked then
			return
		end
		local hidden = {}
		for name, group in pairs(SceneEditor.Groups) do
			if not group.props.show then
				table.insert(hidden, name)
			end
		end
		self:browseSceneReload(resetSceneUrl())
		for _, name in ipairs(hidden) do
			self:groupAction("hide_group", name)
		end
	end)
end

-- greyed while it has nothing to do
local function enableButton(path, enabled, view)
	getUI(path..":button").frozen = not enabled
	getUI(path..":"..(view or "text")).alpha = enabled and 255 or 96
end

local function namePath(row)
	return Window..row..":naming:name:eb"
end

-- Add group and Create group: the row of the button turns into a field for the name with a button that takes it and
-- Cancel. refused: the name is back from Ark, and the keyboard stays where it is by now.
function WorldBuilder:openNaming(row, name, refused)
	getUI(Window..row..":rest").active = false
	getUI(Window..row..":naming").active = true
	local field = getUI(namePath(row))
	field.input_string = name
	self.namingOpen = SceneEditor.openId
	self:onNaming(row)
	self.redraw = true
	if not refused then
		setCaptureKeyboard(field)
		field:setSelectionAll()
	end
end

-- false when it was not open
function WorldBuilder:closeNaming(row)
	local naming = getUI(Window..row..":naming")
	if not naming.active then
		return false
	end
	getUI(namePath(row)).input_string = ""
	naming.active = false
	getUI(Window..row..":rest").active = true
	self.redraw = true
	return true
end

function WorldBuilder:onNaming(row)
	enableButton(Window..row..":naming:take", getUI(namePath(row)).input_string:find("%S") ~= nil)
end

function WorldBuilder:takeName(row)
	local name = getUI(namePath(row)).input_string:match("^%s*(.-)%s*$")
	if name ~= "" then
		self[NamingRows[row]](self, name)
	end
end

-- Esc (CWorldBuilder::cancelNaming): the name field with the keyboard closes, or an open one while none has it. typing:
-- the id of the one with it. Returns the row closed.
function WorldBuilder:cancelNaming(typing)
	for row in pairs(NamingRows) do
		if (typing == "" or typing == namePath(row)) and self:closeNaming(row) then
			return row
		end
	end
end

-- the scene list between the row of Add group, when shown, and the buttons under it
function WorldBuilder:placeSceneList()
	local list = getUI(Window.."scene")
	-- the xml's place is the one without the row and the buttons
	self.sceneListPlace = self.sceneListPlace or {y = list.y, h = list.h}
	local row = getUI(Window.."new_group")
	local shift = row.active and row.h + 4 or 0
	list.y = self.sceneListPlace.y - shift
	-- the row and the buttons take from the tree's rows (layoutColumn)
	self.sceneListTaken = shift + (self.actionsHeight or 0)
	list.h = self.sceneListPlace.h - self.sceneListTaken
	self:layoutColumn()
end

-- Ark's _AddGroup with a name creates the group and sends the scene again
function WorldBuilder:addGroup(name)
	self:closeNaming("new_group")
	self:browseArk(SceneEditor.baseUrl.."_AddGroup&scene_id="..SceneEditor.sceneId.."&group_name="..encodeURLParam(name), {adding = name})
end

function WorldBuilder:showCollisions(shown)
	self.collisionsShown = shown
	showWorldBuilderCollisions(shown)
	getUI(Toolbar.."edits:collisions:on").active = shown
end

-- A teleport closed the window (CWorldBuilder::update). A player's, and a player's death, ends the scene's window:
-- Ark's start opens it again and resets the scene (SceneEditor:reset), so the changes not saved are lost, and the
-- reset need not say so again. The team reopens with /builder and keeps the group until Ark's next load of it.
function WorldBuilder:onTeleportClose()
	if worldBuilderAllows("OpenAnywhere") then
		if SceneEditor.HaveUpdate or SceneEditor.PendingSave then
			local group = self:editGroup()
			local key = "uiWbClosedMoved"
			if group and isWorldBuilderGroupStale(group) then
				-- a waiting save keeps its data for Save again
				key = SceneEditor.PendingSave and "uiWbPlaceSaveKept" or unloadedKey("uiWbPlaceUnloaded")
			end
			displaySystemInfo(i18n.get(key), "SYS")
		end
		return
	end
	SceneEditor.windowScene = nil
	local left = SceneEditor.PendingSave and "uiWbSaveUnconfirmedLeft" or (SceneEditor.HaveUpdate and "uiWbClosedLeft" or "uiWbClosedEnded")
	displaySystemInfo(i18n.get(left), "SYS")
	dropWindowWork()
end

-- an unload or a far teleport cancelled a running drag (CWorldBuilder::clearShapes): it was a change too, also when
-- it was the first one
function WorldBuilder:onDragLost()
	SceneEditor.HaveUpdate = true
end

-- Ark's spawns wait while this is true, as they would replace the scene's shapes (mSceneEditor.php spawnLua). Changes
-- and a pending save end with the reset of Ark's _Exit; a conflict and a drag count while the scene is open in the
-- editor, a player's only in Ark's window (a teleport or death ends it, onTeleportClose). A waiting conflict holds
-- nothing, as it needs no shape until its group's next edit load; leaving the scene asks for it (hasWaitingConflicts).
-- conflicts: the list of getWorldBuilderConflicts when the caller has read it; without it the scene is read first, as
-- Ark's spawn asks this also while a reply replaced the group's table and the builder is closed.
function WorldBuilder:hasUnsavedWork(conflicts)
	if SceneEditor.HaveUpdate or SceneEditor.PendingSave then
		return true
	end
	if SceneEditor.openId == nil or not (worldBuilderAllows("OpenAnywhere") or SceneEditor:isWindowScene()) then
		return false
	end
	-- the first drag tells Lua only on its release
	if isWorldBuilderDragging() then
		return true
	end
	if self:hasTypedValue() then
		return true
	end
	if conflicts == nil then
		readWorldBuilderScene()
		conflicts = getWorldBuilderConflicts()
	end
	for _, conflict in ipairs(conflicts) do
		if not conflict.waiting and isShownConflict(conflict) and SceneEditor.Groups[conflict.group] then
			return true
		end
	end
	return false
end

-- a conflict of the scene that waits for its group's next edit load, which another scene or a closed window ends
function WorldBuilder:hasWaitingConflicts()
	for _, conflict in ipairs(getWorldBuilderConflicts()) do
		if conflict.waiting and isShownConflict(conflict) then
			return true
		end
	end
	return false
end

-- changes and conflicts no save has settled
function WorldBuilder:hasOpenChanges()
	return self:hasUnsavedWork() or self:hasWaitingConflicts()
end

-- a link typed that Ark has not stored, of a shape that is still there; a hidden group's shapes are not loaded, and its
-- row is known from the list only
function WorldBuilder:hasNewLink()
	for _, typed in pairs(self.newLinks) do
		local group = SceneEditor.Groups[typed.group]
		if group and (group.props.groupId or SceneEditor.GroupIds[typed.group]) == typed.groupId and
			(not group.props.show or SceneEditor:findShape(typed.group, typed.dbId)) then
			return true
		end
	end
	return false
end

-- what another scene or a reset would end
function WorldBuilder:wouldLoseWork()
	return self:hasOpenChanges() or self:hasNewLink()
end

-- a value typed into a row and not applied yet (applyTyping)
function WorldBuilder:hasTypedValue()
	local part = self.editing or self.leaving
	if part == "links" then
		return self:typedLink() ~= nil
	end
	if part and self.editingTarget == self:typingTarget() then
		local value, _, typed = self:typedValues(part)
		return value ~= nil and typed ~= nil
	end
	return false
end

-- Ark's answer to a save is applied by the character that posted it while the save has not ended
-- (CWorldBuilder::ownsSave); a far TP that sent another character ends it (endCharacterSession)
function WorldBuilder:ownsSave(save)
	if worldBuilderOwnsSave(save.save_id) then
		return true
	end
	debugInfo("World builder: save "..save.save_id.." is not this character's, its answer is not applied")
	return false
end

-- A far TP sent another character than the one playing (CWorldBuilder::switchCharacter): its Ark session ends as Ark's
-- _Exit ends it, without closeWindow, whose close would close a builder the new character opens on its own. Every
-- later answer of the old opening fails its openId test, and one to a spawn asked again Ark's test of SkippedSpawnId.
function WorldBuilder:endCharacterSession()
	SceneEditor:reset(1)
	SceneEditor.windowScene = nil
	SceneEditor.openId = nil
	SceneEditor.SkippedSpawnUrl = nil
	SceneEditor.SkippedSpawnId = nil
	SceneEditor.SpawnRetry = nil
	self.refreshSpawn = nil
	self.newLinks = {}
end

-- Ark's reply to the merge save with that save_id, after its group list (onGroupIds); the reload into edit (editGroup)
-- follows
function WorldBuilder:onSaveMerge(t)
	local save = SceneEditor.PendingSave
	if save == nil or save.save_id ~= t.save_id then
		return
	end
	if not self:ownsSave(save) then
		SceneEditor.PendingSave = nil
		return
	end
	-- no save goes out until the receipt is taken in; one that raises an error keeps the group from saving until the
	-- next opening (SceneEditor:reset)
	SceneEditor.ReceiptGroup = save.group
	SceneEditor.PendingSave = nil
	-- a reply built before the group was deleted and added again, arriving after a list (a spawn's) that named the
	-- new row: its conflicts name rows of the old group. A list that leaves the name out came after the delete
	-- (onGroupIds): the row the save went to is gone, and Ark sends no reload (receiptLua).
	local listed = SceneEditor.GroupIds[save.group]
	if listed ~= save.group_id and (listed or SceneEditor.GroupIdsReply) then
		worldBuilderSavePosted(save.group, save.save_id, nil)
		self:groupReplaced(save.group, listed == nil and "uiWbGroupDeleted" or nil)
		SceneEditor.ReceiptGroup = nil
		return
	end
	local deleted = {}
	for _, row in ipairs(save.deleted) do
		table.insert(deleted, tonumber(row:match("^%d+")))
	end
	-- new shapes placed and removed again before the save have no row; another editor's save may have taken their ids
	local unposted = {}
	local group = SceneEditor.Groups[save.group]
	for tmp in pairs(group and group.props.newPoses or {}) do
		if t.ids["new:"..tmp] == nil then
			table.insert(unposted, tmp)
		end
	end
	-- before Ark's reload of the group in the same reply, while the shapes stand as they were posted; under the client's
	-- name of the group, which its tables and the reload use. The conflicts take the player's version as the click took
	-- it and the revision and row Ark stored, which the group's next edit load is checked against.
	worldBuilderSaveMerged({group = save.group, ids = t.ids, conflicts = t.conflicts, gone = t.gone}, deleted, unposted, save.states,
		t.rev, save.group_id, save.save_id)
	worldBuilderSavePosted(save.group, save.save_id, nil)
	self.mergeRow = {scene = tonumber(save.scene), group = save.group, id = save.group_id}
	-- the fingerprints the edits were made on, before the reload's editGroup drops them (onGroupRevs); a loaded row whose
	-- db_id Ark gives a new shape was removed since, and worldBuilderSaveMerged dropped its edits before the new shape
	-- took the db_id
	-- The new shapes go by their temporary id until the builder's next read rewrites it (mergeReloaded), which may come
	-- before or after onGroupRevs: a lapse names both ids
	local given, newIds = {}, {}
	for tmp, db_id in pairs(t.ids) do
		given[db_id] = true
		table.insert(newIds, db_id)
		table.insert(newIds, tonumber(tmp:sub(5)))
	end
	-- the conflicts and gone rows lapsed with this reply (worldBuilderSaveMerged); a lapse would take the conflicts
	-- listed for Keep mine
	local kept = {}
	for _, db_id in ipairs(t.conflicts) do
		kept[db_id] = true
	end
	for _, db_id in ipairs(t.gone) do
		kept[db_id] = true
	end
	local fps = {}
	for db_id, entry in pairs(SceneEditor.LoadedShapes[save.group] or {}) do
		if not given[db_id] and not kept[db_id] then
			fps[db_id] = entry.fp
		end
	end
	-- the rows the group's load skipped are known too: one removed before the reload is gone like a loaded one
	self.savedRevs[t.group] = {id = save.group_id, rev = t.rev, posted = save.posted, newIds = newIds, fps = fps,
		skipped = group and group.props.skipped or {}}
	-- A receipt without Ark's reload (the group deleted since the save was stored, or the access lost) leaves the
	-- group with the ids and fingerprints the save had: another save from it would post the new shapes again.
	-- Ark's editGroup in the same reply clears this. What the save posted is Ark's now, so Cancel and Discard have
	-- nothing to ask about (unsavedGroups).
	self.editGroupGone = save.group
	self.saveReceived = save.group
	-- a change of a shape someone else changed or deleted meanwhile is not: the question's Save keeps the builder open
	-- (closeSaved)
	save.stored = #t.gone == 0 and #t.conflicts == 0
	self.lastStored = save.stored
	-- the scene panel lists the conflicts with Keep mine and Take theirs
	if #t.conflicts > 0 or #t.gone > 0 then
		message("uiWbSaveConflicts")
	end
	SceneEditor.ReceiptGroup = nil
end

-- the text of each code of Ark's refusal; GONE_GROUP and SAVE_TOO_LARGE have their own (refusalText, saveTooLarge)
local RefusalKeys = {INCOMPLETE = "uiWbSaveIncomplete", ACCESS = "uiWbSaveAccess", INVALID = "uiWbSaveInvalid", LOCKED = "uiWbSaveLocked"}

-- Outside the window scene there is no Reload scene (reloadScene) to advise
local function refusalText(code)
	if code == "GONE_GROUP" then
		return T(SceneEditor:isWindowScene() and "uiWbSaveGroupGone" or "uiWbSaveGroupGoneArk")
	elseif RefusalKeys[code] then
		return T(RefusalKeys[code])
	end
	-- a function, as a "%" in the code would be taken by a replacement string
	return (T("uiWbSaveRefusedCode"):gsub("%%code", function() return tostring(code) end))
end

-- The message of each code shows at once; Ark's get_html, where it follows, replaces it. LOCKED stored nothing, or
-- answers a stored save whose receipt Ark could not read, and the same save may be sent again; so may one refused with
-- ACCESS (off the island, a right lost), whose changes would be lost with it, and one cut on its way (INCOMPLETE) that
-- Ark may have stored before. One refused as INVALID never goes through: it ends, so the changes stay to be put right;
-- after GONE_GROUP they have nowhere to go but Discard. Ark's group and text are not needed: the save waiting here has
-- its group, and the texts are translated by the code.
function WorldBuilder:onSaveRefused(save_id, group, code, text)
	local save = SceneEditor.PendingSave
	if save == nil or save.save_id ~= save_id then
		return
	end
	if not self:ownsSave(save) then
		SceneEditor.PendingSave = nil
		return
	end
	-- the end of the scene panel's browse is no lost reply
	save.answered = true
	if code == "SAVE_TOO_LARGE" then
		self:arkStatus(self:saveTooLarge(save))
		return
	end
	if code == "GONE_GROUP" then
		self.editGroupGone = save.group
	elseif code == "LOCKED" then
		save.unconfirmedOnce = true
	end
	if code == "ACCESS" or code == "LOCKED" or (code == "INCOMPLETE" and save.unconfirmedOnce) then
		-- a Save again asked after this posts also once the window ended (sendPendingSave)
		save.out = nil
	else
		worldBuilderSavePosted(save.group, save.save_id, nil)
		SceneEditor.PendingSave = nil
	end
	self:arkStatus(refusalText(code))
end

-- The save's post ended with no reply naming the save (lost, error page): the post stays to send again. Returns the
-- text for the panel, as onArkPage.
function WorldBuilder:onSaveUnconfirmed()
	local save = SceneEditor.PendingSave
	if save.answered then
		save.answered = nil
		return
	end
	-- a Save again asked after this posts also once the window ended (sendPendingSave)
	save.out = nil
	local page = getUI(SceneEditor.HtmlId).html
	-- a body over the front's limit never reaches Ark: the front answers with its own page titled 413, and NeL's page
	-- for an error answer without a body names the code (CGroupHTML::htmlDownloadFinished)
	local title = page:match("<title>%s*(.-)%s*</title>") or ""
	if title:find("^413") or (title == "ERROR" and page:find("HTTP code '413'", 1, true)) then
		return self:saveTooLarge(save)
	end
	save.unconfirmedOnce = true
	-- an error page's text says why
	local text = pageText(page)
	return T("uiWbSaveUnconfirmed")..(text and " "..text or "")
end

-- The line of a save kept as too large (saveTooLarge); outside the window scene an unsure one has Drop, not Reload
local function tooLargeText(save)
	if save.tooLarge == "kept" then
		return T("uiWbSaveTooLargeKept")
	elseif SceneEditor:isWindowScene() then
		return T("uiWbSaveTooLargeUnsure")
	end
	return T("uiWbSaveTooLargeUnsureArk").." "..T("uiWbDropSaveAdvice")
end

-- Ark could not take the save for its size (SAVE_TOO_LARGE, the front's 413); returns the text. After a send of it that
-- ended unconfirmed Ark may have stored that one: the save stays with its save_id, as a fresh one could store its new
-- shapes twice, and only Reload or Drop end it. Otherwise Ark stored nothing and the changes stay to save; the save
-- itself is kept, with Drop as its way out, only where its rows are nowhere else: the group unloaded, gone, with lost
-- instances, or rows that cannot be compared (mergeRows).
function WorldBuilder:saveTooLarge(save)
	local group = SceneEditor.Groups[save.group]
	if save.unconfirmedOnce then
		save.tooLarge = "unsure"
	elseif group == nil or isWorldBuilderGroupStale(save.group) or group.props.lost or
		SceneEditor:mergeRows(save.group) == nil then
		save.tooLarge = "kept"
	end
	if save.tooLarge then
		save.out = nil
		return tooLargeText(save)
	end
	worldBuilderSavePosted(save.group, save.save_id, nil)
	SceneEditor.PendingSave = nil
	return T("uiWbSaveTooLarge")
end

-- Drop of a save Ark could not take for its size, asked as Cancel asks. Ark may hold rows of an unsure one, which the
-- next save would post again under a fresh save_id, so the group saves again only from Ark's rows: it stays blocked
-- (DropBlocked) until Ark's edit load of it replaces its table, and loads at once inside the window scene, at the next
-- opening outside it, where Ark loads no group into edit.
function WorldBuilder:dropSave()
	local save = SceneEditor.PendingSave
	if save == nil or not save.tooLarge then
		return
	end
	self:confirmDiscard({save.group}, function()
		if SceneEditor.PendingSave ~= save then
			return
		end
		if self:ownsSave(save) then
			-- Ark may hold the rows of an unsure save: its poses decide the group's next table in edit
			if save.tooLarge == "unsure" then
				worldBuilderSaveDropped(save.save_id)
			else
				worldBuilderSavePosted(save.group, save.save_id, nil)
			end
		end
		SceneEditor.PendingSave = nil
		SceneEditor.DropBlocked = save.group
		if SceneEditor:isWindowScene() and tonumber(save.scene) == tonumber(SceneEditor.sceneId) then
			self:groupAction("edit_group", save.group)
		else
			debugInfo("World builder: a dropped save leaves its group unsaveable until the scene opens again")
		end
		self.redraw = true
	end)
end

-- the frame of the next step's button fades and comes back, and stays bright under the pointer
function WorldBuilder:pulseStep()
	local path = StepButtons[self.step]
	if not path then
		return
	end
	local alpha = 255
	if not inside(getUI(path), getMousePos()) then
		alpha = math.floor(160 + 95 * math.cos(nltime.getLocalTime() % StepPulse * 2 * math.pi / StepPulse))
	end
	for _, side in ipairs({"t", "b", "l", "r"}) do
		getUI(path..":on:"..side).alpha = alpha
	end
end

function WorldBuilder:onDraw()
	-- a new screen size gives the columns another room and may fold the team tools
	if getUI("ui:interface:world_builder").h_real ~= self.columnHeight then
		self:applyLayout()
		self:showTeamTools()
	end
	-- after the check above: the toolbar's layout would note the new height first and skip the fold
	self:wrapToolbar()
	self:followDrag()
	self:applyLeftRow()
	self:refreshMarked()
	if self.userFiles and self.userFiles.rescan then
		self:rescanUserFolder()
	end
	if self.widthChanged then
		self.widthChanged = nil
		self:showPalette()
		self.redraw = true
	end
	if (self.step == "open" or self.step == "ark") and self:isArkShown() ~= (self.step == "ark") then
		self.redraw = true
	end
	if self.redraw and getUI(Window.."scene").h_real > 0 then
		self.redraw = nil
		self:refresh()
	end
	self:pulseStep()
	if self.copiedTime and nltime.getLocalTime() - self.copiedTime > CopiedTime then
		self.copiedTime = nil
		self:showCopied(false)
	end
	if self.infoFrames > 0 then
		self.infoFrames = self.infoFrames - 1
		local height = getUI(Properties.."info:list:text_list:GLA").h_real
		if height ~= self.infoHeight then
			self.infoHeight = height
			self.infoFrames = InfoLayoutFrames
			self:layoutProperties()
		end
		-- refresh scrolled to the picked row before the rows had their places
		if self.infoFrames == 0 and self.pickScroll then
			self.pickScroll = false
			getUI(Window.."scene"):browse("#wbsel")
		end
	end
end

-- The row a waiting save went to is gone (deleted, or added again under its name): whatever Ark did with it, no table of
-- that row comes again, and a waiting save would keep the group from saving
local function groupSaveGone(name)
	local save = SceneEditor.PendingSave
	if save and save.group == name then
		if WorldBuilder:ownsSave(save) then
			worldBuilderSavePosted(name, save.save_id, nil)
		end
		SceneEditor.PendingSave = nil
	end
end

-- Ark's deletion of a scene, after its reset: the conflicts of its groups have no row left to go to
function WorldBuilder:sceneDeleted(scene_id)
	worldBuilderDropConflicts(tostring(tonumber(scene_id)))
	self.redraw = true
end

-- Ark's list of the scene's groups with their rows, before the rows of a reply. Rows only grow, so an entry below
-- the one known is of an older reply (a spawn's is bound to the scene, not to the opening) and is kept as known. A
-- group whose loaded shapes are of a lower row was deleted and added again under its name. reply: Ark's id of the
-- answer (keepRows); a list older than the one held, as a spawn after a teleport or a parked one can come, is dropped,
-- while the two lists of one answer share it.
function WorldBuilder:onGroupIds(scene_id, ids, reply)
	if tonumber(scene_id) ~= tonumber(SceneEditor.sceneId) then
		return
	end
	-- a list read before the one held, or before this opening, names groups as they were then
	if SceneEditor:isOlderReply(reply, SceneEditor.GroupIdsReply) or SceneEditor:isLateReply(reply) then
		SceneEditor:noteReply(reply, false)
		return
	end
	SceneEditor:noteReply(reply, true)
	local known = SceneEditor.GroupIds
	-- an answer may bring its list twice
	if self.adding and reply ~= SceneEditor.GroupIdsReply then
		self.adding.known = known
	end
	SceneEditor.GroupIdsReply = reply
	SceneEditor.GroupIds = {}
	for name, id in pairs(ids) do
		local group = SceneEditor.Groups[name]
		SceneEditor.GroupIds[name] = math.max(id, known[name] or 0, group and group.props.groupId or 0)
	end
	-- a group whose rows came in a newer answer (a Show of the group added again) was added after this list was read
	local replies = SceneEditor.RowReplies[tonumber(scene_id)] or {}
	for name, id in pairs(known) do
		if ids[name] == nil and SceneEditor.Groups[name] and SceneEditor:isOlderReply(reply, replies[name]) then
			SceneEditor.GroupIds[name] = id
		end
	end
	-- a group an earlier list named and this whole list does not was deleted on Ark: a shown or hidden one goes, the
	-- group in edit keeps its shapes for Discard
	for name in pairs(known) do
		local group = SceneEditor.Groups[name]
		if group and SceneEditor.GroupIds[name] == nil then
			if group.props.edit then
				self:groupReplaced(name, "uiWbGroupDeleted")
			else
				groupSaveGone(name)
				SceneEditor:removeGroup(name, true)
				-- a Show asked for it has no answer to end it: a group added again under the name is not shown unasked
				self.showAsked[name] = nil
			end
		end
	end
	-- a conflict of a group gone from Ark has no row to wait for, also when a reset left the group without a table
	for _, conflict in ipairs(getWorldBuilderConflicts()) do
		if isShownConflict(conflict) and SceneEditor.GroupIds[conflict.group] == nil then
			worldBuilderDropConflicts(conflict.scene, conflict.group)
		end
	end
	-- once per new row: a group in edit kept as gone would lapse again with every later list
	for name, id in pairs(SceneEditor.GroupIds) do
		local group = SceneEditor.Groups[name]
		if group and group.props.groupId and group.props.groupId < id and (id ~= known[name] or self.editGroupGone ~= name) then
			self:groupReplaced(name)
		end
	end
	worldBuilderGroupsListed(tostring(SceneEditor.sceneId), SceneEditor.GroupIds)
	self:dropGroupColors()
	-- the panel offers Remove by these names; an answer without rows, as a spawn of a scene left empty, draws nothing
	-- else. Once, in the next frame (onDraw), after the rows of the same answer.
	self.redraw = true
end

-- What was loaded of a group Ark deleted and added again under its name goes: a shown group loads the new one, the
-- group in edit keeps its shapes for Discard, as its edits, undo and conflicts name rows of the old one. A group
-- GONE_GROUP marked gone lapsed nothing yet, so the lapse runs for it too. key: the message for the group in edit, a
-- group deleted and not added again (onGroupIds) has its own, which also says what became of its conflicts.
function WorldBuilder:groupReplaced(name, key)
	local group = SceneEditor.Groups[name]
	self.savedRevs[name] = nil
	groupSaveGone(name)
	if group and not group.props.edit then
		self:showGroupAgain(name)
		return
	end
	-- also when the group's change was told already (a receipt without reload marks it gone)
	if self:lapseRows(name) and key == nil then
		message("uiWbConflictLapsed")
	end
	if group and self.editGroupGone ~= name then
		self.editGroupGone = name
		message(key or "uiWbGroupChanged")
	end
end

-- Someone else wrote these rows of the group, or the whole group without a list: their edits and conflicts lapse
-- (worldBuilderEditsLapsed). Returns whether a conflict lapsed and whether a row without one did, for the lines that
-- tell the player.
function WorldBuilder:lapseRows(group, rows)
	local conflicted = {}
	for _, conflict in ipairs(getWorldBuilderConflicts()) do
		if conflict.group == group and isShownConflict(conflict) then
			conflicted[conflict.db_id] = true
		end
	end
	if rows == nil then
		worldBuilderEditsLapsed(group)
		return next(conflicted) ~= nil, false
	end
	local conflict, other = false, false
	for _, db_id in ipairs(rows) do
		if conflicted[db_id] then
			conflict = true
		else
			other = true
		end
	end
	worldBuilderEditsLapsed(group, rows)
	return conflict, other
end

-- a shape's row in Ark: a group added again under its name has another
local function linkKey(groupId, dbId)
	return string.format("%d;%d", groupId or 0, dbId)
end

-- the link of a row of Ark's, for its shape
local function takeLink(group, dbId, context, url)
	-- a stored row only: in the group in edit a shape placed after a reload that dropped dbId can have taken its number.
	-- A row that no longer loads (a negative id) has no setup to take the link.
	local edit = SceneEditor.Groups[group].props.edit
	local loaded = SceneEditor.LoadedShapes[group]
	local _, id = SceneEditor:findShape(group, dbId)
	if id and id >= 0 and (not edit or loaded and loaded[dbId]) then
		local setup = SceneEditor.Shapes[id].setup
		setup.context = context
		setup.url = url
		-- another interface can have the shape's slot since (SceneEditor:deleteShape)
		if SceneEditor.Shapes[id].stamp == getShapeStamp(id) then
			setupShape(id, {context = context, url = url})
		end
	end
end

-- The rows of a load Ark read before it stored a link have the one before; reply: the load's
function WorldBuilder:restoreLinks(group, groupId, reply)
	local links = self.storedLinks[groupId] or {}
	for dbId, link in pairs(links) do
		if SceneEditor:isOlderReply(reply, link.reply) then
			takeLink(group, dbId, link.context, link.url)
		else
			links[dbId] = nil
		end
	end
	-- a link whose answer did not come was stored all the same when Ark's row has it; with one on its way the answer tells
	local asked = self.request and self.request.kind == "link" and self.request.open == SceneEditor.openId
	for key, typed in pairs(self.newLinks) do
		if typed.sent and not asked and typed.group == group and typed.groupId == groupId then
			local _, id = SceneEditor:findShape(group, typed.dbId)
			local setup = id and SceneEditor.Shapes[id].setup
			if setup and typed.context == (setup.context or "") and typed.url == (setup.url or "") then
				self.newLinks[key] = nil
			end
		end
	end
end

-- Ark's revision of a group (md5 of its stored content) and its row, after the rows of each load; unreadable: the
-- groups whose content Ark could not read; reply: Ark's id of the answer (SceneEditor:isOlderReply)
function WorldBuilder:onGroupRevs(scene_id, revs, ids, unreadable, reply)
	if tonumber(scene_id) ~= tonumber(SceneEditor.sceneId) then
		return
	end
	local replies = SceneEditor.RowReplies[tonumber(scene_id)] or {}
	for group, rev in pairs(revs) do
		local props = SceneEditor.Groups[group] and SceneEditor.Groups[group].props
		-- the rows of a group added again after the list held dropped its name (a Show of it) name its row
		if SceneEditor.GroupIds[group] == nil and replies[group] and SceneEditor:isOlderReply(SceneEditor.GroupIdsReply, replies[group]) then
			SceneEditor.GroupIds[group] = ids[group]
		end
		-- a reply older than the last list: its rows are of the group deleted since. A group in edit took no rows
		-- from a shown-only reply, so such a reply says nothing about it.
		local late = props and (props.revLoad or not props.edit) and ids[group] < (SceneEditor.GroupIds[group] or 0)
		-- a merge's conflicts stay through the next load of its group (CWorldBuilder::mergeReloaded); a receipt without
		-- Ark's reload leaves that to a later load, maybe of a group added again since, where Keep mine would write
		local merged = self.mergeRow
		if merged and merged.group == group and not late then
			self.mergeRow = nil
			-- silent unless a conflict goes with the row
			if (merged.scene ~= tonumber(scene_id) or merged.id ~= ids[group]) and self:lapseRows(group) then
				message("uiWbConflictLapsed")
			end
		end
		-- Ark's edit load of the group, which decides its waiting conflicts below, once its row is known
		local revLoad = props and props.revLoad and not late
		local loaded, skipped
		-- a conflict and the edits of rows without one may lapse in the same load: each tells its own line
		local conflictLapsed, changed = false, false
		if late then
			props.revLoad = nil
			self:groupReplaced(group)
		elseif revLoad then
			loaded = SceneEditor.LoadedShapes[group] or {}
			-- a row the load skipped is Ark's still (SceneEditor:rowSkipped)
			skipped = props.skipped or {}
			-- the reload after a save: the edits of a row not posted lapse when someone else wrote it before the reload;
			-- those of the rows posted and of the new shapes only when the group's rev is not the save's, as someone
			-- wrote in between and the client cannot tell which rows (the save's deletions lapsed with its reply)
			local saved = self.savedRevs[group]
			self.savedRevs[group] = nil
			-- a save of the row deleted since (a Show of the new one came without a list) says nothing about these rows
			if saved and saved.id == ids[group] then
				local written = saved.rev ~= rev
				local lapsed = {}
				for db_id, fp in pairs(saved.fps) do
					if (saved.posted[db_id] and written) or
						(not saved.posted[db_id] and not skipped[db_id] and (loaded[db_id] == nil or loaded[db_id].fp ~= fp)) then
						table.insert(lapsed, db_id)
					end
				end
				if written then
					for _, db_id in ipairs(saved.newIds) do
						table.insert(lapsed, db_id)
					end
				end
				if #lapsed > 0 then
					conflictLapsed, changed = self:lapseRows(group, lapsed)
				end
				-- the save's own reload tells which rows Ark no longer stores, the skipped ones being Ark's still: links to
				-- the others go, up to the highest number the save knew, as rows saved since or placed later are higher
				-- (Ark gives none twice). An empty list is also what Ark sends for content it cannot read, so it tells only
				-- with the save's rev (Ark's rev hashes the content stored), or where Ark names the groups it could not
				-- read (unreadable).
				if next(loaded) ~= nil or next(skipped) ~= nil or not written or not unreadable[group] then
					local rows, upTo = {}, SceneEditor:highestId({loaded, skipped, saved.fps, saved.posted, saved.skipped})
					for _, stored in ipairs({loaded, skipped}) do
						for db_id in pairs(stored) do
							table.insert(rows, db_id)
						end
					end
					for _, db_id in ipairs(saved.newIds) do
						upTo = math.max(upTo, db_id)
					end
					worldBuilderRowsStored(tostring(SceneEditor.sceneId), group, rows, upTo)
				end
			end
			-- whether the edits were checked against the save's base, for the merge's reload in C++, which drops the
			-- group's steps without that check (CWorldBuilder::mergeReloaded); before any read below
			props.editsChecked = saved ~= nil and saved.id == ids[group]
			-- a conflict on a row that did not load: the next new shape takes the highest loaded id + 1
			-- (WorldBuilder:newRecord), which may be its db_id, and Keep mine would move that shape
			local missing = {}
			for _, conflict in ipairs(getWorldBuilderConflicts()) do
				if conflict.group == group and loaded[conflict.db_id] == nil and not skipped[conflict.db_id] then
					table.insert(missing, conflict.db_id)
				end
			end
			if #missing > 0 and self:lapseRows(group, missing) then
				conflictLapsed = true
			end
		end
		-- the row the loaded shapes came from, which a merge save, a link and the builder's links name; a shown-only
		-- refresh of the group in edit skips its rows (SceneEditor:addFromDb)
		if props and not late and (props.revLoad or not props.edit) and props.groupId ~= ids[group] then
			props.groupId = ids[group]
			SceneEditor:changed()
			-- a load of a newer row than the last list named (a Show without a list) is the row Ark has now, so a late
			-- reply about the older one does not reach it; a name the list dropped stays dropped
			local listed = SceneEditor.GroupIds[group]
			if listed and listed < ids[group] then
				SceneEditor.GroupIds[group] = ids[group]
			end
		end
		if props and not late and (props.revLoad or not props.edit) then
			self:restoreLinks(group, ids[group], reply)
		end
		if props then
			props.revLoad = nil
		end
		-- Cancel's own edit load ends the conflicts as it drops the changes; any other decides the waiting ones by this
		-- load's revision, row and fingerprints, after the row is known, so the read finds the links' rows
		if revLoad and self.cancelling == group then
			worldBuilderDropConflicts(tostring(SceneEditor.sceneId), group)
		elseif revLoad and self:groupConflicts(group) ~= "" then
			local fps = {}
			for db_id, entry in pairs(loaded) do
				fps[db_id] = entry.fp
			end
			if worldBuilderDecideConflicts(group, rev, ids[group], fps, skipped) then
				conflictLapsed = true
			end
		end
		if conflictLapsed then
			message("uiWbConflictLapsed")
		end
		if changed then
			message("uiWbGroupChanged")
		end
	end
	-- Ark's start sends the groups after openWindow, with no get_html of its own. A reply sends a rev line per group:
	-- the window is drawn once for all of them, in the next frame (onDraw).
	if SceneEditor:isWindowScene() then
		self.arkAnswered = true
		self.redraw = true
	end
end

-- the group's rows leave the edit, hidden until Ark's rows of it come
function WorldBuilder:leaveGroupEdit(group)
	SceneEditor:removeGroup(group, true)
	SceneEditor:addGroup(group, 0, false, false)
end

-- Ark's show_group loads a hidden group's rows as shown ones, in a page of its own (ark_refresh). refresh: the Show
-- of refreshMarked, which goes only while its mark waits, as fresh rows or a Hide or Edit of the group end it. Ark calls
-- it too, with the group alone, after the receipt of a save sent again from off the island.
function WorldBuilder:showGroupAgain(group, refresh)
	self:leaveGroupEdit(group)
	self.showAsked[group] = true
	local url = SceneEditor.baseUrl.."_SaveShapes&show_group="..encodeURLParam(group)
	self:queueBrowse({page = SceneEditor.RefreshId, show = group, send = function()
		if refresh then
			local shapes = SceneEditor.Groups[group]
			if self.refreshGroups[group] ~= "queued" or shapes == nil or shapes.props.show or shapes.props.edit then
				if self.refreshGroups[group] == "queued" then
					self.refreshGroups[group] = nil
				end
				return false
			end
			self.refreshGroups[group] = nil
		end
		self.refreshShowing = group
		self.refreshSpawn = nil
		SceneEditor:postTo(SceneEditor.RefreshId, url)
		return true
	end})
end

-- keepRows refused the rows of an older answer for a group that needs them: unless a Hide or Edit of it is asked, its
-- Show is asked again from the next draw or page end, outside the browse queue's sending
function WorldBuilder:markRefresh(group)
	if not self.hideAsked[group] then
		self.refreshGroups[group] = true
	end
end

-- the groups of a mark, taken before any is sent: a request may end a page at once (sendQueuedBrowses), whose end
-- changes the marks
local NoGroups = {}
local function markedGroups(marks, mark)
	-- runs every frame (onDraw): nothing marked makes no table
	local groups
	for group, value in pairs(marks) do
		if value == mark then
			groups = groups or {}
			table.insert(groups, group)
		end
	end
	return groups or NoGroups
end

function WorldBuilder:refreshMarked()
	-- a spawn whose page was cut, while it is still the one in the slot (onRefreshPage)
	local retry = SceneEditor.SpawnRetry
	if retry and not arkBusy() then
		if retry.url == SceneEditor.SkippedSpawnUrl and spawnMayGo(retry.open) then
			self:runSkippedSpawn(true)
		else
			SceneEditor.SpawnRetry = nil
		end
	end
	-- the Hides overtaken (onArkPage), unless asked or ended meanwhile
	for _, group in ipairs(markedGroups(self.hideAsked, "again")) do
		if self.hideAsked[group] == "again" then
			local shapes = SceneEditor.Groups[group]
			if shapes and shapes.props.show and not shapes.props.edit then
				self:groupAction("hide_group", group)
			else
				self.hideAsked[group] = nil
			end
		end
	end
	-- the group of an Add group goes into edit as with its Edit, unless another one is or work would be lost
	local added = self.added
	self.added = nil
	if added and added.name and added.open == SceneEditor.openId and getUI("ui:interface:world_builder").active and SceneEditor:isWindowScene() and
		self:editGroup() == nil and not SceneEditor.ReloadAsked and SceneEditor.Groups[added.name] and not self:hasOpenChanges() then
		self:groupAction("edit_group", added.name)
	end
	for _, group in ipairs(markedGroups(self.refreshGroups, true)) do
		if self.refreshGroups[group] == true then
			local shapes = SceneEditor.Groups[group]
			if shapes and not shapes.props.edit then
				self.refreshGroups[group] = "queued"
				self:showGroupAgain(group, true)
			else
				-- gone, or in edit by Ark's reload: nothing to show again
				self.refreshGroups[group] = nil
			end
		end
	end
end

-- The group in edit was deleted on Ark: its unsaved changes have nowhere to go. A group Ark listed again under the
-- name with another row stays listed, hidden, for Show and Edit; Ark's GONE_GROUP to a save comes without a list.
function WorldBuilder:discardGroup()
	local group = self.editGroupGone
	local row = SceneEditor.Groups[group] and SceneEditor.Groups[group].props.groupId
	self.editGroupGone = nil
	self.saveReceived = nil
	self.savedRevs[group] = nil
	groupSaveGone(group)
	-- the removal alone would leave them waiting for a load of the group (CWorldBuilder::readSceneEditor)
	worldBuilderDropConflicts(tostring(SceneEditor.sceneId), group)
	SceneEditor:removeGroup(group, true)
	if SceneEditor.GroupIds[group] and SceneEditor.GroupIds[group] ~= row then
		SceneEditor:addGroup(group, 0, false, false)
	end
	SceneEditor:get_html("")
end

-- Ark's url of the scene editor with a nonce, which Ark carries through the links and forms of the window. The url of
-- the scene's opening only while one is active: a character switch keeps it (endCharacterSession). Otherwise the scene
-- editor of the shard's web server; the WebIG home is the live portal on every shard (guild.xml).
function WorldBuilder:openArk()
	local webig = "ui:interface:webig:content:html"
	local url = SceneEditor.openId and SceneEditor.baseUrl
	if not url then
		-- the configured text: the client puts https:// before a domain without a scheme too (client_cfg.cpp)
		local domain = getClientCfg("WebIgMainDomain")
		if domain == "" then
			message("uiWbNoArkAddress")
			return
		end
		if not (domain:find("^http://") or domain:find("^https://")) then
			domain = "https://"..domain
		end
		url = domain..ArkSceneEditorPath
	end
	self.arkPages[webig] = nil
	self.arkPageRanAt[webig] = nil
	-- both addresses end with Ark's class; the web API takes the class and the page only (actionPage.php call)
	runAH(nil, "browse", "name="..webig.."|url="..url.."_Main&wbnonce="..self:newNonce("webig"))
	getUI("ui:interface:webig").active = true
	getUI("ui:interface:webig").opened = true
end

function WorldBuilder:isArkShown()
	local window = getUI("ui:interface:webig")
	return window.active and window.opened and getUI("ui:interface:webig:content:html").url:find(ArkPath, 1, true) ~= nil
end

------------------------------------------------------------------------------------------------------------
-- tree rows: links pass the row index, the row holds the object. A value typed for the selection goes in before a
-- row selects another or hides one, which leaves the selection too (WorldBuilder:applyTyping). A selection with Ctrl
-- or Shift adds.

-- the tree stays where it is while it is drawn for the click (refresh)
local function clickedTree(self, action)
	self:applyTyping()
	self.treeClick = true
	action()
	self.treeClick = false
end

local function clickTree(self, i, action)
	local object = self.objects[i]
	if object then
		clickedTree(self, function()
			action(object)
		end)
	end
end

-- a click on the row of an object; a shape of a group only shown is no selection (shownRows)
function WorldBuilder:selectObject(i)
	clickTree(self, i, function(object)
		if object.shown then
			-- another shape may have the slot since the list was drawn
			viewWorldBuilderShape(isLoaded(object.shape_id) and object.shape_id or -1)
			return
		end
		selectWorldBuilderObject(object.type, object.group, object.place.x, object.place.y, object.place.z, object.index, isCtrlDown() or isShiftDown())
	end)
end

function WorldBuilder:setObjectVisible(i, visible)
	clickTree(self, i, function(object)
		if visible then
			self:showObject(object)
		else
			setWorldBuilderObjectVisible(object.type, object.group, object.place.x, object.place.y, object.place.z, object.index, false)
		end
	end)
end

function WorldBuilder:setLayerVisible(i, visible)
	clickTree(self, i, function(object)
		setWorldBuilderGroupVisible(object.type, object.group, visible)
	end)
end

function WorldBuilder:selectLayer(i)
	clickTree(self, i, function(object)
		selectWorldBuilderGroup(object.type, object.group, isCtrlDown() or isShiftDown())
	end)
end

-- The row of the scene list at x, y, as its cell names it (treeRow): "object" with its place in objects, or a head's kind
-- and place (headRow). Nothing where none is.
local function sceneRowAt(x, y)
	local list = Window.."scene"
	if inside(getUI(list), x, y) then
		local cells = getUI(list..":text_list:GLA:TABLE0")
		for k = 0, cells:getNumGroups() - 1 do
			local cell = cells:getGroup(k)
			if inside(cell, x, y) then
				local kind, i = cell.id:match(":(%a+)_(%d+)$")
				return kind, tonumber(i)
			end
		end
	end
end

-- The right click on the scene panel. Over an object's row the menu of the 3D scene opens for the selection, which the
-- object becomes unless it is in it, and over a group's head one for the group; what is hidden can only be shown. Beside
-- the rows nothing happens. The interface may send one click twice, the second one only where the first opened no menu.
function WorldBuilder:sceneMenu()
	-- under a left button still down (followDrag)
	if self.pressed then
		return
	end
	local kind, i = sceneRowAt(getMousePos())
	if kind == nil then
		return
	end
	self:disarmPlacing()
	if kind ~= "object" then
		self:groupMenu(kind, i)
		return
	end
	local object = self.objects[i]
	if object.shown then
		if object.shape_id >= 0 then
			self:selectObject(i)
			self:rowMenu({{"uiWbFocus", function()
				runAH(nil, "world_builder_edit", "focus")
			end}})
		end
		return
	end
	if object.hidden or object.group_hidden then
		self:rowMenu({{"uiWbShow", function()
			self:showObject(object)
		end}})
		return
	end
	local selected
	clickTree(self, i, function()
		selected = selectWorldBuilderMenuObject(object.type, object.group, object.place.x, object.place.y, object.place.z, object.index)
	end)
	if selected then
		self:contextMenu(false, object.type == "pivot")
	end
end

-- the entries {label, action} of a row's menu; an action keeps what the row stood for, as the list may change meanwhile
function WorldBuilder:rowMenu(entries)
	self.rowActions = {}
	local menu = emptyMenu(160)
	for i, entry in ipairs(entries) do
		self.rowActions[i] = entry[2]
		menu:addLine(i18n.get(entry[1]), "lua", "WorldBuilder.rowActions["..i.."]()", "wb_row_"..i)
	end
	launchContextMenuInGame("ui:interface:world_builder_menu")
end

-- a hidden object or builder group again, with the layers hidden as a whole that it has objects in
function WorldBuilder:showObject(object)
	local layers = {}
	for _, other in ipairs(self.objects) do
		if other.group_hidden and (objectKey(other) == objectKey(object) or object.type == "pivot" and other.builder_group == object.group) then
			layers[layerKey(other)] = other
		end
	end
	clickedTree(self, function()
		setWorldBuilderObjectVisible(object.type, object.group, object.place.x, object.place.y, object.place.z, object.index, true)
		for _, layer in pairs(layers) do
			setWorldBuilderGroupVisible(layer.type, layer.group, true)
		end
	end)
end

-- The menu of a group's head (headRow). A group Ark only shows has no layer, and Ark hides and shows it (groupActions).
function WorldBuilder:groupMenu(kind, i)
	local layerType = kind == "ark" and "scene" or "decor"
	local name = kind == "ark" and self.arkGroups[i] or self.objects[i].group
	local group = kind == "ark" and SceneEditor.Groups[name]
	local layer = self:layers()[layerType.."|"..name]
	local selectable = layer and layer.loaded and not layer.hidden
	local entries = {}
	local function offer(label, action)
		table.insert(entries, {label, function()
			clickedTree(self, action)
		end})
	end
	if selectable then
		offer("uiWbSelectGroup", function()
			selectWorldBuilderGroup(layerType, name, false)
		end)
	end
	if selectable or not layer and group.props.show and next(group.props.slots) then
		offer("uiWbFocus", function()
			local ids = {}
			for _, k in pairs(group and group.props.slots or {}) do
				if isLoaded(group[k]) then
					table.insert(ids, group[k])
				end
			end
			focusWorldBuilderGroup(layerType, name, ids)
		end)
	end
	if layer then
		offer(layer.hidden and "uiWbShow" or "uiWbHide", function()
			setWorldBuilderGroupVisible(layerType, name, layer.hidden)
		end)
	else
		local label, param = "uiWbShow", "show_group"
		if group.props.show then
			label, param = "uiWbHide", "hide_group"
		end
		for _, action in ipairs(self:groupActions(i, name, group.props, self:hasUnsavedWork(), getWorldBuilderConflicts())) do
			if action.param == param then
				table.insert(entries, {label, function()
					self:arkGroupAction(self.placeOf(self.arkGroups, name), param)
				end})
			end
		end
	end
	if #entries > 0 then
		self:rowMenu(entries)
	end
end

-- the reset icon of a number row, part one of TransformParts or CollisionParts: the one selected object, or the whole selection
function WorldBuilder:resetPart(part)
	-- a value typed without Enter goes in first, as its own step
	self:applyTyping()
	local object = getWorldBuilderObjects(true)[1]
	if self.several then
		runAH(nil, "world_builder_edit", "reset_"..part)
	elseif object then
		resetWorldBuilderObject(object.type, object.group, object.place.x, object.place.y, object.place.z, object.index, part)
	end
end

-- a shape of the scene without an instance: its file did not load, or its place was left behind
local function isMissing(object)
	return object.type == "scene" and object.shape_id < 0
end

-- An object's name in the tree, cut to the width: its file, in the colour of a new or changed shape, red when it is
-- deleted or did not load, grey when it is hidden or its place was left behind, whose line asks for the reload
-- (arkHintHtml). Returns the whole name too when it is cut.
function WorldBuilder:objectName(object, width)
	local file, note = object.shape, ""
	local paint
	local change = object.type == "scene" and object.group == self.changes.group and self.changes.colors[object.index]
	if isMissing(object) then
		-- Ark may have dropped the group since the client read the scene
		local id = SceneEditor.Groups[object.group] and select(2, SceneEditor:findShape(object.group, object.index))
		file = id and rowFile(id) or ""
		if file ~= "" and isWorldBuilderGroupStale(object.group) then
			paint = grey
		else
			note = (file ~= "" and ": " or "")..T("uiWbMissing")
			paint = warning
		end
	elseif object.removed then
		paint = warning
	elseif object.hidden or object.group_hidden then
		paint = grey
	elseif change then
		paint = function(html) return colored(html, change) end
	end
	local shown = object.type == "pivot" and object.group or shownFile(file)
	local cut = fitted(shown, width - textWidth(note))
	local name = escape(cut..note)
	return paint and paint(name) or name, cut ~= shown and shown or nil
end

------------------------------------------------------------------------------------------------------------
-- groups

-- neither delete nor unlink_missing has an undo
function WorldBuilder:editBuilderGroup(i, action)
	local object = self.objects[i]
	if object == nil then
		return
	end
	self:applyTyping()
	local question = action == "delete" and string.format(T("uiWbConfirmDeleteGroup"), object.group)
		or string.format(T("uiWbConfirmUnlinkMissing"), object.missing, object.group)
	self:confirm(question, function()
		editWorldBuilderGroup(action, object.group)
		if action == "delete" then
			self:takeFolding(object.group)
		end
	end)
end

function WorldBuilder:createGroup()
	self:applyTyping()
	-- Ark's answer may have taken objects out of the selection while the menu was open
	if self.selectedCount < 2 then
		return
	end
	editWorldBuilderGroup("create", T("uiWbGroup"))
	if self.selectedGroup then
		self:takeFolding(self.selectedGroup)
	end
end

-- the button under the list: a field with the name of the one builder group selected, else with the next free one
function WorldBuilder:nameSelection()
	self:openNaming("place", self.selectedGroup or getWorldBuilderFreeGroupName(T("uiWbGroup")))
end

-- the one builder group selected gets the name, else the selection becomes a group of this name
function WorldBuilder:groupSelection(name)
	self:applyTyping()
	local old = self.selectedGroup
	editWorldBuilderGroup(old and "rename" or "group", name)
	-- refused where another group has the name, which stays in the field; a hidden group takes the objects without being
	-- selected
	local first = getWorldBuilderObjects(true)[1]
	if self.selectedGroup == name or (not old and first and first.builder_group == name) then
		if old ~= name then
			self:takeFolding(name, old)
		end
		self:closeNaming("place")
	end
end

-- The row under the list for the selection: what cannot be done with it is grey, and the name field closes with the
-- group it was opened for.
function WorldBuilder:showSelectedGroup(group)
	local rest = Window.."place:rest:"
	local editable = canEditWorldBuilder()
	local several = editable and self.selectedCount > 1
	local nameable = several or editable and group ~= nil
	if group ~= self.selectedGroup or not nameable then
		self:closeNaming("place")
	end
	self.selectedGroup = group
	getUI(rest.."group_selection:text").hardtext = group and "uiWbRename" or "uiWbCreateGroup"
	enableButton(rest.."group_selection", nameable)
	enableButton(rest.."unparent", editable and self.selectedCount > 0, "icon")
	enableButton(rest.."set_parent", several, "icon")
end

-- The rows of a layer or a builder group, LayerLines on a page; i is the layer's first object or the group's pivot. A
-- pick in the world shows the page of the last selected object.
function WorldBuilder:pagedRows(i, rows, rowHtml)
	local key = layerKey(self.objects[i])
	local page = self.layerPages[key] or 1
	if self.picked then
		for k, row in ipairs(rows) do
			if objectKey(self.objects[row]) == self.lastSelected then
				page = math.ceil(k / LayerLines)
			end
		end
	end
	-- a list that got shorter goes back to its last page
	page = math.max(1, math.min(page, math.ceil(#rows / LayerLines)))
	self.layerPages[key] = page
	local first = (page - 1) * LayerLines
	local html = ""
	for k = first + 1, math.min(first + LayerLines, #rows) do
		html = html..rowHtml(rows[k])
	end
	if #rows > LayerLines then
		html = html..pageRow(first, LayerLines, #rows, "WorldBuilder:turnLayer("..i..", ", EyeSize)
	end
	return html
end

function WorldBuilder:turnLayer(i, step)
	clickTree(self, i, function(object)
		local key = layerKey(object)
		self.layerPages[key] = self.layerPages[key] + step
		self:refresh()
	end)
end

-- a tree row: the anchor of the last selected object, the selection mark, the name and its eye or actions. again: one
-- more row of an object that has its own, which keeps the anchor.
function WorldBuilder:rowHtml(i, label, right, again)
	local key = objectKey(self.objects[i])
	return treeRow(label, self.selected[key], right, key == self.lastSelected and not again, "object_"..i)
end

-- An object's row with its eye, or without one. What is not shown cannot be selected; a missing shape has no instance
-- to hide.
function WorldBuilder:objectRow(i, withEye, again)
	local object = self.objects[i]
	local name, title = self:objectName(object, self.sceneRow - (withEye and EyeSize or 0))
	local hidden = object.hidden or object.group_hidden
	local action = (hidden or object.shown and isMissing(object)) and "" or "WorldBuilder:selectObject("..i..")"
	return self:rowHtml(i, link(name, action, title),
		withEye and not isMissing(object) and eye(not hidden, "WorldBuilder:setObjectVisible("..i..", "..tostring(hidden)..")") or "", again)
end

function WorldBuilder:recentHtml()
	local recent = {}
	for i, object in ipairs(self.objects) do
		if object.recent > 0 then
			recent[object.recent] = i
		end
	end
	if next(recent) == nil then
		return ""
	end
	local html = treeRow(self:foldArrow("recent")..colored(T("uiWbRecentChanges"), Label))
	for _, place in ipairs(self:isFolded("recent") and {} or self.sortedKeys(recent)) do
		html = html..self:objectRow(recent[place], true, true)
	end
	return html
end

-- Each builder group with its listed members; unchanged decor is listed only while selected or hidden.
function WorldBuilder:builderGroupsHtml()
	local html = ""
	local members = {}
	for k, member in ipairs(self.objects) do
		if member.builder_group then
			members[member.builder_group] = members[member.builder_group] or {}
			table.insert(members[member.builder_group], k)
		end
	end
	for i, object in ipairs(self.objects) do
		if object.type == "pivot" then
			local actions = {{T("uiWbDeleteGroup"), "WorldBuilder:editBuilderGroup("..i..", 'delete')"}}
			if object.missing > 0 then
				table.insert(actions, {string.format(T("uiWbUnlinkMissing"), object.missing), "WorldBuilder:editBuilderGroup("..i..", 'unlink_missing')",
					T("uittWbUnlinkMissing"), warns = true})
			end
			local rows = members[object.group]
			local right, width = chips(actions)
			width = width + (rows and textWidth(self.FoldArrow) or 0) + textWidth(self.ColorField)
			local name = cutName(object.group, self.sceneRow - width, not object.hidden and "WorldBuilder:selectObject("..i..")")
			local folded = self:isFolded("object", i)
			html = html..self:tinted(object.color, function()
				local label = (rows and self:foldArrow("object", i) or "")..self:builderGroupField(i)..(object.hidden and grey(name) or name)
				if folded and not self.selected[objectKey(object)] then
					local holds, last = self:selectionIn(object)
					return treeRow(label, holds, right, last, "object_"..i, false)
				end
				return self:rowHtml(i, label, right)
			end, function()
				return folded and "" or self:pagedRows(i, rows or {}, function(k)
					return self:objectRow(k, false)
				end)
			end)
		end
	end
	return html
end

-- The layers are the scene groups in edit and the decor .ig files, each with its rows.
function WorldBuilder:layers()
	local layers = {}
	local order = {}
	for i, object in ipairs(self.objects) do
		if object.type ~= "pivot" and not object.shown then
			local key = layerKey(object)
			if layers[key] == nil then
				layers[key] = {type = object.type, group = object.group, first = i, hidden = object.group_hidden, rows = {}}
				table.insert(order, key)
			end
			local layer = layers[key]
			-- a scene layer can be selected while one of its shapes is loaded and shown
			if object.type == "decor" or object.shape_id >= 0 and not object.hidden then
				layer.loaded = true
			end
			-- decor without a shape stands for its layer, hidden as a whole (CWorldBuilder::getObjects)
			if object.type == "scene" or object.shape ~= "" then
				table.insert(layer.rows, i)
			end
		end
	end
	return layers, order
end

-- a stored shape of a group Ark only shows, as an object of the list: to look at, no edit takes it
local function shownObject(group, db_id, shape_id)
	return {type = "scene", group = group, place = {x = 0, y = 0, z = 0}, index = db_id, shape = shape_id and rowFile(shape_id) or "",
		shape_id = isLoaded(shape_id) and shape_id or -1, shown = true}
end

-- the shapes of such a group, put into the list for their rows
function WorldBuilder:shownRows(group)
	local rows = {}
	for _, db_id in ipairs(self.sortedKeys(SceneEditor:groupSlots(group))) do
		table.insert(self.objects, shownObject(group, db_id, select(2, SceneEditor:findShape(group, db_id))))
		table.insert(rows, #self.objects)
	end
	return rows
end

-- What the tree marks of the group in edit, from the rows a save would post (SceneEditor:mergeRows): the colour of each
-- new and changed shape by db_id, and how many are new, changed and deleted; nothing without rows
function WorldBuilder:markChanges(group, rows, deleted)
	self.changes = {group = group, colors = {}, new = 0, changed = 0, deleted = 0}
	for _, row in ipairs(rows or {}) do
		-- a new shape has a temporary id
		local db_id = row.values.tmp and tonumber(row.values.tmp:match("%d+"))
		if db_id then
			self.changes.new = self.changes.new + 1
		else
			self.changes.changed = self.changes.changed + 1
		end
		self.changes.colors[db_id or row.id] = db_id and New or Changed
	end
	if rows then
		self.changes.deleted = deletedCount(SceneEditor.Groups[group].props, deleted)
	end
end

-- "2 new, 3 changed, 1 deleted" under the head of the group in edit; the line stays without changes too, so the first
-- one does not push the rows under it down
function WorldBuilder:changesHtml(group)
	-- of a stale group nothing is known (refresh)
	if self.changes.group ~= group or isWorldBuilderGroupStale(group) then
		return ""
	end
	local counts = {}
	for _, count in ipairs({{"uiWbCountNew", self.changes.new, New}, {"uiWbCountChanged", self.changes.changed, Changed}}) do
		if count[2] > 0 then
			table.insert(counts, colored(string.format(T(count[1]), count[2]), count[3]))
		end
	end
	if self.changes.deleted > 0 then
		table.insert(counts, warning(string.format(T("uiWbCountDeleted"), self.changes.deleted)))
	end
	return treeRow(#counts > 0 and table.concat(counts, ", ") or grey(T("uiWbNoChanges")))
end

-- The layer's head row with Select all, the actions and its eye on the right, then its objects. group: which of arkGroups
-- the layer is, for its colour; the decor has none.
function WorldBuilder:layerHtml(layer, size, actions, group)
	-- what is hidden cannot be selected (objectRow)
	if not layer.hidden and layer.loaded then
		table.insert(actions, 1, {T("uiWbSelectGroup"), "WorldBuilder:selectLayer("..layer.first..")"})
	end
	local eyeHtml = eye(not layer.hidden, "WorldBuilder:setLayerVisible("..layer.first..", "..tostring(layer.hidden)..")")
	local kind, place = group and "ark" or "decor", group or layer.first
	return self:tinted(group and self:arkGroupColor(group), function()
		return headRow(self, kind, place, layer.group, size, actions, eyeHtml, self.objects[layer.first])
	end, function()
		return (group and self:changesHtml(layer.group) or "")..(self:isFolded(kind, place) and "" or self:pagedRows(layer.first, layer.rows, function(i)
			return self:objectRow(i, true)
		end))
	end)
end

-- Ark's staff opens any guild's island (OpenAnyIsland); Ark sends its guild list when the Guild islands button opens
-- the picker
function WorldBuilder:guildPickerHtml(unsaved)
	if self.guilds == nil then
		return treeRow(grey(T("uiWbWaitingGuilds")))
	end
	local html = ""
	for i, guild in ipairs(self.guilds) do
		local note = guild.hasScene and "" or " "..T("uiWbNoIslandScene")
		-- another scene would drop the changes, the conflicts and the reply of a pending save
		local action = not unsaved and "WorldBuilder:openGuildIsland("..i..")" or nil
		html = html..treeRow(cutName(guild.name, self.sceneRow - textWidth(note), action)..grey(note))
	end
	return html
end

function WorldBuilder:toggleGuildPicker()
	self.guildPicker = not self.guildPicker
	if self.guildPicker then
		self.guilds = nil
		-- refused while another request runs, also an older guild list's
		self.guildPicker = self:sendArkRequest(SceneEditor.baseUrl.."_GuildList", "guilds")
	end
	self:refresh()
end

-- Ark's reply to _GuildList: {id, name, hasScene} of every guild, sorted by name
function WorldBuilder:onGuildList(guilds)
	if self:endRequest("guilds") then
		self:clearRefusal()
	end
	self.guilds = guilds
	-- a catalogue asked for while this request ran was refused as busy
	self:requestCatalog()
	self:refresh()
end

-- Ark's start of the island opens it in the window, as a guild member's start does
function WorldBuilder:openGuildIsland(i)
	local guild = self.guilds[i]
	-- what is typed into a box counts for hasUnsavedWork
	self:applyTyping()
	if guild and not self:hasOpenChanges() then
		SceneEditor.ReloadAsked = true
		self.redraw = true
		self:browseArk(SceneEditor.baseUrl.."_OpenEdition&guild_id="..guild.id)
	end
end

-- What waits for the player, above the groups: Ark's page is not shown (SceneEditor:get_html)
function WorldBuilder:arkHintHtml(editGroup, unsaved, conflicts)
	if not self:hasArk() then
		return ""
	end
	local html = ""
	-- while a save is pending only the ways out: Save again with the same save_id, Reload; a group a refused save
	-- found gone (GONE_GROUP) or a save left without reload leaves Discard. A save too large to post again offers no
	-- Save again: Drop, or Reload for one Ark may have stored. Reload loads nothing outside the window scene
	-- (SceneEditor:editGroup), and a group Drop left blocked waits for it.
	local ways = {}
	local save = SceneEditor.PendingSave
	local windowScene = SceneEditor:isWindowScene()
	-- a second reload while one is out would queue behind it (groupAction)
	local reloading = SceneEditor.ReloadAsked
	local reload = windowScene and not reloading and {T("uiWbReload"), "WorldBuilder:reloadEditGroup()"} or nil
	if save and save.tooLarge then
		html = html..treeRow(warning(tooLargeText(save)))
		if save.tooLarge == "unsure" and windowScene then
			ways = {reload}
		else
			ways = {{T("uiWbDropSave"), "WorldBuilder:dropSave()"}}
		end
	elseif save and worldBuilderOwnsSave(save.save_id) then
		ways = {{T("uiWbSaveAgain"), "SceneEditor:sendPendingSave()"}, reload}
	elseif SceneEditor.DropBlocked then
		ways = {reload}
	end
	if editGroup and self.editGroupGone == editGroup then
		table.insert(ways, {T("uiWbDiscard"), "WorldBuilder:askDiscardGroup()"})
	end
	if #ways > 0 then
		html = html..chipRow(ways)
	end
	-- unsaved changes leave the way on to Save and Cancel; the changes of an unloaded place are gone already. A waiting
	-- save keeps the Reload of its own line only, as the scene's reset would end it (reloadUnloadedScene).
	local stale = editGroup and isWorldBuilderGroupStale(editGroup)
	local lineReload = not (reloading or save)
	local function reloadChip(offered, action)
		return offered and chipRow({{T("uiWbReload"), action}}) or ""
	end
	if stale and save then
		-- the waiting save keeps its data for Save again, which Ark's reset would drop
		html = html..treeRow(warning(T("uiWbPlaceSaveKept")))
	elseif stale then
		html = html..treeRow(warning(T(unloadedKey(SceneEditor.HaveUpdate and "uiWbPlaceUnloaded" or "uiWbPlaceReload"))))..
			reloadChip(windowScene and lineReload, "WorldBuilder:reloadUnloadedScene()")
	elseif editGroup and isWorldBuilderHeld() then
		if SceneEditor.HaveUpdate then
			html = html..treeRow(warning(T("uiWbHeldUnsaved")))
		else
			html = html..treeRow(warning(T(unloadedKey("uiWbHeldReload"))))..
				reloadChip(windowScene and lineReload, "WorldBuilder:reloadEditGroup()")
		end
	end
	if not stale then
		-- the shown groups lost their shapes with the place all the same, also beside a group in edit that Edit loaded
		-- again. Ark's reset would drop unsaved work: the chip waits until it is gone (a typed value put back draws the
		-- tree again, typedCleared), and its click asks once more.
		local sceneReload = lineReload and not unsaved
		for name, group in pairs(SceneEditor.Groups) do
			if group.props.show and isWorldBuilderGroupStale(name) then
				if windowScene then
					html = html..treeRow(warning(T("uiWbSceneUnloaded")))..reloadChip(sceneReload, "WorldBuilder:reloadUnloadedScene(true)")
				else
					html = html..treeRow(warning(T("uiWbSceneUnloadedOpenArk")))
				end
				break
			end
		end
	end
	-- the shapes shown are Ark's version; Keep mine puts the player's back as a change to save. A waiting conflict
	-- offers Take theirs only, until its group's next edit load decides it (CWorldBuilder::decideConflicts). The group
	-- leads the name, as two groups may hold a row of the same db_id and file.
	self.shownConflicts = conflicts
	for i, conflict in ipairs(conflicts) do
		local id = SceneEditor.Groups[conflict.group] and select(2, SceneEditor:findShape(conflict.group, conflict.db_id))
		local file = id and rowFile(id) or ""
		local name = fitted(conflict.group, self.sceneRow).." #"..conflict.db_id..
			(file ~= "" and " "..fitted(shownFile(file), self.sceneRow) or "")
		local text = warning(string.format(T(conflict.removed and "uiWbConflictRemoved" or "uiWbConflict"), escape(name)))
		local keep = {T("uiWbKeepMine"), "WorldBuilder:resolveConflict("..i..", true)"}
		local take = {T("uiWbTakeTheirs"), "WorldBuilder:resolveConflict("..i..", false)"}
		if conflict.waiting then
			text = text.." "..grey(T("uiWbConflictWaiting"))
		end
		html = html..treeRow(text)..chipRow(conflict.waiting and {take} or {keep, take})
	end
	-- a stale group's shapes were unloaded by the move, not replaced: its line above already asks for the reload
	if hasWorldBuilderMergeBlockers() and not stale then
		html = html..treeRow(warning(T("uiWbMissingShapes")))
	end
	return html
end

-- Keep mine and Take theirs of the conflict as the panel listed it: a lapse may have changed the list since
function WorldBuilder:resolveConflict(i, keep)
	local conflict = self.shownConflicts[i]
	if conflict then
		self:applyTyping()
		resolveWorldBuilderConflict(conflict.group, conflict.db_id, conflict.scene, keep)
	end
end

-- Ark's actions on a group, as its scene page had them: one group in edit at a time, and none of them while a save
-- is pending. Save and Cancel of the group in edit are the buttons under the list (showSceneTools). conflicts:
-- getWorldBuilderConflicts. Returns them for chips, each with the param of its request.
function WorldBuilder:groupActions(i, name, props, unsaved, conflicts)
	local actions = {}
	if SceneEditor.PendingSave then
		return actions
	end
	local function offer(label, param, icon)
		table.insert(actions, {T(label), "WorldBuilder:arkGroupAction("..i..", '"..param.."')", param = param, icon = icon,
			marked = param == "edit_group" and self.step == "edit"})
	end
	-- the group in edit loads again with Hide or another group's Edit, which would drop its conflicts too. While a
	-- reload is out (ReloadAsked) a Hide of the group in edit, or of the group whose Edit is out, would queue behind it.
	local reloading = SceneEditor.ReloadAsked and (props.edit or self:editWaits(name))
	if not (props.edit and unsaved) and not reloading then
		if props.show then
			offer("uiWbHide", "hide_group")
		else
			offer("uiWbShow", "show_group")
		end
	end
	if not props.edit and not unsaved then
		-- Ark loads no group into edit outside the window scene (SceneEditor:editGroup)
		if SceneEditor:isWindowScene() and not SceneEditor.ReloadAsked then
			offer("uiWbEdit", "edit_group")
		end
		if self:isRemovable(name, conflicts) then
			-- the toolbar's icon for it: a third text would leave a long name no room beside a big number
			offer("uiWbRemove", "del_group", "r2_toolbar_delete_small.tga")
		end
	end
	return actions
end

-- The one next step on the way to the first shape: a scene, its first group, a group in edit, a shape in it; nil from
-- then on and while an answer of Ark is awaited. placed: the group in edit has shapes.
function WorldBuilder:nextStep(editGroup, unsaved, placed)
	if unsaved or SceneEditor.ReloadAsked or self.adding or self:isQueued("adding") then
		return nil
	elseif not (self:hasArk() and SceneEditor:isWindowScene()) then
		return self:isArkShown() and "ark" or "open"
	elseif getUI(Window.."new_group:naming").active or (self.refused and self.refused.open == SceneEditor.openId) then
		return "name"
	elseif next(SceneEditor.Groups) == nil then
		-- Ark's list of the groups may still come
		return SceneEditor.GroupIdsReply and "add" or nil
	elseif editGroup == nil then
		return "edit"
	end
	return not placed and "place" or nil
end

-- The next step, the recent changes, the Ark groups, the group in edit with its shapes, then the builder groups and the
-- fixed decor.
function WorldBuilder:sceneTreeHtml()
	local layers, order = self:layers()
	local editGroup = self:editGroup()
	-- read once for the whole tree: the builder builds the list on each call
	local conflicts = getWorldBuilderConflicts()
	local unsaved = self:hasUnsavedWork(conflicts)
	-- the group actions and the guild links wait for a typed value: once it is gone they come back (typedCleared)
	self.typedShown = self:hasTypedValue()
	self.sceneRow = rowWidth("ui:interface:world_builder", "scene")
	-- until onDraw did it, also over another refresh
	self.pickScroll = self.pickScroll or self.picked
	local hint = self:arkHintHtml(editGroup, unsaved, conflicts)
	-- what waits for the player comes first
	self.step = hint == "" and self:nextStep(editGroup, unsaved, editGroup and layers["scene|"..editGroup] ~= nil) or nil
	-- a shape in hand has its hint in the status bar
	if self.step and not (self.step == "place" and self.placing) then
		-- only the text of the empty group names it
		hint = treeRow(colored(escape(string.format(T(StepTexts[self.step]), editGroup)), StepSentence))
	end
	if self.arkMessage and self:hasArk() then
		hint = treeRow(grey(escape(self.arkMessage)))..hint
	end
	local html = ListTable..hint
	if self:hasArk() and self.guildPicker and worldBuilderAllows("OpenAnyIsland") then
		html = html..self:guildPickerHtml(unsaved or self:hasWaitingConflicts())
	end
	html = html..self:recentHtml()
	self.arkGroups = {}
	for name, group in pairsByKeys(SceneEditor.Groups) do
		table.insert(self.arkGroups, name)
		local i = #self.arkGroups
		local actions = self:groupActions(i, name, group.props, unsaved, conflicts)
		local layer = layers["scene|"..name]
		if name == editGroup and layer then
			html = html..self:layerHtml(layer, sizeText(group.props), actions, i)
		else
			-- also the group in edit with every shape deleted
			local listed = group.props.show and not group.props.edit and next(group.props.slots) ~= nil
			html = html..self:tinted(self:arkGroupColor(i), function()
				return headRow(self, "ark", i, name, sizeText(group.props), actions, nil, listed and {type = "scene", group = name})
			end, function()
				if listed and not self:isFolded("ark", i) then
					local rows = self:shownRows(name)
					return self:pagedRows(rows[1], rows, function(k)
						return self:objectRow(k, false)
					end)
				end
				return self:changesHtml(name)
			end)
		end
	end
	local builderGroups = self:builderGroupsHtml()
	if builderGroups ~= "" then
		html = html..treeRow(colored(T("uiWbBuilderGroups"), Label))..builderGroups
	end
	if worldBuilderAllows("EditDecor") and getDbProp("UI:TEMP:WORLD_BUILDER:EDIT_DECOR") == 1 then
		for _, key in ipairs(order) do
			local layer = layers[key]
			if layer.type == "decor" then
				html = html..self:layerHtml(layer, "", {})
			end
		end
	end
	return html.."</table>"
end

-- how many times the size of its file the object of getWorldBuilderTransform's values is: on x, or the first axis that is not flat
local function timesOwnSize(values)
	for axis = 1, 3 do
		if values[6 + axis] ~= 0 then
			return math.abs(values[6 + axis] / values[11 + axis])
		end
	end
	return 0
end

-- the size on every axis of getWorldBuilderTransform's values, a mirrored one too; nil where they differ
local function evenScale(values)
	local x, y, z = math.abs(values[7]), math.abs(values[8]), math.abs(values[9])
	if math.abs(x - y) <= ScaleMatch and math.abs(x - z) <= ScaleMatch then
		return x
	end
end

-- The number fields of the selection; the row being typed into keeps its text. Several objects and a builder group
-- (self.several) are changed as one, as with the handles: place and turn by an offset, which starts at 0 again after
-- each change, and the sizes in percent of those the objects were selected with. One object has a number for
-- each axis, or one for all of them, empty where they differ, and its size in percent of the one its file gives it.
function WorldBuilder:showTransform()
	local values = {getWorldBuilderTransform()}
	getUI(Properties.."transform").active = #values > 0
	if #values == 0 then
		return
	end
	self.sizeStart = values[11]
	if self.several then
		values = {0, 0, 0, 0, 0, 0, values[10] * 100}
	elseif self:hasOneScale() then
		values[7], values[8] = evenScale(values), timesOwnSize(values) * 100
	end
	self:showRows(TransformParts, values)
	values = {getWorldBuilderCollision()}
	-- boxes that are all off have no rows (layoutTransform)
	if #values > 0 and not values[8] then
		self:showRows(CollisionParts, self.several and {0, 0, 0, values[11] * 100, values[12] * 100, values[13] * 100, 0} or values)
	end
end

-- one object whose scale is one number for all three axes and a percentage beside it: the switch in its row
function WorldBuilder:hasOneScale()
	return not self.several and option("SCALE_PERCENT")
end

function WorldBuilder:inPercent(part, id)
	return self.several and SizeRows[part] or part == "scale" and id == "y" and self:hasOneScale()
end

-- the fields a row shows
function WorldBuilder:rowAxes(part)
	return part == "scale" and (self.several and PercentAxes or self:hasOneScale() and OneScaleAxes) or RowAxes[part]
end

function WorldBuilder:toggleScalePercent()
	self:applyTyping()
	setDbProp("UI:SAVE:WORLD_BUILDER:SCALE_PERCENT", option("SCALE_PERCENT") and 0 or 1)
	self:showTransform()
	self:layoutTransform()
end

-- values: those of the rows' fields, one after the other
function WorldBuilder:showRows(parts, values)
	local i = 0
	for _, part in ipairs(parts) do
		-- the row in edit and the one left keep their text until applied
		local typing = part == self.editing or part == self.leaving
		if not typing then
			self.shown[part] = {}
		end
		for axis, id in ipairs(self:rowAxes(part)) do
			i = i + 1
			if not typing then
				local text = values[i] and number(values[i], part == "col_rot" and HeadingFormat or nil)..(self:inPercent(part, id) and "%" or "") or ""
				self.shown[part][axis] = {text = text, value = values[i]}
				getUI(rowPath(part)..":"..id..":eb").input_string = text
			end
		end
	end
end

-- The names of the rows and the collision block under the transform rows, with "Collision off" in place of its rows
-- while every box is off (layoutProperties stacks the blocks)
function WorldBuilder:layoutTransform()
	local transform = getUI(Properties.."transform")
	-- the xml's height is the one without the collision block; a hidden group reads h 0
	if transform.active then
		self.transformHeight = self.transformHeight or transform.h
	end
	getUI(rowPath("pos")..":label").hardtext = self.several and "uiWbOffset" or "uiWbPosition"
	getUI(rowPath("scale")..":label").hardtext = self.several and "uiWbSize" or "uiWbScale"
	local oneScale = self:hasOneScale()
	getUI(rowPath("scale")..":x:bar").active = not (self.several or oneScale)
	getUI(rowPath("scale")..":y:bar").active = not oneScale
	getUI(rowPath("scale")..":y").active = not self.several
	getUI(rowPath("scale")..":z").active = not (self.several or oneScale)
	getUI(Properties.."transform:percent").active = not self.several
	getUI(Properties.."transform:percent:on").active = oneScale
	for part, ids in pairs(RowAxes) do
		for _, id in ipairs(ids) do
			local key = self.several and (SizeRows[part] and "uittWbPercentEntry" or "uittWbOffsetEntry") or
				part == "scale" and oneScale and (id == "x" and "uittWbOneScaleEntry" or "uittWbScaleEntry") or "uittWbAxisEntry"
			getUI(rowPath(part)..":"..id..":eb").tooltip = T(key)..(part == "col_rot" and "\n"..T("uiWbCollisionHeading") or "")
		end
	end
	local values = {getWorldBuilderCollision()}
	local collision = getUI(Properties.."transform:collision")
	collision.active = #values > 0
	local off = values[8] == true
	for _, part in ipairs(CollisionParts) do
		getUI(rowPath(part)).active = not off
	end
	getUI(rowPath("col_rot")..":x").active = false
	getUI(rowPath("col_rot")..":y").active = false
	getUI(Properties.."transform:collision:off").active = off
	local buttons = getUI(Properties.."transform:collision:buttons")
	-- the xml's place is under the rows; boxes that are all off have the buttons under their one line
	self.collisionButtonsY = self.collisionButtonsY or buttons.y
	buttons.y = off and getUI(rowPath("col_size")).y or self.collisionButtonsY
	-- the click switches on while any box is off (CWorldBuilder::toggleCollision)
	getUI(Properties.."transform:collision:buttons:toggle:on").active = values[10] == 0
	collision.h = buttons.h - buttons.y
	if transform.active then
		transform.h = collision.active and collision.h - collision.y or self.transformHeight
	end
end

-- the scene, the objects and the start of their percentages a typed value is for
function WorldBuilder:typingTarget()
	return tostring(SceneEditor.sceneId)..";"..self.selectionKey..";"..tostring(self.sizeStart)
end

-- The first verdict on a decor row rejected it (CWorldBuilder::rejectDecorRow): a value typed for a selection that
-- held the object is dropped, as its target names that selection. held: the selection held it; typing: a transform
-- box keeps the keyboard, which an Enter leaves with the box and no row in edit.
function WorldBuilder:decorRejected(held, typing)
	if not held then
		return
	end
	local editing = self.editing or typing
	self.editingTarget = nil
	self.editing = nil
	self.leaving = nil
	self:refresh()
	if editing then
		self.editingTarget = self:typingTarget()
	end
end

-- A box of the row in edit took the keyboard: the row stays in edit. A box of another row applies the one left first,
-- so each row typed is one change and one undo step. The two boxes of hasOneScale set the same, so each is a change.
function WorldBuilder:editTransform(part)
	if self.leaving == part and not (part == "scale" and self:hasOneScale()) then
		self.leaving = nil
	else
		self:applyLeftRow()
		self.editingTarget = self:typingTarget()
	end
	self.editing = part
end

-- The focus loss of an axis box or a link field: the next box NeL gives the keyboard to comes right after it
-- (CWidgetManager::setCaptureKeyboard), so the row is applied only once the keyboard left it (applyLeftRow): three scale
-- fields typed one after the other are one scale, which a pivot gives its turned members on every axis alike.
function WorldBuilder:leaveRow(part)
	self.editing = nil
	self.leaving = part
end

-- Applies the row the keyboard left: from another row's box, the next click or key the builder takes, a save, a group
-- action, the close (CWorldBuilder) and the next frame's draw
function WorldBuilder:applyLeftRow()
	local part = self.leaving
	if part then
		self.leaving = nil
		self:applyTransform(part)
	end
end

-- A box keeps the keyboard over a click on a button (CWidgetManager lets go of it only on a click outside the
-- interface): before a save or a group action it is taken, and a value typed without Enter is applied
function WorldBuilder:applyTyping()
	if self.editing then
		resetCaptureKeyboard()
	end
	self:applyLeftRow()
end

-- What a row's text sets: the value and whether it is relative per axis, and the last field typed into, nil without
-- one; nil for text the row cannot take (applyTransform)
function WorldBuilder:typedValues(part)
	local value, relative = {}, {}
	local typed
	for axis, id in ipairs(self:rowAxes(part)) do
		local percent = self:inPercent(part, id)
		-- setWorldBuilderTransform adds to each object's own value; the other setters take what comes out
		local adds = not (self.several or percent or part:find("^col_"))
		local input = getUI(rowPath(part)..":"..id..":eb").input_string:match("^%s*(.-)%s*$")
		local text = self:decimalPoint(input)
		if text == nil then
			return nil, nil, nil, input
		end
		local shown = self.shown[part][axis]
		if text == shown.text then
			-- 0 keeps the axis, which a collision's setter takes for one object only as its value
			value[axis], relative[axis] = (adds or self.several) and 0 or shown.value, adds
		else
			if percent then
				text = text:gsub("%s*%%$", "")
			end
			local plus, digits = text:match("^(%+?)(%-?%d*%.?%d*)$")
			value[axis], relative[axis] = digits and tonumber(digits), plus == "+"
			typed = id
			if value[axis] == nil then
				return
			end
			if relative[axis] and not adds then
				value[axis], relative[axis] = shown.value + value[axis], false
			end
			if SizeRows[part] and not relative[axis] and value[axis] <= 0 then
				return
			end
		end
	end
	return value, relative, typed
end

-- Save is offered for rows to save, and for a value typed into the row in edit that the row can take while the group
-- in edit can be saved, also for a selection outside it, which can reach it through links (a decor parent moving a
-- scene child); a click that finds nothing to post applies the row and sends nothing
function WorldBuilder:canSaveTyping(part)
	if self.rowsToSave or part == nil then
		return self.rowsToSave
	end
	return self:hasTypedValue() and SceneEditor:canSaveGroup()
end

function WorldBuilder:onTyping(part, id)
	-- the box typed into is the row in edit, also after an Enter that kept the keyboard (UI:SAVE:CHAT:ENTER_DONT_QUIT_CB)
	self.editing = part
	-- the number for all three axes is typed for good, also as the text that was shown: the axes may have more digits
	if part == "scale" and id == "x" and self:hasOneScale() then
		self.shown.scale[1].text = nil
	end
	self:showSaveButtons(self:canSaveTyping(part))
	self:typedCleared()
end

-- A value typed and then put back, or applied, no longer holds the tree's group actions back (sceneTreeHtml): the tree
-- is drawn again in the next frame
function WorldBuilder:typedCleared()
	if self.typedShown and not self:hasTypedValue() then
		self.redraw = true
	end
end

-- A typed number with a decimal comma as well as a point. nil for a comma before three digits, which may stand between
-- thousands: "1,000"
function WorldBuilder:decimalPoint(text)
	if text:find("^[+-]*[1-9]%d?%d?,%d%d%d[%s%%]*$") then
		return
	end
	return (text:gsub(",", "."))
end

function WorldBuilder:showUnclear(text)
	self:showMessage(string.format(T("uiWbUnclearNumber"), text, (text:gsub(",", "")), (text:gsub(",", "."))))
end

-- The scale of one object at this many times its file's size: the axes keep their ratio, and a mirrored one its sign; an
-- object flat on all three starts from its file's size. nil while it is not loaded.
local function scaleAt(size)
	local now = {getWorldBuilderTransform()}
	if #now == 0 then
		return
	end
	local times = timesOwnSize(now)
	local scale = {}
	for axis = 1, 3 do
		scale[axis] = times == 0 and now[11 + axis] * size or now[6 + axis] / times * size
	end
	return scale
end

-- The scale of one object with this size on every axis, or that much more: a mirrored one keeps its sign. nil while it is
-- not loaded and for a size of zero or less.
local function scaleTo(size, adds)
	local now = {getWorldBuilderTransform()}
	if #now == 0 then
		return
	end
	local scale = {}
	for axis = 1, 3 do
		local was = now[6 + axis]
		local is = adds and math.abs(was) + size or size
		if is <= 0 then
			return
		end
		scale[axis] = was < 0 and -is or is
	end
	return scale
end

-- The boxes show rounded values: an axis whose text is unchanged keeps the object's exact value, so leaving a box
-- without typing is no edit. "+2" or "+-15" counts from the value shown. Unreadable text or a size of zero or less puts
-- the shown values back, and so does a change of the selection while typing (an Ark reload, a pick): the setter would
-- move other objects than the ones shown.
function WorldBuilder:applyTransform(part)
	-- with the chat option to stay in the field after Enter the box still has it: keys would go into the next shape's
	if self.editing == part then
		resetCaptureKeyboard()
	end
	self.editing = nil
	-- Enter takes the keyboard from the box before it applies (CGroupEditBox::handleEvent): the row is not left
	-- to be applied again
	self.leaving = nil
	-- a link knows the row it was typed for
	if part == "links" then
		self:takeTypedLink()
		self:typedCleared()
		return
	end
	if self.editingTarget ~= self:typingTarget() then
		self:showTransform()
		self:typedCleared()
		return
	end
	local value, relative, typed, unclear = self:typedValues(part)
	if unclear then
		self:showUnclear(unclear)
	end
	if typed and part == "col_rot" then
		value = {0, 0, value[1]}
	end
	if typed and part == "scale" and self:hasOneScale() then
		if typed == "x" then
			value = scaleTo(value[1], relative[1])
		else
			value = scaleAt(value[2] / 100)
		end
		typed, relative = value ~= nil, {false, false, false}
	end
	if typed and self.several then
		changeWorldBuilderSelection(part, value[1], value[2] or 0, value[3] or 0)
	elseif typed and part:find("^col_") then
		setWorldBuilderCollision(part, value[1], value[2], value[3])
	elseif typed then
		setWorldBuilderTransform(part, value[1], value[2], value[3], relative[1], relative[2], relative[3])
	end
	self:showTransform()
	self:typedCleared()
end

-- what get gives for each of the list, or the mark where they differ
local function shared(list, get)
	local value
	for i, one in ipairs(list) do
		local own = get(one)
		if i > 1 and own ~= value then
			return Mixed
		end
		value = own
	end
	return value
end

local function sharedField(list, field)
	return shared(list, function(one) return one[field] end)
end

-- the number get gives for each of the list, or the mark where two are further than match apart
local function sharedNumber(list, get, match, format)
	local first = get(list[1])
	local low, high = first, first
	for _, one in ipairs(list) do
		local value = get(one)
		low, high = math.min(low, value), math.max(high, value)
	end
	return high - low > match and Mixed or number(first, format)
end

-- an angle in degrees, from the one of the first: 180 and -180 are one heading
local function fromAngle(angle, first)
	return first + (angle - first + 180) % 360 - 180
end

-- the vector field of each, axis by axis
local function sharedAxes(list, field)
	local values = {}
	for _, axis in ipairs(XYZ) do
		values[axis] = sharedNumber(list, function(one)
			return field == "rot" and fromAngle(one.rot[axis], list[1].rot[axis]) or one[field][axis]
		end, ValueMatch)
	end
	return axes(values)
end

-- the collision boxes of these objects that are on, and all of them, whose size the percentages change
local function boxesOf(objects)
	local boxes, all = {}, {}
	for _, object in ipairs(objects) do
		if object.type == "scene" and object.shape_id >= 0 then
			local x, y, z = getShapeColPos(object.shape_id)
			local w, d, h = getShapeColScale(object.shape_id)
			-- a shape without a box has no size
			if w + d + h ~= 0 then
				local box = {offset = {x = x, y = y, z = z}, size = {x = w, y = d, z = h}, heading = math.deg(getShapeColOrient(object.shape_id))}
				table.insert(all, box)
				-- Off puts the box to x 0 of the world (CWorldBuilder::toggleCollision)
				if object.pos.x + x ~= 0 then
					table.insert(boxes, box)
				end
			end
		end
	end
	return boxes, all
end

-- The shape viewed in place of a selection (selectObject) as its row has it, with the values the properties show; nil
-- without one
local function viewedObject()
	local id = getWorldBuilderViewedShape()
	local shape = SceneEditor.Shapes[id]
	if shape == nil then
		return
	end
	local function xyz(x, y, z)
		return {x = x, y = y, z = z}
	end
	local object = shownObject(shape.group, shape.db_id, id)
	local rx, ry, rz = getShapeRot(id)
	object.pos, object.scale = xyz(getShapePos(id)), xyz(getShapeScale(id))
	object.rot = xyz(fromAngle(math.deg(rx), 0), fromAngle(math.deg(ry), 0), fromAngle(math.deg(rz), 0))
	object.setup = shape.setup or {}
	return object
end

-- The values of the selection under the number fields: what it is and, as those fields only say how several objects
-- change, what these have alike, those of a builder group for the group. One object's own are in the fields.
function WorldBuilder:propertiesHtml(selection)
	if #selection == 0 then
		return T("uiWbNothingSelected").."<br>"
	end
	measureColumns()
	local html = Rows
	-- the id labels are the column names of the decor change list
	local kind = sharedField(selection, "type")
	local group = nameRow(kind == "decor" and "ig" or T("uiWbGroup"), sharedField(selection, "group"))
	if kind == "pivot" then
		html = html..row(T("uiWbType"), T("uiWbPivot"))..group
	elseif kind == "scene" then
		html = html..row(T("uiWbType"), T("uiWbSceneShape"))..group
	elseif kind == "decor" then
		html = html..row(T("uiWbType"), T("uiWbDecor"))..nameRow(T("uiWbContinent"), sharedField(selection, "continent"))..group
	else
		html = html..row(T("uiWbType"), Mixed)
	end
	if kind == "scene" and not self.several then
		html = html..row("db_id", selection[1].index)
	elseif kind == "decor" and not self.several then
		html = html..row("ig_pos", vector(selection[1].place))..wideRow("instance_index", selection[1].index)
	end
	local objects = self.several and getWorldBuilderObjects(true, true) or selection
	-- a shape viewed has no fields either
	if self.several or selection[1].shown then
		if #objects > 0 then
			html = html..(self.several and nameRow(T("uiWbShape"), shownFile(sharedField(objects, "shape"))) or "")..
				row(T("uiWbPosition"), sharedAxes(objects, "pos"))..row(T("uiWbRotation"), sharedAxes(objects, "rot"))..
				row(T("uiWbScale"), sharedAxes(objects, "scale"))
		end
		local boxes, all = boxesOf(objects)
		if #boxes > 0 then
			html = html..row("<strong>"..T("uiWbCollision").."</strong>", "")..row(T("uiWbOffset"), sharedAxes(boxes, "offset"))..
				row(T("uiWbSize"), sharedAxes(all, "size"))..row(T("uiWbHeading"), axes({z = sharedNumber(boxes, function(box)
					return fromAngle(box.heading, boxes[1].heading)
				end, HeadingMatch, HeadingFormat)}))
		end
		local values = {getWorldBuilderCollision()}
		-- a teleport ends a drag, and the panel is drawn once more without the right to edit
		if #boxes > 0 and (values[10] or 0) > 0 then
			html = html..row("", string.format(T("uiWbCollisionPartly"), values[10], values[9]))
		end
		-- as the fields of a link, for those who set them
		local setup = selection[1].shown and worldBuilderAllows("EditShapeLink") and selection[1].setup or {}
		-- Ark's reply for a link taken away holds empty texts
		if (setup.url or "") ~= "" then
			html = html..nameRow(T("uiWbLinkText"), setup.context or "")..nameRow(T("uiWbLinkUrl"), setup.url)
		end
	end
	local removed = 0
	for _, object in ipairs(objects) do
		removed = removed + (object.removed and 1 or 0)
	end
	if removed > 0 then
		html = html..row("", warning(T("uiWbMarkedRemoved")..(removed < #objects and string.format(" (%d/%d)", removed, #objects) or "")))
	end
	return html.."</table><br>"
end

-- The name of the one object shown, as the lists have it, in a row of its own with the sign that copies it; a builder
-- group and a shape that did not load have none
function WorldBuilder:showObjectName(object)
	self.shownShape = object and object.shape or ""
	getUI(Properties.."name").active = self.shownShape ~= ""
	showName(Properties.."name:text", shownFile(self.shownShape), getUI("ui:interface:world_builder").w - 2 * NameInset - CopySign)
end

-- An effect goes with its ending: the search and Ark tell it from a shape of the same name by that
function WorldBuilder:copyName()
	runAH(nil, "copy_to_clipboard", isEffect(self.shownShape) and self.shownShape or shownFile(self.shownShape))
	self.copiedTime = nltime.getLocalTime()
	self:showCopied(true)
end

-- the copy sign stays lit for a moment as the answer to its click
function WorldBuilder:showCopied(lit)
	getUI(Properties.."name:copy:sign").active = not lit
	getUI(Properties.."name:copy:copied").active = lit
end

function WorldBuilder:refresh()
	local tree = getUI(Window.."scene", false)
	if tree == nil or not getUI("ui:interface:world_builder").active then
		return
	end
	local selection = getWorldBuilderObjects(true)
	-- a shape viewed is marked and shown as a selection, but it is none
	local viewed = viewedObject()
	local marked = viewed and {viewed} or selection
	self.selection = marked
	self.selected = {}
	local keys = {}
	for _, object in ipairs(marked) do
		local key = objectKey(object)
		self.selected[key] = true
		table.insert(keys, key)
	end
	local selectionKey = table.concat(keys, ";")
	self.lastSelected = keys[#keys]
	self.selectedCount = #selection
	self:showShapes()
	-- the number fields change several objects as one, and a builder group is several
	self.several = #selection > 1 or (#selection == 1 and selection[1].type == "pivot")
	self:showSelectedGroup(#selection == 1 and selection[1].type == "pivot" and selection[1].group or nil)
	-- selected objects the list leaves out (unchanged decor) get rows under their layer
	self.objects = getWorldBuilderObjects(false)
	local listed = {}
	for _, object in ipairs(self.objects) do
		listed[objectKey(object)] = true
	end
	for _, object in ipairs(selection) do
		if not listed[objectKey(object)] then
			table.insert(self.objects, object)
		end
	end
	local selectionChanged = selectionKey ~= self.selectionKey
	self.selectionKey = selectionKey
	if selectionChanged and not self.messageNew then
		self:setStatusMessage("")
	end
	self.messageNew = false
	self.warningNew = false

	-- mergeRows reads every shape of the group, so once per refresh; a value typed meanwhile turns Save on (onTyping).
	-- The tree marks the changes while a save is not possible too, but not on shapes that are no longer those loaded: of a
	-- place unloaded, or saved and not loaded again.
	local group = SceneEditor.LastEditedGroup
	local rows, deleted, _, stray
	if group and SceneEditor.Groups[group] and self.saveReceived ~= group and not isWorldBuilderGroupStale(group) then
		rows, deleted, _, stray = SceneEditor:mergeRows(group, true)
	end
	self:markChanges(group, rows, deleted)
	local whole = rows ~= nil and not stray and SceneEditor:canSaveGroup()
	self.rowsToSave = whole and #rows + #deleted > 0
	-- edits undone back to what Ark has leave nothing to save or to lose; a shape not read yet keeps the mark. Before
	-- the tree, whose group actions wait for the unsaved work (hasUnsavedWork).
	if whole and not self.rowsToSave then
		SceneEditor.Groups[group].props.modified = false
		SceneEditor.HaveUpdate = nil
	end
	-- a pick in the world brings its row into view; a click in the tree keeps the tree where it is
	self.picked = selectionChanged and not self.treeClick and self.lastSelected ~= nil
	tree:renderHtml(self:sceneTreeHtml())
	if self.picked then
		tree:browse("#wbsel")
	end
	self:showObjectName(#marked == 1 and marked[1])
	local html = self:propertiesHtml(marked)
	-- shows the transform group the layout sizes
	self:showTransform()
	self:layoutTransform()
	-- Ark keeps one link per shape
	local linkLine = self:showLinks(#selection == 1 and selection[1])
	if linkLine then
		html = Rows..row(T("uiWbLink"), linkLine).."</table>"..html
	end
	getUI(Properties.."info:list"):renderHtml(html)
	self:layoutProperties()
	-- the list's rows have their height after the next layout of the interface (onDraw)
	self.infoFrames = InfoLayoutFrames
	getUI(Window.."properties_note").text = #selection > 1 and string.format(T("uiWbSelectedCount"), #selection) or ""
	self:showSceneTools()
	self:showStatus()
	self:requestCatalog()
	-- Ark's pages and a far TP open and end scenes outside the palette, and its list follows them (categories)
	if self.paletteOpen ~= SceneEditor.openId or self.shapeFilesAll ~= worldBuilderAllows("ShowAllFiles") then
		self:showPalette()
	end
end

-- a button of the scene panel
local function showButton(id, shown, enabled)
	getUI(Window.."actions:"..id).active = shown
	enableButton(Window.."actions:"..id, enabled)
end

-- the toolbar's Save and the scene panel's
function WorldBuilder:showSaveButtons(canSave)
	getUI(Toolbar.."save_ark").active = canSave
	showButton("edit:save", true, canSave)
	getUI(Window.."actions:edit:save:on").active = canSave
end

-- Add group under the panel head while Ark has the window's scene open, grey while a save is pending. Under the list from
-- the bottom up: the scene's row (Show all, Leave scene or Open Ark), the scenes' (Reload scene, Guild islands) and,
-- while a group is in edit, Save and Cancel; the list ends above the rows shown.
function WorldBuilder:showSceneTools()
	local open = self:hasArk() and SceneEditor:isWindowScene()
	local pending = SceneEditor.PendingSave ~= nil
	-- a name typed is for the opening it was typed in
	if not open or pending or self.namingOpen ~= SceneEditor.openId then
		self:closeNaming("new_group")
	end
	-- one Ark refused comes back once no save is pending
	local refused = self.refused
	if refused and not pending then
		self.refused = nil
		if open and refused.open == SceneEditor.openId and getUI(namePath("new_group")).input_string == "" then
			self:openNaming("new_group", refused.name, true)
		end
	end
	getUI(Window.."new_group").active = open
	enableButton(Window.."new_group:rest:add_group", not pending)
	for step, path in pairs(StepButtons) do
		getUI(path..":on").active = self.step == step
		getUI(path..":text").active = self.step ~= step
	end
	local editing = open and arkEditGroup() ~= nil
	self:showSaveButtons(self:canSaveTyping(self.editing))
	-- a reload already out loads the group or scene again: another would queue behind it (groupAction)
	local reloading = SceneEditor.ReloadAsked
	showButton("edit:cancel", true, SceneEditor.HaveUpdate ~= nil and not pending and not reloading)
	local islands = self:hasArk() and worldBuilderAllows("OpenAnyIsland")
	showButton("scenes:reload_scene", open, not pending and not reloading)
	showButton("scenes:guild_islands", islands, true)
	-- each is its row's half (world_builder.xml), one without the other the whole row
	for _, id in ipairs({"reload_scene", "guild_islands"}) do
		local button = getUI(Window.."actions:scenes:"..id)
		button.sizeref = open and islands and "w5" or "w"
		button.w = open and islands and -SceneButtonGap or 0
	end
	getUI(Window.."actions:scenes:guild_islands:on").active = islands and self.guildPicker == true
	showButton("scene:leave_scene", open, true)
	showButton("scene:open_ark", not open, true)
	local y = 0
	for _, row in ipairs({{"scene", true}, {"scenes", open or islands}, {"edit", editing}}) do
		local group = getUI(Window.."actions:"..row[1])
		group.active = row[2]
		if row[2] then
			group.y = y
			y = y + group.h + SceneButtonGap
		end
	end
	-- a group draws its children inside its own height
	getUI(Window.."actions").h = y
	self.actionsHeight = y
	self:placeSceneList()
end

-- hasPos: the menu's ray hit the world, where "Set pivot here" puts the pivot; ofGroup: it opened on the row of a builder
-- group, which has no layer to select
function WorldBuilder:contextMenu(hasPos, ofGroup)
	local menu = emptyMenu(160)
	for i, entry in ipairs(Edits) do
		-- a single object or builder group is none to group
		if entry[1] ~= "uiWbCreateGroup" or self.selectedCount > 1 then
			menu:addLine(i18n.get(entry[1]), "lua", entry[2], "wb_"..i)
		end
	end
	menu:addSeparator()
	for i, entry in ipairs(PivotEdits) do
		if (entry[1] ~= "uiWbSetPivot" or hasPos) and (entry[1] ~= "uiWbSelectGroup" or not ofGroup) then
			menu:addLine(i18n.get(entry[1]), "lua", entry[2], "wb_pivot_"..i)
		end
	end
	local collision = {getWorldBuilderCollision()}
	if #collision > 0 then
		menu:addSeparator()
		menu:addLine(i18n.get(collision[10] > 0 and "uiWbCollisionSwitchOn" or "uiWbCollisionSwitchOff"), "lua", "runAH(nil, 'world_builder_edit', 'collision_toggle')", "wb_col_toggle")
		menu:addLine(i18n.get("uiWbCollisionToShape"), "lua", "runAH(nil, 'world_builder_edit', 'collision_to_shape')", "wb_col_to_shape")
		menu:addLine(i18n.get("uiWbCollisionFit"), "lua", "runAH(nil, 'world_builder_edit', 'collision_fit')", "wb_col_fit")
	end
	launchContextMenuInGame("ui:interface:world_builder_menu")
end

------------------------------------------------------------------------------------------------------------
-- shapes: Ark's shape list, the character's categories and the palette tree

-- One request to Ark at a time, in the hidden WebIG group: Ark answers each with one call, onShapeCatalog,
-- onShapeFlags or onShapeLink. quiet leaves out the message when another one still waits.
-- asked: what the reply names, for a reply that comes when the client no longer shows it (onShapeLink). fields: the
-- {name, value} pairs posted to url besides the token (SceneEditor:postTo).
-- Returns whether it posted.
function WorldBuilder:sendArkRequest(url, kind, quiet, asked, fields)
	self:releaseEndedRequest()
	if self.request and not self:requestLost() then
		if not quiet then
			message("uiWbArkBusy")
		end
		return false
	end
	self.request = {url = url, kind = kind, asked = asked, open = SceneEditor.openId, time = nltime.getLocalTime()}
	SceneEditor:postTo(ArkRequest, url, fields)
	return true
end

-- Ark drops the replies of an opening that ended (inScene), so a request of one waits for nothing; but its catalogue,
-- guild list or flags reply may still come while its page loads, and would end a request sent since: the request
-- keeps the slot until the page is idle and then goes quietly. True when it went.
function WorldBuilder:releaseEndedRequest()
	if self.request == nil or self.request.open == SceneEditor.openId or isWorldBuilderBrowsing(ArkRequest) then
		return false
	end
	-- the picker waits for nothing either
	if self.request.kind == "guilds" then
		self.guildPicker = false
	elseif self.request.kind == "link" and self.request.asked.scene == SceneEditor.sceneId then
		-- Ark may have stored it, and someone else another since: it goes again only by hand (restoreLinks)
		self.request.asked.failed = true
	end
	self.request = nil
	return true
end

-- Lets the next request go once the one out is over: with the cursor's line, and at the end of its page (ended) also
-- while the builder is closed
function WorldBuilder:nextArkRequest(ended)
	-- the scene Ark has open now asks its catalogue once the request of the one before has gone
	if self:releaseEndedRequest() then
		self:requestCatalog()
	end
	-- a request Ark leaves unanswered shows its message without a click
	if self:requestLost(ended) then
		self:paletteChanged()
	end
	self:sendLinks()
end

-- a request Ark did not answer in time, or whose page ended without an answer (ended); Retry sends the catalogue's
-- again. One of an opening that ended has no time (releaseEndedRequest).
function WorldBuilder:requestLost(ended)
	-- a transfer still running brings its reply before that of any request sent after it, on the same page
	if self.request == nil or self.request.open ~= SceneEditor.openId or
		not ended and nltime.getLocalTime() - self.request.time < ArkRequestTimeout or isWorldBuilderBrowsing(ArkRequest) then
		return false
	end
	if self.request.kind == "catalog" then
		self.catalogLost = SceneEditor.baseUrl
		self.catalogRefusal = nil
	end
	-- the picker closes, so one click on Guild islands asks again
	if self.request.kind == "guilds" then
		self.guildPicker = false
	end
	-- Ark may have stored the change all the same: the flags wait for the next catalogue as after a refusal that could not
	-- read them back (onArkRefused), a link may be sent again as it was (typedLink)
	if self.request.kind == "flags" then
		self.flagsUnknown[self.request.asked.file] = true
		self.catalogStale = SceneEditor.baseUrl
	elseif self.request.kind == "link" then
		self.request.asked.failed = true
	end
	self.request = nil
	self.redraw = true
	message("uiWbArkNoAnswer")
	return true
end

-- A reply ends a request of its own kind only, which it returns: the reply of an older request that lost its slot leaves
-- the one sent since waiting. A link that waited takes the slot.
function WorldBuilder:endRequest(kind)
	local request = self.request
	if request and request.kind == kind then
		self.request = nil
		self:sendLinks()
		return request
	end
end

-- Ark's list of what this character may place in the scene Ark has open; Ark can open another scene while the
-- builder is open, so refresh asks again when the url changes
function WorldBuilder:requestCatalog()
	if SceneEditor.openId == nil or self.catalogLost == SceneEditor.baseUrl
		or self.catalogUrl == SceneEditor.baseUrl and self.catalogStale ~= SceneEditor.baseUrl then
		return
	end
	-- its own request out: a timeout offers Retry (requestLost) instead of a second request
	if self.request and self.request.kind == "catalog" and self.request.open == SceneEditor.openId then
		if self:requestLost() then
			self:showPalette()
		end
		return
	end
	self:sendArkRequest(SceneEditor.baseUrl.."_ShapeList", "catalog", true)
	-- the palette waits for it, and leaves the list of another scene
	self.categoryList = nil
	self:showPalette()
end

-- why Ark's list did not come, with the link that asks for it again; nil while it may still come
function WorldBuilder:catalogRetry()
	if self.catalogLost == SceneEditor.baseUrl then
		return warning(escape(self.catalogRefusal or T("uiWbArkNoAnswer"))).." "..link(T("uiWbRetry"), "WorldBuilder:retryCatalog()")
	end
end

function WorldBuilder:retryCatalog()
	self:clearRefusal()
	self.catalogLost = nil
	self:requestCatalog()
end

-- Ark's reply to _ShapeList; a reply for the scene Ark had open before is dropped
function WorldBuilder:onShapeCatalog(t)
	local request = self.request
	-- a late reply for another scene, after its request timed out, leaves this scene's request waiting; Ark sends 0
	-- outside a scene
	if tonumber(t.sceneId) ~= (tonumber(SceneEditor.sceneId) or 0) and request and request.open == SceneEditor.openId then
		return
	end
	-- a late reply of this opening's catalogue leaves a guild list or link request sent since waiting
	self:endRequest("catalog")
	if request == nil or request.open ~= SceneEditor.openId then
		-- the scene Ark has open now still needs its list
		self:requestCatalog()
		return
	end
	t.shapeFlags = t.shapeFlags or {}
	self.catalog = t
	self.catalogUrl = SceneEditor.baseUrl
	-- a list taken late, while another request held the slot, leaves no Retry for its own timeout behind; the list
	-- is the one a refusal that could not read the flags back asked for
	self.catalogLost = nil
	self.catalogStale = nil
	self.flagsUnknown = {}
	-- the palette asks ShowAllFiles of this catalogue, which the builder reads only once a frame
	readWorldBuilderScene()
	self.catalogFiles = {}
	for _, section in ipairs(t.sections) do
		for _, file in ipairs(section.shapes) do
			self.catalogFiles[file] = true
		end
	end
	-- an armed shape the new list does not allow is no longer placed
	if self.placing and not self:isPlaceable(self.placing) then
		self:setPlacing(nil)
	end
	self:paletteChanged()
	-- the link fields of the selection wait for it (showLinks)
	self.redraw = true
end

-- the catalogue of the scene Ark has open; its url outlives the opening (endCharacterSession, Ark's _Exit)
function WorldBuilder:hasCatalog()
	return self.catalog ~= nil and SceneEditor.openId ~= nil and self.catalogUrl == SceneEditor.baseUrl
end

-- Outside an Ark scene the builder places what the client has. In one, anyFile places any file whose name Ark stores;
-- otherwise only the files of Ark's list that Ark lets players place (gi_active).
function WorldBuilder:isPlaceable(file)
	-- until the search paths are read again a package's file of the name would load instead
	if self.userFiles and self.userFiles.rescan and self.userFiles.names[file:lower()] then
		return false
	end
	if SceneEditor.openId == nil then
		return true
	end
	if not (self:hasCatalog() and isArkFileName(file)) then
		return false
	end
	if self.catalog.anyFile then
		return true
	end
	-- Ark's list is in lower case; a row typed in its text views keeps the case typed, and Ark takes both
	local name = file:lower()
	local flags = self.catalog.shapeFlags[name]
	return self.catalogFiles[name] == true and (flags == nil or flags.gi == 1)
end

------------------------------------------------------------------------------------------------------------
-- the character's categories, favourites, recent shapes and tags, and the colours of Ark's groups (readWorldBuilderShapes)

-- the attributes a record needs, by node
local ShapeRecords = {category = {"id"}, own = {"n", "name"}, member = {"file"}, favourite = {"file"}, recent = {"file"}, tag = {"file", "name"},
	order = {"category"}, group_color = {"scene", "row", "color"}}
-- every attribute saveShapeData writes, by node
local ShapeAttributes = {category = {id = true, name = true, deleted = true, open = true}, own = {n = true, name = true, open = true},
	member = {file = true, category = true, own = true, removed = true}, favourite = {file = true}, recent = {file = true},
	tag = {file = true, name = true}, order = {category = true}, group_color = {scene = true, row = true, color = true}}

local function isKnownRecord(record)
	local known = ShapeAttributes[record.node]
	if known == nil then
		return false
	end
	for key in pairs(record) do
		if key ~= "node" and not known[key] then
			return false
		end
	end
	return true
end

-- the number of an own category: a whole one, so newCategory's highest + 1 is a new one
local function ownNumber(text)
	local n = tonumber(text)
	if n and n == math.floor(n) and n + 1 ~= n then
		return n
	end
end

local function hasAll(record, keys)
	for _, key in ipairs(keys) do
		if record[key] == nil then
			return false
		end
	end
	return true
end

-- Read on the first open: the Lua state starts again for each character. A damaged record is left out.
function WorldBuilder:loadShapeData()
	local data = {categories = {}, own = {}, favourites = {}, recent = {}, tags = {}, order = {}, groupColors = {}}
	local records = readWorldBuilderShapes(false)
	-- a file that is there but cannot be read is kept: saving now would replace it with this session's changes only
	local unreadable = records == false
	records = records or {}
	local dropped = 0
	local members = {}
	for _, record in ipairs(records) do
		local keys = ShapeRecords[record.node]
		if not isKnownRecord(record) then
			-- a node or an attribute of another client, which a save would cut
			unreadable = true
		elseif not hasAll(record, keys) or (record.node == "own" and (ownNumber(record.n) == nil or data.own[ownNumber(record.n)]))
			or (record.node == "category" and data.categories[record.id])
			or (record.node == "group_color" and not (tonumber(record.scene) and tonumber(record.row) and tonumber(record.color))) then
			-- a second record of a number or id would take the place of the first one
			dropped = dropped + 1
		elseif record.node == "category" then
			data.categories[record.id] = {name = record.name, deleted = record.deleted == "1", open = record.open == "1", added = {}, removed = {}}
		elseif record.node == "own" then
			data.own[ownNumber(record.n)] = {name = record.name, open = record.open == "1", added = {}}
		elseif record.node == "member" then
			table.insert(members, record)
		elseif record.node == "favourite" then
			data.favourites[record.file] = true
		elseif record.node == "recent" then
			table.insert(data.recent, record.file)
		elseif record.node == "order" then
			table.insert(data.order, record.category)
		elseif record.node == "group_color" then
			data.groupColors[tonumber(record.row)] = {scene = tonumber(record.scene), color = tonumber(record.color)}
		else
			data.tags[record.file] = data.tags[record.file] or {}
			data.tags[record.file][record.name] = true
		end
	end
	-- members after their categories, whatever the order in the file
	for _, record in ipairs(members) do
		local category = record.own and data.own[ownNumber(record.own)] or (record.category and data.categories[record.category])
		if category == nil then
			dropped = dropped + 1
		elseif record.removed == "1" and category.removed then
			category.removed[record.file] = true
		else
			category.added[record.file] = true
		end
	end
	-- a damaged record left out would be lost by a save as well
	if dropped > 0 then
		debugInfo("world_builder_shapes: "..dropped.." damaged records left out")
	end
	self.shapeFileUnreadable = unreadable or dropped > 0
	if self.shapeFileUnreadable then
		message("uiWbShapesFileUnreadable")
	end
	self.shapeData = data
	self:loadView()
end

-- What the lists show has a file of its own: the groups folded in the scene list, and whether the order of the categories
-- was put right. A client without them takes a record it does not know in the shape list's file for one a save would cut,
-- and saves nothing to it.
function WorldBuilder:loadView()
	local records = readWorldBuilderShapes(true)
	-- a damaged file does not tell that the order was put right already
	self.folded, self.orderMoved = {}, records == false
	for _, record in ipairs(records or {}) do
		if record.node == "order_moved" then
			self.orderMoved = true
		elseif record.group then
			self.folded[record.scene.."|"..record.group] = true
		end
	end
	-- without a file to save the order to, the next login puts it right
	if self.orderMoved or self.shapeFileUnreadable then
		return
	end
	-- an order saved before Favourites and Recent stood first, once
	local data = self.shapeData
	if #data.order > 0 then
		local order = {Favourites, Recent}
		for _, key in ipairs(data.order) do
			if key ~= Favourites and key ~= Recent and key ~= AllShapes and key ~= ClientFiles then
				table.insert(order, key)
			end
		end
		table.insert(order, AllShapes)
		table.insert(order, ClientFiles)
		data.order = order
		self:saveShapeData()
	end
	self.orderMoved = true
	self:saveView()
end

function WorldBuilder:saveView()
	local records = {}
	if self.orderMoved then
		table.insert(records, {node = "order_moved"})
	end
	for key in pairs(self.folded) do
		local scene, group = key:match("^(%d+)|(.*)$")
		table.insert(records, {node = "folded", scene = scene, group = group})
	end
	saveWorldBuilderShapes(records, true)
end

local function flag(on)
	return on and "1" or nil
end

function WorldBuilder:saveShapeData()
	if self.shapeFileUnreadable then
		return
	end
	local data = self.shapeData
	local records = {}
	for id, category in pairs(data.categories) do
		table.insert(records, {node = "category", id = id, name = category.name, deleted = flag(category.deleted), open = flag(category.open)})
		for file in pairs(category.added) do
			table.insert(records, {node = "member", category = id, file = file})
		end
		for file in pairs(category.removed) do
			table.insert(records, {node = "member", category = id, file = file, removed = "1"})
		end
	end
	for n, category in pairs(data.own) do
		table.insert(records, {node = "own", n = tostring(n), name = category.name, open = flag(category.open)})
		for file in pairs(category.added) do
			table.insert(records, {node = "member", own = tostring(n), file = file})
		end
	end
	for file in pairs(data.favourites) do
		table.insert(records, {node = "favourite", file = file})
	end
	for _, file in ipairs(data.recent) do
		table.insert(records, {node = "recent", file = file})
	end
	for file, tags in pairs(data.tags) do
		for tag in pairs(tags) do
			table.insert(records, {node = "tag", file = file, name = tag})
		end
	end
	for _, key in ipairs(data.order) do
		table.insert(records, {node = "order", category = key})
	end
	for row, group in pairs(data.groupColors) do
		table.insert(records, {node = "group_color", scene = tostring(group.scene), row = tostring(row), color = tostring(group.color)})
	end
	saveWorldBuilderShapes(records, false)
end

-- the record of a category; a default or special one without changes gets an empty one
function WorldBuilder:categoryRecord(category)
	if category.own then
		return self.shapeData.own[category.own]
	end
	local record = self.shapeData.categories[category.key]
	if record == nil then
		record = {added = {}, removed = {}}
		self.shapeData.categories[category.key] = record
	end
	return record
end

-- after a change of the character's data: written at once, the file is small and a crash keeps the change
function WorldBuilder:dataChanged()
	self:saveShapeData()
	self:paletteChanged()
end

function WorldBuilder:paletteChanged()
	self.categoryList = nil
	self:showPalette()
end

------------------------------------------------------------------------------------------------------------
-- categories

local function sortedKeys(set)
	local list = {}
	for key in pairs(set) do
		table.insert(list, key)
	end
	table.sort(list)
	return list
end

local function fileName(path)
	return path:match("[^/\\]+$")
end

-- whether the client loads the file from a folder; fileLookup answers "" for one it does not know and
-- "<package>@<file>" for one of a package. A file under another name is a remapped one, which a folder does not change.
local function isFolderFile(file)
	local found = fileLookup(file)
	return found ~= "" and not found:lower():find("@"..file:lower(), 1, true)
end

-- The shapes and effects of the user folder and the folders in it, as the client mounts them at its start (init.cpp
-- addPreDataPaths). One the client does not load from a folder came since: the search paths are read again
-- (rescanUserFolder).
function WorldBuilder:readUserFiles()
	local shapes, fx, names = {}, {}, {}
	local rescan = false
	for _, path in pairs(getPathContent("user", true)) do
		local file = fileName(path)
		local name = file:lower()
		local list = (name:find("%.shape$") and shapes) or (name:find("%.ps$") and fx) or nil
		if list and not names[name] then
			names[name] = true
			table.insert(list, file)
			-- one is enough, as fileLookup warns of each unknown one
			rescan = rescan or not isFolderFile(file)
		end
	end
	table.sort(shapes)
	table.sort(fx)
	self.userFiles = {shapes = shapes, fx = fx, names = names, rescan = rescan}
end

-- each frame until the client has no file to load, which looks up its path in the table this builds anew
function WorldBuilder:rescanUserFolder()
	if addSearchPathUser() then
		self.userFiles.rescan = false
		self.shapeFiles = nil
		self:showPalette()
	end
end

-- Ark's sections in Ark's order; with anyFile also the user folder as Ark's own list had it and, with ShowAllFiles,
-- every client file; nil while Ark's list has not come. Ids the client makes start with "*", which Ark's never do.
function WorldBuilder:defaultCategories()
	if SceneEditor.openId == nil then
		return {}
	end
	if not self:hasCatalog() then
		return nil
	end
	local list = {}
	for _, section in ipairs(self.catalog.sections) do
		table.insert(list, {id = section.id, name = section.name, files = section.shapes})
	end
	if self.catalog.anyFile then
		table.insert(list, {id = "*user", name = T("uiWbUserShapes"), files = self.userFiles.shapes})
		table.insert(list, {id = "*user_fx", name = T("uiWbUserFx"), files = self.userFiles.fx})
		if worldBuilderAllows("ShowAllFiles") then
			table.insert(list, {id = ClientFiles, name = T("uiWbAllClientFiles"), files = self.shapeFiles})
		end
	end
	return list
end

local function placeOf(keys, key)
	for i, other in ipairs(keys) do
		if other == key then
			return i
		end
	end
end

-- The categories' keys in the character's order (world_builder_sort.lua). One it does not name, as a section new in Ark or
-- all of them with an order made outside its scenes, comes after the one before it in list.
local function orderedKeys(list, order)
	local keys = {}
	for _, key in ipairs(order) do
		if not placeOf(keys, key) then
			table.insert(keys, key)
		end
	end
	local before = 0
	for _, category in ipairs(list) do
		local place = placeOf(keys, category.key)
		if place == nil then
			place = before + 1
			table.insert(keys, place, category.key)
		end
		before = place
	end
	return keys
end

-- The tree's categories in the character's order, without one Favourites, Recent, Ark's sections, the character's own and
-- last all client files, which are All shapes outside an Ark scene. Each is {key, name, lower, files, kind ("special",
-- "default", "own"), own (its number), default (its files as a set), deleted}. Deleted defaults go to
-- self.hiddenCategories.
function WorldBuilder:categories()
	if self.categoryList then
		return self.categoryList
	end
	-- where any file may be placed, once per opening of the builder (onOpen)
	if self.userFiles == nil and (SceneEditor.openId == nil or self:hasCatalog() and self.catalog.anyFile) then
		self:readUserFiles()
	end
	local data = self.shapeData
	local list = {}
	table.insert(list, {key = Favourites, name = T("uiWbFavourites"), files = sortedKeys(data.favourites), kind = "special"})
	table.insert(list, {key = Recent, name = T("uiWbRecent"), files = data.recent, kind = "special"})
	local defaults = self:defaultCategories()
	for _, default in ipairs(defaults or {}) do
		local record = data.categories[default.id] or {added = {}, removed = {}}
		local set = {}
		local files = {}
		for _, file in ipairs(default.files) do
			set[file] = true
			if not record.removed[file] then
				table.insert(files, file)
			end
		end
		for file in pairs(record.added) do
			if not set[file] then
				table.insert(files, file)
			end
		end
		-- Ark's own are in this order already
		if next(record.added) then
			table.sort(files)
		end
		table.insert(list, {key = default.id, name = record.name or default.name, files = files, kind = "default", default = set,
			changed = record.name ~= nil or next(record.added) ~= nil or next(record.removed) ~= nil, deleted = record.deleted})
	end
	local everything = list[#list].key == ClientFiles and table.remove(list) or nil
	for _, n in ipairs(sortedKeys(data.own)) do
		local record = data.own[n]
		table.insert(list, {key = "own:"..n, own = n, name = record.name, files = sortedKeys(record.added), kind = "own"})
	end
	if SceneEditor.openId == nil then
		everything = {key = AllShapes, name = T("uiWbAllShapes"), files = self.shapeFiles, kind = "special"}
	end
	table.insert(list, everything)
	local byKey = {}
	for _, category in ipairs(list) do
		category.lower = toLowerUtf8(category.name)
		byKey[category.key] = category
	end
	self.categoryKeys = orderedKeys(list, data.order)
	self.categoryList, self.hiddenCategories = {}, {}
	-- the order keeps the keys of categories that are not here now
	for _, key in ipairs(self.categoryKeys) do
		if byKey[key] then
			table.insert(byKey[key].deleted and self.hiddenCategories or self.categoryList, byKey[key])
		end
	end
	if self.sorting then
		self:dropLostMarks()
	end
	return self.categoryList
end

function WorldBuilder:isOpen(category)
	local record = category.own and self.shapeData.own[category.own] or self.shapeData.categories[category.key]
	return record ~= nil and record.open
end

function WorldBuilder:toggleCategory(i)
	local category = self.categoryList[i]
	if category then
		local record = self:categoryRecord(category)
		record.open = not record.open
		self.current = category.key
		self:saveShapeData()
		self:showPalette()
	end
end

-- The right click on the palette: the armed shape goes, and over the list its menu opens with the sort mode, on the head of
-- a category also with what can be done with it. The head is looked up first, as disarming draws the list anew. A drag of
-- the sort mode ends as on Esc. The interface may send one click twice, so the second one changes nothing.
function WorldBuilder:categoryMenu()
	-- under a left button still down (followDrag)
	if self.pressed then
		if self.drop then
			self:cancelSorting()
		end
		return
	end
	self.menuCategory = self.categoryRows[self:paletteRowAt(getMousePos())]
	self:disarmPlacing()
	if not inside(getUI(Shapes.."shape_list"), getMousePos()) then
		return
	end
	local category = self:chosenCategory()
	local entries = {{self.sorting and "uiWbSortDone" or "uiWbSort", "toggleSorting()"}}
	-- All shapes, Favourites and Recent only have a place
	if category and category.kind ~= "special" then
		table.insert(entries, {"uiWbRename", "renameCategory()"})
		table.insert(entries, {"uiWbAddMarked", "addMarked()"})
		table.insert(entries, {"uiWbRemoveMarked", "removeMarked()"})
		if category.changed then
			table.insert(entries, {"uiWbResetCategory", "resetCategory()"})
		end
		table.insert(entries, {"uiWbDeleteCategory", "deleteCategory()"})
	end
	local menu = emptyMenu(180)
	for i, entry in ipairs(entries) do
		menu:addLine(i18n.get(entry[1]), "lua", "WorldBuilder:"..entry[2], "wb_category_"..i)
	end
	launchContextMenuInGame("ui:interface:world_builder_menu")
end

-- the palette's row of a head or a shape at x, y (treeHtml), 0 where none is; the html's table has one cell for each row
function WorldBuilder:paletteRowAt(x, y)
	if inside(getUI(Shapes.."shape_list"), x, y) then
		local cells = getUI(Shapes.."shape_list:text_list:GLA:TABLE0")
		for row = 1, self.treeEnd do
			if inside(cells:getGroup(row - 1), x, y) then
				return row
			end
		end
	end
	return 0
end

function WorldBuilder:categoryOf(key)
	for _, category in ipairs(self:categories()) do
		if category.key == key then
			return category
		end
	end
end

-- the category the menu was opened for, by its key: Ark's catalogue may have changed the list meanwhile. nil once the
-- shapes' window went under the menu.
function WorldBuilder:chosenCategory()
	return getUI("ui:interface:world_builder_shapes").active and self:categoryOf(self.menuCategory) or nil
end

-- it takes the marked shapes
function WorldBuilder:newCategory()
	self:askCategoryName(T("uiWbNewCategoryName"), function(name)
		local n = 1
		for k in pairs(self.shapeData.own) do
			n = math.max(n, k + 1)
		end
		local added = {}
		for file in pairs(self.marked) do
			added[file] = true
		end
		self.shapeData.own[n] = {name = name, open = true, added = added}
		self.current = "own:"..n
		self:dataChanged()
	end)
end

function WorldBuilder:renameCategory()
	local category = self:chosenCategory()
	if category then
		self:askCategoryName(category.name, function(name)
			self:categoryRecord(category).name = name
			self:dataChanged()
		end)
	end
end

-- an own category or one of Ark's sections takes the file
function WorldBuilder:addFile(category, file)
	local record = self:categoryRecord(category)
	if category.default and category.default[file] then
		record.removed[file] = nil
	else
		record.added[file] = true
	end
end

function WorldBuilder:removeFile(category, file)
	local record = self:categoryRecord(category)
	record.added[file] = nil
	if category.default and category.default[file] then
		record.removed[file] = true
	end
end

-- the menu's category for a change with the marked shapes; without any it says how to mark
function WorldBuilder:markedTarget()
	if next(self.marked) == nil then
		message("uiWbMarkFirst")
		return nil
	end
	return self:chosenCategory()
end

function WorldBuilder:addMarked()
	local category = self:markedTarget()
	if category == nil then
		return
	end
	for file in pairs(self.marked) do
		self:addFile(category, file)
	end
	self:dataChanged()
end

function WorldBuilder:removeMarked()
	local category = self:markedTarget()
	if category == nil then
		return
	end
	for file in pairs(self.marked) do
		self:removeFile(category, file)
	end
	self:dataChanged()
end

-- back to Ark's section; the open state stays
function WorldBuilder:resetCategory()
	local category = self:chosenCategory()
	if category and category.kind == "default" then
		self.shapeData.categories[category.key] = {open = self:isOpen(category), added = {}, removed = {}}
		self:dataChanged()
	end
end

-- The question's buttons run action handlers, so what it confirms waits here; the question keeps its case, as it names
-- groups, files and Ark
function WorldBuilder:confirm(text, action)
	runAH(nil, "enter_modal", "group="..Question)
	self.confirmed = action
	local question = ucstring()
	question:fromUtf8(text)
	getUI(Question..":text").uc_hardtext = question
	getUI(Question..":name").active = false
	getUI(Question..":ok_cancel").active = true
	getUI(Question..":save_close").active = false
end

-- The question just asked is the one before a close: Save and Enter save first, Close runs what it confirms
function WorldBuilder:offerSave()
	self.unsaved = self.confirmed
	self.confirmed = function() self:saveAndClose() end
	getUI(Question..":ok_cancel").active = false
	getUI(Question..":save_close").active = true
end

function WorldBuilder:runUnsaved()
	self.confirmed = self.unsaved
	self:runConfirmed()
end

-- the question with a field for a category's name, which goes to the action
function WorldBuilder:askCategoryName(name, action)
	self:confirm(T("uiWbCategoryName"), action)
	getUI(Question..":name").active = true
	local field = getUI(Question..":name:eb")
	field.input_string = name
	field:setFocusOnText()
	field:setSelectionAll()
end

-- OK and Enter; an empty name field keeps the question open
function WorldBuilder:runConfirmed()
	local name = getUI(Question..":name").active and getUI(Question..":name:eb").input_string
	if name == "" then
		-- Enter took the keyboard from it
		getUI(Question..":name:eb"):setFocusOnText()
		return
	end
	local action = self.confirmed
	-- taken before the close, which cancels a question left open
	self.confirmed = nil
	disableModalWindow()
	action(name)
end

-- every close of the question (on_deactive); after OK or Enter runConfirmed has already taken the action
function WorldBuilder:cancelConfirmed()
	if self.confirmed == nil then
		return
	end
	self.confirmed = nil
	self:refresh()
end

function WorldBuilder:deleteCategory()
	local category = self:chosenCategory()
	if category == nil then
		return
	end
	self:confirm(string.format(T("uiWbConfirmDelete"), category.name), function()
		if category.own then
			self.shapeData.own[category.own] = nil
			-- a new one may get its number
			local place = placeOf(self.shapeData.order, category.key)
			if place then
				table.remove(self.shapeData.order, place)
			end
		else
			self:categoryRecord(category).deleted = true
		end
		self.current = AllShapes
		self:dataChanged()
	end)
end

function WorldBuilder:restoreCategory(k)
	local category = self.hiddenCategories[k]
	if category then
		self:categoryRecord(category).deleted = nil
		self:dataChanged()
	end
end

-- every category back to Ark's; favourites, recent and tags stay
function WorldBuilder:resetAllCategories()
	self:confirm(T("uiWbConfirmResetAll"), function()
		self.shapeData.categories = {}
		self.shapeData.own = {}
		self.shapeData.order = {}
		self.current = AllShapes
		self:dataChanged()
	end)
end

------------------------------------------------------------------------------------------------------------
-- search and the tree

-- the lower case names, made once per file for the search, which is lower case too (showPalette)
function WorldBuilder:lowerName(file)
	local lower = self.lowerNames[file]
	if lower == nil then
		lower = toLowerUtf8(file)
		self.lowerNames[file] = lower
	end
	return lower
end

-- a tag of the file that starts with the word
function WorldBuilder:hasTag(file, word)
	for tag in pairs(self.shapeData.tags[file] or {}) do
		if tag:sub(1, #word) == word then
			return true
		end
	end
	return false
end

-- Every word must hit; 1 the exact name, 2 its start, 3 a part of it, 4 a tag or the category name; a "#" word hits
-- tags only. nil without a hit.
function WorldBuilder:searchRank(file, words, category)
	local lower = self:lowerName(file)
	local rank = 0
	for _, word in ipairs(words) do
		local hit
		if word:sub(1, 1) == "#" then
			hit = self:hasTag(file, word:sub(2)) and 4
		elseif lower == word or lower:match("^(.*)%.[^.]*$") == word then
			hit = 1
		elseif lower:sub(1, #word) == word then
			hit = 2
		elseif lower:find(word, 1, true) then
			hit = 3
		elseif self:hasTag(file, word) or category.lower:find(word, 1, true) then
			hit = 4
		end
		if not hit then
			return nil
		end
		rank = math.max(rank, hit)
	end
	return rank
end

-- the files of a category the search keeps, best first
function WorldBuilder:searchHits(category, words)
	local hits = {}
	for _, file in ipairs(category.files) do
		local rank = self:searchRank(file, words, category)
		if rank then
			table.insert(hits, {file = file, rank = rank})
		end
	end
	table.sort(hits, function(a, b)
		return a.rank < b.rank or (a.rank == b.rank and a.file < b.file)
	end)
	local files = {}
	for k, hit in ipairs(hits) do
		files[k] = hit.file
	end
	return files
end

-- A shape row: its name (grey when not placeable here), the marked ones lit, the favourite star on the right. The sort mode
-- shows what is marked in this category as selected.
function WorldBuilder:shapeRowHtml(i, file)
	local shown = shownFile(file)
	local cut = fitted(shown, self.paletteRow - ShapeIndent - textWidth("★"))
	local name = escape(cut)
	if not self:isPlaceable(file) then
		name = grey(name)
	end
	local star = self.shapeData.favourites[file] and "<font color='"..Selected.."'>★</font>" or "☆"
	local marked = self.marked[file] ~= nil and (not self.sorting or self.marked[file] == self.paletteKeys[i])
	return listRow(link(name, "WorldBuilder:clickShape("..i..", isCtrlDown())", cut ~= shown and shown), self.sorting and marked or not self.sorting and file == self.preview,
		link(star, "WorldBuilder:toggleFavourite("..i..")"), marked, ShapeIndent)
end

-- The tree: a header per category, the open ones with their shapes. While searching, every category with hits
-- is shown open and the empty ones are left out; the saved open state does not change. Shape rows come in pages
-- of PaletteLines, the headers on every page. A drag of the sort mode shows the headers of all alone (dragFromList).
function WorldBuilder:treeHtml(categories, words, catWord)
	local headsOnly = self.listOffset ~= nil
	local searching = not headsOnly and (#words > 0 or catWord ~= nil)
	self.searching = searching
	local rows = {}
	self.paletteRow = rowWidth("ui:interface:world_builder_shapes", "shape_list")
	-- by row: the category of each header and which of paletteRows a shape is (paletteRowAt)
	self.categoryRows, self.shapeRows = {}, {}
	if SceneEditor.openId and (not self:hasCatalog() or self.catalogStale == SceneEditor.baseUrl) then
		table.insert(rows, listRow(T("uiWbWaitingArk").." "..(self:catalogRetry() or "")))
	end
	local first = headsOnly and 0 or (self.page - 1) * PaletteLines
	local total = 0
	-- the shapes of all pages and the category each is listed in
	self.paletteRows, self.paletteKeys = {}, {}
	for i, category in ipairs(categories) do
		local files = category.files
		if searching then
			files = (catWord == nil or category.lower:find(catWord, 1, true)) and self:searchHits(category, words) or {}
		end
		if not searching or #files > 0 then
			local open = searching or not headsOnly and self:isOpen(category)
			local current = category.key == self.current
			-- a search shows every category with hits open, so a click there would only change the saved state unseen
			local action = not searching and "WorldBuilder:toggleCategory("..i..")" or nil
			local arrow, count = open and "▾ " or "▸ ", tostring(#files)
			local name = cutName(category.name, self.paletteRow - textWidth(arrow) - textWidth(count), action)
			table.insert(rows, listRow((action and link(arrow, action) or arrow)..name, current, action and link(grey(count), action) or grey(count)))
			self.categoryRows[#rows] = category.key
			if open then
				for _, file in ipairs(files) do
					total = total + 1
					self.paletteRows[total], self.paletteKeys[total] = file, category.key
					if total > first and total <= first + PaletteLines then
						table.insert(rows, self:shapeRowHtml(total, file))
						self.shapeRows[#rows] = total
					end
				end
			end
		end
	end
	self.treeEnd = #rows
	-- a shorter tree (a collapse, removed shapes) goes back to its last page with rows
	if first > 0 and first >= total then
		self.page = math.max(1, math.ceil(total / PaletteLines))
		return self:treeHtml(categories, words, catWord)
	end
	if searching and total == 0 and (SceneEditor.openId == nil or self:hasCatalog()) then
		table.insert(rows, listRow(grey(T("uiWbNoShapeMatch"))))
	end
	if total > PaletteLines then
		table.insert(rows, pageRow(first, PaletteLines, total, "WorldBuilder:showPage("))
	end
	if not searching then
		if #self.hiddenCategories > 0 then
			table.insert(rows, listRow(grey(string.format(T("uiWbHiddenCategories"), #self.hiddenCategories))))
		end
		local restore = T("uiWbRestore")
		for k, category in ipairs(self.hiddenCategories) do
			local name = fitted(category.name, self.paletteRow - ShapeIndent - textWidth(restore))
			table.insert(rows, listRow(link(grey(escape(name)), "", category.name), false, link(restore, "WorldBuilder:restoreCategory("..k..")"), nil, ShapeIndent))
		end
		table.insert(rows, listRow(link(T("uiWbNewCategory"), "WorldBuilder:newCategory()").." | "..link(T("uiWbResetAll"), "WorldBuilder:resetAllCategories()")))
	end
	return ListTable..table.concat(rows).."</table>", total
end

-- Also the search box's onchange, which may come before the window first opens. The hits start at the top, and without a
-- search the list stands where it stood.
function WorldBuilder:onSearch()
	local rows = getUI(Shapes.."shape_list:text_list")
	local place = self.unsearched or {page = self.page, offset = rows.ofsy}
	self.unsearched = nil
	if getUI(Shapes.."search:eb").input_string:find("%S") then
		self.unsearched, place = place, {page = 1, offset = 0}
	end
	self.page = place.page
	self:showPalette()
	rows.ofsy = place.offset
end

function WorldBuilder:showPage(step)
	self.page = math.max(1, self.page + step)
	self:showPalette()
end

function WorldBuilder:showPalette()
	-- fillShapes draws it once it is shown, with its width
	if not getUI("ui:interface:world_builder_shapes").active then
		return
	end
	-- the client files come with ShowAllFiles, which changes with Ark's catalogue and the scene shown
	local allFiles = worldBuilderAllows("ShowAllFiles")
	if self.shapeFiles == nil or self.shapeFilesAll ~= allFiles then
		self.shapeFiles = getWorldBuilderShapeFiles()
		self.shapeFilesAll = allFiles
		self.categoryList = nil
	end
	if self.paletteOpen ~= SceneEditor.openId then
		self.paletteOpen = SceneEditor.openId
		self.categoryList = nil
	end
	-- a lost catalogue request shows its Retry
	self:requestLost()
	local search = toLowerUtf8(getUI(Shapes.."search:eb").input_string)
	getUI(Shapes.."search_hint").active = search == ""
	local words = {}
	local catWord
	for word in search:gmatch("%S+") do
		if word:sub(1, 4) == "cat:" then
			catWord = word:sub(5)
		else
			table.insert(words, word)
		end
	end
	local categories = self:categories()
	local html, total = self:treeHtml(categories, words, catWord)
	getUI(Shapes.."shape_list"):renderHtml(html)
	getUI(Shapes.."shapes_count").hardtext = string.format(T("uiWbShapesShown"), total)
	-- the shape clicked last, with its tags and flags
	showName(Shapes.."preview_name", self.preview and shownFile(self.preview) or "", self.paletteRow)
	self:showTags()
	self:showShapeFlags()
end

------------------------------------------------------------------------------------------------------------
-- marks, favourites, recent and tags

-- A click shows the shape's name, marks it alone, or with the brush on its kind (relatedShapes), and arms it, so it hangs
-- under the pointer until a click on the world places it; a click on the armed one puts it away, also while placing is
-- refused. Ctrl adds the shape to the marked ones or takes it out, and leaves the armed one. The sort mode only marks.
function WorldBuilder:clickShape(i, add)
	local file = self.paletteRows[i]
	if file == nil then
		return
	end
	if self.sorting then
		self:markShape(i)
		return
	end
	if add then
		self.marked[file] = not self.marked[file] or nil
	else
		-- the shape in hand may keep a size typed without Enter
		self:applyTyping()
		self.marked = self.brushOn and self:relatedShapes(file) or {[file] = true}
		-- the status bar tells why it was refused: a line in the list would push the rows away from under the pointer
		local refusal = self:placeRefusal(file)
		self:setStatusMessage(refusal and T(refusal) or "")
		self:setPlacing(file ~= self.placing and not refusal and file or nil)
	end
	self.preview = file
	self:showPalette()
end

function WorldBuilder:toggleFavourite(i)
	local file = self.paletteRows[i]
	if file then
		self.shapeData.favourites[file] = not self.shapeData.favourites[file] or nil
		self:dataChanged()
	end
end

function WorldBuilder:addRecent(files)
	local recent, known = {}, {}
	for _, list in ipairs({files, self.shapeData.recent}) do
		for _, file in ipairs(list) do
			if not known[file] and #recent < RecentShapes then
				known[file] = true
				table.insert(recent, file)
			end
		end
	end
	self.shapeData.recent = recent
	self:dataChanged()
end

-- the previewed shape's tags, each with its remove link
function WorldBuilder:showTags()
	local html = "<style>"..LinkStyle.."</style><table cellspacing='0' cellpadding='0'><tr><td>"
	self.tagRows = {}
	local width = rowWidth("ui:interface:world_builder_shapes", "tags") - textWidth(" ×")
	for _, tag in ipairs(sortedKeys(self.preview and self.shapeData.tags[self.preview] or {})) do
		table.insert(self.tagRows, tag)
		html = html..cutName("#"..tag, width).." "..link("×", "WorldBuilder:removeTag("..#self.tagRows..")").."&nbsp; "
	end
	getUI(Shapes.."tags"):renderHtml(html.."</td></tr></table>")
end

function WorldBuilder:showTagHint()
	getUI(Shapes.."tag_hint").active = getUI(Shapes.."tag_text:eb").input_string == ""
end

-- Enter in the tag field: the tag goes to the marked shapes, or the previewed one; tags are lower case letters (also
-- accented and Cyrillic ones, whose UTF-8 bytes are 0x80 and up), digits, "_" and "-", so a "#" search finds them as
-- typed
function WorldBuilder:addTag()
	local tag = toLowerUtf8(getUI(Shapes.."tag_text:eb").input_string):gsub("[^%w_%-\128-\255]", "")
	local files = next(self.marked) and self.marked or (self.preview and {[self.preview] = true} or {})
	if tag == "" or next(files) == nil then
		return
	end
	getUI(Shapes.."tag_text:eb").input_string = ""
	self:showTagHint()
	for file in pairs(files) do
		self.shapeData.tags[file] = self.shapeData.tags[file] or {}
		self.shapeData.tags[file][tag] = true
	end
	self:dataChanged()
end

function WorldBuilder:removeTag(k)
	local tags = self.preview and self.shapeData.tags[self.preview]
	if tags and self.tagRows[k] then
		tags[self.tagRows[k]] = nil
		if next(tags) == nil then
			self.shapeData.tags[self.preview] = nil
		end
		self:dataChanged()
	end
end

------------------------------------------------------------------------------------------------------------
-- Ark's flags of a shape file and links of a stored shape

-- The flags belong to the file in Ark's shape table, for every scene, so they sit with the previewed file and are
-- no undo step. Ark sends them only for the files it may switch.
function WorldBuilder:showShapeFlags()
	local file = self.preview
	local catalog = self:hasCatalog() and self.catalog.token and self.catalog
	local flags = file and catalog and not self.flagsUnknown[file] and catalog.shapeFlags[file]
	local function showSwitch(id, flag, allowed)
		getUI(Shapes.."flags:"..id).active = allowed == true
		getUI(Shapes.."flags:"..id..":on").active = (flags and flags[flag] == 1) == true
		-- of a shape without flags it stays, greyed: the list under it keeps its place whatever is clicked in it
		enableButton(Shapes.."flags:"..id, flags)
		return allowed == true
	end
	local active = showSwitch("active", "a", catalog and catalog.canFlagActive and worldBuilderAllows("EditShapeFlagActive"))
	local gi = showSwitch("gi", "gi", catalog and catalog.canFlagGi and worldBuilderAllows("EditShapeFlagGi"))
	local row = getUI(Shapes.."flags")
	row.active = active or gi
	local list = getUI(Shapes.."shape_list")
	local y = self:showBrush(row.active and row.y - row.h or row.y)
	list.h = list.h + y - list.y
	list.y = y
end

function WorldBuilder:askShapeFlag(name)
	local file = self.preview
	local flags = file and self:hasCatalog() and self.catalog.shapeFlags[file]
	if not flags then
		return
	end
	local value = flags[name] == 1 and 0 or 1
	-- "shape", not "name": the WebIG group adds the login as "name" to every request
	local url = SceneEditor.baseUrl.."_SetShapeFlags&shape="..encodeURLParam(file).."&flag="..name.."&value="..value
	-- the change is for the opening asked about, whose token the post sends, also when Ark opens the scene again while
	-- the question is open
	local open = SceneEditor.openId
	self:confirm(string.format(T("uiWbConfirmFlag"), shownFile(file)), function()
		-- a refusal of a request out while the question was open may have left the flags unknown
		if self.flagsUnknown[file] then
			message("uiWbFlagsUnknown")
		elseif open == SceneEditor.openId then
			self:sendArkRequest(url, "flags", false, {file = file, name = name, value = value})
		end
	end)
end

-- Ark's reply to _SetShapeFlags, with the flags it has now; unchanged flags mean Ark refused
function WorldBuilder:onShapeFlags(file, flags)
	-- the change of the request Ark took: one confirmed while it ran was refused as busy
	local request = self:endRequest("flags")
	if self.catalog then
		self.catalog.shapeFlags[file] = flags
	end
	if request and request.asked.file == file then
		if flags[request.asked.name] ~= request.asked.value then
			message("uiWbArkRefused")
			self.refusalShown = true
		else
			self:clearRefusal()
		end
	end
	-- a catalogue asked for while this request ran was refused as busy (refresh asks after the other replies)
	self:requestCatalog()
	self:paletteChanged()
end

-- Ark's answer when it refuses a request of the kind flags, link, guilds or catalog, with its reason. The link typed
-- stays in its fields to be put right. catalogStale: Ark may have stored the change but could not read back what it
-- holds; the catalogue stays shown, and the link being typed with it, while it is asked again
function WorldBuilder:onArkRefused(text, catalogStale, kind)
	-- a late refusal of another opening's catalogue leaves this one's request waiting
	if kind == "catalog" and not (self.request and self.request.kind == kind and self.request.open == SceneEditor.openId) then
		return
	end
	-- before the slot is free, which would send it again
	if kind == "link" and self.request and self.request.kind == kind then
		self.request.asked.failed = true
	end
	local request = self:endRequest(kind)
	if kind == "catalog" then
		-- Ark could not read the catalogue: Retry asks again, as after a lost request, instead of a request per refusal
		self.catalogLost = SceneEditor.baseUrl
		self.catalogRefusal = text
	elseif request and kind == "guilds" then
		-- the picker closes as when its request is lost, so one click asks again; a late refusal leaves a list shown since
		self.guildPicker = false
	elseif request and kind == "flags" and catalogStale then
		-- the flags of a file Ark may have switched are not the catalogue's until the next one
		self.flagsUnknown[request.asked.file] = true
	end
	if catalogStale then
		self.catalogStale = SceneEditor.baseUrl
	end
	self:showMessage(text)
	self.refusalShown = true
	self:paletteChanged()
	self:refresh()
end

-- The link rows of a scene shape selected alone, for a shape stored in Ark only: Ark keeps a stored link at every
-- save, so a change goes to Ark at once, and Ark needs a row for it. Returns what the line above the selection's values
-- says of the link, nil without a line.
function WorldBuilder:showLinks(object)
	local shape = object and object.type == "scene" and object.shape_id >= 0 and SceneEditor.Shapes[object.shape_id]
	local allowed = shape and self:hasCatalog() and self.catalog.canLinks and self.catalog.token and worldBuilderAllows("EditShapeLink")
	local links = getUI(Properties.."links")
	links.active = (allowed and shape.modified ~= "added") == true
	local groupId = links.active and SceneEditor.Groups[shape.group].props.groupId or nil
	local key = links.active and linkKey(groupId, shape.db_id) or nil
	-- the fields go to another shape before the keyboard's leaving was seen: a link typed goes to Ark all the same, one
	-- still being typed waits for its shape
	if self.linkRow and self.linkRow.key ~= key and self:linkTexts() ~= self.linkShown then
		self:takeTypedLink(self.editing == "links")
	end
	local typed = self.newLinks[key]
	-- a text being typed stays over a refresh and a load of the group; one left alone shows what the row has now
	if key and (self.linkRow == nil or self.linkRow.key ~= key or self:linkTexts() == self.linkShown) then
		local setup = typed or shape.setup
		getUI(Properties.."links:context:eb").input_string = setup.context or ""
		getUI(Properties.."links:url:eb").input_string = setup.url or ""
		self.linkShown = self:linkTexts()
	end
	self.linkRow = key and {key = key, shape = shape, group = shape.group, groupId = groupId, dbId = shape.db_id}
	if typed then
		return typed.failed and warning(T("uiWbUnsavedChanges")) or grey(T("uiWbArkBusy"))
	elseif allowed and not links.active then
		return grey(T("uiWbLinkSaveFirst"))
	elseif shape and not self:hasCatalog() and worldBuilderAllows("OpenAnywhere") then
		return self:catalogRetry()
	end
end

-- what the link fields hold; linkShown: as they were filled or last taken
function WorldBuilder:linkTexts()
	return getUI(Properties.."links:context:eb").input_string.."\n"..getUI(Properties.."links:url:eb").input_string
end

-- The link in the fields when it is one for Ark: typed anew, or not taken by Ark so far
function WorldBuilder:typedLink()
	if self.linkRow == nil then
		return
	end
	local before = self.newLinks[self.linkRow.key]
	if self:linkTexts() ~= self.linkShown or before and before.failed then
		return {context = getUI(Properties.."links:context:eb").input_string, url = getUI(Properties.."links:url:eb").input_string,
			sent = before and before.sent}
	end
end

-- Keeps a link typed until Ark has stored it, and sends it. typing: the shape went while its link was still being typed
function WorldBuilder:takeTypedLink(typing)
	local typed = self:typedLink()
	if typed == nil then
		return
	end
	local row = self.linkRow
	self.linkShown = self:linkTexts()
	self.redraw = true
	-- put back to the one of before; after a request without an answer Ark may hold another than the shape
	if not typed.sent and typed.context == (row.shape.setup.context or "") and typed.url == (row.shape.setup.url or "") then
		self.newLinks[row.key] = nil
		return
	end
	typed.scene, typed.group, typed.groupId, typed.dbId = SceneEditor.sceneId, row.group, row.groupId, row.dbId
	typed.failed = typing
	self.newLinks[row.key] = typed
	-- Ark checks the link itself, this only keeps an obvious slip from a change without undo. The client runs the url of
	-- a link without a text as a script (contextARKitect).
	if not typing and ((typed.url == "") ~= (typed.context == "") or
		(typed.url ~= "" and not typed.url:find("^https?://%S") and not typed.url:find("^@LUA +%S"))) then
		typed.failed = true
		message("uiWbBadLink")
	end
	self:sendLinks()
end

-- Sends the next link that waits once no other request is out: after each reply (endRequest) and with the cursor's
-- line. The scene it was typed in may have been opened again since.
function WorldBuilder:sendLinks()
	for key, typed in pairs(self.newLinks) do
		if SceneEditor.openId == nil or typed.scene ~= SceneEditor.sceneId then
			self.newLinks[key] = nil
			-- one Ark did not take was asked about, or its shape is gone (hasNewLink)
			if not typed.failed then
				message("uiWbSaveUnconfirmedLeft")
			end
		elseif not typed.failed and self.request == nil then
			typed.sent = true
			-- the row the shape was loaded from, so Ark refuses the link on a group added again under its name; without
			-- one Ark asks for a reload. Posted as the merge save: in the address a long link, encoded, would pass the
			-- length of a request line.
			self:sendArkRequest(SceneEditor.baseUrl.."_EditShapeLink", "link", true, typed, {{"scene_id", typed.scene}, {"group", typed.group},
				{"group_id", typed.groupId and math.floor(typed.groupId) or ""}, {"db_id", math.floor(typed.dbId)},
				{"context", typed.context}, {"url", typed.url}})
		end
	end
end

-- Ark's reply to _EditShapeLink: the link it stored; reply: Ark's id of the answer
function WorldBuilder:onShapeLink(group, dbId, context, url, groupId, reply)
	-- Ark refuses the link of a group added again under the name (onArkRefused), so a reply for another row is one of
	-- an older request: the running one stays. The reply to the running one ends it, also when its group was hidden
	-- since. A link typed for the row meanwhile stays and goes next.
	local key = linkKey(groupId, dbId)
	local asked = self.request and self.request.kind == "link" and self.request.asked
	local typed = self.newLinks[key]
	if typed and (typed == asked or typed.context == context and typed.url == url) then
		self.newLinks[key] = nil
	end
	if asked and linkKey(asked.groupId, asked.dbId) == key then
		self:endRequest("link")
		self:clearRefusal()
	end
	self.storedLinks[groupId] = self.storedLinks[groupId] or {}
	self.storedLinks[groupId][dbId] = {context = context, url = url, reply = reply}
	local shapes = SceneEditor.Groups[group]
	if shapes == nil or shapes.props.groupId ~= groupId then
		return
	end
	takeLink(group, dbId, context, url)
	self:refresh()
end

------------------------------------------------------------------------------------------------------------
-- placing

-- The client shows the armed shape under the pointer and places it on the next click on the world, through clickPlace.
-- One it cannot show is not armed.
function WorldBuilder:setPlacing(file)
	self.placing = setWorldBuilderPlacing(file) and file or nil
	if file ~= nil and self.placing == nil then
		message("uiWbShapeFailed")
	end
	self:showStatusMessage()
	-- its sentence goes with a shape in hand and comes back without
	if self.step == "place" then
		self.redraw = true
	end
end

function WorldBuilder:clickPlace(keep)
	self:placeShape(self.placing)
	if not keep then
		self:disarmPlacing()
	end
end

-- also called by the client when the player may no longer place (CWorldBuilder::update), on Esc and a short right click
-- (CWorldBuilder::cancelPlacing), and by a right click on the palette
function WorldBuilder:disarmPlacing()
	if self.placing == nil then
		return
	end
	self:setPlacing(nil)
	self:showPalette()
end

-- The milko menu's line and an open window's controls follow the rights, which change only with the character list
-- (CWorldBuilder calls this there)
function WorldBuilder:updateRights()
	local menu = getUI("ui:interface:milko_menu"):getRootMenu()
	local line = menu:getLineFromId("world_builder")
	if worldBuilderAllows("OpenAnywhere") and line < 0 then
		menu:addLine(i18n.get("uiWbTitle"), "world_builder", "", "world_builder")
	elseif not worldBuilderAllows("OpenAnywhere") and line >= 0 then
		menu:removeLine(line)
	end
	-- the script loads before its window (world_builder.xml), so the call at the end of this file finds none
	local window = getUI("ui:interface:world_builder", false)
	if window and window.active then
		self:showTeamTools()
	end
end

-- what world_builder_brush.lua, world_builder_colors.lua, world_builder_help.lua and world_builder_sort.lua take of this file
WorldBuilder.text, WorldBuilder.isEffect, WorldBuilder.shownFile, WorldBuilder.clamp, WorldBuilder.sortedKeys, WorldBuilder.groupSize,
	WorldBuilder.option, WorldBuilder.enableButton = T, isEffect, shownFile, clamp, sortedKeys, groupSize, option, enableButton
WorldBuilder.AllShapes, WorldBuilder.Favourites, WorldBuilder.Recent, WorldBuilder.placeOf, WorldBuilder.link, WorldBuilder.colored =
	AllShapes, Favourites, Recent, placeOf, link, colored
WorldBuilder.layerKey, WorldBuilder.emptyMenu = layerKey, emptyMenu

-- the script runs again on every interface reload; the login interface, which loads it too, has no milko menu
if getUI("ui:interface:milko_menu", false) then
	WorldBuilder:updateRights()
end
