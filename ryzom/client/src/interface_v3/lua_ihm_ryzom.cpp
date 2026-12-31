// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010-2020  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2013  Laszlo KIS-ADAM (dfighter) <dfighter1985@gmail.com>
// Copyright (C) 2013-2021  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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

#include <algorithm>

// to get rid of you_must_not_use_assert___use_nl_assert___read_debug_h_file messages
#include <cassert>
#ifdef assert
#undef assert
#endif

// Warning: cannot use namespace std,    when using luabind
#ifdef NL_OS_WINDOWS
#  ifndef NL_EXTENDED_FOR_SCOPE
#    undef for
#  endif
#endif

#ifdef NL_DEBUG
#	define assert(x) nlassert(x)
#else
#	define assert(x)
#endif

// Always use unique_ptr with ValyriaTear/luabind on Ubuntu 20,
// since the setting is not stored in build_information.hpp
#ifndef LUABIND_USE_CXX11
#define LUABIND_USE_CXX11
#endif

#include <luabind/luabind.hpp>
// in luabind > 0.6, LUABIND_MAX_ARITY is set to 10
#if LUABIND_MAX_ARITY == 10
#	include <luabind/operator.hpp>
// only luabind > 0.7 have version.hpp (file checked with build system)
#	ifdef HAVE_LUABIND_VERSION
#		include <luabind/version.hpp>
#	endif
#	ifndef LUABIND_VERSION
// luabind 0.7 doesn't define LUABIND_VERSION
#		define LUABIND_VERSION 700
#	endif
// luabind 0.6 doesn't define LUABIND_VERSION but LUABIND_MAX_ARITY is set to 5
#elif LUABIND_MAX_ARITY == 5
#	define LUABIND_VERSION 600
#else
#	pragma error("luabind version not recognized")
#endif

#include "lua_ihm_ryzom.h"
#include "lua_web_get.h"
#include "nel/gui/lua_ihm_ucstring.h"
#include "interface_manager.h"
#include "nel/gui/lua_helper.h"
#include "nel/gui/lua_object.h"

#include "nel/gui/lua_ihm.h"
#include "nel/gui/reflect.h"
#include "nel/gui/action_handler.h"
#include "action_handler_tools.h"
#include "interface_manager.h"
#include "nel/gui/interface_group.h"
#include "nel/gui/view_text.h"
#include "game_share/people_pd.h"
#include "nel/gui/group_tree.h"
#include "nel/gui/interface_link.h"
#include "nel/gui/interface_expr.h"
#include "people_interraction.h"
#include "nel/misc/algo.h"
#include "nel/misc/async_file_manager.h"
#include "nel/misc/file.h"
#include "nel/misc/i18n.h"
#include "nel/misc/time_nl.h"
#include "skill_manager.h"
#include "nel/gui/group_html.h"
#include "../net_manager.h"
#include "../user_entity.h"
#include "sphrase_manager.h"
#include "guild_manager.h"
#include "../client_cfg.h"
#include "../sheet_manager.h"
#include "nel/gui/lua_object.h"
#include "game_share/emote_list_parser.h"
#include "game_share/pvp_clan.h"
#include "../weather.h"
#include "../continent_manager.h"
#include "../zone_util.h"
#include "../motion/user_controls.h"
#include "../events_listener.h"
#include "../input.h"
#include "group_html_cs.h"
#include "group_map.h"
#include "bonus_malus.h"
#include "nel/gui/group_editbox.h"
#include "../entities.h"
#include "../sheet_manager.h"				// for emotes
#include "../global.h"						// for emotes
#include "../entity_animation_manager.h"	// for emotes
#include "../net_manager.h"				// for emotes
#include "../client_chat_manager.h"		// for emotes
#include "../login.h"
#include "nel/gui/lua_object.h"
#include "../actions.h"
#include "../bg_downloader_access.h"
#include "../connection.h"
#include "../login_patch.h"
#include "../r2/tool.h"
#include "../r2/editor.h"
#include "../entities.h"
#include "../world_builder.h"
#include "../misc.h"
#include "../gabarit.h"
#include "../view.h"

#include "bot_chat_page_all.h"
#include "chat_text_manager.h"
#include "emoji_manager.h"
#include "gm_window.h"
#include "bot_chat_page_ring_sessions.h"
#include "nel/georges/u_form_loader.h"
#include "nel/georges/u_form.h"
#include "nel/georges/u_form_elm.h"
#include "nel/misc/polygon.h"
#include "nel/misc/i_xml.h"
#include "nel/misc/o_xml.h"
#include "game_share/scenario_entry_points.h"
#include "game_share/bg_downloader_msg.h"
#include "game_share/constants.h"
#include "game_share/visual_slot_manager.h"
#include "nel/gui/lua_manager.h"
#include "pacs_client.h"
#include "character_3d.h"


#ifdef LUA_NEVRAX_VERSION
#include "lua_ide_dll_nevrax/include/lua_ide_dll/ide_interface.h" // external debugger
#endif


#ifdef LUA_NEVRAX_VERSION
extern ILuaIDEInterface* LuaDebuggerIDE;
#endif

using namespace NLMISC;
using namespace NLGUI;
using namespace NL3D;
using namespace NLPACS;
using namespace R2;

extern NLMISC::CLog	g_log;
extern CContinentManager ContinentMngr;
extern CClientChatManager		ChatMngr;
extern CEventsListener		EventsListener;				// Inputs Manager

// ***************************************************************************
class CHandlerLUA : public IActionHandler
{
public:
	void execute(CCtrlBase *pCaller,    const std::string &sParams) NL_OVERRIDE
	{
		CInterfaceManager *pIM = CInterfaceManager::getInstance();

		// For getUI() LUA function,    push the UI caller
		if (pCaller)
			_UICallerStack.push_back(pCaller);

		// execute a small script. NB: use a small script here because
		// most often action handlers are called from xml files => lot of redundant script
		CLuaManager::getInstance().executeLuaScript(sParams,   true);

		// pop UI caller
		if (pCaller)
			_UICallerStack.pop_back();
	}

	// get the top of stack Caller to this LUA script
	static CCtrlBase* getUICaller();

private:
	static	std::deque<CRefPtr<CCtrlBase> >		_UICallerStack;
};
REGISTER_ACTION_HANDLER(CHandlerLUA,    "lua");
std::deque<CRefPtr<CCtrlBase> >		CHandlerLUA::_UICallerStack;

// ***************************************************************************
class CHandlerSCRIPT : public IActionHandler
{
public:
	void execute(CCtrlBase * /* pCaller */, const std::string &sParams) NL_OVERRIDE
	{
		// the parameter is a script for the game's Lua, its lines separated by '|', passed as a string argument
		string script = sParams;
		strFindReplace(script, "|", "\n");
		CLuaManager::getInstance().callMethod("game", "executeRyzomScript", script);
	}
};
REGISTER_ACTION_HANDLER(CHandlerSCRIPT,    "script");

// ***************************************************************************
// Allow also to call script from expression
static DECLARE_INTERFACE_USER_FCT(lua)
{
	if (args.size() != 1 || !args[0].toString())
	{
		nlwarning("<lua> requires 1 arg (string=script)");
		return false;
	}

	// Retrieve lua state
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CLuaState *state = CLuaManager::getInstance().getLuaState();

	if (!state)
		return false;

	CLuaState	&ls = *state;
	// *** clear return value
	const	std::string		retId = "__ui_internal_ret_";
	CLuaStackChecker	lsc(&ls);
	ls.pushGlobalTable();
	ls.push(retId);
	ls.pushNil();
	ls.setTable(-3); //pop pop
	ls.pop();

	// *** execute script
	std::string	script = args[0].getString();
	// assign return value in retId.
	script = retId + "= " + script;
	// execute a small script here,   because most often exprs are called from xml files => lot of redundant script
	CLuaManager::getInstance().executeLuaScript(script,   true);

	// *** retrieve and convert return value
	ls.pushGlobalTable();
	ls.push(retId);
	ls.getTable(-2);
	ls.remove(-2);
	bool ok = false;
	sint type = ls.type();

	if (type == LUA_TBOOLEAN)
	{
		// get and pop
		bool val = ls.toBoolean();
		ls.pop();
		// set result
		result.setBool(val);
		ok = true;
	}
	else if (type == LUA_TNUMBER)
	{
		if (ls.isInteger())
		{
			// get and pop
			sint64 val = ls.toInteger();
			ls.pop();
			result.setInteger(val);
			ok = true;
		}
		else
		{
			// get and pop
			double val = ls.toNumber();
			ls.pop();
			result.setDouble(val);
			ok = true;
		}
	}
	else if (type == LUA_TSTRING)
	{
		// get and pop
		std::string	val;
		ls.toString(-1,    val);
		ls.pop();
		// set result
		result.setString(val);
		ok = true;
	}
	else if (type == LUA_TUSERDATA)
	{
		// NB: the value is poped in obj.set() (no need to do ls.pop());

		// try with ucstring
#ifdef RYZOM_LUA_UCSTRING
		if (CLuaIHM::isUCStringOnStack(ls, -1))
		{
			std::string str;
			CLuaIHM::getUCStringOnStack(ls, -1, str);
			ls.pop();
			result.setString(str);
			ok = true;
		}

		if (!ok)
#endif
		{
			// try with RGBA
			NLMISC::CRGBA rgbaVal;

			if (CLuaIHM::pop(ls, rgbaVal))
			{
				result.setRGBA(rgbaVal);
				ok = true;
			}
		}
	}
	else
	{
		// error (nil for instance)
		ls.pop();
	}

	return ok;
}
REGISTER_INTERFACE_USER_FCT("lua",    lua)


CCtrlBase* CHandlerLUA::getUICaller()
{
	if (_UICallerStack.empty())
		return nullptr;
	else
		return _UICallerStack.back();
}

#define LUABIND_ENUM(__enum__, __name__, __num__, __toStringFunc__) \
	createLuaEnumTable(ls, __name__); \
	for (uint e=0 ; e<__num__ ; e++) \
	{ \
		std::string str = __toStringFunc__((__enum__)e); \
		std::string temp = __name__ + toString(".") + __toStringFunc__((__enum__)e) + " = " + toString("%d;", e); \
		ls.executeScript(temp); \
	} \



#define LUABIND_FUNC(__func__) luabind::def(#__func__,    &__func__)

// ***************************************************************************
int CLuaIHMRyzom::luaClientCfgIndex(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_luaClientCfgIndex)
	CConfigFile::CVar *v = ClientCfg.ConfigFile.getVarPtr(ls.toString(2));

	if (!v) return 0;

	if (v->size() != 1)
	{
		// arrays not implemented (would require a second metatable)....
		throw ELuaWrappedFunctionException(&ls, "Access to array inside client.cfg not supported.");
	}

	switch (v->Type)
	{
	case CConfigFile::CVar::T_REAL:
		ls.push(v->asDouble());
		return 1;
		break;

	case CConfigFile::CVar::T_STRING:
		ls.push(v->asString());
		return 1;
		break;

	default: // handle both T_INT && T_BOOL
	case CConfigFile::CVar::T_INT:
		ls.push(v->asInt());
		return 1;
		break;
	}

	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::luaClientCfgNewIndex(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_luaClientCfgNewIndex)
	throw ELuaWrappedFunctionException(&ls, "Can't write into config file from lua.");
}

static CLuaString lstr_Env("Env");
static CLuaString lstr_isNil("isNil");

// ***************************************************************************
void CLuaIHMRyzom::createLuaEnumTable(CLuaState &ls, const std::string &str)
{
	//H_AUTO(Lua_CLuaIHM_createLuaEnumTable)
	std::string path, script, p;
	CSString s = str;
	// Create table recursively (ex: 'game.TPVPClan' will check/create the table 'game' and 'game.TPVPClan')
	p = s.splitTo('.', true);

	while (!p.empty())
	{
		if (path.empty())
			path = p;
		else
			path += "." + p;

		script = "if (" + path + " == nil) then " + path + " = {}; end";
		ls.executeScript(script);
		p = s.splitTo('.', true);
	}
}

// ***************************************************************************
// The developer trace sink of the generic Lua bindings: the traces go through debugInfo() below, so they
// show in the system info window with a goto-line button when ClientCfg.DisplayLuaDebugInfo is set
class CLuaDebugOutputRyzom : public CLuaIHM::IDebugOutput
{
public:
	virtual void debugInfo(const std::string &dbg) NL_OVERRIDE
	{
		CLuaIHMRyzom::debugInfo(dbg);
	}
	virtual void dumpCallStack(int startStackLevel) NL_OVERRIDE
	{
		CLuaIHMRyzom::dumpCallStack(startStackLevel);
	}
};
static CLuaDebugOutputRyzom LuaDebugOutputRyzom;

extern NLMISC::CLog g_log;

// ***************************************************************************
void CLuaIHMRyzom::RegisterRyzomFunctions(NLGUI::CLuaState &ls)
{
	CLuaStackChecker lsc(&ls);

	// developer traces of the generic bindings go to the system info window, runCommand() output to the chat
	CLuaIHM::setDebugOutput(&LuaDebugOutputRyzom);
	CLuaIHM::setCommandLog(&g_log);

	// MISC ui ctors
	struct CUICtor
	{
		// CGroupTree::SNode
		static int SNode(CLuaState &ls)
		{
			CLuaIHM::checkArgCount(ls,    "SNode",    0);
			CLuaIHM::pushReflectableOnStack(ls,    new CGroupTree::SNode);
			return 1;
		}
	};

	ls.registerFunc("SNode",    CUICtor::SNode);

	// *** Register the metatable for access to client.cfg (nb nico this may be more general later -> access to any config file ...)
	ls.pushGlobalTable();
	CLuaObject globals(ls);
	CLuaObject clientCfg = globals.newTable("config");
	CLuaObject mt = globals.newTable("__cfmt");
	nlverify(clientCfg.setMetaTable(mt));
	mt.setValue("__index", luaClientCfgIndex);
	mt.setValue("__newindex", luaClientCfgNewIndex);
	globals.setNil("__cfmt"); // remove temp metatable

	ls.registerFunc("getUI", getUI);
	ls.registerFunc("validMessageBox",    validMessageBox);
	ls.registerFunc("getUICaller",    getUICaller);
	ls.registerFunc("getUI",    getUI);
	ls.registerFunc("getIndexInDB", getIndexInDB);
	ls.registerFunc("createGroupInstance", createGroupInstance);
	ls.registerFunc("createRootGroupInstance", createRootGroupInstance);
	ls.registerFunc("createUIElement", createUIElement);
	ls.registerFunc("launchContextMenuInGame",    launchContextMenuInGame);
	ls.registerFunc("parseInterfaceFromString",    parseInterfaceFromString);
	ls.registerFunc("updateAllLocalisedElements",    updateAllLocalisedElements);
	ls.registerFunc("getTimestampHuman",    getTimestampHuman);
	ls.registerFunc("formatUI",    formatUI);
	ls.registerFunc("formatDB",    formatDB);
	ls.registerFunc("dumpUI",    dumpUI);
	ls.registerFunc("setKeyboardContext",    setKeyboardContext);
	ls.registerFunc("breakPoint",    breakPoint);
	ls.registerFunc("setTextFormatTaged",    setTextFormatTaged);
	ls.registerFunc("initEmotesMenu", initEmotesMenu);
	ls.registerFunc("getEmotesList", getEmotesList);
	ls.registerFunc("hideAllWindows", hideAllWindows);
	ls.registerFunc("hideAllNonSavableWindows", hideAllNonSavableWindows);
	ls.registerFunc("getDesktopIndex", getDesktopIndex);
	ls.registerFunc("setLuaBreakPoint", setLuaBreakPoint);
	ls.registerFunc("getMainPageURL", getMainPageURL);
	ls.registerFunc("setNewsAtProgress", setNewsAtProgress);
	ls.registerFunc("getCharSlot", getCharSlot);
	ls.registerFunc("getShardId", getShardId);
	ls.registerFunc("getServerSeason", getServerSeason);
	ls.registerFunc("computeCurrSeason", computeCurrSeason);
	ls.registerFunc("getAutoSeason", getAutoSeason);
	ls.registerFunc("enableModalWindow", enableModalWindow);
	ls.registerFunc("getPlayerPos", getPlayerPos);
	ls.registerFunc("getGroundAtMouse", getGroundAtMouse),
	ls.registerFunc("moveCam", moveCam),
	ls.registerFunc("setCamMode", setCamMode),
	ls.registerFunc("getMousePos", getMousePos),
	ls.registerFunc("getMouseDown", getMouseDown),
	ls.registerFunc("getMouseMiddleDown", getMouseMiddleDown),
	ls.registerFunc("getMouseRightDown", getMouseRightDown),
	ls.registerFunc("getPointerDown", getPointerDown),
	ls.registerFunc("isShiftDown", isShiftDown),
	ls.registerFunc("isCtrlDown", isCtrlDown),
	ls.registerFunc("isTabDown", isTabDown),
	ls.registerFunc("getShapeIdAt", getShapeIdAt),
	ls.registerFunc("getPlayerFront", getPlayerFront);
	ls.registerFunc("getPlayerDirection", getPlayerDirection);
	ls.registerFunc("getPlayerGender", getPlayerGender);
	ls.registerFunc("getPlayerName", getPlayerName);
	ls.registerFunc("getPlayerTitleRaw", getPlayerTitleRaw);
	ls.registerFunc("getPlayerTitle", getPlayerTitle);
	ls.registerFunc("getTitleName", getTitleName);
	ls.registerFunc("getEmoji", getEmoji);
	ls.registerFunc("emojisToNames", emojisToNames);
	ls.registerFunc("getPlayerTag", getPlayerTag);
	ls.registerFunc("getPlayerMode", getPlayerMode);
	ls.registerFunc("getPlayerPrivs", getPlayerPrivs);
	ls.registerFunc("getTargetPos", getTargetPos);
	ls.registerFunc("getTargetFront", getTargetFront);
	ls.registerFunc("getTargetDirection", getTargetDirection);
	ls.registerFunc("getTargetGender", getTargetGender);
	ls.registerFunc("getTargetName", getTargetName);
	ls.registerFunc("getTargetTitleRaw", getTargetTitleRaw);
	ls.registerFunc("getTargetTitle", getTargetTitle);
	ls.registerFunc("getTargetTag", getTargetTag);
	ls.registerFunc("getTargetMode", getTargetMode);
	ls.registerFunc("moveToTarget", moveToTarget);
	ls.registerFunc("addSearchPathUser", addSearchPathUser);
	ls.registerFunc("displaySystemInfo", displaySystemInfo);
	ls.registerFunc("displayChatMessage", displayChatMessage);
	ls.registerFunc("disableContextHelpForControl", disableContextHelpForControl);
	ls.registerFunc("disableContextHelp", disableContextHelp);
	ls.registerFunc("setWeatherValue", setWeatherValue);
	ls.registerFunc("getWeatherValue", getWeatherValue);
	ls.registerFunc("getRyzomTime", getRyzomTime);
	ls.registerFunc("getContinentSheet", getContinentSheet);
	ls.registerFunc("getCompleteIslands", getCompleteIslands);
	ls.registerFunc("displayBubble", displayBubble);
	ls.registerFunc("getIslandId", getIslandId);
	ls.registerFunc("getClientCfgVar", getClientCfgVar);
	ls.registerFunc("isPlayerFreeTrial", isPlayerFreeTrial);
	ls.registerFunc("isPlayerNewbie", isPlayerNewbie);
	ls.registerFunc("isInRingMode", isInRingMode);
	ls.registerFunc("isPlayerPrivilege", isPlayerPrivilege);
	ls.registerFunc("getUserRace",  getUserRace);
	ls.registerFunc("getSheet2idx",  getSheet2idx);
	ls.registerFunc("getTargetSlot",  getTargetSlot);
	ls.registerFunc("setTargetAsInterlocutor",  setTargetAsInterlocutor);
	ls.registerFunc("unsetTargetAsInterlocutor",  unsetTargetAsInterlocutor);
	ls.registerFunc("getSlotDataSetId",  getSlotDataSetId);
	ls.registerFunc("addShape",  addShape);
	ls.registerFunc("moveShape",  moveShape);
	ls.registerFunc("rotateShape",  rotateShape);
	ls.registerFunc("getShapePos",  getShapePos);
	ls.registerFunc("getShapeStamp",  getShapeStamp);
	ls.registerFunc("getShapeScale",  getShapeScale);
	ls.registerFunc("getShapeRot",  getShapeRot);
	ls.registerFunc("getShapeColPos",  getShapeColPos);
	ls.registerFunc("getShapeColScale",  getShapeColScale);
	ls.registerFunc("getShapeColOrient",  getShapeColOrient);
	ls.registerFunc("deleteShape",  deleteShape);
	ls.registerFunc("setupShape",  setupShape);
	ls.registerFunc("removeLandMarks",  removeLandMarks);
	ls.registerFunc("addLandMark",  addLandMark);
	ls.registerFunc("updateUserLandMarks",  updateUserLandMarks);
	ls.registerFunc("delArkPoints",  delArkPoints);
	ls.registerFunc("addRespawnPoint",  addRespawnPoint);
	ls.registerFunc("centerMap",  centerMap);
	ls.registerFunc("setArkPowoOptions",  setArkPowoOptions);
	ls.registerFunc("getActualMapZoom",  getActualMapZoom);
	ls.registerFunc("setActualMapZoom",  setActualMapZoom);
	ls.registerFunc("saveUserChannels", saveUserChannels);
	ls.registerFunc("webGet", CLuaWebGet::luaWebGet);
	ls.registerFunc("readUserChannels", readUserChannels);
	ls.registerFunc("getMaxDynChan", getMaxDynChan);
	ls.registerFunc("scrollElement", scrollElement);
	ls.registerFunc("loadTextures", loadTextures);
	ls.registerFunc("worldBuilderAllows", worldBuilderAllows);
	ls.registerFunc("canEditWorldBuilder", canEditWorldBuilder);
	ls.registerFunc("getWorldBuilderEditGroup", getWorldBuilderEditGroup);
	ls.registerFunc("getWorldBuilderObjects", getWorldBuilderObjects);
	ls.registerFunc("selectWorldBuilderObject", selectWorldBuilderObject);
	ls.registerFunc("selectWorldBuilderMenuObject", selectWorldBuilderMenuObject);
	ls.registerFunc("viewWorldBuilderShape", viewWorldBuilderShape);
	ls.registerFunc("getWorldBuilderViewedShape", getWorldBuilderViewedShape);
	ls.registerFunc("resetWorldBuilderObject", resetWorldBuilderObject);
	ls.registerFunc("setWorldBuilderSnap", setWorldBuilderSnap);
	ls.registerFunc("setWorldBuilderGroupVisible", setWorldBuilderGroupVisible);
	ls.registerFunc("setWorldBuilderObjectVisible", setWorldBuilderObjectVisible);
	ls.registerFunc("worldBuilderAddedShapes", worldBuilderAddedShapes);
	ls.registerFunc("getWorldBuilderPlacePos", getWorldBuilderPlacePos);
	ls.registerFunc("getWorldBuilderTransform", getWorldBuilderTransform);
	ls.registerFunc("setWorldBuilderTransform", setWorldBuilderTransform);
	ls.registerFunc("changeWorldBuilderSelection", changeWorldBuilderSelection);
	ls.registerFunc("getWorldBuilderCollision", getWorldBuilderCollision);
	ls.registerFunc("setWorldBuilderCollision", setWorldBuilderCollision);
	ls.registerFunc("setWorldBuilderPlacing", setWorldBuilderPlacing);
	ls.registerFunc("setWorldBuilderBrush", setWorldBuilderBrush);
	ls.registerFunc("showWorldBuilderCollisions", showWorldBuilderCollisions);
	ls.registerFunc("setWorldBuilderKeep", setWorldBuilderKeep);
	ls.registerFunc("fitWorldBuilderPlaced", fitWorldBuilderPlaced);
	ls.registerFunc("poseWorldBuilderPlaced", poseWorldBuilderPlaced);
	ls.registerFunc("getWorldBuilderShapeWidth", getWorldBuilderShapeWidth);
	ls.registerFunc("startWorldBuilderStroke", startWorldBuilderStroke);
	ls.registerFunc("getWorldBuilderStroke", getWorldBuilderStroke);
	ls.registerFunc("poseWorldBuilderStroke", poseWorldBuilderStroke);
	ls.registerFunc("hasWorldBuilderMergeBlockers", hasWorldBuilderMergeBlockers);
	ls.registerFunc("isWorldBuilderGroupStale", isWorldBuilderGroupStale);
	ls.registerFunc("isWorldBuilderHeld", isWorldBuilderHeld);
	ls.registerFunc("isWorldBuilderDragging", isWorldBuilderDragging);
	ls.registerFunc("isWorldBuilderBrowsing", isWorldBuilderBrowsing);
	ls.registerFunc("readWorldBuilderScene", readWorldBuilderScene);
	ls.registerFunc("removeWorldBuilderEditShapes", removeWorldBuilderEditShapes);
	ls.registerFunc("worldBuilderSaveMerged", worldBuilderSaveMerged);
	ls.registerFunc("worldBuilderOwnsSave", worldBuilderOwnsSave);
	ls.registerFunc("worldBuilderEditsLapsed", worldBuilderEditsLapsed);
	ls.registerFunc("worldBuilderRowsStored", worldBuilderRowsStored);
	ls.registerFunc("worldBuilderSavePosted", worldBuilderSavePosted);
	ls.registerFunc("worldBuilderSaveDropped", worldBuilderSaveDropped);
	ls.registerFunc("worldBuilderRestoreAsked", worldBuilderRestoreAsked);
	ls.registerFunc("worldBuilderGroupsListed", worldBuilderGroupsListed);
	ls.registerFunc("worldBuilderDecideConflicts", worldBuilderDecideConflicts);
	ls.registerFunc("worldBuilderDropConflicts", worldBuilderDropConflicts);
	ls.registerFunc("worldBuilderSceneOpened", worldBuilderSceneOpened);
	ls.registerFunc("worldBuilderMergeReplyEnded", worldBuilderMergeReplyEnded);
	ls.registerFunc("getWorldBuilderConflicts", getWorldBuilderConflicts);
	ls.registerFunc("resolveWorldBuilderConflict", resolveWorldBuilderConflict);
	ls.registerFunc("getWorldBuilderShapeFiles", getWorldBuilderShapeFiles);
	ls.registerFunc("selectWorldBuilderGroup", selectWorldBuilderGroup);
	ls.registerFunc("focusWorldBuilderGroup", focusWorldBuilderGroup);
	ls.registerFunc("editWorldBuilderGroup", editWorldBuilderGroup);
	ls.registerFunc("getWorldBuilderFreeGroupName", getWorldBuilderFreeGroupName);
	ls.registerFunc("setWorldBuilderGroupColor", setWorldBuilderGroupColor);
	ls.registerFunc("readWorldBuilderShapes", readWorldBuilderShapes);
	ls.registerFunc("saveWorldBuilderShapes", saveWorldBuilderShapes);
	ls.registerFunc("toLowerUtf8", toLowerUtf8);

	lua_State *L = ls.getStatePointer();

	LUABIND_ENUM(PVP_CLAN::TPVPClan, "game.TPVPClan", PVP_CLAN::NbClans, PVP_CLAN::toString);
	LUABIND_ENUM(BONUS_MALUS::TBonusMalusSpecialTT, "game.TBonusMalusSpecialTT", BONUS_MALUS::NbSpecialTT, BONUS_MALUS::toString);

	luabind::module(L)
	[
		LUABIND_FUNC(getDbProp),
		LUABIND_FUNC(getDbProp64),
		LUABIND_FUNC(setDbProp),
		LUABIND_FUNC(setDbProp64),
		LUABIND_FUNC(addDbProp),
		LUABIND_FUNC(delDbProp),
		LUABIND_FUNC(getDbRGBA),
		LUABIND_FUNC(setDbRGBA),
		LUABIND_FUNC(debugInfo),
		LUABIND_FUNC(rawDebugInfo),
		LUABIND_FUNC(dumpCallStack),
		LUABIND_FUNC(getDefine),
		LUABIND_FUNC(setContextHelpText),
#ifdef RYZOM_LUA_UCSTRING
		luabind::def("messageBox", (void(*)(const CLuaUCString &)) &messageBox),
		luabind::def("messageBox", (void(*)(const CLuaUCString &, const std::string &)) &messageBox),
		luabind::def("messageBox", (void(*)(const CLuaUCString &, const std::string &, int caseMode)) &messageBox),
#endif
		// (text), (text, master group) and (text, master group, case mode: the case_* defines of the interface).
		// The last two were registered for CLuaUCString only, which no build has: a script that named the
		// master group or the case mode got "No matching overload found".
		luabind::def("messageBox", (void(*)(const std::string &)) &messageBox),
		luabind::def("messageBox", (void(*)(const std::string &, const std::string &)) &messageBox),
		luabind::def("messageBox", (void(*)(const std::string &, const std::string &, int caseMode)) &messageBox),
#ifdef RYZOM_LUA_UCSTRING
		luabind::def("messageBoxWithHelp", (void(*)(const CLuaUCString &)) &messageBoxWithHelp), // TODO: Lua UTF-8
		luabind::def("messageBoxWithHelp", (void(*)(const CLuaUCString &, const std::string &)) &messageBoxWithHelp), // TODO: Lua UTF-8
		luabind::def("messageBoxWithHelp", (void(*)(const CLuaUCString &, const std::string &, int caseMode)) &messageBoxWithHelp), // TODO: Lua UTF-8
#endif
		luabind::def("messageBoxWithHelp", (void(*)(const std::string &)) &messageBoxWithHelp),
		luabind::def("messageBoxWithHelp", (void(*)(const std::string &, const std::string &)) &messageBoxWithHelp),
		luabind::def("messageBoxWithHelp", (void(*)(const std::string &, const std::string &, int caseMode)) &messageBoxWithHelp),
		LUABIND_FUNC(replacePvpEffectParam),
		LUABIND_FUNC(secondsSince1970ToHour),
#ifdef RYZOM_BG_DOWNLOADER
		LUABIND_FUNC(pauseBGDownloader),
		LUABIND_FUNC(unpauseBGDownloader),
		LUABIND_FUNC(requestBGDownloaderPriority),
		LUABIND_FUNC(getBGDownloaderPriority),
#endif
		LUABIND_FUNC(loadBackground),
		LUABIND_FUNC(getPatchLastErrorMessage),
		LUABIND_FUNC(getPlayerSelectedSlot),
		LUABIND_FUNC(isInGame),
		LUABIND_FUNC(isPlayerSlotNewbieLand),
		LUABIND_FUNC(renameCharacterFiles),
		LUABIND_FUNC(getSheetLocalizedName),
		LUABIND_FUNC(getSheetLocalizedDesc),
		LUABIND_FUNC(getSkillIdFromName),
		LUABIND_FUNC(getSkillLocalizedName),
		LUABIND_FUNC(getMaxSkillValue),
		LUABIND_FUNC(getBaseSkillValueMaxChildren),
		LUABIND_FUNC(getMagicResistChance),
		LUABIND_FUNC(getDodgeParryChance),
		LUABIND_FUNC(browseNpcWebPage),
		LUABIND_FUNC(clearHtmlUndoRedo),
		LUABIND_FUNC(getDynString),
		LUABIND_FUNC(isDynStringAvailable),
		LUABIND_FUNC(removeShardFromName),
		LUABIND_FUNC(sendGmRequest),
		LUABIND_FUNC(getSrvString),
		LUABIND_FUNC(isSrvStringAvailable),
		LUABIND_FUNC(isFullyPatched),
		LUABIND_FUNC(getSheetType),
		LUABIND_FUNC(getSheetShape),
		LUABIND_FUNC(getCharacterSheetScale),
		LUABIND_FUNC(getSheetFamily),
		LUABIND_FUNC(getSheetName),
		LUABIND_FUNC(getFameIndex),
		LUABIND_FUNC(getFameName),
		LUABIND_FUNC(getFameDBIndex),
		LUABIND_FUNC(getFirstTribeFameIndex),
		LUABIND_FUNC(getNbTribeFameIndex),
		LUABIND_FUNC(getClientCfg),
		LUABIND_FUNC(sendMsgToServer),
		LUABIND_FUNC(sendMsgToServerPvpTag),
		LUABIND_FUNC(sendMsgToServerAutoPact),
		LUABIND_FUNC(sendMsgToServerUseItem),
		LUABIND_FUNC(isGuildQuitAvailable),
		LUABIND_FUNC(sortGuildMembers),
		LUABIND_FUNC(getNbGuildMembers),
		LUABIND_FUNC(getGuildMemberName),
		LUABIND_FUNC(getGuildMemberGrade),
		LUABIND_FUNC(isR2Player),
		LUABIND_FUNC(getR2PlayerRace),
		LUABIND_FUNC(isR2PlayerMale),
		LUABIND_FUNC(getCharacterSheetSkel),
		LUABIND_FUNC(getSheetId),
		LUABIND_FUNC(getCharacterSheetRegionForce),
		LUABIND_FUNC(getCharacterSheetRegionLevel),
		LUABIND_FUNC(setChar3dDBfromVPX),
		LUABIND_FUNC(setChar3dDBfromServerDB),
		LUABIND_FUNC(getRefHeightScale),
		LUABIND_FUNC(getRegionByAlias),
		LUABIND_FUNC(getGroundZ),
		LUABIND_FUNC(tell),
		LUABIND_FUNC(isRingAccessPointInReach),
		LUABIND_FUNC(updateTooltipCoords),
		LUABIND_FUNC(isCtrlKeyDown),
		LUABIND_FUNC(encodeURLUnicodeParam),
		LUABIND_FUNC(encodeURLParam),
		LUABIND_FUNC(encodeToHexa),
		LUABIND_FUNC(decodeFromHexa),
		LUABIND_FUNC(getPlayerLevel),
		LUABIND_FUNC(getPlayerVpa),
		LUABIND_FUNC(getPlayerVpb),
		LUABIND_FUNC(getPlayerVpc),
		LUABIND_FUNC(getPlayerVpaHex),
		LUABIND_FUNC(getPlayerVpbHex),
		LUABIND_FUNC(getPlayerVpcHex),
		LUABIND_FUNC(getTargetLevel),
		LUABIND_FUNC(getTargetForceRegion),
		LUABIND_FUNC(getTargetLevelForce),
		LUABIND_FUNC(getTargetSheet),
		LUABIND_FUNC(getTargetVpaHex),
		LUABIND_FUNC(getTargetVpbHex),
		LUABIND_FUNC(getTargetVpcHex),
		LUABIND_FUNC(updateVpa),
		LUABIND_FUNC(getTargetVpa),
		LUABIND_FUNC(getTargetVpb),
		LUABIND_FUNC(getTargetVpc),
		LUABIND_FUNC(isTargetNPC),
		LUABIND_FUNC(isTargetPlayer),
		LUABIND_FUNC(isTargetUser),
		LUABIND_FUNC(isPlayerInPVPMode),
		LUABIND_FUNC(isTargetInPVPMode)
	];
}

