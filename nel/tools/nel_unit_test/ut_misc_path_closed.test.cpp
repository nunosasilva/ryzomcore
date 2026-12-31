// NeL - MMORPG Framework <https://wiki.ryzom.dev/>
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

#include <nel/misc/path.h>

#include "ut_pipeline_scratch.h"

using NLMISC::CFile;
using NLMISC::CPath;

/// Files in a directory "saved" below "uiaddon" are not found, whatever way they are asked for
class CUTMiscPathClosed : public testing::Test
{
protected:
	CUTMiscPathClosed() : m_Scratch("path_closed") {}

	void SetUp() override
	{
		m_Previous = CPath::getCurrentPath();
		m_Scratch.write("uiaddon/mod/ut_open.lua", "open");
		m_Scratch.write("uiaddon/mod/saved/ut_closed.lua", "closed");
		m_Scratch.write("uiaddon/mod/saved/deep/ut_deep.lua", "deep");
		m_Scratch.write("saved/ut_other.lua", "not below uiaddon");
		ASSERT_TRUE(CPath::setCurrentPath(m_Scratch.dir()));
		CPath::setClosedDirectories("uiaddon", "saved");
	}
	void TearDown() override
	{
		CPath::setCurrentPath(m_Previous);
		CPath::releaseInstance();
	}

	NLUTPIPELINE::CNelContext m_Context;
	NLUTPIPELINE::CScratchDir m_Scratch;
	std::string m_Previous;
};

TEST_F(CUTMiscPathClosed, isClosed)
{
	EXPECT_TRUE(CPath::isClosed("uiaddon/mod/saved"));
	EXPECT_TRUE(CPath::isClosed("uiaddon/mod/saved/ut_closed.lua"));
	EXPECT_TRUE(CPath::isClosed("uiaddon/mod/saved/not_there_yet.lua"));
	EXPECT_TRUE(CPath::isClosed(m_Scratch.dir() + "UIADDON\\Mod\\SAVED\\ut_closed.lua"));
	EXPECT_TRUE(CPath::isClosed("saved/../uiaddon/mod/./saved/deep/ut_deep.lua"));
	EXPECT_TRUE(CPath::isClosed("uiaddon/saved/a.txt"));

	EXPECT_FALSE(CPath::isClosed(""));
	EXPECT_FALSE(CPath::isClosed("uiaddon"));
	EXPECT_FALSE(CPath::isClosed("uiaddon/mod/ut_open.lua"));
	EXPECT_FALSE(CPath::isClosed("uiaddon/mod/saved_old/a.txt"));
	EXPECT_FALSE(CPath::isClosed("uiaddon/mod/saved/../ut_open.lua"));
	EXPECT_FALSE(CPath::isClosed("saved/ut_other.lua"));
}

TEST_F(CUTMiscPathClosed, otherNames)
{
	CPath::setClosedDirectories("uiaddon/mod", "deep");
	EXPECT_TRUE(CPath::isClosed("uiaddon/mod/saved/deep/ut_deep.lua"));
	EXPECT_FALSE(CPath::isClosed("uiaddon/mod/saved/ut_closed.lua"));
	EXPECT_FALSE(CPath::isClosed("uiaddon/deep/ut_deep.lua"));
}

#ifdef NL_OS_WINDOWS
TEST_F(CUTMiscPathClosed, networkPath)
{
	EXPECT_EQ("//host/share/uiaddon/mod/", CPath::makePathAbsolute("uiaddon/./x/../mod", "//host/share", true));
	EXPECT_EQ("//host/share/mod/", CPath::makePathAbsolute("\\\\host\\share\\mod", "C:/", true));
	EXPECT_EQ("C:/uiaddon/", CPath::makePathAbsolute("uiaddon", "C:/", true));
}

// Windows drops the dot at the end of a name, also in a device path
TEST_F(CUTMiscPathClosed, devicePath)
{
	const std::string file = "\\\\.\\" + CPath::standardizeDosPath(m_Scratch.dir()) + "uiaddon\\mod\\saved.\\ut_closed.lua";
	ASSERT_TRUE(CFile::fileExists(file)) << file;
	EXPECT_TRUE(CPath::isClosed(file));
	EXPECT_EQ("", CPath::lookup(file, false, false, true));
	EXPECT_TRUE(CPath::isClosed("uiaddon/mod/saved./ut_closed.lua"));
}
#endif

TEST_F(CUTMiscPathClosed, nothingIsClosedUnlessSet)
{
	CPath::releaseInstance();
	EXPECT_FALSE(CPath::isClosed("uiaddon/mod/saved/ut_closed.lua"));
	CPath::addSearchPath("uiaddon", true, false);
	EXPECT_NE("", CPath::lookup("ut_closed.lua", false, false, false));
}

TEST_F(CUTMiscPathClosed, searchPaths)
{
	CPath::addSearchPath("uiaddon", true, false);
	CPath::addSearchPath("uiaddon/mod/saved", true, false);
	CPath::addSearchPath("uiaddon/mod/saved", false, true);
	CPath::addSearchFile("uiaddon/mod/saved/ut_closed.lua");
	EXPECT_NE("", CPath::lookup("ut_open.lua", false, false, false));
	EXPECT_EQ("", CPath::lookup("ut_closed.lua", false, false, false));
	EXPECT_EQ("", CPath::lookup("ut_deep.lua", false, false, false));
}

