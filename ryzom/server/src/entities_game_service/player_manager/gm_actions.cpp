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
#include "gm_actions.h"

#include "nel/misc/algo.h"
#include "nel/misc/eid_translator.h"
#include "game_share/gm_info.h"
#include "game_share/tick_event_handler.h"

#include "guild_manager/gm_guild_actions.h"
#include "mission_manager/mission_event.h"
#include "mission_manager/mission_manager.h"
#include "mission_manager/mission_queue_manager.h"
#include "mission_manager/mission_step_queue.h"
#include "mission_manager/mission_template.h"
#include "modules/shard_unifier_client.h"
#include "player_manager/character.h"
#include "player_manager/gm_history.h"
#include "player_manager/gm_tp_pending_command.h"
#include "player_manager/gm_window.h"
#include "player_manager/player_manager.h"
#include "primitives_parser.h"
#include "stables/stable.h"
#include "zone_manager.h"

using namespace std;
using namespace NLMISC;

/// the actions of the player window with the typed command whose privilege they need
static const struct
{
	const char *	Action;
	const char *	Command;
	bool			NeedsReason;
}
PlayerActions[] =
{
	{ "mute",			"mute",					true },
	{ "unmute",			"unmute",				false },
	{ "muteUniverse",	"muteUniverse",			true },
	{ "unmuteUniverse",	"unmuteUniverse",		false },
	{ "root",			"root",					true },
	{ "unroot",			"unroot",				false },
	{ "summon",			"summon",				false },
	{ "dismiss",		"dismiss",				false },
	{ "teleport",		"teleport",				false },
	{ "kick",			"kickPlayer",			true },
	{ "advanceMission",	"progressMission",		false },
	{ "failMission",	"failMission",			false },
	{ "removeMission",	"removeMission",		false },
	{ "feedAnimal",		"setPetAnimalSatiety",	false },
	{ "allowSummon",	"allowSummonPet",		false },
	{ "teleportToAnimal",	"teleport",			false },
	{ "rename",			"renamePlayer",			false },
};
static const uint NbPlayerActions = sizeof(PlayerActions) / sizeof(PlayerActions[0]);

//-----------------------------------------------
static bool mayDoAction(CCharacter *gm, const string &action)
{
	for (uint i = 0; i < NbPlayerActions; ++i)
	{
		if (action == PlayerActions[i].Action)
			return gmMay(gm, PlayerActions[i].Command);
	}
	return false;
}

//-----------------------------------------------
/// answer with a system message about the character of the request
static void answerName(const CGmRequest &request, const string &msgName)
{
	if (request.Gm == CEntityId::Unknown)
	{
		request.answer(false, msgName);
		return;
	}
	SM_STATIC_PARAMS_1(params, STRING_MANAGER::literal);
	params[0].Literal.fromUtf8(request.Name);
	CCharacter::sendDynamicSystemMessage(request.Gm, msgName, params);
	request.answer(false, "");
}

//-----------------------------------------------
/// False when the GM left the game or may not do this, or when it could not be written down
static bool checkRequest(const CGmRequest &request)
{
	if (request.Gm != CEntityId::Unknown)
	{
		CCharacter *gm = request.getGm();
		if (gm == NULL)
			return false;
		// the privilege of a typed command was checked when it was typed
		if (request.Request != 0 && !mayDoAction(gm, request.Action))
		{
			request.refuse();
			return false;
		}
	}
	if (!GM_HISTORY::isAvailable())
	{
		request.answer(false, "CSR_NOT_AVAILABLE");
		return false;
	}
	return true;
}

//-----------------------------------------------
/// False when the id has another name than the one the GM saw
static bool checkName(const CGmRequest &request, const CEntityId &target)
{
	// a typed command found the character by its name
	if (request.Request == 0)
		return true;
	// without the complete list of names no name can be compared with an id
	if (!IShardUnifierEvent::getInstance()->isEidTranslatorInitilazed())
	{
		request.answer(false, "CSR_NOT_AVAILABLE");
		return false;
	}
	if (request.Name.empty() || CEntityIdTranslator::getInstance()->getByEntity(target).toUtf8() != request.Name)
	{
		answerName(request, "CSR_UNKNOWN_PLAYER");
		return false;
	}
	return true;
}

