// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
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

#include "gm_window.h"
#include "chat_link_ui.h"
#include "interface_manager.h"
#include "../connection.h"
#include "../net_manager.h"
#include "../string_manager_client.h"
#include "game_share/gender.h"
#include "game_share/generic_xml_msg_mngr.h"
#include "game_share/gm_info.h"

#include "nel/gui/lua_manager.h"
#include "nel/misc/i18n.h"

using namespace NLGUI;
using namespace NLMISC;

extern CGenericXmlMsgHeaderManager GenericMsgHeaderMngr;

namespace GM_WINDOW
{
	namespace
	{
		// Lua numbers are doubles, the icon of a guild needs more bits: a number above goes as text
		const sint64 MaxLuaInteger = (sint64)1 << 53;

		uint32 LastRequest = 0;

		void pushCell(CLuaState &ls, const CGmInfoCell &cell)
		{
			switch (cell.Type)
			{
			case CGmInfoCell::Key:
				ls.push(CI18N::get(cell.Str));
				break;
			case CGmInfoCell::Place:
				ls.push(STRING_MANAGER::CStringManagerClient::getPlaceLocalizedName(cell.Str));
				break;
			case CGmInfoCell::Title:
				ls.push(STRING_MANAGER::CStringManagerClient::getTitleLocalizedName(cell.Str, cell.Value == GSGENDER::female));
				break;
			case CGmInfoCell::StringId:
			{
				ls.newTable();
				CLuaObject stringId(ls);
				stringId.setValue("string_id", (sint32)cell.Value);
				stringId.push();
				break;
			}
			case CGmInfoCell::Number:
			case CGmInfoCell::Date:
				if (cell.Value > MaxLuaInteger || cell.Value < -MaxLuaInteger)
					ls.push(toString(cell.Value));
				else
					ls.push((double)cell.Value);
				break;
			default:
				ls.push(cell.Str);
				break;
			}
		}

		void pushRows(CLuaState &ls, const std::vector<TGmInfoRow> &rows)
		{
			ls.newTable();
			for (uint i = 0; i < rows.size(); ++i)
			{
				ls.push((double)(i + 1));
				ls.newTable();
				for (uint j = 0; j < rows[i].size(); ++j)
				{
					ls.push((double)(j + 1));
					pushCell(ls, rows[i][j]);
					ls.setTable(-3);
				}
				ls.setTable(-3);
			}
		}

		void pushItems(CLuaState &ls, const std::vector<CGmInfoItem> &items)
		{
			ls.newTable();
			for (uint i = 0; i < items.size(); ++i)
			{
				ls.push((double)(i + 1));
				ls.newTable();
				CLuaObject item(ls);
				item.setValue("slot", items[i].Slot);
				item.setValue("id", toString(items[i].ItemId));
				item.setValue("sheet", items[i].SheetId.asInt());
				item.setValue("quality", items[i].Quality);
				item.setValue("quantity", items[i].Quantity);
				item.setValue("weight", items[i].Weight);
				item.setValue("color", items[i].UserColor);
				item.setValue("name", (sint32)items[i].NameId);
				item.setValue("enchant", items[i].Enchant);
				item.setValue("rm_class", items[i].RMClassType);
				item.setValue("rm_stat", items[i].RMFaberStatType);
				item.setValue("worn", items[i].Worn != 0);
				item.push();
				ls.setTable(-3);
			}
		}
	}

	bool isAllowed()
	{
		return hasPrivilegeDEV() || hasPrivilegeSGM() || hasPrivilegeGM();
	}

	uint32 sendRequest(std::string window, std::string action, std::string subject, std::string value, std::string reason)
	{
		if (++LastRequest == 0)
			++LastRequest;

		CBitMemStream out;
		if (!GenericMsgHeaderMngr.pushNameToStream("COMMAND:GM_REQUEST", out))
		{
			nlwarning("GM_WINDOW::sendRequest: unknown message name COMMAND:GM_REQUEST");
			return LastRequest;
		}
		out.serial(LastRequest);
		out.serial(window);
		out.serial(action);
		out.serial(subject);
		out.serial(value);
		out.serial(reason);
		NetMngr.push(out);
		return LastRequest;
	}

	void receive(const CGmInfoMsg &msg)
	{
		CLuaState &ls = *CLuaManager::getInstance().getLuaState();
		CLuaStackRestorer restorer(&ls, ls.getTop());
		ls.pushGlobalTable();
		CLuaObject globals(ls);
		CLuaObject windows = globals["GmWindow"];
		// an answer can come late, when the interface of the game is not there
		if (!windows.isTable())
			return;

		switch (msg.Kind)
		{
		case CGmInfoMsg::Open:
			ls.push(msg.Order);
			ls.push(msg.Window);
			ls.push(msg.Id);
			ls.push(msg.Name);
			windows.callMethodByNameNoThrow("onOpen", 4, 0);
			break;
		case CGmInfoMsg::Section:
			ls.push(msg.Request);
			ls.push(msg.Name);
			ls.push(msg.SectionName);
			ls.push(msg.Part);
			ls.push(msg.Parts);
			pushRows(ls, msg.Rows);
			pushItems(ls, msg.Items);
			windows.callMethodByNameNoThrow("onSection", 7, 0);
			break;
		case CGmInfoMsg::Item:
			ls.push(msg.Request);
			if (windows.callMethodByNameNoThrow("onItem", 1, 1) && ls.toBoolean(-1))
				CHAT_SHARE::openItemHelp(msg.ItemInfo);
			break;
		case CGmInfoMsg::Result:
			ls.push(msg.Request);
			ls.push(msg.Ok);
			ls.push(msg.SectionName);
			windows.callMethodByNameNoThrow("onResult", 3, 0);
			break;
		default:
			break;
		}
	}

	void reset()
	{
		CLuaState &ls = *CLuaManager::getInstance().getLuaState();
		CLuaStackRestorer restorer(&ls, ls.getTop());
		ls.pushGlobalTable();
		CLuaObject globals(ls);
		CLuaObject windows = globals["GmWindow"];
		if (windows.isTable())
			windows.callMethodByNameNoThrow("reset", 0, 0);
	}

	// Sends what "/a command text" sends, for the commands that open the windows
	class CHandlerGmWindowCommand : public IActionHandler
	{
	public:
		virtual void execute(CCtrlBase *pCaller, const std::string &params)
		{
			std::string command = getParam(params, "command");
			if (!isAllowed())
			{
				CInterfaceManager::getInstance()->displaySystemInfo(command + ": " + CI18N::get("uiCommandNotExists"));
				return;
			}

			CBitMemStream out;
			if (!GenericMsgHeaderMngr.pushNameToStream("COMMAND:ADMIN", out))
				return;
			bool onTarget = false;
			std::string text = getParam(params, "text");
			out.serial(onTarget);
			out.serial(command);
			out.serial(text);
			NetMngr.push(out);
		}
	};
	REGISTER_ACTION_HANDLER(CHandlerGmWindowCommand, "gm_window_command");
}
