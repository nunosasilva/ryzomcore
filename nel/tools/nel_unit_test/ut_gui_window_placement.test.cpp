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

#include <gtest/gtest.h>

#include <vector>

#include <nel/misc/types_nl.h>
#include <nel/misc/mem_stream.h>

#include <nel/gui/widget_manager.h>
#include <nel/gui/window_placement.h>

namespace {

// x from the left of the screen to the left of the window, y from the bottom of the screen to the top of the window
struct SWindow
{
	SWindow(sint32 x, sint32 y, sint32 w, sint32 h)
	    : X(x), Y(y), W(w), H(h)
	{
	}

	sint32 X, Y, W, H;
	NLGUI::SWindowHome Home;
};

// what CGroupContainer does with a size each time it is laid out
void layOut(NLGUI::SScreenLimitedSize &limited, sint32 &size, sint32 screenSize)
{
	size = limited.getGiven(size);
	limited.limit(size, screenSize);
}

}

class CUTGuiWindowPlacement : public testing::Test
{
protected:
	void SetUp() override
	{
		// never released: the widget manager can be created once only in a process, it registers its classes for good
		m_Manager = NLGUI::CWidgetManager::getInstance();
		setScreen(1920, 1080);
	}

	void setScreen(sint32 w, sint32 h)
	{
		m_ScreenW = w;
		m_ScreenH = h;
		m_Manager->setScreenWH(w, h);
	}

	// as CWidgetManager::moveAllWindowsToNewScreenSize, then the new size is the current one
	void changeScreen(std::vector<SWindow> &windows, sint32 w, sint32 h)
	{
		for (size_t i = 0; i < windows.size(); ++i)
		{
			SWindow &window = windows[i];
			m_Manager->getNewWindowCoordToNewScreenSize(window.Home, window.X, window.Y, window.W, window.H, w, h);
		}
		setScreen(w, h);
	}

	// as a player who drags the border of the game window
	void changeScreenInSteps(std::vector<SWindow> &windows, sint32 w, sint32 h, sint32 steps)
	{
		const sint32 fromW = m_ScreenW;
		const sint32 fromH = m_ScreenH;
		for (sint32 i = 1; i <= steps; ++i)
			changeScreen(windows, fromW + (w - fromW) * i / steps, fromH + (h - fromH) * i / steps);
	}

	// positions all over the current screen and a bit outside, with odd and even sizes, some larger than a small screen
	std::vector<SWindow> makeGrid() const
	{
		const sint32 widths[] = { 120, 300, 1101 };
		const sint32 heights[] = { 40, 251, 900 };
		std::vector<SWindow> windows;
		for (size_t iw = 0; iw < sizeof(widths) / sizeof(widths[0]); ++iw)
			for (size_t ih = 0; ih < sizeof(heights) / sizeof(heights[0]); ++ih)
				for (sint32 x = -40; x <= m_ScreenW; x += 97)
					for (sint32 y = 0; y <= m_ScreenH + 40; y += 71)
						windows.push_back(SWindow(x, y, widths[iw], heights[ih]));
		return windows;
	}

	static void expectSamePositions(const std::vector<SWindow> &expected, const std::vector<SWindow> &windows)
	{
		ASSERT_EQ(expected.size(), windows.size());
		for (size_t i = 0; i < windows.size(); ++i)
		{
			SCOPED_TRACE(testing::Message() << "window " << expected[i].W << "x" << expected[i].H << " at " << expected[i].X << ", " << expected[i].Y);
			EXPECT_EQ(expected[i].X, windows[i].X);
			EXPECT_EQ(expected[i].Y, windows[i].Y);
		}
	}

	NLGUI::CWidgetManager *m_Manager;
	sint32 m_ScreenW;
	sint32 m_ScreenH;
};

TEST_F(CUTGuiWindowPlacement, windowsStayAtTheirSide)
{
	std::vector<SWindow> windows;
	windows.push_back(SWindow(1600, 1060, 300, 200)); // 20 from the right and from the top
	windows.push_back(SWindow(20, 220, 300, 200)); // 20 from the left and from the bottom
	windows.push_back(SWindow(810, 640, 300, 200)); // in the middle
	changeScreen(windows, 1024, 768);

	EXPECT_EQ(704, windows[0].X);
	EXPECT_EQ(748, windows[0].Y);
	EXPECT_EQ(20, windows[1].X);
	EXPECT_EQ(220, windows[1].Y);
	EXPECT_EQ(362, windows[2].X);
	EXPECT_EQ(484, windows[2].Y);
}

