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
#include "gm_character_record.h"

#include "game_share/backup_service_interface.h"
#include "server_share/log_item_gen.h"
#include "egs_sheets/egs_sheets.h"
#include "player_manager/player_manager.h"
#include "player_manager/player_room.h"

using namespace std;
using namespace NLMISC;

#define PERSISTENT_TOKEN_FAMILY RyzomTokenFamily

// the macros of the classes below are undefined after each inclusion of persistent_data_template.h
#define PERSISTENT_MACROS_AUTO_UNDEF


//-----------------------------------------------------------------------------
// Persistent data for CGmCharacterRecord::CScore
//-----------------------------------------------------------------------------

#define PERSISTENT_CLASS CGmCharacterRecord::CScore
#define PERSISTENT_NO_STORE

#define PERSISTENT_DATA\
	PROP(sint32,Current)\
	PROP(sint32,Max)\

//#pragma message( PERSISTENT_GENERATION_MESSAGE )
#include "game_share/persistent_data_template.h"


//-----------------------------------------------------------------------------
// Persistent data for CGmCharacterRecord::CFameEntry
//-----------------------------------------------------------------------------

#define PERSISTENT_CLASS CGmCharacterRecord::CFameEntry
#define PERSISTENT_NO_STORE

#define PERSISTENT_DATA\
	PROP(sint32,Fame)\

//#pragma message( PERSISTENT_GENERATION_MESSAGE )
#include "game_share/persistent_data_template.h"


//-----------------------------------------------------------------------------
// Persistent data for CGmCharacterRecord::CPickedMission
//-----------------------------------------------------------------------------

#define PERSISTENT_CLASS CGmCharacterRecord::CPickedMission
#define PERSISTENT_NO_STORE

// the mission is saved in two structures around its own values
#define PERSISTENT_DATA\
	STRUCT2(Missions,DEFAULT_LOGIC,apply(pdr))\
	STRUCT2(__Parent__,DEFAULT_LOGIC,apply(pdr))\
	PROP(uint32,Giver)\
	PROP(bool,Finished)\
	PROP(bool,MissionSuccess)\
	LSTRUCT_MAP2(Steps,uint32,DEFAULT_LOGIC,0,DEFAULT_LOGIC,\
	{\
		Steps.push_back(key);\
		while (!pdr.isEndOfStruct())\
			pdr.skipData();\
	})\

//#pragma message( PERSISTENT_GENERATION_MESSAGE )
#include "game_share/persistent_data_template.h"


//-----------------------------------------------------------------------------
// Persistent data for the inventories
//-----------------------------------------------------------------------------

/// Deleting an item does not free its craft parameters, clear() does
static void deleteOwnItem(CGameItemPtr &item)
{
	TLogNoContext_Item noContext;
	item->clear();
	item.deleteItem();
}

class CGmInventoryRecord
{
public:
	CGmInventoryRecord(vector<CGmCharacterRecord::CItem> &items, INVENTORIES::TInventory inventory) : _Items(items), _Inventory(inventory) {}

	DECLARE_PERSISTENCE_APPLY_METHOD

private:
	void loadItem(CPersistentDataRecord &pdr)
	{
		// the record frees it when the save is damaged
		_Items.push_back(CGmCharacterRecord::CItem());
		CGmCharacterRecord::CItem &item = _Items.back();
		CGameItem::CPersistentApplyArg applyArgs;
		item.Item.newItem()->setPetIndex(MAX_INVENTORY_ANIMAL);
		item.Item->apply(pdr, applyArgs);
		// left out as at login
		if (item.Item->getStackSize() == 0 || CSheets::getForm(item.Item->getSheetId()) == NULL)
		{
			deleteOwnItem(item.Item);
			_Items.pop_back();
			return;
		}
		item.Inventory = _Inventory;
		item.Slot = applyArgs.InventorySlot;
		item.RefInventory = (INVENTORIES::TInventory)applyArgs.RefInventoryId;
	}

