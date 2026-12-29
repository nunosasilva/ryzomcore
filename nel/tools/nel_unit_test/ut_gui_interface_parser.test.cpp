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

#include <string>
#include <vector>

#include <nel/misc/big_file.h>
#include <nel/misc/file.h>
#include <nel/misc/path.h>
#include <nel/misc/rgba.h>
#include <nel/gui/interface_parser.h>
#include <nel/gui/lua_helper.h>
#include <nel/gui/lua_manager.h>
#include <nel/gui/widget_manager.h>

#include "ut_pipeline_scratch.h"

using NLGUI::CInterfaceParser;
using NLMISC::CFile;
using NLMISC::CPath;

namespace {

const char *Good = "<interface_config>\n</interface_config>\n";
const char *CutOff = "<interface_config>\n<group id=\"a\">\n";

/// A document that loads another one while it is parsed, as a script with parseInterfaceFromString does
class CNestedParse : public CInterfaceParser::IParserModule
{
public:
	CNestedParse(const char *document = CutOff, bool isFilename = false) : Document(document), IsFilename(isFilename) { parsingStage = Unresolved; }
	bool parse(xmlNodePtr, NLGUI::CInterfaceGroup *) NL_OVERRIDE
	{
		++Calls;
		return parser->parseInterface(std::vector<std::string>(1, Document), true, IsFilename);
	}

	const char *Document;
	bool IsFilename;
	uint Calls = 0;
};

/// Gives each script the interface file that loads it, and lets the scripts of "ut_optional.xml" be missing
class CLuaFileCallback : public CInterfaceParser::ILuaFileCallbackClass
{
public:
	int pushLuaFileArguments(NLGUI::CLuaState &ls, const std::string &xmlFile, const std::string &luaFile) NL_OVERRIDE
	{
		ls.push(CFile::getFilename(xmlFile));
		ls.push(CFile::getFilename(luaFile));
		return 2;
	}
	bool isLuaFileOptional(const std::string &xmlFile, const std::string &luaFile) NL_OVERRIDE
	{
		return CFile::getFilename(xmlFile) == "ut_optional.xml" || CFile::getFilename(luaFile) == "ut_syntax.lua";
	}
};

const char *LogArguments = "local xml, lua = ...\nut_log = (ut_log or '') .. tostring(xml) .. '>' .. tostring(lua) .. ' '\n";

}

/// A failed load names the file, where it was found and the reason
class CUTGuiInterfaceParser : public testing::Test
{
protected:
	CUTGuiInterfaceParser() : m_Scratch("interface_parser") {}

	void SetUp() override
	{
		// never released, see ut_gui_edit_box.test.cpp
		NLGUI::CWidgetManager::getInstance();
		add("ut_good.xml", Good);
	}
	void TearDown() override { CPath::clearMap(); }

	void add(const std::string &name, const std::string &content) { CPath::addSearchFile(m_Scratch.write(name, content)); }

	std::string found(const std::string &name) const { return name + " (" + m_Scratch.dir() + name + ")"; }

	bool parse(const std::string &first, const std::string &second = std::string(), bool isFilename = true)
	{
		std::vector<std::string> files(1, first);
		if (!second.empty())
			files.push_back(second);
		return m_Parser.parseInterface(files, false, isFilename);
	}

	/// The error of a file loaded first, and as a further file; both have to be the same
	std::string errorOf(const std::string &name)
	{
		EXPECT_FALSE(parse(name));
		const std::string error = m_Parser.getParseError();
		EXPECT_FALSE(parse("ut_good.xml", name));
		EXPECT_EQ(error, m_Parser.getParseError());
		return error;
	}

	NLUTPIPELINE::CNelContext m_Context;
	NLUTPIPELINE::CScratchDir m_Scratch;
	CInterfaceParser m_Parser;
};

TEST_F(CUTGuiInterfaceParser, missingFile)
{
	EXPECT_EQ("error while loading the xml interface file ut_%s_missing.xml: Path not found for ut_%s_missing.xml",
	    errorOf("ut_%s_missing.xml"));
}

TEST_F(CUTGuiInterfaceParser, emptyFile)
{
	add("ut_empty.xml", "");
	EXPECT_EQ("could not open file " + found("ut_empty.xml") + ", or it is empty", errorOf("ut_empty.xml"));
}

TEST_F(CUTGuiInterfaceParser, fileTooShortToRead)
{
	add("ut_short.xml", "<i");
	const std::string error = errorOf("ut_short.xml");
	EXPECT_EQ(0u, error.find("error while loading the xml interface file " + found("ut_short.xml") + ": Read error in file")) << error;
}

