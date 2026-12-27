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

#ifndef RY_GM_WINDOW_H
#define RY_GM_WINDOW_H

#include "game_share/character_sync_itf.h"
#include "game_share/gm_info.h"
#include "server_share/entity_locator_itf.h"
#include "gm_rights.h"

#include "game_item_manager/game_item.h"

struct CSkills;

/// The server side of the GM windows: reads the requests of the clients, checks the rights and sends the answers.
/// It keeps nothing about open windows.
class CGmWindow
{
public:
	/// playerinfo and guildinfo, typed with or without /a, /b, /c. target is the character it was typed for (/b, /c).
	static void open(CCharacter *gm, const std::string &command, const NLMISC::CEntityId &target, const std::string &text);

	/// COMMAND:GM_REQUEST. subject and value are as the client sent them.
	static void request(CCharacter *gm, CGmRequest gmRequest, const std::string &subject, const std::string &value);

	/// Adds a row to an overview, the first cell is the name of the field. The row is only valid until the next one.
	static TGmInfoRow &addField(std::vector<TGmInfoRow> &rows, const std::string &field);

	/// Sends the rows and items of a section, in parts
	static void sendSection(const CGmRequest &request, const std::string &section, const std::vector<TGmInfoRow> &rows, const std::vector<CGmInfoItem> &items);

	/// The item as the page of items shows it, with its name for the GM
	static CGmInfoItem getItem(CCharacter *gm, const CGameItemPtr &item);
	/// Sends the details of an item. itemUser has the skills its damage is computed with.
	static void sendItem(const CGmRequest &request, const CGameItemPtr &item, CCharacter *itemUser);
	static void sendItem(const CGmRequest &request, const CGameItemPtr &item, const CSkills &skills);

	/// Asks the SU for the last connection of the characters, sent as the section "lastOnline"
	static void sendLastOnline(const CGmRequest &request, const std::vector<uint32> &charIds);

	/// Keeps a request that waits for the SU and gives the number for it, never 0. renameResult and dropPending take it out again.
	static uint32 addPending(const CGmRequest &request);
	static void removePending(uint32 requestId);

	/// Answer of the SU to IShardUnifierEvent::requestCharacterInfos
	static void characterInfos(uint32 requestId, const std::vector<ENTITYLOC::TCharacterDate> &dates, const ENTITYLOC::TAccountInfo &account);
	/// Answer of the SU to csrRenameCharacter and csrRenameGuild
	static void renameResult(uint32 requestId, bool guild, uint32 id, const ucstring &newName, CHARSYNC::TCharacterNameResult result);
	/// The module of the SU that answers renames, or the one that knows the dates, went down: nobody knows what became of the
	/// requests that waited for it
	static void dropPending(bool renames);
};

#endif // RY_GM_WINDOW_H
