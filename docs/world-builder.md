# World Builder

Created by Xiao

The World Builder is the editor in the game client for the scenes of Ark. It places, moves and removes shapes and effects and sets their collision. The team can also change the fixed decor of a continent as a preview and export the changes as a list.

The client part is `CWorldBuilder` (`ryzom/client/src/world_builder.cpp`) and the Lua table `WorldBuilder` (`world_builder.lua`). Ark, a separate web project, stores the scenes (`mSceneEditor`).

- **Scene shape**: a placed shape or effect. It belongs to one group of an Ark scene.
- **Fixed decor**: an instance in an `.ig` of the continent.
- **Builder group**: a group made in the builder with **Create group**. Ark does not know it.

## Who may do what

| Right | DEV | EM | SGM | GM | Players |
|---|---|---|---|---|---|
| Open the builder without Ark | yes | yes | yes | yes | no |
| Edit fixed decor, export it, **Move character here** | yes | yes | yes | no | no |
| Edit as team inside an Ark scene | yes | yes | no | no | no |
| Place any file in an Ark scene | yes | yes | yes | yes | only where the scene has no file rule |
| Open any guild's island and edit it from anywhere | yes | yes | no | no | no |
| Set the link of a shape | yes | yes | no | no | no |
| Switch **GI active** of a file | yes | no | no | no | no |

- Whoever does not edit as team in an Ark scene, SGM and GM included, changes only the group in edit.
- Guild islands and own scenes have the file rule: players place only files that are GI active. Script, act and event scenes take any valid file name.
- A guild island is saved by the leader, a high officer or a member listed in the guild option `se_access`, and they must stand on it. DEV and EM need neither.
- An own scene is saved by its owner, a script scene by whoever has write access to the script.

The client (`CWorldBuilder::allows()`) only hides what Ark would refuse. Ark checks every save again.

## Opening and closing

- Team: `/builder`, the line **World Builder** in the Milko menu, or the key action `world_builder`, which has no default key.
- Players: only from their scene in Ark, which runs the action handler `world_builder` with `open`.
- It does not open in Ring sessions or while the character is dead. Death closes it.
- A teleport closes it for everybody who does not edit as team in the scene. Players lose unsaved changes and open it again from Ark, SGM and GM with `/builder`.
- With unsaved changes the close asks first, the team only when they can be saved now. **Save** closes it once Ark has stored them, **Close** closes it at once. The team finds its changes again when it opens the builder, players lose them.
- While it is open the other game windows are hidden, and the interface cannot be reset or switched to another desktop.

## Windows

| Window | Content |
|---|---|
| Toolbar | tools, World or Local axes, pivot (Center, Last, Point), Grid, steps, Ground, Slope, Pivots, Vertices, undo, redo, duplicate, delete, free camera, Save, **?** |
| **Shapes**, while a group is in edit | search, categories, favourites, recent shapes, tags, brush, **Keep size**, **Keep rotation**, file switches |
| **Scene** | **Add group**, the next step, the recent changes, the groups of the scene with their color, Show, Hide, Edit and Remove, **Reload scene**, **Guild islands**, **Leave scene**, **Open Ark**, builder groups, conflicts, **Create group** |
| **Properties** | name with a sign that copies it, position, rotation, scale, collision and link of the selection |
| **Team tools** | **Move character here** and the fixed decor |
| Status bar | tool, messages, cursor position, group in edit |
| **Help** | a short guide and all keys and mouse actions; **?** in the toolbar opens and closes it, Esc closes it |

The windows have two styles. **Ryzom**, the default, looks like the game's other windows and follows the player's interface color and window opacity; **Clean** is dark, slightly transparent glass. The style is chosen in the game's configuration under **INTERFACE > WINDOWS**, line **World Builder windows**, and also changes an open World Builder when it is applied.

## Mouse and keys

