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

#include <algorithm>
#include <memory>

#include <nel/misc/string_common.h>
#include <nel/gui/box_layout.h>

using NLGUI::BoxUnknown;
using NLGUI::CBoxLayout;
using NLGUI::CBoxLength;
using NLGUI::CBoxRoom;

namespace {

/// A picture (its own width and height), or a text that wraps: a width that is not written, so many pixels to share in lines
struct CItem : NLGUI::CBoxItem
{
	CItem(sint32 own, sint32 height, sint32 text = 0) : Own(own), Height(height), Text(text) {}

	void getWidths(sint32 /* whole */, sint32 &least, sint32 &own) NL_OVERRIDE
	{
		least = Own == BoxUnknown ? 10 : Own;
		own = Own;
	}

	void setSize(const CBoxRoom &room) NL_OVERRIDE
	{
		W = Own == BoxUnknown ? room.W : std::min(Own, room.W);
		H = Own == BoxUnknown ? Height * ((Text + W - 1) / std::max(1, (int)W)) : Height;
		if (room.Fill != BoxUnknown)
			H = room.Fill;
		else if (room.Left != BoxUnknown)
			H = std::min(H, room.Left);
	}

	sint32 Own, Height, Text;
};

const sint32 Wraps = BoxUnknown;

std::string place(const NLGUI::CBoxItem &item)
{
	return NLMISC::toString("%d,%d %dx%d", item.X, item.Y, item.W, item.H);
}

std::string places(const CBoxLayout &box)
{
	std::string result;
	for (size_t i = 0; i < box.Items.size(); ++i)
		result += (i ? " | " : "") + (box.Items[i] ? place(*box.Items[i]) : std::string("hidden"));
	return result;
}

}

/// The rules are the ones of pynel (pynel/interface/boxes.py), which draws the same windows outside of the game
class CUTGuiBoxLayout : public testing::Test
{
protected:
	/// The outer box of a window of this size. Without a height, the window is as high as its content.
	static void layOut(CBoxLayout &box, sint32 w, sint32 h = BoxUnknown)
	{
		box.setSize(CBoxRoom(w, w, h, h, BoxUnknown));
	}
};

TEST_F(CUTGuiBoxLayout, lengthIsPixelsOrPercents)
{
	CBoxLength length;
	EXPECT_FALSE(length.isWritten());
	EXPECT_EQ(BoxUnknown, length.resolve(200));

	EXPECT_TRUE(length.read("64"));
	EXPECT_EQ(64, length.resolve(200));
	EXPECT_TRUE(length.read("25%"));
	EXPECT_EQ(50, length.resolve(200));
	EXPECT_EQ(BoxUnknown, length.resolve(BoxUnknown));

	EXPECT_FALSE(length.read("wide"));
	EXPECT_FALSE(length.read("-5"));
	EXPECT_EQ(50, length.resolve(200));
}

TEST_F(CUTGuiBoxLayout, vboxPutsOneUnderTheOther)
{
	CItem title(100, 15), text(Wraps, 15, 500);
	CBoxLayout box(CBoxLayout::VBox);
	box.Margin = 10;
	box.Space = 5;
	box.Items = { &title, nullptr, &text };
	layOut(box, 300);
	EXPECT_EQ("10,10 100x15 | hidden | 10,30 280x30", places(box));
	EXPECT_EQ("0,0 300x70", place(box));
}

TEST_F(CUTGuiBoxLayout, hboxGivesTheRestToExpand)
{
	CItem avatar(64, 64), name(Wraps, 15, 100), button(40, 16);
	CBoxLayout box(CBoxLayout::HBox);
	box.Space = 10;
	box.VAlign = CBoxLayout::Middle;
	box.Items = { &avatar, &name, &button };
	box.Expand = &name;
	layOut(box, 300);
	EXPECT_EQ("0,0 64x64 | 74,24 176x15 | 260,24 40x16", places(box));
}

TEST_F(CUTGuiBoxLayout, gridAlignsItsColumns)
{
	CItem label1(40, 15), value1(Wraps, 15, 400), label2(70, 15), value2(Wraps, 15, 50);
	CBoxLayout grid(CBoxLayout::Grid);
	grid.Space = 4;
	grid.ExpandColumn = 2;
	grid.Items = { &label1, &value1, &label2, &value2 };
	layOut(grid, 200);
	EXPECT_EQ("0,0 40x15 | 74,0 126x60 | 0,64 70x15 | 74,64 126x15", places(grid));
}

TEST_F(CUTGuiBoxLayout, gridHidesTheLinesWithoutValue)
{
	CItem label1(40, 15), label2(70, 15), value2(Wraps, 15, 50);
	CBoxLayout grid(CBoxLayout::Grid);
	grid.Space = 4;
	grid.ExpandColumn = 2;
	grid.Items = { &label1, nullptr, &label2, &value2 };
	layOut(grid, 200);
	EXPECT_EQ("0,0 40x15 | hidden | 0,19 70x15 | 74,19 126x15", places(grid));

	grid.SkipEmpty = true;
	layOut(grid, 200);
	EXPECT_EQ("0,0 70x15", place(label2));
	EXPECT_EQ(15, grid.H);
}

TEST_F(CUTGuiBoxLayout, percentsAreThoseOfTheInside)
{
	CItem left(Wraps, 15, 10), right(Wraps, 15, 10);
	CBoxLayout first(CBoxLayout::VBox), second(CBoxLayout::VBox), box(CBoxLayout::HBox);
	first.GivenW.read("25%");
	first.GivenH.read("50%");
	first.Items = { &left };
	second.GivenW.read("75%");
	second.Items = { &right };
	box.Margin = 10;
	box.GivenH.read("120");
	box.Items = { &first, &second };
	layOut(box, 220, 400);
	EXPECT_EQ("10,10 50x50 | 60,10 150x15", places(box));
}

