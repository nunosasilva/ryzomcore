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

#include "stdpch.h"
#include "add_on_storage.h"

#include "ut_pipeline_scratch.h"

#ifndef NL_OS_WINDOWS
#include <sys/stat.h>
#endif

using namespace NLMISC;
using std::string;

static const uint MB = 1024 * 1024;

class CAddOnStorageTest : public testing::Test
{
protected:
	CAddOnStorageTest() : m_Scratch("add_on_storage") {}

	void SetUp() override
	{
		m_Previous = CPath::getCurrentPath();
		ASSERT_TRUE(CPath::setCurrentPath(m_Scratch.dir()));
		m_Mod = m_Scratch.mkdir("uiaddon/mod");
		m_Scratch.write("uiaddon/mod/mod.xml", "");
		m_Scratch.write("uiaddon/mod/lib/mod.lua", "");
	}
	void TearDown() override { CPath::setCurrentPath(m_Previous); }

	bool write(const string &name, const string &text) { return CAddOnStorage(m_Mod).write(name, text, m_Error); }
	bool remove(const string &name) { return CAddOnStorage(m_Mod).remove(name, m_Error); }

	/// The text, "(none)" when there is no file, "(error)" when it cannot be read
	string read(const string &name)
	{
		string text;
		bool found;
		if (!CAddOnStorage(m_Mod).read(name, text, found, m_Error))
			return "(error)";
		return found ? text : "(none)";
	}
	std::vector<string> list()
	{
		std::vector<string> names;
		EXPECT_TRUE(CAddOnStorage(m_Mod).list(names, m_Error)) << m_Error;
		std::sort(names.begin(), names.end());
		return names;
	}

	static void hardLink(const string &name, const string &target)
	{
#ifdef NL_OS_WINDOWS
		ASSERT_NE(0, CreateHardLinkA(name.c_str(), target.c_str(), NULL));
#else
		ASSERT_EQ(0, ::link(target.c_str(), name.c_str()));
#endif
	}

	NLUTPIPELINE::CNelContext m_Context;
	NLUTPIPELINE::CScratchDir m_Scratch;
	string m_Previous;
	string m_Mod;
	string m_Error;
};

TEST_F(CAddOnStorageTest, writeReadReplaceRemove)
{
	EXPECT_EQ("(none)", read("state.json"));
	EXPECT_FALSE(CFile::isExists(m_Mod + "saved"));
	EXPECT_TRUE(remove("state.json"));

	EXPECT_TRUE(write("state.json", "{\"a\":1}")) << m_Error;
	EXPECT_EQ("{\"a\":1}", read("state.json"));
	EXPECT_TRUE(write("state.json", "{}"));
	EXPECT_EQ("{}", read("state.json"));
	EXPECT_TRUE(write("State.JSON", "line 1\r\nline 2\n"));
	EXPECT_EQ("line 1\r\nline 2\n", read("state.json"));
	EXPECT_TRUE(write("empty.txt", ""));
	EXPECT_EQ("", read("empty.txt"));
	EXPECT_EQ((std::vector<string>{ "empty.txt", "state.json" }), list());

	EXPECT_TRUE(remove("state.json"));
	EXPECT_EQ("(none)", read("state.json"));
	EXPECT_EQ(std::vector<string>{ "empty.txt" }, list());
}

TEST_F(CAddOnStorageTest, names)
{
	const char *bad[] = { "", ".txt", "a", "a.", "a.lua", "a.xml", "a.txt.exe", "a.b.txt", "../a.txt", "b/a.txt", "b\\a.txt", "/a.txt",
		"C:a.txt", "a.txt:b", "a.txt ", " a.txt", "_a.txt", "-a.txt", "con.txt", "NUL.json", "com1.txt", "\xC3\xA4.txt", "a@b.txt", "a\n.txt" };
	for (const char *name : bad)
	{
		EXPECT_FALSE(write(name, "x")) << name;
		EXPECT_EQ("(error)", read(name)) << name;
		EXPECT_FALSE(remove(name)) << name;
	}
	EXPECT_FALSE(write(string("a\0.txt", 6), "x"));
	EXPECT_FALSE(CFile::isExists(m_Mod + "saved"));

	EXPECT_TRUE(write(string(64, 'a') + ".txt", "x")) << m_Error;
	EXPECT_FALSE(write(string(65, 'a') + ".txt", "x"));
	EXPECT_TRUE(write("0_a-b.json", "x")) << m_Error;
}

