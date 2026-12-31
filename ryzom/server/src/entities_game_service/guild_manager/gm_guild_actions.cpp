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

#include "game_share/shard_names.h"

#include "player_manager/player_manager.h"
#include "player_manager/character.h"
#include "player_manager/gm_character_record.h"
#include "player_manager/gm_history.h"
#include "player_manager/gm_window.h"
#include "outpost_manager/outpost_manager.h"
#include "modules/shard_unifier_client.h"

#include "gm_guild_actions.h"
#include "fame_manager.h"
#include "guild.h"
#include "guild_char_proxy.h"
#include "guild_invitation_module.h"
#include "guild_manager.h"
#include "guild_member.h"
#include "guild_member_module.h"

using namespace std;
using namespace NLMISC;
using namespace NLNET;
using namespace EGSPD;

extern CVariable<uint32> GuildChestSlots;
extern std::string guildIdToString(uint32 guildId);

/// size of GUILD:MEMBERS in the client database
static const uint32 MaxGuildDBMembers = 256;

/// the actions of the guild window with the typed command whose privilege they need
static const char *const GuildActions[][2] =
{
	{ "rename",			"renameGuild" },
	{ "description",	"setGuildDescription" },
	{ "add",			"addGuildMember" },
	{ "remove",			"removeGuildMember" },
	{ "grade",			"setGuildMemberGrade" },
	{ "leader",			"setGuildLeader" },
};
static const uint NbGuildActions = sizeof(GuildActions) / sizeof(GuildActions[0]);

//----------------------------------------------------------------------------
static bool mayDoAction(CCharacter *gm, const std::string &action)
{
	for (uint i = 0; i < NbGuildActions; ++i)
	{
		if (action == GuildActions[i][0])
			return gmMay(gm, GuildActions[i][1]);
	}
	return false;
}

//----------------------------------------------------------------------------
/// answer with a system message that has parameters. Without a GM (console, web) its name goes to the log
static void answerGm(const CGmRequest &request, bool ok, const std::string &msgName, const TVectorParamCheck &params)
{
	if (request.Gm == CEntityId::Unknown)
	{
		request.answer(ok, msgName);
		return;
	}
	CCharacter::sendDynamicSystemMessage(request.Gm, msgName, params);
	request.answer(ok, "");
}

//----------------------------------------------------------------------------
/// answer with a system message about a member
static void answerMember(const CGmRequest &request, bool ok, const std::string &msgName, const std::string &memberName)
{
	SM_STATIC_PARAMS_1(params, STRING_MANAGER::literal);
	params[0].Literal.fromUtf8(memberName);
	answerGm(request, ok, msgName, params);
}

//----------------------------------------------------------------------------
static std::string getCharacterName(const CEntityId &eid)
{
	return CEntityIdTranslator::getInstance()->getByEntity(eid).toUtf8();
}

//----------------------------------------------------------------------------
static bool isMemberOnline(const CGuildMember *member)
{
	CGuildMemberModule *module = NULL;
	return member->getReferencingModule(module) || IShardUnifierEvent::getInstance()->isCharacterOnlineAbroad(member->getId());
}

//----------------------------------------------------------------------------
/// The guild when it is still the one the GM saw and he may edit it. Else he is told why, and NULL is returned.
/// It is asked again after each wait for a file or the SU: then the GM may have left, and nobody is told.
static CGuild *getEditableGuild(const CGmRequest &request, uint32 guildId, const std::string &guildName)
{
	CCharacter *gm = NULL;
	if (request.Gm != CEntityId::Unknown)
	{
		gm = request.getGm();
		if (gm == NULL)
			return NULL;

		// the privilege of a typed command was checked when it was typed
		if (request.Request != 0 && !mayDoAction(gm, request.Action))
		{
			request.refuse();
			return NULL;
		}
	}

	if (!GM_HISTORY::isAvailable())
	{
		request.answer(false, "CSR_NOT_AVAILABLE");
		return NULL;
	}

	CGuild *guild = CGuildManager::getInstance()->getGuildFromId(guildId);
	if (guild == NULL)
	{
		request.answer(false, "CSR_BAD_GUILD");
		return NULL;
	}
	// renamed, or dissolved and the id given to a new guild
	if (guild->getName().toUtf8() != guildName)
	{
		request.answer(false, "GUILD_BAD_SESSION");
		return NULL;
	}
	if (guild->isProxy())
	{
		request.answer(false, "GUILD_IS_PROXY");
		return NULL;
	}
	if (gm != NULL && !mayEditGuild(gm, guild))
	{
		request.refuse();
		return NULL;
	}
	return guild;
}

