/**
 * \file water_reflection_manager.h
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

#ifndef NL3D_WATER_REFLECTION_MANAGER_H
#define NL3D_WATER_REFLECTION_MANAGER_H

#include <nel/misc/types_nl.h>
#include <nel/misc/matrix.h>
#include <nel/misc/plane.h>
#include <nel/misc/polygon.h>
#include <nel/misc/smart_ptr.h>
#include <nel/misc/uv.h>
#include <nel/misc/vector_2f.h>

#include <nel/3d/fast_ptr_list.h>
#include <nel/3d/frustum.h>
#include <nel/3d/skyline_packer.h>
#include <nel/3d/viewport.h>

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace NL3D {

class CScene;
class CCamera;
class ITexture;
class IDriver;
class CWaterModel;
class CCluster;

/**
 * Realtime planar reflections for water surfaces (HL2-era).
 *
 * Owned by CScene. Each frame:
 * - During the main scene render, visible water models report their
 *   reflection plane (world z), projected screen area, and screen-space
 *   AABB via reportVisibleSurface().
 * - Before the next main render (the render loop's scene reflections
 *   pass), beginPasses() plans the frame: the water models of the scene
 *   are tested against the scene camera as it is set up for the frame, so
 *   that water coming into view gets its pass in its first frame. The
 *   planes the camera sees rank first by their screen area now, the
 *   planes only the last main render reported (water only one eye of a
 *   stereo view sees, surfaces reported by the application) after them,
 *   by the area reported (both with hysteresis in favor of
 *   already-active planes); up to the configured budget are admitted,
 *   and the number of reflection passes is returned. The
 *   caller renders each pass through its own render logic — the render
 *   loop replays its scene rendering with the reflected camera the way
 *   the stereo pass system replicates passes — between beginPass() and
 *   endPass(), and finishes with endPasses(). beginPass() binds and
 *   clears the render target, restricts rendering to the active
 *   sub-region, sets the scene camera to the reflected camera and
 *   enables a clip plane slightly below the water surface. Water and
 *   flares exclude themselves at engine level while
 *   isRenderingReflection() is set.
 * - During the main render, water models query getActiveReflection() by
 *   plane height; when available (and allowed by the shape flag, the
 *   reflection shape list or the force-all override, while reflection is
 *   enabled), the water render uses the reflection texture with projected
 *   UVs instead of the static envmap.
 *
 * Render targets use the "fixed mode" strategy validated by the
 * planar_reflection sample: allocation is derived from the window size
 * (stable across frames, no reallocation stutter; pow2 rounded down to
 * bound memory on large screens), while a per-frame active sub-region
 * sized to the water's screen AABB bounds fill rate. UVs are scaled by
 * (active / allocation) to address the sub-region.
 *
 * On Vulkan the published reflection atlas is also reused across frames:
 * while the plan, tile layout and view count are unchanged, the cached
 * reflections are young enough (staleness cap) and the visible water still
 * reprojects within the motion threshold inside the cached tiles with its
 * wobble margin, the reflection passes (and their scene traversals) are
 * skipped for the frame. The cached orientation is kept while the sampling
 * origin follows the current mirrored camera, so the reflected directions
 * track the camera smoothly between refreshes. See canReuseReflections().
 */
class CWaterReflectionManager
{
public:
	/// Published reflection state for one water plane, valid for one main render.
	struct CActiveReflection
	{
		NLMISC::CSmartPtr<ITexture>	Texture;
		NLMISC::CMatrix				ReflViewMatrix;	// world -> reflected camera space the tile was rendered with
		NLMISC::CMatrix				SamplingViewMatrix;	// world -> view for the UV lookup: cached orientation, current mirrored camera position
		CFrustum					ReflFrustum;	// off-center sub-frustum used for the reflection render
		NLMISC::CUV					UVScale;		// maps sub-frustum [0,1] projection to the active RT sub-region
		NLMISC::CUV					UVBias;			// origin of the sub-region (tile) within the render target
		float						PlaneZ;
		float						Wobble;			// max bump-induced reflection UV offset (atlas UV) covered by the tile margin
	};

