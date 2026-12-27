// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010-2021  Winch Gate Property Limited
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as
// published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.



#ifndef CL_WORLD_BUILDER_H
#define CL_WORLD_BUILDER_H

#include <cfloat>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "nel/misc/types_nl.h"
#include "nel/misc/vector.h"
#include "nel/misc/vector_2f.h"
#include "nel/misc/vectord.h"
#include "nel/misc/quat.h"
#include "nel/misc/matrix.h"
#include "nel/misc/rgba.h"
#include "nel/misc/geom_ext.h"
#include "nel/misc/aabbox.h"
#include "nel/misc/polygon.h"
#include "nel/misc/cdb_leaf.h"
#include "nel/misc/time_nl.h"
#include "nel/misc/smart_ptr.h"
#include "nel/3d/u_instance.h"
#include "nel/3d/u_material.h"
#include "nel/gui/event_descriptor.h"

#include "ig_enum.h"
#include "world_builder_brush.h"

namespace NLGUI
{
	class CGroupHTML;
}
namespace NLPACS
{
	class CCollisionSurfaceTemp;
}
class CContinent;
struct CLineHit;

/**
 * In-game world builder: edits the shapes of the scene editor group in edit, saved through Ark's scene editor, and
 * previews changes of the fixed decor, which stay in the client and are exported as a list for the level designers.
 * The team's tools (the decor previews and their export, and "move character here", which sends the "a Position" admin
 * command) are for privileged accounts; players edit the scene shapes of the group Ark has in edit
 * for them, within Ark's catalog rights (see allows()).
 */
class CWorldBuilder : public IIGObserver, public CWorldBuilderBrush::IScene
{
public:
	/// Pivot: the invisible pivot of a builder group, which its members are linked to
	enum TObjectType { SceneShape, Decor, Pivot };
	/// Select: no gizmo, a click or a box only selects
	enum TGizmoMode { Move, Rotate, Scale, Select };
	enum TPivotMode { PivotCenter, PivotLast, PivotCustom };
	/// What an account may do in the builder; allows() is the one place that decides it.
	enum TBuilderAction { OpenBuilder, EditScene, PlaceFromPalette, EditDecor, ExportDecor, MoveCharacter, ShowAllFiles,
		EditShapeFlagActive, EditShapeFlagGi, EditShapeLink, OpenAnyIsland, OpenAnywhere };

	/** Persistent identity of an edited object. Runtime shape ids are reused after a delete and
	  * reassigned on every load, so the editor never keeps them in its selection or undo history.
	  * Several outposts load the same .ig, so decor also needs the world position of its .ig.
	  * Two Ark scenes may both have a group of the same name.
	  */
	struct CObjectId
	{
		TObjectType		Type;
		std::string		Scene;	// Ark scene of a scene shape, empty on the local shard
		std::string		Group;	// scene group, .ig file of the decor, or name of the builder group
		NLMISC::CVector	Place;	// world position of the .ig, decor only
		uint32			Index;	// db_id in the scene group, or instance index in the .ig

		CObjectId() : Type(SceneShape), Place(NLMISC::CVector::Null), Index(0) {}
		CObjectId(TObjectType type, const std::string &group, const NLMISC::CVector &place, uint32 index)
			: Type(type), Group(group), Place(place), Index(index) {}
		bool operator<(const CObjectId &other) const;
		bool operator==(const CObjectId &other) const;
	};
	/// the children of each link parent
	typedef std::multimap<CObjectId, CObjectId> TLinkChildren;
	/// a scene group and a decor .ig may have the same name
	typedef std::pair<TObjectType, std::string> TLayer;

	struct CTransform
	{
		NLMISC::CVector	Pos;
		NLMISC::CQuat	Rot;
		NLMISC::CVector	Scale;
		NLMISC::CMatrix	getMatrix() const;
		bool operator==(const CTransform &other) const { return Pos == other.Pos && Rot == other.Rot && Scale == other.Scale; }
	};

	struct CObjectInfo
	{
		CObjectId	Id;
		std::string	Shape;
		CTransform	Transform;
		bool		Removed;
		// name of the builder group the object is in, empty when none
		std::string	BuilderGroup;
		// a pivot: the number of its members that are gone (countGoneMembers), and its color (setGroupColor)
		uint32		Missing;
		uint32		Color;
		// its place among the recent changes, 1 the newest, or 0 (getRecentChanges)
		uint32		Recent;
		// one that is not loaded has no place and no scale
		CObjectInfo() : Removed(false), Missing(0), Color(0), Recent(0) { Transform.Pos = Transform.Scale = NLMISC::CVector::Null; }
	};

	/// The collision primitive of a scene shape: Pos is relative to the shape, as setupInstance keeps it.
	struct CCollision
	{
		NLMISC::CVector	Pos;
		// Null: the shape has no primitive
		NLMISC::CVector	Size;
		double			Orientation;
		CCollision() : Pos(NLMISC::CVector::Null), Size(NLMISC::CVector::Null), Orientation(0.0) {}
		bool operator==(const CCollision &other) const { return Pos == other.Pos && Size == other.Size && Orientation == other.Orientation; }
	};

	CWorldBuilder();

	/// A button press that moves no more than this many pixels is a click, not a drag.
	static const sint32 ClickPixels = 4;
	static const uint RecentChanges = 10;
	/// Checked by every entry point in every build.
	static bool allows(TBuilderAction action);
	/// EditDecor for decor, EditScene for scene shapes and builder pivots
	static bool allowsEdit(const CObjectId &id);
	/// The action of a name the Lua side passes; false for an unknown name.
	static bool actionFromName(const std::string &name, TBuilderAction &dest);
	/// Writes text over fileName, which keeps its old text when the write fails; failedKey is the message shown then.
	static bool replaceTextFile(const std::string &fileName, const std::string &text, const char *failedKey);
	/** A player edits only the scene shapes of the group Ark has in edit; Ark's staff and the team outside an Ark
	  * scene edit every object.
	  */
	bool isInEditGroup(const CObjectId &id) const;
	/// The right to edit scene shapes or the team's fixed decor; reading and selecting need no more.
	static bool canEdit();
	/** canEdit() and no state that holds changes: a save that has no reply yet or a request that loads the group in
	  * edit again, whose reply would replace changes made meanwhile, or a group in edit Ark deleted.
	  */
	static bool canChange();
	/// One of the builder's Ark pages loads or waits to load a page; it sends a browse asked meanwhile after that one.
	bool isBrowsing(const std::string &htmlId);
	/// Inside the window scene of an account that is not Ark's staff.
	bool isPlayer() const { return _WindowScene && !_CatalogStaff; }
	/// The group a player places into and restores into, empty while a player has none.
	const std::string &getEditGroupName() const { return _EditGroupName; }

	bool isActive() const { return _Active; }
	/// The open builder selects the scene shape of this runtime id on a click, which then does not open the shape's link.
	bool selectsShape(uint32 instanceIdx) const { return _Active && _ShapeIds.count(instanceIdx) != 0; }
	void open();
	void close();
	void toggle();
	void release();
	/// The interface reset (Reset UI, a config load) is refused with a message while open: close() would show the
	/// windows it put away again and undo it.
	bool refusesInterfaceReset() const;
	/// The account's privileges came with the character list: the milko menu's line and an open builder follow them.
	void privilegesChanged();
	/// SELECT_CHAR sent this slot, at the selection and at a far TP: the links, the builder groups and the decor
	/// changes are the character's (CCharacterEntry).
	void characterSelected(uint8 slot);
	/// The deletion of the slot's character was asked: its lists go once the character list shows the slot empty.
	void characterDeleteAsked(uint8 slot);
	/// The character list came (USER_CHARS).
	void charactersListed();
	/// The character's USER_CHAR came, with its first connection time, at the login and after every far TP.
	void characterEntered();

	/// repeat: a key down sent again while the key is held
	bool handleEvent(const NLGUI::CEventDescriptor &event, bool repeat = false);
	/// The last left click was taken by the builder, so fly mode must not run it as a game action.
	bool ownsClick() const { return _Active && _OwnsClick; }
	/// Short right click: open the builder menu over the selection instead of the game one.
	bool openContextMenu();
	/// The object of a row in the scene list, for the same menu: it is selected unless it is in the selection. False when
	/// it cannot be.
	bool selectMenuObject(const CObjectId &object);
	/// Raw right and middle button events, also over windows: NLGUI gives the builder no events for them. Of the left
	/// button its press, which ends the drag of a held key and may start one in the windows, and during a loading screen
	/// its release, which ends a drag as handleEvent does.
	void mouseButton(NLMISC::TMouseButton button, bool down);
	/// A middle button drag turns or pans the camera: the fly mode leaves the mouse to it.
	bool ownsMouse() const { return _Active && _Drag == CameraDrag; }
	/// The wheel set the fly speed while the right button was down, or its release dropped a stroke: it is no menu click.
	bool rightButtonUsed() const { return _Active && _RightUsed; }
	/// -1, 0 or 1: fly down or up with Q and E.
	float flyRise() const;
	/// The free camera puts the eye at View.viewPos instead of behind it.
	bool eyeAtViewPos() const { return _Active && _EyeAtViewPos; }
	/// Once a frame in fly mode, after its move (steering: a fly key is held; stepFrom: the eye before the move): drag,
	/// zoom and focus, a player's within reach of the character.
	void updateCamera(bool steering, const NLMISC::CVector &stepFrom);
	/// The check box changed (UI:TEMP:WORLD_BUILDER:FREE_CAMERA).
	void readFreeCamera();
	/// toggle_fly while the builder is open.
	void toggleFreeCamera();
	/// Once a frame before the render.
	void update();
	/// Draw the ground grid, the brush's circle, the selection and the gizmo, in the 3D pass of the main loop.
	void display();
	/// The switch Collisions: the box of every shape near the camera; displayPACSPrimitive draws the trees and characters.
	void showCollisions(bool show) { _CollisionsShown = show; }
	bool showsCollisions() const { return _CollisionsShown; }
	/// Landscape zones were loaded or unloaded: the surfaces known there are looked for again.
	void landscapeZonesChanged();

	/** All shape instances are gone (continent change). keepDecor: the continent's igs stay loaded (a far teleport; a
	  * continent it changes is unselected afterwards), so its hidden decor stays hidden and listed.
	  */
	void clearShapes(bool keepDecor = false);

	/** The remove_shapes of Ark's pages and of other interfaces takes every shape, but the group in edit keeps its
	  * own while they hold unsaved changes. ask: the player asked for it and is asked about these.
	  */
	void removeShapes(bool ask);

	/// The yes to that question (WorldBuilder:askRemoveShapes).
	void removeEditShapes();
	/// The user was moved to another place (CUserEntity::tp, far teleport); the next update() handles it, and the
	/// free camera starts again at the game camera's eye (applyFreeCamera).
	void teleported();
	/// A far TP's last event pump before the game runs again (far_tp.cpp).
	void farTPJoined();
	/// A player teleported with a group in edit: editing waits until Ark loads that group again.
	bool isHeld() const { return _Teleported || _TeleportHold != 0; }
	/// A gizmo drag moves scene shapes or a stroke of the brush goes on: a change Lua hears of only on its release.
	bool isDraggingShapes() const { return _Drag == BrushDrag || dragsSceneShapes(NULL); }
	/// Shapes just created by the Lua side (duplicate, palette): one undo step. sources: the shape each is a copy of;
	/// the copies of a selected builder group's objects make a new group.
	void addedShapes(const std::vector<uint32> &shapeIdx, const std::map<uint32, uint32> &sources);