| Input | Effect |
|---|---|
| Click, also on a row in **Scene** | select the object or its builder group, on empty ground deselect. Shift or Ctrl adds it or takes it out |
| Drag | box selection. Shift or Ctrl adds, Alt takes the objects alone |
| Alt + click, double click | the object alone, not its builder group |
| Drag a handle | move, rotate or scale. Ctrl leaves out the grid and the rotate step, or takes the grid |
| Short right click on the selection, right click on a row in **Scene** | menu. A row that is not selected is selected first |
| 1, 2, 3, 0 | Move, Rotate, Scale, Select |
| 4 | collision mode on or off |
| G | grid on or off |
| Ctrl+Z, Ctrl+Y, Ctrl+D, Delete | undo, redo, duplicate, delete |
| End | **Drop to ground** |
| Arrows, Page Up, Page Down | one step sideways, away and back, up and down. Shift: a tenth |
| H, Shift+H, Alt+H | hide the selection, hide everything else, show all |
| F | focus the selection with the free camera |
| Shift+F8 by default | free camera on or off; off each time the World Builder opens. A player's stays within 500 m of the character |
| E, Q, Ctrl+Page Up, Ctrl+Page Down | fly up, down (free camera). Q and E only while they are no movement keys |
| Wheel, right button + wheel | zoom, fly speed (free camera) |
| Middle drag, with Shift | turn the camera around the selection or the point under the pointer, pan it to the side, up and down (free camera) |
| Click, held left button with an armed shape | place it, spread shapes with the brush. Shift + click keeps it armed |
| Esc, short right click, a click on it in **Shapes** | put the armed shape away. During a brush stroke only the stroke is dropped |
| Esc while sorting | end the drag, then the sorting |
| Enter, Esc in the field for a group's name | take the name, close the field |
| Ctrl + click in **Shapes** | mark several shapes |
| Right click in **Shapes** | **Sort list**, on a category also its menu |
| Drag in **Shapes** while sorting | put a category in another place, the marked shapes into another category |
| Drag a title bar | move the window |
| Drag the inner edge of a column, the edge over **Properties** | its width, their height |

A step key uses the move or the rotate step of the toolbar, 1 degree when the rotate step is Free and 1 % when scaling. A held key is one undo step. For players with nothing selected, End, the digits, Delete and Ctrl+D keep their game action, as Ctrl+Z and Ctrl+Y do with nothing to undo or redo.

## Placing

1. Put a group of the scene in edit with **Edit** in **Scene**, or make a new one with **Add group**. **Shapes** opens with it. Only one is in edit at a time.
2. Click a shape in **Shapes**. It hangs under the pointer.
3. Click in the world. Shift + click keeps the shape armed.

- The search takes words, `#tag` for tags only and `cat:` for a category. Ctrl + click marks several shapes, a right click on a category opens its menu.
- **Keep size** and **Keep rotation** give the next shape the size and the rotation of the object placed or changed last, also when that one is deleted. The size is taken in percent of the shape's own. Both rest while the brush is on, and after a restart of the client or with another character a shape has to be placed or changed first.
- **Sort list** in the right-click menu of **Shapes** turns the list into sorting, until **Done sorting** or Esc. Nothing can be placed meanwhile. A category is dragged by its name to another place. A click marks a shape, Shift + click all up to it, and a drag takes the marked shapes into another category, where they stand by name.
- Out of **All shapes**, **Favourites** and **Recent** shapes are only added to the other category, and dragging them into **Favourites** marks them as favourites. At first **Favourites** and **Recent** come first and **All shapes** or **All client files** last; they can be dragged, too. An order saved by an older client is changed to that once. A category new in Ark comes after the one it follows there, **Reset all** brings the first order back.
- A new shape gets its collision size from `world_builder_collisions.lua`, under the middle of its mesh as with **Fit**. A file that is not listed gets the box around its whole mesh, one listed as `false` starts with its collision off. So do effects (`.ps`).
- **Duplicate** copies scene shapes. The copy of a builder group becomes a new builder group.

## Handles and grid