	CWaterReflectionManager();
	~CWaterReflectionManager();

	void			setScene(CScene *scene) { _Scene = scene; }

	/// \name Configuration
	// @{
	// clang-format off
	/// Maximum number of water planes with realtime reflection per frame. -1 = unlimited, 0 = disabled.
	void			setMaxReflections(sint maxReflections) { m_PlanStale = m_PlanStale || _MaxReflections != maxReflections; _MaxReflections = maxReflections; if (maxReflections == 0) _HadReflections = false; }
	sint			getMaxReflections() const { return _MaxReflections; }
	/// Enable realtime reflection on all water surfaces regardless of the per-shape artist flag.
	void			setForceReflections(bool force) { m_PlanStale = m_PlanStale || _ForceReflections != force; _ForceReflections = force; }
	bool			getForceReflections() const { return _ForceReflections; }
	/** Realtime reflection as a whole (default true). When false, no surface
	  * is reflection-capable: the shape flags, the reflection shape list and
	  * the force-all override are ignored, no reflection pass is selected,
	  * the manager lets go of its render targets, and every surface draws its legacy
	  * envmap look (shapes with the explicit calculated reflectivity option
	  * keep that look, since their envmap alpha may not be authored). */
	void			setEnabled(bool enabled);
	bool			getEnabled() const { return _Enabled; }
	/** Water shapes that are reflection-capable as if their artist flag were
	  * set, by shape file name (case-insensitive, '*' and '?' wildcards), for
	  * assets exported before the flag existed. Surfaces created before the
	  * call follow the new list too. */
	void			setReflectionShapes(const std::vector<std::string> &shapeNames);
	const std::vector<std::string> &getReflectionShapes() const { return _ReflectionShapes; }
	/// True when the shape file name matches the reflection shape list.
	bool			isReflectionShape(const std::string &shapeName) const;
	/// Changes on every setReflectionShapes() call; surfaces cache their match against it.
	uint32			getReflectionShapesVersion() const { return _ReflectionShapesVersion; }
	/** A reflection-capable surface that gets no reflection pass (budget,
	  * admission, no passes) draws the scene's water envmap instead of its
	  * own envmap (default false): the envmap the application renders the
	  * sky into (CScene::setWaterEnvMap), when the scene has one. Only with
	  * the calculated reflectivity of the water shader, seen from above. */
	void			setEnvMapFallback(bool envMapFallback) { m_PlanStale = m_PlanStale || m_EnvMapFallback != envMapFallback; m_EnvMapFallback = envMapFallback; }
	bool			getEnvMapFallback() const { return m_EnvMapFallback; }
	/// Render reflections at half resolution (default true)
	void			setHalfRes(bool halfRes) { m_PlanStale = m_PlanStale || _HalfRes != halfRes; _HalfRes = halfRes; }
	bool			getHalfRes() const { return _HalfRes; }
	/// Round fixed reflection render target allocations down to powers of two, bounds memory (default true)
	void			setPow2(bool pow2) { m_PlanStale = m_PlanStale || _Pow2 != pow2; _Pow2 = pow2; }
	bool			getPow2() const { return _Pow2; }
	/** Fixed render target allocation from the window size with an active
	  * sub-region (default true, avoids per-frame reallocation stutter).
	  * When false, targets are allocated at the active size (dynamic mode). */
	void			setFixedSize(bool fixedSize) { m_PlanStale = m_PlanStale || _FixedSize != fixedSize; _FixedSize = fixedSize; }
	bool			getFixedSize() const { return _FixedSize; }
	/** Maximum number of reflection render target textures per view (eye).
	  * In fixed-size mode the passes' active sub-regions are packed as tiles
	  * into shared textures (a view's tiles never mix with another view's),
	  * so several water planes can reflect without one allocation each; when
	  * the budget is full, tiles shrink to fit, the planes with the least
	  * water on screen first, and a plane whose tile has no room at the
	  * smallest tile size gets no reflection pass in that frame (its surfaces
	  * draw as reflection-capable surfaces without a pass do).
	  * -1 = as many textures as needed (default). Ignored in dynamic mode
	  * (one texture per pass). */
	void			setMaxTextures(sint maxTextures) { m_PlanStale = m_PlanStale || _MaxTextures != maxTextures; _MaxTextures = maxTextures; }
	sint			getMaxTextures() const { return _MaxTextures; }
	/** Select the current view (eye), default 0. Reflections are rendered
	  * and published per view: stereo render loops set the view before each
	  * eye's reflection passes and before each eye's scene render, so that
	  * every eye reflects from its own camera. Plane selection and render
	  * target sub-region sizing are shared across views (stats are merged
	  * from all views' scene renders); only the mirrored camera and the
	  * render target contents are per-view. */
	void			setCurrentView(uint view) { _CurrentView = view; m_FrameViews = std::max(m_FrameViews, view + 1); }
	uint			getCurrentView() const { return _CurrentView; }
	// clang-format on
	// @}

