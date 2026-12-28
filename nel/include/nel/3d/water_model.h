// NeL - MMORPG Framework <http://dev.ryzom.com/projects/nel/>
// Copyright (C) 2010  Winch Gate Property Limited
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

#ifndef NL_WATER_MODEL_H
#define NL_WATER_MODEL_H

#include "nel/misc/types_nl.h"
#include "nel/misc/polygon.h"
#include "nel/3d/u_water.h"
//
#include "nel/3d/transform_shape.h"
#include "nel/3d/material.h"
#include "nel/3d/vertex_buffer.h"
#include "nel/3d/texture_emboss.h"
#include "nel/3d/driver.h"
#include "nel/3d/water_reflection_manager.h"


namespace MISC
{
	class CVector;
}

namespace NL3D {


class CWaterPoolManager;
class CWaterShape;
class IDriver;
class CVertexBufferReadWrite;

/**
 * A water surface
 *
 * In order to get precise reflections, we tesselate the shape by projecting it on screen, and by subdividing it by a fixed size grid.
 * For each grid cell :
 * - if it is entirely inside the projected shape, it is displayed as it
 * - if is outside,  no-op
 * - when it intersect the projected shape border, we generate some triangles by clipping the grid cell against the projected shape
 *
 * \author Nicolas Vizerie
 * \author Nevrax France
 * \date 2001
 */
class CWaterModel : public CTransformShape
{
public:
	/// ctor
	CWaterModel();

	// dtor
	~CWaterModel() NL_OVERRIDE;

	// to call the first time after the shape & the matrix  has been set
	void init()
	{
		updateDiffuseMapMatrix(true);
	}

	// register this model
	static void registerBasic();
	static CTransform *creator() { return new CWaterModel; }

	// get default tracks
	virtual ITrack* getDefaultTrack (uint valueId) NL_OVERRIDE;

	/// inherited from UWaterInstance
	virtual uint32	getWaterHeightMapID() const;

	/// inherited from UWaterInstance
	virtual float	getHeightFactor() const;

	/// inherited from UWaterInstance
	virtual float   getHeight(const NLMISC::CVector2f &pos);

	/// inherited from UWaterInstance
	virtual float   getAttenuatedHeight(const NLMISC::CVector2f &pos, const NLMISC::CVector &viewer);

	/// \name CTransform traverse specialisation
	// @{
	virtual void	traverseRender() NL_OVERRIDE;
	virtual	bool	clip() NL_OVERRIDE;
	// @}

	/// Implement the initModel method: link to the water models of the reflection manager.
	virtual void	initModel() NL_OVERRIDE;

	// get num wanted vertices for current frame (& precache clipped triangles)
	uint getNumWantedVertices();

	// fill vertex buffer with this shape datas, and returns pointer to next free location
	uint fillVB(void *dataStart, uint startTri, IDriver &drv);

	// setup vertex buffer before render; planarUVs adds a TexCoord0 channel
	// for realtime planar reflection UVs on the water-shader path
	static void setupVertexBuffer(CVertexBuffer &vb, uint numWantedVertices, IDriver *drv, bool baseChannelUVs);
	/** True when this surface wants the per-vertex reflectivity base channel
	  * in the water VB: reflection-capable shapes (fallback continuity) and
	  * shapes flagged for calculated reflectivity over the artist envmap. */
	bool wantsCalcReflectivityUVs() const;
	/** True when this surface may use a realtime planar reflection, and
	  * keeps the calculated reflectivity when it falls back to its envmap
	  * (the legacy look while the scene water envmap of the fallback is not up
	  * to date, see CWaterShape::enableEnvMapCalcReflectivity()):
	  * reflection is enabled in the scene, and the shape has the artist flag,
	  * matches the scene's reflection shape list, or the force-all override
	  * is on. */
	bool isReflectionCapable() const;
	/** True when this surface reports its plane for a realtime reflection to
	  * a view with this projection and camera height: perspective and not
	  * the forced simple render, reflection-capable, the camera above the
	  * surface. */
	bool wantsReflection(bool perspective, float camZ) const;
	/** True when the surface draws (or keeps rendered, seen from below) the
	  * scene water envmap for a view with this projection and camera height,
	  * whether its plane has a reflection pass, and on the water shader path
	  * or not: the rule of the draws, for the frame plan of the reflection
	  * manager. */
	bool wantsSceneWaterEnvMap(bool perspective, float camZ, bool hasPass, bool shaderPath) const;
	/** True when the surface is in a view with this world pyramid as the
	  * clip traversal would draw it (shape, render filter, hierarchy
	  * visibility, a computed world matrix), with its clipped polygon. */
	bool isInView(const std::vector<NLMISC::CPlane> &worldPyramid, NLMISC::CPolygon &clippedPoly) const;
	/** The area and box in [0,1] of the view of a clipped polygon of the
	  * surface, for a view matrix and frustum, and its world XY vertices. */
	void computeScreenSurface(const NLMISC::CPolygon &clippedPoly, const NLMISC::CMatrix &viewMat, const CFrustum &frustum,
	    float &area, NLMISC::CVector2f &screenMin, NLMISC::CVector2f &screenMax,
	    std::vector<NLMISC::CVector2f> &worldPoints) const;
	/** Maximum reflection UV perturbation of this surface's water bump map,
	  * in reflection texture UV units (CTextureBump normalization factor;
	  * 1 for a missing/non-bump map, matching the water shader default). */
	float getReflectionUvWobble();
	/** Lets the shared water material drop the last realtime reflection
	  * texture it holds, so that freed render targets are released at once
	  * (every water draw sets that stage again before use). */
	static void releasePlanarReflectionTexture();

