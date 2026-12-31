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

#ifndef RY_GM_RIGHTS_H
#define RY_GM_RIGHTS_H

#include "nel/misc/entity_id.h"
#include "nel/misc/smart_ptr.h"
#include "server_share/entity_locator_itf.h"

#include <string>
#include <vector>

class CCharacter;
class CGuild;

/// The character who typed the command that runs now (/a, /b, /c or its own command ticket). The rights that count are
/// his, not those of the character the command works on.
class CGmCaller
{
public:
	explicit CGmCaller(const NLMISC::CEntityId &eid);
	~CGmCaller();

	/// NULL when nobody typed it (console, web command, stored command)
	static CCharacter *get();

private:
	NLMISC::CEntityId _Previous;
	static NLMISC::CEntityId _Caller;
};

/// Who asked for an action of a GM window or typed its command, kept while the action waits for a file or the SU
struct CGmRequest
{
	CGmRequest() : Request(0), Id(0), Log(NLMISC::InfoLog) {}
	/// A typed command. The GM is who typed it, or gm when nobody did (console, web command): then log gets the answer.
	explicit CGmRequest(const std::string &action, const NLMISC::CEntityId &gm = NLMISC::CEntityId::Unknown, NLMISC::CLog *log = NLMISC::InfoLog);

	/// The GM, NULL when he left the game
	CCharacter *getGm() const;
	/// Tells the GM how it went: the window gets a Result, a GM who typed the command a system message.
	/// text is the name of a system message without parameters, empty when he got one already.
	void answer(bool ok, const std::string &text) const;
	/// The GM has no right: logs it and tells him only that
	void refuse() const;
	/// A window never sends such a request
	void refuseMalformed() const;

	NLMISC::CEntityId	Gm;
	uint32				Request;	// number of the window's request, 0 for a typed command
	std::string			Window;		// the window that asked, with the id and name of its subject
	uint32				Id;
	std::string			Name;
	std::string			Action;
	std::string			Reason;
	NLMISC::CLog		*Log;		// differs from InfoLog only for a command that does not wait: that of a command ends with it
};

/// Called when the grades of all targets are known. Not called when the GM left the game.
class IGmGradeCallback : public NLMISC::CRefCount
{
public:
	virtual ~IGmGradeCallback() {}
	/// allowed is false for a target of a higher grade, or when the SU does not know its account or does not answer
	virtual void gradesChecked(CCharacter *gm, bool allowed) = 0;
	/// The SU is not there and one of the accounts is not connected
	virtual void gradesUnknown(CCharacter *gm) { gradesChecked(gm, false); }
};

/// Where a character is
enum TGmCharacterState
{
	GmCharacterOn,			// in the game
	GmCharacterBetween,		// loaded, but he is just entering or leaving
	GmCharacterOff,			// not in the game, or there is no such character
	GmCharacterAbroad		// in the game on another shard
};
TGmCharacterState getGmCharacterState(const NLMISC::CEntityId &character);

/// True when the GM has the privilege of the windows and, when command is not empty, that of the typed command too
bool gmMay(CCharacter *gm, const std::string &command = std::string());

/// Compares the grade of the GM with those of the characters, at once when all of them are in the game, else after the
/// SU told the privileges of their accounts
void gmCheckGrades(CCharacter *gm, const std::vector<NLMISC::CEntityId> &targets, IGmGradeCallback *callback);
/// The SU told an account that gmCheckGrades asked for
void gmAccountInfo(uint32 requestId, const ENTITYLOC::TAccountInfo &account);
/// The SU went down: the grades that wait for it stay unknown
void gmAccountsUnknown();

/// True for DEV and SGM, who also edit Team guilds
bool gmMayEditTeamGuilds(CCharacter *gm);
/// True for a guild of the variable TeamGuilds
bool isTeamGuild(uint32 guildId);
/// The Team guild with the mark of setGMGuild, NULL when another guild has it
CGuild *getTeamGuildWithGMMark();
/// True when a character of the account is in a Team guild
bool hasTeamGuildCharacter(uint32 userId);
/// False when the account has a character in a Team guild and the GM is neither DEV nor SGM nor its owner
bool gmMaySeeAccount(CCharacter *gm, uint32 userId);
/// True when the GM may use the windows and see this character. A character in the game is seen whatever its account has.
/// The grades are not compared here, see gmCheckGrades.
bool gmMaySeeCharacter(CCharacter *gm, const NLMISC::CEntityId &character);
/// False for a guild of another shard, and for a Team guild when the GM is neither DEV nor SGM
bool mayEditGuild(CCharacter *gm, CGuild *guild);
/// The same for the character who typed the command that runs now, who is told when he may not. True when nobody typed it.
bool callerMayEditGuild(CGuild *guild);

#endif // RY_GM_RIGHTS_H