/**
 * An action on a member of a guild. The grade of the member may have to be asked of the SU: when the answer is there,
 * everything is checked again.
 */
class CGmMemberAction : public IGmGradeCallback
{
public:
	CGmMemberAction(const CGmRequest &request, uint32 guildId, const std::string &guildName, const CEntityId &member, const std::string &memberName)
		: _Request(request), _GuildId(guildId), _GuildName(guildName), _MemberId(member), _MemberName(memberName), _Guild(NULL), _Member(NULL)
	{
		if (_MemberName.empty())
			_MemberName = getCharacterName(member);
	}

	void start()
	{
		if (!check())
			return;

		if (_Request.Gm == CEntityId::Unknown)
		{
			perform();
			return;
		}
		vector<CEntityId> targets;
		getTargets(targets);
		gmCheckGrades(_Request.getGm(), targets, this);
	}

	void gradesChecked(CCharacter *gm, bool allowed) NL_OVERRIDE
	{
		if (!allowed)
			_Request.refuse();
		else if (check() && checkTargets(gm))
			perform();
	}

	void gradesUnknown(CCharacter *gm) NL_OVERRIDE
	{
		_Request.answer(false, "CSR_NOT_AVAILABLE");
	}

protected:
	/// the characters whose grade the GM must not be below
	virtual void getTargets(std::vector<CEntityId> &targets) const
	{
		targets.push_back(_MemberId);
	}

	/// false when the action is not possible, and the GM is told why. Sets the guild and the member
	virtual bool check()
	{
		if (!checkCharacter())
			return false;

		_Member = _Guild->getMemberFromEId(_MemberId);
		if (_Member == NULL)
		{
			SM_STATIC_PARAMS_2(params, STRING_MANAGER::literal, STRING_MANAGER::string_id);
			params[0].Literal.fromUtf8(_MemberName);
			params[1].StringId = _Guild->getNameId();
			answerGm(_Request, false, "CSR_GUILD_NOT_MEMBER", params);
			return false;
		}
		return true;
	}

	virtual void perform() = 0;

	/// a window also keeps a GM away from the characters he may not see, a typed command asks the grade alone
	bool checkTargets(CCharacter *gm) const
	{
		if (_Request.Request == 0)
			return true;

		vector<CEntityId> targets;
		getTargets(targets);
		for (uint i = 0; i < targets.size(); ++i)
		{
			if (!gmMaySeeCharacter(gm, targets[i]))
			{
				_Request.refuse();
				return false;
			}
		}
		return true;
	}

	/// check guild, name and state of the character
	bool checkCharacter()
	{
		_Guild = getEditableGuild(_Request, _GuildId, _GuildName);
		if (_Guild == NULL)
			return false;

		// without the complete list of names no name can be compared with an id
		if (!IShardUnifierEvent::getInstance()->isEidTranslatorInitilazed())
		{
			_Request.answer(false, "CSR_NOT_AVAILABLE");
			return false;
		}
		if (_MemberName.empty() || getCharacterName(_MemberId) != _MemberName)
		{
			answerMember(_Request, false, "CSR_UNKNOWN_PLAYER", _MemberName);
			return false;
		}
		return checkState(_MemberId);
	}

	bool checkState(const CEntityId &eid)
	{
		switch (getGmCharacterState(eid))
		{
			// a character that is entering or leaving would get no guild module, or two
			case GmCharacterBetween:
				_Request.answer(false, "CSR_PLAYER_BETWEEN");
				return false;
			// his guild module on the other shard would not follow
			case GmCharacterAbroad:
				_Request.answer(false, "CSR_PLAYER_ABROAD");
				return false;
			default:
				return true;
		}
	}

	/// the GM guild may have several leaders, no grade is limited in it
	bool isOnlyLeader() const
	{
		return _Member->getGrade() == CGuildGrade::Leader && _Guild->getGradeCount(CGuildGrade::Leader) <= 1;
	}

