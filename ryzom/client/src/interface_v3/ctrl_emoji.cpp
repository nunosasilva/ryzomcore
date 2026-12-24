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

#include "stdpch.h"
#include "ctrl_emoji.h"

#include "nel/gui/widget_manager.h"

using namespace NLMISC;
using namespace NLGUI;

//=================================================================================
CCtrlEmoji *CCtrlEmoji::create(const std::string &texture, const std::string &name, sint32 size)
{
	if (texture.empty())
		return nullptr;

	CCtrlEmoji *emoji = new CCtrlEmoji(TCtorParam());
	if (!emoji->_TextureId.setTexture(texture.c_str()))
	{
		delete emoji;
		return nullptr;
	}
	emoji->setId("emoji");
	emoji->setW(size);
	emoji->setH(size);
	emoji->setModulateGlobalColor(false);
	if (!name.empty())
		emoji->setDefaultContextHelp(":" + name + ":");
	return emoji;
}

//=================================================================================
void CCtrlEmoji::draw()
{
	// Only the alpha of the interface colour applies to the tile.
	CRGBA color = CRGBA::White;
	color.A = (uint8)(((sint32)color.A *
		((sint32)CWidgetManager::getInstance()->getGlobalColorForContent().A + 1)) >> 8);

	CViewRenderer::getInstance()->drawRotFlipBitmap(_RenderLayer, _XReal, _YReal, _WReal, _HReal,
		0, false, _TextureId, color);
}