TEST_F(CUTGuiWindowPlacement, comesBackInOneStep)
{
	const std::vector<SWindow> before = makeGrid();
	std::vector<SWindow> windows = before;
	changeScreen(windows, 1024, 768);
	changeScreen(windows, 1920, 1080);
	expectSamePositions(before, windows);

	// again, the first round must leave nothing behind
	changeScreen(windows, 801, 601);
	changeScreen(windows, 1920, 1080);
	expectSamePositions(before, windows);
}

TEST_F(CUTGuiWindowPlacement, comesBackInManySteps)
{
	const std::vector<SWindow> before = makeGrid();
	std::vector<SWindow> windows = before;
	changeScreenInSteps(windows, 1024, 768, 64);
	changeScreenInSteps(windows, 1920, 1080, 64);
	expectSamePositions(before, windows);
}

TEST_F(CUTGuiWindowPlacement, stepsEndWhereOneStepEnds)
{
	std::vector<SWindow> oneStep = makeGrid();
	std::vector<SWindow> manySteps = oneStep;
	changeScreen(oneStep, 1024, 768);
	setScreen(1920, 1080);
	changeScreenInSteps(manySteps, 1024, 768, 64);
	expectSamePositions(oneStep, manySteps);
}

TEST_F(CUTGuiWindowPlacement, movedWindowGetsANewHome)
{
	std::vector<SWindow> windows;
	windows.push_back(SWindow(1600, 1060, 300, 200));
	windows.push_back(SWindow(1600, 1060, 300, 200));
	changeScreen(windows, 1024, 768);

	// the player moves the first one on the small screen
	windows[0].X = 100;
	windows[0].Y = 400;
	changeScreen(windows, 1920, 1080);
	EXPECT_EQ(1600, windows[1].X);
	EXPECT_EQ(1060, windows[1].Y);

	// and the small screen has it where the player put it
	changeScreen(windows, 1024, 768);
	EXPECT_EQ(100, windows[0].X);
	EXPECT_EQ(400, windows[0].Y);
	EXPECT_EQ(704, windows[1].X);
	EXPECT_EQ(748, windows[1].Y);
}

TEST_F(CUTGuiWindowPlacement, homeIsSaved)
{
	std::vector<SWindow> windows;
	windows.push_back(SWindow(450, 1060, 300, 200)); // nearer to the middle, on the small screen nearer to the left
	changeScreen(windows, 1024, 768);
	EXPECT_EQ(2, windows[0].X);

	NLMISC::CMemStream stream;
	stream.serial(windows[0].Home);
	stream.invert();
	windows[0].Home = NLGUI::SWindowHome();
	stream.serial(windows[0].Home);

	changeScreen(windows, 1920, 1080);
	EXPECT_EQ(450, windows[0].X);
	EXPECT_EQ(1060, windows[0].Y);
}

TEST(CUTGuiScreenLimitedSize, comesBack)
{
	NLGUI::SScreenLimitedSize limited;
	sint32 size = 900;
	layOut(limited, size, 768);
	EXPECT_EQ(768, size);
	EXPECT_EQ(900, limited.getGiven(size));
	layOut(limited, size, 600);
	layOut(limited, size, 600);
	EXPECT_EQ(600, size);

	// as much as there is room for
	layOut(limited, size, 800);
	EXPECT_EQ(800, size);
	layOut(limited, size, 1080);
	EXPECT_EQ(900, size);
}

TEST(CUTGuiScreenLimitedSize, changedMeanwhileStays)
{
	NLGUI::SScreenLimitedSize limited;
	sint32 size = 900;
	layOut(limited, size, 768);

	// the player makes the window smaller on the small screen
	size = 500;
	layOut(limited, size, 768);
	EXPECT_EQ(500, size);
	layOut(limited, size, 1080);
	EXPECT_EQ(500, size);
}