- An axis handle works along or around one axis. The middle handle moves freely on the surface under the pointer, or scales evenly. Arrows and a ring in the middle move, circles rotate, boxes scale.
- With the pivot **Center** the handles of one object stand under the middle of its shape, at the height of its own point, and it turns and scales about them. **Last** has them at its own point. Effects always have them there.
- Move steps: 0.1, 0.25, 0.5, 1, 2, 5 and 10 m. Rotate steps: Free, 5, 15, 30, 45 and 90 degrees. The client starts with 1 m and Free.
- **Grid** moves in steps: along an axis from where the drag started, in a free move on a world grid. Ctrl switches it while dragging and leaves out the rotate step.
- The lines reach 30 m around the pointer or the selected object. They show on what a character can walk on (ground, bridges, floors) and on water.
- **Ground** puts a free move exactly on the ground, without the grid. **Slope** also tilts the object to it.
- **Pivots** and **Vertices** let a free move snap to other objects.
- Several selected objects are changed as one: position and rotation as an offset, size in percent.
- The scale of one object is a number for each axis. **%** in the row switches to two fields for all three axes: the left one is the number, empty while the axes differ, and sets all three to it; the right one is in percent, 100 is the shape's own size, as with the brush: it shows the X axis, and the axes keep their ratio.

## Brush

With **Brush** on, holding the left button spreads the armed shape and the marked ones around the pointer. One stroke is one undo step.

| Field | Range | Default |
|---|---|---|
| Spacing | 0.1 to 1000 m | automatic, from the width of the shapes |
| Width | 0 to 100 m, 0 places a row | automatic, 4 times the spacing |
| Size | 1 to 10000 % | 80 to 120 |
| Turn | -3600 to 3600 degrees | 0 to 360 |

- With the brush on, a click on a shape also marks the others of its kind, for example all `fy_s2_palmtree_*`.
- **Follow slope** tilts the shapes to the ground.
- The brush keeps its spacing to other shapes and stays out of the fixed decor on land. It sets no effects.
- Ground inside a house or under a bridge gets nothing while the pointer is beside it or a wall stands between.
- Limits: 200 shapes in a stroke, 5000 in a group, 2000 new ones in a save, 10000 in a scene. They are the brush's own: placing single shapes and duplicating do not check them, and Ark has no such numbers.

## Groups in Scene

**Scene** names the next step at the top of its list and marks its button: **Open Ark** without a scene, **Add group** in a scene without groups, **Edit** on every group while none is in edit. Ark's open window, the open name field and an empty group in edit get the sentence only. There is none with unsaved changes or while a warning waits.

**Add group** turns into a field for the name with **Save** and **Cancel**. The new group goes into edit by itself, unless another one is in edit or unsaved changes would be lost. When Ark refuses the name, the field comes back with it.

Each group in **Scene** has a small field before its name. A click on it opens the choice of its color: ten colors or none. All rows of the group then have a light background in that color. Only this character sees it, on this computer. The color of a group goes when the group is deleted.

The arrow before it folds the rows of a group of the scene in edit, a builder group or a decor file. A folded group keeps its actions and its line of changes, and its name is marked while the selection is in it. The client keeps this for the character and the scene, too.

A group that is only shown lists its shapes as well. It is folded when the scene opens and unfolded after a click on **Show**. A click on one of its shapes frames it and shows its values in **Properties**, F flies to it. Nothing of it can be changed.

**Recent changes** above the groups lists the ten objects placed or changed last, as far as Undo goes back. A builder group changed as a whole is one of them.

A right click on the head of a group offers **Select all**, **Focus** and **Hide**. What is hidden offers only **Show**. A group that is not in edit has no **Select all**.

## Builder groups

- **Create group** joins the selection under a name. A click on one member then selects the whole group. The button under the list of **Scene** needs several selected objects and asks for the name; with one builder group selected it is **Rename**. In the right-click menu the group gets the next free name at once.
- **Attach to last selected** ties the selection to the object selected last. With a builder group in the selection the rest joins that group. **Detach** unties it.
- A builder group holds shapes of one scene group only. The team can also add fixed decor.
- The client keeps builder groups and what is attached to what in a file per character, on this computer only. Ark and other players do not get them.
- They come back with their pivot at the next login. An object that Ark no longer has drops out, as does a shape that was never saved.
- Groups that hold only shapes of another Ark scene are listed when that scene is open. When a group of the open scene takes the name of one of them, that one gets the next free number.
- A damaged file is kept as a `.bak`, and the lines that can be read are used.

## Collision