//-----------------------------------------------
/// The character when the GM may act on it now. Else he is told why, and NULL is returned.
static CCharacter *getOnlineTarget(const CGmRequest &request, const CEntityId &targetId, bool compareGrades = true)
{
	if (!checkRequest(request))
		return NULL;

	CCharacter *target = PlayerManager.getChar(targetId);
	if (target == NULL)
	{
		// the same for a character that does not exist and for one on another shard: its grade is not known here
		answerName(request, "CSR_OFFLINE_PLAYER");
		return NULL;
	}
	// nobody needs a grade for himself: a player can use an item that runs such a command
	if (compareGrades && request.Gm != CEntityId::Unknown && request.Gm.getShortId() != targetId.getShortId() && !PlayerManager.hasBetterCSRGrade(request.Gm, targetId))
	{
		request.refuse();
		return NULL;
	}
	if (getGmCharacterState(targetId) != GmCharacterOn)
	{
		request.answer(false, "CSR_PLAYER_BETWEEN");
		return NULL;
	}
	return checkName(request, targetId) ? target : NULL;
}

//-----------------------------------------------
static void addToHistory(const CGmRequest &request, const CEntityId &target, const string &values = string())
{
	GM_HISTORY::addForCharacter(request, target, request.Name, values);
}

/// A character without hit points is not teleported. False then, and the GM is told.
static bool checkAlive(const CGmRequest &request, CCharacter *character)
{
	if (character->currentHp() > 0)
		return true;
	request.answer(false, "CSR_PLAYER_DYING");
	return false;
}

//-----------------------------------------------
/// Where a character stands, or arrives: during a teleport he is nowhere. False between the two, and the GM is told.
static bool getPlace(const CGmRequest &request, CCharacter *character, COfflineEntityState &place)
{
	if (character->teleportInProgress())
	{
		place.X = character->getTpCoordinate().X;
		place.Y = character->getTpCoordinate().Y;
		place.Z = character->getTpCoordinate().Z;
		place.Heading = character->getTpCoordinate().Heading;
	}
	else
	{
		place.X = character->getState().X;
		place.Y = character->getState().Y;
		place.Z = character->getState().Z;
		place.Heading = character->getState().Heading;
	}
	if (place.X > 0 && place.Y < 0)
		return true;
	request.answer(false, "CSR_PLAYER_BETWEEN");
	return false;
}

//-----------------------------------------------
static void goTo(CCharacter *csr, sint32 x, sint32 y, sint32 z, bool useHeading, float heading)
{
	csr->allowNearPetTp();
	csr->teleportCharacter(x, y, z, true, useHeading, heading);
	CContinent * continent = CZoneManager::getInstance().getContinent(x, y);
	if (continent != NULL)
	{
		csr->getRespawnPoints().addDefaultRespawnPoint( CONTINENT::TContinent(continent->getId()) );
	}
}

//-----------------------------------------------
/// Something that is also done to a character that is not in the game: the SU knows the grade of its account. When the
/// answer is there, everything is checked again.
class CGmOfflineAction : public IGmGradeCallback
{
public:
	CGmOfflineAction(const CGmRequest &request, const CEntityId &target) : _Request(request), _TargetId(target) {}

	void start()
	{
		if (!check())
			return;
		if (_Request.Gm == CEntityId::Unknown)
			perform();
		else
			gmCheckGrades(_Request.getGm(), vector<CEntityId>(1, _TargetId), this);
	}

	void gradesChecked(CCharacter *gm, bool allowed) NL_OVERRIDE
	{
		if (!allowed || (_Request.Request != 0 && !gmMaySeeCharacter(gm, _TargetId)))
			_Request.refuse();
		else if (check())
			perform();
	}

	void gradesUnknown(CCharacter *gm) NL_OVERRIDE
	{
		_Request.answer(false, "CSR_NOT_AVAILABLE");
	}

protected:
	virtual void perform() = 0;

	CGmRequest	_Request;
	CEntityId	_TargetId;

private:
	bool check() const
	{
		return checkRequest(_Request) && checkName(_Request, _TargetId);
	}
};

