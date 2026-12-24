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



#ifndef CL_WORLD_BUILDER_BRUSH_H
#define CL_WORLD_BUILDER_BRUSH_H

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "nel/misc/random.h"
#include "nel/misc/types_nl.h"
#include "nel/misc/vector.h"

/** The key of pos in a grid of cells this large, or of the cell so many cells beside it. By whole cells: at a continent's
  * coordinates a place one size further rounds into the cell after the next, and a neighbour would be left out.
  */
uint64 vertexCell(const NLMISC::CVector &pos, float size, sint dx = 0, sint dy = 0, sint dz = 0);

/** The world builder's brush: which shape comes next, its turn and size, the way of a stroke over the ground, and the
  * distance to every other shape. It knows no scene: the world builder finds the ground and shows what was placed.
  */
class CWorldBuilderBrush
{
public:
	struct CSettings
	{
		// the shapes it mixes, each once
		std::vector<std::string>	Files;
		// meters between the pivots of two shapes
		float						Spacing;
		// meters across the circle around the pointer; 0: a row along its way
		float						Width;
		float						MinScale, MaxScale;
		// radians
		float						MinTurn, MaxTurn;
	};

	struct CGround
	{
		// where a shape stands, and up from the ground there
		NLMISC::CVector	Pos;
		NLMISC::CVector	Normal;
		// The height to go on from: on a floor that of its walk data, which Pos may be above (the steps of a stair)
		float			WalkZ;
		// a floor or a bridge; else land or water
		bool			Floor;
	};

	/// The scene a stroke goes over
	class IScene
	{
	public:
		virtual ~IScene() {}
		/** The ground over or under pos that is nearest to it, at most reach away, of the floors or of land and water:
		  * the land right under a stair is no part of the way up. False when there is none to stand on.
		  */
		virtual bool getGround(const NLMISC::CVector &pos, float reach, bool floor, CGround &ground) = 0;
		/** Whether something built keeps ground from the pointer's ground: a house or a bridge that stands over it and
		  * not over the pointer, or the house's wall between them
		  */
		virtual bool isShut(const CGround &pointer, const CGround &ground) = 0;
	};

	struct CPlaced
	{
		std::string		File;
		CGround			Ground;
		float			Turn;
		float			Scale;
	};

	/// The steepest ground a shape stands on, as the rise of one meter: 60 degrees
	static const float MaxRise;

	CWorldBuilderBrush();

	void seed(sint32 seed) { _Random.srand(seed); }
	/** As typed: values out of their bounds are taken as the nearest one inside, two the wrong way round are swapped.
	  * The next shape is on show: it is drawn anew only when the shapes, sizes or turns are others.
	  */
	void setSettings(const CSettings &settings);
	/// The shape that comes next with its turn and size, without a place
	const CPlaced &getNext() const { return _Next; }
	float getSpacing() const { return _Settings.Spacing; }
	float getWidth() const { return _Settings.Width; }

	/// A new stroke of at most this many shapes: no way and no shape around it yet (addShape)
	void start(uint room);
	bool isFull() const { return _Placed >= _Room; }

	/// The shapes the stroke keeps away from, its own included, are given again
	void clearShapes();
	/// gap: how near to it the next one may stand, at most the spacing counts. landOnly: shapes on floors take no notice of it
	void addShape(const NLMISC::CVector &pos, float gap, bool landOnly);

	/** The pointer is at this ground. The stroke goes there on foot from where it is, or starts there with one shape
	  * right under the pointer. The shapes placed are added to placed.
	  */
	void moveTo(const CGround &ground, IScene &scene, std::vector<CPlaced> &placed);
	/// The button is held for so many seconds more: shapes come one after the other until the circle around middle, where
	/// the pointer is, has no room
	void fill(float seconds, const CGround &middle, IScene &scene, std::vector<CPlaced> &placed);
	/// The pointer is over no ground: the stroke goes on at the next one, with nothing between
	void leaveGround() { _OnGround = false; }
	/// The ground over or under pos, straight on foot from another place. False when the way ends before or has none there.
	bool walkTo(const CGround &from, const NLMISC::CVector &pos, IScene &scene, CGround &ground) const;

private:
	/// A way on foot in one direction
	struct CWalk
	{
		CGround		Last;
		// meters since Last without ground
		float		Missed;
	};

	/// Goes on for so many meters. False when the way ended: Missed is a meter or more then.
	bool walk(IScene &scene, CWalk &walk, const NLMISC::CVector &dir, float way) const;
	/// Tries one random place in the circle around middle
	/// pointer: the pointer's own ground, which middle may be on the way to
	bool placeAround(const CGround &middle, const CGround &pointer, IScene &scene, std::vector<CPlaced> &placed);
	bool place(const CGround &ground, std::vector<CPlaced> &placed);
	/// Whether no shape is nearer to pos than its gap
	bool isFree(const NLMISC::CVector &pos, bool floor) const;
	void drawNext();

	CSettings				_Settings;
	NLMISC::CRandom			_Random;
	CPlaced					_Next;
	// the shape placed last, also by the stroke before
	std::string				_LastFile;
	uint					_Room;
	uint					_Placed;
	// the positions of the shapes with their gaps, those for land only apart, in cells of the spacing
	std::map<uint64, std::vector<std::pair<NLMISC::CVector, float> > >	_Shapes[2];

	bool					_OnGround;
	CWalk					_Track;
	// the shapes that are due while the button is held, and the tries without a place since the stroke went on
	float					_FillDue;
	uint					_Misses;
};

#endif // CL_WORLD_BUILDER_BRUSH_H
