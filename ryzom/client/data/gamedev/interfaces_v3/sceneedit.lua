-- A reload of the interface scripts keeps the scene loaded before it: a field starts here only when it is not there
-- yet. Also LastEditedGroup, HaveUpdate, PendingSave (the merge save sent and not
-- answered yet: {save_id, group, group_id, scene, rows, deleted, posted, states (the shapePose of each shape posted, at
-- the click), known_id (the highest db_id of the group's rows Ark had sent by the click), sent, answered, left (its
-- window ended), out (posted, and its post neither refused nor ended unanswered)}), openId (the opening Ark's replies
-- belong to, set by Ark's start and cleared by its _Exit), editToken (the opening's token, which Ark sets after init
-- and every post sends in its body, so it is in no address), PanelPost (the form the scene panel posted last,
-- until its page ends), GroupIdsReply (Ark's id of the answer whose list GroupIds holds), ResetReply (Ark's id of the
-- answer of its last reset), ReplyEpoch (isOlderReply), DropBlocked (the group a dropped save left read-only until
-- Ark's edit load of it, WorldBuilder:dropSave), ReceiptGroup (the group of a save receipt being taken in,
-- WorldBuilder:onSaveMerge), windowScene (the scene Ark opened the window for, isWindowScene), ReloadAsked (a reload is
-- out, until Ark's page ends), SkippedSpawnUrl (the address to ask Ark again for the spawn that waits for unsaved work to
-- end), SkippedSpawnId (Ark's id of the newest spawn seen), SpawnRetry (that spawn, kept while its answer may be asked
-- for once more; all three WorldBuilder:runSkippedSpawn) and replyRefused and replyAccepted (noteReply), which start as
-- nil.
SceneEditor = SceneEditor or {}
SceneEditor.Shapes = SceneEditor.Shapes or {}
SceneEditor.Groups = SceneEditor.Groups or {}
SceneEditor.LoadedShapes = SceneEditor.LoadedShapes or {}
-- Ark's row of each group of the scene, as its last list named them (WorldBuilder:onGroupIds); a table also when
-- empty, as Ark's Remove reply takes nil for an older client
SceneEditor.GroupIds = SceneEditor.GroupIds or {}
-- raised by every change of Groups and Shapes; the world builder reads them again only then (changed)
SceneEditor.Version = SceneEditor.Version or 0
-- the last key below -1 a shape that did not load was kept under (addFromDb)
SceneEditor.FailedKey = SceneEditor.FailedKey or -1
-- the groups Ark sends of scenes other than sceneId (a Powo join), by scene and name: {show, slots}, each slot the
-- {id, stamp} of its db_id's shape. The world builder reads only Groups, so these are never listed, edited or saved.
SceneEditor.SceneGroups = SceneEditor.SceneGroups or {}
-- Ark's id of the last answer that loaded a group's rows, by scene and name (keepRows)
SceneEditor.RowReplies = SceneEditor.RowReplies or {}
-- the epoch of Ark's session whose answers this client takes, and those of the sessions before it, whose answers are
-- all older (isOlderReply); a reset keeps them, as late answers of a lost session can still come
SceneEditor.RetiredEpochs = SceneEditor.RetiredEpochs or {}

-- the scene panel of the world builder window; the form posts from it, so it is a webig_html group
SceneEditor.HtmlId = "ui:interface:world_builder:content:ark"
-- the page of Ark's show_group requests (WorldBuilder:showGroupAgain)
SceneEditor.RefreshId = "ui:interface:world_builder:content:ark_refresh"
-- the page of the builder's own requests (WorldBuilder:sendArkRequest)
SceneEditor.RequestId = "ui:interface:world_builder_shapes:content:ark_request"

-- Ark opened the window for the scene shown now; Ark passes the scene ids as strings, its rev lines as numbers
function SceneEditor:isWindowScene()
	return self.windowScene ~= nil and tonumber(self.windowScene) == tonumber(self.sceneId)
end

-- Ark's start of the scene editor for the scene of the last init (actionOpenEdition): the world builder window
-- opens for it, also for players, and the scene panel shows Ark's groups
function SceneEditor:openWindow()
	self.windowScene = self.sceneId
	runAH(nil, "world_builder", "open")
	self:get_html("")
end

function SceneEditor:changed()
	self.Version = self.Version + 1
end

-- another interface's remove_shapes frees ids, which the next shape takes: a slot of another scene's group deletes its
-- instance only while the id still holds the shape the slot created
local function deleteSceneShape(slot)
	if slot.stamp == getShapeStamp(slot.id) then
		deleteShape(slot.id)
	end
end

-- the save ends unanswered: Ark may have stored it (CWorldBuilder::saveDropped)
function SceneEditor:pendingSaveDropped()
	if self.PendingSave and WorldBuilder:ownsSave(self.PendingSave) then
		worldBuilderSaveDropped(self.PendingSave.save_id)
	end
end

-- Ark's act editor and its _Exit, and Leave scene
function SceneEditor:closeWindow()
	-- Powo's quit clears PendingSave itself right after this call, so the save's end is told here
	self:pendingSaveDropped()
	-- the player's version of a conflict is not kept past the window it was saved from
	worldBuilderDropConflicts(tostring(self.sceneId))
	self.windowScene = nil
	runAH(nil, "world_builder", "close")
end

-- Ark's scene start, as its own page; also a visitor's start, which opens no window. Ark also passes the translations
-- and icons url of its old page, which this client does not draw.
function SceneEditor:init(scene_id, form_url)
	self.windowScene = nil
	self.sceneId = scene_id
	self.baseUrl = form_url
	-- a reset of the last opening says nothing about the answers of this one, which openId orders
	self.ResetReply = nil
end

