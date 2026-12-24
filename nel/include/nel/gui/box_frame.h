// NeL - MMORPG Framework <http://dev.ryzom.com/projects/nel/>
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

#ifndef NL_BOX_FRAME_H
#define NL_BOX_FRAME_H

#include <string>

#include "nel/gui/view_renderer.h"
#include "nel/misc/rgba.h"
#include "nel/misc/types_nl.h"

namespace NLGUI
{
	/// Frames of the game around a box (attribute "frame"): thin, window, raised, relief, line, header. The list is the
	/// one of pynel/interface/frames.py.
	class CBoxFrame
	{
	public:
		CBoxFrame() : _Style(nullptr) {}

		/// An empty name for no frame. False when no frame has this name: nothing is changed.
		bool setName(const std::string &name);

		/// Pixels taken on the left and on the right, then at the top and at the bottom
		sint32 getBorderX() const;
		sint32 getBorderY() const;

		/// The background is left out where the box has its own colour
		void draw(sint layer, sint32 x, sint32 y, sint32 w, sint32 h, NLMISC::CRGBA color, bool withBackground) const;

	private:
		struct CStyle;
		static const CStyle Styles[];

		const CStyle				*_Style;		// NULL without frame
		CViewRenderer::CTextureId	_Textures[9];	// from the top left corner, line by line
	};
}

#endif // NL_BOX_FRAME_H