	/// save the guild and write the action down, for the guild and for the character
	void saveAction(const std::string &change)
	{
		CGuildManager::getInstance()->saveGuild(_Guild);

		const string suffix = change.empty() ? change : ": " + change;
		GM_HISTORY::addForGuild(_Request, _Guild, toString("%s (%u)", _MemberName.c_str(), (uint32)_MemberId.getShortId()) + suffix);
		addToMemberHistory(_MemberId, _MemberName, suffix);
	}

	void addToMemberHistory(const CEntityId &member, const std::string &memberName, const std::string &suffix)
	{
		GM_HISTORY::addForCharacter(_Request, member, memberName, toString("%s (%s)", _GuildName.c_str(), guildIdToString(_GuildId).c_str()) + suffix);
	}

	CGmRequest		_Request;
	uint32			_GuildId;
	std::string		_GuildName;
	CEntityId		_MemberId;
	std::string		_MemberName;
	/// only valid between check() and the end of the action
	CGuild			*_Guild;
	CGuildMember	*_Member;
};

/// Adds a character on or off line, without an invitation
class CGmAddMember : public CGmMemberAction
{
public:
	CGmAddMember(const CGmRequest &request, uint32 guildId, const std::string &guildName, const CEntityId &member, const std::string &memberName)
		: CGmMemberAction(request, guildId, guildName, member, memberName) {}

	/// the save of an offline character is there, record is NULL when it cannot be read
	void recordLoaded(CGmCharacterRecord *record, const std::string &text)
	{
		if (!check())
			return;

		// he may have come online meanwhile
		CCharacter *character = PlayerManager.getChar(_MemberId);
		if (character != NULL)
			addOnline(character);
		else if (record == NULL)
			_Request.answer(false, text);
		else if (checkAllegiance(CGuild::TAllegiances(record->DeclaredCult, record->DeclaredCiv), record->Organization))
			addOffline();
	}

protected:
	bool check() NL_OVERRIDE
	{
		if (!checkCharacter())
			return false;

		if (CGuildManager::getInstance()->getCharGuildAssoc(_MemberId) != 0)
		{
			_Request.answer(false, "CSR_GUILD_HAS_GUILD");
			return false;
		}
		// the SU removes everybody from a guild whose home shard is another one
		if (CEntityIdTranslator::getInstance()->getEntityShardId(_MemberId) != (_GuildId >> 20))
		{
			_Request.answer(false, "CSR_GUILD_OTHER_SHARD");
			return false;
		}
		const uint32 maxMemberCount = min(GuildMaxMemberCount.get(), MaxGuildDBMembers);
		if (_Guild->getMemberCount() >= maxMemberCount)
		{
			SM_STATIC_PARAMS_1(params, STRING_MANAGER::integer);
			params[0].Int = maxMemberCount;
			answerGm(_Request, false, "GUILD_MAX_MEMBER_COUNT_INVITE", params);
			return false;
		}

		CCharacter *character = PlayerManager.getChar(_MemberId);
		if (character == NULL)
			return true;

		CGuildInvitationModule *invitation = NULL;
		if (character->getModuleParent().getModule(invitation))
		{
			SM_STATIC_PARAMS_1(params, STRING_MANAGER::player);
			params[0].setEIdAIAlias(character->getId(), CAIAliasTranslator::getInstance()->getAIAlias(character->getId()));
			answerGm(_Request, false, "GUILD_ALREADY_HAS_JOIN_PROPOSAL", params);
			return false;
		}
		return checkAllegiance(character->getAllegiance(), character->getOrganization());
	}

	void perform() NL_OVERRIDE;

private:
	bool checkAllegiance(const CGuild::TAllegiances &allegiance, uint32 organization)
	{
		PVP_CLAN::TPVPClan refusedClan;
		if (CGuild::mayJoin(_Guild->getAllegiance(), allegiance, organization, refusedClan))
			return true;

		_Request.answer(false, "CSR_GUILD_OTHER_ALLEGIANCE");
		return false;
	}

