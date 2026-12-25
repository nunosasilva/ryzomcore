// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2020  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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
#include "mesh_camera_col_manager.h"
#include "precipitation_clip_grid.h"
#include "nel/3d/u_visual_collision_manager.h"
#include "nel/3d/u_shape_bank.h"
#include "nel/misc/hierarchical_timer.h"
#include "nel/misc/system_info.h"
#include "nel/3d/u_visual_collision_mesh.h"
#include "nel/3d/visual_collision_mesh.h"

using namespace NL3D;
using namespace NLMISC;
using namespace std;


// ***************************************************************************
CMeshCameraColManager	MeshCameraColManager;


// ***************************************************************************
extern UVisualCollisionManager		*CollisionManager;
extern UDriver						*Driver;


// ***************************************************************************
CMeshCameraColManager::CMeshCameraColManager()
{
	_Revision= 0;
}

// ***************************************************************************
static void	getInstanceCollisionMesh(NL3D::UInstanceGroup *ig, uint instance, UVisualCollisionMesh &colMesh, string &shapeName)
{
	shapeName= ig->getShapeName(instance);
	if (shapeName.empty())
		return;

	// well... get the actual name (not transformed)
	if (shapeName.find('.') == std::string::npos)
		shapeName += ".shape";

	// try to get the shape
	UShape shape= Driver->getShapeBank()->getShape(shapeName);
	// if found
	if(!shape.empty())
		shape.getVisualCollisionMesh(colMesh);
}

// ***************************************************************************
CMeshCameraColManager::~CMeshCameraColManager()
{
	if(!CollisionManager)
		return;

	// reset any remaining mesh
	TIgMap::iterator	it;
	for(it= _IgMap.begin();it!=_IgMap.end();it++)
	{
		CMeshGroup	&mg= it->second;
		for(uint i=0;i<mg.Meshs.size();i++)
		{
			CollisionManager->removeMeshCollision(mg.Meshs[i].Id);
		}
	}
	_IgMap.clear();
}

// ***************************************************************************
void CMeshCameraColManager::instanceGroupLoaded(NL3D::UInstanceGroup * /* ig */)
{
	// no op
}

// ***************************************************************************
void CMeshCameraColManager::instanceGroupAdded(NL3D::UInstanceGroup *ig)
{
	if(!ig)
		return;

	// TestYoyo
	/*CSimpleClock	clock;
	clock.start();*/

	// Build a list of Mesh to add to the collision manager
	CMeshGroup	mg;

	// for all instance of the ig
	for(uint i=0;i<ig->getNumInstance();i++)
	{
		string shapeName;
		UVisualCollisionMesh	colMesh;
		getInstanceCollisionMesh(ig, i, colMesh, shapeName);
		// if this mesh has a collision
		if(!colMesh.empty())
		{
			// get the instance matrix
			CMatrix	mat;
			ig->getInstanceMatrix(i, mat);

			// special code for matis serre. Use the same flags as for shadows
			bool	avoidCollisionInside= ig->dontCastShadowForInterior(i);
			bool	avoidCollisionOutside= ig->dontCastShadowForExterior(i);
			// very special patch for the matis serre (grrrrrrrrrrrrr)
			avoidCollisionOutside= avoidCollisionOutside || toLowerAscii(shapeName)== "ma_serre_interieur.shape";

			// then send the result to the collision manager, and keep the mesh col id if succeed
			CMeshCol	mesh;
			mesh.Id= CollisionManager->addMeshInstanceCollision(colMesh, mat, avoidCollisionInside, avoidCollisionOutside);
			mesh.Instance= i;
			mesh.AvoidInside= avoidCollisionInside;
			mesh.AvoidOutside= avoidCollisionOutside;
			mesh.AtIg= true;
			if(mesh.Id)
				mg.Meshs.push_back(mesh);
		}
	}

	// if mesh group not empty, append to the map (for future remove)
	if(!mg.Meshs.empty())
	{
		// should not be present
		nlassert(_IgMap.find(ig)==_IgMap.end());
		// insert
		_IgMap[ig]= mg;
	}

	// TestYoyo
	/*clock.stop();
	double freq = (double) CSystemInfo::getProcessorFrequency(false);
	double msPerTick = 1000 / (double) freq;
	nlinfo("IG Camera Added: {%x, %d}: %.3f ms", (uint32)ig, ig->getNumInstance(), msPerTick * clock.getNumTicks());*/
}

