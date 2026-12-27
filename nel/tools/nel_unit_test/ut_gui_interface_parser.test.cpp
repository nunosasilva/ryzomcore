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

#include <nel/misc/file.h>
#include <nel/misc/path.h>
#include <nel/misc/rgba.h>
#include <nel/gui/interface_parser.h>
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
	CNestedParse() { parsingStage = Unresolved; }
	bool parse(xmlNodePtr, NLGUI::CInterfaceGroup *) NL_OVERRIDE
	{
		++Calls;
		return parser->parseInterface(std::vector<std::string>(1, CutOff), true, false);
	}

	uint Calls = 0;
};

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