// ***************************************************************************
static sint32 getTargetSlotNr()
{
	const char *dbPath = "UI:VARIABLES:TARGET:SLOT";
	CInterfaceManager *im = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbPath, false);

	if (!node) return 0;

	if ((uint8) node->getValue32() == (uint8) CLFECOMMON::INVALID_SLOT)
	{
		return 0;
	}

	return node->getValue32();
}

static CEntityCL *getTargetEntity()
{
	const char *dbPath = "UI:VARIABLES:TARGET:SLOT";
	CInterfaceManager *im = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbPath, false);

	if (!node) return nullptr;

	if ((uint8) node->getValue32() == (uint8) CLFECOMMON::INVALID_SLOT)
	{
		return nullptr;
	}

	return EntitiesMngr.entity((uint) node->getValue32());
}


static CEntityCL *getSlotEntity(uint slot)
{
	return EntitiesMngr.entity(slot);
}


int	CLuaIHMRyzom::getUI(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getUI)
	// params: "ui:interface:...".
	// return: CInterfaceElement*  (nil if error)
	const char *funcName = "getUI";
	CLuaIHM::check(ls,  ls.getTop() == 1 || ls.getTop() == 2, funcName);
	CLuaIHM::checkArgType(ls,   funcName, 1, LUA_TSTRING);
	bool verbose = true;

	if (ls.getTop() > 1)
	{
		CLuaIHM::checkArgType(ls,   funcName, 2, LUA_TBOOLEAN);
		verbose = ls.toBoolean(2);
	}

	// get the string
	std::string	eltStr;
	ls.toString(1,    eltStr);

	// return the element
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CInterfaceElement *pIE = CWidgetManager::getInstance()->getElementFromId(eltStr);

	if (!pIE)
	{
		ls.pushNil();

		if (verbose)
		{
			std::string stackContext;
			ls.getStackContext(stackContext,   1);
			debugInfo(NLMISC::toString("%s : getUI(): '%s' not found",    stackContext.c_str(),   eltStr.c_str()));
		}
	}
	else
	{
		CLuaIHM::pushUIOnStack(ls,    pIE);
	}

	return 1;
}


// ***************************************************************************
int		CLuaIHMRyzom::formatUI(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_formatUI)
	CLuaStackChecker lsc(&ls,    1);

	// params: "expr",    param1,    param2....
	// return: string with # and % parsed
	CLuaIHM::checkArgMin(ls,    "formatUI",    1);
	CLuaIHM::check(ls,   ls.isString(1),    "formatUI() require a string in param1");

	// get the string to format
	std::string	propVal;
	ls.toString(1,    propVal);

	// *** format with %
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	std::string	newPropVal,    defError;

	if (!CWidgetManager::getInstance()->getParser()->solveDefine(propVal, newPropVal, defError))
	{
		throw ELuaIHMException("formatUI(): Can't find define: '%s'",    defError.c_str());
	}

	// *** format with any additional parameter and #1,    #2,    #3 etc...
	// search backward,    starting from bigger param to replace (thus avoid to replace #1 before #13 for instance...)
	sint stackIndex = ls.getTop();

	while (stackIndex > 1)
	{
		std::string	paramValue;
		ls.toString(stackIndex,    paramValue);

		// For stack param 4,    the param index is 3 (because stack param 2 is the param No 1)
		sint paramIndex = stackIndex - 1;

		while (NLMISC::strFindReplace(newPropVal,    NLMISC::toString("#%d",    paramIndex),    paramValue));

		// next
		stackIndex--;
	}

	// return result
	ls.push(newPropVal);
	return 1;
}

// ***************************************************************************
int		CLuaIHMRyzom::formatDB(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_formatDB)
	CLuaStackChecker lsc(&ls,    1);

	// params: param1,    param2....
	// return: string with @ and ,    added
	CLuaIHM::checkArgMin(ls,    "formatDB",    1);
	uint top = ls.getTop();

	std::string	dbRes;

	for (uint i = 1; i <= top; i++)
	{
		if (i == 1)
			dbRes = "@";
		else
			dbRes += ",   @";

		std::string	paramValue;
		ls.toString(i,    paramValue);
		dbRes += paramValue;
	}

	// return result
	ls.push(dbRes);
	return 1;
}

// ***************************************************************************
int	CLuaIHMRyzom::dumpUI(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_dumpUI)
	CLuaStackChecker lsc(&ls,    0);

	// params: CInterfaceElement *
	// return: none
	CLuaIHM::checkArgCount(ls,    "dumpUI",    1);
	CLuaIHM::check(ls,   CLuaIHM::isUIOnStack(ls,    1),    "dumpUI() requires a UI object in param 1");

	// retrieve args
	CInterfaceElement *pIE = CLuaIHM::getUIOnStack(ls, 1);

	if (!pIE)
		debugInfo("UI: NULL");
	else
	{
		// Display also Information on RefPtr (warning: don't modify pinfo!!!)
		nlassert(pIE->pinfo);
		debugInfo(NLMISC::toString("UI: %x. %s. RefPtrCount: %d",    pIE,    pIE->getId().c_str(),
			pIE->pinfo->IsNullPtrInfo ? 0 : pIE->pinfo->RefCount));
	}

	return 0;
}

// ***************************************************************************
int	CLuaIHMRyzom::setKeyboardContext(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_setKeyboardContext)
	const char *funcName = "setKeyboardContext";
	CLuaIHM::checkArgMin(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);

	ActionsContext.setContext(ls.toString(1));

	return 0;
}


// ***************************************************************************
int CLuaIHMRyzom::validMessageBox(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_validMessageBox)
	const char *funcName = "validMessageBox";
	CLuaIHM::checkArgCount(ls, funcName, 6);
#ifdef RYZOM_LUA_UCSTRING
	std::string msg;
	CLuaIHM::check(ls, CLuaIHM::getUCStringOnStack(ls, 1, msg), "validMessageBox : ucstring or string wanted as first parameter");
#else
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
#endif
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 5, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 6, LUA_TSTRING);
	CInterfaceManager *im = CInterfaceManager::getInstance();
#ifdef RYZOM_LUA_UCSTRING
	im->validMessageBox(CInterfaceManager::QuestionIconMsg, msg, ls.toString(2), ls.toString(3), ls.toString(4), ls.toString(5), ls.toString(6));
#else
	im->validMessageBox(CInterfaceManager::QuestionIconMsg, ls.toString(1), ls.toString(2), ls.toString(3), ls.toString(4), ls.toString(5), ls.toString(6));
#endif
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::breakPoint(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_breakPoint)
	std::string reason;
	ls.getStackContext(reason,   1);		// 1 because 0 is the current C function => return 1 for script called
	LuaHelperStuff::formatLuaStackContext(reason);
	NLMISC::InfoLog->displayRawNL("%s", reason.c_str());
	static volatile bool doAssert = true;

	if (doAssert) // breakPoint can be discarded in case of looping assert
	{
		NLMISC_BREAKPOINT;
	}

	return 0;
}


// ***************************************************************************
int	CLuaIHMRyzom::setTextFormatTaged(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_setTextFormatTaged)
	// params: CViewText*,    "text" (or ucstring)
	// return: none
	CLuaIHM::checkArgCount(ls,    "setTextFormatTaged",    2);

	// *** check and retrieve param 1
	CLuaIHM::check(ls,   CLuaIHM::isUIOnStack(ls,    1),    "setTextFormatTaged() requires a UI object in param 1");
	CInterfaceElement *pIE = CLuaIHM::getUIOnStack(ls,    1);

	// *** check and retrieve param 2. must be a string or a ucstring
#ifdef RYZOM_LUA_UCSTRING
	string	text;
	if (!CLuaIHM::getUCStringOnStack(ls, 2, text))
	{
		CLuaIHM::check(ls,   false,    "setTextFormatTaged() requires a string or a ucstring in param 2");
	}
#else
	string text;
	if (ls.isString(2))
	{
		ls.toString(2, text);
	}
#endif

	// must be a view text
	CViewText *vt = dynamic_cast<CViewText*>(pIE);

	if (!vt)
		throw ELuaIHMException("setTextFormatTaged(): '%s' is not a CViewText",    pIE->getId().c_str());

	// Set the text as format
	vt->setTextFormatTaged(text);

	return 0;
}


struct CEmoteStruct
{
	string EmoteId;
	string Path;
	string Anim;
	bool   UsableFromClientUI;

	bool operator< (const CEmoteStruct &entry) const
	{
		string path1 = Path;
		string path2 = entry.Path;

		for (;;)
		{
			string::size_type pos1 = path1.find('|');
			string::size_type pos2 = path2.find('|');

			std::string s1 = toUpper(CI18N::get(path1.substr(0, pos1)));
			std::string s2 = toUpper(CI18N::get(path2.substr(0, pos2)));

			sint result = s1.compare(s2);

			if (result != 0)
				return (result < 0);

			if (pos1 == string::npos)
				return (pos2 != string::npos);

			if (pos2 == string::npos)
				return false;

			path1 = path1.substr(pos1 + 1);
			path2 = path2.substr(pos2 + 1);
		}

		return false;
	}
};

// ***************************************************************************
int CLuaIHMRyzom::initEmotesMenu(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_initEmotesMenu)
	CLuaIHM::checkArgCount(ls, "initEmotesMenu", 2);
	CLuaIHM::checkArgType(ls, "initEmotesMenu", 2, LUA_TSTRING);

	const std::string &emoteMenu = ls.toString(1);
	const std::string &luaParams = ls.toString(2);

	// luaParams is the path of a function of the Ring editor's Lua (see where the lines are created)
	if (!luaParams.empty() && !R2::getEditor().isInitialized())
		nlwarning("initEmotesMenu: the lines get no action, '%s' is called through the Ring editor, which is not started", luaParams.c_str());

	ls.newTable();
	CLuaObject result(ls);
	std::map<std::string, std::string> emoteList;
	uint maxVisibleLine = 10;

	CTextEmotListSheet *pTELS = dynamic_cast<CTextEmotListSheet*>(SheetMngr.get(CSheetId("list.text_emotes")));
	if (pTELS == nullptr)
		return 0;

	std::list<CEmoteStruct> entries;

	if (entries.empty())
	{
		for (uint i = 0; i < pTELS->TextEmotList.size(); i++)
		{
			CEmoteStruct entry;
			entry.EmoteId = pTELS->TextEmotList[i].EmoteId;
			entry.Path = pTELS->TextEmotList[i].Path;
			entry.Anim = pTELS->TextEmotList[i].Anim;
			entry.UsableFromClientUI = pTELS->TextEmotList[i].UsableFromClientUI;
			entries.push_back(entry);
		}

		entries.sort();
	}

	// The list of behaviour missnames emotList
	CEmotListSheet *pEmotList = dynamic_cast<CEmotListSheet*>(SheetMngr.get(CSheetId("list.emot")));
	nlassert(pEmotList != NULL);
	nlassert(pEmotList->Emots.size() <= 255);
	// Get the focus beta tester flag
	bool betaTester = false;

	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CSkillManager *pSM = CSkillManager::getInstance();

	betaTester = pSM->isTitleUnblocked(CHARACTER_TITLE::FBT);
	CGroupMenu *pInitRootMenu = dynamic_cast<CGroupMenu*>(CWidgetManager::getInstance()->getElementFromId(emoteMenu));
	pInitRootMenu->reset();

	for (std::list<CEmoteStruct>::const_iterator it = entries.begin(); it != entries.end(); it++)
	{
		std::string sEmoteId = (*it).EmoteId;
		std::string sState = (*it).Anim;
		std::string sName = (*it).Path;

		// Check that the emote can be added to UI
		// ---------------------------------------
		if ((*it).UsableFromClientUI == false)
		{
			continue;
		}

		// Check the emote reserved for FBT (hardcoded)
		// --------------------------------------------
		if (sState == "FBT" && !betaTester)
			continue;

		uint32 i, j;
		// Add to the game context menu
		// ----------------------------
		uint32 nbToken = 1;

		for (i = 0; i < sName.size(); ++i)
			if (sName[i] == '|')
				nbToken++;

		CGroupMenu *pRootMenu = dynamic_cast<CGroupMenu*>(CWidgetManager::getInstance()->getElementFromId(emoteMenu));
		CGroupSubMenu *pMenu = pRootMenu->getRootMenu();

		for (i = 0; i < nbToken; ++i)
		{
			if (i == 0)
			{
				sName = sName.substr(sName.find('|') + 1, sName.size());
			}
			else
			{
				string sTmp;

				if (i != (nbToken - 1))
					sTmp = sName.substr(0, sName.find('|'));
				else
					sTmp = sName;

				// Look if this part of the path is already present
				bool bFound = false;

				for (j = 0; j < pMenu->getNumLine(); ++j)
				{
					if (sTmp == pMenu->getLineId(j))
					{
						bFound = true;
						break;
					}
				}

				if (!bFound) // Create it
				{
					if (i != (nbToken - 1))
					{
						pMenu->addLine(CI18N::get(sTmp), "", "", sTmp);
						// Create a sub menu
						CGroupSubMenu* pNewSubMenu = new CGroupSubMenu(CViewBase::TCtorParam());
						pMenu->setSubMenu(j, pNewSubMenu);
					}
					else
					{
						// Create a line. Its action is the function named by luaParams, called with the id of
						// the emote and its name. The callers are the menus of the Ring editor: the call is made
						// with r2:uiCall (r2_ui_calls.lua), which keeps the two as values, where a name with a
						// quote in it ended the text of a call. Without a function the line has no action.
						std::string lineParams;
						if (!luaParams.empty() && R2::getEditor().isInitialized())
						{
							CLuaState &lua = R2::getEditor().getLua();
							int initialSize = lua.getTop();
							lua.push(luaParams);
							lua.push(sEmoteId);
							lua.push(toString(CI18N::get(sTmp)));
							if (R2::getEditor().callEnvMethod("uiCall", 3, 1))
								lua.toString(initialSize + 1, lineParams);
							lua.setTop(initialSize);
						}
						pMenu->addLine(CI18N::get(sTmp), "lua", lineParams, sTmp);
						emoteList[sEmoteId] = (toLower(CI18N::get(sTmp)));
					}
				}

				// Jump to sub menu
				if (i != (nbToken - 1))
				{
					pMenu = pMenu->getSubMenu(j);
					sName = sName.substr(sName.find('|') + 1, sName.size());
				}
			}
		}

		pMenu->setMaxVisibleLine(maxVisibleLine);
	}

	pInitRootMenu->setMaxVisibleLine(maxVisibleLine);
	std::map<std::string, std::string>::iterator it;

	for (it = emoteList.begin(); it != emoteList.end(); it++)
	{
		result.setValue(it->first, it->second);
	}

	result.push();

	return 1;
}
// ***************************************************************************
int CLuaIHMRyzom::getEmotesList(CLuaState &ls)
{
	ls.newTable();
	CLuaObject result(ls);

	CTextEmotListSheet *pTELS = dynamic_cast<CTextEmotListSheet *>(SheetMngr.get(CSheetId("list.text_emotes")));
	if (pTELS == NULL)
		return 0;

	std::list<CEmoteStruct> entries;

	if (entries.empty())
	{
		for (uint i = 0; i < pTELS->TextEmotList.size(); i++)
		{
			CEmoteStruct entry;
			entry.EmoteId = pTELS->TextEmotList[i].EmoteId;
			entry.Path = pTELS->TextEmotList[i].Path;
			entry.Anim = pTELS->TextEmotList[i].Anim;
			entry.UsableFromClientUI = pTELS->TextEmotList[i].UsableFromClientUI;
			entries.push_back(entry);
		}
		entries.sort();
	}

	// The list of behaviour missnames emotList
	CEmotListSheet *pEmotList = dynamic_cast<CEmotListSheet *>(SheetMngr.get(CSheetId("list.emot")));
	nlassert(pEmotList != NULL);
	nlassert(pEmotList->Emots.size() <= 255);
	// Get the focus beta tester flag
	bool betaTester = false;

	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CSkillManager *pSM = CSkillManager::getInstance();

	betaTester = pSM->isTitleUnblocked(CHARACTER_TITLE::FBT);

	for (std::list<CEmoteStruct>::const_iterator it = entries.begin(); it != entries.end(); it++)
	{
		std::string sEmoteId = (*it).EmoteId;
		std::string sState = (*it).Anim;
		std::string sName = (*it).Path;

		// Check that the emote can be added to UI
		// ---------------------------------------
		if ((*it).UsableFromClientUI == false)
			continue;

		// Check the emote reserved for FBT (hardcoded)
		// --------------------------------------------
		if (sState == "FBT" && !betaTester)
			continue;


		// Add EmotId to list
		// ----------------------------
		ls.newTable();
		CLuaObject oEmoteInfos(ls);
		oEmoteInfos.setValue("translated", toLower(CI18N::get("uiEM_" + sEmoteId)));
		oEmoteInfos.setValue("path", sName);
		result.setValue(sEmoteId, oEmoteInfos);
	}

	result.push();

	return 1;
}



	// ***************************************************************************
int CLuaIHMRyzom::hideAllWindows(CLuaState &/* ls */)
{
	//H_AUTO(Lua_CLuaIHM_hideAllWindows)
	CWidgetManager::getInstance()->hideAllWindows();
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::hideAllNonSavableWindows(CLuaState &/* ls */)
{
	//H_AUTO(Lua_CLuaIHM_hideAllNonSavableWindows)
	CWidgetManager::getInstance()->hideAllNonSavableWindows();
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::getDesktopIndex(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getDesktopIndex)
	ls.push(CInterfaceManager::getInstance()->getMode());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::setLuaBreakPoint(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_setLuaBreakPoint)
	const char *funcName = "setLuaBreakPoint";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
#ifdef LUA_NEVRAX_VERSION

	if (LuaDebuggerIDE)
	{
		LuaDebuggerIDE->setBreakPoint(ls.toString(1), (int) ls.toInteger(2));
	}

#endif
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::getMainPageURL(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getMainPageURL)
	const char *funcName = "getMainPageURL";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	ls.push(RingMainURL);
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::setNewsAtProgress(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getMainPageURL)
	const char *funcName = "NewsAtProgress";
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	NewsAtProgress = ls.toString(1);
	return 0;
}

// ***************************************************************************
int	CLuaIHMRyzom::getCharSlot(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getCharSlot)
	const char *funcName = "getCharSlot";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	ls.push(PlayerSelectedSlot);
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getShardId(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getShardId)
	const char *funcName = "getShardId";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	// 0 until the first shard this client connects to has sent its id, and with it its web server
	// (impulseShardId): the web pages of the shard are trusted, and get the login cookie, from then on.
	// It is not set back to 0 for a later connection: it is the id of the shard before until the next
	// shard sends its own.
	ls.push(ShardId);
	return 1;
}

int CLuaIHMRyzom::getServerSeason(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getServerSeason)
	const char *funcName = "getServerSeason";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	extern uint8 ServerSeasonValue;
	ls.push(ServerSeasonValue);
	return 1;
}

int CLuaIHMRyzom::computeCurrSeason(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_computeCurrSeason)
	const char *funcName = "computeCurrSeason";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	ls.push((sint)(::computeCurrSeason() + 1));
	return 1;
}

