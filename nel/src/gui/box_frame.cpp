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

#include "stdpch.h"
#include "nel/gui/box_frame.h"

#include "nel/gui/view_renderer.h"

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

using namespace NLMISC;

namespace NLGUI
{

	struct CBoxFrame::CStyle
	{
		const char	*Name;
		sint32		BorderX, BorderY;
		const char	*Textures[9];	// from the top left corner, line by line. NULL: a line of one colour, drawn on the sides only
		bool		TiledSides, TiledBackground;	// repeated, else stretched
		uint8		Greys[9];		// colour of the lines
		bool		Tinted;			// it takes the colour of the interface
	};

	// the ones of the templates inner_thin_border, frame_widget, inner_thick_border and border_select_widget (widgets.xml),
	// and of the option skin_modal (config.xml). "header" is the top of a page: name, picture...
	const CBoxFrame::CStyle CBoxFrame::Styles[] =
	{
		{ "thin", 4, 4, { "w_box_top_left.tga", "w_box_top.tga", "w_box_top_right.tga",
			"w_box_left.tga", "w_box_blank.tga", "w_box_right.tga",
			"w_box_bot_left.tga", "w_box_bot.tga", "w_box_bot_right.tga" }, false, false, { 0 }, true },
		{ "window", 4, 4, { "skin_modal_tl.tga", "skin_modal_t.tga", "skin_modal_tr.tga",
			"skin_modal_l.tga", "skin_l1_blank.tga", "skin_modal_r.tga",
			"skin_modal_bl.tga", "skin_modal_b.tga", "skin_modal_br.tga" }, false, true, { 0 }, true },
		{ "raised", 4, 4, { "w_l0_tl.tga", "w_l0_t.tga", "w_l0_tr.tga",
			"w_l0_l.tga", "w_l0_blank.tga", "w_l0_r.tga",
			"w_l0_bl.tga", "w_l0_b.tga", "w_l0_br.tga" }, false, false, { 0 }, true },
		{ "relief", 1, 1, { nullptr }, false, false, { 3, 3, 3, 45, 0, 129, 160, 160, 160 }, true },
		{ "line", 1, 1, { nullptr }, false, false, { 255, 255, 255, 255, 0, 255, 255, 255, 255 }, false },
		{ "header", 0, 13, { nullptr, "box_header_border.tga", nullptr,
			nullptr, "box_header_back.tga", nullptr,
			nullptr, "box_header_border.tga", nullptr }, true, false, { 0 }, false }
	};

	// ***************************************************************************
	bool CBoxFrame::setName(const std::string &name)
	{
		const CStyle *found = nullptr;
		for (size_t i = 0; i < sizeof(Styles) / sizeof(Styles[0]); ++i)
			if (name == Styles[i].Name)
				found = &Styles[i];
		if (!found && !name.empty())
			return false;

		_Style = found;
		for (uint i = 0; found && i < 9; ++i)
			if (found->Textures[i])
				_Textures[i].setTexture(found->Textures[i]);
		return true;
	}

	// ***************************************************************************
	sint32 CBoxFrame::getBorderX() const
	{
		return _Style ? _Style->BorderX : 0;
	}

	// ***************************************************************************
	sint32 CBoxFrame::getBorderY() const
	{
		return _Style ? _Style->BorderY : 0;
	}

	// ***************************************************************************
	void CBoxFrame::draw(sint layer, sint32 x, sint32 y, sint32 w, sint32 h, CRGBA color, bool withBackground) const
	{
		if (!_Style)
			return;
		CViewRenderer &rVR = *CViewRenderer::getInstance();
		const sint32 borderX = _Style->BorderX, borderY = _Style->BorderY;
		const sint32 left[3] = { x, x + borderX, x + w - borderX }, width[3] = { borderX, w - 2 * borderX, borderX };
		const sint32 bottom[3] = { y + h - borderY, y + borderY, y }, height[3] = { borderY, h - 2 * borderY, borderY };
		for (uint i = 0; i < 9; ++i)
		{
			const bool background = i == 4, line = !_Style->Textures[i];
			const uint column = i % 3, row = i / 3;
			if ((background && (line || !withBackground)) || width[column] <= 0 || height[row] <= 0)
				continue;

			CRGBA pieceColor = _Style->Tinted ? color : CRGBA(255, 255, 255, color.A);
			if (line)
			{
				const uint8 grey = _Style->Greys[i];
				pieceColor.modulateFromColor(pieceColor, CRGBA(grey, grey, grey, 255));
			}

			const sint32 texture = line ? rVR.getBlankTextureId() : (sint32)_Textures[i];
			if (background ? _Style->TiledBackground : _Style->TiledSides)
				rVR.drawRotFlipBitmapTiled(layer, left[column], bottom[row], width[column], height[row], 0, false, texture, 2, pieceColor); // from the top left corner
			else
				rVR.drawRotFlipBitmap(layer, left[column], bottom[row], width[column], height[row], 0, false, texture, pieceColor);
		}
	}

}