	vector<CGmCharacterRecord::CItem>	&_Items;
	INVENTORIES::TInventory				_Inventory;
};

#define PERSISTENT_CLASS CGmInventoryRecord
#define PERSISTENT_NO_STORE

// a player room has its inventory in a structure of its own: RoomInventory, or Inventory with Child in old saves
#define PERSISTENT_DATA\
	LSTRUCT_VECT(_Item,DEFAULT_LOGIC,DEFAULT_LOGIC,loadItem(pdr))\
	LSTRUCT_VECT(Child,DEFAULT_LOGIC,DEFAULT_LOGIC,loadItem(pdr))\
	STRUCT2(Inventory,DEFAULT_LOGIC,apply(pdr))\
	STRUCT2(RoomInventory,DEFAULT_LOGIC,apply(pdr))\

//#pragma message( PERSISTENT_GENERATION_MESSAGE )
#include "game_share/persistent_data_template.h"


//-----------------------------------------------------------------------------
// Persistent data for CGmCharacterRecord
//-----------------------------------------------------------------------------

#define PERSISTENT_CLASS CGmCharacterRecord
#define PERSISTENT_NO_STORE

#define PERSISTENT_DATA\
	PROP2(_Money,uint64,Money,Money=val)\
	PROP2(_Organization,uint32,Organization,Organization=val)\
	PROP2(DeclaredCult,string,PVP_CLAN::toString(DeclaredCult),DeclaredCult=PVP_CLAN::fromString(val))\
	PROP2(DeclaredCiv,string,PVP_CLAN::toString(DeclaredCiv),DeclaredCiv=PVP_CLAN::fromString(val))\
	PROP2(_Title,string,Title,Title=val)\
	PROP2(_NewTitle,string,Title,Title=val)\
\
	STRUCT2(EntityBase,DEFAULT_LOGIC,apply(pdr))\
	PROP2(_Race,string,Race,Race=val)\
	PROP2(_Gender,uint8,Gender,Gender=val)\
	STRUCT2(_PhysScores,DEFAULT_LOGIC,apply(pdr))\
	LSTRUCT_MAP2(PhysicalScores,string,DEFAULT_LOGIC,"",DEFAULT_LOGIC,Scores[key].apply(pdr))\
	STRUCT2(_Skills,DEFAULT_LOGIC,Skills.apply(pdr))\
\
	STRUCT2(_Fames,DEFAULT_LOGIC,apply(pdr))\
	LSTRUCT_MAP2(_Fame,CSheetId,DEFAULT_LOGIC,CSheetId::Unknown,DEFAULT_LOGIC,Fames[key].apply(pdr))\
\
	STRUCT2(_Missions,DEFAULT_LOGIC,apply(pdr))\
	LSTRUCT_MAP2(Missions,uint32,DEFAULT_LOGIC,0,DEFAULT_LOGIC,Missions[key].apply(pdr))\
	LPROP_MAP2(_CustomMissionsParams,string,string,DEFAULT_LOGIC,"","",CustomMissionsTexts[key]=val)\
\
	LSTRUCT_MAP2(_PlayerPets,uint32,DEFAULT_LOGIC,0,DEFAULT_LOGIC,Animals[key].apply(pdr))\
\
	LSTRUCT_MAP2(Inventory,string,DEFAULT_LOGIC,"",DEFAULT_LOGIC,applyInventory(pdr,INVENTORIES::toInventory(key)))\
	STRUCT2(_PlayerRoom,DEFAULT_LOGIC,applyInventory(pdr,INVENTORIES::player_room))\
\
	STRUCT2(NormalPositions,DEFAULT_LOGIC,_Positions.apply(pdr))\
	STRUCT2(_EntityPosition,DEFAULT_LOGIC,_OldPosition.apply(pdr))\

//#pragma message( PERSISTENT_GENERATION_MESSAGE )
#include "game_share/persistent_data_template.h"