TEST_F(CUTGuiInterfaceParser, fileCutOff)
{
	add("ut_cut_off.xml", CutOff);
	const std::string error = errorOf("ut_cut_off.xml");
	EXPECT_EQ(0u, error.find("error while loading the xml interface file " + found("ut_cut_off.xml") + ": ")) << error;
	EXPECT_NE(std::string::npos, error.find("line 2: parser error : ")) << error;
}

TEST_F(CUTGuiInterfaceParser, fileWithoutElement)
{
	add("ut_no_root.xml", "<?xml version=\"1.0\"?>\n<!-- nothing -->\n");
	const std::string error = errorOf("ut_no_root.xml");
	EXPECT_EQ(0u, error.find("error while loading the xml interface file " + found("ut_no_root.xml") + ": ")) << error;
	EXPECT_LT(error.find("): ") + 3, error.size()) << error;
}

TEST_F(CUTGuiInterfaceParser, wrongRootElement)
{
	add("ut_wrong_root.xml", "<html></html>");
	EXPECT_EQ("wrong root element in xml file " + found("ut_wrong_root.xml") + ", should be interface_config", errorOf("ut_wrong_root.xml"));
}

TEST_F(CUTGuiInterfaceParser, brokenScript)
{
	EXPECT_FALSE(parse(CutOff, "", false));
	const std::string error = m_Parser.getParseError();
	EXPECT_EQ(0u, error.find("error while loading the xml interface file <script as string>: ")) << error;
	EXPECT_NE(std::string::npos, error.find("line 2: parser error : ")) << error;
}

TEST_F(CUTGuiInterfaceParser, emptyScript)
{
	EXPECT_FALSE(parse("", "", false));
	EXPECT_EQ("no root element in xml file <script as string>", m_Parser.getParseError());
}

TEST_F(CUTGuiInterfaceParser, goodFileAfterAFailedOne)
{
	EXPECT_FALSE(parse("ut_missing.xml"));
	EXPECT_FALSE(m_Parser.getParseError().empty());
	EXPECT_TRUE(parse("ut_good.xml", "ut_good.xml"));
	EXPECT_EQ("", m_Parser.getParseError());
}

TEST_F(CUTGuiInterfaceParser, failedLoadInsideAGoodOne)
{
	CNestedParse *nested = new CNestedParse();
	m_Parser.addModule("nested", nested);
	EXPECT_TRUE(parse("<interface_config><nested/></interface_config>", "", false));
	EXPECT_EQ(1u, nested->Calls);
	EXPECT_EQ("", m_Parser.getParseError());
}

TEST_F(CUTGuiInterfaceParser, brokenKeysFileIsMovedToItsBackup)
{
	const std::string previous = CPath::getCurrentPath();
	m_Scratch.write("save/keys_ut.xml", CutOff);
	ASSERT_TRUE(CPath::setCurrentPath(m_Scratch.dir()));
	EXPECT_FALSE(parse("ut_good.xml", "save/keys_ut.xml"));
	EXPECT_NE(std::string::npos, m_Parser.getParseError().find("save/keys_ut.xml"));
	EXPECT_FALSE(CFile::fileExists("save/keys_ut.xml"));
	EXPECT_TRUE(CFile::fileExists("save/keys_ut.xml.backup"));
	EXPECT_TRUE(CPath::setCurrentPath(previous));
}

/// The arguments of the scripts loaded through <lua file="...">
class CUTGuiLuaFileArguments : public CUTGuiInterfaceParser
{
protected:
	void SetUp() override
	{
		CUTGuiInterfaceParser::SetUp();
		m_Parser.setLuaFileCallback(&m_Callback);
		add("ut_a.lua", LogArguments);
		add("ut_b.lua", LogArguments);
		add("ut_a.xml", "<interface_config><lua file=\"ut_a.lua\"/></interface_config>");
		add("ut_b.xml", "<interface_config><lua file=\"ut_b.lua\"/><lua file=\"ut_a.lua\"/></interface_config>");
		state().executeScript("ut_log = nil");
	}

	static NLGUI::CLuaState &state() { return *NLGUI::CLuaManager::getInstance().getLuaState(); }

	static std::string log()
	{
		state().executeScript("return ut_log or ''", 1);
		std::string result;
		state().toString(-1, result);
		state().pop();
		return result;
	}

	CLuaFileCallback m_Callback;
};