	/** A shape the player saved while someone else had changed or removed it: Ark kept that version. A conflict waits
	  * while its shape has no instance in edit or its group was loaded again (an unload, a far teleport, a reload), and
	  * the group's next edit load decides it (decideConflicts).
	  */
	struct CConflict
	{
		CObjectId	Id;
		// the player's version: removed, or the pose and collision posted
		bool		Removed;
		CTransform	Transform;
		CCollision	Collision;
		// Ark's revision (md5 of the stored group) and row of the group the conflict was made against, and its row's
		// fingerprint once a load of that revision brought it
		std::string	Rev;
		uint32		RowId;
		std::string	Fingerprint;
		bool		Waiting;
	};
	/// The player's version of a shape a merge save posts, taken at the Save click: the place may be unloaded by the reply
	struct CShapeState
	{
		NLMISC::CVector	Pos;
		// Euler angles in ZXY order, as the instance gives them (getShapeRot)
		NLMISC::CVector	Rot;
		NLMISC::CVector	Scale;
		CCollision		Collision;
	};
	/** Ark's reply to a merge save (WorldBuilder:onSaveMerge), before the group's reload in the same reply: the db_ids
	  * Ark gave the new shapes, and the shapes it kept its own version of (conflicts) or that are gone. The reload then
	  * keeps the selection and the undo of the group instead of dropping them. deleted are the db_ids the save
	  * removed, unposted the temporary ids of new shapes removed before the save: their undo would bring back an id
	  * the reload may give to another shape. states: the shapes posted as the save took them; rev and rowId: Ark's
	  * revision and row of the group the reply stored.
	  */
	void saveMerged(const std::string &group, const std::map<uint32, uint32> &ids, const std::set<uint32> &conflicts,
		const std::set<uint32> &gone, const std::set<uint32> &deleted, const std::set<uint32> &unposted,
		const std::map<uint32, CShapeState> &states, const std::string &rev, uint32 rowId, const std::string &saveId);
	/** Ark's edit load of the group, of revision rev and row rowId, with the fingerprint of each row it loaded and of
	  * each row it skipped (empty without one): a waiting conflict whose group is still the one it was made against, or
	  * whose row is, opens once its shape is loaded; one whose group changed lapses. true when one lapsed.
	  */
	bool decideConflicts(const std::string &group, const std::string &rev, uint32 rowId,
		const std::map<uint32, std::string> &loaded, const std::map<uint32, std::string> &skipped);
	/// The conflicts of the scene, or of its group only, end: the player's window ended, Ark's group went, Discard, Cancel
	void dropSceneConflicts(const std::string &scene, const std::string *group = NULL);
	/// Ark opens a scene (SceneEditor:reset(1)): no conflict or Undo step of the session before applies to it
	void sceneOpened();
	/// The page that brought the merge save's reply ended (WorldBuilder:onArkPage)
	void mergeReplyEnded() { _MergeReply = false; }
	/// A user action that edits or saves reads the SceneEditor tables first, as Lua and Ark change them after the
	/// frame's read; a change is shown as the frame's read shows it. true when the read changed the selection.
	bool readSceneBeforeAction();
	/// Someone else wrote the group, or these of its rows, before the edits: they, the selection and the conflicts lapse.
	void editsLapsed(const std::string &group, const std::set<uint32> *indexes = NULL);
	/// The rows Ark stores of the group, sent by the reload after a save of it; upTo: the highest row number the save
	/// knew, as a higher one was given after it.
	void rowsStored(const std::string &scene, const std::string &group, const std::set<uint32> &rows, uint32 upTo);
	/** The merge save saveId of the group in edit was assembled, posting these db_ids: the poses of its builder groups
	  * and of their stored members it changed are kept until the save ends, once per save. Should Ark's reply be lost,
	  * the group's next load in edit tells by them whether Ark stored the save.
	  */
	void savePosted(const std::string &group, const std::string &saveId, const std::set<uint32> &posted);
	/// The save ended with Ark's reply or refusal, or its group went: its poses go.
	void saveEnded(const std::string &saveId);
	/// The save was posted by this character and has not ended: Ark's answer to it is this character's.
	bool ownsSave(const std::string &saveId) const;
	/// The save ended without a reply (a close, a Reload, a reset): its poses wait for the group's next table in edit,
	/// which asks the restore of the pivots (restoreAsked).
	void saveDropped(const std::string &saveId);
	/** A request that loads the group in edit again and drops its changes (Cancel, Reload) was sent: the group's next
	  * table in edit takes its builder pivots back to their loaded poses. asked false: the request's page ended without
	  * that load.
	  */
	void restoreAsked(const std::string &group, bool asked);
	/// Ark's list of the scene's groups with their rows: the poses and restores of its groups gone or another row go.
	void groupsListed(const std::string &scene, const std::map<std::string, uint32> &rowIds);
	const std::vector<CConflict> &getConflicts() const { return _Conflicts; }
	/// keep: the player's version goes onto the reloaded shape; otherwise Ark's version stays. Each is one undo step.
	void resolveConflict(uint index, bool keep);

	void select(const CObjectId &id, bool add);
	/// every pickable object of a scene group or a decor .ig; with place, of the .ig loaded there only
	void selectGroup(TObjectType type, const std::string &group, bool add, const NLMISC::CVector *place = NULL);
	/// members: the objects of a selected builder group in place of its pivot
	void getSelection(std::vector<CObjectInfo> &dest, bool members = false) const;
	void getObjects(std::vector<CObjectInfo> &dest) const;
	/// Shows the box and the values of a shape of a group only shown, by its runtime id, in place of a selection: no edit
	/// takes it, and whatever selects or clears the selection ends it.
	void viewShape(uint32 idx);
	/// the runtime id of that shape, -1 without one
	sint32 getViewedShape() const;
	/// Runtime shape id of an editable scene shape, -1 when it is not loaded.
	sint32 getShapeIdx(const CObjectId &id) const;
	/// A merge save posts only what changed, so a shape that did not load holds it back no more; a stale group or a
	/// runtime id another script took still does, since the shape there is not the one edited.
	bool hasMergeBlockers() const { return _MergeBlocked; }
	/// After a continent change the runtime ids of the group may belong to new shapes of other scripts.
	bool isGroupStale(const std::string &group) const;
	/// Surface under the pointer, where the palette places a new shape on a click; with the brush the ground it places on.
	bool getPointerPlacePos(NLMISC::CVector &dest);
	/** The palette has this shape armed, "" for none: it hangs under the pointer, and the next left click on the world
	  * places it instead of selecting. false when it is not armed: the right to place or canChange refused, or the
	  * shape did not load.
	  */
	bool setPlacing(const std::string &file);
	/** NULL: a click places the armed shape. Otherwise the shapes of the settings come in turn, and held down the button
	  * spreads them around the pointer and along its way, as one undo step. tilts: they lean with the ground, else they
	  * stand upright.
	  */
	void setBrush(const CWorldBuilderBrush::CSettings *settings, bool tilts);
	/// The next shape a click places takes the size and the rotation of the scene shape placed or changed last (takeLast).
	void setKeep(bool size, bool rotation);
	/// Gives a shape just created the collision box of a Fit, on the floor it was placed on
	void fitPlaced(uint32 shapeIdx);
	/// Gives the shape a click just created what it keeps of the last one, which the collision follows
	void posePlaced(uint32 shapeIdx);
	/** The larger level side of the shape's box, a meter for one without a box; 0 when the client cannot load it.
	  * foot: the same for what stands from the ground to a character's height, as the trunk of a tree.
	  */
	float getShapeWidth(const std::string &file, float &foot);
	/// The left button went down with the brush on (WorldBuilder:startStroke): at most room shapes for this group
	void startStroke(const std::string &group, uint room);
	/// The shapes to place while WorldBuilder:placeStroke runs
	const std::vector<CWorldBuilderBrush::CPlaced> &getStroke() const { return _Stroke; }
	/// Gives the created shapes, by their number in getStroke(), their turn, tilt and size, which the collision follows
	void poseStroke(const std::map<uint, uint32> &shapeIdx);
	/// The brush's ground: the landscape and the water, or the floors a character walks on, as they are drawn
	bool getGround(const NLMISC::CVector &pos, float reach, bool floor, CWorldBuilderBrush::CGround &ground);
	bool isShut(const CWorldBuilderBrush::CGround &pointer, const CWorldBuilderBrush::CGround &ground);
	/// Esc: the help goes and leaves an armed shape; false when it was not open.
	bool closeHelp();
	/// Esc or a short right click: the armed shape goes, also from the palette (WorldBuilder:disarmPlacing); false when
	/// none was armed.
	bool cancelPlacing();
	/// Esc: the shape list's sort mode ends, or first the drag under way in it; false when it was not on.
	bool cancelSorting();
	/// Esc: the field for a group's name goes when it has the keyboard, or when none has it; false when none went.
	bool cancelNaming();
	/// Fly mode speed multiplier, set with the wheel while the builder is open.
	float flySpeedFactor() const { return _Active ? _FlySpeed : 1.f; }
	/// Scene editor shapes use Euler angles in ZXY order.
	static NLMISC::CVector toEulerZXY(const NLMISC::CQuat &rot);

	void setGizmoMode(TGizmoMode mode);
	void setLocalSpace(bool local);
	void setSnap(bool snap, float moveStep, float rotateStep);
	void setSurfaceSnap(bool surface, bool alignToNormal);
	void setObjectSnap(bool objectSnap, bool vertexSnap);
	void setPivotMode(TPivotMode mode);
	/// The custom pivot goes to the surface point under the pointer when the context menu opened.
	void setPivotHere();
	/// While on, a move drag of the gizmo moves the custom pivot only.
	void toggleMovePivot();
	/// While on, the gizmo moves, turns and sizes the collision boxes of the selected scene shapes instead of the shapes.
	void toggleCollisionMode();
	/// The box goes under the middle of the shape, turned with it; fit: also sized to it. One undo step.
	void collisionToShape(bool fit);
	/// Off moves the box to world x = 0, as Ark's properties dialog does; On puts it back under the shape. With some off
	/// all go on.
	void toggleCollision();

	void undo();
	void redo();
	void deleteSelection();
	void dropSelectionToGround();
	/// The selection moves in front of the character.
	void bringSelection();
	/// Back to the pose of the last load from Ark, of the placement this session, or of the .ig for decor;
	/// part: "pos", "rot", "scale", "col_pos", "col_size", "col_rot" or "all". One undo step.
	void resetSelection(const std::string &part);
	/// One object of the selection; the other selected objects stay where they are.
	void resetObject(const CObjectId &id, const std::string &part);
	/// Links the other selected objects to the last one; with a builder group selected they join it. One undo step.
	void parentSelection();
	/// The selected objects leave what they are linked to, and a selected builder group ends. One undo step.
	void unparentSelection();
	/// Links the selection to the builder group of this name, made where the gizmo is when it is new. The other groups
	/// selected end in it. One undo step.
	void groupSelection(const std::string &name);
	/// The same with a new group, "<base> 1" or the next number that is free.
	void createGroup(const std::string &base);
	/// name with its number, or first, counted up to one no builder group has. clear: a group that Undo emptied goes for its
	/// name, and with it the redo that would fill it.
	std::string freeGroupName(const std::string &name, uint first, bool clear = true);
	/// The one builder group selected gets the name, unless another group has it. One undo step.
	void renameGroup(const std::string &name);
	/// The members stay where they are.
	void deleteGroup(const std::string &name);
	/// The number of the builder group's color in the scene tree (world_builder_colors.lua), 0 for none. No undo step.
	void setGroupColor(const std::string &name, uint32 color);
	/// Drops the links of the members that are gone, which would keep the group from moving.
	void unlinkMissing(const std::string &name);
	/// Selects the layer of the object the context menu was opened on.
	void selectMenuLayer();
	/// The camera flies to the selection or the shape viewed, or to a scene group or a decor .ig, and the free camera goes
	/// on for it. shapes: the runtime ids of the shapes of a group that is only shown.
	void focusSelection();
	void focusGroup(TObjectType type, const std::string &group, const std::set<uint32> &shapes);
	/// The last selected object that is loaded, for the properties, and the scale its file gives it; false when none is.
	bool getSelectionTransform(CTransform &dest, NLMISC::CVector &ownScale);
	/// Values typed into the properties for every selected object: part is "pos", "rot" (Euler ZXY in degrees) or
	/// "scale"; an axis is set to its value, or moved by it where relative is set.
	void setSelectionTransform(const std::string &part, const NLMISC::CVector &value, const bool relative[3]);
	/// The size of the selection against the one it was made with, 1 for the same.
	float getSelectionSize() const { return _Sized.Size; }
	/// another one each time the numbers of the selection start at 100 % again
	uint32 getSizeSelection() const { return _Sized.Selection; }
	/// Moves ("pos") or turns ("rot", Euler ZXY in degrees) the whole selection by value, along the axes and around the
	/// point of the gizmo, or gives it a size in percent of the one it was made with ("scale", in x). One undo step.
	void changeSelection(const std::string &part, const NLMISC::CVector &value);
	/// For the properties: the collision of the last selected object whose box is on, the last one with a box when all are
	/// off, and how many boxes the selection has and how many of them are off; false when it has none.
	bool getSelectionCollision(CCollision &dest, uint &boxes, uint &off) const;
	/// Each axis of the boxes against the size they have from their shapes.
	const NLMISC::CVector &getSelectionBoxSize() const { return _Sized.BoxSize; }
	/// part: "col_pos" (relative to the shape), "col_size" or "col_rot" (the heading in degrees, in z).
	void setLastSelectedCollision(const std::string &part, const NLMISC::CVector &value);
	/// Moves ("col_pos") or turns ("col_rot") every box that is on by value, or gives the boxes a size in percent
	/// ("col_size", an axis of 0 stays), those that are off too unless all are. One undo step.
	void changeSelectionCollision(const std::string &part, const NLMISC::CVector &value);
	void moveCharacterHere();
	/// type: SceneShape for a scene group, Decor for a decor .ig
	void setGroupVisible(TObjectType type, const std::string &group, bool visible);
	/// a pivot has no layer; hidden decor is the team's view, kept but not shown without the right to edit decor
	bool isGroupHidden(TObjectType type, const std::string &group) const { return !_HiddenGroups.empty() && type != Pivot && (type != Decor || allows(EditDecor)) && _HiddenGroups.count(TLayer(type, group)) != 0; }
	/// The "Edit fixed decor" check box was switched, while the builder is open: selected decor is let go while it is off.
	void editDecorChanged();
	/// Hiding is a view of the builder: not saved, not undone, and the game shows everything once it closes.
	void setObjectVisible(const CObjectId &id, bool visible);
	void hideSelection();
	/// hides the other objects of the outliner
	void hideUnselected();
	void showAll();
	/// a builder group is hidden when no object of it is left in view
	bool isObjectHidden(const CObjectId &id) const;

