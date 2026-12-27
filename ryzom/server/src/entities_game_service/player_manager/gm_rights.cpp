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
#include "gm_rights.h"

#include "nel/misc/variable.h"
#include "game_share/ryzom_entity_id.h"

#include "admin.h"
#include "guild_manager/guild.h"
#include "guild_manager/guild_manager.h"
#include "modules/shard_unifier_client.h"
#include "player_manager/character.h"
#include "player_manager/gm_window.h"
#include "player_manager/player.h"
#include "player_manager/player_manager.h"

using namespace std;
using namespace NLMISC;

extern string guildIdToString(uint32 guildId);
extern uint32 parseGuildId(const string &str);

static set<uint32> TeamGuildIds;

//-----------------------------------------------
static void cbTeamGuilds(IVariable &var)
{
	TeamGuildIds.clear();
	vector<string> guilds;
	explode(var.toString(), string(","), guilds, true);
	for (uint i = 0; i < guilds.size(); ++i)
	{
		const string text = trim(guilds[i]);
		const uint32 guildId = parseGuildId(text);
		// a mistake in the list must not leave a guild open or protect another one
		if (guildIdToString(guildId) == text)
			TeamGuildIds.insert(guildId);
		else
			nlwarning("ADMIN: TeamGuilds: '%s' is not a <shardId:guildId>", guilds[i].c_str());
	}
}

CVariable<string> TeamGuilds("egs", "TeamGuilds", "Guilds of the Ryzom Team, which only DEV and SGM may edit (<shardId:guildId>,...)", "", 0, true, cbTeamGuilds);


//-----------------------------------------------------------------------------
// CGmCaller
//-----------------------------------------------------------------------------

CEntityId CGmCaller::_Caller;

//-----------------------------------------------
CGmCaller::CGmCaller(const CEntityId &eid) : _Previous(_Caller)
{
	_Caller = eid;
}

//-----------------------------------------------
CGmCaller::~CGmCaller()
{
	_Caller = _Previous;
}

//-----------------------------------------------
CCharacter *CGmCaller::get()
{
	return PlayerManager.getChar(_Caller);
}


//-----------------------------------------------------------------------------
// CGmRequest
//-----------------------------------------------------------------------------

static CCharacter *getGmInGame(const CEntityId &eid)
{
	return getGmCharacterState(eid) == GmCharacterOn ? PlayerManager.getChar(eid) : NULL;
}

//-----------------------------------------------
CGmRequest::CGmRequest(const string &action, const CEntityId &gm, CLog *log) : Gm(gm), Request(0), Id(0), Action(action), Log(log)
{
	CCharacter *caller = CGmCaller::get();
	if (caller != NULL)
	{
		Gm = caller->getId();
		Log = InfoLog;
	}
}

//-----------------------------------------------
CCharacter *CGmRequest::getGm() const
{
	return getGmInGame(Gm);
}

//-----------------------------------------------
void CGmRequest::answer(bool ok, const string &text) const
{
	if (Gm == CEntityId::Unknown)
	{
		Log->displayNL("ADMIN: %s %u '%s': %s %s", Action.c_str(), Id, Name.c_str(), ok ? "done" : "refused", text.c_str());
		return;
	}

	CCharacter *gm = getGm();
	if (gm == NULL)
		return;
	if (!text.empty())
		CCharacter::sendDynamicSystemMessage(gm->getEntityRowId(), text);
	if (Request == 0)
		return;

	CGmInfoMsg msg;
	msg.Kind = CGmInfoMsg::Result;
	msg.Request = Request;
	msg.Window = Window;
	msg.Id = Id;
	msg.Name = Name;
	msg.SectionName = Action;
	msg.Ok = ok;
	PlayerManager.sendImpulseToClient(gm->getId(), "COMMAND:GM_INFO", msg);
}