	/** Report a visible water surface. Called by CWaterModel during the
	 * main scene render. Screen coordinates are in [0,1] of the main
	 * camera viewport. The world XY vertices of the visible water polygon
	 * on the plane are used to validate the reuse of a cached reflection
	 * between frames. */
	void			reportVisibleSurface(float planeZ, float screenArea,
						const NLMISC::CVector2f &screenMin, const NLMISC::CVector2f &screenMax,
						bool shapeAllows,
						const std::vector<NLMISC::CVector2f> *worldPoints = nullptr,
						float reflectionWobble = 0.f);

	/// \name Reflection render passes
	// @{
	/** Select the water planes to reflect this frame (consumes the merged
	 * stats from the last main render, see planFrame()). Returns the number
	 * of reflection passes to render. Call it, and CScene::updateWaterEnvMaps()
	 * when it comes first, with the scene camera (local matrix and frustum,
	 * cluster system) set up for the frame: in a stereo
	 * render loop the camera with the clipping frustum of all its views,
	 * before the camera of a view is set up and the count handed to the
	 * loop driver (IStereoDisplay::setSceneReflectionPasses); each pass may
	 * then be rendered once per view. In fixed-size mode the passes get
	 * their tiles here, the same in every view, sized for the scene
	 * viewport as it is at the call that plans the frame (this one, or
	 * CScene::updateWaterEnvMaps() before it; where that is the last frame's, the
	 * tiles have the resolution that fitted the last frame); a plane
	 * whose tile finds no room is not among the passes. For each pass,
	 * set the current
	 * view, call beginPass(), render the scene content through the
	 * caller's own render logic, then endPass(); finish the frame with
	 * endPasses() (safe to call when zero passes were returned). */
	uint			beginPasses();
	/** Plan the frame, once per frame of the scene (again after a setter of
	  * the plan): the water models the scene camera sees, the passes, and
	  * whether water in view draws the scene water envmap. Called by
	  * beginPasses() and by CScene::updateWaterEnvMaps(), whichever comes
	  * first; endPasses() lets the next beginPasses() plan anew. */
	void			planFrame();
	/** True when water the scene camera sees in this frame draws the scene
	  * water envmap (a reflection-capable surface without its pass with the
	  * envmap fallback, or a shape that draws it), as planFrame() found. */
	bool			needsSceneWaterEnvMap() const { return m_NeedsSceneWaterEnvMap; }
	/** Plan the frame again at the next call, with the same stats of the
	  * last main render (a setting the plan depends on changed). */
	void			invalidatePlan() { m_PlanStale = true; }
	/** Set up reflection pass 'pass' for the current view: saves the scene
	  * camera and driver state, binds the render target (cleared on its
	  * first pass of the frame), restricts rendering to the pass's tile,
	  * sets the scene camera to the current scene camera mirrored across
	  * the water plane and enables the water clip plane. The pass state
	  * (reflected view matrix, sub-frustum, UV scale and bias — the active
	  * viewport is (UVBias.U, UVBias.V, UVScale.U, UVScale.V) of the render
	  * target) is returned in 'out' for the caller's own drawing. */
	void			beginPass(uint pass, CActiveReflection &out);
	/** Publish the reflection rendered by pass 'pass' for the current view
	  * and restore the scene camera and driver state. */
	void			endPass(uint pass);
	/// End the frame's reflection passes.
	void			endPasses();
	// @}