	void addOnline(CCharacter *character)
	{
		CGuildCharProxy proxy(character);
		if (!proxy.setGuildId(_GuildId))
		{
			_Request.answer(false, "CSR_GUILD_OTHER_ALLEGIANCE");
			return;
		}

		// message for all guild members about the new member
		SM_STATIC_PARAMS_1(params1, STRING_MANAGER::player);
		params1[0].setEIdAIAlias(proxy.getId(), CAIAliasTranslator::getInstance()->getAIAlias(proxy.getId()));
		_Guild->sendMessageToGuildMembers("GUILD_JOIN", params1);

		// message for the new member
		SM_STATIC_PARAMS_1(params2, STRING_MANAGER::string_id);
		params2[0].StringId = _Guild->getNameId();
		proxy.sendSystemMessage("GUILD_YOU_JOIN", params2);

		_Guild->newMember(proxy.getId());

		// ask the client to open it's guild interface
		PlayerManager.sendImpulseToClient(proxy.getId(), "GUILD:OPEN_GUILD_WINDOW");

		saveAction("");

		SM_STATIC_PARAMS_2(params3, STRING_MANAGER::player, STRING_MANAGER::string_id);
		params3[0] = params1[0];
		params3[1] = params2[0];
		answerGm(_Request, true, "CSR_GUILD_NEW_MEMBER", params3);
	}

	void addOffline()
	{
		// his login takes the guild from the member list
		CGuildMember *member = _Guild->newMember(_MemberId);
		IShardUnifierEvent::getInstance()->onUpdateCharGuild(_MemberId, _GuildId);
		saveAction("");

		// the message for an online member names a player: it would have no name for this one
		SM_STATIC_PARAMS_2(params, STRING_MANAGER::literal, STRING_MANAGER::literal);
		params[0].Literal.fromUtf8(_MemberName);
		params[1].Literal = CGuildGrade::toString(member->getGrade());
		answerGm(_Request, true, "CSR_GUILD_NEW_GRADE", params);
	}
};

/// Hands the save of an offline character to the action that adds him
class CGmAddMemberRecord : public IGmCharacterRecordCallback
{
public:
	explicit CGmAddMemberRecord(CGmAddMember *action) : _Action(action) {}

	void recordLoaded(CGmCharacterRecord *record, const std::string &text) NL_OVERRIDE
	{
		_Action->recordLoaded(record, text);
	}

private:
	CSmartPtr<CGmAddMember>	_Action;
};

//----------------------------------------------------------------------------
void CGmAddMember::perform()
{
	CCharacter *character = PlayerManager.getChar(_MemberId);
	if (character != NULL)
		addOnline(character);
	else
		CGmCharacterRecord::load(_MemberId, new CGmAddMemberRecord(this));
}

/// Kicks a member on or off line
class CGmRemoveMember : public CGmMemberAction
{
public:
	CGmRemoveMember(const CGmRequest &request, uint32 guildId, const std::string &guildName, const CEntityId &member, const std::string &memberName)
		: CGmMemberAction(request, guildId, guildName, member, memberName) {}

protected:
	bool check() NL_OVERRIDE
	{
		if (!CGmMemberAction::check())
			return false;

		// a guild keeps its leader, and it never gets empty here
		if (isOnlyLeader() || _Guild->getMemberCount() == 1)
		{
			_Request.answer(false, "CSR_GUILD_IS_LEADER");
			return false;
		}
		return true;
	}

	void perform() NL_OVERRIDE
	{
		if (PlayerManager.getChar(_MemberId) != NULL)
			CFameManager::getInstance().clearPlayerGuild(_Member->getIngameEId());
		else
			IShardUnifierEvent::getInstance()->onUpdateCharGuild(_MemberId, 0);

		_Guild->kickMember(_Member, _Request.Gm);
		saveAction("");

		SM_STATIC_PARAMS_2(params, STRING_MANAGER::literal, STRING_MANAGER::string_id);
		params[0].Literal.fromUtf8(_MemberName);
		params[1].StringId = _Guild->getNameId();
		answerGm(_Request, true, "CSR_GUILD_REMOVED_MEMBER", params);
	}
};