TEST_F(CUTMiscPathClosed, currentDirectoryAndAtSign)
{
	EXPECT_NE("", CPath::lookup("uiaddon/mod/ut_open.lua", false, false, true));
	EXPECT_EQ("", CPath::lookup("uiaddon/mod/saved/ut_closed.lua", false, false, true));

	m_Scratch.write("uiaddon/mod/saved/a@b.lua", "closed");
	m_Scratch.write("uiaddon/mod/a@b.lua", "open");
	EXPECT_EQ("", CPath::lookup("uiaddon/mod/saved/a@b.lua", false, false, true));
	EXPECT_EQ("uiaddon/mod/a@b.lua", CPath::lookup("uiaddon/mod/a@b.lua", false, false, true));
	EXPECT_EQ("data.bnp@a.lua", CPath::lookup("data.bnp@a.lua", false, false, true));
}

TEST_F(CUTMiscPathClosed, pathContent)
{
	std::vector<std::string> files;
	CPath::getPathContent("uiaddon", true, false, true, files);
	ASSERT_EQ(1u, files.size());
	EXPECT_EQ("ut_open.lua", CFile::getFilename(files[0]));

	std::vector<std::string> directories;
	CPath::getPathContent("uiaddon/mod", false, true, false, directories);
	EXPECT_TRUE(directories.empty());
}

TEST_F(CUTMiscPathClosed, targetOfALink)
{
	const std::string target = m_Scratch.mkdir("elsewhere/saved");
	m_Scratch.write("elsewhere/saved/ut_target.lua", "closed");
	EXPECT_FALSE(CPath::isClosed(target + "ut_target.lua"));
	CPath::addClosedDirectory(CFile::getResolvedPath(target));
	EXPECT_TRUE(CPath::isClosed(target + "ut_target.lua"));
	EXPECT_FALSE(CPath::isClosed(m_Scratch.dir() + "elsewhere/saved2/a.lua"));

	ASSERT_TRUE(NLUTPIPELINE::linkDirectory("way_in", "uiaddon/mod/saved"));
	ASSERT_TRUE(CFile::fileExists("way_in/ut_closed.lua"));
	EXPECT_TRUE(CPath::isClosed("way_in/ut_closed.lua"));
	EXPECT_EQ("", CPath::lookup("way_in/ut_closed.lua", false, false, true));
	EXPECT_TRUE(NLUTPIPELINE::unlinkDirectory("way_in"));
}

TEST_F(CUTMiscPathClosed, addOnThatIsALink)
{
	const std::string file = m_Scratch.write("elsewhere/linked/saved/ut_linked.lua", "closed");
	ASSERT_TRUE(NLUTPIPELINE::linkDirectory("uiaddon/linked", m_Scratch.dir() + "elsewhere/linked"));
	EXPECT_FALSE(CPath::isClosed(file));
	CPath::addSearchPath("uiaddon", true, false);
	EXPECT_EQ("", CPath::lookup("ut_linked.lua", false, false, false));
	EXPECT_TRUE(CPath::isClosed(file));
	EXPECT_EQ("", CPath::lookup(file, false, false, true));

	EXPECT_TRUE(NLUTPIPELINE::unlinkDirectory("uiaddon/linked"));
}

// An add-on must not be able to close the files of the client
TEST_F(CUTMiscPathClosed, savedThatIsALink)
{
	const std::string data = m_Scratch.write("data/ut_data.lua", "of the client");
	m_Scratch.mkdir("uiaddon/bad");
	ASSERT_TRUE(NLUTPIPELINE::linkDirectory("uiaddon/bad/saved", m_Scratch.dir()));
	ASSERT_TRUE(NLUTPIPELINE::linkDirectory("uiaddon/mod/saved/deep_link", m_Scratch.dir() + "data"));
	CPath::addSearchPath("uiaddon", true, false);
	std::vector<std::string> files;
	CPath::getPathContent("uiaddon/mod/saved", false, false, true, files);
	EXPECT_TRUE(CPath::isClosed("uiaddon/bad/saved/data/ut_data.lua"));
	EXPECT_FALSE(CPath::isClosed(data));
	CPath::addSearchPath("data", true, false);
	EXPECT_NE("", CPath::lookup("ut_data.lua", false, false, false));
	EXPECT_TRUE(NLUTPIPELINE::unlinkDirectory("uiaddon/bad/saved"));
	EXPECT_TRUE(NLUTPIPELINE::unlinkDirectory("uiaddon/mod/saved/deep_link"));
}

TEST_F(CUTMiscPathClosed, resolvedPath)
{
	EXPECT_EQ("", CFile::getResolvedPath(""));
	EXPECT_EQ("", CFile::getResolvedPath("ut_missing.lua"));
	const std::string open = CFile::getResolvedPath("uiaddon/mod/ut_open.lua");
	EXPECT_EQ(open, CFile::getResolvedPath("uiaddon/mod/saved/../ut_open.lua"));
	EXPECT_TRUE(CPath::isAbsolutePath(open));
	EXPECT_EQ("ut_open.lua", CFile::getFilename(open));
	EXPECT_EQ(std::string::npos, open.find('\\'));
#ifdef NL_OS_WINDOWS
	EXPECT_EQ(open, CFile::getResolvedPath("UIADDON\\MOD\\UT_OPEN.LUA"));
#endif
}