	/// Write the decor change list and copy it to the clipboard; the chat says how it went.
	void exportDecorChanges();
	void clearDecorChanges();

	// From IIGObserver: a landscape or village ig streamed in again gets its decor previews back
	virtual void instanceGroupLoaded(NL3D::UInstanceGroup * /* ig */) { }
	virtual void instanceGroupAdded(NL3D::UInstanceGroup *ig);
	virtual void instanceGroupRemoved(NL3D::UInstanceGroup *ig);

private:
	struct CDecorChange
	{
		std::string		Shape;
		CTransform		Original;
		CTransform		Current;
		bool			Removed;
		// action read from the list, kept until the loaded .ig gives the original rotation and scale
		std::string		LoadedAction;
		// the loaded .ig holds another shape at this index (patched): the row is only exported
		bool			Unmatched;
		// matchDecor compared the row with its .ig, or the change was made in this run: the end is final (isDecorFinal)
		bool			Judged;
		// made in this run with no row of the list (getDecorChange), and so far exporting a line: final also while the
		// list is not read
		bool			MadeHere;
		bool			RunChange;
		// the row's line as the load spelled it: a rejected row (Rejected) is exported as it was read until an edit
		// gives the object a line of its own
		std::string		LoadedLine;
		bool			Rejected;
		CDecorChange() : Removed(false), Unmatched(false), Judged(false), MadeHere(false), RunChange(false), Rejected(false) {}
	};
	// the changes of one continent
	typedef std::map<CObjectId, CDecorChange> TDecorChanges;

	struct CDecorIG
	{
		NL3D::UInstanceGroup	*IG;
		std::string				Name;
		NLMISC::CVector			Place;
	};

	// an object with its instance and .ig resolved, valid until the next frame
	struct CObjectRef
	{
		CObjectId				Id;
		NL3D::UInstance			Instance;
		NL3D::UInstanceGroup	*IG;
	};

	// an object of the selection, or one that follows it, at 100 % of the selection's size
	struct CSizeStart
	{
		// from CSelectionSize::Origin to the point it scales about, in doubles, which take the difference of two float
		// places without a rounding
		NLMISC::CVectorD	Arm;
		NLMISC::CVector		Scale;
		CCollision			Collision;
		// its box has the size of its own (CSelectionSize::BoxSize): not that of a linked child, which only follows its
		// shape
		bool				OwnBox;
	};
	struct CSizeStarts : public NLMISC::CRefCount
	{
		std::map<CObjectId, CSizeStart>	Objects;
	};
	// what the properties say about the size of the selection
	struct CSelectionSize
	{
		// counts the selections: each one starts at 100 %
		uint32								Selection;
		float								Size;
		// the size of the boxes on each axis beside that of their shapes
		NLMISC::CVector						BoxSize;
		// the point that has the same place at every size
		NLMISC::CVectorD					Origin;
		// the middle of the selection (getMiddle), which its moves take along, and how many objects it was read from: 0
		// while it is to be read
		NLMISC::CVectorD					Middle;
		uint								MiddleOf;
		// of a single object (getMiddleArm)
		NLMISC::CVector						MiddleArm;
		// NULL while the objects stand at 100 %. The steps of the history share it, so a change makes a new one.
		NLMISC::CSmartPtr<CSizeStarts>		Starts;
		CSelectionSize() : Selection(0), Size(1.f), BoxSize(1.f, 1.f, 1.f), Origin(0.0, 0.0, 0.0), Middle(0.0, 0.0, 0.0), MiddleOf(0),
			MiddleArm(NLMISC::CVector::Null) {}
		bool isStart() const { return Size == 1.f && BoxSize.x == 1.f && BoxSize.y == 1.f && BoxSize.z == 1.f; }
		/// a size about pivot
		void scale(const NLMISC::CVector &pivot, float size);
	};

	struct CPivot
	{
		CTransform		Transform;
		std::string		Continent;
		// where Ark's Cancel takes the pivot back to, and where its file has it (getGroupList): its pose as its scene members
		// were loaded or its decor was exported, moved along by the moves of the pivot alone, as a pivot is the client's own
		CTransform		Loaded;
		// put where it is by hand: the handles of the group stand there and not in its middle
		bool			ByHand;
		uint32			Color;
		CPivot() : ByHand(false), Color(0) {}
	};

	struct CEdit
	{
		// Group: objects are linked to the first of Objects, a builder group or another object, or to nothing any more
		// (pivotId of no name). Rename: of the builder group in Objects.
		enum TKind { Transform, Remove, Add, Group, Rename };
		TKind					Kind;
		std::vector<CObjectId>	Objects;
		std::vector<CTransform>	Before;
		std::vector<CTransform>	After;
		// one per object of a Transform, Size Null for an object without a primitive
		std::vector<CCollision>	ColBefore;
		std::vector<CCollision>	ColAfter;
		// one per object of an Add or Remove: the scene shape record (json) of a removed shape, to create it again
		std::vector<std::string> Records;
		// one per object of an Add or Remove: the object goes the other way, as a removed decor object a Delete
		// restores in the step of the objects it removes
		std::vector<bool>		Restores;
		// the builder pivots a Transform moved without any of their members: their loaded pose moves with them
		std::set<std::string>	PivotsAlone;
		// the shapes a Transform only moved along with the object they are attached to, not the members of a builder group
		std::vector<CObjectId>	Followers;
		// of a Transform: Undo and Redo bring back the numbers with the objects
		CSelectionSize			SizeBefore, SizeAfter;
		// of a Transform: a turn or a stretch about one point, not of each object about its own
		bool					About;
		// the builder group whose pivot the step made one put by hand, or no such one (CPivot::ByHand)
		std::string				HandPivot;
		bool					HandBefore, HandAfter;
		// one per object of a Group: what it was linked to before, pivotId of no name for nothing
		std::vector<CObjectId>	Parents;
		// of a Group: it made the group, and the groups that end in it
		bool					Made;
		std::set<std::string>	Ended;
		// of a Group: the pivots that are gone on this side of the step
		std::map<std::string, CPivot>	Pivots;
		// of a Rename: the name of the other side
		std::string				Name;
		CEdit() : Kind(Transform), About(false), HandBefore(false), HandAfter(false), Made(false) {}
		bool hasRecords() const { return Kind == Remove || Kind == Add; }
		/// the object i is removed when the edit is applied this way
		bool removes(uint i, bool undo) const { return (Kind == Remove) != (undo != Restores[i]); }
		/// an object of an Add or Remove
		void addRecord(const CObjectId &id, bool restore = false);
		void eraseObject(uint i);
		void replaceIds(const std::map<CObjectId, CObjectId> &ids);
	};

	struct CLink
	{
		CObjectId		Parent;
		NLMISC::CMatrix	Offset;
		// shape file and last position of both ends: a replacement shape with the same db_id does not match
		std::string		Shape, ParentShape;
		NLMISC::CVector	Pos, ParentPos;
		// where the ends were when the link last resolved: Ark's Cancel loads them there
		NLMISC::CVector	LoadedPos, ParentLoadedPos;
		// an end is not loaded, so Offset is not known yet
		bool			Pending;
		// an end was loaded again (Ark's Save or Cancel): its place and Offset are taken anew
		bool			Reloaded;
		// Ark's row of each scene shape end's group (props.groupId), 0 when not known yet: a group deleted and added
		// again under its name has other shapes with the same db_ids
		uint32			RowId, ParentRowId;
		// a decor end was not final (isDecorFinal) when the link was made, resolved or moved past: once it is, its place
		// is taken from where it is (resolveLinks)
		bool			NonFinalParent, NonFinalChild;
		CLink() : Pos(NLMISC::CVector::Null), ParentPos(NLMISC::CVector::Null), LoadedPos(NLMISC::CVector::Null), ParentLoadedPos(NLMISC::CVector::Null),
			Pending(false), Reloaded(false), RowId(0), ParentRowId(0), NonFinalParent(false), NonFinalChild(false) {}
	};

	// a scene group's row in Ark (props.groupId): a group added again under its name is another row
	struct CGroupRow
	{
		std::string		Scene;
		std::string		Group;
		uint32			RowId;
		CGroupRow() : RowId(0) {}
		CGroupRow(const std::string &scene, const std::string &group, uint32 rowId) : Scene(scene), Group(group), RowId(rowId) {}
		bool operator<(const CGroupRow &other) const;
		bool operator==(const CGroupRow &other) const { return Scene == other.Scene && Group == other.Group && RowId == other.RowId; }
	};

	// a builder pivot's pose as a save was posted, with the poses of the members of its tree the save changed
	struct CPivotSnapshot
	{
		CTransform						Pivot;
		std::map<CObjectId, CTransform>	Members;
	};
	// the poses of a merge save, kept while it waits for its reply (savePosted)
	struct CSaveSnapshot
	{
		CGroupRow								Row;
		std::map<std::string, CPivotSnapshot>	Pivots;
		// the save ended unanswered (saveDropped): the row's next table in edit uses the poses and asks the restore
		bool									Dropped;
		CSaveSnapshot() : Dropped(false) {}
	};

	// shape file and position, the last one of a scene shape and the .ig one of decor: an object that got the id
	// of a hidden one does not match
	struct CHiddenObject
	{
		std::string		Shape;
		NLMISC::CVector	Pos;
		// where Ark's Cancel brings a scene shape back (getLoadedPos)
		NLMISC::CVector	LoadedPos;
		// decor ids are per continent
		std::string		Continent;
		CHiddenObject() : Pos(NLMISC::CVector::Null), LoadedPos(NLMISC::CVector::Null) {}
	};
	typedef std::map<CObjectId, CHiddenObject> THiddenObjects;
	// what tells one character's lists from another's (getCharacterKey); Name is its decor change list file
	struct CCharacterKey
	{
		std::string		Application;
		std::string		LoginHost;
		uint32			CharId;
		uint32			FirstConnection;
		// no login account or domain: no file, the list lives as long as the client
		bool			MemoryOnly;
		std::string		Name;
		CCharacterKey() : CharId(0), FirstConnection(0), MemoryOnly(false) {}
	};
	// a character's lists while another one plays, kept in memory until the client ends
	struct CCharacterEntry
	{
		CCharacterKey							Key;
		std::map<CObjectId, CLink>				Links;
		std::map<std::string, CPivot>			Pivots;
		std::map<std::string, TDecorChanges>	DecorChanges;
		bool									DecorLoaded;
		std::string								GroupList;
		bool									GroupListKept;
		bool									GroupListFailed;
		std::map<std::string, CSaveSnapshot>	SaveSnapshots;
		std::set<std::pair<std::string, std::string> >	MergeRebases;
		CCharacterEntry() : DecorLoaded(false), GroupListKept(false), GroupListFailed(false) {}
	};
	struct CPendingDeletion
	{
		uint8			Slot;
		CCharacterKey	Key;
	};
	typedef std::map<CObjectId, std::pair<CTransform, CCollision> > TCollisionStarts;

	enum TDrag { NoDrag, ClickPending, BoxSelect, GizmoDrag, CameraDrag, BrushDrag };

	/// A left click in the 3D scene: its press, what lay under it and the selection before and after it
	struct CClick
	{
		CClick() : Time(0), X(0), Y(0) {}
		NLMISC::TTime			Time;
		sint32					X;
		sint32					Y;
		CObjectId				Object;
		std::vector<CObjectId>	Before;
		std::vector<CObjectId>	After;
	};

	/// Where the pointer was with the brush on, with the ray it had then
	struct CStrokeSample
	{
		sint32						X, Y;
		// not over the map: Origin, Dir and Far are those of a view ray
		bool						HasRay;
		NLMISC::CVector				Origin, Dir;
		// meters to the far plane
		float						Far;
		// over no window and not held by a look around
		bool						OnWorld;
		bool						OnGround;
		CWorldBuilderBrush::CGround	Ground;
	};
	/// The faces in a column of the world, three corners each
	struct CGroundColumn
	{
		std::vector<NLMISC::CVector>	Floors, Land, Meshes;
	};

	bool allowsEdit(const CEdit &edit) const;