int CLuaIHMRyzom::getAutoSeason(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getAutoSeason)
	const char *funcName = "getAutoSeason";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	ls.push((sint)(StartupSeason + 1));
	return 1;
}

int CLuaIHMRyzom::enableModalWindow(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_enableModalWindow)
	const char *funcName = "enableModalWindow";
	CLuaIHM::checkArgCount(ls, funcName, 2);

	CLuaIHM::check(ls,   CLuaIHM::isUIOnStack(ls, 1), "enableModalWindow() requires a UI object in param 1");
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);

	CInterfaceElement *pIE = CLuaIHM::getUIOnStack(ls, 1);
	std::string modalId = ls.toString(2);

	// convert to id
	if (pIE)
	{
		CCtrlBase *ctrl = dynamic_cast<CCtrlBase*>(pIE);

		if (ctrl)
		{
			CInterfaceManager *pIM = CInterfaceManager::getInstance();
			CInterfaceGroup *group = dynamic_cast<CInterfaceGroup*>(CWidgetManager::getInstance()->getElementFromId(modalId));

			if (group)
			{
				UserControls.stopFreeLook();

				// enable the modal
				CWidgetManager::getInstance()->enableModalWindow(ctrl, group);
			}
			else
			{
				nlwarning("<CLuaIHMRyzom::enableModalWindow> Couldn't find group %s", modalId.c_str());
			}
		}
	}

	return 0;
}

int CLuaIHMRyzom::getMousePos(CLuaState &ls)
{
	sint32 x, y;
	CTool::getMousePos(x, y);
	ls.push(x);
	ls.push(y);

	return 2;
}

int CLuaIHMRyzom::getMouseDown(CLuaState &ls)
{
	sint32 x, y;
	bool down;
	CTool::getMouseDown(down, x, y);
	ls.push(EventsListener.isMouseButtonPushed(leftButton));
	ls.push(x);
	ls.push(y);

	return 3;
}

int CLuaIHMRyzom::getMouseMiddleDown(CLuaState &ls)
{
	sint32 x, y;
	bool down;
	CTool::getMouseMiddleDown(down, x, y);
	ls.push(EventsListener.isMouseButtonPushed(middleButton));
	ls.push(x);
	ls.push(y);

	return 3;
}

int CLuaIHMRyzom::getMouseRightDown(CLuaState &ls)
{
	sint32 x, y;
	bool down;
	CTool::getMouseRightDown(down, x, y);

	ls.push(EventsListener.isMouseButtonPushed(rightButton));
	ls.push(x);
	ls.push(y);

	return 3;
}

int CLuaIHMRyzom::getPointerDown(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPointerDown", 0);
	sint32 x, y, otherX, otherY;
	bool down, middle = false, right = false;
	CTool::getMouseDown(down, x, y);
	CTool::getMouseMiddleDown(middle, otherX, otherY);
	CTool::getMouseRightDown(right, otherX, otherY);
	uint held = GetMouseButtonsState();
	if (held != noButton && !(held & leftButton))
		down = false;
	ls.push(down);
	ls.push(x);
	ls.push(y);
	ls.push(middle || right);

	return 4;
}

int CLuaIHMRyzom::isShiftDown(CLuaState &ls)
{
	ls.push(Driver->AsyncListener.isKeyDown(KeySHIFT) ||
	Driver->AsyncListener.isKeyDown(KeyLSHIFT) ||
	Driver->AsyncListener.isKeyDown(KeyRSHIFT));
	return 1;
}

int CLuaIHMRyzom::isCtrlDown(CLuaState &ls)
{
	ls.push(Driver->AsyncListener.isKeyDown(KeyCONTROL) ||
	Driver->AsyncListener.isKeyDown(KeyLCONTROL) ||
	Driver->AsyncListener.isKeyDown(KeyRCONTROL));
	return 1;
}

int CLuaIHMRyzom::isTabDown(CLuaState &ls)
{
	ls.push(Driver->AsyncListener.isKeyDown(KeyTAB));
	return 1;
}



int CLuaIHMRyzom::getShapeIdAt(CLuaState &ls)
{
	const char* funcName = "getShapeIdAt";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);

	uint32 x = (uint32)ls.toInteger(1);
	uint32 y = (uint32)ls.toInteger(2);

	uint32 w, h;
	CViewRenderer &viewRender = *CViewRenderer::getInstance();
	viewRender.getScreenSize(w, h);
	if(x >= w || y >= h) {
		ls.push(-1);
		return 1;
	}

	float cursX = (float)x/(float)w;
	float cursY = (float)y/(float)h;

	sint32 instance_idx;
	EntitiesMngr.getShapeInstanceUnderPos(cursX, cursY, instance_idx);
	ls.push(instance_idx);

	return 1;
}

int CLuaIHMRyzom::getGroundAtMouse(CLuaState &ls)
{
	// Returns x, y, z of the ground under the mouse, or nothing when the mouse is outside of the window
	// or points at no ground (sky, border of the map): the intersection is not computed then.
	sint32 x, y;
	CTool::getMousePos(x, y);

	if (!CTool::isInScreen(x, y))
		return 0;

		float cursX, cursY;
		cursX = x / (float) CTool::getScreenWidth();
		cursY = y / (float) CTool::getScreenHeight();
		CMatrix camMatrix = MainCam.getMatrix();
		NL3D::CFrustum camFrust = MainCam.getFrustum();
		NL3D::CViewport viewport = Driver->getViewport();
		// Get the Ray made by the mouse.
		CTool::CWorldViewRay worldViewRay;
		worldViewRay.OnMiniMap = false;
		worldViewRay.Valid = true;
		viewport.getRayWithPoint(cursX, cursY, worldViewRay.Origin, worldViewRay.Dir, camMatrix, camFrust);
		worldViewRay.Dir.normalize();
		worldViewRay.Right = camMatrix.getI().normed();
		worldViewRay.Up = camMatrix.getK().normed();
	CVector sceneInter(0.f, 0.f, 0.f);
		CTool::TRayIntersectionType rayInterType = CTool::computeLandscapeRayIntersection(worldViewRay, sceneInter);

	if (rayInterType == CTool::NoIntersection
		|| !isValidDouble(sceneInter.x) || !isValidDouble(sceneInter.y) || !isValidDouble(sceneInter.z))
		return 0;

		ls.push(sceneInter.x);
		ls.push(sceneInter.y);
		ls.push(sceneInter.z);

	return 3;
}

int CLuaIHMRyzom::moveCam(CLuaState &ls)
{
	const char *funcName = "moveCam";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TNUMBER);

	float x = (float)ls.toNumber(1);
	float y = (float)ls.toNumber(2);
	float z = (float)ls.toNumber(3);
	CVector moves(x, y, z);
	if (UserEntity)
		UserEntity->setCameraMoves(moves);

	return 0;
}

int CLuaIHMRyzom::setCamMode(CLuaState &ls)
{
	const char *funcName = "setCamMode";
	CLuaIHM::checkArgCount(ls, funcName, 1);

	bool aiMode = ls.toBoolean(1);

	if (!UserEntity) return 0;

	if(aiMode)
		UserControls.mode(CUserControls::AIMode);
	else
		UserEntity->viewMode(UserEntity->viewMode());

	return 0;
}


// ***************************************************************************
int CLuaIHMRyzom::getPlayerPos(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getPlayerPos)
	CLuaIHM::checkArgCount(ls, "getPlayerPos", 0);
	// the scripts of the interface also run without a player, during a far teleport
	const CVectorD playerPos = UserEntity ? CVectorD(UserEntity->pos()) : CVectorD::Null;
	ls.push(playerPos.x);
	ls.push(playerPos.y);
	ls.push(playerPos.z);
	return 3;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerFront(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerFront", 0);
	ls.push(UserEntity ? atan2(UserEntity->front().y, UserEntity->front().x) : 0.f);
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerDirection(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerDirection", 0);
	ls.push(UserEntity ? atan2(UserEntity->dir().y, UserEntity->dir().x) : 0.f);
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerGender(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerGender", 0);
	ls.push((uint8)(UserEntity ? UserEntity->getGender() : GSGENDER::unknown));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerName(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerName", 0);
	ls.push(UserEntity ? UserEntity->getEntityName() : std::string());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerTitleRaw(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerTitleRaw", 0);
	ls.push(UserEntity ? UserEntity->getTitleRaw() : std::string());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerTitle(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerTitle", 0);
	ls.push(UserEntity ? UserEntity->getTitle() : std::string());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTitleName(CLuaState &ls)
{
	const char *funcName = "getTitleName";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TBOOLEAN);
	const std::string titleId = ls.toString(1);
	ls.push(titleId.empty() ? std::string() : STRING_MANAGER::CStringManagerClient::getTitleLocalizedName(titleId, ls.toBoolean(2)));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getEmoji(CLuaState &ls)
{
	const char *funcName = "getEmoji";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	const uint mode = getChatTextMngr().getEmojiMode();
	const CEmojiManager::CEntry *entry = mode == CChatTextManager::EmojiText ? NULL : CEmojiManager::getInstance().getByName(ls.toString(1));
	if (!entry)
		return 0;
	ls.push(entry->Utf8);
	if (mode != CChatTextManager::EmojiImage || entry->Texture.empty())
		return 1;
	ls.push(entry->Texture);
	return 2;
}

// ***************************************************************************
int CLuaIHMRyzom::emojisToNames(CLuaState &ls)
{
	const char *funcName = "emojisToNames";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TBOOLEAN);
	ls.push(CEmojiManager::getInstance().substituteUnicode(ls.toString(1), ls.toBoolean(2)));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerTag(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerTag", 1);
	CLuaIHM::checkArgType(ls, "getPlayerTag", 1, LUA_TNUMBER);

	uint8 tagId = (uint8)ls.toInteger(1);
	ls.push(UserEntity ? UserEntity->getTag(tagId) : std::string());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerMode(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getPlayerMode", 0);
	ls.push(MBEHAV::modeToString(UserEntity ? UserEntity->mode() : MBEHAV::UNKNOWN_MODE));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getPlayerPrivs(CLuaState &ls)
{
	std::string privsString = "";

	if (hasPrivilegeDEV()) privsString=":DEV";
	if (hasPrivilegeSGM()) privsString+=":SGM";
	if (hasPrivilegeGM()) privsString+=":GM";
	if (hasPrivilegeVG()) privsString+=":VG";
	if (hasPrivilegeSG()) privsString+=":SG";
	if (hasPrivilegeG()) privsString+=":G";
	if (hasPrivilegeEM()) privsString+=":EM";
	if (hasPrivilegeEG()) privsString+=":EG";
	if (hasPrivilegeOBSERVER()) privsString+=":OBSERVER";
	if (hasPrivilegeOBSERVER()) privsString+=":TESTER";

	if(privsString == ""){
		return 0;
	}
	else{
		ls.push(privsString+=":");
		return 1;
	}
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetPos(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetPos", 0);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	ls.push(target->pos().x);
	ls.push(target->pos().y);
	ls.push(target->pos().z);
	return 3;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetFront(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetFront", 0);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	ls.push(atan2(target->front().y, target->front().x));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetDirection(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetDirection", 0);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	ls.push(atan2(target->dir().y, target->dir().x));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetGender(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetGender", 0);
	// the target may be an item, a forage source or an fx, which have no gender
	CCharacterCL* target = dynamic_cast<CCharacterCL*>(getTargetEntity());

	if (!target)
	{
		ls.push((uint8)GSGENDER::unknown);
		return 1;
	}

	ls.push((uint8)target->getGender());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetName(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetName", 0);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	ls.push(target->getEntityName());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetTitleRaw(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetTitleRaw", 0);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	ls.push(target->getTitleRaw());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetTitle(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetTitle", 0);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	ls.push(target->getTitle());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetTag(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetTag", 1);
	CLuaIHM::checkArgType(ls, "getTargetTag", 1, LUA_TNUMBER);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	uint8 tagId = (uint8)ls.toInteger(1);
	ls.push(target->getTag(tagId));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetMode(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getTargetMode", 0);
	CEntityCL *target = getTargetEntity();

	if (!target) return 0;

	ls.push(MBEHAV::modeToString(target->mode()));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::moveToTarget(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "moveToTarget", 1);
	CLuaIHM::checkArgType(ls, "url", 1, LUA_TSTRING);

	const std::string &url = ls.toString(1);
	CEntityCL *target = getTargetEntity();
	if (!target || !UserEntity) return 0;

	CLuaManager::getInstance().executeLuaScript("ArkTargetUrl = [["+url+"]]", 0);
	UserEntity->moveTo(UserEntity->selection(), 1.0, CUserEntity::OpenArkUrl);
	return 0;
}


// ***************************************************************************
// addSearchPathUser(): rescans user/ (mounted at startup), so files the player put there during the session are found;
// the world builder calls it to use new .shape/.ps files of user/. Returns false without a rescan while the loading
// thread has a task, which may look up a file in the path table rebuilt here (CPath::lookup). A task counts as running
// before it leaves the queue. Kept without RYZOM_WEB_BNP_DOWNLOAD: it only mounts the player's own folder, the bnp
// download stays off.
int CLuaIHMRyzom::addSearchPathUser(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_addSearchPathUser)
	CAsyncFileManager &loader = CAsyncFileManager::getInstance();
	if (loader.getNumWaitingTasks() != 0 || loader.isTaskRunning())
	{
		ls.push(false);
		return 1;
	}
	bool memoryCompressed = CPath::isMemoryCompressed();

	if (memoryCompressed)
	{
		CPath::memoryUncompress();
	}

	CPath::addSearchPath("user/", true, false, nullptr);

	if (memoryCompressed)
	{
		CPath::memoryCompress();
	}

	ls.push(true);
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::isPlayerFreeTrial(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "isPlayerFreeTrial", 0);
	ls.push(FreeTrial);
	return 1;
}



// ***************************************************************************
int CLuaIHMRyzom::disableContextHelp(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_disableContextHelp)
	CLuaStackChecker lsc(&ls,    0);
	CLuaIHM::checkArgCount(ls,    "disableContextHelp",    0);
	CWidgetManager::getInstance()->disableContextHelp();
	return 0;
}

// ***************************************************************************
int			CLuaIHMRyzom::disableContextHelpForControl(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_disableContextHelpForControl)
	CLuaStackChecker lsc(&ls,    0);

	// params: CCtrlBase*
	// return: none
	CLuaIHM::checkArgCount(ls,    "disableContextHelpForControl",    1);
	CLuaIHM::check(ls,   CLuaIHM::isUIOnStack(ls,   1),    "disableContextHelpForControl() requires a UI object in param 1");

	// retrieve args
	CInterfaceElement *pIE = CLuaIHM::getUIOnStack(ls,    1);

	// go
	CWidgetManager::getInstance()->disableContextHelpForControl(dynamic_cast<CCtrlBase*>(pIE));

	return 0;
}


// ***************************************************************************
int CLuaIHMRyzom::isPlayerNewbie(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "isPlayerNewbie", 0);
	CInterfaceManager *im = CInterfaceManager::getInstance();
	ls.push(NLGUI::CDBManager::getInstance()->getDbProp("SERVER:USER:IS_NEWBIE")->getValueBool());
	return 1;
}


// ***************************************************************************
int CLuaIHMRyzom::isInRingMode(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "isInRingMode", 0);
	extern bool IsInRingMode();
	ls.push(IsInRingMode());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::isPlayerPrivilege(CLuaState &ls)
{
	bool hasPlayerPrivilege = (hasPrivilegeDEV() || hasPrivilegeSGM() || hasPrivilegeGM() || hasPrivilegeVG() || hasPrivilegeSG() || hasPrivilegeG() || hasPrivilegeEM() || hasPrivilegeEG());
	if(hasPlayerPrivilege)
	{
		return 1;
	}
	else{
		return 0;
	}
}

// ***************************************************************************
int CLuaIHMRyzom::getUserRace(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getUserRace", 0);

	if (!UserEntity || !UserEntity->playerSheet())
	{
		ls.push("Unknwown");
	}
	else
	{
		ls.push(EGSPD::CPeople::toString(UserEntity->playerSheet()->People));
	}

	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getSheet2idx(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getSheet2idx", 2);
	CLuaIHM::checkArgType(ls, "getSheet2idx", 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, "getSheet2idx", 2, LUA_TNUMBER);

	const std::string &sheedtName = ls.toString(1);
	uint32 slotId = (uint32)ls.toInteger(2);

	NLMISC::CSheetId sheetId;

	if (sheetId.buildSheetId(sheedtName))
	{
		uint32 idx = CVisualSlotManager::getInstance()->sheet2Index(sheetId, (SLOTTYPE::EVisualSlot)slotId);
		ls.push(idx);
	}
	else
		return 0;

	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getTargetSlot(CLuaState &ls)
{
	uint32 slot = (uint32)getTargetSlotNr();
	ls.push(slot);
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::setTargetAsInterlocutor(CLuaState &ls)
{
	uint32 slot = (uint32)getTargetSlotNr();
	if (UserEntity)
		UserEntity->interlocutor(slot);
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::unsetTargetAsInterlocutor(CLuaState &ls)
{
	uint32 slot = (uint32)getTargetSlotNr();
	if (UserEntity)
		UserEntity->interlocutor(CLFECOMMON::INVALID_SLOT);
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::getSlotDataSetId(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getSlotDataSetId", 1);
	CLuaIHM::checkArgType(ls, "getSlotDataSetId", 1, LUA_TNUMBER);

	uint32 slot = (uint32)ls.toInteger(1);
	CEntityCL *e = getSlotEntity(slot);
	string id = toString(e->dataSetId());
	ls.push(id);
	return 1;
}

int CLuaIHMRyzom::getClientCfgVar(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getClientCfgVar)
	const char *funcName = "getClientCfgVar";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	std::string varName = ls.toString(1);

	CConfigFile::CVar *v = ClientCfg.ConfigFile.getVarPtr(varName);

	if (!v) return 0;

	if (v->size() == 1)
	{
		switch (v->Type)
		{
		case CConfigFile::CVar::T_REAL:
			ls.push(v->asDouble());
			return 1;
			break;

		case CConfigFile::CVar::T_STRING:
			ls.push(v->asString());
			return 1;
			break;

		default: // handle both T_INT && T_BOOL
		case CConfigFile::CVar::T_INT:
			ls.push(v->asInt());
			return 1;
			break;
		}
	}
	else
	{
		ls.newTable();
		CLuaObject result(ls);
		uint count = 0;

		for (uint i = 0; i < v->StrValues.size(); i++)
		{
			result.setValue(toString(count).c_str(), v->StrValues[i]);
			count++;
		}

		for (uint i = 0; i < v->IntValues.size(); i++)
		{
			result.setValue(toString(count).c_str(), (sint32)v->IntValues[i]);
			count++;
		}

		for (uint i = 0; i < v->RealValues.size(); i++)
		{
			result.setValue(toString(count).c_str(), (double)v->RealValues[i]);
			count++;
		}

		result.push();
		return 1;
	}

	return 0;
}

int CLuaIHMRyzom::displaySystemInfo(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_displaySystemInfo)
	const char *funcName = "displaySystemInfo";
	CLuaIHM::checkArgCount(ls, funcName, 2);
#ifdef RYZOM_LUA_UCSTRING
	CLuaIHM::checkArgTypeUCString(ls, funcName, 1);
#else
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
#endif
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
#ifdef RYZOM_LUA_UCSTRING
	std::string msg;
	nlverify(CLuaIHM::getUCStringOnStack(ls, 1, msg));
#endif
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
#ifdef RYZOM_LUA_UCSTRING
	pIM->displaySystemInfo(msg, ls.toString(2));
#else
	pIM->displaySystemInfo(ls.toString(1), ls.toString(2));
#endif
	return 0;
}

int CLuaIHMRyzom::setWeatherValue(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_setWeatherValue)
	const char *funcName = "setWeatherValue";
	CLuaIHM::checkArgMin(ls, funcName, 1);
	CLuaIHM::checkArgMax(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TBOOLEAN);
	//	bool autoWeather = ls.toBoolean(1);
	ClientCfg.ManualWeatherSetup = !ls.toBoolean(1);

	if (ls.getTop() == 2)
	{
		CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
		ManualWeatherValue = (float) ls.toNumber(2);
	}

	return 0;
}

int CLuaIHMRyzom::getWeatherValue(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getWeatherValue)
	const char *funcName = "getWeatherValue";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	uint64 currDay = RT.getRyzomDay();
	float currHour = (float) RT.getRyzomTime();
	float weather = 0.f;
	if (ContinentMngr.cur())
	{
		weather = ::getBlendedWeather(currDay, currHour, *WeatherFunctionParams, ContinentMngr.cur()->WeatherFunction);
	}

	ls.push(weather);
	return 1;
}

int CLuaIHMRyzom::getRyzomTime(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getWeatherValue)
	const char *funcName = "getRyzomTime";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	uint64 currDay = RT.getRyzomDay();
	float currHour = (float) RT.getRyzomTime();
	ls.push(currDay);
	ls.push(currHour);
	return 2;
}


int CLuaIHMRyzom::getContinentSheet(CLuaState &ls)
{
	const char *funcName = "getContinentSheet";
	CLuaIHM::checkArgCount(ls, funcName, 0);
	if (ContinentMngr.cur())
	{
		ls.push(ContinentMngr.cur()->SheetName);
		return 1;
	}

	ls.push("");
	return 1;
}


int	CLuaIHMRyzom::getUICaller(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getUICaller)
	CLuaStackChecker lsc(&ls,    1);

	// params: none.
	// return: CInterfaceElement*  (nil if error)
	CInterfaceElement *pIE = CHandlerLUA::getUICaller();

	if (!pIE)
	{
		ls.pushNil();
		debugInfo(toString("getUICaller(): No UICaller found. return Nil"));
	}
	else
	{
		CLuaIHM::pushUIOnStack(ls,    pIE);
	}

	return 1;
}

// ***************************************************************************
int	CLuaIHMRyzom::getIndexInDB(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getIndexInDB)
	CLuaStackChecker lsc(&ls,    1);

	// params: CDBCtrlSheet*
	// return: index in DB of a dbctrlsheet  (empty if error)
	CLuaIHM::checkArgCount(ls,    "getIndexInDB",    1);
	CLuaIHM::check(ls,   CLuaIHM::isUIOnStack(ls,   1),    "getIndexInDB() requires a UI object in param 1");

	// retrieve args
	CInterfaceElement *pIE = CLuaIHM::getUIOnStack(ls,    1);
	CDBCtrlSheet *pCS = dynamic_cast<CDBCtrlSheet*>(pIE);

	// get the index in db
	if (pCS)
		ls.push(pCS->getIndexInDB());
	else
		ls.push((sint)0);

	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::createGroupInstance(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_createGroupInstance)
	const char *funcName = "createGroupInstance";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TTABLE);
	std::vector<std::pair<std::string, std::string> > templateParams;
	CLuaObject params;
	params.pop(ls);
	ENUM_LUA_TABLE(params, it)
	{
		if (!it.nextKey().isString())
		{
			nlwarning("%s : bad key encountered with type %s, string expected.", funcName, it.nextKey().getTypename());
			continue;
		}

		if (!it.nextValue().isString())
		{
			nlwarning("%s : bad value encountered with type %s for key %s, string expected.", funcName, it.nextValue().getTypename(), it.nextKey().toString().c_str());
			continue;
		}

		templateParams.push_back(std::pair<std::string, std::string>(it.nextKey().toString(), it.nextValue().toString())); // strange compilation bug here when I use std::make_pair ... :(
	}
	CInterfaceManager *im = CInterfaceManager::getInstance();
	CInterfaceGroup *result = CWidgetManager::getInstance()->getParser()->createGroupInstance(ls.toString(1), ls.toString(2), templateParams);

	if (!result)
	{
		ls.pushNil();
	}
	else
	{
		CLuaIHM::pushUIOnStack(ls, result);
	}

	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::createRootGroupInstance(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_createGroupInstance)
	const char *funcName = "createRootGroupInstance";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TTABLE);
	std::vector<std::pair<std::string, std::string> > templateParams;
	CLuaObject params;
	params.pop(ls);
	ENUM_LUA_TABLE(params, it)
	{
		if (!it.nextKey().isString())
		{
			nlwarning("%s : bad key encountered with type %s, string expected.", funcName, it.nextKey().getTypename());
			continue;
		}

		if (!it.nextValue().isString())
		{
			nlwarning("%s : bad value encountered with type %s for key %s, string expected.", funcName, it.nextValue().getTypename(), it.nextKey().toString().c_str());
			continue;
		}

		templateParams.push_back(std::pair<std::string, std::string>(it.nextKey().toString(), it.nextValue().toString())); // strange compilation bug here when I use std::make_pair ... :(
	}
	CInterfaceManager *im = CInterfaceManager::getInstance();
	CInterfaceGroup *result = CWidgetManager::getInstance()->getParser()->createGroupInstance(ls.toString(1), "ui:interface:" + string(ls.toString(2)), templateParams);

	if (!result)
	{
		ls.pushNil();
	}
	else
	{
		result->setId("ui:interface:" + string(ls.toString(2)));
		result->updateCoords();
		CWidgetManager::getInstance()->addWindowToMasterGroup("ui:interface", result);
		CInterfaceGroup *pRoot = dynamic_cast<CInterfaceGroup*>(CWidgetManager::getInstance()->getElementFromId("ui:interface"));
		result->setParent(pRoot);

		if (pRoot)
			pRoot->addGroup(result);

		result->setActive(true);
		CLuaIHM::pushUIOnStack(ls, result);
	}

	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::createUIElement(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_createUIElement)
	const char *funcName = "addUIElement";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TTABLE);
	std::vector<std::pair<std::string, std::string> > templateParams;
	CLuaObject params;
	params.pop(ls);
	ENUM_LUA_TABLE(params, it)
	{
		if (!it.nextKey().isString())
		{
			nlwarning("%s : bad key encountered with type %s, string expected.", funcName, it.nextKey().getTypename());
			continue;
		}

		if (!it.nextValue().isString())
		{
			nlwarning("%s : bad value encountered with type %s for key %s, string expected.", funcName, it.nextValue().getTypename(), it.nextKey().toString().c_str());
			continue;
		}

		templateParams.push_back(std::pair<std::string, std::string>(it.nextKey().toString(), it.nextValue().toString())); // strange compilation bug here when I use std::make_pair ... :(
	}
	CInterfaceManager *im = CInterfaceManager::getInstance();
	CInterfaceElement *result = CWidgetManager::getInstance()->getParser()->createUIElement(ls.toString(1), ls.toString(2), templateParams);

	if (!result)
	{
		ls.pushNil();
	}
	else
	{
		CLuaIHM::pushUIOnStack(ls, result);
	}

	return 1;
}


// ***************************************************************************
int CLuaIHMRyzom::displayBubble(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_createUIElement)
	const char *funcName = "displayBubble";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TTABLE);
	std::vector<std::string> strs;
	std::vector<std::string> links;
	CLuaObject params;
	params.pop(ls);
	ENUM_LUA_TABLE(params, it)
	{
		if (!it.nextKey().isString())
		{
			nlwarning("%s : bad key encountered with type %s, string expected.", funcName, it.nextKey().getTypename());
			continue;
		}

		if (!it.nextValue().isString())
		{
			nlwarning("%s : bad value encountered with type %s for key %s, string expected.", funcName, it.nextValue().getTypename(), it.nextKey().toString().c_str());
			continue;
		}

		links.push_back(it.nextValue().toString());
		strs.push_back(it.nextKey().toString());
	}

	InSceneBubbleManager.webIgChatOpen((uint32)ls.toInteger(1), ls.toString(2), strs, links);

	return 1;
}