	/// \name Queries during the main render (all for the current view)
	// @{
	// clang-format off
	/// Returns the active reflection for the given plane height, or NULL. Valid until a pass of the view ends or the passes begin again.
	const CActiveReflection	*getActiveReflection(float planeZ) const;
	/// Returns the active reflection by index (0..getNumActiveReflections()-1), or NULL. For debug display.
	const CActiveReflection	*getActiveReflectionByIndex(uint index) const;
	bool			hasActiveReflections() const { const CView *v = currentView(); return v && !v->Active.empty(); }
	uint			getNumActiveReflections() const { const CView *v = currentView(); return v ? (uint)v->Active.size() : 0; }
	/// True while the manager is rendering a reflection pass (guards recursion and stat collection).
	bool			isRenderingReflection() const { return _InReflectionRender; }
	/// During a reflection pass, the scene's camera that the pass mirrors. NULL outside a pass.
	CCamera			*getMirroredCamera() const { return _InReflectionRender ? _SaveCam : nullptr; }
	/** Water clip plane variants during a reflection pass. Static geometry
	  * clips slightly below the surface (bump-perturbed lookups at the
	  * waterline must not sample the clip void); entities clip exactly at
	  * the surface (the bias would show their submerged parts in the
	  * reflection); the far landscape clips well below it (at the horizon
	  * the thin static band still leaves a void bleed — deeper terrain
	  * fills it, and distant underwater terrain is visually correct there). */
	enum TClipBias
	{
		ClipBiasStatic = 0,	// plane 0, WATER_REFLECTION_CLIP_BIAS below the surface
		ClipBiasEntity = 1,	// plane 1, exactly at the surface
		ClipBiasFar = 2		// plane 2, WATER_REFLECTION_FAR_CLIP_BIAS below the surface
	};
	/** During a reflection pass, select which clip bias variant subsequent
	  * draws use (skeleton models bracket their draws with the entity
	  * variant, the landscape far passes with the far variant). No-op
	  * outside reflection passes. */
	void			selectClipBias(IDriver *drv, TClipBias bias);
	/// World-space clip bias below the surface used by the far landscape variant
	static float	getFarClipBias();
	/// When a reflection pass is rendering, returns true and sets planeZ to its water plane height.
	bool			getRenderingReflectionPlaneZ(float &planeZ) const { if (!_InReflectionRender) return false; planeZ = _CurrentPassPlaneZ; return true; }
	/** True while ANY scene's reflection pass is rendering. Content that
	  * lives in auxiliary scenes rendered into a reflection (e.g. the sun
	  * flare in the sky scene) must check this rather than its own scene's
	  * manager. */
	static bool		isAnyRenderingReflection() { return _AnyReflectionRenderCount != 0; }
	/** True when water models should compute and report visibility stats:
	  * the app has opted in by calling renderReflections() at least once,
	  * reflections aren't disabled, and no reflection pass is rendering. */
	bool			wantsSurfaceReports() const { return _CollectionArmed && _Enabled && _MaxReflections != 0 && !_InReflectionRender; }
	/** True once any reflection has been rendered. Used to keep the shared
	  * water vertex buffer format stable (with the reflection UV channel)
	  * instead of reallocating it whenever reflections toggle on and off. */
	bool			needsPlanarUVs() const { return _HadReflections; }
	// clang-format on
	// @}