	bool					_Active;
	bool					_PrevFlyMode;
	// the free camera switch, and whether the eye is at View.viewPos (view.cpp)
	bool					_FreeCamera;
	bool					_EyeAtViewPos;
	// the free camera's eye and view at the last update, for the game's own camera changes to give back
	NLMISC::CVector			_FreeEye;
	NLMISC::CVector			_FreeView;
	// since the right button went down: the wheel set the fly speed or a stroke was dropped, so its release opens no menu
	bool					_RightUsed;
	// Q and E fly down and up with the free camera, unless the key map walks or turns with them
	bool					_RiseDown;
	bool					_SinkDown;
	sint					_ZoomNotches;
	// the landscape's tile near distance read by the last camera update: a raised graphics level sets a new one at
	// once, while the landscape refines up to it only at the next render (main_loop_utilities.cpp, landscape.cpp)
	float					_LastTileNear;
	// FirstFrame or SkipFrame of the frame's update: the loading frames are not shown, and the first frame after them
	// puts back the camera of the load (main_loop.cpp)
	bool					_LoadingFrames;
	// the builder camera was active at a teleport: a far TP pumps events until farTPJoined
	bool					_TeleportWheelDrop;
	// the PACS instances found last (getCameraSurfaces)
	mutable NLPACS::CCollisionSurfaceTemp	*_CameraSurfaces;
	// camera drag: shift held at the press, and the point it turns around or keeps under the pointer
	bool					_CameraPan;
	NLMISC::CVector			_CameraPivot;
	bool					_Focusing;
	// it starts once the camera is free (update)
	bool					_FocusDue;
	float					_FocusTime;
	// the focus ends this far in front of the selection's center, along the view as it is when the frame is drawn
	NLMISC::CVector			_FocusFrom;
	NLMISC::CVector			_FocusCenter;
	float					_FocusDist;
	bool					_OwnsClick;
	TGizmoMode				_GizmoMode;
	bool					_CollisionMode;
	bool					_CollisionsShown;
	bool					_LocalSpace;
	// the grid: a move goes in _MoveStep, a rotation always goes in _RotateStep degrees, 0 turns freely
	bool					_Snap;
	float					_MoveStep;
	float					_RotateStep;
	bool					_SurfaceSnap;
	bool					_AlignToNormal;
	bool					_ObjectSnap;
	bool					_VertexSnap;
	bool					_Placing;
	// the armed shape, and its instance under the pointer: outside EntitiesMngr, so the pointer ray and the picks do not
	// meet it, with no collision, never selected or saved
	std::string				_PlacingFile;
	NL3D::UInstance			_Ghost;
	std::string				_GhostFile;
	float					_FlySpeed;
	bool					_DecorLoaded;
	// the text of the builder groups' file as it was read or last written (saveGroups); _GroupListKept: a file that
	// could not be read, or not be backed up, is not written until the client starts again; _GroupListFailed: the last
	// write failed
	std::string				_GroupList;
	bool					_GroupListKept;
	bool					_GroupListFailed;
	// the slot SELECT_CHAR sent last (characterSelected)
	uint8					_SelectedSlot;
	bool					_SlotSent;
	// _GroupList and the lists below (_Links, _Pivots, _DecorChanges, _SaveSnapshots, _MergeRebases) are _EntryKey's character's;
	// _EntryAwaited: a far TP sent another character, whose entry its USER_CHAR takes (characterEntered)
	bool					_EntryTaken;
	bool					_EntryAwaited;
	CCharacterKey			_EntryKey;
	// the other characters' lists, by their key's Name
	std::map<std::string, CCharacterEntry>	_CharacterEntries;
	// deletions asked and not yet shown by a character list (charactersListed)
	std::vector<CPendingDeletion>	_PendingDeletions;

	// editable scene shapes, read from the SceneEditor tables
	std::map<uint32, CObjectId>			_ShapeIds;
	// the instance stamp of each runtime id read (CEntityManager::getInstanceStamp)
	std::map<uint32, uint32>			_ShapeStamps;
	std::map<CObjectId, uint32>			_ShapeIdx;
	std::set<CObjectId>					_MissingShapes;
	// the groups of _SceneId these maps were read from: a shape of one that is in neither map is gone
	std::set<std::string>				_LoadedGroups;
	// shapes Ark has not stored yet: their db_id is this client's guess, another client may give it to its own shape
	std::set<CObjectId>					_NewShapes;
	// shapes placed here and not stored, by the load number of the group table whose newPoses hold their placement:
	// their links end with the placement, as another writer's row may take their db_id
	std::map<CObjectId, uint32>			_ProvisionalShapes;
	bool								_MergeBlocked;
	// the maps above hold SceneEditor.Version as of their read, for the player state read then
	bool								_ShapesRead;
	uint32								_ShapesVersion;
	bool								_ShapesPlayer;
	std::string							_SceneId;
	// the load number (props.load) of each group table
	std::map<std::string, uint32>		_GroupTables;
	// Ark's row of each group whose shapes are loaded (props.groupId), of _SceneId
	std::map<std::string, uint32>		_GroupRowIds;
	// group tables of the last continent, whose runtime shape ids are no longer theirs
	std::set<uint32>					_StaleGroupTables;
	// Ark opened the window for the scene shown now (SceneEditor.windowScene)
	bool								_WindowScene;
	// a player has exactly one group in edit, _EditGroupName, which is not stale
	bool								_ArkEditing;
	std::string							_EditGroupName;
	// the rights of Ark's last catalog reply (WorldBuilder.catalog); they depend on the account only, but for
	// _CatalogAnyFile, which is for the scene: until a new scene's reply it is the last scene's, and the palette asks
	// only with the scene's own catalog (WorldBuilder:hasCatalog)
	bool								_CatalogStaff;
	bool								_CatalogAnyIsland;
	bool								_CatalogAnyFile;
	bool								_CatalogFlagActive;
	bool								_CatalogFlagGi;
	bool								_CatalogLinks;
	// WorldBuilder.editGroupGone: Ark deleted the group in edit, its changes have nowhere to go
	bool								_EditGroupGone;
	// Ark's hidden pages (SceneEditor.HtmlId, RefreshId and RequestId), found once and kept, as their end is checked every
	// frame; and whether each was browsing at the last update
	NLMISC::CRefPtr<NLGUI::CGroupHTML>	_ArkPage;
	NLMISC::CRefPtr<NLGUI::CGroupHTML>	_RefreshPage;
	NLMISC::CRefPtr<NLGUI::CGroupHTML>	_RequestPage;
	bool								_ArkBrowsing;
	bool								_RefreshBrowsing;
	bool								_RequestBrowsing;
	bool								_Teleported;
	// clearShapes cancelled a drag of scene shapes, which the next update reports
	bool								_DragLost;
	// a resolve held by a gizmo drag or due after a mark (runDueResolve), with the groups asked by the reads held
	bool								_ResolveDue;
	std::set<std::string>				_DueAsked;
	// the table of the group in edit at a player's teleport (_GroupTables), 0 for none; Ark's next load of it
	// replaces the table
	uint32								_TeleportHold;
	std::set<TLayer>					_HiddenGroups;
	THiddenObjects						_HiddenObjects;
	// the hidden objects while the builder is closed, hidden again when it opens
	THiddenObjects						_ClosedHiddenObjects;
	// continent of the last check of the closed hidden objects and the cleared previews (update); compared every
	// frame, so by its pointer: its name is looked up in the continent list
	CContinent							*_LastContinent;
	// decor layers shown again on a continent left for an indoor one, whose igs were out of reach (applyGroupVisible):
	// shown once it is back
	std::map<CContinent *, std::set<std::string> >	_ShownDecorLayers;
	// changes Clear dropped on a continent left for an indoor one: their previews are taken back once it is back
	std::map<std::string, TDecorChanges>	_ClearedDecorChanges;
	// decor a character a far TP left had hidden on another continent, shown again once it is back (switchCharacter)
	std::map<std::string, THiddenObjects>	_ClearedHiddenObjects;
	// ids of the windows put away while the builder is open
	std::vector<std::string>			_HiddenWindows;

	std::vector<CObjectId>			_Selection;
	// the shape viewed (viewShape) and its instance stamp, 0 without one
	uint32							_ViewedShape;
	uint32							_ViewedStamp;
	std::map<std::string, TDecorChanges>	_DecorChanges;
	// a landscape or village ig was added this frame
	bool							_IGAdded;
	// an ig was added last frame (updateStreamedIGs)
	bool							_IGStreamed;
	// counts the streaming of igs and landscape zones and the removal of the scene's instances: the igs found for the
	// display stay valid while it does not change (a landscape ig's removal notifies no observer, a zone unload does).
	// Also counts what the builder does to decor water (showDecor), which no other revision tells (getWaters).
	mutable uint32					_IGRevision;
	// the decor igs display() draws with, found for the decor names in _DisplayIGNames at _IGRevision
	// _DisplayIGRevision; looked up again only when one of these changes
	std::vector<CDecorIG>			_DisplayIGs;
	std::vector<std::string>		_DisplayIGNames;
	uint32							_DisplayIGRevision;
	std::map<CObjectId, CLink>		_Links;
	// builder groups by name
	std::map<std::string, CPivot>	_Pivots;
	std::vector<CEdit>				_Undo;
	std::vector<CEdit>				_Redo;
	std::vector<CConflict>			_Conflicts;
	// saveMerged() until the group's reload: the group, Ark's db_id of each temporary one, the ids whose edits lapse
	// before and after their db_ids are rewritten
	std::string						_MergeGroup;
	std::map<uint32, uint32>		_MergeIds;
	std::set<uint32>				_MergeDropped;
	std::set<uint32>				_MergeLapsed;
	// Ark's row of _MergeGroup the save went to, which its Undo history was made on; 0 once an opening ended that history
	uint32							_MergeRowId;
	// the reply of that save is still loading: its reload in edit keeps the conflicts that survived the save open
	bool							_MergeReply;
	// a merge applied without its group's reload (groupReloaded): that group's next table rebases its pivots' loaded poses
	std::set<std::pair<std::string, std::string> >	_MergeRebases;
	// the rows of the requests sent that drop the changes of their group (restoreAsked), until its next table in edit
	std::set<CGroupRow>				_RestoreMarks;
	// the saves posted and not answered, by save_id
	std::map<std::string, CSaveSnapshot>	_SaveSnapshots;
	// the groups of _SceneId whose table in edit is new and whose row is not read yet: that read decides their pivots
	std::set<std::string>			_EditTablesDue;

	TDrag					_Drag;
	sint					_DragAxis;
	sint32					_DragStartX;
	sint32					_DragStartY;
	CClick					_LastClick;
	// the button is down for the second click after _LastClick, or was last
	bool					_SecondClick;
	NLMISC::CMatrix			_DragGizmo;
	float					_DragGizmoSize;
	float					_DragStartParam;
	// a rotate drag's turn in radians up to the pointer at _DragTurnX and _DragTurnY, before the step
	float					_DragTurn;
	sint32					_DragTurnX;
	sint32					_DragTurnY;
	// the grabbed point's way along the long and the short side of a ring seen from the side, null for one seen from the
	// front (startDragTurn)
	NLMISC::CVector2f		_DragTurnLine;
	// the arrow or Page key whose press started the gizmo drag, KeyCount when the pointer did: the press and each repeat
	// go one step on, a way, an angle in radians or the factor of a scale
	NLMISC::TKey			_DragKey;
	float					_DragKeyStep;
	uint					_DragKeySteps;
	// the keys the builder took, until their release
	std::set<NLMISC::TKey>	_TakenKeys;
	// a held key's drag ended: the windows are drawn again once no mouse button is down (stopDrag)
	bool					_RefreshDue;
	std::vector<CTransform>	_DragStart;
	// the selected objects whose start was read: one that could not be read is left where it is
	std::vector<bool>		_DragStartRead;
	std::vector<CObjectId>	_DragFollowers;
	std::vector<CTransform>	_DragFollowStart;
	// the followers whose last transform failed in the drag (setTransformWithChildren), tried again every frame
	std::set<CObjectId>		_DragFailed;
	// each object's last transform the drag wrote, which its step keeps for one that fails at the end
	std::map<CObjectId, CTransform>	_DragLastGood;
	// the decor whose camera collision is out while it moves (takeCollisions): in a gizmo drag, and while a drop looks
	// for the ground
	std::set<CObjectId>		_MovingCollisions;
	// the continent the drag started on: abortDrag writes a decor start there
	std::string				_DragContinent;
	// the objects the drag sets from their own start, so they do not follow a parent
	std::vector<CObjectId>	_DragFixed;
	// the point a free move puts on the surface under the pointer
	NLMISC::CVector			_DragMoveFrom;
	// from the surface under the pointer to the point the grid and the pivot snap put on their target
	NLMISC::CVector			_DragSnapOffset;
	std::vector<NLMISC::CVector>	_SnapPoints;
	// the transform and collision of each scene shape when the operation first set it: the collision follows a scale
	// from there, as the product of the steps is not the box of the whole
	TCollisionStarts			_CollisionStart;
	CSelectionSize			_Sized;
	// the selection it is for
	std::vector<CObjectId>	_SizeSelection;
	// as the drag found it
	CSelectionSize			_DragSized;
	// the last frame's factor of a scale drag
	float					_DragFactor;
	// the messages of a scale drag are shown once, those of typed values too (_Typing)
	bool					_ScaleSkewed;
	bool					_CollisionTooLarge;
	bool					_MirrorGone;
	bool					_Typing;

	// numbers the groups put away (putGroupAway)
	uint32					_EndedGroups;
	TPivotMode				_PivotMode;
	// the one there was before the point set by hand
	TPivotMode				_ChosenPivotMode;
	bool					_HasCustomPivot;
	NLMISC::CVectorD		_CustomPivot;
	// a move drag moves the custom pivot, or a builder pivot without its members
	bool					_MovePivot;
	// the drag of a builder group's pivot alone has put it somewhere: until then its handles stand where they stood
	bool					_PivotPut;
	// the object and the surface point under the pointer when the context menu opened
	CObjectId				_MenuObject;
	bool					_HasMenuPos;
	NLMISC::CVector			_MenuPos;