int CLuaIHMRyzom::launchContextMenuInGame(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_launchContextMenuInGame)
	CLuaStackChecker lsc(&ls);
	CLuaIHM::checkArgCount(ls,    "launchContextMenuInGame",    1);
	CLuaIHM::check(ls,   ls.isString(1),    "launchContextMenuInGame() requires a string in param 1");
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->launchContextMenuInGame(ls.toString(1));
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::parseInterfaceFromString(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_parseInterfaceFromString)
	CLuaStackChecker lsc(&ls,    1);
	CLuaIHM::checkArgCount(ls,    "parseInterfaceFromString",    1);
	CLuaIHM::check(ls,   ls.isString(1),    "parseInterfaceFromString() requires a string in param 1");
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	std::vector<std::string> script(1);
	script[0] = ls.toString(1);
	ls.push(pIM->parseInterface(script,    true,    false));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::updateAllLocalisedElements(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_updateAllLocalisedElements)
	TTime startTime = CTime::getLocalTime();
	//
	CLuaStackChecker lsc(&ls);
	CLuaIHM::checkArgCount(ls,    "updateAllLocalisedElements",    0);
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CWidgetManager::getInstance()->updateAllLocalisedElements();
	//
	TTime endTime = CTime::getLocalTime();

	if (ClientCfg.R2EDVerboseParseTime)
	{
		nlinfo("%.2f seconds for 'updateAllLocalisedElements'", (endTime - startTime) / 1000.f);
	}

	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::getTimestampHuman(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getIslandId)
	const char *funcName = "getTimestampHuman";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::check(ls,   ls.isString(1),    "getTimestampHuman() requires a string in param 1");

	static char cstime[25];
	time_t date;
	time (&date);
	struct tm *tms = localtime(&date);
	string param = ls.toString(1);
	if (tms)
		strftime(cstime, 25, param.c_str(), tms);
	else
		strcpy(cstime, "");
	ls.push(string(cstime));
	return 1;
}



// ***************************************************************************
int CLuaIHMRyzom::setRpItems(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_createUIElement)
	const char *funcName = "setRpItems";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TTABLE);
	CLuaObject params;
	params.pop(ls);
	ENUM_LUA_TABLE(params, it)
	{
		if (!it.nextKey().isInteger())
		{
			nlwarning("%s : bad key encountered with type %s, int expected.", funcName, it.nextKey().getTypename());
			continue;
		}

		if (!it.nextValue().isString())
		{
			nlwarning("%s : bad value encountered with type %s for key %s, string expected.", funcName, it.nextValue().getTypename(), it.nextKey().toString().c_str());
			continue;
		}

		SheetMngr.addRpItem(it.nextValue().toString());
	}

	return 1;
}


// ***************************************************************************
int CLuaIHMRyzom::getCompleteIslands(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getCompleteIslands)
	const char *funcName = "getCompleteIslands";
	CLuaIHM::checkArgCount(ls, funcName, 0);

	ls.newTable();
	CLuaObject result(ls);

	// load entryPoints
	CScenarioEntryPoints scenarioEntryPoints = CScenarioEntryPoints::getInstance();
	const CScenarioEntryPoints::TCompleteIslands &islands =  scenarioEntryPoints.getCompleteIslands();

	CScenarioEntryPoints::TCompleteIslands::const_iterator island(islands.begin()), lastIsland(islands.end());

	for (; island != lastIsland ; ++island)
	{
		ls.newTable();
		CLuaObject islandTable(ls);
		islandTable.setValue("continent", island->Continent);
		islandTable.setValue("xmin", island->XMin);
		islandTable.setValue("ymin", island->YMin);
		islandTable.setValue("xmax", island->XMax);
		islandTable.setValue("ymax", island->YMax);

		ls.newTable();
		CLuaObject entrypointsTable(ls);

		for (uint e = 0; e < island->EntryPoints.size(); e++)
		{
			const CScenarioEntryPoints::CShortEntryPoint &entryPoint = island->EntryPoints[e];
			ls.newTable();
			CLuaObject entrypointTable(ls);
			entrypointTable.setValue("x", entryPoint.X);
			entrypointTable.setValue("y", entryPoint.Y);

			entrypointsTable.setValue(entryPoint.Location, entrypointTable);
		}

		islandTable.setValue("entrypoints", entrypointsTable);

		result.setValue(island->Island, islandTable);
	}

	result.push();

	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getIslandId(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_getIslandId)
	const char *funcName = "getIslandId";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::check(ls,   ls.isString(1),    "getIslandId() requires a string in param 1");

	CScenarioEntryPoints scenarioEntryPoints = CScenarioEntryPoints::getInstance();
	uint32 id = scenarioEntryPoints.getIslandId(ls.toString(1));
	ls.push(id);
	return 1;
}

// ***************************************************************************
//
// addShape("shape", .x, .y, .z, "angle", .scale, collision?, "context", "url", highlight?, transparency?, "texture", "skeleton", "inIgZone?", doubleSided?)
//
//********
int CLuaIHMRyzom::addShape(CLuaState &ls)
{
	const char* funcName = "addShape";
	CLuaIHM::checkArgMin(ls, funcName, 1);
	CLuaIHM::checkArgMax(ls, funcName, 15);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);

	sint32 idx = -1;

	if (!Scene || !UserEntity)
	{
		nlwarning("No scene or no player available");
		ls.pushNil();
		return 1;
	}

	string shape = ls.toString(1);

	float x = 0.0f, y = 0.0f, z = 0.0f;
	float scale = 1.0f;
	string context, url, skeleton, texture;
	bool highlight = false;
	bool transparency = false;
	bool collision = true;
	bool inIgZone = false;
	bool doubleSided = false;

	if (ls.getTop() >= 2)
	{
		CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
		x = (float) ls.toNumber(2);
	}

	if (ls.getTop() >= 3)
	{
		CLuaIHM::checkArgType(ls, funcName, 3, LUA_TNUMBER);
		y = (float) ls.toNumber(3);
	}

	if (ls.getTop() >= 4)
	{
		CLuaIHM::checkArgType(ls, funcName, 4, LUA_TNUMBER);
		z = (float) ls.toNumber(4);
	}


	if (x == 0.f && y == 0.f)
	{
		x = UserEntity->pos().x;
		y = UserEntity->pos().y;
		z = UserEntity->pos().z;
	}

	CVector userDir = UserEntity->dir();

	if (ls.getTop() >= 5)
	{
		CLuaIHM::checkArgType(ls, funcName, 5, LUA_TSTRING);
		string angle = ls.toString(5);

		if (angle != "user")
		{
			float a;
			fromString(angle, a);
			userDir = CVector(sin(a), cos(a), 0.f);
		}
	}

	if (ls.getTop() >= 6)
	{
		CLuaIHM::checkArgType(ls, funcName, 6, LUA_TNUMBER);
		scale = (float) ls.toNumber(6);
	}

	if (ls.getTop() >= 7)
	{
		CLuaIHM::checkArgType(ls, funcName, 7, LUA_TBOOLEAN);
		collision = ls.toBoolean(7);
	}

	if (ls.getTop() >= 8)
	{
		CLuaIHM::checkArgType(ls, funcName, 8, LUA_TSTRING);
		context = ls.toString(8);
	}

	if (ls.getTop() >= 9)
	{
		CLuaIHM::checkArgType(ls, funcName, 9, LUA_TSTRING);
		url = ls.toString(9);
	}

	if (ls.getTop() >= 10)
	{
		CLuaIHM::checkArgType(ls, funcName, 10, LUA_TBOOLEAN);
		highlight = ls.toBoolean(10);
	}

	if (ls.getTop() >= 11)
	{
		CLuaIHM::checkArgType(ls, funcName, 11, LUA_TBOOLEAN);
		transparency = ls.toBoolean(11);
	}

	if (ls.getTop() >= 12)
	{
		CLuaIHM::checkArgType(ls, funcName, 12, LUA_TSTRING);
		texture = ls.toString(12);
	}

	if (ls.getTop() >= 13)
	{
		CLuaIHM::checkArgType(ls, funcName, 13, LUA_TSTRING);
		skeleton = ls.toString(13);
	}

	if (ls.getTop() >= 14)
	{
		CLuaIHM::checkArgType(ls, funcName, 14, LUA_TBOOLEAN);
		inIgZone = ls.toBoolean(14);
	}

	if (ls.getTop() >= 15)
	{
		CLuaIHM::checkArgType(ls, funcName, 15, LUA_TBOOLEAN);
		doubleSided = ls.toBoolean(15);
	}

	CShapeInstanceReference instref = EntitiesMngr.createInstance(shape, CVector(x, y, z), context, url, collision, inIgZone, ContinentMngr.getZoneLuaId(), idx);
	UInstance instance = instref.Instance;

	if(!instance.empty())
	{

		if (texture == "#season#" || texture.empty())
		{
			uint8 selectedTextureSet = (uint8)::computeCurrSeason();
			instance.selectTextureSet(selectedTextureSet);
			texture = "";
		}
		else if (texture[0] == '#')
		{
			uint8 selectedTextureSet;
			fromString(texture.substr(1), selectedTextureSet);
			instance.selectTextureSet(selectedTextureSet);
			texture = "";
		}

		std::vector<string>texList;
		if (!texture.empty())
			splitString(texture, " ", texList);

		for(uint j=0;j<instance.getNumMaterials();j++)
		{
			if (highlight)
			{
				instance.getMaterial(j).setAmbient(CRGBA(0,0,0,255));
				instance.getMaterial(j).setEmissive(CRGBA(255,0,0,255));
				instance.getMaterial(j).setShininess(1000.0f);
			}

			if (doubleSided)
			{
				instance.getMaterial(j).setDoubleSided(true);
			}

			// a texture string of blanks only names no file
			if (!texList.empty())
			{
				sint numStages = instance.getMaterial(j).getLastTextureStage() + 1;
				for(sint l = 0; l < numStages; l++)
				{
					if (instance.getMaterial(j).isTextureFile((uint) l))
						instance.getMaterial(j).setTextureFileName(texList[std::min((int)j, (int)texList.size()-1)], (uint) l);
				}
			}
		}

		if (!transparency)
			makeInstanceTransparent(instance, 255, false);
		else
			makeInstanceTransparent(instance, 100, true);

		instance.setClusterSystem(UserEntity->getClusterSystem()); // for simplicity, assume it is in the same
																   // cluster system than the user
		// Compute the direction Matrix
		CMatrix dir;
		dir.identity();
		CVector vi = userDir^CVector(0.f, 0.f, 1.f);
		CVector vk = vi^userDir;
		dir.setRot(vi, userDir, vk, true);
		// Set Orientation : User Direction should be normalized.
		if (!skeleton.empty())
		{
			USkeleton skel = Scene->createSkeleton(skeleton);
			if (!skel.empty())
			{
				skel.bindSkin(instance);
				skel.setClusterSystem(UserEntity->getClusterSystem());
				skel.setScale(skel.getScale()*scale);
				skel.setPos(CVector(x, y, z));
				skel.setRotQuat(dir.getRot());
			}
		}
		else
		{
			instance.setScale(instance.getScale()*scale);
			instance.setPos(CVector(x, y, z));
			instance.setRotQuat(dir.getRot());
		}

		instance.setTransformMode(UTransformable::RotEuler);

		// if the shape is a particle system, additionnal parameters are user params
		UParticleSystemInstance psi;
		psi.cast (instance);
		/*if (!psi.empty())
		{
			// set each user param that is present
			for(uint k = 0; k < 4; ++k)
			{
				if (args.size() >= (k + 2))
				{
					float uparam;
					if (fromString(args[k + 1], uparam))
					{
						psi.setUserParam(k, uparam);
					}
					else
					{
						nlwarning("Cant read param %d", k);
					}
				}
			}
		}*/

		UMovePrimitive *primitive = instref.Primitive;
		if (primitive)
		{
			NLMISC::CAABBox bbox;
			instance.getShapeAABBox(bbox);

			primitive->setReactionType(UMovePrimitive::Slide);
			primitive->setTriggerType(UMovePrimitive::NotATrigger);
			primitive->setAbsorbtion(0);

			primitive->setPrimitiveType(UMovePrimitive::_2DOrientedBox);
			primitive->setSize((bbox.getMax().x - bbox.getMin().x)*scale, (bbox.getMax().y - bbox.getMin().y)*scale);
			primitive->setHeight((bbox.getMax().z - bbox.getMin().z)*scale);

			primitive->setCollisionMask(MaskColPlayer | MaskColNpc | MaskColDoor);
			primitive->setOcclusionMask(MaskColPlayer | MaskColNpc | MaskColDoor);
			primitive->setObstacle(true);

			// the world image leaves the heading unset, and a shape placed in the world builder gets no
			// "col orientation" from a stored row
			primitive->setOrientation(0, dynamicWI);
			primitive->setGlobalPosition(instance.getPos(), dynamicWI);

			primitive->insertInWorldImage(dynamicWI);
		}
	}

	ls.push(idx);
	return 1;
}

int CLuaIHMRyzom::setupShape(CLuaState &ls)
{
	const char* funcName = "setupShape";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TTABLE);

	uint32 idx = (uint32)ls.toInteger(1);

	std::vector<string> keys;
	std::vector<string> values;
	CLuaObject params;
	params.pop(ls);

	ENUM_LUA_TABLE(params, it)
	{
		if (!it.nextKey().isString())
		{
			nlwarning("%s : bad key encountered with type %s, string expected.", funcName, it.nextKey().getTypename());
			continue;
		}

		if (!it.nextValue().isString())
		{
			nlwarning("%s : bad value encountered with type %s for key %s, string expected.", funcName, it.nextValue().getTypename(), it.nextKey().toString().c_str());
			continue;
		}

		values.push_back(it.nextValue().toString());
		keys.push_back(it.nextKey().toString());
	}

	if (EntitiesMngr.setupInstance(idx, keys, values))
		ls.push(1);
	else
		ls.pushNil();

	return 1;
}

// Applies a value a script gave as text ("12.5" absolute, "+0.5" relative) to one axis of a shape
static void applyShapeAxis(const std::string &text, float &axis)
{
	float v;
	bool relative;
	if (!getShapeFloatFromString(text, v, relative))
		return;

	if (relative)
		axis += v;
	else
		axis = v;
}

int CLuaIHMRyzom::moveShape(CLuaState &ls)
{
	const char* funcName = "moveShape";
	CLuaIHM::checkArgCount(ls, funcName, 4);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TSTRING);

	uint32 idx = (uint32)ls.toInteger(1);

	CVector pos = EntitiesMngr.getInstancePos(idx);

	// a value that is not a finite number leaves its axis as it is
	applyShapeAxis(ls.toString(2), pos.x);
	applyShapeAxis(ls.toString(3), pos.y);
	applyShapeAxis(ls.toString(4), pos.z);

	if (EntitiesMngr.setInstancePos(idx, pos))
		ls.push(1);
	else
		ls.pushNil();

	return 1;
}

int CLuaIHMRyzom::rotateShape(CLuaState &ls)
{
	const char* funcName = "rotateShape";
	CLuaIHM::checkArgCount(ls, funcName, 4);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TSTRING);

	uint32 idx = (uint32)ls.toInteger(1);

	CVector rot = EntitiesMngr.getInstanceRot(idx);

	// a value that is not a finite number leaves its axis as it is
	applyShapeAxis(ls.toString(2), rot.x);
	applyShapeAxis(ls.toString(3), rot.y);
	applyShapeAxis(ls.toString(4), rot.z);

	if (EntitiesMngr.setInstanceRot(idx, rot))
		ls.push(1);
	else
		ls.pushNil();

	return 1;
}

int CLuaIHMRyzom::deleteShape(CLuaState &ls)
{
	const char* funcName = "deleteShape";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);

	if (EntitiesMngr.deleteInstance((uint32)ls.toInteger(1)))
		ls.push(1);
	else
		ls.pushNil();

	return 1;
}

int CLuaIHMRyzom::getShapePos(CLuaState &ls)
{
	const char* funcName = "getShapePos";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);

	uint32 idx = (uint32)ls.toInteger(1);

	CVector pos = EntitiesMngr.getInstancePos(idx);

	ls.push(pos.x);
	ls.push(pos.y);
	ls.push(pos.z);
	return 3;
}

// the shape's id is reused after a delete; the stamp tells whether the slot still holds the same shape (0: none)
int CLuaIHMRyzom::getShapeStamp(CLuaState &ls)
{
	const char* funcName = "getShapeStamp";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);

	ls.push(EntitiesMngr.getInstanceStamp((uint32)ls.toInteger(1)));
	return 1;
}

int CLuaIHMRyzom::getShapeRot(CLuaState &ls)
{
	const char* funcName = "getShapeRot";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);

	uint32 idx = (uint32)ls.toInteger(1);

	CVector rot = EntitiesMngr.getInstanceRot(idx);

	ls.push(rot.x);
	ls.push(rot.y);
	ls.push(rot.z);
	return 3;
}

int CLuaIHMRyzom::getShapeScale(CLuaState &ls)
{
	const char* funcName = "getShapeScale";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);

	uint32 idx = (uint32)ls.toInteger(1);

	CVector scale = EntitiesMngr.getInstanceScale(idx);

	ls.push(scale.x);
	ls.push(scale.y);
	ls.push(scale.z);
	return 3;
}

int CLuaIHMRyzom::getShapeColPos(CLuaState &ls)
{
	const char* funcName = "getShapeColPos";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);

	uint32 idx = (uint32)ls.toInteger(1);

	CVector pos = EntitiesMngr.getInstanceColPos(idx);

	ls.push(pos.x);
	ls.push(pos.y);
	ls.push(pos.z);
	return 3;
}

int CLuaIHMRyzom::getShapeColScale(CLuaState &ls)
{
	const char* funcName = "getShapeColScale";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);

	uint32 idx = (uint32)ls.toInteger(1);

	CVector scale = EntitiesMngr.getInstanceColScale(idx);

	ls.push(scale.x);
	ls.push(scale.y);
	ls.push(scale.z);
	return 3;
}

int CLuaIHMRyzom::getShapeColOrient(CLuaState &ls)
{
	const char* funcName = "getShapeColOrient";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);

	uint32 idx = (uint32)ls.toInteger(1);

	double orient = EntitiesMngr.getInstanceColOrient(idx);

	ls.push(orient);
	return 1;
}


////////////////////////////////////////// Standard Lua stuff ends here //////////////////////////////////////

// ***************************************************************************
sint32	CLuaIHMRyzom::getDbProp(const std::string &dbProp)
{
	//H_AUTO(Lua_CLuaIHM_getDbProp)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp,    false);

	if (node)
		return node->getValue32();
	else
	{
		debugInfo(toString("getDbProp(): '%s' dbProp Not found",    dbProp.c_str()));
		return 0;
	}
}

sint64	CLuaIHMRyzom::getDbProp64(const std::string &dbProp)
{
	//H_AUTO(Lua_CLuaIHM_getDbProp)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp,    false);

	if (node)
	{
		sint64 prop = node->getValue64();
		return prop;
	}
	else
	{
		debugInfo(toString("getDbProp64(): '%s' dbProp Not found",    dbProp.c_str()));
		return 0;
	}
}


void	CLuaIHMRyzom::setDbProp(const std::string &dbProp,    sint32 value)
{
	//H_AUTO(Lua_CLuaIHM_setDbProp)
	// Do not allow Write on SERVER: or LOCAL:
	static const std::string	dbServer = "SERVER:";
	static const std::string	dbLocal = "LOCAL:";
	static const std::string	dbLocalR2 = "LOCAL:R2";

	if ((dbProp.compare(0,    dbServer.size(),    dbServer) == 0) ||
		(dbProp.compare(0,    dbLocal.size(),    dbLocal) == 0)
		)
	{
		if (dbProp.compare(0,    dbLocalR2.size(),    dbLocalR2) != 0)
		{
			nlstop;
			throw ELuaIHMException("setDbProp(): You are not allowed to write on 'SERVER:...' or 'LOCAL:...' database");
		}
	}

	// Write to the DB if found
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp,    false);

	if (node)
		node->setValue32(value);
	else
		debugInfo(toString("setDbProp(): '%s' dbProp Not found",    dbProp.c_str()));
}

void	CLuaIHMRyzom::setDbProp64(const std::string &dbProp,    sint64 value)
{
	//H_AUTO(Lua_CLuaIHM_setDbProp)
	// Do not allow Write on SERVER: or LOCAL:
	static const std::string	dbServer = "SERVER:";
	static const std::string	dbLocal = "LOCAL:";
	static const std::string	dbLocalR2 = "LOCAL:R2";

	if ((dbProp.compare(0,    dbServer.size(),    dbServer) == 0) ||
		(dbProp.compare(0,    dbLocal.size(),    dbLocal) == 0)
		)
	{
		if (dbProp.compare(0,    dbLocalR2.size(),    dbLocalR2) != 0)
		{
			nlstop;
			throw ELuaIHMException("setDbProp(): You are not allowed to write on 'SERVER:...' or 'LOCAL:...' database");
		}
	}

	// Write to the DB if found
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp,    false);

	if (node)
		node->setValue64(value);
	else
		debugInfo(toString("setDbProp(): '%s' dbProp Not found",    dbProp.c_str()));
}


void	CLuaIHMRyzom::delDbProp(const string &dbProp)
{
	//H_AUTO(Lua_CLuaIHM_setDbProp)
	// Do not allow Write on SERVER: or LOCAL:
	static const string	dbServer = "SERVER:";
	static const string	dbLocal = "LOCAL:";
	static const string	dbLocalR2 = "LOCAL:R2";

	if ((dbProp.compare(0,    dbServer.size(),    dbServer) == 0) ||
		(dbProp.compare(0,    dbLocal.size(),    dbLocal) == 0)
		)
	{
		if (dbProp.compare(0,    dbLocalR2.size(),    dbLocalR2) != 0)
		{
			nlstop;
			throw ELuaIHMException("setDbProp(): You are not allowed to write on 'SERVER:...' or 'LOCAL:...' database");
		}
	}

	// Write to the DB if found
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	NLGUI::CDBManager::getInstance()->delDbProp(dbProp);
}

void	CLuaIHMRyzom::addDbProp(const std::string &dbProp,    sint32 value)
{
	//H_AUTO(Lua_CLuaIHM_setDbProp)
	// Do not allow Write on SERVER: or LOCAL:
	static const std::string	dbServer = "SERVER:";
	static const std::string	dbLocal = "LOCAL:";
	static const std::string	dbLocalR2 = "LOCAL:R2";

	if ((dbProp.compare(0,    dbServer.size(),    dbServer) == 0) ||
		(dbProp.compare(0,    dbLocal.size(),    dbLocal) == 0)
		)
	{
		if (dbProp.compare(0,    dbLocalR2.size(),    dbLocalR2) != 0)
		{
			nlstop;
			throw ELuaIHMException("setDbProp(): You are not allowed to write on 'SERVER:...' or 'LOCAL:...' database");
		}
	}

	// Write to the DB if found
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp, true);

	if (node)
		node->setValue32(value);
}

// ***************************************************************************
void		CLuaIHMRyzom::debugInfo(const std::string &cstDbg)
{
	//H_AUTO(Lua_CLuaIHM_debugInfo)
	if (ClientCfg.DisplayLuaDebugInfo)
	{
		std::string dbg = cstDbg;

		if (ClientCfg.LuaDebugInfoGotoButtonEnabled)
		{
			CInterfaceManager *pIM = CInterfaceManager::getInstance();
			lua_State *ls = CLuaManager::getInstance().getLuaState()->getStatePointer();
			lua_Debug	luaDbg;

			if (lua_getstack(ls, 1, &luaDbg))
			{
				if (lua_getinfo(ls, "lS", &luaDbg))
				{
					// add a command button to jump to the wanted file
					dbg = createGotoFileButtonTag(luaDbg.short_src, luaDbg.currentline) + dbg;
				}
			}
		}

		rawDebugInfo(dbg);
	}
}

// ***************************************************************************
void CLuaIHMRyzom::rawDebugInfo(const std::string &dbg)
{
	//H_AUTO(Lua_CLuaIHM_rawDebugInfo)
	if (ClientCfg.DisplayLuaDebugInfo)
	{
		CInterfaceManager *pIM = CInterfaceManager::getInstance();

		if (!dbg.empty() && dbg[0] == '@')
		{
			// if color is already given use the message as it
			NLMISC::InfoLog->displayRawNL("%s", dbg.c_str());
		}
		else
		{
			NLMISC::InfoLog->displayRawNL("%s", LuaHelperStuff::formatLuaErrorSysInfo(dbg).c_str());
		}

#ifdef LUA_NEVRAX_VERSION

		if (LuaDebuggerIDE)
		{
			LuaDebuggerIDE->debugInfo(dbg.c_str());
		}

#endif
		pIM->displaySystemInfo(LuaHelperStuff::formatLuaErrorSysInfo(dbg));
	}
}


void CLuaIHMRyzom::dumpCallStack(int startStackLevel)
{
	//H_AUTO(Lua_CLuaIHM_dumpCallStack)
	if (ClientCfg.DisplayLuaDebugInfo)
	{
		lua_Debug	dbg;
		CInterfaceManager *pIM = CInterfaceManager::getInstance();
		lua_State *ls = CLuaManager::getInstance().getLuaState()->getStatePointer();
		int stackLevel = startStackLevel;
		rawDebugInfo("Call stack : ");
		rawDebugInfo("-------------");

		while (lua_getstack(ls, stackLevel, &dbg))
		{
			if (lua_getinfo(ls, "lS", &dbg))
			{
				std::string result = createGotoFileButtonTag(dbg.short_src,   dbg.currentline) + NLMISC::toString("%s:%d:",   dbg.short_src,   dbg.currentline);
				rawDebugInfo(result);
			}

			++ stackLevel;
		}
	}
}

// ***************************************************************************
void CLuaIHMRyzom::getCallStackAsString(int startStackLevel /*=0*/, std::string &result)
{
	//H_AUTO(Lua_CLuaIHM_getCallStackAsString)
	result.clear();
	lua_Debug	dbg;
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	lua_State *ls = CLuaManager::getInstance().getLuaState()->getStatePointer();
	int stackLevel = startStackLevel;
	result += "Call stack : \n";
	result += "-------------";

	while (lua_getstack(ls,   stackLevel,   &dbg))
	{
		if (lua_getinfo(ls,   "lS",   &dbg))
		{
			result += NLMISC::toString("%s:%d:",   dbg.short_src,   dbg.currentline);
		}

		++ stackLevel;
	}
}