	/// Release render targets and the internal camera (driver reset / scene teardown).
	void			release();

	/// Called by CWaterModel::initModel(): the water models the frame plan tests against the scene camera.
	void			addWaterModel(CWaterModel *model, CFastPtrListNode *node) { m_WaterModels.insert(model, node); }

private:
	// Quantize a plane height to a bucket key (1/16 m resolution)
	static sint32	planeKey(float z) { return (sint32)floorf(z * 16.f + 0.5f); }

	// Per-plane visibility stats collected during the main render
	// clang-format off
	struct CPlaneStats
	{
		sint32				Key;		// planeKey of PlaneZ
		float				PlaneZ;
		float				Area;		// summed projected screen area
		NLMISC::CVector2f	Min, Max;	// united screen AABB, [0,1]
		std::vector<NLMISC::CVector2f> WorldPoints;	// world XY vertices of the visible water on the plane
		bool				HasWorldPoints;	// WorldPoints cover every surface reported for the plane
		bool				Allowed;	// at least one reflection-capable surface (artist flag or reflection shape list)
		float				Wobble;		// max bump-induced reflection UV offset of this plane (atlas UV)
	};
	// clang-format on

	// One reflection render target texture. In fixed mode it holds the tiles
	// of the view's passes, see planTiles.
	// clang-format off
	struct CSlot
	{
		NLMISC::CSmartPtr<ITexture>	Texture;
		uint						AllocW, AllocH;
		bool						Touched;				// (re)allocated + cleared this frame
		CSlot() : AllocW(0), AllocH(0), Touched(false) {}
	};
	// clang-format on

	// The tile of a pass in the textures of every view (fixed mode), in pixels
	struct CTile
	{
		uint Slot;
		uint X, Y, W, H;
		CTile()
		    : Slot(0)
		    , X(0)
		    , Y(0)
		    , W(0)
		    , H(0)
		{
		}
	};

	// A reflection published for the main render, with the key of its plane
	struct CPublishedReflection
	{
		sint32 Key;
		CActiveReflection Refl;
		CTile Tile;	// tile geometry the reflection was rendered into
	};

	// Per-view (per-eye) reflection state. The camera and frustum are those
	// of the view's main render when the cached reflections were rendered;
	// the cache is only reused for a single view (see canReuseReflections).
	// clang-format off
	struct CView
	{
		std::vector<CPublishedReflection>	Active;	// published reflections for the current main render, in the order of their keys
		std::vector<CSlot>					Slots;
		NLMISC::CMatrix						Camera;	// main camera matrix of the cached reflection
		CFrustum							Frustum;	// main camera frustum of the cached reflection
	};
	// clang-format on

	// Selected state for one reflection pass (one plane, rendered per view)
	// clang-format off
	struct CPassData
	{
		sint32				Key;
		CPlaneStats			Stats;
		CTile				Tile;	// fixed mode, set by planTiles
		uint				MarginW, MarginH;	// base wobble margin in tile pixels (atlas margin >= Wobble)
		CActiveReflection	Refl;	// filled by beginPass, published by endPass
	};
	// clang-format on

	// The stats of a plane in a list, or NULL. The lists of planes are plain
	// lists that keep their memory from frame to frame: a frame has a handful
	// of planes.
	static CPlaneStats *findPlane(std::vector<CPlaneStats> &planes, sint32 key);
	// Add a surface to the stats of its plane in a list: areas are summed,
	// boxes united, world points appended
	static void mergeSurface(std::vector<CPlaneStats> &planes, float planeZ, float screenArea,
	    const NLMISC::CVector2f &screenMin, const NLMISC::CVector2f &screenMax, bool shapeAllows,
	    float reflectionWobble, const std::vector<NLMISC::CVector2f> *worldPoints = nullptr);