TEST_F(CUTGuiBoxLayout, expandTakesTheHeightThatIsLeft)
{
	CItem title(100, 15), button(40, 16);
	CBoxLayout body(CBoxLayout::VBox), box(CBoxLayout::VBox);
	box.Space = 5;
	box.GivenH.read("100%");
	box.Items = { &title, &body, &button };
	box.Expand = &body;
	layOut(box, 200, 150);
	EXPECT_EQ("0,0 100x15 | 0,20 200x109 | 0,134 40x16", places(box));
}

TEST_F(CUTGuiBoxLayout, barTakesItsWidthOnlyWhenNeeded)
{
	CItem text(Wraps, 10, 1000);
	CBoxLayout box(CBoxLayout::VBox);
	box.Scroll = true;
	box.GivenH.read("100%");
	box.Items = { &text };
	layOut(box, 100, 100);
	EXPECT_FALSE(box.HasBar);
	EXPECT_EQ("0,0 100x100", places(box));

	layOut(box, 100, 90);
	EXPECT_TRUE(box.HasBar);
	EXPECT_EQ("12,0 88x120", places(box));
	EXPECT_EQ(90, box.InsideH);
	EXPECT_EQ(120, box.ContentH);
}

TEST_F(CUTGuiBoxLayout, hboxHasABarForAHigherContent)
{
	CItem picture(50, 200);
	CBoxLayout box(CBoxLayout::HBox);
	box.Scroll = true;
	box.GivenH.read("80");
	box.Items = { &picture };
	layOut(box, 100);
	EXPECT_TRUE(box.HasBar);
	EXPECT_EQ(200, box.ContentH);
	EXPECT_EQ("12,0 50x200", places(box));
}

TEST_F(CUTGuiBoxLayout, contentIsAlignedInTheFreeSpace)
{
	CItem first(40, 16), second(30, 16);
	CBoxLayout box(CBoxLayout::HBox);
	box.Space = 10;
	box.GivenH.read("50");
	box.Align = CBoxLayout::End;
	box.VAlign = CBoxLayout::End;
	box.Items = { &first, &second };
	layOut(box, 200);
	EXPECT_EQ("120,34 40x16 | 170,34 30x16", places(box));

	box.Align = CBoxLayout::Middle;
	box.VAlign = CBoxLayout::Middle;
	layOut(box, 200);
	EXPECT_EQ("60,17 40x16 | 110,17 30x16", places(box));
}

TEST_F(CUTGuiBoxLayout, separatorsAreBetweenTheChildren)
{
	CItem first(40, 20), second(30, 20);
	CBoxLayout box(CBoxLayout::HBox);
	box.Space = 5;
	box.Separator = true;
	box.Items = { &first, &second };
	layOut(box, 200);
	EXPECT_EQ("0,0 40x20 | 52,0 30x20", places(box));
	ASSERT_EQ(1u, box.Separators.size());
	EXPECT_EQ(45, box.Separators[0].X);
	EXPECT_EQ(20, box.Separators[0].Length);
	EXPECT_TRUE(box.Separators[0].Vertical);
}

TEST_F(CUTGuiBoxLayout, boxWithNothingToShowTakesNoPlace)
{
	CItem title(100, 15), text(50, 15);
	CBoxLayout empty(CBoxLayout::VBox), box(CBoxLayout::VBox);
	empty.Margin = 20;
	empty.Items = { nullptr };
	box.Space = 5;
	box.Items = { &title, &empty, &text };
	layOut(box, 200);
	EXPECT_EQ("0,20 50x15", place(text));
	EXPECT_EQ(35, box.H);

	// a frame is something to show
	empty.Painted = true;
	layOut(box, 200);
	EXPECT_EQ("0,65 50x15", place(text));

	// unless the box hides itself when it is empty
	empty.SkipEmpty = true;
	layOut(box, 200);
	EXPECT_EQ("0,20 50x15", place(text));
	CItem inside(60, 15);
	empty.Items = { &inside };
	layOut(box, 200);
	EXPECT_EQ("0,80 50x15", place(text));
}

TEST_F(CUTGuiBoxLayout, frameCanBeOnlyAboveAndUnder)
{
	CItem picture(64, 64), text(Wraps, 15, 100);
	CBoxLayout box(CBoxLayout::HBox);
	box.BorderY = 13;
	box.Margin = 4;
	box.Space = 8;
	box.Items = { &picture, &text };
	layOut(box, 300);
	EXPECT_EQ("4,17 64x64 | 76,17 220x15", places(box));
	EXPECT_EQ(98, box.H);

	sint32 least, own;
	box.getWidths(BoxUnknown, least, own);
	EXPECT_EQ(8 + 64 + 8 + 10, least);
}

TEST_F(CUTGuiBoxLayout, tellsWhatCannotBeDone)
{
	CItem title(100, 15), text(Wraps, 15, 50);
	CBoxLayout box(CBoxLayout::VBox);
	box.Items = { &title, &text };
	box.Expand = &text;
	layOut(box, 200, 100);
	EXPECT_TRUE(box.Problem != nullptr); // "expand" in a box as high as its content

	box.GivenH.read("100%");
	layOut(box, 200, 100);
	EXPECT_TRUE(box.Problem == nullptr);
	layOut(box, 200);
	EXPECT_TRUE(box.Problem != nullptr); // percents of a window as high as its content
}