-- Whether Ark's answer a was read before answer b. Ark's ids sort by time within one session of Ark, whose epoch
-- comes before an "x" ("<epoch>x<counter>", the epoch being the seconds of the session's first id); a session lost on
-- Ark starts another epoch, whose ids may sort below the old ones. An answer
-- without the client's nonce (a visitor's or Powo's spawn, the old editor) brings in its epoch only while it is
-- unretired and sorts above the current one: a late answer of an older session is older. Limits, logged: a server
-- clock ahead in the older session and behind in the newer lets a late answer of the older win, and a newer session
-- sorting below the current one is refused until a builder send takes its epoch (takeEpoch). b nil is the oldest.
function SceneEditor:isOlderReply(a, b)
	if a == nil then
		return false
	end
	local epoch = a:match("^(%x+)x")
	if self.RetiredEpochs[epoch] then
		return true
	end
	self:startEpoch(a, b)
	if self.ReplyEpoch ~= epoch then
		if tonumber(epoch, 16) <= tonumber(self.ReplyEpoch, 16) then
			debugInfo("World builder: an answer of Ark's session "..epoch.." without the client's nonce is refused while "..self.ReplyEpoch.." is taken")
			return true
		end
		debugInfo("World builder: Ark's session "..epoch.." taken without the client's nonce")
		-- the requests already out keep their order: their pages bring in no other session (takeEpoch)
		self:switchEpoch(epoch, WorldBuilder.arkSends + 1)
	end
	if b == nil then
		return false
	end
	-- an id of a retired session is older than a
	if b:match("^(%x+)x") ~= epoch then
		return false
	end
	return a < b
end

-- ids held from before ReplyEpoch was kept (a reload of the scripts) are of the epoch taken until then, also when the
-- compare has none of them; with none held, the first answer's
function SceneEditor:startEpoch(a, b)
	if self.ReplyEpoch ~= nil then
		return
	end
	local held = self.openId or self.GroupIdsReply or self.ResetReply or b
	for _, replies in pairs(self.RowReplies) do
		local _, reply = next(replies)
		held = held or reply
	end
	held = held or a
	self.ReplyEpoch = held:match("^(%x+)x")
	self.EpochSend = WorldBuilder.arkSends
end

-- The current session of Ark becomes epoch; send: the first send of the client whose answers may bring in another
-- (takeEpoch)
function SceneEditor:switchEpoch(epoch, send)
	self.RetiredEpochs[self.ReplyEpoch] = true
	self.ReplyEpoch = epoch
	self.EpochSend = send
end

-- Ark's wrapper of a page answering the client's send nonce (WorldBuilder:newNonce) whose reply ids are of epoch:
-- false, changing nothing, for a retired epoch and for a new one brought by a send made before the send
-- that brought in the current epoch, the client's own send order deciding, never Ark's clock; Ark takes false as a
-- page sent again. A window whose nonce predates the current epoch brings in nothing until its next send renews it.
function SceneEditor:takeEpoch(epoch, nonce)
	if self.RetiredEpochs[epoch] then
		return false
	end
	self:startEpoch(epoch.."x", nil)
	if self.ReplyEpoch == epoch then
		return true
	end
	local send = WorldBuilder.arkNonceSend[nonce]
	if send == nil or (self.EpochSend and send < self.EpochSend) then
		return false
	end
	self:switchEpoch(epoch, send)
	return true
end

-- Whether Ark's answer reply was read before this opening (the open scene's only: the rows of another scene's groups
-- do not belong to it) or before Ark's last reset, which emptied every scene
function SceneEditor:isLateReply(reply, other_scene)
	return self:isOlderReply(reply, self.ResetReply) or (not other_scene and self:isOlderReply(reply, self.openId))
end

