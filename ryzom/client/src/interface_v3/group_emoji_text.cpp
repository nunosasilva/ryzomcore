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
#include "group_emoji_text.h"

#include "chat_text_manager.h"
#include "ctrl_emoji.h"
#include "emoji_manager.h"

#include <limits>

using namespace NLMISC;
using namespace NLGUI;

NLMISC_REGISTER_OBJECT(CViewBase, CGroupEmojiText, std::string, "emoji_text");
REGISTER_UI_CLASS(CGroupEmojiText)

//=================================================================================
CGroupEmojiText::CGroupEmojiText(const TCtorParam &param)
	: CGroupParagraph(param), _Mode(CChatTextManager::EmojiText)
{
}

//=================================================================================
bool CGroupEmojiText::parse(xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if (!CGroupParagraph::parse(cur, parentGroup))
		return false;

	// a paragraph keeps the size of its XML as a limit
	setMaxW(std::numeric_limits<sint32>::max());
	setMaxH(std::numeric_limits<sint32>::max());

	CXMLAutoPtr text((const char *)xmlGetProp(cur, (xmlChar *)"hardtext"));
	const std::string value = text ? text.str() : std::string();
	setText(startsWith(value, "ui") ? CI18N::get(value) : value);
	return true;
}

//=================================================================================
void CGroupEmojiText::setText(const std::string &text)
{
	_Text = text;
	build();
}

//=================================================================================
void CGroupEmojiText::checkCoords()
{
	CGroupParagraph::checkCoords();
	// the children may only be replaced here, once the layout pass is over
	if (_Mode != getChatTextMngr().getEmojiMode())
		build();
}

//=================================================================================
void CGroupEmojiText::addText(const std::string &text)
{
	if (text.empty())
		return;
	CViewText *view = new CViewText(TCtorParam());
	*view = _Templ;
	view->setId(_Id + ":el" + toString(_IdCounter++));
	view->setLocalized(false);
	view->setMultiLine(true);
	view->setMultiLineSpace(_Space);
	view->setTextMode(CViewText::DontClipWord);
	view->setText(text);
	addChild(view);
}

//=================================================================================
void CGroupEmojiText::build()
{
	const CEmojiManager &emojis = CEmojiManager::getInstance();
	_Mode = getChatTextMngr().getEmojiMode();
	deleteAllChildren();

	const std::string text = _Mode == CChatTextManager::EmojiUnicode ? emojis.substituteShortcodes(_Text) : _Text;
	std::string::size_type begin = 0, length;
	const CEmojiManager::CEntry *entry;
	for (std::string::size_type i = 0; _Mode == CChatTextManager::EmojiImage && i < text.size();)
	{
		CCtrlEmoji *image = emojis.matchAt(text, i, text.size(), length, entry)
			? CCtrlEmoji::create(entry->Texture, entry->Name, _Templ.getFontSize() * 6 / 5) : nullptr;
		if (!image)
		{
			++i;
			continue;
		}
		addText(text.substr(begin, i - begin));
		addChild(image);
		begin = i += length;
	}
	addText(text.substr(begin));
	invalidateCoords();
}