	// vertex snap of a free move: the objects that stay in place, with their world box, and the vertices of
	// those that came near the selection, in cells of _VertexRadius
	struct CVertexTarget
	{
		CObjectId		Id;
		NLMISC::CAABBox	Bounds;
		bool			Loaded;
	};
	typedef std::map<uint64, std::vector<NLMISC::CVector> > TVertexGrid;
	std::vector<CVertexTarget>		_VertexTargets;
	TVertexGrid						_VertexGrid;
	float							_VertexRadius;
	// the nearest pair of a dragged vertex and a target vertex, joined when closer than the snap distance
	bool							_VertexPair;
	bool							_VertexJoined;
	NLMISC::CVector					_PairFrom, _PairTo;
	// the geometry of each shape file read for the vertex snap and the drop, empty when it has none
	struct CShapeGeometry
	{
		// local and unique
		std::vector<NLMISC::CVector>	Vertices;
		// local, three corners each
		std::vector<NLMISC::CVector>	Faces;
	};
	std::map<std::string, CShapeGeometry>					_ShapeGeometry;

	NL3D::UMaterial			_LineMat;
	// the "Edit fixed decor" check box, read when picking
	mutable NLMISC::CRefPtr<NLMISC::CCDBNodeLeaf>	_EditDecorLeaf;

	// a water plane, its corners in the world and convex
	struct CWater
	{
		float						Height;
		NLMISC::CPolygon2D			Shape;
		const NL3D::CTransformShape	*Instance;
		/// adds the triangles that may meet box
		void addFaces(const NLMISC::CAABBox &box, std::vector<NLMISC::CVector> &faces) const;
	};
	// the answer of getWaters at _IGRevision _WaterRevision
	std::vector<CWater>		_Waters;
	uint32					_WaterRevision;

	// what the surfaces under the pointer and the grid depend on besides the placed shapes: _IGRevision, the decor camera
	// collisions (CMeshCameraColManager::getRevision) and the room, which leaves out some of them
	struct CSurfaceState
	{
		uint32	IGRevision;
		uint32	ColRevision;
		bool	Inside;
		CSurfaceState() : IGRevision(0), ColRevision(0), Inside(false) {}
		bool operator==(const CSurfaceState &other) const
		{
			return IGRevision == other.IGRevision && ColRevision == other.ColRevision && Inside == other.Inside;
		}
	};
	// the last answer of getPointerPlacePos, with the ray and the surfaces as they were then and when
	struct CPointerSurface
	{
		bool			Asked;
		NLMISC::CVector	RayOrigin, RayDir;
		CSurfaceState	State;
		NLMISC::TTime	Time;
		bool			Found;
		NLMISC::CVector	Pos;
		CPointerSurface() : Asked(false), RayOrigin(NLMISC::CVector::Null), RayDir(NLMISC::CVector::Null), Time(0), Found(false),
			Pos(NLMISC::CVector::Null) {}
	};
	CPointerSurface							_PointerSurface;
	// the last getCameraShapes of the pointer ray, kept for its memory: it asks many times a second
	std::vector<CObjectRef>					_NearShapes;

	// what a line of the grid lies on; GridFloor: of a building or a bridge
	enum TGridGround { GridFloor, GridWater, GridLand };
	// the grid: a line's piece on a face
	struct CGridLine
	{
		NLMISC::CVector	V0, V1;
		// of the face, which the line lies in
		NLMISC::CVector	Normal;
		// meters to the next line beside it that is at least as strong
		float			Spacing;
		TGridGround		Ground;
		// the heights of the face at V0 and V1, which may themselves take the ones the landscape is drawn at
		float			Face0, Face1;
	};
	struct CGridOverlap;
	// a piece while its cell is cut: Index-th multiple of the step, along y (Axis 0) or x (Axis 1), from low to high
	struct CGridPiece
	{
		CGridLine		Line;
		uint			Axis;
		sint32			Index;
		bool operator<(const CGridPiece &other) const;
		/// between two places along the line
		CGridPiece part(float low, float high) const;
		float height(float at) const;
		/// where the others, sorted and of the same line, lie from low to high over this one
		void getOverlaps(const std::vector<CGridPiece> &others, float low, float high, std::vector<CGridOverlap> &overlaps) const;
		/// adds the parts without an overlap; sorts them
		void addRest(std::vector<CGridOverlap> &overlaps, std::vector<CGridPiece> &pieces) const;
	};
	// a stretch of a piece's line with another piece over or under it
	struct CGridOverlap
	{
		float				Low, High;
		const CGridPiece	*Piece;
		bool operator<(const CGridOverlap &other) const { return Low < other.Low; }
	};
	// the landscape is drawn for a refine center and by two settings of the options, and seen from the eye
	struct CGridView
	{
		NLMISC::CVector	RefineCenter, Eye;
		// Pixel: pixelFactor
		float			TileNear, Threshold, Pixel;
		CGridView() : RefineCenter(NLMISC::CVector::Null), Eye(NLMISC::CVector::Null), TileNear(0.f), Threshold(0.f), Pixel(0.f) {}
		bool operator==(const CGridView &other) const
		{
			return RefineCenter == other.RefineCenter && Eye == other.Eye && TileNear == other.TileNear && Threshold == other.Threshold
				&& Pixel == other.Pixel;
		}
	};
	// what the lines of a cell are cut from
	struct CGridFaces
	{
		// of the meshes that are shown, and of the hidden and the moved ones where PACS still has their floors
		std::vector<NLMISC::CVector>	Seen, Left;
		std::vector<NLMISC::CVector>	Floors, Waters, Tiles;
		void clear();
		bool operator==(const CGridFaces &other) const
		{
			return Seen == other.Seen && Left == other.Left && Floors == other.Floors && Waters == other.Waters && Tiles == other.Tiles;
		}
	};
	// a square of the grid: the lines on every ground over and under it
	struct CGridCell
	{
		std::vector<CGridLine>	Lines;
		CGridFaces				Faces;
		NLMISC::CAABBox			Bounds;
		// a surface may have changed there: the lines stay until the cell's turn
		bool					Dirty;
		// _GridTurn when it was cut last, 0 before
		uint32					Cut;
		// a PACS retriever there was not loaded when it was cut, and how many were
		bool					PacsMissing;
		uint32					PacsLoaded;
		// what the lines took their heights from (readGridHeights), HasHeights false after a cut
		bool					HasHeights;
		CGridView				HeightView;
		// some are not those of the tiles
		bool					Far;
		// covers are near the lines: Open has the parts they leave free
		bool					Covered;
		std::vector<CGridLine>	Open;
		// _GridTurn when a cover there changed, 0 when Open is up to date
		uint32					Uncovered;
		CGridCell() : Dirty(true), Cut(0), PacsMissing(false), PacsLoaded(0), HasHeights(false), Far(false),
			Covered(false), Uncovered(0) {}
		void setBounds();
	};
	// x and y of a cell, in cells from the world's origin
	typedef std::pair<sint32, sint32> TGridPlace;
	struct CGrid
	{
		// the move step, 0 before the first one
		float							Step;
		// lines of a cell each way
		sint32							CellLines;
		TGridPlace						Middle;
		std::map<TGridPlace, CGridCell>	Cells;
		CGrid() : Step(0.f), CellLines(1), Middle(0, 0) {}
		float cellSize() const { return Step * CellLines; }
		/// the cells go when the step is another
		void setStep(float step);
		/// the grid has the cells within GridReach of a middle in this cell or one beside it
		void setMiddle(const TGridPlace &middle);
		bool isNear(const TGridPlace &place) const;
		/// the cell at the place, at every height
		NLMISC::CAABBox getBox(const TGridPlace &place) const;
		/// CGridLine::Spacing of the index-th line
		float spacing(sint32 index) const;
		/// adds the pieces of the cell's lines on a face, none on one that looks down; a line beside it by at most margin
		/// counts as on its edge
		void cutFace(const TGridPlace &place, const NLMISC::CVector *face, TGridGround ground, float margin, std::vector<CGridPiece> &pieces) const;
		/// the pieces on these faces only, sorted
		void cutFaces(const TGridPlace &place, const std::vector<NLMISC::CVector> &faces, TGridGround ground, float margin, std::vector<CGridPiece> &pieces) const;
	};
	// an object the lines do not show through: placed, armed, selected or fixed decor the builder moved away (isApart)
	struct CGridCover
	{
		std::string			Shape;
		NLMISC::CMatrix		World;
		NLMISC::CAABBox		Bounds;
		// selected fixed decor: a floor's line may lie on its collision mesh
		bool				Floor;
		// _GridTurn of the frame that found it last, 0 before
		uint32				Found;
		CGridCover() : Floor(false), Found(0) {}
		bool operator==(const CGridCover &other) const;
	};
	typedef std::map<const NL3D::CTransformShape *, CGridCover> TGridCovers;
	NL3D::UMaterial							_GridMat;
	CGrid									_Grid;
	// what the grid lies around: the last selected object, the last place of the pointer on the world, or until there is
	// one the character or what the free camera looks at
	bool									_HasGridMiddle;
	NLMISC::CVector							_GridMiddle;
	// the cell updateGridHeights read last for another view
	TGridPlace								_GridHeightPlace;
	// counts the frames, the cells cut and the covers changed
	uint32									_GridTurn;
	// the covers near the grid
	TGridCovers								_GridCovers;
	// the surfaces the cells were cut from
	CSurfaceState							_GridState;
	// the dark edges and the lines on them, kept for their memory
	std::vector<NLMISC::CQuadColorUV>		_GridQuads[2];

	// the brush (setBrush)
	CWorldBuilderBrush		_Brush;
	bool					_BrushOn;
	bool					_BrushTilts;
	// what the next shape takes of the last one (setKeep)
	bool					_KeepSize;
	bool					_KeepRotation;
	// the scene shape placed or changed last, which may be gone since: its file, empty without one, and its transform
	std::string				_LastFile;
	CTransform				_Last;
	// each shape asked for once (getShapeSize)
	struct CShapeSize
	{
		float			Width;
		// below 0 until it is asked for (getShapeWidth)
		float			Foot;
		// the size the file gives its shape
		NLMISC::CVector	Scale;
	};
	std::map<std::string, CShapeSize>	_ShapeSizes;
	CShapeSize &getShapeSize(const std::string &file);
	// PACS's place of each box and the one getCollisionPlace found for it, by the shape's index
	mutable std::map<uint32, std::pair<NLMISC::CVector, NLMISC::CVector> >	_CollisionPlaces;
	// each shape asked for once (getBody)
	std::map<std::string, NLMISC::CAABBox>	_Bodies;
	// the stroke under way (BrushDrag), whose shapes are shown but not in the scene yet
	std::vector<CWorldBuilderBrush::CPlaced>	_Stroke;
	std::vector<NL3D::UInstance>	_StrokeGhosts;
	// the group it goes into and its number in _GroupTables at the press
	std::string				_StrokeGroup;
	uint32					_StrokeGroupTable;
	CStrokeSample			_StrokeSample;
	// the stroke went on after the press, a row once the pointer left its place, and was over the world and over ground at all
	bool					_StrokeMoved;
	bool					_StrokeOnWorld;
	bool					_StrokeOnGround;
	// the pointer went over an edge to ground far behind it, and where it left (joinStroke)
	bool					_StrokeAway;
	NLMISC::CVector			_StrokeLeft;
	// the message about the room was shown
	bool					_StrokeFull;
	// the shapes the brush keeps its distance to are those of this revision (getShapesRevision)
	uint32					_StrokeShapesRevision;
	// the ground near the pointer, by the column (vertexCell), found with _GroundState
	std::map<uint64, CGroundColumn>	_GroundColumns;
	CSurfaceState			_GroundState;
	// the right button's press during a stroke
	NLMISC::TTime			_RightPressTime;
	sint32					_RightPressX;
	sint32					_RightPressY;

	/// DEV, SGM, GM and EM accounts
	static bool isAllowed();
	/// fixed decor, and a builder group with it, is selected only while "Edit fixed decor" is on
	bool isSelectable(const CObjectId &id) const;
	bool allowsSelectionEdit() const;
	/// The windows open now are put away until the builder closes.
	void hideWindows();

	// placing
	/// a shape set up as a placed one is; empty when it does not load
	NL3D::UInstance createGhost(const std::string &file);
	void deleteGhost();
	/// once a frame while placing: the ghost stands where the click would place the shape, hidden over the interface
	void updateGhost();
	/// edit: one that is done; the last scene shape it changed itself is the one the next shape keeps something of
	void takeLast(const CEdit &edit);
	/// t: the pose a new shape has by itself
	void keepPose(CTransform &t);

