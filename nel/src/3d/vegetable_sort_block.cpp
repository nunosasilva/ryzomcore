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

#include "nel/3d/vegetable_sort_block.h"
#include "nel/3d/vegetable_manager.h"
#include "nel/3d/radix_sort.h"
#include "nel/misc/fast_floor.h"
#include "nel/misc/hierarchical_timer.h"


using namespace std;
using namespace NLMISC;

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

namespace NL3D
{


// sort triangles with 2 mm of precision. It leaves 64 m with an uint16, which is really sufficient :)
#define	NL3D_VEGETABLE_TRI_RADIX_KEY_PRECISION	512


// ***************************************************************************
static uint64	nextSortBlockInstanceId= 0;

// ***************************************************************************
CVegetableSortBlock::CVegetableSortBlock()
{
	ZSortHardMode= true;
	_NTriangles= 0;
	_NIndices= 0;
	_QuadrantId= 0;
	_Dirty= false;
	_UnderWater= false;
	_SortedQuadrant= -1;
	_InstanceId= ++nextSortBlockInstanceId;
	_Revision= 0;
	NL_SET_IB_NAME(_SortedTriangleArray, "CVegetableSortBlock");
}


// ***************************************************************************
// the struct to sort a triangle.
struct	CSortTri
{
	// index of the triangle. 32-bit: a dense ZSort block can exceed 65535
	// triangles, and the old uint16 silently wrapped in release.
	uint32	TriIndex;

	// QSort only.
	// distance.
	sint16	Dist;
	bool	operator<(const CSortTri &o) const
	{
		return Dist>o.Dist;
	}
};


// ***************************************************************************
void			CVegetableSortBlock::updateSortBlock(CVegetableManager &vegetManager)
{
	H_AUTO( NL3D_Vegetable_Update_SortBlock );

	// if nothing to update (ie instance added/deleted do not impact me).
	if(!_Dirty)
	{
		// nothing to do.
		return;
	}
	else
	{
		// Ok clean me now.
		_Dirty= false;
		++_Revision;
	}

	// compute number of triangles.
	_NTriangles= 0;
	CVegetableInstanceGroup		*ptrIg= _InstanceGroupList.begin();
	while(ptrIg)
	{
		// add only zsort rdrPass triangles.
		_NTriangles+= ptrIg->_RdrPass[NL3D_VEGETABLE_RDRPASS_UNLIT_2SIDED_ZSORT].NTriangles;

		// next Ig in the SortBlock
		ptrIg= (CVegetableInstanceGroup*)(ptrIg->Next);
	}
	// compute number of indices
	_NIndices= _NTriangles*3;
	_SortedQuadrant= -1;

	// if no triangles, clear and go
	if(_NTriangles == 0)
	{
		// reset the array of indices.
		_SortedTriangleArray.deleteAllIndexes();
		_ZSortIndices.clear();
		// bye
		return;
	}

	// Gather the raw indices once; the quadrant lists are sorted lazily when a
	// layer draws this block, so a band crossing no longer sorts 8 arrays for a
	// block the camera only views from one direction.
	_ZSortIndices.resize(_NIndices);
	uint32	*triIdxPtr= &_ZSortIndices[0];
	ptrIg= _InstanceGroupList.begin();
	while(ptrIg)
	{
		CVegetableInstanceGroup::CVegetableRdrPass	&vegetRdrPass= ptrIg->_RdrPass[NL3D_VEGETABLE_RDRPASS_UNLIT_2SIDED_ZSORT];
		nlassert(vegetRdrPass.HardMode == ZSortHardMode);
		CIndexBufferRead ibaRead;
		vegetRdrPass.TriangleIndices.lock (ibaRead);
		nlassert(ibaRead.getFormat() == CIndexBuffer::Indices32);
		const uint32		*triSrcPtr= (const uint32 *) ibaRead.getPtr();
		// add only zsort rdrPass triangles.
		for(uint i=0; i<vegetRdrPass.NTriangles*3; i++)
			*(triIdxPtr++)= *(triSrcPtr++);
		// next Ig in the SortBlock
		ptrIg= (CVegetableInstanceGroup*)(ptrIg->Next);
	}

	// else, re-allocate the array. All vegetation sorted arrays are 32-bit.
	// Keep only the permutation of the quadrant being drawn; the cache key in
	// CVegetableBlendLayerModel includes _QuadrantId and _Revision, so a
	// quadrant change rebuilds both the sorted array and the layer batch.
	_SortedTriangleArray.setFormat(CIndexBuffer::Indices32);
	_SortedTriangleArray.setNumIndexes(_NIndices);
	for(uint quadrant=0; quadrant<NL3D_VEGETABLE_NUM_QUADRANT; quadrant++)
		_SortedTriangleIndices[quadrant]= 0;

	// Diagnostic: track the largest ZSort block for RYZOM_VEG_VB_STATS.
	vegetManager.noteZSortTriangles(_NTriangles);
}

void			CVegetableSortBlock::ensureSortedQuadrant(uint quadrant)
{
	nlassert(quadrant < NL3D_VEGETABLE_NUM_QUADRANT);
	if(_NTriangles == 0 || _SortedQuadrant == (sint)quadrant)
		return;
	H_AUTO( NL3D_Vegetable_Update_SortBlock );

	// Fill sort keys for this quadrant from the instance groups in the same
	// order _ZSortIndices was gathered; TriIndex is the triangle ordinal.
	static	std::vector<CSortTri>	triSort;
	if(triSort.size() < _NTriangles)
		triSort.resize(_NTriangles);
	CSortTri	*triPtr= &triSort[0];
	uint		triId= 0;
	CVegetableInstanceGroup		*ptrIg= _InstanceGroupList.begin();
	while(ptrIg)
	{
		CVegetableInstanceGroup::CVegetableRdrPass	&vegetRdrPass= ptrIg->_RdrPass[NL3D_VEGETABLE_RDRPASS_UNLIT_2SIDED_ZSORT];
		for(uint i=0; i<vegetRdrPass.NTriangles; i++, triPtr++, triId++)
		{
			triPtr->Dist= ptrIg->_TriangleQuadrantOrders[quadrant][i];
			triPtr->TriIndex= triId;
		}
		ptrIg= (CVegetableInstanceGroup*)(ptrIg->Next);
	}
	sort(triSort.begin(), triSort.begin()+_NTriangles);

	CIndexBufferReadWrite ibaReadWrite;
	_SortedTriangleArray.lock (ibaReadWrite);
	nlassert(ibaReadWrite.getFormat() == CIndexBuffer::Indices32);
	uint32	*pIdx= (uint32 *)ibaReadWrite.getPtr();
	for(uint i=0; i<_NTriangles; i++)
	{
		const uint32	idTriIdx= triSort[i].TriIndex * 3;
		*pIdx++= _ZSortIndices[idTriIdx+0];
		*pIdx++= _ZSortIndices[idTriIdx+1];
		*pIdx++= _ZSortIndices[idTriIdx+2];
	}
	_SortedQuadrant= (sint)quadrant;
}



} // NL3D
