// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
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

#ifndef CL_CTRL_EMOJI_H
#define CL_CTRL_EMOJI_H

#include "nel/gui/ctrl_tooltip.h"
#include "nel/gui/view_renderer.h"

#include <string>

// Emoji image with its name as tooltip. A CCtrlToolTip does not capture the
// pointer, so clicks still reach the line of text and its links.
class CCtrlEmoji : public NLGUI::CCtrlToolTip
{
public:
	// NULL when the atlas has no tile for it.
	static CCtrlEmoji *create(const std::string &texture, const std::string &name, sint32 size);

	virtual void draw() NL_OVERRIDE;

private:
	CCtrlEmoji(const TCtorParam &param) : NLGUI::CCtrlToolTip(param) {}

	NLGUI::CViewRenderer::CTextureId	_TextureId;
};

#endif // CL_CTRL_EMOJI_H