	// The water models the scene camera sees now: their planes into
	// m_PlanStats, the models into m_SeenWater
	void testCameraView();
	// From the clusters of m_CameraClusters, the views through the portals
	// into the RootCluster, into m_RootPyramids
	void walkCameraClusters(NLMISC::CVector &camPos);
	// The passes of the frame (fixed mode: with their tiles), from the planes
	// the camera sees and the planes of the last main render
	void selectPasses();
	// Whether the reflection atlas rendered on a previous frame can be used
	// again this frame: same plan/tiles/view, within the staleness cap, and the
	// water still reprojects inside the motion threshold and cached tiles.
	bool canReuseReflections(IDriver *drv) const;
	// Re-aim the sampling view of the reused reflections at the current
	// mirrored camera position (keeping the cached tile camera orientation).
	void updateReusedReflectionSampling();
	// True when the reflection plan should include the extra tile guard
	// margins for reuse: only when reuse can actually run (enabled, Vulkan,
	// fixed-size single-view atlas, not forced).
	bool usesReuseGuardMargins(IDriver *drv) const;

	CCamera			*getReflCamera();
	const CView		*currentView() const { return _CurrentView < _Views.size() ? &_Views[_CurrentView] : nullptr; }
	CView			&ensureCurrentView();

	// Reflected-camera screen AABB of the water, clamped to [0,1], and the
	// reuse guard margins (screen fraction) for the current viewport.
	void computeReflectedBounds(const CPlaneStats &stats, float frustumLeft, float frustumRight,
	    float &minX, float &maxX, float &minY, float &maxY) const;
	void computeReuseGuardMargins(const CViewport &viewport, uint32 winW, uint32 winH,
	    float &guardH, float &guardV) const;
	// Fixed-size reflection allocation for the window and guard margins.
	void computePassAllocation(const CViewport &viewport, uint32 winW, uint32 winH,
	    float guardH, float guardV, uint32 &allocW, uint32 &allocH) const;
	// Size a pass's tile so its pixel margin around the rendered water+guard
	// leaves Wobble atlas UV (pMargin / alloc) inside the tile. With
	// fixedAllocW/H nonzero the tile is clamped to that fixed allocation; zero
	// solves a dynamic per-pass allocation equal to the tile.
	bool computePassTileSize(const CPlaneStats &stats, float frustumLeft, float frustumRight,
	    const CViewport &viewport, uint32 winW, uint32 winH, float guardH, float guardV,
	    float wobble, uint32 fixedAllocW, uint32 fixedAllocH,
	    uint32 &tileW, uint32 &tileH, uint32 &marginW, uint32 &marginH) const;
	// Sub-frustum bounds (in reflected screen [0,1] units) for the final tile
	// size and its pixel margins.
	void computePassBounds(const CPlaneStats &stats, float frustumLeft, float frustumRight,
	    float guardH, float guardV, uint32 tileW, uint32 tileH, uint32 marginW, uint32 marginH,
	    float &minX, float &maxX, float &minY, float &maxY) const;

	// Give every pass of the frame its tile (fixed mode), for a viewport.
	// The tiles are placed together, by size, each as low as it goes in the
	// first texture with room for it (CRectBinPacker). When no texture
	// has room and no new one may be opened, the tiles shrink, those of the
	// later passes first; a pass whose tile has no room at the smallest size
	// is taken out of the frame's passes.
	void planTiles(const CViewport &viewport, uint32 winW, uint32 winH);

	// clang-format off
	CScene								*_Scene;
	sint								_MaxReflections;
	sint								_MaxTextures;
	bool								_ForceReflections;
	bool								_Enabled;
	bool								m_EnvMapFallback;
	std::vector<std::string>			_ReflectionShapes;	// lower case file name patterns
	uint32								_ReflectionShapesVersion;
	bool								_HalfRes;
	bool								_Pow2;
	bool								_FixedSize;
	bool								_InReflectionRender;
	bool								_CollectionArmed;
	bool								_HadReflections;
	float								_CurrentPassPlaneZ; // water plane height of the pass being rendered
	uint								_CurrentView;