TEST_F(CAddOnStorageTest, onlyText)
{
	const string good[] = { "\xC3\xA4", "\xD0\x96", "\xE2\x82\xAC", "\xF0\x9F\x98\x80", "\xED\x9F\xBF", "\xF4\x8F\xBF\xBF" };
	for (const string &text : good)
	{
		EXPECT_TRUE(write("a.txt", text)) << m_Error;
		EXPECT_EQ(text, read("a.txt"));
	}
	const string bad[] = { string("a\0b", 3), "\xE4", "\xC3", "\xC0\x80", "\xE0\x80\x80", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\xF8\x88\x80\x80\x80", "\x80", "\xE2\x82" };
	for (const string &text : bad)
	{
		EXPECT_FALSE(write("a.txt", text));
		m_Scratch.write("uiaddon/mod/saved/b.txt", text);
		EXPECT_EQ("(error)", read("b.txt"));
	}
	EXPECT_EQ("\xF4\x8F\xBF\xBF", read("a.txt"));
	m_Scratch.write("uiaddon/mod/saved/b.txt", "\xEF\xBB\xBF{}");
	EXPECT_EQ("{}", read("b.txt"));
}

TEST_F(CAddOnStorageTest, sizeOfAFile)
{
	EXPECT_TRUE(write("a.txt", string(8 * MB, 'a'))) << m_Error;
	EXPECT_EQ(8 * MB, read("a.txt").size());
	EXPECT_FALSE(write("a.txt", string(8 * MB + 1, 'b')));
	EXPECT_EQ('a', read("a.txt")[0]);
	m_Scratch.write("uiaddon/mod/saved/b.txt", string(8 * MB + 1, 'b'));
	EXPECT_EQ("(error)", read("b.txt"));
}

TEST_F(CAddOnStorageTest, sizeOfAllFiles)
{
	for (uint i = 0; i < 4; ++i)
		EXPECT_TRUE(write(toString("%u.txt", i), string(8 * MB, 'a'))) << m_Error;
	EXPECT_FALSE(write("4.txt", "a"));
	EXPECT_TRUE(write("4.txt", "")) << m_Error;
	// a file that is replaced counts once
	EXPECT_TRUE(write("3.txt", string(8 * MB, 'b'))) << m_Error;
	EXPECT_TRUE(write("3.txt", "b"));
	EXPECT_TRUE(write("4.txt", string(8 * MB - 1, 'a'))) << m_Error;
	// the player put one more there: a file can be replaced, but not by a longer text
	m_Scratch.write("uiaddon/mod/saved/5.txt", "more");
	EXPECT_FALSE(write("3.txt", "bb"));
	EXPECT_TRUE(write("3.txt", "c")) << m_Error;
	EXPECT_FALSE(write("6.txt", "a"));
}

TEST_F(CAddOnStorageTest, numberOfFiles)
{
	for (uint i = 0; i < 49; ++i)
		m_Scratch.write(toString("uiaddon/mod/saved/%u.txt", i), "a");
	EXPECT_TRUE(write("49.txt", "a")) << m_Error;
	EXPECT_FALSE(write("50.txt", "a"));
	EXPECT_TRUE(write("5.txt", "b")) << m_Error;
	EXPECT_TRUE(remove("5.txt"));
	m_Scratch.write("uiaddon/mod/saved/crashed.txt.tmp", "half");
	EXPECT_TRUE(write("50.txt", "a")) << m_Error;
	// the player put one more there
	m_Scratch.write("uiaddon/mod/saved/51.txt", "a");
	EXPECT_TRUE(write("50.txt", "longer")) << m_Error;
	EXPECT_FALSE(write("52.txt", "a"));
}

TEST_F(CAddOnStorageTest, leftoverAndForeignFiles)
{
	m_Scratch.write("uiaddon/mod/saved/a.txt.tmp", "half");
	m_Scratch.write("uiaddon/mod/saved/evil.lua", "");
	m_Scratch.write("uiaddon/mod/saved/sub/b.txt", "");
	EXPECT_TRUE(list().empty());
	EXPECT_TRUE(write("a.txt", "whole")) << m_Error;
	EXPECT_EQ("whole", read("a.txt"));
	EXPECT_FALSE(CFile::isExists(m_Mod + "saved/a.txt.tmp"));
	EXPECT_EQ(std::vector<string>{ "a.txt" }, list());
}

TEST_F(CAddOnStorageTest, capitalsInAName)
{
	m_Scratch.write("uiaddon/mod/saved/State.json", "1");
	m_Scratch.write("uiaddon/mod/saved/state.json", "2");
	EXPECT_EQ(std::vector<string>{ "state.json" }, list());
	EXPECT_EQ("2", read("State.json"));
}

TEST_F(CAddOnStorageTest, directoryRemovedMeanwhile)
{
	EXPECT_TRUE(write("a.txt", "1"));
	NLUTPIPELINE::removeTree(m_Mod + "saved");
	EXPECT_EQ("(none)", read("a.txt"));
	EXPECT_TRUE(list().empty());
	EXPECT_TRUE(write("a.txt", "2")) << m_Error;
	EXPECT_EQ("2", read("a.txt"));

	NLUTPIPELINE::removeTree(m_Mod);
	EXPECT_FALSE(write("a.txt", "3"));
	EXPECT_EQ("(none)", read("a.txt"));
	EXPECT_FALSE(CFile::isExists(m_Mod));
}

TEST_F(CAddOnStorageTest, savedIsNoDirectory)
{
	m_Scratch.write("uiaddon/mod/saved", "a file");
	std::vector<string> names;
	EXPECT_FALSE(write("a.txt", "x"));
	EXPECT_EQ("(error)", read("a.txt"));
	EXPECT_FALSE(remove("a.txt"));
	EXPECT_FALSE(CAddOnStorage(m_Mod).list(names, m_Error));
}

TEST_F(CAddOnStorageTest, atSignInThePath)
{
	const string mod = m_Scratch.mkdir("games@home/uiaddon/mod");
	const CAddOnStorage storage(mod);
	EXPECT_TRUE(storage.write("a.txt", "text", m_Error)) << m_Error;
	string text;
	bool found;
	EXPECT_TRUE(storage.read("a.txt", text, found, m_Error)) << m_Error;
	EXPECT_EQ("text", text);
	for (uint i = 0; i < 4; ++i)
		EXPECT_EQ(i < 3, storage.write(toString("%u.txt", i), string(8 * MB, 'a'), m_Error));
}

TEST_F(CAddOnStorageTest, links)
{
	const string outside = m_Scratch.mkdir("outside");
	m_Scratch.write("outside/a.txt", "outside");
	ASSERT_TRUE(NLUTPIPELINE::linkDirectory(m_Mod + "saved", outside));
	EXPECT_EQ("(error)", read("a.txt"));
	EXPECT_FALSE(write("a.txt", "x"));
	EXPECT_FALSE(remove("a.txt"));
	NLUTPIPELINE::unlinkDirectory(m_Mod + "saved");

	EXPECT_TRUE(write("b.txt", "x")) << m_Error;
	hardLink(m_Mod + "saved/a.txt", outside + "a.txt");
	hardLink(m_Mod + "saved/b.txt.tmp", outside + "a.txt");
	EXPECT_EQ("(error)", read("a.txt"));
	EXPECT_FALSE(remove("a.txt"));
	EXPECT_FALSE(write("b.txt", "y"));
	// it takes room all the same
	m_Scratch.write("outside/a.txt", string(32 * 1024 * 1024, 'a'));
	EXPECT_FALSE(write("c.txt", "x"));
	EXPECT_NE(string::npos, m_Error.find("more than")) << m_Error;
	m_Scratch.write("outside/a.txt", "outside");
	// name and text in the wrong order
	EXPECT_FALSE(write(string(5000, 'x'), "c.txt"));
	EXPECT_NE(string::npos, m_Error.find("then .txt or .json")) << m_Error;
	EXPECT_EQ("x", read("b.txt"));
	EXPECT_EQ(std::vector<string>{ "b.txt" }, list());
	EXPECT_EQ(7u, CFile::getFileSize(outside + "a.txt"));

	// the directory of the add-on itself may be one
	ASSERT_TRUE(NLUTPIPELINE::linkDirectory("uiaddon/linked", outside));
	CAddOnStorage linked(CPath::getFullPath("uiaddon/linked"));
	EXPECT_TRUE(linked.write("a.txt", "x", m_Error)) << m_Error;
	EXPECT_TRUE(CFile::fileExists(outside + "saved/a.txt"));
	NLUTPIPELINE::unlinkDirectory("uiaddon/linked");
}

// A link to a file that is not there yet must not be taken for no file: the write would make it, outside the add-on
TEST_F(CAddOnStorageTest, linkToAMissingFile)
{
	const string outside = m_Scratch.mkdir("outside");
	EXPECT_TRUE(write("a.txt", "old"));
	ASSERT_TRUE(NLUTPIPELINE::linkDirectory(m_Mod + "saved/a.txt.tmp", outside + "missing"));
	EXPECT_FALSE(write("a.txt", "new"));
	EXPECT_NE(string::npos, m_Error.find("in the way")) << m_Error;
	EXPECT_TRUE(NLUTPIPELINE::unlinkDirectory(m_Mod + "saved/a.txt.tmp"));

#ifdef NL_OS_WINDOWS
	// needs an administrator, or the developer mode of Windows (flag 2)
	if (!CreateSymbolicLinkA((m_Mod + "saved/a.txt.tmp").c_str(), (outside + "missing.cmd").c_str(), 2))
	{
		ASSERT_EQ(ERROR_PRIVILEGE_NOT_HELD, GetLastError());
		GTEST_SKIP() << "no right to make a link to a file";
	}
#else
	ASSERT_EQ(0, symlink((outside + "missing.cmd").c_str(), (m_Mod + "saved/a.txt.tmp").c_str()));
#endif
	EXPECT_FALSE(write("a.txt", "new"));
	EXPECT_FALSE(CFile::isExists(outside + "missing.cmd"));
	EXPECT_EQ("old", read("a.txt"));
	EXPECT_TRUE(CFile::deleteFile(m_Mod + "saved/a.txt.tmp"));
}

TEST_F(CAddOnStorageTest, readOnlyFile)
{
	EXPECT_TRUE(write("a.txt", "old"));
#ifdef NL_OS_WINDOWS
	ASSERT_NE(0, SetFileAttributesA((m_Mod + "saved/a.txt").c_str(), FILE_ATTRIBUTE_READONLY));
#else
	ASSERT_EQ(0, chmod((m_Mod + "saved/a.txt").c_str(), 0444));
#endif
	EXPECT_TRUE(write("a.txt", "new")) << m_Error;
	EXPECT_EQ("new", read("a.txt"));
}

TEST_F(CAddOnStorageTest, fileThatCannotBeReplaced)
{
	EXPECT_TRUE(write("a.txt", "old"));
	CFile::createDirectory(m_Mod + "saved/b.txt");
	EXPECT_EQ("(error)", read("b.txt"));
	EXPECT_FALSE(write("b.txt", "new"));
	EXPECT_FALSE(CFile::isExists(m_Mod + "saved/b.txt.tmp"));
#ifdef NL_OS_WINDOWS
	// open in a program that lets nobody else in
	HANDLE file = CreateFileA((m_Mod + "saved/a.txt").c_str(), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
	ASSERT_NE(INVALID_HANDLE_VALUE, file);
	EXPECT_FALSE(write("a.txt", "new"));
	EXPECT_EQ("(error)", read("a.txt"));
	EXPECT_FALSE(remove("a.txt"));
	CloseHandle(file);
	EXPECT_EQ("old", read("a.txt"));
#endif
}

TEST_F(CAddOnStorageTest, hugeFile)
{
	// a size of 32 bits would be 0 here
	const string huge = m_Scratch.write("uiaddon/mod/saved/huge.txt", "");
#ifdef NL_OS_WINDOWS
	HANDLE file = CreateFileA(huge.c_str(), GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
	ASSERT_NE(INVALID_HANDLE_VALUE, file);
	LARGE_INTEGER size;
	size.QuadPart = (sint64)4096 * MB;
	DWORD written;
	EXPECT_NE(0, DeviceIoControl(file, FSCTL_SET_SPARSE, NULL, 0, NULL, 0, &written, NULL));
	EXPECT_NE(0, SetFilePointerEx(file, size, NULL, FILE_BEGIN));
	EXPECT_NE(0, SetEndOfFile(file));
	CloseHandle(file);
#else
	ASSERT_EQ(0, truncate(huge.c_str(), (off_t)4096 * MB));
#endif
	EXPECT_EQ("(error)", read("huge.txt"));
	EXPECT_NE(string::npos, m_Error.find("larger than 8 MB")) << m_Error;
}

TEST_F(CAddOnStorageTest, directoryOfAnAddOn)
{
	const string full = m_Scratch.dir();
	EXPECT_EQ(m_Mod, CAddOnStorage::getAddOnDirectory(full + "uiaddon/mod/mod.xml", full + "uiaddon/mod/lib/mod.lua", m_Error));
	EXPECT_EQ(m_Mod, CAddOnStorage::getAddOnDirectory("uiaddon/mod/mod.xml", "uiaddon/mod/mod.lua", m_Error));
	EXPECT_EQ(m_Mod, CAddOnStorage::getAddOnDirectory("./uiaddon/mod/mod.xml", "uiaddon/x/../mod/mod.lua", m_Error));
	EXPECT_TRUE(CAddOnStorage::isAddOnFile("./uiaddon/mod.xml"));
	EXPECT_TRUE(CAddOnStorage::isAddOnFile("UIADDON/mod/mod.xml"));
	EXPECT_TRUE(CAddOnStorage::isAddOnFile("./uiaddon\\mod\\mod.xml"));
	EXPECT_EQ(m_Mod, CAddOnStorage::getAddOnDirectory("./uiaddon\\mod\\mod.xml", "uiaddon/mod/lib\\mod.lua", m_Error));
	EXPECT_FALSE(CAddOnStorage::isAddOnFile("user/uiaddon/mod.xml"));
	EXPECT_FALSE(CAddOnStorage::isAddOnFile("mod.xml"));
	ASSERT_TRUE(CPath::setCurrentPath(m_Scratch.mkdir("games@home")));
	EXPECT_EQ(full + "games@home/uiaddon/mod/", CAddOnStorage::getAddOnDirectory("uiaddon/mod/mod.xml", "uiaddon/mod/mod.lua", m_Error));
	ASSERT_TRUE(CPath::setCurrentPath(full));

	const char *none[][2] = { { "uiaddon/mod.xml", "uiaddon/mod.lua" }, { "user/mod/mod.xml", "user/mod/mod.lua" }, { "", "uiaddon/mod/mod.lua" },
		{ "uiaddon/mod/mod.xml", "uiaddon/mod2/mod.lua" }, { "uiaddon/mod/mod.xml", "uiaddon/mod.lua" },
		{ "uiaddon/../user/mod/mod.xml", "user/mod/mod.lua" }, { "uiaddon2/mod/mod.xml", "uiaddon2/mod/mod.lua" } };
	for (const auto &files : none)
	{
		m_Error.clear();
		EXPECT_EQ("", CAddOnStorage::getAddOnDirectory(files[0], files[1], m_Error)) << files[0] << " " << files[1];
		EXPECT_NE("", m_Error);
	}
}

/// The table as a script sees it
class CAddOnStorageLuaTest : public CAddOnStorageTest
{
protected:
	void push(const string &directory, const string &error)
	{
		CAddOnStorage::push(m_Lua, directory, error);
		lua_setglobal(m_Lua.getStatePointer(), "storage");
	}
	/// The results of an expression, joined with '|'
	string run(const string &expression)
	{
		m_Lua.executeScript("local r = (function(...) return {n = select('#', ...), ...} end)(" + expression + ")\n"
		    "for i = 1, r.n do r[i] = tostring(r[i]) end return table.concat(r, '|')", 1);
		string result;
		m_Lua.toString(-1, result);
		m_Lua.pop();
		return result;
	}

	NLGUI::CLuaState m_Lua;
};

TEST_F(CAddOnStorageLuaTest, functions)
{
	push(m_Mod, "");
	EXPECT_EQ("nil", run("storage.read('a.txt')"));
	EXPECT_EQ("true", run("storage.write('a.txt', 'x')"));
	EXPECT_EQ("x", run("storage.read('a.txt')"));
	EXPECT_EQ("a.txt|1", run("storage.list()[1], #storage.list()"));
	EXPECT_EQ("true", run("storage.remove('a.txt')"));
	EXPECT_EQ("0", run("#storage.list()"));
	EXPECT_EQ(m_Mod + "saved/", run("storage.path()"));

	EXPECT_EQ(0u, run("storage.write('a.lua', 'x')").find("nil|'a.lua' is no name"));
	EXPECT_EQ(0u, run("storage.read('../a.txt')").find("nil|"));
	EXPECT_EQ(0u, run("storage.remove('a')").find("nil|"));
	// wrong arguments are no Lua error
	EXPECT_EQ(0u, run("storage.read()").find("nil|argument 1 is not a string"));
	EXPECT_EQ(0u, run("storage.write('a.txt')").find("nil|argument 2 is not a string"));
	EXPECT_EQ(0u, run("storage.write('a.txt', {})").find("nil|argument 2 is not a string"));
	EXPECT_EQ(0u, run("storage:read('a.txt')").find("nil|argument 1 is not a string"));
	EXPECT_EQ(0u, run("storage.remove(nil)").find("nil|argument 1 is not a string"));
}

TEST_F(CAddOnStorageLuaTest, listThatFails)
{
	m_Scratch.write("uiaddon/mod/saved", "a file");
	push(m_Mod, "");
	EXPECT_EQ(0u, run("storage.list()").find("nil|"));
}

TEST_F(CAddOnStorageLuaTest, withoutStorage)
{
	push("", "the reason");
	const char *calls[] = { "read('a.txt')", "write('a.txt', 'x')", "remove('a.txt')", "list()", "path()" };
	for (const char *call : calls)
		EXPECT_EQ("nil|the reason", run(string("storage.") + call)) << call;
}
