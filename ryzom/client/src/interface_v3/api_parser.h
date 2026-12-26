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

#ifndef CL_API_PARSER_H
#define CL_API_PARSER_H

#include "nel/gui/interface_parser.h"

/** <api>: what the answers of the API fill. The tag is transparent, its children are those of the group around it.
  * Everything is done by the script api_binding.lua, which is given the attributes of the tag.
  */
class CApiParser : public NLGUI::CInterfaceParser::IParserModule
{
public:
	CApiParser();

	bool parse(xmlNodePtr cur, NLGUI::CInterfaceGroup *parentGroup) NL_OVERRIDE;
};

/** The attributes "api" and "links" of any element. They are given to the same script, which answers the attributes to
  * change (the events that run the links...).
  */
class CLinksParser : public NLGUI::CInterfaceParser::IParserModule
{
public:
	CLinksParser();

	bool parse(xmlNodePtr cur, NLGUI::CInterfaceGroup *parentGroup) NL_OVERRIDE;
};

#endif // CL_API_PARSER_H