// ***************************************************************************
std::string	CLuaIHMRyzom::getDefine(const std::string &def)
{
	//H_AUTO(Lua_CLuaIHM_getDefine)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();

	if (ClientCfg.DisplayLuaDebugInfo && !CWidgetManager::getInstance()->getParser()->isDefineExist(def))
		debugInfo(toString("getDefine(): '%s' not found",    def.c_str()));

	return CWidgetManager::getInstance()->getParser()->getDefine(def);
}

#ifdef RYZOM_LUA_UCSTRING
// ***************************************************************************
void		CLuaIHMRyzom::setContextHelpText(const CLuaUCString &text)
{
	CWidgetManager::getInstance()->setContextHelpText(text.Utf8);
}
#else
// ***************************************************************************
void		CLuaIHMRyzom::setContextHelpText(const std::string &text)
{
	CWidgetManager::getInstance()->setContextHelpText(text);
}
#endif

#ifdef RYZOM_LUA_UCSTRING
// ***************************************************************************
void		CLuaIHMRyzom::messageBox(const CLuaUCString &text)
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBox(text.Utf8);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBox(const CLuaUCString &text, const std::string &masterGroup)
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBox(text.Utf8, masterGroup);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBox(const CLuaUCString &text, const std::string &masterGroup, int caseMode)
{
	if (caseMode < 0 || caseMode >= CaseCount)
	{
		throw ELuaIHMException("messageBox: case mode value is invalid.");
	}

	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBox(text.Utf8, masterGroup, (TCaseMode) caseMode);
}
#endif

// ***************************************************************************
void		CLuaIHMRyzom::messageBox(const std::string &text)
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	static volatile bool dumpCallStack = false;

	if (dumpCallStack)
	{
		CLuaIHMRyzom::dumpCallStack(0);
	}

	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBox(text);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBox(const std::string &text, const std::string &masterGroup)
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBox(text, masterGroup);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBox(const std::string &text, const std::string &masterGroup, int caseMode)
{
	if (caseMode < 0 || caseMode >= CaseCount)
	{
		throw ELuaIHMException("messageBox: case mode value is invalid.");
	}

	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBox(text, masterGroup, (TCaseMode) caseMode);
}

#ifdef RYZOM_LUA_UCSTRING
// ***************************************************************************
void		CLuaIHMRyzom::messageBoxWithHelp(const CLuaUCString &text) // TODO: Lua UTF-8
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBoxWithHelp(text.Utf8);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBoxWithHelp(const CLuaUCString &text, const std::string &masterGroup) // TODO: Lua UTF-8
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBoxWithHelp(text.Utf8, masterGroup);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBoxWithHelp(const CLuaUCString &text, const std::string &masterGroup, int caseMode) // TODO: Lua UTF-8
{
	if (caseMode < 0 || caseMode >= CaseCount)
	{
		throw ELuaIHMException("messageBoxWithHelp: case mode value is invalid.");
	}

	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBoxWithHelp(text.Utf8, masterGroup, "" , "", (TCaseMode) caseMode);
}
#endif

// ***************************************************************************
void		CLuaIHMRyzom::messageBoxWithHelp(const std::string &text)
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	static volatile bool dumpCallStack = false;

	if (dumpCallStack)
	{
		CLuaIHMRyzom::dumpCallStack(0);
	}

	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBoxWithHelp(text);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBoxWithHelp(const std::string &text, const std::string &masterGroup)
{
	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBoxWithHelp(text, masterGroup);
}

// ***************************************************************************
void		CLuaIHMRyzom::messageBoxWithHelp(const std::string &text, const std::string &masterGroup, int caseMode)
{
	if (caseMode < 0 || caseMode >= CaseCount)
	{
		throw ELuaIHMException("messageBoxWithHelp: case mode value is invalid.");
	}

	//H_AUTO(Lua_CLuaIHM_messageBox)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->messageBoxWithHelp(text, masterGroup, "" , "", (TCaseMode) caseMode);
}

// ***************************************************************************
bool CLuaIHMRyzom::executeFunctionOnStack(CLuaState &ls,   int numArgs,   int numRet)
{
	//H_AUTO(Lua_CLuaIHM_executeFunctionOnStack)
	static volatile bool dumpFunction = false;

	if (dumpFunction)
	{
		CLuaStackRestorer lsr(&ls, ls.getTop());
		lua_Debug ar;
		ls.pushValue(-1 - numArgs);
		lua_getinfo(ls.getStatePointer(), ">lS", &ar);
		nlwarning("%s", (std::string(ar.what) + ", at line " + toString(ar.linedefined) + " in " + std::string(ar.source)).c_str());
	}

	int result = ls.pcall(numArgs,   numRet);

	switch (result)
	{
	case LUA_ERRRUN:
	case LUA_ERRMEM:
	case LUA_ERRERR:
	{
		debugInfo(ls.toString(-1));
		ls.pop();
		return false;
	}
	break;

	case 0:
		return true;
		break;

	default:
		nlassert(0);
		break;
	}

	return false;
}

// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
CLuaUCString CLuaIHMRyzom::replacePvpEffectParam(const CLuaUCString &str, sint32 parameter)
#else
std::string CLuaIHMRyzom::replacePvpEffectParam(const std::string &str, sint32 parameter)
#endif
{
	//H_AUTO(Lua_CLuaIHM_replacePvpEffectParam)
#ifdef RYZOM_LUA_UCSTRING
	std::string result = str.Utf8;
	CSString s = str.Utf8;
#else
	std::string result = str;
	CSString s = str;
#endif
	std::string p, paramString;

	// Locate parameter and store it
	p = s.splitTo('%', true);

	while (!p.empty() && !s.empty())
	{
		if (s[0] == 'p' || s[0] == 'n' || s[0] == 'r')
		{
			paramString = "%";
			paramString += s[0];
			break;
		}

		p = s.splitTo('%', true);
	}

	// Return original string if param isn't found
	if (paramString.size() < 2)
		return str;

	// Replace parameter based on its type
	switch (paramString[1])
	{
	case 'p':
		p = toString("%.1f %%", parameter / 100.0);
		break;

	case 'n':
		p = toString(parameter);
		break;

	case 'r':
		p = toString("%.1f", parameter / 100.0);
		break;

	default:
#ifdef RYZOM_LUA_UCSTRING
		debugInfo("Bad arguments in " + str.Utf8 + " : " + paramString);
#else
		debugInfo("Bad arguments in " + str + " : " + paramString);
#endif
	}

	strFindReplace(result, paramString.c_str(), p);

	return result;
}

// ***************************************************************************
sint32 CLuaIHMRyzom::secondsSince1970ToHour(sint32 seconds)
{
	//H_AUTO(Lua_CLuaIHM_secondsSince1970ToHour)
	// convert to readable form
	struct tm *tstruct;
	time_t tval = seconds;
	tstruct = gmtime(&tval);

	if (!tstruct)
	{
		debugInfo(toString("Bad Date Received: %d", seconds));
		return 0;
	}

	return tstruct->tm_hour;	// 0-23
}

#ifdef RYZOM_BG_DOWNLOADER
// ***************************************************************************
void CLuaIHMRyzom::pauseBGDownloader()
{
	::pauseBGDownloader();
}

// ***************************************************************************
void CLuaIHMRyzom::unpauseBGDownloader()
{
	::unpauseBGDownloader();
}

// ***************************************************************************
void CLuaIHMRyzom::requestBGDownloaderPriority(uint priority)
{
	if (priority >= BGDownloader::ThreadPriority_Count)
	{
		throw NLMISC::Exception("requestBGDownloaderPriority() : invalid priority");
	}

	CBGDownloaderAccess::getInstance().requestDownloadThreadPriority((BGDownloader::TThreadPriority) priority, false);
}

// ***************************************************************************
sint CLuaIHMRyzom::getBGDownloaderPriority()
{
	return CBGDownloaderAccess::getInstance().getDownloadThreadPriority();
}
#endif

// ***************************************************************************
void CLuaIHMRyzom::loadBackground(const std::string &bg)
{
	LoadingBackground = CustomBackground;
	LoadingBackgroundBG = bg;
}


// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
CLuaUCString CLuaIHMRyzom::getPatchLastErrorMessage()
#else
std::string CLuaIHMRyzom::getPatchLastErrorMessage()
#endif
{
#ifdef RYZOM_BG_DOWNLOADER
	if (isBGDownloadEnabled())
	{
		return CBGDownloaderAccess::getInstance().getLastErrorMessage();
	}
	else
#endif
	{
		CPatchManager *pPM = CPatchManager::getInstance();
		return pPM->getLastErrorMessage();
	}
}

// ***************************************************************************
bool CLuaIHMRyzom::isInGame()
{
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	return pIM->isInGame();
}

// ***************************************************************************
uint32 CLuaIHMRyzom::getPlayerSelectedSlot()
{
	return (uint32) PlayerSelectedSlot;
}

// ***************************************************************************
bool CLuaIHMRyzom::isPlayerSlotNewbieLand(uint32 slot)
{
	if (slot > CharacterSummaries.size())
	{
		throw ELuaIHMException("isPlayerSlotNewbieLand(): Invalid slot %d", (int) slot);
	}

	return CharacterSummaries[slot].InNewbieland;
}

// ***************************************************************************
bool CLuaIHMRyzom::renameCharacterFiles(const std::string &oldName, const std::string &newName)
{
	return renamePlayedCharacterFiles(oldName, newName);
}

// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
CLuaUCString	CLuaIHMRyzom::getSheetLocalizedName(const std::string &sheet)
#else
std::string	CLuaIHMRyzom::getSheetLocalizedName(const std::string &sheet)
#endif
{
	return std::string(STRING_MANAGER::CStringManagerClient::getItemLocalizedName(CSheetId(sheet)));
}

// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
CLuaUCString	CLuaIHMRyzom::getSheetLocalizedDesc(const std::string &sheet)
#else
std::string	CLuaIHMRyzom::getSheetLocalizedDesc(const std::string &sheet)
#endif
{
	return std::string(STRING_MANAGER::CStringManagerClient::getItemLocalizedDescription(CSheetId(sheet)));
}



// ***************************************************************************
sint32	CLuaIHMRyzom::getSkillIdFromName(const std::string &def)
{
	//H_AUTO(Lua_CLuaIHM_getSkillIdFromName)
	SKILLS::ESkills	e = SKILLS::toSkill(def);

	// Avoid any bug,    return SF if not found
	if (e >= SKILLS::unknown)
		e = SKILLS::SF;

	return e;
}

// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
CLuaUCString	CLuaIHMRyzom::getSkillLocalizedName(sint32 skillId)
{
	//H_AUTO(Lua_CLuaIHM_getSkillLocalizedName)
	return CLuaUCString(STRING_MANAGER::CStringManagerClient::getSkillLocalizedName((SKILLS::ESkills)skillId));
}
#else
std::string	CLuaIHMRyzom::getSkillLocalizedName(sint32 skillId)
{
	//H_AUTO(Lua_CLuaIHM_getSkillLocalizedName)
	return STRING_MANAGER::CStringManagerClient::getSkillLocalizedName((SKILLS::ESkills)skillId);
}
#endif

// ***************************************************************************
sint32	CLuaIHMRyzom::getMaxSkillValue(sint32 skillId)
{
	//H_AUTO(Lua_CLuaIHM_getMaxSkillValue)
	CSkillManager *pSM = CSkillManager::getInstance();
	return pSM->getMaxSkillValue((SKILLS::ESkills)skillId);
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getBaseSkillValueMaxChildren(sint32 skillId)
{
	//H_AUTO(Lua_CLuaIHM_getBaseSkillValueMaxChildren)
	CSkillManager *pSM = CSkillManager::getInstance();
	return pSM->getBaseSkillValueMaxChildren((SKILLS::ESkills)skillId);
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getMagicResistChance(bool elementalSpell,   sint32 casterSpellLvl,   sint32 victimResistLvl)
{
	//H_AUTO(Lua_CLuaIHM_getMagicResistChance)
	CSPhraseManager *pPM = CSPhraseManager::getInstance();
	casterSpellLvl = std::max(casterSpellLvl,   sint32(0));
	victimResistLvl = std::max(victimResistLvl,   sint32(0));
	/*  The success rate in the table is actually the "Casting Success Chance".
		Thus,   the relativeLevel is casterSpellLvl - victimResistLvl
		Moreover,   must take the "PartialSuccessMaxDraw" line because the spell is not resisted if success>0
	*/
	sint32	chanceToHit = pPM->getSuccessRate(elementalSpell ? CSPhraseManager::STResistMagic : CSPhraseManager::STResistMagicLink,
						  casterSpellLvl - victimResistLvl,   true);
	clamp(chanceToHit,   0,   100);

	// Thus,   the resist chance is 100 - hit chance.
	return 100 - chanceToHit;
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getDodgeParryChance(sint32 attLvl, sint32 defLvl)
{
	//H_AUTO(Lua_CLuaIHM_getDodgeParryChance)
	CSPhraseManager *pPM = CSPhraseManager::getInstance();
	attLvl = std::max(attLvl, sint32(0));
	defLvl = std::max(defLvl, sint32(0));

	sint32 chance = pPM->getSuccessRate(CSPhraseManager::STDodgeParry, defLvl - attLvl, false);
	clamp(chance, 0, 100);

	return chance;
}

// ***************************************************************************
void	CLuaIHMRyzom::browseNpcWebPage(const std::string &htmlId, const std::string &urlIn, bool addParameters, double timeout)
{
	//H_AUTO(Lua_CLuaIHM_browseNpcWebPage)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CGroupHTML *groupHtml = dynamic_cast<CGroupHTML*>(CWidgetManager::getInstance()->getElementFromId(htmlId));

	if (groupHtml)
	{
		// if true, it means that we want to display a web page that use webig auth
		bool webig = urlIn.find("http://") == 0 || urlIn.find("https://") == 0;

		string	url;

		// append the WebServer to the url
		if (urlIn.find("ring_access_point=1") != std::string::npos)
		{
			url = RingMainURL + "?" + urlIn;
		}
		else if (webig)
		{
			url = urlIn;
		}
		else
		{
			url = WebServer + urlIn;
		}

		if (addParameters && !webig)
		{
			// append shardid, playername and language code
			string userName;
			string guildName;

			if (UserEntity)
			{
				userName = UserEntity->getDisplayName();
				STRING_MANAGER::CStringManagerClient *pSMC = STRING_MANAGER::CStringManagerClient::instance();
				pSMC->getString(UserEntity->getGuildNameID(), guildName);

				while (guildName.find(' ') != string::npos)
				{
					guildName[guildName.find(' ')] = '_';
				}
			}

			url += ((url.find('?') != string::npos) ? "&" : "?") +
				   string("shard=") + toString(ShardId) +
				   string("&user_login=") + userName +
				   string("&lang=") + ClientCfg.getHtmlLanguageCode() +
				   string("&guild_name=") + guildName;
		}

		/* Already added by GroupHtml
				if(webig)
				{
					// append special webig auth params
					addWebIGParams(url);
				}
		*/
		// set the wanted timeout
		groupHtml->setTimeout((float)std::max(0.0, timeout));

		// Browse the url
		groupHtml->browse(url.c_str());
		// Set top of the page
		CCtrlScroll *pScroll = groupHtml->getScrollBar();

		if (pScroll != nullptr)
			pScroll->moveTrackY(10000);
	}
}


// ***************************************************************************
void		CLuaIHMRyzom::clearHtmlUndoRedo(const std::string &htmlId)
{
	//H_AUTO(Lua_CLuaIHM_clearHtmlUndoRedo)
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CGroupHTML *groupHtml = dynamic_cast<CGroupHTML*>(CWidgetManager::getInstance()->getElementFromId(htmlId));

	if (groupHtml)
		groupHtml->clearUndoRedo();
}

// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
CLuaUCString	CLuaIHMRyzom::getDynString(sint32 dynStringId)
{
	//H_AUTO(Lua_CLuaIHM_getDynString)
	string result;
	STRING_MANAGER::CStringManagerClient::instance()->getDynString(dynStringId,   result);
	return CLuaUCString(result); // Compatibility
}
#else
std::string	CLuaIHMRyzom::getDynString(sint32 dynStringId)
{
	//H_AUTO(Lua_CLuaIHM_getDynString)
	string result;
	STRING_MANAGER::CStringManagerClient::instance()->getDynString(dynStringId,   result);
	return result;
}
#endif

// ***************************************************************************
bool		CLuaIHMRyzom::isDynStringAvailable(sint32 dynStringId)
{
	//H_AUTO(Lua_CLuaIHM_isDynStringAvailable)
	string result;
	bool res = STRING_MANAGER::CStringManagerClient::instance()->getDynString(dynStringId,   result);
	return res;
}

// ***************************************************************************
std::string	CLuaIHMRyzom::removeShardFromName(const std::string &name)
{
	return CEntityCL::removeShardFromName(name);
}

// ***************************************************************************
uint32	CLuaIHMRyzom::sendGmRequest(const std::string &window, const std::string &action, const std::string &subject, const std::string &value, const std::string &reason)
{
	return GM_WINDOW::sendRequest(window, action, subject, value, reason);
}

#ifdef RYZOM_LUA_UCSTRING
CLuaUCString	CLuaIHMRyzom::getSrvString(sint32 stringId)
{
	//H_AUTO(Lua_CLuaIHM_getDynString)
	string result;
	STRING_MANAGER::CStringManagerClient::instance()->getString(stringId,   result);
	return CLuaUCString(result); // Compatibility
}
#else
std::string	CLuaIHMRyzom::getSrvString(sint32 stringId)
{
	//H_AUTO(Lua_CLuaIHM_getDynString)
	string result;
	STRING_MANAGER::CStringManagerClient::instance()->getString(stringId,   result);
	return result;
}
#endif

// ***************************************************************************
bool		CLuaIHMRyzom::isSrvStringAvailable(sint32 stringId)
{
	//H_AUTO(Lua_CLuaIHM_isDynStringAvailable)
	string result;
	bool res = STRING_MANAGER::CStringManagerClient::instance()->getString(stringId,   result);
	return res;
}


// ***************************************************************************
bool CLuaIHMRyzom::isFullyPatched()
{
	return AvailablePatchs == 0;
}

// ***************************************************************************
std::string CLuaIHMRyzom::getSheetType(const std::string &sheet)
{
	//H_AUTO(Lua_CLuaIHM_getSheetType)
	const CEntitySheet *sheetPtr = SheetMngr.get(CSheetId(sheet));

	if (!sheetPtr) return "";

	return CEntitySheet::typeToString(sheetPtr->Type);
}

// ***************************************************************************
std::string CLuaIHMRyzom::getSheetShape(const std::string &sheet)
{
	//H_AUTO(Lua_CLuaIHM_getSheetType)
	const CEntitySheet *sheetPtr = SheetMngr.get(CSheetId(sheet));

	if (!sheetPtr)
		return "";

	if (sheetPtr->type() == CEntitySheet::ITEM)
	{
		CItemSheet *sheet = (CItemSheet*)sheetPtr;
		return sheet->getShape();
	}
	else if (sheetPtr->type() == CEntitySheet::FAUNA)
	{
		CCharacterSheet *sheet = (CCharacterSheet*)(sheetPtr);
		return sheet->Body.getItem();
	}

	return "";
}

// ***************************************************************************
float CLuaIHMRyzom::getCharacterSheetScale(const std::string &sheet)
{
	const CEntitySheet *sheetPtr = SheetMngr.get(CSheetId(sheet));
	const CCharacterSheet *charSheet = dynamic_cast<const CCharacterSheet*>(sheetPtr);

	if (charSheet) return charSheet->Scale;
	return 1;
}

// ***************************************************************************
std::string CLuaIHMRyzom::getSheetFamily(const std::string &sheet)
{
	CEntitySheet *pES = SheetMngr.get ( CSheetId(sheet) );
	if ((pES != nullptr) && (pES->type() == CEntitySheet::ITEM))
	{
		CItemSheet *pIS = (CItemSheet*)pES;

		if (pIS)
			return ITEMFAMILY::toString(pIS->Family);
	}

	return "";
}

// ***************************************************************************
std::string CLuaIHMRyzom::getSheetName(uint32 sheetId)
{
	return CSheetId(sheetId).toString();
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getFameIndex(const std::string &factionName)
{
	//H_AUTO(Lua_CLuaIHM_getFameIndex)
	return CStaticFames::getInstance().getFactionIndex(factionName);
}

// ***************************************************************************
std::string	CLuaIHMRyzom::getFameName(sint32 fameIndex)
{
	//H_AUTO(Lua_CLuaIHM_getFameName)
	return CStaticFames::getInstance().getFactionName(fameIndex);
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getFameDBIndex(sint32 fameIndex)
{
	//H_AUTO(Lua_CLuaIHM_getFameDBIndex)
	// Yoyo: avoid crash if fames not initialized
	if (CStaticFames::getInstance().getNbFame() == 0)
		return 0;
	else
		return CStaticFames::getInstance().getDatabaseIndex(fameIndex);
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getFirstTribeFameIndex()
{
	//H_AUTO(Lua_CLuaIHM_getFirstTribeFameIndex)
	return CStaticFames::getInstance().getFirstTribeFameIndex();
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getNbTribeFameIndex()
{
	//H_AUTO(Lua_CLuaIHM_getNbTribeFameIndex)
	// Yoyo: avoid crash if fames not initialized. at leasst one tribe
	return std::max(1U, CStaticFames::getInstance().getNbTribeFameIndex());
}

// ***************************************************************************
string CLuaIHMRyzom::getClientCfg(const string &varName)
{
	//H_AUTO(Lua_CLuaIHM_getClientCfg)
	return ClientCfg.readString(varName);
}

// ***************************************************************************
void CLuaIHMRyzom::sendMsgToServer(const std::string &sMsg)
{
	//H_AUTO(Lua_CLuaIHM_sendMsgToServer)
	::sendMsgToServer(sMsg);
}

// ***************************************************************************
void CLuaIHMRyzom::sendMsgToServerPvpTag(bool pvpTag)
{
	//H_AUTO(Lua_CLuaIHM_sendMsgToServerPvpTag)
	uint8 tag = (uint8)pvpTag;
	::sendMsgToServer("PVP:PVP_TAG", tag);
}

// ***************************************************************************
void CLuaIHMRyzom::sendMsgToServerAutoPact(bool bval)
{
	//H_AUTO(Lua_CLuaIHM_sendMsgToServerAutoPact)
	uint8 dopact = (uint8)bval;
	::sendMsgToServer("COMMAND:AUTOPACT", dopact);
}

// ***************************************************************************
void CLuaIHMRyzom::sendMsgToServerUseItem(sint32 slot)
{
    //H_AUTO(Lua_CLuaIHM_sendMsgToServerUseItem)
    uint8 u8n1 = (uint8)((uint16)slot >> 8);
    uint8 u8n2 = (uint8)((uint16)slot & 0x00FF);

    ::sendMsgToServer("ITEM:USE_ITEM", u8n1, u8n2);
}

// ***************************************************************************
bool CLuaIHMRyzom::isGuildQuitAvailable()
{
	//H_AUTO(Lua_CLuaIHM_isGuildQuitAvailable)
	return CGuildManager::getInstance()->getGuild().QuitGuildAvailable;
}

// ***************************************************************************
void CLuaIHMRyzom::sortGuildMembers()
{
	//H_AUTO(Lua_CLuaIHM_sortGuildMembers)
	CGuildManager::getInstance()->sortGuildMembers();
}

// ***************************************************************************
sint32 CLuaIHMRyzom::getNbGuildMembers()
{
	//H_AUTO(Lua_CLuaIHM_getNbGuildMembers)
	return (sint32)CGuildManager::getInstance()->getGuildMembers().size();
}

// ***************************************************************************
string CLuaIHMRyzom::getGuildMemberName(sint32 nMemberId)
{
	//H_AUTO(Lua_CLuaIHM_getGuildMemberName)
	if ((nMemberId < 0) || (nMemberId >= getNbGuildMembers()))
		return "";

	return CGuildManager::getInstance()->getGuildMembers()[nMemberId].Name;
}

// ***************************************************************************
string CLuaIHMRyzom::getGuildMemberGrade(sint32 nMemberId)
{
	//H_AUTO(Lua_CLuaIHM_getGuildMemberGrade)
	if ((nMemberId < 0) || (nMemberId >= getNbGuildMembers()))
		return "";

	return EGSPD::CGuildGrade::toString(CGuildManager::getInstance()->getGuildMembers()[nMemberId].Grade);
}

// ***************************************************************************
bool CLuaIHMRyzom::isR2Player(const std::string &sheet)
{
	//H_AUTO(Lua_CLuaIHM_isR2Player)
	const CEntitySheet *entitySheet = SheetMngr.get(CSheetId(sheet));

	if (!entitySheet) return false;

	const CCharacterSheet *chSheet = dynamic_cast<const CCharacterSheet*>(entitySheet);

	if (!chSheet) return false;

	return chSheet->R2Npc;
}

// ***************************************************************************
std::string CLuaIHMRyzom::getR2PlayerRace(const std::string &sheet)
{
	//H_AUTO(Lua_CLuaIHM_getR2PlayerRace)
	const CEntitySheet *entitySheet = SheetMngr.get(CSheetId(sheet));

	if (!entitySheet) return "";

	const CCharacterSheet *chSheet = dynamic_cast<const CCharacterSheet*>(entitySheet);

	if (!chSheet) return "";

	return EGSPD::CPeople::toString(chSheet->Race);
}

// ***************************************************************************
bool CLuaIHMRyzom::isR2PlayerMale(const std::string &sheet)
{
	//H_AUTO(Lua_CLuaIHM_isR2PlayerMale)
	const CEntitySheet *entitySheet = SheetMngr.get(CSheetId(sheet));

	if (!entitySheet) return true;

	const CCharacterSheet *chSheet = dynamic_cast<const CCharacterSheet*>(entitySheet);

	if (!chSheet) return true;

	return (chSheet->Gender == GSGENDER::male);
}

// ***************************************************************************
std::string CLuaIHMRyzom::getCharacterSheetSkel(const std::string &sheet, bool isMale)
{
	//H_AUTO(Lua_CLuaIHM_getCharacterSheetSkel)
	const CEntitySheet *sheetPtr = SheetMngr.get(CSheetId(sheet));
	const CCharacterSheet *charSheet = dynamic_cast<const CCharacterSheet*>(sheetPtr);

	if (charSheet) return charSheet->getSkelFilename();

	const CRaceStatsSheet *raceStatSheet = dynamic_cast<const CRaceStatsSheet*>(sheetPtr);

	if (raceStatSheet) return raceStatSheet->GenderInfos[isMale ? 0 : 1].Skelfilename;

	return "";
}

// ***************************************************************************
sint32	CLuaIHMRyzom::getSheetId(const std::string &itemName)
{
	//H_AUTO(Lua_CLuaIHM_getSheetId)
	return (sint32)CSheetId(itemName).asInt();
}

// ***************************************************************************
sint CLuaIHMRyzom::getCharacterSheetRegionForce(const std::string &sheet)
{
	//H_AUTO(Lua_CLuaIHM_getCharacterSheetRegionForce)
	const CCharacterSheet *charSheet = dynamic_cast<const CCharacterSheet*>(SheetMngr.get(CSheetId(sheet)));

	if (!charSheet) return 0;

	return charSheet->RegionForce;
}

// ***************************************************************************
sint CLuaIHMRyzom::getCharacterSheetRegionLevel(const std::string &sheet)
{
	//H_AUTO(Lua_CLuaIHM_getCharacterSheetRegionLevel)
	const CCharacterSheet *charSheet = dynamic_cast<const CCharacterSheet*>(SheetMngr.get(CSheetId(sheet)));

	if (!charSheet) return 0;

	return charSheet->RegionForce;
}


float CLuaIHMRyzom::setChar3dDBfromVPX(const std::string &branch, const std::string &people, const std::string &vpa, const std::string &vpb, const std::string &vpc)
{
	CCharacterSummary cs;
	cs.VisualPropA.fromString(vpa);
	cs.VisualPropB.fromString(vpb);
	cs.VisualPropC.fromString(vpc);
	cs.People = EGSPD::CPeople::fromString(people);
	SCharacter3DSetup::setupDBFromCharacterSummary(branch, cs);


	return cs.VisualPropC.PropertySubData.CharacterHeight;
}

void CLuaIHMRyzom::setChar3dDBfromServerDB(const std::string &branch)
{
	CCharacterSummary cs;
	SCharacter3DSetup::setupCharacterSummaryFromSERVERDB(cs);
	SCharacter3DSetup::setupDBFromCharacterSummary(branch, cs);
}

float CLuaIHMRyzom::getRefHeightScale(const std::string &people, const std::string &vpa)
{
	CCharacterSummary cs;
	cs.VisualPropA.fromString(vpa);
	cs.People = EGSPD::CPeople::fromString(people);
	float fyrosRefScale = GabaritSet.getRefHeightScale(cs.VisualPropA.PropertySubData.Sex, EGSPD::CPeople::Fyros);
	if (fyrosRefScale == 0) return 1.f;
	return GabaritSet.getRefHeightScale(cs.VisualPropA.PropertySubData.Sex, cs.People) / fyrosRefScale;
}


// ***************************************************************************
string CLuaIHMRyzom::getRegionByAlias(uint32 alias)
{
	//H_AUTO(Lua_CLuaIHM_getRegionByAlias)
	return ContinentMngr.getRegionNameByAlias(alias);
}

float CLuaIHMRyzom::getGroundZ(float x, float y)
{
	if (!UserEntity || !UserEntity->getCollisionEntity()) return 0.f;

	CVector vect = UserEntity->pos();
	vect.x = x;
	vect.y = y;

	UserEntity->getCollisionEntity()->snapToGround(vect);

	return vect.z;
}

void setMouseCursor(const std::string &texture)
{
	if (texture.empty())
		CTool::setMouseCursor("curs_default.tga");
	else
		CTool::setMouseCursor(texture);
}

// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
void CLuaIHMRyzom::tell(const CLuaUCString &player, const CLuaUCString &msg)
#else
void CLuaIHMRyzom::tell(const std::string &player, const std::string &msg)
#endif
{
	//H_AUTO(Lua_CLuaIHM_tell)
	// display a /tell command in the main chat
	if (!player.empty())
	{
		if (!msg.empty())
		{
			// Parse any tokens in the message.
#ifdef RYZOM_LUA_UCSTRING
			string msg_modified = msg.Utf8;
#else
			string msg_modified = msg;
#endif

			// Parse any tokens in the text
			if (! CInterfaceManager::parseTokens(msg_modified))
			{
				return;
			}

#ifdef RYZOM_LUA_UCSTRING
			ChatMngr.tell(player.Utf8, msg_modified);
#else
			ChatMngr.tell(player, msg_modified);
#endif
		}
		else
		{
			CChatWindow *w = PeopleInterraction.ChatGroup.Window;

			if (w)
			{
				CInterfaceManager *im = CInterfaceManager::getInstance();
				w->setKeyboardFocus();
				w->enableBlink(1);
#ifdef RYZOM_LUA_UCSTRING
				w->setCommand("tell " + CEntityCL::removeTitleFromName(player.Utf8) + " ", false);
#else
				w->setCommand("tell " + CEntityCL::removeTitleFromName(player) + " ", false);
#endif
				CGroupEditBox *eb = w->getEditBox();

				if (eb != nullptr)
				{
					eb->bypassNextKey();
				}

				if (w->getContainer())
				{
					w->getContainer()->setActive(true);
					CWidgetManager::getInstance()->setTopWindow(w->getContainer());
				}
			}
		}
	}
}

// ***************************************************************************
bool CLuaIHMRyzom::isRingAccessPointInReach()
{
	//H_AUTO(Lua_CLuaIHM_isRingAccessPointInReach)
	if (!UserEntity || BotChatPageAll->RingSessions->RingAccessPointPos == CVector::Null) return false;

	const CVectorD &vect1 = BotChatPageAll->RingSessions->RingAccessPointPos;
	CVectorD vect2 = UserEntity->pos();
	double distanceSquare = pow(vect1.x - vect2.x, 2) + pow(vect1.y - vect2.y, 2);
	return distanceSquare <= MaxTalkingDistSquare;
}

// ***************************************************************************
void CLuaIHMRyzom::updateTooltipCoords()
{
	CWidgetManager::getInstance()->updateTooltipCoords();
}


// ***************************************************************************
// WARNING PROBABLY DON'T WORKS
bool CLuaIHMRyzom::isCtrlKeyDown()
{
	//H_AUTO(Lua_CLuaIHM_isCtrlKeyDown)
	bool ctrlDown = Driver->AsyncListener.isKeyDown(KeyLCONTROL) ||
					Driver->AsyncListener.isKeyDown(KeyRCONTROL);

	if (ctrlDown) nlwarning("ctrl down");
	else nlwarning("ctrl up");

	return ctrlDown;
}


// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
std::string CLuaIHMRyzom::encodeURLUnicodeParam(const CLuaUCString &text)
{
	//H_AUTO(Lua_CLuaIHM_encodeURLUnicodeParam)
	return convertToHTML(text.Utf8);
}
#else
std::string CLuaIHMRyzom::encodeURLUnicodeParam(const std::string &text)
{
	//H_AUTO(Lua_CLuaIHM_encodeURLUnicodeParam)
	return convertToHTML(text);
}
#endif

// ***************************************************************************
std::string CLuaIHMRyzom::encodeURLParam(const string &text)
{
	//H_AUTO(Lua_CLuaIHM_encodeURLUnicodeParam)
	return convertToHTML(text);
}


// ***************************************************************************
std::string CLuaIHMRyzom::encodeToHexa(const string &text)
{
	return toHexa(text);
}



// ***************************************************************************
std::string CLuaIHMRyzom::decodeFromHexa(const string &text)
{
	string hexa;
	fromHexa(text, hexa);
	return hexa;
}


// ***************************************************************************
sint32 CLuaIHMRyzom::getPlayerLevel()
{
	if (!UserEntity) return -1;

	CSkillManager *pSM = CSkillManager::getInstance();
	uint32 maxskill = pSM->getBestSkillValue(SKILLS::SC);
	maxskill = std::max(maxskill, pSM->getBestSkillValue(SKILLS::SF));
	maxskill = std::max(maxskill, pSM->getBestSkillValue(SKILLS::SH));
	maxskill = std::max(maxskill, pSM->getBestSkillValue(SKILLS::SM));
	return sint32(maxskill);
}

// ***************************************************************************
std::string CLuaIHMRyzom::getPlayerVpaHex()
{
	uint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E0:P" + toString("%d", CLFECOMMON::PROPERTY_VPA))->getValue64();
	return NLMISC::toString("%" NL_I64 "X", prop);
}

// ***************************************************************************
std::string CLuaIHMRyzom::getPlayerVpbHex()
{
	uint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E0:P" + toString("%d", CLFECOMMON::PROPERTY_VPB))->getValue64();
	return NLMISC::toString("%" NL_I64 "X", prop);
}

// ***************************************************************************
std::string CLuaIHMRyzom::getPlayerVpcHex()
{
	uint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E0:P" + toString("%d", CLFECOMMON::PROPERTY_VPC))->getValue64();
	return NLMISC::toString("%" NL_I64 "X", prop);
}

// ***************************************************************************
uint64 CLuaIHMRyzom::getPlayerVpa()
{
	uint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E0:P" + toString("%d", CLFECOMMON::PROPERTY_VPA))->getValue64();
	return prop;
}

// ***************************************************************************
uint64 CLuaIHMRyzom::getPlayerVpb()
{
	uint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E0:P" + toString("%d", CLFECOMMON::PROPERTY_VPB))->getValue64();
	return prop;
}

// ***************************************************************************
uint64 CLuaIHMRyzom::getPlayerVpc()
{
	uint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E0:P" + toString("%d", CLFECOMMON::PROPERTY_VPC))->getValue64();
	return prop;
}


// ***************************************************************************
sint32 CLuaIHMRyzom::getTargetLevel()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return -1;

	if (target->isPlayer())
	{
		CInterfaceManager *pIM = CInterfaceManager::getInstance();
		CCDBNodeLeaf *pDbPlayerLevel = NLGUI::CDBManager::getInstance()->getDbProp(CWidgetManager::getInstance()->getParser()->getDefine("target_player_level"));
		return pDbPlayerLevel ? pDbPlayerLevel->getValue32() : -1;
	}
	else
	{
		CCharacterSheet *pCS = dynamic_cast<CCharacterSheet*>(SheetMngr.get(target->sheetId()));

		if (!pCS) return -1;

		// only display the consider if the target is attackable #523
		if (!pCS->Attackable) return -1;

		if (!target->properties().attackable()) return -1;

		return sint32(pCS->Level);
	}

	return -1;
}

// ***************************************************************************
#ifdef RYZOM_LUA_UCSTRING
CLuaUCString CLuaIHMRyzom::getTargetSheet()
{
	CEntityCL *target = getTargetEntity();
	if (!target) return CLuaUCString();

	return target->sheetId().toString();
}
#else
std::string CLuaIHMRyzom::getTargetSheet()
{
	CEntityCL *target = getTargetEntity();
	if (!target) return std::string();

	return target->sheetId().toString();
}
#endif

// ***************************************************************************
std::string CLuaIHMRyzom::getTargetVpaHex()
{
	CEntityCL *target = getTargetEntity();
	if (!target) return 0;

	uint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E" + toString("%d", getTargetSlotNr()) + ":P" + toString("%d", CLFECOMMON::PROPERTY_VPA))->getValue64();
	return NLMISC::toString("%" NL_I64 "X", prop);
}

// ***************************************************************************
std::string CLuaIHMRyzom::getTargetVpbHex()
{
	CEntityCL *target = getTargetEntity();
	if (!target) return 0;

	uint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E" + toString("%d", getTargetSlotNr()) + ":P" + toString("%d", CLFECOMMON::PROPERTY_VPB))->getValue64();
	return NLMISC::toString("%" NL_I64 "X", prop);
}

// ***************************************************************************
std::string CLuaIHMRyzom::getTargetVpcHex()
{
	CEntityCL *target = getTargetEntity();
	if (!target) return 0;

	uint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E" + toString("%d", getTargetSlotNr()) + ":P" + toString("%d", CLFECOMMON::PROPERTY_VPC))->getValue64();
	return NLMISC::toString("%" NL_I64 "X", prop);
}

// ***************************************************************************
void CLuaIHMRyzom::updateVpa()
{
	//uint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E0:P"+toString("%d", CLFECOMMON::PROPERTY_VPA))->getValue64();
	//UserEntity->updateVisualPropertyA(prop);
}

// ***************************************************************************
uint64 CLuaIHMRyzom::getTargetVpa()
{
	CEntityCL *target = getTargetEntity();
	if (!target) return 0;

	uint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E" + toString("%d", getTargetSlotNr()) + ":P" + toString("%d", CLFECOMMON::PROPERTY_VPA))->getValue64();
	return prop;
}

// ***************************************************************************
uint64 CLuaIHMRyzom::getTargetVpb()
{
	CEntityCL *target = getTargetEntity();
	if (!target) return 0;

	uint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E" + toString("%d", getTargetSlotNr()) + ":P" + toString("%d", CLFECOMMON::PROPERTY_VPB))->getValue64();
	return prop;
}

// ***************************************************************************
uint64 CLuaIHMRyzom::getTargetVpc()
{
	CEntityCL *target = getTargetEntity();
	if (!target) return 0;

	uint64 prop = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:Entities:E" + toString("%d", getTargetSlotNr()) + ":P" + toString("%d", CLFECOMMON::PROPERTY_VPC))->getValue64();
	return prop;
}

// ***************************************************************************
sint32 CLuaIHMRyzom::getTargetForceRegion()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return -1;

	if (target->isPlayer())
	{
		CInterfaceManager *pIM = CInterfaceManager::getInstance();
		CCDBNodeLeaf *pDbPlayerLevel = NLGUI::CDBManager::getInstance()->getDbProp(CWidgetManager::getInstance()->getParser()->getDefine("target_player_level"));

		if (!pDbPlayerLevel) return -1;

		sint nLevel = pDbPlayerLevel->getValue32();

		if (nLevel < 250)
		{
			return (sint32)((nLevel < 20) ? 1 : (nLevel / 50) + 2);
		}
		else
		{
			return 8;
		}
	}
	else
	{
		CCharacterSheet *pCS = dynamic_cast<CCharacterSheet*>(SheetMngr.get(target->sheetId()));
		return pCS ? (sint32) pCS->RegionForce : -1;
	}

	return 0;
}

// ***************************************************************************
sint32 CLuaIHMRyzom::getTargetLevelForce()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return -1;

	if (target->isPlayer())
	{
		CInterfaceManager *pIM = CInterfaceManager::getInstance();
		CCDBNodeLeaf *pDbPlayerLevel = NLGUI::CDBManager::getInstance()->getDbProp(CWidgetManager::getInstance()->getParser()->getDefine("target_player_level"));

		if (!pDbPlayerLevel) return -1;

		sint nLevel = pDbPlayerLevel->getValue32();

		if (nLevel < 250)
		{
			return (sint32)(((nLevel % 50) * 5 / 50) + 1);
		}
		else
		{
			return 6;
		}
	}
	else
	{
		uint8 nForce = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:TARGET:FORCE_RATIO")->getValue8();
		if (nForce > 11)
			return nForce;

		CCharacterSheet *pCS = dynamic_cast<CCharacterSheet*>(SheetMngr.get(target->sheetId()));
		return pCS ? (sint32) pCS->ForceLevel : -1;
	}

	return 0;
}

// ***************************************************************************
bool CLuaIHMRyzom::isTargetNPC()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return false;

	return target->isNPC();
}

// ***************************************************************************
bool CLuaIHMRyzom::isTargetPlayer()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return false;

	return target->isPlayer();
}


// ***************************************************************************
bool CLuaIHMRyzom::isTargetUser()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return false;

	return target->isUser();
}

// ***************************************************************************
bool CLuaIHMRyzom::isPlayerInPVPMode()
{
	if (!UserEntity) return false;

	return (UserEntity->getPvpMode() & PVP_MODE::PvpFaction || UserEntity->getPvpMode() & PVP_MODE::PvpFactionFlagged || UserEntity->getPvpMode() & PVP_MODE::PvpZoneFaction)  != 0;
}

// ***************************************************************************
bool CLuaIHMRyzom::isTargetInPVPMode()
{
	CEntityCL *target = getTargetEntity();

	if (!target) return false;

	return (target->getPvpMode() & PVP_MODE::PvpFaction || target->getPvpMode() & PVP_MODE::PvpFactionFlagged || target->getPvpMode() & PVP_MODE::PvpZoneFaction)  != 0;
}

// ***************************************************************************
int CLuaIHMRyzom::removeLandMarks(CLuaState &ls)
{
	CGroupMap *pMap = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId("ui:interface:map:content:map_content:actual_map"));
	if (pMap != NULL)
		pMap->removeUserLandMarks();
	return 0;
}