/// Changes the grade of a member
class CGmSetGrade : public CGmMemberAction
{
public:
	CGmSetGrade(const CGmRequest &request, uint32 guildId, const std::string &guildName, const CEntityId &member, const std::string &memberName, CGuildGrade::TGuildGrade grade)
		: CGmMemberAction(request, guildId, guildName, member, memberName), _Grade(grade) {}

protected:
	bool check() NL_OVERRIDE
	{
		if (!CGmMemberAction::check())
			return false;

		if (_Grade != CGuildGrade::Member && _Grade != CGuildGrade::Officer && _Grade != CGuildGrade::HighOfficer
			&& (_Grade != CGuildGrade::Leader || _Request.Request != 0))
		{
			_Request.answer(false, "CSR_GUILD_UNKNOWN_GRADE");
			return false;
		}
		if (_Member->getGrade() == _Grade)
		{
			answerMember(_Request, false, "CSR_GUILD_ALREADY_HAS_GRADE", _MemberName);
			return false;
		}
		if (isOnlyLeader())
		{
			_Request.answer(false, "CSR_GUILD_IS_LEADER");
			return false;
		}
		return true;
	}

	void perform() NL_OVERRIDE
	{
		const string oldGrade = CGuildGrade::toString(_Member->getGrade());
		const bool ok = _Guild->setMemberGrade(_Member, _Grade, _Request.Log, _Request.Gm);
		if (ok)
			saveAction(oldGrade + " -> " + CGuildGrade::toString(_Grade));
		_Request.answer(ok, "");
	}

private:
	CGuildGrade::TGuildGrade	_Grade;
};

/// Makes a member the leader and the old leader a member
class CGmSetLeader : public CGmMemberAction
{
public:
	CGmSetLeader(const CGmRequest &request, uint32 guildId, const std::string &guildName, const CEntityId &member, const std::string &memberName, const CEntityId &seenLeader)
		: CGmMemberAction(request, guildId, guildName, member, memberName), _SeenLeader(seenLeader) {}

protected:
	void getTargets(std::vector<CEntityId> &targets) const NL_OVERRIDE
	{
		CGmMemberAction::getTargets(targets);
		const CGuildMember *leader = _Guild->getLeader();
		if (leader != NULL)
			targets.push_back(leader->getId());
	}

	bool check() NL_OVERRIDE
	{
		if (!CGmMemberAction::check())
			return false;

		if (_Member->getGrade() == CGuildGrade::Leader)
		{
			answerMember(_Request, false, "CSR_GUILD_ALREADY_HAS_GRADE", _MemberName);
			return false;
		}

		// from now on it has to be the leader whose grade is asked
		const CGuildMember *leader = _Guild->getLeader();
		const CEntityId leaderId = leader != NULL ? leader->getId() : CEntityId(RYZOMID::player, 0, 0, 0);
		if (_SeenLeader == CEntityId::Unknown)
			_SeenLeader = leaderId;
		if (_SeenLeader.getShortId() != leaderId.getShortId())
		{
			_Request.answer(false, "GUILD_BAD_SESSION");
			return false;
		}

		return leader == NULL || checkState(leaderId);
	}

	void perform() NL_OVERRIDE
	{
		const string oldGrade = CGuildGrade::toString(_Member->getGrade());
		// the GM guild may have more leaders, they stay
		CGuildMember *oldLeader = _Guild->getLeader();
		if (oldLeader != NULL)
			_Guild->setMemberGrade(oldLeader, CGuildGrade::Member, _Request.Log, _Request.Gm);

		if (!_Guild->setMemberGrade(_Member, CGuildGrade::Leader, _Request.Log, _Request.Gm))
		{
			if (oldLeader != NULL)
				_Guild->setMemberGrade(oldLeader, CGuildGrade::Leader, _Request.Log, _Request.Gm);
			_Request.answer(false, "");
			return;
		}

		SM_STATIC_PARAMS_1(params, STRING_MANAGER::string_id);
		params[0].StringId = CEntityIdTranslator::getInstance()->getEntityNameStringId(_MemberId);
		_Guild->sendMessageToGuildMembers("GUILD_NEW_LEADER", params);

		const string leaderGrade = CGuildGrade::toString(CGuildGrade::Leader);
		saveAction(oldGrade + " -> " + leaderGrade);
		if (oldLeader != NULL)
			addToMemberHistory(oldLeader->getId(), getCharacterName(oldLeader->getId()), ": " + leaderGrade + " -> " + CGuildGrade::toString(CGuildGrade::Member));
		_Request.answer(true, "");
	}

private:
	CEntityId	_SeenLeader;
};

