/**
 * \file water_reflection_manager.cpp
 * \brief CWaterReflectionManager
 * \date 2026-07-03
 * \author Jan Boon (Kaetemi)
 * CWaterReflectionManager
 */

// NeL - MMORPG Framework <https://wiki.ryzom.dev/>
// Copyright (C) 2026  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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

#include "std3d.h"
#include "nel/3d/water_reflection_manager.h"

#include "nel/misc/algo.h"
#include "nel/misc/common.h"
#include "nel/misc/hierarchical_timer.h"
#include "nel/misc/path.h"
#include "nel/misc/plane.h"
#include "nel/misc/time_nl.h"

#include "nel/3d/camera.h"
#include "nel/3d/clip_trav.h"
#include "nel/3d/cluster.h"
#include "nel/3d/driver.h"
#include "nel/3d/scene.h"
#include "nel/3d/scissor.h"
#include "nel/3d/texture_offscreen.h"
#include "nel/3d/u_scene.h"
#include "nel/3d/water_model.h"
#include "nel/3d/viewport.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>

using namespace NLMISC;

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

namespace NL3D {

uint CWaterReflectionManager::_AnyReflectionRenderCount = 0;

// World-space bias of the clip plane below the water surface: keeps a thin
// band of underwater geometry in the reflection so that perturbed UVs near
// the waterline don't sample the clip void (halo artifacts).
static const float WATER_REFLECTION_CLIP_BIAS = 0.5f;
// World-space clip bias below the surface for the FAR landscape passes: at
// the horizon the thin static band still leaves a void bleed where perturbed
// lookups cross the waterline; deeper terrain fills it (see selectClipBias)
static const float WATER_REFLECTION_FAR_CLIP_BIAS = 2.5f;
// Reflection UV wobble of the water shaders: the pixel shaders add the
// bump map's normalized gradient directly to the reflection UV
// (b1 = factor * (2 * sample - 1), factor = CTextureBump normalization
// factor). A tile must keep enough margin beyond the water AABB that this
// perturbation still samples inside the tile. The common Tryker water bump
// (WaterBump) normalizes to 12/127 ~= 0.0945; the rarer maps go up to ~0.16.
// Pathological maps (marsh) normalize near 1.0 from rare wrapped-gradient
// spikes; cap the margin there so one outlier map cannot force full-screen
// tiles. The margin is enforced in active tile pixels (see
// computePassTileSize) with one extra texel for filtering, so it is exact
// for the atlas UV the shader samples rather than an arbitrary screen
// fraction that pow2/snap rounding would erode.
static const float WATER_REFLECTION_MAX_WOBBLE = 0.16f;
static const float WATER_REFLECTION_WOBBLE_TEXELS = 1.f;
// Extra screen-space margin (reuse guard) planned around the water in
// reflection tiles so cached reflections can be reused while the view moves
// and the water still keeps WATER_REFLECTION_MAX_WOBBLE inside the tile. It
// is derived from the reuse motion gate below and applied only when
// reflection reuse can run (see usesReuseGuardMargins); other drivers/modes
// and NLVK_NO_WATER_REFLECTION_REUSE plan by their wobble margin alone.
// The guard is part of the tile's sub-frustum, not padding between tiles.
// RT dimension snap in pixels, avoids active-region churn
static const uint WATER_REFLECTION_SNAP = 32;
// Minimum height of the camera above the plane for a reflection
static const float WATER_REFLECTION_MIN_CAM_HEIGHT = 0.05f;
// Hysteresis: a challenger plane must beat an incumbent by this factor
static const float WATER_REFLECTION_HYSTERESIS = 1.25f;
// Reflections are reused across frames while their water reprojects within
// this fraction of the viewport height between the cached and current
// reflected cameras, and for at most this long (milliseconds) so animated
// content is refreshed at least a few times a second. Walking moves the near
// water by tens of pixels per frame, so the motion gate catches cuts,
// teleports and fast turns while the staleness cap bounds ordinary walking
// lag (which the water waves hide). The reuse is a CPU optimization for the
// Vulkan renderer's repeated reflection scene traversal.
static const float WATER_REFLECTION_REUSE_MAX_MOTION = 0.12f;
static const uint WATER_REFLECTION_REUSE_MAX_MS = 150;
// The frame of no plan (frame ids count up from 0)
static const uint64 WATER_REFLECTION_NO_PLAN = std::numeric_limits<uint64>::max();
// Packed tiles are NOT padded apart, deliberately: each tile's outermost
// pixels are already its wobble margin (the atlas-UV margin is solved in
// active tile pixels in computePassTileSize), so bump-perturbed UVs only
// reach the tile edge when they exceed the design margin — and then they
// sample the neighbor tile's own margin edge, which is as benign as cleared
// padding would be. Any padding, however small, breaks the exact fits of
// power-of-two tile sizes inside power-of-two allocations (128+128 = 256)
// and wastes close to half of the texture.

// Round down to a power of two (bounds RT memory on large screens; deliberate)
static uint pow2Down(uint v)
{
	uint p = 1;
	while (p * 2 <= v) p *= 2;
	return p;
}

static uint snapUp(uint v, uint snap)
{
	return ((v + snap - 1) / snap) * snap;
}

// The window size the reflection render targets are sized from
static void getPassWindowSize(IDriver *drv, uint32 &winW, uint32 &winH)
{
	drv->getWindowSize(winW, winH);
	if (winW == 0 || winH == 0)
	{
		winW = 128;
		winH = 128;
	}
}

// Mirror a main camera matrix across the horizontal water plane. The
// reflected camera basis is mirrored in z and I is negated afterwards to
// restore right-handedness, as the reflection UV projection expects.
static void mirrorWaterCamera(const NLMISC::CMatrix &camWorld, float planeZ, NLMISC::CMatrix &reflCamWorld)
{
	NLMISC::CVector I = camWorld.getI(), J = camWorld.getJ(), K = camWorld.getK(), P = camWorld.getPos();
	NLMISC::CVector Im(-I.x, -I.y, I.z);
	NLMISC::CVector Jm(J.x, J.y, -J.z);
	NLMISC::CVector Km(K.x, K.y, -K.z);
	NLMISC::CVector Pm(P.x, P.y, 2.f * planeZ - P.z);
	reflCamWorld.identity();
	reflCamWorld.setRot(Im, Jm, Km);
	reflCamWorld.setPos(Pm);
}

// Sample the cached reflection as a function of view direction: keep the
// cached reflected camera orientation (the cached tile's axes) and put its
// origin at the current mirrored camera position. Distant reflected content
// then keeps the correct direction while the camera moves between refreshes.
static void reaimReflectionView(const NLMISC::CMatrix &cachedView, const NLMISC::CVector &newCameraPos,
	NLMISC::CMatrix &samplingView)
{
	samplingView = cachedView;
	samplingView.setPos(-samplingView.mulVector(newCameraPos));
}

// Project a world point through a reflected camera view matrix and frustum,
// returning screen [0,1] coordinates. False when the point is behind the
// camera (the conservative answer for reuse checks).
static bool projectWaterPoint(const NLMISC::CMatrix &viewMatrix, const CFrustum &frustum,
	const NLMISC::CVector &worldPoint, NLMISC::CVector &screen)
{
	if (!frustum.Perspective)
		return false;
	NLMISC::CVector q = viewMatrix * worldPoint;
	if (q.y <= 1e-3f)
		return false;
	screen = frustum.project(q);
	return true;
}

// The reflected render target was reused for this long only a little while:
// the reflection is a static-ish image and the water line can stand small
// parallax errors, but not unbounded drift.
static bool waterReflectionReuseEnabled()
{
	static const bool enabled = getenv("NLVK_NO_WATER_REFLECTION_REUSE") == nullptr;
	return enabled;
}

// Whether the plan's tiles should carry the extra reuse guard margin. Reuse
// only runs on Vulkan in fixed-size single-view mode, without forced
// reflections and when NLVK_NO_WATER_REFLECTION_REUSE is unset; other
// drivers/modes always render fresh and must not pay for a cache they
// cannot use.
bool CWaterReflectionManager::usesReuseGuardMargins(IDriver *drv) const
{
	if (!waterReflectionReuseEnabled() || !m_PassesFixedSize || _ForceReflections)
		return false;
	if (!drv)
		return false;
	const char *driverInfo = drv->getDriverInformation();
	if (!driverInfo || strcmp(driverInfo, "Vulkan") != 0)
		return false;
	// Reuse is single-view only (canReuseReflections requires exactly one;
	// <=1 lets the first frame of a single view plan with the same guard
	// layout it will reuse on the next frame).
	return _Views.size() <= 1 && m_LastFrameViews <= 1;
}

// Screen-fraction reuse guard matching the reuse motion gate: the gate
// allows WATER_REFLECTION_REUSE_MAX_MOTION of the viewport height in pixels
// on both axes, which is this fraction of the viewport width horizontally
// and of its height vertically.
void CWaterReflectionManager::computeReuseGuardMargins(const CViewport &viewport, uint32 winW, uint32 winH,
    float &guardH, float &guardV) const
{
	guardH = 0.f;
	guardV = 0.f;
	if (!m_PlanReuseGuard)
		return;
	const float vpPixW = (float)winW * viewport.getWidth();
	const float vpPixH = (float)winH * viewport.getHeight();
	if (vpPixW <= 0.f || vpPixH <= 0.f)
		return;
	guardV = WATER_REFLECTION_REUSE_MAX_MOTION;
	guardH = guardV * vpPixH / vpPixW;
}

// ***************************************************************************
// clang-format off
CWaterReflectionManager::CWaterReflectionManager()
	: _Scene(nullptr)
	, _MaxReflections(-1)
	, _MaxTextures(-1)
	, _ForceReflections(false)
	, _Enabled(true)
	, m_EnvMapFallback(false)
	, _ReflectionShapesVersion(0)
	, _HalfRes(true)
	, _Pow2(true)
	, _FixedSize(true)
	, _InReflectionRender(false)
	, _CollectionArmed(false)
	, _HadReflections(false)
	, _CurrentPassPlaneZ(0.f)
	, _CurrentView(0)
	, m_PlanFrameId(WATER_REFLECTION_NO_PLAN)
	, m_PlanStale(false)
	, m_PlanRevision(0)
	, m_NeedsSceneWaterEnvMap(false)
	, m_FrameViews(0)
	, m_LastFrameViews(0)
	, m_NumRootPyramids(0)
	, m_CacheValid(false)
	, m_CacheTime(0)
	, m_CacheRevision(0)
	, m_CacheReuseGuard(false)
	, m_CacheTileSlots(0)
	, m_CacheTileAllocW(0)
	, m_CacheTileAllocH(0)
	, m_PassesFixedSize(true)
	, m_PlanReuseGuard(false)
	, m_PlanGuardH(0.f)
	, m_PlanGuardV(0.f)
	, m_TileSlots(0)
	, m_TileAllocW(0)
	, m_TileAllocH(0)
	, _ReflCamera(nullptr)
	, _SaveCam(nullptr)
// clang-format on
{
}

// ***************************************************************************
CWaterReflectionManager::~CWaterReflectionManager()
{
	release();
}

// ***************************************************************************
void CWaterReflectionManager::release()
{
	nlassert(!_InReflectionRender);
	_Views.clear();
	_Collected.clear();
	_PrevAdmitted.clear();
	_Passes.clear();
	_SaveRenderTarget = nullptr;
	_SaveCam = nullptr;
	_CollectionArmed = false;
	_HadReflections = false;
	_CurrentView = 0;
	m_PlanFrameId = WATER_REFLECTION_NO_PLAN;
	m_PlanRevision = 0;
	m_NeedsSceneWaterEnvMap = false;
	m_FrameViews = 0;
	m_LastFrameViews = 0;
	m_CacheValid = false;
	m_CacheTime = 0;
	m_CacheRevision = 0;
	m_CacheReuseGuard = false;
	m_CacheTileSlots = 0;
	m_CacheTileAllocW = 0;
	m_CacheTileAllocH = 0;
	m_CachePlanKeys.clear();
	m_CachePlanTiles.clear();
	if (_ReflCamera)
	{
		if (_Scene)
			_Scene->deleteModel(_ReflCamera);
		_ReflCamera = nullptr;
	}
}

// ***************************************************************************
void CWaterReflectionManager::setEnabled(bool enabled)
{
	if (enabled == _Enabled) return;
	_Enabled = enabled;
	m_PlanStale = true;
	if (!enabled)
	{
		nlassert(!_InReflectionRender);
		// Back to the legacy look: drop the published reflections and the
		// render targets, and let the shared water vertex buffer lose the
		// reflection channel. The reflection camera stays for re-enabling.
		for (uint i = 0; i < _Views.size(); ++i)
		{
			_Views[i].Active.clear();
			_Views[i].Slots.clear();
		}
		m_CacheValid = false;
		// the shared water material still holds the last reflection drawn
		CWaterModel::releasePlanarReflectionTexture();
		_Collected.clear();
		_PrevAdmitted.clear();
		_HadReflections = false;
	}
}

// ***************************************************************************
void CWaterReflectionManager::setReflectionShapes(const std::vector<std::string> &shapeNames)
{
	_ReflectionShapes.clear();
	_ReflectionShapes.reserve(shapeNames.size());
	for (uint i = 0; i < shapeNames.size(); ++i)
	{
		if (!shapeNames[i].empty())
			_ReflectionShapes.push_back(toLowerAscii(shapeNames[i]));
	}
	++_ReflectionShapesVersion;
	m_PlanStale = true;
}

// ***************************************************************************
bool CWaterReflectionManager::isReflectionShape(const std::string &shapeName) const
{
	if (_ReflectionShapes.empty()) return false;
	// the shape bank names shapes by lower case file name; strip a path anyway
	const std::string name = toLowerAscii(CFile::getFilename(shapeName));
	for (uint i = 0; i < _ReflectionShapes.size(); ++i)
	{
		if (testWildCard(name, _ReflectionShapes[i]))
			return true;
	}
	return false;
}

// ***************************************************************************
CCamera *CWaterReflectionManager::getReflCamera()
{
	if (!_ReflCamera)
	{
		_ReflCamera = static_cast<CCamera *>(_Scene->createModel(CameraId));
		_ReflCamera->setTransformMode(ITransformable::DirectMatrix);
	}
	return _ReflCamera;
}

// ***************************************************************************
void CWaterReflectionManager::reportVisibleSurface(float planeZ, float screenArea,
	const CVector2f &screenMin, const CVector2f &screenMax, bool shapeAllows,
	const std::vector<CVector2f> *worldPoints, float reflectionWobble)
{
	if (!wantsSurfaceReports()) return; // stats only from the main render, when the app renders reflections
	mergeSurface(_Collected, planeZ, screenArea, screenMin, screenMax, shapeAllows, reflectionWobble, worldPoints);
}

// ***************************************************************************
void CWaterReflectionManager::mergeSurface(std::vector<CPlaneStats> &planes, float planeZ, float screenArea,
	const CVector2f &screenMin, const CVector2f &screenMax, bool shapeAllows,
	float reflectionWobble, const std::vector<CVector2f> *worldPoints)
{
	if (screenArea <= 0.f) return;

	const float wobble = std::min(std::max(reflectionWobble, 0.f), WATER_REFLECTION_MAX_WOBBLE);
	const bool hasWorld = worldPoints != nullptr && !worldPoints->empty();
	sint32 key = planeKey(planeZ);
	CPlaneStats *collected = findPlane(planes, key);
	if (!collected)
	{
		CPlaneStats st;
		st.Key = key;
		st.PlaneZ = planeZ;
		st.Area = screenArea;
		st.Min = screenMin;
		st.Max = screenMax;
		if (hasWorld)
			st.WorldPoints = *worldPoints;
		st.HasWorldPoints = hasWorld;
		st.Allowed = shapeAllows;
		st.Wobble = wobble;
		planes.push_back(st);
	}
	else
	{
		CPlaneStats &st = *collected;
		st.Area += screenArea;
		st.Min.x = std::min(st.Min.x, screenMin.x);
		st.Min.y = std::min(st.Min.y, screenMin.y);
		st.Max.x = std::max(st.Max.x, screenMax.x);
		st.Max.y = std::max(st.Max.y, screenMax.y);
		if (st.HasWorldPoints && hasWorld)
		{
			st.WorldPoints.insert(st.WorldPoints.end(), worldPoints->begin(), worldPoints->end());
		}
		else
		{
			st.HasWorldPoints = false;
			st.WorldPoints.clear();
		}
		st.Allowed = st.Allowed || shapeAllows;
		st.Wobble = std::max(st.Wobble, wobble);
	}
}

// ***************************************************************************
CWaterReflectionManager::CPlaneStats *CWaterReflectionManager::findPlane(std::vector<CPlaneStats> &planes, sint32 key)
{
	for (uint i = 0; i < planes.size(); ++i)
	{
		if (planes[i].Key == key)
			return &planes[i];
	}
	return nullptr;
}

// ***************************************************************************
const CWaterReflectionManager::CActiveReflection *CWaterReflectionManager::getActiveReflection(float planeZ) const
{
	const CView *view = currentView();
	if (!view) return nullptr;
	const sint32 key = planeKey(planeZ);
	for (uint i = 0; i < view->Active.size(); ++i)
	{
		if (view->Active[i].Key == key)
			return &view->Active[i].Refl;
	}
	return nullptr;
}

// ***************************************************************************
const CWaterReflectionManager::CActiveReflection *CWaterReflectionManager::getActiveReflectionByIndex(uint index) const
{
	const CView *view = currentView();
	if (!view || index >= view->Active.size()) return nullptr;
	return &view->Active[index].Refl;
}


// ***************************************************************************
CWaterReflectionManager::CView &CWaterReflectionManager::ensureCurrentView()
{
	if (_CurrentView >= _Views.size())
		_Views.resize(_CurrentView + 1);
	return _Views[_CurrentView];
}

// ***************************************************************************
bool CWaterReflectionManager::canReuseReflections(IDriver *drv) const
{
	if (!waterReflectionReuseEnabled())
		return false;
	if (!drv || !m_CacheValid || _Passes.empty() || !m_PassesFixedSize || _ForceReflections)
		return false;
	const char *driverInfo = drv->getDriverInformation();
	if (!driverInfo || strcmp(driverInfo, "Vulkan") != 0)
		return false;
	// The reuse is global: with one atlas (MaxWaterReflectionTextures = 1) all
	// planes' tiles share the render targets, so refreshing one plane means
	// rendering every pass. A single view keeps the cached camera and the
	// atlas unambiguous; a view count change falls back to a fresh render.
	if (_Views.size() != 1 || m_LastFrameViews != 1)
		return false;
	const CView &view = _Views[0];
	if (view.Active.size() != _Passes.size() || m_CachePlanKeys.size() != _Passes.size()
		|| m_CachePlanTiles.size() != _Passes.size())
		return false;
	if (m_CacheRevision != m_PlanRevision)
		return false;
	if (m_CacheReuseGuard != m_PlanReuseGuard)
		return false;
	if (m_CacheTileSlots != m_TileSlots || m_CacheTileAllocW != m_TileAllocW || m_CacheTileAllocH != m_TileAllocH)
		return false;
	const TTime now = CTime::getLocalTime();
	const TTime elapsed = now - m_CacheTime;
	if (elapsed < 0 || (uint64)elapsed > WATER_REFLECTION_REUSE_MAX_MS)
		return false;
	const CCamera *cam = _Scene->getCam();
	if (!cam)
		return false;
	const CMatrix &camMatrix = cam->getMatrix();
	const CFrustum &camFrustum = cam->getFrustum();
	if (!camFrustum.Perspective)
		return false;
	uint32 winW = 0, winH = 0;
	getPassWindowSize(drv, winW, winH);
	const CViewport viewport = _Scene->getViewport();
	const float vpPixW = (float)winW * viewport.getWidth();
	const float vpPixH = (float)winH * viewport.getHeight();
	if (vpPixW <= 0.f || vpPixH <= 0.f)
		return false;
	const float maxMotionPx = WATER_REFLECTION_REUSE_MAX_MOTION * vpPixH;

	for (uint i = 0; i < _Passes.size(); ++i)
	{
		const CPassData &pass = _Passes[i];
		if (m_CachePlanKeys[i] != pass.Key)
			return false;
		const CTile &tile = pass.Tile;
		const CTile &cachedTile = m_CachePlanTiles[i];
		if (tile.Slot != cachedTile.Slot || tile.X != cachedTile.X || tile.Y != cachedTile.Y
			|| tile.W != cachedTile.W || tile.H != cachedTile.H)
			return false;
		if (tile.Slot >= view.Slots.size() || !pass.Stats.HasWorldPoints || pass.Stats.WorldPoints.empty())
			return false;
		const CSlot &slot = view.Slots[tile.Slot];
		if (!slot.Texture || slot.AllocW != m_TileAllocW || slot.AllocH != m_TileAllocH)
			return false;

		const CPublishedReflection *cached = nullptr;
		for (uint a = 0; a < view.Active.size(); ++a)
		{
			if (view.Active[a].Key == pass.Key)
			{
				cached = &view.Active[a];
				break;
			}
		}
		if (!cached || cached->Refl.Texture != slot.Texture)
			return false;
		if (cached->Tile.Slot != tile.Slot || cached->Tile.X != tile.X || cached->Tile.Y != tile.Y
			|| cached->Tile.W != tile.W || cached->Tile.H != tile.H)
			return false;
		if (fabsf(cached->Refl.PlaneZ - pass.Stats.PlaneZ) > 0.001f)
			return false;
		if (fabsf(cached->Refl.Wobble - pass.Stats.Wobble) > 1e-6f)
			return false;

		// New mirrored camera for this plane, and the cached reflected camera
		// (stored main camera + frustum mirrored again across the cached plane).
		CMatrix oldWorld, newWorld;
		mirrorWaterCamera(view.Camera, cached->Refl.PlaneZ, oldWorld);
		mirrorWaterCamera(camMatrix, pass.Stats.PlaneZ, newWorld);
		CMatrix oldView = oldWorld;
		CMatrix newView = newWorld;
		oldView.invert();
		newView.invert();
		const CFrustum &oldFrustum = view.Frustum;
		const CActiveReflection &refl = cached->Refl;
		CMatrix samplingView;
		reaimReflectionView(refl.ReflViewMatrix, newWorld.getPos(), samplingView);
		const CFrustum &sf = refl.ReflFrustum;
		const float fw = sf.Right - sf.Left;
		const float fh = sf.Top - sf.Bottom;
		if (!(fw > 0.f) || !(fh > 0.f))
			return false;
		// The cached tile's wobble margin in tile-local UV is its pixel margin
		// over its active size: the current water (after any shared reuse
		// movement) must keep that much inside the cached tile for the bump
		// perturbation to stay in the rendered region.
		const uint32 marginW = (uint32)ceilf(cached->Refl.Wobble * (float)m_CacheTileAllocW + WATER_REFLECTION_WOBBLE_TEXELS);
		const uint32 marginH = (uint32)ceilf(cached->Refl.Wobble * (float)m_CacheTileAllocH + WATER_REFLECTION_WOBBLE_TEXELS);
		if (cachedTile.W <= 2 * marginW || cachedTile.H <= 2 * marginH)
			return false;
		const float tileMarginU = (float)marginW / (float)cachedTile.W;
		const float tileMarginV = (float)marginH / (float)cachedTile.H;
		const float marginEps = 1e-3f;
		const CPlaneStats &stats = pass.Stats;
		const std::vector<CVector2f> &points = stats.WorldPoints;
		float minU = std::numeric_limits<float>::max(), maxU = -std::numeric_limits<float>::max();
		float minV = std::numeric_limits<float>::max(), maxV = -std::numeric_limits<float>::max();
		for (uint p = 0; p < points.size(); ++p)
		{
			const CVector point(points[p].x, points[p].y, stats.PlaneZ);
			// Motion threshold: project the visible water through the cached
			// and the new reflected camera. Keep the cached image while the
			// parallax shift stays below the threshold.
			CVector oldFull, newFull;
			if (!projectWaterPoint(oldView, oldFrustum, point, oldFull)
				|| !projectWaterPoint(newView, camFrustum, point, newFull))
				return false;
			const float dx = fabsf(oldFull.x - newFull.x) * vpPixW;
			const float dy = fabsf(oldFull.y - newFull.y) * vpPixH;
			if (dx > maxMotionPx || dy > maxMotionPx)
				return false;

			// Coverage test: the new water directions (re-aimed at the current
			// mirrored camera position) must still fall inside the cached tile
			// with its wobble margin, or the water would sample the neighbouring
			// tile (tiles are intentionally unpadded).
			CVector q = samplingView * point;
			if (q.y <= 1e-3f)
				return false;
			const float invY = sf.Near / q.y;
			const float u = (q.x * invY - sf.Left) / fw;
			const float v = (q.z * invY - sf.Bottom) / fh;
			minU = std::min(minU, u); maxU = std::max(maxU, u);
			minV = std::min(minV, v); maxV = std::max(maxV, v);
		}
		if (minU < tileMarginU - marginEps || maxU > 1.f - tileMarginU + marginEps
			|| minV < tileMarginV - marginEps || maxV > 1.f - tileMarginV + marginEps)
			return false;
	}
	return true;
}

// ***************************************************************************
void CWaterReflectionManager::updateReusedReflectionSampling()
{
	nlassert(_Scene);
	const CCamera *cam = _Scene->getCam();
	if (!cam || _Views.size() != 1)
		return;
	const CMatrix &camMatrix = cam->getMatrix();
	CView &view = _Views[0];
	for (uint a = 0; a < view.Active.size(); ++a)
	{
		CActiveReflection &refl = view.Active[a].Refl;
		CMatrix newWorld;
		mirrorWaterCamera(camMatrix, refl.PlaneZ, newWorld);
		reaimReflectionView(refl.ReflViewMatrix, newWorld.getPos(), refl.SamplingViewMatrix);
	}
}

// ***************************************************************************
uint CWaterReflectionManager::beginPasses()
{
	nlassert(_Scene);
	nlassert(!_InReflectionRender); // missing endPass()?

	// Hardware gate: on drivers where vertex programs bypass user clip
	// planes the reflection would show unclipped underwater geometry, so
	// realtime reflections stay disabled entirely (effectively max 0;
	// water keeps the envmap path). Checked before arming collection so
	// such hardware never accumulates stats either.
	IDriver *gateDrv = _Scene->getDriver();
	if (gateDrv && !gateDrv->supportVertexProgramClipPlanes())
		return 0;

	// Water models only report visibility stats once this has been called;
	// applications that never render reflections must not accumulate stats
	_CollectionArmed = true;

	planFrame();

	if (canReuseReflections(gateDrv))
	{
		updateReusedReflectionSampling();
		return 0;
	}

	for (uint i = 0; i < _Views.size(); ++i)
	{
		_Views[i].Active.clear();
		// Drop textures beyond a lowered budget; no texture is cleared yet
		// for the new frame
		if (_MaxTextures >= 0 && _Views[i].Slots.size() > (uint)_MaxTextures && _FixedSize)
			_Views[i].Slots.resize(_MaxTextures);
		for (uint s = 0; s < _Views[i].Slots.size(); ++s)
			_Views[i].Slots[s].Touched = false;
	}
	// A view count that went down leaves unused per-view state behind
	if (m_LastFrameViews >= 1 && _Views.size() > m_LastFrameViews)
		_Views.resize(m_LastFrameViews);

	// Snapshot the plan for the next frame's reuse checks. A non-fixed or
	// empty plan has no tile atlas to reuse.
	if (m_PassesFixedSize && !_Passes.empty())
	{
		m_CacheValid = true;
		m_CacheTime = CTime::getLocalTime();
		m_CacheRevision = m_PlanRevision;
		m_CacheReuseGuard = m_PlanReuseGuard;
		m_CacheTileSlots = m_TileSlots;
		m_CacheTileAllocW = m_TileAllocW;
		m_CacheTileAllocH = m_TileAllocH;
		m_CachePlanKeys.resize(_Passes.size());
		m_CachePlanTiles.resize(_Passes.size());
		for (uint i = 0; i < _Passes.size(); ++i)
		{
			m_CachePlanKeys[i] = _Passes[i].Key;
			m_CachePlanTiles[i] = _Passes[i].Tile;
		}
	}
	else
	{
		m_CacheValid = false;
	}

	return (uint)_Passes.size();
}

// ***************************************************************************
void CWaterReflectionManager::planFrame()
{
	nlassert(_Scene);
	nlassert(!_InReflectionRender);
	const uint64 frameId = _Scene->getFrameId();
	if (m_PlanFrameId == frameId && !m_PlanStale)
		return;

	const bool planSettingChanged = m_PlanStale;
	// A new frame takes the merged stats of the last main render (the two
	// lists change places, and both keep their memory). A plan made again
	// in the same frame after a setter keeps them: _Collected is empty by
	// now.
	if (m_PlanFrameId != frameId)
	{
		m_FrameStats.clear();
		m_FrameStats.swap(_Collected);
		m_LastFrameViews = std::max(1u, m_FrameViews);
		m_FrameViews = 0;
	}
	m_PlanFrameId = frameId;
	m_PlanStale = false;
	if (planSettingChanged)
		++m_PlanRevision;

	testCameraView();
	selectPasses();

	// Water in view that draws the scene water envmap in this frame: the
	// envmap is rendered for it before the frame is drawn, not in the frame
	// after it was first drawn without it
	m_NeedsSceneWaterEnvMap = false;
	IDriver *drv = _Scene->getDriver();
	CCamera *cam = _Scene->getCam();
	for (uint i = 0; i < m_SeenWater.size() && !m_NeedsSceneWaterEnvMap; ++i)
	{
		const CWaterModel *water = m_SeenWater[i];
		// a pass of its plane only exists for the water when the water
		// takes it in the main render (reports armed)
		bool hasPass = false;
		if (_CollectionArmed)
		{
			const sint32 key = planeKey(water->getWorldMatrix().getPos().z);
			for (uint p = 0; p < _Passes.size() && !hasPass; ++p)
				hasPass = _Passes[p].Key == key;
		}
		m_NeedsSceneWaterEnvMap = water->wantsSceneWaterEnvMap(cam->getFrustum().Perspective,
		    cam->getMatrix().getPos().z, hasPass, drv->supportWaterShader());
	}
	m_SeenWater.clear();
}

// ***************************************************************************
void CWaterReflectionManager::testCameraView()
{
	H_AUTO( NL3D_WaterReflection_CameraView );
	m_PlanStats.clear();
	m_SeenWater.clear();
	CCamera *cam = _Scene->getCam();
	if (!cam || !_Scene->getDriver())
		return;
	// nothing would read what the camera sees: no reflection pass can be
	// admitted and no scene water envmap is there to render
	if ((!_Enabled || _MaxReflections == 0) && !_Scene->getWaterEnvMap())
		return;
	// The camera's local matrix is its world matrix for a camera at the root
	// of the hierarchy (see beginPass)
	if (cam->hrcGetParent() != _Scene->getRoot())
		return;
	CVector camPos = cam->getMatrix().getPos();
	cam->buildCameraPyramid(m_CameraPyramid, false);
	// The water of the RootCluster is drawn once the clip traversal reaches
	// it: from a camera in a cluster, through the portals in view, as far
	// as each path narrows the pyramid (the quad grid clips against it)
	CClipTrav &clipTrav = _Scene->getClipTrav();
	bool searched = false;
	bool inRoot = true;
	m_NumRootPyramids = 0;
	CMatrix viewMat = cam->getMatrix();
	viewMat.invert();
	const CFrustum &frustum = cam->getFrustum();
	m_ScreenWorldPoints.clear();
	CWaterModel **models = m_WaterModels.begin();
	for (uint i = 0; i < m_WaterModels.size(); ++i)
	{
		CWaterModel *water = models[i];
		// water linked into a cluster other than the root is reached only
		// through that cluster: the passes come from the main render's reports.
		// Water clipped from the scene root itself is clipped whatever cluster
		// the camera is in.
		bool inCluster = false;
		bool clipRoot = false;
		for (uint p = 0; p < water->clipGetNumParents() && !inCluster; ++p)
		{
			CTransform *parent = water->clipGetParent(p);
			inCluster = parent->isCluster() && parent != clipTrav.RootCluster;
			clipRoot = clipRoot || parent == _Scene->getRoot();
		}
		if (inCluster)
			continue;
		// No DistMax test: the quad grid cuts by the distance of a node box
		// that grows with its models, which the box of the water cannot
		// match; seeing too much costs a pass, seeing too little the legacy look
		if (!water->isInView(m_CameraPyramid, m_CameraPoly))
			continue;
		if (!clipRoot && !searched)
		{
			// once some water is in the frustum: where the camera is
			clipTrav.findCameraClusters(m_CameraClusters, cam->getClusterSystem(), camPos);
			inRoot = m_CameraClusters.size() == 1 && m_CameraClusters[0] == clipTrav.RootCluster;
			if (!inRoot)
				walkCameraClusters(camPos);
			m_CameraClusters.clear();
			searched = true;
		}
		if (!inRoot && !clipRoot)
		{
			uint p = 0;
			while (p < m_NumRootPyramids && !water->isInView(m_RootPyramids[p], m_OpeningPoly))
				++p;
			if (p == m_NumRootPyramids)
				continue;
		}
		m_SeenWater.push_back(water);
		if (water->wantsReflection(frustum.Perspective, camPos.z))
		{
			float area;
			CVector2f screenMin, screenMax;
			water->computeScreenSurface(m_CameraPoly, viewMat, frustum, area, screenMin, screenMax, m_ScreenWorldPoints);
			mergeSurface(m_PlanStats, water->getWorldMatrix().getPos().z, area, screenMin, screenMax, true,
				water->getReflectionUvWobble(), &m_ScreenWorldPoints);
		}
	}
}

// ***************************************************************************
void CWaterReflectionManager::walkCameraClusters(CVector &camPos)
{
	H_AUTO( NL3D_WaterReflection_CameraClusters );
	uint c;
	for (c = 0; c < m_CameraClusters.size(); ++c)
		m_CameraClusters[c]->setCameraIn(true);
	for (c = 0; c < m_CameraClusters.size(); ++c)
	{
		m_WalkPyramid = m_CameraPyramid;
		m_CameraClusters[c]->recursTraverseClip(nullptr, m_WalkPyramid, camPos, &m_RootPyramids, &m_NumRootPyramids);
	}
	for (c = 0; c < m_CameraClusters.size(); ++c)
		m_CameraClusters[c]->setCameraIn(false);
}

// ***************************************************************************
void CWaterReflectionManager::selectPasses()
{
	_Passes.clear();
	m_PassesFixedSize = _FixedSize;
	m_PlanReuseGuard = false;
	m_PlanGuardH = 0.f;
	m_PlanGuardV = 0.f;

	// The planes the camera sees now come first, with their area now; the
	// planes only the last main render reported follow, with the area
	// reported: water one eye of a stereo view sees beyond the camera's
	// frustum, and surfaces the application reports itself. A plane seen
	// before but not now is no rival for a plane seen now.
	const uint numSeenPlanes = (uint)m_PlanStats.size();
	for (uint i = 0; i < m_FrameStats.size(); ++i)
	{
		const CPlaneStats &reported = m_FrameStats[i];
		CPlaneStats *seen = findPlane(m_PlanStats, reported.Key);
		if (!seen)
		{
			m_PlanStats.push_back(reported);
		}
		else
		{
			seen->Allowed = seen->Allowed || reported.Allowed;
			seen->Wobble = std::max(seen->Wobble, reported.Wobble);
			if (m_LastFrameViews > 1)
			{
				// The reported boxes are in the frustum of each view, the camera's
				// in the frustum of all the views: the whole view covers both
				seen->Min.set(0.f, 0.f);
				seen->Max.set(1.f, 1.f);
			}
			else
			{
				seen->Min.x = std::min(seen->Min.x, reported.Min.x);
				seen->Min.y = std::min(seen->Min.y, reported.Min.y);
				seen->Max.x = std::max(seen->Max.x, reported.Max.x);
				seen->Max.y = std::max(seen->Max.y, reported.Max.y);
				if (seen->HasWorldPoints && reported.HasWorldPoints)
				{
					seen->WorldPoints.insert(seen->WorldPoints.end(),
						reported.WorldPoints.begin(), reported.WorldPoints.end());
				}
				else
				{
					seen->HasWorldPoints = false;
					seen->WorldPoints.clear();
				}
			}
		}
	}

	IDriver *drv = _Scene->getDriver();
	CCamera *mainCam = _Scene->getCam();
	if (!drv || !drv->supportVertexProgramClipPlanes() || !_Enabled || _MaxReflections == 0 || !mainCam)
	{
		_PrevAdmitted.clear();
		return;
	}
	float camZ = mainCam->getMatrix().getPos().z; // local matrix: see beginPass

	uint32 passWinW, passWinH;
	getPassWindowSize(drv, passWinW, passWinH);
	const CViewport viewport = _Scene->getViewport();
	const float windowPixels = (float)passWinW * (float)passWinH;
	const float viewportPixels = windowPixels * viewport.getWidth() * viewport.getHeight();

	// Build candidate list: allowed planes with the camera above them.
	// Hysteresis: planes admitted last frame get a sticky area bonus so a
	// challenger must clearly out-rank them before stealing a slot.
	m_Candidates.clear(); // (-effective area, key) for ascending sort
	uint numSeenCandidates = 0;
	for (uint i = 0; i < m_PlanStats.size(); ++i)
	{
		if (i == numSeenPlanes)
			numSeenCandidates = (uint)m_Candidates.size();
		const CPlaneStats &st = m_PlanStats[i];
		if (!(st.Allowed || _ForceReflections)) continue;
		if (camZ <= st.PlaneZ + WATER_REFLECTION_MIN_CAM_HEIGHT) continue; // underwater / grazing: envmap fallback
		const float minPixels = drv->getWaterReflectionMinPixels();
		if (!_ForceReflections && minPixels > 0.f && st.Area * viewportPixels < minPixels) continue; // driver's negligible-on-screen threshold (0 on GL/D3D)
		float effArea = st.Area;
		if (std::find(_PrevAdmitted.begin(), _PrevAdmitted.end(), st.Key) != _PrevAdmitted.end())
			effArea *= WATER_REFLECTION_HYSTERESIS;
		m_Candidates.push_back(std::make_pair(-effArea, st.Key));
	}
	if (numSeenPlanes == m_PlanStats.size())
		numSeenCandidates = (uint)m_Candidates.size();
	std::sort(m_Candidates.begin(), m_Candidates.begin() + numSeenCandidates);
	std::sort(m_Candidates.begin() + numSeenCandidates, m_Candidates.end());

	uint numAdmitted = (uint)m_Candidates.size();
	if (_MaxReflections >= 0)
		numAdmitted = std::min(numAdmitted, (uint)_MaxReflections);

	_PrevAdmitted.clear();
	if (!numAdmitted)
		return;

	// Stash the selected passes until render time
	_Passes.resize(numAdmitted);
	for (uint i = 0; i < numAdmitted; ++i)
	{
		const sint32 key = m_Candidates[i].second;
		_Passes[i].Key = key;
		_Passes[i].Stats = *findPlane(m_PlanStats, key);
		_Passes[i].MarginW = _Passes[i].MarginH = 0;
		_PrevAdmitted.push_back(key);
	}

	// Fixed mode: the passes get their tiles now, the same in every view,
	// so that a pass whose tile has no room is known before the passes are
	// counted. It is not rendered, and its plane draws as a plane without a
	// reflection pass.
	if (m_PassesFixedSize)
		planTiles(viewport, passWinW, passWinH);
}

// ***************************************************************************
void CWaterReflectionManager::computeReflectedBounds(const CPlaneStats &stats, float frustumLeft, float frustumRight,
    float &minX, float &maxX, float &minY, float &maxY) const
{
	// --- Screen AABB of the water in the reflected view ---
	// For points on the mirror plane, the reflected-camera projection is
	// the main-camera projection mirrored across the optical axis:
	// u' = -u - 2*Left/(Right-Left), which reduces to 1-u for x-symmetric
	// frusta but stays correct for off-center (per-eye HMD) frusta.
	const float mirrorOfs = -2.f * frustumLeft / (frustumRight - frustumLeft);
	minX = -stats.Max.x + mirrorOfs;
	maxX = -stats.Min.x + mirrorOfs;
	minY = stats.Min.y;
	maxY = stats.Max.y;
	clamp(minX, 0.f, 1.f);
	clamp(maxX, 0.f, 1.f);
	clamp(minY, 0.f, 1.f);
	clamp(maxY, 0.f, 1.f);
}

// ***************************************************************************
void CWaterReflectionManager::computePassAllocation(const CViewport &viewport, uint32 winW, uint32 winH,
    float guardH, float guardV, uint32 &allocW, uint32 &allocH) const
{
	// Fixed allocation from the window size plus the reuse guard margins:
	// stable across frames, no reallocation stutter. The guard margins are
	// viewport fractions, so convert them with the viewport pixel size (a
	// sub-viewport or letterboxed view does not inflate the allocation). The
	// wobble margin is not part of the allocation size; it is enforced in
	// active tile pixels (computePassTileSize) so pow2 rounding cannot erode it.
	const float vpPixW = (float)winW * viewport.getWidth();
	const float vpPixH = (float)winH * viewport.getHeight();
	uint marginPxH = (uint)ceilf(std::max(0.f, guardH) * vpPixW);
	uint marginPxV = (uint)ceilf(std::max(0.f, guardV) * vpPixH);
	allocW = snapUp(winW + 2 * marginPxH, WATER_REFLECTION_SNAP);
	allocH = snapUp(winH + 2 * marginPxV, WATER_REFLECTION_SNAP);
	if (_HalfRes)
	{
		allocW = std::max(1u, allocW / 2);
		allocH = std::max(1u, allocH / 2);
	}
	if (_Pow2)
	{
		allocW = pow2Down(allocW);
		allocH = pow2Down(allocH);
	}
}

// ***************************************************************************
bool CWaterReflectionManager::computePassTileSize(const CPlaneStats &stats, float frustumLeft, float frustumRight,
    const CViewport &viewport, uint32 winW, uint32 winH, float guardH, float guardV,
    float wobble, uint32 fixedAllocW, uint32 fixedAllocH,
    uint32 &tileW, uint32 &tileH, uint32 &marginW, uint32 &marginH) const
{
	float minX, maxX, minY, maxY;
	computeReflectedBounds(stats, frustumLeft, frustumRight, minX, maxX, minY, maxY);
	const float waterW = maxX - minX;
	const float waterH = maxY - minY;
	if (!(waterW > 0.f) || !(waterH > 0.f))
		return false;
	const float vpPixW = (float)winW * viewport.getWidth();
	const float vpPixH = (float)winH * viewport.getHeight();
	if (vpPixW <= 0.f || vpPixH <= 0.f)
		return false;
	const float scale = _HalfRes ? 0.5f : 1.f;
	const float spanW = (waterW + 2.f * guardH) * vpPixW * scale;
	const float spanH = (waterH + 2.f * guardV) * vpPixH * scale;
	const float wobbleClamped = std::min(std::max(wobble, 0.f), WATER_REFLECTION_MAX_WOBBLE);

	auto marginFor = [&](uint32 size) -> uint32 {
		return (uint32)ceilf(wobbleClamped * (float)size + WATER_REFLECTION_WOBBLE_TEXELS);
	};
	auto solveAxis = [&](float spanPx, uint32 fixedAlloc, uint32 &tile, uint32 &margin) -> bool {
		if (fixedAlloc)
		{
			margin = marginFor(fixedAlloc);
			if (fixedAlloc <= 2 * margin)
				return false;
			const uint32 span = (uint32)ceilf(std::max(0.f, spanPx));
			tile = snapUp(std::max(1u, span + 2 * margin), WATER_REFLECTION_SNAP);
			tile = std::min(tile, fixedAlloc);
			return tile > 2 * margin;
		}
		// Dynamic mode: the allocation equals the tile, so solve the fixed point
		// tile >= snap(span + 2 * ceil(wobble * tile + 1)).
		const uint32 span = (uint32)ceilf(std::max(0.f, spanPx));
		uint32 size = snapUp(std::max(1u, span), WATER_REFLECTION_SNAP);
		for (uint i = 0; i < 32; ++i)
		{
			const uint32 p = marginFor(size);
			const uint32 need = snapUp(std::max(1u, span + 2 * p), WATER_REFLECTION_SNAP);
			margin = p;
			if (need <= size)
				break;
			size = need;
		}
		if (size <= 2 * margin)
			return false;
		if (_Pow2)
		{
			const uint32 p2 = pow2Down(size);
			const uint32 m2 = marginFor(p2);
			if (p2 > 2 * m2)
			{
				size = p2;
				margin = m2;
			}
		}
		tile = size;
		return true;
	};
	if (!solveAxis(spanW, fixedAllocW, tileW, marginW))
		return false;
	if (!solveAxis(spanH, fixedAllocH, tileH, marginH))
		return false;
	return true;
}

// ***************************************************************************
void CWaterReflectionManager::computePassBounds(const CPlaneStats &stats, float frustumLeft, float frustumRight,
    float guardH, float guardV, uint32 tileW, uint32 tileH, uint32 marginW, uint32 marginH,
    float &minX, float &maxX, float &minY, float &maxY) const
{
	computeReflectedBounds(stats, frustumLeft, frustumRight, minX, maxX, minY, maxY);
	const float waterW = maxX - minX;
	const float waterH = maxY - minY;
	const float availW = (float)tileW - 2.f * (float)marginW;
	const float availH = (float)tileH - 2.f * (float)marginH;
	if (availW <= 0.f || availH <= 0.f)
		return;
	// The tile's outer marginW/MarginH pixels are the wobble margin; outside
	// that the rendered sub-frustum also covers the reuse guard displacement.
	// Scaling the water+guard span into the available tile pixels gives both
	// margins exactly, independent of snap/pow2 rounding.
	const float subW = (waterW + 2.f * guardH) * (float)tileW / availW;
	const float subH = (waterH + 2.f * guardV) * (float)tileH / availH;
	const float mH = (subW - waterW) * 0.5f;
	const float mV = (subH - waterH) * 0.5f;
	minX -= mH;
	maxX += mH;
	minY -= mV;
	maxY += mV;
}

// ***************************************************************************
void CWaterReflectionManager::planTiles(const CViewport &viewport, uint32 winW, uint32 winH)
{
	// The tiles are placed together instead of pass by pass: the passes come
	// in the order of their water's area on screen, and tiles in that order
	// leave gaps (a tall tile between short ones, short ones behind a tall
	// one) that tiles placed by height do not leave.
	// A tile has the size of its region under a centered frustum, which is
	// the size of the water's box on screen. The off-center frustum of an
	// eye mirrors the box further to a side, where the view cuts some of it
	// off: the region of that eye is the same or smaller, never larger, and
	// the views can share the tiles.
	std::vector<CPackRect> &rects = m_TileRects;
	rects.assign(_Passes.size(), CPackRect());
	m_TileAllocW = 0;
	m_TileAllocH = 0;
	m_TileSlots = 0;

	m_PlanReuseGuard = usesReuseGuardMargins(_Scene->getDriver());
	float guardH, guardV;
	computeReuseGuardMargins(viewport, winW, winH, guardH, guardV);
	m_PlanGuardH = guardH;
	m_PlanGuardV = guardV;
	uint32 allocW, allocH;
	computePassAllocation(viewport, winW, winH, guardH, guardV, allocW, allocH);
	if (allocW == 0 || allocH == 0)
	{
		_Passes.clear();
		rects.clear();
		return;
	}
	m_TileAllocW = allocW;
	m_TileAllocH = allocH;

	// Drop passes whose allocation cannot fit their wobble margin before
	// packing; the rest keep their priority order.
	uint numValid = 0;
	for (uint i = 0; i < _Passes.size(); ++i)
	{
		uint32 tileW, tileH, marginW, marginH;
		if (!computePassTileSize(_Passes[i].Stats, -1.f, 1.f, viewport, winW, winH, guardH, guardV,
		        _Passes[i].Stats.Wobble, allocW, allocH, tileW, tileH, marginW, marginH))
			continue;
		if (numValid != i)
			_Passes[numValid] = _Passes[i];
		_Passes[numValid].MarginW = marginW;
		_Passes[numValid].MarginH = marginH;
		CPackRect &rect = rects[numValid];
		rect.Width = tileW;
		rect.Height = tileH;
		rect.MinWidth = 2 * marginW + 1;
		rect.MinHeight = 2 * marginH + 1;
		++numValid;
	}
	_Passes.resize(numValid);
	rects.resize(numValid);
	if (!numValid)
		return;

	// With the budget full a tile gets what the passes before it leave, at
	// half its sides until it has room, never below its margin minimum: the
	// UV scale and bias absorb the size, the plane reflects at a lower
	// resolution. A pass whose tile cannot keep its wobble margin leaves the
	// frame rather than rendering with a smaller margin than the shader needs.
	m_TileSlots = m_TilePacker.pack(rects, m_TileAllocW, m_TileAllocH, _MaxTextures, WATER_REFLECTION_SNAP);

	// A pass whose tile has no room at its smallest size leaves the frame
	uint numPasses = 0;
	for (uint i = 0; i < rects.size(); ++i)
	{
		if (!rects[i].Placed || rects[i].Width < rects[i].MinWidth || rects[i].Height < rects[i].MinHeight)
			continue;
		if (numPasses != i)
			_Passes[numPasses] = _Passes[i];
		CTile &tile = _Passes[numPasses].Tile;
		tile.Slot = rects[i].Bin;
		tile.X = rects[i].X;
		tile.Y = rects[i].Y;
		tile.W = rects[i].Width;
		tile.H = rects[i].Height;
		++numPasses;
	}
	_Passes.resize(numPasses);
}

// ***************************************************************************
void CWaterReflectionManager::beginPass(uint pass, CActiveReflection &out)
{
	nlassert(_Scene);
	nlassert(!_InReflectionRender); // missing endPass()?
	nlassert(pass < _Passes.size());
	if (_InReflectionRender || pass >= _Passes.size())
	{
		// Misuse (unbalanced bracketing or a stale pass index from the
		// render loop): publish nothing rather than capturing the
		// manager's own state as the scene state to restore
		out = CActiveReflection();
		out.PlaneZ = 0.f;
		return;
	}
	CPassData &pd = _Passes[pass];
	const CPlaneStats &stats = pd.Stats;
	IDriver *drv = _Scene->getDriver();

	const float planeZ = stats.PlaneZ;

	// Save scene and driver state. The render target must be restored to
	// the previously bound one, not to NULL: the caller may already be
	// rendering into an effects render target (bloom/FXAA pipeline).
	CCamera *mainCam = _Scene->getCam();
	nlassert(mainCam);
	_SaveCam = mainCam;
	_SaveSceneViewport = _Scene->getViewport();
	_SaveRenderTarget = drv->getRenderTarget();
	drv->getViewport(_SaveDrvViewport);

	// --- Reflected camera: mirror the current (per-view) camera across the
	// plane ---
	// Basis vectors are mirrored in z; I is negated afterwards to restore
	// right-handedness (the horizontal flip is absorbed by projecting the
	// UVs through this same camera). No world-up derivation, so steep
	// look-down camera angles stay robust.
	// The camera's LOCAL matrix is mirrored, not its cached world matrix:
	// the world matrix is refreshed by the HRC pass of each replicated
	// scene render, so under a moving camera it holds the previous frame's
	// value for the frame's first reflection pass and the current frame's
	// for later ones — per-eye reflections would mirror different cameras
	// (found with the stereo debugger's comparison composite). The local
	// matrix is the currently committed camera, immediately, for every
	// pass. Cameras are root-level transforms, so local == world.
	const CMatrix &camWorld = mainCam->getMatrix();
	CMatrix reflCamWorld;
	mirrorWaterCamera(camWorld, planeZ, reflCamWorld);
	const CVector P = camWorld.getPos();
	const CVector Pm = reflCamWorld.getPos();

	// --- Region of the reflected view to render ---
	float fl, fr, fb, ft, fnear, ffar;
	mainCam->getFrustum(fl, fr, fb, ft, fnear, ffar);
	uint32 winW, winH;
	getPassWindowSize(drv, winW, winH);

	// --- Render target and tile for this pass, in the current view ---
	// Fixed mode packs the passes' active regions as tiles into shared
	// per-view textures (several water planes per allocation, see
	// planTiles); dynamic mode keeps one texture per pass at the active
	// size. Tiles of different views never share a texture: the slot lists
	// are per view.
	CView &view = ensureCurrentView();
	CSlot *slot;
	uint tileX = 0, tileY = 0;
	uint activeW, activeH, allocW, allocH;
	uint marginW, marginH;
	float guardH, guardV;
	if (m_PassesFixedSize)
	{
		// The tile is what beginPasses planned, in this view's textures. It
		// is not always the size of the region in pixels: smaller when the
		// textures were full, larger where the frustum of this view cuts
		// the region, and of the viewport that beginPasses saw. The UV
		// scale and bias absorb the size.
		const CTile &tile = pd.Tile;
		if (view.Slots.size() < m_TileSlots)
			view.Slots.resize(m_TileSlots);
		slot = &view.Slots[tile.Slot];
		tileX = tile.X;
		tileY = tile.Y;
		activeW = tile.W;
		activeH = tile.H;
		allocW = m_TileAllocW;
		allocH = m_TileAllocH;
		marginW = pd.MarginW;
		marginH = pd.MarginH;
		guardH = m_PlanGuardH;
		guardV = m_PlanGuardV;
	}
	else
	{
		if (view.Slots.size() <= pass)
			view.Slots.resize(pass + 1);
		slot = &view.Slots[pass];
		guardH = 0.f;
		guardV = 0.f;
		if (!computePassTileSize(stats, fl, fr, _SaveSceneViewport, winW, winH, guardH, guardV,
		        stats.Wobble, 0, 0, activeW, activeH, marginW, marginH))
		{
			activeW = activeH = WATER_REFLECTION_SNAP;
			marginW = marginH = 1;
		}
		allocW = activeW;
		allocH = activeH;
	}

	// --- Off-center sub-frustum over the reflected water AABB plus margins ---
	float minX, maxX, minY, maxY;
	computePassBounds(stats, fl, fr, guardH, guardV, activeW, activeH, marginW, marginH,
	    minX, maxX, minY, maxY);
	CFrustum subFrustum;
	float fw = fr - fl;
	float fh = ft - fb;
	subFrustum.init(
	    fl + minX * fw, fl + maxX * fw,
	    fb + minY * fh, fb + maxY * fh,
	    fnear, ffar, true);
	const bool firstTouch = !slot->Touched;
	slot->Touched = true;
	if (firstTouch && (!slot->Texture || slot->AllocW != allocW || slot->AllocH != allocH))
	{
		CTextureOffscreen *tex = new CTextureOffscreen();
		tex->setNeedsDepthStencil(true);
		tex->setSampleableDepth(true);
		tex->setRenderTarget(true);
		tex->setReleasable(false);
		tex->resize(allocW, allocH);
		tex->setFilterMode(ITexture::Linear, ITexture::LinearMipMapOff);
		tex->setWrapS(ITexture::Clamp);
		tex->setWrapT(ITexture::Clamp);
		drv->setupTexture(*tex);
		slot->Texture = tex;
		slot->AllocW = allocW;
		slot->AllocH = allocH;
	}

	// --- Bind the render target ---
	drv->setRenderTarget(slot->Texture, 0, 0, slot->AllocW, slot->AllocH);

	const float ooAllocW = 1.f / (float)slot->AllocW;
	const float ooAllocH = 1.f / (float)slot->AllocH;
	const float vpX = (float)tileX * ooAllocW;
	const float vpY = (float)tileY * ooAllocH;
	const float vpW = (float)activeW * ooAllocW;
	const float vpH = (float)activeH * ooAllocH;

	// Clear the whole texture on its first pass of the frame, to the fog
	// color so out-of-frustum samples and the wobble margins around (and
	// between) the tiles blend in. Later tiles render into regions this
	// same clear already covered — color, alpha and depth — so per-tile
	// scissored clears are not needed (and could not be relied on anyway:
	// not every driver's clear honors the scissor). The pass owns its write
	// state: glClearBuffer honors the color write mask, so a mask left
	// disabled by earlier rendering (occlusion tests, special multipass)
	// must not turn this clear (and the whole pass) into a no-op.
	drv->setColorMask(true, true, true, true);
	if (firstTouch)
	{
		CViewport fullVP;
		fullVP.initFullScreen();
		drv->setupViewport(fullVP);
		CScissor fullScissor;
		fullScissor.initFullScreen();
		drv->setupScissor(fullScissor);
		CRGBA clearColor = drv->fogEnabled() ? drv->getFogColor() : CRGBA(0, 0, 0, 255);
		// The cleared alpha is the water's uniform reflectivity where the water
		// shader blends the reflection by the texture alpha (hardware without
		// the calculated reflectivity), see UScene::WaterReflectionAlpha.
		clearColor.A = UScene::WaterReflectionAlpha;
		drv->clear2D(clearColor);
		drv->clearZBuffer();
	}

	// The pass renders RGB only: the water shader uses the reflection
	// texture's ALPHA as its reflection blend factor (the envmap it
	// replaces encodes angle transparency there), while scene content
	// writes meaningless destination alpha (opaque meshes write 0 and
	// punch holes, landscape near/far blending writes fractions). The
	// cleared alpha is the water's uniform reflectivity.
	drv->setColorMask(true, true, true, false);

	// Restrict rendering to this pass's tile
	CViewport activeVP;
	activeVP.init(vpX, vpY, vpW, vpH);
	drv->setupViewport(activeVP);
	CScissor activeScissor;
	activeScissor.init(vpX, vpY, vpW, vpH);
	drv->setupScissor(activeScissor);

	// Clip plane, biased slightly below the surface. The driver transforms
	// it to eye space using the current view matrix, so set up the same
	// view state the caller's scene render will use (including the PZB
	// camera pos).
	pd.Refl.Texture = slot->Texture;
	pd.Refl.ReflViewMatrix = reflCamWorld;
	pd.Refl.ReflViewMatrix.invert();
	pd.Refl.SamplingViewMatrix = pd.Refl.ReflViewMatrix;
	pd.Refl.ReflFrustum = subFrustum;
	pd.Refl.UVScale.U = vpW;
	pd.Refl.UVScale.V = vpH;
	pd.Refl.UVBias.U = vpX;
	pd.Refl.UVBias.V = vpY;
	pd.Refl.PlaneZ = planeZ;
	pd.Refl.Wobble = stats.Wobble;
	drv->setFrustum(subFrustum.Left, subFrustum.Right, subFrustum.Bottom, subFrustum.Top, subFrustum.Near, subFrustum.Far, true);
	drv->setupViewMatrixEx(pd.Refl.ReflViewMatrix, Pm);
	drv->setClipPlane(0, CPlane(0.f, 0.f, 1.f, -(planeZ - WATER_REFLECTION_CLIP_BIAS)));
	drv->enableClipPlane(0, true);
	// Clip bias variants, selected per draw via selectClipBias: entities
	// clip exactly at the surface (plane 1), the far landscape clips well
	// below it (plane 2). Both disabled until selected.
	drv->setClipPlane(1, CPlane(0.f, 0.f, 1.f, -planeZ));
	drv->enableClipPlane(1, false);
	drv->setClipPlane(2, CPlane(0.f, 0.f, 1.f, -(planeZ - WATER_REFLECTION_FAR_CLIP_BIAS)));
	drv->enableClipPlane(2, false);

	// --- Scene camera for the caller's scene render ---
	// The mirrored camera sits below the surface, outside any cluster. By
	// mirror symmetry the reflection sees the clusters visible from the
	// real eye: inherit its cluster system and resolve the camera clusters
	// from its unmirrored position.
	CCamera *reflCam = getReflCamera();
	reflCam->setMatrix(reflCamWorld);
	reflCam->setFrustum(subFrustum);
	reflCam->setClusterSystem(mainCam->getClusterSystem());
	_Scene->getClipTrav().setClusterVisibilityPosOverride(true, P);
	_Scene->setCam(reflCam);
	CViewport sceneVP;
	sceneVP.init(vpX, vpY, vpW, vpH);
	_Scene->setViewport(sceneVP);

	// While set, water and flares exclude themselves from the render (at
	// engine level, since render loops re-apply their own scene filters
	// inside the pass) and water models don't report visibility stats
	_InReflectionRender = true;
	_CurrentPassPlaneZ = planeZ;
	++_AnyReflectionRenderCount;
	_HadReflections = true;

	out = pd.Refl;
}

// ***************************************************************************
void CWaterReflectionManager::endPass(uint pass)
{
	nlassert(_Scene);
	nlassert(_InReflectionRender);
	nlassert(pass < _Passes.size());
	if (!_InReflectionRender || pass >= _Passes.size())
		return;
	IDriver *drv = _Scene->getDriver();

	_InReflectionRender = false;
	nlassert(_AnyReflectionRenderCount > 0);
	--_AnyReflectionRenderCount;

	// Publish for the coming main render of the current view
	// (the list is in the order of the keys)
	CView &view = ensureCurrentView();
	std::vector<CPublishedReflection> &active = view.Active;
	if (active.empty())
	{
		// The cache reuse checks project the water through the camera that
		// rendered the cached reflection atlas.
		view.Camera = _SaveCam->getMatrix();
		view.Frustum = _SaveCam->getFrustum();
	}
	const sint32 key = _Passes[pass].Key;
	uint at = 0;
	while (at < active.size() && active[at].Key < key)
		++at;
	if (at < active.size() && active[at].Key == key)
	{
		active[at].Refl = _Passes[pass].Refl;
		active[at].Tile = _Passes[pass].Tile;
	}
	else
	{
		CPublishedReflection published;
		published.Key = key;
		published.Refl = _Passes[pass].Refl;
		published.Tile = _Passes[pass].Tile;
		active.insert(active.begin() + at, published);
	}

	// Restore scene and driver state
	drv->setColorMask(true, true, true, true);
	_Scene->getClipTrav().setClusterVisibilityPosOverride(false);
	drv->enableClipPlane(0, false);
	drv->enableClipPlane(1, false);
	drv->enableClipPlane(2, false);
	drv->setRenderTarget(_SaveRenderTarget);
	drv->setupViewport(_SaveDrvViewport);
	CScissor fullScissor;
	fullScissor.initFullScreen();
	drv->setupScissor(fullScissor);
	_Scene->setCam(_SaveCam);
	_Scene->setViewport(_SaveSceneViewport);
	_SaveRenderTarget = nullptr;
	_SaveCam = nullptr;
}

// ***************************************************************************
void CWaterReflectionManager::selectClipBias(IDriver *drv, TClipBias bias)
{
	if (!_InReflectionRender || !drv)
		return;
	// exactly one of the three planes set up by beginPass is enabled
	drv->enableClipPlane(0, bias == ClipBiasStatic);
	drv->enableClipPlane(1, bias == ClipBiasEntity);
	drv->enableClipPlane(2, bias == ClipBiasFar);
}

// ***************************************************************************
float CWaterReflectionManager::getFarClipBias()
{
	return WATER_REFLECTION_FAR_CLIP_BIAS;
}

// ***************************************************************************
void CWaterReflectionManager::endPasses()
{
	nlassert(!_InReflectionRender); // missing endPass()?
	_Passes.clear();
	// the passes of the next call are planned anew
	m_PlanFrameId = WATER_REFLECTION_NO_PLAN;
}

} /* namespace NL3D */

/* end of file */