//-----------------------------------------------
void CGmRequest::refuse() const
{
	nlwarning("ADMIN: GM %s has no right for '%s' in the window '%s' of %u", Gm.toString().c_str(), Action.c_str(), Window.c_str(), Id);
	CGmRequest refused = *this;
	CCharacter *gm = getGm();
	// a client that is told no section closes its windows
	if (gm != NULL && !gmMay(gm))
		refused.Action.clear();
	refused.answer(false, "CSR_BAD_RIGHTS");
}

//-----------------------------------------------
void CGmRequest::refuseMalformed() const
{
	nlwarning("ADMIN: GM %s sent a malformed request for '%s' in the window '%s'", Gm.toString().c_str(), Action.c_str(), Window.c_str());
	answer(false, "CSR_BAD_TARGET");
}


//-----------------------------------------------------------------------------
// Rights
//-----------------------------------------------------------------------------

TGmCharacterState getGmCharacterState(const CEntityId &character)
{
	CCharacter *c = PlayerManager.getChar(character);
	if (c != NULL)
		return c->getEnterFlag() && c->isFinalized() && TheDataset.isAccessible(c->getEntityRowId()) ? GmCharacterOn : GmCharacterBetween;
	IShardUnifierEvent *unifier = IShardUnifierEvent::getInstance();
	return unifier != NULL && unifier->isCharacterOnlineAbroad(character) ? GmCharacterAbroad : GmCharacterOff;
}

//-----------------------------------------------
static bool hasCommandPriv(CCharacter *gm, const string &command)
{
	const CAdminCommand *cmd = findAdminCommand(command);
	return cmd != NULL && gm->havePriv(cmd->Priv);
}

//-----------------------------------------------
bool gmMay(CCharacter *gm, const string &command)
{
	// a command without a privilege is open to all, the windows never are
	return gm->haveAnyPrivilege() && hasCommandPriv(gm, "playerinfo") && (command.empty() || hasCommandPriv(gm, command));
}

/// Waits for the SU to tell the accounts of the targets that are not connected
class CGmGradeCheck : public CRefCount
{
public:
	CGmGradeCheck(const CEntityId &gm, IGmGradeCallback *callback, uint waiting) : Gm(gm), Callback(callback), Waiting(waiting), Allowed(true) {}

	CEntityId					Gm;
	CSmartPtr<IGmGradeCallback>	Callback;
	uint						Waiting;
	bool						Allowed;
};

typedef map<uint32, CSmartPtr<CGmGradeCheck> > TGradeChecks;
static TGradeChecks GradeChecks;

//-----------------------------------------------
void gmCheckGrades(CCharacter *gm, const vector<CEntityId> &targets, IGmGradeCallback *callback)
{
	CSmartPtr<IGmGradeCallback> callbackPtr = callback;
	set<uint32> accounts;
	for (uint i = 0; i < targets.size(); ++i)
	{
		// nobody needs a grade for himself
		if (targets[i].getShortId() == gm->getId().getShortId())
			continue;
		const uint32 userId = PlayerManager.getPlayerId(targets[i]);
		// 0 is no account
		if (userId != 0 && PlayerManager.getPlayer(userId) == NULL)
		{
			accounts.insert(userId);
		}
		else if (!PlayerManager.hasBetterCSRGrade(gm->getId(), targets[i]))
		{
			callbackPtr->gradesChecked(gm, false);
			return;
		}
	}
	if (accounts.empty())
	{
		callbackPtr->gradesChecked(gm, true);
		return;
	}

	static uint32 lastRequestId = 0;
	IShardUnifierEvent *unifier = IShardUnifierEvent::getInstance();
	CSmartPtr<CGmGradeCheck> check = new CGmGradeCheck(gm->getId(), callback, (uint)accounts.size());
	for (set<uint32>::const_iterator it = accounts.begin(); it != accounts.end(); ++it)
	{
		const uint32 requestId = ++lastRequestId;
		GradeChecks[requestId] = check;
		if (unifier == NULL || !unifier->requestCharacterInfos(requestId, vector<uint32>(), *it))
		{
			GradeChecks.erase(requestId);
			check->Callback = NULL;
			callbackPtr->gradesUnknown(gm);
			return;
		}
	}
}

