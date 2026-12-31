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
#include "lua_web_get.h"

#include "nel/gui/group_html.h"
#include "nel/gui/lua_manager.h"

#include "../user_agent.h"

using namespace NLMISC;
using namespace NLGUI;
using namespace std;

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

// the parameters a page of a trusted domain gets: who is connected, and the key that proves it
extern void addWebIGParams(string &url, bool trustedDomain);

// ***************************************************************************
static bool isTrustedHost(const string &host)
{
	return CGroupHTML::isTrustedHost(host);
}

// ***************************************************************************
CLuaWebGet::CLuaWebGet()
    : _Fetcher(isTrustedHost)
    , _UserAgentSet(false)
{
}

// ***************************************************************************
CLuaWebGet &CLuaWebGet::getInstance()
{
	static CLuaWebGet instance;
	return instance;
}

// ***************************************************************************
// An error is returned to the script, never raised
static int luaFailed(lua_State *L, const string &error)
{
	lua_pushnil(L);
	lua_pushlstring(L, error.data(), error.size());
	return 2;
}

// ***************************************************************************
int CLuaWebGet::luaWebGet(CLuaState &ls)
{
	lua_State *L = ls.getStatePointer();
	CLuaWebGet &self = getInstance();

	if (lua_type(L, 1) != LUA_TSTRING)
		return luaFailed(L, "webGet: argument 1 is not a string, the address");
	if (lua_type(L, 2) != LUA_TFUNCTION)
		return luaFailed(L, "webGet: argument 2 is not a function, the callback");
	const int optionsType = lua_type(L, 3);
	if (optionsType != LUA_TNONE && optionsType != LUA_TNIL && optionsType != LUA_TTABLE)
		return luaFailed(L, "webGet: argument 3 is not a table, the options");

	bool identity = false;
	if (optionsType == LUA_TTABLE)
	{
		lua_getfield(L, 3, "identity");
		identity = lua_toboolean(L, -1) != 0;
		lua_pop(L, 1);
	}

	size_t length;
	const char *text = lua_tolstring(L, 1, &length);
	string url(text, length);

	// The address is checked as the script wrote it, then again by the fetcher with what is added here
	string host, normalized, error;
	if (!NLWEB::CJsonFetcher::checkUrl(url, host, normalized, error))
		return luaFailed(L, "webGet: " + error);
	if (!isTrustedHost(host))
		return luaFailed(L, "webGet: '" + host + "' is not a trusted domain of the client");
	url = normalized;

	if (identity)
	{
		// (a '$' is a field that addWebIGParams() fills in, like the position of the character)
		if (url.find('$') != string::npos)
			return luaFailed(L, "webGet: an address with a '$' cannot be asked with the identity");
		const string::size_type size = url.size();
		addWebIGParams(url, true);
		if (url.size() == size)
			return luaFailed(L, "webGet: no character is connected, the identity cannot be sent");
	}

	if (!self._UserAgentSet)
	{
		self._Fetcher.setUserAgent(getUserAgent());
		self._UserAgentSet = true;
	}

	const uint32 id = self._Fetcher.get(url, error);
	if (id == 0)
		return luaFailed(L, "webGet: " + error);

	CCallback callback;
	callback.State = L;
	lua_pushvalue(L, 2);
	callback.Reference = luaL_ref(L, LUA_REGISTRYINDEX);
	self._Callbacks[id] = callback;

	lua_pushboolean(L, 1);
	return 1;
}

// ***************************************************************************
static const char *getReason(NLWEB::CJsonFetcher::TResult result)
{
	switch (result)
	{
	case NLWEB::CJsonFetcher::Timeout: return "timeout";
	case NLWEB::CJsonFetcher::Status: return "status";
	case NLWEB::CJsonFetcher::NotJson: return "type";
	case NLWEB::CJsonFetcher::TooLarge: return "size";
	default: return "network";
	}
}

// ***************************************************************************
void CLuaWebGet::update()
{
	if (_Fetcher.getRequestCount() == 0)
		return;

	vector<NLWEB::CJsonFetcher::CAnswer> answers;
	_Fetcher.update(answers);
	if (answers.empty())
		return;

	CLuaState *ls = CLuaManager::getInstance().getLuaState();
	lua_State *L = ls ? ls->getStatePointer() : NULL;

	for (uint i = 0; i < answers.size(); ++i)
	{
		const NLWEB::CJsonFetcher::CAnswer &answer = answers[i];
		// (a callback can call webGet() or end in cancelAll(): the map is read again for each answer)
		map<uint32, CCallback>::iterator it = _Callbacks.find(answer.Id);
		if (it == _Callbacks.end())
			continue;
		const CCallback callback = it->second;
		_Callbacks.erase(it);

		// the callback of another Lua state is gone with it
		if (!L || callback.State != L)
			continue;

		const int top = lua_gettop(L);
		lua_rawgeti(L, LUA_REGISTRYINDEX, callback.Reference);
		luaL_unref(L, LUA_REGISTRYINDEX, callback.Reference);
		if (answer.Result == NLWEB::CJsonFetcher::Ok)
		{
			lua_pushlstring(L, answer.Text.data(), answer.Text.size());
			lua_pushnil(L);
		}
		else
		{
			lua_pushnil(L);
			lua_newtable(L);
			lua_pushstring(L, getReason(answer.Result));
			lua_setfield(L, -2, "reason");
			if (answer.Status != 0)
			{
				lua_pushinteger(L, (lua_Integer)answer.Status);
				lua_setfield(L, -2, "status");
			}
		}
		if (lua_pcall(L, 2, 0, 0) != 0)
		{
			const char *message = lua_tostring(L, -1);
			nlwarning("webGet: error in the callback: %s", message ? message : "?");
		}
		lua_settop(L, top);
	}
}

// ***************************************************************************
void CLuaWebGet::cancelAll()
{
	_Fetcher.cancelAll();
	_Callbacks.clear();
}

/* end of lua_web_get.cpp */