//-----------------------------------------------
static void summonOnline(const CGmRequest &request, const CEntityId &targetId, const COfflineEntityState &csrState)
{
	CCharacter *target = getOnlineTarget(request, targetId);
	COfflineEntityState state;
	if (target == NULL || !checkAlive(request, target) || !getPlace(request, target, state))
		return;

	PlayerManager.addSummonnedUser( target->getEntityRowId(), state );

	state.X = csrState.X + sint32 (cos (csrState.Heading) * 2000);
	state.Y = csrState.Y + sint32 (sin (csrState.Heading) * 2000);
	state.Z = csrState.Z;
	state.Heading = csrState.Heading + (float)NLMISC::Pi;
	if ( state.Heading >= (float)NLMISC::Pi )
		state.Heading -= 2* (float)NLMISC::Pi;

	target->allowNearPetTp();
	target->tpWanted( state.X, state.Y, state.Z, true, state.Heading );

	addToHistory(request, targetId);
	request.answer(true, "");
}

class CGmOfflineSummon : public CGmOfflineAction
{
public:
	CGmOfflineSummon(const CGmRequest &request, const CEntityId &target, const COfflineEntityState &csrState)
		: CGmOfflineAction(request, target), _CsrState(csrState) {}

protected:
	void perform() NL_OVERRIDE
	{
		switch (getGmCharacterState(_TargetId))
		{
		case GmCharacterOn:
			// he came online meanwhile
			summonOnline(_Request, _TargetId, _CsrState);
			break;
		case GmCharacterBetween:
			_Request.answer(false, "CSR_PLAYER_BETWEEN");
			break;
		case GmCharacterAbroad:
			_Request.answer(false, "CSR_PLAYER_ABROAD");
			break;
		case GmCharacterOff:
			CGmTpPendingCommand::getInstance()->addTpPendingforCharacter( _TargetId, _CsrState );
			addToHistory(_Request, _TargetId);
			_Request.answer(true, "CSR_PENDING_CHARACTER_LOG");
			break;
		}
	}

private:
	COfflineEntityState _CsrState;
};

class CGmRename : public CGmOfflineAction
{
public:
	CGmRename(const CGmRequest &request, const CEntityId &target, const ucstring &newName)
		: CGmOfflineAction(request, target), _NewName(newName) {}

protected:
	void perform() NL_OVERRIDE
	{
		const uint32 requestId = CGmWindow::addPending(_Request);
		if (!IShardUnifierEvent::getInstance()->csrRenameCharacter(requestId, (uint32)_TargetId.getShortId(), ucstring::makeFromUtf8(_Request.Name), _NewName))
		{
			CGmWindow::removePending(requestId);
			_Request.answer(false, "CSR_NOT_AVAILABLE");
		}
	}

private:
	ucstring _NewName;
};

//-----------------------------------------------
/// The tick at which a mute or root ends. False when the time is out of range, and the GM is told.
static bool getPenaltyEnd(const CGmRequest &request, uint32 time, TGameCycle &endDate)
{
	if (time < GM_INFO::MinPenaltyTime || time > GM_INFO::MaxPenaltyTime)
	{
		request.answer(false, "CSR_BAD_DURATION");
		return false;
	}
	endDate = TGameCycle(time / CTickEventHandler::getGameTimeStep() + CTickEventHandler::getGameCycle());
	return true;
}

//-----------------------------------------------
static string penaltyValue(uint32 time)
{
	return toString("%u s", time);
}

//-----------------------------------------------
/// The mission of the character itself when it is still at this step, NULL when the GM has to look again
static CMission *getMissionAtStep(CCharacter *target, uint32 alias, uint32 step)
{
	CMission *mission = target->getMission(alias);
	if (mission == NULL)
		return NULL;
	if (mission->getFinished())
		return step == 0 ? mission : NULL;
	return mission->getSteps(step) != NULL ? mission : NULL;
}

//-----------------------------------------------
/// a mission that is finished and still in the journal has nothing left to advance or to fail
static CMission *getOpenMission(const CGmRequest &request, CCharacter *target, uint32 alias, uint32 step)
{
	CMission *mission = getMissionAtStep(target, alias, step);
	if (mission != NULL && !mission->getFinished())
		return mission;
	request.answer(false, "CSR_BAD_MISSION");
	return NULL;
}

