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

#include <gtest/gtest.h>

#include <nel/misc/types_nl.h>

#include <nel/gui/group_editbox.h>
#include <nel/gui/widget_manager.h>

using NLGUI::CGroupEditBox;

/// max_num_chars counts UTF-16 units as the server does: an emoji has two
class CUTGuiEditBox : public testing::Test
{
protected:
	void SetUp() override
	{
		// never released: the widget manager can be created once only in a process, it registers its classes for good
		NLGUI::CWidgetManager::getInstance();
		m_Edit.setProperty("max_num_chars", "5");
	}

	bool write(const std::string &text, bool allowPartial = true) { return m_Edit.writeString(text, true, false, allowPartial); }

	CGroupEditBox m_Edit { NLGUI::CViewBase::TCtorParam() };
};

static const std::string Emoji = "\xF0\x9F\x98\x80";

TEST_F(CUTGuiEditBox, writtenTextIsCutAtTheLimit)
{
	EXPECT_TRUE(write("abcdefg"));
	EXPECT_EQ("abcde", m_Edit.getInputString());
}

TEST_F(CUTGuiEditBox, emojiCountsTwo)
{
	EXPECT_TRUE(write(Emoji + Emoji + Emoji));
	EXPECT_EQ(Emoji + Emoji, m_Edit.getInputString());
	EXPECT_TRUE(write(Emoji));
	EXPECT_EQ(Emoji + Emoji, m_Edit.getInputString());
	EXPECT_TRUE(write("ab"));
	EXPECT_EQ(Emoji + Emoji + "a", m_Edit.getInputString());
}

TEST_F(CUTGuiEditBox, textThatHasToStayWholeIsRefused)
{
	EXPECT_FALSE(write("abc" + Emoji + "d", false));
	EXPECT_EQ("", m_Edit.getInputString());
	EXPECT_TRUE(write("abc" + Emoji, false));
	EXPECT_EQ("abc" + Emoji, m_Edit.getInputString());
}

TEST_F(CUTGuiEditBox, replacedTextMakesRoom)
{
	EXPECT_TRUE(write("a" + Emoji + Emoji));
	m_Edit.setSelectionAll();
	CGroupEditBox::setSelectCursorPos(0);
	m_Edit.setCursorPos(3);
	EXPECT_TRUE(write("vwxyz", false));
	EXPECT_EQ("vwxyz", m_Edit.getInputString());
}
