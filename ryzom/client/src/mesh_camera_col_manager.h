// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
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

#ifndef NL_MESH_CAMERA_COL_MANAGER_H
#define NL_MESH_CAMERA_COL_MANAGER_H

#include "nel/misc/types_nl.h"
#include "nel/misc/matrix.h"
#include "nel/misc/aabbox.h"
#include "nel/3d/u_visual_collision_manager.h"
#include "ig_enum.h"
#include <vector>
#include <map>
#include <set>


// ***************************************************************************
/**
 * Manager to Add Mesh to the collision manager for camera collision
 * \author Lionel Berenguier
 * \author Nevrax France
 * \date 2003
 */
class CMeshCameraColManager : public IIGObserver
{
public:

	/// Constructor
	CMeshCameraColManager();
	~CMeshCameraColManager();

	/** The world builder moves or hides an ig instance: its collision follows, at world, at the .ig's own matrix for
	 *	NULL, and none while not shown. An instance without a collision added here is left alone.
	 *	\param apart it is no longer where PACS has the floor it shows (isApart)
	 */
	void	setInstanceCollision(NL3D::UInstanceGroup *ig, uint instance, bool shown, const NLMISC::CMatrix *world, bool apart);
	/** The id of the instance's mesh in the collision manager; 0 while it has none, or while the camera collision leaves it
	 *	out for where the player is
	 */
	uint32	getCollisionId(NL3D::UInstanceGroup *ig, uint instance) const;
	/// for the id of a mesh in the collision manager (CMeshInstanceColInfo)
	bool	isApart(uint32 id) const {return _ApartIds.count(id) != 0;}
	/** The meshes that meet box of the instances that are not shown or apart, where the .ig has them: PACS keeps their
	 *	floors there. Of a dest only Mesh, WorldMatrix and WorldBBox are set, valid until the next setInstanceCollision.
	 */
	void	getLeftMeshs(const NLMISC::CAABBox &box, std::vector<NL3D::UVisualCollisionManager::CMeshInstanceColInfo> &dest) const;
	/// Counts the changes of setInstanceCollision
	uint32	getRevision() const {return _Revision;}

private:
	virtual void instanceGroupLoaded(NL3D::UInstanceGroup *ig) NL_OVERRIDE;
	virtual void instanceGroupAdded(NL3D::UInstanceGroup *ig) NL_OVERRIDE;
	virtual void instanceGroupRemoved(NL3D::UInstanceGroup *ig) NL_OVERRIDE;

	class CMeshCol
	{
	public:
		// 0 for a mesh setInstanceCollision took out
		uint32		Id;
		// its instance in the ig
		uint32		Instance;
		// the IBBR flags
		bool		AvoidInside;
		bool		AvoidOutside;
		// whether it stands at the .ig's matrix
		bool		AtIg;
	};

	// A collection of collision mesh
	class CMeshGroup
	{
	public:
		std::vector<CMeshCol>	Meshs;

		// the index in Meshs of an instance, its size for one without a collision
		uint	find(uint instance) const;
	};

	// mesh added to the collision manager per instance group
	typedef	std::map<NL3D::UInstanceGroup*, CMeshGroup>	TIgMap;
	TIgMap						_IgMap;
	uint32						_Revision;
	std::set<uint32>			_ApartIds;

	// where the .ig has a mesh that is not shown or apart
	class CLeftMesh
	{
	public:
		NLMISC::CMatrix		WorldMatrix;
		NLMISC::CAABBox		WorldBBox;
	};

	// per instance of an instance group
	typedef std::map<std::pair<NL3D::UInstanceGroup*, uint>, CLeftMesh>	TLeftMap;
	TLeftMap					_LeftMeshs;
};

// The instance
extern CMeshCameraColManager	MeshCameraColManager;


#endif // NL_MESH_CAMERA_COL_MANAGER_H

/* End of mesh_camera_col_manager.h */
