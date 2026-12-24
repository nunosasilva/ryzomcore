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

#ifndef CL_GROUP_EMOJI_TEXT_H
#define CL_GROUP_EMOJI_TEXT_H

#include "nel/gui/group_paragraph.h"

#include <string>

/** Text whose ":name:" and emoji are drawn as the chat draws them: <group type="emoji_text">.
  * It takes the attributes of a view "text" (color, fontsize, shadow...) and is cut in lines at the width it is given.
  */
class CGroupEmojiText : public NLGUI::CGroupParagraph
{
public:
	DECLARE_UI_CLASS(CGroupEmojiText)

	CGroupEmojiText(const TCtorParam &param);

	virtual bool parse(xmlNodePtr cur, NLGUI::CInterfaceGroup *parentGroup) NL_OVERRIDE;
	virtual void checkCoords() NL_OVERRIDE;

	std::string getText() const { return _Text; }
	void setText(const std::string &text);

	REFLECT_EXPORT_START(CGroupEmojiText, NLGUI::CInterfaceGroup)
		REFLECT_STRING("text", getText, setText);
	REFLECT_EXPORT_END

private:
	void build();
	void addText(const std::string &text);

	std::string	_Text;
	uint		_Mode;	// the setting of the chat that the pieces were made with
};

#endif // CL_GROUP_EMOJI_TEXT_H
