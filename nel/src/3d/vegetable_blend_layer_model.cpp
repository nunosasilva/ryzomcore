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

#include "std3d.h"

#include "nel/3d/vegetable_blend_layer_model.h"
#include "nel/3d/vegetable_manager.h"
#include "nel/3d/vegetable_sort_block.h"
#include "nel/3d/render_trav.h"
#include "nel/3d/clip_trav.h"
#include "nel/misc/debug.h"
#include "nel/misc/hierarchical_timer.h"
#include "nel/3d/scene.h"


using namespace NLMISC;

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

namespace NL3D {


// ***************************************************************************
void	CVegetableBlendLayerModel::registerBasic()
{
	CScene::registerModel(VegetableBlendLayerModelId, TransformId, CVegetableBlendLayerModel::creator);
}


// ***************************************************************************
CVegetableBlendLayerModel::CVegetableBlendLayerModel()
{
	VegetableManager = nullptr;
	_BatchValid= false;
	_BatchDriver= nullptr;
	NL_SET_IB_NAME(_BatchIndices, "CVegetableBlendLayerBatch");

	// The model must always be renderer in transparency pass only.
	setTransparency(true);
	setOpacity(false);

	// The model is of course renderable
	CTransform::setIsRenderable(true);
}


// ***************************************************************************
void	CVegetableBlendLayerModel::setWorldPos(const CVector &pos)
{
	// setup directly the local matrix.
	_LocalMatrix.setPos(pos);

	// setup directly the world matrix.
	_WorldMatrix.setPos(pos);

}


// ***************************************************************************
void	CVegetableBlendLayerModel::render(IDriver *driver)
{
	H_AUTO( NL3D_Vegetable_Render );

	nlassert(VegetableManager);

	if(SortBlocks.empty())
		return;

	// A new driver/device cannot reuse the previous driver-side batch copy.
	if(_BatchDriver != driver)
	{
		_BatchIndices.deleteAllIndexes();
		_BatchValid= false;
		_BatchDriver= driver;
	}

	// Render SortBlocks of this layer
	//==================
	uint	rdrPass= NL3D_VEGETABLE_RDRPASS_UNLIT_2SIDED_ZSORT;

	// first time, activate the hard VB. Done before the render state: the
	// material setup requires an active vertex buffer on some drivers
	// (the GL3 driver selects programs from its vertex format), and the
	// previously active buffer may just have been destroyed (e.g. the
	// shared water vertex buffer reallocating on a format change).
	bool	precVBHardMode= true;
	CVegetableVBAllocator	*vbAllocator= &VegetableManager->getVBAllocatorForRdrPassAndVBHardMode(rdrPass, 1);
	vbAllocator->activate();

	// Setup VegetableManager renderState (like pre-setuped material)
	//==================
	VegetableManager->setupRenderStateForBlendLayerModel(driver);

	// Activate the VB again, now that the vertex program is active: the
	// classic GL driver picks the vertex array layout (fixed function or
	// vertex program attributes, v[9] of the vegetation) only when a VB is
	// activated. Without this, the blend layers draw with the fixed function
	// layout and the vegetation alpha/bend attributes are garbage.
	vbAllocator->activate();

	// profile
	CPrimitiveProfile	ppIn, ppOut;
	driver->profileRenderedPrimitives(ppIn, ppOut);
	uint	precNTriRdr= ppOut.NTriangles;

	// render from back to front the list setuped in CVegetableManager::render().
	// Every sort block of one layer normally shares the hard-mode vertex buffer:
	// merge their selected-quadrant indices in list order and issue one draw for
	// the layer. A layer mixing hard and soft sort blocks keeps the per-block
	// path so blend order across the two vertex buffers is unchanged.
	bool	sameHardMode= true;
	bool	firstHardMode= true;
	bool	hardMode= true;
	uint32	totalTriangles= 0;
	_BatchKeyScratch.clear();
	for(uint i=0; i<SortBlocks.size(); i++)
	{
		CVegetableSortBlock	*ptrSortBlock= SortBlocks[i];
		if(ptrSortBlock->_NTriangles == 0)
			continue;
		ptrSortBlock->ensureSortedQuadrant(ptrSortBlock->_QuadrantId);
		if(firstHardMode)
		{
			hardMode= ptrSortBlock->ZSortHardMode;
			firstHardMode= false;
		}
		else if(ptrSortBlock->ZSortHardMode != hardMode)
		{
			sameHardMode= false;
		}
		totalTriangles+= ptrSortBlock->_NTriangles;

		CBatchEntry	entry;
		entry.SortBlock= ptrSortBlock;
		entry.InstanceId= ptrSortBlock->getInstanceId();
		entry.Revision= ptrSortBlock->getRevision();
		entry.Quadrant= ptrSortBlock->_QuadrantId;
		entry.NTriangles= ptrSortBlock->_NTriangles;
		entry.HardMode= ptrSortBlock->ZSortHardMode;
		_BatchKeyScratch.push_back(entry);
	}

	if(sameHardMode && totalTriangles != 0)
	{
		if(hardMode != precVBHardMode)
		{
			CVegetableVBAllocator	*layerAllocator= &VegetableManager->getVBAllocatorForRdrPassAndVBHardMode(rdrPass, hardMode);
			layerAllocator->activate();
			precVBHardMode= hardMode;
		}

		bool	cacheHit= _BatchValid && _BatchKey.size() == _BatchKeyScratch.size() &&
			_BatchIndices.getFormat() == CIndexBuffer::Indices32 &&
			_BatchIndices.getNumIndexes() == totalTriangles * 3;
		for(size_t i=0; cacheHit && i<_BatchKey.size(); ++i)
			cacheHit= (_BatchKey[i] == _BatchKeyScratch[i]);

		if(!cacheHit)
		{
			const uint32	totalIndices= totalTriangles * 3;
			_BatchIndices.setFormat(CIndexBuffer::Indices32);
			_BatchIndices.setNumIndexes(totalIndices);
			{
				CIndexBufferReadWrite	ibaWrite;
				_BatchIndices.lock(ibaWrite);
				uint32	*dst= (uint32 *)ibaWrite.getPtr();
				for(uint i=0; i<SortBlocks.size(); i++)
				{
					CVegetableSortBlock	*ptrSortBlock= SortBlocks[i];
					const uint32	numIndices= ptrSortBlock->_NTriangles * 3;
					if(numIndices == 0)
						continue;
					CIndexBufferRead	ibaRead;
					ptrSortBlock->_SortedTriangleArray.lock(ibaRead);
					const uint32	*src= (const uint32 *)ibaRead.getPtr() + ptrSortBlock->_SortedTriangleIndices[ptrSortBlock->_QuadrantId];
					memcpy(dst, src, numIndices * sizeof(uint32));
					dst+= numIndices;
				}
			}
			_BatchKey.swap(_BatchKeyScratch);
			_BatchValid= true;
		}
		driver->activeIndexBuffer(_BatchIndices);
		driver->renderSimpleTriangles(0, totalTriangles);
	}
	else
	{
		_BatchValid= false;
		if(totalTriangles != 0)
		{
			// Mixed hard/soft layer: keep the original per-sort-block order.
			for(uint i=0; i<SortBlocks.size();i++)
			{
				CVegetableSortBlock	*ptrSortBlock= SortBlocks[i];
				if(ptrSortBlock->_NTriangles == 0)
					continue;

				// change of VertexBuffer (soft / hard) if needed.
				if(ptrSortBlock->ZSortHardMode != precVBHardMode)
				{
					// setup new VB for hardMode.
					CVegetableVBAllocator	*vbAllocator= &VegetableManager->getVBAllocatorForRdrPassAndVBHardMode(rdrPass, ptrSortBlock->ZSortHardMode);
					vbAllocator->activate();
					// prec.
					precVBHardMode= ptrSortBlock->ZSortHardMode;
				}

				driver->activeIndexBuffer(ptrSortBlock->_SortedTriangleArray);
				#ifdef NL_DEBUG
					nlassert(ptrSortBlock->_SortedTriangleArray.getFormat() == CIndexBuffer::Indices32);
				#endif
				driver->renderSimpleTriangles(
					ptrSortBlock->_SortedTriangleIndices[ptrSortBlock->_QuadrantId],
					ptrSortBlock->_NTriangles);
			}
		}
	}

	// add number of triangles rendered with vegetable manager.
	driver->profileRenderedPrimitives(ppIn, ppOut);
	VegetableManager->_NumVegetableFaceRendered+= ppOut.NTriangles-precNTriRdr;


	// refresh list now!
	// We must do it here, because if CVegetableManager::render() is no more called (eg: disabled),
	// then the blend layers models must do nothing.
	SortBlocks.clear();


	// Reset RenderState.
	//==================
	VegetableManager->exitRenderStateForBlendLayerModel(driver);

}


// ***************************************************************************
void	CVegetableBlendLayerModel::traverseRender()
{
	// Vegetation is excluded from water reflection renders (see
	// CLandscapeModel::traverseRender)
	if (getOwnerScene()->getWaterReflectionManager().isRenderingReflection())
		return;
	CRenderTrav		&rTrav= getOwnerScene()->getRenderTrav();
	render(rTrav.getDriver());
}


} // NL3D