// ***************************************************************************
// addLandMark(3000, -2500, "Hello Atys!", "ico_over_homin.tga","","","","", "", "", "FFFF", "")
int CLuaIHMRyzom::addLandMark(CLuaState &ls)
{
	const char* funcName = "addLandMark";
	CLuaIHM::checkArgMin(ls, funcName, 4);
	CLuaIHM::checkArgMax(ls, funcName, 12);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER); // x
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER); // y
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TSTRING); // title
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TSTRING); // texture
	CLuaIHM::checkArgType(ls, funcName, 5, LUA_TSTRING); // left click action
	CLuaIHM::checkArgType(ls, funcName, 6, LUA_TSTRING); // left click param
	CLuaIHM::checkArgType(ls, funcName, 7, LUA_TSTRING); // right click action
	CLuaIHM::checkArgType(ls, funcName, 8, LUA_TSTRING); // right click params
	CLuaIHM::checkArgType(ls, funcName, 9, LUA_TSTRING); // over click action
	CLuaIHM::checkArgType(ls, funcName, 10, LUA_TSTRING); // over click params
	// 11 : Color
	// 12 : Map name

	CArkPoint point;
	point.x = (sint32)(ls.toNumber(1)*1000.f);
	point.y = (sint32)(ls.toNumber(2)*1000.f);
	point.Title = ls.toString(3);
	point.Texture = ls.toString(4);
	point.LeftClickAction = ls.toString(5);
	point.LeftClickParam = ls.toString(6);
	point.RightClickAction = ls.toString(7);
	point.RightClickParam = ls.toString(8);
	point.OverClickAction = ls.toString(9);
	point.OverClickParam = ls.toString(10);

	point.Color = CRGBA(255,255,255,255);
	bool center = false;
	string mapid = "ui:interface:map:content:map_content:actual_map";
	if (ls.getTop() >= 11)
		CLuaIHM::pop(ls, point.Color);

	if (ls.getTop() >= 12)
	{
		CLuaIHM::checkArgType(ls, funcName, 12, LUA_TSTRING);
		mapid = ls.toString(12);
	}

	CGroupMap *pMap = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId(mapid));
	if (pMap != NULL)
		pMap->addArkPoint(point);

	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::centerMap(CLuaState &ls)
{
	const char* funcName = "centerMap";
	CLuaIHM::checkArgMin(ls, funcName, 2);
	CLuaIHM::checkArgMax(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER); // x
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER); // y

	CVector2f point;
	point.x = (sint32)(ls.toNumber(1));
	point.y = (sint32)(ls.toNumber(2));

	string mapid = "ui:interface:map:content:map_content:actual_map";
	if (ls.getTop() >= 3)
	{
		CLuaIHM::checkArgType(ls, funcName, 3, LUA_TSTRING);
		mapid = ls.toString(3);
	}

	CGroupMap *pMap = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId(mapid));
	if (pMap != NULL)
		pMap->centerOnWorldPos(point);
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::delArkPoints(CLuaState &ls)
{
	const char* funcName = "delArkPoints";
	string mapid = "ui:interface:map:content:map_content:actual_map";

	if (ls.getTop() >= 1)
	{
		CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
		mapid = ls.toString(1);
	}

	CGroupMap *pMap = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId(mapid));
	if (pMap != NULL)
		pMap->delArkPoints();
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::addRespawnPoint(CLuaState &ls)
{
	const char* funcName = "addRespawnPoint";
	CLuaIHM::checkArgMin(ls, funcName, 2);
	float x = (float) ls.toNumber(1);
	float y = (float) ls.toNumber(2);
	CVector2f pos(x, y);

	CGroupMap *pMap = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId("ui:interface:map:content:map_content:actual_map"));
	if (pMap != NULL)
		pMap->addUserRespawnPoint(pos);
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::updateUserLandMarks(CLuaState &ls)
{
	CGroupMap *pMap = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId("ui:interface:map:content:map_content:actual_map"));
	if (pMap != NULL)
		pMap->updateUserLandMarks();
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::setArkPowoOptions(CLuaState &ls)
{
	const char* funcName = "setArkPowoOptions";
	CLuaIHM::checkArgMin(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CGroupMap *pMap = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId("ui:interface:map:content:map_content:actual_map"));
	if (pMap != NULL) {
		pMap->setArkPowoMode(ls.toString(1));
		pMap->setArkPowoMapMenu(ls.toString(2));
	}
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::getActualMapZoom(CLuaState &ls)
{
	const char* funcName = "getActualMapZoom";
	string mapid = "ui:interface:map:content:map_content:actual_map";

	if (ls.getTop() >= 1)
	{
		CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
		mapid = ls.toString(1);
	}

	CGroupMap *gm = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId(mapid));
	if (gm != NULL)
		ls.push(gm->getScale());
	else
		ls.push(0);
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::setActualMapZoom(CLuaState &ls)
{

	const char* funcName = "setActualMapZoom";
	CLuaIHM::checkArgMin(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	string mapid = "ui:interface:map:content:map_content:actual_map";

	if (ls.getTop() >= 2)
	{
		CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
		mapid = ls.toString(2);
	}

	CInterfaceManager *im = CInterfaceManager::getInstance();
	CGroupMap *gm = dynamic_cast<CGroupMap*>(CWidgetManager::getInstance()->getElementFromId(mapid));
	if (gm != NULL)
	{
		CVector2f center;
		gm->windowToMap(center, gm->getWReal() / 2, gm->getHReal() / 2);
		gm->setScale(ls.toNumber(1), center);
	}
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::readUserChannels(CLuaState &ls)
{
	const std::string filename = CInterfaceManager::getInstance()->getSaveFileName("channels", "xml");
	try
	{
		CIFile fd;
		if (fd.open(CPath::lookup(filename)))
		{
			CIXml stream;
			stream.init(fd);

			xmlKeepBlanksDefault(0);
			xmlNodePtr root = stream.getRootNode();

			if (!root) return 0;

			CXMLAutoPtr prop;

			ls.newTable();
			CLuaObject output(ls);

			std::vector< string > tags;

			// allowed tags
			tags.push_back("id");
			tags.push_back("name");
			tags.push_back("rgba");
			tags.push_back("passwd");

			xmlNodePtr node = root->children;
			uint nb = 0;
			while (node)
			{
				ls.newTable();
				CLuaObject nodeTable(ls);

				for (uint i = 0; i < tags.size(); i++)
				{
					prop = xmlGetProp(node, (xmlChar*)tags[i].c_str());
					if (!prop) return 0;

					nodeTable.setValue(tags[i].c_str(), (const char *)prop);
				}
				output.setValue(toString("%i", nb).c_str(), nodeTable);
				node = node->next;
				nb++;
			}
			output.push();
			// no exception
			fd.close();
		}
		nlinfo("parse %s", filename.c_str());
	}
	catch (const Exception &e)
	{
		nlwarning("Error while parsing xml file %s : %s", filename.c_str(), e.what());
		return 0;
	}
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::saveUserChannels(CLuaState &ls)
{
	const char *funcName = "saveUserChannels";

	CLuaIHM::check(ls, ls.getTop()==1 || ls.getTop()==2, funcName);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TTABLE);

	bool verbose = false;
	if (ls.getTop() > 1)
	{
		CLuaIHM::checkArgType(ls, funcName, 2, LUA_TBOOLEAN);
		verbose = ls.toBoolean(2);
		ls.pop();
	}
	CLuaObject params;
	params.pop(ls);

	const std::string filename = CInterfaceManager::getInstance()->getSaveFileName("channels", "xml");
	try
	{
		COFile fd;
		if (fd.open(filename, false, false, true))
		{
			COXml stream;
			stream.init(&fd);

			xmlDocPtr doc = stream.getDocument();
			xmlNodePtr node = xmlNewDocNode(doc, NULL, (const xmlChar*)"interface_config", NULL);
			xmlDocSetRootElement(doc, node);

			std::string key, value;
			ENUM_LUA_TABLE(params, it)
			{
				if (it.nextKey().type() == LUA_TSTRING)
				{
					xmlNodePtr newNode = xmlNewChild(node, NULL, (const xmlChar*)"channels", NULL);

					if (it.nextValue().type() == LUA_TTABLE)
					{
						xmlSetProp(newNode, (const xmlChar*)"id", (const xmlChar*)it.nextKey().toString().c_str());

						ENUM_LUA_TABLE(it.nextValue(), itt)
						{
							if (!itt.nextKey().isString())
								continue;
							if (!itt.nextValue().isString())
								continue;

							key = itt.nextKey().toString();
							value = itt.nextValue().toString();

							xmlSetProp(newNode, (const xmlChar*)key.c_str(), (const xmlChar*)value.c_str());
						}
					}
				}
			}
			stream.flush();
			fd.close();
		}
		nlinfo("save %s", filename.c_str());
		if (verbose)
			CInterfaceManager::getInstance()->displaySystemInfo("Save " + filename);
	}
	catch (const Exception &e)
	{
		nlwarning("Error while writing the file %s : %s", filename.c_str(), e.what());
		return 0;
	}
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::getMaxDynChan(CLuaState &ls)
{
	ls.push((sint32)CChatGroup::MaxDynChanPerPlayer);
	return 1;
}

// ***************************************************************************
std::string	CLuaIHMRyzom::createGotoFileButtonTag(const char *fileName, uint line)
{
	//H_AUTO(Lua_CLuaIHM_createGotoFileButtonTag)
	if (ClientCfg.LuaDebugInfoGotoButtonEnabled)
	{
		// TODO nico : put this in the interface
		// add a command button to jump to the wanted file
		return toString("/$$%s|%s|lua|%s('%s',   %d)$$/",
						ClientCfg.LuaDebugInfoGotoButtonTemplate.c_str(),
						ClientCfg.LuaDebugInfoGotoButtonCaption.c_str(),
						ClientCfg.LuaDebugInfoGotoButtonFunction.c_str(),
						fileName,
						line
					   );
	}

	return "";
}

// ***************************************************************************
void CLuaIHMRyzom::setDbRGBA(const std::string &dbProp, const NLMISC::CRGBA &color)
{
	//H_AUTO(Lua_CLuaIHM_setDbRGBA)
	static const std::string dbServer = "SERVER:";
	static const std::string dbLocal = "LOCAL:";
	static const std::string dbLocalR2 = "LOCAL:R2";

	// do not allow write on SERVER: or LOCAL:
	if ((dbProp.compare(0, dbServer.size(), dbServer) == 0) || (dbProp.compare(0, dbLocal.size(), dbLocal) == 0))
	{
		if (dbProp.compare(0, dbLocalR2.size(), dbLocalR2) != 0)
		{
			nlstop;
			throw ELuaIHMException("setDbRGBA(): You are not allowed to write on 'SERVER:...' or 'LOCAL:...' database");
		}
	}
	// write to the db
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp, true);
	if (node)
		node->setValue64(color.R+(color.G<<8)+(color.B<<16)+(color.A<<24));
	return;
}

// ***************************************************************************
std::string CLuaIHMRyzom::getDbRGBA(const std::string &dbProp)
{
	//H_AUTO(Lua_CLuaIHM_getDbRGBA)
	CCDBNodeLeaf *node = NLGUI::CDBManager::getInstance()->getDbProp(dbProp, false);
	if (node)
	{
		CRGBA color = CRGBA::White;
		sint64 rgba = (sint64)node->getValue64();

		color.R = (sint8)(rgba & 0xff);
		color.G = (sint8)((rgba >> 8) & 0xff);
		color.B = (sint8)((rgba >> 16) & 0xff);
		color.A = (sint8)((rgba >> 24) & 0xff);

		return toString("%i %i %i %i", color.R, color.G, color.B, color.A);
	}
	return "";
}

// ***************************************************************************
int CLuaIHMRyzom::displayChatMessage(CLuaState &ls)
{
	//H_AUTO(Lua_CLuaIHM_displayChatMessage)
	const char *funcName = "displayChatMessage";
	CLuaIHM::checkArgMin(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);

	CInterfaceProperty prop;
	CChatStdInput &ci = PeopleInterraction.ChatInput;

	std::string msg = ls.toString(1);
	const std::string dbPath = "UI:SAVE:CHAT:COLORS";

	if (ls.type(2) == LUA_TSTRING)
	{
		std::string input = toLowerAscii(ls.toString(2));
		if (input == "around")
		{
			prop.readRGBA(std::string(dbPath + ":SAY").c_str(), " ");
			ci.AroundMe.displayMessage(msg, prop.getRGBA());
		}
		else if (input == "region")
		{
			prop.readRGBA(std::string(dbPath + ":REGION").c_str(), " ");
			ci.Region.displayMessage(msg, prop.getRGBA());
		}
		else if (input == "universe")
		{
			prop.readRGBA(std::string(dbPath + ":UNIVERSE_NEW").c_str(), " ");
			ci.Universe.displayMessage(msg, prop.getRGBA());
		}
		else if (input == "guild")
		{
			prop.readRGBA(std::string(dbPath + ":CLADE").c_str(), " ");
			ci.Guild.displayMessage(msg, prop.getRGBA());
		}
		else if (input == "team")
		{
			prop.readRGBA(std::string(dbPath + ":GROUP").c_str(), " ");
			ci.Team.displayMessage(msg, prop.getRGBA());
		}
	}
	if (ls.type(2) == LUA_TNUMBER)
	{
		sint64 id = ls.toInteger(2);
		prop.readRGBA(toString("%s:DYN:%i", dbPath.c_str(), id).c_str(), " ");
		if (id >= 0 && id < CChatGroup::MaxDynChanPerPlayer)
			ci.DynamicChat[id].displayMessage(msg, prop.getRGBA());
	}
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::scrollElement(CLuaState &ls)
{
	const char *funcName = "scrollElement";

	// scrollElement(object, vertical, direction, offset_multiplier)

	CLuaIHM::checkArgMin(ls, funcName, 3);
	CLuaIHM::check(ls, ls.getTop() > 2, funcName);

	CLuaIHM::check(ls, CLuaIHM::isUIOnStack(ls, 1), toString("%s requires a UI object in param 1", funcName));
	CLuaIHM::check(ls, ls.type(2)==LUA_TBOOLEAN, toString("%s requires a boolean in param 2", funcName));
	CLuaIHM::check(ls, ls.isInteger(3), toString("%s requires a number in param 3", funcName));

	if (ls.getTop() > 3)
		CLuaIHM::check(ls, ls.isInteger(4), toString("%s requires a number in param 4", funcName));

	CInterfaceElement *pIE = CLuaIHM::getUIOnStack(ls, 1);
	if (pIE)
	{
		// must be a scroll element
		CCtrlScroll *pCS = dynamic_cast<CCtrlScroll*>(pIE);
		if (pCS)
		{
			sint32 direction = 0;
			sint32 multiplier = 16;

			direction = (ls.toInteger(3) > 0) ? 1 : -1;
			if (ls.getTop() > 3)
				multiplier = (ls.toInteger(4) > 0) ? ls.toInteger(4) : 1;

			const bool vertical = ls.toBoolean(2);
			if (vertical)
				pCS->moveTrackY(-(direction * multiplier));
			else
				pCS->moveTrackX(-(direction * multiplier));

			return 0;
		}
	}
	ls.pushNil();
	return 1;
}

// ---------------------------------------------------------------------------
// loadTextures(basePath [, uploadDXTC])  OR  loadTextures(textPath, uvPath [, uploadDXTC])
//
// Lua usage examples:
//
//   -- 1) Base path only, without extension; loads "<base>.tga" + "<base>.txt"
//   loadTextures("my_sheet", true)
//
//   -- 2) Explicit file names
//   loadTextures("my_sheet.tga", "my_sheet.txt", false)
//
// Returns: true on success
int CLuaIHMRyzom::loadTextures(CLuaState &ls)
{
	CLuaStackChecker lsc(&ls, 1);
	const char *funcName = "loadTextures";

	int top = ls.getTop();
	// Expect between 1 and 3 arguments
	CLuaIHM::check(ls, top >= 1 && top <= 3, toString("%s requires at leat 1 or maximum 3 arguments", funcName));

	bool uploadDXTC = false;
	std::string textFileName;
	std::string uvFileName;

	// If the last argument is a boolean, treat it as the uploadDXTC flag
	if (top >= 2 && ls.isBoolean(top))
	{
		uploadDXTC = ls.toBoolean(top);
		top -= 1; // remaining arguments are the string paths
	}

	if (top == 1)
	{
		// Single string: basePath → base.tga + base.txt
		CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
		std::string base = ls.toString(1);
		textFileName = base + ".tga";
		uvFileName = base + ".txt";
	}
	else if (top == 2)
	{
		// Two strings: textPath, uvPath
		CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
		CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
		textFileName = ls.toString(1);
		uvFileName = ls.toString(2);
	}
	else
	{
		// Anything else is invalid
		CLuaIHM::check(ls, false, "Invalid arguments");
	}

	// Delegate to the C++ interface manager
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	pIM->loadTextures(textFileName, uvFileName, uploadDXTC);

	// Push true to Lua stack to indicate success
	ls.push(true);
	return 1;
}

// ***************************************************************************
// World builder windows. Calls that list or change anything ask CWorldBuilder::allows for their action again.

// worldBuilderAllows(action): action is a name of CWorldBuilder::TBuilderAction, such as "EditScene"
int CLuaIHMRyzom::worldBuilderAllows(CLuaState &ls)
{
	const char *funcName = "worldBuilderAllows";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CWorldBuilder::TBuilderAction action;
	if (!CWorldBuilder::actionFromName(ls.toString(1), action))
		throw ELuaIHMException("%s: unknown action '%s'", funcName, ls.toString(1));
	ls.push(CWorldBuilder::allows(action));
	return 1;
}

// canEditWorldBuilder(): the rights to edit and no state that holds editing, such as a save waiting for Ark
int CLuaIHMRyzom::canEditWorldBuilder(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "canEditWorldBuilder", 0);
	ls.push(CWorldBuilder::canChange());
	return 1;
}

// getWorldBuilderEditGroup(): the only group a player places, duplicates and restores into, "" while there is none;
// nil for Ark's staff and the team outside an Ark scene, who keep every group in edit
int CLuaIHMRyzom::getWorldBuilderEditGroup(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getWorldBuilderEditGroup", 0);
	if (!WorldBuilder.isPlayer())
		return 0;
	ls.push(WorldBuilder.getEditGroupName());
	return 1;
}

// ***************************************************************************
static void pushVector(CLuaObject &table, const char *key, const CVector &v)
{
	CLuaState &ls = *table.getLuaState();
	ls.newTable();
	CLuaObject vector(ls);
	vector.setValue("x", (double)v.x);
	vector.setValue("y", (double)v.y);
	vector.setValue("z", (double)v.z);
	table.setValue(key, vector);
}

// ***************************************************************************
static const char *worldBuilderTypeName(CWorldBuilder::TObjectType type)
{
	return type == CWorldBuilder::SceneShape ? "scene" : (type == CWorldBuilder::Pivot ? "pivot" : "decor");
}

static CWorldBuilder::TObjectType worldBuilderType(const char *funcName, const std::string &name)
{
	if (name == "decor")
		return CWorldBuilder::Decor;
	if (name == "pivot")
		return CWorldBuilder::Pivot;
	if (name != "scene")
		throw ELuaIHMException("%s(): unknown object type '%s'", funcName, name.c_str());
	return CWorldBuilder::SceneShape;
}

// ***************************************************************************
// getWorldBuilderObjects(selectionOnly[, members]): array of {type, continent, group, place, index, shape, pos, rot, scale, removed, hidden,
// group_hidden, shape_id, builder_group, missing, color}; members: the objects of a selected builder group in place of its
// pivot
// rot is in degrees, Euler ZXY like rotateShape; the group of a "pivot" is the name of its builder group, missing the number
// of its members that are gone (CWorldBuilder::countGoneMembers) and color the number of its color
int CLuaIHMRyzom::getWorldBuilderObjects(CLuaState &ls)
{
	const char *funcName = "getWorldBuilderObjects";
	CLuaIHM::checkArgMin(ls, funcName, 1);
	CLuaIHM::checkArgMax(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TBOOLEAN);

	std::vector<CWorldBuilder::CObjectInfo> objects;
	if (WorldBuilder.isActive())
	{
		if (ls.toBoolean(1))
			WorldBuilder.getSelection(objects, ls.getTop() == 2 && ls.toBoolean(2));
		else
			WorldBuilder.getObjects(objects);
	}

	const std::string continent = ContinentMngr.getCurrentContinentSelectName();
	ls.newTable();
	for (uint i = 0; i < objects.size(); ++i)
	{
		const CWorldBuilder::CObjectInfo &info = objects[i];
		ls.push((double)(i + 1));
		ls.newTable();
		CLuaObject object(ls);
		object.setValue("type", worldBuilderTypeName(info.Id.Type));
		object.setValue("continent", continent);
		object.setValue("group", info.Id.Group);
		pushVector(object, "place", info.Id.Place);
		object.setValue("index", info.Id.Index);
		object.setValue("shape", info.Shape);
		pushVector(object, "pos", info.Transform.Pos);
		pushVector(object, "rot", CWorldBuilder::toEulerZXY(info.Transform.Rot) * (float)(180.0 / Pi));
		pushVector(object, "scale", info.Transform.Scale);
		object.setValue("removed", info.Removed);
		object.setValue("hidden", WorldBuilder.isObjectHidden(info.Id));
		object.setValue("group_hidden", WorldBuilder.isGroupHidden(info.Id.Type, info.Id.Group));
		object.setValue("shape_id", WorldBuilder.getShapeIdx(info.Id));
		object.setValue("builder_group", info.BuilderGroup);
		object.setValue("missing", info.Missing);
		object.setValue("color", info.Color);
		object.setValue("recent", info.Recent);
		object.push();
		ls.setTable(-3);
	}
	return 1;
}

// ***************************************************************************
// the object given as (type, group, x, y, z, index, ...): x, y, z is the place of a decor .ig
static CWorldBuilder::CObjectId getWorldBuilderObjectId(CLuaState &ls, const char *funcName)
{
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 5, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 6, LUA_TNUMBER);
	CVector place((float)ls.toNumber(3), (float)ls.toNumber(4), (float)ls.toNumber(5));
	return CWorldBuilder::CObjectId(worldBuilderType(funcName, ls.toString(1)), ls.toString(2), place, (uint32)ls.toInteger(6));
}

// ***************************************************************************
// selectWorldBuilderObject(type, group, x, y, z, index, add)
int CLuaIHMRyzom::selectWorldBuilderObject(CLuaState &ls)
{
	const char *funcName = "selectWorldBuilderObject";
	CLuaIHM::checkArgCount(ls, funcName, 7);
	CWorldBuilder::CObjectId id = getWorldBuilderObjectId(ls, funcName);
	CLuaIHM::checkArgType(ls, funcName, 7, LUA_TBOOLEAN);
	if (!WorldBuilder.isActive())
		return 0;

	WorldBuilder.select(id, ls.toBoolean(7));
	return 0;
}

// ***************************************************************************
// selectWorldBuilderMenuObject(type, group, x, y, z, index): the object the context menu opens for, selected unless it is
// already. Returns false when it cannot be.
int CLuaIHMRyzom::selectWorldBuilderMenuObject(CLuaState &ls)
{
	const char *funcName = "selectWorldBuilderMenuObject";
	CLuaIHM::checkArgCount(ls, funcName, 6);
	CWorldBuilder::CObjectId id = getWorldBuilderObjectId(ls, funcName);
	ls.push(WorldBuilder.isActive() && WorldBuilder.selectMenuObject(id));
	return 1;
}

// ***************************************************************************
// viewWorldBuilderShape(shape_id): the box and the values of a shape of a group only shown, in place of a selection
int CLuaIHMRyzom::viewWorldBuilderShape(CLuaState &ls)
{
	const char *funcName = "viewWorldBuilderShape";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	if (WorldBuilder.isActive())
		WorldBuilder.viewShape((uint32)ls.toInteger(1));
	return 0;
}

// getWorldBuilderViewedShape(): the shape_id of that shape, -1 without one
int CLuaIHMRyzom::getWorldBuilderViewedShape(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getWorldBuilderViewedShape", 0);
	ls.push(WorldBuilder.getViewedShape());
	return 1;
}

// The value was typed for the selection the panel showed; a read that changes it shows the new one instead.
static bool canChangeShownSelection()
{
	return WorldBuilder.isActive() && !WorldBuilder.readSceneBeforeAction() && CWorldBuilder::canChange();
}

// ***************************************************************************
// resetWorldBuilderObject(type, group, x, y, z, index, part): part is "pos", "rot", "scale", "col_pos", "col_size",
// "col_rot" or "all"
int CLuaIHMRyzom::resetWorldBuilderObject(CLuaState &ls)
{
	const char *funcName = "resetWorldBuilderObject";
	CLuaIHM::checkArgCount(ls, funcName, 7);
	CWorldBuilder::CObjectId id = getWorldBuilderObjectId(ls, funcName);
	CLuaIHM::checkArgType(ls, funcName, 7, LUA_TSTRING);
	if (!canChangeShownSelection())
		return 0;

	WorldBuilder.resetObject(id, ls.toString(7));
	return 0;
}

// ***************************************************************************
// setWorldBuilderSnap(snap, moveStep, rotateStep, surface, alignToNormal, objectSnap, vertexSnap)
int CLuaIHMRyzom::setWorldBuilderSnap(CLuaState &ls)
{
	const char *funcName = "setWorldBuilderSnap";
	CLuaIHM::checkArgCount(ls, funcName, 7);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TBOOLEAN);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TBOOLEAN);
	CLuaIHM::checkArgType(ls, funcName, 5, LUA_TBOOLEAN);
	CLuaIHM::checkArgType(ls, funcName, 6, LUA_TBOOLEAN);
	CLuaIHM::checkArgType(ls, funcName, 7, LUA_TBOOLEAN);
	if (!WorldBuilder.isActive())
		return 0;

	WorldBuilder.setSnap(ls.toBoolean(1), (float)ls.toNumber(2), (float)ls.toNumber(3));
	WorldBuilder.setSurfaceSnap(ls.toBoolean(4), ls.toBoolean(5));
	WorldBuilder.setObjectSnap(ls.toBoolean(6), ls.toBoolean(7));
	return 0;
}