//----------------------------------------------------------------------------
static CGmInfoCell gradeCell(CGuildGrade::TGuildGrade grade)
{
	return CGmInfoCell::key("uiGuild" + CGuildGrade::toString(grade));
}

//----------------------------------------------------------------------------
static CGmInfoCell clanCell(PVP_CLAN::TPVPClan clan)
{
	// these keys have the number of the clan
	return CGmInfoCell::key(toString("uiFameAllegiance%u", (uint)clan));
}

//----------------------------------------------------------------------------
static void sendOverview(const CGmRequest &request, CCharacter *gm, CGuild *guild)
{
	uint32 onlineCount = 0;
	for (map<TCharacterId, CGuildMemberPD *>::iterator it = guild->getMembersBegin(); it != guild->getMembersEnd(); ++it)
	{
		if (isMemberOnline(EGS_PD_CAST<CGuildMember *>((*it).second)))
			++onlineCount;
	}

	vector<TGmInfoRow> rows;
	CGmWindow::addField(rows, "icon").push_back(CGmInfoCell::number(guild->getIcon()));
	CGmWindow::addField(rows, "description").push_back(CGmInfoCell::text(guild->getDescription().toUtf8()));

	CGuildMember *leader = guild->getLeader();
	if (leader != NULL)
	{
		TGmInfoRow &row = CGmWindow::addField(rows, "leader");
		row.push_back(CGmInfoCell::number((uint32)leader->getId().getShortId()));
		row.push_back(CGmInfoCell::text(getCharacterName(leader->getId())));
	}

	TGmInfoRow &members = CGmWindow::addField(rows, "members");
	members.push_back(CGmInfoCell::number(guild->getMemberCount()));
	members.push_back(CGmInfoCell::number(min(GuildMaxMemberCount.get(), MaxGuildDBMembers)));
	members.push_back(CGmInfoCell::number(onlineCount));

	CGmWindow::addField(rows, "money").push_back(CGmInfoCell::number(guild->getMoney()));
	// a guild of another shard has the ticks of that shard, no date can be made of them here
	const uint64 creationTime = ((uint64)guild->getCreationEra() << 32) | guild->getCreationDate();
	CGmWindow::addField(rows, "created").push_back(CGmInfoCell::date(guild->isProxy() ? 0 : (uint32)CGuildMember::getTimestamp(creationTime)));
	CGmWindow::addField(rows, "cult").push_back(clanCell(guild->getAllegiance().first));
	CGmWindow::addField(rows, "civilisation").push_back(clanCell(guild->getAllegiance().second));

	vector<TAIAlias> outposts;
	guild->getOwnedOutposts(outposts);
	for (uint i = 0; i < outposts.size(); ++i)
	{
		CSmartPtr<COutpost> outpost = COutpostManager::getInstance().getOutpostFromAlias(outposts[i]);
		if (outpost != NULL)
			CGmWindow::addField(rows, "outpost").push_back(CGmInfoCell::number(outpost->getSheet().asInt()));
	}

	TGmInfoRow &actions = CGmWindow::addField(rows, "may");
	if (mayEditGuild(gm, guild))
	{
		for (uint i = 0; i < NbGuildActions; ++i)
		{
			if (gmMay(gm, GuildActions[i][1]))
				actions.push_back(CGmInfoCell::text(GuildActions[i][0]));
		}
	}
	if (isTeamGuild(guild->getId()) && !gmMayEditTeamGuilds(gm))
		CGmWindow::addField(rows, "team").push_back(CGmInfoCell::number(1));
	// its chests and outposts are only known on its own shard
	if (guild->isProxy())
		CGmWindow::addField(rows, "proxy").push_back(CGmInfoCell::number(1));

	CGmWindow::sendSection(request, "overview", rows, vector<CGmInfoItem>());
}