//-----------------------------------------------
static string missionValue(uint32 alias, uint32 step)
{
	const string value = CAIAliasTranslator::getInstance()->getMissionNameFromUniqueId(alias) + " " + CPrimitivesParser::aliasToString(alias);
	return step == 0 || step == GM_PLAYER::AnyMissionStep ? value : value + toString(", %u", step);
}

//-----------------------------------------------
/// in the history, behind a mission whose step was not finished
static const char * const FailedSuffix = ": failed";

//-----------------------------------------------
/// False when the slot has not this animal or it is dead, and the GM is told
static bool checkAnimal(const CGmRequest &request, CCharacter *target, uint32 slot, const CSheetId &ticket, bool mayBeDead = false)
{
	const vector<CPetAnimal> &animals = target->getPlayerPets();
	if (slot < animals.size() && animals[slot].PetStatus != CPetAnimal::not_present
		&& (mayBeDead || animals[slot].PetStatus != CPetAnimal::death) && animals[slot].TicketPetSheetId == ticket)
		return true;
	request.answer(false, "CSR_BAD_ANIMAL");
	return false;
}

//-----------------------------------------------
static string animalValue(uint32 slot, const CSheetId &ticket)
{
	return toString("%u ", slot + 1) + ticket.toString();
}


namespace GM_PLAYER
{

//-----------------------------------------------
CGmRequest getTypedRequest(const string &action, const CEntityId &target, const CEntityId &gm)
{
	CGmRequest request(action, gm);
	request.Id = (uint32)target.getShortId();
	request.Name = CEntityIdTranslator::getInstance()->getByEntity(target).toUtf8();
	return request;
}

//-----------------------------------------------
void mute(const CGmRequest &request, const CEntityId &target, uint32 time)
{
	TGameCycle endDate;
	if (getOnlineTarget(request, target) == NULL || !getPenaltyEnd(request, time, endDate))
		return;
	PlayerManager.addGMMute( request.Gm, target, endDate );
	addToHistory(request, target, penaltyValue(time));
	request.answer(true, "");
}

//-----------------------------------------------
void unmute(const CGmRequest &request, const CEntityId &target)
{
	if (getOnlineTarget(request, target) == NULL)
		return;
	const bool wasMuted = PlayerManager.removeGMMute( request.Gm, target );
	if (wasMuted)
		addToHistory(request, target);
	request.answer(wasMuted, "");
}

//-----------------------------------------------
void muteUniverse(const CGmRequest &request, const CEntityId &target, uint32 time)
{
	TGameCycle endDate;
	if (getOnlineTarget(request, target) == NULL || !getPenaltyEnd(request, time, endDate))
		return;
	PlayerManager.muteUniverse( request.Gm, endDate, target );
	addToHistory(request, target, penaltyValue(time));
	request.answer(true, "");
}

//-----------------------------------------------
void unmuteUniverse(const CGmRequest &request, const CEntityId &target)
{
	if (getOnlineTarget(request, target) == NULL)
		return;
	const bool wasMuted = PlayerManager.unmuteUniverse( request.Gm, target );
	if (wasMuted)
		addToHistory(request, target);
	request.answer(wasMuted, "");
}

//-----------------------------------------------
void root(const CGmRequest &request, const CEntityId &target, uint32 time)
{
	TGameCycle endDate;
	if (getOnlineTarget(request, target) == NULL || !getPenaltyEnd(request, time, endDate))
		return;
	PlayerManager.addGMRoot( request.Gm, target, endDate );
	addToHistory(request, target, penaltyValue(time));
	request.answer(true, "");
}

//-----------------------------------------------
void unroot(const CGmRequest &request, const CEntityId &target)
{
	if (getOnlineTarget(request, target) == NULL)
		return;
	const bool wasRooted = PlayerManager.removeGMRoot( request.Gm, target );
	if (wasRooted)
		addToHistory(request, target);
	request.answer(wasRooted, "");
}

//-----------------------------------------------
void summon(const CGmRequest &request, const CEntityId &target, CCharacter *csr)
{
	COfflineEntityState state;
	if (!getPlace(request, csr, state))
		return;

	if (getGmCharacterState(target) == GmCharacterOn)
	{
		summonOnline(request, target, state);
		return;
	}
	CSmartPtr<CGmOfflineAction> action = new CGmOfflineSummon(request, target, state);
	action->start();
}

//-----------------------------------------------
void dismiss(const CGmRequest &request, const CEntityId &targetId)
{
	CCharacter *target = getOnlineTarget(request, targetId);
	if (target == NULL)
		return;

	COfflineEntityState state;
	if ( !PlayerManager.getDismissCoords( target->getEntityRowId(), state ) )
	{
		request.answer(false, "CSR_NOT_SUMMONED");
		return;
	}
	if (!checkAlive(request, target))
		return;
	target->allowNearPetTp();
	target->tpWanted( state.X, state.Y, state.Z, true, state.Heading );
	CContinent * cont = CZoneManager::getInstance().getContinent(state.X, state.Y);
	if ( cont )
	{
		target->getRespawnPoints().addDefaultRespawnPoint( CONTINENT::TContinent(cont->getId()) );
	}
	PlayerManager.removeSummonedUser( target->getEntityRowId() );

	addToHistory(request, targetId);
	request.answer(true, "");
}

//-----------------------------------------------
void teleport(const CGmRequest &request, const CEntityId &targetId, CCharacter *csr)
{
	CCharacter *target = getOnlineTarget(request, targetId, request.Request != 0);
	COfflineEntityState place;
	if (target == NULL || !checkAlive(request, csr) || !getPlace(request, target, place))
		return;

	float heading = place.Heading;
	sint32 x = place.X + sint32 (cos (place.Heading) * 2000);
	sint32 y = place.Y + sint32 (sin (place.Heading) * 2000);
	sint32 z = place.Z;
	heading += (float)NLMISC::Pi;
	if ( heading >= (float)NLMISC::Pi )
		heading -= 2* (float)NLMISC::Pi;

	goTo(csr, x, y, z, true, heading);
	addToHistory(request, targetId);
	request.answer(true, "");
}

//-----------------------------------------------
void kick(const CGmRequest &request, const CEntityId &target)
{
	if (getOnlineTarget(request, target) == NULL)
		return;
	const uint32 userId = PlayerManager.getPlayerId(target);
	if (request.Gm != CEntityId::Unknown && PlayerManager.getPlayerId(request.Gm) == userId)
	{
		request.answer(false, "CSR_BAD_TARGET");
		return;
	}
	PlayerManager.forceDisconnectUser(userId);

	addToHistory(request, target);
	request.answer(true, "");
}

//-----------------------------------------------
void advanceMission(const CGmRequest &request, const CEntityId &targetId, uint32 alias, uint32 step)
{
	CCharacter *target = getOnlineTarget(request, targetId);
	CMission *mission = target != NULL ? getOpenMission(request, target, alias, step) : NULL;
	if (mission == NULL)
		return;

	CMissionTemplate *templ = CMissionManager::getInstance()->getTemplate(mission->getTemplateId());
	if (templ == NULL || step > templ->Steps.size())
	{
		request.answer(false, "CSR_BAD_MISSION");
		return;
	}
	const uint32 queueId = dynamic_cast<CMissionStepQueueStart *>(templ->Steps[step - 1]) != NULL ? mission->getWaitingQueueId() : 0;

	// an event takes one off a counter, which can be a sum of money
	uint nbCounters = 0;
	EGSPD::CActiveStepPD *activeStep = mission->getSteps(step);
	for (map<uint32, EGSPD::CActiveStepStatePD>::iterator it = activeStep->getStatesBegin(); it != activeStep->getStatesEnd(); ++it)
	{
		if ((*it).second.getState() != 0)
		{
			(*it).second.setState(1);
			++nbCounters;
		}
	}

	CMissionEventDebug event;
	list<CMissionEvent *> eventList;
	bool isDone = false;
	// processEvent needs the step to be there: a failure action can take the mission away
	for (uint i = 0; i < nbCounters && getMissionAtStep(target, alias, step) != NULL; ++i)
	{
		eventList.push_front(&event);
		isDone = target->processMissionStepUserEvent(eventList, alias, step);
		eventList.pop_front();
	}
	target->processMissionEventList(eventList, true, CAIAliasTranslator::Invalid);

	// he does not wait any more, his place in the queue would hold up the others
	mission = target->getMission(alias);
	if (queueId != 0 && mission != NULL && mission->getWaitingQueueId() != 0)
	{
		// the id of the player in the game: the message that closes his dialog goes to its frontend service
		CMissionQueueManager::getInstance()->removePlayerFromQueue(target->getId(), queueId);
		if (mission->getWaitingQueueId() == queueId)
			mission->setWaitingQueueId(0);
	}

	// an action of the step can fail, as with a full bag, and the mission with it
	addToHistory(request, targetId, missionValue(alias, step) + (isDone ? "" : FailedSuffix));
	request.answer(isDone, isDone ? "" : "CSR_MISSION_STEP_FAILED");
}

//-----------------------------------------------
void failMission(const CGmRequest &request, const CEntityId &targetId, uint32 alias, uint32 step)
{
	CCharacter *target = getOnlineTarget(request, targetId);
	CMission *mission = target != NULL ? getOpenMission(request, target, alias, step) : NULL;
	if (mission == NULL)
		return;
	mission->onFailure(true);
	addToHistory(request, targetId, missionValue(alias, step));
	request.answer(true, "");
}

//-----------------------------------------------
void addMissionToHistory(const string &action, const CEntityId &gm, CCharacter *character, CGuild *guild, uint32 alias, bool isDone)
{
	const string value = missionValue(alias, 0) + (isDone ? "" : FailedSuffix);
	if (guild != NULL)
		GM_HISTORY::addForGuild(GM_GUILD::getTypedRequest(action, guild, gm), guild, value);
	else if (character != NULL)
		addToHistory(getTypedRequest(action, character->getId(), gm), character->getId(), value);
}

//-----------------------------------------------
bool removeMission(const CGmRequest &request, const CEntityId &targetId, uint32 alias, uint32 step)
{
	CCharacter *target = getOnlineTarget(request, targetId);
	if (target == NULL)
		return false;
	// a typed command also takes a mission that was done out of the histories
	const bool isThere = step == AnyMissionStep ? target->getMission(alias) != NULL || target->getMissionHistories().count(alias) != 0
		: getMissionAtStep(target, alias, step) != NULL;
	if (!isThere)
	{
		request.answer(false, "CSR_BAD_MISSION");
		return false;
	}
	target->removeMission(alias, 0);
	target->removeMissionFromHistories(alias);
	addToHistory(request, targetId, missionValue(alias, step));
	request.answer(true, "");
	return true;
}

//-----------------------------------------------
bool setAnimalSatiety(const CGmRequest &request, const CEntityId &targetId, uint32 slot, const CSheetId &ticket, float satiety)
{
	CCharacter *target = getOnlineTarget(request, targetId);
	if (target == NULL || !checkAnimal(request, target, slot, ticket))
		return false;
	target->setAnimalSatiety(slot, satiety);
	addToHistory(request, targetId, animalValue(slot, ticket));
	request.answer(true, "");
	return true;
}

//-----------------------------------------------
void allowSummonAnimal(const CGmRequest &request, const CEntityId &targetId, uint32 slot, const CSheetId &ticket)
{
	CCharacter *target = getOnlineTarget(request, targetId);
	if (target == NULL || !checkAnimal(request, target, slot, ticket))
		return;
	target->petTpAllowed(slot, true);
	addToHistory(request, targetId, animalValue(slot, ticket));
	request.answer(true, "");
}

//-----------------------------------------------
bool getAnimalPlace(const CPetAnimal &animal, COfflineEntityState &place)
{
	place.X = animal.Landscape_X;
	place.Y = animal.Landscape_Y;
	place.Z = animal.Landscape_Z;
	CStable::TStableData stable;
	if (animal.PetStatus == CPetAnimal::stable && CStable::getInstance()->getStableData((uint16)animal.StableId, stable))
	{
		place.X = stable.StableExitX;
		place.Y = stable.StableExitY;
		place.Z = stable.StableExitZ;
	}
	const bool inWorld = animal.PetStatus == CPetAnimal::stable || animal.PetStatus == CPetAnimal::death
		|| (animal.PetStatus == CPetAnimal::landscape && !animal.IsInBag);
	return inWorld && place.X > 0 && place.Y < 0;
}

//-----------------------------------------------
void teleportToAnimal(const CGmRequest &request, const CEntityId &targetId, uint32 slot, const CSheetId &ticket, CCharacter *gm)
{
	CCharacter *target = getOnlineTarget(request, targetId);
	if (target == NULL || !checkAnimal(request, target, slot, ticket, true) || !checkAlive(request, gm))
		return;
	COfflineEntityState place;
	if (!getAnimalPlace(target->getPlayerPets()[slot], place))
	{
		request.answer(false, "CSR_BAD_ANIMAL");
		return;
	}
	goTo(gm, place.X, place.Y, place.Z, false, 0.f);
	addToHistory(request, targetId, animalValue(slot, ticket));
	request.answer(true, "");
}

//-----------------------------------------------
void rename(const CGmRequest &request, const CEntityId &target, const ucstring &newName)
{
	CSmartPtr<CGmOfflineAction> action = new CGmRename(request, target, newName);
	action->start();
}

//-----------------------------------------------
void renameResult(const CGmRequest &request, const CEntityId &target, const ucstring &newName, bool ok, const string &text)
{
	if (ok)
		addToHistory(request, target, request.Name + " -> " + newName.toUtf8());
	request.answer(ok, text);
}

//-----------------------------------------------
void getActions(CCharacter *gm, const CEntityId &target, vector<string> &actions)
{
	const TGmCharacterState state = getGmCharacterState(target);
	for (uint i = 0; i < NbPlayerActions; ++i)
	{
		const string action = PlayerActions[i].Action;
		if (state != GmCharacterOn && action != "rename" && (state != GmCharacterOff || action != "summon"))
			continue;
		if (action == "kick" && PlayerManager.getPlayerId(gm->getId()) == PlayerManager.getPlayerId(target))
			continue;
		if (gmMay(gm, PlayerActions[i].Command))
			actions.push_back(action);
	}
}

//-----------------------------------------------
void request(const CGmRequest &request, const CEntityId &target, const string &value)
{
	const string &action = request.Action;
	uint actionIndex = 0;
	while (actionIndex < NbPlayerActions && action != PlayerActions[actionIndex].Action)
		++actionIndex;
	if (actionIndex == NbPlayerActions || (PlayerActions[actionIndex].NeedsReason && request.Reason.empty()))
	{
		request.refuseMalformed();
		return;
	}

	CCharacter *gm = request.getGm();
	if (action == "unmute")
		unmute(request, target);
	else if (action == "unmuteUniverse")
		unmuteUniverse(request, target);
	else if (action == "unroot")
		unroot(request, target);
	else if (action == "summon")
		summon(request, target, gm);
	else if (action == "dismiss")
		dismiss(request, target);
	else if (action == "teleport")
		teleport(request, target, gm);
	else if (action == "kick")
		kick(request, target);
	else if (action == "rename")
		rename(request, target, ucstring::makeFromUtf8(value));
	else if (action == "mute" || action == "muteUniverse" || action == "root")
	{
		// a time that is no number is out of range too
		uint32 time;
		fromString(value, time);
		if (action == "mute")
			mute(request, target, time);
		else if (action == "muteUniverse")
			muteUniverse(request, target, time);
		else
			root(request, target, time);
	}
	else
	{
		// mission and step, or slot and ticket of an animal
		vector<string> fields;
		explode(value, string("\t"), fields);
		uint32 first, second;
		if (fields.size() != 2 || !fromString(fields[0], first) || !fromString(fields[1], second) || second == AnyMissionStep)
			request.refuseMalformed();
		else if (action == "advanceMission")
			advanceMission(request, target, first, second);
		else if (action == "failMission")
			failMission(request, target, first, second);
		else if (action == "removeMission")
			removeMission(request, target, first, second);
		else if (action == "feedAnimal")
			// more than the animal can have is its maximum
			setAnimalSatiety(request, target, first, CSheetId(second), numeric_limits<float>::max());
		else if (action == "allowSummon")
			allowSummonAnimal(request, target, first, CSheetId(second));
		else
			teleportToAnimal(request, target, first, CSheetId(second), gm);
	}
}

} // namespace GM_PLAYER