TEST_F(CUTGuiLuaFileArguments, eachScriptGetsItsInterfaceFile)
{
	EXPECT_TRUE(parse("ut_a.xml", "ut_b.xml"));
	EXPECT_EQ("ut_a.xml>ut_a.lua ut_b.xml>ut_b.lua ut_b.xml>ut_a.lua ", log());
}

TEST_F(CUTGuiLuaFileArguments, documentLoadedMeanwhileKeepsTheFiles)
{
	add("ut_nested.xml", "<interface_config><nested/><lua file=\"ut_a.lua\"/></interface_config>");
	m_Parser.addModule("nested", new CNestedParse("<interface_config><lua file=\"ut_b.lua\"/></interface_config>"));
	EXPECT_TRUE(parse("ut_nested.xml", "ut_b.xml"));
	EXPECT_EQ(">ut_b.lua ut_nested.xml>ut_a.lua ut_b.xml>ut_b.lua ut_b.xml>ut_a.lua ", log());
}

TEST_F(CUTGuiLuaFileArguments, fileLoadedMeanwhileKeepsTheFiles)
{
	add("ut_nested.xml", "<interface_config><nested/><lua file=\"ut_a.lua\"/></interface_config>");
	m_Parser.addModule("nested", new CNestedParse("ut_b.xml", true));
	EXPECT_TRUE(parse("ut_nested.xml"));
	EXPECT_EQ(">ut_b.lua >ut_a.lua ut_nested.xml>ut_a.lua ", log());
}

TEST_F(CUTGuiLuaFileArguments, noInterfaceFile)
{
	std::string error;
	EXPECT_TRUE(m_Parser.loadLUA("ut_a.lua", error));
	EXPECT_TRUE(parse("<interface_config><lua file=\"ut_b.lua\"/></interface_config>", "", false));
	EXPECT_EQ(">ut_a.lua >ut_b.lua ", log());
}

TEST_F(CUTGuiLuaFileArguments, noCallback)
{
	m_Parser.setLuaFileCallback(nullptr);
	EXPECT_TRUE(parse("ut_a.xml"));
	EXPECT_EQ("nil>nil ", log());
	std::string error;
	EXPECT_FALSE(m_Parser.loadLUA("ut_missing.lua", error));
	EXPECT_NE(std::string::npos, error.find("ut_missing.lua"));
}

TEST_F(CUTGuiLuaFileArguments, missingScriptOfAnOptionalFile)
{
	add("ut_optional.xml", "<interface_config><lua file=\"ut_missing.lua\"/><lua file=\"ut_a.lua\"/></interface_config>");
	EXPECT_TRUE(parse("ut_optional.xml"));
	EXPECT_EQ("ut_optional.xml>ut_a.lua ", log());
}

TEST_F(CUTGuiLuaFileArguments, failingScriptOfAnOptionalFile)
{
	const int top = state().getTop();
	add("ut_syntax.lua", "ut_log = = 1");
	add("ut_error.lua", "error('stop')");
	add("ut_optional.xml", "<interface_config><lua file=\"ut_syntax.lua\"/><lua file=\"ut_error.lua\"/><lua file=\"ut_a.lua\"/></interface_config>");
	EXPECT_TRUE(parse("ut_optional.xml"));
	add("ut_replaced.xml", "<interface_config><lua file=\"ut_syntax.lua\"/><lua file=\"ut_a.lua\"/></interface_config>");
	EXPECT_TRUE(parse("ut_replaced.xml"));
	EXPECT_EQ("ut_optional.xml>ut_a.lua ut_replaced.xml>ut_a.lua ", log());
	EXPECT_EQ(top, state().getTop());
}

TEST_F(CUTGuiLuaFileArguments, precompiledScript)
{
	NLGUI::CLuaState &ls = state();
	const int top = ls.getTop();
	ls.executeScript("return string.dump(function() ut_log = 'precompiled' end)", 1);
	size_t size = 0;
	const char *code = lua_tolstring(ls.getStatePointer(), -1, &size);
	const std::string binary(code, size);
	ls.pop();
	ASSERT_EQ('\x1b', binary[0]);

	add("ut_binary.lua", binary);
	add("ut_optional.xml", "<interface_config><lua file=\"ut_binary.lua\"/><lua file=\"ut_a.lua\"/></interface_config>");
	EXPECT_TRUE(parse("ut_optional.xml"));
	EXPECT_EQ("ut_optional.xml>ut_a.lua ", log());

	std::string error;
	EXPECT_FALSE(m_Parser.loadLUA("ut_binary.lua", error));
	EXPECT_NE(std::string::npos, error.find("only text chunks are allowed")) << error;
	EXPECT_NE(std::string::npos, error.find("ut_binary.lua")) << error;
	EXPECT_THROW(ls.executeScript(binary), NLGUI::ELuaParseError);
	EXPECT_THROW(ls.executeSmallScript(binary), NLGUI::ELuaParseError);
	ls.executeScript("return tostring(loadfile('ut_binary.lua'))", 1);
	std::string loaded;
	ls.toString(-1, loaded);
	ls.pop();
	EXPECT_EQ("nil", loaded);
	EXPECT_EQ("ut_optional.xml>ut_a.lua ", log());
	EXPECT_EQ(top, ls.getTop());
}