// ***************************************************************************
// a scene group and a decor .ig of the same name are two layers
// setWorldBuilderGroupVisible(type, group, visible): type "scene" or "decor"
int CLuaIHMRyzom::setWorldBuilderGroupVisible(CLuaState &ls)
{
	const char *funcName = "setWorldBuilderGroupVisible";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TBOOLEAN);
	CWorldBuilder::TObjectType type = worldBuilderType(funcName, ls.toString(1));
	// a builder group has no layer
	if (type == CWorldBuilder::Pivot)
		throw ELuaIHMException("%s(): type 'scene' or 'decor' expected", funcName);
	if (WorldBuilder.isActive() && CWorldBuilder::allows(type == CWorldBuilder::Decor ? CWorldBuilder::EditDecor : CWorldBuilder::EditScene))
		WorldBuilder.setGroupVisible(type, ls.toString(2), ls.toBoolean(3));
	return 0;
}

// ***************************************************************************
// setWorldBuilderObjectVisible(type, group, x, y, z, index, visible): the object as selectWorldBuilderObject takes it
int CLuaIHMRyzom::setWorldBuilderObjectVisible(CLuaState &ls)
{
	const char *funcName = "setWorldBuilderObjectVisible";
	CLuaIHM::checkArgCount(ls, funcName, 7);
	CWorldBuilder::CObjectId id = getWorldBuilderObjectId(ls, funcName);
	CLuaIHM::checkArgType(ls, funcName, 7, LUA_TBOOLEAN);
	if (!WorldBuilder.isActive() || !CWorldBuilder::allowsEdit(id))
		return 0;

	WorldBuilder.setObjectVisible(id, ls.toBoolean(7));
	return 0;
}

// ***************************************************************************
// worldBuilderAddedShapes({shape_id, ...}[, {[shape_id] = source_id, ...}]): shapes the builder windows just created, one undo step;
// source_id: the shape each is a copy of
int CLuaIHMRyzom::worldBuilderAddedShapes(CLuaState &ls)
{
	const char *funcName = "worldBuilderAddedShapes";
	CLuaIHM::checkArgMin(ls, funcName, 1);
	CLuaIHM::checkArgMax(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TTABLE);
	if (!CWorldBuilder::canChange() || !WorldBuilder.isActive())
		return 0;

	std::map<uint32, uint32> sources;
	if (ls.getTop() == 2)
	{
		CLuaIHM::checkArgType(ls, funcName, 2, LUA_TTABLE);
		CLuaObject copies;
		copies.pop(ls);
		ENUM_LUA_TABLE(copies, it)
		{
			if (it.nextKey().isNumber() && it.nextValue().isNumber())
				sources[(uint32)it.nextKey().toInteger()] = (uint32)it.nextValue().toInteger();
		}
	}
	CLuaObject ids;
	ids.pop(ls);
	std::vector<uint32> shapeIdx;
	ENUM_LUA_TABLE(ids, it)
	{
		if (it.nextValue().isNumber())
			shapeIdx.push_back((uint32)it.nextValue().toInteger());
	}
	WorldBuilder.addedShapes(shapeIdx, sources);
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::getWorldBuilderPlacePos(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getWorldBuilderPlacePos", 0);
	CVector pos;
	if (!CWorldBuilder::allows(CWorldBuilder::PlaceFromPalette) || !WorldBuilder.getPointerPlacePos(pos))
		return 0;
	ls.push(pos.x);
	ls.push(pos.y);
	ls.push(pos.z);
	return 3;
}

// ***************************************************************************
// getWorldBuilderTransform(): position, rotation (Euler ZXY in degrees) and scale of the last selected object that is
// loaded, then the size of the selection against the one it was made with and the number of that start, and the scale the
// object's file gives it; nothing without one
int CLuaIHMRyzom::getWorldBuilderTransform(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getWorldBuilderTransform", 0);
	CWorldBuilder::CTransform t;
	CVector ownScale;
	if (!CWorldBuilder::canEdit() || !WorldBuilder.getSelectionTransform(t, ownScale))
		return 0;
	const CVector parts[3] = { t.Pos, CWorldBuilder::toEulerZXY(t.Rot) * (float)(180.0 / Pi), t.Scale };
	for (uint p = 0; p < 3; ++p)
	{
		ls.push(parts[p].x);
		ls.push(parts[p].y);
		ls.push(parts[p].z);
	}
	ls.push(WorldBuilder.getSelectionSize());
	ls.push(WorldBuilder.getSizeSelection());
	ls.push(ownScale.x);
	ls.push(ownScale.y);
	ls.push(ownScale.z);
	return 14;
}

// ***************************************************************************
// setWorldBuilderTransform(part, x, y, z, relativeX, relativeY, relativeZ): part is "pos", "rot" (Euler ZXY in degrees)
// or "scale", for every selected object; a relative axis moves each object by its value
int CLuaIHMRyzom::setWorldBuilderTransform(CLuaState &ls)
{
	const char *funcName = "setWorldBuilderTransform";
	CLuaIHM::checkArgCount(ls, funcName, 7);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	bool relative[3];
	for (uint a = 0; a < 3; ++a)
	{
		CLuaIHM::checkArgType(ls, funcName, 2 + a, LUA_TNUMBER);
		CLuaIHM::checkArgType(ls, funcName, 5 + a, LUA_TBOOLEAN);
		relative[a] = ls.toBoolean(5 + a);
	}
	if (!canChangeShownSelection())
		return 0;
	WorldBuilder.setSelectionTransform(ls.toString(1), CVector((float)ls.toNumber(2), (float)ls.toNumber(3), (float)ls.toNumber(4)), relative);
	return 0;
}

// ***************************************************************************
// changeWorldBuilderSelection(part, x, y, z): the whole selection as one, about the gizmo: "pos" and "rot" (Euler ZXY in
// degrees) by the values, "scale" to x percent of the size it was selected with; "col_pos", "col_rot" (z) and "col_size"
// (percent, an axis of 0 stays) the same for its collision boxes
int CLuaIHMRyzom::changeWorldBuilderSelection(CLuaState &ls)
{
	const char *funcName = "changeWorldBuilderSelection";
	CLuaIHM::checkArgCount(ls, funcName, 4);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TNUMBER);
	if (!canChangeShownSelection())
		return 0;
	const std::string part = ls.toString(1);
	const CVector value((float)ls.toNumber(2), (float)ls.toNumber(3), (float)ls.toNumber(4));
	if (part.compare(0, 4, "col_") == 0)
		WorldBuilder.changeSelectionCollision(part, value);
	else
		WorldBuilder.changeSelection(part, value);
	return 0;
}

// ***************************************************************************
// getWorldBuilderCollision(): offset from the shape, size, heading in degrees and whether it is off, of the last
// selected collision that is on, how many the selection has and how many are off, and each axis of their size against that
// they were selected with; nothing when it has none
int CLuaIHMRyzom::getWorldBuilderCollision(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getWorldBuilderCollision", 0);
	CWorldBuilder::CCollision collision;
	uint boxes, off;
	if (!CWorldBuilder::canEdit() || !WorldBuilder.getSelectionCollision(collision, boxes, off))
		return 0;
	ls.push(collision.Pos.x);
	ls.push(collision.Pos.y);
	ls.push(collision.Pos.z);
	ls.push(collision.Size.x);
	ls.push(collision.Size.y);
	ls.push(collision.Size.z);
	ls.push(collision.Orientation * 180.0 / Pi);
	ls.push(off == boxes);
	ls.push((double)boxes);
	ls.push((double)off);
	const CVector size = WorldBuilder.getSelectionBoxSize();
	ls.push(size.x);
	ls.push(size.y);
	ls.push(size.z);
	return 13;
}

// ***************************************************************************
// setWorldBuilderCollision(part, x, y, z): part is "col_pos", "col_size" or "col_rot" (the heading in degrees in z)
int CLuaIHMRyzom::setWorldBuilderCollision(CLuaState &ls)
{
	const char *funcName = "setWorldBuilderCollision";
	CLuaIHM::checkArgCount(ls, funcName, 4);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TNUMBER);
	if (!canChangeShownSelection())
		return 0;
	WorldBuilder.setLastSelectedCollision(ls.toString(1), CVector((float)ls.toNumber(2), (float)ls.toNumber(3), (float)ls.toNumber(4)));
	return 0;
}

// ***************************************************************************
// setWorldBuilderPlacing(file): the palette has this shape armed, nil for none; it hangs under the pointer and the next
// click on the world places it. Returns whether it is armed, so the palette shows no shape the right to place or
// canChange refused, or that did not load.
int CLuaIHMRyzom::setWorldBuilderPlacing(CLuaState &ls)
{
	const char *funcName = "setWorldBuilderPlacing";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	if (!ls.isNil(1))
		CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	ls.push(WorldBuilder.setPlacing(ls.isNil(1) ? "" : ls.toString(1)));
	return 1;
}

// ***************************************************************************
// setWorldBuilderBrush([files, spacing, width, minScale, maxScale, minTurn, maxTurn, tilts]): files is an array of shape
// files, the turns are in degrees; without an argument the brush is off
int CLuaIHMRyzom::setWorldBuilderBrush(CLuaState &ls)
{
	const char *funcName = "setWorldBuilderBrush";
	if (ls.getTop() == 0)
	{
		WorldBuilder.setBrush(NULL, false);
		return 0;
	}
	CLuaIHM::checkArgCount(ls, funcName, 8);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TTABLE);
	for (uint i = 2; i <= 7; ++i)
		CLuaIHM::checkArgType(ls, funcName, i, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 8, LUA_TBOOLEAN);
	CWorldBuilderBrush::CSettings settings;
	settings.Spacing = (float)ls.toNumber(2);
	settings.Width = (float)ls.toNumber(3);
	settings.MinScale = (float)ls.toNumber(4);
	settings.MaxScale = (float)ls.toNumber(5);
	settings.MinTurn = (float)(ls.toNumber(6) * Pi / 180.0);
	settings.MaxTurn = (float)(ls.toNumber(7) * Pi / 180.0);
	const bool tilts = ls.toBoolean(8);
	ls.setTop(1);
	CLuaObject files;
	files.pop(ls);
	ENUM_LUA_TABLE(files, it)
		settings.Files.push_back(it.nextValue().toString());
	if (settings.Files.empty())
		CLuaIHM::fails(ls, "%s: no shape file", funcName);
	WorldBuilder.setBrush(&settings, tilts);
	return 0;
}

// ***************************************************************************
// showWorldBuilderCollisions(shown): the toolbar's switch Collisions
int CLuaIHMRyzom::showWorldBuilderCollisions(CLuaState &ls)
{
	const char *funcName = "showWorldBuilderCollisions";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TBOOLEAN);
	WorldBuilder.showCollisions(ls.toBoolean(1));
	return 0;
}

// ***************************************************************************
// setWorldBuilderKeep(size, rotation): what the next shape a click places takes of the one placed or changed last
int CLuaIHMRyzom::setWorldBuilderKeep(CLuaState &ls)
{
	const char *funcName = "setWorldBuilderKeep";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TBOOLEAN);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TBOOLEAN);
	WorldBuilder.setKeep(ls.toBoolean(1), ls.toBoolean(2));
	return 0;
}

// ***************************************************************************
// fitWorldBuilderPlaced(id): gives the shape just created its collision box (WorldBuilder:createNewShape)
int CLuaIHMRyzom::fitWorldBuilderPlaced(CLuaState &ls)
{
	const char *funcName = "fitWorldBuilderPlaced";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	WorldBuilder.fitPlaced((uint32)ls.toInteger(1));
	return 0;
}

// ***************************************************************************
// poseWorldBuilderPlaced(id): gives the shape just created for the armed one what it keeps (WorldBuilder:placeShape)
int CLuaIHMRyzom::poseWorldBuilderPlaced(CLuaState &ls)
{
	const char *funcName = "poseWorldBuilderPlaced";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	if (CWorldBuilder::canChange() && WorldBuilder.isActive())
		WorldBuilder.posePlaced((uint32)ls.toInteger(1));
	return 0;
}