//-----------------------------------------------------------------------------
// CGmCharacterRecord
//-----------------------------------------------------------------------------

CGmCharacterRecord::CGmCharacterRecord(bool ownItems)
	: SaveDate(0), Money(0), Organization(0), DeclaredCult(PVP_CLAN::None), DeclaredCiv(PVP_CLAN::None), Gender(0), X(0), Y(0),
	  Skills(false), _OwnItems(ownItems)
{
}

//-----------------------------------------------
CGmCharacterRecord::~CGmCharacterRecord()
{
	if (!_OwnItems)
		return;

	for (uint i = 0; i < Items.size(); ++i)
		deleteOwnItem(Items[i].Item);
}

//-----------------------------------------------
uint32 CGmCharacterRecord::getSlotCount(INVENTORIES::TInventory inventory)
{
	if (inventory == INVENTORIES::bag)
		return INVENTORIES::NbBagSlots;
	if (inventory >= INVENTORIES::pet_animal && inventory < INVENTORIES::max_pet_animal)
		return INVENTORIES::NbPackerSlots;
	if (inventory == INVENTORIES::player_room)
		return INVENTORIES::NbRoomSlots;
	return 0;
}

//-----------------------------------------------
const CGmCharacterRecord::CItem *CGmCharacterRecord::getItem(INVENTORIES::TInventory inventory, uint32 slot) const
{
	for (uint i = 0; i < Items.size(); ++i)
	{
		if (Items[i].Inventory == inventory && Items[i].Slot == slot)
			return &Items[i];
	}
	return NULL;
}

//-----------------------------------------------
void CGmCharacterRecord::addInventory(const CInventoryPtr &inventory)
{
	for (uint32 i = 0; i < inventory->getSlotCount(); ++i)
	{
		CItem item;
		item.Item = inventory->getItem(i);
		if (item.Item == NULL)
			continue;
		item.Inventory = inventory->getInventoryId();
		item.Slot = i;
		if (item.Item->getRefInventory() != NULL)
			item.RefInventory = item.Item->getRefInventory()->getInventoryId();
		Items.push_back(item);
	}
}

//-----------------------------------------------
void CGmCharacterRecord::applyInventory(CPersistentDataRecord &pdr, INVENTORIES::TInventory inventory)
{
	if (_OwnItems && getSlotCount(inventory) != 0)
	{
		CGmInventoryRecord(Items, inventory).apply(pdr);
		return;
	}
	while (!pdr.isEndOfStruct())
		pdr.skipData();
}

//-----------------------------------------------
CSmartPtr<CGmCharacterRecord> CGmCharacterRecord::read(CCharacter *character)
{
	static CPersistentDataRecordRyzomStore pdr;
	pdr.clear();
	character->store(pdr);

	CSmartPtr<CGmCharacterRecord> record = new CGmCharacterRecord(false);
	record->apply(pdr);

	// the save has the exit of a building as position and leaves out ring items
	record->X = character->getX();
	record->Y = character->getY();
	record->addInventory(character->getInventory(INVENTORIES::bag));
	for (uint i = INVENTORIES::pet_animal; i < INVENTORIES::max_pet_animal; ++i)
		record->addInventory(character->getInventory((INVENTORIES::TInventory)i));
	if (character->getRoomInterface().isValid())
		record->addInventory(character->getRoomInterface().getInventory());
	return record;
}