//----------------------------------------------------------------------------
static void sendMembers(const CGmRequest &request, CGuild *guild)
{
	vector<TGmInfoRow> rows;
	vector<uint32> offlineIds;
	for (map<TCharacterId, CGuildMemberPD *>::iterator it = guild->getMembersBegin(); it != guild->getMembersEnd(); ++it)
	{
		CGuildMember *member = EGS_PD_CAST<CGuildMember *>((*it).second);
		EGS_PD_AST(member);
		const uint32 charId = (uint32)member->getId().getShortId();
		const bool online = isMemberOnline(member);
		if (!online)
			offlineIds.push_back(charId);

		TGmInfoRow row;
		row.push_back(CGmInfoCell::number(charId));
		row.push_back(CGmInfoCell::text(getCharacterName(member->getId())));
		row.push_back(gradeCell(member->getGrade()));
		row.push_back(CGmInfoCell::date(guild->isProxy() ? 0 : (uint32)member->getRealEnterTimestamp()));
		row.push_back(CGmInfoCell::number(online ? 1 : 0));
		row.push_back(CGmInfoCell::date(0));
		rows.push_back(row);
	}
	CGmWindow::sendSection(request, "members", rows, vector<CGmInfoItem>());

	if (!offlineIds.empty())
		CGmWindow::sendLastOnline(request, offlineIds);
}

//----------------------------------------------------------------------------
/// The slots a GM sees are those of the chest, the inventory of the guild has all chests in a row
static void sendItems(const CGmRequest &request, CCharacter *gm, CGuild *guild, uint8 chest)
{
	const uint32 firstSlot = chest * GuildChestSlots;
	vector<CGmInfoItem> items;
	for (uint32 slot = 0; slot < GuildChestSlots && firstSlot + slot < guild->getInventory()->getSlotCount(); ++slot)
	{
		const CGameItemPtr item = guild->getItem(firstSlot + slot);
		if (item == NULL)
			continue;
		items.push_back(CGmWindow::getItem(gm, item));
		items.back().Slot = slot;
	}

	TGmInfoRow row;
	row.push_back(CGmInfoCell::number(GuildChestSlots));
	row.push_back(gradeCell(guild->getChestViewGrade(chest)));
	row.push_back(gradeCell(guild->getChestPutGrade(chest)));
	row.push_back(gradeCell(guild->getChestGetGrade(chest)));
	CGmWindow::sendSection(request, "items", vector<TGmInfoRow>(1, row), items);
}