- **Collisions** in the toolbar shows the boxes of all shapes within 200 m of the camera, those of the selection in yellow, and what else stands in a character's way. A hidden shape has its box too, as it still stops characters.
- Collision mode (key 4) turns the handles to the collision boxes of the selection.
- A box turns around its vertical axis only. Its smallest size is 0.01 m.
- **On** switches the collision on or off. **To shape** puts the box back to the shape, **Fit** also sets its size.
- A box that is off is stored with `col pos x` = 0.
- A box wider than 40 m (`RYZOM_PACS_PRIMITIVE_SIZE_MAX`) gets a warning, as it may not stop characters everywhere.

## Fixed decor

DEV, SGM and EM switch on **Edit fixed decor** in **Team tools**. The switch goes off when the builder closes. The changes are a preview on the own client, and closing the builder ends the preview.

- **Export decor changes** writes the list to `save` and copies it to the clipboard. The list is read again when the builder opens in a later session.
- **Clear decor changes** writes a `.bak` of the list and deletes the list.
- Deleting removed decor again restores it.
- Parts moved by the door manager cannot be changed.

The list is tab-separated: `continent`, `ig`, `ig_pos x y z`, `instance_index`, `shape`, `action`, `x y z`, `new x y z`, `rot x y z`, `scale`. `action` is `remove` or a comma list of `move`, `rotate` and `scale`.

## Saving

Shapes are sent only by **Save**: the rows changed, added or removed since the group was loaded, each stored one with the fingerprint it was loaded with. Editing waits until Ark answers. If no answer comes, **Save again** posts the same save with the same `save_id`. Ark keeps the receipts of the last 16 saves of a group in its session, so a repeated save is not stored twice.

Ark checks before it stores:

- the edit token of the session, the right to save the scene and, on a guild island, the place of the character
- that the scene and the group still exist and that no other save of the scene is running (it waits up to 5 seconds)
- that the save is complete and fits `memory_limit` and `post_max_size`
- file names (`a-z`, `0-9`, `_`, `.`, `-`, ending in `.shape` or `.ps`) and, under the file rule, that the file is GI active
- that all numbers are finite and the scale is above 0. A stored mirrored axis may stay
- links: a save never changes them. They have their own request

If a check fails, nothing of the save is stored and the group stays in edit with its changes.

## Two editors on one group

Several people can have the same group in edit. Ark merges a save shape by shape:

- A shape is written only if the stored one is still the one the editor loaded.
- Otherwise it is a conflict and the stored shape stays. **Scene** lists it with **Keep mine**, which puts the own version back as a change to save, and **Take theirs**.
- A shape that somebody else deleted stays deleted.
- When the whole group was deleted in Ark, only **Discard** is left.

## Files in the repository

| File | Content |
|---|---|
| `ryzom/client/src/world_builder.cpp`, `.h` | `CWorldBuilder`: rights, selection, handles, undo, collision, fixed decor, `/builder` |
| `ryzom/client/src/world_builder_brush.cpp`, `.h` | `CWorldBuilderBrush`: where a stroke places its shapes |
| `ryzom/client/src/world_builder_list_file.cpp`, `.h` | reading, writing and backup of the list files |
| `ryzom/client/src/interface_v3/lua_ihm_ryzom.cpp` | the Lua functions |
| `ryzom/client/data/gamedev/interfaces_v3/world_builder.xml` | windows and saved switches, loads the next six files |
| `.../world_builder.lua` | windows, shape list, requests to Ark |
| `.../world_builder_brush.lua` | the brush fields and limits |
| `.../world_builder_collisions.lua` | collision sizes of new shapes |
| `.../world_builder_colors.lua` | the colors of the groups, folding them |
| `.../world_builder_help.lua` | the help window |
| `.../world_builder_sort.lua` | sorting the shape list |
| `.../sceneedit.lua` | `SceneEditor`: the shapes and groups Ark sent, and the save |

## Lua functions

Registered in `CLuaIHMRyzom::RegisterRyzomFunctions`. `worldBuilderAllows` takes the names in `BuilderActionNames`, for example `EditScene`.