	std::vector<CPlaneStats>			_Collected;	// stats from the current main render, merged across views
	std::vector<CPlaneStats>			m_FrameStats;	// the stats that planFrame took from _Collected
	CFastPtrList<CWaterModel>			m_WaterModels;	// the water models of the scene
	uint64								m_PlanFrameId;	// the frame of the plan in _Passes, or none (see planFrame)
	bool								m_PlanStale;	// a setting of the plan changed: plan again, with the same stats
	uint								m_PlanRevision;	// incremented when a setting changed the plan (not on a new frame's stats)
	bool								m_NeedsSceneWaterEnvMap;
	uint								m_FrameViews;	// the views set during the frame (setCurrentView)
	uint								m_LastFrameViews;	// the views of the main render the stats come from
	std::vector<CPlaneStats>			m_PlanStats;	// the camera's planes, then the planes only the main render reported
	std::vector<CWaterModel *>			m_SeenWater;	// the water models the camera sees, valid during planFrame
	std::vector<NLMISC::CPlane>			m_CameraPyramid;	// working memory of testCameraView
	NLMISC::CPolygon					m_CameraPoly;	// idem
	NLMISC::CPolygon					m_OpeningPoly;	// idem
	std::vector<NLMISC::CVector2f>		m_ScreenWorldPoints;	// idem
	std::vector<CCluster *>				m_CameraClusters;	// idem
	std::vector<NLMISC::CPlane>			m_WalkPyramid;	// idem
	std::vector<std::vector<NLMISC::CPlane> >	m_RootPyramids;	// the views into the RootCluster of a camera in a cluster, slots keep their memory
	uint								m_NumRootPyramids;
	std::vector<std::pair<float, sint32> >	m_Candidates;	// working list of beginPasses, kept for its memory
	std::vector<CView>					_Views;		// per-view published reflections and render targets
	std::vector<sint32>					_PrevAdmitted; // hysteresis: planes admitted last frame
	std::vector<CPassData>				_Passes;	// selected passes between beginPasses and endPasses
	// Snapshot of the plan the cached reflections were rendered with, for
	// canReuseReflections: plan/settings revision, tile layout, time.
	bool								m_CacheValid;
	NLMISC::TTime							m_CacheTime;
	uint								m_CacheRevision;
	bool								m_CacheReuseGuard;
	uint								m_CacheTileSlots;
	uint								m_CacheTileAllocW, m_CacheTileAllocH;
	std::vector<sint32>					m_CachePlanKeys;
	std::vector<CTile>					m_CachePlanTiles;
	bool								m_PassesFixedSize;	// the allocation mode of these passes, as beginPasses found it
	bool								m_PlanReuseGuard;	// the plan's tiles carry reuse guard margins
	float								m_PlanGuardH, m_PlanGuardV; // reuse guard margins (screen fraction) of the plan
	uint								m_TileSlots;	// fixed mode: the textures per view that their tiles are in
	uint								m_TileAllocW, m_TileAllocH;	// fixed mode: the size of these textures
	CRectBinPacker						m_TilePacker;	// places the tiles; kept for its working memory
	std::vector<CPackRect>				m_TileRects;	// the list it places, kept for the same
	CCamera								*_ReflCamera;

	static uint							_AnyReflectionRenderCount; // reflection passes rendering, across all scenes

	// state saved across one reflection pass (beginPass..endPass)
	CCamera								*_SaveCam;
	CViewport							_SaveSceneViewport;
	NLMISC::CSmartPtr<ITexture>			_SaveRenderTarget;
	CViewport							_SaveDrvViewport;
	// clang-format on

}; /* class CWaterReflectionManager */

} /* namespace NL3D */

#endif /* #ifndef NL3D_WATER_REFLECTION_MANAGER_H */

/* end of file */
