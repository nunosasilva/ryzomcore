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

#ifndef CL_LUA_WEB_GET_H
#define CL_LUA_WEB_GET_H

#include "nel/misc/types_nl.h"
#include "nel/gui/lua_helper.h"
#include "nel/web/json_fetcher.h"

#include <map>
#include <string>

// ***************************************************************************
/**
 * The Lua function webGet(url, callback [, options]): a script reads a JSON text from a trusted domain of the client.
 * See NLWEB::CJsonFetcher for what is allowed, and docs/ui/lua.md for the function.
 *
 * The answer is a text for the script to decode: it is never run, and never written to a file.
 */
class CLuaWebGet
{
public:
	static CLuaWebGet &getInstance();

	/// The Lua function
	static int luaWebGet(NLGUI::CLuaState &ls);

	/// Goes on with the transfers and calls the callbacks of those that ended. Called each frame.
	void update();

	/// Forgets every request: to call before the Lua state is reset, the callbacks belong to it
	void cancelAll();

private:
	CLuaWebGet();

	struct CCallback
	{
		lua_State *State;
		int Reference;
	};

	NLWEB::CJsonFetcher _Fetcher;
	std::map<uint32, CCallback> _Callbacks;
	bool _UserAgentSet;
};

#endif // CL_LUA_WEB_GET_H

/* end of lua_web_get.h */