// A file of the client that is missing ends it, a file that a script stored is only not loaded
TEST_F(CUTGuiLuaFileArguments, closedScript)
{
	const std::string previous = CPath::getCurrentPath();
	m_Scratch.write("uiaddon/mod/saved/ut_closed.lua", LogArguments);
	m_Scratch.write("uiaddon/mod/saved/ut_b.lua", LogArguments);
	ASSERT_TRUE(CPath::setCurrentPath(m_Scratch.dir()));
	CPath::setClosedDirectories("uiaddon", "saved");
	EXPECT_FALSE(CPath::isClosed("\xC3\x84pfel"));
	add("ut_page.xml", "<interface_config><lua file=\"uiaddon/mod/saved/ut_closed.lua\"/>"
		"<lua file=\"uiaddon/mod/saved/ut_b.lua\"/>"
		"<lua file=\"ut_a.lua\"/></interface_config>");
	EXPECT_TRUE(parse("ut_page.xml"));
	EXPECT_EQ("ut_page.xml>ut_a.lua ", log());
	EXPECT_TRUE(CPath::setCurrentPath(previous));
	CPath::releaseInstance();
}

#ifdef NL_OS_WINDOWS
// The name alone would be found by lookup()
TEST_F(CUTGuiLuaFileArguments, scriptOnTheNetwork)
{
	EXPECT_TRUE(parse("<interface_config><lua file=\"//ut-no-host/share/ut_b.lua\"/><lua file=\"ut_a.lua\"/></interface_config>", "", false));
	EXPECT_EQ(">ut_a.lua ", log());
}

TEST_F(CUTGuiLuaFileArguments, scriptThatCannotBeRead)
{
	// opened, but another program has locked its content
	HANDLE file = CreateFileA(CPath::lookup("ut_a.lua").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
	ASSERT_NE(INVALID_HANDLE_VALUE, file);
	ASSERT_NE(0, LockFile(file, 0, 0, 1000, 0));
	const int top = state().getTop();
	EXPECT_TRUE(parse("ut_a.xml", "ut_b.xml"));
	EXPECT_EQ("ut_b.xml>ut_b.lua ", log());
	state().executeScript("local chunk, message = loadfile('ut_a.lua') ut_log = tostring(chunk) .. ' ' .. message");
	EXPECT_EQ("nil cannot read ut_a.lua", log());
	EXPECT_EQ(top, state().getTop());
	CloseHandle(file);
}
#endif

TEST_F(CUTGuiLuaFileArguments, emptyScript)
{
	const int top = state().getTop();
	add("ut_a.lua", "");
	EXPECT_TRUE(parse("ut_a.xml"));
	const std::string empty = m_Scratch.write("ut_empty.lua", "");
	NLMISC::CBigFile::BNP archive;
	archive.BigFileName = m_Scratch.dir() + "ut_empty.bnp";
	ASSERT_TRUE(archive.appendFile(empty));
	ASSERT_TRUE(archive.appendHeader());
	CPath::addSearchBigFile(archive.BigFileName, false, false);
	add("ut_empty.xml", "<interface_config><lua file=\"ut_empty.lua\"/><lua file=\"ut_b.lua\"/></interface_config>");
	EXPECT_TRUE(parse("ut_empty.xml"));
	EXPECT_EQ("ut_empty.xml>ut_b.lua ", log());
	EXPECT_EQ(top, state().getTop());
	NLMISC::CBigFile::getInstance().remove("ut_empty.bnp");
}

TEST_F(CUTGuiLuaFileArguments, executeFileTakesTheArguments)
{
	NLGUI::CLuaState &ls = state();
	const int top = ls.getTop();
	ls.push("x");
	ls.push("y");
	EXPECT_TRUE(ls.executeFile(CPath::lookup("ut_a.lua"), 2));
	EXPECT_EQ("x>y ", log());
	ls.push("x");
	EXPECT_FALSE(ls.executeFile(m_Scratch.dir() + "ut_missing.lua", 1));
	EXPECT_EQ(top, ls.getTop());
}