| Purpose | Functions |
|---|---|
| Rights and state | `worldBuilderAllows`, `canEditWorldBuilder`, `getWorldBuilderEditGroup`, `isWorldBuilderHeld`, `isWorldBuilderDragging`, `isWorldBuilderBrowsing`, `isWorldBuilderGroupStale`, `hasWorldBuilderMergeBlockers`, `readWorldBuilderScene`, `removeWorldBuilderEditShapes` |
| Objects and groups | `getWorldBuilderObjects`, `selectWorldBuilderObject`, `viewWorldBuilderShape`, `getWorldBuilderViewedShape`, `selectWorldBuilderMenuObject`, `selectWorldBuilderGroup`, `focusWorldBuilderGroup`, `resetWorldBuilderObject`, `setWorldBuilderObjectVisible`, `setWorldBuilderGroupVisible`, `editWorldBuilderGroup`, `getWorldBuilderFreeGroupName`, `setWorldBuilderGroupColor`, `worldBuilderAddedShapes` |
| Position and collision | `getWorldBuilderTransform`, `setWorldBuilderTransform`, `changeWorldBuilderSelection`, `getWorldBuilderCollision`, `setWorldBuilderCollision`, `showWorldBuilderCollisions`, `setWorldBuilderSnap` |
| Placing and brush | `setWorldBuilderPlacing`, `getWorldBuilderPlacePos`, `setWorldBuilderKeep`, `poseWorldBuilderPlaced`, `fitWorldBuilderPlaced`, `getWorldBuilderShapeFiles`, `getWorldBuilderShapeWidth`, `setWorldBuilderBrush`, `startWorldBuilderStroke`, `getWorldBuilderStroke`, `poseWorldBuilderStroke` |
| Save and conflicts | `worldBuilderSavePosted`, `worldBuilderSaveMerged`, `worldBuilderSaveDropped`, `worldBuilderOwnsSave`, `worldBuilderEditsLapsed`, `worldBuilderRowsStored`, `worldBuilderRestoreAsked`, `worldBuilderGroupsListed`, `worldBuilderSceneOpened`, `worldBuilderMergeReplyEnded`, `getWorldBuilderConflicts`, `resolveWorldBuilderConflict`, `worldBuilderDecideConflicts`, `worldBuilderDropConflicts` |
| Shape list file | `readWorldBuilderShapes`, `saveWorldBuilderShapes` |
| General | `getPointerDown`, `getShapeStamp`, `toLowerUtf8` |

## client.cfg

There is no new variable.

| Entry | Use |
|---|---|
| `XMLInterfaceFiles` | needs `"world_builder.xml"`, which `client_default.cfg` has |
| `WebIgMainDomain` | address for **Open Ark** when no scene is open |
| `Fly` | base of the fly speed, 25. Read by development builds only; the wheel sets 1/16 to 16 times of it |

## Files in `save`

| File | Content |
|---|---|
| `world_builder_shapes_<character>.xml` | own categories, the order of the categories, favourites, the 20 recent shapes, tags and the colors of the scene groups. It is deleted with the character |
| `world_builder_view_<character>.xml` | the folded groups of **Scene**, and that an older order of the categories was changed. It is a file of its own, as a client that does not know a record in the file above saves nothing to that one. Without it no group is folded, and the order is changed once more. It is deleted with the character |
| `world_builder_groups_<character>.tsv` | builder groups with their colors and attached objects. It is deleted with the character |
| `decor-changes_<application>_<login host>_<character id>_<first connection>.tsv` | the exported list of decor changes. It becomes a `.bak` when the character is deleted |

## Known limits

- Undo keeps 50 steps. Save, links, file switches, group colors and **Ungroup** have no undo.
- Hiding is only a view. It is not saved, and everything shows again when the builder closes.
- A link can be set only on a shape that is already stored.
- New shapes and copies are never mirrored. A stored mirrored shape loses its mirror when its size changes.
- **Active** and **GI active** belong to the file and apply to every scene.

## Going live

The client and Ark go live together, while the game is down. The old client with the new Ark and the new client with the old Ark are not supported.

An effect without a row in Ark's table `ps` counts as active but not as GI active, so players cannot place it under the file rule. After going live a DEV has to release the two fire effects `ge_feudecamp.ps` and `ge_mission_reverbere.ps` once: open an Ark scene, put a group in edit, click the effect in **Shapes** and switch on **GI active**.