namespace GM_GUILD
{

//----------------------------------------------------------------------------
CGmRequest getTypedRequest(const std::string &action, const CGuild *guild, const CEntityId &gm, CLog *log)
{
	CGmRequest request(action, gm, log);
	request.Id = guild->getId();
	request.Name = guild->getName().toUtf8();
	return request;
}

//----------------------------------------------------------------------------
void addMember(const CGmRequest &request, uint32 guildId, const std::string &guildName, const std::string &playerName)
{
	CCharacter *gm = request.getGm();
	const TSessionId homeSessionId = gm != NULL ? gm->getHomeMainlandSessionId() : TSessionId(IService::getInstance()->getShardId());
	const string fullName = CShardNames::getInstance().makeFullNameFromRelative(homeSessionId, playerName);
	const CEntityId member = CEntityIdTranslator::getInstance()->getByEntity(ucstring::makeFromUtf8(fullName));

	// an unknown name is refused by the action, after the rights and the list of names were checked
	CSmartPtr<CGmMemberAction> action = new CGmAddMember(request, guildId, guildName, member, member == CEntityId::Unknown ? fullName : "");
	action->start();
}

//----------------------------------------------------------------------------
void removeMember(const CGmRequest &request, uint32 guildId, const std::string &guildName, const CEntityId &member, const std::string &memberName)
{
	CSmartPtr<CGmMemberAction> action = new CGmRemoveMember(request, guildId, guildName, member, memberName);
	action->start();
}

//----------------------------------------------------------------------------
void setGrade(const CGmRequest &request, uint32 guildId, const std::string &guildName, const CEntityId &member, const std::string &memberName, CGuildGrade::TGuildGrade grade)
{
	CSmartPtr<CGmMemberAction> action = new CGmSetGrade(request, guildId, guildName, member, memberName, grade);
	action->start();
}

//----------------------------------------------------------------------------
void setLeader(const CGmRequest &request, uint32 guildId, const std::string &guildName, const CEntityId &member, const std::string &memberName, const CEntityId &seenLeader)
{
	CSmartPtr<CGmMemberAction> action = new CGmSetLeader(request, guildId, guildName, member, memberName, seenLeader);
	action->start();
}

//----------------------------------------------------------------------------
void setDescription(const CGmRequest &request, uint32 guildId, const std::string &guildName, const ucstring &description)
{
	CGuild *guild = getEditableGuild(request, guildId, guildName);
	if (guild == NULL)
		return;

	const string refusal = CGuildManager::getInstance()->checkGuildDescription(description);
	if (!refusal.empty())
	{
		request.answer(false, refusal);
		return;
	}

	guild->setDescription(description);
	CGuildManager::getInstance()->saveGuild(guild);
	GM_HISTORY::addForGuild(request, guild, description.toUtf8());
	request.answer(true, "");
}

//----------------------------------------------------------------------------
void rename(const CGmRequest &request, uint32 guildId, const std::string &guildName, const ucstring &newName)
{
	CGuild *guild = getEditableGuild(request, guildId, guildName);
	if (guild == NULL)
		return;

	// the new name must not be that of a character
	if (!IShardUnifierEvent::getInstance()->isEidTranslatorInitilazed())
	{
		request.answer(false, "CSR_NOT_AVAILABLE");
		return;
	}
	const string refusal = CGuildManager::getInstance()->checkGuildName(newName, guild);
	if (!refusal.empty())
	{
		request.answer(false, refusal);
		return;
	}
	if (CGuildManager::getInstance()->isRenamePending(guildId))
	{
		request.answer(false, "GUILD_BAD_SESSION");
		return;
	}

	// renameResult needs the old name for the history
	CGmRequest pending = request;
	pending.Name = guildName;
	const uint32 requestId = CGmWindow::addPending(pending);
	if (!CGuildManager::getInstance()->askRename(guild, newName, requestId))
	{
		CGmWindow::removePending(requestId);
		request.answer(false, "CSR_NOT_AVAILABLE");
	}
}

//----------------------------------------------------------------------------
void renameResult(const CGmRequest &request, uint32 guildId, const ucstring &newName, bool ok, const std::string &text)
{
	CGuildManager::getInstance()->renameAnswered(guildId);
	if (!ok)
	{
		request.answer(false, text);
		return;
	}

	const CGuild *guild = CGuildManager::getInstance()->getGuildFromId(guildId);
	if (guild == NULL || guild->getName() != newName)
	{
		// dissolved meanwhile
		request.answer(false, "CSR_BAD_GUILD");
		return;
	}
	GM_HISTORY::addForGuild(request, guild, request.Name + " -> " + newName.toUtf8());
	request.answer(true, text);
}

//----------------------------------------------------------------------------
void sendSection(const CGmRequest &request, CGuild *guild, const std::string &section, const std::string &value)
{
	CCharacter *gm = request.getGm();
	if (gm == NULL)
		return;

	if (section == "overview")
	{
		sendOverview(request, gm, guild);
		return;
	}
	if (section == "members")
	{
		sendMembers(request, guild);
		return;
	}

	if (guild->isProxy())
	{
		request.answer(false, "GUILD_IS_PROXY");
		return;
	}

	// chest, slot, item id
	vector<string> fields;
	explode(value, string("\t"), fields);
	uint8 chest = 0;
	if (fields.empty() || !fromString(fields[0], chest) || chest >= GUILD_NB_CHESTS)
	{
		request.refuseMalformed();
		return;
	}
	if (section == "items")
	{
		sendItems(request, gm, guild, chest);
		return;
	}

	uint32 slot = 0;
	uint64 itemId = 0;
	if (section != "item" || fields.size() != 3 || !fromString(fields[1], slot) || !fromString(fields[2], itemId))
	{
		request.refuseMalformed();
		return;
	}
	CGameItemPtr item;
	if (slot < GuildChestSlots && chest * GuildChestSlots + slot < guild->getInventory()->getSlotCount())
		item = guild->getItem(chest * GuildChestSlots + slot);
	if (item == NULL || item->getItemId().getRawId() != itemId)
	{
		request.answer(false, "CSR_ITEM_GONE");
		return;
	}
	CGmWindow::sendItem(request, item, gm);
}

} // namespace GM_GUILD