-- reply: Ark's id of the answer whose reset this is (a Reload's, a spawn's, a scene's deletion); one read before an
-- answer already taken would remove newer shapes and lists, so it changes nothing and returns false, and Ark ends the
-- answer there. Ark's opening and _Exit pass none, being ordered by openSeen and openId.
function SceneEditor:reset(no_get_html, reply)
	if reply then
		if self:isLateReply(reply) or self:isOlderReply(reply, self.GroupIdsReply) then
			self:noteReply(reply, false)
			return false
		end
		for _, replies in pairs(self.RowReplies) do
			for _, row_reply in pairs(replies) do
				if self:isOlderReply(reply, row_reply) then
					self:noteReply(reply, false)
					return false
				end
			end
		end
		self:noteReply(reply, true)
		self.ResetReply = reply
	end
	if self.PendingSave then
		displaySystemInfo(i18n.get("uiWbSaveUnconfirmedLeft"), "SYS")
	elseif self.HaveUpdate then
		displaySystemInfo(i18n.get("uiWbChangesLost"), "SYS")
	end
	-- the scene's own shapes only: remove_shapes would also take those of other interfaces, and spawnShape's stay
	-- with their IG zone anyway
	for shape_id, shape in pairs(self.Shapes) do
		self:deleteShape(shape_id, shape.group)
	end
	for _, groups in pairs(self.SceneGroups) do
		for _, group in pairs(groups) do
			for _, slot in pairs(group.slots) do
				deleteSceneShape(slot)
			end
		end
	end
	self:changed()
	self.Shapes = {}
	self.Groups = {}
	self.SceneGroups = {}
	self.RowReplies = {}
	self.LoadedShapes = {}
	self.GroupIds = {}
	self.GroupIdsReply = nil
	self.LastEditedGroup = nil
	self.HaveUpdate = nil
	self:pendingSaveDropped()
	self.PendingSave = nil
	self.DropBlocked = nil
	self.ReceiptGroup = nil
	WorldBuilder.editGroupGone = nil
	WorldBuilder.saveReceived = nil
	WorldBuilder.editLoaded = nil
	-- Ark's opening and _Exit (1) start another session. A reset of the same scene keeps the merge's row check and,
	-- inside a scene Reload's page, the fingerprints its edit load checks the edits against (WorldBuilder:onArkPage);
	-- other resets (spawns, a scene's deletion) bring no edit pass that would use them.
	if no_get_html == 1 then
		WorldBuilder.savedRevs = {}
		WorldBuilder.mergeRow = nil
		worldBuilderSceneOpened()
	elseif WorldBuilder.sceneReloading then
		WorldBuilder.sceneReloadReset = true
	else
		WorldBuilder.savedRevs = {}
	end
	WorldBuilder.refreshGroups = {}
	WorldBuilder.showAsked = {}
	WorldBuilder.hideAsked = {}
	WorldBuilder:clearArkText()
	if no_get_html == true then
		self:get_html("Reseted")
	end
end

-- Ark's scene of a group or row, "bot" for the bot's (oBot); nil (this client's own calls) is sceneId's
function SceneEditor:isOtherScene(scene)
	return scene ~= nil and tonumber(self.sceneId) ~= scene
end

-- scene: the group's scene; another scene's group is kept with the show it was first sent with, and never in edit
function SceneEditor:addGroup(name, count, show, edit, scene)
	if name == nil then
		return
	end
	if self:isOtherScene(scene) then
		self.SceneGroups[scene] = self.SceneGroups[scene] or {}
		if self.SceneGroups[scene][name] == nil then
			self.SceneGroups[scene][name] = {show = show, slots = {}}
		end
		return
	end
	self:changed()
	-- a Show asked is answered; a spawn's answer that leaves the group hidden is not one (keepRows)
	if show then
		WorldBuilder.showAsked[name] = nil
	end
	if self.Groups[name] == nil then
		self.Groups[name] = {}
		self.Groups[name].props = {}
		-- a table's address may be taken again once it is freed; the world builder tells a reload by this number
		self.Groups[name].props.load = self.Version
		self.Groups[name].props.count = count
		-- the rows Ark has, for the list while the group is hidden; count goes on to the largest db_id
		self.Groups[name].props.stored = count
		self.Groups[name].props.show = show
		self.Groups[name].props.edit = edit
		self.Groups[name].props.modified = false
		self.Groups[name].props.slots = {}
	else
		self.Groups[name].props.show = show
		self.Groups[name].props.edit = edit
		-- Ark's Show of a group an unload left stale, with no rows to send: it lost nothing with the place, and a new
		-- load number lets the world builder drop the stale table (a Hide's table is not shown)
		if scene and show and count == 0 and isWorldBuilderGroupStale(name) then
			self.Groups[name].props.load = self.Version
		end
	end
end

-- A reply that arrives after Leave scene or another scene's start puts nothing in edit. A pending save of the
-- group ends here, with Reload, Cancel or the reload after a save: the group is Ark's state again.
function SceneEditor:editGroup(group)
	if self.sceneId and not self:isWindowScene() then
		return
	end
	-- the group left stays shown, without the changes made in edit, so it loads again. A Hide of it asked
	-- after this reply leaves it hidden, also when its own reply never comes. One Ark's list no longer names goes.
	local left = self.LastEditedGroup
	if left and left ~= group then
		if self.GroupIdsReply and self.GroupIds[left] == nil then
			self:removeGroup(left, true)
		elseif WorldBuilder:hideWaits(left) then
			WorldBuilder:leaveGroupEdit(left)
		else
			WorldBuilder:showGroupAgain(left)
		end
	end
	self:removeGroup(group, true);
	self:addGroup(group, 0, true, true)
	-- the rev line after the rows is this load's: after a save it tells which edits lapsed (WorldBuilder:onGroupRevs)
	self.Groups[group].props.revLoad = true
	self.LastEditedGroup = group
	-- what a refused or unreloaded save left on the group in edit ends with its edit
	WorldBuilder.editGroupGone = nil
	WorldBuilder.saveReceived = nil
	if self.PendingSave and self.PendingSave.group == group then
		self:pendingSaveDropped()
		self.PendingSave = nil
	end
	-- a Cancel or Reload's page that ends without this load drops its restore (WorldBuilder:onArkPage)
	WorldBuilder.editLoaded = group
	-- the group saves again from Ark's rows (WorldBuilder:dropSave)
	if self.DropBlocked == group then
		self.DropBlocked = nil
	end
end

-- The place of each db_id in its group, so a group sent again finds its shapes without a search per row
function SceneEditor:groupSlots(group)
	return self.Groups[group].props.slots
end

function SceneEditor:findShape(group, db_id)
	local k = self:groupSlots(group)[db_id]
	local shape_id = k and self.Groups[group][k]
	if shape_id and self.Shapes[shape_id] and self.Shapes[shape_id].db_id == db_id then
		return k, shape_id
	end
end

function SceneEditor:addToGroup(group, db_id, shape_id)
	local shapes = self.Groups[group]
	local k = #shapes + 1
	shapes[k] = shape_id
	self:groupSlots(group)[db_id] = k
end

-- the largest finite float: addShape and rotateShape take a number as a float, so a larger one becomes infinite
local FloatMax = 3.402823466e38

local function isCoordinate(n)
	return type(n) == "number" and math.abs(n) <= FloatMax
end

-- a stored pos or rot as Ark writes it (cleanVector): three numbers, no more. addShape refuses text and would end Ark's
-- reply; a fourth would be dropped by the next save of the shape.
local function isVector(v)
	return type(v) == "table" and Json.length(v) == 3 and isCoordinate(v[1]) and isCoordinate(v[2]) and isCoordinate(v[3])
end

-- a stored row as Ark wrote it, or nil for text that is no JSON object, as Ark reads it: the decode raises on such
-- text, with the place in it (decode_error, json.lua), which would end Ark's reply with the rows after it. Any other
-- error is none of the row's.
local function decodeRow(text)
	local ok, row = pcall(Json.decodeWhole, text)
	if not ok and not row:find("at line %d+ col %d+$") then
		error(row, 0)
	end
	if ok and type(row) == "table" then
		return row
	end
end

-- the row a shape loads from, empty for a damaged one, which then loads none (addRowShape)
local function shapeRow(group, db_id, text)
	local row = decodeRow(text)
	if row == nil then
		debugInfo("World builder: the stored row of shape #"..db_id.." in group "..group.." is damaged")
	end
	return row or {}
end

-- named values only: shapeRecord and setupShape take each key as a name
local function isSetup(setup)
	if type(setup) ~= "table" then
		return false
	end
	for key in pairs(setup) do
		if type(key) ~= "string" then
			return false
		end
	end
	return true
end

-- the setup values addShape takes as text
local SetupTexts = {"textures", "context", "url"}

-- A shape at a stored position; addShape puts one at x = y = 0 where the player stands, so that one is moved back.
function SceneEditor:addStoredShape(file, pos, context, url, textures)
	local id = addShape(file, pos[1], pos[2], pos[3], "user", 1, true, context, url, false, false, textures, "", false)
	if id ~= nil and id >= 0 and pos[1] == 0 and pos[2] == 0 then
		moveShape(id, "0", "0", tostring(pos[3]))
	end
	return id
end

-- The shape of a stored row: nil without a scene, -1 for a row it cannot load from, which is kept as a shape that did
-- not load, so the rest of the group loads with its rev line and a save leaves the row as stored. A text value of
-- another type leaves the row's record, so a copy of it (duplicate, undo, the link fields) does not meet it either.
local function addRowShape(row)
	if type(row.file) ~= "string" or not isVector(row.pos) or not isVector(row.rot) or not isSetup(row.setup) then
		return -1
	end
	for _, key in ipairs(SetupTexts) do
		if type(row.setup[key]) ~= "string" then
			row.setup[key] = nil
		end
	end
	local id = SceneEditor:addStoredShape(row.file, row.pos, row.setup.context or "", row.setup.url or "", row.setup.textures or "")
	if id ~= nil and id >= 0 then
		rotateShape(id, tostring(row.rot[1]), tostring(row.rot[2]), tostring(row.rot[3]))
		setupShape(id, row.setup)
	end
	return id
end

-- fp: Ark's fingerprint of the stored row, sent with the rows of a group loaded into edit; scene: the row's scene
function SceneEditor:addFromDb(group, db_id, json_shape, edit, fp, scene)
	if self:isOtherScene(scene) then
		self:addSceneRow(scene, group, db_id, json_shape)
		return
	end
	-- a row of a group that was never added has no table to go in, and its instance would be left behind
	if self.Groups[group] == nil then
		return
	end
	-- Add group and a scene spawn send every group again; the group in edit keeps the player's changes
	if not edit and self.Groups[group].props.edit then
		return
	end
	if edit and self.sceneId and not self:isWindowScene() then
		self:rowSkipped(group, db_id, fp)
		return
	end
	local shape = shapeRow(group, db_id, json_shape)
	shape.db_id = db_id

	shape.group = group
	shape.modified = ""
	-- the rows of Ark's scene (keepRows)
	shape.scene = scene

	local shape_id = addRowShape(shape)
	-- nil without a scene: nothing changes, and a group sent again keeps the row's old shape
	if shape_id == nil then
		if edit then
			self:rowSkipped(group, db_id, fp)
		end
		return
	end
	self:changed()
	-- a group sent again replaces its shapes instead of adding them twice
	local k, old_id = self:findShape(group, db_id)
	if k then
		self.Groups[group][k] = nil
		self:deleteShape(old_id, group)
	end

	-- addShape gives -1 for a shape that did not load: it keeps a key of its own, so a group sent again finds every
	-- row (findShape)
	if shape_id < 0 then
		self.FailedKey = self.FailedKey - 1
		shape_id = self.FailedKey
	else
		shape.stamp = getShapeStamp(shape_id)
	end

	-- the stored row of a shape in edit and its pose once set up, kept until its group is loaded again: a delete and
	-- its undo put a record of the live values into Shapes
	if edit then
		if self.LoadedShapes[group] == nil then
			self.LoadedShapes[group] = {}
		end
		local loaded = {record = decodeRow(json_shape) or {}, fp = fp}
		-- a shape that did not load has no pose: it is never posted as changed or deleted
		if shape_id >= 0 then
			loaded.pose = self:shapePose(shape_id)
		end
		self.LoadedShapes[group][db_id] = loaded
	end

	if shape_id >= 0 then
		self:keepLostShape(shape_id)
		-- Ark's Show of a group an unload left stale loads its rows again (oBot passes no scene): its new load number
		-- lets the world builder drop the stale table and resolve the group's links again
		if scene and isWorldBuilderGroupStale(group) then
			self.Groups[group].props.load = self.Version
		end
	end
	self.Shapes[shape_id] = shape
	self:addToGroup(group, db_id, shape_id)
	if db_id > self.Groups[group].props.count then
		self.Groups[group].props.count = db_id
	end
end

-- A row of a load into edit that has no shape: Ark still stores it, so its edits, conflict and links stay
-- (WorldBuilder:onGroupRevs, the builder's missing shapes), and a new shape must not take the row's number. Its
-- fingerprint, true without one, tells a later load whether the row's conflict still stands.
function SceneEditor:rowSkipped(group, db_id, fp)
	local props = self.Groups[group].props
	props.skipped = props.skipped or {}
	props.skipped[db_id] = fp or true
	if db_id > props.count then
		props.count = db_id
	end
end

-- A row of another scene's group: nothing while that group is hidden or was never sent. It replaces the shape of its
-- slot; a row that does not load leaves none.
function SceneEditor:addSceneRow(scene, group, db_id, json_shape)
	local groups = self.SceneGroups[scene]
	local entry = groups and groups[group]
	if entry == nil or not entry.show then
		return
	end
	local shape_id = addRowShape(shapeRow(group, db_id, json_shape))
	if shape_id == nil then
		return
	end
	if entry.slots[db_id] then
		deleteSceneShape(entry.slots[db_id])
		entry.slots[db_id] = nil
	end
	if shape_id < 0 then
		return
	end
	-- the id of a shape of sceneId's groups that another interface removed: its row is lost there, and no record of
	-- sceneId's takes the id's place in Shapes
	if self.Shapes[shape_id] then
		self:keepLostShape(shape_id)
		self.Shapes[shape_id] = nil
		self:changed()
	end
	entry.slots[db_id] = {id = shape_id, stamp = getShapeStamp(shape_id)}
end

-- oBot's shapes, which it adds with the scene "bot" (addGroup, addFromDb): Ark's groups of the same names stay. oBot
-- removes them right after its addGroup, before its first row: the groups stay, or addFromDb would drop the rows
function SceneEditor:removeBotShapes()
	for _, group in pairs(self.SceneGroups["bot"] or {}) do
		for _, slot in pairs(group.slots) do
			deleteSceneShape(slot)
		end
		group.slots = {}
	end
end

-- Each gate of Ark's replies notes whether it took the reply or refused it: Ark's wrapper of a page clears both before
-- its scene part and reports a page whose replies were all refused as stale, as nothing of it applied
function SceneEditor:noteReply(reply, taken)
	if reply == nil then
		return
	elseif taken then
		self.replyAccepted = true
	else
		self.replyRefused = true
	end
end

-- Ark's call before the rows of a group it loads outside edit: the rows Ark no longer has go, as a row sent again
-- replaces only its own shape. reply: Ark's id of the answer, which sorts by time; it is kept by scene and name, also
-- across a hide and show that replace the group's table, and an older one arriving late returns false: Ark then leaves
-- out its rows. The group in edit is the player's, and oBot's shapes in a group of the same name are not Ark's rows.
function SceneEditor:keepRows(group, rows, scene, reply)
	local replies = self.RowReplies[scene] or {}
	self.RowReplies[scene] = replies
	local open = not self:isOtherScene(scene)
	local shapes = open and self.Groups[group]
	if self:isOlderReply(reply, replies[group]) then
		-- a Show overtaken by a spawn's answer, which left the group hidden, is asked again
		if shapes and not shapes.props.show and WorldBuilder.showAsked[group] then
			WorldBuilder:markRefresh(group)
		end
		-- Ark gives a Hide's hide only with its answer's rows: one overtaken is asked again (onArkPage)
		if open and WorldBuilder.hideAsked[group] == "hide_group" then
			WorldBuilder.hideAsked[group] = "overtaken"
		end
		self:noteReply(reply, false)
		return false
	end
	-- a group of this scene that a newer list no longer names was deleted after this answer was read: its rows and
	-- registration would bring it back. An answer read before this opening has the rows of then, one read before Ark's
	-- last reset those of every scene.
	local beforeList = self:isOlderReply(reply, self.GroupIdsReply)
	if (open and beforeList and self.GroupIds[group] == nil) or self:isLateReply(reply, not open) then
		self:noteReply(reply, false)
		return false
	end
	-- a shown group's rows read before the list held, as by a spawn that came late, may be older than the rows it has:
	-- they are asked again. Not while its Hide is asked: Ark's answer to it hides the group inside this call.
	if shapes and shapes.props.show and not shapes.props.edit and not WorldBuilder.hideAsked[group] and beforeList then
		WorldBuilder:markRefresh(group)
		self:noteReply(reply, false)
		return false
	end
	self:noteReply(reply, true)
	-- fresh rows came before the Show asked again; a group hidden for that Show takes none, as Ark leaves a hidden
	-- group hidden
	if shapes and shapes.props.show and not beforeList then
		WorldBuilder.refreshGroups[group] = nil
	end
	replies[group] = reply
	if shapes then
		shapes.props.stored = rows and #rows
	end
	-- damaged content (Ark's order-only call) drops no row
	if rows == nil then
		return true
	end
	local kept = {}
	for _, db_id in ipairs(rows) do
		kept[db_id] = true
	end
	if self:isOtherScene(scene) then
		-- a group Ark registers inside the call comes after it; a hidden one takes no rows (addSceneRow)
		local entry = self.SceneGroups[scene] and self.SceneGroups[scene][group]
		if entry == nil then
			return true
		elseif not entry.show then
			return false
		end
		for db_id, slot in pairs(entry.slots) do
			if not kept[db_id] then
				deleteSceneShape(slot)
				entry.slots[db_id] = nil
			end
		end
		return true
	end
	if shapes == nil or shapes.props.edit then
		return true
	end
	local dropped = false
	for k, shape_id in pairs(shapes) do
		local shape = type(k) == "number" and self.Shapes[shape_id]
		if shape and shape.scene and not kept[shape.db_id] then
			shapes[k] = nil
			self:deleteShape(shape_id, group)
			dropped = true
		end
	end
	-- addToGroup and findShape read the slots: also that of a row whose shape another interface took (keepLostShape)
	for db_id, k in pairs(shapes.props.slots) do
		local shape = shapes[k] and self.Shapes[shapes[k]]
		if not kept[db_id] and not (shape and shape.scene == nil) then
			shapes.props.slots[db_id] = nil
			dropped = true
		end
	end
	if dropped then
		self:changed()
	end
	return true
end

local ScaleKeys = {"scale x", "scale y", "scale z"}
local ColPosKeys = {"col pos x", "col pos y", "col pos z"}
local ColSizeKeys = {"col size x", "col size y", "col size z"}
-- the old editor's steps, which setupShape applies on top of pos and rot
local MoveKeys = {"move x", "move y", "move z"}
local RotKeys = {"rot x", "rot y", "rot z"}

function SceneEditor:spawnShape(shape, x, y, z, rotx, roty, rotz, setup)
	if type(setup) == "string" then
		setup = Json.decode(setup)
	end
	return SceneEditor:doSpawnShape(shape, setup, x, y, z, rotx, roty, rotz, "user", 1, setup["no collisons"] == nil, setup["action"], setup["url"], false, false, setup["textures"], "", true)
end

function SceneEditor:doSpawnShape(shape, setup, x, y, z, rotx, roty, rotz, angle, scale, collisions, action, url, highlight, transparency, textures, skeleton, igzone)

	local id = addShape(shape, x, y, z, angle, scale, collisions, misc:nilToEmpty(action), misc:nilToEmpty(url), highlight, transparency, misc:nilToEmpty(textures), misc:nilToEmpty(skeleton), igzone)
	-- nil without a scene or a player (a far teleport), -1 for a shape that did not load: no instance to set up
	if id == nil or id < 0 then
		return id
	end
	rotateShape(id, tostring(rotx), tostring(roty), tostring(rotz))
	setupShape(id, setup)
	return id
end

function SceneEditor:removeGroup(group, no_get_html)
	if self.Groups[group] == nil then
		return
	end
	self:changed()

	for k,shape_id in pairs(self.Groups[group]) do
		if k ~= "props" then
			self:deleteShape(shape_id, group)
		end
	end

	self.Groups[group] = nil
	self.LoadedShapes[group] = nil
	if self.LastEditedGroup == group then
		self.LastEditedGroup = nil
		-- the changes went with the group, as after a Cancel on a group deleted meanwhile
		self.HaveUpdate = nil
		if WorldBuilder.editGroupGone == group then
			WorldBuilder.editGroupGone = nil
			WorldBuilder.saveReceived = nil
		end
	end
	-- the rows a dropped save left blocked went with the group
	if self.DropBlocked == group then
		self.DropBlocked = nil
	end
	if no_get_html == nil then
		self:get_html("")
	end
end

-- Another interface's remove_shapes frees the slots of the scene's shapes, and its next shape takes the id: the
-- instance goes only while the slot holds the shape this group created (getShapeStamp)
function SceneEditor:deleteShape(shape_id, group)
	local shape = self.Shapes[shape_id]
	if shape == nil or shape.group ~= group then
		return
	end
	self.Shapes[shape_id] = nil
	if shape.stamp == getShapeStamp(shape_id) then
		deleteShape(shape_id)
	end
end

-- addShape gave the runtime id of a shape whose instance another interface removed (remove_shapes): its row stays
-- in its group as lost, missing for the world builder, until the group loads again
function SceneEditor:keepLostShape(shape_id)
	local lost = self.Shapes[shape_id]
	if lost == nil then
		return
	end
	local group = self.Groups[lost.group]
	local k = self:groupSlots(lost.group)[lost.db_id]
	if k and group[k] == shape_id then
		group[k] = nil
	end
	group.props.lost = group.props.lost or {}
	table.insert(group.props.lost, lost.db_id)
end

function SceneEditor:enc64(data)
	local b='ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'
    return ((data:gsub('.', function(x)
        local r,b='',x:byte()
        for i=8,1,-1 do r=r..(b%2^i-b%2^(i-1)>0 and '1' or '0') end
        return r;
    end)..'0000'):gsub('%d%d%d?%d?%d?%d?', function(x)
        if (#x < 6) then return '' end
        local c=0
        for i=1,6 do c=c+(x:sub(i,i)=='1' and 2^(6-i) or 0) end
        return b:sub(c+1,c+1)
    end)..({ '', '==', '=' })[#data%3+1])
end

function SceneEditor:get_vector(x, y, z)
	local vector = {}
	table.insert(vector, x)
	table.insert(vector, y)
	table.insert(vector, z)

	return vector
end

-- position, rotation and scale of the instance, with what setupShape and the shape file gave it, and its collision
-- (position relative to the shape, size, orientation)
function SceneEditor:shapePose(id)
	return {pos = self:get_vector(getShapePos(id)), rot = self:get_vector(getShapeRot(id)), scale = self:get_vector(getShapeScale(id)),
		colPos = self:get_vector(getShapeColPos(id)), colSize = self:get_vector(getShapeColScale(id)), colOrient = {getShapeColOrient(id)}}
end

function pairsByKeys(t, f)
	local a = {}
	for n in pairs(t) do table.insert(a, n) end
		table.sort(a, f)
		local i = 0      -- iterator variable
		local iter = function ()   -- iterator function
		i = i + 1
		if a[i] == nil then
			return nil
		else
			return a[i], t[a[i]]
		end
	end
	return iter
end

-- Ark passes group names as they are stored (mSceneEditor.php groupLua); old ones may hold markup or & and #
local function htmlText(text)
	return (tostring(text):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;"):gsub('"', "&quot;"):gsub("'", "&#39;"))
end

-- two Euler triples of one orientation read back differ by float noise, and after a save by what it rounded off (Fine);
-- a typed 0.0005 degree turn (8.7e-6 rad) is a turn
local RotMatch = 0.000002
-- a collision box turned with its shape and back comes back with float noise too, in metres
local ColPosMatch = 0.00001

-- the rotation matrix of Euler angles in NeL's ZXY order (CMatrix::rotate: Rz Rx Ry), so that two triples of the
-- same rotation compare equal, also at +-pi
local function rotationMatrix(rot)
	local cx, sx = math.cos(rot[1]), math.sin(rot[1])
	local cy, sy = math.cos(rot[2]), math.sin(rot[2])
	local cz, sz = math.cos(rot[3]), math.sin(rot[3])
	return {cz*cy - sz*sx*sy, -sz*cx, cz*sy + sz*sx*cy,
		sz*cy + cz*sx*sy, cz*cx, sz*sy - cz*sx*cy,
		-cx*sy, sx, cx*cy}
end

-- Two rotations a turn of t apart differ in their matrices by the norm 2 sqrt(2) sin(t / 2)
local function sameOrientation(a, b)
	local ma, mb = rotationMatrix(a), rotationMatrix(b)
	local sum = 0
	for i = 1, 9 do
		sum = sum + (ma[i] - mb[i]) ^ 2
	end
	return sum <= 8 * math.sin(RotMatch / 2) ^ 2
end

-- What Ark stores of a number, as the team reads and edits its rows: millimetres of a place, and more of an angle in
-- radians, of a scale, which can be as small as 0.0001, and of a collision's size, which goes with it
local Metres, Fine = "%.3f", "%.6f"
local PosDecimals, RotDecimals = {Metres, Metres, Metres}, {Fine, Fine, Fine}
local SetupDecimals = {["col orientation"] = Fine}
for i = 1, 3 do
	SetupDecimals[ScaleKeys[i]], SetupDecimals[ColPosKeys[i]], SetupDecimals[ColSizeKeys[i]] = Fine, Metres, Fine
end

-- json writes every number to 3 decimals (encode_number): the numbers posted go as text, which Ark reads back as the
-- same number (mSceneEditor cleanNumber), also the sign of a -0.000. Without decimals the number in full.
function SceneEditor:numberText(value, decimals)
	return (string.format(decimals or "%.17g", value):gsub("^%-([0.]+)$", "%1"))
end

-- the values of a new row, its numbers as text (numberText)
local function storedValues(values, decimals)
	local stored = {}
	for k, v in pairs(values) do
		stored[k] = type(v) == "number" and SceneEditor:numberText(v, decimals[k]) or v
	end
	return stored
end

-- a number that Ark would store as the one loaded is no edit, as the redo of one just saved
local function differs(now, was, decimals)
	return now ~= was and SceneEditor:numberText(now, decimals) ~= SceneEditor:numberText(was, decimals)
end

-- an off box stands at x = 0 (Ark's SceneEditorDisableCol)
local function isColOff(pose)
	return pose.pos[1] + pose.colPos[1] == 0
end

-- where the box of a pose stands on axis i once Ark stores the shape at pos (texts): rounded with it, the offset stays
local function colPlace(pose, pos, i)
	return i == 1 and isColOff(pose) and 0 or tonumber(pos[i]) + pose.colPos[i]
end

-- The rows of a merge save (Ark's mergeShapes): changed loaded shapes on the row they were loaded from, with only
-- what changed written over it and the rest of pos and rot as stored; new shapes with a temporary id; removed loaded
-- shapes. An untouched shape reads back the float32 pose it was given at its load, so any difference Ark would store is
-- an edit (differs). Untouched shapes are not posted, nor shapes that did not load. Returns the changed
-- and new rows as {id, values}, which saveMerge packs, the deleted[] values and the db_ids of the loaded rows posted;
-- nothing when a shape is not the instance it was created on, unless partly is set: the rest comes without that shape,
-- and the fourth value is true.
function SceneEditor:mergeRows(group, partly)
	local loaded = self.LoadedShapes[group] or {}
	local rows, deleted, present, posted = {}, {}, {}, {}
	local stray = false
	for k, id in pairs(self.Groups[group]) do
		local shape = self.Shapes[id]
		if k ~= "props" and id >= 0 and shape then
			present[shape.db_id] = true
			local entry = loaded[shape.db_id]
			-- a row added without SceneEditor:changed() is one the world builder's read has not checked
			if shape.stamp ~= getShapeStamp(id) then
				if not partly then
					return
				end
				stray = true
			elseif entry == nil then
				local record = WorldBuilder:shapeRecord(id)
				local row = {file = record.file, pos = storedValues(record.pos, PosDecimals), rot = storedValues(record.rot, RotDecimals),
					setup = storedValues(record.setup, SetupDecimals), tmp = "new:"..math.floor(shape.db_id)}
				local pose = self:shapePose(id)
				for i, key in ipairs(ColPosKeys) do
					row.setup[key] = self:numberText(colPlace(pose, row.pos, i), Metres)
				end
				table.insert(rows, {id = "", values = row})
			elseif entry.pose then
				local now = self:shapePose(id)
				local was = entry.pose
				-- Ark reads only file, pos, rot, setup and base of a posted row: the file as loaded, the rest written
				-- anew. Other fields of the stored row may hold what Json.encode cannot write (a null in an array).
				local row = {file = entry.record.file, pos = {}, rot = {}}
				local changed = false
				-- Ark keeps only its own setup keys (init_shape_setup), so the old editor's steps go with a save: an
				-- axis the shape stands on with one is posted where the shape is shown
				local stepped = {}
				-- only the axes that changed, as for the collision position below
				local moved = {}
				for i = 1, 3 do
					moved[i] = differs(now.pos[i], was.pos[i], Metres)
					stepped[i] = entry.record.setup[MoveKeys[i]] ~= nil
					row.pos[i] = self:numberText((moved[i] or stepped[i]) and now.pos[i] or entry.record.pos[i], Metres)
					changed = changed or moved[i]
				end
				-- another triple of the same orientation (+-pi, the other Euler branch) is no turn
				local turned = false
				local turnStepped = false
				for i = 1, 3 do
					turned = turned or now.rot[i] ~= was.rot[i]
					turnStepped = turnStepped or entry.record.setup[RotKeys[i]] ~= nil
				end
				turned = turned and not sameOrientation(now.rot, was.rot)
				changed = changed or turned
				-- a turn about one axis gives the others back with float noise (the quaternion round trip): they keep
				-- their stored text. After a step the triple read back is an orientation of its own: all three are posted.
				for i = 1, 3 do
					row.rot[i] = self:numberText((turnStepped or (turned and math.abs(now.rot[i] - was.rot[i]) > RotMatch)) and now.rot[i] or entry.record.rot[i], Fine)
				end
				-- Ark keeps each setup key the post leaves out, so an untouched one stays as stored, also a mirrored
				-- scale
				row.setup = {}
				for i, key in ipairs(ScaleKeys) do
					if differs(now.scale[i], was.scale[i], Fine) then
						row.setup[key] = self:numberText(now.scale[i], Fine)
						changed = true
					end
				end
				-- The stored collision position is absolute (setupInstance), so it moves with the shape: the pos as
				-- posted plus the offset. Only the axes that changed are written. An offset left as it was comes from
				-- the stored row, as the one read back is off it by up to a float32 step; a row without the key (Ark
				-- lets col pos z out) or with a text value, a changed offset and an axis with a step (stepped) take the one
				-- read back, as shown. Switching the box on or off counts on its own, a step alone does not. The redo of an
				-- offset just saved is as far off the one read back, so it counts only when Ark would store another one.
				local switched = isColOff(now) ~= isColOff(was)
				for i, key in ipairs(ColPosKeys) do
					local storedCol = entry.record.setup[key]
					local stored = not stepped[i] and type(storedCol) == "number" and tonumber(row.pos[i]) + storedCol - entry.record.pos[i]
					local place = colPlace(now, row.pos, i)
					local shifted = math.abs(now.colPos[i] - was.colPos[i]) > ColPosMatch and (not stored or differs(place, stored, Metres))
					if moved[i] or stepped[i] or shifted or (i == 1 and switched) then
						row.setup[key] = self:numberText(not shifted and stored or place, Metres)
						changed = changed or shifted or (i == 1 and switched)
					end
				end
				for i, key in ipairs(ColSizeKeys) do
					if differs(now.colSize[i], was.colSize[i], Fine) then
						row.setup[key] = self:numberText(now.colSize[i], Fine)
						changed = true
					end
				end
				if not sameOrientation({0, 0, now.colOrient[1]}, {0, 0, was.colOrient[1]}) then
					row.setup["col orientation"] = self:numberText(now.colOrient[1], Fine)
					changed = true
				end
				if changed then
					row.base = entry.fp or ""
					table.insert(rows, {id = math.floor(shape.db_id), values = row})
					posted[shape.db_id] = true
				end
			end
		end
	end
	for db_id, entry in pairs(loaded) do
		if entry.pose and not present[db_id] then
			table.insert(deleted, math.floor(db_id)..":"..(entry.fp or ""))
			posted[db_id] = true
		end
	end
	return rows, deleted, posted, stray
end

-- the highest db_id among the keys of the tables, 0 without one
function SceneEditor:highestId(tables)
	local highest = 0
	for _, rows in ipairs(tables) do
		for db_id in pairs(rows) do
			highest = math.max(highest, db_id)
		end
	end
	return highest
end

-- unique per save, also across client restarts: Ark answers a known save_id with its stored reply
function SceneEditor:newSaveId()
	return string.format("%d_%d_%d", nltime.getSecondsSince1970(), nltime.getLocalTime() % 1000000, math.random(1, 1000000000))
end

-- The group in edit can take a save: none pending, and Ark named the group's row with its load, so it refuses the save
-- on a group added again under its name. While a Remove waits for Ark's question, its form could take the save's
-- submit (CGroupHTML::submitForm); while a Cancel or Edit loads, its reply would end the save before Ark's answer
-- (canEditWorldBuilder); while a receipt is taken in (ReceiptGroup), the save it answers has ended already.
function SceneEditor:canSaveGroup()
	local group = self.LastEditedGroup
	return not (self.PendingSave or self.ReceiptGroup or group == nil or self.Groups[group] == nil or self.Groups[group].props.groupId == nil or WorldBuilder.editGroupGone == group
		or isWorldBuilderGroupStale(group) or hasWorldBuilderMergeBlockers() or WorldBuilder:removeWaits() or not canEditWorldBuilder())
end

-- The rows of the group in edit when it can be saved: something changed and every shape posted is the one edited
function SceneEditor:saveRows()
	if not self:canSaveGroup() then
		return
	end
	local rows, deleted, posted = self:mergeRows(self.LastEditedGroup)
	if rows and #rows + #deleted > 0 then
		return rows, deleted, posted
	end
end

-- The Save link: the rows are taken now and kept with their save_id until a reply names it, so a repeat after a lost
-- reply posts the same save. The form needs its submit to post (CGroupHTML::submitForm).
function SceneEditor:saveMerge()
	WorldBuilder:applyTyping()
	readWorldBuilderScene()
	local rows, deleted, posted = self:saveRows()
	if rows == nil then
		return
	end
	-- the player's version of each shape posted, for the conflicts of Ark's reply, which may come once the place is
	-- unloaded (CWorldBuilder::saveMerged); a removed shape has none
	local states = {}
	for db_id in pairs(posted) do
		local _, shape_id = self:findShape(self.LastEditedGroup, db_id)
		if shape_id then
			states[db_id] = self:shapePose(shape_id)
		end
	end
	local packed = {}
	for i, row in ipairs(rows) do
		packed[i] = self:enc64(row.id..":"..Json.encode(row.values))
	end
	local group = self.LastEditedGroup
	local props = self.Groups[group].props
	self.PendingSave = {save_id = self:newSaveId(), group = group, group_id = props.groupId, scene = self.sceneId, rows = packed,
		deleted = deleted, posted = posted, states = states, known_id = self:highestId({self.LoadedShapes[group] or {}, props.skipped or {}})}
	worldBuilderSavePosted(self.PendingSave.group, self.PendingSave.save_id, posted)
	self:sendPendingSave()
end

-- The post waits for Ark's pages as their other requests do (WorldBuilder:queueBrowse); its form goes on the page just
-- before its submit, as one rendered earlier would replace a page Ark still answers
function SceneEditor:sendPendingSave()
	local save = self.PendingSave
	if save == nil or not WorldBuilder:ownsSave(save) or WorldBuilder:removeWaits() then
		return
	end
	WorldBuilder:queueBrowse({page = self.HtmlId, save = save, send = function()
		-- a Remove asked after the save goes after it in the queue. A save whose window ended (dropWindowWork) still
		-- goes, once: Ark's show_group after it is to show its rows. One too large to post (WorldBuilder:saveTooLarge)
		-- never goes again, also from a retry queued before Ark's refusal.
		if (self.PendingSave ~= save and not save.left) or (save.left and save.out) or save.tooLarge then
			return false
		end
		-- a reply seen before belongs to the post this one replaces; the end of this one is the save's (onArkPage)
		save.answered = nil
		save.sent = true
		save.out = true
		if not save.left then
			WorldBuilder:arkStatus(i18n.get("uiWbSavePending"):toUtf8())
		end
		WorldBuilder.arkBase = self.baseUrl
		-- the save_id also in the address: Ark answers a body too large to read by it (SAVE_TOO_LARGE)
		self:postTo(self.HtmlId, self.baseUrl.."_SaveShapes&save_id="..save.save_id, self:pendingFields(save))
		return true
	end})
end

function SceneEditor:pendingFields(save)
	-- known_id: Ark forgets a save_id with its session; a new shape it finds stored under a higher number is then this
	-- save's own, sent before
	local fields = {{"group", save.group}, {"group_id", math.floor(save.group_id)}, {"scene_id", save.scene}, {"merge", "1"},
		{"save_id", save.save_id}, {"known_id", math.floor(save.known_id)}, {"rows", tostring(#save.rows + #save.deleted)}}
	-- each kind of row in one field: PHP drops the fields past max_input_vars, which a field per row reaches with a big
	-- group. A row (base64) and a "db_id:fingerprint" hold no space.
	table.insert(fields, {"shape_rows", table.concat(save.rows, " ")})
	table.insert(fields, {"deleted_rows", table.concat(save.deleted, " ")})
	return fields
end

-- A form that posts the fields, {name, value} in order, and the opening's token to Ark's action; html_submit_form
-- posts it through its submit
function SceneEditor:postForm(action, fields)
	local html = '<form action="'..htmlText(action)..'" method="POST">'
	-- CGroupHTML::htmlINPUT decodes a hidden value once more after the html parser did, so an & is escaped twice: a
	-- name holding entity text such as "&amp;" posts back unchanged. Goes when that second decode goes.
	local function hidden(name, value)
		return '<input type="hidden" name="'..name..'" value="'..htmlText(value):gsub("&", "&amp;")..'" />'
	end
	for _, field in ipairs(fields) do
		html = html..hidden(field[1], field[2])
	end
	-- a visitor's spawn asked again (WorldBuilder:runSkippedSpawn) may go without an opening before it
	if self.editToken then
		html = html..hidden("token", self.editToken)
	end
	return html..'<input type="submit" /></form>'
end

-- Every request to Ark is a post into one of the builder's hidden pages: the token goes in its body, never into an
-- address the web server logs. Returns the form, which the scene panel's page shows until Ark answers.
function SceneEditor:postTo(id, url, fields)
	-- Ark's wrapper notes this send's page anew (WorldBuilder:pageOutcome)
	WorldBuilder.arkPages[id] = nil
	WorldBuilder.arkPageRanAt[id] = nil
	local form = self:postForm(url.."&wbnonce="..WorldBuilder:newNonce(id), fields or {})
	getUI(id):renderHtml(form)
	runAH(nil, "html_submit_form", "name="..id.."|button=0")
	return form
end

-- Ark's _Exit closes the window (SceneEditor:closeWindow) and resets the scene
function SceneEditor:leaveScene()
	-- the reply resets the scene, so a change made before it is lost (WorldBuilder:groupAction)
	self.ReloadAsked = true
	WorldBuilder.redraw = true
	WorldBuilder:browseArk(self.baseUrl.."_Exit")
end

-- Ark's page is never shown (world_builder.xml content:ark): Ark's texts go to the scene panel and the status bar,
-- which also offers what the page did. A pending save's form goes on the page when it is posted (sendPendingSave).
-- reply: Ark's id of the answer the text belongs to; a text read before the group list held is late and says nothing
-- about the groups now (Ark's own calls pass a color second).
function SceneEditor:get_html(message, _, reply)
	if getUI(self.HtmlId, false) == nil or self.baseUrl == nil then
		return
	end
	if self:isOlderReply(reply, self.GroupIdsReply) or self:isLateReply(reply) then
		self:noteReply(reply, false)
		return
	end
	self:noteReply(reply, true)
	WorldBuilder:arkReply(message)
end

-- VERSION --
FILE_SCENEEDIT_VERSION = 44
