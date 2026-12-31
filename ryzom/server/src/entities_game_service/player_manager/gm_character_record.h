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

#ifndef RY_GM_CHARACTER_RECORD_H
#define RY_GM_CHARACTER_RECORD_H

#include "nel/misc/smart_ptr.h"
#include "game_share/file_description_container.h"
#include "game_share/inventories.h"
#include "game_share/persistent_data.h"
#include "game_share/pvp_clan.h"
#include "far_position_stack.h"
#include "entity_structure/statistic.h"
#include "game_item_manager/game_item.h"
#include "player_manager/character.h"

#include <map>
#include <string>
#include <vector>

class IGmCharacterRecordCallback;

/// What the GM windows show of a character, read from its save record. The character itself is never built for that: its
/// loading has side effects.
class CGmCharacterRecord : public NLMISC::CRefCount
{
public:
	struct CScore
	{
		CScore() : Current(0), Max(0) {}
		DECLARE_PERSISTENCE_APPLY_METHOD

		sint32	Current;
		sint32	Max;
	};

	struct CFameEntry
	{
		CFameEntry() : Fame(0) {}
		DECLARE_PERSISTENCE_APPLY_METHOD

		sint32	Fame;
	};

	struct CPickedMission
	{
		CPickedMission() : Giver(0), Finished(false), MissionSuccess(true) {}
		DECLARE_PERSISTENCE_APPLY_METHOD

		uint32				Giver;
		bool				Finished;
		bool				MissionSuccess;	// false for a finished mission that failed
		std::vector<uint32>	Steps;		// active steps, the first step of a mission is 1
	};

	struct CItem
	{
		CItem() : Inventory(INVENTORIES::UNDEFINED), Slot(0), RefInventory(INVENTORIES::UNDEFINED) {}

		bool isWorn() const { return RefInventory == INVENTORIES::handling || RefInventory == INVENTORIES::equipment; }

		CGameItemPtr			Item;
		INVENTORIES::TInventory	Inventory;
		uint32					Slot;
		INVENTORIES::TInventory	RefInventory;	// an item of the bag that is worn: handling or equipment
	};

	~CGmCharacterRecord();

	/// The record of a character in the game. Its items are those of the character: do not keep this record.
	static NLMISC::CSmartPtr<CGmCharacterRecord> read(CCharacter *character);
	/// Loads the save of a character that is not in the game
	static void load(const NLMISC::CEntityId &character, IGmCharacterRecordCallback *callback);
	/// Reads the content of a save file, NULL when it is damaged
	static NLMISC::CSmartPtr<CGmCharacterRecord> readSave(const CFileDescription &fileDescription, NLMISC::IStream &dataStream);

	/// Number of slots of an inventory a GM may look at, 0 for all others
	static uint32 getSlotCount(INVENTORIES::TInventory inventory);
	/// NULL when the slot is empty
	const CItem *getItem(INVENTORIES::TInventory inventory, uint32 slot) const;

	DECLARE_PERSISTENCE_APPLY_METHOD

	uint32									SaveDate;		// 0 for a character in the game
	uint64									Money;
	uint32									Organization;
	PVP_CLAN::TPVPClan						DeclaredCult;
	PVP_CLAN::TPVPClan						DeclaredCiv;
	std::string								Title;
	std::string								Race;
	uint8									Gender;
	sint32									X;
	sint32									Y;
	CSkills									Skills;
	std::map<std::string, CScore>			Scores;
	std::map<NLMISC::CSheetId, CFameEntry>	Fames;
	std::map<uint32, CPickedMission>		Missions;		// by alias
	std::map<std::string, std::string>		CustomMissionsTexts;
	std::map<uint32, CPetAnimal>			Animals;		// by slot
	std::vector<CItem>						Items;

private:
	explicit CGmCharacterRecord(bool ownItems);

	void addInventory(const CInventoryPtr &inventory);
	void applyInventory(CPersistentDataRecord &pdr, INVENTORIES::TInventory inventory);

	bool				_OwnItems;
	CFarPositionStack	_Positions;
	COfflineEntityState	_OldPosition;	// of saves from before the stack
};

/// Called when the save of a character is loaded
class IGmCharacterRecordCallback : public NLMISC::CRefCount
{
public:
	virtual ~IGmCharacterRecordCallback() {}
	/// record is NULL when there is none, text is the name of the message that says why
	virtual void recordLoaded(CGmCharacterRecord *record, const std::string &text) = 0;
};

#endif // RY_GM_CHARACTER_RECORD_H