	// brush
	CTransform getBrushTransform(const CWorldBuilderBrush::CPlaced &placed, const CWorldBuilderBrush::CGround &ground);
	/// changes when an instance of the scene or an .ig comes or goes
	uint32 getShapesRevision() const;
	/// what the brush keeps its distance to
	void addBrushShapes();
	/// NULL while walk data there is not loaded
	const CGroundColumn *getGroundColumn(const NLMISC::CVector &pos);
	/// whether something built stands less than GroundCoverHeight over pos
	bool isCovered(const NLMISC::CVector &pos);
	/// the ground a ray meets, none on a wall or a roof
	bool rayStand(const NLMISC::CVector &origin, const NLMISC::CVector &dir, float farDist, CWorldBuilderBrush::CGround &ground);
	CStrokeSample getStrokeSample();
	void findStrokeGround(CStrokeSample &sample);
	void joinStroke(const CStrokeSample &from, const CStrokeSample &to);
	/// shows the shapes of the stroke from this number on
	void showStroke(uint from);
	/// once a frame during a stroke, and at its end
	void sampleStroke();
	bool canStroke();
	/// ends the stroke without its shapes and says why
	void dropStroke();
	/// ends the stroke and places its shapes; sample: the pointer's place counts
	void endStroke(bool sample);

	// scene shapes
	/// true when the shapes read differ from the last read
	bool readSceneEditor();
	/// drops the shapes read, which the next read takes anew
	void forgetShapes();
	/// a shape read is no longer the instance in its slot
	bool shapesReplaced() const;
	/// The group was loaded again with other shapes (Reload, Cancel, a scene change): edits, selection and conflicts go.
	void groupReloaded(const std::string &group);
	/// keepWaiting: a waiting conflict needs no instance until its group's next edit load
	void dropConflicts(const std::string &group, const std::set<uint32> *indexes = NULL, bool keepWaiting = false);
	/// the conflicts of the group, or of these of its rows, wait for the group's next edit load
	void waitConflicts(const std::string &group, const std::set<uint32> *indexes = NULL);
	/// the edits and the selection of the group, or of these of its rows, lapse; a merge's own conflicts stay
	void lapseEdits(const std::string &group, const std::set<uint32> *indexes = NULL);
	/// takes the objects of this type, of this group unless it is empty and of these indexes when given, out of the
	/// undo and redo entries; an entry left without objects is dropped
	/// only: one object, decor matched with its .ig place too, as several outposts use one .ig
	void dropEdits(TObjectType type, const std::string &group, const std::set<uint32> *indexes = NULL, const CObjectId *only = NULL);
	/// the reload that follows saveMerged(); checked: NULL unless Ark's edit load reported whether the reload checked the
	/// edits against the save's base (WorldBuilder:onGroupRevs), rowId the table's row
	void mergeReloaded(const bool *checked, uint32 rowId);
	/// the merge's ids on the links, by every path that applies the merge
	void mergeLinks();
	/// no merge waits for its group's reload
	void endMerge();
	/// a scene shape of the merge group whose id the merge retires
	bool mergeDropped(const CObjectId &id) const;
	/// a scene shape of the group, at most upTo, that is none of rows, Ark's rows of it, as its id stands after the merge
	bool rowGone(const std::string &scene, const std::string &group, const std::set<uint32> &rows, uint32 upTo, const CObjectId &id) const;
	/// the link goes with a row Ark no longer stores; a builder group's member stays, for Unlink missing
	bool linkRowGone(const std::string &scene, const std::string &group, const std::set<uint32> &rows, uint32 upTo,
		const CObjectId &child, const CLink &link) const;
	/// identity: a child is told by what it is, not by where it stands (linkToPivot)
	void unlinkReplaced(const std::set<CObjectId> &ids, bool identity = false);
	/// the shapes placed here whose placement is gone: unlinked, and out of _ProvisionalShapes
	void forgetProvisional(const std::set<CObjectId> &ids);
	/// the group's instances are new: collision starts and link places are taken anew
	void instancesReplaced(const std::string &group);
	CObjectId mergedId(const CObjectId &id) const;
	CObjectId windowObject(const CObjectId &object) const;
	void unselect(uint i);
	/// false when it was not selected
	bool unselect(const CObjectId &id);
	/// an object that leaves the drag's step for good (a lost instance, a rejected row)
	void forgetDragObject(const CObjectId &id);
	/// a gizmo drag's followers that cannot be written now join its failures
	void addDragFailures(const std::vector<CDecorIG> &igs);
	/// the object has a transform and a write can take it: for decor its change or its .ig original
	bool canTransform(const std::vector<CDecorIG> &igs, const CObjectId &id) const;
	/// the instance is the scene shape the entry was made for
	static bool matchesHidden(NL3D::UInstance inst, const CHiddenObject &hidden);
	/// the decor object is the one the entry was made for
	static bool matchesHiddenDecor(const CObjectRef &object, const CHiddenObject &hidden);
	void showHiddenDecor(const std::vector<CDecorIG> &igs, const CObjectId &id, const CHiddenObject &hidden) const;
	void showLeftShapes(const std::map<uint32, CObjectId> &oldShapeIds, const std::map<uint32, uint32> &oldShapeStamps);
	bool updateHiddenShapes();