//-----------------------------------------------
void gmAccountInfo(uint32 requestId, const ENTITYLOC::TAccountInfo &account)
{
	TGradeChecks::iterator it = GradeChecks.find(requestId);
	if (it == GradeChecks.end())
		return;
	CSmartPtr<CGmGradeCheck> check = it->second;
	GradeChecks.erase(it);

	CCharacter *gm = getGmInGame(check->Gm);
	if (gm == NULL)
		return;
	CPlayer *gmPlayer = PlayerManager.getPlayer(PlayerManager.getPlayerId(gm->getId()));
	if (!account.getFound() || !PlayerManager.hasBetterCSRGrade(gmPlayer->getUserPriv(), account.getPrivilege()))
		check->Allowed = false;
	if (--check->Waiting == 0 && check->Callback != NULL)
		check->Callback->gradesChecked(gm, check->Allowed);
}

//-----------------------------------------------
void gmAccountsUnknown()
{
	TGradeChecks checks;
	checks.swap(GradeChecks);
	for (TGradeChecks::iterator it = checks.begin(); it != checks.end(); ++it)
	{
		CGmGradeCheck *check = it->second;
		CCharacter *gm = getGmInGame(check->Gm);
		if (gm != NULL && check->Callback != NULL)
			check->Callback->gradesUnknown(gm);
		// a check that waits for several accounts is in the list more than once
		check->Callback = NULL;
	}
}

//-----------------------------------------------
bool gmMayEditTeamGuilds(CCharacter *gm)
{
	return gm->havePriv(":DEV:SGM:");
}

//-----------------------------------------------
bool isTeamGuild(uint32 guildId)
{
	return TeamGuildIds.find(guildId) != TeamGuildIds.end();
}

//-----------------------------------------------
CGuild *getTeamGuildWithGMMark()
{
	for (set<uint32>::const_iterator it = TeamGuildIds.begin(); it != TeamGuildIds.end(); ++it)
	{
		if (CGuildManager::getInstance()->isGMGuild(*it))
			return CGuildManager::getInstance()->getGuildFromId(*it);
	}
	return NULL;
}

//-----------------------------------------------
bool hasTeamGuildCharacter(uint32 userId)
{
	for (uint i = 0; i < 16; ++i)
	{
		if (isTeamGuild(CGuildManager::getInstance()->getCharGuildAssoc(CEntityId(RYZOMID::player, (userId << 4) + i, 0, 0))))
			return true;
	}
	return false;
}

//-----------------------------------------------
bool gmMaySeeAccount(CCharacter *gm, uint32 userId)
{
	return gmMayEditTeamGuilds(gm) || PlayerManager.getPlayerId(gm->getId()) == userId || !hasTeamGuildCharacter(userId);
}

//-----------------------------------------------
bool gmMaySeeCharacter(CCharacter *gm, const CEntityId &character)
{
	return gmMay(gm) && (getGmCharacterState(character) == GmCharacterOn || gmMaySeeAccount(gm, PlayerManager.getPlayerId(character)));
}

//-----------------------------------------------
bool mayEditGuild(CCharacter *gm, CGuild *guild)
{
	return !guild->isProxy() && (!isTeamGuild(guild->getId()) || gmMayEditTeamGuilds(gm));
}

//-----------------------------------------------
bool callerMayEditGuild(CGuild *guild)
{
	CCharacter *caller = CGmCaller::get();
	if (caller == NULL || mayEditGuild(caller, guild))
		return true;
	CCharacter::sendDynamicSystemMessage(caller->getEntityRowId(), "CSR_BAD_RIGHTS");
	return false;
}
