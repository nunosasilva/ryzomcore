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

#include <atomic>
#include <thread>

#include <nel/misc/common.h>
#include <nel/misc/time_nl.h>
#include <nel/sound/audio_mixer_front.h>

using NLMISC::CTime;
using NLMISC::TTime;
using NLSOUND::CSoundThreadEvent;

// The sound thread sleeps on this event between passes: a wake must never be lost, or a command waits a whole
// timeout, and waking must never block the game

TEST(CSoundThreadEvent, WakeBeforeWaitIsKept)
{
	CSoundThreadEvent event;
	ASSERT_TRUE(event.isMade());
	event.wake();
	TTime start = CTime::getLocalTime();
	event.wait(2000);
	EXPECT_LT(CTime::getLocalTime() - start, 500u);
}

TEST(CSoundThreadEvent, WakesInARowCountAsOne)
{
	CSoundThreadEvent event;
	ASSERT_TRUE(event.isMade());
	for (int i = 0; i < 100000; ++i)
		event.wake();
	event.wait(2000);
	TTime start = CTime::getLocalTime();
	event.wait(200);
	EXPECT_GE(CTime::getLocalTime() - start, 150u);
}

TEST(CSoundThreadEvent, WaitEndsAtItsTimeout)
{
	CSoundThreadEvent event;
	ASSERT_TRUE(event.isMade());
	TTime start = CTime::getLocalTime();
	event.wait(100);
	TTime took = CTime::getLocalTime() - start;
	EXPECT_GE(took, 80u);
	EXPECT_LT(took, 1000u);
}

TEST(CSoundThreadEvent, WakeFromAnotherThreadEndsTheWait)
{
	CSoundThreadEvent event;
	ASSERT_TRUE(event.isMade());
	std::atomic<bool> waiting(false);
	std::thread waker([&]() {
		while (!waiting)
			std::this_thread::yield();
		NLMISC::nlSleep(50);
		event.wake();
	});
	waiting = true;
	TTime start = CTime::getLocalTime();
	event.wait(5000);
	TTime took = CTime::getLocalTime() - start;
	waker.join();
	EXPECT_LT(took, 2000u);
}
