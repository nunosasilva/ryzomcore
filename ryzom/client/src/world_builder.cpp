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



#include "stdpch.h"
#include "world_builder.h"
#include "world_builder_list_file.h"

#include "nel/misc/command.h"
#include "nel/misc/file.h"
#include "nel/misc/path.h"
#include "nel/3d/u_camera.h"
#include "nel/3d/u_driver.h"
#include "nel/3d/u_instance_group.h"
#include "nel/3d/u_particle_system_instance.h"
#include "nel/3d/landscapeig_manager.h"
#include "nel/3d/shape.h"
#include "nel/3d/mesh.h"
#include "nel/3d/mesh_mrm.h"
#include "nel/3d/mesh_mrm_skinned.h"
#include "nel/3d/u_shape.h"
#include "nel/3d/u_scene.h"
#include "nel/3d/u_landscape.h"
#include "nel/3d/u_visual_collision_manager.h"
#include "nel/3d/u_visual_collision_mesh.h"
#include "nel/3d/camera_col.h"
#include "nel/3d/clip_trav.h"
#include "nel/3d/landscape.h"
#include "nel/3d/landscape_model.h"
#include "nel/3d/landscape_user.h"
#include "nel/3d/instance_group_user.h"
#include "nel/3d/cluster.h"
#include "nel/3d/water_shape.h"
#include "nel/pacs/u_global_retriever.h"
#include "nel/pacs/global_retriever.h"
#include "nel/pacs/collision_surface_temp.h"
#include "nel/gui/action_handler.h"
#include "nel/gui/group_container.h"
#include "nel/gui/group_modal.h"
#include "nel/gui/group_html.h"
#include "nel/gui/lua_manager.h"
#include "nel/gui/lua_object.h"

#include "global.h"
#include "client_cfg.h"
#include "entities.h"
#include "view.h"
#include "connection.h"
#include "net_manager.h"
#include "user_entity.h"
#include "pacs_client.h"
#include "continent_manager.h"
#include "door_manager.h"
#include "actions_client.h"
#include "input.h"
#include "time_client.h"
#include "ig_client.h"
#include "mesh_camera_col_manager.h"
#include "hairstyle_hat_clip.h"
#include "misc.h"
#include "weather.h"
#include "motion/user_controls.h"
#include "interface_v3/interface_manager.h"
#include "r2/tool.h"

using namespace std;
using namespace NLMISC;
using namespace NL3D;
using namespace NLGUI;

CWorldBuilder WorldBuilder;

// the load sets FirstFrame, and the frames after it that are not shown count SkipFrame down (main_loop.cpp)
extern bool FirstFrame;
extern uint SkipFrame;
extern CEventsListener EventsListener;
extern CContinentManager ContinentMngr;

// Gizmo arms are this fraction of the camera distance, so they keep their size on screen.
static const float GizmoScreenRatio = 0.15f;
static const uint GizmoRingSegments = 48;
// The handle in the gizmo's middle, beside its axes 0 to 2.
static const sint GizmoCenter = 3;
// The cosine between a ring's axis and the way to the camera above which the ring counts as seen from the front: 45
// degrees.
static const float RingFrontCos = 0.7071f;
// The handles, as a fraction of the arm length: half a box, half the middle one and an arrow head's length and radius.
static const float GizmoHandleRatio = 0.05f;
static const float GizmoCenterRatio = 0.07f;
static const float GizmoArrowLength = 0.2f;
static const float GizmoArrowRadius = 0.06f;
static const uint GizmoArrowSides = 12;
// of 256: the base of an arrow head, darker than its sides
static const uint GizmoArrowShade = 150;
// the collision boxes that are not drawn yellow, and removed decor
static const CRGBA OtherCollisionColor(255, 140, 0);
static const CRGBA RemovedDecorColor(128, 0, 0);
// as far as displayPACSPrimitive draws the others
static const float CollisionShowDist = 200.f;
// Dragging a scale handle by one arm length doubles the size; the center handle does so for half a screen width.
static const float ScreenScaleFactor = 2.f;
// A scale drag stops at this fraction of the size it started with, a typed size at this fraction of 100 % or, below
// that, of the size of now.
static const float MinScaleFactor = 0.01f;
// A collision box drag, fit or typed size leaves at least this size on each axis, in meters; PACS sets no lower
// limit, Ark's text view prints three decimals.
static const float MinCollisionSize = 0.01f;
// Screen width of the gizmo arms and rings, in pixels.
static const float GizmoLinePixels = 3.f;
// One wheel notch changes the fly speed by this factor, within these multiples of ClientCfg.Fly.
static const float FlySpeedWheelFactor = 1.25f;
static const float MinFlySpeedFactor = 1.f / 16.f;
static const float MaxFlySpeedFactor = 16.f;
// One press of an arrow or Page key turns by this many degrees while the toolbar's angle is free, and scales by this
// part of the size. With Shift every step is a tenth.
static const float KeyTurnStep = 1.f;
static const float KeyScaleStep = 0.01f;
static const float KeyFineStep = 0.1f;
// Bring leaves this much ground between the character and the selection, in meters.
static const float BringDistance = 2.f;
// Pointer distances, in pixels, under which a gizmo handle or a snap point is hit.
static const float GizmoPickPixels = 8.f;
static const float ObjectSnapPixels = 12.f;
// The vertex snap shows the nearest pair of vertices within this distance; they join at ObjectSnapPixels.
static const float VertexPreviewPixels = 3.f * ObjectSnapPixels;
// Size of the boxes that mark the pair.
static const float VertexMarkerPixels = 4.f;
// Pixel offset of the extra rays that measure the surface normal, and their least distance on the surface in meters:
// a world coordinate below 2^16 m is a float within 4 mm, which tilts a normal over 20 cm by about one degree.
static const sint32 NormalSamplePixels = 3;
static const float NormalSampleMinDist = 0.2f;
// Focus moves the camera to the selection in this time, in seconds.
static const float FocusSeconds = 0.3f;
// A wheel notch zooms by this fraction of the distance to the surface under the pointer.
static const float ZoomStepFraction = 0.2f;
// With nothing under the pointer a notch flies this long at the fly speed, in seconds.
static const float NoHitNotchFlight = 0.25f;
// A zoom stops this far, along its move, before what it would meet: the near plane is 0.15 m (global.h), further
// along an oblique ray.
static const float ZoomStopMargin = 1.f;
// The backward zoom grows by 1.25^n, which leaves the float range at about 398 notches; 1.25^100 is about 4.9e9, finite
// times any hit distance within the far plane and far over the step's reach.
static const sint MaxBackNotches = 100;
// A shorter zoom is not made, and the trace of a longer one goes at least this far aside: NeL builds the camera volume
// around the move with the up axis (camera_col.cpp), which gives no volume for a vertical move.
static const float MinZoomLevelMove = 0.01f;
// Every camera trace starts this far behind the eye and measures from the eye, so a face in the eye's plane, which
// the camera volume clips at its start (camera_col.cpp), is met.
static const float CameraTraceBack = 0.01f;
// A contact closer to the eye, more than two float steps anywhere in the world, is judged by its face: entered, the
// camera stays; only left, the move goes on past it. A lift from the ground goes this much over the clearance, so the
// next move meets the ground outside the band.
static const float CameraTouchBand = 0.01f;
// Faces this close to the eye are the ones the touch band judges; a landscape face's plane may pass this far off,
// as the trace reads other triangles than the face search (landscape.cpp).
static const float CameraFaceSearch = 0.02f;
// An eye closer to a face's plane lies on it, and enters it whatever the move.
static const float CameraOnPlane = 0.001f;
// A move whose part along the face's normal, turned towards the eye, is over this leaves the face.
static const float CameraLeavesFace = 0.01f;
// NeL builds the camera volume in a mesh's own frame with no check of a move along its up axis (camera_col.cpp, matrix
// normalize): closer than this sine the move is turned by CameraTurnAngle radians.
static const float CameraUpAxisSine = 1e-6f;
static const float CameraTurnAngle = 1e-4f;
// The tile near distance of NeL's default (client_default.cfg) bounds a zoom's step without a landscape.
static const float DefaultTileNear = 50.f;
// A player's free camera stays this near the character, in meters; the team has no limit.
static const float PlayerCameraReach = 500.f;
// The landscape faces of the eye's column: the finest tessellation buildTrianglesInBBox has (landscape.h), 0.5 m.
static const uint8 ColumnTessLevel = 2;
// Half the size of the eye's column. The height, also the one of the grid's cells, spans every place: a world coordinate
// stays below 2^16 m.
static const float ColumnHalfSize = 0.5f;
static const float ColumnHalfHeight = 65536.f;
// What of a shape is lower than this over its pivot stands in a character's way, in meters.
static const float FootHeight = 2.f;
// The drawn faces of a patch reach this far over the edges of its tiles, in meters (NL3D_NOISE_MAX, patch.h).
static const float DrawnFaceMargin = 1.f;
// An eye under the landscape whose column holds an interior PACS floor this far below stays: NeL's own band between
// a position and an interior surface (global_retriever.cpp).
static const float InteriorFloorBand = 6.f;
// A camera drag across the screen width turns the camera by this angle.
static const float OrbitScreenAngle = (float)Pi;
// The free camera's pitch stays below this, as the fly mode look keys keep it (ai_mode.cpp).
static const float MaxCameraPitch = (float)(0.95 * Pi / 2);
// A surface hit counts as a hit on an object when it lies this close to the object's box.
static const float BoxHitMargin = 0.1f;
// Half the thickness of the box of a flat shape: a dropped one rests this far (times its scale) above the ground.
static const float FlatBoxHalfSize = 0.005f;
// A ground search starts this far above the height it looks for, so a floor at exactly that height is met.
static const float GroundSearchMargin = 0.1f;
// Positions are written with centimeters; a stored position matches up to this distance.
static const float PositionMatch = 0.01f;
// Changes below these count as none: the Euler, quaternion and text round trips are not exact.
static const float TransformMatch = 0.001f;
static const float AngleMatch = 0.001f; // radians
// Ark stores millimeters, and the float of a large coordinate is off by up to another one
static const float StoredPosMatch = 0.002f;
// Angles are written in degrees with three decimals (vectorToString): half the last one.
static const float WrittenDegreeHalf = 0.0005f;
// A scale along an axis scales an object's own axis only when they are this parallel (sine of the angle); along
// another one it would be a shear, which the transform and the scene record cannot hold.
static const float ScaleAxisMatch = 0.01f;
// A rotation within this is the one the instance has: above the float noise of a follower's matrix round trips (about
// 1e-6 three links deep), below a typed turn of 0.0005 degrees, so small turns add up
static const float RotationNoise = 0.000002f; // radians
// the same for a follower's scale, relative to each axis of it
static const float ScaleNoise = 0.000002f;
// A size this close to 100 % is the start itself. A box this close to its loaded size, relative to it, and to its loaded
// place, in meters, is back there. Above the float noise of a scale, below what the windows show.
static const float SizeMatch = 0.00005f;
// a reset turns back what the windows still show: below half of their 0.01 degrees
static const float ResetAngleMatch = 0.00008f; // radians
// Below this cos x of the Euler angles, z and y turn about nearly the same axis. Above it y and z come from matrix
// entries of size cos x with float noise, off by about FLT_EPSILON / cos x; below it y = 0 is off by up to cos x.
// Both errors meet at sqrt(FLT_EPSILON).
static const float GimbalCos = 0.00035f;
// A direction with a shorter level part than this has no heading: at a right angle that part is only float noise
static const float MinLevelPart = 0.01f;
// Steps kept for undo and for redo each, as in the scenario editor (r2/dmc/action_historic.cpp)
static const uint MaxEditSteps = 50;
// Ground grid: it ends this far from its center, in meters, fading over the last GridFadePart of the way, and every
// GridMajorLine-th line is stronger.
static const float GridReach = 30.f;
static const float GridFadePart = 0.5f;
static const sint32 GridMajorLine = 5;
static const float GridLinePixels = 2.f;
static const uint8 GridMinorAlpha = 160;
static const uint8 GridMajorAlpha = 255;
// Lines this close to each other on the screen are not drawn, and at twice the distance they have their full strength.
static const float GridMinPixels = 6.f;
// Each line lies on a wider dark edge, so it reads on bright sand and snow as on dark ground.
static const float GridEdgePixels = 5.f;
static const float GridEdgeShade = 0.6f;
// A face whose unit normal rises less than this has no lines cut on it: it looks down, or only upright ones would be on
// it. One that rises less than GridMinRise, as the riser of a stair, is seen but gets no line: PACS takes no steeper
// landscape for walked on (CSurfElement::computeQuantas, build_surf.cpp).
static const float GridUprightNormal = 0.01f;
static const float GridMinRise = 0.3f;
// A player walks on what PACS has a floor for, and sees the mesh there: the nearest mesh this close over or under a
// floor, in meters, is that floor (measured in seven towns). The other meshes, roofs, walls and rails, get no lines.
static const float GridFloorGap = R2::FloorMeshGap;
// A floor less than this under a water, in meters, is the ground of a pool; a deeper one may be a dry room under it.
static const float GridPoolDepth = 2.f;
// The brush: the ground is read once for columns of this size, in meters.
static const float GroundColumnSize = 8.f;
// The brush forgets its columns when it has so many. Its widest circle stands on some 200 of them, more on hills.
static const uint MaxGroundColumns = 1000;
// What is built less than this over the ground covers it, in meters: a tree would go through it.
static const float GroundCoverHeight = 10.f;
// A wall is looked for this high over the ground, in meters: over a doorstep and under the edge of a roof.
static const float WallRayHeight = 1.f;
// Two places the pointer was at are joined over the ground when they are this near, in meters, or as near as the spacing.
static const float StrokeJoinReach = 5.f;
// The grid is cut in square cells of as many lines each way as this holds, in meters, but at least one.
static const float GridCellSize = 5.f;
// The fading and the width of a line are right at its ends only: it is at most this long, in meters.
static const float GridLinePart = 2.5f;
// Pieces on neighboring faces are joined while they stay this close to the joined line, in meters, and the cosine
// between their faces is at least GridJoinNormal (3.6 degrees); this decides how many lines each frame draws.
static const float GridJoinGap = 0.01f;
static const float GridJoinNormal = 0.998f;
// two pieces that run on end at the same point (cutFace), but for the last step of their floats, 4 mm in the south
static const float GridJoinDist = 0.005f;
// Cells are cut again until this time (s) of a frame is used.
static const double GridCutTime = 0.004;
// A line stands this far before its face, in meters: it is moved towards the eye, which does not move it on the screen,
// by at most GridMaxLift meters or GridMaxLiftPart of the distance, and at most half the way.
static const float GridGap = 0.02f;
static const float GridMaxLift = 0.3f;
static const float GridMaxLiftPart = 0.01f;
// The cosine between a face's normal and the way to the eye below which it counts as seen from its edge, and how much
// wider in the face a line gets to look as wide as others there.
static const float GridMinFacing = 0.0001f;
static const float GridMaxWiden = 20.f;
// The heights the landscape is drawn at are read until this time (s) of a frame is used.
static const double GridHeightTime = 0.002;
// The quads of one draw call: the driver numbers their vertices with 16 bits.
static const uint GridMaxQuads = 16384;
// The surface under the pointer is looked for again at least this often (ms) while nothing known to the builder changes:
// other scripts move their shapes, and interior floors load, without a sign.
static const TTime SurfaceRefreshTime = 100;
// Boxes that look for faces are this much wider, in meters: a world coordinate is a float with steps of 4 mm, and no ray
// meets a box without thickness.
static const float FaceSearchMargin = 0.01f;
// fixed decor can be selected while it is on
static const char *EditDecorLeaf = "UI:TEMP:WORLD_BUILDER:EDIT_DECOR";

static const char *DecorChangesHeader = "continent\tig\tig_pos x y z\tinstance_index\tshape\taction\tx y z\tnew x y z\trot x y z\tscale";
static const uint DecorChangesColumns = 10;
static const char *FreeCameraLeaf = "UI:TEMP:WORLD_BUILDER:FREE_CAMERA";
// the builder's windows, whose fields are edit boxes named "eb" (world_builder.xml)
static const char *BuilderWindowPrefix = "ui:interface:world_builder";

// ***************************************************************************
// math and screen helpers
// ***************************************************************************

// Scene editor shapes are in RotEuler mode with the default ZXY order (addShape, lua_ihm_ryzom.cpp),
// so M = Rz * Rx * Ry.
CVector CWorldBuilder::toEulerZXY(const CQuat &rot)
{
	CMatrix m;
	m.setRot(rot);
	CVector i, j, k;
	m.getRot(i, j, k);
	// j = (-sin z cos x, cos z cos x, sin x): asin(j.z) loses x near 90 degrees, so x comes from both parts
	CVector euler;
	float cosX = sqrtf(j.x * j.x + j.y * j.y);
	euler.x = (float)atan2(j.z, cosX);
	if (cosX > GimbalCos)
	{
		euler.y = (float)atan2(-i.z, k.z);
		euler.z = (float)atan2(-j.x, j.y);
	}
	else
	{
		euler.y = 0.f;
		euler.z = (float)atan2(i.y, i.x);
	}
	return euler;
}

static CQuat fromEulerZXY(const CVector &euler)
{
	CMatrix m;
	m.setRot(euler, CMatrix::ZXY);
	CQuat q;
	m.getRot(q);
	return q;
}

// q and -q are the same rotation; Euler angles of a heading of 180 degrees jump between +pi and -pi. The quaternions
// of the float matrices are not of length 1 exactly.
static bool sameRotation(const CQuat &a, const CQuat &b, float match)
{
	double aa = (double)a.x * a.x + (double)a.y * a.y + (double)a.z * a.z + (double)a.w * a.w;
	double bb = (double)b.x * b.x + (double)b.y * b.y + (double)b.z * b.z + (double)b.w * b.w;
	double dot = fabs((double)a.x * b.x + (double)a.y * b.y + (double)a.z * b.z + (double)a.w * b.w) / sqrt(aa * bb);
	return 2.0 * acos(std::min(1.0, dot)) <= match;
}

// A loaded end is the one a link names: the same shape where the link put it or where it was loaded
static bool isLinkedEnd(const UInstance &instance, const CVector &pos, const std::string &shape, const CVector &linkPos,
	const CVector &loadedPos)
{
	return instance.getShapeName() == shape &&
		((pos - linkPos).norm() <= PositionMatch || (pos - loadedPos).norm() <= PositionMatch);
}

// no change by the measure of the decor change list (decorAction): a pose written and read back keeps float noise
static bool sameTransform(const CWorldBuilder::CTransform &a, const CWorldBuilder::CTransform &b)
{
	return (a.Pos - b.Pos).norm() <= TransformMatch && sameRotation(a.Rot, b.Rot, AngleMatch) && (a.Scale - b.Scale).norm() <= TransformMatch;
}

static bool sameSize(float a, float b)
{
	return fabs(a - b) <= SizeMatch * fabs(b);
}

// a size that shows as 100 % is 100 %
static float roundedSize(float size)
{
	return sameSize(size, 1.f) ? 1.f : size;
}

static bool sameBox(const CWorldBuilder::CCollision &a, const CWorldBuilder::CCollision &b)
{
	return (a.Pos - b.Pos).norm() <= SizeMatch && fabs(a.Orientation - b.Orientation) <= RotationNoise &&
		sameSize(a.Size.x, b.Size.x) && sameSize(a.Size.y, b.Size.y) && sameSize(a.Size.z, b.Size.z);
}

// the axes whose number was changed: another one below the smallest size, or read again, would get another size too
static void takeSizedAxes(CVector &size, const CVector &sized, const CVector &from, const CVector &to)
{
	if (to.x != from.x)
		size.x = sized.x;
	if (to.y != from.y)
		size.y = sized.y;
	if (to.z != from.z)
		size.z = sized.z;
}

// boxes at the smallest size get no smaller, and neither does their number
static void keepBoxSize(CVector &size, const CVector &before)
{
	size.maxof(size, before);
}

// an axis of a scale within ScaleNoise of the instance's keeps the instance's
static float keptScale(float scale, float instanceScale)
{
	return fabs(scale - instanceScale) > ScaleNoise * fabs(instanceScale) ? scale : instanceScale;
}

// the amounts of a scale with the signs of like
static CVector withSigns(const CVector &scale, const CVector &like)
{
	return CVector(like.x < 0.f ? -fabsf(scale.x) : fabsf(scale.x), like.y < 0.f ? -fabsf(scale.y) : fabsf(scale.y),
		like.z < 0.f ? -fabsf(scale.z) : fabsf(scale.z));
}

// an axis of a follower's position that the operation does not move comes back from the float32 matrices up to two
// float steps off: it keeps the instance's, so a pivot turned about z posts no height
static float keptPosition(float pos, float instancePos)
{
	return fabs(pos - instancePos) > 2.f * FLT_EPSILON * std::max(fabs(pos), fabs(instancePos)) ? pos : instancePos;
}

static CVector rotateVector(const CQuat &q, const CVector &v)
{
	CMatrix m;
	m.setRot(q);
	return m.mulVector(v);
}

// heading of the local X axis; the Euler z jumps by pi when x passes +-90 degrees. An X axis that stands upright has
// none, so the Y axis, level then, gives it.
static float getHeading(const CQuat &rot)
{
	CVector x = rotateVector(rot, CVector::I);
	if (CVector2f(x.x, x.y).norm() < MinLevelPart)
	{
		CVector y = rotateVector(rot, CVector::J);
		return (float)atan2(-y.x, y.y);
	}
	return (float)atan2(x.y, x.x);
}

// The part of rot around OZ. A tilt of an upright shape leaves it alone, while the heading of the X axis jumps by pi
// when that axis tips over. A shape upside down has no such part, but its X axis is level.
static float getTurn(const CQuat &rot)
{
	return CVector2f(rot.z, rot.w).norm() < MinLevelPart ? getHeading(rot) : 2.f * (float)atan2(rot.z, rot.w);
}

// the object's own axis most parallel to dir, false when none is parallel within ScaleAxisMatch
static bool findParallelAxis(const CQuat &rot, const CVector &dir, uint &axis)
{
	static const CVector axes[3] = { CVector::I, CVector::J, CVector::K };
	float best = 0.f;
	for (uint a = 0; a < 3; ++a)
	{
		float d = fabs(rotateVector(rot, axes[a]) * dir);
		if (d > best)
		{
			best = d;
			axis = a;
		}
	}
	return sqrtf(std::max(0.f, 1.f - best * best)) <= ScaleAxisMatch;
}

// rot turned the shortest way so its up is normal; an up against the normal has no cross product, and any axis
// across the up turns it over
static CQuat alignedToNormal(const CQuat &rot, const CVector &normal)
{
	CVector up = rotateVector(rot, CVector::K);
	CVector axis = up ^ normal;
	float angle = (float)acos(std::max(-1.f, std::min(1.f, up * normal)));
	if (axis.norm() == 0.f && up * normal < 0.f)
		axis = fabs(up.x) < 0.9f ? up ^ CVector::I : up ^ CVector::J;
	if (axis.norm() == 0.f)
		return rot;
	return CQuat(CAngleAxis(axis.normed(), angle)) * rot;
}

// a mirror (an odd number of negative axes) turns the sides of the faces round
static bool isMirrored(const CMatrix &m)
{
	CVector i, j, k;
	m.getRot(i, j, k);
	return (i ^ j) * k < 0.f;
}

static bool isMirrored(const CVector &scale)
{
	return scale.x * scale.y * scale.z < 0.f;
}

// t at another scale. Two axes that change their sign are a half turn about the third one, which the rotation takes over.
static CWorldBuilder::CTransform atScale(const CWorldBuilder::CTransform &t, const CVector &scale)
{
	const bool x = (t.Scale.x < 0.f) != (scale.x < 0.f), y = (t.Scale.y < 0.f) != (scale.y < 0.f), z = (t.Scale.z < 0.f) != (scale.z < 0.f);
	CWorldBuilder::CTransform scaled = t;
	scaled.Scale = scale;
	if ((x ? 1 : 0) + (y ? 1 : 0) + (z ? 1 : 0) == 2)
		scaled.Rot = t.Rot * CQuat(x ? 0.f : 1.f, y ? 0.f : 1.f, z ? 0.f : 1.f, 0.f);
	return scaled;
}

// like: the scale before, as the matrix does not tell which axes are the negative ones
static CWorldBuilder::CTransform decompose(const CMatrix &m, const CVector &like = CVector(1.f, 1.f, 1.f))
{
	CWorldBuilder::CTransform t;
	CVector axes[3];
	m.getRot(axes[0], axes[1], axes[2]);
	t.Pos = m.getPos();
	t.Scale = withSigns(CVector(axes[0].norm(), axes[1].norm(), axes[2].norm()), like);
	// a mirrored instance keeps its mirror in the scale
	if (isMirrored(m) != isMirrored(t.Scale))
		t.Scale.z = -t.Scale.z;
	const float scale[3] = { t.Scale.x, t.Scale.y, t.Scale.z };
	uint found = 0, last = 0;
	for (uint a = 0; a < 3; ++a)
	{
		if (scale[a] != 0.f)
		{
			axes[a] /= scale[a];
			++found;
			last = a;
		}
	}
	// a zero scale leaves its axis no direction: it takes one square to the others, so the rotation stays a rotation
	if (found == 0)
	{
		axes[0] = CVector::I;
		axes[1] = CVector::J;
		axes[2] = CVector::K;
	}
	else if (found == 1)
	{
		CVector &next = axes[(last + 1) % 3];
		next = axes[last] ^ (fabs(axes[last].z) < 0.9f ? CVector::K : CVector::I);
		next.normalize();
		axes[(last + 2) % 3] = axes[last] ^ next;
	}
	else if (found == 2)
	{
		for (uint a = 0; a < 3; ++a)
		{
			if (scale[a] == 0.f)
			{
				axes[a] = axes[(a + 1) % 3] ^ axes[(a + 2) % 3];
				axes[a].normalize();
			}
		}
	}
	CMatrix rot;
	rot.setRot(axes[0], axes[1], axes[2]);
	rot.getRot(t.Rot);
	return t;
}

// The button state as the events left it, also when a window took the release.
static bool isRightButtonDown()
{
	return (GetMouseButtonsState() & rightButton) != 0;
}

// Fly mode leaves the character's walk running: it is stopped first, as on death. Autowalk stays on, as through
// the game's own view changes.
static void startFlyMode()
{
	UserEntity->frontVelocity(0);
	UserEntity->lateralVelocity(0);
	UserControls.mode(CUserControls::AIMode);
}

// a key the current key map gives to walking or turning without Ctrl, Shift or Alt
static bool isMoveKey(TKey key)
{
	static const char *moves[] = { "forward", "backward", "strafe_left", "strafe_right", "turn_left", "turn_right" };
	CCombo combo;
	combo.init(key, noKeyButton);
	const CActionsManager::TComboActionMap &actions = Actions.getComboActionMap();
	CActionsManager::TComboActionMap::const_iterator it = actions.find(combo);
	if (it == actions.end())
		return false;
	for (uint i = 0; i < sizeofarray(moves); ++i)
	{
		if (it->second.Name == moves[i])
			return true;
	}
	return false;
}

// World length of a screen pixel at a depth of one in front of the camera.
static float pixelFactor()
{
	const CFrustum &frustum = MainCam.getFrustum();
	uint32 w, h;
	R2::CTool::getScreenSize(w, h);
	return (frustum.Right - frustum.Left) / frustum.Near / (float)w;
}

// World length of a screen pixel at this distance in front of the camera.
static float pixelSize(const CVector &pos)
{
	const CMatrix &cam = MainCam.getMatrix();
	return pixelFactor() * std::max(MainCam.getFrustum().Near, (pos - cam.getPos()) * cam.getJ());
}

// x or y of a point, by the axis 0 or 1
static float levelCoord(const CVector &pos, uint axis)
{
	return axis ? pos.y : pos.x;
}

class CScreenProjection
{
public:
	CScreenProjection()
	{
		_InvCam = MainCam.getMatrix().inverted();
		_Frustum = MainCam.getFrustum();
		R2::CTool::getScreenSize(_W, _H);
	}
	bool project(const CVector &pos, CVector &screen) const
	{
		CVector inCam = _InvCam * pos;
		// NL3D camera space: Y is the view direction
		if (inCam.y <= _Frustum.Near)
			return false;
		screen = _Frustum.projectZ(inCam);
		screen.x *= (float)_W;
		screen.y *= (float)_H;
		return true;
	}
	bool beyondFar(const CVector &pos) const
	{
		return (_InvCam * pos).y > _Frustum.Far;
	}
private:
	CMatrix		_InvCam;
	CFrustum	_Frustum;
	uint32		_W, _H;
};

// The game camera keeps a wheel turn until commonMove reads it, which the fly mode never calls: a turn made for the
// builder's camera, or on a loading screen after it, would zoom the game camera once it is back (user_controls.cpp). A
// turn the builder handled never reaches the game's listener (handleEvent), so a drop takes only those it did not.
static void dropGameWheel()
{
	EventsListener.getWheelState();
}

// The view ray through a screen pixel with a unit direction, and the distance from its origin to the far plane:
// CTool::computeWorldViewRay gives it a depth of one, so off the screen center the far plane is further than Far, and
// moves its origin a bit forward.
static bool viewRay(sint32 x, sint32 y, R2::CTool::CWorldViewRay &ray, float *farDist = NULL)
{
	R2::CTool::computeWorldViewRay(x, y, ray);
	if (!ray.Valid || ray.OnMiniMap)
		return false;
	if (farDist)
	{
		CMatrix cam = MainCam.getMatrix();
		float originDepth = (ray.Origin - cam.getPos()) * cam.getJ().normed();
		*farDist = ray.Dir.norm() * (MainCam.getFrustum().Far - originDepth);
	}
	ray.Dir.normalize();
	return true;
}

static const CWaterShape *getWaterShape(UInstance inst)
{
	UShape shape = inst.getShape();
	return shape.empty() ? NULL : dynamic_cast<const CWaterShape *>(shape.getObjectPtr());
}

static float distToSegment(float x, float y, const CVector &a, const CVector &b)
{
	CVector2f ab(b.x - a.x, b.y - a.y);
	CVector2f ap(x - a.x, y - a.y);
	float len2 = ab.sqrnorm();
	float t = len2 > 0.f ? std::max(0.f, std::min(1.f, (ap * ab) / len2)) : 0.f;
	return (ap - ab * t).norm();
}

// Entry distance of a ray into an oriented box mapped from the unit cube [-1, 1].
// A ray starting inside the box misses it: the camera cannot pick what it stands in.
static bool rayBox(const CMatrix &box, const CVector &origin, const CVector &dir, float &dist)
{
	CMatrix inv = box.inverted();
	CVector localOrigin = inv * origin;
	CVector localDir = inv.mulVector(dir);
	const float o[3] = { localOrigin.x, localOrigin.y, localOrigin.z };
	const float d[3] = { localDir.x, localDir.y, localDir.z };
	float tMin = 0.f, tMax = FLT_MAX;
	for (uint axis = 0; axis < 3; ++axis)
	{
		float oa = o[axis], da = d[axis];
		if (fabs(da) < 1e-8f)
		{
			if (oa < -1.f || oa > 1.f)
				return false;
			continue;
		}
		float t0 = (-1.f - oa) / da;
		float t1 = (1.f - oa) / da;
		if (t0 > t1)
			std::swap(t0, t1);
		tMin = std::max(tMin, t0);
		tMax = std::min(tMax, t1);
		if (tMin > tMax)
			return false;
	}
	if (tMin == 0.f)
		return false;
	dist = tMin;
	return true;
}

static bool boxContains(const CMatrix &box, const CVector &point)
{
	CVector i, j, k;
	box.getRot(i, j, k);
	CVector local = box.inverted() * point;
	return fabs(local.x) <= 1.f + BoxHitMargin / i.norm() && fabs(local.y) <= 1.f + BoxHitMargin / j.norm() &&
		fabs(local.z) <= 1.f + BoxHitMargin / k.norm();
}

// addShape puts a shape in the cluster system of the character; in fly mode the shape may be inside
// another building, so it is resolved from its own place as the camera does (main_loop.cpp)
static void setShapeCluster(UInstance inst, const CVector &pos)
{
	if (GR)
		inst.setClusterSystem(getCluster(GR->retrievePosition(pos)));
}

static std::string vectorToString(const CVector &v)
{
	return toString("%.3f %.3f %.3f", v.x, v.y, v.z);
}

// A number the builder's files can hold: one whose centimeters fit the key of a place (toCentimeters)
static bool isWritable(double value)
{
	return isValidDouble(value) && fabs(value) * 100.0 < (double)std::numeric_limits<sint32>::max();
}

static bool isWritable(const CVector &v)
{
	return isWritable(v.x) && isWritable(v.y) && isWritable(v.z);
}

/** The numbers of a field of the builder's files, apart by blanks, and only blanks after them. A damaged file brings
  * no value that is no number (nan, inf) nor one the files cannot hold (isWritable).
  */
static bool vectorFromString(const std::string &s, CVector &dest)
{
	const char *text = s.c_str();
	float *values[3] = { &dest.x, &dest.y, &dest.z };
	for (uint i = 0; i < 3; ++i)
	{
		char *end;
		double value = strtod(text, &end);
		if (end == text || (i < 2 && *end != ' ') || !isWritable(value))
			return false;
		*values[i] = (float)value;
		text = end;
	}
	// a NUL in the field ends c_str() before the field does
	return (size_t)(text - s.c_str()) + strspn(text, " ") == s.size();
}

static const std::string &currentContinent()
{
	static const std::string none;
	return ContinentMngr.cur() ? ContinentMngr.getCurrentContinentSelectName() : none;
}

// ***************************************************************************
// Lua side: the SceneEditor tables and the WorldBuilder windows
// ***************************************************************************

static CLuaObject getLuaGlobal(CLuaState &lua, const char *name)
{
	lua.pushGlobalTable();
	CLuaObject env(lua);
	return env[name];
}

// Ark's start opened the window for the scene shown now (SceneEditor:openWindow); a visitor's start of the same
// scene runs SceneEditor:init, which clears it
static bool isWindowScene(CLuaObject &sceneEditor)
{
	CLuaObject windowScene = sceneEditor["windowScene"];
	CLuaObject sceneId = sceneEditor["sceneId"];
	return !windowScene.isNil() && !sceneId.isNil() && windowScene.toString() == sceneId.toString();
}

static bool isWindowSceneOpen()
{
	CLuaState *lua = CLuaManager::getInstance().getLuaState();
	if (!lua)
		return false;
	CLuaStackRestorer restorer(lua, lua->getTop());
	CLuaObject sceneEditor = getLuaGlobal(*lua, "SceneEditor");
	return sceneEditor.isTable() && isWindowScene(sceneEditor);
}

// SceneEditor.PendingSave, a save with no reply yet, and ReloadAsked, the scene panel's request that loads the group in
// edit again (WorldBuilder:groupAction). Read at each check, not once a frame: an edit can follow the click that sent
// them in the same frame.
static bool sceneEditorHolds(const char *key)
{
	CLuaState *lua = CLuaManager::getInstance().getLuaState();
	if (!lua)
		return false;
	CLuaStackRestorer restorer(lua, lua->getTop());
	CLuaObject sceneEditor = getLuaGlobal(*lua, "SceneEditor");
	return sceneEditor.isTable() && sceneEditor[key].toBoolean();
}

// Calls a method; returns the boolean it returns.
static bool callWorldBuilderLua(const char *method)
{
	CLuaState *lua = CLuaManager::getInstance().getLuaState();
	if (!lua)
		return false;
	CLuaStackRestorer restorer(lua, lua->getTop());
	CLuaObject wb = getLuaGlobal(*lua, "WorldBuilder");
	return wb.callMethodByNameNoThrow(method, 0, 1) && lua->toBoolean(-1);
}

// Calls a method with one argument; returns the string it returns, empty when there is none.
template <class T>
static std::string callWorldBuilderLua(const char *method, const T &arg)
{
	CLuaState *lua = CLuaManager::getInstance().getLuaState();
	if (!lua)
		return std::string();
	CLuaStackRestorer restorer(lua, lua->getTop());
	CLuaObject wb = getLuaGlobal(*lua, "WorldBuilder");
	lua->push(arg);
	if (!wb.callMethodByNameNoThrow(method, 1, 1) || !lua->isString(-1))
		return std::string();
	return lua->toString(-1);
}

// Calls a method with one argument that returns count numbers; false when it returns none.
template <class T>
static bool getWorldBuilderNumbers(const char *method, const T &arg, double *dest, int count)
{
	CLuaState *lua = CLuaManager::getInstance().getLuaState();
	if (!lua)
		return false;
	CLuaStackRestorer restorer(lua, lua->getTop());
	CLuaObject wb = getLuaGlobal(*lua, "WorldBuilder");
	lua->push(arg);
	if (!wb.callMethodByNameNoThrow(method, 1, count) || !lua->isNumber(-count))
		return false;
	for (int i = 0; i < count; ++i)
		dest[i] = lua->toNumber(i - count);
	return true;
}

// Calls a method with two arguments; returns the boolean it returns.
template <class T, class U>
static bool callWorldBuilderLua(const char *method, const T &arg1, const U &arg2)
{
	CLuaState *lua = CLuaManager::getInstance().getLuaState();
	if (!lua)
		return false;
	CLuaStackRestorer restorer(lua, lua->getTop());
	CLuaObject wb = getLuaGlobal(*lua, "WorldBuilder");
	lua->push(arg1);
	lua->push(arg2);
	return wb.callMethodByNameNoThrow(method, 2, 1) && lua->toBoolean(-1);
}

// in the builder's status bar and the system info
static void displayMessage(const char *key)
{
	callWorldBuilderLua("showMessage", CI18N::get(key));
}

// about the edit under way: Ark's text of the edit (WorldBuilder:updateForm) does not replace it in the status bar
static void displayWarning(const char *key)
{
	callWorldBuilderLua("showWarning", CI18N::get(key));
}

// ***************************************************************************
// CObjectId, CTransform
// ***************************************************************************

// IG places are compared in centimeters and written from the same value, so a place read back matches its IG
static sint32 toCentimeters(float v)
{
	return (sint32)floor(v * 100.0 + 0.5);
}

static std::string placeToString(const CVector &place)
{
	return toString("%.2f %.2f %.2f", toCentimeters(place.x) / 100.0, toCentimeters(place.y) / 100.0, toCentimeters(place.z) / 100.0);
}

bool CWorldBuilder::CObjectId::operator<(const CObjectId &other) const
{
	if (Type != other.Type)
		return Type < other.Type;
	if (Scene != other.Scene)
		return Scene < other.Scene;
	if (Group != other.Group)
		return Group < other.Group;
	if (Index != other.Index)
		return Index < other.Index;
	// the file keeps the place with centimeters
	if (toCentimeters(Place.x) != toCentimeters(other.Place.x))
		return toCentimeters(Place.x) < toCentimeters(other.Place.x);
	if (toCentimeters(Place.y) != toCentimeters(other.Place.y))
		return toCentimeters(Place.y) < toCentimeters(other.Place.y);
	return toCentimeters(Place.z) < toCentimeters(other.Place.z);
}

bool CWorldBuilder::CObjectId::operator==(const CObjectId &other) const
{
	// the lists of a drag and the selection are searched with it for every shape: the index, which differs most, first
	return Index == other.Index && Type == other.Type && Group == other.Group && Scene == other.Scene
		&& toCentimeters(Place.x) == toCentimeters(other.Place.x) && toCentimeters(Place.y) == toCentimeters(other.Place.y)
		&& toCentimeters(Place.z) == toCentimeters(other.Place.z);
}

bool CWorldBuilder::CGroupRow::operator<(const CGroupRow &other) const
{
	if (Scene != other.Scene)
		return Scene < other.Scene;
	if (Group != other.Group)
		return Group < other.Group;
	return RowId < other.RowId;
}

CMatrix CWorldBuilder::CTransform::getMatrix() const
{
	CMatrix m;
	m.translate(Pos);
	m.rotate(Rot);
	m.scale(Scale);
	return m;
}

static CWorldBuilder::CObjectId pivotId(const std::string &name)
{
	return CWorldBuilder::CObjectId(CWorldBuilder::Pivot, name, CVector::Null, 0);
}

static CWorldBuilder::CObjectId sceneShapeId(const std::string &scene, const std::string &group, uint32 index)
{
	CWorldBuilder::CObjectId id(CWorldBuilder::SceneShape, group, CVector::Null, index);
	id.Scene = scene;
	return id;
}

// fromString reads "12abc" as 12 (strtoul): a number in the builder's files is digits only, a leading zero reads
static bool indexFromString(const std::string &s, uint32 &dest)
{
	return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos && fromString(s, dest);
}

// ***************************************************************************
// CWorldBuilder
// ***************************************************************************

CWorldBuilder::CWorldBuilder()
	: _Active(false), _PrevFlyMode(false), _FreeCamera(false), _EyeAtViewPos(false), _RightUsed(false),
	  _RiseDown(false), _SinkDown(false), _ZoomNotches(0), _LastTileNear(FLT_MAX), _LoadingFrames(false),
	  _TeleportWheelDrop(false), _CameraSurfaces(NULL), _CameraPan(false), _CameraPivot(CVector::Null),
	  _Focusing(false), _FocusDue(false), _FocusTime(0.f), _FocusFrom(CVector::Null), _FocusCenter(CVector::Null), _FocusDist(0.f),
	  _OwnsClick(false), _GizmoMode(Move), _CollisionMode(false), _CollisionsShown(false), _LocalSpace(false), _Snap(false),
	  _MoveStep(1.f), _RotateStep(0.f), _SurfaceSnap(false), _AlignToNormal(false), _ObjectSnap(false),
	  _VertexSnap(false), _Placing(false), _FlySpeed(1.f), _DecorLoaded(false), _GroupListKept(false), _GroupListFailed(false), _SelectedSlot(0),
	  _SlotSent(false), _EntryTaken(false), _EntryAwaited(false), _MergeBlocked(false),
	  _ShapesRead(false), _ShapesVersion(0), _ShapesPlayer(false), _WindowScene(false), _ArkEditing(false),
	  _CatalogStaff(false), _CatalogAnyIsland(false), _CatalogAnyFile(false), _CatalogFlagActive(false),
	  _CatalogFlagGi(false), _CatalogLinks(false), _EditGroupGone(false), _ArkBrowsing(false), _RefreshBrowsing(false),
	  _RequestBrowsing(false), _Teleported(false), _DragLost(false), _ResolveDue(false), _TeleportHold(0),
	  _LastContinent(NULL), _ViewedShape(0), _ViewedStamp(0), _IGAdded(false), _IGStreamed(false), _IGRevision(0), _DisplayIGRevision(0), _MergeRowId(0),
	  _MergeReply(false), _Drag(NoDrag), _DragAxis(-1), _DragStartX(0), _DragStartY(0), _SecondClick(false),
	  _DragGizmoSize(0.f), _DragStartParam(0.f), _DragTurn(0.f), _DragTurnX(0), _DragTurnY(0), _DragTurnLine(CVector2f::Null),
	  _DragKey(KeyCount), _DragKeyStep(0.f), _DragKeySteps(0), _RefreshDue(false),
	  _DragFactor(1.f), _ScaleSkewed(false), _CollisionTooLarge(false), _MirrorGone(false), _Typing(false), _EndedGroups(0),
	  _PivotMode(PivotCenter), _ChosenPivotMode(PivotCenter), _HasCustomPivot(false),
	  _CustomPivot(0.0, 0.0, 0.0), _MovePivot(false), _PivotPut(false), _HasMenuPos(false), _MenuPos(CVector::Null),
	  _VertexRadius(0.f), _VertexPair(false), _VertexJoined(false), _WaterRevision(0), _HasGridMiddle(false), _GridMiddle(CVector::Null),
	  _GridTurn(0), _BrushOn(false), _BrushTilts(false), _KeepSize(false), _KeepRotation(false), _StrokeGroupTable(0), _StrokeMoved(false),
	  _StrokeOnWorld(false), _StrokeOnGround(false), _StrokeAway(false), _StrokeLeft(CVector::Null), _StrokeFull(false),
	  _StrokeShapesRevision(0),
	  _RightPressTime(0), _RightPressX(0), _RightPressY(0)
{
}

bool CWorldBuilder::isAllowed()
{
	return hasPrivilegeDEV() || hasPrivilegeSGM() || hasPrivilegeGM() || hasPrivilegeEM();
}

/** Inside an Ark scene the rights are Ark's, from its last catalog reply: its staff (DEV, EM) edits as the team
  * does, everyone else is a player there, GM and SGM included. The team tools that never reach Ark are for DEV, SGM
  * and EM, the rest of the team's use for isAllowed(). Ark checks every save again; this only keeps the builder from
  * offering what Ark would refuse.
  */
bool CWorldBuilder::allows(TBuilderAction action)
{
	const CWorldBuilder &wb = WorldBuilder;
	switch (action)
	{
	// the Ring editor takes the same mouse events and the camera (input_handler_manager.cpp)
	case OpenBuilder:
		// while open the scene is read once a frame (readSceneEditor)
		return (isAllowed() || (wb._Active ? wb._WindowScene : isWindowSceneOpen())) && !ClientCfg.R2EDEnabled &&
			UserControls.mode() != CUserControls::DeathMode;
	case EditScene:
	case PlaceFromPalette:
		if (!wb._Active)
			return false;
		// in a window scene a non-player is Ark's staff (isPlayer)
		return wb.isPlayer() ? wb._ArkEditing && !wb.isHeld() : wb._WindowScene || isAllowed();
	case ShowAllFiles:
		return wb._WindowScene ? wb._CatalogAnyFile : isAllowed();
	case EditShapeFlagActive:
		return wb._CatalogFlagActive;
	case EditShapeFlagGi:
		return wb._CatalogFlagGi;
	case EditShapeLink:
		return wb._CatalogLinks;
	case OpenAnyIsland:
		return wb._CatalogAnyIsland;
	case EditDecor:
	case ExportDecor:
	case MoveCharacter:
		return hasPrivilegeDEV() || hasPrivilegeSGM() || hasPrivilegeEM();
	// /builder, the milko menu's line and the team's close and teleport
	case OpenAnywhere:
		break;
	}
	return isAllowed();
}

bool CWorldBuilder::allowsEdit(const CObjectId &id)
{
	// a builder group without scene shapes needs no group in edit
	if (id.Type == Pivot && !WorldBuilder.hasMember(id, SceneShape))
		return allows(EditDecor) || allows(EditScene);
	return allows(id.Type == Decor ? EditDecor : EditScene);
}

// an edit of the selection refuses as a whole when one object may not be edited; while a save is pending its
// reply reloads the group, so every edit waits for it
bool CWorldBuilder::allowsSelectionEdit() const
{
	if (!canChange())
		return false;
	for (uint i = 0; i < _Selection.size(); ++i)
	{
		if (!allowsEdit(_Selection[i]))
		{
			displayMessage("uiWbNotAllowed");
			return false;
		}
	}
	return true;
}

// the names the Lua side uses, in the order of TBuilderAction
static const char *BuilderActionNames[] = { "OpenBuilder", "EditScene", "PlaceFromPalette", "EditDecor", "ExportDecor",
	"MoveCharacter", "ShowAllFiles", "EditShapeFlagActive", "EditShapeFlagGi", "EditShapeLink", "OpenAnyIsland", "OpenAnywhere" };

bool CWorldBuilder::actionFromName(const std::string &name, TBuilderAction &dest)
{
	for (uint i = 0; i < sizeofarray(BuilderActionNames); ++i)
	{
		if (name == BuilderActionNames[i])
		{
			dest = (TBuilderAction)i;
			return true;
		}
	}
	return false;
}

// the team also with nothing in edit: it saves after a teleport
bool CWorldBuilder::canEdit()
{
	return isAllowed() || allows(EditScene);
}

bool CWorldBuilder::canChange()
{
	// decor too: a change acts on the whole selection, which may hold scene shapes of the group the reply reloads, or
	// of a group Ark deleted. A request that loads the group in edit again holds changes from the click on until Ark's
	// pages have no request out or waiting (WorldBuilder:sendQueuedBrowses). A group whose save was dropped takes
	// changes again only from Ark's rows (WorldBuilder:dropSave).
	return canEdit() && !sceneEditorHolds("PendingSave") && !WorldBuilder._EditGroupGone && !sceneEditorHolds("ReloadAsked")
		&& !sceneEditorHolds("DropBlocked");
}

// Ark's hidden pages, found once and kept; an interface reload frees them, their ids are constants of sceneedit.lua
static void findArkPage(CRefPtr<CGroupHTML> &page, const char *idKey)
{
	if (page)
		return;
	CLuaState *lua = CLuaManager::getInstance().getLuaState();
	if (!lua)
		return;
	CLuaStackRestorer restorer(lua, lua->getTop());
	CLuaObject sceneEditor = getLuaGlobal(*lua, "SceneEditor");
	if (sceneEditor.isTable() && sceneEditor[idKey].isString())
		page = dynamic_cast<CGroupHTML *>(CWidgetManager::getInstance()->getElementFromId(sceneEditor[idKey].toString()));
}

bool CWorldBuilder::isBrowsing(const std::string &htmlId)
{
	CGroupHTML *html = dynamic_cast<CGroupHTML *>(CWidgetManager::getInstance()->getElementFromId(htmlId));
	if (!html || !html->isBrowsing())
		return false;
	// the queue asks right after each send: update() then sees the end also of a browse NeL ends in the same frame,
	// before update() runs (CGroupHTML::handle), also of the first one after an interface reload
	findArkPage(_ArkPage, "HtmlId");
	findArkPage(_RefreshPage, "RefreshId");
	if (html == _ArkPage)
		_ArkBrowsing = true;
	else if (html == _RefreshPage)
		_RefreshBrowsing = true;
	return true;
}

bool CWorldBuilder::isInEditGroup(const CObjectId &id) const
{
	// fixed decor is in no group of Ark's: the team's right decides, also where Ark takes its members for players
	if (id.Type == Decor)
		return allows(EditDecor);
	if (!isPlayer())
		return true;
	if (id.Type != Pivot)
		return _ArkEditing && id.Scene == _SceneId && id.Group == _EditGroupName;
	// a pivot moves what hangs below it: a player's pivot holds scene shapes of the group in edit and nothing else. One
	// that holds nothing moves nothing, so it stays the player's to move, fill and delete.
	std::vector<CObjectId> members;
	getMembers(id, members);
	bool shapes = false;
	for (uint i = 0; i < members.size(); ++i)
	{
		if (members[i].Type == Pivot)
			continue;
		if (!isInEditGroup(members[i]))
			return false;
		shapes = true;
	}
	return shapes || members.empty();
}

bool CWorldBuilder::isSelectable(const CObjectId &id) const
{
	if (id.Type == SceneShape)
		return true;
	if (allows(EditDecor))
	{
		// an interface reload removes the UI branch, and the leaf with it
		if (!_EditDecorLeaf)
			_EditDecorLeaf = NLGUI::CDBManager::getInstance()->getDbProp(EditDecorLeaf);
		if (_EditDecorLeaf->getValueBool())
			return true;
	}
	return id.Type == Pivot && !hasMember(id, Decor);
}

void CWorldBuilder::editDecorChanged()
{
	for (sint i = (sint)_Selection.size() - 1; i >= 0; --i)
	{
		if (!isSelectable(_Selection[i]))
			unselect(i);
	}
	onChange();
}

// the buttons the pointer counts as held, whose drags the windows follow (WorldBuilder:followDrag)
static void setPointerButtons(TMouseButton buttons)
{
	CViewPointerBase *pointer = CWidgetManager::getInstance()->getPointer();
	pointer->setPointerDown((buttons & leftButton) != 0);
	pointer->setPointerMiddleDown((buttons & middleButton) != 0);
	pointer->setPointerRightDown((buttons & rightButton) != 0);
}

void CWorldBuilder::open()
{
	if (_Active || !allows(OpenBuilder))
		return;

	if (_LineMat.empty())
	{
		_LineMat = Driver->createMaterial();
		_LineMat.initUnlit();
		_LineMat.setZFunc(UMaterial::always);
		_LineMat.setZWrite(false);
		// the thick gizmo lines are quads seen from either side
		_LineMat.setDoubleSided(true);
	}
	// the grid lies on the surfaces: hidden behind them and faded out
	if (_GridMat.empty())
	{
		_GridMat = Driver->createMaterial();
		_GridMat.initUnlit();
		_GridMat.setBlend(true);
		_GridMat.setBlendFunc(UMaterial::srcalpha, UMaterial::invsrcalpha);
		_GridMat.setZWrite(false);
		_GridMat.setDoubleSided(true);
	}

	// before the lists are read, whose messages stay
	callWorldBuilderLua("setStatusMessage", std::string());
	// after a far TP that sent another character, its USER_CHAR takes the new one's entry (characterEntered)
	if (!_EntryTaken && !_EntryAwaited)
		takeCharacterEntry();
	loadDecorChanges();

	_Active = true;
	_PrevFlyMode = UserControls.mode() == CUserControls::AIMode;
	// update() takes or leaves fly mode as the switch says
	readFreeCamera();

	hideWindows();
	// "/builder" typed in the chat leaves the keyboard in its now hidden edit box
	CWidgetManager::getInstance()->setCaptureKeyboard(NULL);
	// a button held as the window lost the focus may still count, as its release never came
	setPointerButtons(noButton);
	_HiddenObjects.swap(_ClosedHiddenObjects);
	// the shapes of the hidden objects swapped in are hidden by a full read
	_ShapesRead = false;
	readSceneEditor();
	// an ig added just before the opening is not rendered yet (updateStreamedIGs)
	_IGAdded = true;
	_FlySpeed = 1.f;
	callWorldBuilderLua("setFlySpeed", ClientCfg.Fly);
	callWorldBuilderLua("onOpen");
}

// As CWidgetManager::hideAllWindows, keeping the ids to show them again on close; uninitInGame0 closes the builder
// first, so the interface is saved with the windows the player had open. Ark's windows stay: the builder edits and
// saves through its scene page, and the scene editor's onDraw scripts only run while their window is shown.
void CWorldBuilder::hideWindows()
{
	static const char *arkWindows[] = { "ui:interface:webig", "ui:interface:ark_scene_editor",
		"ui:interface:ark_list_of_shapes", "ui:interface:arkpowo_preview_shape" };
	// a save of the interface while the windows are away writes them as they are now
	CInterfaceManager::getInstance()->storeMode();
	std::vector<CInterfaceGroup *> windows;
	std::vector<CWidgetManager::SMasterGroup> &masterGroups = CWidgetManager::getInstance()->getAllMasterGroup();
	for (uint i = 0; i < masterGroups.size(); ++i)
	{
		if (!masterGroups[i].Group->getActive())
			continue;
		// below are the name tags and bubbles, which the entities show again every frame
		for (uint8 priority = WIN_PRIORITY_LOWEST; priority < WIN_PRIORITY_MAX; ++priority)
		{
			const std::list<CInterfaceGroup *> &list = masterGroups[i].PrioritizedWindows[priority];
			for (std::list<CInterfaceGroup *>::const_iterator it = list.begin(); it != list.end(); ++it)
			{
				if (!(*it)->getActive())
					continue;
				// menus leave with the modal stack; a container that is not saved belongs to a running interaction
				// (trade, loot, crafting), which closing would cancel
				CGroupContainer *container = dynamic_cast<CGroupContainer *>(*it);
				if (dynamic_cast<CGroupModal *>(*it) || (container && !container->isSavable()))
					continue;
				uint ark = 0;
				while (ark < sizeofarray(arkWindows) && (*it)->getId() != arkWindows[ark])
					++ark;
				if (ark == sizeofarray(arkWindows))
					windows.push_back(*it);
			}
		}
	}
	// setActive changes the window lists
	for (uint i = 0; i < windows.size(); ++i)
	{
		_HiddenWindows.push_back(windows[i]->getId());
		windows[i]->setActive(false);
	}
}

void CWorldBuilder::close()
{
	if (!_Active)
		return;
	// a row typed, left or still holding the keyboard, is for the selection the close clears
	callWorldBuilderLua("applyTyping");

	stopDrag();
	// layers and previews are for the builder only; the game shows the decor as the patch has it
	showLayers(false);
	_ClosedHiddenObjects.swap(_HiddenObjects);
	updateObjectVisibility(_ClosedHiddenObjects);
	previewContinentDecor(false);
	_Active = false;
	_OwnsClick = false;
	setPlacing("");
	// the fixed decor is edited and the camera free only until the builder closes, also at a logout
	NLGUI::CDBManager::getInstance()->getDbProp(EditDecorLeaf)->setValue32(0);
	NLGUI::CDBManager::getInstance()->getDbProp(FreeCameraLeaf)->setValueBool(false);
	clearSelection();
	// the same objects selected in the next session count from there
	_SizeSelection.clear();
	_ShapeGeometry.clear();
	_ShapeSizes.clear();
	_CollisionPlaces.clear();
	_Bodies.clear();
	clearGrid();
	for (uint i = 0; i < _HiddenWindows.size(); ++i)
	{
		CInterfaceGroup *window = dynamic_cast<CInterfaceGroup *>(CWidgetManager::getInstance()->getElementFromId(_HiddenWindows[i]));
		if (window)
			window->setActive(true);
	}
	_HiddenWindows.clear();
	stopCameraMoves();
	_FocusDue = false;
	if (_EyeAtViewPos)
	{
		leaveFreeEye();
		// the game's fly mode has the eye behind View.viewPos: it is moved back so the camera stays where it is
		CVector eye = View.viewPos();
		View.viewPos(eye - (View.currentViewPos() - eye));
	}
	// back to the camera the builder was opened with, the fly mode the same way as the "toggle_fly" action
	// handler; death keeps its own camera
	bool flying = UserControls.mode() == CUserControls::AIMode;
	if (_PrevFlyMode && !flying && UserControls.mode() != CUserControls::DeathMode && UserEntity)
		startFlyMode();
	else if (!_PrevFlyMode && flying && UserEntity)
		UserEntity->viewMode(UserEntity->viewMode());

	callWorldBuilderLua("onClose");
}

// /builder and the world_builder key; a player's window opens with Ark's start only, which checks where they stand
void CWorldBuilder::toggle()
{
	if (_Active)
	{
		// as the close button, which asks about unsaved changes first; no drag goes on under the question
		stopDrag();
		callWorldBuilderLua("close");
	}
	else if (isAllowed())
	{
		open();
	}
	else
	{
		displayMessage("uiWbOpenFromArk");
	}
}

bool CWorldBuilder::refusesInterfaceReset() const
{
	if (!_Active)
		return false;
	displayMessage("uiWbCloseForResetUI");
	return true;
}

// UserPrivileges change only with the character list (net_manager.cpp); an interface loaded later reads them itself.
// In game that is a far TP's join, where the builder may stay open (an Ark window scene, a team account).
void CWorldBuilder::privilegesChanged()
{
	if (!CInterfaceManager::getInstance()->isInGame())
		return;
	if (_Active)
	{
		// open skips the decor change list without the team's right
		loadDecorChanges();
		// the decor previews and the hidden decor follow the right (findContinentDecorChanges, isHidden)
		std::map<std::string, TDecorChanges>::iterator changes = _DecorChanges.find(currentContinent());
		if (changes != _DecorChanges.end())
			applyDecorPreviews(allows(EditDecor), changes->second);
		// with the right back the decor ends are final again (isDecorFinal)
		if (!_Links.empty())
			resolveLinks();
		updateObjectVisibility(_HiddenObjects);
		updateHiddenDecorLayers();
		editDecorChanged();
	}
	callWorldBuilderLua("updateRights");
}

// Also on character reselect, where the interface and its Lua state are built again.
void CWorldBuilder::release()
{
	if (!_LineMat.empty())
		Driver->deleteMaterial(_LineMat);
	if (!_GridMat.empty())
		Driver->deleteMaterial(_GridMat);
	delete _CameraSurfaces;
	_CameraSurfaces = NULL;
	clearGrid();
	_EditDecorLeaf = NULL;
	// as clearShapes without its read of the SceneEditor tables: the Lua state goes, and the resolve due with it
	cancelDrag();
	_ResolveDue = false;
	_DueAsked.clear();
	forgetShapes();
	releaseCharacter();
	_EntryAwaited = false;
	_DragLost = false;
	_GroupTables.clear();
	_GroupRowIds.clear();
	_StaleGroupTables.clear();
	// the Lua state with the scene and the catalog is built again
	_WindowScene = false;
	_ArkEditing = false;
	_EditGroupName.clear();
	_Teleported = false;
	_TeleportWheelDrop = false;
	_TeleportHold = 0;
	_Conflicts.clear();
	_CatalogStaff = _CatalogAnyIsland = _CatalogAnyFile = _CatalogFlagActive = _CatalogFlagGi = _CatalogLinks = false;
	_EditGroupGone = false;
	_ArkBrowsing = false;
	_RefreshBrowsing = false;
	_RequestBrowsing = false;
	_HiddenGroups.clear();
	_HiddenObjects.clear();
	_ClosedHiddenObjects.clear();
	_ClearedDecorChanges.clear();
	_ClearedHiddenObjects.clear();
	_ShownDecorLayers.clear();
	_HiddenWindows.clear();
	_OwnsClick = false;
	// before EntitiesMngr.release, while the scene is there (release.cpp)
	setPlacing("");
	// the toolbar's leaves are built again as 0: collision off, move, world space, the pivot in the middle
	_CollisionMode = false;
	_GizmoMode = Move;
	_LocalSpace = false;
	_PivotMode = _ChosenPivotMode = PivotCenter;
	_Active = false;
}

// ***************************************************************************
// the character's entry: links, builder groups and decor changes of each character
// ***************************************************************************

// the login's application and its StartupHost (login.cpp)
extern std::string ClientApp, LoginHost;

/** Inside one login domain the char id, (user id << 4) + slot, is unique across the domain's shards and kept through a
  * rename and a server move; the application and the login host tell the domains apart. Local mode, a developer
  * connection's fake cookie and a start without the login (FSHost, Local, a config UserId) know no account or no
  * domain: the list stays in memory for the run, under user id 0, so the slot alone tells characters apart.
  */
void CWorldBuilder::getSlotKey(uint8 slot, CCharacterKey &dest)
{
	const NLNET::CLoginCookie &cookie = NetMngr.getLoginCookie();
	dest.MemoryOnly = ClientCfg.Local || !cookie.isValid() || ClientApp.empty() || LoginHost.empty();
	dest.Application = ClientApp;
	dest.LoginHost = LoginHost;
	dest.CharId = ((dest.MemoryOnly ? 0 : cookie.getUserId()) << 4) + slot;
}

/** The slot is the one SELECT_CHAR sent, as a developer build's LoginCharsel can differ from PlayerSelectedSlot. The
  * first connection comes with USER_CHAR, which the builder waits for: a character deleted and recreated in its slot
  * gets another file, also through a save folder that never saw the deletion.
  */
bool CWorldBuilder::getCharacterKey(CCharacterKey &dest) const
{
	if (!_SlotSent)
		return false;
	getSlotKey(_SelectedSlot, dest);
	dest.FirstConnection = CharFirstConnectedTime;
	dest.Name = decorListFileName(dest.Application, dest.LoginHost, dest.CharId, dest.FirstConnection);
	// a character saved before the server kept the time
	if (!dest.FirstConnection)
		nlinfo("WorldBuilder: char id %u has no first connection time", dest.CharId);
	if (dest.MemoryOnly)
		nlinfo("WorldBuilder: no login account or domain, the decor change list stays in memory");
	return true;
}

// once per character: its entry is taken whole, before the decor load and the links' resolve
void CWorldBuilder::takeCharacterEntry()
{
	if (!getCharacterKey(_EntryKey))
	{
		nlwarning("WorldBuilder: no character was selected, its lists are not taken");
		return;
	}
	_EntryTaken = true;
	std::map<std::string, CCharacterEntry>::iterator it = _CharacterEntries.find(_EntryKey.Name);
	if (it != _CharacterEntries.end())
	{
		CCharacterEntry &entry = it->second;
		_Links.insert(entry.Links.begin(), entry.Links.end());
		_Pivots.insert(entry.Pivots.begin(), entry.Pivots.end());
		_DecorChanges.insert(entry.DecorChanges.begin(), entry.DecorChanges.end());
		_DecorLoaded = entry.DecorLoaded;
		_SaveSnapshots.insert(entry.SaveSnapshots.begin(), entry.SaveSnapshots.end());
		_MergeRebases.insert(entry.MergeRebases.begin(), entry.MergeRebases.end());
		_GroupList = entry.GroupList;
		_GroupListKept = entry.GroupListKept;
		_GroupListFailed = entry.GroupListFailed;
		_CharacterEntries.erase(it);
	}
	else
	{
		loadGroups();
	}
	// in memory only the list in memory is the whole list
	if (_EntryKey.MemoryOnly)
		_DecorLoaded = true;
}

void CWorldBuilder::storeCharacterEntry()
{
	if (_EntryTaken)
	{
		CCharacterEntry &entry = _CharacterEntries[_EntryKey.Name];
		entry.Key = _EntryKey;
		entry.Links.swap(_Links);
		entry.Pivots.swap(_Pivots);
		entry.DecorChanges.swap(_DecorChanges);
		entry.DecorLoaded = _DecorLoaded;
		entry.SaveSnapshots.swap(_SaveSnapshots);
		entry.MergeRebases.swap(_MergeRebases);
		entry.GroupList = _GroupList;
		entry.GroupListKept = _GroupListKept;
		entry.GroupListFailed = _GroupListFailed;
	}
	_EntryTaken = false;
	_Links.clear();
	_Pivots.clear();
	_DecorChanges.clear();
	_DecorLoaded = false;
	_SaveSnapshots.clear();
	_MergeRebases.clear();
}

void CWorldBuilder::releaseCharacter()
{
	// a merge reply taken in while closed (a team close keeps the save) is applied as its reload would have; the shapes
	// placed and not saved end with the tables that held their placement
	if (!_MergeGroup.empty())
	{
		mergeLinks();
		rebaseGroupPivots(_SceneId, _MergeGroup);
		saveGroups();
	}
	std::set<CObjectId> provisional;
	for (std::map<CObjectId, uint32>::const_iterator it = _ProvisionalShapes.begin(); it != _ProvisionalShapes.end(); ++it)
		provisional.insert(it->first);
	forgetProvisional(provisional);
	// a remap Ark confirmed is used once, by its own character
	endMerge();
	_RestoreMarks.clear();
	_EditTablesDue.clear();
	// a save unanswered loses its reply with the Lua state: as the pivots stay with the character, its poses wait for its
	// group's next table in edit
	for (std::map<std::string, CSaveSnapshot>::iterator it = _SaveSnapshots.begin(); it != _SaveSnapshots.end(); ++it)
		it->second.Dropped = true;
	// no step of the old character reaches the next one's list
	clearSelection();
	_SizeSelection.clear();
	clearHistory();
	_LastFile.clear();
	// what kept the file from being written may be over
	if (_GroupListFailed)
	{
		_GroupList.clear();
		saveGroups();
	}
	storeCharacterEntry();
}

void CWorldBuilder::characterSelected(uint8 slot)
{
	CCharacterKey key;
	getSlotKey(slot, key);
	bool switched = _EntryTaken && key.CharId != _EntryKey.CharId;
	_SelectedSlot = slot;
	_SlotSent = true;
	if (switched)
		switchCharacter();
}

/** A developer build's far TP sent another slot than the character played (LoginCharsel against SelectCharacter):
  * the old character's work goes into its entry as at a reselection, which a far TP otherwise skips, and the new
  * character's entry is taken at its USER_CHAR, which brings its first connection (characterEntered).
  */
void CWorldBuilder::switchCharacter()
{
	nlinfo("WorldBuilder: a far TP sent slot %u, the lists of char id %u are kept for it", (uint)_SelectedSlot, _EntryKey.CharId);
	// Ark's answers to the old character's opening and save could come in the new one's session; its save's end is told
	// while its snapshot is still the builder's
	callWorldBuilderLua("endCharacterSession");
	// both hidden sets are emptied first: restoreDecor keeps a hidden object hidden, and the visibility update would
	// apply the old character's change to a hidden moved object
	THiddenObjects hidden = _HiddenObjects;
	hidden.insert(_ClosedHiddenObjects.begin(), _ClosedHiddenObjects.end());
	_HiddenObjects.clear();
	_ClosedHiddenObjects.clear();
	// the previews go back as Clear takes them back; a same-continent far TP keeps the instances
	for (std::map<std::string, TDecorChanges>::iterator it = _DecorChanges.begin(); it != _DecorChanges.end(); ++it)
	{
		if (it->first == currentContinent())
			applyDecorPreviews(false, it->second);
		else
			_ClearedDecorChanges[it->first].insert(it->second.begin(), it->second.end());
	}
	// the decor of another continent can't be reached now (a scene shape's instance went with the far TP)
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	for (THiddenObjects::const_iterator it = hidden.begin(); it != hidden.end(); ++it)
	{
		if (it->first.Type != Decor)
			continue;
		if (it->second.Continent == currentContinent())
			showHiddenDecor(igs, it->first, it->second);
		else
			_ClearedHiddenObjects[it->second.Continent].insert(*it);
	}
	releaseCharacter();
	// the far TP's unload cancelled the old character's drag, which marks no change of the new one's (update)
	_DragLost = false;
	// the builder may stay open: the other character starts with the fixed decor off
	NLGUI::CDBManager::getInstance()->getDbProp(EditDecorLeaf)->setValue32(0);
	// until the send's USER_CHAR the builder holds no entry: a load before it takes nothing
	_EntryAwaited = true;
}

// USER_CHAR, at the login and after every far TP
void CWorldBuilder::characterEntered()
{
	// the deletions the character list did not confirm before entering the game keep their files
	for (uint i = 0; i < _PendingDeletions.size(); ++i)
		nlwarning("WorldBuilder: the deletion of char id %u ended unconfirmed, its decor change list stays", _PendingDeletions[i].Key.CharId);
	_PendingDeletions.clear();
	if (!_EntryAwaited)
		return;
	_EntryAwaited = false;
	// whatever EditDecor is: Ark's staff edits scene shapes without it
	takeCharacterEntry();
	if (!_EntryTaken)
		return;
	nlinfo("WorldBuilder: char id %u taken at its USER_CHAR", _EntryKey.CharId);
	if (!allows(EditDecor))
		return;
	loadDecorChanges();
	resolveLinks();
	onChange();
	if (!_Active)
		return;
	// as privilegesChanged after its load; a same-continent far TP keeps its igs, so no ig added applies the list
	previewContinentDecor(true);
	updateObjectVisibility(_HiddenObjects);
	_IGAdded = true;
}

void CWorldBuilder::characterDeleteAsked(uint8 slot)
{
	if (!NetMngr.getLoginCookie().isValid())
		return;
	// the deleted character's first connection is not known (the summary has none), so its every file goes
	CPendingDeletion deletion;
	deletion.Slot = slot;
	getSlotKey(slot, deletion.Key);
	_PendingDeletions.push_back(deletion);
}

/** A rename also sends a character list during the selection: a deletion counts as confirmed only by a list that holds
  * its slot empty, as the server empties the slot and keeps empty slots. Inside one domain the user id and the slots
  * belong to one account, so every file of that char id belonged to a character of that slot, all deleted now.
  */
void CWorldBuilder::charactersListed()
{
	for (std::vector<CPendingDeletion>::iterator it = _PendingDeletions.begin(); it != _PendingDeletions.end(); )
	{
		if (it->Slot >= CharacterSummaries.size() || CharacterSummaries[it->Slot].People != EGSPD::CPeople::Unknown)
		{
			++it;
			continue;
		}
		const CCharacterKey &key = it->Key;
		for (std::map<std::string, CCharacterEntry>::iterator entry = _CharacterEntries.begin(); entry != _CharacterEntries.end(); )
		{
			const CCharacterKey &entryKey = entry->second.Key;
			if (entryKey.CharId == key.CharId && entryKey.Application == key.Application && entryKey.LoginHost == key.LoginHost)
				_CharacterEntries.erase(entry++);
			else
				++entry;
		}
		std::vector<std::string> files;
		if (!key.MemoryOnly)
			findDecorListsOfChar(key.Application, key.LoginHost, key.CharId, files);
		for (uint i = 0; i < files.size(); ++i)
		{
			std::string backup;
			if (moveListToBackup(files[i], backup))
				nlinfo("WorldBuilder: the decor change list '%s' of a deleted character is kept as '%s'", files[i].c_str(), backup.c_str());
			else
				nlwarning("WorldBuilder: the decor change list '%s' of a deleted character stays under its key", files[i].c_str());
		}
		it = _PendingDeletions.erase(it);
	}
}

// the objects already stand where a gizmo drag put them: it is kept as an edit, as on button release. The panel is
// drawn again once the drag is over, so it offers what a drag holds back (WorldBuilder:hasUnsavedWork). A click ends the
// drag of a held key at its press: drawn again before its release the panel would lose it, so update() does it.
void CWorldBuilder::stopDrag()
{
	if (_Drag == BrushDrag)
	{
		endStroke(false);
		return;
	}
	bool gizmo = _Drag == GizmoDrag, byKey = _DragKey != KeyCount;
	if (gizmo)
		endDrag();
	cancelDrag();
	if (byKey)
		_RefreshDue = true;
	else if (gizmo)
		onChange();
	runDueResolve();
}

void CWorldBuilder::cancelDrag()
{
	// a held key took no mouse: a release would take a window's click away
	if (_Drag != NoDrag && _DragKey == KeyCount)
		R2::CTool::releaseMouse();
	_DragKey = KeyCount;
	if (_Drag == BrushDrag)
	{
		for (uint i = 0; i < _StrokeGhosts.size(); ++i)
			Scene->deleteInstance(_StrokeGhosts[i]);
		_StrokeGhosts.clear();
		_Stroke.clear();
		_StrokeAway = false;
		// the panel offers again what a drag holds back
		_RefreshDue = true;
	}
	_Drag = NoDrag;
	_DragAxis = -1;
	// a frame back at the original kept RunChange (updateRunChange): the drag's end decides it
	const std::vector<CObjectId> *dragged[2] = { &_Selection, &_DragFollowers };
	std::map<std::string, TDecorChanges>::iterator changes = _DecorChanges.find(_DragContinent);
	for (uint s = 0; s < 2 && changes != _DecorChanges.end(); ++s)
	{
		for (uint i = 0; i < dragged[s]->size(); ++i)
		{
			TDecorChanges::iterator change = changes->second.find((*dragged[s])[i]);
			if (change != changes->second.end())
				updateRunChange(change->second);
		}
	}
	_DragStart.clear();
	_DragStartRead.clear();
	_DragFollowers.clear();
	_DragFollowStart.clear();
	giveCollisionsBack();
	for (std::set<CObjectId>::const_iterator it = _DragFailed.begin(); it != _DragFailed.end(); ++it)
	{
		std::map<CObjectId, CLink>::iterator link = _Links.find(*it);
		if (link != _Links.end())
		{
			link->second.Pending = true;
			_ResolveDue = true;
		}
	}
	_DragFailed.clear();
	_DragLastGood.clear();
	_VertexTargets.clear();
	_VertexGrid.clear();
	_VertexPair = false;
	_VertexJoined = false;
	_CollisionStart.clear();
}

void CWorldBuilder::takeCollisions(const std::vector<CDecorIG> &igs, const std::vector<CObjectId> &ids)
{
	for (uint i = 0; i < ids.size(); ++i)
	{
		CObjectRef object = resolve(igs, ids[i]);
		if (ids[i].Type != Decor || object.Instance.empty())
			continue;
		_MovingCollisions.insert(ids[i]);
		MeshCameraColManager.setInstanceCollision(object.IG, ids[i].Index, false, NULL, false);
		if (getWaterShape(object.Instance))
			++_IGRevision;
	}
}

// Each collision comes back where the builder shows its object now; the object is found again, as an unload or a far
// TP may have replaced its ig meanwhile.
void CWorldBuilder::giveCollisionsBack()
{
	if (_MovingCollisions.empty())
		return;
	std::set<CObjectId> moved;
	moved.swap(_MovingCollisions);
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	for (std::set<CObjectId>::const_iterator it = moved.begin(); it != moved.end(); ++it)
	{
		CObjectRef object = resolve(igs, *it);
		if (object.Instance.empty())
			continue;
		const CDecorChange *change = findDecorChange(*it);
		CMatrix world;
		if (change)
			world = change->Current.getMatrix();
		showDecor(object.IG, *it, !isHidden(*it) && !(change && change->Removed), change ? &world : NULL);
	}
}

bool CWorldBuilder::dragsSceneShapes(const std::string *group) const
{
	if (_Drag != GizmoDrag)
		return false;
	const std::vector<CObjectId> *dragged[2] = { &_Selection, &_DragFollowers };
	for (uint s = 0; s < 2; ++s)
	{
		for (uint i = 0; i < dragged[s]->size(); ++i)
		{
			const CObjectId &id = (*dragged[s])[i];
			if (id.Type == SceneShape && (group == NULL || id.Group == *group))
				return true;
		}
	}
	return false;
}

void CWorldBuilder::abortDrag(const std::string &group)
{
	// a collision drag moved no shape, so no linked child is set again either
	if (_CollisionMode)
	{
		for (TCollisionStarts::const_iterator it = _CollisionStart.begin(); it != _CollisionStart.end(); ++it)
		{
			if (it->first.Group != group)
				setCollision(it->first, it->second.second);
		}
		_Sized = _DragSized;
		cancelDrag();
		return;
	}
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	addDragFailures(igs);
	// every object is set from its own start, so none follows a parent
	std::vector<CObjectId> moved = _Selection;
	moved.insert(moved.end(), _DragFollowers.begin(), _DragFollowers.end());
	TLinkChildren children;
	getLinkChildren(children);
	for (uint i = 0; i < moved.size(); ++i)
	{
		const CTransform &start = i < _Selection.size() ? _DragStart[i] : _DragFollowStart[i - _Selection.size()];
		if ((i < _Selection.size() && !_DragStartRead[i]) || (moved[i].Type == SceneShape && moved[i].Group == group))
			continue;
		if (setTransformWithChildren(igs, children, moved[i], start, moved, true) || moved[i].Type != Decor)
		{
			_DragFailed.erase(moved[i]);
			continue;
		}
		// not loaded now: the start goes into its change, which the preview shows once the object is writable; the
		// list is read without EditDecor too (findDecorChange answers none then)
		std::map<std::string, TDecorChanges>::iterator changes = _DecorChanges.find(_DragContinent);
		if (changes == _DecorChanges.end())
			continue;
		TDecorChanges::iterator change = changes->second.find(moved[i]);
		if (change == changes->second.end())
			continue;
		change->second.Current = start;
		updateRunChange(change->second);
		_DragFailed.erase(moved[i]);
	}
	_Sized = _DragSized;
	cancelDrag();
}

bool CWorldBuilder::movesPivotOnly() const
{
	return _MovePivot && !(_PivotMode == PivotCustom && _HasCustomPivot) && _Selection.size() == 1 && _Selection[0].Type == Pivot;
}

// ***************************************************************************
// scene editor shapes
// ***************************************************************************

// corner c of the unit box, one bit per axis
static CVector boxCorner(uint c)
{
	return CVector(c & 1 ? 1.f : -1.f, c & 2 ? 1.f : -1.f, c & 4 ? 1.f : -1.f);
}

// the world box around an oriented box mapped from the unit cube
static void getBoxBounds(const CMatrix &box, CAABBox &bounds)
{
	bounds.setCenter(box * boxCorner(0));
	bounds.setHalfSize(CVector::Null);
	for (uint c = 1; c < 8; ++c)
		bounds.extend(box * boxCorner(c));
}

static bool isEffect(const UInstance &instance)
{
	UParticleSystemInstance effect;
	effect.cast(instance);
	return !effect.empty();
}

/** The world box of an object to set it down with. An effect stands on its pivot, which placing puts on the ground: its
  * box also holds what its particles do below that, and may change while it plays.
  */
static void getStandingBounds(const UInstance &instance, const CMatrix &box, float pivotZ, CAABBox &bounds)
{
	getBoxBounds(box, bounds);
	if (!isEffect(instance))
		return;
	CVector low = bounds.getMin(), high = bounds.getMax();
	low.z = pivotZ;
	high.z = std::max(high.z, pivotZ);
	bounds.setMinMax(low, high);
}

/** Group and db_id come from the SceneEditor tables (sceneedit.lua), not from calls placed in its functions,
  * which the Ark page may replace. Only the shapes of a group in edit can be edited.
  */
bool CWorldBuilder::readSceneEditor()
{
	CLuaState *lua = CLuaManager::getInstance().getLuaState();
	if (!lua)
	{
		forgetShapes();
		return false;
	}
	CLuaStackRestorer restorer(lua, lua->getTop());
	CLuaObject sceneEditor = getLuaGlobal(*lua, "SceneEditor");
	if (!sceneEditor.isTable())
	{
		forgetShapes();
		return false;
	}
	CLuaObject groups = sceneEditor["Groups"];
	CLuaObject shapes = sceneEditor["Shapes"];
	if (!groups.isTable() || !shapes.isTable())
	{
		forgetShapes();
		return false;
	}
	// set by the Ark page (SceneEditor:init), none on the local shard
	std::string sceneId = sceneEditor["sceneId"].isNil() ? std::string() : sceneEditor["sceneId"].toString();
	_WindowScene = isWindowScene(sceneEditor);
	CLuaObject worldBuilder = getLuaGlobal(*lua, "WorldBuilder");
	// kept by the palette (WorldBuilder:onShapeCatalog); without a reply every right is false
	CLuaObject catalog = worldBuilder["catalog"];
	bool hasCatalog = catalog.isTable();
	// staff are no players (isPlayer), and the guild picker goes by anyIsland: a change of either redraws the panel
	bool staff = hasCatalog && catalog["staff"].toBoolean();
	bool anyIsland = hasCatalog && catalog["canAnyIsland"].toBoolean();
	bool rightsChanged = staff != _CatalogStaff || anyIsland != _CatalogAnyIsland;
	_CatalogStaff = staff;
	_CatalogAnyIsland = anyIsland;
	// the other rights are the account's; anyFile is the scene's, and the catalog stays until the next scene's arrives
	_CatalogAnyFile = hasCatalog && catalog["anyFile"].toBoolean() && catalog["sceneId"].toNumber() == sceneEditor["sceneId"].toNumber();
	_CatalogFlagActive = hasCatalog && catalog["canFlagActive"].toBoolean();
	_CatalogFlagGi = hasCatalog && catalog["canFlagGi"].toBoolean();
	_CatalogLinks = hasCatalog && catalog["canLinks"].toBoolean();
	_EditGroupGone = !worldBuilder["editGroupGone"].isNil();
	// a player edits the one group a save posts (LastEditedGroup): with a second group in edit the save would post
	// its shapes under that name too
	bool player = isPlayer();
	// every change of Groups and Shapes raises the version (SceneEditor:changed); another script that removes the
	// instances shows in their stamps
	uint32 version = sceneEditor["Version"].isNumber() ? (uint32)sceneEditor["Version"].toInteger() : 0;
	if (_ShapesRead && version == _ShapesVersion && sceneId == _SceneId && player == _ShapesPlayer && !shapesReplaced())
		return rightsChanged;
	// an unload (clearShapes) changes no table: with no group in edit nothing else would refresh the panel's hint
	bool unloaded = !_ShapesRead && !_StaleGroupTables.empty();
	_ShapesRead = true;
	_ShapesVersion = version;
	_ShapesPlayer = player;
	// a hidden scene layer is a group of the scene it was hidden in: another scene's group of that name is shown
	if (sceneId != _SceneId)
	{
		for (std::set<TLayer>::iterator it = _HiddenGroups.begin(); it != _HiddenGroups.end(); )
		{
			if (it->first == SceneShape)
				_HiddenGroups.erase(it++);
			else
				++it;
		}
	}
	// the toolbar leaves out the keys a player's scene leaves to the game while nothing is selected (handleEvent)
	NLGUI::CDBManager::getInstance()->getDbProp("UI:TEMP:WORLD_BUILDER:PLAYER_SCENE")->setValue32(player ? 1 : 0);

	std::map<uint32, CObjectId> oldShapeIds;
	oldShapeIds.swap(_ShapeIds);
	std::map<uint32, uint32> oldShapeStamps;
	oldShapeStamps.swap(_ShapeStamps);
	std::set<CObjectId> oldMissingShapes;
	oldMissingShapes.swap(_MissingShapes);
	_MergeBlocked = false;
	_ShapeIdx.clear();
	_LoadedGroups.clear();
	std::set<CObjectId> oldNewShapes;
	oldNewShapes.swap(_NewShapes);
	std::string lastEdited = sceneEditor["LastEditedGroup"].isString() ? sceneEditor["LastEditedGroup"].toString() : std::string();
	uint editCount = 0;
	bool lastInEdit = false;

	std::map<std::string, uint32> tables, rowIds;
	// whether Ark's edit load of the table checked the edits against the save's base (WorldBuilder:onGroupRevs); a
	// table without the field was not reported
	std::map<std::string, bool> editsChecked;
	// the placements this client made, by the table that holds them (WorldBuilder:createNewShape), of shown groups too
	std::map<CObjectId, uint32> provisional;
	std::set<std::string> inEdit;
	ENUM_LUA_TABLE(groups, it)
	{
		std::string name = it.nextKey().toString();
		CLuaObject group = it.nextValue();
		if (!group.isTable())
			continue;
		// the load number of SceneEditor:addGroup
		CLuaObject props = group["props"];
		uint32 load = props.isTable() && props["load"].isNumber() ? (uint32)props["load"].toInteger() : 0;
		tables[name] = load;
		// the row of a shown group too: its links resolve once it is in edit
		if (props.isTable() && props["groupId"].isNumber())
			rowIds[name] = (uint32)props["groupId"].toInteger();
		if (props.isTable() && props["editsChecked"].isBoolean())
			editsChecked[name] = props["editsChecked"].toBoolean();
		if (props.isTable() && props["newPoses"].isTable())
		{
			CLuaObject newPoses = props["newPoses"];
			ENUM_LUA_TABLE(newPoses, poseIt)
			{
				if (!poseIt.nextKey().isNumber())
					continue;
				provisional[sceneShapeId(sceneId, name, (uint32)poseIt.nextKey().toInteger())] = load;
			}
		}
		if (!props.isTable() || !props["edit"].toBoolean())
			continue;
		inEdit.insert(name);
		++editCount;
		lastInEdit = lastInEdit || name == lastEdited;
		if (player && name != lastEdited)
			continue;
		_LoadedGroups.insert(name);
		bool stale = _StaleGroupTables.count(load) != 0;
		// rows whose instance another interface removed and whose runtime id a new shape took (SceneEditor:keepLostShape)
		CLuaObject lost = props["lost"];
		if (lost.isTable())
		{
			ENUM_LUA_TABLE(lost, lostIt)
			{
				_MissingShapes.insert(sceneShapeId(sceneId, name, (uint32)lostIt.nextValue().toInteger()));
				_MergeBlocked = true;
			}
		}
		// rows of the load that got no shape (SceneEditor:rowSkipped): Ark stores them still, as a failed load
		CLuaObject skipped = props["skipped"];
		if (skipped.isTable())
		{
			ENUM_LUA_TABLE(skipped, skippedIt)
				_MissingShapes.insert(sceneShapeId(sceneId, name, (uint32)skippedIt.nextKey().toInteger()));
		}
		bool layerHidden = isGroupHidden(SceneShape, name);
		ENUM_LUA_TABLE(group, shapeIt)
		{
			if (!shapeIt.nextKey().isNumber())
				continue;
			double idx = shapeIt.nextValue().toNumber();
			CLuaObject shape = shapes[idx];
			if (!shape.isTable() || !shape["db_id"].isNumber())
				continue;
			CObjectId id = sceneShapeId(sceneId, name, (uint32)shape["db_id"].toInteger());
			if (shape["modified"].isString() && shape["modified"].toString() == "added")
				_NewShapes.insert(id);
			// a failed load has a key below 0 (SceneEditor:addFromDb) and no stamp; other scripts remove
			// shapes and take their ids again (RyzhomeBar:spawnItems) while the SceneEditor tables keep them
			uint32 stamp = shape["stamp"].isNumber() ? (uint32)shape["stamp"].toInteger() : 0;
			if (stale || idx < 0 || stamp == 0 || stamp != EntitiesMngr.getInstanceStamp((uint32)idx))
			{
				_MissingShapes.insert(id);
				_MergeBlocked = _MergeBlocked || stale || idx >= 0;
				continue;
			}
			// a shape new to the builder: placed, restored, loaded from the scene file or by Ark
			std::map<uint32, CObjectId>::const_iterator old = oldShapeIds.find((uint32)idx);
			if (old == oldShapeIds.end() || !(old->second == id) || oldShapeStamps[(uint32)idx] != stamp)
			{
				UInstance inst = EntitiesMngr.getInstance((uint32)idx);
				setShapeCluster(inst, inst.getPos());
			}
			// a reload creates the shapes of a hidden layer again, shown, also on the runtime ids they had
			if (layerHidden)
				EntitiesMngr.getInstance((uint32)idx).hide();
			_ShapeIds[(uint32)idx] = id;
			_ShapeStamps[(uint32)idx] = stamp;
			_ShapeIdx[id] = (uint32)idx;
		}
	}
	// a stale table that is gone stays gone
	for (std::set<uint32>::iterator it = _StaleGroupTables.begin(); it != _StaleGroupTables.end(); )
	{
		bool present = false;
		for (std::map<std::string, uint32>::const_iterator t = tables.begin(); t != tables.end() && !present; ++t)
			present = t->second == *it;
		if (present)
			++it;
		else
			_StaleGroupTables.erase(it++);
	}

	// a deleted new shape keeps its links for an undo and is no row of Ark either, until its step leaves the history
	// (forgetDroppedShapes)
	for (std::set<CObjectId>::const_iterator it = oldNewShapes.begin(); it != oldNewShapes.end(); ++it)
	{
		if (it->Scene == sceneId && !_ShapeIdx.count(*it) && inHistory(*it))
			_NewShapes.insert(*it);
	}

	// removeGroup and addGroup replace the group table: the group was reloaded or saved;
	// in another scene the same group name and db_id are other shapes
	bool sceneChanged = sceneId != _SceneId;
	// the read that brings a table's row decides its pivots (decideEditTables)
	bool changed = sceneChanged || tables != _GroupTables || rowIds != _GroupRowIds;
	std::set<std::string> newTables;
	for (std::map<std::string, uint32>::const_iterator it = tables.begin(); it != tables.end(); ++it)
	{
		std::map<std::string, uint32>::const_iterator old = _GroupTables.find(it->first);
		if (sceneChanged || old == _GroupTables.end() || old->second != it->second)
			newTables.insert(it->first);
	}
	// Cancel, Reload and the edit load after a teleport bring the new table and the row of a group added again in one
	// read: the shapes placed in the old one go before dropReplacedLinks takes their children's links with the old row
	std::set<CObjectId> replacedShapes;
	for (std::map<CObjectId, uint32>::const_iterator it = _ProvisionalShapes.begin(); it != _ProvisionalShapes.end() && !sceneChanged; ++it)
	{
		std::map<std::string, uint32>::const_iterator old = _GroupRowIds.find(it->first.Group), now = rowIds.find(it->first.Group);
		if (old != _GroupRowIds.end() && now != rowIds.end() && old->second != now->second)
			replacedShapes.insert(it->first);
	}
	forgetProvisional(replacedShapes);
	// before the merge reload renumbers the links by group name: the shapes of a group added again are others
	if (sceneChanged || rowIds != _GroupRowIds)
		dropReplacedLinks(sceneId, rowIds);
	// a conflict of another scene names rows of that scene's groups
	for (sint i = (sint)_Conflicts.size() - 1; i >= 0 && sceneChanged; --i)
	{
		if (_Conflicts[i].Id.Scene != sceneId)
			_Conflicts.erase(_Conflicts.begin() + i);
	}
	// Every load of a group, with edit or without, and the removal of its table leave its conflicts to the decision of
	// its next edit load (WorldBuilder:onGroupRevs), as the shapes now are not the ones the conflict was made on. The
	// save's own reply into edit keeps the conflicts that survived the save open, as their shapes stand unchanged.
	std::set<std::string> reloaded = newTables;
	for (std::map<std::string, uint32>::const_iterator it = _GroupTables.begin(); it != _GroupTables.end(); ++it)
	{
		std::map<std::string, uint32>::const_iterator now = tables.find(it->first);
		if (sceneChanged || now == tables.end() || now->second != it->second)
			reloaded.insert(it->first);
	}
	bool ownReply = _MergeReply && lastInEdit && lastEdited == _MergeGroup, merging = !_MergeGroup.empty();
	for (std::set<std::string>::const_iterator it = reloaded.begin(); it != reloaded.end(); ++it)
	{
		if (!(ownReply && *it == _MergeGroup))
			waitConflicts(*it);
	}
	for (std::map<std::string, uint32>::const_iterator it = _GroupTables.begin(); it != _GroupTables.end(); ++it)
	{
		std::map<std::string, uint32>::const_iterator now = tables.find(it->first);
		if (!sceneChanged && now != tables.end() && now->second == it->second)
			continue;
		if (!sceneChanged && it->first == _MergeGroup && now != tables.end())
		{
			std::map<std::string, bool>::const_iterator checked = editsChecked.find(it->first);
			std::map<std::string, uint32>::const_iterator row = rowIds.find(it->first);
			mergeReloaded(checked != editsChecked.end() ? &checked->second : NULL, row != rowIds.end() ? row->second : 0);
		}
		else
		{
			groupReloaded(it->first);
		}
	}
	// a shape another script removed while its table stayed takes its edits along, as a reload does
	std::map<std::string, std::set<uint32> > lostShapes;
	for (std::map<uint32, CObjectId>::const_iterator it = oldShapeIds.begin(); it != oldShapeIds.end(); ++it)
	{
		// a table of an older sceneedit.lua keeps every failed load under -1, read as the row of the last one of any
		// group, which may name a row of this group that is still there
		if (_MissingShapes.count(it->second) && !oldMissingShapes.count(it->second) && !_ShapeIdx.count(it->second))
			lostShapes[it->second.Group].insert(it->second.Index);
	}
	// a reload that could not make the shape again (skipped, failed) leaves its conflict to the next edit load; another
	// script's removal ends an open one, a waiting one needs no instance
	for (std::map<std::string, std::set<uint32> >::const_iterator it = lostShapes.begin(); it != lostShapes.end(); ++it)
	{
		lapseEdits(it->first, &it->second);
		if (reloaded.count(it->first))
			waitConflicts(it->first, &it->second);
		dropConflicts(it->first, &it->second, true);
	}
	// after the merge reload has given the hidden shapes their new ids
	if ((!_HiddenObjects.empty() || !_HiddenGroups.empty()) && _ShapeIds != oldShapeIds)
		showLeftShapes(oldShapeIds, oldShapeStamps);
	bool hiddenChanged = !_HiddenObjects.empty() && updateHiddenShapes();
	_GroupTables.swap(tables);
	_GroupRowIds.swap(rowIds);
	_SceneId = sceneId;
	// a placement whose table is gone (a reload, Ark's reset, Hide, another scene) or whose record went: without its save's
	// reply the client cannot tell its shape from another writer's row that gets its db_id, so the links end here. After
	// the swaps, as the children put on their pivot take the rows loaded now (linkTo).
	std::set<CObjectId> goneShapes;
	for (std::map<CObjectId, uint32>::const_iterator it = _ProvisionalShapes.begin(); it != _ProvisionalShapes.end(); ++it)
	{
		std::map<std::string, uint32>::const_iterator table = _GroupTables.find(it->first.Group);
		if (it->first.Scene != _SceneId || table == _GroupTables.end() || table->second != it->second || !provisional.count(it->first))
			goneShapes.insert(it->first);
	}
	forgetProvisional(goneShapes);
	for (std::map<CObjectId, uint32>::const_iterator it = provisional.begin(); it != provisional.end(); ++it)
		_ProvisionalShapes[it->first] = it->second;
	// a table in edit decides its pivots once its row is read (onGroupRevs), which may come in a later read
	if (sceneChanged)
		_EditTablesDue.clear();
	for (std::set<std::string>::iterator it = _EditTablesDue.begin(); it != _EditTablesDue.end(); )
	{
		if (inEdit.count(*it))
			++it;
		else
			_EditTablesDue.erase(it++);
	}
	for (std::set<std::string>::const_iterator it = newTables.begin(); it != newTables.end(); ++it)
	{
		if (_MergeRebases.erase(std::make_pair(_SceneId, *it)))
			rebaseGroupPivots(_SceneId, *it);
		if (inEdit.count(*it))
			_EditTablesDue.insert(*it);
	}
	std::set<std::string> asked;
	decideEditTables(asked);
	std::string oldEditGroup = _EditGroupName;
	bool wasArkEditing = _ArkEditing;
	_EditGroupName = player && lastInEdit ? lastEdited : std::string();
	_ArkEditing = !_EditGroupName.empty() && editCount == 1 && !isGroupStale(_EditGroupName);
	// editsLapsed unselects the scene shapes of the group in edit before; a pivot of it would hold every edit of the
	// selection (allowsSelectionEdit)
	if (player && (_EditGroupName != oldEditGroup || _ArkEditing != wasArkEditing))
	{
		for (sint i = (sint)_Selection.size() - 1; i >= 0; --i)
		{
			if (!isInEditGroup(_Selection[i]))
				unselect(i);
		}
	}
	// Save, Cancel and Reload load the group again; Hide and Leave scene leave none in edit
	if (_TeleportHold && (_EditGroupName.empty() || _GroupTables[_EditGroupName] != _TeleportHold))
	{
		_TeleportHold = 0;
		changed = true;
	}
	// Ark may add the shapes after their group table
	bool shapesChanged = _ShapeIds != oldShapeIds || _MissingShapes != oldMissingShapes;
	if (((changed || shapesChanged) && !_Links.empty()) || _ResolveDue)
		resolveLinks(&asked);
	// also while closed, where no onChange follows
	if (merging && _MergeGroup.empty())
		saveGroups();
	// a deleted, undone or canceled group and one of the scene left leave nothing to show or to move
	for (sint i = (sint)_Selection.size() - 1; i >= 0; --i)
	{
		std::vector<CDecorIG> igs;
		if (_Selection[i].Type == Pivot)
			getDecorIGs(igs);
		if (_Selection[i].Type == Pivot && (isOfOtherScene(_Selection[i]) || isEmptied(igs, _Selection[i])))
		{
			unselect(i);
			changed = true;
		}
	}
	return changed || shapesChanged || hiddenChanged || rightsChanged || unloaded;
}

/** A hidden scene shape matches while it is the same shape at the place it was last seen at or where Ark loaded it, as
  * links do (resolveLinks). It is checked on every read: a reload, another script taking its runtime id
  * (RyzhomeBar:spawnItems) or a db_id given again after a delete bring another or a new instance.
  */
bool CWorldBuilder::matchesHidden(UInstance inst, const CHiddenObject &hidden)
{
	return isLinkedEnd(inst, inst.getPos(), hidden.Shape, hidden.Pos, hidden.LoadedPos);
}

/** A group that leaves edit keeps its instances, which the builder no longer reaches to show them; an instance read
  * under another id (a scene id or db_id set in place) is shown unless that id is hidden.
  */
void CWorldBuilder::showLeftShapes(const std::map<uint32, CObjectId> &oldShapeIds, const std::map<uint32, uint32> &oldShapeStamps)
{
	for (std::map<uint32, CObjectId>::const_iterator old = oldShapeIds.begin(); old != oldShapeIds.end(); ++old)
	{
		if (_ShapeIdx.count(old->second))
			continue;
		THiddenObjects::const_iterator hidden = _HiddenObjects.find(old->second);
		if (hidden == _HiddenObjects.end() && !isGroupHidden(old->second.Type, old->second.Group))
			continue;
		std::map<uint32, CObjectId>::const_iterator now = _ShapeIds.find(old->first);
		UInstance inst = EntitiesMngr.getInstance(old->first);
		// another script may have taken the runtime id (RyzhomeBar:spawnItems)
		if (EntitiesMngr.getInstanceStamp(old->first) != oldShapeStamps.find(old->first)->second ||
			(hidden != _HiddenObjects.end() && !matchesHidden(inst, hidden->second)) ||
			(now != _ShapeIds.end() && isHidden(now->second)))
			continue;
		inst.show();
	}
}

// true when an entry was dropped
bool CWorldBuilder::updateHiddenShapes()
{
	bool dropped = false;
	for (THiddenObjects::iterator it = _HiddenObjects.begin(); it != _HiddenObjects.end(); )
	{
		const CObjectId &id = it->first;
		std::map<CObjectId, uint32>::const_iterator idx = _ShapeIdx.find(id);
		if (id.Type != SceneShape || idx == _ShapeIdx.end())
		{
			++it;
			continue;
		}
		UInstance inst = EntitiesMngr.getInstance(idx->second);
		if (!matchesHidden(inst, it->second))
		{
			bool layerHidden = isGroupHidden(id.Type, id.Group);
			_HiddenObjects.erase(it++);
			if (!layerHidden)
				inst.show();
			dropped = true;
			continue;
		}
		// a reload shows the new instance, at its loaded place
		inst.hide();
		it->second.Pos = inst.getPos();
		it->second.LoadedPos = getLoadedPos(id, it->second.Pos);
		++it;
	}
	return dropped;
}

static bool isMeant(const CWorldBuilder::CObjectId &id, CWorldBuilder::TObjectType type, const std::string &group, const std::set<uint32> *indexes,
	const CWorldBuilder::CObjectId *only)
{
	return id.Type == type && (group.empty() || id.Group == group) && (!indexes || indexes->count(id.Index)) && (!only || id == *only);
}

// db_ids are given again from the highest one still present (sceneedit.lua addFromDb), so after a reload
// an old undo entry could hit a new shape.
void CWorldBuilder::dropEdits(TObjectType type, const std::string &group, const std::set<uint32> *indexes, const CObjectId *only)
{
	forgetSizeStarts(type, group, indexes, only);
	std::set<std::string> lapsedPivots;
	std::vector<CEdit> *stacks[2] = { &_Undo, &_Redo };
	for (uint s = 0; s < 2; ++s)
	{
		std::vector<CEdit> &stack = *stacks[s];
		// the pivots of the steps erased whole: a move of such a pivot alone lower in the stack would replay its pose
		// across the gap, so it goes too, from a step of other objects as well
		std::set<std::string> erasedPivots;
		// the builder groups put away in those steps: nothing brings them back, so the steps that made or took them go too
		std::set<std::string> lostGroups;
		for (sint i = (sint)stack.size() - 1; i >= 0; --i)
		{
			// the other objects of an edit keep their undo, except in an edit of a builder group that loses scene
			// shapes: its pivot and decor would move without them. A deleted group's members keep theirs, but there is
			// nothing left to take apart.
			CEdit &edit = stack[i];
			const bool grouping = edit.Kind == CEdit::Group || edit.Kind == CEdit::Rename;
			bool taken = grouping && lostGroups.count(edit.Objects[0].Group) != 0, builderGroup = false;
			for (uint k = 0; k < edit.Parents.size() && !taken; ++k)
				taken = isMeant(edit.Parents[k], type, group, indexes, only) || lostGroups.count(edit.Parents[k].Group) != 0;
			for (sint k = (sint)edit.Objects.size() - 1; k >= 0; --k)
			{
				const CObjectId &object = edit.Objects[k];
				builderGroup = builderGroup || object.Type == Pivot;
				bool alone = object.Type == Pivot && ((erasedPivots.count(object.Group) && edit.PivotsAlone.count(object.Group)) || lostGroups.count(object.Group));
				if (!alone && !isMeant(object, type, group, indexes, only))
					continue;
				taken = taken || !alone;
				edit.eraseObject(k);
			}
			if (edit.Objects.empty() || (taken && (grouping || (builderGroup && type != Pivot))))
			{
				for (std::map<std::string, CPivot>::const_iterator it = edit.Pivots.begin(); it != edit.Pivots.end(); ++it)
					lostGroups.insert(it->first);
				for (uint k = 0; k < edit.Objects.size(); ++k)
				{
					if (edit.Objects[k].Type == Pivot)
						erasedPivots.insert(edit.Objects[k].Group);
				}
				lapsedPivots.insert(erasedPivots.begin(), erasedPivots.end());
				forgetKeptGroups(edit);
				stack.erase(stack.begin() + i);
			}
		}
	}
	rebaseEmptied(lapsedPivots);
}

void CWorldBuilder::groupReloaded(const std::string &group)
{
	lapseEdits(group);
	dropConflicts(group, NULL, true);
	instancesReplaced(group);
	// the edits of a saved group that went away, or came back in another scene, take none of the save's ids. Ark stored
	// the save all the same: the links take them, and the pivots their loaded poses at the group's next table
	if (group == _MergeGroup)
	{
		mergeLinks();
		_MergeRebases.insert(std::make_pair(_SceneId, group));
		endMerge();
	}
}

void CWorldBuilder::endMerge()
{
	_MergeGroup.clear();
	_MergeIds.clear();
	_MergeDropped.clear();
	_MergeLapsed.clear();
	_MergeRowId = 0;
	_MergeReply = false;
}

void CWorldBuilder::dropConflicts(const std::string &group, const std::set<uint32> *indexes, bool keepWaiting)
{
	for (sint i = (sint)_Conflicts.size() - 1; i >= 0; --i)
	{
		const CConflict &conflict = _Conflicts[i];
		if (conflict.Id.Group == group && (!indexes || indexes->count(conflict.Id.Index)) && !(keepWaiting && conflict.Waiting))
			_Conflicts.erase(_Conflicts.begin() + i);
	}
}

void CWorldBuilder::waitConflicts(const std::string &group, const std::set<uint32> *indexes)
{
	for (uint i = 0; i < _Conflicts.size(); ++i)
	{
		if (_Conflicts[i].Id.Group == group && (!indexes || indexes->count(_Conflicts[i].Id.Index)))
			_Conflicts[i].Waiting = true;
	}
}

void CWorldBuilder::dropSceneConflicts(const std::string &scene, const std::string *group)
{
	for (sint i = (sint)_Conflicts.size() - 1; i >= 0; --i)
	{
		if (_Conflicts[i].Id.Scene == scene && (!group || _Conflicts[i].Id.Group == *group))
			_Conflicts.erase(_Conflicts.begin() + i);
	}
}

// Ark's opening may load a group straight into edit in the same answer, before any read, where mergeReloaded would
// keep the steps made in the session before: they end here, while the remap of the save's ids stays for that read
void CWorldBuilder::sceneOpened()
{
	_Conflicts.clear();
	if (!_MergeGroup.empty())
	{
		lapseEdits(_MergeGroup);
		runDueResolve();
	}
	_MergeRowId = 0;
}

/** A waiting conflict opens at an edit load of the revision and row it was made against, storing its row's fingerprint,
  * or at one whose row still has that fingerprint, as another writer changed only other rows; one whose row the load
  * skipped keeps waiting. Ark keeps the row of a removal that conflicts, so a removal needs its shape too, for Keep mine
  * and its undo. A group deleted and added again with the same content has the same revision: the row tells it.
  */
bool CWorldBuilder::decideConflicts(const std::string &group, const std::string &rev, uint32 rowId,
	const std::map<uint32, std::string> &loaded, const std::map<uint32, std::string> &skipped)
{
	bool lapsed = false;
	for (sint i = (sint)_Conflicts.size() - 1; i >= 0; --i)
	{
		CConflict &conflict = _Conflicts[i];
		if (!conflict.Waiting || conflict.Id.Group != group || conflict.Id.Scene != _SceneId)
			continue;
		std::map<uint32, std::string>::const_iterator fp = loaded.find(conflict.Id.Index);
		std::map<uint32, std::string>::const_iterator skippedFp = skipped.find(conflict.Id.Index);
		bool unchanged = conflict.RowId == rowId && conflict.Rev == rev;
		if (!unchanged && conflict.RowId == rowId && skippedFp != skipped.end())
			continue;
		if (!unchanged && conflict.RowId == rowId && !conflict.Fingerprint.empty() && fp != loaded.end() && fp->second == conflict.Fingerprint)
		{
			conflict.Rev = rev;
			unchanged = true;
		}
		if (!unchanged)
		{
			_Conflicts.erase(_Conflicts.begin() + i);
			lapsed = true;
			continue;
		}
		if (fp != loaded.end())
			conflict.Fingerprint = fp->second;
		else if (skippedFp != skipped.end() && !skippedFp->second.empty())
			conflict.Fingerprint = skippedFp->second;
		CTransform now;
		conflict.Waiting = !getTransform(conflict.Id, now);
	}
	return lapsed;
}

void CWorldBuilder::instancesReplaced(const std::string &group)
{
	for (TCollisionStarts::iterator it = _CollisionStart.begin(); it != _CollisionStart.end(); )
	{
		if (it->first.Type == SceneShape && it->first.Group == group)
			_CollisionStart.erase(it++);
		else
			++it;
	}
	for (std::map<CObjectId, CLink>::iterator it = _Links.begin(); it != _Links.end(); ++it)
	{
		if ((it->first.Type == SceneShape && it->first.Group == group) || (it->second.Parent.Type == SceneShape && it->second.Parent.Group == group))
			it->second.Reloaded = true;
	}
}

// Keep mine of an older save would put the player's version on a row someone else wrote since
void CWorldBuilder::editsLapsed(const std::string &group, const std::set<uint32> *indexes)
{
	lapseEdits(group, indexes);
	// a drag it aborts may leave a resolve due, and no read runs here to do it
	runDueResolve();
	dropConflicts(group, indexes);
}

void CWorldBuilder::lapseEdits(const std::string &group, const std::set<uint32> *indexes)
{
	dropEdits(SceneShape, group, indexes);
	// readSceneEditor has given the group's ids to the new shapes already, so an edit of the drag would hold them
	if (!indexes && dragsSceneShapes(&group))
		abortDrag(group);
	for (sint i = (sint)_Selection.size() - 1; i >= 0; --i)
	{
		if (_Selection[i].Type == SceneShape && _Selection[i].Group == group && (!indexes || indexes->count(_Selection[i].Index)))
		{
			CObjectId lost = _Selection[i];
			unselect(i);
			forgetDragObject(lost);
		}
	}
	for (sint i = (sint)_DragFollowers.size() - 1; indexes && i >= 0; --i)
	{
		// a copy: forgetDragObject takes it out of the list
		const CObjectId lost = _DragFollowers[i];
		if (lost.Type == SceneShape && lost.Group == group && indexes->count(lost.Index))
			forgetDragObject(lost);
	}
}

void CWorldBuilder::saveMerged(const std::string &group, const std::map<uint32, uint32> &ids, const std::set<uint32> &conflicts,
	const std::set<uint32> &gone, const std::set<uint32> &deleted, const std::set<uint32> &unposted,
	const std::map<uint32, CShapeState> &states, const std::string &rev, uint32 rowId, const std::string &saveId)
{
	// Lua asks first (WorldBuilder:ownsSave); a save another character posted must not renumber this one's links
	if (!ownsSave(saveId))
	{
		nlwarning("WorldBuilder: save %s merged without a live snapshot, not applied", saveId.c_str());
		return;
	}
	_MergeGroup = group;
	_MergeIds = ids;
	_MergeRowId = rowId;
	_MergeReply = true;
	// a db_id Ark gives a new shape is none of the shapes loaded: what still refers to it is a shape removed since,
	// by this save, by another editor or before it was ever posted
	// a removal Ark refused as a conflict keeps its row, links and hidden entry: its edits lapse as the other conflicts'
	_MergeDropped.clear();
	for (std::set<uint32>::const_iterator it = deleted.begin(); it != deleted.end(); ++it)
	{
		if (!conflicts.count(*it))
			_MergeDropped.insert(*it);
	}
	_MergeDropped.insert(unposted.begin(), unposted.end());
	for (std::map<uint32, uint32>::const_iterator it = ids.begin(); it != ids.end(); ++it)
	{
		if (!ids.count(it->second))
			_MergeDropped.insert(it->second);
	}
	_MergeLapsed = conflicts;
	_MergeLapsed.insert(gone.begin(), gone.end());
	// a conflict not answered yet stays; one of a shape this reply names again, or whose db_id is gone or given to
	// a new shape, goes, and so does one whose row this save posted and Ark stored without a conflict: Ark's ids name
	// new shapes only, so the rows posted tell it
	for (sint i = (sint)_Conflicts.size() - 1; i >= 0; --i)
	{
		const CObjectId &id = _Conflicts[i].Id;
		if (id.Group == group && id.Scene == _SceneId && (_MergeLapsed.count(id.Index) || _MergeDropped.count(id.Index) ||
			states.count(id.Index) || deleted.count(id.Index)))
			_Conflicts.erase(_Conflicts.begin() + i);
	}
	// the player's version is the one posted, as the save took it at the click: the place may have been unloaded since,
	// and edits wait for the reply. A removal is the one posted. A new conflict waits: this reply's edit load, which
	// comes after it, opens it while Ark's group is still the one stored (decideConflicts).
	for (std::set<uint32>::const_iterator it = conflicts.begin(); it != conflicts.end(); ++it)
	{
		CConflict conflict;
		conflict.Id = sceneShapeId(_SceneId, group, *it);
		conflict.Removed = deleted.count(*it) != 0;
		std::map<uint32, CShapeState>::const_iterator state = states.find(*it);
		if (!conflict.Removed && state != states.end())
		{
			conflict.Transform.Pos = state->second.Pos;
			conflict.Transform.Rot = fromEulerZXY(state->second.Rot);
			conflict.Transform.Scale = state->second.Scale;
			conflict.Collision = state->second.Collision;
		}
		else if (conflict.Removed || getTransform(conflict.Id, conflict.Transform))
		{
			conflict.Collision = getCollision(conflict.Id);
		}
		else
		{
			continue;
		}
		conflict.Rev = rev;
		conflict.RowId = rowId;
		conflict.Waiting = true;
		_Conflicts.push_back(conflict);
	}
}

CWorldBuilder::CObjectId CWorldBuilder::mergedId(const CObjectId &id) const
{
	if (id.Type != SceneShape || id.Group != _MergeGroup || id.Scene != _SceneId)
		return id;
	std::map<uint32, uint32>::const_iterator it = _MergeIds.find(id.Index);
	if (it == _MergeIds.end())
		return id;
	CObjectId merged = id;
	merged.Index = it->second;
	return merged;
}

/** Ark stored the save and loaded the group again: its shapes are the ones edited, the new ones under Ark's db_ids, so
  * the selection, the undo and the links stay. Only the edits of the shapes Ark kept its own version of, or that are
  * gone, lapse, and before the ids are rewritten those of the shapes removed, whose db_ids a shape placed here may have
  * taken while Ark gives none twice. Ark's reply may be seen while the group is removed and before it is loaded, so
  * nothing here depends on the shapes being loaded. A reload Ark's group no longer matches the save's base in (a later
  * load after a receipt without reload, or one whose edits Lua could not check against that base) takes the group's
  * steps, never its conflicts: an undo would put an old state over another writer's.
  */
void CWorldBuilder::mergeReloaded(const bool *checked, uint32 rowId)
{
	if (checked && _MergeRowId && (rowId != _MergeRowId || !*checked))
		lapseEdits(_MergeGroup);
	lapseEdits(_MergeGroup, &_MergeDropped);
	std::map<CObjectId, CObjectId> merged;
	for (std::map<uint32, uint32>::const_iterator it = _MergeIds.begin(); it != _MergeIds.end(); ++it)
		merged[sceneShapeId(_SceneId, _MergeGroup, it->first)] = sceneShapeId(_SceneId, _MergeGroup, it->second);
	replaceIds(merged);
	mergeLinks();
	// the members stand where the save put them
	rebaseGroupPivots(_SceneId, _MergeGroup);
	// as a link, the entry of a shape removed goes: its db_id may name a new shape now; also while closed
	THiddenObjects *hiddenSets[2] = { &_HiddenObjects, &_ClosedHiddenObjects };
	for (uint s = 0; s < 2; ++s)
	{
		THiddenObjects hidden;
		for (THiddenObjects::const_iterator it = hiddenSets[s]->begin(); it != hiddenSets[s]->end(); ++it)
		{
			if (!mergeDropped(it->first))
				hidden[mergedId(it->first)] = it->second;
		}
		hiddenSets[s]->swap(hidden);
	}

	lapseEdits(_MergeGroup, &_MergeLapsed);
	instancesReplaced(_MergeGroup);
	endMerge();
}

/** A link of a shape removed goes: its db_id may name its parent or child now. A child of it stays in its builder group on
  * the pivot, as Unlink missing leaves it, its offset and pending kept, as no transform is read before the ids are
  * rewritten. Every child is judged from the links as they were, so chained ids and nested placements are rewritten once
  * whatever their order.
  */
void CWorldBuilder::mergeLinks()
{
	std::map<CObjectId, CLink> links;
	std::set<std::string> left;
	for (std::map<CObjectId, CLink>::const_iterator it = _Links.begin(); it != _Links.end(); ++it)
	{
		CObjectId parent = it->second.Parent;
		bool dropped = mergeDropped(it->first);
		if (!dropped && mergeDropped(parent))
		{
			parent = linkRoot(parent);
			dropped = parent.Type != Pivot;
		}
		if (dropped)
		{
			CObjectId root = linkRoot(it->first);
			if (root.Type == Pivot)
				left.insert(root.Group);
			continue;
		}
		CLink &link = links[mergedId(it->first)];
		link = it->second;
		link.Parent = mergedId(parent);
		if (!(parent == it->second.Parent))
		{
			link.ParentShape.clear();
			link.ParentRowId = 0;
		}
	}
	_Links.swap(links);
	for (std::map<CObjectId, uint32>::iterator it = _ProvisionalShapes.begin(); it != _ProvisionalShapes.end(); )
	{
		if (it->first.Scene == _SceneId && it->first.Group == _MergeGroup)
			_ProvisionalShapes.erase(it++);
		else
			++it;
	}
	rebaseEmptied(left);
}

bool CWorldBuilder::mergeDropped(const CObjectId &id) const
{
	return id.Type == SceneShape && id.Group == _MergeGroup && id.Scene == _SceneId && _MergeDropped.count(id.Index) != 0;
}

/** Ark's rows of a group, sent by the reload after a save: a link to a row of the group that Ark no longer stores goes,
  * as someone else removed it. A builder group's member stays, for Unlink missing. The save's new shapes still have the
  * ids mergeReloaded rewrites at the next read.
  */
void CWorldBuilder::rowsStored(const std::string &scene, const std::string &group, const std::set<uint32> &rows, uint32 upTo)
{
	// as Ark gives no number twice, a row an earlier save knew and the newest rows lack is gone as well
	bool unlinked = false;
	for (std::map<CObjectId, CLink>::iterator it = _Links.begin(); it != _Links.end(); )
	{
		if (linkRowGone(scene, group, rows, upTo, it->first, it->second))
		{
			_Links.erase(it++);
			unlinked = true;
		}
		else
		{
			++it;
		}
	}
	if (unlinked)
		onChange();
}

/** Taken when the save is assembled, as its reply may never come: the members it changed (posted, beyond the decor
  * change list's tolerances) where the save puts them, and their pivots. A Save again takes none, as the shapes may be
  * gone by then. An empty snapshot still ends like any other, so a dropped save asks the restore check all the same.
  */
void CWorldBuilder::savePosted(const std::string &group, const std::string &saveId, const std::set<uint32> &posted)
{
	if (_SaveSnapshots.count(saveId))
		return;
	std::map<std::string, uint32>::const_iterator row = _GroupRowIds.find(group);
	CSaveSnapshot &snapshot = _SaveSnapshots[saveId];
	snapshot.Row = CGroupRow(_SceneId, group, row != _GroupRowIds.end() ? row->second : 0);
	std::vector<CDecorIG> igs;
	for (std::map<CObjectId, CLink>::const_iterator it = _Links.begin(); it != _Links.end(); ++it)
	{
		const CObjectId &member = it->first;
		CObjectId root = linkRoot(member);
		std::map<std::string, CPivot>::const_iterator pivot = _Pivots.find(root.Group);
		CTransform t, start;
		if (member.Type != SceneShape || member.Scene != _SceneId || member.Group != group || !posted.count(member.Index) ||
			_NewShapes.count(member) || !isLoaded(member) || root.Type != Pivot || pivot == _Pivots.end() ||
			!getTransform(member, t) || !getStartTransform(igs, member, start) || sameTransform(t, start))
			continue;
		CPivotSnapshot &pivotSnapshot = snapshot.Pivots[root.Group];
		pivotSnapshot.Pivot = pivot->second.Transform;
		pivotSnapshot.Members[member] = t;
	}
}

void CWorldBuilder::saveEnded(const std::string &saveId)
{
	std::map<std::string, CSaveSnapshot>::iterator it = _SaveSnapshots.find(saveId);
	if (it == _SaveSnapshots.end() || it->second.Dropped)
	{
		nlinfo("WorldBuilder: save %s ended without a live snapshot", saveId.c_str());
		return;
	}
	_SaveSnapshots.erase(it);
}

// every save takes a snapshot (savePosted), which a far TP to another character takes along into the old one's entry
bool CWorldBuilder::ownsSave(const std::string &saveId) const
{
	std::map<std::string, CSaveSnapshot>::const_iterator it = _SaveSnapshots.find(saveId);
	return it != _SaveSnapshots.end() && !it->second.Dropped;
}

// the save may be stored with its reply lost: its snapshot decides the group's next table in edit
void CWorldBuilder::saveDropped(const std::string &saveId)
{
	std::map<std::string, CSaveSnapshot>::iterator it = _SaveSnapshots.find(saveId);
	if (it == _SaveSnapshots.end() || it->second.Dropped)
	{
		nlinfo("WorldBuilder: save %s dropped without a live snapshot", saveId.c_str());
		return;
	}
	it->second.Dropped = true;
}

// a request's mark: a row not read yet is kept under 0 and found by decideEditTables at the table that brings it
void CWorldBuilder::restoreAsked(const std::string &group, bool asked)
{
	std::map<std::string, uint32>::const_iterator row = _GroupRowIds.find(group);
	CGroupRow key(_SceneId, group, row != _GroupRowIds.end() ? row->second : 0);
	if (asked)
		_RestoreMarks.insert(key);
	else
		_RestoreMarks.erase(key);
}

/** A complete group list of the scene: a snapshot or mark of a group gone or of one added again under another row waits
  * for a table that can no longer come. Those of other scenes wait for their scene's next opening.
  */
void CWorldBuilder::groupsListed(const std::string &scene, const std::map<std::string, uint32> &rowIds)
{
	for (std::map<std::string, CSaveSnapshot>::iterator it = _SaveSnapshots.begin(); it != _SaveSnapshots.end(); )
	{
		std::map<std::string, uint32>::const_iterator row = rowIds.find(it->second.Row.Group);
		if (it->second.Row.Scene == scene && (row == rowIds.end() || row->second != it->second.Row.RowId))
			_SaveSnapshots.erase(it++);
		else
			++it;
	}
	for (std::set<CGroupRow>::iterator it = _RestoreMarks.begin(); it != _RestoreMarks.end(); )
	{
		std::map<std::string, uint32>::const_iterator row = rowIds.find(it->Group);
		if (it->Scene == scene && (row == rowIds.end() || (it->RowId && row->second != it->RowId)))
			_RestoreMarks.erase(it++);
		else
			++it;
	}
}

/** The tables in edit whose row is read decide their pivots: Cancel, Reload or a dropped save asks the restore check;
  * a dropped save's snapshot first gives the pivots the poses its stored members show; any other table takes the
  * pivots where they are, the place a later Cancel returns to. A pivot on another continent can be neither read nor
  * set, so its group waits for its next table there.
  */
void CWorldBuilder::decideEditTables(std::set<std::string> &asked)
{
	std::vector<CDecorIG> igs;
	for (std::set<std::string>::iterator due = _EditTablesDue.begin(); due != _EditTablesDue.end(); )
	{
		const std::string &group = *due;
		std::map<std::string, uint32>::const_iterator row = _GroupRowIds.find(group);
		if (row == _GroupRowIds.end() || !row->second)
		{
			++due;
			continue;
		}
		CGroupRow key(_SceneId, group, row->second), unread(_SceneId, group, 0);
		bool marked = _RestoreMarks.count(key) || _RestoreMarks.count(unread);
		for (std::map<std::string, CSaveSnapshot>::const_iterator it = _SaveSnapshots.begin(); it != _SaveSnapshots.end() && !marked; ++it)
			marked = it->second.Dropped && it->second.Row == key;
		bool elsewhere = false;
		for (std::map<CObjectId, CLink>::const_iterator it = _Links.begin(); it != _Links.end() && marked && !elsewhere; ++it)
		{
			if (it->first.Type != SceneShape || it->first.Scene != _SceneId || it->first.Group != group)
				continue;
			const CObjectId root = linkRoot(it->first);
			std::map<std::string, CPivot>::const_iterator pivot = _Pivots.find(root.Group);
			elsewhere = root.Type == Pivot && pivot != _Pivots.end() && pivot->second.Continent != currentContinent();
		}
		if (elsewhere)
		{
			_EditTablesDue.erase(due++);
			continue;
		}
		bool restore = _RestoreMarks.erase(key) != 0;
		restore = _RestoreMarks.erase(unread) != 0 || restore;
		for (std::map<std::string, CSaveSnapshot>::iterator it = _SaveSnapshots.begin(); it != _SaveSnapshots.end(); )
		{
			if (!it->second.Dropped || !(it->second.Row == key))
			{
				++it;
				continue;
			}
			// Ark stored the save when every snapshotted member that has a start stands where the save put it
			for (std::map<std::string, CPivotSnapshot>::const_iterator pivot = it->second.Pivots.begin(); pivot != it->second.Pivots.end(); ++pivot)
			{
				std::map<std::string, CPivot>::iterator p = _Pivots.find(pivot->first);
				bool known = false, stored = true;
				for (std::map<CObjectId, CTransform>::const_iterator member = pivot->second.Members.begin(); member != pivot->second.Members.end(); ++member)
				{
					CTransform start;
					if (!getStartTransform(igs, member->first, start))
						continue;
					known = true;
					CTransform put = member->second;
					if ((start.Pos - put.Pos).norm() <= StoredPosMatch)
						put.Pos = start.Pos;
					stored = stored && sameTransform(start, put);
				}
				if (p != _Pivots.end() && known && stored)
					p->second.Loaded = pivot->second.Pivot;
			}
			_SaveSnapshots.erase(it++);
			restore = true;
		}
		if (restore)
			asked.insert(group);
		else
			rebaseGroupPivots(_SceneId, group);
		_EditTablesDue.erase(due++);
	}
}

void CWorldBuilder::dropPivotSteps(const std::string &pivot)
{
	forgetSizeStarts(Pivot, pivot, NULL, NULL);
	std::vector<CEdit> *stacks[2] = { &_Undo, &_Redo };
	for (uint s = 0; s < 2; ++s)
	{
		std::vector<CEdit> &stack = *stacks[s];
		for (sint i = (sint)stack.size() - 1; i >= 0; --i)
		{
			CEdit &edit = stack[i];
			if (!edit.PivotsAlone.count(pivot))
				continue;
			std::vector<CObjectId>::iterator object = std::find(edit.Objects.begin(), edit.Objects.end(), pivotId(pivot));
			edit.eraseObject((uint)(object - edit.Objects.begin()));
			if (edit.Objects.empty())
				stack.erase(stack.begin() + i);
		}
	}
}

// no removal can name a pivot once its steps are gone: one left without members takes its pose now
void CWorldBuilder::clearHistory()
{
	std::set<std::string> pivots;
	std::vector<CEdit> *stacks[2] = { &_Undo, &_Redo };
	for (uint s = 0; s < 2; ++s)
	{
		for (uint i = 0; i < stacks[s]->size(); ++i)
		{
			const std::vector<CObjectId> &objects = (*stacks[s])[i].Objects;
			for (uint k = 0; k < objects.size(); ++k)
			{
				if (objects[k].Type == Pivot && !hasMember(objects[k], Decor))
					pivots.insert(objects[k].Group);
			}
			forgetKeptGroups((*stacks[s])[i]);
		}
	}
	rebaseEmptied(pivots);
	_Undo.clear();
	_Redo.clear();
}

bool CWorldBuilder::rowGone(const std::string &scene, const std::string &group, const std::set<uint32> &rows, uint32 upTo, const CObjectId &id) const
{
	if (id.Type != SceneShape || id.Scene != scene || id.Group != group)
		return false;
	uint32 index = mergedId(id).Index;
	return index <= upTo && !rows.count(index);
}

bool CWorldBuilder::linkRowGone(const std::string &scene, const std::string &group, const std::set<uint32> &rows, uint32 upTo,
	const CObjectId &child, const CLink &link) const
{
	return (rowGone(scene, group, rows, upTo, child) || rowGone(scene, group, rows, upTo, link.Parent)) && linkRoot(child).Type != Pivot;
}

/** A new shape took the number of a row removed by someone else, or a shape placed here is gone: the shape that has the
  * number now must not take their links. In a builder group their children stay on the pivot, as Unlink missing leaves
  * them. Every child is judged from the links as they are, before any goes, so in nested removals each child finds its
  * pivot whatever their order, and no link removed comes back through linkToPivot.
  */
void CWorldBuilder::unlinkReplaced(const std::set<CObjectId> &ids, bool identity)
{
	std::vector<CObjectId> unlinked;
	std::vector<std::pair<CObjectId, CObjectId> > onPivot;
	std::set<std::string> left;
	for (std::map<CObjectId, CLink>::const_iterator it = _Links.begin(); it != _Links.end(); ++it)
	{
		bool removed = ids.count(it->first) != 0;
		if (!removed && !ids.count(it->second.Parent))
			continue;
		CObjectId root = linkRoot(it->second.Parent);
		if (root.Type == Pivot)
			left.insert(root.Group);
		if (!removed && root.Type == Pivot)
			onPivot.push_back(std::make_pair(it->first, root));
		else
			unlinked.push_back(it->first);
	}
	for (uint i = 0; i < unlinked.size(); ++i)
		_Links.erase(unlinked[i]);
	for (uint i = 0; i < onPivot.size(); ++i)
		linkToPivot(onPivot[i].second, onPivot[i].first, identity);
	rebaseEmptied(left);
}

void CWorldBuilder::forgetProvisional(const std::set<CObjectId> &ids)
{
	if (ids.empty())
		return;
	for (std::set<CObjectId>::const_iterator it = ids.begin(); it != ids.end(); ++it)
		_ProvisionalShapes.erase(*it);
	unlinkReplaced(ids);
}

void CWorldBuilder::resolveConflict(uint index, bool keep)
{
	// Keep mine waits while the player's version cannot be put back, as during a hold
	if (index >= _Conflicts.size())
		return;
	// a waiting conflict is not proven against Ark's group as it stands now (decideConflicts)
	if (keep && (_Conflicts[index].Waiting || !canChange() || !allows(EditScene) || !isInEditGroup(_Conflicts[index].Id)))
		return;
	CTransform now;
	// someone else may have removed the shape since, or its place is not loaded: the player's version has no shape to
	// go on, Take theirs still closes the conflict
	bool loaded = getTransform(_Conflicts[index].Id, now);
	if (keep && !loaded)
	{
		displayMessage("uiWbConflictNotLoaded");
		return;
	}
	CConflict conflict = _Conflicts[index];
	_Conflicts.erase(_Conflicts.begin() + index);
	// A removal is posted again on Ark's version, as is the pose; Take theirs is the same step the other way round,
	// already done, so its undo puts the player's version back.
	if (loaded)
	{
		CEdit edit;
		if (conflict.Removed)
		{
			edit.Kind = keep ? CEdit::Remove : CEdit::Add;
			edit.addRecord(conflict.Id);
		}
		else
		{
			CCollision collision = getCollision(conflict.Id);
			edit.Kind = CEdit::Transform;
			edit.Objects.push_back(conflict.Id);
			edit.Before.push_back(keep ? now : conflict.Transform);
			edit.After.push_back(keep ? conflict.Transform : now);
			edit.ColBefore.push_back(keep ? collision : conflict.Collision);
			edit.ColAfter.push_back(keep ? conflict.Collision : collision);
		}
		if (keep)
			applyEdit(edit, false);
		// a removal removeShape could not write a record for leaves the shape: the conflict stays to be answered again
		if (keep && conflict.Removed && edit.Records[0].empty())
			_Conflicts.insert(_Conflicts.begin() + std::min<size_t>(index, _Conflicts.size()), conflict);
		else
			pushEdit(edit);
	}
	onChange();
}

void CWorldBuilder::unselect(uint i)
{
	CObjectId id = _Selection[i];
	_Selection.erase(_Selection.begin() + i);
	// a drag goes on with the other objects; one taken out during a gizmo drag (a right lost) stays in its step as a
	// failed follower, which endDrag keeps and abortDrag puts back
	if (i < _DragStart.size())
	{
		if (_Drag == GizmoDrag && _DragStartRead[i] && std::find(_DragFollowers.begin(), _DragFollowers.end(), id) == _DragFollowers.end())
		{
			_DragFollowers.push_back(id);
			_DragFollowStart.push_back(_DragStart[i]);
			_DragFailed.insert(id);
		}
		_DragStart.erase(_DragStart.begin() + i);
		_DragStartRead.erase(_DragStartRead.begin() + i);
	}
	// the custom pivot goes with the last object taken out
	if (_Selection.empty())
		clearSelection();
}

bool CWorldBuilder::unselect(const CObjectId &id)
{
	std::vector<CObjectId>::iterator it = std::find(_Selection.begin(), _Selection.end(), id);
	if (it == _Selection.end())
		return false;
	unselect((uint)(it - _Selection.begin()));
	return true;
}

void CWorldBuilder::forgetDragObject(const CObjectId &id)
{
	std::vector<CObjectId>::iterator follower = std::find(_DragFollowers.begin(), _DragFollowers.end(), id);
	if (follower != _DragFollowers.end())
	{
		_DragFollowStart.erase(_DragFollowStart.begin() + (follower - _DragFollowers.begin()));
		_DragFollowers.erase(follower);
	}
	_DragFailed.erase(id);
	_DragLastGood.erase(id);
}

// as a rights loss removes selected decor and its drag start with no mouse frame, the end of a drag looks again
void CWorldBuilder::addDragFailures(const std::vector<CDecorIG> &igs)
{
	for (uint i = 0; i < _DragFollowers.size(); ++i)
	{
		if (!canTransform(igs, _DragFollowers[i]))
			_DragFailed.insert(_DragFollowers[i]);
	}
}

// 0 for an end that is no scene shape of the scene or whose group's row is not known
static uint32 groupRowId(const std::map<std::string, uint32> &rowIds, const std::string &scene, const CWorldBuilder::CObjectId &id)
{
	if (id.Type != CWorldBuilder::SceneShape || id.Scene != scene)
		return 0;
	std::map<std::string, uint32>::const_iterator it = rowIds.find(id.Group);
	return it != rowIds.end() ? it->second : 0;
}

bool CWorldBuilder::storedRowMoved(const CObjectId &id, UInstance instance, const std::string &shape, uint32 rowId) const
{
	return id.Type == SceneShape && (shape.empty() || instance.getShapeName() == shape) && rowId != 0 &&
		rowId == groupRowId(_GroupRowIds, _SceneId, id) && !_NewShapes.count(id);
}

// A member is judged by its own start, so one linked after the pivot moved does not hold the restore back; one without
// a start (not loaded) is not known and left out. The walk goes through decor and unloaded parents.
bool CWorldBuilder::membersAtPivot(const std::vector<CDecorIG> &igs, const CObjectId &pivot, const std::set<std::string> &asked, bool &asks) const
{
	asks = false;
	bool atStart = true;
	for (std::map<CObjectId, CLink>::const_iterator it = _Links.begin(); it != _Links.end(); ++it)
	{
		CTransform t, start;
		if (it->first.Type != SceneShape || _NewShapes.count(it->first) || !(linkRoot(it->first) == pivot) ||
			!getTransform(resolve(igs, it->first), t) || !getStartTransform(igs, it->first, start))
			continue;
		bool at = sameTransform(t, start);
		asks = asks || (at && asked.count(it->first.Group));
		atStart = atStart && at;
	}
	return atStart;
}

void CWorldBuilder::dropReplacedLinks(const std::string &scene, const std::map<std::string, uint32> &rowIds)
{
	std::vector<CObjectId> dropped;
	std::set<std::string> left;
	for (std::map<CObjectId, CLink>::const_iterator it = _Links.begin(); it != _Links.end(); ++it)
	{
		uint32 child = groupRowId(rowIds, scene, it->first);
		uint32 parent = groupRowId(rowIds, scene, it->second.Parent);
		if ((child && it->second.RowId && child != it->second.RowId) || (parent && it->second.ParentRowId && parent != it->second.ParentRowId))
		{
			dropped.push_back(it->first);
			CObjectId root = linkRoot(it->first);
			if (root.Type == Pivot)
				left.insert(root.Group);
		}
	}
	for (uint i = 0; i < dropped.size(); ++i)
		_Links.erase(dropped[i]);
	rebaseEmptied(left);
}

/** A link holds while both ends are the same shape at the same place as when it was made, or as when it last
  * resolved: Ark's Cancel brings a moved shape back there. An end that is not loaded (group not in edit, .ig not
  * streamed in) keeps the link pending; a loaded end that differs drops it, so a replacement shape that got the same
  * db_id and file elsewhere is not moved. A builder pivot is no replacement:
  * its name is its identity. A group deleted and added again under its name is another row in Ark: its links go,
  * also while the other end is not loaded.
  */
void CWorldBuilder::resolveLinks(const std::set<std::string> *asked)
{
	// a drag moves the links' ends: stopDrag or the next read resolves once it ended, with every group asked meanwhile
	if (_Drag == GizmoDrag)
	{
		_ResolveDue = true;
		if (asked)
			_DueAsked.insert(asked->begin(), asked->end());
		return;
	}
	std::set<std::string> held;
	held.swap(_DueAsked);
	if (asked)
		held.insert(asked->begin(), asked->end());
	asked = &held;
	_ResolveDue = false;
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	dropReplacedLinks(_SceneId, _GroupRowIds);
	// Ark's Cancel or Reload loaded a group of the pivot's tree again: the pivot goes back to its loaded pose when its
	// stored members stand at their starts, as the load put them, and not when another editor's save moved one; it
	// keeps its scale, a group scale left it in place. Its moves alone belonged to the work dropped. A member is never
	// the measure of the pivot, so another editor's turn of one does not turn it.
	for (std::map<std::string, CPivot>::iterator it = _Pivots.begin(); !asked->empty() && it != _Pivots.end(); ++it)
	{
		CObjectId pivot = pivotId(it->first);
		bool asks;
		bool atStart = membersAtPivot(igs, pivot, *asked, asks);
		if (!asks)
			continue;
		dropPivotSteps(it->first);
		CTransform loaded = it->second.Loaded;
		loaded.Scale.set(1.f, 1.f, 1.f);
		if (!atStart || ((it->second.Transform.Pos - loaded.Pos).norm() <= PositionMatch && sameRotation(it->second.Transform.Rot, loaded.Rot, AngleMatch)) ||
			!setTransform(igs, pivot, loaded))
			continue;
		// the members keep their place and take their offsets anew from there
		CMatrix toPivot = getWorldMatrix(pivot, loaded).inverted();
		for (std::map<CObjectId, CLink>::iterator member = _Links.begin(); member != _Links.end(); ++member)
		{
			CTransform t;
			if (member->second.Parent == pivot && !isPending(member->first, member->second) && getTransform(resolve(igs, member->first), t))
			{
				member->second.Offset = toPivot * getWorldMatrix(member->first, t);
				member->second.ParentPos = loaded.Pos;
			}
		}
	}
	std::set<std::string> left;
	for (std::map<CObjectId, CLink>::iterator it = _Links.begin(); it != _Links.end(); )
	{
		CLink &link = it->second;
		// changed decor has a transform also while its .ig is not loaded, but no shape name
		CObjectRef childRef = resolve(igs, it->first);
		CObjectRef parentRef = resolve(igs, link.Parent);
		bool pivot = link.Parent.Type == Pivot;
		CTransform child, parent;
		bool childLoaded = !childRef.Instance.empty() && getTransform(childRef, child);
		bool parentLoaded = (pivot || !parentRef.Instance.empty()) && getTransform(parentRef, parent);
		// a link made or read before its groups' rows were known takes each end's row once that end loaded as linked,
		// also while the other end is not loaded: its group may be added again before that
		if (childLoaded && !link.RowId && isLinkedEnd(childRef.Instance, child.Pos, link.Shape, link.Pos, link.LoadedPos))
			link.RowId = groupRowId(_GroupRowIds, _SceneId, it->first);
		if (parentLoaded && !pivot && !link.ParentRowId &&
			isLinkedEnd(parentRef.Instance, parent.Pos, link.ParentShape, link.ParentPos, link.ParentLoadedPos))
			link.ParentRowId = groupRowId(_GroupRowIds, _SceneId, link.Parent);
		// a decor end whose row may still be rejected is judged by its id only: the link stays, and its place is taken
		// once the end is final
		bool childFinal = isDecorFinal(it->first), parentFinal = isDecorFinal(link.Parent);
		if (!childFinal || !parentFinal)
		{
			link.NonFinalChild = link.NonFinalChild || !childFinal;
			link.NonFinalParent = link.NonFinalParent || !parentFinal;
			++it;
			continue;
		}
		if (!childLoaded || !parentLoaded)
		{
			link.Pending = true;
			++it;
			continue;
		}
		bool childAt = (child.Pos - link.Pos).norm() <= PositionMatch;
		bool parentAt = pivot || (parent.Pos - link.ParentPos).norm() <= PositionMatch;
		// decor linked while its ig was not loaded has no name yet; its id names it
		// an end that was not final may stand at its .ig place or at the one the list gave it: only its shape counts
		bool childOther = (!link.Shape.empty() && childRef.Instance.getShapeName() != link.Shape) ||
			(!childAt && !link.NonFinalChild && (child.Pos - link.LoadedPos).norm() > PositionMatch);
		bool parentOther = (!pivot && !link.ParentShape.empty() && parentRef.Instance.getShapeName() != link.ParentShape) ||
			(!parentAt && !link.NonFinalParent && (parent.Pos - link.ParentLoadedPos).norm() > PositionMatch);
		// in a builder group a member another editor moved is the same row: Ark never gives a row's number twice, and a
		// group added again is another row (dropReplacedLinks); it keeps its link from where it is now
		bool childMoved = false, parentMoved = false;
		if (linkRoot(it->first).Type == Pivot)
		{
			childMoved = childOther && storedRowMoved(it->first, childRef.Instance, link.Shape, link.RowId);
			parentMoved = parentOther && storedRowMoved(link.Parent, parentRef.Instance, link.ParentShape, link.ParentRowId);
			childOther = childOther && !childMoved;
			parentOther = parentOther && !parentMoved;
		}
		bool moved = childMoved || parentMoved;
		if (childOther || parentOther)
		{
			// in a builder group the children of a member that is another shape now stay in the group, on the pivot, as
			// Unlink missing leaves them
			CObjectId root = linkRoot(childOther ? it->first : link.Parent);
			if (root.Type == Pivot && !childOther)
			{
				linkToPivot(root, it->first);
				++it;
				continue;
			}
			for (std::map<CObjectId, CLink>::const_iterator other = _Links.begin(); other != _Links.end() && root.Type == Pivot; ++other)
			{
				if (other->second.Parent == it->first)
					linkToPivot(root, other->first);
			}
			if (root.Type == Pivot)
				left.insert(root.Group);
			_Links.erase(it++);
			continue;
		}
		// Loaded again or back at the loaded place (Ark's Cancel reloads in one go): the offset of the moved place,
		// or of a scale that kept the place, would bring the undone drag back on the next one.
		bool nonFinal = link.NonFinalChild || link.NonFinalParent;
		if (link.Pending || link.Reloaded || nonFinal || !childAt || !parentAt)
		{
			link.Offset = getWorldMatrix(link.Parent, parent).inverted() * getWorldMatrix(it->first, child);
			link.Pos = child.Pos;
			link.ParentPos = parent.Pos;
			if (link.Pending || link.Reloaded || nonFinal || moved)
			{
				// a link made while an end was not loaded gets its names only now (linkTo)
				link.Shape = childRef.Instance.getShapeName();
				if (!pivot)
					link.ParentShape = parentRef.Instance.getShapeName();
				// a scene shape moved and not saved in Ark stays moved while the other end is away
				link.LoadedPos = getLoadedPos(it->first, child.Pos);
				link.ParentLoadedPos = getLoadedPos(link.Parent, parent.Pos);
			}
			link.Pending = false;
			link.Reloaded = false;
			link.NonFinalChild = false;
			link.NonFinalParent = false;
		}
		++it;
	}
	rebaseEmptied(left);
}

void CWorldBuilder::clearShapes(bool keepDecor)
{
	// a continent left (CContinent::unselect) deletes its landscape igs right after
	++_IGRevision;
	// the drag's change goes with the instances (update, onDragLost)
	if (isDraggingShapes())
		_DragLost = true;
	cancelDrag();
	// the cluster system the ghost is in may go with the continent: updateGhost makes it again
	deleteGhost();
	// its place is on the continent left
	_HasGridMiddle = false;
	// the conflicts lose their shapes and wait for their group's next edit load; before the read, which finds the
	// instances of an unselected continent gone already (lostShapes)
	for (uint i = 0; i < _Conflicts.size(); ++i)
		_Conflicts[i].Waiting = true;
	// the SceneEditor tables keep the runtime ids of the removed instances, and new shapes take these ids
	// again: a group is loaded again only once the scene editor replaces its table
	// accounts that never edit are spared the reads that drop stale tables (update)
	if (isAllowed() || isWindowSceneOpen())
	{
		readSceneEditor();
		for (std::map<std::string, uint32>::const_iterator it = _GroupTables.begin(); it != _GroupTables.end(); ++it)
			_StaleGroupTables.insert(it->second);
	}
	forgetShapes();
	// decor ids are per continent and shapes are reloaded with the next scene
	clearSelection();
	_SizeSelection.clear();
	// an indoor continent is unselected while the outdoor one keeps its igs (hibernated) and their hidden decor
	if (!keepDecor)
		_ShownDecorLayers.erase(ContinentMngr.cur());
	THiddenObjects *hiddenSets[2] = { &_HiddenObjects, &_ClosedHiddenObjects };
	for (uint s = 0; s < 2 && !keepDecor; ++s)
	{
		THiddenObjects &hidden = *hiddenSets[s];
		for (THiddenObjects::iterator it = hidden.begin(); it != hidden.end(); )
		{
			if (it->first.Type == Decor && it->second.Continent == currentContinent())
				hidden.erase(it++);
			else
				++it;
		}
	}
	clearHistory();
}

void CWorldBuilder::removeShapes(bool ask)
{
	// as clearShapes, accounts that never edit are spared the reads
	if (!isAllowed() && !isWindowSceneOpen())
	{
		EntitiesMngr.removeInstances();
		return;
	}
	readSceneEditor();
	bool kept = callWorldBuilderLua("keepsEditShapes");
	for (uint32 i = 0; i < EntitiesMngr.nbInstances(); ++i)
	{
		if (!kept || !_ShapeIds.count(i))
			EntitiesMngr.deleteInstance(i);
	}
	// the tables keep the runtime ids of the shapes removed, as after an unload
	for (std::map<std::string, uint32>::const_iterator it = _GroupTables.begin(); it != _GroupTables.end(); ++it)
	{
		if (!kept || !_LoadedGroups.count(it->first))
		{
			_StaleGroupTables.insert(it->second);
			waitConflicts(it->first);
		}
	}
	_ShapesRead = false;
	if (kept && ask)
		callWorldBuilderLua("askRemoveShapes");
}

void CWorldBuilder::removeEditShapes()
{
	readSceneEditor();
	for (std::map<uint32, CObjectId>::const_iterator it = _ShapeIds.begin(); it != _ShapeIds.end(); ++it)
		EntitiesMngr.deleteInstance(it->first);
	for (std::set<std::string>::const_iterator it = _LoadedGroups.begin(); it != _LoadedGroups.end(); ++it)
	{
		_StaleGroupTables.insert(_GroupTables[*it]);
		waitConflicts(*it);
	}
	_ShapesRead = false;
}

void CWorldBuilder::addedShapes(const std::vector<uint32> &shapeIdx, const std::map<uint32, uint32> &sources)
{
	readSceneEditor();
	std::map<CObjectId, CObjectId> copies;
	for (std::map<uint32, uint32>::const_iterator it = sources.begin(); it != sources.end(); ++it)
	{
		std::map<uint32, CObjectId>::const_iterator source = _ShapeIds.find(it->second), copy = _ShapeIds.find(it->first);
		if (source != _ShapeIds.end() && copy != _ShapeIds.end())
			copies.insert(std::make_pair(source->second, copy->second));
	}
	const std::vector<CObjectId> selection = _Selection;
	CEdit edit;
	edit.Kind = CEdit::Add;
	clearSelection();
	std::set<CObjectId> placed;
	for (uint i = 0; i < shapeIdx.size(); ++i)
	{
		std::map<uint32, CObjectId>::const_iterator it = _ShapeIds.find(shapeIdx[i]);
		if (it == _ShapeIds.end())
			continue;
		edit.addRecord(it->second);
		// a new shape would not be seen in a hidden layer
		if (isGroupHidden(SceneShape, it->second.Group))
			applyGroupVisible(SceneShape, it->second.Group, true);
		// it is never hidden by itself, even when it took the db_id of a hidden one, nor linked
		if (_HiddenObjects.erase(it->second))
			EntitiesMngr.getInstance(shapeIdx[i]).show();
		placed.insert(it->second);
		_Selection.push_back(it->second);
	}
	unlinkReplaced(placed);
	for (uint i = 0; i < selection.size(); ++i)
	{
		if (selection[i].Type == Pivot)
			copyGroup(selection[i], copies);
	}
	if (!edit.Objects.empty())
	{
		pushEdit(edit);
		takeLast(edit);
	}
	onChange();
}

// the copy of "Camp" is "Camp 2", and of "Camp 2" "Camp 3"
std::string CWorldBuilder::freeGroupName(const std::string &name, uint first, bool clear)
{
	std::string base = name, free;
	std::string::size_type last = base.find_last_not_of("0123456789");
	if (last != std::string::npos && last > 0 && last + 1 < base.size() && base[last] == ' ')
		base.resize(last);
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	for (uint n = first; free.empty() || _Pivots.count(free); ++n)
	{
		free = base + toString(" %u", n);
		// the undo of an earlier copy leaves its group empty, and the step of this one ends the redo that would fill it
		if (clear && _Pivots.count(free) && isEmptied(igs, pivotId(free)) && !hasUndo(pivotId(free)))
			deleteGroup(free);
	}
	return free;
}

/** The copies of a builder group's objects become a group of their own, linked as the objects are and selected in place
  * of them. Its pivot starts where the first one's is, as the copies start where the objects are.
  */
void CWorldBuilder::copyGroup(const CObjectId &pivot, const std::map<CObjectId, CObjectId> &copies)
{
	std::vector<CObjectId> members;
	getMembers(pivot, members);
	for (sint i = (sint)members.size() - 1; i >= 0; --i)
	{
		if (!copies.count(members[i]))
			members.erase(members.begin() + i);
	}
	if (members.empty())
		return;
	const std::string name = freeGroupName(pivot.Group, 2);
	CPivot group = _Pivots.find(pivot.Group)->second;
	group.Loaded = group.Transform;
	_Pivots[name] = group;
	CObjectId groupPivot = pivotId(name);
	for (uint i = 0; i < members.size(); ++i)
	{
		// an object of the group that was not copied, such as decor, leaves its children to the one above it
		CObjectId parent = _Links.find(members[i])->second.Parent;
		while (parent.Type != Pivot && !copies.count(parent))
			parent = _Links.find(parent)->second.Parent;
		parent = parent.Type == Pivot ? groupPivot : copies.find(parent)->second;
		const CObjectId &copy = copies.find(members[i])->second;
		CTransform t;
		if (getTransform(parent, t))
			linkTo(parent, t, copy);
		unselect(copy);
	}
	_Selection.push_back(groupPivot);
}

bool CWorldBuilder::isGroupStale(const std::string &group) const
{
	std::map<std::string, uint32>::const_iterator it = _GroupTables.find(group);
	return it != _GroupTables.end() && _StaleGroupTables.count(it->second) != 0;
}

bool CWorldBuilder::readSceneBeforeAction()
{
	std::vector<CObjectId> selection = _Selection;
	if (!readSceneEditor())
		return false;
	onChange();
	return _Selection != selection;
}

void CWorldBuilder::forgetShapes()
{
	_ShapeIds.clear();
	_ShapeStamps.clear();
	_ShapeIdx.clear();
	_NewShapes.clear();
	_MissingShapes.clear();
	_LoadedGroups.clear();
	_MergeBlocked = false;
	_ShapesRead = false;
}

bool CWorldBuilder::shapesReplaced() const
{
	for (std::map<uint32, uint32>::const_iterator it = _ShapeStamps.begin(); it != _ShapeStamps.end(); ++it)
	{
		if (EntitiesMngr.getInstanceStamp(it->first) != it->second)
			return true;
	}
	return false;
}

CWorldBuilder::CSurfaceState CWorldBuilder::getSurfaceState() const
{
	CSurfaceState state;
	state.IGRevision = _IGRevision;
	state.ColRevision = MeshCameraColManager.getRevision();
	state.Inside = CollisionManager && CollisionManager->isPlayerInside();
	return state;
}

// The ghost and the grid ask for it every frame: it is looked for again when the ray or a surface changed and every
// SurfaceRefreshTime while they stay.
bool CWorldBuilder::getPointerPlacePos(CVector &dest)
{
	// the brush looks for it every frame
	if (_Placing && _BrushOn)
	{
		dest = _StrokeSample.Ground.Pos;
		return _StrokeSample.OnGround;
	}
	sint32 x, y;
	R2::CTool::getMousePos(x, y);
	R2::CTool::CWorldViewRay ray;
	if (!viewRay(x, y, ray))
		return false;
	CSurfaceState state = getSurfaceState();
	TTime now = CTime::getLocalTime();
	CPointerSurface &last = _PointerSurface;
	if (!last.Asked || ray.Origin != last.RayOrigin || ray.Dir != last.RayDir || !(state == last.State)
		|| now - last.Time >= SurfaceRefreshTime)
	{
		last.Asked = true;
		last.RayOrigin = ray.Origin;
		last.RayDir = ray.Dir;
		last.State = state;
		last.Time = now;
		last.Found = raySurface(x, y, last.Pos);
	}
	dest = last.Pos;
	return last.Found;
}

bool CWorldBuilder::setPlacing(const std::string &file)
{
	if (_Drag == BrushDrag)
		cancelDrag();
	deleteGhost();
	_GroundColumns.clear();
	_StrokeSample.OnGround = false;
	_PlacingFile = file;
	// disarming is always allowed, so no armed click outlives the right to place
	_Placing = !file.empty() && allows(PlaceFromPalette) && canChange();
	if (_Placing)
	{
		_GhostFile = file;
		_Ghost = createGhost(file);
		_Placing = !_Ghost.empty();
	}
	if (!_Placing)
		_PlacingFile.clear();
	return _Placing;
}

bool CWorldBuilder::closeHelp()
{
	CInterfaceElement *help = CWidgetManager::getInstance()->getElementFromId("ui:interface:world_builder_help");
	if (!help || !help->getActive())
		return false;
	help->setActive(false);
	return true;
}

bool CWorldBuilder::cancelPlacing()
{
	if (!_Active || !_Placing)
		return false;
	// a stroke ends without its shapes, and the brush keeps its shape
	if (_Drag == BrushDrag)
	{
		cancelDrag();
		return true;
	}
	// a press on the world held to place: its release neither places nor selects
	if (_Drag == ClickPending)
		cancelDrag();
	// first, so a failing Lua callback cannot leave the click armed
	setPlacing("");
	callWorldBuilderLua("disarmPlacing");
	return true;
}

bool CWorldBuilder::cancelSorting()
{
	return _Active && callWorldBuilderLua("cancelSorting");
}

bool CWorldBuilder::cancelNaming()
{
	const CCtrlBase *field = CWidgetManager::getInstance()->getCaptureKeyboard();
	return _Active && !callWorldBuilderLua("cancelNaming", field ? field->getId() : std::string()).empty();
}

UInstance CWorldBuilder::createGhost(const std::string &file)
{
	UInstance ghost = Scene->createInstance(file);
	if (ghost.empty())
		return ghost;
	// as the palette places the shape (addShape, WorldBuilder:placeShape): the season's textures, opaque, with what it keeps
	// of the last one. Its cluster system goes by its place (setShapeCluster).
	ghost.selectTextureSet((uint)computeCurrSeason());
	makeInstanceTransparent(ghost, 255, false);
	ghost.setTransformMode(UTransformable::RotEuler);
	CTransform t;
	t.Rot = CQuat::Identity;
	t.Scale = getShapeSize(file).Scale;
	keepPose(t);
	ghost.setRotEuler(toEulerZXY(t.Rot));
	ghost.setScale(t.Scale);
	return ghost;
}

void CWorldBuilder::deleteGhost()
{
	if (!_Ghost.empty())
		Scene->deleteInstance(_Ghost);
}

void CWorldBuilder::updateGhost()
{
	// a stroke shows what it places
	if (_Drag == BrushDrag)
	{
		if (!_Ghost.empty())
			_Ghost.hide();
		return;
	}
	const std::string &file = _BrushOn ? _Brush.getNext().File : _PlacingFile;
	if (_GhostFile != file)
		deleteGhost();
	// also after clearShapes deleted it
	if (_Ghost.empty())
	{
		_GhostFile = file;
		_Ghost = createGhost(file);
		if (_Ghost.empty())
		{
			cancelPlacing();
			return;
		}
	}
	CTransform t;
	bool shown = !R2::CTool::isMouseOnUI();
	if (shown && _BrushOn)
	{
		// the shape a click places, as it will stand
		_StrokeSample = getStrokeSample();
		shown = _StrokeSample.OnGround;
		if (shown)
			t = getBrushTransform(_Brush.getNext(), _StrokeSample.Ground);
	}
	else if (shown)
	{
		shown = getPointerPlacePos(t.Pos);
	}
	if (!shown)
	{
		_Ghost.hide();
		return;
	}
	_Ghost.setPos(t.Pos);
	setShapeCluster(_Ghost, t.Pos);
	if (_BrushOn)
	{
		_Ghost.setRotEuler(toEulerZXY(t.Rot));
		_Ghost.setScale(t.Scale);
	}
	_Ghost.show();
}

void CWorldBuilder::setKeep(bool size, bool rotation)
{
	// the ghost gets its pose when it is made (createGhost)
	if (size != _KeepSize || rotation != _KeepRotation)
		deleteGhost();
	_KeepSize = size;
	_KeepRotation = rotation;
}

void CWorldBuilder::takeLast(const CEdit &edit)
{
	for (sint i = (sint)edit.Objects.size() - 1; i >= 0; --i)
	{
		const CObjectId &id = edit.Objects[i];
		const sint32 idx = getShapeIdx(id);
		if (id.Type != SceneShape || idx < 0 || std::find(edit.Followers.begin(), edit.Followers.end(), id) != edit.Followers.end())
			continue;
		getTransform(id, _Last);
		_LastFile = EntitiesMngr.getInstance((uint32)idx).getShapeName();
		if (_KeepSize || _KeepRotation)
			deleteGhost();
		return;
	}
}

// how many times its own size a shape is on an axis; a flat one keeps that of the next shape
static float timesOwn(float scale, float own)
{
	return scale == 0.f ? 1.f : fabsf(scale / own);
}

// The size is the one against the shape's own, as the two may have different files. A new shape is never mirrored, and two
// negative axes are the half turn they are.
void CWorldBuilder::keepPose(CTransform &t)
{
	if (_LastFile.empty() || !(_KeepSize || _KeepRotation))
		return;
	const CVector &own = getShapeSize(_LastFile).Scale;
	if (_KeepRotation)
		t.Rot = atScale(_Last, withSigns(_Last.Scale, own)).Rot;
	if (_KeepSize)
		t.Scale.set(t.Scale.x * timesOwn(_Last.Scale.x, own.x), t.Scale.y * timesOwn(_Last.Scale.y, own.y), t.Scale.z * timesOwn(_Last.Scale.z, own.z));
}

void CWorldBuilder::setGroupVisible(TObjectType type, const std::string &group, bool visible)
{
	applyGroupVisible(type, group, visible);
	onChange();
}

void CWorldBuilder::applyGroupVisible(TObjectType type, const std::string &group, bool visible)
{
	if (visible)
		_HiddenGroups.erase(TLayer(type, group));
	else
		_HiddenGroups.insert(TLayer(type, group));
	for (std::map<uint32, CObjectId>::const_iterator it = _ShapeIds.begin(); it != _ShapeIds.end(); ++it)
	{
		// another script may have taken the slot since the frame's read
		if (it->second.Type != type || it->second.Group != group ||
			EntitiesMngr.getInstanceStamp(it->first) != _ShapeStamps.find(it->first)->second)
			continue;
		UInstance inst = EntitiesMngr.getInstance(it->first);
		if (isHidden(it->second))
			inst.hide();
		else
			inst.show();
	}
	unselectHidden();
	if (type != Decor)
		return;
	// decor layers are the .ig files
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	bool loaded = false;
	for (uint i = 0; i < igs.size(); ++i)
	{
		if (igs[i].Name == group)
		{
			updateDecorLayer(igs[i]);
			loaded = true;
		}
	}
	// the igs of a continent left for an indoor one are out of reach: the layer is shown once it is back (update)
	if (visible && !loaded && ContinentMngr.hibernated())
		_ShownDecorLayers[ContinentMngr.hibernated()].insert(group);
}

void CWorldBuilder::showLayers(bool keepDecor)
{
	// a copy: applyGroupVisible erases the key from the set
	std::set<TLayer> layers(_HiddenGroups);
	for (std::set<TLayer>::const_iterator it = layers.begin(); it != layers.end(); ++it)
	{
		if (it->first != Decor || !keepDecor)
			applyGroupVisible(it->first, it->second, true);
	}
}

void CWorldBuilder::setObjectVisible(const CObjectId &object, bool visible)
{
	const std::vector<CObjectId> ids(1, windowObject(object));
	std::vector<CObjectId> list;
	const std::vector<CObjectId> &objects = withMembers(ids, list);
	if (!visible)
	{
		hideObjects(objects);
		return;
	}
	THiddenObjects shown;
	for (uint i = 0; i < objects.size(); ++i)
	{
		THiddenObjects::iterator it = _HiddenObjects.find(objects[i]);
		// else dropped since the windows were drawn (another object at its place)
		if (it == _HiddenObjects.end())
			continue;
		shown.insert(*it);
		_HiddenObjects.erase(it);
	}
	updateObjectVisibility(shown);
	onChange();
}

void CWorldBuilder::hideSelection()
{
	std::vector<CObjectId> list;
	hideObjects(withMembers(_Selection, list));
}

bool CWorldBuilder::isObjectHidden(const CObjectId &id) const
{
	if (id.Type != Pivot)
		return (id.Type != Decor || allows(EditDecor)) && _HiddenObjects.count(id) != 0;
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	std::vector<CObjectId> members;
	getMembers(id, members);
	bool hidden = false;
	for (uint i = 0; i < members.size(); ++i)
	{
		if (isHidden(members[i]))
			hidden = true;
		else if (!resolve(igs, members[i]).Instance.empty())
			return false;
	}
	return hidden;
}

// what cannot be seen is not edited
void CWorldBuilder::unselectHidden()
{
	for (sint i = (sint)_Selection.size() - 1; i >= 0; --i)
	{
		if (isHidden(_Selection[i]))
			unselect(i);
	}
}

void CWorldBuilder::hideUnselected()
{
	// a missing shape in the selection keeps nothing in view; a builder pivot of this continent has no instance
	bool loaded = false;
	CTransform t;
	for (uint i = 0; i < _Selection.size() && !loaded; ++i)
		loaded = _Selection[i].Type == Pivot ? getTransform(_Selection[i], t) : !resolve(_Selection[i]).Instance.empty();
	if (!loaded)
		return;
	std::vector<CObjectInfo> objects;
	getObjects(objects);
	std::vector<CObjectId> ids;
	for (uint i = 0; i < objects.size(); ++i)
	{
		// the members of a selected group move with it, so they stay in view
		if (!movesWithSelection(objects[i].Id) && !isHidden(objects[i].Id))
			ids.push_back(objects[i].Id);
	}
	hideObjects(ids);
}

void CWorldBuilder::showAll()
{
	// the igs of a hibernated continent are out of reach: its decor stays hidden, and listed once it is back; without
	// the team's right the hidden decor and its layers are not the player's to show (isObjectHidden, isGroupHidden)
	// and stay for the team
	bool decorKept = !allows(EditDecor);
	showLayers(decorKept);
	THiddenObjects shown;
	shown.swap(_HiddenObjects);
	for (THiddenObjects::iterator it = shown.begin(); it != shown.end(); )
	{
		if (it->first.Type == Decor && (decorKept || it->second.Continent != currentContinent()))
		{
			_HiddenObjects.insert(*it);
			shown.erase(it++);
		}
		else
			++it;
	}
	updateObjectVisibility(shown);
	onChange();
}

// A frozen instance is out of the HRC traversal, which applies a visibility change (CTransform::update), so the
// instance is shown or hidden on the scene root and frozen again, as restoreDecor does.
void CWorldBuilder::updateDecorLayer(const CDecorIG &ig) const
{
	for (uint k = 0; k < ig.IG->getNumInstance(); ++k)
	{
		if (ig.IG->getInstance(k).empty())
			continue;
		CObjectId id(Decor, ig.Name, ig.Place, k);
		// the door manager moves door parts: only their visibility follows the layer
		if (getDoorManager().isDoorInstance(ig.IG, k))
		{
			showDecor(ig.IG, id, !isGroupHidden(Decor, id.Group), NULL);
			continue;
		}
		showEditedDecor(ig.IG, id);
	}
}

// a hidden layer without the team's right is shown (isGroupHidden), so it is updated as well
void CWorldBuilder::updateHiddenDecorLayers() const
{
	if (_HiddenGroups.empty())
		return;
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	for (uint i = 0; i < igs.size(); ++i)
	{
		if (_HiddenGroups.count(TLayer(Decor, igs[i].Name)))
			updateDecorLayer(igs[i]);
	}
}

// ***************************************************************************
// decor
// ***************************************************************************

static std::string decorIGName(const std::string &fileName)
{
	return toLowerAscii(CFile::getFilenameWithoutExtension(fileName)) + ".ig";
}

/// Landscape igs added to the scene and the village igs of the continent
void CWorldBuilder::getDecorIGs(std::vector<CDecorIG> &dest) const
{
	dest.clear();
	std::vector<std::pair<UInstanceGroup *, std::string> > all, igs;
	LandscapeIGManager.getAllIGWithNames(all);
	for (uint i = 0; i < all.size(); ++i)
	{
		if (all[i].first && LandscapeIGManager.isIGAddedToScene(CFile::getFilenameWithoutExtension(all[i].second)))
			igs.push_back(all[i]);
	}
	if (ContinentMngr.cur())
	{
		all.clear();
		ContinentMngr.cur()->getIGsWithNames(all);
		igs.insert(igs.end(), all.begin(), all.end());
	}
	for (uint i = 0; i < igs.size(); ++i)
	{
		CDecorIG ig;
		ig.IG = igs[i].first;
		ig.Name = decorIGName(igs[i].second);
		ig.Place = ig.IG->getPos();
		dest.push_back(ig);
	}
}

UInstanceGroup *CWorldBuilder::findIG(const std::vector<CDecorIG> &igs, const CObjectId &id)
{
	for (uint i = 0; i < igs.size(); ++i)
	{
		if (igs[i].Name == id.Group && CObjectId(Decor, igs[i].Name, igs[i].Place, id.Index) == id)
			return igs[i].IG;
	}
	return NULL;
}

bool CWorldBuilder::isDoorPart(const std::vector<CDecorIG> &igs, const CObjectId &id)
{
	if (id.Type != Decor)
		return false;
	UInstanceGroup *ig = findIG(igs, id);
	return ig && getDoorManager().isDoorInstance(ig, id.Index);
}

CWorldBuilder::CObjectRef CWorldBuilder::resolve(const CObjectId &id) const
{
	std::vector<CDecorIG> igs;
	if (id.Type == Decor)
		getDecorIGs(igs);
	return resolve(igs, id);
}

CWorldBuilder::CObjectRef CWorldBuilder::resolve(const std::vector<CDecorIG> &igs, const CObjectId &id) const
{
	CObjectRef ref;
	ref.Id = id;
	ref.IG = NULL;
	if (id.Type == SceneShape)
	{
		sint32 idx = getShapeIdx(id);
		if (idx >= 0)
			ref.Instance = EntitiesMngr.getInstance((uint32)idx);
		return ref;
	}
	// a builder pivot has no instance
	if (id.Type == Pivot)
		return ref;
	ref.IG = findIG(igs, id);
	if (ref.IG && id.Index < ref.IG->getNumInstance())
		ref.Instance = ref.IG->getInstance(id.Index);
	return ref;
}

// another script may take the runtime id between two reads (readSceneEditor), as a drag goes on over frames
sint32 CWorldBuilder::getShapeIdx(const CObjectId &id) const
{
	std::map<CObjectId, uint32>::const_iterator it = _ShapeIdx.find(id);
	if (it == _ShapeIdx.end())
		return -1;
	return _ShapeStamps.find(it->second)->second == EntitiesMngr.getInstanceStamp(it->second) ? (sint32)it->second : -1;
}

// World matrix of an ig instance as the .ig places it: root of the ig, then the parent instances.
static CMatrix getDecorOriginalMatrix(UInstanceGroup *ig, sint32 index)
{
	CMatrix m;
	if (index < 0)
	{
		m.setRot(ig->getRotQuat());
		m.setPos(ig->getPos());
		return m;
	}
	ig->getInstanceMatrix((uint)index, m);
	return getDecorOriginalMatrix(ig, ig->getInstanceParent((uint)index)) * m;
}

static bool getDecorOriginal(UInstanceGroup *ig, uint index, CWorldBuilder::CTransform &dest)
{
	if (!ig || index >= ig->getNumInstance())
		return false;
	dest = decompose(getDecorOriginalMatrix(ig, (sint32)index));
	return true;
}

bool CWorldBuilder::canTransform(const std::vector<CDecorIG> &igs, const CObjectId &id) const
{
	CTransform t;
	// getDecorChange makes an entry from the .ig's original, and none without the right
	return getTransform(resolve(igs, id), t) && (id.Type != Decor || allows(EditDecor));
}

/** Once the .ig is loaded its transform is the original, and the action is computed again.
  * A patched .ig may hold another object at the index, also an equal one at another place; the row is then rejected
  * (rejectDecorRow) and exported as it was read.
  */
bool CWorldBuilder::matchDecor(UInstanceGroup *ig, uint index, CDecorChange &change)
{
	CTransform original;
	change.Unmatched = index >= ig->getNumInstance() || ig->getShapeName(index) != change.Shape || !getDecorOriginal(ig, index, original) ||
		(original.Pos - change.Original.Pos).norm() > PositionMatch;
	// only a patch changes the .ig's original, so the verdict holds while the .ig streams out and in
	change.Judged = true;
	if (change.Unmatched)
		return false;
	change.Original = original;
	change.LoadedAction.clear();
	return true;
}

// hidden while its .ig was not loaded, and a patch put another object at the index, as matchDecor checks, or a door part,
// which could not be told before (isDoorPart) and whose matrix is the door manager's
bool CWorldBuilder::matchesHiddenDecor(const CObjectRef &object, const CHiddenObject &hidden)
{
	uint index = object.Id.Index;
	CTransform original;
	return object.IG->getShapeName(index) == hidden.Shape && getDecorOriginal(object.IG, index, original) &&
		(original.Pos - hidden.Pos).norm() <= PositionMatch && !getDoorManager().isDoorInstance(object.IG, index);
}

// a hidden object of the current continent that is the one hidden goes back to its .ig place, shown
void CWorldBuilder::showHiddenDecor(const std::vector<CDecorIG> &igs, const CObjectId &id, const CHiddenObject &hidden) const
{
	CObjectRef object = resolve(igs, id);
	if (!object.Instance.empty() && matchesHiddenDecor(object, hidden))
		restoreDecor(object.IG, id);
}

bool CWorldBuilder::updateObjectVisibility(const THiddenObjects &objects)
{
	bool decor = false;
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	for (THiddenObjects::const_iterator it = objects.begin(); it != objects.end(); )
	{
		// objects may be _HiddenObjects or _ClosedHiddenObjects, whose entry is dropped below
		CObjectId id = it->first;
		CHiddenObject entry = it->second;
		++it;
		if (id.Type == Decor && entry.Continent != currentContinent())
			continue;
		CObjectRef object = resolve(igs, id);
		if (object.Instance.empty())
			continue;
		if (id.Type == SceneShape)
		{
			if (isHidden(id))
				object.Instance.hide();
			else
				object.Instance.show();
			continue;
		}
		decor = true;
		if (!matchesHiddenDecor(object, entry))
		{
			_HiddenObjects.erase(id);
			_ClosedHiddenObjects.erase(id);
			continue;
		}
		showEditedDecor(object.IG, id);
	}
	return decor;
}

void CWorldBuilder::hideObjects(const std::vector<CObjectId> &ids)
{
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	THiddenObjects hidden;
	for (uint i = 0; i < ids.size(); ++i)
	{
		CObjectRef object = resolve(igs, ids[i]);
		CHiddenObject entry;
		CTransform original;
		if (!object.Instance.empty() && object.IG)
		{
			// the door manager owns the matrix of door parts
			if (getDoorManager().isDoorInstance(object.IG, ids[i].Index) || !getDecorOriginal(object.IG, ids[i].Index, original))
				continue;
			entry.Shape = object.IG->getShapeName(ids[i].Index);
			entry.Pos = original.Pos;
			entry.Continent = currentContinent();
		}
		else if (!object.Instance.empty())
		{
			entry.Shape = object.Instance.getShapeName();
			entry.Pos = object.Instance.getPos();
			entry.LoadedPos = getLoadedPos(ids[i], entry.Pos);
		}
		else
		{
			// changed decor stays listed while its .ig is not loaded, and is hidden once it streams in
			const CDecorChange *change = ids[i].Type == Decor ? findDecorChange(ids[i]) : NULL;
			if (!change)
				continue;
			entry.Shape = change->Shape;
			entry.Pos = change->Original.Pos;
			entry.Continent = currentContinent();
		}
		hidden[ids[i]] = entry;
		_HiddenObjects[ids[i]] = entry;
	}
	if (hidden.empty())
		return;
	unselectHidden();
	updateObjectVisibility(hidden);
	onChange();
}

bool CWorldBuilder::getTransform(const CObjectId &id, CTransform &dest) const
{
	return getTransform(resolve(id), dest);
}

bool CWorldBuilder::getTransform(const CObjectRef &object, CTransform &dest) const
{
	if (object.Id.Type == SceneShape)
	{
		// the NL3D getters are not const
		UInstance inst = object.Instance;
		if (inst.empty())
			return false;
		dest.Pos = inst.getPos();
		dest.Rot = fromEulerZXY(inst.getRotEuler());
		dest.Scale = inst.getScale();
		return true;
	}
	if (object.Id.Type == Pivot)
	{
		// a group of another continent is not shown or moved here
		std::map<std::string, CPivot>::const_iterator it = _Pivots.find(object.Id.Group);
		if (it == _Pivots.end() || it->second.Continent != currentContinent())
			return false;
		dest = it->second.Transform;
		return true;
	}
	const CDecorChange *change = findDecorChange(object.Id);
	if (change)
	{
		dest = change->Current;
		return true;
	}
	return getDecorOriginal(object.IG, object.Id.Index, dest);
}

// ig instances are frozen after addToScene (scene_group.cpp addToScene). Freezing unlinks an instance from its
// parent, and unfreezing links it to the scene root (transform.cpp unfreezeHRC), while an instance added this
// frame is still linked to its parent: on the root, its matrix is the world matrix in both cases.
static void setDecorWorldMatrix(UInstance inst, const CMatrix &world)
{
	inst.unfreezeHRC();
	inst.parent(UTransform());
	inst.setTransformMode(UTransformable::DirectMatrix);
	inst.setMatrix(world);
}

void CWorldBuilder::applyDecorChange(UInstanceGroup *ig, const CObjectId &id, const CDecorChange &change) const
{
	if (!ig || id.Index >= ig->getNumInstance())
		return;
	UInstance inst = ig->getInstance(id.Index);
	if (inst.empty())
		return;
	CMatrix world = change.Current.getMatrix();
	setDecorWorldMatrix(inst, world);
	showDecor(ig, id, !change.Removed && !isHidden(id), &world);
}

// PACS keeps a floor where the .ig has it: decor with a corner of its box farther from its place than a floor lies from
// its mesh no longer shows that floor, and is an object like a placed one.
static bool isApart(UInstanceGroup *ig, uint32 index, const CMatrix &world)
{
	CAABBox bbox;
	ig->getInstance(index).getShapeAABBox(bbox);
	const CMatrix original = getDecorOriginalMatrix(ig, (sint32)index);
	const CVector half = bbox.getHalfSize();
	for (uint c = 0; c < 8; ++c)
	{
		const CVector unit = boxCorner(c);
		const CVector corner = bbox.getCenter() + CVector(unit.x * half.x, unit.y * half.y, unit.z * half.z);
		if ((world * corner - original * corner).norm() > GridFloorGap)
			return true;
	}
	return false;
}

// An instance the .ig adds hidden stays hidden. NeL adds the camera collision of each instance once, at its .ig place
// whatever its visibility (CMeshCameraColManager), which the zoom and the surface under the pointer meet
// (raytraceGround): it follows the instance shown, stays out while it is hidden or moves (takeCollisions), and goes back
// to the .ig place with the instance.
void CWorldBuilder::showDecor(UInstanceGroup *ig, const CObjectId &id, bool show, const CMatrix *world) const
{
	UInstance inst = ig->getInstance(id.Index);
	if (show && ig->getInstanceVisible(id.Index))
		inst.show();
	else
		inst.hide();
	const bool moving = _MovingCollisions.count(id) != 0;
	MeshCameraColManager.setInstanceCollision(ig, id.Index, show && !moving, world, world && isApart(ig, id.Index, *world));
	if (!moving && getWaterShape(inst))
		++_IGRevision;
}

void CWorldBuilder::restoreDecor(UInstanceGroup *ig, const CObjectId &id) const
{
	UInstance inst = ig->getInstance(id.Index);
	if (inst.empty())
		return;
	// frozen again where the .ig places it, as after CInstanceGroup::addToScene
	setDecorWorldMatrix(inst, getDecorOriginalMatrix(ig, (sint32)id.Index));
	showDecor(ig, id, !isHidden(id), NULL);
	inst.freezeHRC();
}

void CWorldBuilder::showEditedDecor(UInstanceGroup *ig, const CObjectId &id) const
{
	const CDecorChange *change = findDecorChange(id);
	if (change)
		applyDecorChange(ig, id, *change);
	else
		restoreDecor(ig, id);
}

void CWorldBuilder::applyDecorPreviews(bool apply, TDecorChanges &changes, bool verdicts)
{
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	// a verdict acts on the live list only, not on the lists of continents left (_ClearedDecorChanges)
	std::map<std::string, TDecorChanges>::iterator live = _DecorChanges.find(currentContinent());
	bool acting = verdicts && live != _DecorChanges.end() && &live->second == &changes;
	bool judged = false;
	for (TDecorChanges::iterator it = changes.begin(); it != changes.end(); ++it)
	{
		const CObjectId &id = it->first;
		UInstanceGroup *ig = findIG(igs, id);
		if (!ig)
			continue;
		// a row changed while the door part's .ig was not loaded stays in the list: the door manager moves the part
		if (getDoorManager().isDoorInstance(ig, id.Index))
		{
			if (apply)
				nlwarning("WorldBuilder: change of door part %u of '%s' not shown, it stays in the decor change list", id.Index, id.Group.c_str());
			continue;
		}
		bool first = !it->second.Judged;
		if (!matchDecor(ig, id.Index, it->second))
		{
			if (first && acting)
			{
				rejectDecorRow(ig, id, it->second);
				judged = true;
			}
			// an edit made before the verdict moved the .ig's object at the index
			else if (!apply && id.Index < ig->getNumInstance())
				restoreDecor(ig, id);
			continue;
		}
		judged = judged || first;
		if (apply)
			applyDecorChange(ig, id, it->second);
		else
			restoreDecor(ig, id);
	}
	// a verdict changes what the tree lists without another action
	if (judged)
		onChange();
}

void CWorldBuilder::previewContinentDecor(bool show)
{
	if (findContinentDecorChanges())
		applyDecorPreviews(show, getContinentDecorChanges());
}

void CWorldBuilder::rejectDecorRow(UInstanceGroup *ig, const CObjectId &id, CDecorChange &change)
{
	nlinfo("WorldBuilder: the change of %u of '%s' is rejected, the .ig holds another object there", id.Index, id.Group.c_str());
	// an edit made before the verdict would replay its transform onto the .ig's object
	dropEdits(Decor, std::string(), NULL, &id);
	// the replacement shows, as the hidden object was the row's
	_HiddenObjects.erase(id);
	_ClosedHiddenObjects.erase(id);
	std::vector<CObjectId>::iterator selected = std::find(_Selection.begin(), _Selection.end(), id);
	bool held = selected != _Selection.end();
	CTransform original;
	if (getDecorOriginal(ig, id.Index, original))
	{
		CDecorChange replacing;
		replacing.Shape = ig->getShapeName(id.Index);
		replacing.Original = replacing.Current = original;
		replacing.Judged = true;
		replacing.LoadedLine = change.LoadedLine;
		replacing.Rejected = true;
		change = replacing;
		restoreDecor(ig, id);
		// a running drag stops moving it: its start is the row's
		uint i = (uint)(selected - _Selection.begin());
		if (held && i < _DragStartRead.size())
			_DragStartRead[i] = false;
	}
	else
	{
		// the patch removed the index: the row stays as it was read, and nothing is left to pick or edit
		change.Rejected = true;
		unselect(id);
	}
	forgetDragObject(id);
	// a value typed for the selection that held it would go to the shrunken selection; Lua has no getter of the
	// keyboard capture, which a transform box keeps after an Enter
	CCtrlBase *capture = CWidgetManager::getInstance()->getCaptureKeyboard();
	std::string captureId = capture ? capture->getId() : std::string();
	bool typing = startsWith(captureId, BuilderWindowPrefix) && captureId.compare(captureId.size() - 3, 3, ":eb") == 0;
	callWorldBuilderLua("decorRejected", held, typing);
}

// An ig added this frame is not rendered yet: its instances are still linked to their parents and not frozen
// (CInstanceGroup::addToScene) until the scene traversals freeze them. So previews and hidden layers wait a frame.
void CWorldBuilder::updateStreamedIGs()
{
	if (!ContinentMngr.cur())
		return;
	bool streamed = _IGStreamed;
	_IGStreamed = _IGAdded;
	_IGAdded = false;
	if (!streamed)
		return;
	// a door part taken from the tree while its .ig was not loaded is known as one now
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	bool changed = false;
	for (sint i = (sint)_Selection.size() - 1; i >= 0; --i)
	{
		if (isDoorPart(igs, _Selection[i]))
		{
			unselect(i);
			changed = true;
		}
		else if (!_Sized.isStart() && !findSizeStart(_Selection[i]) && isLoaded(_Selection[i]))
		{
			// it was away when the others were sized
			_SizeSelection.clear();
			changed = true;
		}
	}
	if (changed)
		onChange();
	previewContinentDecor(true);
	// addToScene shows every instance, also those of a hidden layer or object
	updateHiddenDecorLayers();
	// hidden decor that is not changed is listed while its .ig is loaded
	if (!_HiddenObjects.empty() && updateObjectVisibility(_HiddenObjects))
		onChange();
	if (!_Links.empty())
		resolveLinks();
}

// Which .ig came does not matter: a frame later updateStreamedIGs applies the previews, hidden layers and hidden
// objects to all the decor that is loaded then.
void CWorldBuilder::instanceGroupAdded(UInstanceGroup * /* ig */)
{
	++_IGRevision;
	if (_Active)
		_IGAdded = true;
}

// a village ig is or was just deleted (CStreamableIG::unload): the display finds its igs again
void CWorldBuilder::instanceGroupRemoved(UInstanceGroup * /* ig */)
{
	++_IGRevision;
}

CWorldBuilder::TDecorChanges &CWorldBuilder::getContinentDecorChanges()
{
	return _DecorChanges[currentContinent()];
}

// the changes shown, listed and picked: none without the right, whose loss puts the decor back (privilegesChanged)
const CWorldBuilder::TDecorChanges *CWorldBuilder::findContinentDecorChanges() const
{
	if (!allows(EditDecor))
		return NULL;
	std::map<std::string, TDecorChanges>::const_iterator it = _DecorChanges.find(currentContinent());
	return it == _DecorChanges.end() || it->second.empty() ? NULL : &it->second;
}

const CWorldBuilder::CDecorChange *CWorldBuilder::findDecorChange(const CObjectId &id) const
{
	const TDecorChanges *changes = findContinentDecorChanges();
	if (!changes)
		return NULL;
	TDecorChanges::const_iterator it = changes->find(id);
	return it == changes->end() || it->second.Unmatched ? NULL : &it->second;
}

CWorldBuilder::CDecorChange *CWorldBuilder::getDecorChange(const std::vector<CDecorIG> &igs, const CObjectId &id)
{
	if (!allows(EditDecor))
		return NULL;
	TDecorChanges &changes = getContinentDecorChanges();
	TDecorChanges::iterator it = changes.find(id);
	if (it != changes.end())
		return it->second.Unmatched ? NULL : &it->second;

	UInstanceGroup *ig = findIG(igs, id);
	CDecorChange change;
	if (!getDecorOriginal(ig, id.Index, change.Original))
		return NULL;
	change.Shape = ig->getShapeName(id.Index);
	change.Current = change.Original;
	change.Judged = true;
	change.MadeHere = true;
	CDecorChange &dest = changes[id];
	dest = change;
	return &dest;
}

/** Ark refuses a save with a scale of 0 or below on an axis that does not keep the stored one (mSceneEditor.php cleanShapes).
  * Two negative axes are written as the half turn they are; a mirror goes, as that of a copy does (WorldBuilder:createNewShape).
  */
CWorldBuilder::CTransform CWorldBuilder::storableTransform(const std::vector<CDecorIG> &igs, const CObjectId &id, const CTransform &t) const
{
	CTransform stored;
	if ((t.Scale.x > 0.f && t.Scale.y > 0.f && t.Scale.z > 0.f) || !getStartTransform(igs, id, stored))
		return t;
	const float storedAxes[3] = { stored.Scale.x, stored.Scale.y, stored.Scale.z };
	float axes[3] = { t.Scale.x, t.Scale.y, t.Scale.z }, sizes[3];
	bool storable = true;
	for (uint a = 0; a < 3; ++a)
	{
		if (axes[a] <= 0.f)
			axes[a] = keptScale(axes[a], storedAxes[a]);
		const bool taken = axes[a] > 0.f || axes[a] == storedAxes[a];
		storable = storable && taken;
		sizes[a] = axes[a] == 0.f && !taken ? 1.f : fabsf(axes[a]);
	}
	if (!storable)
		return atScale(t, CVector(sizes[0], sizes[1], sizes[2]));
	CTransform kept = atScale(t, CVector(axes[0], axes[1], axes[2]));
	// a half turn there and back leaves float noise, which a save would post
	if (sameRotation(kept.Rot, stored.Rot, RotationNoise))
		kept.Rot = stored.Rot;
	return kept;
}

bool CWorldBuilder::setTransform(const std::vector<CDecorIG> &igs, const CObjectId &id, const CTransform &transform, bool exact,
	const CTransform *start)
{
	// a place or scale past what the files hold would not load again: a drag or a follower stops before it
	if (!isWritable(transform.Pos) || !isWritable(transform.Scale))
		return false;
	if (id.Type == SceneShape)
	{
		sint32 idx = getShapeIdx(id);
		if (idx < 0)
			return false;
		UInstance inst = EntitiesMngr.getInstance((uint32)idx);
		if (inst.empty())
			return false;
		CCollision collision = getCollision(id);
		if (collision.Size != CVector::Null && !_CollisionStart.count(id))
		{
			CTransform found;
			getTransform(id, found);
			_CollisionStart[id] = std::make_pair(found, collision);
		}
		// toEulerZXY near x = +-90 degrees does not give back the angles the shape was stored with, and a follower's
		// matrix gives back its position, rotation and scale with float noise: a move, a scale or a follower whose
		// rotation, scale or position axis stays keeps the instance's, so the save posts neither them nor a collision
		// computed from them. A drag asks by the place it started from: against the last frame's its slow end would be lost.
		CTransform kept = transform;
		CVector pos = start ? start->Pos : inst.getPos();
		if (!exact)
			kept.Pos.set(keptPosition(transform.Pos.x, pos.x), keptPosition(transform.Pos.y, pos.y), keptPosition(transform.Pos.z, pos.z));
		EntitiesMngr.setInstancePos((uint32)idx, kept.Pos);
		CVector scale = inst.getScale();
		// per axis: a follower scaled along one axis keeps the stored text of the others
		kept.Scale.set(keptScale(transform.Scale.x, scale.x), keptScale(transform.Scale.y, scale.y), keptScale(transform.Scale.z, scale.z));
		kept = storableTransform(igs, id, kept);
		if (isMirrored(scale) && !isMirrored(kept.Scale) && (_Drag == GizmoDrag || _Typing) && !_MirrorGone)
		{
			_MirrorGone = true;
			displayWarning("uiWbNotMirrored");
		}
		const CQuat rot = kept.Rot;
		kept.Rot = fromEulerZXY(inst.getRotEuler());
		if (!sameRotation(rot, kept.Rot, RotationNoise))
		{
			EntitiesMngr.setInstanceRot((uint32)idx, toEulerZXY(rot));
			// as the next operation reads it, so that the collision comes back on the way it went
			kept.Rot = fromEulerZXY(inst.getRotEuler());
		}
		if (kept.Scale != scale)
			inst.setScale(kept.Scale);

		// the collision is a separate primitive with only a heading and a size: it follows the shape from where
		// the operation found it
		if (collision.Size != CVector::Null)
		{
			const std::pair<CTransform, CCollision> &found = _CollisionStart[id];
			CCollision followed = followCollision(id, found.first, found.second, kept);
			if (!(followed == collision))
				setCollision(id, followed);
		}
		setShapeCluster(inst, kept.Pos);
		// a hidden shape moves with its pivot or link parent, and still matches after a reload
		THiddenObjects::iterator hidden = _HiddenObjects.find(id);
		if (hidden != _HiddenObjects.end())
			hidden->second.Pos = kept.Pos;
		return true;
	}
	if (id.Type == Pivot)
	{
		std::map<std::string, CPivot>::iterator it = _Pivots.find(id.Group);
		if (it == _Pivots.end() || it->second.Continent != currentContinent())
			return false;
		it->second.Transform = transform;
		return true;
	}
	CDecorChange *change = getDecorChange(igs, id);
	if (!change)
		return false;
	change->Current = transform;
	updateRunChange(*change);
	applyDecorChange(findIG(igs, id), id, *change);
	return true;
}

void CWorldBuilder::getLinkChildren(TLinkChildren &dest) const
{
	for (std::map<CObjectId, CLink>::const_iterator it = _Links.begin(); it != _Links.end(); ++it)
		dest.insert(std::make_pair(it->second.Parent, it->first));
}

bool CWorldBuilder::setTransformWithChildren(const std::vector<CDecorIG> &igs, const TLinkChildren &children, const CObjectId &id,
	const CTransform &transform, const std::vector<CObjectId> &moved, bool exact, const CTransform *start)
{
	// a door part linked while its .ig was not loaded follows no parent, and the links below it stay where they are
	if (isDoorPart(igs, id))
		return true;
	// a move only leaves the children their rotation, scale and each axis the parent keeps, which the world matrix
	// would give back with float noise; the others move by the step the parent took, which setTransform may have
	// kept back as noise. A drag's step goes from its start, as the rests of the steps between would add up.
	CTransform before, now;
	bool moveOnly = getTransform(resolve(igs, id), before);
	if (start)
		before = *start;
	moveOnly = moveOnly && before.Rot == transform.Rot && before.Scale == transform.Scale;
	if (!setTransform(igs, id, transform, exact, start) || !getTransform(resolve(igs, id), now))
		return false;
	if (_Drag == GizmoDrag)
		_DragLastGood[id] = now;
	// a mirror that went or came back leaves the children on their side
	CMatrix parent = getWorldMatrix(id, atScale(now, withSigns(now.Scale, before.Scale)));
	std::pair<TLinkChildren::const_iterator, TLinkChildren::const_iterator> range = children.equal_range(id);
	for (TLinkChildren::const_iterator child = range.first; child != range.second; ++child)
	{
		std::map<CObjectId, CLink>::iterator it = _Links.find(child->second);
		it->second.ParentPos = now.Pos;
		// a child that is not loaded cannot follow; its link is matched again from the new place, as one whose decor end
		// is not final (resolveLinks)
		if (std::find(moved.begin(), moved.end(), it->first) != moved.end())
			continue;
		if (isPending(it->first, it->second))
		{
			bool childFinal = isDecorFinal(it->first), parentFinal = isDecorFinal(id);
			if ((!childFinal && !it->second.NonFinalChild) || (!parentFinal && !it->second.NonFinalParent))
				_ResolveDue = true;
			it->second.NonFinalChild = it->second.NonFinalChild || !childFinal;
			it->second.NonFinalParent = it->second.NonFinalParent || !parentFinal;
			continue;
		}
		// a gizmo drag moves the followers it started with: a child that streamed in meanwhile enters no step of it and
		// is matched again once the drag ended
		uint follower = (uint)(std::find(_DragFollowers.begin(), _DragFollowers.end(), it->first) - _DragFollowers.begin());
		if (_Drag == GizmoDrag && follower == _DragFollowers.size())
		{
			it->second.Pending = true;
			_ResolveDue = true;
			continue;
		}
		const CTransform *childStart = start ? &_DragFollowStart[follower] : NULL;
		// a child whose .ig streamed out without a change stays where the link knows it
		CTransform was;
		was.Scale.set(1.f, 1.f, 1.f);
		bool follows = getTransform(resolve(igs, it->first), was);
		if (follows && childStart)
			was = *childStart;
		CTransform childTransform = fromWorldMatrix(it->first, parent * it->second.Offset, was.Scale);
		follows = follows && moveOnly;
		if (follows)
		{
			childTransform.Rot = was.Rot;
			childTransform.Scale = was.Scale;
			childTransform.Pos = was.Pos + (now.Pos - before.Pos);
		}
		// a follower that failed keeps its last transform and is tried again at the next frame of the drag
		// outside a drag a child that fails after ParentPos moved is matched again, not left with its old offset
		bool written = setTransformWithChildren(igs, children, it->first, childTransform, moved, follows, childStart);
		if (_Drag == GizmoDrag && written)
			_DragFailed.erase(it->first);
		else if (_Drag == GizmoDrag)
			_DragFailed.insert(it->first);
		else if (!written)
		{
			it->second.Pending = true;
			_ResolveDue = true;
		}
	}
	std::map<CObjectId, CLink>::iterator self = _Links.find(id);
	if (self != _Links.end())
		self->second.Pos = now.Pos;
	return true;
}

static CWorldBuilder::CCollision getShapeCollision(uint32 idx)
{
	CWorldBuilder::CCollision collision;
	collision.Size = EntitiesMngr.getInstanceColScale(idx);
	if (collision.Size == CVector::Null)
		return collision;
	collision.Pos = EntitiesMngr.getInstanceColPos(idx);
	collision.Orientation = EntitiesMngr.getInstanceColOrient(idx);
	return collision;
}

CWorldBuilder::CCollision CWorldBuilder::getCollision(const CObjectId &id) const
{
	sint32 idx = id.Type == SceneShape ? getShapeIdx(id) : -1;
	return idx < 0 ? CCollision() : getShapeCollision((uint32)idx);
}

void CWorldBuilder::setCollision(const CObjectId &id, const CCollision &collision)
{
	sint32 idx = id.Type == SceneShape ? getShapeIdx(id) : -1;
	if (idx >= 0 && collision.Size != CVector::Null)
		EntitiesMngr.setInstanceCollision((uint32)idx, collision.Pos, collision.Size, collision.Orientation);
}

/** Ark's properties dialog switches a collision off by moving the box to world x = 0 (SceneEditorDisableCol), and
  * setupInstance keeps it as 0 - pos.x, so a sum of exactly 0 is an off box; one really placed near x = 0 is not.
  */
static bool isCollisionOff(const CWorldBuilder::CTransform &t, const CWorldBuilder::CCollision &collision)
{
	return collision.Size != CVector::Null && t.Pos.x + collision.Pos.x == 0.f;
}

// PACS puts a primitive in at most two cells per axis (CMoveContainer::updateCells)
static bool collisionTooLarge(const CVector &size, double orientation)
{
	float c = cosf((float)orientation), s = sinf((float)orientation);
	float extentX = fabs(c) * size.x + fabs(s) * size.y;
	float extentY = fabs(s) * size.x + fabs(c) * size.y;
	return std::max(extentX, extentY) > RYZOM_PACS_PRIMITIVE_SIZE_MAX;
}

/** The box stands on its base and its height goes up (primitive_world_image.cpp), and it turns around OZ only
  * (UMovePrimitive::setOrientation). It keeps its level offset from the mesh's middle, which each pose of the shape
  * gives anew, so the way back from a tilt ends where it began, also after a save: carried as a point of the shape,
  * the offset would lose the part a tilt brings upright. The base keeps its height above the shape, as primitives snap
  * to the ground. The size takes the scale change along each box axis the change keeps (a uniform scale, a box axis
  * along one of the shape's axes, a level box axis of an upright shape whose two level axes change alike); a box turned
  * against a one-axis scale would need a shear, so its size stays and only its place follows. That is decided by the
  * directions alone, so it does not depend on how far the drag went. A move keeps the collision relative to the shape.
  */
CWorldBuilder::CCollision CWorldBuilder::followCollision(const CObjectId &id, const CTransform &from, const CCollision &fromCollision, const CTransform &to,
	bool quiet)
{
	CCollision collision = fromCollision;
	// an off box stays off, whatever the shape does. Its size goes along, as On puts it under the shape with the size it
	// has.
	const bool off = isCollisionOff(from, fromCollision);
	if (off)
		collision.Pos.x = -to.Pos.x;
	if (to.Rot == from.Rot && to.Scale == from.Scale)
		return collision;
	// a half turn that only stands for two negative axes (atScale) turns no box
	const CQuat toRot = atScale(to, from.Scale).Rot;
	// a flat shape has no factor its scale changed by: the box only turns with it
	if (from.Scale.x == 0.f || from.Scale.y == 0.f || from.Scale.z == 0.f)
	{
		if (!off)
			collision.Orientation += getHeading(toRot) - getHeading(from.Rot);
		return collision;
	}
	// a mirror that went or came back is no negative size
	const float ratio[3] = { fabsf(to.Scale.x / from.Scale.x), fabsf(to.Scale.y / from.Scale.y), fabsf(to.Scale.z / from.Scale.z) };
	bool uniform = fabs(ratio[0] - ratio[1]) <= TransformMatch && fabs(ratio[0] - ratio[2]) <= TransformMatch;

	// an effect's bounds change while it plays: its pivot stands for the middle
	UInstance inst = resolve(id).Instance;
	CAABBox bbox;
	if (!isEffect(inst))
		bbox = getBody(inst);
	// without the world position, where float32 keeps the offset: at a world y of -32924 it would take 4 mm steps, and
	// an untouched axis of the offset would change
	CTransform fromLocal = from, toLocal = to;
	fromLocal.Pos = toLocal.Pos = CVector::Null;
	CMatrix turn;
	turn.rotateZ(getTurn(toRot));
	turn.scale(CVector(ratio[0], ratio[1], 1.f));
	turn.rotateZ(-getTurn(from.Rot));
	CVector pos = getWorldMatrix(id, toLocal) * bbox.getCenter() +
		turn * (fromCollision.Pos - getWorldMatrix(id, fromLocal) * bbox.getCenter());
	if (!off)
		collision.Pos.set(pos.x, pos.y, fromCollision.Pos.z);

	float c = cosf((float)fromCollision.Orientation), s = sinf((float)fromCollision.Orientation);
	const CVector boxAxes[3] = { CVector(c, s, 0.f), CVector(-s, c, 0.f), CVector::K };
	const float sizes[3] = { fromCollision.Size.x, fromCollision.Size.y, fromCollision.Size.z };
	uint up = 0;
	bool level = findParallelAxis(from.Rot, CVector::K, up) && fabs(ratio[(up + 1) % 3] - ratio[(up + 2) % 3]) <= TransformMatch;
	const bool tells = (_Drag == GizmoDrag || _Typing) && !quiet && !off;
	float scaled[3];
	bool kept = true;
	for (uint a = 0; a < 3 && kept; ++a)
	{
		uint axis = 0;
		// the box's own axis first: a scale within TransformMatch of uniform keeps each size's own factor
		kept = findParallelAxis(from.Rot, boxAxes[a], axis) || uniform;
		if (!kept && a < 2 && level)
		{
			axis = (up + 1) % 3;
			kept = true;
		}
		scaled[a] = sizes[a] * ratio[axis];
	}
	if (kept)
		collision.Size.set(scaled[0], scaled[1], scaled[2]);
	else if (tells && !_ScaleSkewed)
	{
		_ScaleSkewed = true;
		displayWarning("uiWbScaleSkewed");
	}
	// the turn alone is added, so a heading the change keeps (a scale, a tilt) stays the exact double it was
	if (!off)
		collision.Orientation = fromCollision.Orientation + (getHeading(toRot) - getHeading(from.Rot));

	if (tells && !_CollisionTooLarge && (collision.Size != fromCollision.Size || collision.Orientation != fromCollision.Orientation) && collisionTooLarge(collision.Size, collision.Orientation))
	{
		_CollisionTooLarge = true;
		displayWarning("uiWbCollisionTooLarge");
	}
	return collision;
}

void CWorldBuilder::posePlaced(uint32 shapeIdx)
{
	readSceneEditor();
	std::map<uint32, CObjectId>::const_iterator id = _ShapeIds.find(shapeIdx);
	CTransform t;
	if (id == _ShapeIds.end() || !getTransform(id->second, t))
		return;
	const CTransform own = t;
	keepPose(t);
	if (!(t == own))
	{
		setTransform(std::vector<CDecorIG>(), id->second, t, true);
		_CollisionStart.clear();
	}
	const CCollision collision = getCollision(id->second);
	if (!isCollisionOff(t, collision) && collisionTooLarge(collision.Size, collision.Orientation))
		displayWarning("uiWbCollisionTooLarge");
}

bool CWorldBuilder::isCollisionTarget(const CObjectId &id, bool on, CTransform &t, CCollision &collision) const
{
	collision = getCollision(id);
	return collision.Size != CVector::Null && getTransform(id, t) && !(on && isCollisionOff(t, collision));
}

void CWorldBuilder::getCollisionTargets(std::vector<CObjectId> &dest) const
{
	dest.clear();
	std::vector<CObjectId> list;
	const std::vector<CObjectId> &objects = withMembers(_Selection, list);
	for (uint i = 0; i < objects.size(); ++i)
	{
		CTransform t;
		CCollision collision;
		if (isCollisionTarget(objects[i], false, t, collision))
			dest.push_back(objects[i]);
	}
}

void CWorldBuilder::getCollisionBox(uint32 shapeIdx, const CCollision &collision, CMatrix &box) const
{
	box.identity();
	box.setPos(getCollisionPlace(shapeIdx) + CVector::K * collision.Size.z / 2.f);
	box.rotateZ((float)collision.Orientation);
	box.scale(collision.Size / 2.f);
}

const CAABBox &CWorldBuilder::getBody(const UInstance &inst)
{
	const std::string &file = inst.getShapeName();
	std::map<std::string, CAABBox>::iterator known = _Bodies.find(file);
	if (known != _Bodies.end())
		return known->second;
	CAABBox &body = _Bodies[file];
	inst.getShapeAABBox(body);
	double size[4];
	if (!getWorldBuilderNumbers("collisionSize", file, size, 4))
		return body;
	const float x = (float)size[0], y = (float)size[1], width = (float)size[2], depth = (float)size[3];
	// from its place up, or from its lowest point where it hangs higher or lower as a whole
	const float low = body.getMax().z > 0.f ? std::max(body.getMin().z, 0.f) : body.getMin().z;
	const float high = std::min(body.getMax().z, low + FootHeight);
	body.setMinMax(CVector(x - width / 2.f, y - depth / 2.f, low), CVector(x + width / 2.f, y + depth / 2.f, high));
	return body;
}

// the bounds of a box mapped from the unit cube, measured along a heading
static void getHeadingBounds(const CMatrix &box, float heading, CVector &lo, CVector &hi)
{
	CMatrix toHeading;
	toHeading.rotateZ(-heading);
	lo.set(FLT_MAX, FLT_MAX, FLT_MAX);
	hi.set(-FLT_MAX, -FLT_MAX, -FLT_MAX);
	for (uint c = 0; c < 8; ++c)
	{
		CVector corner = toHeading.mulVector(box * boxCorner(c));
		lo.minof(lo, corner);
		hi.maxof(hi, corner);
	}
}

/** The middle of the shape's body, not its pivot, which is off the middle for many meshes: the body's bounds in the world,
  * measured along the shape's heading, as the box can only turn around OZ, and the height of the whole mesh. Not
  * getWorldBox, which pads them for picking; a mesh without bounds has its middle at the pivot and nothing to fit.
  */
bool CWorldBuilder::getCollisionUnderShape(const CObjectRef &object, CCollision &collision, bool fit)
{
	CTransform t;
	UInstance inst = object.Instance;
	if (inst.empty() || !getTransform(object, t))
		return false;
	CAABBox bbox;
	inst.getShapeAABBox(bbox);
	if (fit && bbox.getHalfSize() == CVector::Null)
		return false;
	const float heading = getHeading(t.Rot);
	CMatrix box = inst.getMatrix();
	box.translate(bbox.getCenter());
	box.scale(bbox.getHalfSize());
	CVector lo, hi, bodyLo, bodyHi;
	getHeadingBounds(box, heading, lo, hi);
	// an effect's bounds change while it plays
	const CAABBox body = isEffect(inst) ? bbox : getBody(inst);
	box = inst.getMatrix();
	box.translate(body.getCenter());
	box.scale(body.getHalfSize());
	getHeadingBounds(box, heading, bodyLo, bodyHi);
	CMatrix fromHeading;
	fromHeading.rotateZ(heading);
	const CVector middle = fromHeading.mulVector((bodyLo + bodyHi) / 2.f);
	collision.Pos.set(middle.x - t.Pos.x, middle.y - t.Pos.y, lo.z - t.Pos.z);
	collision.Orientation = heading;
	if (fit)
	{
		const CVector size = bodyHi - bodyLo;
		collision.Size.set(std::max(MinCollisionSize, size.x), std::max(MinCollisionSize, size.y), std::max(MinCollisionSize, hi.z - lo.z));
	}
	return true;
}

void CWorldBuilder::fitPlaced(uint32 shapeIdx)
{
	CObjectRef object;
	object.IG = NULL;
	object.Instance = EntitiesMngr.getInstance(shapeIdx);
	CCollision collision;
	// PACS takes the floor nearest to the base: from the foot of roots it would be the one below
	if (getCollisionUnderShape(object, collision, true))
		EntitiesMngr.setInstanceCollision(shapeIdx, CVector(collision.Pos.x, collision.Pos.y, 0.f), collision.Size, collision.Orientation);
}

void CWorldBuilder::changeCollision(const CObjectId &id, const CCollision &collision, bool heading)
{
	if (!_CollisionStart.count(id))
	{
		CTransform t;
		getTransform(id, t);
		_CollisionStart[id] = std::make_pair(t, getCollision(id));
	}
	CCollision changed = collision;
	if (heading)
	{
		changed.Orientation = atan2(sin(changed.Orientation), cos(changed.Orientation));
		// atan2 gives -pi for a turn to exactly -180 degrees
		if (changed.Orientation <= -Pi)
			changed.Orientation += 2.0 * Pi;
	}
	setCollision(id, changed);
}

// Before == After: the shapes stay, so pushTransformEdit leaves the links alone (movesObjects)
bool CWorldBuilder::pushCollisionEdit(const std::vector<CObjectId> &ids, bool tooLarge, const CSelectionSize *before)
{
	if (tooLarge)
		displayWarning("uiWbCollisionTooLarge");
	CEdit edit;
	edit.Kind = CEdit::Transform;
	for (uint i = 0; i < ids.size(); ++i)
	{
		TCollisionStarts::const_iterator start = _CollisionStart.find(ids[i]);
		if (start == _CollisionStart.end() || start->second.second == getCollision(ids[i]))
			continue;
		edit.Objects.push_back(ids[i]);
		edit.Before.push_back(start->second.first);
		edit.After.push_back(start->second.first);
	}
	return pushTransformEdit(edit, std::vector<CObjectId>(), std::vector<CTransform>(), before);
}

bool CWorldBuilder::getStartCollision(const CObjectId &id, CCollision &dest) const
{
	sint32 idx = getShapeIdx(id);
	double box[7];
	if (idx < 0 || !getWorldBuilderNumbers("startCollision", idx, box, 7))
		return false;
	dest.Pos = CVector((float)box[0], (float)box[1], (float)box[2]);
	dest.Size = CVector((float)box[3], (float)box[4], (float)box[5]);
	dest.Orientation = box[6];
	return true;
}

bool CWorldBuilder::getEditableCollisionTargets(std::vector<CObjectId> &dest) const
{
	if (!allowsSelectionEdit())
		return false;
	getCollisionTargets(dest);
	if (dest.empty())
		displayMessage("uiWbNoCollision");
	return !dest.empty();
}

void CWorldBuilder::collisionToShape(bool fit)
{
	std::vector<CObjectId> targets;
	if (!getEditableCollisionTargets(targets))
		return;
	// the heading or the size changes, and so the box's extents: one message for all of them
	bool tooLarge = false;
	for (uint i = 0; i < targets.size(); ++i)
	{
		CCollision collision = getCollision(targets[i]);
		if (getCollisionUnderShape(resolve(targets[i]), collision, fit))
		{
			changeCollision(targets[i], collision, true);
			tooLarge = tooLarge || collisionTooLarge(collision.Size, collision.Orientation);
		}
	}
	const CSelectionSize before = _Sized;
	if (fit)
		restartBoxes();
	pushCollisionEdit(targets, tooLarge, fit ? &before : NULL);
	onChange();
}

// with some of them off all go on first
void CWorldBuilder::toggleCollision()
{
	std::vector<CObjectId> targets;
	if (!getEditableCollisionTargets(targets))
		return;
	CTransform t;
	CCollision last;
	uint boxes, offCount;
	getSelectionCollision(last, boxes, offCount);
	bool off = offCount == 0;
	// On takes the shape's heading, which turns the box's extents (collisionToShape)
	bool tooLarge = false;
	for (uint i = 0; i < targets.size(); ++i)
	{
		CCollision collision = getCollision(targets[i]);
		getTransform(targets[i], t);
		if (isCollisionOff(t, collision) == off)
			continue;
		// on as Ark's On: x, y, z and heading from the shape, the size kept
		if (off)
			collision.Pos.x = -t.Pos.x;
		else if (!getCollisionUnderShape(resolve(targets[i]), collision, false))
			continue;
		changeCollision(targets[i], collision, !off);
		tooLarge = tooLarge || (!off && collisionTooLarge(collision.Size, collision.Orientation));
	}
	pushCollisionEdit(targets, tooLarge);
	onChange();
}

CVector CWorldBuilder::getAnchorOffset(const CObjectId &id) const
{
	UInstance inst = id.Type == SceneShape ? resolve(id).Instance : UInstance();
	return inst.empty() ? CVector::Null : inst.getPivot();
}

// T(pos + pivot) R S T(-pivot), as NeL builds the matrix of a scene shape (CTransformable::updateMatrix)
CMatrix CWorldBuilder::getWorldMatrix(const CObjectId &id, const CTransform &t) const
{
	CVector pivot = getAnchorOffset(id);
	CMatrix m;
	m.translate(t.Pos + pivot);
	m.rotate(t.Rot);
	m.scale(t.Scale);
	m.translate(-pivot);
	return m;
}

CWorldBuilder::CTransform CWorldBuilder::fromWorldMatrix(const CObjectId &id, const CMatrix &m, const CVector &like) const
{
	CTransform t = decompose(m, like);
	CVector pivot = getAnchorOffset(id);
	t.Pos += rotateVector(t.Rot, CVector(pivot.x * t.Scale.x, pivot.y * t.Scale.y, pivot.z * t.Scale.z)) - pivot;
	return t;
}

void CWorldBuilder::setDecorRemoved(const std::vector<CDecorIG> &igs, const CObjectId &id, bool removed)
{
	// a Delete of a door part made while its .ig was not loaded, undone or done again now that it is
	if (isDoorPart(igs, id))
		return;
	CDecorChange *change = getDecorChange(igs, id);
	if (!change)
		return;
	change->Removed = removed;
	updateRunChange(*change);
	applyDecorChange(findIG(igs, id), id, *change);
}

bool CWorldBuilder::getWorldBox(const CObjectId &id, CMatrix &boxMatrix) const
{
	return getWorldBox(resolve(id), boxMatrix);
}

bool CWorldBuilder::getWorldBox(const CObjectRef &object, CMatrix &boxMatrix) const
{
	CTransform t;
	UInstance inst = object.Instance;
	if (inst.empty() || !getTransform(object, t))
		return false;
	CAABBox bbox;
	inst.getShapeAABBox(bbox);
	CVector half = bbox.getHalfSize();
	// shapes without a bounding box get the half meter box the scene editor uses for them; a flat shape gets some
	// thickness, its box could not be inverted for picking
	if (half == CVector::Null)
		half.set(0.5f, 0.5f, 0.5f);
	if (half.x == 0.f)
		half.x = FlatBoxHalfSize;
	if (half.y == 0.f)
		half.y = FlatBoxHalfSize;
	if (half.z == 0.f)
		half.z = FlatBoxHalfSize;
	// a scene shape is on the scene root: its matrix is its world matrix, with the pivot the transform leaves out
	boxMatrix = object.Id.Type == SceneShape ? inst.getMatrix() : t.getMatrix();
	boxMatrix.translate(bbox.getCenter());
	boxMatrix.scale(half);
	return true;
}

std::string CWorldBuilder::getShapeName(const CObjectId &id) const
{
	UInstance inst = resolve(id).Instance;
	if (inst.empty())
		return std::string();
	return inst.getShapeName();
}

bool CWorldBuilder::isLoaded(const CObjectId &id) const
{
	return id.Type == Pivot || !resolve(id).Instance.empty();
}

bool CWorldBuilder::isSelected(const CObjectId &id) const
{
	return std::find(_Selection.begin(), _Selection.end(), id) != _Selection.end();
}

void CWorldBuilder::viewShape(uint32 idx)
{
	clearSelection();
	_ViewedShape = idx;
	_ViewedStamp = EntitiesMngr.getInstanceStamp(idx);
	onChange();
}

sint32 CWorldBuilder::getViewedShape() const
{
	CObjectRef viewed;
	return getViewed(viewed) ? (sint32)_ViewedShape : -1;
}

// a shape of getOtherShapes; one hidden or loaded again since is another instance
bool CWorldBuilder::getViewed(CObjectRef &dest) const
{
	if (_ViewedStamp == 0 || _ViewedStamp != EntitiesMngr.getInstanceStamp(_ViewedShape))
		return false;
	dest.Id = CObjectId(SceneShape, std::string(), CVector::Null, _ViewedShape);
	dest.Instance = EntitiesMngr.getInstance(_ViewedShape);
	dest.IG = NULL;
	return true;
}

void CWorldBuilder::onChange()
{
	// an object added to the selection by Ctrl or placed ends it too
	if (!_Selection.empty())
		_ViewedStamp = 0;
	_RefreshDue = false;
	// a shape moved, hidden or shown by the builder raises no revision
	_PointerSurface.Asked = false;
	saveGroups();
	updateSelectionSize();
	callWorldBuilderLua("refresh");
}

// ***************************************************************************
// selection and outliner data
// ***************************************************************************

// the windows know the scene shapes of the scene open now only
CWorldBuilder::CObjectId CWorldBuilder::windowObject(const CObjectId &object) const
{
	CObjectId id = object;
	if (id.Type == SceneShape)
		id.Scene = _SceneId;
	return id;
}

bool CWorldBuilder::canSelect(const CObjectId &id) const
{
	if (!isInEditGroup(id))
		return false;
	// the tree lists door parts, which getCandidates leaves out of picking and the box
	std::vector<CDecorIG> igs;
	if (id.Type == Decor)
		getDecorIGs(igs);
	return isSelected(id) || !(isHidden(id) || !isSelectable(id) || isDoorPart(igs, id));
}

void CWorldBuilder::select(const CObjectId &object, bool add)
{
	CObjectId id = windowObject(object);
	// a click on an object that cannot be taken (hidden, decor while Edit decor is off) keeps the selection
	if (!canSelect(id))
		return;
	if (!add)
		clearSelection();
	if (!unselect(id))
		_Selection.push_back(id);
	onChange();
}

// in the order of getCandidates, which picking and the box selection use too
void CWorldBuilder::selectGroup(TObjectType type, const std::string &group, bool add, const CVector *place)
{
	if (!add)
		clearSelection();
	std::vector<CObjectRef> candidates;
	getCandidates(candidates);
	// the candidates are listed once each: only the selection they are added to is looked up
	std::set<CObjectId> selected(_Selection.begin(), _Selection.end());
	for (uint i = 0; i < candidates.size(); ++i)
	{
		const CObjectId &id = candidates[i].Id;
		if (id.Type == type && id.Group == group && (!place || id.Place == *place) && !selected.count(id) && isSelectable(id) && isInEditGroup(id))
			_Selection.push_back(id);
	}
	onChange();
}

void CWorldBuilder::selectMenuLayer()
{
	// an .ig loaded at more than one place (outposts) is a layer at each: the one clicked
	selectGroup(_MenuObject.Type, _MenuObject.Group, false, _MenuObject.Type == Decor ? &_MenuObject.Place : NULL);
}

// the custom pivot belongs to the selection it was set for
void CWorldBuilder::clearSelection()
{
	_Selection.clear();
	_ViewedStamp = 0;
	_HasCustomPivot = false;
	if (_PivotMode == PivotCustom)
		setPivotMode(_ChosenPivotMode);
	if (_MovePivot)
		toggleMovePivot();
}

// members are linked to the pivot itself; their own children follow them
std::string CWorldBuilder::getBuilderGroup(const CObjectId &id) const
{
	const CObjectId root = linkRoot(id);
	return root.Type == Pivot ? root.Group : std::string();
}

void CWorldBuilder::getMembers(const CObjectId &pivot, std::vector<CObjectId> &dest) const
{
	for (std::map<CObjectId, CLink>::const_iterator it = _Links.begin(); it != _Links.end(); ++it)
	{
		if (reachesChild(it->first, pivot))
			dest.push_back(it->first);
	}
}

const std::vector<CWorldBuilder::CObjectId> &CWorldBuilder::withMembers(const std::vector<CObjectId> &ids, std::vector<CObjectId> &list) const
{
	uint pivots = 0;
	for (uint i = 0; i < ids.size(); ++i)
		pivots += ids[i].Type == Pivot;
	if (pivots == 0)
		return ids;
	// a member listed beside its group keeps its own place
	std::set<CObjectId> listed(ids.begin(), ids.end());
	list.clear();
	for (uint i = 0; i < ids.size(); ++i)
	{
		if (ids[i].Type != Pivot)
		{
			list.push_back(ids[i]);
			continue;
		}
		std::vector<CObjectId> members;
		getMembers(ids[i], members);
		for (uint k = 0; k < members.size(); ++k)
		{
			if (listed.insert(members[k]).second)
				list.push_back(members[k]);
		}
	}
	return list;
}

// Alt takes the object alone, as its row in the scene window does
CWorldBuilder::CObjectId CWorldBuilder::clickedObject(const CObjectId &id) const
{
	CObjectId root = linkRoot(id);
	CTransform t;
	return root.Type == Pivot && !R2::CTool::isAltDown() && isInEditGroup(root) && isSelectable(root) && getTransform(root, t) ? root : id;
}

void CWorldBuilder::pressClick(sint32 x, sint32 y)
{
	const TTime now = CTime::getLocalTime();
	_SecondClick = now - _LastClick.Time <= CWidgetManager::getInstance()->getUserDblClickDelay()
		&& abs(x - _LastClick.X) <= ClickPixels && abs(y - _LastClick.Y) <= ClickPixels && _Selection == _LastClick.After;
	if (_SecondClick)
		return;
	_LastClick = CClick();
	_LastClick.Time = now;
	_LastClick.X = x;
	_LastClick.Y = y;
}

void CWorldBuilder::releaseClick(const CObjectId &object, const std::vector<CObjectId> &before)
{
	if (_SecondClick)
	{
		_LastClick = CClick();
		return;
	}
	_LastClick.Object = object;
	_LastClick.Before = before;
	_LastClick.After = _Selection;
}

bool CWorldBuilder::doubleClick(const CObjectId &object, bool add)
{
	if (!_SecondClick || !(object == _LastClick.Object) || !canSelect(object))
		return false;
	// the first click may have taken the object's group out
	if (add)
		_Selection = _LastClick.Before;
	select(object, add);
	return true;
}

bool CWorldBuilder::hasMember(const CObjectId &pivot, TObjectType type) const
{
	// the links are in the order of their types
	for (std::map<CObjectId, CLink>::const_iterator it = _Links.lower_bound(CObjectId(type, std::string(), CVector::Null, 0));
		it != _Links.end() && it->first.Type == type; ++it)
	{
		if (linkRoot(it->first) == pivot)
			return true;
	}
	return false;
}

// Loaded * from^-1 * to: the pivot keeps to its loaded members the relation the move gave it to the moved ones
void CWorldBuilder::movePivotLoaded(const std::string &pivot, const CTransform &from, const CTransform &to)
{
	std::map<std::string, CPivot>::iterator it = _Pivots.find(pivot);
	if (it == _Pivots.end())
		return;
	CObjectId id = pivotId(pivot);
	it->second.Loaded = fromWorldMatrix(id, getWorldMatrix(id, it->second.Loaded) * getWorldMatrix(id, from).inverted() * getWorldMatrix(id, to),
		it->second.Loaded.Scale);
}

void CWorldBuilder::rebaseEmptied(const std::set<std::string> &pivots)
{
	for (std::set<std::string>::const_iterator it = pivots.begin(); it != pivots.end(); ++it)
	{
		std::map<std::string, CPivot>::iterator pivot = _Pivots.find(*it);
		if (pivot != _Pivots.end() && !hasMember(pivotId(*it), SceneShape))
			pivot->second.Loaded = pivot->second.Transform;
	}
}

void CWorldBuilder::rebaseGroupPivots(const std::string &scene, const std::string &group)
{
	for (std::map<CObjectId, CLink>::const_iterator it = _Links.begin(); it != _Links.end(); ++it)
	{
		if (it->first.Type != SceneShape || it->first.Scene != scene || it->first.Group != group)
			continue;
		const CObjectId root = linkRoot(it->first);
		std::map<std::string, CPivot>::iterator pivot = _Pivots.find(root.Group);
		if (root.Type == Pivot && pivot != _Pivots.end())
			pivot->second.Loaded = pivot->second.Transform;
	}
	// those a step keeps too
	std::vector<CEdit> *stacks[2] = { &_Undo, &_Redo };
	for (uint s = 0; s < 2; ++s)
	{
		for (uint i = 0; i < stacks[s]->size(); ++i)
		{
			CEdit &edit = (*stacks[s])[i];
			bool ofGroup = false;
			for (uint k = 0; k < edit.Objects.size() && !edit.Pivots.empty() && !ofGroup; ++k)
				ofGroup = edit.Objects[k].Type == SceneShape && edit.Objects[k].Scene == scene && edit.Objects[k].Group == group;
			for (std::map<std::string, CPivot>::iterator it = edit.Pivots.begin(); it != edit.Pivots.end() && ofGroup; ++it)
				it->second.Loaded = it->second.Transform;
		}
	}
}

// a save takes the group in edit only, so a builder group with the shapes of two would leave some behind
static bool holdsOneSceneGroup(const std::vector<CWorldBuilder::CObjectId> &objects)
{
	std::set<std::pair<std::string, std::string> > sceneGroups;
	for (uint i = 0; i < objects.size(); ++i)
	{
		if (objects[i].Type == CWorldBuilder::SceneShape)
			sceneGroups.insert(std::make_pair(objects[i].Scene, objects[i].Group));
	}
	return sceneGroups.size() <= 1;
}

// the added objects bring their children, a builder pivot among them stays out
bool CWorldBuilder::joinsOneSceneGroup(const CObjectId &pivot, const std::vector<CObjectId> &added) const
{
	std::vector<CObjectId> objects;
	getMembers(pivot, objects);
	for (uint i = 0; i < added.size(); ++i)
	{
		if (added[i].Type == Pivot)
			continue;
		objects.push_back(added[i]);
		getMembers(added[i], objects);
	}
	if (holdsOneSceneGroup(objects))
		return true;
	displayMessage("uiWbGroupSceneGroups");
	return false;
}

uint32 CWorldBuilder::countMissingMembers(const std::vector<CDecorIG> &igs, const CObjectId &pivot) const
{
	std::vector<CObjectId> members;
	getMembers(pivot, members);
	uint32 count = countGoneMembers(igs, pivot);
	for (uint i = 0; i < members.size(); ++i)
	{
		if (!isGone(igs, members[i]) && (resolve(igs, members[i]).Instance.empty() || !isDecorFinal(members[i])))
			++count;
	}
	return count;
}

bool CWorldBuilder::areGroupsLoaded(const std::vector<CDecorIG> &igs, const CObjectId *except) const
{
	for (uint i = 0; i < _Selection.size(); ++i)
	{
		if (_Selection[i].Type == Pivot && !(except && _Selection[i] == *except) && countMissingMembers(igs, _Selection[i]) != 0)
		{
			displayMessage("uiWbGroupNotLoaded");
			return false;
		}
	}
	return true;
}

// what is not loaded has no place to move or to link from, and would be left out
bool CWorldBuilder::isSelectionLoaded(const std::vector<CDecorIG> &igs) const
{
	for (uint i = 0; i < _Selection.size(); ++i)
	{
		if (!canTransform(igs, _Selection[i]))
		{
			displayMessage("uiWbSelectionNotLoaded");
			return false;
		}
	}
	return true;
}

// loaded where it was, but not there: a scene shape its group in edit no longer lists, decor its .ig has no instance
// for. Only not loaded (group not in edit, .ig streamed out, a failed load) is not gone.
bool CWorldBuilder::isGone(const std::vector<CDecorIG> &igs, const CObjectId &id) const
{
	if (id.Type == SceneShape)
		return id.Scene == _SceneId && _LoadedGroups.count(id.Group) && !_ShapeIdx.count(id) && !_MissingShapes.count(id);
	const UInstanceGroup *ig = id.Type == Decor ? findIG(igs, id) : NULL;
	return ig && id.Index >= ig->getNumInstance();
}

uint32 CWorldBuilder::countGoneMembers(const std::vector<CDecorIG> &igs, const CObjectId &pivot) const
{
	std::vector<CObjectId> members;
	getMembers(pivot, members);
	std::set<CObjectId> gone;
	for (uint i = 0; i < members.size(); ++i)
	{
		if (isGone(igs, members[i]))
			continue;
		for (CObjectId above = _Links.find(members[i])->second.Parent; above.Type != Pivot; above = _Links.find(above)->second.Parent)
		{
			if (isGone(igs, above))
				gone.insert(above);
		}
	}
	return (uint32)gone.size();
}

bool CWorldBuilder::isEmptied(const std::vector<CDecorIG> &igs, const CObjectId &pivot) const
{
	std::vector<CObjectId> members;
	getMembers(pivot, members);
	for (uint i = 0; i < members.size(); ++i)
	{
		if (!isGone(igs, members[i]))
			return false;
	}
	return true;
}

void CWorldBuilder::getOtherSceneGroups(std::set<std::string> &dest) const
{
	std::set<std::string> here;
	for (std::map<CObjectId, CLink>::const_iterator it = _Links.begin(); it != _Links.end(); ++it)
		(it->first.Type == SceneShape && it->first.Scene != _SceneId ? dest : here).insert(getBuilderGroup(it->first));
	for (std::set<std::string>::const_iterator it = here.begin(); it != here.end(); ++it)
		dest.erase(*it);
}

bool CWorldBuilder::isOfOtherScene(const CObjectId &pivot) const
{
	std::set<std::string> groups;
	getOtherSceneGroups(groups);
	return groups.count(pivot.Group) != 0;
}

void CWorldBuilder::getSelection(std::vector<CObjectInfo> &dest, bool members) const
{
	dest.clear();
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	std::vector<CObjectId> list;
	const std::vector<CObjectId> &objects = members ? withMembers(_Selection, list) : _Selection;
	for (uint i = 0; i < objects.size(); ++i)
	{
		CObjectInfo info;
		CObjectRef ref = resolve(igs, objects[i]);
		info.Id = ref.Id;
		// a selected object that is not loaded counts, as Delete takes it too; the values are those of the others
		if (!getTransform(ref, info.Transform) && members)
			continue;
		if (!ref.Instance.empty())
			info.Shape = ref.Instance.getShapeName();
		const CDecorChange *change = findDecorChange(info.Id);
		info.Removed = change && change->Removed;
		if (info.Shape.empty() && change)
			info.Shape = change->Shape;
		info.BuilderGroup = getBuilderGroup(info.Id);
		dest.push_back(info);
	}
}

bool CWorldBuilder::hasUndo(const CObjectId &pivot) const
{
	for (uint i = 0; i < _Undo.size(); ++i)
	{
		const std::vector<CObjectId> &parents = _Undo[i].Parents;
		if (std::find(parents.begin(), parents.end(), pivot) != parents.end())
			return true;
		for (uint k = 0; k < _Undo[i].Objects.size(); ++k)
		{
			if (reachesChild(_Undo[i].Objects[k], pivot))
				return true;
		}
	}
	return false;
}

void CWorldBuilder::getRecentChanges(std::vector<CObjectId> &dest) const
{
	std::set<CObjectId> seen;
	std::set<std::vector<CObjectId> > steps;
	for (sint i = (sint)_Undo.size() - 1; i >= 0 && dest.size() < RecentChanges; --i)
	{
		const CEdit &edit = _Undo[i];
		// a step over the same objects as a newer one has nothing new
		if (edit.Kind == CEdit::Group || edit.Kind == CEdit::Rename || !steps.insert(edit.Objects).second)
			continue;
		const std::set<CObjectId> changed(edit.Objects.begin(), edit.Objects.end());
		// whether the step has all of a builder group, as its copy does
		std::map<CObjectId, bool> whole;
		for (sint k = (sint)edit.Objects.size() - 1; k >= 0 && dest.size() < RecentChanges; --k)
		{
			CObjectId id = edit.Objects[k];
			const CObjectId root = linkRoot(id);
			if (!(root == id) && changed.count(root))
				continue;
			if (root.Type == Pivot && !whole.count(root))
			{
				// both in the order of the ids
				std::vector<CObjectId> members;
				getMembers(root, members);
				whole[root] = std::includes(changed.begin(), changed.end(), members.begin(), members.end());
			}
			if (whole[root])
				id = root;
			if (!seen.insert(id).second)
				continue;
			if (edit.hasRecords() && edit.removes(k, false))
				continue;
			const bool listed = id.Type == SceneShape ? _ShapeIdx.count(id) != 0 : (id.Type == Pivot ? _Pivots.count(id.Group) != 0 : isDecorChanged(id) && isSelectable(id));
			if (listed)
				dest.push_back(id);
		}
	}
}

/// The builder groups of this continent, the editable scene shapes and the changed decor; unchanged decor is
/// reached by picking.
void CWorldBuilder::getObjects(std::vector<CObjectInfo> &dest) const
{
	dest.clear();
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	std::set<std::string> otherScenes;
	getOtherSceneGroups(otherScenes);
	for (std::map<std::string, CPivot>::const_iterator it = _Pivots.begin(); it != _Pivots.end(); ++it)
	{
		if (otherScenes.count(it->first))
			continue;
		CObjectInfo info;
		info.Id = pivotId(it->first);
		// a pivot over shapes outside a player's group in edit is not the player's to list or delete, and one without
		// members is no group
		if (!isInEditGroup(info.Id) || !getTransform(info.Id, info.Transform) || isEmptied(igs, info.Id))
			continue;
		info.Missing = countGoneMembers(igs, info.Id);
		info.Color = it->second.Color;
		dest.push_back(info);
	}
	for (std::map<CObjectId, uint32>::const_iterator it = _ShapeIdx.begin(); it != _ShapeIdx.end(); ++it)
	{
		CObjectInfo info;
		info.Id = it->first;
		if (!getTransform(info.Id, info.Transform))
			continue;
		info.Shape = getShapeName(info.Id);
		info.BuilderGroup = getBuilderGroup(info.Id);
		dest.push_back(info);
	}
	for (std::set<CObjectId>::const_iterator it = _MissingShapes.begin(); it != _MissingShapes.end(); ++it)
	{
		CObjectInfo info;
		info.Id = *it;
		info.Removed = true;
		info.BuilderGroup = getBuilderGroup(info.Id);
		dest.push_back(info);
	}
	// hidden decor that is not changed keeps its line, to show it again
	for (THiddenObjects::const_iterator it = _HiddenObjects.begin(); it != _HiddenObjects.end(); ++it)
	{
		if (it->first.Type != Decor || !isObjectHidden(it->first) || it->second.Continent != currentContinent())
			continue;
		if (isDecorChanged(it->first))
			continue;
		CObjectInfo info;
		info.Id = it->first;
		// streamed out: listed as a missing shape is, to be shown again from there
		getTransform(resolve(igs, info.Id), info.Transform);
		info.Shape = it->second.Shape;
		info.BuilderGroup = getBuilderGroup(info.Id);
		dest.push_back(info);
	}
	if (const TDecorChanges *changes = findContinentDecorChanges())
	{
		for (TDecorChanges::const_iterator it = changes->begin(); it != changes->end(); ++it)
		{
			// its id now names another object; or it is back where the .ig has it (a reset, an undo)
			if (it->second.Unmatched || !isDecorChanged(it->second))
				continue;
			CObjectInfo info;
			info.Id = it->first;
			info.Shape = it->second.Shape;
			info.Transform = it->second.Current;
			info.Removed = it->second.Removed;
			info.BuilderGroup = getBuilderGroup(info.Id);
			dest.push_back(info);
		}
	}
	std::vector<CObjectId> recent;
	getRecentChanges(recent);
	for (uint i = 0; i < dest.size() && !recent.empty(); ++i)
	{
		std::vector<CObjectId>::const_iterator it = std::find(recent.begin(), recent.end(), dest[i].Id);
		if (it != recent.end())
			dest[i].Recent = (uint32)(it - recent.begin()) + 1;
	}
	// a layer hidden as a whole keeps its line too: without a listed object it has one without a shape (WorldBuilder:layers)
	std::set<std::string> listed;
	for (uint i = 0; i < dest.size(); ++i)
	{
		if (dest[i].Id.Type == Decor)
			listed.insert(dest[i].Id.Group);
	}
	for (uint i = 0; i < igs.size(); ++i)
	{
		if (!isGroupHidden(Decor, igs[i].Name) || !listed.insert(igs[i].Name).second)
			continue;
		CObjectInfo info;
		info.Id = CObjectId(Decor, igs[i].Name, igs[i].Place, 0);
		dest.push_back(info);
	}
}

// ***************************************************************************
// picking
// ***************************************************************************

// The visible scene shapes the builder does not edit (groups only shown, other scripts' shapes), by their runtime id only.
void CWorldBuilder::getOtherShapes(std::vector<CObjectRef> &dest) const
{
	CObjectRef ref;
	ref.IG = NULL;
	for (uint32 idx = 0; idx < EntitiesMngr.nbInstances(); ++idx)
	{
		ref.Instance = EntitiesMngr.getInstance(idx);
		if (ref.Instance.empty() || _ShapeIds.count(idx) || ref.Instance.getVisibility() == UTransform::Hide)
			continue;
		ref.Id = CObjectId(SceneShape, std::string(), CVector::Null, idx);
		dest.push_back(ref);
	}
}

void CWorldBuilder::getShownDecor(std::vector<CObjectRef> &dest) const
{
	CObjectRef ref;
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	for (uint i = 0; i < igs.size(); ++i)
	{
		if (isGroupHidden(Decor, igs[i].Name))
			continue;
		ref.IG = igs[i].IG;
		for (uint k = 0; k < igs[i].IG->getNumInstance(); ++k)
		{
			// the door manager sets the matrix of door parts while they open and close; an instance the .ig does
			// not create or adds hidden is nothing to pick
			ref.Instance = igs[i].IG->getInstance(k);
			if (ref.Instance.empty() || !igs[i].IG->getInstanceVisible(k) || getDoorManager().isDoorInstance(igs[i].IG, k))
				continue;
			ref.Id = CObjectId(Decor, igs[i].Name, igs[i].Place, k);
			if (!_HiddenObjects.empty() && isObjectHidden(ref.Id))
				continue;
			dest.push_back(ref);
		}
	}
}

// Every visible object with its instance resolved once: a continent holds thousands of decor instances.
void CWorldBuilder::getCandidates(std::vector<CObjectRef> &dest, bool allShapes) const
{
	dest.clear();
	CObjectRef ref;
	ref.IG = NULL;
	for (std::map<CObjectId, uint32>::const_iterator it = _ShapeIdx.begin(); it != _ShapeIdx.end(); ++it)
	{
		// another script may have taken the runtime id since the last read (getShapeIdx)
		if (isHidden(it->first) || getShapeIdx(it->first) < 0)
			continue;
		ref.Id = it->first;
		ref.Instance = EntitiesMngr.getInstance(it->second);
		dest.push_back(ref);
	}
	// the other shapes only get their runtime id: they are never selected
	if (allShapes)
		getOtherShapes(dest);
	if (allows(EditDecor))
		getShownDecor(dest);
}

/** The camera collision meshes and the landscape give the surface under the pointer. Mesh-based instances
  * are tested exactly where NeL supports it (R2 does the same, displayer_visual_shape.cpp); otherwise the object
  * is the one whose mesh is hit or whose box holds the hit, so an arch opening shows what is behind it. Scene shapes
  * have no camera collision mesh and are taken by their box in front of the surface.
  */
bool CWorldBuilder::pickObject(sint32 x, sint32 y, CObjectId &dest, float *hitDist, bool allShapes) const
{
	R2::CTool::CWorldViewRay ray;
	float farDist;
	if (!viewRay(x, y, ray, &farDist))
		return false;

	// nothing beyond the far plane is drawn, so nothing there is picked
	const CVector end = ray.Origin + ray.Dir * farDist;
	CVector hit;
	bool meshHit = false;
	uint32 hitMesh = 0;
	if (!R2::CTool::raytraceGround(ray.Origin, end, hit, &meshHit, &hitMesh))
		hit = end;
	const float surface = (hit - ray.Origin).norm();

	std::vector<CObjectRef> candidates;
	getCandidates(candidates, allShapes);
	float best = FLT_MAX;
	std::pair<bool, float> bestRank(true, FLT_MAX);
	CMatrix box;
	float entry;
	for (uint i = 0; i < candidates.size(); ++i)
	{
		const CObjectId &id = candidates[i].Id;
		if (!isSelectable(id) || !getWorldBox(candidates[i], box) || !rayBox(box, ray.Origin, ray.Dir, entry))
			continue;
		float dist;
		UInstance inst = candidates[i].Instance;
		const uint32 mesh = id.Type == Decor ? MeshCameraColManager.getCollisionId(candidates[i].IG, id.Index) : 0;
		float dist2D, distZ;
		if (inst.supportFastIntersect() && inst.fastIntersect(ray.Origin, ray.Dir, dist2D, distZ, false))
		{
			// an exact hit behind the ground or another mesh is hidden
			if (dist2D != 0.f || distZ > std::min(surface + BoxHitMargin, farDist))
				continue;
			dist = distZ;
		}
		// decor without a mesh the ray could meet is taken by its box in front of the ground, and in front of a mesh too
		// while it is changed: moved without one, removed, or in its drag, which takes its mesh out (startDrag)
		else if (id.Type == SceneShape || (!mesh && (!meshHit || isDecorChanged(id))))
		{
			if (entry > surface)
				continue;
			dist = entry;
		}
		else
		{
			// the hit on the object's own mesh may lie outside its box: before it, as the ray is as wide as getMeshCollision's
			// cylinder, behind it on the ground at a thin wall's foot, or over it on a floor of PACS
			if (mesh != hitMesh && !boxContains(box, hit))
				continue;
			// of nested boxes around the hit, the smallest is the object hit; one whose own mesh the ray passed comes last
			CVector i0, j0, k0;
			box.getRot(i0, j0, k0);
			const std::pair<bool, float> rank(mesh && mesh != hitMesh, i0.norm() * j0.norm() * k0.norm());
			if (rank >= bestRank && surface >= best)
				continue;
			bestRank = rank;
			dist = surface;
		}
		if (dist <= best)
		{
			best = dist;
			dest = id;
		}
	}
	if (hitDist)
		*hitDist = best;
	return best != FLT_MAX;
}

void CWorldBuilder::boxSelect(sint32 x0, sint32 y0, sint32 x1, sint32 y1, bool add)
{
	if (!add)
		clearSelection();
	if (x0 > x1)
		std::swap(x0, x1);
	if (y0 > y1)
		std::swap(y0, y1);

	CScreenProjection proj;
	std::vector<CObjectRef> candidates;
	getCandidates(candidates);
	// as selectGroup
	std::set<CObjectId> selected(_Selection.begin(), _Selection.end());
	for (uint i = 0; i < candidates.size(); ++i)
	{
		CTransform t;
		CVector screen;
		// what is beyond the far plane is not drawn: the box takes it no more than a click (pickObject)
		if (!getTransform(candidates[i], t) || proj.beyondFar(t.Pos) || !proj.project(t.Pos, screen))
			continue;
		const CObjectId &id = candidates[i].Id;
		if (screen.x < x0 || screen.x > x1 || screen.y < y0 || screen.y > y1 || !isSelectable(id) || !isInEditGroup(id))
			continue;
		// the other objects of a group taken already; clickedObject goes through all its members
		const CObjectId root = linkRoot(id);
		if (root.Type == Pivot && !R2::CTool::isAltDown() && selected.count(root))
			continue;
		CObjectId clicked = clickedObject(id);
		if (selected.insert(clicked).second)
			_Selection.push_back(clicked);
	}
	onChange();
}

bool CWorldBuilder::dragsObjects() const
{
	return _Drag == GizmoDrag && !movesPivot() && !_CollisionMode;
}

bool CWorldBuilder::movesInDrag(const CObjectId &id) const
{
	return isSelected(id) || std::find(_DragFollowers.begin(), _DragFollowers.end(), id) != _DragFollowers.end();
}

bool CWorldBuilder::movesPivot() const
{
	return _MovePivot && _GizmoMode == Move;
}

// the selection and the linked children that move with it
bool CWorldBuilder::movesWithSelection(const CObjectId &id) const
{
	if (isSelected(id))
		return true;
	std::map<CObjectId, CLink>::const_iterator link = _Links.find(id);
	return link != _Links.end() && !link->second.Pending && movesWithSelection(link->second.Parent);
}

// the grouping keeps a hierarchy through a link whose decor end is not final (movesWithSelection); a move does not
bool CWorldBuilder::followsSelection(const CObjectId &id) const
{
	if (isSelected(id))
		return true;
	std::map<CObjectId, CLink>::const_iterator link = _Links.find(id);
	return link != _Links.end() && !isPending(id, link->second) && followsSelection(link->second.Parent);
}

bool CWorldBuilder::isDecorFinal(const CObjectId &id) const
{
	if (id.Type != Decor)
		return true;
	if (!allows(EditDecor))
		return false;
	// the live list directly: findDecorChange leaves out a rejected row, which is judged
	std::map<std::string, TDecorChanges>::const_iterator changes = _DecorChanges.find(currentContinent());
	if (changes == _DecorChanges.end())
		return _DecorLoaded;
	TDecorChanges::const_iterator change = changes->second.find(id);
	if (change == changes->second.end())
		return _DecorLoaded;
	return change->second.RunChange || (_DecorLoaded && change->second.Judged);
}

bool CWorldBuilder::isPending(const CObjectId &child, const CLink &link) const
{
	return link.Pending || link.NonFinalChild || link.NonFinalParent || !isDecorFinal(child) || !isDecorFinal(link.Parent);
}

void CWorldBuilder::runDueResolve()
{
	if (_ResolveDue && _Drag != GizmoDrag)
		resolveLinks();
}

// a frame of a drag that takes the object back to its original keeps it until the drag ended: its followers stay
void CWorldBuilder::updateRunChange(CDecorChange &change)
{
	bool runChange = change.MadeHere && isDecorChanged(change);
	if (runChange == change.RunChange || (_Drag == GizmoDrag && !runChange))
		return;
	change.RunChange = runChange;
	_ResolveDue = true;
}

// a removed decor object stays pickable, to restore it, but is nothing to snap to
bool CWorldBuilder::isDecorRemoved(const CObjectId &id) const
{
	const CDecorChange *change = findDecorChange(id);
	return change && change->Removed;
}

const std::vector<CWorldBuilder::CWater> &CWorldBuilder::getWaters()
{
	if (_WaterRevision == _IGRevision)
		return _Waters;
	_WaterRevision = _IGRevision;
	_Waters.clear();
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	for (uint i = 0; i < igs.size(); ++i)
	{
		CObjectRef object;
		object.IG = igs[i].IG;
		for (uint k = 0; k < object.IG->getNumInstance(); ++k)
		{
			object.Instance = object.IG->getInstance(k);
			const CWaterShape *shape = object.Instance.empty() ? NULL : getWaterShape(object.Instance);
			if (!shape || object.Instance.getVisibility() == UTransform::Hide)
				continue;
			object.Id = CObjectId(Decor, igs[i].Name, igs[i].Place, k);
			CTransform t;
			if (_MovingCollisions.count(object.Id) || !getTransform(object, t))
				continue;
			// level at the height of its place, however it is turned (CWaterMap::waterSurfaceAdded)
			const CMatrix world = t.getMatrix();
			CWater water;
			water.Instance = object.Instance.getObjectPtr();
			water.Height = t.Pos.z;
			water.Shape = shape->getShape();
			for (uint v = 0; v < water.Shape.Vertices.size(); ++v)
				water.Shape.Vertices[v] = world * water.Shape.Vertices[v];
			_Waters.push_back(water);
		}
	}
	return _Waters;
}

bool CWorldBuilder::rayWater(const CVector &start, CVector end, CVector &hit)
{
	const std::vector<CWater> &waters = getWaters();
	bool found = false;
	for (uint i = 0; i < waters.size(); ++i)
	{
		const float height = waters[i].Height;
		if ((start.z < height) == (end.z < height))
			continue;
		CVector at = start + (end - start) * ((height - start.z) / (end.z - start.z));
		at.z = height;
		if (!waters[i].Shape.contains(CVector2f(at.x, at.y)))
			continue;
		end = hit = at;
		found = true;
	}
	return found;
}

bool CWorldBuilder::rayGround(const CVector &start, const CVector &end, CVector &hit, bool *onMesh)
{
	const bool found = R2::CTool::raytraceGround(start, end, hit, onMesh);
	if (!rayWater(start, found ? hit : end, hit))
		return found;
	if (onMesh)
		*onMesh = false;
	return true;
}

/** The nearest triangle of a placed shape (getCameraShapes) that the ray along the unit dir meets closer than dist, and
  * its normal. One without triangles (fire, smoke, water) is passed, as Drop to ground has no ground there; so is what
  * a drag moves, so a free move does not climb on itself.
  */
bool CWorldBuilder::rayShapes(const CVector &origin, const CVector &dir, float &dist, CVector &normal)
{
	const float farDist = dist;
	// seen from origin, where a float has more digits: the corners of a small triangle, rounded to the 4 mm steps of the
	// world, tilt its normal
	CCameraCol col;
	col.buildRay(CVector::Null, dir * farDist);
	float sqrDist = sqr(farDist);
	static std::vector<CVector> faces;
	getCameraShapes(_NearShapes);
	for (uint i = 0; i < _NearShapes.size(); ++i)
	{
		CAABBox bounds, box;
		if (!getShapeBounds(_NearShapes[i], bounds))
			continue;
		bounds.setCenter(bounds.getCenter() - origin);
		CVector from = CVector::Null, to = dir * dist;
		if (!bounds.clipSegment(from, to))
			continue;
		box.setCenter(from);
		box.extend(to);
		faces.clear();
		UInstance inst = _NearShapes[i].Instance;
		CMatrix world = inst.getMatrix();
		world.setPos(world.getPos() - origin);
		addShapeFaces(inst.getShapeName(), world, bounds, box, faces);
		for (uint f = 0; f < faces.size(); f += 3)
		{
			float nearest = sqrDist;
			col.minimizeDistanceAgainstTri(faces[f], faces[f + 1], faces[f + 2], sqrDist);
			if (sqrDist < nearest)
				normal = (faces[f + 1] - faces[f]) ^ (faces[f + 2] - faces[f]);
		}
		dist = sqrtf(sqrDist);
	}
	if (sqrDist == sqr(farDist))
		return false;
	normal.normalize();
	return true;
}

/** Camera collision meshes, the landscape, interior floors and water (rayGround), decor by its mesh, which follows it
  * (showDecor), and the placed shapes by their triangles. The grid lies only on what a player can walk on (cutGridCell).
  */
bool CWorldBuilder::raySurface(sint32 x, sint32 y, CVector &pos, CVector *normal, bool *onObject)
{
	R2::CTool::CWorldViewRay ray;
	float farDist;
	if (!viewRay(x, y, ray, &farDist))
		return false;
	bool onMesh = false;
	bool hit = rayGround(ray.Origin, ray.Origin + ray.Dir * farDist, pos, &onMesh);
	float dist = hit ? (pos - ray.Origin).norm() : farDist;
	CVector up;
	bool onShape = rayShapes(ray.Origin, ray.Dir, dist, up);
	if (!hit && !onShape)
		return false;
	if (onShape)
		pos = ray.Origin + ray.Dir * dist;
	if (onObject)
		*onObject = onShape || onMesh;
	if (!normal)
		return true;
	if (!onShape)
	{
		// two rays beside the pointer measure the ground's; near the camera a few pixels are a few millimeters on it, and
		// at an edge a ray may see the sky: the normal is up then
		const sint32 pixels = std::max(NormalSamplePixels, (sint32)ceil(NormalSampleMinDist / pixelSize(pos)));
		CVector sides[2];
		bool found = true;
		for (uint i = 0; i < 2 && found; ++i)
		{
			R2::CTool::CWorldViewRay side;
			found = viewRay(i ? x : x + pixels, i ? y + pixels : y, side, &farDist)
				&& rayGround(side.Origin, side.Origin + side.Dir * farDist, sides[i]);
		}
		up = found ? (sides[0] - pos) ^ (sides[1] - pos) : CVector::K;
		if (up.isNull())
			up = CVector::K;
		up.normalize();
	}
	*normal = up * ray.Dir > 0.f ? -up : up;
	return true;
}

// the pivots, middles and box face centers of the objects that stay in place during a drag
void CWorldBuilder::getSnapPoints(std::vector<CVector> &dest)
{
	dest.clear();
	std::vector<CObjectRef> candidates;
	getCandidates(candidates);
	static const CVector faces[6] = { CVector::I, -CVector::I, CVector::J, -CVector::J, CVector::K, -CVector::K };
	for (uint i = 0; i < candidates.size(); ++i)
	{
		CMatrix box;
		CTransform t;
		if ((!movesPivot() && movesInDrag(candidates[i].Id)) || isDecorRemoved(candidates[i].Id) || !getWorldBox(candidates[i], box) || !getTransform(candidates[i], t))
			continue;
		dest.push_back(t.Pos);
		CVector arm;
		if (getMiddleArm(candidates[i], arm))
			dest.push_back(getWorldMatrix(candidates[i].Id, t) * (getAnchorOffset(candidates[i].Id) + arm));
		for (uint f = 0; f < 6; ++f)
			dest.push_back(box * faces[f]);
	}
}

bool CWorldBuilder::snapToObject(sint32 x, sint32 y, CVector &dest) const
{
	CScreenProjection proj;
	float best = ObjectSnapPixels;
	bool found = false;
	for (uint i = 0; i < _SnapPoints.size(); ++i)
	{
		CVector screen;
		if (proj.beyondFar(_SnapPoints[i]) || !proj.project(_SnapPoints[i], screen))
			continue;
		float d = CVector2f(screen.x - x, screen.y - y).norm();
		if (d < best)
		{
			best = d;
			dest = _SnapPoints[i];
			found = true;
		}
	}
	return found;
}

// The faces of a mesh, mrm, multi lod mesh or worn equipment; other shapes have none. A skinned mesh gets no system
// geometry, as a click meets its skeleton instead, which a placed one (a windmill) does not have.
static void getShapeTriangles(IShape *shape, CRayMesh &dest)
{
	shape->buildSystemGeometry();
	CMeshBase *base = dynamic_cast<CMeshBase *>(shape);
	if (base)
		dest = base->getSystemGeometry();
	if (!dest.Triangles.empty())
		return;
	CMeshMRM *mrm = dynamic_cast<CMeshMRM *>(shape);
	bool read = false;
	if (dynamic_cast<CMesh *>(shape) || dynamic_cast<CMeshMRMSkinned *>(shape))
		read = extractPositionsAndTriangles(shape, dest.Vertices, dest.Triangles);
	else if (mrm && mrm->getMeshGeom().getNbLodLoaded())
		read = mrm->getMeshGeom().buildGeometryForLod(mrm->getMeshGeom().getNbLodLoaded() - 1, dest.Vertices, dest.Triangles);
	if (!read)
		dest.clear();
}

/** The scene's own copy of a shape has its vertex buffer in the driver, where it cannot be read back
  * (UShape::getMeshTriangles): a private copy is read from the file, as for the hat clip (hairstyle_hat_clip.cpp).
  */
const CWorldBuilder::CShapeGeometry &CWorldBuilder::getShapeGeometry(const std::string &shape)
{
	std::map<std::string, CShapeGeometry>::iterator it = _ShapeGeometry.find(shape);
	if (it != _ShapeGeometry.end())
		return it->second;
	CShapeGeometry &geometry = _ShapeGeometry[shape];
	std::string path = CPath::lookup(toLowerAscii(shape), false, false);
	CIFile file;
	if (path.empty() || !file.open(path))
		return geometry;
	CShapeStream stream;
	// a damaged file (truncated, an unknown class) has no geometry
	try
	{
		file.serial(stream);
	}
	catch (const Exception &e)
	{
		nlwarning("WorldBuilder: can't read '%s': %s", path.c_str(), e.what());
		return geometry;
	}
	file.close();
	IShape *copy = stream.getShapePointer();
	if (!copy)
		return geometry;
	CRayMesh mesh;
	getShapeTriangles(copy, mesh);
	delete copy;
	geometry.Faces.reserve(mesh.Triangles.size());
	for (uint i = 0; i < mesh.Triangles.size(); ++i)
		geometry.Faces.push_back(mesh.Vertices[mesh.Triangles[i]]);
	geometry.Vertices.swap(mesh.Vertices);
	std::sort(geometry.Vertices.begin(), geometry.Vertices.end());
	geometry.Vertices.erase(std::unique(geometry.Vertices.begin(), geometry.Vertices.end()), geometry.Vertices.end());
	return geometry;
}

void CWorldBuilder::startVertexSnap()
{
	// fixed for the drag, also when the camera flies meanwhile
	_VertexRadius = pixelSize(_DragGizmo.getPos()) * VertexPreviewPixels;
	std::vector<CObjectRef> candidates;
	getCandidates(candidates);
	for (uint i = 0; i < candidates.size(); ++i)
	{
		UInstance inst = candidates[i].Instance;
		if (movesInDrag(candidates[i].Id) || isDecorRemoved(candidates[i].Id) || inst.empty())
			continue;
		// in the space of the target vertices: the world matrix holds the ig parents and the pivot
		CAABBox bbox;
		inst.getShapeAABBox(bbox);
		CMatrix box = inst.getLastWorldMatrixComputed();
		box.translate(bbox.getCenter());
		box.scale(bbox.getHalfSize());
		CVertexTarget target;
		target.Id = candidates[i].Id;
		getBoxBounds(box, target.Bounds);
		target.Loaded = false;
		_VertexTargets.push_back(target);
	}
}

bool CWorldBuilder::findVertexPair(const std::vector<CDecorIG> &igs, CVector &from, CVector &to)
{
	// the selection and the linked children moving with it are on the root once moved, so their local matrix is
	// their world matrix
	std::vector<CVector> dragged;
	CVector lo(FLT_MAX, FLT_MAX, FLT_MAX), hi(-FLT_MAX, -FLT_MAX, -FLT_MAX);
	const std::vector<CObjectId> *moving[2] = { &_Selection, &_DragFollowers };
	for (uint s = 0; s < 2; ++s)
	for (uint i = 0; i < moving[s]->size(); ++i)
	{
		UInstance inst = resolve(igs, (*moving[s])[i]).Instance;
		if (inst.empty() || isDecorRemoved((*moving[s])[i]) || isHidden((*moving[s])[i]))
			continue;
		CMatrix m = inst.getMatrix();
		const std::vector<CVector> &vertices = getShapeGeometry(inst.getShapeName()).Vertices;
		for (uint v = 0; v < vertices.size(); ++v)
		{
			dragged.push_back(m * vertices[v]);
			lo.minof(lo, dragged.back());
			hi.maxof(hi, dragged.back());
		}
	}
	if (dragged.empty())
		return false;
	CVector grow(_VertexRadius, _VertexRadius, _VertexRadius);
	CAABBox reach;
	reach.setMinMax(lo - grow, hi + grow);

	// a target's vertices are read when it first comes near; it does not move during the drag
	for (uint i = 0; i < _VertexTargets.size(); ++i)
	{
		CVertexTarget &target = _VertexTargets[i];
		if (target.Loaded || !target.Bounds.intersect(reach))
			continue;
		target.Loaded = true;
		UInstance inst = resolve(igs, target.Id).Instance;
		if (inst.empty())
			continue;
		// the parents of an ig instance and its pivot are in the world matrix, not in its local one
		CMatrix m = inst.getLastWorldMatrixComputed();
		const std::vector<CVector> &vertices = getShapeGeometry(inst.getShapeName()).Vertices;
		for (uint v = 0; v < vertices.size(); ++v)
		{
			CVector pos = m * vertices[v];
			_VertexGrid[vertexCell(pos, _VertexRadius)].push_back(pos);
		}
	}
	// no target near the selection: nothing to look up for each dragged vertex
	if (_VertexGrid.empty())
		return false;

	float best = _VertexRadius * _VertexRadius;
	bool found = false;
	for (uint i = 0; i < dragged.size(); ++i)
	{
		for (sint dx = -1; dx <= 1; ++dx)
		for (sint dy = -1; dy <= 1; ++dy)
		for (sint dz = -1; dz <= 1; ++dz)
		{
			TVertexGrid::const_iterator it = _VertexGrid.find(vertexCell(dragged[i], _VertexRadius, dx, dy, dz));
			if (it == _VertexGrid.end())
				continue;
			for (uint k = 0; k < it->second.size(); ++k)
			{
				float d = (it->second[k] - dragged[i]).sqrnorm();
				if (d < best)
				{
					best = d;
					from = dragged[i];
					to = it->second[k];
					found = true;
				}
			}
		}
	}
	return found;
}

// ***************************************************************************
// gizmo
// ***************************************************************************

// an object without a box counts with its position
uint CWorldBuilder::getMiddle(const std::vector<CDecorIG> &igs, const std::vector<CObjectId> &objects, CVector &dest,
	const std::map<CObjectId, CTransform> *places) const
{
	CVector lo(FLT_MAX, FLT_MAX, FLT_MAX), hi(-FLT_MAX, -FLT_MAX, -FLT_MAX);
	uint read = 0;
	for (uint i = 0; i < objects.size(); ++i)
	{
		CObjectRef object = resolve(igs, objects[i]);
		CTransform now;
		if (!getTransform(object, now))
			continue;
		++read;
		CTransform t = now;
		if (places)
		{
			std::map<CObjectId, CTransform>::const_iterator place = places->find(objects[i]);
			if (place != places->end())
				t = place->second;
		}
		// where it stands: the height a size leaves alone, for a single object too
		const CVector foot = t.Pos + getAnchorOffset(objects[i]);
		lo.z = std::min(lo.z, foot.z);
		CMatrix box;
		const bool boxed = getWorldBox(object, box);
		if (boxed && !(t == now))
			box = getWorldMatrix(objects[i], t) * getWorldMatrix(objects[i], now).inverted() * box;
		for (uint c = 0; c < (boxed ? 8u : 1u); ++c)
		{
			const CVector corner = boxed ? box * boxCorner(c) : foot;
			lo.x = std::min(lo.x, corner.x);
			lo.y = std::min(lo.y, corner.y);
			hi.x = std::max(hi.x, corner.x);
			hi.y = std::max(hi.y, corner.y);
		}
	}
	if (read)
		dest.set((lo.x + hi.x) / 2.f, (lo.y + hi.y) / 2.f, lo.z);
	return read;
}

bool CWorldBuilder::getMiddleArm(const CObjectRef &object, CVector &arm)
{
	if (object.Instance.empty() || isEffect(object.Instance))
		return false;
	const CAABBox &body = getBody(object.Instance);
	if (body.getHalfSize() == CVector::Null)
		return false;
	arm = body.getCenter() - getAnchorOffset(object.Id);
	arm.z = 0.f;
	return true;
}

CVectorD CWorldBuilder::getOwnMiddle(const CObjectId &id, const CTransform &t) const
{
	const CVector &arm = _Sized.MiddleArm;
	return CVectorD(t.Pos) + CVectorD(getAnchorOffset(id)) + CVectorD(rotateVector(t.Rot, CVector(arm.x * t.Scale.x, arm.y * t.Scale.y, 0.f)));
}

bool CWorldBuilder::hasOwnMiddle() const
{
	return _Selection.size() == 1 && _Selection[0].Type != Pivot && pivotInUse() == PivotCenter;
}

CWorldBuilder::CTransform CWorldBuilder::aboutOwnMiddle(const CObjectId &id, const CTransform &t) const
{
	CTransform about = t;
	about.Pos = (_Sized.Middle - (getOwnMiddle(id, t) - CVectorD(t.Pos))).asVector();
	return about;
}

CVectorD CWorldBuilder::getDragWay(const std::vector<CDecorIG> &igs) const
{
	CTransform t;
	for (sint i = (sint)_DragStart.size() - 1; i >= 0 && dragsObjects() && _GizmoMode == Move; --i)
	{
		if (!_DragStartRead[i] || !getTransform(resolve(igs, _Selection[i]), t))
			continue;
		// an object aligned to the slope turns, too
		if (hasOwnMiddle())
			return getOwnMiddle(_Selection[i], t) - getOwnMiddle(_Selection[i], _DragStart[i]);
		return CVectorD(t.Pos) - CVectorD(_DragStart[i].Pos);
	}
	return CVectorD(0.0, 0.0, 0.0);
}

/** The one place that decides where the handles stand, and so what turns, sizes and snaps go by: at the point set by hand,
  * in the middle of the selection, or at the last selected object, as with one that has no middle (updateMiddle). A builder
  * group whose own pivot was put somewhere by hand has it there.
  */
CWorldBuilder::TPivotMode CWorldBuilder::pivotInUse() const
{
	if (_PivotMode == PivotCustom && _HasCustomPivot)
		return PivotCustom;
	if (_PivotMode == PivotLast || !_Sized.MiddleOf || _Selection.empty())
		return PivotLast;
	if (_Selection.size() > 1 || _Selection[0].Type != Pivot)
		return PivotCenter;
	if (_Drag == GizmoDrag && movesPivot() && _PivotPut)
		return PivotLast;
	std::map<std::string, CPivot>::const_iterator group = _Pivots.find(_Selection[0].Group);
	return group != _Pivots.end() && !group->second.ByHand ? PivotCenter : PivotLast;
}

bool CWorldBuilder::getGizmo(const std::vector<CDecorIG> &igs, CMatrix &gizmo, float &size) const
{
	// the last selected object gives the rotation
	for (sint i = (sint)_Selection.size() - 1; i >= 0; --i)
	{
		CTransform t;
		if (!getTransform(resolve(igs, _Selection[i]), t))
			continue;
		CVector pos = t.Pos + getAnchorOffset(_Selection[i]);
		const TPivotMode pivot = pivotInUse();
		if (pivot == PivotCenter)
			pos = (_Sized.Middle + getDragWay(igs)).asVector();
		else if (pivot == PivotCustom)
			pos = (_CustomPivot + getDragWay(igs)).asVector();
		gizmo.identity();
		gizmo.setPos(pos);
		// a size may give the object the half turn that stands for two negative axes: the handles stay as they were taken
		if (_LocalSpace || _GizmoMode == Scale)
			gizmo.setRot(_Drag == GizmoDrag && _GizmoMode == Scale ? _DragGizmo.getRot() : t.Rot);
		size = (pos - MainCam.getMatrix().getPos()).norm() * GizmoScreenRatio;
		return true;
	}
	return false;
}

bool CWorldBuilder::getCollisionGizmo(CMatrix &gizmo, float &size) const
{
	// the last of getCollisionTargets whose collision is on, found without their list as this runs every frame
	std::vector<CObjectId> list;
	const std::vector<CObjectId> &objects = withMembers(_Selection, list);
	for (sint i = (sint)objects.size() - 1; i >= 0; --i)
	{
		CTransform t;
		CCollision collision;
		if (!isCollisionTarget(objects[i], true, t, collision))
			continue;
		const CVector pos = getCollisionPlace((uint32)getShapeIdx(objects[i]));
		gizmo.identity();
		gizmo.setPos(pos);
		if (_GizmoMode == Scale || (_LocalSpace && _GizmoMode == Move))
			gizmo.rotateZ((float)collision.Orientation);
		size = (pos - MainCam.getMatrix().getPos()).norm() * GizmoScreenRatio;
		return true;
	}
	return false;
}

bool CWorldBuilder::getDragGizmo(const std::vector<CDecorIG> &igs, CMatrix &gizmo, float &size) const
{
	return _CollisionMode ? getCollisionGizmo(gizmo, size) : getGizmo(igs, gizmo, size);
}

static CVector getAxis(const CMatrix &gizmo, uint axis)
{
	CVector i, j, k;
	gizmo.getRot(i, j, k);
	return axis == 0 ? i : (axis == 1 ? j : k);
}

static void getRingBasis(const CMatrix &gizmo, uint axis, CVector &u, CVector &v)
{
	u = getAxis(gizmo, (axis + 1) % 3);
	v = getAxis(gizmo, (axis + 2) % 3);
}

// The pointer's distance to the drawn ring, in pixels. grabbed: the direction from the middle to the point of the ring
// under the pointer, the one nearer to the camera where the front and the back of a ring lie together.
static float distToRing(const CScreenProjection &proj, const CMatrix &gizmo, uint axis, float size, sint32 x, sint32 y, CVector &grabbed)
{
	CVector u, v, prev;
	getRingBasis(gizmo, axis, u, v);
	CVector toCamera = MainCam.getMatrix().getPos() - gizmo.getPos();
	float best = FLT_MAX, nearest = -FLT_MAX;
	bool prevValid = false;
	for (uint s = 0; s <= GizmoRingSegments; ++s)
	{
		float angle = 2.f * (float)Pi * s / GizmoRingSegments;
		CVector point = u * cosf(angle) + v * sinf(angle);
		CVector screen;
		bool valid = proj.project(gizmo.getPos() + point * size, screen);
		if (valid && prevValid)
		{
			float d = distToSegment((float)x, (float)y, prev, screen);
			best = std::min(best, d);
			if (d < GizmoPickPixels && point * toCamera > nearest)
			{
				nearest = point * toCamera;
				grabbed = point;
			}
		}
		prev = screen;
		prevValid = valid;
	}
	return best;
}

/** The point of the object that stays when it turns or scales on its own is moved as the gizmo scales space along
  * gizmoAxis. The object's own scale changes along its axis parallel to that one; with no such axis it only moves (see
  * ScaleAxisMatch). A builder pivot keeps its scale. All axes at once are a size of the selection (sizedTransform).
  */
CWorldBuilder::CTransform CWorldBuilder::scaledTransform(const CObjectId &id, const CTransform &start, const CMatrix &gizmo, sint gizmoAxis,
	float factor) const
{
	CVector pivot = getAnchorOffset(id);
	CVector local = gizmo.inverted() * (start.Pos + pivot);
	if (gizmoAxis == 0)
		local.x *= factor;
	else if (gizmoAxis == 1)
		local.y *= factor;
	else
		local.z *= factor;
	CTransform t = start;
	t.Pos = gizmo * local - pivot;
	uint axis;
	if (id.Type == Pivot || !findParallelAxis(start.Rot, getAxis(gizmo, gizmoAxis), axis))
		return t;
	if (axis == 0)
		t.Scale.x *= factor;
	else if (axis == 1)
		t.Scale.y *= factor;
	else
		t.Scale.z *= factor;
	return t;
}

CWorldBuilder::CTransform CWorldBuilder::turnedTransform(const CObjectId &id, const CTransform &start, const CVector &origin, const CQuat &rotation) const
{
	// the point the object turns around on its own, so its mesh turns around the origin
	CVector anchor = start.Pos + getAnchorOffset(id);
	CTransform t = start;
	t.Pos = origin + rotateVector(rotation, anchor - origin) - (anchor - start.Pos);
	t.Rot = rotation * start.Rot;
	return t;
}

sint CWorldBuilder::pickGizmoAxis(const CMatrix &gizmo, float size, sint32 x, sint32 y) const
{
	CScreenProjection proj;
	CVector origin;
	if (!proj.project(gizmo.getPos(), origin))
		return -1;

	// arrow heads and boxes are wider than a line on a large screen
	const float pixels = size / pixelSize(gizmo.getPos());
	float best = _GizmoMode == Rotate ? GizmoPickPixels : std::max(GizmoPickPixels, pixels * GizmoArrowRadius);
	sint axis = -1;
	if (_GizmoMode != Rotate && CVector2f(origin.x - x, origin.y - y).norm() < std::max(best, pixels * GizmoCenterRatio + GizmoLinePixels / 2.f))
		return GizmoCenter;
	for (uint a = 0; a < 3; ++a)
	{
		// a collision box turns around OZ only
		if (_GizmoMode == Rotate && _CollisionMode && a != 2)
			continue;
		float d;
		CVector end;
		if (_GizmoMode == Rotate)
			d = distToRing(proj, gizmo, a, size, x, y, end);
		else if (proj.project(gizmo.getPos() + getAxis(gizmo, a) * size, end))
			d = distToSegment((float)x, (float)y, origin, end);
		else
			continue;
		if (d < best)
		{
			best = d;
			axis = a;
		}
	}
	return axis;
}

// Parameter along the axis line of the point closest to the pointer ray.
bool CWorldBuilder::axisParam(const CVector &origin, const CVector &axis, sint32 x, sint32 y, float &param) const
{
	R2::CTool::CWorldViewRay ray;
	if (!viewRay(x, y, ray))
		return false;
	CVector w = origin - ray.Origin;
	float b = axis * ray.Dir;
	float denom = 1.f - b * b;
	if (fabs(denom) < 1e-6f)
		return false;
	param = (b * (ray.Dir * w) - (axis * w)) / denom;
	return true;
}

/** Seen from the front the ring turns with the pointer around its middle. A ring seen from the side runs close by the
  * middle, where one pixel would be many degrees: it goes along its line as if it faced the camera, so every pixel
  * turns it as far.
  */
void CWorldBuilder::startDragTurn(sint32 x, sint32 y)
{
	_DragTurn = 0.f;
	_DragTurnX = x;
	_DragTurnY = y;
	_DragTurnLine = CVector2f::Null;
	CVector axis = getAxis(_DragGizmo, _DragAxis);
	CVector toCamera = (MainCam.getMatrix().getPos() - _DragGizmo.getPos()).normed();
	if (fabs(axis * toCamera) > RingFrontCos)
		return;
	CVector grabbed;
	distToRing(CScreenProjection(), _DragGizmo, _DragAxis, _DragGizmoSize, x, y, grabbed);
	CVector way = axis ^ grabbed, line = (axis ^ toCamera).normed();
	_DragTurnLine.set(way * line, way * (axis ^ line));
}

// Adds the pointer's way since the last call as the camera stands now, so a camera that moves meanwhile turns nothing.
bool CWorldBuilder::updateDragTurn(sint32 x, sint32 y)
{
	CVector origin = _DragGizmo.getPos(), axis = getAxis(_DragGizmo, _DragAxis);
	CVector toCamera = MainCam.getMatrix().getPos() - origin;
	float size = toCamera.norm() * GizmoScreenRatio;
	toCamera.normalize();
	float side = axis * toCamera < 0.f ? -1.f : 1.f;
	CScreenProjection proj;
	CVector middle;
	if (!proj.project(origin, middle))
		return false;
	if (_DragTurnLine.isNull())
	{
		CVector2f from(_DragTurnX - middle.x, _DragTurnY - middle.y), to(x - middle.x, y - middle.y);
		_DragTurn += side * (float)atan2(from.x * to.y - from.y * to.x, from * to);
	}
	else
	{
		CVector line = (axis ^ toCamera).normed(), end;
		if (!proj.project(origin + (line * _DragTurnLine.x + (toCamera ^ line) * (side * _DragTurnLine.y)) * size, end))
			return false;
		CVector2f way(end.x - middle.x, end.y - middle.y);
		_DragTurn += (CVector2f((float)(x - _DragTurnX), (float)(y - _DragTurnY)) * way) / way.sqrnorm();
	}
	_DragTurnX = x;
	_DragTurnY = y;
	return true;
}

void CWorldBuilder::startDrag(const std::vector<CDecorIG> &igs, sint axis, sint32 x, sint32 y)
{
	if (!allowsSelectionEdit())
		return;
	// the pivot modes and the members of a builder pivot are about shapes
	if (_CollisionMode)
	{
		startCollisionDrag(axis, x, y);
		return;
	}
	bool pivotDrag = movesPivot();
	if (pivotDrag && !movesPivotOnly())
		setPivotMode(PivotCustom);
	if ((!pivotDrag || movesPivotOnly()) && !areGroupsLoaded(igs))
		return;
	if (!getGizmo(igs, _DragGizmo, _DragGizmoSize) || !startDragParam(axis, x, y))
		return;
	_DragStart.clear();
	_DragStartRead.clear();
	for (uint i = 0; i < _Selection.size(); ++i)
	{
		CTransform t;
		_DragStartRead.push_back(getTransform(resolve(igs, _Selection[i]), t));
		_DragStart.push_back(t);
	}
	getFollowers(igs, _DragFollowers, _DragFollowStart);
	if (_GizmoMode == Scale && axis == GizmoCenter)
		readSizeStarts(igs);
	_DragSized = _Sized;
	_ScaleSkewed = false;
	_CollisionTooLarge = false;
	_MirrorGone = false;
	_PivotPut = false;
	if (_GizmoMode == Scale && axis != GizmoCenter)
	{
		// a builder pivot keeps its scale
		const std::vector<CObjectId> *ids[2] = { &_Selection, &_DragFollowers };
		const std::vector<CTransform> *starts[2] = { &_DragStart, &_DragFollowStart };
		for (uint s = 0; s < 2 && !_ScaleSkewed; ++s)
		{
			uint parallel;
			for (uint i = 0; i < starts[s]->size() && !_ScaleSkewed; ++i)
			{
				const CTransform &start = (*starts[s])[i];
				_ScaleSkewed = (*ids[s])[i].Type != Pivot && (s == 1 || _DragStartRead[i]) &&
					!findParallelAxis(start.Rot, getAxis(_DragGizmo, axis), parallel);
			}
		}
		if (_ScaleSkewed)
			displayWarning("uiWbScaleSkewed");
	}
	// the other objects do not move during the drag
	_SnapPoints.clear();
	bool freeMove = _GizmoMode == Move && axis == GizmoCenter;
	if (freeMove && _ObjectSnap)
		getSnapPoints(_SnapPoints);
	if (freeMove && _VertexSnap && !pivotDrag)
		startVertexSnap();
	// in a scale the linked children are scaled from their own start too: one turned against a one-axis scale only
	// moves, where the parent matrix would give it a shear that decompose turns into a wrong rotation
	_DragFixed = _Selection;
	if (_GizmoMode == Scale)
		_DragFixed.insert(_DragFixed.end(), _DragFollowers.begin(), _DragFollowers.end());
	_DragContinent = currentContinent();
	_Drag = GizmoDrag;
	// the dragged decor would meet its own camera collision under the pointer (raySurface) and in the zoom: it stays out
	// until cancelDrag. A pivot move moves no object.
	if (!pivotDrag)
	{
		takeCollisions(igs, _Selection);
		takeCollisions(igs, _DragFollowers);
	}
	// With the last object as the pivot a free move puts its place on the surface under the pointer, and a single object's
	// middle. From another pivot (the center, a point, a builder pivot) it carries the surface point the pointer starts on,
	// so the objects do not sink to the pivot's height; the ray skips the selection now that the drag runs.
	_DragMoveFrom = _DragGizmo.getPos();
	_DragSnapOffset = CVector::Null;
	CVector surface;
	if (freeMove && pivotInUse() == PivotLast && _Selection.back().Type != Pivot && _DragStartRead.back())
	{
		_DragMoveFrom = _DragStart.back().Pos;
	}
	else if (freeMove && hasOwnMiddle())
	{
		_DragMoveFrom = _DragGizmo.getPos() - getAnchorOffset(_Selection[0]);
	}
	else if (freeMove && raySurface(x, y, surface))
	{
		_DragMoveFrom = surface;
		// the move pivot drag puts the pivot itself on the surface
		if (!pivotDrag)
			_DragSnapOffset = _DragGizmo.getPos() - surface;
	}
}

static float snapValue(float v, float step)
{
	return step > 0.f ? (float)floor(v / step + 0.5f) * step : v;
}

// where the pointer starts on the gizmo of either drag: along the axis or on the ring; a held key has no pointer
bool CWorldBuilder::startDragParam(sint axis, sint32 x, sint32 y)
{
	if (_DragKey != KeyCount)
	{
		_DragAxis = axis;
		return true;
	}
	if (_GizmoMode != Rotate && axis != GizmoCenter && !axisParam(_DragGizmo.getPos(), getAxis(_DragGizmo, axis), x, y, _DragStartParam))
		return false;
	_DragAxis = axis;
	_DragStartX = x;
	_DragStartY = y;
	if (_GizmoMode == Rotate)
		startDragTurn(x, y);
	return true;
}

/** How far either drag went from its start: the way along the axis, the angle or the scale factor. A free move goes by
  * the surface under the pointer instead. Without a view ray (over the world map) there is none, and the objects keep
  * their last place.
  */
bool CWorldBuilder::getDragAmount(sint32 x, sint32 y, float &amount)
{
	if (_DragKey != KeyCount)
	{
		amount = _GizmoMode == Scale ? powf(_DragKeyStep, (float)_DragKeySteps) : _DragKeyStep * (float)_DragKeySteps;
		return true;
	}
	bool ctrl = R2::CTool::isCtrlDown();
	if (_GizmoMode == Rotate)
	{
		if (!updateDragTurn(x, y))
			return false;
		// the turn goes by its own step, whether the grid is on or not; Ctrl leaves the step out
		amount = ctrl ? _DragTurn : snapValue(_DragTurn, _RotateStep * (float)Pi / 180.f);
		return true;
	}
	if (_DragAxis == GizmoCenter)
	{
		uint32 w, h;
		R2::CTool::getScreenSize(w, h);
		amount = 1.f + (float)(x - _DragStartX) / (float)w * ScreenScaleFactor;
		return true;
	}
	float param;
	if (!axisParam(_DragGizmo.getPos(), getAxis(_DragGizmo, _DragAxis), x, y, param))
		return false;
	amount = param - _DragStartParam;
	if (_GizmoMode == Scale)
		amount = 1.f + amount / _DragGizmoSize;
	else if (_Snap != ctrl)
		amount = snapValue(amount, _MoveStep);
	return true;
}

/** Each box is set from its start at every step. Only the selected scene shapes' boxes change: no follower, no
  * object or vertex snap, as the shapes stay where they are.
  */
void CWorldBuilder::startCollisionDrag(sint axis, sint32 x, sint32 y)
{
	// pickGizmoAxis found the gizmo, so there is a target
	getCollisionGizmo(_DragGizmo, _DragGizmoSize);
	if (!startDragParam(axis, x, y))
		return;
	// a collision drag moves no object: all of it goes by _CollisionStart
	_DragStart.clear();
	_DragStartRead.clear();
	_CollisionStart.clear();
	if (_GizmoMode == Scale)
	{
		std::vector<CDecorIG> igs;
		getDecorIGs(igs);
		readSizeStarts(igs);
	}
	_DragSized = _Sized;
	std::vector<CObjectId> targets;
	getCollisionTargets(targets);
	for (uint i = 0; i < targets.size(); ++i)
	{
		CTransform t;
		CCollision collision;
		// a size takes those that are off along, so the number holds for all of them
		if (isCollisionTarget(targets[i], _GizmoMode != Scale, t, collision))
			_CollisionStart[targets[i]] = std::make_pair(t, collision);
	}
	_DragFollowers.clear();
	_DragFollowStart.clear();
	_SnapPoints.clear();
	_CollisionTooLarge = false;
	_Drag = GizmoDrag;
	// the center handle carries the surface point the pointer starts on
	_DragMoveFrom = _DragGizmo.getPos();
	CVector surface;
	if (_GizmoMode == Move && axis == GizmoCenter && raySurface(x, y, surface))
		_DragMoveFrom = surface;
}

void CWorldBuilder::updateCollisionDrag(sint32 x, sint32 y)
{
	bool freeMove = _GizmoMode == Move && _DragAxis == GizmoCenter;
	float amount = 0.f;
	CVector surface;
	if (freeMove ? !raySurface(x, y, surface) : !getDragAmount(x, y, amount))
		return;

	// a move: the same offset for every box; the center handle puts the last box's base on the surface under the
	// pointer, so PACS snaps it to that floor, and the others keep their height to it
	CVector move = CVector::Null;
	if (_GizmoMode == Move && !freeMove)
	{
		move = getAxis(_DragGizmo, _DragAxis) * amount;
	}
	else if (freeMove)
	{
		// the gizmo's box, the last selected one with a start (a shape scaled to 0 is one too): hiding it during the
		// drag takes it out of the selection
		std::vector<CObjectId> list;
		const std::vector<CObjectId> &objects = withMembers(_Selection, list);
		sint i = (sint)objects.size() - 1;
		while (i >= 0 && !_CollisionStart.count(objects[i]))
			--i;
		if (i < 0)
			return;
		const std::pair<CTransform, CCollision> &last = _CollisionStart[objects[i]];
		CVector base = last.first.Pos + last.second.Pos;
		CVector to = base + surface - _DragMoveFrom;
		if (_Snap != R2::CTool::isCtrlDown())
			to.set(snapValue(to.x, _MoveStep), snapValue(to.y, _MoveStep), to.z);
		move.set(to.x - base.x, to.y - base.y, surface.z - base.z);
	}

	if (_GizmoMode == Scale)
	{
		_Sized = _DragSized;
		float *size[3] = { &_Sized.BoxSize.x, &_Sized.BoxSize.y, &_Sized.BoxSize.z };
		for (uint a = 0; a < 3; ++a)
		{
			if ((sint)a == _DragAxis || (_DragAxis == GizmoCenter && a < 2))
				*size[a] = roundedSize(*size[a] * std::max(MinScaleFactor, amount));
		}
	}
	for (TCollisionStarts::const_iterator it = _CollisionStart.begin(); it != _CollisionStart.end(); ++it)
	{
		const CCollision &start = it->second.second;
		const CSizeStart *sizeStart = _GizmoMode == Scale ? findSizeStart(it->first) : NULL;
		CCollision collision = start;
		if (_GizmoMode == Move)
			collision.Pos += move;
		else if (_GizmoMode == Rotate)
			collision.Orientation += amount;
		else if (sizeStart)
			takeSizedAxes(collision.Size, sizedCollision(it->first, *sizeStart, it->second.first).Size, _DragSized.BoxSize, _Sized.BoxSize);
		// a turn changes the extents too
		if (_GizmoMode != Move && !_CollisionTooLarge && !(collision == start) && collisionTooLarge(collision.Size, collision.Orientation))
		{
			_CollisionTooLarge = true;
			displayWarning("uiWbCollisionTooLarge");
		}
		// a stored heading out of (-pi, pi] stays as it is until the drag turns it
		changeCollision(it->first, collision, _GizmoMode == Rotate && amount != 0.f);
	}
}

void CWorldBuilder::updateDrag(sint32 x, sint32 y)
{
	if (_CollisionMode)
	{
		updateCollisionDrag(x, y);
		return;
	}
	bool snap = _Snap != R2::CTool::isCtrlDown();
	CVector origin = _DragGizmo.getPos();

	// free move: the pivot follows the pointer on the surface under it; over the sky it keeps its last place
	// a pivot snap is applied after the vertex snap, which it must not preempt
	CVector surfacePos, pivotPos, normal = CVector::K;
	bool pivotHit = false, onSurface = false;
	float amount = 0.f;
	if (_GizmoMode == Move && _DragAxis == GizmoCenter)
	{
		pivotHit = _ObjectSnap && snapToObject(x, y, pivotPos);
		bool onObject;
		onSurface = raySurface(x, y, surfacePos, _SurfaceSnap && _AlignToNormal ? &normal : NULL, &onObject);
		if (onSurface)
		{
			if (snap && !_SurfaceSnap)
			{
				CVector grid(snapValue(surfacePos.x + _DragSnapOffset.x, _MoveStep) - _DragSnapOffset.x,
					snapValue(surfacePos.y + _DragSnapOffset.y, _MoveStep) - _DragSnapOffset.y, surfacePos.z);
				// On an object or a mesh the grid point keeps the height under the pointer. On the ground a slope up
				// to 45 degrees rises at most the distance to the grid point, while past an edge the ground may lie a
				// whole step lower; of a floor above in that reach and the one at the pointer's height, the nearer is
				// taken.
				if (!onObject)
				{
					float reach = (grid - surfacePos).norm() + GroundSearchMargin;
					CVector bottom = grid - CVector::K * std::max(reach, _MoveStep);
					CVector ground, below;
					bool hit = rayGround(grid + CVector::K * reach, bottom, ground);
					if (rayGround(grid + CVector::K * GroundSearchMargin, bottom, below)
						&& (!hit || fabs(below.z - grid.z) < fabs(ground.z - grid.z)))
					{
						ground = below;
						hit = true;
					}
					if (hit)
						grid.z = ground.z;
				}
				surfacePos = grid;
			}
		}
		else if (pivotHit)
			surfacePos = pivotPos - _DragSnapOffset;
		else
			return;
	}
	else if (!getDragAmount(x, y, amount))
		return;
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	TLinkChildren children;
	getLinkChildren(children);

	// a move along an axis: the same offset for everything it moves
	CVector axisMove = CVector::Null;
	if (_GizmoMode == Move && _DragAxis != GizmoCenter)
		axisMove = getAxis(_DragGizmo, _DragAxis) * amount;

	// the pivot alone: the custom one, or a builder pivot without its members
	if (movesPivot())
	{
		CVector pos = _DragAxis != GizmoCenter ? origin + axisMove : (pivotHit ? pivotPos : surfacePos);
		if (movesPivotOnly())
		{
			CTransform t = _DragStart[0];
			// the gizmo's place is rounded, which is no move
			_PivotPut = pos != origin;
			if (_PivotPut)
				t.Pos = pos;
			setTransform(igs, _Selection[0], t);
		}
		else
		{
			_CustomPivot = CVectorD(pos);
		}
		return;
	}

	float factor = _GizmoMode == Scale ? std::max(MinScaleFactor, amount) : 1.f;
	_DragFactor = factor;
	const bool sizes = _GizmoMode == Scale && _DragAxis == GizmoCenter;
	if (sizes)
	{
		_Sized = _DragSized;
		_Sized.scale(origin, _DragSized.Size * factor);
	}
	CQuat rotation;
	if (_GizmoMode == Rotate)
		rotation = CQuat(CAngleAxis(getAxis(_DragGizmo, _DragAxis), amount));

	std::vector<CTransform> moved(_Selection.size()), before(_Selection.size());
	// the selected objects that fail this frame, and so the followers whose chain runs through them
	std::set<CObjectId> failed;
	for (uint i = 0; i < _Selection.size(); ++i)
	{
		if (!_DragStartRead[i] || !canTransform(igs, _Selection[i]))
			failed.insert(_Selection[i]);
		if (!_DragStartRead[i])
			continue;
		// the previous frame's place, which a refused snap correction puts back
		getTransform(resolve(igs, _Selection[i]), before[i]);
		const CTransform &start = _DragStart[i];
		CTransform &t = moved[i];
		t = start;

		if (_GizmoMode == Move)
		{
			if (_DragAxis != GizmoCenter)
			{
				t.Pos = start.Pos + axisMove;
			}
			else
			{
				t.Pos = start.Pos + (surfacePos - _DragMoveFrom);
				if (onSurface && _SurfaceSnap && _AlignToNormal)
				{
					// from the up of the object as the drag started, so an aligned object does not tilt again
					t.Rot = alignedToNormal(start.Rot, normal);
					if (hasOwnMiddle())
						t.Pos = (CVectorD(t.Pos) + getOwnMiddle(_Selection[i], start) + CVectorD(surfacePos - _DragMoveFrom) - getOwnMiddle(_Selection[i], t)).asVector();
				}
			}
		}
		else if (_GizmoMode == Rotate)
		{
			t = turnedTransform(_Selection[i], start, origin, rotation);
		}
		else if (sizes)
		{
			t = sizedTransform(_Selection[i], start);
		}
		else
		{
			t = scaledTransform(_Selection[i], start, _DragGizmo, _DragAxis, factor);
		}
		if (_GizmoMode != Move && !sizes && hasOwnMiddle())
			t = aboutOwnMiddle(_Selection[i], t);
		if (failed.count(_Selection[i]))
			continue;
		if (!setTransformWithChildren(igs, children, _Selection[i], t, _DragFixed, sizes, &start))
			failed.insert(_Selection[i]);
		else if (sizes)
			setSizedCollision(_Selection[i]);
	}
	std::vector<CTransform> scaled;
	for (uint i = 0; i < _DragFollowers.size() && _GizmoMode == Scale; ++i)
	{
		scaled.push_back(sizes ? sizedTransform(_DragFollowers[i], _DragFollowStart[i]) :
			scaledTransform(_DragFollowers[i], _DragFollowStart[i], _DragGizmo, _DragAxis, factor));
		if (!isWritable(scaled[i].Pos) || !isWritable(scaled[i].Scale) || !canTransform(igs, _DragFollowers[i]))
			failed.insert(_DragFollowers[i]);
	}
	// the followers come in id order, not chain order: each one is judged by its whole chain up to the selection
	for (uint i = 0; i < scaled.size(); ++i)
	{
		if (hasFailedAbove(_DragFollowers[i], failed) ||
			!setTransformWithChildren(igs, children, _DragFollowers[i], scaled[i], _DragFixed, sizes, &_DragFollowStart[i]))
		{
			_DragFailed.insert(_DragFollowers[i]);
			continue;
		}
		_DragFailed.erase(_DragFollowers[i]);
		if (sizes)
			setSizedCollision(_DragFollowers[i]);
	}

	// the vertices are taken as the objects stand now, after the surface, the grid and the slope
	if (_GizmoMode != Move || _DragAxis != GizmoCenter)
		return;
	CVector correction;
	if (_VertexSnap)
	{
		_VertexPair = findVertexPair(igs, _PairFrom, _PairTo);
		_VertexJoined = _VertexPair && (_PairTo - _PairFrom).norm() < _VertexRadius * ObjectSnapPixels / VertexPreviewPixels;
	}
	if (_VertexJoined)
		correction = _PairTo - _PairFrom;
	else if (pivotHit)
		correction = pivotPos - _DragSnapOffset - surfacePos;
	else
		return;
	for (uint i = 0; i < _Selection.size(); ++i)
	{
		if (failed.count(_Selection[i]))
			continue;
		moved[i].Pos += correction;
		// a frame counts only with its snapped place written: else the object stays where the last frame put it
		if (!setTransformWithChildren(igs, children, _Selection[i], moved[i], _Selection, false, &_DragStart[i]))
			setTransformWithChildren(igs, children, _Selection[i], before[i], _Selection, false, &_DragStart[i]);
	}
	_PairFrom += correction;
}

// the linked children that move with the selection, and their transforms now
void CWorldBuilder::getFollowers(const std::vector<CDecorIG> &igs, std::vector<CObjectId> &ids, std::vector<CTransform> &transforms) const
{
	ids.clear();
	transforms.clear();
	for (std::map<CObjectId, CLink>::const_iterator it = _Links.begin(); it != _Links.end(); ++it)
	{
		CTransform t;
		if (isSelected(it->first) || !followsSelection(it->first))
			continue;
		// a door part and the links below it do not follow (setTransformWithChildren), so a scale neither moves nor
		// judges them
		bool door = isDoorPart(igs, it->first);
		for (std::map<CObjectId, CLink>::const_iterator up = it; !door && up != _Links.end() && !isSelected(up->second.Parent); up = _Links.find(up->second.Parent))
			door = isDoorPart(igs, up->second.Parent);
		if (!door && getTransform(resolve(igs, it->first), t))
		{
			ids.push_back(it->first);
			transforms.push_back(t);
		}
	}
}

// A collision-only edit moves nothing: the link offsets it would compute again could clear a child's Pending.
bool CWorldBuilder::movesObjects(const CEdit &edit)
{
	for (uint i = 0; i < edit.Objects.size(); ++i)
	{
		if (!(edit.Before[i] == edit.After[i]))
			return true;
	}
	return false;
}

/** A move of the selection is kept with the children that moved along, so undo and redo do not depend on the
  * links made later; a scale of a builder pivot about itself moves its members only. A click on the gizmo without
  * a move is no edit.
  */
bool CWorldBuilder::pushTransformEdit(CEdit &edit, const std::vector<CObjectId> &followers, const std::vector<CTransform> &followStart,
	const CSelectionSize *before, bool about)
{
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	for (uint i = 0; i < followers.size(); ++i)
	{
		// a drag's follower that fails at its end keeps the last transform the drag wrote
		CTransform t;
		std::map<CObjectId, CTransform>::const_iterator last = _DragLastGood.find(followers[i]);
		bool read = getTransform(resolve(igs, followers[i]), t);
		if (last != _DragLastGood.end() && (!read || _DragFailed.count(followers[i])))
			t = last->second;
		else if (!read)
			continue;
		if (t == followStart[i])
			continue;
		edit.Objects.push_back(followers[i]);
		edit.Before.push_back(followStart[i]);
		edit.After.push_back(t);
		std::map<CObjectId, CLink>::const_iterator link = _Links.find(followers[i]);
		if (link != _Links.end() && link->second.Parent.Type != Pivot)
			edit.Followers.push_back(followers[i]);
	}
	bool changed = edit.HandBefore != edit.HandAfter;
	for (uint i = 0; i < edit.Objects.size(); ++i)
	{
		TCollisionStarts::const_iterator start = _CollisionStart.find(edit.Objects[i]);
		CCollision collision = getCollision(edit.Objects[i]);
		edit.ColBefore.push_back(start != _CollisionStart.end() ? start->second.second : collision);
		edit.ColAfter.push_back(collision);
		changed = changed || !(edit.Before[i] == edit.After[i]) || !(edit.ColBefore[i] == collision);
	}
	_CollisionStart.clear();
	if (!changed)
		return false;
	edit.About = about;
	edit.SizeBefore = before ? *before : _Sized;
	if (!before)
		takeSizeEdit(edit, false);
	takeMiddle(igs, edit, false, about && pivotInUse() == PivotCenter);
	edit.SizeAfter = _Sized;
	if (movesObjects(edit))
		updateLinkOffsets(edit.Objects);
	// a builder pivot moved without any of its members, also one that has none: Ark's Cancel brings the members back but
	// not the pivot, so its loaded pose moves with it. Undo and redo go by this record, not by the links then.
	for (uint i = 0; i < edit.Objects.size(); ++i)
	{
		const CObjectId &pivot = edit.Objects[i];
		if (pivot.Type != Pivot || edit.Before[i] == edit.After[i])
			continue;
		bool members = false;
		for (uint k = 0; k < edit.Objects.size() && !members; ++k)
			members = edit.Objects[k].Type != Pivot && !(edit.Before[k] == edit.After[k]) && linkRoot(edit.Objects[k]) == pivot;
		if (!members)
		{
			edit.PivotsAlone.insert(pivot.Group);
			movePivotLoaded(pivot.Group, edit.Before[i], edit.After[i]);
		}
	}
	pushEdit(edit);
	for (uint i = 0; i < edit.Objects.size(); ++i)
		shapeEdited(edit.Objects[i]);
	takeLast(edit);
	callWorldBuilderLua("updateForm");
	// a gizmo drag resolves in stopDrag
	runDueResolve();
	return true;
}

// a child moved on its own keeps its new place relative to its parent; a pending link is judged by resolveLinks only,
// as an end not loaded or a child that is no longer the linked one (linkToPivot) would join on the next move
void CWorldBuilder::updateLinkOffset(const CObjectId &child)
{
	std::map<CObjectId, CLink>::iterator link = _Links.find(child);
	CTransform t, parent;
	if (link == _Links.end())
		return;
	if (!isDecorFinal(link->second.Parent) && !link->second.NonFinalParent)
	{
		link->second.NonFinalParent = true;
		_ResolveDue = true;
	}
	if (!isPending(child, link->second) && getTransform(child, t) && getTransform(link->second.Parent, parent))
		link->second.Offset = getWorldMatrix(link->second.Parent, parent).inverted() * getWorldMatrix(child, t);
}

// also a child that stayed while its parent changed: one turned against a one-axis scale of its parent
void CWorldBuilder::updateLinkOffsets(const std::vector<CObjectId> &objects)
{
	for (std::map<CObjectId, CLink>::iterator it = _Links.begin(); it != _Links.end(); ++it)
	{
		if (std::find(objects.begin(), objects.end(), it->first) != objects.end() ||
			std::find(objects.begin(), objects.end(), it->second.Parent) != objects.end())
			updateLinkOffset(it->first);
	}
}

void CWorldBuilder::endDrag()
{
	if (_CollisionMode)
	{
		std::vector<CObjectId> boxes;
		for (TCollisionStarts::const_iterator it = _CollisionStart.begin(); it != _CollisionStart.end(); ++it)
		{
			// one deleted during the drag has no box left
			if (getShapeIdx(it->first) >= 0)
				boxes.push_back(it->first);
		}
		// the drag has told a box that grew too large (updateCollisionDrag)
		if (!pushCollisionEdit(boxes, false, _GizmoMode == Scale ? &_DragSized : NULL))
			keepBoxSize(_Sized.BoxSize, _DragSized.BoxSize);
		return;
	}
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	addDragFailures(igs);
	CEdit edit;
	edit.Kind = CEdit::Transform;
	for (uint i = 0; i < _Selection.size(); ++i)
	{
		// a builder pivot scaled about itself stays, and the edit is still one of its group (dropEdits)
		CTransform t;
		TCollisionStarts::const_iterator col = _CollisionStart.find(_Selection[i]);
		bool collisionChanged = col != _CollisionStart.end() && !(col->second.second == getCollision(_Selection[i]));
		if (!_DragStartRead[i] || !getTransform(resolve(igs, _Selection[i]), t) ||
			(t == _DragStart[i] && !collisionChanged && _Selection[i].Type != Pivot))
			continue;
		edit.Objects.push_back(_Selection[i]);
		edit.Before.push_back(_DragStart[i]);
		edit.After.push_back(t);
	}
	const bool pivotOnly = movesPivot() && movesPivotOnly() && _PivotPut;
	if (pivotOnly)
		setPivotByHand(_Selection[0].Group, true, edit);
	if (!pushTransformEdit(edit, _DragFollowers, _DragFollowStart, _GizmoMode == Scale && _DragAxis == GizmoCenter ? &_DragSized : NULL,
		_GizmoMode != Move))
	{
		_Sized = _DragSized;
		if (pivotOnly)
			setPivotByHand(_Selection[0].Group, edit.HandBefore, edit);
	}
}

// ***************************************************************************
// undo
// ***************************************************************************

// a save reads a shape from its instance (SceneEditor:mergeRows), so the Lua side only marks its group for it
void CWorldBuilder::shapeEdited(const CObjectId &id) const
{
	sint32 idx = getShapeIdx(id);
	if (id.Type == SceneShape && idx >= 0)
		callWorldBuilderLua("shapeEdited", idx);
}

void CWorldBuilder::CEdit::addRecord(const CObjectId &id, bool restore)
{
	Objects.push_back(id);
	Records.push_back(std::string());
	Restores.push_back(restore);
}

void CWorldBuilder::CEdit::eraseObject(uint i)
{
	if (Objects[i].Type == Pivot)
		PivotsAlone.erase(Objects[i].Group);
	// a save may give its db_id to another object of the step
	Followers.erase(std::remove(Followers.begin(), Followers.end(), Objects[i]), Followers.end());
	Objects.erase(Objects.begin() + i);
	if (Kind == Group)
		Parents.erase(Parents.begin() + i);
	if (Kind == Transform)
	{
		Before.erase(Before.begin() + i);
		After.erase(After.begin() + i);
		ColBefore.erase(ColBefore.begin() + i);
		ColAfter.erase(ColAfter.begin() + i);
	}
	else if (hasRecords())
	{
		Records.erase(Records.begin() + i);
		Restores.erase(Restores.begin() + i);
	}
}

static void replaceIds(std::vector<CWorldBuilder::CObjectId> &objects, const std::map<CWorldBuilder::CObjectId, CWorldBuilder::CObjectId> &ids)
{
	for (uint i = 0; i < objects.size(); ++i)
	{
		std::map<CWorldBuilder::CObjectId, CWorldBuilder::CObjectId>::const_iterator id = ids.find(objects[i]);
		if (id != ids.end())
			objects[i] = id->second;
	}
}

void CWorldBuilder::CEdit::replaceIds(const std::map<CObjectId, CObjectId> &ids)
{
	::replaceIds(Objects, ids);
	::replaceIds(Parents, ids);
	::replaceIds(Followers, ids);
	for (std::map<CObjectId, CObjectId>::const_iterator id = ids.begin(); id != ids.end(); ++id)
	{
		if (id->first.Type != Pivot)
			continue;
		const std::string &from = id->first.Group, &to = id->second.Group;
		if (PivotsAlone.erase(from))
			PivotsAlone.insert(to);
		if (Ended.erase(from))
			Ended.insert(to);
		if (HandPivot == from)
			HandPivot = to;
	}
}

void CWorldBuilder::replaceIds(const std::map<CObjectId, CObjectId> &ids)
{
	::replaceIds(_Selection, ids);
	::replaceIds(_SizeSelection, ids);
	std::set<CSizeStarts *> starts;
	getSizeStarts(starts);
	for (std::set<CSizeStarts *>::const_iterator s = starts.begin(); s != starts.end(); ++s)
	{
		std::map<CObjectId, CSizeStart> replaced;
		for (std::map<CObjectId, CSizeStart>::const_iterator it = (*s)->Objects.begin(); it != (*s)->Objects.end(); ++it)
		{
			std::map<CObjectId, CObjectId>::const_iterator id = ids.find(it->first);
			replaced[id != ids.end() ? id->second : it->first] = it->second;
		}
		(*s)->Objects.swap(replaced);
	}
	std::vector<CEdit> *stacks[2] = { &_Undo, &_Redo };
	for (uint s = 0; s < 2; ++s)
	{
		for (uint i = 0; i < stacks[s]->size(); ++i)
			(*stacks[s])[i].replaceIds(ids);
	}
}

void CWorldBuilder::pushEdit(const CEdit &edit)
{
	std::vector<CEdit> dropped;
	dropped.swap(_Redo);
	pushStep(_Undo, edit);
	forgetDroppedShapes(dropped);
}

void CWorldBuilder::pushStep(std::vector<CEdit> &stack, const CEdit &edit)
{
	stack.push_back(edit);
	if (stack.size() <= MaxEditSteps)
		return;
	std::vector<CEdit> dropped(stack.begin(), stack.end() - MaxEditSteps);
	stack.erase(stack.begin(), stack.end() - MaxEditSteps);
	forgetDroppedShapes(dropped);
}

/** A new shape that is gone and that no step left can bring back is never posted: its pose for a reset, its links and
  * its hidden entry go now, before the save that would find it unposted (onSaveMerge), as the history no longer
  * bounds them; its children stay in its builder group, on the pivot. Its db_id is given again after a reload.
  */
void CWorldBuilder::forgetDroppedShapes(const std::vector<CEdit> &dropped)
{
	std::set<CObjectId> forgotten;
	for (uint s = 0; s < dropped.size(); ++s)
	{
		forgetKeptGroups(dropped[s]);
		std::vector<CObjectId> named = dropped[s].Objects;
		named.insert(named.end(), dropped[s].Parents.begin(), dropped[s].Parents.end());
		for (uint i = 0; i < named.size(); ++i)
		{
			const CObjectId &id = named[i];
			if (id.Type != SceneShape || id.Scene != _SceneId || _ShapeIdx.count(id) || _MissingShapes.count(id) || inHistory(id)
				|| !callWorldBuilderLua("forgetNewShape", id.Group, id.Index))
				continue;
			_NewShapes.erase(id);
			_HiddenObjects.erase(id);
			_ProvisionalShapes.erase(id);
			forgotten.insert(id);
		}
	}
	// no read ran since the step that made a child pending, so its link may hold a stale place: the child is told by
	// what it is
	if (!forgotten.empty())
		unlinkReplaced(forgotten, true);
}

void CWorldBuilder::forgetKeptGroups(const CEdit &edit)
{
	for (std::map<CObjectId, CLink>::iterator it = _Links.begin(); it != _Links.end(); )
	{
		if (it->second.Parent.Type == Pivot && edit.Pivots.count(it->second.Parent.Group))
			_Links.erase(it++);
		else
			++it;
	}
}

bool CWorldBuilder::inHistory(const CObjectId &id) const
{
	const std::vector<CEdit> *stacks[2] = { &_Undo, &_Redo };
	for (uint s = 0; s < 2; ++s)
	{
		for (uint i = 0; i < stacks[s]->size(); ++i)
		{
			const std::vector<CObjectId> &objects = (*stacks[s])[i].Objects, &parents = (*stacks[s])[i].Parents;
			if (std::find(objects.begin(), objects.end(), id) != objects.end() || std::find(parents.begin(), parents.end(), id) != parents.end())
				return true;
		}
	}
	return false;
}

void CWorldBuilder::applyEdit(CEdit &edit, bool undo)
{
	if (edit.Kind == CEdit::Group || edit.Kind == CEdit::Rename)
	{
		applyGroupEdit(edit, undo);
		return;
	}
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	// the children that moved along are objects of the edit; one linked later stays where it is
	std::vector<CObjectId> fixed = edit.Objects;
	TLinkChildren children;
	getLinkChildren(children);
	for (uint i = 0; i < edit.Objects.size() && edit.Kind == CEdit::Transform; ++i)
	{
		std::pair<TLinkChildren::const_iterator, TLinkChildren::const_iterator> range = children.equal_range(edit.Objects[i]);
		for (TLinkChildren::const_iterator it = range.first; it != range.second; ++it)
		{
			if (std::find(fixed.begin(), fixed.end(), it->second) == fixed.end())
				fixed.push_back(it->second);
		}
	}
	// a size of an earlier selection is one of this selection too where it takes in all of it
	const CSelectionSize &from = undo ? edit.SizeAfter : edit.SizeBefore, &to = undo ? edit.SizeBefore : edit.SizeAfter;
	bool sizes = edit.Kind == CEdit::Transform && to.Selection != _Sized.Selection && to.Starts && to.Starts == from.Starts;
	if (sizes)
	{
		readSizeStarts(igs);
		for (std::map<CObjectId, CSizeStart>::const_iterator it = _Sized.Starts->Objects.begin(); it != _Sized.Starts->Objects.end(); ++it)
		{
			std::map<CObjectId, CSizeStart>::const_iterator sized = to.Starts->Objects.find(it->first);
			sizes = sizes && sized != to.Starts->Objects.end() && sized->second.OwnBox == it->second.OwnBox;
		}
	}
	for (uint i = 0; i < edit.Objects.size(); ++i)
	{
		const CObjectId &id = edit.Objects[i];
		if (edit.Kind == CEdit::Transform)
		{
			// a collision-only edit sets no shape: the euler angles written again could move it in the last bits
			CCollision collision = getCollision(id);
			if (!(edit.Before[i] == edit.After[i]))
				setTransformWithChildren(igs, children, id, undo ? edit.Before[i] : edit.After[i], fixed, true);
			// A collision the edit did not change keeps what was done to it since, as the shape's follow carried
			// it; one untouched since stays where the edit left it, as after a reset that put it back at its start.
			if (!(edit.ColBefore[i] == edit.ColAfter[i]) || collision == edit.ColBefore[i])
			{
				const CTransform &pose = undo ? edit.Before[i] : edit.After[i];
				CCollision box = undo ? edit.ColBefore[i] : edit.ColAfter[i];
				// after a save that stored the shape without its mirror it does not come back (storableTransform): the box
				// stands under the shape as it is
				CTransform now;
				if (isMirrored(pose.Scale) && getTransform(id, now) && !isMirrored(now.Scale))
					box = followCollision(id, pose, box, now, true);
				setCollision(id, box);
			}
			shapeEdited(id);
			continue;
		}
		bool remove = edit.removes(i, undo);
		if (id.Type == Decor)
		{
			setDecorRemoved(igs, id, remove);
		}
		else if (remove)
		{
			sint32 idx = getShapeIdx(id);
			// the record lets undo create the shape again with all its properties
			if (idx >= 0)
				edit.Records[i] = callWorldBuilderLua("removeShape", idx);
		}
		else if (!edit.Records[i].empty())
		{
			callWorldBuilderLua("restoreShape", edit.Records[i]);
		}
	}
	for (std::set<std::string>::const_iterator it = edit.PivotsAlone.begin(); it != edit.PivotsAlone.end(); ++it)
	{
		uint i = (uint)(std::find(edit.Objects.begin(), edit.Objects.end(), pivotId(*it)) - edit.Objects.begin());
		movePivotLoaded(*it, undo ? edit.After[i] : edit.Before[i], undo ? edit.Before[i] : edit.After[i]);
	}
	std::map<std::string, CPivot>::iterator byHand = _Pivots.find(edit.HandPivot);
	if (byHand != _Pivots.end())
		byHand->second.ByHand = undo ? edit.HandBefore : edit.HandAfter;
	_CollisionStart.clear();
	readSceneEditor();
	// a shape the step took away is not selected any more
	for (uint i = 0; edit.hasRecords() && i < edit.Objects.size(); ++i)
	{
		if (edit.Objects[i].Type == SceneShape && edit.removes(i, undo) && getShapeIdx(edit.Objects[i]) < 0)
			unselect(edit.Objects[i]);
	}
	if (edit.hasRecords())
		unselectHidden();
	// once every object of the edit stands at its place
	if (edit.Kind == CEdit::Transform && movesObjects(edit))
		updateLinkOffsets(edit.Objects);
	if (edit.Kind == CEdit::Transform && to.Selection == _Sized.Selection)
	{
		_Sized = to;
	}
	else if (sizes)
	{
		_Sized.Origin = to.Origin + (_Sized.Origin - from.Origin) * ((double)to.Size / from.Size);
		_Sized.Size = roundedSize(_Sized.Size * to.Size / from.Size);
		_Sized.BoxSize.set(roundedSize(_Sized.BoxSize.x * to.BoxSize.x / from.BoxSize.x), roundedSize(_Sized.BoxSize.y * to.BoxSize.y / from.BoxSize.y),
			roundedSize(_Sized.BoxSize.z * to.BoxSize.z / from.BoxSize.z));
	}
	else if (edit.Kind == CEdit::Transform)
	{
		takeSizeEdit(edit, undo);
	}
	if (edit.Kind == CEdit::Transform)
		takeMiddle(igs, edit, undo, to.Selection == _Sized.Selection);
	if (edit.Kind == CEdit::Transform || (edit.Kind == CEdit::Add && !undo))
		takeLast(edit);
	callWorldBuilderLua("updateForm");
}

// the history mixes decor and the scene shapes of earlier groups in edit: a step runs whole or not at all
bool CWorldBuilder::allowsEdit(const CEdit &edit) const
{
	for (uint i = 0; i < edit.Objects.size(); ++i)
	{
		// the nothing of a Detach
		if (edit.Objects[i] == pivotId(std::string()))
			continue;
		// a held group takes no step, also one Take theirs pushed during the hold
		if (!isInEditGroup(edit.Objects[i]) || !allowsEdit(edit.Objects[i]))
			return false;
	}
	return true;
}

/** Applies the last step of from and moves it to to. A shape whose restore or removal failed stays in from with its
  * record, as a step of its own: the other direction then takes back only the shapes that went this way, and the next
  * new step does not drop the record with the redo stack. Only scene shapes have a record and a runtime id.
  */
void CWorldBuilder::applyLastEdit(std::vector<CEdit> &from, std::vector<CEdit> &to, bool undo)
{
	if (from.empty() || _Drag == GizmoDrag || !canChange() || !allowsEdit(from.back()))
		return;
	CEdit edit = from.back();
	from.pop_back();
	// the Lua refuses to restore a shape whose db_id is loaded again since (WorldBuilder:restoreShape): the id then
	// names that other shape, which the step's other direction would remove
	std::vector<bool> loaded(edit.Objects.size(), false);
	for (uint i = 0; edit.hasRecords() && i < edit.Objects.size(); ++i)
		loaded[i] = !edit.removes(i, undo) && !edit.Records[i].empty() && getShapeIdx(edit.Objects[i]) >= 0;
	applyEdit(edit, undo);
	// applyEdit read the index again: a shape restoreShape created is in it, whatever its Lua did after that
	CEdit notApplied;
	notApplied.Kind = edit.Kind;
	for (sint i = (sint)edit.Objects.size() - 1; edit.hasRecords() && i >= 0; --i)
	{
		bool applied = edit.removes(i, undo) ? getShapeIdx(edit.Objects[i]) < 0 : edit.Records[i].empty() || (!loaded[i] && getShapeIdx(edit.Objects[i]) >= 0);
		if (!applied)
		{
			notApplied.Objects.insert(notApplied.Objects.begin(), edit.Objects[i]);
			notApplied.Records.insert(notApplied.Records.begin(), edit.Records[i]);
			notApplied.Restores.insert(notApplied.Restores.begin(), edit.Restores[i]);
			edit.eraseObject(i);
		}
	}
	if (!notApplied.Objects.empty())
		from.push_back(notApplied);
	if (!edit.Objects.empty())
		pushStep(to, edit);
	onChange();
	runDueResolve();
}

void CWorldBuilder::undo()
{
	applyLastEdit(_Undo, _Redo, true);
}

void CWorldBuilder::redo()
{
	applyLastEdit(_Redo, _Undo, false);
}

// ***************************************************************************
// commands
// ***************************************************************************

void CWorldBuilder::deleteSelection()
{
	if (!allowsSelectionEdit())
		return;
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	if (!areGroupsLoaded(igs))
		return;
	std::vector<CObjectId> list;
	const std::vector<CObjectId> &objects = withMembers(_Selection, list);
	std::set<CObjectId> left;
	for (uint i = 0; i < objects.size(); ++i)
	{
		if (objects[i].Type == Decor ? !isDecorRemoved(objects[i]) : getShapeIdx(objects[i]) >= 0)
			left.insert(linkRoot(objects[i]));
	}
	// a removed decor object is restored by deleting it again, in the one step of the Delete; one of a selected builder
	// group only once nothing else of the group is left to delete
	CEdit edit;
	edit.Kind = CEdit::Remove;
	for (uint i = 0; i < objects.size(); ++i)
	{
		const CObjectId &id = objects[i];
		bool removed = isDecorRemoved(id);
		if ((id.Type == Decor || getShapeIdx(id) >= 0) && !(removed && !isSelected(id) && left.count(linkRoot(id))))
			edit.addRecord(id, removed);
	}
	clearSelection();
	if (!edit.Objects.empty())
		applyEdit(edit, false);
	// a scene shape whose record removeShape could not write is still there: no step for it, and none clears redo
	for (sint i = (sint)edit.Objects.size() - 1; i >= 0; --i)
	{
		if (edit.Objects[i].Type == SceneShape && edit.Records[i].empty())
			edit.eraseObject(i);
	}
	if (!edit.Objects.empty())
		pushEdit(edit);
	onChange();
}

void CWorldBuilder::takeFromGround(const std::vector<CDecorIG> &igs, const std::vector<CObjectId> &moving, std::vector<CObjectRef> &shapes)
{
	getCameraShapes(shapes);
	for (sint i = (sint)shapes.size() - 1; i >= 0; --i)
	{
		if (std::find(moving.begin(), moving.end(), shapes[i].Id) != moving.end())
			shapes.erase(shapes.begin() + i);
	}
	takeCollisions(igs, moving);
}

/** The selection with its followers in front of the character, its nearest side BringDistance away: on the surface that
  * looks up there and lies nearest to the height of the feet, or at that height where none is within reach (the edge of a
  * platform). Everything keeps its place in the whole.
  */
void CWorldBuilder::bringSelection()
{
	if (_Selection.empty() || !allowsSelectionEdit())
		return;
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	if (!isSelectionLoaded(igs))
		return;
	std::vector<CObjectId> moving, followers;
	std::vector<CTransform> followStart;
	getFollowers(igs, followers, followStart);
	moving = _Selection;
	moving.insert(moving.end(), followers.begin(), followers.end());
	CAABBox bounds;
	if (!getBounds(moving, bounds))
	{
		CTransform last;
		getTransform(_Selection.back(), last);
		bounds.setCenter(last.Pos);
		bounds.setHalfSize(CVector::Null);
	}
	float yaw = UserEntity->frontYaw();
	CVector feet = UserEntity->pos(), front(cosf(yaw), sinf(yaw), 0.f);
	float reach = BringDistance + fabsf(front.x) * bounds.getHalfSize().x + fabsf(front.y) * bounds.getHalfSize().y;
	CVector place = feet + front * reach;

	std::vector<CObjectRef> shapes;
	takeFromGround(igs, moving, shapes);
	float floor = findFloor(place, reach, shapes);
	giveCollisionsBack();
	CVector shift(place.x - bounds.getCenter().x, place.y - bounds.getCenter().y, floor - bounds.getMin().z);
	const bool relative[3] = { true, true, true };
	setSelectionTransform("pos", shift, relative);
}

void CWorldBuilder::dropSelectionToGround()
{
	if (!allowsSelectionEdit())
		return;
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	if (!areGroupsLoaded(igs))
		return;
	std::vector<CObjectId> followers;
	std::vector<CTransform> followStart;
	getFollowers(igs, followers, followStart);
	// what moves with the drop is no ground
	std::vector<CObjectId> moving = _Selection;
	moving.insert(moving.end(), followers.begin(), followers.end());
	std::vector<CObjectRef> shapes;
	takeFromGround(igs, moving, shapes);
	CEdit edit;
	edit.Kind = CEdit::Transform;
	bool noGround = false;
	for (uint i = 0; i < _Selection.size(); ++i)
	{
		CTransform t;
		if (!getTransform(resolve(igs, _Selection[i]), t))
			continue;
		// a builder group keeps its shape: it goes as far as the first of its objects that reaches the ground
		const std::vector<CObjectId> dropping(1, _Selection[i]);
		std::vector<CObjectId> list;
		const std::vector<CObjectId> &objects = withMembers(dropping, list);
		float shift = -FLT_MAX;
		for (uint k = 0; k < objects.size(); ++k)
		{
			CObjectRef object = resolve(igs, objects[k]);
			CTransform place;
			CMatrix box;
			if (!getTransform(object, place) || !getWorldBox(object, box))
				continue;
			CAABBox bounds;
			getStandingBounds(object.Instance, box, place.Pos.z, bounds);
			float bottom = bounds.getMin().z;
			float ground;
			if (findGround(place.Pos, bottom, bounds.getMax().z, shapes, ground))
				shift = std::max(shift, ground - bottom);
		}
		if (shift == -FLT_MAX)
		{
			noGround = true;
			continue;
		}
		// one that rests stays as it is, so a second drop changes nothing
		if (fabsf(shift) <= PositionMatch)
			continue;
		CTransform dropped = t;
		dropped.Pos.z += shift;
		edit.Objects.push_back(_Selection[i]);
		edit.Before.push_back(t);
		edit.After.push_back(dropped);
	}
	giveCollisionsBack();
	TLinkChildren children;
	getLinkChildren(children);
	// a selected object that found no ground stays where it is, also below a parent that dropped (setSelectionTransform)
	for (uint i = 0; i < edit.Objects.size(); ++i)
		setTransformWithChildren(igs, children, edit.Objects[i], edit.After[i], _Selection);
	pushTransformEdit(edit, followers, followStart);
	if (noGround)
		displayWarning("uiWbNoGround");
	onChange();
}

enum { ResetPos = 1, ResetRot = 2, ResetScale = 4, ResetColPos = 8, ResetColSize = 16, ResetColRot = 32 };

// the parts by their names in the windows
static uint resetParts(const std::string &part)
{
	if (part == "pos")
		return ResetPos;
	if (part == "rot")
		return ResetRot;
	if (part == "scale")
		return ResetScale;
	if (part == "col_pos")
		return ResetColPos;
	if (part == "col_size")
		return ResetColSize;
	if (part == "col_rot")
		return ResetColRot;
	if (part == "all")
		return ResetPos | ResetRot | ResetScale | ResetColPos | ResetColSize | ResetColRot;
	return 0;
}

// The start of a scene shape is the pose its instance had once set up after the load or the placement, kept by
// the Lua side (WorldBuilder:startPose).
bool CWorldBuilder::getStartTransform(const std::vector<CDecorIG> &igs, const CObjectId &id, CTransform &dest) const
{
	if (id.Type == Decor)
	{
		// a row read from the change list has only its original position until its .ig is matched (matchDecor)
		const CDecorChange *change = findDecorChange(id);
		if (!change)
			return getDecorOriginal(findIG(igs, id), id.Index, dest);
		if (!change->Judged)
			return false;
		dest = change->Original;
		return true;
	}
	sint32 idx = getShapeIdx(id);
	double pose[9];
	if (idx < 0 || !getWorldBuilderNumbers("startPose", idx, pose, 9))
		return false;
	dest.Pos = CVector((float)pose[0], (float)pose[1], (float)pose[2]);
	dest.Rot = fromEulerZXY(CVector((float)pose[3], (float)pose[4], (float)pose[5]));
	dest.Scale = CVector((float)pose[6], (float)pose[7], (float)pose[8]);
	return true;
}

/** The other selected objects stay where they are, a selected child too, as in a drag; the children that are not
  * selected follow and are kept in the edit. A builder pivot has no start of its own: it stays, and its members go
  * back to theirs, each on its own. A group turned as a whole turns back as one, about its pivot or the gizmo of its own.
  */
void CWorldBuilder::resetObjects(const std::vector<CObjectId> &ids, uint parts, bool whole)
{
	if (!parts || ids.empty() || _Drag == GizmoDrag)
		return;
	std::vector<CObjectId> list;
	std::vector<CObjectId> objects = withMembers(ids, list);
	std::sort(objects.begin(), objects.end());
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	// a pivot's member that is a door part stays, as in a drag (setTransformWithChildren), and a deleted one has nothing
	// to go back
	for (sint i = (sint)objects.size() - 1; i >= 0; --i)
	{
		if (isDoorPart(igs, objects[i]) || isGone(igs, objects[i]))
			objects.erase(objects.begin() + i);
	}
	uint first = 0;
	for (CTransform t, start; first < objects.size(); ++first)
	{
		if (getTransform(resolve(igs, objects[first]), t) && getStartTransform(igs, objects[first], start))
			break;
	}
	// before the point set by hand goes
	if (first == objects.size())
	{
		displayMessage("uiWbNothingToReset");
		return;
	}
	std::vector<CObjectId> fixed = _Selection;
	fixed.insert(fixed.end(), objects.begin(), objects.end());
	CEdit edit;
	edit.Kind = CEdit::Transform;
	std::vector<std::pair<CObjectId, CCollision> > collisionResets;
	uint unknown = 0;
	const bool oneGroup = _Selection.size() == 1 && _Selection[0].Type == Pivot;
	// with the places a point set by hand goes, too: back to the middle, or to what was chosen before it
	if (whole && (parts & ResetPos))
	{
		_HasCustomPivot = false;
		if (_PivotMode == PivotCustom)
			setPivotMode(_ChosenPivotMode);
		if (oneGroup)
			setPivotByHand(_Selection[0].Group, false, edit);
	}
	// The whole selection goes back with its size: a reset of the scale takes back the distances the size changed, and
	// loaded places are taken at the size that stays, as a group's objects would stand in each other else.
	CMatrix gizmo;
	float gizmoSize;
	const bool places = whole && (parts & (ResetPos | ResetScale)) && getGizmo(igs, gizmo, gizmoSize);
	if (places)
		readSizeStarts(igs);
	const CSelectionSize before = _Sized;
	const bool own = hasOwnMiddle();
	// the members of a pivot follow it in a drag, but here each one has its own start
	std::vector<CObjectId> followers;
	std::vector<CTransform> followStart;
	getFollowers(igs, followers, followStart);
	for (sint i = (sint)followers.size() - 1; i >= 0; --i)
	{
		if (std::binary_search(objects.begin(), objects.end(), followers[i]))
		{
			followers.erase(followers.begin() + i);
			followStart.erase(followStart.begin() + i);
		}
	}
	const float loadedSize = places ? getLoadedSize(igs, objects) : 1.f;
	if (places && (parts & ResetPos))
		takeLoadedPlaces(igs, objects, followers, loadedSize, parts & ResetScale ? loadedSize : _Sized.Size);
	else if (places)
		_Sized.scale(gizmo.getPos(), loadedSize);
	// where each group turned as a whole stands, with the turn back as its rotation
	std::map<CObjectId, CTransform> turned;
	for (uint i = 0; i < _Selection.size() && whole && (parts & ResetRot); ++i)
	{
		CTransform t;
		CQuat turn;
		CMatrix motion;
		if (_Selection[i].Type == Pivot && getTransform(resolve(igs, _Selection[i]), t) && getGroupTurn(igs, _Selection[i], turn, motion) &&
			!sameRotation(turn, CQuat::Identity, ResetAngleMatch))
		{
			// about the gizmo, as it was turned
			if (oneGroup && getGizmo(igs, gizmo, gizmoSize))
				t.Pos = gizmo.getPos();
			t.Rot = turn.inverted();
			turned[_Selection[i]] = t;
		}
	}
	CSmartPtr<CSizeStarts> kept = new CSizeStarts;
	// the objects whose box goes by their own start
	std::vector<CObjectId> sizedBoxes;
	std::set<CObjectId> turnedBack;
	for (uint i = 0; i < objects.size(); ++i)
	{
		CTransform t, start;
		const bool read = getTransform(resolve(igs, objects[i]), t);
		const CSizeStart *sizeStart = places ? findSizeStart(objects[i]) : NULL;
		if (!read || !getStartTransform(igs, objects[i], start))
		{
			++unknown;
			if (!read || !sizeStart)
				continue;
			// a new object has nothing to go back to, but it keeps its size and its place among the others
			kept->Objects[objects[i]] = *sizeStart;
			const CTransform sized = sizedTransform(objects[i], t);
			if (sized == t)
				continue;
			edit.Objects.push_back(objects[i]);
			edit.Before.push_back(t);
			edit.After.push_back(sized);
			sizedBoxes.push_back(objects[i]);
			continue;
		}
		// a part back at its start is no edit, so a second reset is none. Position and scale read back exactly what
		// a reset wrote, and a save posts any difference in full (sceneedit.lua numberText).
		CTransform reset = t;
		std::map<CObjectId, CTransform>::const_iterator group = turned.find(linkRoot(objects[i]));
		if (group != turned.end())
		{
			reset.Pos = turnedTransform(objects[i], t, group->second.Pos, group->second.Rot).Pos;
			// but for float noise, which a save would post
			if ((reset.Pos - start.Pos).norm() <= TransformMatch)
				reset.Pos = start.Pos;
		}
		if ((parts & ResetPos) && t.Pos != start.Pos)
			reset.Pos = start.Pos;
		if (sizeStart)
		{
			reset.Pos = sizedTransform(objects[i], t).Pos;
			CSizeStart &sized = kept->Objects[objects[i]];
			sized = *sizeStart;
			if ((parts & ResetScale) && sized.Scale * loadedSize != start.Scale)
			{
				const CTransform one = atScale(t, sized.Scale);
				sized.Scale = start.Scale / loadedSize;
				sized.Collision = followCollision(objects[i], one, sized.Collision, atScale(t, sized.Scale), true);
			}
		}
		if ((parts & ResetScale) && t.Scale != start.Scale)
			reset = atScale(reset, start.Scale);
		const CQuat startRot = atScale(start, reset.Scale).Rot;
		if ((parts & ResetRot) && !sameRotation(reset.Rot, startRot, ResetAngleMatch))
			reset.Rot = startRot;
		if (own && (parts & (ResetPos | ResetRot | ResetScale)))
		{
			// back about its middle, as it was turned and sized; one at its loaded place keeps it
			if ((parts & ResetPos) || t.Pos == start.Pos)
				reset.Pos = start.Pos;
			else if (reset.Rot == t.Rot && reset.Scale == t.Scale)
				reset.Pos = t.Pos;
			else
			{
				const CVector pos = aboutOwnMiddle(objects[i], reset).Pos;
				reset.Pos.set(keptPosition(pos.x, start.Pos.x), keptPosition(pos.y, start.Pos.y), keptPosition(pos.z, start.Pos.z));
			}
			if (sizeStart)
			{
				restartOwnMiddle(objects[i], reset);
				kept->Objects[objects[i]].Arm = findSizeStart(objects[i])->Arm;
			}
		}
		// the collision parts from the start, compared exactly: a reset writes the start's own values, and a match
		// distance would swallow a small edit
		CCollision collision = getCollision(objects[i]), startCollision, resetCollision;
		bool collisionReset = false;
		if ((parts & (ResetColPos | ResetColSize | ResetColRot)) && collision.Size != CVector::Null && getStartCollision(objects[i], startCollision))
		{
			resetCollision = collision;
			if (parts & ResetColPos)
			{
				resetCollision.Pos = startCollision.Pos;
				// an off start is off at the shape's place after the reset, not at the start's relative x
				if (isCollisionOff(start, startCollision))
					resetCollision.Pos.x = -reset.Pos.x;
			}
			if (parts & ResetColSize)
				resetCollision.Size = startCollision.Size;
			if (parts & ResetColRot)
				resetCollision.Orientation = startCollision.Orientation;
			// a shape reset moves the box by its follow, also one that is at its start already
			collisionReset = !(resetCollision == collision) || !(reset == t);
		}
		if (reset == t && !collisionReset)
			continue;
		if (collisionReset)
			collisionResets.push_back(std::make_pair(objects[i], resetCollision));
		edit.Objects.push_back(objects[i]);
		edit.Before.push_back(t);
		edit.After.push_back(reset);
		if (sizeStart && (parts & ResetScale))
			sizedBoxes.push_back(objects[i]);
		if (!(reset.Rot == atScale(t, reset.Scale).Rot))
			turnedBack.insert(objects[i]);
	}
	// the objects without a start stay where they are, so a partly done reset is not taken for a full one
	if (unknown)
		displayMessage("uiWbResetPartly");
	for (uint i = 0; i < _Selection.size() && whole; ++i)
	{
		CTransform t;
		const CSizeStart *sizeStart = places ? findSizeStart(_Selection[i]) : NULL;
		std::map<CObjectId, CTransform>::const_iterator group = turned.find(_Selection[i]);
		if (_Selection[i].Type != Pivot || (!sizeStart && group == turned.end()) || !getTransform(resolve(igs, _Selection[i]), t))
			continue;
		CTransform reset = t;
		if (sizeStart)
		{
			kept->Objects[_Selection[i]] = *sizeStart;
			reset = sizedTransform(_Selection[i], t);
		}
		if (group != turned.end())
		{
			reset.Rot = group->second.Rot * t.Rot;
			turnedBack.insert(_Selection[i]);
			if (!sizeStart)
				reset.Pos = turnedTransform(_Selection[i], t, group->second.Pos, group->second.Rot).Pos;
		}
		edit.Objects.push_back(_Selection[i]);
		edit.Before.push_back(t);
		edit.After.push_back(reset);
	}
	// the point set by hand is a step also where nothing moves
	CTransform hinge;
	if (edit.HandBefore && std::find(edit.Objects.begin(), edit.Objects.end(), _Selection[0]) == edit.Objects.end() && getTransform(_Selection[0], hinge))
	{
		edit.Objects.push_back(_Selection[0]);
		edit.Before.push_back(hinge);
		edit.After.push_back(hinge);
	}
	// a linked child is sized from its own start, as in a drag, where the object it hangs on is and does not turn
	std::vector<uint> sizedFollowers;
	for (uint i = 0; i < followers.size() && places; ++i)
	{
		const CSizeStart *sizeStart = findSizeStart(followers[i]);
		const CObjectId above = selectedAbove(followers[i]);
		if (!sizeStart || !kept->Objects.count(above) || turnedBack.count(above))
			continue;
		kept->Objects[followers[i]] = *sizeStart;
		sizedFollowers.push_back(i);
		fixed.push_back(followers[i]);
	}
	// a collision-only reset sets no shape, so its linked children are not set again either
	TLinkChildren children;
	getLinkChildren(children);
	for (uint i = 0; i < edit.Objects.size(); ++i)
	{
		if (!(edit.After[i] == edit.Before[i]))
			setTransformWithChildren(igs, children, edit.Objects[i], edit.After[i], fixed, true);
	}
	for (uint i = 0; i < sizedFollowers.size(); ++i)
	{
		const uint follower = sizedFollowers[i];
		setTransformWithChildren(igs, children, followers[follower], sizedTransform(followers[follower], followStart[follower]), fixed, true);
		sizedBoxes.push_back(followers[follower]);
	}
	for (uint i = 0; i < sizedBoxes.size(); ++i)
		setSizedCollision(sizedBoxes[i]);
	// the follow brings a box back but for float noise, which a save would post
	for (uint i = 0; i < edit.Objects.size() && (parts & (ResetRot | ResetScale)); ++i)
	{
		CCollision collision = getCollision(edit.Objects[i]), loaded;
		if (collision.Size == CVector::Null || !getStartCollision(edit.Objects[i], loaded))
			continue;
		if (isCollisionOff(edit.After[i], collision))
			loaded.Pos.x = collision.Pos.x;
		if (sameBox(collision, loaded))
			changeCollision(edit.Objects[i], loaded, false);
	}
	// after the transform, whose follow would move the reset collision again
	for (uint i = 0; i < collisionResets.size(); ++i)
		changeCollision(collisionResets[i].first, collisionResets[i].second, false);
	// what is not where the numbers have it is read again from how it stands
	if (places)
	{
		_Sized.Starts = kept;
		readSizeStarts(igs);
	}
	if (whole && (parts & ResetColSize))
		restartBoxes();
	// updateLinkOffsets also gives a child that stayed the new place of its parent
	const bool changed = pushTransformEdit(edit, followers, followStart, places || (whole && (parts & ResetColSize)) ? &before : NULL,
		oneGroup && !turned.empty() && !places);
	// where all stand at the loaded places the first start stays, as places read at a small size are rounded too much
	if (!changed && places && _Sized.Size == before.Size && _Sized.BoxSize == before.BoxSize)
		_Sized = before;
	onChange();
}

void CWorldBuilder::resetSelection(const std::string &part)
{
	if (!allowsSelectionEdit())
		return;
	resetObjects(_Selection, resetParts(part), true);
}

void CWorldBuilder::resetObject(const CObjectId &id, const std::string &part)
{
	CObjectId object = windowObject(id);
	if (!isSelected(object))
		return;
	if (!allowsEdit(object))
	{
		displayMessage("uiWbNotAllowed");
		return;
	}
	resetObjects(std::vector<CObjectId>(1, object), resetParts(part), false);
}

// no loop: a new parent must not be the child or hang below it
bool CWorldBuilder::reachesChild(const CObjectId &parent, const CObjectId &child) const
{
	if (parent == child)
		return true;
	for (std::map<CObjectId, CLink>::const_iterator p = _Links.find(parent); p != _Links.end(); p = _Links.find(p->second.Parent))
	{
		if (p->second.Parent == child)
			return true;
	}
	return false;
}

// the top of the links above id: id itself when it has no parent
CWorldBuilder::CObjectId CWorldBuilder::linkRoot(const CObjectId &id) const
{
	CObjectId root = id;
	for (std::map<CObjectId, CLink>::const_iterator p = _Links.find(root); p != _Links.end(); p = _Links.find(root))
		root = p->second.Parent;
	return root;
}

// the selected object a follower hangs on (getFollowers)
CWorldBuilder::CObjectId CWorldBuilder::selectedAbove(const CObjectId &follower) const
{
	CObjectId id = follower;
	while (!isSelected(id))
		id = _Links.find(id)->second.Parent;
	return id;
}

bool CWorldBuilder::hasFailedAbove(const CObjectId &follower, const std::set<CObjectId> &failed) const
{
	// a link may have gone since the drag began
	CObjectId id = follower;
	std::map<CObjectId, CLink>::const_iterator link;
	while (!failed.count(id))
	{
		if (isSelected(id) || (link = _Links.find(id)) == _Links.end())
			return false;
		id = link->second.Parent;
	}
	return true;
}

void CWorldBuilder::parentSelection()
{
	if (_Selection.size() < 2 || !allowsSelectionEdit())
		return;
	// a builder pivot is never a child: what is selected beside a group joins it
	for (sint i = (sint)_Selection.size() - 1; i >= 0; --i)
	{
		if (_Selection[i].Type == Pivot)
		{
			// a copy: groupSelection replaces the selection
			groupSelection(std::string(_Selection[i].Group));
			return;
		}
	}
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	if (!isSelectionLoaded(igs))
		return;
	const CObjectId parent = _Selection.back();
	CObjectId root = linkRoot(parent);
	if (root.Type == Pivot && !joinsOneSceneGroup(root, std::vector<CObjectId>(_Selection.begin(), _Selection.end() - 1)))
		return;
	std::set<std::string> joined;
	if (root.Type == Pivot)
		joined.insert(root.Group);
	rebaseEmptied(joined);
	CTransform parentTransform;
	getTransform(parent, parentTransform);
	bool loop = false;
	CEdit edit;
	edit.Kind = CEdit::Group;
	edit.Objects.push_back(parent);
	edit.Parents.push_back(pivotId(std::string()));
	for (uint i = 0; i + 1 < _Selection.size(); ++i)
	{
		const CObjectId &child = _Selection[i];
		if (reachesChild(parent, child))
		{
			loop = true;
			continue;
		}
		std::map<CObjectId, CLink>::const_iterator link = _Links.find(child);
		const CObjectId before = link != _Links.end() ? link->second.Parent : pivotId(std::string());
		linkTo(parent, parentTransform, child);
		// a door part stays, and one that hung there already is no step
		link = _Links.find(child);
		if (link == _Links.end() || link->second.Parent == before)
			continue;
		edit.Objects.push_back(child);
		edit.Parents.push_back(before);
	}
	if (loop)
		displayMessage("uiWbAttachLoop");
	if (edit.Objects.size() > 1)
		pushEdit(edit);
	onChange();
}

void CWorldBuilder::linkTo(const CObjectId &parent, const CTransform &parentTransform, const CObjectId &child)
{
	// a door part is the door manager's to move
	std::vector<CDecorIG> igs;
	if (child.Type == Decor)
		getDecorIGs(igs);
	CTransform t;
	if (isDoorPart(igs, child) || !getTransform(resolve(igs, child), t))
		return;
	CLink &link = _Links[child];
	link.Parent = parent;
	link.Offset = getWorldMatrix(parent, parentTransform).inverted() * getWorldMatrix(child, t);
	// moved decor has a transform also while its ig is not loaded, but no shape name yet: resolveLinks takes the
	// offset and the name once both are loaded
	link.Pending = !isLoaded(child) || !isLoaded(parent);
	link.NonFinalChild = !isDecorFinal(child);
	link.NonFinalParent = !isDecorFinal(parent);
	link.Shape = getShapeName(child);
	link.ParentShape = getShapeName(parent);
	link.Pos = t.Pos;
	link.LoadedPos = getLoadedPos(child, t.Pos);
	link.ParentPos = parentTransform.Pos;
	link.ParentLoadedPos = getLoadedPos(parent, parentTransform.Pos);
	// a child's row is kept while its group's row is not read: dropReplacedLinks still tells a group added again by it
	uint32 rowId = groupRowId(_GroupRowIds, _SceneId, child);
	if (rowId)
		link.RowId = rowId;
	link.ParentRowId = groupRowId(_GroupRowIds, _SceneId, parent);
}

// A child of a member that is another shape now or gone: placed on the pivot now where both are loaded and the child
// is still the one its link names, else judged once both are (resolveLinks): moved decor has a transform also while its
// ig is not loaded, and the child may be another shape now too. identity: the child is
// the one its link names when it is the same object, wherever it stands: decor by its id, a shape placed here by its
// own, a stored row as storedRowMoved tells it
void CWorldBuilder::linkToPivot(const CObjectId &pivot, const CObjectId &child, bool identity)
{
	CLink &link = _Links[child];
	CObjectRef childRef = resolve(child);
	CTransform childTransform, pivotTransform;
	bool here = isLoaded(child) && getTransform(childRef, childTransform) && getTransform(pivot, pivotTransform) &&
		(identity ? child.Type == Decor || _NewShapes.count(child) != 0 || storedRowMoved(child, childRef.Instance, link.Shape, link.RowId) :
		isLinkedEnd(childRef.Instance, childTransform.Pos, link.Shape, link.Pos, link.LoadedPos));
	link.Parent = pivot;
	link.ParentShape = getShapeName(pivot);
	link.ParentRowId = 0;
	link.Pending = true;
	if (here)
		linkTo(pivot, pivotTransform, child);
}

/** Where Ark's Cancel brings a linked end back: a scene shape where Ark loaded it, also when it was moved before it
  * was linked; decor where it is, as Cancel takes no decor move back.
  */
CVector CWorldBuilder::getLoadedPos(const CObjectId &id, const CVector &pos) const
{
	// getStartTransform reads an .ig for decor only
	std::vector<CDecorIG> igs;
	CTransform start;
	return id.Type == SceneShape && getStartTransform(igs, id, start) ? start.Pos : pos;
}

// a group name is one line, without a tab
bool CWorldBuilder::checkGroupName(const std::string &name) const
{
	if (!name.empty() && name.find_first_of("\t\r\n") == std::string::npos)
		return true;
	displayMessage("uiWbBadGroupName");
	return false;
}

void CWorldBuilder::freeUnseenName(const std::string &name)
{
	const CObjectId pivot = pivotId(name);
	const bool elsewhere = isOfOtherScene(pivot) || !isInEditGroup(pivot);
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	if (!_Pivots.count(name) || (!elsewhere && !isEmptied(igs, pivot)))
		return;
	// what Undo, its scene or its group in edit brings back comes back as a group, under a name of its own
	CEdit none;
	if (elsewhere || hasUndo(pivot))
		changeGroupName(name, freeGroupName(name, 2), none);
	else
		deleteGroup(name);
}

void CWorldBuilder::setParent(const CObjectId &child, const CObjectId &parent)
{
	CTransform t, parentTransform;
	// a step between may be gone (dropEdits): what the child hung on may hang below it now, and it stays free
	if (!reachesChild(parent, child) && getTransform(child, t) && getTransform(parent, parentTransform))
	{
		linkTo(parent, parentTransform, child);
	}
	else if (parent.Type == Pivot && !parent.Group.empty() && _Links.count(child))
	{
		linkToPivot(parent, child, true);
		_ResolveDue = true;
	}
	else if (child.Type == Decor && !(parent == pivotId(std::string())) && !reachesChild(parent, child) && !getTransform(child, t))
	{
		// its .ig is not loaded: the id names it, and the link takes both places once they are there (resolveLinks)
		CLink link;
		link.Parent = parent;
		link.ParentRowId = groupRowId(_GroupRowIds, _SceneId, parent);
		link.Pending = link.NonFinalChild = link.NonFinalParent = true;
		_Links[child] = link;
		_ResolveDue = true;
	}
	else
	{
		_Links.erase(child);
		if (parent.Type == Pivot || reachesChild(parent, child) || !getTransform(child, t))
			return;
		// what it hung on is deleted or not loaded: the link waits for it, wherever it stands then (resolveLinks)
		linkTo(parent, t, child);
		std::map<CObjectId, CLink>::iterator link = _Links.find(child);
		if (link != _Links.end())
			link->second.NonFinalParent = true;
		_ResolveDue = true;
	}
}

void CWorldBuilder::changeGroupName(const std::string &from, const std::string &to, CEdit &edit)
{
	const CObjectId pivot = pivotId(from), renamed = pivotId(to);
	std::map<CObjectId, CObjectId> ids;
	ids[pivot] = renamed;
	replaceIds(ids);
	edit.replaceIds(ids);
	for (std::map<CObjectId, CLink>::iterator it = _Links.begin(); it != _Links.end(); ++it)
	{
		if (it->second.Parent == pivot)
			it->second.Parent = renamed;
	}
	_Pivots[to] = _Pivots[from];
	_Pivots.erase(from);
	for (std::map<std::string, CSaveSnapshot>::iterator it = _SaveSnapshots.begin(); it != _SaveSnapshots.end(); ++it)
	{
		std::map<std::string, CPivotSnapshot>::iterator posted = it->second.Pivots.find(from);
		if (posted == it->second.Pivots.end())
			continue;
		it->second.Pivots[to] = posted->second;
		it->second.Pivots.erase(from);
	}
}

// under a name no one can type (checkGroupName): the other steps hold the group too, and must not take another one that
// gets its name for it
std::string CWorldBuilder::putGroupAway(const std::string &name, CEdit &edit)
{
	const std::string kept = name + toString("\t%u", ++_EndedGroups);
	unselect(pivotId(name));
	changeGroupName(name, kept, edit);
	edit.Pivots[kept] = _Pivots[kept];
	_Pivots.erase(kept);
	return kept;
}

std::string CWorldBuilder::bringGroupBack(const std::string &kept, CEdit &edit)
{
	std::string name = kept.substr(0, kept.find('\t'));
	if (_Pivots.count(name))
		name = freeGroupName(name, 2);
	_Pivots[kept] = edit.Pivots[kept];
	edit.Pivots.erase(kept);
	changeGroupName(kept, name, edit);
	return name;
}

/** The objects of a Group go to the first of them, or lose their link (Detach), or go back to what each was linked to, and
  * the groups that ended in it end again or come back. The group they go to is selected. One that ends leaves the selection
  * to its objects, or to the groups they are in then; the Undo of a Detach gives it back to the group.
  */
void CWorldBuilder::applyGroupEdit(CEdit &edit, bool undo)
{
	CObjectId parent = edit.Objects[0];
	if (edit.Kind == CEdit::Rename)
	{
		// the redo of a copy may need the name
		const std::string name = _Pivots.count(edit.Name) ? freeGroupName(edit.Name, 2) : edit.Name;
		edit.Name = parent.Group;
		changeGroupName(parent.Group, name, edit);
		return;
	}
	const bool detach = parent == pivotId(std::string());
	const std::set<std::string> ended = edit.Ended;
	if (edit.Made && !undo)
		parent = pivotId(bringGroupBack(parent.Group, edit));
	for (std::set<std::string>::const_iterator it = ended.begin(); it != ended.end() && undo; ++it)
		bringGroupBack(*it, edit);
	for (uint i = 1; i < edit.Objects.size(); ++i)
		setParent(edit.Objects[i], undo ? edit.Parents[i] : parent);
	if (edit.Made && undo)
	{
		// members whose own step is gone (dropEdits), or that Unlink missing put here, leave and come back with the group
		std::vector<CDecorIG> igs;
		getDecorIGs(igs);
		for (std::map<CObjectId, CLink>::iterator it = _Links.begin(); it != _Links.end(); )
		{
			if (!(it->second.Parent == parent) || isGone(igs, it->first))
			{
				++it;
				continue;
			}
			edit.Objects.push_back(it->first);
			edit.Parents.push_back(pivotId(std::string()));
			_Links.erase(it++);
		}
	}
	// the objects of a selected group that ends now
	std::vector<CObjectId> left;
	for (uint i = 1; i < edit.Objects.size(); ++i)
	{
		const CObjectId &group = undo ? parent : edit.Parents[i];
		if (group.Type == Pivot && (undo ? edit.Made : ended.count(group.Group) != 0) && isSelected(group))
			left.push_back(edit.Objects[i]);
	}
	for (std::set<std::string>::const_iterator it = ended.begin(); it != ended.end() && !undo; ++it)
		putGroupAway(*it, edit);
	if (edit.Made && undo)
		putGroupAway(parent.Group, edit);
	for (uint i = 0; i < left.size(); ++i)
	{
		const CObjectId root = linkRoot(left[i]);
		const CObjectId &object = root.Type == Pivot ? root : left[i];
		if (isLoaded(object) && !isSelected(object) && !isHidden(object) && isSelectable(object))
			_Selection.push_back(object);
	}
	for (uint i = 1; i < edit.Objects.size() && detach && undo; ++i)
	{
		const CObjectId &group = edit.Parents[i];
		if (group.Type != Pivot || !edit.Ended.count(group.Group) || !isSelectable(group) || !unselect(edit.Objects[i]))
			continue;
		if (!isSelected(group))
			_Selection.push_back(group);
	}
	if (!undo && parent.Type == Pivot && !detach)
		selectGroupPivot(parent);
	// the last object in view may have left a selected group
	unselectHidden();
}

// the group may be one with fixed decor, or hidden since the step that is done again
void CWorldBuilder::selectGroupPivot(const CObjectId &pivot)
{
	if (!isSelectable(pivot) || isHidden(pivot))
		return;
	clearSelection();
	_Selection.push_back(pivot);
}

void CWorldBuilder::createGroup(const std::string &base)
{
	groupSelection(freeGroupName(base, 1));
}

void CWorldBuilder::renameGroup(const std::string &name)
{
	if (_Selection.size() != 1 || _Selection[0].Type != Pivot || _Selection[0].Group == name || !allowsSelectionEdit() || !checkGroupName(name))
		return;
	freeUnseenName(name);
	if (_Pivots.count(name))
	{
		displayMessage("uiWbGroupNameTaken");
		return;
	}
	CEdit edit;
	edit.Kind = CEdit::Rename;
	edit.Objects.push_back(_Selection[0]);
	edit.Name = name;
	applyEdit(edit, false);
	pushEdit(edit);
	onChange();
}

void CWorldBuilder::groupSelection(const std::string &name)
{
	if (!checkGroupName(name))
		return;
	CObjectId pivot = pivotId(name);
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	std::vector<CObjectId> list;
	const std::vector<CObjectId> &objects = withMembers(_Selection, list);
	// the objects of the groups selected join too, and those groups end; one that is not loaded would be left without
	if (objects.empty() || !joinsOneSceneGroup(pivotId(std::string()), objects) || !isSelectionLoaded(igs) || !areGroupsLoaded(igs, &pivot))
		return;
	// where the selection is, a name that is free again starts a new group
	freeUnseenName(name);
	std::map<std::string, CPivot>::iterator it = _Pivots.find(name);
	if (it != _Pivots.end() && it->second.Continent != currentContinent())
	{
		displayMessage("uiWbGroupElsewhere");
		return;
	}
	if (!joinsOneSceneGroup(pivot, objects))
		return;
	CEdit edit;
	edit.Kind = CEdit::Group;
	edit.Made = it == _Pivots.end();
	edit.Objects.push_back(pivot);
	edit.Parents.push_back(pivotId(std::string()));
	const std::map<CObjectId, CLink> links = _Links;
	if (edit.Made)
	{
		// where the gizmo is: the pivot mode picks the hinge
		CMatrix gizmo;
		float size;
		if (!getGizmo(igs, gizmo, size))
			return;
		CPivot &group = _Pivots[name];
		group.ByHand = pivotInUse() == PivotCustom;
		group.Transform.Pos = gizmo.getPos();
		group.Transform.Rot = CQuat::Identity;
		group.Transform.Scale.set(1.f, 1.f, 1.f);
		group.Continent = currentContinent();
		group.Loaded = group.Transform;
		it = _Pivots.find(name);
	}
	std::set<std::string> joined;
	joined.insert(name);
	rebaseEmptied(joined);
	std::vector<CObjectId> joining;
	for (uint i = 0; i < objects.size(); ++i)
	{
		// a hierarchy inside the selection stays, also below a parent that is not selected itself
		std::map<CObjectId, CLink>::const_iterator link = _Links.find(objects[i]);
		if (link == _Links.end() || link->second.Parent.Type == Pivot || !movesWithSelection(link->second.Parent))
			joining.push_back(objects[i]);
	}
	for (uint i = 0; i < joining.size(); ++i)
		linkTo(pivot, it->second.Transform, joining[i]);
	const std::vector<CObjectId> selection = _Selection;
	for (uint i = 0; i < selection.size(); ++i)
	{
		if (selection[i].Type != Pivot || selection[i] == pivot)
			continue;
		// the undo of a removed member brings it back into the group its own ended in
		for (std::map<CObjectId, CLink>::iterator link = _Links.begin(); link != _Links.end(); ++link)
		{
			if (link->second.Parent == selection[i])
				linkToPivot(pivot, link->first);
		}
	}
	for (std::map<CObjectId, CLink>::const_iterator link = _Links.begin(); link != _Links.end(); ++link)
	{
		std::map<CObjectId, CLink>::const_iterator before = links.find(link->first);
		const CObjectId parent = before != links.end() ? before->second.Parent : pivotId(std::string());
		if (parent == link->second.Parent)
			continue;
		edit.Objects.push_back(link->first);
		edit.Parents.push_back(parent);
	}
	for (uint i = 0; i < selection.size(); ++i)
	{
		if (selection[i].Type == Pivot && !(selection[i] == pivot))
			edit.Ended.insert(putGroupAway(selection[i].Group, edit));
	}
	selectGroupPivot(pivot);
	if (edit.Objects.size() > 1)
		pushEdit(edit);
	onChange();
}

void CWorldBuilder::deleteGroup(const std::string &name)
{
	CObjectId pivot = pivotId(name);
	if (!isInEditGroup(pivot))
		return;
	_Pivots.erase(name);
	for (std::map<CObjectId, CLink>::iterator it = _Links.begin(); it != _Links.end(); )
	{
		if (it->second.Parent == pivot)
			_Links.erase(it++);
		else
			++it;
	}
	unselect(pivot);
	dropEdits(Pivot, name);
	onChange();
}

void CWorldBuilder::setGroupColor(const std::string &name, uint32 color)
{
	std::map<std::string, CPivot>::iterator it = _Pivots.find(name);
	if (it == _Pivots.end())
		return;
	it->second.Color = color;
	onChange();
}

void CWorldBuilder::unlinkMissing(const std::string &name)
{
	CObjectId pivot = pivotId(name);
	if (!isInEditGroup(pivot))
		return;
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	// found first: a member's child is reached through the member's link
	std::vector<CObjectId> members;
	getMembers(pivot, members);
	for (uint i = 0; i < members.size(); ++i)
	{
		if (isGone(igs, members[i]))
			_Links.erase(members[i]);
	}
	// a child of a member that went stays in the group, on the pivot
	for (uint i = 0; i < members.size(); ++i)
	{
		std::map<CObjectId, CLink>::const_iterator link = _Links.find(members[i]);
		if (link != _Links.end() && link->second.Parent.Type != Pivot && !_Links.count(link->second.Parent))
			linkToPivot(pivot, members[i]);
	}
	onChange();
}

void CWorldBuilder::unparentSelection()
{
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	// the Undo can link a scene shape only while it is loaded
	if (!allowsSelectionEdit() || !areGroupsLoaded(igs))
		return;
	CEdit edit;
	edit.Kind = CEdit::Group;
	edit.Objects.push_back(pivotId(std::string()));
	edit.Parents.push_back(pivotId(std::string()));
	for (std::map<CObjectId, CLink>::const_iterator it = _Links.begin(); it != _Links.end(); ++it)
	{
		const CObjectId &child = it->first, &parent = it->second.Parent;
		// a deleted member stays with its group, which the Undo brings back before the member
		if (!isSelected(child) && !(parent.Type == Pivot && isSelected(parent) && !isGone(igs, child)))
			continue;
		edit.Objects.push_back(child);
		edit.Parents.push_back(parent);
	}
	for (uint i = 0; i < _Selection.size(); ++i)
	{
		if (_Selection[i].Type == Pivot)
			edit.Ended.insert(_Selection[i].Group);
	}
	if (edit.Objects.size() == 1 && edit.Ended.empty())
		return;
	applyEdit(edit, false);
	pushEdit(edit);
	onChange();
}

void CWorldBuilder::focusSelection()
{
	CVector center;
	float radius;
	std::vector<CObjectRef> viewed(1);
	CAABBox bounds;
	if (getSelectionSphere(center, radius))
		focus(center, radius);
	else if (getViewed(viewed[0]) && getBounds(viewed, bounds))
		focus(bounds.getCenter(), bounds.getRadius());
}

void CWorldBuilder::focusGroup(TObjectType type, const std::string &group, const std::set<uint32> &shapes)
{
	std::vector<CObjectRef> candidates, objects;
	getCandidates(candidates, true);
	for (uint i = 0; i < candidates.size(); ++i)
	{
		const CObjectId &id = candidates[i].Id;
		// getOtherShapes gives the shapes of a group only shown without its name
		if (id.Type == type && (id.Group == group || (id.Group.empty() && shapes.count(id.Index))))
			objects.push_back(candidates[i]);
	}
	CAABBox bounds;
	if (getBounds(objects, bounds))
		focus(bounds.getCenter(), bounds.getRadius());
}

// The sphere fills the narrower side of the view, and no part of it comes nearer than the near plane.
void CWorldBuilder::focus(const CVector &center, float radius)
{
	const CFrustum &frustum = MainCam.getFrustum();
	float halfTan = std::min(frustum.Right - frustum.Left, frustum.Top - frustum.Bottom) / 2.f / frustum.Near;
	_FocusDist = std::max(radius * sqrtf(1.f + 1.f / (halfTan * halfTan)), radius + frustum.Near);
	_FocusCenter = center;
	_Focusing = false;
	_FocusDue = true;
	if (!_FreeCamera)
	{
		toggleFreeCamera();
		readFreeCamera();
	}
}

// the file of the name an .ig has for a shape, as the scene loads it (CInstanceGroup::addToSceneAsync)
static std::string getDecorFile(const std::string &name)
{
	const std::string file = toLowerAscii(name);
	return file.find('.') == std::string::npos ? file + ".shape" : file;
}

bool CWorldBuilder::getSelectionTransform(CTransform &dest, CVector &ownScale)
{
	std::vector<CDecorIG> igs;
	for (sint i = (sint)_Selection.size() - 1; i >= 0; --i)
	{
		// the landscape igs are only walked for decor, as this runs on every move of a drag
		if (_Selection[i].Type == Decor && igs.empty())
			getDecorIGs(igs);
		const CObjectRef object = resolve(igs, _Selection[i]);
		if (!getTransform(object, dest))
			continue;
		// changed decor has a transform also while its .ig is not loaded; a builder pivot has no file
		const CDecorChange *change = findDecorChange(object.Id);
		ownScale.set(1.f, 1.f, 1.f);
		if (!object.Instance.empty())
			ownScale = getShapeSize(object.Instance.getShapeName()).Scale;
		else if (change)
			ownScale = getShapeSize(getDecorFile(change->Shape)).Scale;
		return true;
	}
	return false;
}

/** One edit as a drag of the selection: each selected object is set alone, a selected child too, and the children
  * that are not selected follow. A kept axis is a move by 0, so each object keeps its own value there. Nothing moves
  * before every object is checked: a pivot with members not loaded, or a scale axis brought to zero or below,
  * refuses all.
  */
void CWorldBuilder::setSelectionTransform(const std::string &part, const CVector &value, const bool relative[3])
{
	if (_Selection.empty() || _Drag == GizmoDrag || !allowsSelectionEdit())
		return;
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	if (!areGroupsLoaded(igs))
		return;
	const bool about = part != "pos" && hasOwnMiddle();
	CEdit edit;
	edit.Kind = CEdit::Transform;
	for (uint i = 0; i < _Selection.size(); ++i)
	{
		const CObjectId &id = _Selection[i];
		CTransform t;
		if (!getTransform(resolve(igs, id), t))
			continue;
		CVector was = part == "pos" ? t.Pos : (part == "rot" ? toEulerZXY(t.Rot) * (float)(180.0 / Pi) : t.Scale);
		CVector typed = was;
		float *axes[3] = { &typed.x, &typed.y, &typed.z };
		const float *wasAxes[3] = { &was.x, &was.y, &was.z };
		const float values[3] = { value.x, value.y, value.z };
		// a builder pivot keeps its scale
		for (uint a = 0; a < 3 && !(part == "scale" && id.Type == Pivot); ++a)
		{
			*axes[a] = relative[a] ? *axes[a] + values[a] : values[a];
			// mirrored decor keeps a negative axis that was not typed, or that one size for all three changes
			if (!isWritable(*axes[a]) || (part == "scale" && *axes[a] != *wasAxes[a] && *axes[a] <= 0.f && (relative[a] || *wasAxes[a] >= 0.f)))
				return;
		}
		// a pivot stays in the step, as in endDrag: undo then keeps its group's members with it
		if (typed == was && id.Type != Pivot)
			continue;
		CTransform after = t;
		if (part == "pos")
			after.Pos = typed;
		else if (part == "rot")
			after.Rot = fromEulerZXY(typed * (float)(Pi / 180.0));
		else if (part == "scale")
			after.Scale = typed;
		if (about)
			after = aboutOwnMiddle(id, after);
		if (!isWritable(after.Pos))
			return;
		edit.Objects.push_back(id);
		edit.Before.push_back(t);
		edit.After.push_back(typed == was ? t : after);
	}
	if (edit.Objects.empty())
		return;
	std::vector<CObjectId> followers;
	std::vector<CTransform> followStart;
	getFollowers(igs, followers, followStart);
	TLinkChildren children;
	getLinkChildren(children);
	// a collision that keeps its size or grows too large says so, as in a drag
	_ScaleSkewed = false;
	_CollisionTooLarge = false;
	_MirrorGone = false;
	_Typing = true;
	for (uint i = 0; i < edit.Objects.size(); ++i)
	{
		if (!(edit.Before[i] == edit.After[i]))
			setTransformWithChildren(igs, children, edit.Objects[i], edit.After[i], _Selection, true);
		// as in endDrag the step holds what was set: a rotation or scale typed by less than the float noise
		// setTransform keeps gives no step
		getTransform(resolve(igs, edit.Objects[i]), edit.After[i]);
	}
	_Typing = false;
	pushTransformEdit(edit, followers, followStart, NULL, about);
	onChange();
}

/** The numbers of the properties and what 100 % is. Every size of the selection, by the middle handle, typed or by an arrow
  * of the properties, sets them (CSelectionSize::scale) and puts the objects where they say (sizedTransform), so the way
  * back to 100 % ends exactly where it began. A step that is no size leaves the numbers and goes into the start
  * (takeSizeEdit). Undo and Redo bring back the numbers of their step (applyEdit).
  */
void CWorldBuilder::updateSelectionSize()
{
	// a drag goes on from the numbers it began with (_DragSized)
	if (_Drag == GizmoDrag)
		return;
	if (!(_SizeSelection == _Selection))
	{
		const uint32 selection = _Sized.Selection + 1;
		_Sized = CSelectionSize();
		_Sized.Selection = selection;
		_SizeSelection = _Selection;
	}
	updateMiddle();
}

// it stays the point it was read as while the selection is the same: a turned box has another middle, so one read again
// after each step would wander. That of a single object is read again once the object went without it, and none where its
// pivot stands there already.
void CWorldBuilder::updateMiddle()
{
	if (_Selection.size() == 1 && _Selection[0].Type != Pivot)
	{
		const CObjectId &id = _Selection[0];
		const CObjectRef object = resolve(id);
		CTransform t;
		if (!getTransform(object, t) || !getMiddleArm(object, _Sized.MiddleArm))
		{
			_Sized.MiddleOf = 0;
			return;
		}
		const CVectorD middle = getOwnMiddle(id, t);
		if (_Sized.MiddleOf && (middle - _Sized.Middle).norm() <= PositionMatch)
			return;
		_Sized.Middle = middle;
		_Sized.MiddleOf = (middle - CVectorD(t.Pos) - CVectorD(getAnchorOffset(id))).norm() > PositionMatch ? 1 : 0;
		return;
	}
	std::vector<CObjectId> list;
	const std::vector<CObjectId> &objects = withMembers(_Selection, list);
	// an undo took one out of the group
	if (objects.size() < _Sized.MiddleOf)
		_Sized.MiddleOf = 0;
	if (objects.size() == _Sized.MiddleOf)
		return;
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	CVector middle;
	const uint read = getMiddle(igs, objects, middle);
	if (read <= _Sized.MiddleOf)
		return;
	_Sized.Middle = CVectorD(middle);
	_Sized.MiddleOf = read;
}

/** A pivot read from the objects again is off by a float step of the first one, which a size above 100 % makes as much
  * larger: within PositionMatch at 100 % it is the one of before, and the way back ends where it began.
  */
void CWorldBuilder::CSelectionSize::scale(const CVector &pivot, float size)
{
	size = roundedSize(size);
	const CVectorD about(pivot);
	if ((Origin - about).norm() > PositionMatch * std::max(1.f, Size))
		Origin = about + (Origin - about) * ((double)size / Size);
	Size = size;
}

// At 100 % the start is how the objects stand. One that was loaded, linked or reset since the others were sized is taken
// back from there by the numbers these have.
void CWorldBuilder::readSizeStarts(const std::vector<CDecorIG> &igs)
{
	updateSelectionSize();
	std::vector<CObjectId> objects;
	std::vector<CTransform> followStart;
	getFollowers(igs, objects, followStart);
	objects.insert(objects.end(), _Selection.begin(), _Selection.end());
	std::vector<CObjectId> list;
	const std::vector<CObjectId> &boxed = withMembers(_Selection, list);
	const std::set<CObjectId> ownBoxes(boxed.begin(), boxed.end());
	CMatrix gizmo;
	float gizmoSize;
	if (!_Sized.Starts && getGizmo(igs, gizmo, gizmoSize))
		_Sized.Origin = hasOwnMiddle() ? _Sized.Middle : CVectorD(gizmo.getPos());
	CSmartPtr<CSizeStarts> starts = new CSizeStarts;
	bool changed = !_Sized.Starts;
	for (uint i = 0; i < objects.size(); ++i)
	{
		const CObjectId &id = objects[i];
		const bool ownBox = ownBoxes.count(id) != 0;
		const CSizeStart *known = findSizeStart(id);
		if (known && known->OwnBox == ownBox)
		{
			starts->Objects[id] = *known;
			continue;
		}
		changed = true;
		CTransform now;
		if (!getTransform(resolve(igs, id), now))
			continue;
		CSizeStart &start = starts->Objects[id];
		start.OwnBox = ownBox;
		start.Arm = (CVectorD(now.Pos) + CVectorD(getAnchorOffset(id)) - _Sized.Origin) / _Sized.Size;
		start.Scale = id.Type == Pivot ? now.Scale : now.Scale / _Sized.Size;
		start.Collision = unsizedCollision(id, start, now);
	}
	if (changed || starts->Objects.size() != _Sized.Starts->Objects.size())
		_Sized.Starts = starts;
}

const CWorldBuilder::CSizeStart *CWorldBuilder::findSizeStart(const CObjectId &id) const
{
	if (!_Sized.Starts)
		return NULL;
	std::map<CObjectId, CSizeStart>::const_iterator it = _Sized.Starts->Objects.find(id);
	return it != _Sized.Starts->Objects.end() ? &it->second : NULL;
}

CWorldBuilder::CTransform CWorldBuilder::sizedTransform(const CObjectId &id, const CTransform &t) const
{
	const CSizeStart *start = findSizeStart(id);
	if (!start)
		return t;
	CTransform sized = t;
	sized.Pos = (_Sized.Origin + start->Arm * _Sized.Size - CVectorD(getAnchorOffset(id))).asVector();
	// a builder pivot keeps its scale
	if (id.Type != Pivot)
		sized = atScale(sized, start->Scale * _Sized.Size);
	return sized;
}

CWorldBuilder::CCollision CWorldBuilder::sizedCollision(const CObjectId &id, const CSizeStart &start, const CTransform &t)
{
	const CTransform from = atScale(t, start.Scale);
	CCollision box = start.Collision;
	if (isCollisionOff(t, getCollision(id)))
		box.Pos.x = -t.Pos.x;
	const CVector own = start.OwnBox ? _Sized.BoxSize : CVector(1.f, 1.f, 1.f);
	box.Size.set(box.Size.x * own.x, box.Size.y * own.y, box.Size.z * own.z);
	CCollision collision = followCollision(id, from, box, t);
	// only an axis with a size of its own has a smallest one, so 100 % is the start for a box below it too
	if (own.x != 1.f)
		collision.Size.x = std::max(MinCollisionSize, collision.Size.x);
	if (own.y != 1.f)
		collision.Size.y = std::max(MinCollisionSize, collision.Size.y);
	if (own.z != 1.f)
		collision.Size.z = std::max(MinCollisionSize, collision.Size.z);
	return collision;
}

CWorldBuilder::CCollision CWorldBuilder::unsizedCollision(const CObjectId &id, const CSizeStart &start, const CTransform &t)
{
	CCollision collision = getCollision(id);
	if (collision.Size == CVector::Null)
		return collision;
	collision = followCollision(id, t, collision, atScale(t, start.Scale), true);
	if (start.OwnBox)
		collision.Size.set(collision.Size.x / _Sized.BoxSize.x, collision.Size.y / _Sized.BoxSize.y, collision.Size.z / _Sized.BoxSize.z);
	return collision;
}

void CWorldBuilder::setSizedCollision(const CObjectId &id)
{
	const CSizeStart *start = findSizeStart(id);
	CTransform t;
	if (start && start->Collision.Size != CVector::Null && getTransform(id, t))
		changeCollision(id, sizedCollision(id, *start, t), false);
}

/** The points went from from to to as a whole: as the first of them did, and turned or stretched about it by motion (NULL: a
  * move only). As close as their float places tell it, on each axis for a move, and less so where motion enlarges.
  */
static bool movedAsWhole(const std::vector<CVectorD> &from, const std::vector<CVectorD> &to, const CMatrix *motion)
{
	const double grown = motion ? std::max(1.f, std::max(motion->getI().norm(), std::max(motion->getJ().norm(), motion->getK().norm()))) : 1.f;
	for (uint i = 1; i < from.size(); ++i)
	{
		const CVectorD arm = from[i] - from[0];
		const CVectorD apart = to[i] - to[0] - (motion ? CVectorD(motion->mulVector(arm.asVector())) : arm);
		const CVectorD *places[4] = { &from[0], &from[i], &to[0], &to[i] };
		CVectorD reach(0.0, 0.0, 0.0);
		for (uint k = 0; k < 4; ++k)
			reach = CVectorD(std::max(reach.x, fabs(places[k]->x)), std::max(reach.y, fabs(places[k]->y)), std::max(reach.z, fabs(places[k]->z)));
		if (motion)
			reach.x = reach.y = reach.z = std::max(reach.x, std::max(reach.y, reach.z));
		// the rounding of four places
		const double steps = 4.0 * FLT_EPSILON * grown;
		if (fabs(apart.x) > steps * reach.x || fabs(apart.y) > steps * reach.y || fabs(apart.z) > steps * reach.z)
			return false;
	}
	return true;
}

/** A move of the whole selection takes its middle along, and a point set by hand. A turn or a size about the middle leaves
  * it, and so does a step of other objects. After any other it is read again (updateMiddle).
  */
void CWorldBuilder::takeMiddle(const std::vector<CDecorIG> &igs, const CEdit &edit, bool undo, bool kept)
{
	if (_Selection.empty())
		return;
	std::map<CObjectId, uint> steps;
	for (uint i = 0; i < edit.Objects.size(); ++i)
	{
		if (!(edit.Before[i] == edit.After[i]))
			steps[edit.Objects[i]] = i;
	}
	std::vector<CObjectId> list;
	const std::vector<CObjectId> &objects = withMembers(_Selection, list);
	std::vector<CVectorD> from, to;
	bool move = true;
	for (uint i = 0; i < objects.size(); ++i)
	{
		std::map<CObjectId, uint>::const_iterator step = steps.find(objects[i]);
		CTransform t;
		if (step == steps.end())
		{
			move = move && !getTransform(resolve(igs, objects[i]), t);
			continue;
		}
		const CTransform &one = edit.Before[step->second], &other = edit.After[step->second];
		move = move && one.Rot == other.Rot && one.Scale == other.Scale;
		from.push_back(CVectorD(undo ? other.Pos : one.Pos));
		to.push_back(CVectorD(undo ? one.Pos : other.Pos));
	}
	if (from.empty())
		return;
	move = move && movedAsWhole(from, to, NULL);
	const CVectorD way = to[0] - from[0];
	if (move && _HasCustomPivot)
		_CustomPivot += way;
	if (kept)
		return;
	// that of a single object is read from how it stands
	if (move && (_Selection.size() > 1 || _Selection[0].Type == Pivot))
		_Sized.Middle += way;
	else
		_Sized.MiddleOf = 0;
}

/** The turn a builder group made as a whole since its objects were loaded, at whatever size it is now, also none. motion:
  * the way from its loaded arrangement, with that size and a stretch.
  */
bool CWorldBuilder::getGroupTurn(const std::vector<CDecorIG> &igs, const CObjectId &pivot, CQuat &turn, CMatrix &motion) const
{
	std::vector<CObjectId> members;
	getMembers(pivot, members);
	std::vector<CVectorD> from, to;
	for (uint i = 0; i < members.size(); ++i)
	{
		CTransform now, loaded;
		if (isDoorPart(igs, members[i]) || !getTransform(resolve(igs, members[i]), now) || !getStartTransform(igs, members[i], loaded))
			continue;
		// a mirror a size took away is no turn
		now = atScale(now, withSigns(now.Scale, loaded.Scale));
		const CQuat own = now.Rot * loaded.Rot.inverted();
		if (from.empty())
		{
			turn = own;
			// along its own axes, which a stretch follows; a flat shape has no factor its scale changed by
			const CVector &was = loaded.Scale;
			motion.identity();
			motion.rotate(now.Rot);
			motion.scale(CVector(was.x != 0.f ? now.Scale.x / was.x : 1.f, was.y != 0.f ? now.Scale.y / was.y : 1.f,
				was.z != 0.f ? now.Scale.z / was.z : 1.f));
			motion.rotate(loaded.Rot.inverted());
		}
		else if (!sameRotation(own, turn, ResetAngleMatch))
			return false;
		const CVectorD offset(getAnchorOffset(members[i]));
		from.push_back(CVectorD(loaded.Pos) + offset);
		to.push_back(CVectorD(now.Pos) + offset);
	}
	return from.size() > 1 && movedAsWhole(from, to, &motion);
}

/** A step that is no size: the numbers stay, and 100 % takes back the sizes only. A move, a turn or a stretch of the whole
  * selection is made with the start itself, as the places at a small size are rounded too much to bring its distances
  * back. What changed alone is taken back from how it stands.
  */
void CWorldBuilder::takeSizeEdit(const CEdit &edit, bool undo)
{
	if (!_Sized.Starts)
		return;
	if (_Sized.isStart())
	{
		_Sized.Starts = NULL;
		return;
	}
	const std::vector<CTransform> &from = undo ? edit.After : edit.Before, &to = undo ? edit.Before : edit.After;
	const std::vector<CCollision> &fromBoxes = undo ? edit.ColAfter : edit.ColBefore, &toBoxes = undo ? edit.ColBefore : edit.ColAfter;
	std::map<CObjectId, uint> steps;
	for (uint i = 0; i < edit.Objects.size(); ++i)
		steps[edit.Objects[i]] = i;
	std::vector<CVectorD> fromPoints, toPoints;
	CSmartPtr<CSizeStarts> starts = new CSizeStarts(*_Sized.Starts);
	bool whole = !starts->Objects.empty();
	uint first = 0;
	for (std::map<CObjectId, CSizeStart>::const_iterator it = starts->Objects.begin(); it != starts->Objects.end() && whole; ++it)
	{
		std::map<CObjectId, uint>::const_iterator step = steps.find(it->first);
		whole = step != steps.end();
		if (!whole)
			continue;
		if (fromPoints.empty())
			first = step->second;
		const CVectorD offset(getAnchorOffset(it->first));
		fromPoints.push_back(CVectorD(from[step->second].Pos) + offset);
		toPoints.push_back(CVectorD(to[step->second].Pos) + offset);
	}
	// a small selection turns by less than a move is told apart from, so a turn or a stretch is asked first. Aligned to the
	// ground in a free move, each object turns about its own place, and so do those that stay where they are.
	const bool stretched = _Drag == GizmoDrag && _GizmoMode == Scale;
	bool turned = edit.About;
	for (uint i = 0; i < edit.Objects.size() && !turned && !(_Drag == GizmoDrag && _GizmoMode == Move); ++i)
		turned = to[i].Pos != from[i].Pos && (!(to[i].Rot == from[i].Rot) || to[i].Scale != from[i].Scale);
	bool moved = true;
	CMatrix motion;
	if (whole && turned)
	{
		if (stretched)
		{
			CMatrix axes;
			axes.setRot(_DragGizmo.getRot());
			motion = axes;
			motion.scale(CVector(_DragAxis == 0 ? _DragFactor : 1.f, _DragAxis == 1 ? _DragFactor : 1.f, _DragAxis == 2 ? _DragFactor : 1.f));
			motion *= axes.inverted();
		}
		else
			motion.setRot(to[first].Rot * from[first].Rot.inverted());
		moved = !movedAsWhole(fromPoints, toPoints, &motion);
	}
	if (moved)
		whole = whole && movedAsWhole(fromPoints, toPoints, NULL);
	if (whole)
	{
		const CVectorD arm = _Sized.Origin - fromPoints[0];
		_Sized.Origin = toPoints[0] + (moved ? arm : CVectorD(motion.mulVector(arm.asVector())));
	}
	bool changed = !whole || !moved;
	for (std::map<CObjectId, CSizeStart>::iterator it = starts->Objects.begin(); it != starts->Objects.end(); ++it)
	{
		CSizeStart &start = it->second;
		std::map<CObjectId, uint>::const_iterator step = steps.find(it->first);
		if (step == steps.end())
			continue;
		const uint i = step->second;
		if (!whole)
			start.Arm += (CVectorD(to[i].Pos) - CVectorD(from[i].Pos)) / _Sized.Size;
		else if (!moved)
			start.Arm = motion.mulVector(start.Arm.asVector());
		const bool scales = to[i].Scale != from[i].Scale;
		const CVector startScale = start.Scale;
		// an axis the step left keeps its exact start, but no mirror the shape has lost
		if (scales && it->first.Type != Pivot)
			start.Scale = withSigns(CVector(to[i].Scale.x == from[i].Scale.x ? start.Scale.x : to[i].Scale.x / _Sized.Size,
				to[i].Scale.y == from[i].Scale.y ? start.Scale.y : to[i].Scale.y / _Sized.Size,
				to[i].Scale.z == from[i].Scale.z ? start.Scale.z : to[i].Scale.z / _Sized.Size), to[i].Scale);
		if (sameBox(followCollision(it->first, from[i], fromBoxes[i], to[i], true), toBoxes[i]))
		{
			if (!scales && to[i].Rot == from[i].Rot)
				continue;
			// a box that only followed its shape does so at 100 % too: taken back from now, one held at the smallest size
			// would lose its own
			const CTransform one = atScale(from[i], startScale), other = atScale(to[i], start.Scale);
			if (isCollisionOff(from[i], fromBoxes[i]))
				start.Collision.Pos.x = -one.Pos.x;
			start.Collision = followCollision(it->first, one, start.Collision, other, true);
		}
		else
		{
			const CVector size = start.Collision.Size;
			start.Collision = unsizedCollision(it->first, start, to[i]);
			if (toBoxes[i].Size == fromBoxes[i].Size && !scales)
				start.Collision.Size = size;
		}
		changed = true;
	}
	if (changed)
		_Sized.Starts = starts;
}

/** The size at which the objects have their loaded scales and places: 100 % as they were loaded, the size they were saved
  * with after a save. The one most of their axes have counts, as some may have been stretched. The loaded places have to fit
  * it, turned or stretched as a whole since then or not; else the objects were sized one by one.
  */
float CWorldBuilder::getLoadedSize(const std::vector<CDecorIG> &igs, const std::vector<CObjectId> &objects) const
{
	std::vector<float> sizes;
	std::vector<CVectorD> from, to;
	CMatrix turn, stretch;
	CVector first(1.f, 1.f, 1.f);
	for (uint i = 0; i < objects.size(); ++i)
	{
		const CSizeStart *known = findSizeStart(objects[i]);
		CTransform now, loaded;
		if (!known || !getTransform(resolve(igs, objects[i]), now) || !getStartTransform(igs, objects[i], loaded))
			continue;
		// a mirror a size took away counts by its amount
		now = atScale(now, withSigns(now.Scale, loaded.Scale));
		const CVector full = withSigns(known->Scale, loaded.Scale);
		// a flat shape has no size on its flat axis
		const CVector size(full.x != 0.f ? loaded.Scale.x / full.x : 1.f, full.y != 0.f ? loaded.Scale.y / full.y : 1.f,
			full.z != 0.f ? loaded.Scale.z / full.z : 1.f);
		if (from.empty())
		{
			turn.setRot(loaded.Rot * now.Rot.inverted());
			stretch.rotate(loaded.Rot);
			stretch.scale(size);
			stretch.rotate(now.Rot.inverted());
			first = size;
		}
		from.push_back(_Sized.Origin + known->Arm);
		to.push_back(CVectorD(loaded.Pos) + CVectorD(getAnchorOffset(objects[i])));
		const float axes[3] = { size.x, size.y, size.z };
		for (uint a = 0; a < 3; ++a)
		{
			if (axes[a] > 0.f)
				sizes.push_back(axes[a]);
		}
	}
	// stretched along two axes: the third one, at the size of now or at 100 %, tells the size and not those two
	if ((!sameSize(first.x, first.y) || !sameSize(first.y, first.z)) && movedAsWhole(from, to, &stretch))
	{
		const float kept[2] = { _Sized.Size, 1.f };
		bool has[2];
		for (uint i = 0; i < 2; ++i)
			has[i] = sameSize(first.x, kept[i]) || sameSize(first.y, kept[i]) || sameSize(first.z, kept[i]);
		// both of them: one axis was stretched back by as much as all were sized, and most axes tell the size
		if (has[0] && (!has[1] || kept[0] == 1.f))
			return kept[0];
		if (has[1] && !has[0])
			return kept[1];
	}
	std::sort(sizes.begin(), sizes.end());
	float best = 1.f;
	uint most = 0;
	for (uint i = 0, end; i < sizes.size(); i = end)
	{
		for (end = i + 1; end < sizes.size() && sameSize(sizes[end], sizes[i]); ++end) {}
		// but for float noise the size they have now
		const float size = sameSize(sizes[i], _Sized.Size) ? _Sized.Size : roundedSize(sizes[i]);
		CMatrix sized, sizedTurn = turn;
		sized.scale(size);
		sizedTurn.scale(size);
		if ((end - i > most || (end - i == most && fabs(size - _Sized.Size) < fabs(best - _Sized.Size))) &&
			(movedAsWhole(from, to, &sized) || movedAsWhole(from, to, &sizedTurn) || movedAsWhole(from, to, &stretch)))
		{
			best = size;
			most = end - i;
		}
	}
	return best;
}

/** Each object at its own loaded place, seen from where it stands at loadedSize, and all of them sized to size. A builder
  * pivot has none: it goes back the way its members do as a whole, else as far as they do on average. A new object keeps its
  * place among them, and a linked child goes the way of the object it hangs on. The point the sizes go about is the gizmo's
  * at the loaded places: the middle of them, or it goes with the last selected object.
  */
void CWorldBuilder::takeLoadedPlaces(const std::vector<CDecorIG> &igs, const std::vector<CObjectId> &objects,
	const std::vector<CObjectId> &followers, float loadedSize, float size)
{
	CSmartPtr<CSizeStarts> starts = new CSizeStarts;
	std::map<CObjectId, CVectorD> ways;
	std::map<CObjectId, uint> members;
	std::map<CObjectId, CTransform> places;
	for (uint i = 0; i < objects.size(); ++i)
	{
		const CSizeStart *known = findSizeStart(objects[i]);
		if (!known)
			continue;
		CSizeStart &start = starts->Objects[objects[i]];
		start = *known;
		const CVectorD offset(getAnchorOffset(objects[i]));
		CTransform &place = places[objects[i]];
		getTransform(resolve(igs, objects[i]), place);
		place = atScale(place, known->Scale * loadedSize);
		CTransform loaded;
		if (!getStartTransform(igs, objects[i], loaded))
		{
			place.Pos = (_Sized.Origin + known->Arm * loadedSize - offset).asVector();
			continue;
		}
		place.Pos = loaded.Pos;
		// from the old origin until the new one is known
		start.Arm = (CVectorD(loaded.Pos) + offset - _Sized.Origin) / loadedSize;
		const CVectorD way = start.Arm - known->Arm;
		ways.insert(std::make_pair(objects[i], way));
		const CObjectId root = linkRoot(objects[i]);
		if (root.Type != Pivot)
			continue;
		const CSizeStart *pivot = findSizeStart(root);
		CQuat turn;
		CMatrix motion;
		if (!members.count(root) && pivot && getGroupTurn(igs, root, turn, motion))
		{
			// one of them tells the way of all
			const CVectorD arm = (pivot->Arm - known->Arm) * _Sized.Size;
			ways[root] = start.Arm + CVectorD(motion.inverted().mulVector(arm.asVector())) / loadedSize - pivot->Arm;
			members[root] = 0;
		}
		if (members.count(root) && members[root] == 0)
			continue;
		ways.insert(std::make_pair(root, CVectorD(0.0, 0.0, 0.0))).first->second += way;
		++members[root];
	}
	for (std::map<CObjectId, uint>::const_iterator it = members.begin(); it != members.end(); ++it)
	{
		const CSizeStart *known = findSizeStart(it->first);
		CVectorD &way = ways.find(it->first)->second;
		if (it->second)
			way /= it->second;
		if (!known)
			continue;
		CSizeStart &start = starts->Objects[it->first];
		start = *known;
		start.Arm += way;
	}
	for (uint i = 0; i < followers.size(); ++i)
	{
		const CSizeStart *known = findSizeStart(followers[i]);
		if (!known)
			continue;
		CSizeStart &start = starts->Objects[followers[i]];
		start = *known;
		std::map<CObjectId, CVectorD>::const_iterator way = ways.find(selectedAbove(followers[i]));
		if (way != ways.end())
			start.Arm += way->second;
	}
	std::map<CObjectId, CVectorD>::const_iterator last = ways.find(_Selection.back());
	CVectorD origin = _Sized.Origin;
	CVector middle;
	if (pivotInUse() == PivotCenter && getMiddle(igs, objects, middle, &places))
		origin = CVectorD(middle);
	else if (last != ways.end())
		origin += last->second * loadedSize;
	const CVectorD way = (origin - _Sized.Origin) / loadedSize;
	for (std::map<CObjectId, CSizeStart>::iterator it = starts->Objects.begin(); it != starts->Objects.end(); ++it)
		it->second.Arm -= way;
	_Sized.Origin = origin;
	_Sized.Size = size;
	_Sized.Starts = starts;
}

void CWorldBuilder::restartOwnMiddle(const CObjectId &id, const CTransform &t)
{
	const CVectorD origin = getOwnMiddle(id, t);
	const CVectorD arm = (CVectorD(t.Pos) + CVectorD(getAnchorOffset(id)) - origin) / _Sized.Size, way = arm - findSizeStart(id)->Arm;
	CSmartPtr<CSizeStarts> starts = new CSizeStarts(*_Sized.Starts);
	for (std::map<CObjectId, CSizeStart>::iterator it = starts->Objects.begin(); it != starts->Objects.end(); ++it)
		it->second.Arm += way;
	_Sized.Origin = origin;
	_Sized.Starts = starts;
}

void CWorldBuilder::restartBoxes()
{
	_Sized.BoxSize.set(1.f, 1.f, 1.f);
	if (!_Sized.Starts)
		return;
	CSmartPtr<CSizeStarts> starts = new CSizeStarts(*_Sized.Starts);
	for (std::map<CObjectId, CSizeStart>::iterator it = starts->Objects.begin(); it != starts->Objects.end(); ++it)
	{
		CTransform now;
		if (it->second.OwnBox && it->second.Collision.Size != CVector::Null && getTransform(it->first, now))
			it->second.Collision = unsizedCollision(it->first, it->second, now);
	}
	_Sized.Starts = starts;
}

void CWorldBuilder::getSizeStarts(std::set<CSizeStarts *> &dest) const
{
	dest.insert(_Sized.Starts);
	dest.insert(_DragSized.Starts);
	const std::vector<CEdit> *stacks[2] = { &_Undo, &_Redo };
	for (uint s = 0; s < 2; ++s)
	{
		for (uint i = 0; i < stacks[s]->size(); ++i)
		{
			dest.insert((*stacks[s])[i].SizeBefore.Starts);
			dest.insert((*stacks[s])[i].SizeAfter.Starts);
		}
	}
	dest.erase((CSizeStarts *)NULL);
}

void CWorldBuilder::forgetSizeStarts(TObjectType type, const std::string &group, const std::set<uint32> *indexes, const CObjectId *only)
{
	// a middle read from objects that are gone or loaded anew is read again
	std::vector<CObjectId> list;
	const std::vector<CObjectId> &objects = withMembers(_Selection, list);
	for (uint i = 0; i < objects.size(); ++i)
	{
		if (isMeant(objects[i], type, group, indexes, only))
			_Sized.MiddleOf = 0;
	}
	std::set<CSizeStarts *> starts;
	getSizeStarts(starts);
	bool sized = false;
	for (std::set<CSizeStarts *>::const_iterator s = starts.begin(); s != starts.end(); ++s)
	{
		for (std::map<CObjectId, CSizeStart>::iterator it = (*s)->Objects.begin(); it != (*s)->Objects.end(); )
		{
			if (isMeant(it->first, type, group, indexes, only))
			{
				(*s)->Objects.erase(it++);
				sized = sized || *s == _Sized.Starts;
			}
			else
				++it;
		}
	}
	if (sized)
	{
		_SizeSelection.clear();
		updateSelectionSize();
	}
}

// the size a typed percentage gives: 100 % is in reach from every size
static float typedSize(float percent, float now)
{
	return std::max(MinScaleFactor * std::min(now, 1.f), percent / 100.f);
}

/** One edit of the whole selection as a drag of the handles makes it, from a typed value. Nothing changes before every
  * object is checked: a place or a scale the files cannot hold refuses all.
  */
void CWorldBuilder::changeSelection(const std::string &part, const CVector &value)
{
	if (_Selection.empty() || _Drag == GizmoDrag || !allowsSelectionEdit())
		return;
	const bool scale = part == "scale";
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	CMatrix gizmo;
	float gizmoSize;
	if ((!scale && value == CVector::Null) || !areGroupsLoaded(igs) || !getGizmo(igs, gizmo, gizmoSize))
		return;
	const CVector origin = gizmo.getPos();
	// the scale tool has the gizmo turned in world space too
	const CQuat axes = _LocalSpace ? gizmo.getRot() : CQuat::Identity;
	const CVector offset = rotateVector(axes, value);
	const CQuat rotation = axes * fromEulerZXY(value * (float)(Pi / 180.0)) * axes.inverted();
	if (scale)
		readSizeStarts(igs);
	const CSelectionSize sized = _Sized;
	if (scale)
		_Sized.scale(origin, typedSize(value.x, _Sized.Size));
	if (scale && _Sized.Size == sized.Size)
	{
		_Sized = sized;
		return;
	}

	std::vector<CObjectId> followers;
	std::vector<CTransform> followStart;
	getFollowers(igs, followers, followStart);
	// in a scale the linked children are scaled from their own start too, as in startDrag; else they follow, and are
	// checked only
	std::vector<CObjectId> objects = _Selection;
	objects.insert(objects.end(), followers.begin(), followers.end());
	const uint moving = (uint)(scale ? objects.size() : _Selection.size());
	std::vector<CTransform> before(objects.size()), after(objects.size());
	std::set<CObjectId> failed;
	for (uint i = 0; i < objects.size(); ++i)
	{
		if (!canTransform(igs, objects[i]) || !getTransform(resolve(igs, objects[i]), before[i]))
		{
			if (i < moving)
				failed.insert(objects[i]);
			continue;
		}
		after[i] = before[i];
		if (part == "pos")
			after[i].Pos += offset;
		else if (part == "rot")
			after[i] = turnedTransform(objects[i], before[i], origin, rotation);
		else if (scale)
			after[i] = sizedTransform(objects[i], before[i]);
		if (!isWritable(after[i].Pos) || !isWritable(after[i].Scale))
		{
			_Sized = sized;
			return;
		}
	}
	TLinkChildren children;
	getLinkChildren(children);
	// a collision that keeps its size or grows too large says so, as in a drag
	_ScaleSkewed = false;
	_CollisionTooLarge = false;
	_MirrorGone = false;
	_Typing = true;
	CEdit edit;
	edit.Kind = CEdit::Transform;
	for (uint i = 0; i < moving; ++i)
	{
		if (hasFailedAbove(objects[i], failed))
		{
			// a child that stays where its parent is scaled is matched again (resolveLinks)
			std::map<CObjectId, CLink>::iterator link = _Links.find(objects[i]);
			if (i >= _Selection.size() && link != _Links.end())
			{
				link->second.Pending = true;
				_ResolveDue = true;
			}
			continue;
		}
		if (!(after[i] == before[i]))
			setTransformWithChildren(igs, children, objects[i], after[i], scale ? objects : _Selection, true);
		// as in endDrag the step holds what was set
		getTransform(resolve(igs, objects[i]), after[i]);
		if (scale)
			setSizedCollision(objects[i]);
		if (i >= _Selection.size() || (after[i] == before[i] && objects[i].Type != Pivot))
			continue;
		edit.Objects.push_back(objects[i]);
		edit.Before.push_back(before[i]);
		edit.After.push_back(after[i]);
	}
	_Typing = false;
	if (!pushTransformEdit(edit, followers, followStart, scale ? &sized : NULL, part != "pos"))
		_Sized = sized;
	onChange();
}

bool CWorldBuilder::getSelectionCollision(CCollision &dest, uint &boxes, uint &off) const
{
	std::vector<CObjectId> targets;
	getCollisionTargets(targets);
	boxes = (uint)targets.size();
	off = 0;
	for (sint i = (sint)targets.size() - 1; i >= 0; --i)
	{
		CTransform t;
		CCollision collision;
		bool on = isCollisionTarget(targets[i], true, t, collision);
		// the last one that is on, else the last one
		if (off == boxes - 1 - i && (on || off == 0))
			dest = collision;
		if (!on)
			++off;
	}
	return boxes != 0;
}

void CWorldBuilder::changeSelectionCollision(const std::string &part, const CVector &value)
{
	std::vector<CObjectId> targets;
	if (_Drag == GizmoDrag || !getEditableCollisionTargets(targets))
		return;
	CCollision last;
	uint boxes, off;
	getSelectionCollision(last, boxes, off);
	if (off == boxes)
	{
		displayMessage("uiWbCollisionIsOff");
		return;
	}
	CVector offset = value;
	if (_LocalSpace)
	{
		CMatrix heading;
		heading.rotateZ((float)last.Orientation);
		offset = heading.mulVector(value);
	}
	const bool sizes = part == "col_size";
	if (sizes)
	{
		std::vector<CDecorIG> igs;
		getDecorIGs(igs);
		readSizeStarts(igs);
	}
	const CSelectionSize before = _Sized;
	if (sizes)
	{
		_Sized.BoxSize.set(value.x > 0.f ? roundedSize(typedSize(value.x, before.BoxSize.x)) : before.BoxSize.x,
			value.y > 0.f ? roundedSize(typedSize(value.y, before.BoxSize.y)) : before.BoxSize.y,
			value.z > 0.f ? roundedSize(typedSize(value.z, before.BoxSize.z)) : before.BoxSize.z);
	}
	bool tooLarge = false;
	for (uint i = 0; i < targets.size(); ++i)
	{
		CTransform t;
		CCollision collision;
		// a size takes those that are off along, so the number holds for all of them
		if (!isCollisionTarget(targets[i], !sizes, t, collision))
			continue;
		const CSizeStart *start = sizes ? findSizeStart(targets[i]) : NULL;
		CCollision typed = collision;
		if (part == "col_pos")
			typed.Pos += offset;
		else if (part == "col_rot")
			typed.Orientation += value.z * Pi / 180.0;
		else if (start)
			takeSizedAxes(typed.Size, sizedCollision(targets[i], *start, t).Size, before.BoxSize, _Sized.BoxSize);
		if (typed == collision)
			continue;
		changeCollision(targets[i], typed, part == "col_rot");
		tooLarge = tooLarge || (part != "col_pos" && collisionTooLarge(typed.Size, typed.Orientation));
	}
	if (!pushCollisionEdit(targets, tooLarge, sizes ? &before : NULL))
		keepBoxSize(_Sized.BoxSize, before.BoxSize);
	onChange();
}

void CWorldBuilder::setLastSelectedCollision(const std::string &part, const CVector &value)
{
	if (_Selection.empty() || _Drag == GizmoDrag)
		return;
	const CObjectId id = _Selection.back();
	if (!allowsEdit(id))
	{
		displayMessage("uiWbNotAllowed");
		return;
	}
	CTransform t;
	CCollision collision;
	if (!isCollisionTarget(id, false, t, collision))
	{
		displayMessage("uiWbNoCollision");
		return;
	}
	if (isCollisionOff(t, collision))
	{
		displayMessage("uiWbCollisionIsOff");
		return;
	}
	CCollision typed = collision;
	if (part == "col_pos")
		typed.Pos = value;
	else if (part == "col_size")
	{
		// the axes typed, so a flat box keeps its flat axis
		typed.Size = value;
		float *size[3] = { &typed.Size.x, &typed.Size.y, &typed.Size.z };
		const float *was[3] = { &collision.Size.x, &collision.Size.y, &collision.Size.z };
		for (uint a = 0; a < 3; ++a)
		{
			if (*size[a] != *was[a])
				*size[a] = std::max(MinCollisionSize, *size[a]);
		}
	}
	else if (part == "col_rot")
		typed.Orientation = value.z * Pi / 180.0;
	if (typed == collision)
		return;
	changeCollision(id, typed, part == "col_rot");
	pushCollisionEdit(std::vector<CObjectId>(1, id), part != "col_pos" && collisionTooLarge(typed.Size, typed.Orientation));
	onChange();
}

void CWorldBuilder::moveCharacterHere()
{
	CVector target;
	CTransform t;
	if (_Selection.empty())
	{
		// where the camera looks
		uint32 w, h;
		R2::CTool::getScreenSize(w, h);
		if (!raySurface((sint32)w / 2, (sint32)h / 2, target))
		{
			displayMessage("uiWbNoGround");
			return;
		}
	}
	else if (getTransform(_Selection.back(), t))
	{
		target = t.Pos;
	}
	else
	{
		displayMessage("uiWbSelectionNotLoaded");
		return;
	}
	// a normal teleport inside the continent, checked by the EGS like any /a Position
	ICommand::execute(toString("a Position %.2f,%.2f,%.2f", target.x, target.y, target.z), *InfoLog);
}

// the tool buttons of the window show the mode and the space through these leaves, also after a hotkey
void CWorldBuilder::setGizmoMode(TGizmoMode mode)
{
	_GizmoMode = mode;
	NLGUI::CDBManager::getInstance()->getDbProp("UI:TEMP:WORLD_BUILDER:GIZMO_MODE")->setValue32(mode);
}

void CWorldBuilder::setPivotMode(TPivotMode mode)
{
	// a custom pivot starts where the gizmo is, so it does not jump
	if (mode == PivotCustom && !_HasCustomPivot)
	{
		std::vector<CDecorIG> igs;
		getDecorIGs(igs);
		CMatrix gizmo;
		float size;
		_HasCustomPivot = getGizmo(igs, gizmo, size);
		_CustomPivot = CVectorD(gizmo.getPos());
	}
	if (mode != PivotCustom)
		_ChosenPivotMode = mode;
	// its button goes with the custom pivot, and the next drag would move the pivot on
	if (mode != PivotCustom && mode != _PivotMode && _MovePivot)
		toggleMovePivot();
	// chosen again it is the middle of now
	if (mode == PivotCenter && _PivotMode != mode)
	{
		_Sized.MiddleOf = 0;
		updateMiddle();
	}
	_PivotMode = mode;
	NLGUI::CDBManager::getInstance()->getDbProp("UI:TEMP:WORLD_BUILDER:PIVOT_MODE")->setValue32(mode);
}

void CWorldBuilder::setPivotByHand(const std::string &group, bool byHand, CEdit &edit)
{
	CPivot &pivot = _Pivots[group];
	edit.HandPivot = group;
	edit.HandBefore = pivot.ByHand;
	edit.HandAfter = byHand;
	pivot.ByHand = byHand;
}

void CWorldBuilder::setPivotHere()
{
	if (!_HasMenuPos)
		return;
	_CustomPivot = CVectorD(_MenuPos);
	_HasCustomPivot = true;
	setPivotMode(PivotCustom);
}

void CWorldBuilder::toggleMovePivot()
{
	// startDrag took the decor's camera collision out for an object move only
	if (_Drag == GizmoDrag)
		return;
	// a collision box has no pivot
	if (_CollisionMode)
		toggleCollisionMode();
	_MovePivot = !_MovePivot;
	if (_MovePivot)
		setGizmoMode(Move);
	NLGUI::CDBManager::getInstance()->getDbProp("UI:TEMP:WORLD_BUILDER:MOVE_PIVOT")->setValue32(_MovePivot ? 1 : 0);
}

void CWorldBuilder::toggleCollisionMode()
{
	// the drag keeps the mode it started in
	if (_Drag == GizmoDrag)
		return;
	if (_MovePivot)
		toggleMovePivot();
	_CollisionMode = !_CollisionMode;
	NLGUI::CDBManager::getInstance()->getDbProp("UI:TEMP:WORLD_BUILDER:COLLISION")->setValue32(_CollisionMode ? 1 : 0);
	// a selection the mode has no gizmo for says why
	CMatrix gizmo;
	float size;
	if (_CollisionMode && !_Selection.empty() && !getCollisionGizmo(gizmo, size))
	{
		std::vector<CObjectId> any;
		getCollisionTargets(any);
		displayMessage(any.empty() ? "uiWbNoCollision" : "uiWbCollisionIsOff");
	}
}

void CWorldBuilder::setLocalSpace(bool local)
{
	_LocalSpace = local;
	NLGUI::CDBManager::getInstance()->getDbProp("UI:TEMP:WORLD_BUILDER:LOCAL_SPACE")->setValue32(local ? 1 : 0);
}

void CWorldBuilder::setSnap(bool snap, float moveStep, float rotateStep)
{
	_Snap = snap;
	_MoveStep = moveStep;
	_RotateStep = rotateStep;
}

void CWorldBuilder::setSurfaceSnap(bool surface, bool alignToNormal)
{
	_SurfaceSnap = surface;
	_AlignToNormal = alignToNormal;
}

void CWorldBuilder::setObjectSnap(bool objectSnap, bool vertexSnap)
{
	_ObjectSnap = objectSnap;
	_VertexSnap = vertexSnap;
}

// ***************************************************************************
// files: decor change list
// ***************************************************************************

// line is the index in the file's lines, the first one being the column names
static void warnBadLine(uint line, const std::string &fileName)
{
	nlwarning("WorldBuilder: skipping bad line %u of '%s'", line + 1, fileName.c_str());
}

// the messages name the file in the client folder; the system info keeps the path where it can be copied
static void displayFileMessage(const char *key, const std::string &fileName)
{
	std::string msg = CI18N::get(key);
	strFindReplace(msg, "%s", fileName);
	callWorldBuilderLua("showMessage", msg);
}

static const char *DecorListUnread = "uiWbDecorUnread";
static const char *DecorListFailed = "uiWbExportFailed";

// a line of the decor change list is an object's: continent, .ig, its place and its index in the .ig
static std::string decorLineKey(const std::string &line)
{
	std::vector<std::string> cols;
	explode(line, std::string("\t"), cols, false);
	cols.resize(std::min<size_t>(cols.size(), 4));
	std::string key;
	join(cols, "\t", key);
	return key;
}

bool CWorldBuilder::replaceTextFile(const std::string &fileName, const std::string &text, const char *failedKey)
{
	if (replaceListFile(fileName, text))
		return true;
	displayFileMessage(failedKey, fileName);
	return false;
}

static std::string decorAction(const CWorldBuilder::CTransform &original, const CWorldBuilder::CTransform &current, bool removed)
{
	if (removed)
		return "remove";
	std::vector<std::string> actions;
	if ((current.Pos - original.Pos).norm() > TransformMatch)
		actions.push_back("move");
	if (!sameRotation(current.Rot, original.Rot, AngleMatch))
		actions.push_back("rotate");
	if ((current.Scale - original.Scale).norm() > TransformMatch)
		actions.push_back("scale");
	std::string result;
	join(actions, ",", result);
	return result;
}

// The round trip of a line through the quaternion may turn 180 into -180 and 0 into -0: an angle that prints as -180
// or -0 is written as 180 or 0, so a line read back is the line written (loadDecorChanges).
static float writtenDegrees(float angle)
{
	if (angle <= WrittenDegreeHalf - 180.f)
		angle += 360.f;
	return fabs(angle) < WrittenDegreeHalf ? 0.f : angle;
}

static std::string rotationToString(const CQuat &rot)
{
	CVector angles = CWorldBuilder::toEulerZXY(rot) * (float)(180.0 / Pi);
	angles.set(writtenDegrees(angles.x), writtenDegrees(angles.y), writtenDegrees(angles.z));
	return vectorToString(angles);
}

// The action of the object's own line. A row read from the list and not judged yet has only its original position
// (matchDecor): it keeps the action it was read with while its position agrees with it, so loading does not respell a
// valid line; otherwise its rotation and scale count as changed. A deletion before the verdict is "remove", also of a
// row read as a move.
std::string CWorldBuilder::ownDecorAction(const CDecorChange &change)
{
	if (change.Judged || change.LoadedAction.empty())
		return decorAction(change.Original, change.Current, change.Removed);
	if (change.Removed)
		return "remove";
	bool moved = (change.Current.Pos - change.Original.Pos).norm() > TransformMatch;
	if (moved == (change.LoadedAction.find("move") != std::string::npos))
		return change.LoadedAction;
	return moved ? "move,rotate,scale" : "rotate,scale";
}

// the row the export writes a line of its own for (decorLine): a rejected row at its .ig original picks and lists as
// unchanged
bool CWorldBuilder::isDecorChanged(const CDecorChange &change)
{
	return !ownDecorAction(change).empty();
}

bool CWorldBuilder::isDecorChanged(const CObjectId &id) const
{
	const CDecorChange *change = findDecorChange(id);
	return change && isDecorChanged(*change);
}

// empty for an object the change leaves as it is. A rejected row is written as it was read until the object has a line
// of its own, and always when the patch removed its index.
std::string CWorldBuilder::decorLine(const std::string &continent, const CObjectId &id, const CDecorChange &change)
{
	std::string action = ownDecorAction(change);
	if (change.Rejected && (action.empty() || change.Unmatched))
		return change.LoadedLine;
	if (action.empty())
		return action;
	return toString("%s\t%s\t%s\t%u\t%s\t%s\t%s\t%s\t%s\t%s", continent.c_str(), id.Group.c_str(),
		placeToString(id.Place).c_str(), id.Index, change.Shape.c_str(), action.c_str(),
		vectorToString(change.Original.Pos).c_str(), vectorToString(change.Current.Pos).c_str(),
		rotationToString(change.Current.Rot).c_str(), vectorToString(change.Current.Scale).c_str());
}

/** The character's own file, written whole from its list; text is the list written. A file that is there but can't
  * be read or has a header this client does not know is kept as it is. False when it was not written, with the
  * message shown.
  */
bool CWorldBuilder::saveDecorChanges(std::string &text)
{
	const std::string &fileName = _EntryKey.Name;
	std::vector<std::string> fileLines;
	if (!readListFile(fileName, DecorChangesHeader, fileLines))
	{
		displayFileMessage(DecorListUnread, fileName);
		return false;
	}
	std::map<std::string, std::string> lines;
	for (std::map<std::string, TDecorChanges>::const_iterator changes = _DecorChanges.begin(); changes != _DecorChanges.end(); ++changes)
	{
		for (TDecorChanges::const_iterator it = changes->second.begin(); it != changes->second.end(); ++it)
		{
			std::string line = decorLine(changes->first, it->first, it->second);
			if (!line.empty())
				lines[decorLineKey(line)] = line;
		}
	}
	text = std::string(DecorChangesHeader) + "\n";
	for (std::map<std::string, std::string>::const_iterator it = lines.begin(); it != lines.end(); ++it)
		text += it->second + "\n";
	return replaceTextFile(fileName, text, DecorListFailed);
}

// until the list is read the export would drop the changes it holds
void CWorldBuilder::exportDecorChanges()
{
	// no file names this session's list (getSlotKey); before that the file would name another character
	if (!_EntryTaken || _EntryKey.MemoryOnly)
	{
		nlinfo("WorldBuilder: no export, the decor change list of this session is kept in memory only");
		displayMessage("uiWbExportMemoryOnly");
		return;
	}
	if (!_DecorLoaded)
	{
		displayFileMessage(DecorListUnread, _EntryKey.Name);
		return;
	}
	std::string text;
	if (!saveDecorChanges(text))
		return;
	displayFileMessage(Driver->copyTextToClipboard(text) ? "uiWbExported" : "uiWbExportedNoClipboard", _EntryKey.Name);
	// the pivots of decor stand where the list has their members now
	std::set<std::string> pivots;
	for (std::map<std::string, CPivot>::const_iterator it = _Pivots.begin(); it != _Pivots.end(); ++it)
		pivots.insert(it->first);
	rebaseEmptied(pivots);
	saveGroups();
}

// The list is read back so earlier changes stay visible and are kept in the next export.
// The original transform always comes from the .ig, which only a patch changes.
// Until it is read, the next opening tries again; a change made meanwhile keeps its value and the line it replaces
// counts as skipped. A list with skipped lines is backed up and written again once, as is a list with a line this
// client writes otherwise (written by hand as "012", a heading of 180 read back as -180).
void CWorldBuilder::loadDecorChanges()
{
	// the list is the team's; a far TP that sent another character leaves none known until its USER_CHAR (switchCharacter)
	if (_DecorLoaded || !_EntryTaken || !allows(EditDecor))
		return;
	const std::string &fileName = _EntryKey.Name;
	std::vector<std::string> lines;
	if (!readListFile(fileName, DecorChangesHeader, lines))
	{
		displayFileMessage(DecorListUnread, fileName);
		return;
	}
	// a failed backup leaves the session as it was
	std::map<std::string, TDecorChanges> heldChanges = _DecorChanges;
	bool skipped = false, respelled = false;
	std::vector<CObjectId> loaded;
	for (uint i = 1; i < lines.size(); ++i)
	{
		std::vector<std::string> cols;
		explode(lines[i], std::string("\t"), cols, false);
		uint32 index;
		CVector place, rot;
		CDecorChange change;
		if (cols.size() != DecorChangesColumns || !vectorFromString(cols[2], place) || !indexFromString(cols[3], index) ||
			!vectorFromString(cols[6], change.Original.Pos) || !vectorFromString(cols[7], change.Current.Pos) ||
			!vectorFromString(cols[8], rot) || !vectorFromString(cols[9], change.Current.Scale))
		{
			warnBadLine(i, fileName);
			skipped = true;
			continue;
		}
		change.Shape = cols[4];
		change.Removed = cols[5] == "remove";
		change.LoadedAction = cols[5];
		change.Current.Rot = fromEulerZXY(rot * (float)(Pi / 180.0));
		// the list has no original rotation and scale; they come with the .ig (matchDecor)
		change.Original.Rot = change.Current.Rot;
		change.Original.Scale = change.Current.Scale;
		CObjectId id(Decor, cols[1], place, index);
		change.LoadedLine = decorLine(cols[0], id, change);
		if (change.LoadedLine != lines[i])
			respelled = true;
		// a change in memory replaces the line only while it exports one; an undone one gives way without a warning
		TDecorChanges &changes = _DecorChanges[cols[0]];
		TDecorChanges::iterator held = changes.find(id);
		if (held != changes.end() && !decorLine(cols[0], id, held->second).empty())
		{
			warnBadLine(i, fileName);
			skipped = true;
			continue;
		}
		changes[id] = change;
		// the history of this continent only: the list holds rows of every continent
		if (cols[0] == currentContinent())
			loaded.push_back(id);
	}
	std::string backup;
	if (skipped && !backUpListFile(fileName, lines, backup))
	{
		displayFileMessage(DecorListFailed, backup);
		_DecorChanges.swap(heldChanges);
		return;
	}
	// no step replays an object's Before or After over its loaded row
	for (uint i = 0; i < loaded.size(); ++i)
		dropEdits(Decor, std::string(), NULL, &loaded[i]);
	std::string text;
	if (skipped || respelled)
		saveDecorChanges(text);
	_DecorLoaded = true;
}

// the list file goes first: the changes would come back with it at the next start
void CWorldBuilder::clearDecorChanges()
{
	if (!_EntryTaken)
	{
		nlwarning("WorldBuilder: no character's decor change list to clear");
		return;
	}
	// in memory only there is no file (getSlotKey)
	if (!_EntryKey.MemoryOnly)
	{
		const std::string &fileName = _EntryKey.Name;
		bool exists;
		std::vector<std::string> lines;
		bool unread = !readListLines(fileName, lines, exists);
		// the lines go to a backup of their own first, which shows its own message when it fails
		std::string backup;
		if (!unread && !lines.empty() && !backUpListFile(fileName, lines, backup))
		{
			displayFileMessage(DecorListFailed, backup);
			return;
		}
		if (unread || (exists && !CFile::deleteFile(fileName)))
		{
			displayFileMessage("uiWbClearFailed", fileName);
			return;
		}
	}
	// nothing left to read, an unreadable list included: every decor end is final now (resolveLinks below). The
	// list goes whole, so a verdict ends no edit.
	_DecorLoaded = true;
	applyDecorPreviews(false, getContinentDecorChanges(), false);
	// the igs of a continent left for an indoor one are out of reach (hibernated)
	for (std::map<std::string, TDecorChanges>::const_iterator it = _DecorChanges.begin(); it != _DecorChanges.end(); ++it)
	{
		if (it->first != currentContinent())
			_ClearedDecorChanges[it->first].insert(it->second.begin(), it->second.end());
	}
	_DecorChanges.clear();
	dropEdits(Decor, std::string());
	if (!_Links.empty())
		resolveLinks();
	onChange();
}

// ***************************************************************************
// files: builder groups
// ***************************************************************************

// A line is a builder group, with the place of its pivot and its color, or a link, which names both its ends: an object and
// what it hangs on. The first files have no color.
static const char *GroupListHeader = "world builder groups 1";
// by TObjectType
static const char *GroupLineTypes[] = { "shape", "decor", "group" };
static const uint GroupLineColumns = 7;
static const uint LinkEndColumns = 7;

// named as the character's other files, which go with its rename and its deletion (CharacterFilePatterns)
static std::string groupListFileName()
{
	return CInterfaceManager::getInstance()->getSaveFileName("world_builder_groups", "tsv", false);
}

static std::string linkEndToString(const CWorldBuilder::CObjectId &id, uint32 rowId, const std::string &shape)
{
	return toString("%s\t%s\t%s\t%s\t%u\t%u\t%s", GroupLineTypes[id.Type], id.Scene.c_str(), id.Group.c_str(),
		placeToString(id.Place).c_str(), id.Index, rowId, shape.c_str());
}

static bool linkEndFromColumns(const std::string *cols, CWorldBuilder::CObjectId &id, uint32 &rowId, std::string &shape)
{
	CVector place;
	uint32 index;
	if (cols[2].empty() || !vectorFromString(cols[3], place) || !indexFromString(cols[4], index) || !indexFromString(cols[5], rowId))
		return false;
	if (cols[0] == GroupLineTypes[CWorldBuilder::SceneShape] && !cols[1].empty())
		id = sceneShapeId(cols[1], cols[2], index);
	else if (cols[0] == GroupLineTypes[CWorldBuilder::Decor])
		id = CWorldBuilder::CObjectId(CWorldBuilder::Decor, cols[2], place, index);
	else if (cols[0] == GroupLineTypes[CWorldBuilder::Pivot])
		id = pivotId(cols[2]);
	else
		return false;
	shape = cols[6];
	return true;
}

// A shape Ark has not stored has a number only this client knows, and on the local shard no scene names it. One deleted
// is stored until the save, which takes its link away (mergeLinks).
bool CWorldBuilder::isStored(const CObjectId &id) const
{
	return id.Type != SceneShape || !(id.Scene.empty() || _NewShapes.count(id) || _ProvisionalShapes.count(id));
}

/** The groups with a member the next login finds, and the links. What hangs on an object it does not find goes to the one
  * above it. The pivot is where Ark's stored shapes or the exported decor have it, as other moves are lost.
  */
std::string CWorldBuilder::getGroupList() const
{
	std::set<std::string> groups, saved;
	std::string links;
	for (std::map<CObjectId, CLink>::const_iterator it = _Links.begin(); it != _Links.end(); ++it)
	{
		if (!isStored(it->first))
			continue;
		// a save whose group is not loaded again yet stored the poses (groupReloaded)
		if (!_MergeRebases.empty() && _MergeRebases.count(std::make_pair(it->first.Scene, it->first.Group)))
			saved.insert(getBuilderGroup(it->first));
		std::map<CObjectId, CLink>::const_iterator link = it;
		while (link != _Links.end() && link->second.Parent.Type != Pivot && !isStored(link->second.Parent))
			link = _Links.find(link->second.Parent);
		if (link == _Links.end())
			continue;
		const CObjectId &parent = link->second.Parent;
		if (parent.Type == Pivot)
		{
			// a group an undo put away (putGroupAway)
			if (!_Pivots.count(parent.Group))
				continue;
			groups.insert(parent.Group);
		}
		links += linkEndToString(it->first, it->second.RowId, it->second.Shape) + "\t" +
			linkEndToString(parent, link->second.ParentRowId, link->second.ParentShape) + "\n";
	}
	std::string text = std::string(GroupListHeader) + "\n";
	for (std::set<std::string>::const_iterator it = groups.begin(); it != groups.end(); ++it)
	{
		const CPivot &pivot = _Pivots.find(*it)->second;
		const CTransform &transform = saved.count(*it) ? pivot.Transform : pivot.Loaded;
		text += toString("%s\t%s\t%s\t%s\t%s\t%u\t%u\n", GroupLineTypes[Pivot], it->c_str(), pivot.Continent.c_str(),
			vectorToString(transform.Pos).c_str(), rotationToString(transform.Rot).c_str(), (uint)pivot.ByHand, pivot.Color);
	}
	return text + links;
}

void CWorldBuilder::saveGroups()
{
	// in memory only there is no file (getSlotKey)
	if (!_EntryTaken || _EntryKey.MemoryOnly || _GroupListKept)
		return;
	std::string text = getGroupList();
	if (text == _GroupList)
		return;
	// also when it fails: the message comes once for each change
	_GroupList = text;
	_GroupListFailed = !replaceTextFile(groupListFileName(), text, "uiWbGroupsFailed");
}

// A link that would close a circle is damaged too: linkRoot would never end. The ends of a link read are told by what
// they are and not by their place, as someone may have moved them since (resolveLinks).
bool CWorldBuilder::readGroupLine(const std::string &line)
{
	std::vector<std::string> cols;
	explode(line, std::string("\t"), cols, false);
	if (cols.size() == GroupLineColumns || cols.size() == GroupLineColumns - 1)
	{
		CPivot pivot;
		CVector rot;
		if (cols[0] != GroupLineTypes[Pivot] || cols[1].empty() || _Pivots.count(cols[1]) ||
			!vectorFromString(cols[3], pivot.Transform.Pos) || !vectorFromString(cols[4], rot) || (cols[5] != "0" && cols[5] != "1") ||
			(cols.size() == GroupLineColumns && !indexFromString(cols[6], pivot.Color)))
			return false;
		pivot.Transform.Rot = fromEulerZXY(rot * (float)(Pi / 180.0));
		pivot.Transform.Scale.set(1.f, 1.f, 1.f);
		pivot.Loaded = pivot.Transform;
		pivot.Continent = cols[2];
		pivot.ByHand = cols[5] == "1";
		_Pivots[cols[1]] = pivot;
		return true;
	}
	CObjectId child;
	CLink link;
	if (cols.size() != 2 * LinkEndColumns || !linkEndFromColumns(&cols[0], child, link.RowId, link.Shape) ||
		!linkEndFromColumns(&cols[LinkEndColumns], link.Parent, link.ParentRowId, link.ParentShape) ||
		child.Type == Pivot || _Links.count(child) || reachesChild(link.Parent, child) ||
		(link.Parent.Type == Pivot && !_Pivots.count(link.Parent.Group)))
		return false;
	link.Pending = link.NonFinalChild = link.NonFinalParent = true;
	_Links[child] = link;
	return true;
}

void CWorldBuilder::loadGroups()
{
	_GroupList = std::string(GroupListHeader) + "\n";
	_GroupListKept = _GroupListFailed = false;
	if (_EntryKey.MemoryOnly)
		return;
	const std::string fileName = groupListFileName();
	bool exists;
	std::vector<std::string> lines;
	if (!readListLines(fileName, lines, exists))
	{
		_GroupListKept = true;
		displayFileMessage("uiWbGroupsUnread", fileName);
		return;
	}
	if (!lines.empty())
	{
		join(lines, "\n", _GroupList);
		_GroupList += "\n";
	}
	const bool known = !lines.empty() && lines[0] == GroupListHeader;
	// without its last line break the file was cut in its last line, which may still read as a whole one
	bool damaged = !lines.empty() && (!known || CFile::getFileSize(fileName) < _GroupList.size());
	for (uint i = 1; known && i < lines.size(); ++i)
	{
		if (!readGroupLine(lines[i]))
		{
			warnBadLine(i, fileName);
			damaged = true;
		}
	}
	if (damaged)
	{
		std::string backup;
		_GroupListKept = !backUpListFile(fileName, lines, backup);
		displayFileMessage(_GroupListKept ? "uiWbGroupsUnread" : "uiWbGroupsDamaged", _GroupListKept ? fileName : backup);
		// what could be read
		_GroupList.clear();
		saveGroups();
	}
}

// ***************************************************************************
// input
// ***************************************************************************

// an edit box only takes the keys of its own key set, so Delete while typing would delete the selection; an open
// question or menu waits on the scene as it was
static bool isKeyboardTaken()
{
	return CWidgetManager::getInstance()->getCaptureKeyboard() || CWidgetManager::getInstance()->hasModal();
}

static bool isStepKey(TKey key)
{
	return key == KeyLEFT || key == KeyRIGHT || key == KeyUP || key == KeyDOWN || key == KeyPRIOR || key == KeyNEXT;
}

/** The gizmo axis a step key goes along or around, as the camera sees the gizmo: its axis nearest to the vertical is up,
  * of the other two the one nearer to the camera's right is to the side, and the last one goes away from the camera.
  * Left and Right move to the side, Up and Down away and back, Page Up and Down in height. False for a key that does
  * nothing here, as a collision box turns around its up axis only.
  */
bool CWorldBuilder::getKeyAxis(TKey key, const CMatrix &gizmo, sint &axis, bool &forward) const
{
	enum { Side, Away, Up };
	uint pair = key == KeyLEFT || key == KeyRIGHT ? Side : (key == KeyUP || key == KeyDOWN ? Away : Up);
	forward = key == KeyRIGHT || key == KeyUP || key == KeyPRIOR;
	if (_GizmoMode == Scale)
	{
		// the box's width and depth together, and its height
		axis = _CollisionMode && pair == Up ? 2 : GizmoCenter;
		return true;
	}
	CVector right = MainCam.getMatrix().getI();
	const CVector ways[3] = { right, CVector::K ^ right, CVector::K };
	uint axes[3];
	axes[Up] = 0;
	for (uint a = 1; a < 3; ++a)
	{
		if (fabs(getAxis(gizmo, a).z) > fabs(getAxis(gizmo, axes[Up]).z))
			axes[Up] = a;
	}
	axes[Side] = (axes[Up] + 1) % 3;
	axes[Away] = (axes[Up] + 2) % 3;
	if (fabs(getAxis(gizmo, axes[Away]) * right) > fabs(getAxis(gizmo, axes[Side]) * right))
		std::swap(axes[Side], axes[Away]);
	if (_GizmoMode == Rotate)
	{
		// Left turns counterclockwise seen from above, Up tips the top away, Page Up turns counterclockwise on the screen
		static const uint around[3] = { Up, Side, Away };
		if (_CollisionMode && pair != Side)
			return false;
		pair = around[pair];
		forward = !forward;
	}
	axis = axes[pair];
	if (getAxis(gizmo, axis) * ways[pair] < 0.f)
		forward = !forward;
	return true;
}

/** A held arrow or Page key drags the gizmo without the pointer, from its press to its release: one undo step, each repeat
  * one step further from the start.
  */
void CWorldBuilder::startKeyDrag(TKey key, bool fine)
{
	std::vector<CDecorIG> igs;
	getDecorIGs(igs);
	CMatrix gizmo;
	float size;
	sint axis;
	bool forward;
	if (!getDragGizmo(igs, gizmo, size) || !getKeyAxis(key, gizmo, axis, forward))
		return;
	float step = _MoveStep;
	if (_GizmoMode == Scale)
		step = KeyScaleStep;
	else if (_GizmoMode == Rotate)
		step = (_RotateStep > 0.f ? _RotateStep : KeyTurnStep) * (float)Pi / 180.f;
	if (fine)
		step *= KeyFineStep;
	if (_GizmoMode == Scale)
		_DragKeyStep = forward ? 1.f + step : 1.f / (1.f + step);
	else
		_DragKeyStep = forward ? step : -step;
	_DragKeySteps = 0;
	_DragKey = key;
	startDrag(igs, axis, 0, 0);
	// refused, with its message
	if (_Drag != GizmoDrag)
		_DragKey = KeyCount;
	else
		stepKeyDrag();
}

void CWorldBuilder::stepKeyDrag()
{
	++_DragKeySteps;
	updateDrag(0, 0);
	callWorldBuilderLua("showTransform");
}

/** A key the builder took stays taken until it is released or pressed anew, whatever was clicked, closed, loaded or
  * undone meanwhile, so its repeats never walk the character and do nothing again.
  */
bool CWorldBuilder::repeatsTakenKey(const CEventDescriptorKey &key, bool repeat)
{
	// typed characters and strings carry no key
	if ((key.getKeyEventType() != CEventDescriptorKey::keydown && key.getKeyEventType() != CEventDescriptorKey::keyup)
		|| !_TakenKeys.count(key.getKey()))
		return false;
	bool held = key.getKeyEventType() == CEventDescriptorKey::keydown && repeat;
	if (!held)
		_TakenKeys.erase(key.getKey());
	if (key.getKey() == _DragKey)
	{
		// input comes before the frame's update()
		if (held && canEdit() && !isKeyboardTaken())
			stepKeyDrag();
		else
			stopDrag();
	}
	return held;
}

bool CWorldBuilder::handleEvent(const CEventDescriptor &event, bool repeat)
{
	if (event.getType() == CEventDescriptor::key && repeatsTakenKey((const CEventDescriptorKey &)event, repeat))
		return true;
	if (!_Active)
		return false;

	if (event.getType() == CEventDescriptor::system)
	{
		const CEventDescriptorSystem &system = (const CEventDescriptorSystem &)event;
		// the button release does not come while the window has no focus
		if (system.getEventTypeExtended() == CEventDescriptorSystem::setfocus && !((const CEventDescriptorSetFocus &)system).hasFocus())
		{
			stopDrag();
			callWorldBuilderLua("leaveDrag");
			setPointerButtons(noButton);
			_RiseDown = _SinkDown = false;
		}
		return false;
	}
	// with nothing to edit only what moves the free camera is the builder's, and F for a shape viewed; input comes before
	// the frame's update()
	const bool edits = canEdit();
	const bool viewing = getViewedShape() >= 0;
	if (!edits && !_EyeAtViewPos && !(viewing && event.getType() == CEventDescriptor::key))
		return false;

	if (event.getType() == CEventDescriptor::key)
	{
		const CEventDescriptorKey &key = (const CEventDescriptorKey &)event;
		// typed characters and strings carry no key
		if (key.getKeyEventType() != CEventDescriptorKey::keydown && key.getKeyEventType() != CEventDescriptorKey::keyup)
			return false;
		TKey k = key.getKey();
		bool plain = !key.getKeyCtrl() && !key.getKeyShift() && !key.getKeyAlt();
		if (k == KeyQ || k == KeyE)
		{
			bool &held = k == KeyE ? _RiseDown : _SinkDown;
			if (key.getKeyEventType() == CEventDescriptorKey::keyup)
				held = false;
			// the free camera flies down and up with them instead of their game action (E: encyclopedia); a key map
			// that walks with them (Q in ZQSD) keeps walking
			if (key.getKeyEventType() != CEventDescriptorKey::keydown || !_EyeAtViewPos || !plain
				|| CWidgetManager::getInstance()->getCaptureKeyboard() || isMoveKey(k))
				return false;
			held = true;
			return true;
		}
		if (!(edits || (viewing && k == KeyF)) || key.getKeyEventType() != CEventDescriptorKey::keydown || isKeyboardTaken())
			return false;
		// Ctrl+Alt+Z, Ctrl+Alt+D and Ctrl+Shift+D keep their game actions (keys.xml)
		bool ctrlKey = (k == KeyZ || k == KeyY || k == KeyD) && !key.getKeyAlt() && !key.getKeyShift();
		// Shift+G and Ctrl+Alt+G keep their game actions
		bool gridKey = k == KeyG && plain;
		// a digit with Shift, Ctrl or Alt keeps its game action (shortcuts, shortcut bars, hotbar, 3d filters: keys.xml)
		bool modeKey = (k == Key0 || k == Key1 || k == Key2 || k == Key3 || k == Key4) && plain;
		// with the game camera and nothing to focus on, F stays the game's (contact list); Shift+F and Alt+F always do
		bool focusKey = k == KeyF && plain && (_EyeAtViewPos || !_Selection.empty() || viewing);
		bool builderKey = k == KeyDELETE || k == KeyEND || modeKey || (k == KeyH && !key.getKeyCtrl()) || focusKey || gridKey;
		// a step key held since before the selection goes on walking, and flies while a mouse button is held
		bool stepKey = isStepKey(k) && !repeat && !key.getKeyCtrl() && !key.getKeyAlt() && _GizmoMode != Select && !_Placing
			&& GetMouseButtonsState() == noButton;
		if (!(builderKey || stepKey || (ctrlKey && key.getKeyCtrl())))
			return false;
		// a held step key ends with the next key, which then does its work
		if (_DragKey != KeyCount)
			stopDrag();
		// during a drag the selection must stay as the drag started, and the keys do not reach the game actions
		if (_Drag == GizmoDrag || _Drag == BrushDrag)
		{
			_TakenKeys.insert(k);
			return true;
		}
		readSceneBeforeAction();
		if (stepKey)
		{
			std::vector<CDecorIG> igs;
			getDecorIGs(igs);
			CMatrix gizmo;
			float size;
			if (!getDragGizmo(igs, gizmo, size))
				return false;
		}
		// a player keeps the game's auto walk, run / walk and action bars (keys.xml) where the builder has nothing to do
		if (isPlayer() && (((k == KeyEND || (k == KeyF && !viewing) || modeKey || k == KeyDELETE || k == KeyD) && _Selection.empty())
			|| (k == KeyZ && _Undo.empty()) || (k == KeyY && _Redo.empty())))
			return false;
		// held since before the builder could take it (repeatsTakenKey)
		if (repeat)
			return true;
		_TakenKeys.insert(k);
		// a row typed into the window and left goes in before the key's edit, as its own undo step
		callWorldBuilderLua("applyLeftRow");
		if (stepKey)
		{
			startKeyDrag(k, key.getKeyShift());
			return true;
		}
		switch (k)
		{
		case KeyZ:
			undo();
			break;
		case KeyY:
			redo();
			break;
		case KeyD:
			callWorldBuilderLua("duplicate");
			break;
		case KeyDELETE:
			deleteSelection();
			break;
		case KeyEND:
			dropSelectionToGround();
			break;
		case KeyF:
			focusSelection();
			break;
		case KeyH:
			if (key.getKeyAlt())
				showAll();
			else if (key.getKeyShift())
				hideUnselected();
			else
				hideSelection();
			break;
		case KeyG:
		{
			// the check box follows the leaf, and Lua passes the snap on
			CCDBNodeLeaf *grid = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:WORLD_BUILDER:GRID");
			grid->setValueBool(!grid->getValueBool());
			break;
		}
		case Key1:
			setGizmoMode(Move);
			break;
		case Key2:
			setGizmoMode(Rotate);
			break;
		case Key3:
			setGizmoMode(Scale);
			break;
		case Key4:
			toggleCollisionMode();
			break;
		default:
			setGizmoMode(Select);
			break;
		}
		return true;
	}

	if (event.getType() != CEventDescriptor::mouse)
		return false;
	const CEventDescriptorMouse &mouse = (const CEventDescriptorMouse &)event;
	if (!edits && _Drag != CameraDrag && mouse.getEventTypeExtended() != CEventDescriptorMouse::mousewheel)
		return false;
	sint32 x, y;
	R2::CTool::getMousePos(x, y);

	switch (mouse.getEventTypeExtended())
	{
	case CEventDescriptorMouse::mousewheel:
		// with the game camera the wheel zooms it
		if (!_EyeAtViewPos)
			return false;
		if (isRightButtonDown())
		{
			_FlySpeed *= mouse.getWheel() > 0 ? FlySpeedWheelFactor : 1.f / FlySpeedWheelFactor;
			clamp(_FlySpeed, MinFlySpeedFactor, MaxFlySpeedFactor);
			callWorldBuilderLua("setFlySpeed", ClientCfg.Fly * _FlySpeed);
			_RightUsed = true;
		}
		// a gizmo drag follows the pointer on the screen, which a zoom would move under it
		else if (_Drag != GizmoDrag)
		{
			// several notches in one frame are one zoom, from the camera as it was rendered (updateCamera)
			_ZoomNotches += mouse.getWheel();
		}
		return true;
	case CEventDescriptorMouse::mouseleftdown:
	{
		// a camera drag keeps the mouse until the middle button is released
		if (_Drag == CameraDrag)
			return true;
		// with the game camera both buttons walk
		if (!_EyeAtViewPos && isRightButtonDown())
		{
			_OwnsClick = false;
			return false;
		}
		// a value typed into the window is applied when the keyboard leaves its row, before the click's edit, and the
		// hotkeys work again
		CWidgetManager::getInstance()->setCaptureKeyboard(NULL);
		callWorldBuilderLua("applyLeftRow");
		readSceneBeforeAction();
		std::vector<CDecorIG> igs;
		getDecorIGs(igs);
		// while the palette has a shape armed, the click places it, also over the gizmo
		CMatrix gizmo;
		float size;
		sint axis = _Placing || _GizmoMode == Select || !getDragGizmo(igs, gizmo, size) ? -1 : pickGizmoAxis(gizmo, size, x, y);
		if (axis < 0 && !_Placing)
		{
			// a shape with its own action (shown-only groups, zone shapes) keeps it while the builder is open
			uint32 w, h;
			R2::CTool::getScreenSize(w, h);
			sint32 idx;
			CShapeInstanceReference ref = EntitiesMngr.getShapeInstanceUnderPos((float)x / (float)w, (float)y / (float)h, idx);
			if (!ref.Instance.empty() && !ref.ContextURL.empty())
			{
				_OwnsClick = false;
				return false;
			}
		}
		_OwnsClick = true;
		pressClick(x, y);
		// the second click of a double click is no drag before it moves
		if (axis >= 0 && !_SecondClick)
		{
			startDrag(igs, axis, x, y);
			// a drag startDrag refused, with its message, selects nothing either
			if (_Drag != GizmoDrag)
				return true;
		}
		if (_Placing && _BrushOn)
		{
			callWorldBuilderLua("startStroke");
			// refused, with its message
			if (_Drag != BrushDrag)
				return true;
		}
		else if (_Drag != GizmoDrag)
		{
			_Drag = ClickPending;
			_DragAxis = axis;
			_DragStartX = x;
			_DragStartY = y;
		}
		R2::CTool::captureMouse();
		return true;
	}
	case CEventDescriptorMouse::mousemove:
		if (_DragKey != KeyCount)
			return false;
		// an armed click places where it is released, however far the pointer moved
		if (_Drag == ClickPending && !_Placing && (abs(x - _DragStartX) > ClickPixels || abs(y - _DragStartY) > ClickPixels))
		{
			if (_DragAxis < 0)
				_Drag = BoxSelect;
			else
			{
				std::vector<CDecorIG> igs;
				getDecorIGs(igs);
				startDrag(igs, _DragAxis, _DragStartX, _DragStartY);
				if (_Drag != GizmoDrag)
					cancelDrag();
			}
		}
		if (_Drag == GizmoDrag)
		{
			updateDrag(x, y);
			callWorldBuilderLua("showTransform");
			return true;
		}
		return _Drag != NoDrag;
	case CEventDescriptorMouse::mouseleftup:
	{
		TDrag drag = _Drag;
		if (drag == NoDrag)
			return false;
		if (drag == CameraDrag)
			return true;
		if (drag == BrushDrag)
		{
			endStroke(true);
			return true;
		}
		const bool onGizmo = _DragAxis >= 0;
		stopDrag();
		bool add = R2::CTool::isShiftDown() || R2::CTool::isCtrlDown();
		if (drag == BoxSelect)
		{
			boxSelect(_DragStartX, _DragStartY, x, y, add);
		}
		else if (drag == ClickPending && _Placing)
		{
			// the press captured the mouse: a release over a window, where the ghost is hidden, places nothing;
			// placeShape tells a release without ground
			if (!R2::CTool::isMouseOnUI())
				callWorldBuilderLua("clickPlace", R2::CTool::isShiftDown());
		}
		else if (drag == ClickPending)
		{
			const std::vector<CObjectId> before = _Selection;
			CObjectId id;
			const bool hit = pickObject(x, y, id);
			const bool done = (hit && doubleClick(id, add)) || onGizmo;
			if (hit && !done)
			{
				CObjectId clicked = clickedObject(id);
				// the objects of a group may be selected one by one (selectGroup, Alt): they go out as the group
				if (add && isSelected(id) && !(clicked == id))
				{
					for (sint i = (sint)_Selection.size() - 1; i >= 0; --i)
					{
						if (linkRoot(_Selection[i]) == clicked)
							unselect(i);
					}
					onChange();
				}
				else
					select(clicked, add);
			}
			else if (!add && !done)
			{
				clearSelection();
				onChange();
			}
			releaseClick(id, before);
		}
		// a click on the gizmo, which moved nothing, is the first of a double click too
		else if (!_SecondClick && x == _LastClick.X && y == _LastClick.Y)
		{
			CObjectId id;
			pickObject(x, y, id);
			releaseClick(id, _Selection);
		}
		return true;
	}
	default:
		return false;
	}
}

bool CWorldBuilder::openContextMenu()
{
	// a short right click puts the armed shape away and opens no menu
	if (rightButtonUsed() || cancelPlacing())
		return true;
	if (!_Active || _Selection.empty())
		return false;
	sint32 x, y;
	R2::CTool::getMousePos(x, y);
	float dist;
	if (!pickObject(x, y, _MenuObject, &dist) || (!isSelected(_MenuObject) && !isSelected(clickedObject(_MenuObject))))
		return false;
	// for Set pivot here and Select all; the menu offers Set pivot here only where the ray met a surface
	_HasMenuPos = raySurface(x, y, _MenuPos);
	// a placed shape is picked by its box: through the gap of an arch the ray meets what lies behind it or nothing, and
	// the pivot goes to the front of the box then
	R2::CTool::CWorldViewRay ray;
	CMatrix box;
	if (_MenuObject.Type == SceneShape && viewRay(x, y, ray) && getWorldBox(_MenuObject, box) && !(_HasMenuPos && boxContains(box, _MenuPos)))
	{
		_MenuPos = ray.Origin + ray.Dir * dist;
		_HasMenuPos = true;
	}
	callWorldBuilderLua("contextMenu", _HasMenuPos);
	return true;
}

bool CWorldBuilder::selectMenuObject(const CObjectId &object)
{
	_MenuObject = windowObject(object);
	_HasMenuPos = false;
	if (!isSelected(_MenuObject))
		select(_MenuObject, false);
	return isSelected(_MenuObject);
}

// ***************************************************************************
// free camera
// ***************************************************************************

// The controls go back to the game camera before any builder code runs (CUserEntity::tp gives them back in the frame's
// network update, and the game camera reads the wheel right after it).
void CWorldBuilder::teleported()
{
	_TeleportWheelDrop = _EyeAtViewPos;
	_Teleported = true;
	leaveFreeEye();
}

void CWorldBuilder::leaveFreeEye()
{
	if (_EyeAtViewPos)
		dropGameWheel();
	_EyeAtViewPos = false;
}

// a far TP pumps the events of its loading screen after teleported(), before the game camera's first frame
void CWorldBuilder::farTPJoined()
{
	if (_TeleportWheelDrop)
		dropGameWheel();
	_TeleportWheelDrop = false;
}

void CWorldBuilder::readFreeCamera()
{
	_FreeCamera = NLGUI::CDBManager::getInstance()->getDbProp(FreeCameraLeaf)->getValueBool();
}

// the check box follows, and its link calls readFreeCamera
void CWorldBuilder::toggleFreeCamera()
{
	NLGUI::CDBManager::getInstance()->getDbProp(FreeCameraLeaf)->setValueBool(!_FreeCamera);
}

// A teleport, also "move character here", goes back to the interface mode (CUserEntity::tp), and so does a Lua camera
// change or a reload of the config (CView::cameraDistance): while the switch is on, fly mode is taken again. Only after
// a teleport (teleported) the free camera starts again at the player; otherwise it stays where it was.
void CWorldBuilder::applyFreeCamera()
{
	bool flying = UserControls.mode() == CUserControls::AIMode;
	bool keepEye = false;
	if (!flying)
	{
		stopCameraMoves();
		keepEye = _EyeAtViewPos;
		leaveFreeEye();
	}
	if (_FreeCamera && !flying)
	{
		startFlyMode();
	}
	else if (!_FreeCamera && flying)
	{
		stopCameraMoves();
		leaveFreeEye();
		// the same way out as the "toggle_fly" action handler
		UserEntity->viewMode(UserEntity->viewMode());
	}
	if (_FreeCamera && !_EyeAtViewPos)
	{
		// this frame was rendered from the game camera's eye: without a place to keep, the free camera starts there
		CVector eye = keepEye ? _FreeEye : View.currentViewPos();
		_EyeAtViewPos = true;
		View.viewPos(eye);
		if (keepEye)
			View.view(_FreeView);
	}
	if (_EyeAtViewPos)
	{
		_FreeEye = View.viewPos();
		_FreeView = View.view();
	}
}

void CWorldBuilder::stopCameraMoves()
{
	if (_Drag == CameraDrag)
		cancelDrag();
	_Focusing = false;
	_ZoomNotches = 0;
	_RiseDown = _SinkDown = false;
}

void CWorldBuilder::mouseButton(TMouseButton button, bool down)
{
	if (!_Active)
		return;
	// the pointer does not count a press with Ctrl, Shift or Alt held (HandleSystemCursorCapture), which the event has beside
	// the button, but a drag of the windows may start with one
	if (down)
		setPointerButtons(button);
	// a click ends the drag of a held key before it does its own work
	if (down && _DragKey != KeyCount)
		stopDrag();
	// a camera drag goes on until the middle button's release (handleEvent)
	if ((button & leftButton) && !down)
	{
		if (_Drag != CameraDrag)
			stopDrag();
		return;
	}
	// A short right click ends a stroke without its shapes. It is told here, before the left button's release that may
	// come in the same frame would place them.
	if ((button & rightButton) && _Drag == BrushDrag)
	{
		sint32 x, y;
		R2::CTool::getMousePos(x, y);
		if (down)
		{
			_RightPressTime = CTime::getLocalTime();
			_RightPressX = x;
			_RightPressY = y;
		}
		else if (!_RightUsed && CTime::getLocalTime() - _RightPressTime <= UserControls.timeLongClick()
			&& abs(x - _RightPressX) <= ClickPixels && abs(y - _RightPressY) <= ClickPixels)
		{
			// the drop gives the mouse back, and the camera's controls then take the same release for a click
			cancelDrag();
			_RightUsed = true;
		}
	}
	// the release keeps _RightUsed: the fly mode reads it after this event to tell a click
	if ((button & rightButton) && down)
		_RightUsed = false;
	if (!(button & middleButton) || !_EyeAtViewPos)
		return;
	if (!down)
	{
		if (_Drag == CameraDrag)
		{
			// the pointer moves since the last frame still count
			dragCamera();
			cancelDrag();
		}
		return;
	}
	if (_Drag == NoDrag && !isRightButtonDown() && !R2::CTool::isMouseOnUI())
		startCameraDrag(R2::CTool::isShiftDown());
}

float CWorldBuilder::flyRise() const
{
	// an edit box that takes the keyboard meanwhile also takes the key release, and its typing flies nothing
	if (!_Active || CWidgetManager::getInstance()->getCaptureKeyboard())
		return 0.f;
	bool rise = _RiseDown && Driver->AsyncListener.isKeyDown(KeyE);
	bool sink = _SinkDown && Driver->AsyncListener.isKeyDown(KeyQ);
	return (rise ? 1.f : 0.f) - (sink ? 1.f : 0.f);
}

bool CWorldBuilder::getBounds(const std::vector<CObjectId> &ids, CAABBox &bounds) const
{
	std::vector<CObjectRef> objects;
	for (uint i = 0; i < ids.size(); ++i)
		objects.push_back(resolve(ids[i]));
	return getBounds(objects, bounds);
}

bool CWorldBuilder::getBounds(const std::vector<CObjectRef> &objects, CAABBox &bounds) const
{
	bool found = false;
	for (uint i = 0; i < objects.size(); ++i)
	{
		const CObjectRef &object = objects[i];
		CTransform place;
		CMatrix box;
		CAABBox objectBounds;
		if (!getTransform(object, place) || !getWorldBox(object, box))
			continue;
		getStandingBounds(object.Instance, box, place.Pos.z, objectBounds);
		bounds = found ? CAABBox::computeAABBoxUnion(bounds, objectBounds) : objectBounds;
		found = true;
	}
	return found;
}

bool CWorldBuilder::getSelectionSphere(CVector &center, float &radius) const
{
	std::vector<CObjectId> list;
	CAABBox bounds;
	if (!getBounds(withMembers(_Selection, list), bounds))
		return false;
	center = bounds.getCenter();
	radius = bounds.getRadius();
	return true;
}

bool CWorldBuilder::rayCamera(sint32 x, sint32 y, CVector &origin, CVector &dir, float &dist)
{
	R2::CTool::CWorldViewRay ray;
	if (!viewRay(x, y, ray))
		return false;
	origin = ray.Origin;
	dir = ray.Dir;
	dist = FLT_MAX;
	CVector pos;
	if (raySurface(x, y, pos))
		dist = (pos - origin) * dir;
	CObjectId id;
	float objectDist;
	if (pickObject(x, y, id, &objectDist, true))
		dist = std::min(dist, objectDist);
	return dist != FLT_MAX;
}

// The pivot: the selection when it is on the screen, otherwise the point under the pointer. Without either the
// camera turns in place, and a pan moves as for a point one second of flight ahead.
void CWorldBuilder::startCameraDrag(bool pan)
{
	sint32 x, y;
	R2::CTool::getMousePos(x, y);
	CVector eye = View.viewPos();
	CVector center, screen, origin, dir;
	float radius, dist;
	uint32 w, h;
	R2::CTool::getScreenSize(w, h);
	CScreenProjection proj;
	if (getSelectionSphere(center, radius) && proj.project(center, screen)
		&& !proj.beyondFar(center) && screen.x >= 0.f && screen.x <= (float)w && screen.y >= 0.f && screen.y <= (float)h)
		_CameraPivot = center;
	else if (rayCamera(x, y, origin, dir, dist))
		_CameraPivot = origin + dir * dist;
	else if (pan)
		_CameraPivot = eye + View.view().normed() * ClientCfg.Fly * _FlySpeed;
	else
		_CameraPivot = eye;
	_CameraPan = pan;
	_Focusing = false;
	_Drag = CameraDrag;
	_DragStartX = x;
	_DragStartY = y;
	R2::CTool::captureMouse();
}

void CWorldBuilder::dragCamera()
{
	sint32 x, y;
	R2::CTool::getMousePos(x, y);
	float dx = (float)(x - _DragStartX);
	float dy = (float)(y - _DragStartY);
	_DragStartX = x;
	_DragStartY = y;
	if (dx == 0.f && dy == 0.f)
		return;
	CVector eye = View.viewPos();
	if (_CameraPan)
	{
		// the point under the pointer stays under it; the screen y goes up
		const CMatrix &cam = MainCam.getMatrix();
		float size = pixelSize(_CameraPivot);
		View.viewPos(eye - cam.getI().normed() * (dx * size) - cam.getK().normed() * (dy * size));
		return;
	}
	uint32 w, h;
	R2::CTool::getScreenSize(w, h);
	// the near side of the pivot follows the pointer
	float yaw = -dx / (float)w * OrbitScreenAngle;
	float pitch = dy / (float)w * OrbitScreenAngle;
	CVector view = View.view().normed();
	float curPitch = asinf(view.z);
	// the right button look goes nearer to the poles: only a turn further toward them is held back
	clamp(pitch, std::min(0.f, -MaxCameraPitch - curPitch), std::max(0.f, MaxCameraPitch - curPitch));
	CMatrix rot;
	rot.rotateZ(yaw);
	view = rot.mulVector(view);
	CVector offset = rot.mulVector(eye - _CameraPivot);
	CVector right = view ^ CVector::K;
	if (!right.isNull())
	{
		rot.identity();
		rot.setRot(CQuat(right.normed(), pitch));
		view = rot.mulVector(view);
		offset = rot.mulVector(offset);
	}
	View.view(view.normed());
	View.viewPos(_CameraPivot + offset);
}

// the distance from the eye to the near plane's farthest corner: a surface closer than this shows through the frustum
static float cameraClearance()
{
	float left, right, bottom, top, znear, zfar;
	MainCam.getFrustum(left, right, bottom, top, znear, zfar);
	return sqrtf(sqr(znear) + sqr(std::max(fabsf(left), fabsf(right))) + sqr(std::max(fabsf(bottom), fabsf(top))));
}

/** The faces a placed shape meets the camera with, in world space, three corners each: its visual collision mesh, as
  * the camera collision manager reads it (mesh_camera_col_manager.cpp), else its system geometry, else its box, so an
  * opening the shape has stays open. False when only the box is known.
  */
static bool getShapeFaces(UInstance inst, const CMatrix &box, std::vector<CVector> &faces)
{
	faces.clear();
	CMatrix world = inst.getMatrix();
	UShape shape = inst.getShape();
	UVisualCollisionMesh colMesh;
	if (!shape.empty())
		shape.getVisualCollisionMesh(colMesh);
	if (!colMesh.empty())
	{
		const std::vector<CVector> &vertices = colMesh.getVertices();
		const std::vector<uint16> &triangles = colMesh.getTriangles();
		for (uint i = 0; i < triangles.size(); ++i)
			faces.push_back(world * vertices[triangles[i]]);
		return true;
	}
	CMeshBase *mesh = shape.empty() ? NULL : dynamic_cast<CMeshBase *>(shape.getObjectPtr());
	if (mesh && !mesh->getSystemGeometry().empty())
	{
		const CRayMesh &geometry = mesh->getSystemGeometry();
		for (uint i = 0; i < geometry.Triangles.size(); ++i)
			faces.push_back(world * geometry.Vertices[geometry.Triangles[i]]);
		return true;
	}
	// the corners of each side of the unit box (boxCorner), two triangles a side
	static const uint sides[6][4] = { {0, 2, 6, 4}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 5, 7, 6} };
	for (uint i = 0; i < 6; ++i)
	{
		const uint triangles[2][3] = { {sides[i][0], sides[i][1], sides[i][2]}, {sides[i][0], sides[i][2], sides[i][3]} };
		for (uint t = 0; t < 2; ++t)
		{
			for (uint c = 0; c < 3; ++c)
				faces.push_back(box * boxCorner(triangles[t][c]));
		}
	}
	return false;
}

// where the vertical line through a point meets a face, and whether the face looks up there (the normal of
// snapToGround, visual_collision_entity.cpp)
struct CLineHit
{
	float	Z;
	bool	Up;
};

// false when the vertical line through pos misses the face or runs along it
static bool hitsLine(const CVector &pos, const CVector &a, const CVector &b, const CVector &c, CLineHit &hit)
{
	CVector normal = (b - a) ^ (c - a);
	if (normal.z == 0.f)
		return false;
	// pos's x and y inside the face's projection, by the side of each edge
	float d0 = (b.x - a.x) * (pos.y - a.y) - (b.y - a.y) * (pos.x - a.x);
	float d1 = (c.x - b.x) * (pos.y - b.y) - (c.y - b.y) * (pos.x - b.x);
	float d2 = (a.x - c.x) * (pos.y - c.y) - (a.y - c.y) * (pos.x - c.x);
	if (!((d0 >= 0.f && d1 >= 0.f && d2 >= 0.f) || (d0 <= 0.f && d1 <= 0.f && d2 <= 0.f)))
		return false;
	hit.Z = a.z - (normal.x * (pos.x - a.x) + normal.y * (pos.y - a.y)) / normal.z;
	hit.Up = normal.z > 0.f;
	return true;
}

// The faces of two patches of the landscape do not quite meet: some leave a gap (16 mm measured), and a point on their edge
// may be in neither by the last step of its floats. A vertical line there misses the ground and meets what lies under it, as
// water, so it is tried at these places beside it as well. A gap of up to 2 cm does not hold all four.
static const CVector GapSteps[] = { CVector(0.f, 0.f, 0.f), CVector(0.02f, 0.01f, 0.f), CVector(-0.01f, 0.02f, 0.f),
	CVector(-0.02f, -0.01f, 0.f) };

static CLandscape &getDrawnLandscape()
{
	return ((CLandscapeUser *)Landscape)->getLandscape()->Landscape;
}

// The landscape's own faces around box, from the loaded patches whatever the render refined; without a landscape none.
static const std::vector<CTrianglePatch> &getLandscapeFaces(const CAABBox &box)
{
	// filled each frame of a flight: kept, as NeL keeps its own (visual_collision_entity.cpp)
	static std::vector<CTrianglePatch> faces;
	faces.clear();
	if (Landscape)
		getDrawnLandscape().buildTrianglesInBBox(box, faces, (uint8)std::min(Landscape->getTileMaxSubdivision(), (uint)ColumnTessLevel));
	return faces;
}

// a face of the landscape as the render refined it: its corners, and their places in its patch
struct CDrawnFace
{
	CVector			Corners[3];
	CUV				Places[3];
	const CPatch	*Patch;
	// where the tile lies that the face draws at pos, which is over or under it
	CVector			getTile(const CVector &pos) const;
};

CVector CDrawnFace::getTile(const CVector &pos) const
{
	const CVector one = Corners[1] - Corners[0], other = Corners[2] - Corners[0], way = pos - Corners[0];
	const float area = one.x * other.y - one.y * other.x;
	const CUV place = Places[0] + (Places[1] - Places[0]) * ((way.x * other.y - way.y * other.x) / area)
		+ (Places[2] - Places[0]) * ((one.x * way.y - one.y * way.x) / area);
	return Patch->computeVertex(std::max(0.f, std::min(1.f, place.U)), std::max(0.f, std::min(1.f, place.V)));
}

/** The landscape's faces in box as the render refined them: from the tile near distance on they are larger than the tiles,
  * and on steep land what they draw of a tile lies beside it.
  */
static void getDrawnFaces(const CAABBox &box, std::vector<CDrawnFace> &faces)
{
	faces.clear();
	if (!Landscape)
		return;
	CLandscape &landscape = getDrawnLandscape();
	const CLandscape &zones = landscape;
	static std::vector<CPatchBlockIdent> blocks;
	static std::vector<const CTessFace *> leaves;
	CAABBox reach = box;
	reach.setHalfSize(box.getHalfSize() + CVector(DrawnFaceMargin, DrawnFaceMargin, 0.f));
	landscape.buildPatchBlocksInBBox(reach, blocks);
	for (uint b = 0; b < blocks.size(); ++b)
	{
		// the blocks of a patch follow each other
		const CPatchIdent &patch = blocks[b].PatchId;
		if (b > 0 && blocks[b - 1].PatchId == patch)
			continue;
		CDrawnFace drawn;
		drawn.Patch = zones.getZone(patch.ZoneId)->getPatch(patch.PatchId);
		leaves.clear();
		drawn.Patch->appendTessellationLeaves(leaves);
		for (uint l = 0; l < leaves.size(); ++l)
		{
			const CTessFace &face = *leaves[l];
			// a corner is drawn between these two places (CTessVertex::computeGeomPos)
			CAABBox bounds;
			bounds.setMinMax(face.VBase->StartPos, face.VBase->StartPos);
			bounds.extend(face.VBase->EndPos);
			bounds.extend(face.VLeft->StartPos);
			bounds.extend(face.VLeft->EndPos);
			bounds.extend(face.VRight->StartPos);
			bounds.extend(face.VRight->EndPos);
			if (!bounds.intersect(box))
				continue;
			const CParamCoord corners[3] = { face.PVBase, face.PVLeft, face.PVRight };
			for (uint c = 0; c < 3; ++c)
			{
				drawn.Places[c] = CUV(corners[c].getS(), corners[c].getT());
				drawn.Corners[c] = landscape.getTesselatedPos(patch, drawn.Places[c]);
			}
			faces.push_back(drawn);
		}
	}
}

/** The height the tile at pos and height z is drawn at. Where the drawn landscape lies there more than once, as at the foot
  * of a wall and under a ledge, it is the face whose tile lies nearest to this one; how far it is over or under the tile
  * says nothing. A face draws no tile farther away than it is large, so none of other land; z where there is no face.
  */
static float getDrawnHeight(const std::vector<CDrawnFace> &faces, const CVector &pos, float z)
{
	const CVector tile(pos.x, pos.y, z);
	for (uint i = 0; i < sizeofarray(GapSteps); ++i)
	{
		const CVector place = pos + GapSteps[i];
		float drawn = z, nearest = FLT_MAX;
		for (uint f = 0; f < faces.size(); ++f)
		{
			const CVector (&corners)[3] = faces[f].Corners;
			CLineHit hit;
			if (!hitsLine(place, corners[0], corners[1], corners[2], hit) || !hit.Up)
				continue;
			const float size = std::max((corners[1] - corners[0]).norm(), std::max((corners[2] - corners[1]).norm(), (corners[0] - corners[2]).norm()));
			const float dist = (faces[f].getTile(place) - tile).norm();
			if (dist > size || dist >= nearest)
				continue;
			nearest = dist;
			drawn = hit.Z;
		}
		if (nearest < FLT_MAX)
			return drawn;
	}
	return z;
}

// The render interpolates the tiles while the column reads them at a fixed level (tessellation.cpp, landscape.cpp).
static float drawnHeight(const CVector &pos, float z)
{
	CAABBox column;
	column.setCenter(CVector(pos.x, pos.y, 0.f));
	column.setHalfSize(CVector(ColumnHalfSize, ColumnHalfSize, ColumnHalfHeight));
	static std::vector<CDrawnFace> faces;
	getDrawnFaces(column, faces);
	return getDrawnHeight(faces, pos, z);
}

// The landscape's faces in the vertical line through pos, or just beside it in a gap.
static void getColumnHits(const CVector &pos, std::vector<CLineHit> &hits)
{
	hits.clear();
	CAABBox column;
	column.setCenter(CVector(pos.x, pos.y, 0.f));
	column.setHalfSize(CVector(ColumnHalfSize, ColumnHalfSize, ColumnHalfHeight));
	const std::vector<CTrianglePatch> &faces = getLandscapeFaces(column);
	static std::vector<CLineHit> found;
	for (uint i = 0; i < sizeofarray(GapSteps); ++i)
	{
		const CVector place = pos + GapSteps[i];
		found.clear();
		for (uint f = 0; f < faces.size(); ++f)
		{
			CLineHit hit;
			if (hitsLine(place, faces[f].V0, faces[f].V1, faces[f].V2, hit))
				found.push_back(hit);
		}
		// in a cave or under a ledge a gap in the ground leaves the other land in the line
		if (found.size() > hits.size())
			hits.swap(found);
	}
}

CVector CWorldBuilder::getCollisionPlace(uint32 shapeIdx) const
{
	const CVector pos = EntitiesMngr.getInstanceColFinalPos(shapeIdx);
	// a continent without walk data has only the container (initPACS)
	if (!GR)
		return pos;
	std::map<uint32, std::pair<CVector, CVector> >::const_iterator known = _CollisionPlaces.find(shapeIdx);
	if (known != _CollisionPlaces.end() && known->second.first == pos)
		return known->second.second;
	CVector place = pos;
	const UGlobalPosition global = GR->retrievePosition(pos);
	// a floor whose walk data is not loaded yet reads as landscape: the place found is not kept then
	bool missing = false;
	if (global.InstanceId == -1)
	{
		// where retrievePosition looks
		CAABBox reach;
		reach.setCenter(pos);
		reach.setHalfSize(CVector(0.5f, 0.5f, 0.5f));
		countPacs(reach, missing);
	}
	float waterHeight;
	if (!GR->isInterior(global) && !GR->isWaterPosition(global, waterHeight))
	{
		std::vector<CLineHit> hits;
		getColumnHits(pos, hits);
		// the landscape there is not loaded yet
		if (hits.empty())
			return pos;
		place.z = hits[0].Z;
		for (uint i = 1; i < hits.size(); ++i)
		{
			if (fabsf(hits[i].Z - pos.z) < fabsf(place.z - pos.z))
				place.z = hits[i].Z;
		}
	}
	if (!missing)
		_CollisionPlaces[shapeIdx] = std::make_pair(pos, place);
	return place;
}

/** The height of the landscape face nearest above pos and of the nearest below it, and whether each looks up. False
  * without a face in the line.
  */
static bool getColumnFaces(const CVector &pos, float &above, bool &aboveUp, float &below, bool &belowUp)
{
	above = FLT_MAX;
	below = -FLT_MAX;
	aboveUp = belowUp = false;
	static std::vector<CLineHit> hits;
	getColumnHits(pos, hits);
	for (uint i = 0; i < hits.size(); ++i)
	{
		if (hits[i].Z > pos.z && hits[i].Z < above)
		{
			above = hits[i].Z;
			aboveUp = hits[i].Up;
		}
		else if (hits[i].Z <= pos.z && hits[i].Z > below)
		{
			below = hits[i].Z;
			belowUp = hits[i].Up;
		}
	}
	return above != FLT_MAX || below != -FLT_MAX;
}

/** Only a forward zoom onto what is under the pointer lowers the camera, towards that point, stopping ZoomStopMargin
  * before it. The ground far from the eye is not known in one frame (zones and PACS stream around the camera), so every
  * other zoom keeps or raises the height: along the pointer ray with its height part clamped, by a fraction of the
  * distance to the hit or, without one, by NoHitNotchFlight of flight per notch. A frame's move stays within reach of
  * the tiles the landscape knows, and stops ZoomStopMargin before every surface it would meet.
  */
void CWorldBuilder::zoomCamera(sint notches, float reach)
{
	sint32 x, y;
	R2::CTool::getMousePos(x, y);
	R2::CTool::CWorldViewRay ray;
	float farDist;
	if (!viewRay(x, y, ray, &farDist))
		return;
	CVector eye = View.viewPos();
	// the pick does not see a box-only shape (getShapeFaces) whose box holds the eye or the ray's start: its box keeps
	// the camera from a forward notch, and a backward one leaves it (cameraContact)
	if (notches > 0)
	{
		std::vector<CObjectRef> shapes;
		getCameraShapes(shapes);
		std::vector<CVector> faces;
		for (uint i = 0; i < shapes.size(); ++i)
		{
			CMatrix box;
			if (getWorldBox(shapes[i], box) && (boxContains(box, eye) || boxContains(box, ray.Origin)) &&
				!getShapeFaces(shapes[i].Instance, box, faces))
				return;
		}
	}
	float dist;
	bool hit = zoomHit(x, y, ray.Origin, ray.Dir, farDist, dist);
	// from this frame's eye: a fly key moved it after the ray was cast from last frame's camera (r2/tool.cpp)
	CVector toHit = hit ? ray.Origin + ray.Dir * dist - eye : CVector::Null;
	CVector move;
	if (notches > 0 && hit)
	{
		// the fly step carried the eye past the hit
		if (toHit * ray.Dir <= 0.f)
			return;
		float d = toHit.norm();
		float step = std::min(d * (1.f - powf(1.f - ZoomStepFraction, (float)notches)), d - ZoomStopMargin);
		if (step <= 0.f)
			return;
		move = toHit * (step / d);
	}
	else
	{
		// from nearer than a zoom stops, where a flight or a camera drag goes, a notch back is as long as from its stop:
		// a part of centimeters or less would hardly move
		float len = hit ? std::max(toHit.norm(), ZoomStopMargin) * (powf(1.f / (1.f - ZoomStepFraction), (float)std::min(-notches, MaxBackNotches)) - 1.f) :
			(float)abs(notches) * ClientCfg.Fly * _FlySpeed * NoHitNotchFlight;
		move = ray.Dir * (notches > 0 ? len : -len);
		move.z = std::max(move.z, 0.f);
	}
	float len = move.norm();
	if (len < MinZoomLevelMove)
		return;
	CVector dir = move / len;
	// the landscape knows the tiles within reach of last frame's refine position (main_loop.cpp), which this frame's
	// fly step may have left already
	len = std::min(len, reach - ZoomStopMargin - (eye - View.refinePos()).norm());
	// straight down or up it goes aside, forward the way the view looks and back against it
	if (CVector(dir.x, dir.y, 0.f).norm() * len < MinZoomLevelMove)
	{
		CVector aside = CVector(View.view().x, View.view().y, 0.f).normed() * (notches > 0 ? MinZoomLevelMove : -MinZoomLevelMove);
		dir = CVector(aside.x, aside.y, dir.z * len).normed();
	}
	len = traceCameraMove(eye, dir, len, notches > 0);
	if (len <= 0.f)
		return;
	eye += dir * len;
	liftFromGround(eye, NULL);
	View.viewPos(eye);
}

/** The ground below any water and the camera collision meshes (raytraceGround), the placed shapes by the
  * faces the zoom stops at, so a forward notch passes an opening a shape has, and decor without a camera collision
  * as the pick finds it.
  */
bool CWorldBuilder::zoomHit(sint32 x, sint32 y, const CVector &origin, const CVector &dir, float farDist, float &dist) const
{
	dist = farDist;
	bool hit = false;
	CVector pos;
	if (R2::CTool::raytraceGround(origin, origin + dir * farDist, pos))
	{
		dist = (pos - origin) * dir;
		hit = true;
	}
	CCameraCol col;
	col.buildRay(origin, origin + dir * farDist);
	float sqrDist = FLT_MAX;
	std::vector<CObjectRef> shapes;
	getCameraShapes(shapes);
	std::vector<CVector> faces;
	for (uint i = 0; i < shapes.size(); ++i)
	{
		CMatrix box;
		CAABBox bounds;
		if (!getWorldBox(shapes[i], box))
			continue;
		getBoxBounds(box, bounds);
		if (!bounds.intersect(origin, origin + dir * farDist))
			continue;
		// the pick cannot take what its ray starts in either
		if (!getShapeFaces(shapes[i].Instance, box, faces) && boxContains(box, origin))
			continue;
		for (uint f = 0; f < faces.size(); f += 3)
			col.minimizeDistanceAgainstTri(faces[f], faces[f + 1], faces[f + 2], sqrDist);
	}
	if (sqrDist != FLT_MAX && sqrtf(sqrDist) < dist)
	{
		dist = sqrtf(sqrDist);
		hit = true;
	}
	CObjectId id;
	float objectDist;
	if (pickObject(x, y, id, &objectDist) && id.Type == Decor && objectDist < dist)
	{
		dist = objectDist;
		hit = true;
	}
	return hit;
}

/** One trace with NeL's camera volume, a square prism of half-width c around the move, against the landscape, the
  * camera collision meshes, the interior PACS floors and the placed shapes; the move stops ZoomStopMargin before the
  * nearest contact. A surface beside the start, which the prism's corner reaches at c * sqrt(2), shrinks it to the
  * start's own clearance, so a surface the move leaves or runs along stays out and one it closes on is still met. A
  * contact in the touch band is judged by the faces there: an entered one keeps the camera; faces it only leaves are
  * left out of a trace of their own triangle sets, which meets what lies beyond them.
  */
float CWorldBuilder::traceCameraMove(const CVector &eye, const CVector &dir, float len, bool forward)
{
	if (len <= 0.f)
		return 0.f;
	const float sqrt2 = sqrtf(2.f);
	float clearance = cameraClearance();
	CVector start = eye - dir * CameraTraceBack;
	CVector end = eye + dir * (len + ZoomStopMargin);
	float width = clearance;
	float dist;
	if (!cameraContact(start, end, width, eye, forward, dist))
		return 0.f;
	if (dist < width * sqrt2 + CameraTraceBack)
	{
		width = std::max(std::min(clearance, 0.9f * dist / sqrt2), CameraOnPlane);
		if (!cameraContact(start, end, width, eye, forward, dist))
			return 0.f;
	}
	if (dist != FLT_MAX && dist - CameraTraceBack < CameraTouchBand)
	{
		// the faces at the eye: one entered keeps the camera, as does a contact whose face is not found
		static std::vector<CVector> faces, leaving;
		CAABBox around;
		around.setCenter(eye);
		around.setHalfSize(CVector(CameraFaceSearch, CameraFaceSearch, CameraFaceSearch));
		if (!getCameraFaces(around, eye, forward, faces))
			return 0.f;
		leaving.clear();
		for (uint f = 0; f < faces.size(); f += 3)
		{
			CVector normal = (faces[f + 1] - faces[f]) ^ (faces[f + 2] - faces[f + 1]);
			if (normal.isNull())
				continue;
			CPlane plane;
			plane.make(faces[f], faces[f + 1], faces[f + 2]);
			float side = plane * eye;
			// turned towards the eye's side; an eye on the plane enters it whatever the move
			normal = plane.getNormal() * (side < 0.f ? -1.f : 1.f);
			// it moves into the surface it touches
			if (fabsf(side) < CameraOnPlane || normal * dir <= CameraLeavesFace)
				return 0.f;
			leaving.insert(leaving.end(), faces.begin() + f, faces.begin() + f + 3);
		}
		// the face of the surface it touches is not found
		if (leaving.empty())
			return 0.f;
		CCameraCol col;
		col.build(start, end, width, false);
		if (!getCameraFaces(col.getBBox(), eye, forward, faces))
			return 0.f;
		float sqrDist = FLT_MAX;
		for (uint f = 0; f < faces.size(); f += 3)
		{
			uint l = 0;
			while (l < leaving.size() && !(leaving[l] == faces[f] && leaving[l + 1] == faces[f + 1] && leaving[l + 2] == faces[f + 2]))
				l += 3;
			if (l == leaving.size())
				col.minimizeDistanceAgainstTri(faces[f], faces[f + 1], faces[f + 2], sqrDist);
		}
		dist = sqrDist == FLT_MAX ? FLT_MAX : sqrtf(sqrDist);
	}
	if (dist == FLT_MAX)
		return len;
	return std::max(0.f, std::min(len, dist - CameraTraceBack - ZoomStopMargin));
}

bool CWorldBuilder::cameraContact(const CVector &start, const CVector &end, float width, const CVector &eye, bool forward, float &dist)
{
	CVector move = end - start;
	float length = move.norm();
	CCameraCol col;
	col.build(start, end, width, false);
	// NeL builds the volume again in each mesh's own frame (visual_collision_mesh.cpp), without a basis for a move along
	// the mesh's up axis: the move turns a little for it
	CVector traceEnd = end;
	static std::vector<UVisualCollisionManager::CMeshInstanceColInfo> meshes;
	CollisionManager->getMeshs(col.getBBox(), meshes);
	for (uint i = 0; i < meshes.size(); ++i)
	{
		CVector local = meshes[i].WorldMatrix->inverted().mulVector(move).normed();
		if ((local ^ CVector::K).norm() < CameraUpAxisSine)
		{
			CMatrix turn;
			turn.setRot(CQuat((move ^ CVector::K).normed(), CameraTurnAngle));
			traceEnd = start + turn.mulVector(move);
			break;
		}
	}
	float f = CollisionManager->getCameraCollision(start, traceEnd, width, false);
	dist = f < 1.f ? f * length : FLT_MAX;
	// the interior PACS floors and walls and the placed shapes by the same volume, against their own faces
	std::vector<CVector> faces;
	if (!getPacsFaces(col.getBBox(), faces))
		return false;
	addCameraShapeFaces(col.getBBox(), eye, forward, faces);
	float sqrDist = FLT_MAX;
	for (uint t = 0; t < faces.size(); t += 3)
		col.minimizeDistanceAgainstTri(faces[t], faces[t + 1], faces[t + 2], sqrDist);
	if (sqrDist != FLT_MAX)
		dist = std::min(dist, sqrtf(sqrDist));
	return true;
}

// a mirrored object's faces are wound the other way round (isMirrored): turned back, so their outer side stays outside
static void addFace(const CVector &a, const CVector &b, const CVector &c, bool mirrored, std::vector<CVector> &faces)
{
	faces.push_back(a);
	faces.push_back(mirrored ? c : b);
	faces.push_back(mirrored ? b : c);
}

// adds the faces of the mesh that meet box
static void addMeshFaces(const UVisualCollisionManager::CMeshInstanceColInfo &mesh, const CAABBox &box, std::vector<CVector> &faces)
{
	const CVector low = box.getMin(), high = box.getMax();
	const CMatrix &world = *mesh.WorldMatrix;
	bool mirrored = isMirrored(world);
	const std::vector<CVector> &vertices = mesh.Mesh.getVertices();
	const std::vector<uint16> &triangles = mesh.Mesh.getTriangles();
	for (uint t = 0; t + 2 < triangles.size(); t += 3)
	{
		CVector a = world * vertices[triangles[t]];
		CVector b = world * vertices[triangles[t + 1]];
		CVector c = world * vertices[triangles[t + 2]];
		// the first test spares most faces the clipping of the second
		if (R2::CTool::faceMeetsBox(a, b, c, low, high) && box.intersect(a, b, c))
			addFace(a, b, c, mirrored, faces);
	}
}

// the faces of the fixed decor that is hidden, removed or moved away, where the .ig has it
static void getLeftFaces(const CAABBox &box, std::vector<CVector> &faces)
{
	static std::vector<UVisualCollisionManager::CMeshInstanceColInfo> meshes;
	MeshCameraColManager.getLeftMeshs(box, meshes);
	for (uint i = 0; i < meshes.size(); ++i)
		addMeshFaces(meshes[i], box, faces);
}

// adds the faces that meet box of the meshes the camera collision tests with the player inside or outside
// (visual_collision_manager.cpp); apart: also of fixed decor the builder moved away (isApart)
static void getMeshFaces(const CAABBox &box, bool inside, bool apart, std::vector<CVector> &faces)
{
	static std::vector<UVisualCollisionManager::CMeshInstanceColInfo> meshes;
	CollisionManager->getMeshs(box, meshes);
	for (uint i = 0; i < meshes.size(); ++i)
	{
		if (inside ? meshes[i].AvoidCollisionWhenPlayerInside : meshes[i].AvoidCollisionWhenPlayerOutside)
			continue;
		if (!apart && MeshCameraColManager.isApart(meshes[i].ID))
			continue;
		addMeshFaces(meshes[i], box, faces);
	}
}

bool CWorldBuilder::getShapeBounds(const CObjectRef &object, CAABBox &bounds) const
{
	CMatrix box;
	if (!getWorldBox(object, box))
		return false;
	getBoxBounds(box, bounds);
	bounds.setHalfSize(bounds.getHalfSize() + CVector(FaceSearchMargin, FaceSearchMargin, FaceSearchMargin));
	return true;
}

void CWorldBuilder::addShapeFaces(const std::string &shapeName, const CMatrix &world, const CAABBox &bounds, const CAABBox &box,
	std::vector<CVector> &faces)
{
	if (!bounds.intersect(box))
		return;
	// the part of box at the shape, in the shape's space around its place, where a float has more digits; a shape scaled
	// to 0 on an axis has no way back there, and its faces are all taken
	CVector i, j, k;
	world.getRot(i, j, k);
	const float volume = (i ^ j) * k;
	CVector low, high;
	if (volume != 0.f)
	{
		CAABBox part;
		part.computeIntersection(bounds, box);
		part.setCenter(part.getCenter() - world.getPos());
		part.setHalfSize(part.getHalfSize() + CVector(FaceSearchMargin, FaceSearchMargin, FaceSearchMargin));
		CMatrix back = world;
		back.setPos(CVector::Null);
		back.invert();
		part = CAABBox::transformAABBox(back, part);
		low = part.getMin();
		high = part.getMax();
	}
	const std::vector<CVector> &corners = getShapeGeometry(shapeName).Faces;
	for (uint f = 0; f < corners.size(); f += 3)
	{
		if (volume == 0.f || R2::CTool::faceMeetsBox(corners[f], corners[f + 1], corners[f + 2], low, high))
			addFace(world * corners[f], world * corners[f + 1], world * corners[f + 2], volume < 0.f, faces);
	}
}

bool CWorldBuilder::getCameraFaces(const CAABBox &box, const CVector &eye, bool forward, std::vector<CVector> &faces)
{
	faces.clear();
	const std::vector<CTrianglePatch> &tiles = getLandscapeFaces(box);
	for (uint i = 0; i < tiles.size(); ++i)
	{
		if (!box.intersect(tiles[i].V0, tiles[i].V1, tiles[i].V2))
			continue;
		faces.push_back(tiles[i].V0);
		faces.push_back(tiles[i].V1);
		faces.push_back(tiles[i].V2);
	}
	getMeshFaces(box, MainCam.getClusterSystem() != NULL, true, faces);
	if (!getPacsFaces(box, faces))
		return false;
	std::vector<CVector> shapeFaces;
	addCameraShapeFaces(box, eye, forward, shapeFaces);
	for (uint f = 0; f < shapeFaces.size(); f += 3)
	{
		if (box.intersect(shapeFaces[f], shapeFaces[f + 1], shapeFaces[f + 2]))
			faces.insert(faces.end(), shapeFaces.begin() + f, shapeFaces.begin() + f + 3);
	}
	return true;
}

// placed scene shapes and other scripts' shapes; decor meets the camera through its collision mesh (showDecor)
void CWorldBuilder::getCameraShapes(std::vector<CObjectRef> &dest, bool dragged) const
{
	dest.clear();
	std::set<CObjectId> left;
	if (!dragged && dragsObjects())
	{
		left.insert(_Selection.begin(), _Selection.end());
		left.insert(_DragFollowers.begin(), _DragFollowers.end());
	}
	for (std::map<CObjectId, uint32>::const_iterator it = _ShapeIdx.begin(); it != _ShapeIdx.end(); ++it)
	{
		if (isHidden(it->first) || left.count(it->first))
			continue;
		CObjectRef shape = resolve(it->first);
		if (!shape.Instance.empty())
			dest.push_back(shape);
	}
	getOtherShapes(dest);
}

void CWorldBuilder::addCameraShapeFaces(const CAABBox &box, const CVector &eye, bool forward, std::vector<CVector> &faces) const
{
	std::vector<CObjectRef> shapes;
	getCameraShapes(shapes);
	std::vector<CVector> shapeFaces;
	for (uint i = 0; i < shapes.size(); ++i)
	{
		CMatrix shapeBox;
		CAABBox bounds;
		if (!getWorldBox(shapes[i], shapeBox))
			continue;
		getBoxBounds(shapeBox, bounds);
		if (!bounds.intersect(box))
			continue;
		// a backward move leaves the box-only shape it stands in
		if (!getShapeFaces(shapes[i].Instance, shapeBox, shapeFaces) && !forward && boxContains(shapeBox, eye))
			continue;
		faces.insert(faces.end(), shapeFaces.begin(), shapeFaces.end());
	}
}

// its constructor clears two tables of 65536 entries, so it is made once
NLPACS::CCollisionSurfaceTemp &CWorldBuilder::getCameraSurfaces() const
{
	if (!_CameraSurfaces)
		_CameraSurfaces = new NLPACS::CCollisionSurfaceTemp();
	return *_CameraSurfaces;
}

/** The interior PACS faces that meet box, added to faces: only interior retrievers carry them, and only those with a
  * surface, as the exterior ones keep none (build_indoor.cpp). False while a retriever whose instance meets box is not
  * loaded yet, which selectInstances also names (global_retriever.cpp): it has no faces then (CLocalRetriever::clear).
  */
bool CWorldBuilder::getPacsFaces(const CAABBox &box, std::vector<CVector> &faces)
{
	if (!GR)
		return true;
	NLPACS::CGlobalRetriever *retriever = static_cast<NLPACS::CGlobalRetriever *>(GR);
	NLPACS::CCollisionSurfaceTemp &surfaces = getCameraSurfaces();
	const bool loaded = retriever->selectInstances(box, surfaces, NLPACS::UGlobalPosition::Interior);
	const CVector low = box.getMin(), high = box.getMax();
	for (uint i = 0; i < surfaces.CollisionInstances.size(); ++i)
	{
		const NLPACS::CRetrieverInstance &instance = retriever->getInstance(surfaces.CollisionInstances[i]);
		const NLPACS::CLocalRetriever &local = retriever->getRetriever(instance.getRetrieverId());
		const std::vector<CVector> &vertices = local.getInteriorVertices();
		const std::vector<NLPACS::CLocalRetriever::CInteriorFace> &interior = local.getInteriorFaces();
		for (uint f = 0; f < interior.size(); ++f)
		{
			if (interior[f].Surface == (uint32)-1)
				continue;
			CVector a = instance.getGlobalPosition(vertices[interior[f].Verts[0]]);
			CVector b = instance.getGlobalPosition(vertices[interior[f].Verts[1]]);
			CVector c = instance.getGlobalPosition(vertices[interior[f].Verts[2]]);
			if (R2::CTool::faceMeetsBox(a, b, c, low, high) && box.intersect(a, b, c))
				addFace(a, b, c, false, faces);
		}
	}
	return loaded;
}

/** While the builder is active its camera stays out of the landscape after each fly step and zoom notch: an eye
  * inside the ground, below a face that faces up, and an eye in the open closer than the clearance above an upward
  * face rise to that face plus the clearance, measured on the ground as drawn. Nothing is kept between frames: flight
  * along the ground slides on it, and buildings, bridges and roofs are meshes the fly keys pass as in the game.
  */
void CWorldBuilder::liftFromGround(CVector &eye, const CVector *stepFrom)
{
	float above, below;
	bool aboveUp, belowUp;
	if (!getColumnFaces(eye, above, aboveUp, below, belowUp))
		return;
	float lift = cameraClearance() + CameraTouchBand;
	float ground;
	if (aboveUp)
	{
		// a step that started inside the ground goes on there in a room or a cave, which one from outside does not reach
		float stepAbove, stepBelow;
		bool stepAboveUp, stepBelowUp;
		bool stepInside = stepFrom && getColumnFaces(*stepFrom, stepAbove, stepAboveUp, stepBelow, stepBelowUp) && stepAboveUp;
		if ((!stepFrom || stepInside) && keepsUnderGround(eye))
			return;
		ground = drawnHeight(eye, above);
	}
	else if (belowUp)
	{
		ground = drawnHeight(eye, below);
	}
	else
	{
		// under an overhang or above a downward face
		return;
	}
	eye.z = std::max(eye.z, ground + lift);
}

/** A room of a building with clusters holds the eye when the scene's cluster test finds the eye in it; an eye inside
  * such a building's box but in no room is in the ground beside or above it. Where no building holds it, an interior
  * PACS floor below the eye in its column (a cave, an interior without clusters) keeps it, and so does a retriever
  * there that is not loaded yet.
  */
bool CWorldBuilder::keepsUnderGround(const CVector &eye)
{
	bool inBuilding = false;
	const std::map<std::string, UInstanceGroup *> *igSets[2] = { &IGLoaded, &IGCity };
	for (uint s = 0; s < 2; ++s)
	{
		for (std::map<std::string, UInstanceGroup *>::const_iterator it = igSets[s]->begin(); it != igSets[s]->end(); ++it)
		{
			CInstanceGroupUser *ig = dynamic_cast<CInstanceGroupUser *>(it->second);
			if (!ig || ig->getInternalIG()._ClusterInstances.empty())
				continue;
			const std::vector<CCluster *> &clusters = ig->getInternalIG()._ClusterInstances;
			CAABBox box = clusters[0]->getBBox();
			for (uint c = 1; c < clusters.size(); ++c)
				box = CAABBox::computeAABBoxUnion(box, clusters[c]->getBBox());
			if (!box.include(eye))
				continue;
			inBuilding = true;
			CVector end = eye;
			if (Scene->findCameraClusterSystemFromRay(it->second, eye, end) == it->second)
				return true;
		}
	}
	if (inBuilding)
		return false;
	CAABBox column;
	column.setCenter(CVector(eye.x, eye.y, eye.z - InteriorFloorBand / 2.f));
	column.setHalfSize(CVector(ColumnHalfSize, ColumnHalfSize, InteriorFloorBand / 2.f));
	static std::vector<CVector> faces;
	faces.clear();
	if (!getPacsFaces(column, faces))
		return true;
	for (uint f = 0; f < faces.size(); f += 3)
	{
		CLineHit hit;
		if (hitsLine(eye, faces[f], faces[f + 1], faces[f + 2], hit) && hit.Z <= eye.z && hit.Z >= eye.z - InteriorFloorBand)
			return true;
	}
	return false;
}

/** The surfaces in the vertical line through pos: the landscape at any height, and from low to high the camera collision
  * meshes, the interior PACS floors and the placed shapes, each by the triangles of its file; one without any (fire,
  * smoke, water) is no ground. False while the PACS there is not loaded.
  */
bool CWorldBuilder::getGroundHits(const CVector &pos, float low, float high, bool inside, const std::vector<CObjectRef> &shapes,
	std::vector<CLineHit> &hits)
{
	getColumnHits(pos, hits);
	for (uint i = 0; i < hits.size(); ++i)
	{
		// drawnHeight knows faces that look up only. Beyond the tile near distance they are larger than the tiles, and an
		// object set on one would stand beside the ground that is drawn once the eye comes near
		if (hits[i].Up && (CVector(pos.x, pos.y, hits[i].Z) - View.refinePos()).norm() < Landscape->getTileNear())
			hits[i].Z = drawnHeight(pos, hits[i].Z);
	}
	CAABBox column;
	column.setCenter(CVector(pos.x, pos.y, (low + high) / 2.f));
	column.setHalfSize(CVector(ColumnHalfSize, ColumnHalfSize, (high - low) / 2.f));
	std::vector<CVector> faces;
	if (!getPacsFaces(column, faces))
		return false;
	uint floors = (uint)faces.size();
	getMeshFaces(column, inside, true, faces);
	for (uint i = 0; i < shapes.size(); ++i)
	{
		CAABBox bounds;
		UInstance inst = shapes[i].Instance;
		if (getShapeBounds(shapes[i], bounds))
			addShapeFaces(inst.getShapeName(), inst.getMatrix(), bounds, column, faces);
	}
	for (uint f = 0; f < faces.size(); f += 3)
	{
		CLineHit hit;
		if (!hitsLine(pos, faces[f], faces[f + 1], faces[f + 2], hit))
			continue;
		// a PACS floor is walked on, however its faces are wound
		hit.Up = hit.Up || f < floors;
		hits.push_back(hit);
	}
	return true;
}

// The surface that looks up and lies nearest to pos in its line, at most reach away, or pos's own height without one.
// Water covers what lies below it, also for a swimmer, whose pos is under it.
float CWorldBuilder::findFloor(const CVector &pos, float reach, const std::vector<CObjectRef> &shapes)
{
	const CVector up = CVector::K * reach;
	CVector water;
	bool overWater = rayWater(pos + up, pos - up, water);
	std::vector<CLineHit> hits;
	// the character's room, as the free camera may stand outside of it
	if (!getGroundHits(pos, pos.z - reach, pos.z + reach, UserEntity->getClusterSystem() != NULL, shapes, hits))
		hits.clear();
	// a ceiling between pos and the water: a room below it
	for (uint i = 0; i < hits.size(); ++i)
		overWater = overWater && (hits[i].Up || hits[i].Z <= pos.z || hits[i].Z >= water.z);
	float nearest = overWater ? water.z : FLT_MAX;
	for (uint i = 0; i < hits.size(); ++i)
	{
		if (hits[i].Up && !(overWater && hits[i].Z < water.z) && fabsf(hits[i].Z - pos.z) < fabsf(nearest - pos.z))
			nearest = hits[i].Z;
	}
	return fabsf(nearest - pos.z) <= reach ? nearest : pos.z;
}

/** An object with a surface at its lower edge rests there. One with a surface that looks up above its place and
  * within its box is sunk into it, as the builder's camera has it (liftFromGround), and goes up to it; what looks down
  * there is a ceiling. Any other goes to the highest surface at or below its place, whichever way it looks, as a sheet
  * drawn from both sides may look down: that also lifts an object set by its center. Water is such a surface for what
  * is above it or sunk into it, but an object that rests on it goes on to the bed, and one under it stays under it.
  * Without a surface in the line (the landscape is not loaded yet) the ground search of the tools answers, which takes
  * exterior PACS surfaces then.
  */
bool CWorldBuilder::findGround(const CVector &pos, float bottom, float top, const std::vector<CObjectRef> &shapes, float &ground)
{
	std::vector<CLineHit> hits;
	float farDist = MainCam.getFrustum().Far;
	if (!getGroundHits(pos, bottom - farDist, top, MainCam.getClusterSystem() != NULL, shapes, hits))
		return false;
	float place = std::max(bottom, std::min(top, pos.z));
	const CVector from(pos.x, pos.y, top);
	CVector water;
	if (rayWater(from, from - CVector::K * farDist, water) && fabsf(water.z - bottom) > PositionMatch)
	{
		CLineHit hit;
		hit.Z = water.z;
		hit.Up = true;
		hits.push_back(hit);
	}
	const CLineHit *above = NULL, *below = NULL;
	for (uint i = 0; i < hits.size(); ++i)
	{
		const CLineHit &hit = hits[i];
		if (fabsf(hit.Z - bottom) <= PositionMatch)
		{
			ground = bottom;
			return true;
		}
		if (hit.Z > place + PositionMatch)
		{
			if (hit.Z <= top && (!above || hit.Z < above->Z))
				above = &hit;
		}
		else if (!below || hit.Z > below->Z)
			below = &hit;
	}
	if (above && above->Up)
		below = above;
	if (below)
	{
		ground = below->Z;
		return true;
	}
	CVector start(pos.x, pos.y, top + GroundSearchMargin), hit;
	if (!rayGround(start, start - CVector::K * farDist, hit))
		return false;
	ground = hit.z;
	return true;
}

void CWorldBuilder::updateCamera(bool steering, const CVector &stepFrom)
{
	if (!_EyeAtViewPos)
		return;
	// a notch queued before a gizmo drag started in the same frame would move the camera under it; the loading frames
	// are not shown, and the first one after them puts back the camera of the load (main_loop.cpp): a notch there
	// neither moves the camera nor ends a focus
	if (_Drag == GizmoDrag || _LoadingFrames)
		_ZoomNotches = 0;
	float tileNear = Landscape ? Landscape->getTileNear() : DefaultTileNear;
	float reach = std::min(tileNear, _LastTileNear);
	_LastTileNear = tileNear;
	// the fly keys keep out of the ground while the builder is active; the game's own fly mode is left as it is
	CVector eye = View.viewPos();
	if (eye != stepFrom)
	{
		liftFromGround(eye, &stepFrom);
		View.viewPos(eye);
	}
	if (steering || _Drag == CameraDrag || _ZoomNotches != 0)
		_Focusing = false;
	if (_Drag == CameraDrag)
		dragCamera();
	if (_ZoomNotches != 0)
	{
		zoomCamera(_ZoomNotches, reach);
		_ZoomNotches = 0;
	}
	bool focusing = _Focusing;
	if (focusing)
	{
		_FocusTime = std::min(_FocusTime + DT, FocusSeconds);
		float t = _FocusTime / FocusSeconds;
		float ease = t * t * (3.f - 2.f * t);
		// a turn of the view meanwhile keeps the selection in the middle
		CVector to = _FocusCenter - View.view().normed() * _FocusDist;
		View.viewPos(_FocusFrom + (to - _FocusFrom) * ease);
		_Focusing = _FocusTime < FocusSeconds;
	}
	CVector character = UserEntity->pos();
	CVector away = View.viewPos() - character;
	if (isPlayer() && !isAllowed() && away.norm() > PlayerCameraReach)
	{
		View.viewPos(character + away.normed() * PlayerCameraReach);
		// a focus out of reach looks at the selection from there
		if (focusing)
			View.view((_FocusCenter - View.viewPos()).normed());
	}
}

// ***************************************************************************
// brush
// ***************************************************************************

void CWorldBuilder::setBrush(const CWorldBuilderBrush::CSettings *settings, bool tilts)
{
	// a stroke goes on as it started; the Lua side gives the settings again once it is over (WorldBuilder:showBrush)
	if (_Drag == BrushDrag)
		return;
	if (settings && !_BrushOn)
		_Brush.seed((sint32)CTime::getLocalTime());
	// the ghost of a single shape has no turn or size of the brush
	if (!settings && _BrushOn)
		deleteGhost();
	_BrushOn = settings != NULL;
	_BrushTilts = tilts;
	if (settings)
		_Brush.setSettings(*settings);
}

// what the faces (three corners each) have between the shape's pivot and FootHeight; false without any
static bool getFootBox(const std::vector<CVector> &faces, CAABBox &dest)
{
	CAABBox slab;
	slab.setMinMax(CVector(-ColumnHalfHeight, -ColumnHalfHeight, 0.f), CVector(ColumnHalfHeight, ColumnHalfHeight, FootHeight));
	bool found = false;
	for (uint i = 0; i < faces.size(); ++i)
	{
		CVector from = faces[i], to = faces[i % 3 == 2 ? i - 2 : i + 1];
		if (!slab.clipSegment(from, to))
			continue;
		if (!found)
			dest.setMinMax(from, from);
		dest.extend(from);
		dest.extend(to);
		found = true;
	}
	return found;
}

static float levelWidth(const CAABBox &box)
{
	return 2.f * std::max(box.getHalfSize().x, box.getHalfSize().y);
}

CWorldBuilder::CShapeSize &CWorldBuilder::getShapeSize(const std::string &file)
{
	std::map<std::string, CShapeSize>::iterator known = _ShapeSizes.find(file);
	if (known != _ShapeSizes.end())
		return known->second;
	CShapeSize &size = _ShapeSizes[file];
	size.Width = size.Foot = 0.f;
	size.Scale.set(1.f, 1.f, 1.f);
	UInstance inst = Scene ? Scene->createInstance(file) : UInstance();
	if (inst.empty())
		return size;
	CAABBox box;
	inst.getShapeAABBox(box);
	// no new shape is mirrored, not even one of a file that is mirrored itself (WorldBuilder:createNewShape)
	size.Scale = withSigns(inst.getScale(), CVector(1.f, 1.f, 1.f));
	Scene->deleteInstance(inst);
	const float scale = std::max(size.Scale.x, size.Scale.y);
	// a meter as getWorldBox has it for a shape without a box
	size.Width = levelWidth(box) > 0.f ? levelWidth(box) * scale : 1.f;
	size.Foot = -1.f;
	return size;
}

float CWorldBuilder::getShapeWidth(const std::string &file, float &foot)
{
	CShapeSize &size = getShapeSize(file);
	if (size.Foot < 0.f)
	{
		CAABBox box;
		size.Foot = getFootBox(getShapeGeometry(file).Faces, box) ?
			std::min(levelWidth(box) * std::max(size.Scale.x, size.Scale.y), size.Width) : size.Width;
	}
	foot = size.Foot;
	return size.Width;
}

CWorldBuilder::CTransform CWorldBuilder::getBrushTransform(const CWorldBuilderBrush::CPlaced &placed, const CWorldBuilderBrush::CGround &ground)
{
	CTransform t;
	t.Pos = ground.Pos;
	t.Rot = CQuat(CAngleAxis(CVector::K, placed.Turn));
	const CVector axis = CVector::K ^ ground.Normal;
	if (_BrushTilts && !axis.isNull())
		t.Rot = CQuat(CAngleAxis(axis.normed(), atan2f(axis.norm(), ground.Normal.z))) * t.Rot;
	t.Scale = getShapeSize(placed.File).Scale * placed.Scale;
	return t;
}

void CWorldBuilder::startStroke(const std::string &group, uint room)
{
	// a new shape would not be seen in a hidden layer
	if (isGroupHidden(SceneShape, group))
		setGroupVisible(SceneShape, group, true);
	_Drag = BrushDrag;
	_StrokeGroup = group;
	_StrokeGroupTable = _GroupTables[group];
	_StrokeMoved = false;
	_StrokeOnWorld = _StrokeOnGround = false;
	_StrokeFull = false;
	R2::CTool::getMousePos(_DragStartX, _DragStartY);
	_Brush.start(room);
	_StrokeShapesRevision = getShapesRevision();
	addBrushShapes();
	_StrokeSample = getStrokeSample();
	if (_StrokeSample.OnGround)
		_Brush.moveTo(_StrokeSample.Ground, *this, _Stroke);
	showStroke(0);
}

// the instances of the scene and the decor, as they come and go
uint32 CWorldBuilder::getShapesRevision() const
{
	uint32 revision = _IGRevision;
	for (uint32 idx = 0; idx < EntitiesMngr.nbInstances(); ++idx)
		revision += EntitiesMngr.getInstanceStamp(idx) * (idx + 1);
	return revision;
}

void CWorldBuilder::addBrushShapes()
{
	_Brush.clearShapes();
	// hidden ones too: they are there again once the builder closes
	for (std::map<CObjectId, uint32>::const_iterator it = _ShapeIdx.begin(); it != _ShapeIdx.end(); ++it)
	{
		if (getShapeIdx(it->first) >= 0)
			_Brush.addShape(EntitiesMngr.getInstance(it->second).getPos(), _Brush.getSpacing(), false);
	}
	std::vector<CObjectRef> objects;
	getOtherShapes(objects);
	for (uint i = 0; i < objects.size(); ++i)
		_Brush.addShape(objects[i].Instance.getPos(), _Brush.getSpacing(), false);
	objects.clear();
	getShownDecor(objects);
	for (uint i = 0; i < objects.size(); ++i)
	{
		CMatrix box;
		if (isDecorRemoved(objects[i].Id) || !getWorldBox(objects[i], box))
			continue;
		// the landscape is full of stones and plants: a shape only stays out of them, by half their width. The middle of
		// a building says nothing of the place on its floors.
		const CVector middle(box.getPos().x, box.getPos().y, objects[i].Instance.getLastWorldMatrixComputed().getPos().z);
		_Brush.addShape(middle, std::max(box.getI().norm(), box.getJ().norm()), true);
	}
	for (uint i = 0; i < _Stroke.size(); ++i)
		_Brush.addShape(_Stroke[i].Ground.Pos, _Brush.getSpacing(), false);
}

const CWorldBuilder::CGroundColumn *CWorldBuilder::getGroundColumn(const CVector &pos)
{
	CSurfaceState state = getSurfaceState();
	if (!(state == _GroundState))
	{
		_GroundColumns.clear();
		_GroundState = state;
	}
	const uint64 key = vertexCell(pos, GroundColumnSize);
	std::map<uint64, CGroundColumn>::iterator it = _GroundColumns.find(key);
	if (it != _GroundColumns.end())
		return &it->second;
	CAABBox box;
	box.setCenter(CVector((floorf(pos.x / GroundColumnSize) + 0.5f) * GroundColumnSize,
		(floorf(pos.y / GroundColumnSize) + 0.5f) * GroundColumnSize, (floorf(pos.z / GroundColumnSize) + 0.5f) * GroundColumnSize));
	box.setHalfSize(CVector(GroundColumnSize / 2.f, GroundColumnSize / 2.f, GroundColumnSize / 2.f + CWorldBuilderBrush::MaxRise));
	if (_GroundColumns.size() >= MaxGroundColumns)
		_GroundColumns.clear();
	CGroundColumn &column = _GroundColumns[key];
	if (!getPacsFaces(box, column.Floors))
	{
		_GroundColumns.erase(key);
		return NULL;
	}
	R2::CTool::addTileFaces(box, column.Land);
	const CVector low = box.getMin(), high = box.getMax();
	box.setMinMax(low, high + CVector::K * GroundCoverHeight);
	getMeshFaces(box, state.Inside, false, column.Meshes);
	return &column;
}

// the face's height in the line through pos and its normal turned up; false beside the face or where it is too steep
static bool getStand(const CVector &pos, const CVector &a, const CVector &b, const CVector &c, bool anySide, float &height, CVector &normal)
{
	CLineHit hit;
	if (!hitsLine(pos, a, b, c, hit) || !(hit.Up || anySide))
		return false;
	normal = ((b - a) ^ (c - a)).normed();
	if (!hit.Up)
		normal = -normal;
	height = hit.Z;
	// the slope whose rise is MaxRise
	return normal.z * CWorldBuilderBrush::MaxRise >= sqrtf(1.f - normal.z * normal.z);
}

bool CWorldBuilder::getGround(const CVector &pos, float reach, bool floor, CWorldBuilderBrush::CGround &ground)
{
	const CGroundColumn *column = getGroundColumn(pos);
	if (!column)
		return false;
	// water hides what lies under it, but not a room below it (findFloor)
	const CVector up = CVector::K * reach;
	CVector water;
	bool overWater = rayWater(pos + up, pos - up, water);
	const std::vector<CVector> *drawn[2] = { &column->Land, &column->Meshes };
	for (uint s = 0; s < sizeofarray(drawn) && overWater; ++s)
	{
		for (uint f = 0; f < drawn[s]->size() && overWater; f += 3)
		{
			CLineHit hit;
			if (hitsLine(pos, (*drawn[s])[f], (*drawn[s])[f + 1], (*drawn[s])[f + 2], hit))
				overWater = hit.Up || hit.Z <= pos.z || hit.Z >= water.z;
		}
	}
	bool found = false;
	const std::vector<CVector> &faces = floor ? column->Floors : column->Land;
	for (uint f = 0; f < faces.size(); f += 3)
	{
		float height;
		CVector normal;
		// a PACS floor is walked on however its faces are wound
		if (!getStand(pos, faces[f], faces[f + 1], faces[f + 2], floor, height, normal) || fabsf(height - pos.z) > reach
			|| (overWater && height < water.z))
			continue;
		reach = fabsf(height - pos.z);
		ground.WalkZ = height;
		ground.Normal = normal;
		found = true;
	}
	if (!floor && overWater && fabsf(water.z - pos.z) <= reach)
	{
		ground.WalkZ = water.z;
		ground.Normal = CVector::K;
		found = true;
	}
	if (!found)
		return false;
	ground.Floor = floor;
	ground.Pos.set(pos.x, pos.y, ground.WalkZ);
	if (!floor)
		return true;
	// the floor as it is drawn, whose steps lie over the walk data's slope
	bool seen = false;
	for (uint f = 0; f < column->Meshes.size(); f += 3)
	{
		float height;
		CVector normal;
		if (getStand(pos, column->Meshes[f], column->Meshes[f + 1], column->Meshes[f + 2], false, height, normal)
			&& fabsf(height - ground.WalkZ) <= GridFloorGap && (!seen || height > ground.Pos.z))
		{
			ground.Pos.z = height;
			ground.Normal = normal;
			seen = true;
		}
	}
	return true;
}

bool CWorldBuilder::isShut(const CWorldBuilderBrush::CGround &pointer, const CWorldBuilderBrush::CGround &ground)
{
	if (!isCovered(ground.Pos))
		return false;
	if (!isCovered(pointer.Pos))
		return true;
	const CVector up = CVector::K * WallRayHeight;
	CVector hit;
	bool wall = false;
	return R2::CTool::raytraceGround(pointer.Pos + up, ground.Pos + up, hit, &wall) && wall;
}

bool CWorldBuilder::isCovered(const CVector &pos)
{
	const CGroundColumn *column = getGroundColumn(pos);
	for (uint f = 0; column && f < column->Meshes.size(); f += 3)
	{
		CLineHit hit;
		if (hitsLine(pos, column->Meshes[f], column->Meshes[f + 1], column->Meshes[f + 2], hit) && hit.Z > pos.z
			&& hit.Z < pos.z + GroundCoverHeight)
			return true;
	}
	return false;
}

bool CWorldBuilder::rayStand(const CVector &origin, const CVector &dir, float farDist, CWorldBuilderBrush::CGround &ground)
{
	CVector pos;
	if (!rayGround(origin, origin + dir * farDist, pos))
		return false;
	CWorldBuilderBrush::CGround floor;
	const bool onFloor = getGround(pos, GridFloorGap, true, floor), onLand = getGround(pos, GridFloorGap, false, ground);
	if (onFloor && !(onLand && fabsf(ground.Pos.z - pos.z) < fabsf(floor.Pos.z - pos.z)))
		ground = floor;
	return onFloor || onLand;
}

CWorldBuilder::CStrokeSample CWorldBuilder::getStrokeSample()
{
	CStrokeSample sample;
	R2::CTool::getMousePos(sample.X, sample.Y);
	R2::CTool::CWorldViewRay ray;
	sample.HasRay = viewRay(sample.X, sample.Y, ray, &sample.Far);
	sample.OnWorld = sample.HasRay && !IsMouseFreeLook();
	sample.Origin = ray.Origin;
	sample.Dir = ray.Dir;
	findStrokeGround(sample);
	return sample;
}

void CWorldBuilder::findStrokeGround(CStrokeSample &sample)
{
	sample.OnWorld = sample.OnWorld && !CWidgetManager::getInstance()->getWindowUnder(sample.X, sample.Y);
	sample.OnGround = sample.OnWorld && rayStand(sample.Origin, sample.Dir, sample.Far, sample.Ground);
	_StrokeOnWorld = _StrokeOnWorld || sample.OnWorld;
	_StrokeOnGround = _StrokeOnGround || sample.OnGround;
}

void CWorldBuilder::showStroke(uint from)
{
	for (; from < _Stroke.size(); ++from)
	{
		const CTransform t = getBrushTransform(_Stroke[from], _Stroke[from].Ground);
		UInstance inst = createGhost(_Stroke[from].File);
		// a file that does not load shows nothing, and the drop leaves it out with a message (WorldBuilder:createShape)
		if (inst.empty())
			continue;
		inst.setPos(t.Pos);
		inst.setRotEuler(toEulerZXY(t.Rot));
		inst.setScale(t.Scale);
		setShapeCluster(inst, t.Pos);
		_StrokeGhosts.push_back(inst);
	}
}

// From one sample to the next: straight over the ground where they are near each other, else by the rays between them,
// so a stroke over a crest goes along what the pointer went over. Where none is left between them the stroke has a gap.
void CWorldBuilder::joinStroke(const CStrokeSample &from, const CStrokeSample &to)
{
	if (_Brush.isFull())
		return;
	const bool last = abs(to.X - from.X) <= 1 && abs(to.Y - from.Y) <= 1 && (to.Origin - from.Origin).norm() < StrokeJoinReach;
	const bool joined = from.OnGround && to.OnGround
		&& (to.Ground.Pos - from.Ground.Pos).norm() <= std::max(_Brush.getSpacing(), StrokeJoinReach);
	if (!joined && !last && from.HasRay && to.HasRay && (from.OnGround || to.OnGround))
	{
		CStrokeSample half = from;
		half.X = (from.X + to.X) / 2;
		half.Y = (from.Y + to.Y) / 2;
		half.Origin = (from.Origin + to.Origin) / 2.f;
		half.Dir = (from.Dir + to.Dir).normed();
		half.Far = std::max(from.Far, to.Far);
		half.OnWorld = true;
		findStrokeGround(half);
		joinStroke(from, half);
		joinStroke(half, to);
		return;
	}
	// Behind an edge the pointer is far away at once, as on the water under a high shore: there the stroke rests until it
	// is back near the edge.
	if (to.OnGround && (_StrokeAway || (from.OnGround && !joined)))
	{
		if (!_StrokeAway)
			_StrokeLeft = from.Ground.Pos;
		_StrokeAway = (to.Ground.Pos - _StrokeLeft).norm() > GridReach;
	}
	if (!joined || _StrokeAway)
		_Brush.leaveGround();
	if (to.OnGround && !_StrokeAway)
		_Brush.moveTo(to.Ground, *this, _Stroke);
}

void CWorldBuilder::sampleStroke()
{
	const uint32 revision = getShapesRevision();
	if (revision != _StrokeShapesRevision)
	{
		_StrokeShapesRevision = revision;
		addBrushShapes();
	}
	const CStrokeSample sample = getStrokeSample();
	// a click places one shape of a row, where it was pressed
	if (_Brush.getWidth() == 0.f && !_StrokeMoved && !_Stroke.empty() && abs(sample.X - _DragStartX) <= ClickPixels
		&& abs(sample.Y - _DragStartY) <= ClickPixels)
		return;
	// the frame of the press does not count, the button was up in it
	const float held = _StrokeMoved ? DT : 0.f;
	_StrokeMoved = true;
	const uint shown = (uint)_Stroke.size();
	joinStroke(_StrokeSample, sample);
	_StrokeSample = sample;
	_Brush.fill(held, sample.Ground, *this, _Stroke);
	showStroke(shown);
	if (_Brush.isFull() && !_StrokeFull)
	{
		_StrokeFull = true;
		callWorldBuilderLua("strokeFull");
	}
}

// the group the stroke goes into is in edit as at the press, and the armed shape may be placed there
bool CWorldBuilder::canStroke()
{
	return !_Teleported && callWorldBuilderLua("strokeGroup", _PlacingFile) == _StrokeGroup && _GroupTables[_StrokeGroup] == _StrokeGroupTable;
}

void CWorldBuilder::dropStroke()
{
	cancelDrag();
	callWorldBuilderLua("strokeLost");
}

void CWorldBuilder::endStroke(bool sample)
{
	if (sample)
		sampleStroke();
	readSceneBeforeAction();
	if (!canStroke())
	{
		dropStroke();
		return;
	}
	std::vector<CWorldBuilderBrush::CPlaced> stroke;
	stroke.swap(_Stroke);
	cancelDrag();
	_Stroke.swap(stroke);
	// without a shape the reason, unless the pointer was over windows only
	callWorldBuilderLua("placeStroke", _StrokeOnWorld, _StrokeOnGround);
	_Stroke.clear();
}

void CWorldBuilder::poseStroke(const std::map<uint, uint32> &shapeIdx)
{
	readSceneEditor();
	const std::vector<CDecorIG> igs;
	for (std::map<uint, uint32>::const_iterator it = shapeIdx.begin(); it != shapeIdx.end(); ++it)
	{
		std::map<uint32, CObjectId>::const_iterator id = _ShapeIds.find(it->second);
		if (it->first < _Stroke.size() && id != _ShapeIds.end())
			setTransform(igs, id->second, getBrushTransform(_Stroke[it->first], _Stroke[it->first].Ground), true);
	}
	_CollisionStart.clear();
}

// ***************************************************************************
// display
// ***************************************************************************

void CWorldBuilder::drawBox(const CMatrix &box, CRGBA color)
{
	CVector corners[8];
	for (uint c = 0; c < 8; ++c)
		corners[c] = box * boxCorner(c);
	static const uint edges[12][2] = { {0,1}, {2,3}, {4,5}, {6,7}, {0,2}, {1,3}, {4,6}, {5,7}, {0,4}, {1,5}, {2,6}, {3,7} };
	CLineColor line;
	line.Color0 = line.Color1 = color;
	for (uint e = 0; e < 12; ++e)
	{
		line.V0 = corners[edges[e][0]];
		line.V1 = corners[edges[e][1]];
		Driver->drawLine(line, _LineMat);
	}
}

void CWorldBuilder::drawMarker(const CVector &pos, CRGBA color)
{
	CMatrix marker;
	marker.setPos(pos);
	marker.scale(pixelSize(pos) * VertexMarkerPixels);
	drawBox(marker, color);
}

void CWorldBuilder::drawBrushCircle()
{
	const CWorldBuilderBrush::CGround &middle = _StrokeSample.Ground;
	CWorldBuilderBrush::CGround from, to;
	CLineColor line;
	line.Color0 = line.Color1 = CRGBA::White;
	bool found = false;
	for (uint s = 0; s <= GizmoRingSegments; ++s)
	{
		const float angle = 2.f * (float)Pi * s / GizmoRingSegments;
		const CVector edge = middle.Pos + CVector(cosf(angle), sinf(angle), 0.f) * (_Brush.getWidth() / 2.f);
		// from one point to the next the way is much shorter than from the middle, where only a gap is gone round
		const bool joined = found && _Brush.walkTo(from, edge, *this, to);
		if (joined)
		{
			line.V0 = from.Pos;
			line.V1 = to.Pos;
			Driver->drawLine(line, _LineMat);
		}
		found = joined || _Brush.walkTo(middle, edge, *this, to);
		if (found)
			from = to;
	}
}

// The driver has no line width: a line is a quad across the view ray to it, as wide as GizmoLinePixels at each end. Only
// a line pointing at the eye has none.
void CWorldBuilder::drawThickLine(const CVector &v0, const CVector &v1, CRGBA color)
{
	CVector across = (v1 - v0) ^ ((v0 + v1) * 0.5f - MainCam.getMatrix().getPos());
	if (across.isNull())
		return;
	across.normalize();
	const CVector half0 = across * (pixelSize(v0) * GizmoLinePixels / 2.f);
	const CVector half1 = across * (pixelSize(v1) * GizmoLinePixels / 2.f);
	CQuadColor quad;
	quad.V0 = v0 - half0;
	quad.V1 = v1 - half1;
	quad.V2 = v1 + half1;
	quad.V3 = v0 + half0;
	quad.Color0 = quad.Color1 = quad.Color2 = quad.Color3 = color;
	Driver->drawQuad(quad, _LineMat);
}

void CWorldBuilder::drawRing(const CVector &middle, const CVector &u, const CVector &v, float radius, CRGBA color)
{
	for (uint s = 0; s < GizmoRingSegments; ++s)
	{
		const float a0 = 2.f * (float)Pi * s / GizmoRingSegments;
		const float a1 = 2.f * (float)Pi * (s + 1) / GizmoRingSegments;
		drawThickLine(middle + (u * cosf(a0) + v * sinf(a0)) * radius, middle + (u * cosf(a1) + v * sinf(a1)) * radius, color);
	}
}

// _LineMat has no depth test: only the faces of the head that look at the eye are drawn, and the line over the base where
// that is one of them
void CWorldBuilder::drawArrow(const CMatrix &gizmo, uint axis, float size, CRGBA color)
{
	const CVector eye = MainCam.getMatrix().getPos(), dir = getAxis(gizmo, axis), origin = gizmo.getPos();
	const CVector tip = origin + dir * size, base = origin + dir * (size * (1.f - GizmoArrowLength));
	const bool showsBase = (base - eye) * dir > 0.f;
	if (!showsBase)
		drawThickLine(origin, base, color);
	CVector u, v;
	getRingBasis(gizmo, axis, u, v);
	CTriangleColor side, bottom;
	side.V0 = tip;
	side.Color0 = side.Color1 = side.Color2 = color;
	bottom.V0 = base;
	bottom.Color0.modulateFromuiRGBOnly(color, GizmoArrowShade);
	bottom.Color0.A = color.A;
	bottom.Color1 = bottom.Color2 = bottom.Color0;
	for (uint s = 0; s < GizmoArrowSides; ++s)
	{
		const float a0 = 2.f * (float)Pi * s / GizmoArrowSides;
		const float a1 = 2.f * (float)Pi * (s + 1) / GizmoArrowSides;
		const CVector out0 = (u * cosf(a0) + v * sinf(a0)) * (size * GizmoArrowRadius);
		const CVector out1 = (u * cosf(a1) + v * sinf(a1)) * (size * GizmoArrowRadius);
		side.V1 = bottom.V1 = base + out0;
		side.V2 = bottom.V2 = base + out1;
		if (((side.V1 - tip) ^ (side.V2 - tip)) * (eye - tip) > 0.f)
			Driver->drawTriangle(side, _LineMat);
		if (showsBase)
			Driver->drawTriangle(bottom, _LineMat);
	}
	if (showsBase)
		drawThickLine(origin, base, color);
}

void CWorldBuilder::drawGizmo(const CMatrix &gizmo, float size, sint hoverAxis)
{
	static const CRGBA axisColors[3] = { CRGBA::Red, CRGBA::Green, CRGBA::Blue };
	CVector origin = gizmo.getPos();
	for (uint a = 0; a < 3; ++a)
	{
		CRGBA color = ((sint)a == hoverAxis || (sint)a == _DragAxis) ? CRGBA::Yellow : axisColors[a];
		if (_GizmoMode == Rotate && _CollisionMode && a != 2)
			continue;
		if (_GizmoMode == Rotate)
		{
			CVector u, v;
			getRingBasis(gizmo, a, u, v);
			drawRing(origin, u, v, size, color);
			continue;
		}
		if (_GizmoMode == Move)
		{
			drawArrow(gizmo, a, size, color);
			continue;
		}
		CVector end = origin + getAxis(gizmo, a) * size;
		drawThickLine(origin, end, color);
		CMatrix head;
		head.setPos(end);
		head.setRot(gizmo);
		head.scale(size * GizmoHandleRatio);
		drawBox(head, color);
	}
	const CRGBA centerColor = (hoverAxis == GizmoCenter || _DragAxis == GizmoCenter) ? CRGBA::Yellow : CRGBA::White;
	if (_GizmoMode == Move)
	{
		drawRing(origin, MainCam.getMatrix().getI(), MainCam.getMatrix().getK(), size * GizmoCenterRatio, centerColor);
	}
	else if (_GizmoMode == Scale)
	{
		CMatrix center;
		center.setPos(origin);
		center.scale(size * GizmoCenterRatio);
		drawBox(center, centerColor);
	}
}

void CWorldBuilder::drawCollisions(const std::vector<CObjectId> &selection)
{
	std::set<uint32> selected;
	for (uint i = 0; i < selection.size(); ++i)
		selected.insert((uint32)getShapeIdx(selection[i]));
	const CVector eye = MainCam.getMatrix().getPos();
	for (uint32 idx = 0; idx < EntitiesMngr.nbInstances(); ++idx)
	{
		UInstance inst = EntitiesMngr.getInstance(idx);
		const bool inSelection = selected.count(idx) != 0;
		// display draws those of the selection in Collision mode
		if (inst.empty() || (inSelection && _CollisionMode))
			continue;
		CTransform t;
		t.Pos = inst.getPos();
		const CCollision collision = getShapeCollision(idx);
		if (collision.Size == CVector::Null || isCollisionOff(t, collision) || (t.Pos + collision.Pos - eye).sqrnorm() > sqr(CollisionShowDist))
			continue;
		CMatrix box;
		getCollisionBox(idx, collision, box);
		drawBox(box, inSelection ? CRGBA::Yellow : OtherCollisionColor);
	}
}

void CWorldBuilder::landscapeZonesChanged()
{
	++_IGRevision;
}

// ***************************************************************************
// grid
// ***************************************************************************

bool CWorldBuilder::showsGrid() const
{
	return _Snap && _MoveStep > 0.f && CollisionManager;
}

void CWorldBuilder::clearGrid()
{
	_PointerSurface = CPointerSurface();
	_HasGridMiddle = false;
	_Grid = CGrid();
	_GridCovers.clear();
	// up to a few MB
	contReset(_NearShapes);
	for (uint i = 0; i < sizeofarray(_GridQuads); ++i)
		contReset(_GridQuads[i]);
}

bool CWorldBuilder::CGridPiece::operator<(const CGridPiece &other) const
{
	if (Axis != other.Axis)
		return Axis < other.Axis;
	if (Index != other.Index)
		return Index < other.Index;
	return levelCoord(Line.V0, 1 - Axis) < levelCoord(other.Line.V0, 1 - Axis);
}

void CWorldBuilder::CGrid::setStep(float step)
{
	if (step == Step)
		return;
	Step = step;
	CellLines = std::max((sint32)1, (sint32)(GridCellSize / step));
	Cells.clear();
}

bool CWorldBuilder::CGrid::isNear(const TGridPlace &place) const
{
	// a middle in the cell beside Middle is a cell nearer, and the gap between two cells is one less than their places
	float x = (float)std::max((sint32)0, (sint32)abs(place.first - Middle.first) - 2);
	float y = (float)std::max((sint32)0, (sint32)abs(place.second - Middle.second) - 2);
	return CVector2f(x, y).norm() * cellSize() < GridReach;
}

void CWorldBuilder::CGrid::setMiddle(const TGridPlace &middle)
{
	if (middle == Middle && !Cells.empty())
		return;
	Middle = middle;
	for (std::map<TGridPlace, CGridCell>::iterator it = Cells.begin(); it != Cells.end(); )
	{
		if (isNear(it->first))
			++it;
		else
			Cells.erase(it++);
	}
	const sint32 span = (sint32)ceilf(GridReach / cellSize()) + 1;
	for (sint32 x = -span; x <= span; ++x)
	{
		for (sint32 y = -span; y <= span; ++y)
		{
			TGridPlace place(middle.first + x, middle.second + y);
			if (isNear(place))
				Cells.insert(std::make_pair(place, CGridCell()));
		}
	}
}

CAABBox CWorldBuilder::CGrid::getBox(const TGridPlace &place) const
{
	const float half = cellSize() / 2.f;
	CAABBox box;
	box.setCenter(CVector((2 * place.first + 1) * half, (2 * place.second + 1) * half, 0.f));
	box.setHalfSize(CVector(half + FaceSearchMargin, half + FaceSearchMargin, ColumnHalfHeight));
	return box;
}

float CWorldBuilder::CGrid::spacing(sint32 index) const
{
	float spacing = Step;
	while (index % GridMajorLine == 0 && spacing < GridReach)
	{
		index /= GridMajorLine;
		spacing *= GridMajorLine;
	}
	return spacing;
}

void CWorldBuilder::CGrid::cutFace(const TGridPlace &place, const CVector *face, TGridGround ground, float margin, std::vector<CGridPiece> &pieces) const
{
	CGridPiece piece;
	piece.Line.Normal = (face[1] - face[0]) ^ (face[2] - face[0]);
	if (piece.Line.Normal.z <= GridUprightNormal * piece.Line.Normal.norm())
		return;
	piece.Line.Normal.normalize();
	piece.Line.Ground = ground;
	const sint32 cell[2] = { place.first, place.second };
	for (piece.Axis = 0; piece.Axis < 2; ++piece.Axis)
	{
		const uint along = 1 - piece.Axis;
		const float at[3] = { levelCoord(face[0], piece.Axis), levelCoord(face[1], piece.Axis), levelCoord(face[2], piece.Axis) };
		const float faceLow = std::min(at[0], std::min(at[1], at[2]));
		const float faceHigh = std::max(at[0], std::max(at[1], at[2]));
		// a line on the border of two cells is the higher one's
		const sint32 first = std::max(cell[piece.Axis] * CellLines, (sint32)floorf((faceLow - margin) / Step));
		const sint32 last = std::min(cell[piece.Axis] * CellLines + CellLines - 1, (sint32)ceilf((faceHigh + margin) / Step));
		const float cellLow = cell[along] * CellLines * Step;
		const float cellHigh = (cell[along] + 1) * CellLines * Step;
		for (piece.Index = first; piece.Index <= last; ++piece.Index)
		{
			const float line = piece.Index * Step;
			float cut = line;
			if (margin > 0.f)
			{
				if (line < faceLow - margin || line > faceHigh + margin)
					continue;
				const float inside = std::min(margin, (faceHigh - faceLow) / 2.f);
				cut = std::max(faceLow + inside, std::min(faceHigh - inside, line));
			}
			CVector ends[2];
			uint n = 0;
			for (uint c = 0; c < 3; ++c)
			{
				// a corner on the line counts as below it, so an edge there belongs to the face above; always from the
				// lower corner, so the two faces of an edge end at the same point
				uint low = c, high = (c + 1) % 3;
				if (at[low] > cut)
					std::swap(low, high);
				if (at[low] > cut || at[high] <= cut)
					continue;
				CVector &end = ends[n++];
				end = face[low] + (face[high] - face[low]) * ((cut - at[low]) / (at[high] - at[low]));
				(piece.Axis ? end.y : end.x) = line;
			}
			if (!n)
				continue;
			if (levelCoord(ends[0], along) > levelCoord(ends[1], along))
				std::swap(ends[0], ends[1]);
			const float start = levelCoord(ends[0], along);
			const float length = levelCoord(ends[1], along) - start;
			const float low = std::max(start, cellLow);
			const float high = std::min(start + length, cellHigh);
			if (low >= high)
				continue;
			piece.Line.Spacing = spacing(piece.Index);
			const uint parts = (uint)ceilf((high - low) / GridLinePart);
			piece.Line.V0 = ends[0] + (ends[1] - ends[0]) * ((low - start) / length);
			for (uint p = 1; p <= parts; ++p)
			{
				piece.Line.V1 = ends[0] + (ends[1] - ends[0]) * ((low + (high - low) * p / parts - start) / length);
				// in the steps of a float a short part may have no length
				if (levelCoord(piece.Line.V0, along) < levelCoord(piece.Line.V1, along))
				{
					piece.Line.Face0 = piece.Line.V0.z;
					piece.Line.Face1 = piece.Line.V1.z;
					pieces.push_back(piece);
				}
				piece.Line.V0 = piece.Line.V1;
			}
		}
	}
}

void CWorldBuilder::CGrid::cutFaces(const TGridPlace &place, const std::vector<CVector> &faces, TGridGround ground, float margin, std::vector<CGridPiece> &pieces) const
{
	pieces.clear();
	for (uint f = 0; f < faces.size(); f += 3)
		cutFace(place, &faces[f], ground, margin, pieces);
	std::sort(pieces.begin(), pieces.end());
}

bool CWorldBuilder::CGridCover::operator==(const CGridCover &other) const
{
	CVector i, j, k, otherI, otherJ, otherK;
	World.getRot(i, j, k);
	other.World.getRot(otherI, otherJ, otherK);
	return World.getPos() == other.World.getPos() && i == otherI && j == otherJ && k == otherK && Floor == other.Floor && Shape == other.Shape;
}

// a joined line that may still go on, and the slopes from its start that keep each point passed within GridJoinGap
struct CGridRun
{
	uint	Line;
	float	Low, High;
};

CWorldBuilder::CGridPiece CWorldBuilder::CGridPiece::part(float low, float high) const
{
	const uint along = 1 - Axis;
	const float start = levelCoord(Line.V0, along);
	const CVector way = Line.V1 - Line.V0;
	const float length = levelCoord(way, along);
	const float from = (low - start) / length, to = (high - start) / length;
	CGridPiece part = *this;
	part.Line.V0 = Line.V0 + way * from;
	part.Line.V1 = Line.V0 + way * to;
	part.Line.Face0 = Line.Face0 + (Line.Face1 - Line.Face0) * from;
	part.Line.Face1 = Line.Face0 + (Line.Face1 - Line.Face0) * to;
	// exact, so the parts of a piece run on end at the same point
	(along ? part.Line.V0.y : part.Line.V0.x) = low;
	(along ? part.Line.V1.y : part.Line.V1.x) = high;
	return part;
}

float CWorldBuilder::CGridPiece::height(float at) const
{
	const uint along = 1 - Axis;
	const float start = levelCoord(Line.V0, along);
	return Line.V0.z + (Line.V1.z - Line.V0.z) * ((at - start) / (levelCoord(Line.V1, along) - start));
}

void CWorldBuilder::CGridPiece::getOverlaps(const std::vector<CGridPiece> &others, float low, float high, std::vector<CGridOverlap> &overlaps) const
{
	overlaps.clear();
	const uint along = 1 - Axis;
	const float start = levelCoord(Line.V0, along);
	const float end = levelCoord(Line.V1, along);
	CAABBox gap;
	gap.setMinMax(CVector(-1.f, -1.f, low), CVector(1.f, 1.f, high));
	// the others are at most GridLinePart long
	CGridPiece first = *this;
	(along ? first.Line.V0.y : first.Line.V0.x) -= 2.f * GridLinePart;
	for (std::vector<CGridPiece>::const_iterator it = std::lower_bound(others.begin(), others.end(), first);
		it != others.end() && it->Axis == Axis && it->Index == Index && levelCoord(it->Line.V0, along) < end; ++it)
	{
		CGridOverlap overlap;
		overlap.Piece = &*it;
		overlap.Low = std::max(start, levelCoord(it->Line.V0, along));
		overlap.High = std::min(end, levelCoord(it->Line.V1, along));
		if (overlap.Low >= overlap.High)
			continue;
		CVector from(0.f, 0.f, it->height(overlap.Low) - height(overlap.Low)), to(1.f, 0.f, it->height(overlap.High) - height(overlap.High));
		if (!gap.clipSegment(from, to))
			continue;
		const float length = overlap.High - overlap.Low;
		if (to.x < 1.f)
			overlap.High = overlap.Low + length * to.x;
		overlap.Low += length * from.x;
		if (overlap.Low < overlap.High)
			overlaps.push_back(overlap);
	}
}

void CWorldBuilder::CGridPiece::addRest(std::vector<CGridOverlap> &overlaps, std::vector<CGridPiece> &pieces) const
{
	if (overlaps.empty())
	{
		pieces.push_back(*this);
		return;
	}
	const uint along = 1 - Axis;
	const float end = levelCoord(Line.V1, along);
	float rest = levelCoord(Line.V0, along);
	std::sort(overlaps.begin(), overlaps.end());
	for (uint i = 0; i < overlaps.size(); ++i)
	{
		if (overlaps[i].Low > rest + GridJoinDist)
			pieces.push_back(part(rest, overlaps[i].Low));
		rest = std::max(rest, overlaps[i].High);
	}
	if (end > rest + GridJoinDist)
		pieces.push_back(part(rest, end));
}

/** Of the pieces seen near a floor the nearest one is what one walks on there: a kerb, a beam or a rail beside or over it
  * gets no line. The steep ones take the floor's place too, so none hangs before a stair's risers.
  */
void CWorldBuilder::addWalkedPieces(const std::vector<CGridPiece> &seen, const std::vector<CGridPiece> &floors, float gap, const std::vector<CGridPiece> *left, std::vector<CGridPiece> &pieces)
{
	static std::vector<CGridOverlap> overlaps;
	static std::vector<CGridPiece> bare;
	static std::vector<float> ends;
	for (uint f = 0; f < floors.size(); ++f)
	{
		const CGridPiece &floor = floors[f];
		floor.getOverlaps(seen, -gap, gap, overlaps);
		ends.clear();
		for (uint i = 0; i < overlaps.size(); ++i)
		{
			ends.push_back(overlaps[i].Low);
			ends.push_back(overlaps[i].High);
			// where two are as near, both on one side of the floor or one on each, the nearer one changes
			for (uint o = 0; o < i; ++o)
			{
				const float low = std::max(overlaps[i].Low, overlaps[o].Low), high = std::min(overlaps[i].High, overlaps[o].High);
				if (low >= high)
					continue;
				const float one[2] = { overlaps[i].Piece->height(low) - floor.height(low), overlaps[i].Piece->height(high) - floor.height(high) };
				const float other[2] = { overlaps[o].Piece->height(low) - floor.height(low), overlaps[o].Piece->height(high) - floor.height(high) };
				for (sint side = -1; side < 2; side += 2)
				{
					const float from = one[0] + side * other[0], to = one[1] + side * other[1];
					if (from * to < 0.f)
						ends.push_back(low + (high - low) * from / (from - to));
				}
			}
		}
		std::sort(ends.begin(), ends.end());
		for (uint e = 1; e < ends.size(); ++e)
		{
			if (ends[e] == ends[e - 1])
				continue;
			const float middle = (ends[e - 1] + ends[e]) / 2.f;
			const CGridPiece *nearest = NULL;
			float nearestGap = FLT_MAX;
			for (uint i = 0; i < overlaps.size(); ++i)
			{
				if (overlaps[i].Low > middle || overlaps[i].High < middle)
					continue;
				const float pieceGap = fabsf(overlaps[i].Piece->height(middle) - floor.height(middle));
				if (pieceGap >= nearestGap)
					continue;
				nearest = overlaps[i].Piece;
				nearestGap = pieceGap;
			}
			if (nearest && nearest->Line.Normal.z >= GridMinRise)
				pieces.push_back(nearest->part(ends[e - 1], ends[e]));
		}
		if (!left)
			continue;
		bare.clear();
		floor.addRest(overlaps, bare);
		for (uint b = 0; b < bare.size(); ++b)
		{
			bare[b].getOverlaps(*left, -gap, gap, overlaps);
			bare[b].addRest(overlaps, pieces);
		}
	}
}

void CWorldBuilder::joinGridPieces(std::vector<CGridPiece> &pieces, std::vector<CGridLine> &lines)
{
	lines.clear();
	std::sort(pieces.begin(), pieces.end());
	static std::vector<CGridRun> runs;
	for (uint i = 0; i < pieces.size(); ++i)
	{
		CGridPiece rest = pieces[i];
		const uint along = 1 - rest.Axis;
		if (!i || rest.Axis != pieces[i - 1].Axis || rest.Index != pieces[i - 1].Index)
			runs.clear();
		const float start = levelCoord(rest.Line.V0, along), end = levelCoord(rest.Line.V1, along);
		bool twice = false;
		uint r = 0;
		while (r < runs.size() && !twice)
		{
			CGridPiece run = rest;
			run.Line = lines[runs[r].Line];
			const float runEnd = levelCoord(run.Line.V1, along);
			// the pieces come by their start: none goes on from here any more
			if (runEnd < start - GridJoinDist)
			{
				runs[r] = runs.back();
				runs.pop_back();
				continue;
			}
			++r;
			// two faces at one height, as those of two water polygons: what the run has is not drawn again
			const float low = levelCoord(rest.Line.V0, along), high = std::min(runEnd, end);
			if (run.Line.Ground != rest.Line.Ground || high <= low + GridJoinDist
				|| fabsf(run.height(low) - rest.height(low)) > GridJoinGap || fabsf(run.height(high) - rest.height(high)) > GridJoinGap)
				continue;
			twice = end <= runEnd + GridJoinDist;
			if (!twice)
				rest = rest.part(runEnd, end);
		}
		if (twice)
			continue;
		const CGridLine &piece = rest.Line;
		for (r = 0; r < runs.size(); ++r)
		{
			CGridLine &line = lines[runs[r].Line];
			const float length = levelCoord(piece.V1, along) - levelCoord(line.V0, along);
			const float slope = (piece.V1.z - line.V0.z) / length;
			if ((line.V1 - piece.V0).sqrnorm() <= sqr(GridJoinDist) && line.Ground == piece.Ground
				&& fabsf(line.Normal * piece.Normal) >= GridJoinNormal && length <= GridLinePart
				&& slope >= runs[r].Low && slope <= runs[r].High)
			{
				line.V1 = piece.V1;
				line.Face1 = piece.Face1;
				runs[r].Low = std::max(runs[r].Low, slope - GridJoinGap / length);
				runs[r].High = std::min(runs[r].High, slope + GridJoinGap / length);
				break;
			}
		}
		if (r < runs.size())
			continue;
		const float length = levelCoord(piece.V1, along) - levelCoord(piece.V0, along);
		const float slope = (piece.V1.z - piece.V0.z) / length;
		CGridRun run;
		run.Line = (uint)lines.size();
		run.Low = slope - GridJoinGap / length;
		run.High = slope + GridJoinGap / length;
		runs.push_back(run);
		lines.push_back(piece);
	}
}

uint CWorldBuilder::countPacs(const CAABBox &box, bool &missing) const
{
	missing = false;
	if (!GR)
		return 0;
	NLPACS::CGlobalRetriever *retriever = static_cast<NLPACS::CGlobalRetriever *>(GR);
	NLPACS::CCollisionSurfaceTemp &surfaces = getCameraSurfaces();
	missing = !retriever->selectInstances(box, surfaces);
	uint loaded = 0;
	for (uint i = 0; i < surfaces.CollisionInstances.size(); ++i)
		loaded += retriever->getRetriever(retriever->getInstance(surfaces.CollisionInstances[i]).getRetrieverId()).isLoaded();
	return loaded;
}

/** A character walks or swims where PACS has a surface: what is too steep or excluded has none, which the data's builder
  * decides (CSurfElement::computeQuantas, build_surf.cpp). Between two borders of the surfaces a line has the same ones,
  * so each stretch asks once, in its middle. A surface has one height for all of it, in steps of 2 meters.
  */
void CWorldBuilder::getLandFloors(const TGridPlace &place, std::vector<CGridPiece> &floors) const
{
	floors.clear();
	if (!GR)
		return;
	NLPACS::CGlobalRetriever *retriever = static_cast<NLPACS::CGlobalRetriever *>(GR);
	const CAABBox box = _Grid.getBox(place);
	const CVector low = box.getMin(), high = box.getMax();
	static std::vector<std::pair<NLMISC::CLine, uint8> > edges;
	static std::vector<NLMISC::CLine> borders;
	retriever->getBorders(box, edges);
	borders.clear();
	for (uint e = 0; e < edges.size(); ++e)
	{
		const NLMISC::CLine &edge = edges[e].first;
		if (std::min(edge.V0.x, edge.V1.x) <= high.x && std::max(edge.V0.x, edge.V1.x) >= low.x
			&& std::min(edge.V0.y, edge.V1.y) <= high.y && std::max(edge.V0.y, edge.V1.y) >= low.y)
			borders.push_back(edge);
	}
	NLPACS::CCollisionSurfaceTemp &surfaces = getCameraSurfaces();
	retriever->selectInstances(box, surfaces, NLPACS::UGlobalPosition::Landscape);
	surfaces.SortedSurfaces.clear();
	bool asked = false;
	static std::vector<float> cuts;
	const sint32 cell[2] = { place.first, place.second };
	CGridPiece floor;
	for (floor.Axis = 0; floor.Axis < 2; ++floor.Axis)
	{
		const uint along = 1 - floor.Axis;
		const sint32 first = cell[floor.Axis] * _Grid.CellLines;
		const float cellLow = cell[along] * _Grid.CellLines * _Grid.Step;
		const float cellHigh = (cell[along] + 1) * _Grid.CellLines * _Grid.Step;
		for (floor.Index = first; floor.Index < first + _Grid.CellLines; ++floor.Index)
		{
			const float line = floor.Index * _Grid.Step;
			cuts.clear();
			cuts.push_back(cellLow);
			cuts.push_back(cellHigh);
			for (uint b = 0; b < borders.size(); ++b)
			{
				const float from = levelCoord(borders[b].V0, floor.Axis), to = levelCoord(borders[b].V1, floor.Axis);
				if ((from <= line) == (to <= line))
					continue;
				const float start = levelCoord(borders[b].V0, along);
				const float at = start + (levelCoord(borders[b].V1, along) - start) * ((line - from) / (to - from));
				if (at > cellLow && at < cellHigh)
					cuts.push_back(at);
			}
			std::sort(cuts.begin(), cuts.end());
			for (uint c = 1; c < cuts.size(); ++c)
			{
				if (cuts[c] == cuts[c - 1])
					continue;
				floor.Line.V0 = floor.Axis ? CVector(cuts[c - 1], line, 0.f) : CVector(line, cuts[c - 1], 0.f);
				floor.Line.V1 = floor.Axis ? CVector(cuts[c], line, 0.f) : CVector(line, cuts[c], 0.f);
				// without a border the cell has the same surfaces everywhere
				if (!asked || !borders.empty())
				{
					asked = true;
					surfaces.SortedSurfaces.clear();
					for (uint i = 0; i < surfaces.CollisionInstances.size(); ++i)
					{
						const NLPACS::CRetrieverInstance &instance = retriever->getInstance(surfaces.CollisionInstances[i]);
						const NLPACS::CLocalRetriever &local = retriever->getRetriever(instance.getRetrieverId());
						if (local.isLoaded())
							instance.retrievePosition((floor.Line.V0 + floor.Line.V1) * 0.5f, local, surfaces, false);
					}
				}
				for (uint s = 0; s < surfaces.SortedSurfaces.size(); ++s)
				{
					// not sorted by the distance, that is the surface's height
					floor.Line.V0.z = floor.Line.V1.z = surfaces.SortedSurfaces[s].Distance;
					floors.push_back(floor);
				}
			}
		}
	}
}

// swaps two corners of each face that looks down
static void turnFacesUp(std::vector<CVector> &faces)
{
	for (uint f = 0; f < faces.size(); f += 3)
	{
		if (((faces[f + 1] - faces[f]) ^ (faces[f + 2] - faces[f])).z < 0.f)
			std::swap(faces[f + 1], faces[f + 2]);
	}
}

void CWorldBuilder::addDryPieces(const std::vector<CGridPiece> &walked, const std::vector<CGridPiece> &waters, float depth, std::vector<CGridPiece> &pieces)
{
	static std::vector<CGridOverlap> overlaps;
	for (uint i = 0; i < walked.size(); ++i)
	{
		walked[i].getOverlaps(waters, 0.f, depth, overlaps);
		walked[i].addRest(overlaps, pieces);
	}
}

void CWorldBuilder::CWater::addFaces(const CAABBox &box, std::vector<CVector> &faces) const
{
	const std::vector<CVector2f> &corners = Shape.Vertices;
	for (uint v = 2; v < corners.size(); ++v)
	{
		const CVector a(corners[0].x, corners[0].y, Height);
		const CVector b(corners[v - 1].x, corners[v - 1].y, Height);
		const CVector c(corners[v].x, corners[v].y, Height);
		if (R2::CTool::faceMeetsBox(a, b, c, box.getMin(), box.getMax()))
			addFace(a, b, c, false, faces);
	}
}

void CWorldBuilder::CGridFaces::clear()
{
	Seen.clear();
	Left.clear();
	Floors.clear();
	Waters.clear();
	Tiles.clear();
}

/** The lines lie on what PACS has for walked on, as it is seen: the floors of buildings and bridges and the landscape.
  * They lie on the water too, and not on the ground of it.
  */
void CWorldBuilder::cutGridCell(const TGridPlace &place, CGridCell &cell)
{
	const CAABBox box = _Grid.getBox(place);
	static CGridFaces faces;
	faces.clear();
	getMeshFaces(box, _GridState.Inside, false, faces.Seen);
	getLeftFaces(box, faces.Left);
	getPacsFaces(box, faces.Floors);
	// a PACS floor is walked on, however its faces are wound
	turnFacesUp(faces.Floors);
	const std::vector<CWater> &shown = getWaters();
	for (uint i = 0; i < shown.size(); ++i)
		shown[i].addFaces(box, faces.Waters);
	turnFacesUp(faces.Waters);
	R2::CTool::addTileFaces(box, faces.Tiles);
	// decor and zones that stream in anywhere, or an object hidden far from here, are no change of this cell. PACS has
	// faces for its floors only, not for the landscape: that is the same when all of it is loaded, now as then
	const uint loaded = countPacs(box, cell.PacsMissing);
	const bool same = cell.Cut && !cell.PacsMissing && loaded == cell.PacsLoaded && faces == cell.Faces;
	cell.PacsLoaded = loaded;
	cell.Dirty = false;
	cell.Cut = ++_GridTurn;
	if (same)
		return;
	cell.Faces = faces;
	static std::vector<CGridPiece> pieces, seen, left, floors, waters, walked;
	pieces.clear();
	_Grid.cutFaces(place, faces.Seen, GridFloor, 0.f, seen);
	_Grid.cutFaces(place, faces.Left, GridFloor, 0.f, left);
	_Grid.cutFaces(place, faces.Floors, GridFloor, 0.f, floors);
	walked.clear();
	addWalkedPieces(seen, floors, GridFloorGap, &left, walked);
	_Grid.cutFaces(place, faces.Waters, GridWater, 0.f, waters);
	pieces.insert(pieces.end(), waters.begin(), waters.end());
	addDryPieces(walked, waters, GridPoolDepth, pieces);
	_Grid.cutFaces(place, faces.Tiles, GridLand, 0.f, seen);
	getLandFloors(place, floors);
	walked.clear();
	addWalkedPieces(seen, floors, ColumnHalfHeight, NULL, walked);
	addDryPieces(walked, waters, ColumnHalfHeight, pieces);
	joinGridPieces(pieces, cell.Lines);
	cell.setBounds();
	cell.HasHeights = false;
	cell.Far = false;
	coverGridCell(place, cell);
}

bool CWorldBuilder::updateGridMiddle()
{
	if (_Placing || _Selection.empty())
	{
		// over the interface and the sky the grid stays where it was
		CVector pos;
		if (!R2::CTool::isMouseOnUI() && getPointerPlacePos(pos))
		{
			_GridMiddle = pos;
			_HasGridMiddle = true;
		}
		// switched on in the toolbar: the game camera looks at the character, the free one may be far from it
		if (!_HasGridMiddle)
		{
			uint32 w, h;
			R2::CTool::getScreenSize(w, h);
			if (!_EyeAtViewPos || !raySurface((sint32)w / 2, (sint32)h / 2, _GridMiddle))
				_GridMiddle = UserEntity->pos();
			_HasGridMiddle = true;
		}
		return true;
	}
	// at the object, or in the middle of several or of a builder group, not at the gizmo: that may stand at a point far
	// from them, and in collision mode there is none while no selected collision is on
	_HasGridMiddle = false;
	for (sint i = (sint)_Selection.size() - 1; i >= 0 && !_HasGridMiddle; --i)
	{
		CTransform t;
		_HasGridMiddle = getTransform(resolve(_DisplayIGs, _Selection[i]), t);
		if (_HasGridMiddle)
			_GridMiddle = t.Pos + getAnchorOffset(_Selection[i]);
	}
	// a pivot while no member is loaded
	if (_HasGridMiddle && _Sized.MiddleOf && (_Selection.size() > 1 || _Selection[0].Type == Pivot || hasOwnMiddle()))
		_GridMiddle = (_Sized.Middle + getDragWay(_DisplayIGs)).asVector();
	return _HasGridMiddle;
}

// PACS streams in around the camera with no sign
void CWorldBuilder::updateGridPacs()
{
	for (std::map<TGridPlace, CGridCell>::iterator it = _Grid.Cells.begin(); it != _Grid.Cells.end(); ++it)
	{
		CGridCell &cell = it->second;
		if (cell.PacsMissing && !cell.Dirty)
			cell.Dirty = countPacs(_Grid.getBox(it->first), cell.PacsMissing) != cell.PacsLoaded;
	}
}

void CWorldBuilder::CGridCell::setBounds()
{
	if (Lines.empty())
		return;
	Bounds.setCenter(Lines[0].V0);
	Bounds.setHalfSize(CVector::Null);
	for (uint i = 0; i < Lines.size(); ++i)
	{
		Bounds.extend(Lines[i].V0);
		Bounds.extend(Lines[i].V1);
	}
}

/** Beyond the tile near distance the landscape is drawn coarser than its tiles, on steep land meters over or under them, and
  * changes as the camera moves. A line has the heights of its face while those beside it are too close to it on the
  * screen to be drawn (addGridQuads), whichever way the camera turns.
  */
void CWorldBuilder::readGridHeights(const TGridPlace &place, CGridCell &cell, const CGridView &view)
{
	cell.HasHeights = true;
	cell.HeightView = view;
	const bool isFar = !cell.Lines.empty()
		&& (cell.Bounds.getCenter() - view.RefineCenter).norm() + cell.Bounds.getHalfSize().norm() > view.TileNear;
	if (!isFar && !cell.Far)
		return;
	cell.Far = isFar;
	static std::vector<CDrawnFace> faces;
	if (isFar)
	{
		CAABBox box = _Grid.getBox(place);
		getDrawnFaces(box, faces);
	}
	const float drawn = view.Pixel * GridMinPixels / 2.f;
	bool changed = false;
	std::vector<CGridLine> *lines[2] = { &cell.Lines, &cell.Open };
	for (uint s = 0; s < sizeofarray(lines); ++s)
	{
		for (uint l = 0; l < lines[s]->size(); ++l)
		{
			CGridLine &line = (*lines[s])[l];
			const float was[2] = { line.V0.z, line.V1.z };
			line.V0.z = line.Face0;
			line.V1.z = line.Face1;
			if (isFar && line.Ground == GridLand && line.Spacing >= drawn * (line.V0 - view.Eye).norm())
			{
				line.V0.z = getDrawnHeight(faces, line.V0, line.Face0);
				line.V1.z = getDrawnHeight(faces, line.V1, line.Face1);
			}
			changed = changed || line.V0.z != was[0] || line.V1.z != was[1];
		}
	}
	if (!changed)
		return;
	cell.setBounds();
	bool covered = cell.Covered;
	const CAABBox box = getCoverBox(place, cell);
	for (TGridCovers::const_iterator it = _GridCovers.begin(); !covered && it != _GridCovers.end(); ++it)
		covered = it->second.Bounds.intersect(box);
	if (covered && !cell.Uncovered)
		cell.Uncovered = ++_GridTurn;
}

void CWorldBuilder::updateGridHeights()
{
	if (!Landscape)
		return;
	CGridView view;
	view.RefineCenter = getDrawnLandscape().getOldRefineCenter();
	view.Eye = MainCam.getMatrix().getPos();
	view.TileNear = Landscape->getTileNear();
	view.Threshold = Landscape->getThreshold();
	view.Pixel = pixelFactor();
	std::map<TGridPlace, CGridCell>::iterator it;
	for (it = _Grid.Cells.begin(); it != _Grid.Cells.end(); ++it)
	{
		if (!it->second.HasHeights)
			readGridHeights(it->first, it->second, view);
	}
	const TTicks start = CTime::getPerformanceTime();
	it = _Grid.Cells.upper_bound(_GridHeightPlace);
	for (uint n = 0; n < _Grid.Cells.size() && CTime::ticksToSecond(CTime::getPerformanceTime() - start) < GridHeightTime; ++n, ++it)
	{
		if (it == _Grid.Cells.end())
			it = _Grid.Cells.begin();
		if (it->second.HeightView == view)
			continue;
		readGridHeights(it->first, it->second, view);
		_GridHeightPlace = it->first;
	}
}

CAABBox CWorldBuilder::getCoverBox(const TGridPlace &place, const CGridCell &cell) const
{
	const CAABBox column = _Grid.getBox(place);
	CAABBox box;
	box.setCenter(CVector(column.getCenter().x, column.getCenter().y, cell.Bounds.getCenter().z));
	box.setHalfSize(CVector(column.getHalfSize().x, column.getHalfSize().y, cell.Bounds.getHalfSize().z + GridFloorGap));
	return box;
}

void CWorldBuilder::uncoverGridCells(const CAABBox &bounds)
{
	for (std::map<TGridPlace, CGridCell>::iterator it = _Grid.Cells.begin(); it != _Grid.Cells.end(); ++it)
	{
		CGridCell &cell = it->second;
		// the heights of a covered cell may be others than when it was covered
		if (!cell.Uncovered && !cell.Lines.empty() && bounds.intersect(cell.Covered ? _Grid.getBox(it->first) : getCoverBox(it->first, cell)))
			cell.Uncovered = ++_GridTurn;
	}
}

// Compared with itself in the frame before, as other scripts move their shapes without a sign.
void CWorldBuilder::addGridCover(const CObjectRef &object, bool floor, uint32 turn)
{
	CAABBox reach = _Grid.getBox(_Grid.Middle);
	reach.setHalfSize(reach.getHalfSize() + CVector(GridReach + _Grid.cellSize(), GridReach + _Grid.cellSize(), 0.f));
	CGridCover cover;
	if (!getShapeBounds(object, cover.Bounds) || !cover.Bounds.intersect(reach))
		return;
	CTransform t;
	cover.Shape = object.Instance.getShapeName();
	cover.Floor = floor;
	// as in getWorldBox
	cover.World = object.Id.Type == Decor && getTransform(object, t) ? t.getMatrix() : object.Instance.getMatrix();
	cover.Found = turn;
	CGridCover &last = _GridCovers[object.Instance.getObjectPtr()];
	if (last.Found && last == cover)
	{
		last.Found = turn;
		return;
	}
	if (last.Found)
		uncoverGridCells(last.Bounds);
	uncoverGridCells(cover.Bounds);
	last = cover;
}

void CWorldBuilder::updateGridCovers()
{
	const uint32 turn = ++_GridTurn;
	getCameraShapes(_NearShapes, true);
	for (uint i = 0; i < _NearShapes.size(); ++i)
		addGridCover(_NearShapes[i], false, turn);
	// the shapes of the stroke that runs, and the armed one
	for (uint i = 0; i <= _StrokeGhosts.size(); ++i)
	{
		CObjectRef ghost;
		ghost.Instance = i < _StrokeGhosts.size() ? _StrokeGhosts[i] : _Ghost;
		ghost.IG = NULL;
		if (!ghost.Instance.empty() && ghost.Instance.getVisibility() != UTransform::Hide)
			addGridCover(ghost, false, turn);
	}
	std::vector<CObjectId> list;
	const std::vector<CObjectId> *selected[2] = { &withMembers(_Selection, list), &_DragFollowers };
	std::set<CObjectId> found;
	for (uint s = 0; s < (dragsObjects() ? 2u : 1u); ++s)
	{
		for (uint i = 0; i < selected[s]->size(); ++i)
		{
			const CObjectId &id = (*selected[s])[i];
			if (id.Type == Decor && !isHidden(id) && !isDecorRemoved(id) && found.insert(id).second)
				addGridCover(resolve(_DisplayIGs, id), true, turn);
		}
	}
	const TDecorChanges *changes = findContinentDecorChanges();
	if (changes)
	{
		for (TDecorChanges::const_iterator it = changes->begin(); it != changes->end(); ++it)
		{
			if (it->second.Removed || it->second.Unmatched || isHidden(it->first) || found.count(it->first))
				continue;
			const CObjectRef object = resolve(_DisplayIGs, it->first);
			if (!object.Instance.empty() && isApart(object.IG, it->first.Index, it->second.Current.getMatrix()))
				addGridCover(object, false, turn);
		}
	}
	for (TGridCovers::iterator it = _GridCovers.begin(); it != _GridCovers.end(); )
	{
		if (it->second.Found == turn)
		{
			++it;
			continue;
		}
		uncoverGridCells(it->second.Bounds);
		_GridCovers.erase(it++);
	}
}

/** A line stands a little before its face (addGridQuads) and would show through a flat object: the parts with a face of a
  * cover on them, or not farther over them than that, are left out.
  */
void CWorldBuilder::coverGridCell(const TGridPlace &place, CGridCell &cell)
{
	cell.Uncovered = 0;
	cell.Covered = false;
	cell.Open.clear();
	if (cell.Lines.empty())
		return;
	// only the faces at the heights of the lines
	const CAABBox box = getCoverBox(place, cell);
	static std::vector<CVector> faces;
	static std::vector<CGridPiece> covers, open, rest;
	static std::vector<CGridOverlap> overlaps;
	for (uint floor = 0; floor < 2; ++floor)
	{
		faces.clear();
		for (TGridCovers::const_iterator it = _GridCovers.begin(); it != _GridCovers.end(); ++it)
		{
			if (it->second.Floor == (floor != 0))
				addShapeFaces(it->second.Shape, it->second.World, it->second.Bounds, box, faces);
		}
		// selected water has no other faces
		const std::vector<CWater> &waters = getWaters();
		for (uint i = 0; floor && i < waters.size(); ++i)
		{
			const TGridCovers::const_iterator it = _GridCovers.find(waters[i].Instance);
			if (it != _GridCovers.end() && it->second.Floor)
				waters[i].addFaces(box, faces);
		}
		if (faces.empty())
			continue;
		// a sheet may look either way
		turnFacesUp(faces);
		CVector lowest = faces[0], highest = faces[0];
		for (uint f = 1; f < faces.size(); ++f)
		{
			lowest.minof(lowest, faces[f]);
			highest.maxof(highest, faces[f]);
		}
		covers.clear();
		bool compared = false;
		if (!cell.Covered)
		{
			open.resize(cell.Lines.size());
			for (uint l = 0; l < open.size(); ++l)
			{
				open[l].Line = cell.Lines[l];
				open[l].Axis = open[l].Line.V0.x == open[l].Line.V1.x ? 0 : 1;
				open[l].Index = (sint32)floorf(levelCoord(open[l].Line.V0, open[l].Axis) / _Grid.Step + 0.5f);
			}
		}
		rest.clear();
		for (uint l = 0; l < open.size(); ++l)
		{
			const CGridLine &line = open[l].Line;
			const float high = (GridGap + GridJoinGap) / line.Normal.z;
			// the shape of a floor may lie as far from its collision mesh as that from the floor
			const float low = floor && line.Ground == GridFloor ? -GridFloorGap : -GridJoinGap;
			// most lines lie beside, over or under all of the faces
			if (line.V1.x < lowest.x - GridJoinDist || line.V0.x > highest.x + GridJoinDist
				|| line.V1.y < lowest.y - GridJoinDist || line.V0.y > highest.y + GridJoinDist
				|| lowest.z - std::max(line.V0.z, line.V1.z) > high + FaceSearchMargin
				|| highest.z - std::min(line.V0.z, line.V1.z) < low - FaceSearchMargin)
			{
				rest.push_back(open[l]);
				continue;
			}
			// an object put to the grid has its edges on the lines
			if (!compared)
				_Grid.cutFaces(place, faces, GridFloor, GridJoinDist, covers);
			compared = true;
			open[l].getOverlaps(covers, low, high, overlaps);
			open[l].addRest(overlaps, rest);
		}
		cell.Covered = cell.Covered || !covers.empty();
		open.swap(rest);
	}
	for (uint i = 0; cell.Covered && i < open.size(); ++i)
		cell.Open.push_back(open[i].Line);
}

void CWorldBuilder::updateGrid()
{
	if (!showsGrid())
	{
		// switched on again it starts where one looks then
		_HasGridMiddle = false;
		return;
	}
	H_AUTO(RZ_Client_World_Builder_Update_Grid)
	const TTicks start = CTime::getPerformanceTime();
	if (!updateGridMiddle())
		return;

	_Grid.setStep(_MoveStep);
	const float size = _Grid.cellSize();
	_Grid.setMiddle(TGridPlace((sint32)floorf(_GridMiddle.x / size), (sint32)floorf(_GridMiddle.y / size)));
	const CSurfaceState state = getSurfaceState();
	const bool changed = !(state == _GridState);
	_GridState = state;
	for (std::map<TGridPlace, CGridCell>::iterator it = _Grid.Cells.begin(); changed && it != _Grid.Cells.end(); ++it)
		it->second.Dirty = true;
	updateGridPacs();
	updateGridCovers();

	// first the lines that may show through an object now, the ones waiting the longest before the others
	do
	{
		std::map<TGridPlace, CGridCell>::iterator next = _Grid.Cells.end();
		for (std::map<TGridPlace, CGridCell>::iterator it = _Grid.Cells.begin(); it != _Grid.Cells.end(); ++it)
		{
			if (it->second.Uncovered && (next == _Grid.Cells.end() || it->second.Uncovered < next->second.Uncovered))
				next = it;
		}
		if (next == _Grid.Cells.end())
			break;
		coverGridCell(next->first, next->second);
	}
	while (CTime::ticksToSecond(CTime::getPerformanceTime() - start) < GridCutTime);

	// the cell with the middle in this frame, then at least one more: the one cut the longest ago, so none waits for
	// good while decor streams in frame after frame, and of those never cut the nearest
	CGridCell &middle = _Grid.Cells[_Grid.Middle];
	if (middle.Dirty)
		cutGridCell(_Grid.Middle, middle);
	do
	{
		TGridPlace place;
		CGridCell *next = NULL;
		float nearest = FLT_MAX;
		for (std::map<TGridPlace, CGridCell>::iterator it = _Grid.Cells.begin(); it != _Grid.Cells.end(); ++it)
		{
			if (!it->second.Dirty || (next && it->second.Cut > next->Cut))
				continue;
			const float dist = CVector2f((it->first.first + 0.5f) * size - _GridMiddle.x, (it->first.second + 0.5f) * size - _GridMiddle.y).sqrnorm();
			if (next && it->second.Cut == next->Cut && dist >= nearest)
				continue;
			place = it->first;
			next = &it->second;
			nearest = dist;
		}
		if (!next)
			break;
		cutGridCell(place, *next);
	}
	while (CTime::ticksToSecond(CTime::getPerformanceTime() - start) < GridCutTime);
}

/** Both quads of a line lie in its face, as wide on the screen as one across the view, and stand a little before it: no
  * depth bias holds for a face seen from its edge. Their vertices are relative to the eye (drawGrid).
  */
void CWorldBuilder::addGridQuads(const CGridLine &line, const CPlane &nearPlane, float pixel)
{
	const CMatrix &cam = MainCam.getMatrix();
	const CVector eye = cam.getPos();
	CVector ends[2] = { line.V0, line.V1 };
	if (!nearPlane.clipSegmentBack(ends[0], ends[1]))
		return;
	const CVector along = (ends[1] - ends[0]).normed();
	const CVector side = line.Normal ^ along;
	CVector places[2], halves[2];
	float strengths[2];
	for (uint e = 0; e < 2; ++e)
	{
		CVector view = eye - ends[e];
		const float depth = -(view * cam.getJ());
		const float dist = view.norm();
		view /= dist;
		const float facing = std::max(fabsf(line.Normal * view), GridMinFacing);
		const float across = sqrtf(std::max(0.f, 1.f - sqr(along * view)));
		places[e] = view * (std::min(GridGap / facing, std::min(std::max(GridMaxLift, GridMaxLiftPart * dist), dist / 2.f)) - dist);
		halves[e] = side * (pixel * depth / 2.f * std::min(across / facing, GridMaxWiden));
		// faded out with the horizontal distance from the center, so a raised pivot does not fade all of it, and where the
		// lines lie too close on the screen
		const float inside = 1.f - CVector2f(ends[e].x - _GridMiddle.x, ends[e].y - _GridMiddle.y).norm() / GridReach;
		const float apart = line.Spacing * facing / (pixel * depth * std::max(across, GridMinFacing) * GridMinPixels);
		strengths[e] = std::max(0.f, std::min(1.f, inside / GridFadePart)) * std::max(0.f, std::min(1.f, apart - 1.f));
	}
	if (strengths[0] == 0.f && strengths[1] == 0.f)
		return;
	for (uint pass = 0; pass < sizeofarray(_GridQuads); ++pass)
	{
		const float pixels = pass ? GridLinePixels : GridEdgePixels;
		const uint8 grey = pass ? 255 : 0;
		const float alpha = (line.Spacing > _Grid.Step ? GridMajorAlpha : GridMinorAlpha) * (pass ? 1.f : GridEdgeShade);
		CQuadColorUV quad;
		quad.V0 = places[0] - halves[0] * pixels;
		quad.V1 = places[1] - halves[1] * pixels;
		quad.V2 = places[1] + halves[1] * pixels;
		quad.V3 = places[0] + halves[0] * pixels;
		// the material has no texture, but the batch copies the UVs too
		quad.Uv0 = quad.Uv1 = quad.Uv2 = quad.Uv3 = CUV(0.f, 0.f);
		quad.Color0 = quad.Color3 = CRGBA(grey, grey, grey, (uint8)(alpha * strengths[0]));
		quad.Color1 = quad.Color2 = CRGBA(grey, grey, grey, (uint8)(alpha * strengths[1]));
		_GridQuads[pass].push_back(quad);
	}
}

void CWorldBuilder::drawGrid()
{
	H_AUTO(RZ_Client_World_Builder_Grid)

	// the scene is drawn: the landscape is as one sees it now
	updateGridHeights();
	static std::vector<CPlane> pyramid;
	MainCam.buildCameraPyramid(pyramid, false);
	const float pixel = pixelFactor();
	for (uint pass = 0; pass < sizeofarray(_GridQuads); ++pass)
		_GridQuads[pass].clear();
	for (std::map<TGridPlace, CGridCell>::const_iterator it = _Grid.Cells.begin(); it != _Grid.Cells.end(); ++it)
	{
		const CGridCell &cell = it->second;
		uint p = 0;
		while (p < pyramid.size() && cell.Bounds.clipBack(pyramid[p]))
			++p;
		if (p < pyramid.size())
			continue;
		const std::vector<CGridLine> &lines = cell.Covered ? cell.Open : cell.Lines;
		for (uint l = 0; l < lines.size(); ++l)
			addGridQuads(lines[l], pyramid[NL3D_CLIP_PLANE_NEAR], pixel);
	}
	// Drawn from the eye: at world positions the driver's float matrices round the depth of a vertex by more than the
	// lines stand before their faces, and parts of them vanish.
	const CMatrix view = Driver->getViewMatrix();
	CMatrix turn = view;
	turn.setPos(CVector::Null);
	Driver->setViewMatrix(turn);
	// the dark edges first, all of them, so no edge covers a crossing line
	for (uint pass = 0; pass < sizeofarray(_GridQuads); ++pass)
	{
		const std::vector<CQuadColorUV> &quads = _GridQuads[pass];
		for (uint first = 0; first < quads.size(); first += GridMaxQuads)
			Driver->drawQuads(&quads[first], std::min(GridMaxQuads, (uint)quads.size() - first), _GridMat);
	}
	Driver->setViewMatrix(view);
}

void CWorldBuilder::update()
{
	// read by the next frame's camera update, which runs before this one (main_loop.cpp): it drops the notches of the
	// loading frames and of the first frame shown after them
	_LoadingFrames = FirstFrame || SkipFrame > 0;
	// a continent left for an indoor one keeps its igs (hibernated); decor hidden or previewed there while the builder
	// closed, layers shown again and previews Clear could not reach are taken back once it is back
	if (ContinentMngr.cur() != _LastContinent)
	{
		_LastContinent = ContinentMngr.cur();
		// its igs may be kept ones, which come back without instanceGroupAdded
		++_IGRevision;
		// before the previews are taken back below
		std::map<CContinent *, std::set<std::string> >::iterator layers = _ShownDecorLayers.find(_LastContinent);
		if (layers != _ShownDecorLayers.end())
		{
			std::vector<CDecorIG> igs;
			getDecorIGs(igs);
			for (uint i = 0; i < igs.size(); ++i)
			{
				if (layers->second.count(igs[i].Name))
					updateDecorLayer(igs[i]);
			}
			_ShownDecorLayers.erase(layers);
		}
		std::map<std::string, TDecorChanges>::iterator cleared = _ClearedDecorChanges.find(currentContinent());
		if (cleared != _ClearedDecorChanges.end())
		{
			applyDecorPreviews(false, cleared->second);
			_ClearedDecorChanges.erase(cleared);
		}
		// the hidden decor of a character a far TP left (switchCharacter), shown without the new character's changes
		std::map<std::string, THiddenObjects>::iterator hidden = _ClearedHiddenObjects.find(currentContinent());
		if (hidden != _ClearedHiddenObjects.end())
		{
			std::vector<CDecorIG> igs;
			getDecorIGs(igs);
			for (THiddenObjects::const_iterator it = hidden->second.begin(); it != hidden->second.end(); ++it)
				showHiddenDecor(igs, it->first, it->second);
			_ClearedHiddenObjects.erase(hidden);
		}
		// the kept igs of a continent come back without instanceGroupAdded, and a new character's list reached only the
		// continent of its USER_CHAR (characterEntered)
		if (_Active)
		{
			_IGAdded = true;
		}
		else
		{
			updateObjectVisibility(_ClosedHiddenObjects);
			// as close(): the game shows the decor as the patch has it
			previewContinentDecor(false);
		}
	}
	// a drag clearShapes cancelled, which may run in the middle of a continent switch, counts for the notice
	if (_DragLost)
	{
		_DragLost = false;
		callWorldBuilderLua("onDragLost");
	}
	// a player builds where they stand: a teleport closes the window, also on the same continent; a player's session
	// ends (onTeleportClose), a team account's group in edit waits for Ark's next load of it, which checks the place
	// again. Accounts that edit any island stay.
	if (_Teleported)
	{
		_Teleported = false;
		// a far TP's events are pumped before this update (farTPJoined)
		_TeleportWheelDrop = false;
		readSceneEditor();
		if (isPlayer() && !_CatalogAnyIsland)
		{
			if (!_EditGroupName.empty())
			{
				_TeleportHold = _GroupTables[_EditGroupName];
				// Ark's next load of the group decides them, where Keep mine finds its shapes again
				waitConflicts(_EditGroupName);
			}
			// the change of a drag counts for the notice
			if (_Active)
				stopDrag();
			// a player's also while closed: only Ark's next start opens the window again, at the place Ark checks
			if (_Active || !isAllowed())
				callWorldBuilderLua("onTeleportClose");
			if (_Active)
				close();
			// the history was made at the old place
			clearHistory();
		}
		else if (_Active)
		{
			if (_Drag == BrushDrag)
				dropStroke();
			// a place left behind may have taken the shapes of shown groups only, which no read sees as a change
			// (clearShapes): the scene panel offers their reload
			onChange();
		}
	}
	// Ark's pages load also while the builder is closed (CGroupHTML is a clock target), and the requests waiting behind
	// one go on from its end, so a Remove's question gets its form also then
	updateArkPage(_ArkPage, _ArkBrowsing, "HtmlId");
	updateArkPage(_RefreshPage, _RefreshBrowsing, "RefreshId");
	updateArkPage(_RequestPage, _RequestBrowsing, "RequestId");

	if (!_Active)
	{
		// stale tables are dropped as soon as they are gone, also while closed; the hold ends with the read of open()
		if (!_StaleGroupTables.empty())
			readSceneEditor();
		return;
	}

	// death ends the builder, and a player's session as a teleport does: the respawn may leave them in place, where
	// nothing but Ark's start opens the window again
	if (UserControls.mode() == CUserControls::DeathMode)
	{
		if (!isAllowed())
		{
			stopDrag();
			callWorldBuilderLua("onTeleportClose");
		}
		close();
		return;
	}
	applyFreeCamera();
	if (_FocusDue)
	{
		_FocusDue = false;
		_FocusFrom = View.viewPos();
		_FocusTime = 0.f;
		_Focusing = true;
	}
	if (_EyeAtViewPos)
		dropGameWheel();

	// the SceneEditor tables change from Lua and Ark at any time; while editing they are read once a frame
	if (readSceneEditor())
		onChange();
	// Ark's window scene is no longer the scene shown (Leave scene, another scene's start)
	if (!allows(OpenBuilder))
	{
		close();
		return;
	}
	if (_Drag == BrushDrag)
	{
		if (canStroke())
			sampleStroke();
		else
			dropStroke();
	}
	// a drag holds the mouse (R2::CTool::captureMouse) and stopDrag leaves the click owned
	if (!canEdit() && _Drag != CameraDrag)
	{
		stopDrag();
		_OwnsClick = false;
	}
	// a held key whose release went to an edit box or a loading screen, or a question opened over it
	if (_DragKey != KeyCount && (isKeyboardTaken() || !Driver->AsyncListener.isKeyDown(_DragKey)))
		stopDrag();
	if (_RefreshDue && GetMouseButtonsState() == noButton)
		onChange();
	// the palette disarms too, so it shows no shape armed; a ReloadAsked hold keeps the placement, placeShape refuses
	// the click until the reply came
	if (_Placing && (!allows(PlaceFromPalette) || sceneEditorHolds("PendingSave") || _EditGroupGone))
		cancelPlacing();
	updateStreamedIGs();
	if (_Placing)
		updateGhost();
	updateDisplayIGs();
	updateGrid();
}

void CWorldBuilder::updateArkPage(CRefPtr<CGroupHTML> &page, bool &browsing, const char *idKey)
{
	// a request out on a page an interface reload freed ended with it: the end below lets the next one go
	findArkPage(page, idKey);
	if (!page)
		return;
	if (browsing && !page->isBrowsing())
		callWorldBuilderLua("onPageEnd", page->getId());
	// after the call, which may send the next request
	browsing = page && page->isBrowsing();
}

// Only decor is found through the igs, which are listed with their names: scene shapes and pivots draw without. A removed
// one draws its box, and the grid leaves out what the selection, a drag and the changes have moved (updateGridCovers). The
// igs are looked up again only when the decor names or the igs changed, not every frame (getDecorIGs walks the village
// igs for a village object).
void CWorldBuilder::updateDisplayIGs()
{
	const TDecorChanges *changes = findContinentDecorChanges();
	std::vector<CObjectId> list;
	const std::vector<CObjectId> *objects[2] = { &withMembers(_Selection, list), &_DragFollowers };
	static std::vector<const std::string *> names;
	names.clear();
	for (uint s = 0; s < sizeofarray(objects); ++s)
	{
		for (uint i = 0; i < objects[s]->size(); ++i)
		{
			if ((*objects[s])[i].Type == Decor)
				names.push_back(&(*objects[s])[i].Group);
		}
	}
	if (changes)
	{
		for (TDecorChanges::const_iterator it = changes->begin(); it != changes->end(); ++it)
		{
			if (!it->second.Unmatched)
				names.push_back(&it->first.Group);
		}
	}
	bool same = _DisplayIGRevision == _IGRevision && names.size() == _DisplayIGNames.size();
	for (uint i = 0; same && i < names.size(); ++i)
		same = *names[i] == _DisplayIGNames[i];
	if (same)
		return;
	_DisplayIGNames.clear();
	for (uint i = 0; i < names.size(); ++i)
		_DisplayIGNames.push_back(*names[i]);
	_DisplayIGs.clear();
	if (!_DisplayIGNames.empty())
	{
		getDecorIGs(_DisplayIGs);
		for (uint i = 0; i < _DisplayIGs.size(); )
		{
			if (std::find(_DisplayIGNames.begin(), _DisplayIGNames.end(), _DisplayIGs[i].Name) == _DisplayIGNames.end())
				_DisplayIGs.erase(_DisplayIGs.begin() + i);
			else
				++i;
		}
	}
	_DisplayIGRevision = _IGRevision;
}

void CWorldBuilder::display()
{
	if (!_Active)
		return;
	H_AUTO(RZ_Client_World_Builder_Display)

	// under the boxes, which it would cover blended
	if (showsGrid() && _HasGridMiddle)
		drawGrid();
	if (_Placing && _BrushOn && _Brush.getWidth() > 0.f && _StrokeSample.OnGround && !_StrokeAway && !R2::CTool::isMouseOnUI())
		drawBrushCircle();
	CObjectRef viewed;
	CMatrix viewedBox;
	if (getViewed(viewed) && getWorldBox(viewed, viewedBox))
		drawBox(viewedBox, CRGBA::White);
	// with nothing selected, no decor change and no box selection there is nothing else to draw
	const TDecorChanges *changes = findContinentDecorChanges();
	if (_Selection.empty() && !changes && _Drag != BoxSelect && !_CollisionsShown)
		return;

	const std::vector<CDecorIG> &igs = _DisplayIGs;
	CMatrix gizmo;
	float size;
	bool hasGizmo = _GizmoMode != Select && getDragGizmo(igs, gizmo, size);

	for (uint i = 0; i < _Selection.size(); ++i)
	{
		CTransform pivot;
		if (_Selection[i].Type == Pivot && getTransform(_Selection[i], pivot))
			drawMarker(pivot.Pos, CRGBA::Magenta);
	}
	std::vector<CObjectId> list;
	const std::vector<CObjectId> &objects = withMembers(_Selection, list);
	for (uint i = 0; i < objects.size(); ++i)
	{
		CMatrix box;
		if (isHidden(objects[i]) || !getWorldBox(resolve(igs, objects[i]), box))
			continue;
		CRGBA color = objects[i].Type == SceneShape ? CRGBA::Green : CRGBA::Cyan;
		if (isDecorRemoved(objects[i]))
			color = CRGBA::Red;
		drawBox(box, color);
	}
	if (_CollisionsShown)
		drawCollisions(objects);
	// the boxes where PACS has them, the gizmo's one in yellow; an off one is at x = 0
	if (_CollisionMode)
	{
		bool last = true;
		for (sint i = (sint)objects.size() - 1; i >= 0; --i)
		{
			CTransform t;
			CCollision collision;
			CMatrix box;
			if (isCollisionTarget(objects[i], true, t, collision))
			{
				getCollisionBox((uint32)getShapeIdx(objects[i]), collision, box);
				drawBox(box, last ? CRGBA::Yellow : OtherCollisionColor);
				last = false;
			}
		}
	}
	// removed decor stays visible as a box, so it can be selected and restored
	if (changes)
	{
		for (TDecorChanges::const_iterator it = changes->begin(); it != changes->end(); ++it)
		{
			CMatrix box;
			if (it->second.Removed && !it->second.Unmatched && !isSelected(it->first) && !isHidden(it->first) && getWorldBox(resolve(igs, it->first), box))
				drawBox(box, RemovedDecorColor);
		}
	}

	if (hasGizmo)
	{
		sint32 x, y;
		R2::CTool::getMousePos(x, y);
		drawGizmo(gizmo, size, _Drag == NoDrag && !_Placing && !R2::CTool::isMouseOnUI() ? pickGizmoAxis(gizmo, size, x, y) : -1);
	}

	// the pair the vertex snap would join, yellow once joined
	if (_Drag == GizmoDrag && _VertexPair)
	{
		drawMarker(_PairFrom, _VertexJoined ? CRGBA::Yellow : CRGBA::White);
		drawMarker(_PairTo, _VertexJoined ? CRGBA::Yellow : CRGBA::White);
	}

	if (_Drag == BoxSelect)
	{
		sint32 x, y;
		R2::CTool::getMousePos(x, y);
		uint32 w, h;
		R2::CTool::getScreenSize(w, h);
		Driver->setMatrixMode2D11();
		float x0 = (float)_DragStartX / w, y0 = (float)_DragStartY / h;
		float x1 = (float)x / w, y1 = (float)y / h;
		Driver->drawLine(x0, y0, x1, y0, CRGBA::White);
		Driver->drawLine(x1, y0, x1, y1, CRGBA::White);
		Driver->drawLine(x1, y1, x0, y1, CRGBA::White);
		Driver->drawLine(x0, y1, x0, y0, CRGBA::White);
		Driver->setMatrixMode3D(MainCam);
	}
}

// ***************************************************************************
// action handlers and command
// ***************************************************************************

// params: "open" or "close" for Ark's scene start and end (SceneEditor:openWindow / closeWindow), none toggles
class CAHWorldBuilder : public IActionHandler
{
	virtual void execute(CCtrlBase * /* pCaller */, const std::string &params)
	{
		if (params == "open")
			WorldBuilder.open();
		else if (params == "close")
			WorldBuilder.close();
		else
			WorldBuilder.toggle();
	}
};
REGISTER_ACTION_HANDLER(CAHWorldBuilder, "world_builder");

class CAHWorldBuilderGizmo : public IActionHandler
{
	virtual void execute(CCtrlBase * /* pCaller */, const std::string &params)
	{
		if (!WorldBuilder.isActive() || !CWorldBuilder::canEdit())
			return;
		std::string mode = getParam(params, "mode");
		if (mode == "move") WorldBuilder.setGizmoMode(CWorldBuilder::Move);
		else if (mode == "rotate") WorldBuilder.setGizmoMode(CWorldBuilder::Rotate);
		else if (mode == "scale") WorldBuilder.setGizmoMode(CWorldBuilder::Scale);
		else if (mode == "select") WorldBuilder.setGizmoMode(CWorldBuilder::Select);
		std::string space = getParam(params, "space");
		if (!space.empty())
			WorldBuilder.setLocalSpace(space == "local");
		std::string pivot = getParam(params, "pivot");
		if (pivot == "last") WorldBuilder.setPivotMode(CWorldBuilder::PivotLast);
		else if (pivot == "center") WorldBuilder.setPivotMode(CWorldBuilder::PivotCenter);
		else if (pivot == "custom") WorldBuilder.setPivotMode(CWorldBuilder::PivotCustom);
		if (getParam(params, "collision") == "toggle")
			WorldBuilder.toggleCollisionMode();
	}
};
REGISTER_ACTION_HANDLER(CAHWorldBuilderGizmo, "world_builder_gizmo");

class CAHWorldBuilderEdit : public IActionHandler
{
	virtual void execute(CCtrlBase * /* pCaller */, const std::string &params)
	{
		// the other edits act on the selection, which holds only what its object may be edited by (allowsEdit)
		bool allowed = CWorldBuilder::canChange();
		if (params == "move_character") allowed = CWorldBuilder::allows(CWorldBuilder::MoveCharacter);
		else if (params == "export" || params == "clear_decor") allowed = CWorldBuilder::allows(CWorldBuilder::ExportDecor);
		else if (params == "edit_decor") allowed = CWorldBuilder::allows(CWorldBuilder::EditDecor);
		// the custom pivot is the builder's own, which no save or reply changes
		else if (params == "set_pivot" || params == "move_pivot") allowed = CWorldBuilder::canEdit();
		else if (params == "focus" || params == "hide" || params == "show_all" || params == "select_layer" || params == "camera") allowed = true;
		if (!WorldBuilder.isActive() || !allowed)
			return;
		// a box keeps the keyboard over a button or menu click: its row goes in first, as its own step (as close())
		callWorldBuilderLua("applyTyping");
		WorldBuilder.readSceneBeforeAction();
		if (params == "undo") WorldBuilder.undo();
		else if (params == "redo") WorldBuilder.redo();
		else if (params == "delete") WorldBuilder.deleteSelection();
		else if (params == "drop") WorldBuilder.dropSelectionToGround();
		else if (params == "bring") WorldBuilder.bringSelection();
		else if (params == "reset") WorldBuilder.resetSelection("all");
		else if (params.find("reset_") == 0) WorldBuilder.resetSelection(params.substr(6));
		else if (params == "collision_to_shape") WorldBuilder.collisionToShape(false);
		else if (params == "collision_fit") WorldBuilder.collisionToShape(true);
		else if (params == "collision_toggle") WorldBuilder.toggleCollision();
		else if (params == "parent") WorldBuilder.parentSelection();
		else if (params == "unparent") WorldBuilder.unparentSelection();
		else if (params == "set_pivot") WorldBuilder.setPivotHere();
		else if (params == "move_pivot") WorldBuilder.toggleMovePivot();
		else if (params == "select_layer") WorldBuilder.selectMenuLayer();
		else if (params == "focus") WorldBuilder.focusSelection();
		else if (params == "hide") WorldBuilder.hideSelection();
		else if (params == "show_all") WorldBuilder.showAll();
		else if (params == "camera") WorldBuilder.readFreeCamera();
		else if (params == "move_character") WorldBuilder.moveCharacterHere();
		else if (params == "edit_decor") WorldBuilder.editDecorChanged();
		else if (params == "clear_decor") WorldBuilder.clearDecorChanges();
		else if (params == "export") WorldBuilder.exportDecorChanges();
	}
};
REGISTER_ACTION_HANDLER(CAHWorldBuilderEdit, "world_builder_edit");

// In every build (no FINAL_VERSION block): open() tests the privilege like the other entry points.
NLMISC_COMMAND(builder, "Open or close the world builder (the team; players open it from their Ark scene)", "")
{
	if (!args.empty())
		return false;
	WorldBuilder.toggle();
	return true;
}