//-----------------------------------------------
CSmartPtr<CGmCharacterRecord> CGmCharacterRecord::readSave(const CFileDescription &fileDescription, IStream &dataStream)
{
	static CPersistentDataRecord pdr;
	pdr.clear();
	if (!pdr.fromBuffer(dataStream))
		return NULL;

	CSmartPtr<CGmCharacterRecord> record = new CGmCharacterRecord(true);
	record->apply(pdr);
	// as at login, the ticket has the number of its animal
	for (map<uint32, CPetAnimal>::const_iterator it = record->Animals.begin(); it != record->Animals.end(); ++it)
	{
		const CItem *ticket = record->getItem(INVENTORIES::bag, it->second.Slot);
		if (ticket != NULL && it->second.PetStatus != CPetAnimal::not_present && ticket->Item->getStaticForm()->Family == ITEMFAMILY::PET_ANIMAL_TICKET)
			CGameItemPtr(ticket->Item)->setPetIndex((uint8)it->first);
	}
	record->SaveDate = fileDescription.FileTimeStamp;
	record->X = record->_Positions.empty() ? record->_OldPosition.X : record->_Positions.top().PosState.X;
	record->Y = record->_Positions.empty() ? record->_OldPosition.Y : record->_Positions.top().PosState.Y;
	return record;
}

//-----------------------------------------------
/// Reads the save file
class CGmSaveFileCallback : public IBackupFileReceiveCallback
{
public:
	explicit CGmSaveFileCallback(IGmCharacterRecordCallback *callback) : _Callback(callback) {}

	void callback(const CFileDescription &fileDescription, IStream &dataStream) NL_OVERRIDE
	{
		CSmartPtr<CGmCharacterRecord> record;
		if (!fileDescription.FileName.empty())
		{
			try
			{
				record = CGmCharacterRecord::readSave(fileDescription, dataStream);
			}
			catch (const Exception &e)
			{
				nlwarning("Failed to read the save '%s' for a GM: %s", fileDescription.FileName.c_str(), e.what());
			}
		}
		_Callback->recordLoaded(record, record == NULL ? "CSR_NO_SAVE" : "");
	}

private:
	CSmartPtr<IGmCharacterRecordCallback> _Callback;
};

//-----------------------------------------------
/// Requests the save file the login would take
class CGmSaveFileListCallback : public IBackupFileClassReceiveCallback
{
public:
	explicit CGmSaveFileListCallback(IGmCharacterRecordCallback *callback) : _Callback(callback) {}

	void callback(const CFileDescriptionContainer &fileList) NL_OVERRIDE
	{
		if (fileList.empty())
			_Callback->recordLoaded(NULL, "CSR_NO_SAVE");
		else if (!testWildCard(CFile::getFilename(fileList[0].FileName).c_str(), "*_pdr.*"))
			_Callback->recordLoaded(NULL, "CSR_SAVE_TOO_OLD");
		else if (!BsiGlobal.isConnected())
			_Callback->recordLoaded(NULL, "CSR_NOT_AVAILABLE");
		else
			BsiGlobal.requestFile(fileList[0].FileName, new CGmSaveFileCallback(_Callback));
	}

private:
	CSmartPtr<IGmCharacterRecordCallback> _Callback;
};

//-----------------------------------------------
void CGmCharacterRecord::load(const CEntityId &character, IGmCharacterRecordCallback *callback)
{
	CSmartPtr<IGmCharacterRecordCallback> callbackPtr = callback;
	if (!BsiGlobal.isConnected())
	{
		callbackPtr->recordLoaded(NULL, "CSR_NOT_AVAILABLE");
		return;
	}

	uint32 userId = PlayerManager.getPlayerId(character);
	uint32 charIndex = PlayerManager.getCharIndex(character);
	string filename = toString("account_%u_%u", userId, charIndex);
	TMapUserCharFileReplaced::const_iterator it = PlayerManager.UserCharIdReplaced.find(userId);
	if (it != PlayerManager.UserCharIdReplaced.end() && (*it).second.CharIndex == charIndex)
		filename = (*it).second.Filename;

	vector<CBackupFileClass> classes(1);
	classes[0].Patterns.push_back(filename + ".bin");
	classes[0].Patterns.push_back(filename + "_pdr.xml");
	classes[0].Patterns.push_back(filename + "_pdr.bin");
	BsiGlobal.requestFileClass(PlayerManager.getCharacterPath(userId, true), classes, new CGmSaveFileListCallback(callbackPtr));
}