	// object access
	void getDecorIGs(std::vector<CDecorIG> &dest) const;
	void updateDisplayIGs();
	static NL3D::UInstanceGroup *findIG(const std::vector<CDecorIG> &igs, const CObjectId &id);
	/// the door manager moves these: a part of an .ig not loaded is not known as one
	static bool isDoorPart(const std::vector<CDecorIG> &igs, const CObjectId &id);
	CObjectRef resolve(const CObjectId &id) const;
	/// a pivot, or an object with its instance: decor whose ig is not loaded has a transform once moved, but no instance
	bool isLoaded(const CObjectId &id) const;
	CObjectRef resolve(const std::vector<CDecorIG> &igs, const CObjectId &id) const;
	bool getTransform(const CObjectId &id, CTransform &dest) const;
	bool getTransform(const CObjectRef &object, CTransform &dest) const;
	/// false when the object is not loaded; exact: a typed or recorded transform, whose position is set even within
	/// the float noise a follower's keeps; start: where a gizmo drag found the object, NULL outside of one
	bool setTransform(const std::vector<CDecorIG> &igs, const CObjectId &id, const CTransform &transform, bool exact = false,
		const CTransform *start = NULL);
	/// t as Ark stores it for a scene shape: an axis of the scale is 0 or below only where the stored one is
	CTransform storableTransform(const std::vector<CDecorIG> &igs, const CObjectId &id, const CTransform &t) const;
	/// Size Null when the object has no primitive
	CCollision getCollision(const CObjectId &id) const;
	void setCollision(const CObjectId &id, const CCollision &collision);
	/// quiet: no message for a box that keeps its size or grows too large
	CCollision followCollision(const CObjectId &id, const CTransform &from, const CCollision &fromCollision, const CTransform &to, bool quiet = false);
	/// the selected scene shapes with a collision, those of a selected builder group too
	void getCollisionTargets(std::vector<CObjectId> &dest) const;
	/// for an edit of them all; false, with its message, when it is not allowed or there is none
	bool getEditableCollisionTargets(std::vector<CObjectId> &dest) const;
	/// one of getCollisionTargets, with its transform and collision
	bool isCollisionTarget(const CObjectId &id, bool on, CTransform &t, CCollision &collision) const;
	/** Where the box stands, the middle of its bottom face. PACS has the landscape's height in steps of two meters only:
	  * there it is the ground that is drawn, as for a character (CEntityCL::snapToGround).
	  */
	NLMISC::CVector getCollisionPlace(uint32 shapeIdx) const;
	/// the box at its getCollisionPlace, for drawBox
	void getCollisionBox(uint32 shapeIdx, const CCollision &collision, NLMISC::CMatrix &box) const;
	/// the box under the middle of the shape's world box, turned with it; fit: sized to it too
	bool getCollisionUnderShape(const CObjectRef &object, CCollision &collision, bool fit);
	/// what of the shape stands in a character's way, in the shape's own space (world_builder_collisions.lua); the whole
	/// mesh for a shape not listed there
	const NLMISC::CAABBox &getBody(const NL3D::UInstance &inst);
	/// every collision edit writes through here, so pushTransformEdit finds the collision before it; heading: the
	/// edit set the orientation, which is brought into (-pi, pi]
	void changeCollision(const CObjectId &id, const CCollision &collision, bool heading);
	/// a Transform edit of the objects whose collision changed since _CollisionStart; tooLarge: one of them is, which
	/// the message says; before, and what it returns: as for pushTransformEdit
	bool pushCollisionEdit(const std::vector<CObjectId> &ids, bool tooLarge, const CSelectionSize *before = NULL);
	/// the collision of the pose getStartTransform gives
	bool getStartCollision(const CObjectId &id, CCollision &dest) const;
	/// the point the object turns and scales around, relative to its position: the mesh pivot of a scene shape
	NLMISC::CVector getAnchorOffset(const CObjectId &id) const;
	NLMISC::CMatrix getWorldMatrix(const CObjectId &id, const CTransform &t) const;
	/// like: as for decompose
	CTransform fromWorldMatrix(const CObjectId &id, const NLMISC::CMatrix &m, const NLMISC::CVector &like) const;
	CTransform scaledTransform(const CObjectId &id, const CTransform &start, const NLMISC::CMatrix &gizmo, sint gizmoAxis, float factor) const;
	CTransform turnedTransform(const CObjectId &id, const CTransform &start, const NLMISC::CVector &origin, const NLMISC::CQuat &rotation) const;
	/// a new selection counts from 100 %, and so does one with objects that were loaded again
	void updateSelectionSize();
	/// reads the middle of the selection where it is not known, or more of its objects are loaded by now
	void updateMiddle();
	/// a step of the selection, applied the way it is given; kept: it leaves the middle where it is
	void takeMiddle(const std::vector<CDecorIG> &igs, const CEdit &edit, bool undo, bool kept);
	/// _Sized.Starts for the selection and what follows it, before a size is changed
	void readSizeStarts(const std::vector<CDecorIG> &igs);
	/// NULL for an object that was not loaded then
	const CSizeStart *findSizeStart(const CObjectId &id) const;
	/// t where _Sized has the object
	CTransform sizedTransform(const CObjectId &id, const CTransform &t) const;
	/// the box where _Sized has it, of an object whose shape stands there already (t), and the way back to its start
	CCollision sizedCollision(const CObjectId &id, const CSizeStart &start, const CTransform &t);
	CCollision unsizedCollision(const CObjectId &id, const CSizeStart &start, const CTransform &t);
	void setSizedCollision(const CObjectId &id);
	/// a step that changed no number, applied the way it is given
	void takeSizeEdit(const CEdit &edit, bool undo);
	/// false where the objects of the group went different ways
	bool getGroupTurn(const std::vector<CDecorIG> &igs, const CObjectId &pivot, NLMISC::CQuat &turn, NLMISC::CMatrix &motion) const;
	/// the start at the loaded places of the objects, a pivot with its members
	void takeLoadedPlaces(const std::vector<CDecorIG> &igs, const std::vector<CObjectId> &objects,
		const std::vector<CObjectId> &followers, float loadedSize, float size);
	float getLoadedSize(const std::vector<CDecorIG> &igs, const std::vector<CObjectId> &objects) const;
	/// the sizes of the single selected object, which a reset brings to t, go about its middle there
	void restartOwnMiddle(const CObjectId &id, const CTransform &t);
	/// the boxes as they stand are 100 %
	void restartBoxes();
	/// every start there is, those of the history too
	void getSizeStarts(std::set<CSizeStarts *> &dest) const;
	/// for what is set or loaded without a step; the arguments of dropEdits
	void forgetSizeStarts(TObjectType type, const std::string &group, const std::set<uint32> *indexes, const CObjectId *only);
	void updateLinkOffset(const CObjectId &child);
	/// a decor end whose list row may still be rejected, or with the list unread or without EditDecor, is not final
	bool isDecorFinal(const CObjectId &id) const;
	/// the link moves nothing: an end not loaded or not final
	bool isPending(const CObjectId &child, const CLink &link) const;
	/// the resolve held by a drag or due after a mark, once nothing holds it
	void runDueResolve();
	/// RunChange from the change's export line; a change of it makes a resolve due
	void updateRunChange(CDecorChange &change);
	/// the objects and the children of each
	void updateLinkOffsets(const std::vector<CObjectId> &objects);
	void linkTo(const CObjectId &parent, const CTransform &parentTransform, const CObjectId &child);
	void linkToPivot(const CObjectId &pivot, const CObjectId &child, bool identity = false);
	NLMISC::CVector getLoadedPos(const CObjectId &id, const NLMISC::CVector &pos) const;
	std::string getBuilderGroup(const CObjectId &id) const;
	/// the descendants of the pivot: its members and their children
	void getMembers(const CObjectId &pivot, std::vector<CObjectId> &dest) const;
	/// ids with the members of a builder pivot in its place, each once: ids itself without a pivot, else list
	const std::vector<CObjectId> &withMembers(const std::vector<CObjectId> &ids, std::vector<CObjectId> &list) const;
	/// a click takes the object into the selection, or out of it
	bool canSelect(const CObjectId &id) const;
	/// what a click or the box on the object takes: the pivot of its builder group, or the object
	CObjectId clickedObject(const CObjectId &id) const;
	/// the press of a left click, and its release over object with the selection from before it
	void pressClick(sint32 x, sint32 y);
	void releaseClick(const CObjectId &object, const std::vector<CObjectId> &before);
	/// The second click on an object selects it alone, as Alt does, from the selection before the first one. False where
	/// it is no second one on it, or the object cannot be taken.
	bool doubleClick(const CObjectId &object, bool add);
	/// copies: the copy of each object
	void copyGroup(const CObjectId &pivot, const std::map<CObjectId, CObjectId> &copies);
	/// false, with its message, for a name that is none
	bool checkGroupName(const std::string &name) const;
	/// a name the windows do not list (getObjects) is free, but for a group of another continent
	void freeUnseenName(const std::string &name);
	/// parent: pivotId of no name for none
	void setParent(const CObjectId &child, const CObjectId &parent);
	/// edit: the step at work, which is in no stack
	void changeGroupName(const std::string &from, const std::string &to, CEdit &edit);
	/// a group that ended or whose step was undone, kept in the step; returns its name there
	std::string putGroupAway(const std::string &name, CEdit &edit);
	/// kept: the name putGroupAway gave; returns the one it has now
	std::string bringGroupBack(const std::string &kept, CEdit &edit);
	void applyGroupEdit(CEdit &edit, bool undo);
	void selectGroupPivot(const CObjectId &pivot);
	/// the pivot of the group is one put by hand from this step on, or no more
	void setPivotByHand(const std::string &group, bool byHand, CEdit &edit);
	/// in the selection, its size and the history
	void replaceIds(const std::map<CObjectId, CObjectId> &ids);
	bool hasMember(const CObjectId &pivot, TObjectType type) const;
	/// the pivot's loaded pose follows its move from one pose to another
	void movePivotLoaded(const std::string &pivot, const CTransform &from, const CTransform &to);
	/// the pivots left without a scene member take their pose as loaded, as no load can bring them back; also before a
	/// scene shape joins one
	void rebaseEmptied(const std::set<std::string> &pivots);
	/// the pivots of the trees with a scene member of the group take their pose as loaded
	void rebaseGroupPivots(const std::string &scene, const std::string &group);
	/// the steps that moved the pivot without its scene members lose it
	void dropPivotSteps(const std::string &pivot);
	/// the undo and redo stacks go whole
	void clearHistory();
	/// the groups of _EditTablesDue whose row is read now: by a save dropped, or a request marked, they go to asked, for
	/// resolveLinks to restore; otherwise their pivots are rebased
	void decideEditTables(std::set<std::string> &asked);
	bool joinsOneSceneGroup(const CObjectId &pivot, const std::vector<CObjectId> &added) const;
	/// the descendants of the pivot that are not loaded, or gone with one below them that would stay behind
	uint32 countMissingMembers(const std::vector<CDecorIG> &igs, const CObjectId &pivot) const;
	/// false, with its message, when a selected builder group has a member that would stay behind
	bool areGroupsLoaded(const std::vector<CDecorIG> &igs, const CObjectId *except = NULL) const;
	/// False, with a message, when a selected object is not loaded
	bool isSelectionLoaded(const std::vector<CDecorIG> &igs) const;
	bool isGone(const std::vector<CDecorIG> &igs, const CObjectId &id) const;
	/// the gone descendants of the pivot (isGone) that have one below them, which unlinkMissing puts on the pivot
	uint32 countGoneMembers(const std::vector<CDecorIG> &igs, const CObjectId &pivot) const;
	/// no member of the pivot is left, or only an undo brings one back
	bool isEmptied(const std::vector<CDecorIG> &igs, const CObjectId &pivot) const;
	/// the groups whose every member is a shape of another Ark scene than the one open now
	void getOtherSceneGroups(std::set<std::string> &dest) const;
	bool isOfOtherScene(const CObjectId &pivot) const;
	/// a step to undo has an object below the pivot
	bool hasUndo(const CObjectId &pivot) const;
	/// Level the middle of the box round the objects, as high as the lowest of them stands; how many of them were loaded.
	/// places: where they count to be, else where they are.
	uint getMiddle(const std::vector<CDecorIG> &igs, const std::vector<CObjectId> &objects, NLMISC::CVector &dest,
		const std::map<CObjectId, CTransform> *places = NULL) const;
	/** The way from the point the object turns around to its middle, in its own axes: under the middle of its body, as high
	  * as that point. None for an effect, whose bounds change while it plays, and for a mesh without bounds.
	  */
	bool getMiddleArm(const CObjectRef &object, NLMISC::CVector &arm);
	/// the middle of the single selected object, were it at t
	NLMISC::CVectorD getOwnMiddle(const CObjectId &id, const CTransform &t) const;
	/// a single object is selected and turns and scales about its middle
	bool hasOwnMiddle() const;
	/// t with the place that leaves this middle where it is
	CTransform aboutOwnMiddle(const CObjectId &id, const CTransform &t) const;
	/// how far a move drag has the objects now
	NLMISC::CVectorD getDragWay(const std::vector<CDecorIG> &igs) const;
	/// which of the points the gizmo stands at now
	TPivotMode pivotInUse() const;
	void clearSelection();
	void getLinkChildren(TLinkChildren &dest) const;
	/// children: getLinkChildren; moved: the objects set by the caller, which do not follow their parent
	bool setTransformWithChildren(const std::vector<CDecorIG> &igs, const TLinkChildren &children, const CObjectId &id,
		const CTransform &transform, const std::vector<CObjectId> &moved, bool exact = false, const CTransform *start = NULL);
	/// false when the start is not known: a shape added through Ark's own shape list, decor of an .ig not loaded
	bool getStartTransform(const std::vector<CDecorIG> &igs, const CObjectId &id, CTransform &dest) const;
	/// whole: ids are the selection, whose numbers and distances go back too
	void resetObjects(const std::vector<CObjectId> &ids, uint parts, bool whole);
	bool getWorldBox(const CObjectId &id, NLMISC::CMatrix &boxMatrix) const;
	bool getWorldBox(const CObjectRef &object, NLMISC::CMatrix &boxMatrix) const;
	std::string getShapeName(const CObjectId &id) const;
	bool isSelected(const CObjectId &id) const;
	bool getViewed(CObjectRef &dest) const;
	void setDecorRemoved(const std::vector<CDecorIG> &igs, const CObjectId &id, bool removed);
	TDecorChanges &getContinentDecorChanges();
	/// NULL without EditDecor or when the current continent has no changes
	const TDecorChanges *findContinentDecorChanges() const;
	const CDecorChange *findDecorChange(const CObjectId &id) const;
	CDecorChange *getDecorChange(const std::vector<CDecorIG> &igs, const CObjectId &id);
	static bool matchDecor(NL3D::UInstanceGroup *ig, uint index, CDecorChange &change);
	void applyDecorChange(NL3D::UInstanceGroup *ig, const CObjectId &id, const CDecorChange &change) const;
	void restoreDecor(NL3D::UInstanceGroup *ig, const CObjectId &id) const;
	/// as its change has it, or as the .ig has it without one
	void showEditedDecor(NL3D::UInstanceGroup *ig, const CObjectId &id) const;
	/// the camera collision follows: at world, or the .ig's own place for NULL, and none while hidden or dragged
	void showDecor(NL3D::UInstanceGroup *ig, const CObjectId &id, bool show, const NLMISC::CMatrix *world) const;
	/// shows or hides the objects of the layer as isHidden says; a removed object stays hidden
	void updateDecorLayer(const CDecorIG &ig) const;
	void updateHiddenDecorLayers() const;
	/// verdicts: the first verdict that rejects a row of the live list ends the object's edits (rejectDecorRow)
	void applyDecorPreviews(bool apply, TDecorChanges &changes, bool verdicts = true);
	/// the previews of the continent's changes, for an account that may edit decor
	void previewContinentDecor(bool show);
	/// matchDecor's first verdict rejected the row: the .ig's object takes its place
	void rejectDecorRow(NL3D::UInstanceGroup *ig, const CObjectId &id, CDecorChange &change);
	/// setGroupVisible without the window refresh
	void applyGroupVisible(TObjectType type, const std::string &group, bool visible);
	/// keepDecor leaves the decor layers hidden
	void showLayers(bool keepDecor);
	/// the object or its layer
	bool isHidden(const CObjectId &id) const { return isGroupHidden(id.Type, id.Group) || isObjectHidden(id); }
	void unselectHidden();
	/// shows or hides these objects as isHidden says; true when a loaded decor object was among them
	bool updateObjectVisibility(const THiddenObjects &objects);
	void hideObjects(const std::vector<CObjectId> &ids);
	void updateStreamedIGs();
	static void updateArkPage(NLMISC::CRefPtr<NLGUI::CGroupHTML> &page, bool &browsing, const char *idKey);
	/// asked: the groups whose table in edit came from a request that drops their changes, or from a save dropped
	void resolveLinks(const std::set<std::string> *asked = NULL);
	/// the links with an end of the scene whose group is now another row than the one linked
	void dropReplacedLinks(const std::string &scene, const std::map<std::string, uint32> &rowIds);
	/// a scene shape loaded as the linked file, of the group's row the link knew and not placed here: Ark gives no row
	/// number twice, so it is the linked row also when another editor moved it
	bool storedRowMoved(const CObjectId &id, NL3D::UInstance instance, const std::string &shape, uint32 rowId) const;
	/** every stored scene member of the pivot's tree, at any depth, that has a start stands at it: Ark's Cancel loads
	  * them all again, another editor's save moves only its own; decor does not count, Ark does not load it again.
	  * asks: one of them standing at its start is of a group of asked.
	  */
	bool membersAtPivot(const std::vector<CDecorIG> &igs, const CObjectId &pivot, const std::set<std::string> &asked, bool &asks) const;
	/// the character's list file, read once; tried again at the next call while it could not be read
	void loadDecorChanges();
	static std::string ownDecorAction(const CDecorChange &change);
	static bool isDecorChanged(const CDecorChange &change);
	bool isDecorChanged(const CObjectId &id) const;
	static std::string decorLine(const std::string &continent, const CObjectId &id, const CDecorChange &change);
	bool saveDecorChanges(std::string &text);
	/// the character's builder groups and links from its file, once per character
	void loadGroups();
	/// false for a damaged line
	bool readGroupLine(const std::string &line);
	/// writes the file when a group or a link in it changed
	void saveGroups();
	std::string getGroupList() const;
	/// an object the next login finds again
	bool isStored(const CObjectId &id) const;
	void onChange();

	// the character's entry
	static void getSlotKey(uint8 slot, CCharacterKey &dest);
	/// false before a slot was sent
	bool getCharacterKey(CCharacterKey &dest) const;
	void takeCharacterEntry();
	void storeCharacterEntry();
	/// the work that ends with the character: the merge, the provisional shapes, the selection and the undo
	void releaseCharacter();
	void switchCharacter();

	// picking
	void getOtherShapes(std::vector<CObjectRef> &dest) const;
	/// the visible objects of the decor
	void getShownDecor(std::vector<CObjectRef> &dest) const;
	/// allShapes: also the scene shapes of groups not in edit, which the camera moves toward but which are not edited
	void getCandidates(std::vector<CObjectRef> &dest, bool allShapes = false) const;
	/// hitDist: of the hit, from the pointer ray's origin
	bool pickObject(sint32 x, sint32 y, CObjectId &dest, float *hitDist = NULL, bool allShapes = false) const;
	void boxSelect(sint32 x0, sint32 y0, sint32 x1, sint32 y1, bool add);
	bool movesWithSelection(const CObjectId &id) const;
	/// a gizmo drag moves objects (movesInDrag), not the pivot or a collision box
	bool dragsObjects() const;
	/// the selection and the children the drag started with (getFollowers)
	bool movesInDrag(const CObjectId &id) const;
	/// the gizmo moves the pivot, no object; the other modes act on the objects also while Move pivot is on
	bool movesPivot() const;
	/// as movesWithSelection, through links that move things only (isPending)
	bool followsSelection(const CObjectId &id) const;
	bool isDecorRemoved(const CObjectId &id) const;
	bool reachesChild(const CObjectId &parent, const CObjectId &child) const;
	CObjectId linkRoot(const CObjectId &id) const;
	/// The objects the history changed last, the newest first, at most RecentChanges: of those a step moved along with
	/// another one, or with their builder group, only that one.
	void getRecentChanges(std::vector<CObjectId> &dest) const;
	CObjectId selectedAbove(const CObjectId &follower) const;
	/// the follower itself or anything it hangs on, up to the selected object, is in failed
	bool hasFailedAbove(const CObjectId &follower, const std::set<CObjectId> &failed) const;
	CSurfaceState getSurfaceState() const;
	/// around a placed shape, a little wider for the search of its faces; false when it is not loaded
	bool getShapeBounds(const CObjectRef &object, NLMISC::CAABBox &bounds) const;
	/// adds the triangles that may meet box of a shape at world, three corners each in the world; bounds: getShapeBounds
	void addShapeFaces(const std::string &shapeName, const NLMISC::CMatrix &world, const NLMISC::CAABBox &bounds,
		const NLMISC::CAABBox &box, std::vector<NLMISC::CVector> &faces);
	bool rayShapes(const NLMISC::CVector &origin, const NLMISC::CVector &dir, float &dist, NLMISC::CVector &normal);
	/// The water planes of the decor as they stand now, but for what a drag moves: the one place that makes water a
	/// ground, for the pointer, the grid, a drop and Bring.
	const std::vector<CWater> &getWaters();
	/// the first water from start to end, from above or from below; hit is left without one
	bool rayWater(const NLMISC::CVector &start, NLMISC::CVector end, NLMISC::CVector &hit);
	/// The ground as it is seen: raytraceGround passes through water to the bed, here the water ends the ray.
	bool rayGround(const NLMISC::CVector &start, const NLMISC::CVector &end, NLMISC::CVector &hit, bool *onMesh = NULL);
	/// the surface under the pointer at (x, y); normal: turned to the eye; onObject: it is no landscape or floor
	bool raySurface(sint32 x, sint32 y, NLMISC::CVector &pos, NLMISC::CVector *normal = NULL, bool *onObject = NULL);
	void getSnapPoints(std::vector<NLMISC::CVector> &dest);
	bool snapToObject(sint32 x, sint32 y, NLMISC::CVector &dest) const;
	const CShapeGeometry &getShapeGeometry(const std::string &shape);
	void startVertexSnap();
	/// the nearest pair within _VertexRadius of the selection as it stands now and a target
	bool findVertexPair(const std::vector<CDecorIG> &igs, NLMISC::CVector &from, NLMISC::CVector &to);

