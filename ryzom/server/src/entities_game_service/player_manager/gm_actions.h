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

#ifndef RY_GM_ACTIONS_H
#define RY_GM_ACTIONS_H

#include "nel/misc/sheet_id.h"
#include "nel/misc/ucstring.h"
#include "gm_rights.h"

class COfflineEntityState;
struct CPetAnimal;

/// What a GM does to a character, by window or by typed command. Each function checks the rights of the GM and the state
/// of the character, then acts, writes the history and answers the request. A request of a window also has to have the
/// name that fits to the character.
namespace GM_PLAYER
{
	/// The mission is removed whatever its step is, also out of the histories when it was done
	const uint32 AnyMissionStep = 0xFFFFFFFF;

	/// The request of a typed command, with the name of the target
	CGmRequest getTypedRequest(const std::string &action, const NLMISC::CEntityId &target, const NLMISC::CEntityId &gm = NLMISC::CEntityId::Unknown);

	/// An action of the player window, with its value as in the request
	void request(const CGmRequest &request, const NLMISC::CEntityId &target, const std::string &value);

	/// The actions of the player window this GM may do now
	void getActions(CCharacter *gm, const NLMISC::CEntityId &target, std::vector<std::string> &actions);

	/// time in seconds
	void mute(const CGmRequest &request, const NLMISC::CEntityId &target, uint32 time);
	void unmute(const CGmRequest &request, const NLMISC::CEntityId &target);
	void muteUniverse(const CGmRequest &request, const NLMISC::CEntityId &target, uint32 time);
	void unmuteUniverse(const CGmRequest &request, const NLMISC::CEntityId &target);
	void root(const CGmRequest &request, const NLMISC::CEntityId &target, uint32 time);
	void unroot(const CGmRequest &request, const NLMISC::CEntityId &target);

	/// csr is the character the target comes to, or who goes to the target: the GM or, with /b and /c, another one.
	/// A target that is not in the game comes when it enters it.
	void summon(const CGmRequest &request, const NLMISC::CEntityId &target, CCharacter *csr);
	void dismiss(const CGmRequest &request, const NLMISC::CEntityId &target);
	/// typed, it asks for no grade
	void teleport(const CGmRequest &request, const NLMISC::CEntityId &target, CCharacter *csr);
	void kick(const CGmRequest &request, const NLMISC::CEntityId &target);

	/// Finishes a step of a mission, the first step of a mission is 1
	void advanceMission(const CGmRequest &request, const NLMISC::CEntityId &target, uint32 mission, uint32 step);
	void failMission(const CGmRequest &request, const NLMISC::CEntityId &target, uint32 mission, uint32 step);
	/// For the commands that work on a mission the GM monitors: guild is the one that has the mission, NULL for a mission
	/// of the character or its team
	void addMissionToHistory(const std::string &action, const NLMISC::CEntityId &gm, CCharacter *character, CGuild *guild, uint32 mission, bool isDone);
	/// step is 0 for a finished mission. True when it is removed.
	bool removeMission(const CGmRequest &request, const NLMISC::CEntityId &target, uint32 mission, uint32 step);

	/// Refused when the slot has another animal than that of the ticket, or a dead one. True when it is done.
	bool setAnimalSatiety(const CGmRequest &request, const NLMISC::CEntityId &target, uint32 slot, const NLMISC::CSheetId &ticket, float satiety);
	void allowSummonAnimal(const CGmRequest &request, const NLMISC::CEntityId &target, uint32 slot, const NLMISC::CSheetId &ticket);
	/// Where an animal stands or lies, or the exit of its stable. False for one in a bag or not in the world.
	bool getAnimalPlace(const CPetAnimal &animal, COfflineEntityState &place);
	/// The GM goes to the animal, a dead one too
	void teleportToAnimal(const CGmRequest &request, const NLMISC::CEntityId &target, uint32 slot, const NLMISC::CSheetId &ticket, CCharacter *gm);

	/// The SU renames the character
	void rename(const CGmRequest &request, const NLMISC::CEntityId &target, const ucstring &newName);
	void renameResult(const CGmRequest &request, const NLMISC::CEntityId &target, const ucstring &newName, bool ok, const std::string &text);
}

#endif // RY_GM_ACTIONS_H