// ***************************************************************************
void CMeshCameraColManager::instanceGroupRemoved(NL3D::UInstanceGroup *ig)
{
	// find the ig in the map
	TIgMap::iterator	it= _IgMap.find(ig);
	if(it!=_IgMap.end())
	{
		// TestYoyo
		/*CSimpleClock	clock;
		clock.start();*/

		// remove the mesh collision from the manager
		CMeshGroup	&mg= it->second;
		for(uint i=0;i<mg.Meshs.size();i++)
		{
			CollisionManager->removeMeshCollision(mg.Meshs[i].Id);
			_ApartIds.erase(mg.Meshs[i].Id);
			_LeftMeshs.erase(TLeftMap::key_type(ig, mg.Meshs[i].Instance));
			//HeightGrid.removeCollisionMesh(mg.Meshs[i]);
		}
		// remove
		_IgMap.erase(it);

		// TestYoyo
		/*clock.stop();
		double freq = (double) CSystemInfo::getProcessorFrequency(false);
		double msPerTick = 1000 / (double) freq;
		nlinfo("IG Camera Removed: %.3f ms", msPerTick * clock.getNumTicks());*/
	}
}

// ***************************************************************************
uint CMeshCameraColManager::CMeshGroup::find(uint instance) const
{
	uint	i= 0;
	while(i<Meshs.size() && Meshs[i].Instance!=instance)
		i++;
	return i;
}

// ***************************************************************************
uint32 CMeshCameraColManager::getCollisionId(NL3D::UInstanceGroup *ig, uint instance) const
{
	TIgMap::const_iterator	it= _IgMap.find(ig);
	if(it==_IgMap.end())
		return 0;
	const uint	i= it->second.find(instance);
	if(i==it->second.Meshs.size())
		return 0;
	const CMeshCol	&mesh= it->second.Meshs[i];
	return (CollisionManager->isPlayerInside() ? mesh.AvoidInside : mesh.AvoidOutside) ? 0 : mesh.Id;
}

// ***************************************************************************
void CMeshCameraColManager::setInstanceCollision(NL3D::UInstanceGroup *ig, uint instance, bool shown, const NLMISC::CMatrix *world, bool apart)
{
	TIgMap::iterator	it= _IgMap.find(ig);
	if(it==_IgMap.end())
		return;
	CMeshGroup	&mg= it->second;
	const uint	i= mg.find(instance);
	if(i==mg.Meshs.size())
		return;
	CMeshCol	&mesh= mg.Meshs[i];
	// already where it is asked
	if((!shown && !mesh.Id) || (shown && !world && mesh.Id && mesh.AtIg))
		return;

	if(mesh.Id)
	{
		CollisionManager->removeMeshCollision(mesh.Id);
		_ApartIds.erase(mesh.Id);
		mesh.Id= 0;
	}
	_Revision++;

	string shapeName;
	UVisualCollisionMesh	colMesh;
	getInstanceCollisionMesh(ig, instance, colMesh, shapeName);
	CMatrix	mat;
	ig->getInstanceMatrix(instance, mat);
	if(!shown || apart)
	{
		CLeftMesh	&left= _LeftMeshs[TLeftMap::key_type(ig, instance)];
		left.WorldMatrix= mat;
		left.WorldBBox= colMesh.getMeshPtr()->computeWorldBBox(mat);
	}
	else
		_LeftMeshs.erase(TLeftMap::key_type(ig, instance));
	if(!shown)
		return;

	if(world)
		mat= *world;
	// the new id is the one instanceGroupRemoved frees
	mesh.Id= CollisionManager->addMeshInstanceCollision(colMesh, mat, mesh.AvoidInside, mesh.AvoidOutside);
	mesh.AtIg= world==NULL;
	if(apart && mesh.Id)
		_ApartIds.insert(mesh.Id);
}

// ***************************************************************************
void CMeshCameraColManager::getLeftMeshs(const NLMISC::CAABBox &box, std::vector<NL3D::UVisualCollisionManager::CMeshInstanceColInfo> &dest) const
{
	dest.clear();
	for(TLeftMap::const_iterator it= _LeftMeshs.begin();it!=_LeftMeshs.end();it++)
	{
		if(!it->second.WorldBBox.intersect(box))
			continue;
		string shapeName;
		UVisualCollisionManager::CMeshInstanceColInfo	info;
		getInstanceCollisionMesh(it->first.first, it->first.second, info.Mesh, shapeName);
		info.WorldMatrix= &it->second.WorldMatrix;
		info.WorldBBox= &it->second.WorldBBox;
		dest.push_back(info);
	}
}