	// gizmo
	bool getGizmo(const std::vector<CDecorIG> &igs, NLMISC::CMatrix &gizmo, float &size) const;
	/// on the last collision target's box base: turned with the box for a scale or a move in local space
	bool getCollisionGizmo(NLMISC::CMatrix &gizmo, float &size) const;
	/// the gizmo a drag starts from: getCollisionGizmo in collision mode, else getGizmo
	bool getDragGizmo(const std::vector<CDecorIG> &igs, NLMISC::CMatrix &gizmo, float &size) const;
	/// the axis 0 to 2 or the center handle under the pointer, -1 for none
	sint pickGizmoAxis(const NLMISC::CMatrix &gizmo, float size, sint32 x, sint32 y) const;
	void startDrag(const std::vector<CDecorIG> &igs, sint axis, sint32 x, sint32 y);
	void updateDrag(sint32 x, sint32 y);
	void startCollisionDrag(sint axis, sint32 x, sint32 y);
	bool startDragParam(sint axis, sint32 x, sint32 y);
	void startDragTurn(sint32 x, sint32 y);
	/// false when the gizmo has no place on the screen
	bool updateDragTurn(sint32 x, sint32 y);
	/// false when the pointer gives none
	bool getDragAmount(sint32 x, sint32 y, float &amount);
	/// forward: the key goes the way of the axis
	bool getKeyAxis(NLMISC::TKey key, const NLMISC::CMatrix &gizmo, sint &axis, bool &forward) const;
	/// fine: by a tenth of the step
	void startKeyDrag(NLMISC::TKey key, bool fine);
	void stepKeyDrag();
	bool repeatsTakenKey(const NLGUI::CEventDescriptorKey &key, bool repeat);
	void updateCollisionDrag(sint32 x, sint32 y);
	void endDrag();
	void getFollowers(const std::vector<CDecorIG> &igs, std::vector<CObjectId> &ids, std::vector<CTransform> &transforms) const;
	/// before: the numbers there were, for a step that set _Sized itself; without it the step keeps them (takeSizeEdit).
	/// about: a turn or a size about the gizmo. false: nothing changed, there is no step
	bool pushTransformEdit(CEdit &edit, const std::vector<CObjectId> &followers, const std::vector<CTransform> &followStart,
		const CSelectionSize *before = NULL, bool about = false);
	/// false for a collision-only edit
	static bool movesObjects(const CEdit &edit);
	/// the camera collision of the decor among ids stays out until giveCollisionsBack
	void takeCollisions(const std::vector<CDecorIG> &igs, const std::vector<CObjectId> &ids);
	void giveCollisionsBack();
	/// shapes: the placed shapes that are ground for the objects of moving, which are none themselves until
	/// giveCollisionsBack
	void takeFromGround(const std::vector<CDecorIG> &igs, const std::vector<CObjectId> &moving, std::vector<CObjectRef> &shapes);
	/// inside: as the camera collision meets the meshes from inside a building
	bool getGroundHits(const NLMISC::CVector &pos, float low, float high, bool inside, const std::vector<CObjectRef> &shapes,
		std::vector<CLineHit> &hits);
	float findFloor(const NLMISC::CVector &pos, float reach, const std::vector<CObjectRef> &shapes);
	/// the height the lower edge of an object at pos goes to, whose box reaches from bottom to top; shapes: the placed
	/// shapes it can stand on. False when nothing is there or an interior there is not loaded yet.
	bool findGround(const NLMISC::CVector &pos, float bottom, float top, const std::vector<CObjectRef> &shapes, float &ground);
	void stopDrag();
	void cancelDrag();
	/// a gizmo drag moves scene shapes, of the group when one is given
	bool dragsSceneShapes(const std::string *group) const;
	/// the objects go back to their drag start, except the shapes of the group, whose ids name new shapes now
	void abortDrag(const std::string &group);
	/// a move drag moves the selected builder pivot without its members
	bool movesPivotOnly() const;
	void shapeEdited(const CObjectId &id) const;
	/// false when the pointer gives no ray for the axis
	bool axisParam(const NLMISC::CVector &origin, const NLMISC::CVector &axis, sint32 x, sint32 y, float &param) const;

	// free camera
	/// the fly mode follows the free camera switch; the eye is moved to View.viewPos when fly mode starts
	void applyFreeCamera();
	/// the eye is the game's again; the wheel turned meanwhile is not its zoom
	void leaveFreeEye();
	/// the nearest surface or object along the pointer ray, at dist from origin; dir is a unit vector
	bool rayCamera(sint32 x, sint32 y, NLMISC::CVector &origin, NLMISC::CVector &dir, float &dist);
	/// around the world boxes of the objects; false when none has one
	bool getBounds(const std::vector<CObjectId> &ids, NLMISC::CAABBox &bounds) const;
	bool getBounds(const std::vector<CObjectRef> &objects, NLMISC::CAABBox &bounds) const;
	void focus(const NLMISC::CVector &center, float radius);
	/// center and radius of the selection's world boxes
	bool getSelectionSphere(NLMISC::CVector &center, float &radius) const;
	void startCameraDrag(bool pan);
	void dragCamera();
	/// reach: how far this frame's move may go
	void zoomCamera(sint notches, float reach);
	/// the nearest surface, placed shape or decor object along the pointer ray at (x, y), at dist from origin
	bool zoomHit(sint32 x, sint32 y, const NLMISC::CVector &origin, const NLMISC::CVector &dir, float farDist, float &dist) const;
	/// how far the camera may move from eye along the unit dir, up to len, keeping off every surface
	float traceCameraMove(const NLMISC::CVector &eye, const NLMISC::CVector &dir, float len, bool forward);
	/// distance from start to the nearest contact of the camera volume of half-width width, FLT_MAX for none; false
	/// while a part of the way is not known yet
	bool cameraContact(const NLMISC::CVector &start, const NLMISC::CVector &end, float width, const NLMISC::CVector &eye,
		bool forward, float &dist);
	/// the faces of the camera's surfaces that meet box, three corners each; false while a part is not known yet
	bool getCameraFaces(const NLMISC::CAABBox &box, const NLMISC::CVector &eye, bool forward, std::vector<NLMISC::CVector> &faces);
	/// the visible placed shapes, what a drag moves only with dragged
	void getCameraShapes(std::vector<CObjectRef> &dest, bool dragged = false) const;
	/// adds the faces of those near box: forward and eye as for cameraContact
	void addCameraShapeFaces(const NLMISC::CAABBox &box, const NLMISC::CVector &eye, bool forward, std::vector<NLMISC::CVector> &faces) const;
	/// adds the interior PACS faces that meet box; false while a retriever in reach is not loaded, whose faces are missing
	bool getPacsFaces(const NLMISC::CAABBox &box, std::vector<NLMISC::CVector> &faces);
	/// the builder's camera stays out of the landscape (stepFrom: the eye before a fly step)
	void liftFromGround(NLMISC::CVector &eye, const NLMISC::CVector *stepFrom);
	/// an eye inside the landscape that is in a room or above an interior floor stays there
	bool keepsUnderGround(const NLMISC::CVector &eye);
	/// the eye is placed here between frames, so a focus move or a drag also stops when the free camera ends
	void stopCameraMoves();

	void pushEdit(const CEdit &edit);
	/// to the undo or redo stack, whose oldest step goes past MaxEditSteps
	void pushStep(std::vector<CEdit> &stack, const CEdit &edit);
	/// after steps left the history
	void forgetDroppedShapes(const std::vector<CEdit> &dropped);
	/// a step of the undo or redo stack holds the object
	bool inHistory(const CObjectId &id) const;
	/// the step goes for good: nothing brings back the builder groups it keeps, and what is still linked to them is free
	void forgetKeptGroups(const CEdit &edit);
	void applyEdit(CEdit &edit, bool undo);
	void applyLastEdit(std::vector<CEdit> &from, std::vector<CEdit> &to, bool undo);
	void drawBox(const NLMISC::CMatrix &box, NLMISC::CRGBA color);
	/// a box of VertexMarkerPixels on screen
	void drawMarker(const NLMISC::CVector &pos, NLMISC::CRGBA color);
	/// The brush's circle around the pointer, on the ground its shapes would stand on
	void drawBrushCircle();
	/// a line facing the camera, GizmoLinePixels wide on screen
	void drawThickLine(const NLMISC::CVector &v0, const NLMISC::CVector &v1, NLMISC::CRGBA color);
	/// u, v: across each other, 1 long
	void drawRing(const NLMISC::CVector &middle, const NLMISC::CVector &u, const NLMISC::CVector &v, float radius, NLMISC::CRGBA color);
	void drawArrow(const NLMISC::CMatrix &gizmo, uint axis, float size, NLMISC::CRGBA color);
	void drawGizmo(const NLMISC::CMatrix &gizmo, float size, sint hoverAxis);
	/// selection: with the members of its builder groups
	void drawCollisions(const std::vector<CObjectId> &selection);

	// grid
	/// it is shown while a move snaps to it; the surfaces it lies on need the collision manager
	bool showsGrid() const;
	/// once a frame, after everything that changes a surface: the lines are cut where they are missing or old
	void updateGrid();
	/// false without a place
	bool updateGridMiddle();
	/// cells cut while a PACS retriever there was not loaded are cut again when others are loaded than then
	void updateGridPacs();
	/// how many PACS retrievers at the box are loaded; missing: some are not
	uint countPacs(const NLMISC::CAABBox &box, bool &missing) const;
	NLPACS::CCollisionSurfaceTemp &getCameraSurfaces() const;
	/// leaves a cell alone whose surfaces are the same as when it was cut last
	void cutGridCell(const TGridPlace &place, CGridCell &cell);
	/// the parts of the cell's lines where PACS has a surface of the landscape, at that surface's height
	void getLandFloors(const TGridPlace &place, std::vector<CGridPiece> &floors) const;
	/// adds what one sees of the floors: the piece at most gap over or under it that is nearest, without one the floor's own
	/// where none of left is that near; left NULL: nothing there
	static void addWalkedPieces(const std::vector<CGridPiece> &seen, const std::vector<CGridPiece> &floors, float gap, const std::vector<CGridPiece> *left, std::vector<CGridPiece> &pieces);
	/// adds the parts of walked that have no water over them, up to depth
	static void addDryPieces(const std::vector<CGridPiece> &walked, const std::vector<CGridPiece> &waters, float depth, std::vector<CGridPiece> &pieces);
	/// marks the cells under a cover that moved, came or went
	void updateGridCovers();
	/// floor: CGridCover::Floor; turn: _GridTurn of this frame
	void addGridCover(const CObjectRef &object, bool floor, uint32 turn);
	/// where a cover's faces may take parts of the cell's lines
	NLMISC::CAABBox getCoverBox(const TGridPlace &place, const CGridCell &cell) const;
	void uncoverGridCells(const NLMISC::CAABBox &bounds);
	void coverGridCell(const TGridPlace &place, CGridCell &cell);
	/// the pieces that run on as one line
	static void joinGridPieces(std::vector<CGridPiece> &pieces, std::vector<CGridLine> &lines);
	/// gives the lines of the landscape in the cell the heights it is drawn at, where it is not drawn as its tiles are
	void readGridHeights(const TGridPlace &place, CGridCell &cell, const CGridView &view);
	/// for the cells cut since the last frame, and those whose landscape is drawn otherwise since they were read
	void updateGridHeights();
	void drawGrid();
	/// nearPlane: the camera's, whose back it sees; pixel: pixelFactor
	void addGridQuads(const CGridLine &line, const NLMISC::CPlane &nearPlane, float pixel);
	void clearGrid();
};

extern CWorldBuilder WorldBuilder;

#endif // CL_WORLD_BUILDER_H
