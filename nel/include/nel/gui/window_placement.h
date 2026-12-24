// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2026  Winch Gate Property Limited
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

#ifndef NL_WINDOW_PLACEMENT_H
#define NL_WINDOW_PLACEMENT_H

#include "nel/misc/types_nl.h"
#include "nel/misc/stream.h"

namespace NLGUI
{
	/** Where the player put a window, and the screen size it was put there for. A change of the screen size places the
	  * window from here and not from where the last change left it, so that it comes back with the old screen size.
	  */
	struct SWindowHome
	{
		sint32	X, Y, W, H;
		sint32	ScreenW, ScreenH;		// 0: no home yet
		sint32	AdaptedX, AdaptedY;		// where the interface moved the window: once it is elsewhere, the player moved it

		SWindowHome() : X(0), Y(0), W(0), H(0), ScreenW(0), ScreenH(0), AdaptedX(0), AdaptedY(0) {}

		// Is the window at x, y still where the interface put it?
		bool isValidAt(sint32 x, sint32 y) const { return ScreenW > 0 && ScreenH > 0 && x == AdaptedX && y == AdaptedY; }

		// The interface moves the window from x, y to newX, newY
		void follow(sint32 x, sint32 y, sint32 newX, sint32 newY)
		{
			if (!isValidAt(x, y)) return;
			AdaptedX = newX;
			AdaptedY = newY;
		}

		void serial(NLMISC::IStream &f)
		{
			f.serial(X, Y, W, H);
			f.serial(ScreenW, ScreenH, AdaptedX, AdaptedY);
		}
	};

	/// A size of a window that the screen limits: the size given to the window comes back when the screen has room for it
	struct SScreenLimitedSize
	{
		sint32	Given, Limited;

		SScreenLimitedSize() : Given(0), Limited(0) {}

		// The size given to the window; a size that is not the limited one was given after the limit
		sint32 getGiven(sint32 size) const { return size == Limited ? Given : size; }
		void limit(sint32 &size, sint32 maxSize)
		{
			Given = size;
			if (size > maxSize) size = maxSize;
			Limited = size;
		}
	};
}

#endif // NL_WINDOW_PLACEMENT_H

/* End of window_placement.h */