	// For Debug purpose
	void	debugDumpMem(void* &clippedPolyBegin, void* &clippedPolyEnd);
	void	debugClearClippedPoly();

protected:
	friend class CWaterShape;
	void setupMaterialNVertexShader(IDriver *drv, CWaterShape *shape, const NLMISC::CVector &obsPos, bool above, float zHeight);
	//
	void setupSimpleRender(CWaterShape *shape, const NLMISC::CVector &obsPos, bool above);
	// compute the clipped poly for cards that have vertex shaders
	void computeClippedPoly(const std::vector<NLMISC::CPlane> &worldPyramid, NLMISC::CPolygon &clippedPoly) const;
	// the calculated reflectivity over the envmap, on the water shader path
	bool drawsCalcReflectivity(bool above, bool planar) const;
	// a reflection-capable surface draws the scene water envmap in place of its pass (from above, with the
	// calculated reflectivity), or keeps it rendered (from below)
	bool usesEnvMapFallback(bool above, bool calcReflectivity) const;
	// the shape (or the scene's force flag) draws the scene water envmap in place of its own envmap
	bool usesShapeSceneEnvMap(bool above) const;
	// simple rendering version
	//void doSimpleRender(IDriver *drv);
private:
	static NLMISC::CRefPtr<IDriver> _CurrDrv;
	CSmartPtr<CTextureEmboss> _EmbossTexture;
	// Matrix to compute uv of diffuse map
	NLMISC::CVector2f		  _ColorMapMatColumn0, _ColorMapMatColumn1, _ColorMapMatPos;
	uint64					  _MatrixUpdateDate;
	// vertex buffer for simple rendering
	static CMaterial		  _WaterMat; // STATIC GPU RESOURCE: Blocks multiple driver instances
	static CMaterial		  _SimpleWaterMat; // STATIC GPU RESOURCE: Blocks multiple driver instances
	// grid cells that are exactly inside the poly
	NLMISC::CPolygon2D::TRasterVect	 _Inside;
	sint							 _MinYInside;
	// water surface clipped by frustum
	NLMISC::CPolygon		   _ClippedPoly;
	// active realtime planar reflection for this surface's plane, or NULL
	// (set during getNumWantedVertices() — inside the render traversal,
	// where the traversal camera state is fresh — from the scene's water
	// reflection manager; valid for the current render only)
	const CWaterReflectionManager::CActiveReflection *_PlanarReflection;
	// whether the shape matches the reflection shape list, as of list version
	// _ReflShapesVersion (recomputed when the scene's list changes)
	mutable uint32			   _ReflShapesVersion;
	mutable bool			   _ReflShapeListed;
	// link into the water models of the reflection manager
	CFastPtrListNode		   _ReflectionNode;
	// link into list of water model to display
public:
	CWaterModel **_Prev;
	CWaterModel *_Next;
private:
	// clipped tris of the shape after it has been projected on grid, all packed in a single vector
	std::vector<NLMISC::CVector2f> _ClippedTris;
	// for each clipped tri, gives it number of vertices
	std::vector<uint>		   _ClippedTriNumVerts;
	// vertex range into global vb for current render
	uint32					   _StartTri;
	uint32                     _NumTris;
public:
	// for use by CScene
	void unlink();
	void link();
private:
	void updateDiffuseMapMatrix(bool force = false);
	uint fillVBHard(void *dataStart, uint startIndex);
	uint fillVBSoft(void *dataStart, uint startIndex);
};

//=====================================================================================================================

/// This model can create wave where it is located. It has no display...
class CWaveMakerModel : public CTransformShape
{
	public:

	CWaveMakerModel();

	// register this model
	static void		registerBasic();

	static CTransform *creator() { return new CWaveMakerModel; }

	// get default tracks
	virtual ITrack* getDefaultTrack (uint valueId) NL_OVERRIDE;

	/// \name CTransform traverse specialisation
	// @{
	/** this do :
	 *  - call CTransformShape::traverseAnimDetail()
	 *  - perform perturbation
	 */
	virtual void	traverseAnimDetail() NL_OVERRIDE;
	// @}

protected:

	friend class	CWaveMakerShape;
	TAnimationTime  _Time;
	uint64          _LastFrameId; // avoid double-accumulation in stereo
};

// tmp for debug
extern uint8 *waterVBEnd;

} // NL3D


#endif // NL_WATER_MODEL_H

/* End of water_model.h */