// ***************************************************************************
// getWorldBuilderShapeWidth(file): the larger level side of the shape's box in meters and the one of what stands on the
// ground (CWorldBuilder::getShapeWidth), nil when the client cannot load it
int CLuaIHMRyzom::getWorldBuilderShapeWidth(CLuaState &ls)
{
	const char *funcName = "getWorldBuilderShapeWidth";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	float foot;
	const float width = WorldBuilder.getShapeWidth(ls.toString(1), foot);
	if (width == 0.f)
		return 0;
	ls.push(width);
	ls.push(foot);
	return 2;
}

// ***************************************************************************
// startWorldBuilderStroke(group, room): called while the builder asks for a stroke (WorldBuilder:startStroke)
int CLuaIHMRyzom::startWorldBuilderStroke(CLuaState &ls)
{
	const char *funcName = "startWorldBuilderStroke";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
	if (CWorldBuilder::allows(CWorldBuilder::PlaceFromPalette) && CWorldBuilder::canChange())
		WorldBuilder.startStroke(ls.toString(1), (uint)ls.toInteger(2));
	return 0;
}

// ***************************************************************************
// getWorldBuilderStroke(): array of {file, pos}, the shapes of the stroke that ends (WorldBuilder:placeStroke)
int CLuaIHMRyzom::getWorldBuilderStroke(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getWorldBuilderStroke", 0);
	const std::vector<CWorldBuilderBrush::CPlaced> &stroke = WorldBuilder.getStroke();
	ls.newTable();
	for (uint i = 0; i < stroke.size(); ++i)
	{
		ls.push((double)(i + 1));
		ls.newTable();
		CLuaObject shape(ls);
		shape.setValue("file", stroke[i].File);
		pushVector(shape, "pos", stroke[i].Ground.Pos);
		shape.push();
		ls.setTable(-3);
	}
	return 1;
}

// ***************************************************************************
// poseWorldBuilderStroke(ids): ids maps numbers of getWorldBuilderStroke to the runtime ids of the shapes created for them
int CLuaIHMRyzom::poseWorldBuilderStroke(CLuaState &ls)
{
	const char *funcName = "poseWorldBuilderStroke";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TTABLE);
	if (!CWorldBuilder::canChange() || !WorldBuilder.isActive())
		return 0;
	CLuaObject ids;
	ids.pop(ls);
	std::map<uint, uint32> shapeIdx;
	ENUM_LUA_TABLE(ids, it)
	{
		if (it.nextKey().isNumber() && it.nextValue().isNumber() && it.nextKey().toInteger() > 0)
			shapeIdx[(uint)it.nextKey().toInteger() - 1] = (uint32)it.nextValue().toInteger();
	}
	WorldBuilder.poseStroke(shapeIdx);
	return 0;
}

// ***************************************************************************
int CLuaIHMRyzom::hasWorldBuilderMergeBlockers(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "hasWorldBuilderMergeBlockers", 0);
	ls.push(WorldBuilder.hasMergeBlockers());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::isWorldBuilderGroupStale(CLuaState &ls)
{
	const char *funcName = "isWorldBuilderGroupStale";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	ls.push(WorldBuilder.isGroupStale(ls.toString(1)));
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::isWorldBuilderHeld(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "isWorldBuilderHeld", 0);
	ls.push(WorldBuilder.isHeld());
	return 1;
}

// ***************************************************************************
int CLuaIHMRyzom::isWorldBuilderDragging(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "isWorldBuilderDragging", 0);
	ls.push(WorldBuilder.isDraggingShapes());
	return 1;
}

// ***************************************************************************
// isWorldBuilderBrowsing(id): one of the builder's Ark pages loads or waits to load a page
int CLuaIHMRyzom::isWorldBuilderBrowsing(CLuaState &ls)
{
	const char *funcName = "isWorldBuilderBrowsing";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	ls.push(WorldBuilder.isBrowsing(ls.toString(1)));
	return 1;
}

// ***************************************************************************
// for the Save click and the Lua edits; hasWorldBuilderMergeBlockers and isWorldBuilderGroupStale do not read, as Ark's save reply
// refreshes the scene panel between its removeGroup and the reload
int CLuaIHMRyzom::readWorldBuilderScene(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "readWorldBuilderScene", 0);
	WorldBuilder.readSceneBeforeAction();
	return 0;
}

int CLuaIHMRyzom::removeWorldBuilderEditShapes(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "removeWorldBuilderEditShapes", 0);
	WorldBuilder.removeEditShapes();
	return 0;
}

static void readDbIds(CLuaObject list, std::set<uint32> &dest)
{
	ENUM_LUA_TABLE(list, it)
	{
		if (it.nextValue().isNumber())
			dest.insert((uint32)it.nextValue().toInteger());
	}
}

static CVector luaVector(CLuaObject v)
{
	return CVector((float)v[1].toNumber(), (float)v[2].toNumber(), (float)v[3].toNumber());
}

// ***************************************************************************
// worldBuilderSaveMerged(t, deleted, unposted, states, rev, group_id, save_id): Ark's onSaveMerge table {group,
// ids = {["new:<db_id>"] = db_id}, conflicts, gone}, the db_ids the save removed, the temporary ids of new shapes
// removed before it, {[db_id] = SceneEditor:shapePose(), ...} of the shapes it posted as the Save click took them,
// Ark's revision and row of the group the reply stored, and the save_id of the save
int CLuaIHMRyzom::worldBuilderSaveMerged(CLuaState &ls)
{
	const char *funcName = "worldBuilderSaveMerged";
	CLuaIHM::checkArgCount(ls, funcName, 7);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TTABLE);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TTABLE);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TTABLE);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TTABLE);
	CLuaIHM::checkArgType(ls, funcName, 5, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 6, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 7, LUA_TSTRING);
	std::string saveId = ls.toString(7);
	uint32 rowId = (uint32)ls.toInteger(6);
	std::string rev = ls.toString(5);
	ls.pop(3);
	CLuaObject stateList, unpostedList, deletedList, reply;
	stateList.pop(ls);
	unpostedList.pop(ls);
	deletedList.pop(ls);
	reply.pop(ls);
	std::map<uint32, CWorldBuilder::CShapeState> states;
	ENUM_LUA_TABLE(stateList, it)
	{
		if (!it.nextKey().isNumber() || !it.nextValue().isTable())
			continue;
		CLuaObject pose = it.nextValue();
		CWorldBuilder::CShapeState &state = states[(uint32)it.nextKey().toInteger()];
		state.Pos = luaVector(pose["pos"]);
		state.Rot = luaVector(pose["rot"]);
		state.Scale = luaVector(pose["scale"]);
		// a shape without a primitive has a Null collision, as CWorldBuilder::getCollision gives it
		CVector size = luaVector(pose["colSize"]);
		if (size != CVector::Null)
		{
			state.Collision.Pos = luaVector(pose["colPos"]);
			state.Collision.Size = size;
			state.Collision.Orientation = pose["colOrient"][1].toNumber();
		}
	}
	std::map<uint32, uint32> ids;
	ENUM_LUA_TABLE(reply["ids"], it)
	{
		std::string tmp = it.nextKey().toString();
		uint32 from;
		// the temporary ids are the ones sceneedit.lua mergeRows posts
		if (tmp.compare(0, 4, "new:") == 0 && fromString(tmp.substr(4), from) && it.nextValue().isNumber())
			ids[from] = (uint32)it.nextValue().toInteger();
	}
	std::set<uint32> conflicts, gone, deleted, unposted;
	readDbIds(reply["conflicts"], conflicts);
	readDbIds(reply["gone"], gone);
	readDbIds(deletedList, deleted);
	readDbIds(unpostedList, unposted);
	WorldBuilder.saveMerged(reply["group"].toString(), ids, conflicts, gone, deleted, unposted, states, rev, rowId, saveId);
	return 0;
}

// ***************************************************************************
// worldBuilderOwnsSave(save_id): the save is this character's and has not ended, so Ark's answer to it is applied
int CLuaIHMRyzom::worldBuilderOwnsSave(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "worldBuilderOwnsSave", 1);
	CLuaIHM::checkArgType(ls, "worldBuilderOwnsSave", 1, LUA_TSTRING);
	ls.push(WorldBuilder.ownsSave(ls.toString(1)));
	return 1;
}

// ***************************************************************************
// worldBuilderEditsLapsed(group, {db_id, ...}): the edits of these rows of the group; without a list, of all of them
int CLuaIHMRyzom::worldBuilderEditsLapsed(CLuaState &ls)
{
	const char *funcName = "worldBuilderEditsLapsed";
	CLuaIHM::checkArgMin(ls, funcName, 1);
	CLuaIHM::checkArgMax(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	std::string group = ls.toString(1);
	if (ls.getTop() == 1)
	{
		WorldBuilder.editsLapsed(group);
		return 0;
	}
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TTABLE);
	CLuaObject list;
	list.pop(ls);
	std::set<uint32> indexes;
	readDbIds(list, indexes);
	WorldBuilder.editsLapsed(group, &indexes);
	return 0;
}

// ***************************************************************************
// worldBuilderRowsStored(scene, group, {db_id, ...}, upTo): the rows Ark stores of the group, by the reload after its
// save; upTo is the highest row number the save knew
int CLuaIHMRyzom::worldBuilderRowsStored(CLuaState &ls)
{
	const char *funcName = "worldBuilderRowsStored";
	CLuaIHM::checkArgCount(ls, funcName, 4);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TTABLE);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TNUMBER);
	std::string scene = ls.toString(1);
	std::string group = ls.toString(2);
	uint32 upTo = (uint32)ls.toInteger(4);
	ls.pop();
	CLuaObject list;
	list.pop(ls);
	std::set<uint32> rows;
	readDbIds(list, rows);
	WorldBuilder.rowsStored(scene, group, rows, upTo);
	return 0;
}

// ***************************************************************************
// worldBuilderSavePosted(group, save_id, {[db_id] = true, ...}): the merge save was assembled with the posted rows of
// sceneedit.lua mergeRows; without the rows the save ended with Ark's reply or refusal, or its group went
int CLuaIHMRyzom::worldBuilderSavePosted(CLuaState &ls)
{
	const char *funcName = "worldBuilderSavePosted";
	CLuaIHM::checkArgMin(ls, funcName, 2);
	CLuaIHM::checkArgMax(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	std::string group = ls.toString(1);
	std::string saveId = ls.toString(2);
	if (ls.getTop() == 2 || ls.isNil(3))
	{
		WorldBuilder.saveEnded(saveId);
		return 0;
	}
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TTABLE);
	CLuaObject list;
	list.pop(ls);
	std::set<uint32> posted;
	ENUM_LUA_TABLE(list, it)
	{
		if (it.nextKey().isNumber())
			posted.insert((uint32)it.nextKey().toInteger());
	}
	WorldBuilder.savePosted(group, saveId, posted);
	return 0;
}

// ***************************************************************************
// worldBuilderSaveDropped(save_id): the merge save ended without Ark's reply (a close, a Reload, a reset)
int CLuaIHMRyzom::worldBuilderSaveDropped(CLuaState &ls)
{
	const char *funcName = "worldBuilderSaveDropped";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	WorldBuilder.saveDropped(ls.toString(1));
	return 0;
}

// ***************************************************************************
// worldBuilderRestoreAsked(group, asked): a request that loads the group in edit again and drops its changes was sent;
// asked false when its page ended without that load
int CLuaIHMRyzom::worldBuilderRestoreAsked(CLuaState &ls)
{
	const char *funcName = "worldBuilderRestoreAsked";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TBOOLEAN);
	WorldBuilder.restoreAsked(ls.toString(1), ls.toBoolean(2));
	return 0;
}

// ***************************************************************************
// worldBuilderGroupsListed(scene, {[group] = row id, ...}): Ark's complete list of the scene's groups
int CLuaIHMRyzom::worldBuilderGroupsListed(CLuaState &ls)
{
	const char *funcName = "worldBuilderGroupsListed";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TTABLE);
	std::string scene = ls.toString(1);
	CLuaObject list;
	list.pop(ls);
	std::map<std::string, uint32> rowIds;
	ENUM_LUA_TABLE(list, it)
	{
		if (it.nextValue().isNumber())
			rowIds[it.nextKey().toString()] = (uint32)it.nextValue().toInteger();
	}
	WorldBuilder.groupsListed(scene, rowIds);
	return 0;
}

// ***************************************************************************
// worldBuilderDecideConflicts(group, rev, group_id, {[db_id] = fp, ...}, {[db_id] = fp or true, ...}): Ark's edit load
// of the group, its revision, its row, the fingerprints of the rows it loaded and of those it skipped; returns whether
// a waiting conflict lapsed
int CLuaIHMRyzom::worldBuilderDecideConflicts(CLuaState &ls)
{
	const char *funcName = "worldBuilderDecideConflicts";
	CLuaIHM::checkArgCount(ls, funcName, 5);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TTABLE);
	CLuaIHM::checkArgType(ls, funcName, 5, LUA_TTABLE);
	std::string group = ls.toString(1);
	std::string rev = ls.toString(2);
	uint32 rowId = (uint32)ls.toInteger(3);
	CLuaObject skippedList, loadedList;
	skippedList.pop(ls);
	loadedList.pop(ls);
	std::map<uint32, std::string> loaded, skipped;
	CLuaObject *lists[2] = { &loadedList, &skippedList };
	std::map<uint32, std::string> *dests[2] = { &loaded, &skipped };
	for (uint l = 0; l < 2; ++l)
	{
		ENUM_LUA_TABLE(*lists[l], it)
		{
			if (it.nextKey().isNumber())
				(*dests[l])[(uint32)it.nextKey().toInteger()] = it.nextValue().isString() ? it.nextValue().toString() : std::string();
		}
	}
	// the table Lua just replaced: a shape that failed in this load waits
	WorldBuilder.readSceneBeforeAction();
	ls.push(WorldBuilder.decideConflicts(group, rev, rowId, loaded, skipped));
	return 1;
}

// ***************************************************************************
// worldBuilderDropConflicts(scene, group): the conflicts of the scene end, or of its group only
int CLuaIHMRyzom::worldBuilderDropConflicts(CLuaState &ls)
{
	const char *funcName = "worldBuilderDropConflicts";
	CLuaIHM::checkArgMin(ls, funcName, 1);
	CLuaIHM::checkArgMax(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	if (ls.getTop() == 1)
	{
		WorldBuilder.dropSceneConflicts(ls.toString(1));
		return 0;
	}
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	std::string group = ls.toString(2);
	WorldBuilder.dropSceneConflicts(ls.toString(1), &group);
	return 0;
}

// ***************************************************************************
// worldBuilderSceneOpened(): Ark opens a scene (SceneEditor:reset(1))
int CLuaIHMRyzom::worldBuilderSceneOpened(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "worldBuilderSceneOpened", 0);
	WorldBuilder.sceneOpened();
	return 0;
}

// ***************************************************************************
// worldBuilderMergeReplyEnded(): the page of the scene panel that may have brought a merge save's reply ended
int CLuaIHMRyzom::worldBuilderMergeReplyEnded(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "worldBuilderMergeReplyEnded", 0);
	WorldBuilder.mergeReplyEnded();
	return 0;
}

// ***************************************************************************
// getWorldBuilderConflicts(): {{group, db_id, scene, removed, waiting}, ...}, removed when the player's version is a
// removal, waiting until the group's next edit load decides it
int CLuaIHMRyzom::getWorldBuilderConflicts(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getWorldBuilderConflicts", 0);
	const std::vector<CWorldBuilder::CConflict> &conflicts = WorldBuilder.getConflicts();
	ls.newTable();
	for (uint i = 0; i < conflicts.size(); ++i)
	{
		ls.push((double)(i + 1));
		ls.newTable();
		CLuaObject conflict(ls);
		conflict.setValue("group", conflicts[i].Id.Group);
		conflict.setValue("db_id", conflicts[i].Id.Index);
		conflict.setValue("scene", conflicts[i].Id.Scene);
		conflict.setValue("removed", conflicts[i].Removed);
		conflict.setValue("waiting", conflicts[i].Waiting);
		conflict.push();
		ls.setTable(-3);
	}
	return 1;
}

// ***************************************************************************
// resolveWorldBuilderConflict(group, db_id, scene, keep): the conflict as getWorldBuilderConflicts listed it, nothing when
// it is gone since (a lapse may have changed the list); keep puts the player's version back
int CLuaIHMRyzom::resolveWorldBuilderConflict(CLuaState &ls)
{
	const char *funcName = "resolveWorldBuilderConflict";
	CLuaIHM::checkArgCount(ls, funcName, 4);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 4, LUA_TBOOLEAN);
	CWorldBuilder::CObjectId id(CWorldBuilder::SceneShape, ls.toString(1), CVector::Null, (uint32)ls.toInteger(2));
	id.Scene = ls.toString(3);
	const std::vector<CWorldBuilder::CConflict> &conflicts = WorldBuilder.getConflicts();
	for (uint i = 0; i < conflicts.size(); ++i)
	{
		if (conflicts[i].Id == id)
		{
			WorldBuilder.resolveConflict(i, ls.toBoolean(4));
			break;
		}
	}
	return 0;
}

// ***************************************************************************
// getWorldBuilderShapeFiles(): sorted names of every .shape file in the search paths, for the palette
int CLuaIHMRyzom::getWorldBuilderShapeFiles(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "getWorldBuilderShapeFiles", 0);
	std::vector<std::string> files;
	// every file, as getFileList compares an extension as it is written and a player's file may be a .SHAPE
	if (CWorldBuilder::allows(CWorldBuilder::ShowAllFiles))
		CPath::getFileList("", files);
	std::sort(files.begin(), files.end());

	ls.newTable();
	uint count = 0;
	for (uint i = 0; i < files.size(); ++i)
	{
		if (toLowerAscii(CFile::getExtension(files[i])) != "shape")
			continue;
		ls.push((double)++count);
		ls.push(files[i]);
		ls.setTable(-3);
	}
	return 1;
}

// ***************************************************************************
// selectWorldBuilderGroup(type, group, add): every pickable object of a scene group or a decor .ig
int CLuaIHMRyzom::selectWorldBuilderGroup(CLuaState &ls)
{
	const char *funcName = "selectWorldBuilderGroup";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TBOOLEAN);
	CWorldBuilder::TObjectType type = worldBuilderType(funcName, ls.toString(1));
	if (WorldBuilder.isActive())
		WorldBuilder.selectGroup(type, ls.toString(2), ls.toBoolean(3));
	return 0;
}

// ***************************************************************************
// focusWorldBuilderGroup(type, group, {shape_id, ...}): the camera flies to a scene group or a decor .ig; shape_id: the
// shapes of a group that is only shown
int CLuaIHMRyzom::focusWorldBuilderGroup(CLuaState &ls)
{
	const char *funcName = "focusWorldBuilderGroup";
	CLuaIHM::checkArgCount(ls, funcName, 3);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 3, LUA_TTABLE);
	CWorldBuilder::TObjectType type = worldBuilderType(funcName, ls.toString(1));
	const std::string group = ls.toString(2);
	CLuaObject ids;
	ids.pop(ls);
	std::set<uint32> shapes;
	ENUM_LUA_TABLE(ids, it)
	{
		if (it.nextValue().isNumber())
			shapes.insert((uint32)it.nextValue().toInteger());
	}
	if (WorldBuilder.isActive())
		WorldBuilder.focusGroup(type, group, shapes);
	return 0;
}

// ***************************************************************************
// editWorldBuilderGroup(action, name): action is "group" (the selection), "create" (the same with a new group, name and the
// next free number), "rename" (the one selected), "delete" or "unlink_missing"
int CLuaIHMRyzom::editWorldBuilderGroup(CLuaState &ls)
{
	const char *funcName = "editWorldBuilderGroup";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TSTRING);
	if (!WorldBuilder.isActive())
		return 0;
	std::string action = ls.toString(1);
	// as setWorldBuilderTransform for the selection grouped; delete and unlink name their group, which a reload of the
	// scene does not change
	bool selectionChanged = WorldBuilder.readSceneBeforeAction();
	const bool ofSelection = action == "group" || action == "create" || action == "rename";
	if ((selectionChanged && ofSelection) || !CWorldBuilder::canChange())
		return 0;

	if (action == "group")
		WorldBuilder.groupSelection(ls.toString(2));
	else if (action == "create")
		WorldBuilder.createGroup(ls.toString(2));
	else if (action == "rename")
		WorldBuilder.renameGroup(ls.toString(2));
	else if (action == "delete")
		WorldBuilder.deleteGroup(ls.toString(2));
	else if (action == "unlink_missing")
		WorldBuilder.unlinkMissing(ls.toString(2));
	return 0;
}

// ***************************************************************************
// getWorldBuilderFreeGroupName(base): "<base> 1" or the next number no builder group has; changes nothing
int CLuaIHMRyzom::getWorldBuilderFreeGroupName(CLuaState &ls)
{
	const char *funcName = "getWorldBuilderFreeGroupName";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	ls.push(WorldBuilder.freeGroupName(ls.toString(1), 1, false));
	return 1;
}

// ***************************************************************************
// setWorldBuilderGroupColor(name, color): the number of the builder group's color, 0 for none
int CLuaIHMRyzom::setWorldBuilderGroupColor(CLuaState &ls)
{
	const char *funcName = "setWorldBuilderGroupColor";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TSTRING);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TNUMBER);
	if (WorldBuilder.isActive())
		WorldBuilder.setGroupColor(ls.toString(1), (uint32)ls.toInteger(2));
	return 0;
}

// ***************************************************************************
// The palette's categories in their order, favourites, recent shapes and tags of the character and the colors of Ark's
// groups, as flat records: each record is one element under <world_builder_shapes>, its "node" the element name and its
// other strings the attributes. view: the file beside it with what the lists show, records of the same kind
// (WorldBuilder:saveView).
// Each character has its own files, so there is no shared_ fallback.
static std::string worldBuilderShapesFile(bool view)
{
	return CInterfaceManager::getInstance()->getSaveFileName(view ? "world_builder_view" : "world_builder_shapes", "xml", false);
}

// The bare root and flat elements saveWorldBuilderShapes writes: Lua gets only the names and attributes of the
// elements, so a file with more in it (a comment, a DOCTYPE beside the root too) would lose it on the next save
static bool isWorldBuilderShapesTree(xmlNodePtr root)
{
	if (strcmp((const char *)root->name, "world_builder_shapes") || root->properties || root->ns || root->nsDef || root->prev || root->next)
		return false;
	for (xmlNodePtr node = root->children; node; node = node->next)
	{
		if (node->type != XML_ELEMENT_NODE)
		{
			if (node->type != XML_TEXT_NODE || !xmlIsBlankNode(node))
				return false;
			continue;
		}
		if (node->children || node->ns || node->nsDef)
			return false;
		for (xmlAttrPtr attr = node->properties; attr; attr = attr->next)
		{
			// the key of the element's name in the record
			if (attr->ns || !strcmp((const char *)attr->name, "node"))
				return false;
		}
	}
	return true;
}

// ***************************************************************************
// readWorldBuilderShapes(view): the records of saveWorldBuilderShapes, nothing without the file, false when the file
// is there but cannot be read, so the caller keeps it instead of saving an empty palette over it
int CLuaIHMRyzom::readWorldBuilderShapes(CLuaState &ls)
{
	const char *funcName = "readWorldBuilderShapes";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TBOOLEAN);
	const std::string filename = worldBuilderShapesFile(ls.toBoolean(1));
	// isExists, as fileExists opens the file and so takes a locked one for a missing one
	if (!CFile::isExists(filename))
		return 0;
	try
	{
		CIFile fd;
		if (!fd.open(filename))
		{
			// as readListFile of the world builder: an empty file is read as missing
			if (CFile::getFileSize(filename) == 0)
				return 0;
			ls.push(false);
			return 1;
		}
		CIXml stream;
		stream.init(fd);
		xmlNodePtr root = stream.getRootNode();
		if (!root || !isWorldBuilderShapesTree(root))
		{
			ls.push(false);
			return 1;
		}

		ls.newTable();
		uint count = 0;
		for (xmlNodePtr node = root->children; node; node = node->next)
		{
			if (node->type != XML_ELEMENT_NODE)
				continue;
			ls.push((double)++count);
			ls.newTable();
			ls.push("node");
			ls.push((const char *)node->name);
			ls.setTable(-3);
			for (xmlAttrPtr attr = node->properties; attr; attr = attr->next)
			{
				CXMLAutoPtr value(xmlGetProp(node, attr->name));
				ls.push((const char *)attr->name);
				ls.push((const char *)value);
				ls.setTable(-3);
			}
			ls.setTable(-3);
		}
	}
	catch (const Exception &e)
	{
		nlwarning("Error while parsing xml file %s : %s", filename.c_str(), e.what());
		ls.push(false);
		return 1;
	}
	return 1;
}

// ***************************************************************************
// saveWorldBuilderShapes(records, view): writes the records, see readWorldBuilderShapes
int CLuaIHMRyzom::saveWorldBuilderShapes(CLuaState &ls)
{
	const char *funcName = "saveWorldBuilderShapes";
	CLuaIHM::checkArgCount(ls, funcName, 2);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TTABLE);
	CLuaIHM::checkArgType(ls, funcName, 2, LUA_TBOOLEAN);
	const std::string filename = worldBuilderShapesFile(ls.toBoolean(2));
	ls.pop();
	CLuaObject records;
	records.pop(ls);

	xmlDocPtr doc = xmlNewDoc((const xmlChar *)"1.0");
	xmlNodePtr root = xmlNewDocNode(doc, NULL, (const xmlChar *)"world_builder_shapes", NULL);
	xmlDocSetRootElement(doc, root);
	ENUM_LUA_TABLE(records, it)
	{
		if (!it.nextValue().isTable())
			continue;
		CLuaObject node = it.nextValue()["node"];
		if (!node.isString())
			continue;
		xmlNodePtr element = xmlNewChild(root, NULL, (const xmlChar *)node.toString().c_str(), NULL);
		ENUM_LUA_TABLE(it.nextValue(), attr)
		{
			if (!attr.nextKey().isString() || !attr.nextValue().isString() || attr.nextKey().toString() == "node")
				continue;
			xmlSetProp(element, (const xmlChar *)attr.nextKey().toString().c_str(), (const xmlChar *)attr.nextValue().toString().c_str());
		}
	}
	// written to memory first: COXml writes through a callback a write error throws out of, past libxml's frames,
	// and its destructor writes again
	xmlChar *text = NULL;
	int size = 0;
	xmlDocDumpFormatMemory(doc, &text, &size, 1);
	xmlFreeDoc(doc);
	// without memory for the text the old file stays
	if (text)
		CWorldBuilder::replaceTextFile(filename, std::string((const char *)text, size), "uiWbPaletteFailed");
	else
		nlwarning("%s: no memory for the text, '%s' is kept", funcName, filename.c_str());
	xmlFree(text);
	return 0;
}

// ***************************************************************************
// toLowerUtf8(text): the text in lower case for a search, capitals of every script included, which string.lower
// leaves as they are
int CLuaIHMRyzom::toLowerUtf8(CLuaState &ls)
{
	CLuaIHM::checkArgCount(ls, "toLowerUtf8", 1);
	CLuaIHM::checkArgType(ls, "toLowerUtf8", 1, LUA_TSTRING);
	std::string text;
	ls.toString(1, text);
	ls.push(toLower(text));
	return 1;
}