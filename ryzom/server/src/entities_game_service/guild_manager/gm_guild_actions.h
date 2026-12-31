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

#ifndef RY_GM_GUILD_ACTIONS_H
#define RY_GM_GUILD_ACTIONS_H

#include "nel/misc/ucstring.h"
#include "egs_pd.h"
#include "player_manager/gm_rights.h"

/// What a GM does to a guild, by window or by typed command. Each function checks the right on the guild (mayEditGuild),
/// that guildName is still the name of the guild with this id, the grades of the members it touches and the rules of the
/// guild, then changes and saves the guild, writes the history and answers the request.
/// member and memberName have to fit together too. memberName empty: a typed command, which found the member by its name.
namespace GM_GUILD
{
	/// The request of a typed command, gm and log as in CGmRequest
	CGmRequest getTypedRequest(const std::string &action, const CGuild *guild, const NLMISC::CEntityId &gm = NLMISC::CEntityId::Unknown, NLMISC::CLog *log = NLMISC::InfoLog);

	void addMember(const CGmRequest &request, uint32 guildId, const std::string &guildName, const std::string &playerName);
	void removeMember(const CGmRequest &request, uint32 guildId, const std::string &guildName, const NLMISC::CEntityId &member, const std::string &memberName);
	/// Member, Officer or HighOfficer, from a typed command also Leader: refused when the guild has as many as it may
	void setGrade(const CGmRequest &request, uint32 guildId, const std::string &guildName, const NLMISC::CEntityId &member, const std::string &memberName, EGSPD::CGuildGrade::TGuildGrade grade);
	/// seenLeader is the leader the GM saw, Unknown for a typed command
	void setLeader(const CGmRequest &request, uint32 guildId, const std::string &guildName, const NLMISC::CEntityId &member, const std::string &memberName, const NLMISC::CEntityId &seenLeader);
	void setDescription(const CGmRequest &request, uint32 guildId, const std::string &guildName, const ucstring &description);
	void rename(const CGmRequest &request, uint32 guildId, const std::string &guildName, const ucstring &newName);

	/// The SU answered a rename. The guild got its name before, in CGuildManager::guildRenamed.
	void renameResult(const CGmRequest &request, uint32 guildId, const ucstring &newName, bool ok, const std::string &text);

	/// Sends a section of the guild window: overview, members, items, item (value as in the request)
	void sendSection(const CGmRequest &request, CGuild *guild, const std::string &section, const std::string &value);
}

#endif // RY_GM_GUILD_ACTIONS_H
