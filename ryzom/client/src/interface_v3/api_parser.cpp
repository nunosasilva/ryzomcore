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

#include "stdpch.h"

#include "api_parser.h"

#include "nel/gui/interface_group.h"
#include "nel/gui/lua_manager.h"

using namespace NLMISC;
using namespace NLGUI;

// ***************************************************************************
/// Call ApiBinding:method(attributes of the tag, with its name in "tag" and the id of the element in "path")
static CLuaObject callBinding(const char *method, xmlNodePtr cur, const std::string &path)
{
	CLuaState &ls = *CLuaManager::getInstance().getLuaState();
	CLuaStackRestorer lsr(&ls, ls.getTop());
	CLuaObject result;

	ls.pushGlobalTable();
	CLuaObject binding = CLuaObject(ls)["ApiBinding"];
	if (!binding.isTable())
	{
		nlwarning("%s: api_binding.lua is not loaded", path.c_str());
		return result;
	}

	ls.newTable();
	CLuaObject attributes(ls);
	for (xmlAttrPtr attribute = cur->properties; attribute; attribute = attribute->next)
	{
		CXMLAutoPtr value((const char *)xmlGetProp(cur, attribute->name));
		if (value)
			attributes.setValue((const char *)attribute->name, value.str());
	}
	attributes.setValue("tag", (const char *)cur->name);
	attributes.setValue("path", path);
	attributes.push();
	if (binding.callMethodByNameNoThrow(method, 1, 1))
		result.pop(ls);
	return result;
}

// ***************************************************************************
CApiParser::CApiParser()
{
	parsingStage |= GroupChildren;
}

// ***************************************************************************
bool CApiParser::parse(xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	const size_t first = parentGroup->getGroups().size();
	callBinding("openBlock", cur, parentGroup->getId());
	const bool ok = parser->parseGroupChildren(cur, parentGroup, false);

	// the group that tells when the block is on the screen
	const std::vector<CInterfaceGroup *> &groups = parentGroup->getGroups();
	CInterfaceGroup *shown = first < groups.size() ? groups[first] : parentGroup;
	callBinding("closeBlock", cur, shown->getId());
	shown->setLuaScriptOnDraw("ApiBinding:onDraw('" + shown->getId() + "')");
	return ok;
}

// ***************************************************************************
CLinksParser::CLinksParser()
{
	parsingStage |= EachChild;
}

// ***************************************************************************
bool CLinksParser::parse(xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if (!strcmp((const char *)cur->name, "api") || (!xmlHasProp(cur, BAD_CAST "links") && !xmlHasProp(cur, BAD_CAST "api")))
		return true;

	CXMLAutoPtr id((const char *)xmlGetProp(cur, BAD_CAST "id"));
	CLuaObject changes = callBinding("addElement", cur, parentGroup->getId() + ":" + (id ? id.str() : ""));
	if (changes.isValid() && changes.isTable())
	{
		ENUM_LUA_TABLE(changes, it)
			xmlSetProp(cur, BAD_CAST it.nextKey().toString().c_str(), BAD_CAST it.nextValue().toString().c_str());
	}
	return true;
}
