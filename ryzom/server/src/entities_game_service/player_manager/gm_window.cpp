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

#include "nel/misc/algo.h"
#include "nel/misc/eid_translator.h"
#include "nel/misc/utf_string_view.h"
#include "game_share/backup_service_interface.h"
#include "game_share/fame.h"
#include "game_share/ryzom_entity_id.h"
#include "game_share/scores.h"
#include "game_share/shard_names.h"

#include "egs_sheets/egs_sheets.h"
#include "guild_manager/gm_guild_actions.h"
#include "guild_manager/guild.h"
#include "guild_manager/guild_manager.h"
#include "guild_manager/guild_member.h"
#include "mission_manager/mission_manager.h"
#include "mission_manager/mission_template.h"
#include "modules/shard_unifier_client.h"
#include "player_manager/character.h"
#include "player_manager/gm_actions.h"
#include "player_manager/gm_character_record.h"
#include "player_manager/gm_history.h"
#include "player_manager/player.h"
#include "player_manager/player_manager.h"
#include "zone_manager.h"

using namespace std;
using namespace NLMISC;
using namespace EGSPD;

extern uint32 parseGuildId(const string &str);

/// the requests that wait for the SU: renames and dates of the last connection
typedef map<uint32, CGmRequest> TPendingRequests;
static TPendingRequests PendingRequests;

//-----------------------------------------------
static CEntityId getCharacterId(uint32 charId)
{
	return CEntityId(RYZOMID::player, charId, 0, 0);
}

//-----------------------------------------------
/// At the choice of the character, all characters of the account are loaded
static bool isInGame(const CEntityId &character)
{
	const TGmCharacterState state = getGmCharacterState(character);
	return state == GmCharacterOn || state == GmCharacterAbroad;
}

//-----------------------------------------------
static bool isNameListReady()
{
	return IShardUnifierEvent::getInstance()->isEidTranslatorInitilazed();
}

//-----------------------------------------------
/// The entry of the name list, NULL for a character that does not exist
static const CEntityIdTranslator::CEntity *getNameListEntry(const CEntityId &character)
{
	const CEntityIdTranslator::TEntityCont &entities = CEntityIdTranslator::getInstance()->getRegisteredEntities();
	CEntityIdTranslator::TEntityCont::const_iterator it = entities.find(getCharacterId((uint32)character.getShortId()));
	return it != entities.end() ? &it->second : NULL;
}

//-----------------------------------------------
static CEntityId findCharacter(CCharacter *gm, const string &name)
{
	const string fullName = CShardNames::getInstance().makeFullNameFromRelative(gm->getHomeMainlandSessionId(), name);
	return CEntityIdTranslator::getInstance()->getByEntity(ucstring::makeFromUtf8(fullName));
}

//-----------------------------------------------
static CGuild *getCharacterGuild(const CEntityId &character)
{
	return CGuildManager::getInstance()->getGuildFromId(CGuildManager::getInstance()->getCharGuildAssoc(character));
}

//-----------------------------------------------
/// A client ignores an opening that comes after one with a higher order
static uint32 getNextOrder()
{
	static uint32 lastOrder = 0;
	return ++lastOrder;
}

//-----------------------------------------------
static void sendOpen(CCharacter *gm, uint32 order, const string &window, uint32 id, const string &name)
{
	CGmInfoMsg msg;
	msg.Kind = CGmInfoMsg::Open;
	msg.Order = order;
	msg.Window = window;
	msg.Id = id;
	msg.Name = name;
	PlayerManager.sendImpulseToClient(gm->getId(), "COMMAND:GM_INFO", msg);
}

//-----------------------------------------------
TGmInfoRow &CGmWindow::addField(vector<TGmInfoRow> &rows, const string &field)
{
	rows.push_back(TGmInfoRow(1, CGmInfoCell::text(field)));
	return rows.back();
}


//-----------------------------------------------------------------------------
// Sections of the player window
//-----------------------------------------------------------------------------

static const char *getStateName(TGmCharacterState state)
{
	switch (state)
	{
	case GmCharacterOn:			return "on";
	case GmCharacterBetween:	return "between";
	case GmCharacterAbroad:		return "abroad";
	default:					return "off";
	}
}

//-----------------------------------------------
static void addPenalty(vector<TGmInfoRow> &rows, const string &kind, uint32 time, const string &gmName)
{
	if (time == 0)
		return;
	TGmInfoRow &row = CGmWindow::addField(rows, "penalty");
	row.push_back(CGmInfoCell::text(kind));
	row.push_back(CGmInfoCell::number(time));
	row.push_back(CGmInfoCell::text(gmName));
}

//-----------------------------------------------
static void addScore(vector<TGmInfoRow> &rows, const string &field, const CGmCharacterRecord &record, SCORES::TScores score)
{
	map<string, CGmCharacterRecord::CScore>::const_iterator it = record.Scores.find(SCORES::toString(score));
	if (it == record.Scores.end())
		return;
	TGmInfoRow &row = CGmWindow::addField(rows, field);
	row.push_back(CGmInfoCell::number(it->second.Current));
	row.push_back(CGmInfoCell::number(it->second.Max));
}

//-----------------------------------------------
static void addOverview(vector<TGmInfoRow> &rows, CCharacter *gm, const CEntityId &character, const CGmCharacterRecord &record)
{
	const uint32 userId = PlayerManager.getPlayerId(character);
	if (gmMaySeeAccount(gm, userId))
	{
		CPlayer *player = PlayerManager.getPlayer(userId);
		const CEntityIdTranslator::CEntity *entry = getNameListEntry(character);
		CGmWindow::addField(rows, "uid").push_back(CGmInfoCell::number(userId));
		if (player != NULL)
			CGmWindow::addField(rows, "username").push_back(CGmInfoCell::text(player->getUserName()));
		else if (entry != NULL)
			CGmWindow::addField(rows, "username").push_back(CGmInfoCell::text(entry->UserName));
	}
	CGmWindow::addField(rows, "state").push_back(CGmInfoCell::text(getStateName(getGmCharacterState(character))));
	if (record.SaveDate != 0)
		CGmWindow::addField(rows, "saved").push_back(CGmInfoCell::date(record.SaveDate));

	string gmName;
	uint32 time = PlayerManager.getGMMuteTime(character, gmName);
	addPenalty(rows, "mute", time, gmName);
	time = PlayerManager.getUniverseMuteTime(character, gmName);
	addPenalty(rows, "muteUniverse", time, gmName);
	time = PlayerManager.getGMRootTime(character, gmName);
	addPenalty(rows, "root", time, gmName);

	CGmWindow::addField(rows, "title").push_back(CGmInfoCell::title(record.Title, record.Gender));
	CGmWindow::addField(rows, "race").push_back(CGmInfoCell::key("uiFame" + record.Race));
	CGmWindow::addField(rows, "gender").push_back(CGmInfoCell::key(record.Gender == GSGENDER::female ? "uiFemale" : "uiMale"));
	TGmInfoRow &position = CGmWindow::addField(rows, "position");
	position.push_back(CGmInfoCell::number(record.X / 1000));
	position.push_back(CGmInfoCell::number(record.Y / 1000));
	addScore(rows, "hp", record, SCORES::hit_points);
	addScore(rows, "sap", record, SCORES::sap);
	addScore(rows, "sta", record, SCORES::stamina);
	addScore(rows, "focus", record, SCORES::focus);
	CGmWindow::addField(rows, "money").push_back(CGmInfoCell::number(record.Money));

	CGuild *guild = getCharacterGuild(character);
	CGuildMember *member = guild != NULL ? guild->getMemberFromEId(character) : NULL;
	if (member != NULL)
	{
		TGmInfoRow &row = CGmWindow::addField(rows, "guild");
		row.push_back(CGmInfoCell::number(guild->getId()));
		row.push_back(CGmInfoCell::text(guild->getName().toUtf8()));
		row.push_back(CGmInfoCell::key("uiGuild" + CGuildGrade::toString(member->getGrade())));
	}

	vector<string> actions;
	GM_PLAYER::getActions(gm, character, actions);
	TGmInfoRow &may = CGmWindow::addField(rows, "may");
	for (uint i = 0; i < actions.size(); ++i)
		may.push_back(CGmInfoCell::text(actions[i]));
}

//-----------------------------------------------
static void addSkills(vector<TGmInfoRow> &rows, const CGmCharacterRecord &record)
{
	for (uint i = 0; i < record.Skills._Skills.size(); ++i)
	{
		// 0 for a skill that is not unlocked
		if (record.Skills._Skills[i].Base == 0)
			continue;
		TGmInfoRow row;
		row.push_back(CGmInfoCell::text(SKILLS::toString(i)));
		row.push_back(CGmInfoCell::number(record.Skills._Skills[i].Current));
		row.push_back(CGmInfoCell::number(record.Skills._Skills[i].Base));
		rows.push_back(row);
	}
}

//-----------------------------------------------
static void addFames(vector<TGmInfoRow> &rows, const CGmCharacterRecord &record)
{
	for (map<CSheetId, CGmCharacterRecord::CFameEntry>::const_iterator it = record.Fames.begin(); it != record.Fames.end(); ++it)
	{
		const string &faction = CStaticFames::getInstance().getFactionName(CStaticFames::getInstance().getFactionIndexFromSheet(it->first));
		if (faction.empty() || it->second.Fame == NO_FAME)
			continue;
		TGmInfoRow row;
		row.push_back(CGmInfoCell::text(faction));
		row.push_back(CGmInfoCell::number(it->second.Fame / kFameMultipler));
		rows.push_back(row);
	}
}

//-----------------------------------------------
/// The title as the GM reads it. The texts of web missions belong to the character.
static CGmInfoCell getMissionTitle(CCharacter *gm, const CMissionTemplate &templ, const CEntityId &giver, const CGmCharacterRecord &record)
{
	if (templ.TitleText.compare(0, 6, "WEBIG_") != 0 && templ.TitleText.compare(0, 4, "ARK_") != 0)
		return CGmInfoCell::stringId(templ.sendTitleText(gm->getEntityRowId(), TheDataset.getDataSetRow(giver)));

	map<string, string>::const_iterator it = record.CustomMissionsTexts.find(templ.TitleText);
	return CGmInfoCell::text(it != record.CustomMissionsTexts.end() ? it->second : templ.getMissionName());
}

//-----------------------------------------------
static CGmInfoCell getMissionGiver(CCharacter *gm, const CEntityId &giver, uint32 giverAlias)
{
	if (giver == CEntityId::Unknown)
		return CGmInfoCell::text("");
	SM_STATIC_PARAMS_1(params, STRING_MANAGER::bot);
	params[0].setEIdAIAlias(giver, giverAlias);
	return CGmInfoCell::stringId(STRING_MANAGER::sendStringToClient(gm->getEntityRowId(), "COMPASS_BOT", params));
}

//-----------------------------------------------
static void addMissions(vector<TGmInfoRow> &rows, CCharacter *gm, const CGmCharacterRecord &record)
{
	for (map<uint32, CGmCharacterRecord::CPickedMission>::const_iterator it = record.Missions.begin(); it != record.Missions.end(); ++it)
	{
		// one that is no longer in the game data is removed at login
		const CMissionTemplate *templ = CMissionManager::getInstance()->getTemplate(it->first);
		if (templ == NULL)
			continue;

		const CGmCharacterRecord::CPickedMission &mission = it->second;
		const CEntityId giver = CAIAliasTranslator::getInstance()->findEntityId(mission.Giver);
		TGmInfoRow row;
		row.push_back(CGmInfoCell::number(it->first));
		row.push_back(getMissionTitle(gm, *templ, giver, record));
		row.push_back(getMissionGiver(gm, giver, mission.Giver));

		// a mission can have several open steps, a finished one has none
		const uint nbRows = max((uint)mission.Steps.size(), 1u);
		for (uint i = 0; i < nbRows; ++i)
		{
			const uint32 step = i < mission.Steps.size() ? mission.Steps[i] : 0;
			rows.push_back(row);
			rows.back().push_back(CGmInfoCell::number(mission.Finished ? (uint32)templ->Steps.size() : step));
			rows.back().push_back(CGmInfoCell::number(templ->Steps.size()));
			rows.back().push_back(CGmInfoCell::number(step));
			// 1 when it was done, 2 when it failed
			rows.back().push_back(CGmInfoCell::number(!mission.Finished ? 0 : mission.MissionSuccess ? 1 : 2));
		}
	}
}

//-----------------------------------------------
static const char *getAnimalKind(const CPetAnimal &animal)
{
	const CStaticItem *form = CSheets::getForm(animal.TicketPetSheetId);
	if (form != NULL && form->Type == ITEM_TYPE::MEKTOUB_MOUNT_TICKET)
		return "mount";
	return form != NULL && form->Type == ITEM_TYPE::MEKTOUB_PACKER_TICKET ? "packer" : "pet";
}

//-----------------------------------------------
static const char *getAnimalState(const CPetAnimal &animal)
{
	switch (animal.PetStatus)
	{
	case CPetAnimal::death:
		return "dead";
	case CPetAnimal::stable:
		return "stable";
	case CPetAnimal::in_bag:
		return "bag";
	case CPetAnimal::landscape:
		if (animal.IsInBag)
			return "bag";
		if (animal.IsMounted)
			return "mounted";
		return animal.IsFollowing ? "following" : "landscape";
	default:
		return "away";
	}
}

//-----------------------------------------------
/// The nearest capital or village of the continent, the region where there is none, as in the Prime Roots
static string getNearestTown(sint32 x, sint32 y)
{
	CContinent *continent = CZoneManager::getInstance().getContinent(x, y);
	if (continent == NULL)
		return "";
	string name;
	double nearest = numeric_limits<double>::max();
	const vector<CRegion *> &regions = continent->getRegions();
	for (uint i = 0; i < regions.size(); ++i)
	{
		const vector<CPlace *> &places = regions[i]->getPlaces();
		for (uint j = 0; j < places.size(); ++j)
		{
			if (places[j]->isGooPath() || (places[j]->getPlaceType() != PLACE_TYPE::Capital && places[j]->getPlaceType() != PLACE_TYPE::Village))
				continue;
			const double dx = (double)places[j]->getCenterX() - x, dy = (double)places[j]->getCenterY() - y;
			if (dx * dx + dy * dy < nearest)
			{
				nearest = dx * dx + dy * dy;
				name = places[j]->getName();
			}
		}
	}
	const CRegion *region = NULL;
	if (name.empty() && CZoneManager::getInstance().getRegion(x, y, &region))
		name = region->getName();
	return name;
}

//-----------------------------------------------
static void addAnimals(vector<TGmInfoRow> &rows, const CGmCharacterRecord &record)
{
	for (map<uint32, CPetAnimal>::const_iterator it = record.Animals.begin(); it != record.Animals.end(); ++it)
	{
		const CPetAnimal &animal = it->second;
		if (animal.PetStatus == CPetAnimal::not_present)
			continue;

		// 0, 0 for an animal without a place
		COfflineEntityState place;
		const bool hasPlace = GM_PLAYER::getAnimalPlace(animal, place);
		TGmInfoRow row;
		row.push_back(CGmInfoCell::number(it->first));
		row.push_back(CGmInfoCell::number(animal.TicketPetSheetId.asInt()));
		row.push_back(CGmInfoCell::text(getAnimalKind(animal)));
		row.push_back(CGmInfoCell::text(getAnimalState(animal)));
		row.push_back(CGmInfoCell::number((sint64)animal.Satiety));
		row.push_back(CGmInfoCell::number((sint64)animal.MaxSatiety));
		row.push_back(CGmInfoCell::number(hasPlace ? place.X / 1000 : 0));
		row.push_back(CGmInfoCell::number(hasPlace ? place.Y / 1000 : 0));
		row.push_back(hasPlace ? CGmInfoCell::place(getNearestTown(place.X, place.Y)) : CGmInfoCell::text(""));
		rows.push_back(row);
	}
}

//-----------------------------------------------
/// value is the number of the inventory
static bool getInventory(const string &value, INVENTORIES::TInventory &inventory)
{
	uint32 number;
	if (!fromString(value, number) || number >= INVENTORIES::NUM_ALL_INVENTORY)
		return false;
	inventory = (INVENTORIES::TInventory)number;
	return CGmCharacterRecord::getSlotCount(inventory) != 0;
}

//-----------------------------------------------
static void sendCharacterItems(const CGmRequest &request, CCharacter *gm, const CGmCharacterRecord &record, const string &value)
{
	INVENTORIES::TInventory inventory;
	if (!getInventory(value, inventory))
	{
		request.refuseMalformed();
		return;
	}
	vector<CGmInfoItem> items;
	for (uint i = 0; i < record.Items.size(); ++i)
	{
		if (record.Items[i].Inventory != inventory)
			continue;
		items.push_back(CGmWindow::getItem(gm, record.Items[i].Item));
		items.back().Slot = record.Items[i].Slot;
		items.back().Worn = record.Items[i].isWorn() ? 1 : 0;
	}
	const TGmInfoRow row(1, CGmInfoCell::number(CGmCharacterRecord::getSlotCount(inventory)));
	CGmWindow::sendSection(request, "items", vector<TGmInfoRow>(1, row), items);
}

//-----------------------------------------------
/// value is inventory, slot and item id: another item in the slot is not shown instead
static void sendCharacterItem(const CGmRequest &request, const CGmCharacterRecord &record, const string &value)
{
	vector<string> fields;
	explode(value, string("\t"), fields);
	INVENTORIES::TInventory inventory;
	uint32 slot;
	uint64 itemId;
	if (fields.size() != 3 || !getInventory(fields[0], inventory) || !fromString(fields[1], slot) || !fromString(fields[2], itemId)
		|| slot >= CGmCharacterRecord::getSlotCount(inventory))
	{
		request.refuseMalformed();
		return;
	}
	const CGmCharacterRecord::CItem *item = record.getItem(inventory, slot);
	if (item == NULL || CGameItemPtr(item->Item)->getItemId().getRawId() != itemId)
	{
		request.answer(false, "CSR_ITEM_GONE");
		return;
	}
	CGmWindow::sendItem(request, item->Item, record.Skills);
}

//-----------------------------------------------
static void sendCharacterSection(const CGmRequest &request, CCharacter *gm, const CEntityId &character, const CGmCharacterRecord &record, const string &value)
{
	const string &section = request.Action;
	if (section == "items")
	{
		sendCharacterItems(request, gm, record, value);
		return;
	}
	if (section == "item")
	{
		sendCharacterItem(request, record, value);
		return;
	}

	vector<TGmInfoRow> rows;
	if (section == "overview")
		addOverview(rows, gm, character, record);
	else if (section == "skills")
		addSkills(rows, record);
	else if (section == "fame")
		addFames(rows, record);
	else if (section == "missions")
		addMissions(rows, gm, record);
	else
		addAnimals(rows, record);
	CGmWindow::sendSection(request, section, rows, vector<CGmInfoItem>());
}

/// Sends a section of a character once the grades are compared. The save is loaded before: when it cannot be read, a GM who
/// may not see the character is not told.
class CGmReadGradeCallback : public IGmGradeCallback
{
public:
	CGmReadGradeCallback(const CGmRequest &request, const CEntityId &character, const string &value, CGmCharacterRecord *record, const string &text)
		: _Request(request), _Character(character), _Value(value), _Record(record), _Text(text) {}

	void gradesChecked(CCharacter *gm, bool allowed) NL_OVERRIDE
	{
		if (!allowed || !gmMaySeeCharacter(gm, _Character))
		{
			_Request.refuse();
			return;
		}
		if (getGmCharacterState(_Character) == GmCharacterOn)
			_Record = CGmCharacterRecord::read(PlayerManager.getChar(_Character));

		if (_Record != NULL)
			sendCharacterSection(_Request, gm, _Character, *_Record, _Value);
		else if (!_Text.empty())
			_Request.answer(false, _Text);
		else
			sendDeleted();
	}

	void gradesUnknown(CCharacter *gm) NL_OVERRIDE
	{
		_Request.answer(false, "CSR_NOT_AVAILABLE");
	}

private:
	/// only the history of a deleted character is left
	void sendDeleted() const
	{
		if (_Request.Action != "overview")
		{
			_Request.answer(false, "CSR_NO_SAVE");
			return;
		}
		vector<TGmInfoRow> rows;
		CGmWindow::addField(rows, "deleted");
		CGmWindow::sendSection(_Request, "overview", rows, vector<CGmInfoItem>());
	}

	CGmRequest						_Request;
	CEntityId						_Character;
	string							_Value;
	CSmartPtr<CGmCharacterRecord>	_Record;	// NULL for a character in the game, a deleted one, or without a save
	string							_Text;		// why there is no save
};

//-----------------------------------------------
static void compareGrades(CCharacter *gm, const CEntityId &character, IGmGradeCallback *callback)
{
	gmCheckGrades(gm, vector<CEntityId>(1, character), callback);
}

class CGmReadRecordCallback : public IGmCharacterRecordCallback
{
public:
	CGmReadRecordCallback(const CGmRequest &request, const CEntityId &character, const string &value)
		: _Request(request), _Character(character), _Value(value) {}

	void recordLoaded(CGmCharacterRecord *record, const string &text) NL_OVERRIDE
	{
		CSmartPtr<CGmReadGradeCallback> callback = new CGmReadGradeCallback(_Request, _Character, _Value, record, text);
		CCharacter *gm = _Request.getGm();
		if (gm != NULL)
			compareGrades(gm, _Character, callback);
	}

private:
	CGmRequest	_Request;
	CEntityId	_Character;
	string		_Value;
};

//-----------------------------------------------
static void readCharacter(const CGmRequest &request, CCharacter *gm, const string &value)
{
	const CEntityId character = getCharacterId(request.Id);
	if (!gmMaySeeCharacter(gm, character))
		request.refuse();
	else if (getGmCharacterState(character) == GmCharacterOn)
		compareGrades(gm, character, new CGmReadGradeCallback(request, character, value, NULL, ""));
	else if (!isNameListReady())
		request.answer(false, "CSR_NOT_AVAILABLE");
	else if (getNameListEntry(character) == NULL)
		compareGrades(gm, character, new CGmReadGradeCallback(request, character, value, NULL, ""));
	else
		CGmCharacterRecord::load(character, new CGmReadRecordCallback(request, character, value));
}


//-----------------------------------------------------------------------------
// Account window
//-----------------------------------------------------------------------------

class CGmAccountCallback : public IGmGradeCallback
{
public:
	explicit CGmAccountCallback(const CGmRequest &request) : _Request(request) {}

	void gradesChecked(CCharacter *gm, bool allowed) NL_OVERRIDE
	{
		if (!allowed || !gmMay(gm) || !gmMaySeeAccount(gm, _Request.Id))
		{
			_Request.refuse();
			return;
		}
		// it can have been cleared while the SU looked for the account
		if (!isNameListReady())
		{
			gradesUnknown(gm);
			return;
		}

		vector<CEntityId> characters;
		CEntityIdTranslator::getInstance()->getByUser(_Request.Id, characters);
		vector<TGmInfoRow> rows;
		vector<uint32> charIds;
		for (uint i = 0; i < characters.size(); ++i)
		{
			const uint32 charId = (uint32)characters[i].getShortId();
			const CGuild *guild = getCharacterGuild(characters[i]);
			TGmInfoRow row;
			row.push_back(CGmInfoCell::number(charId));
			row.push_back(CGmInfoCell::text(CEntityIdTranslator::getInstance()->getByEntity(characters[i]).toUtf8()));
			row.push_back(CGmInfoCell::number(guild != NULL ? guild->getId() : 0));
			row.push_back(CGmInfoCell::text(guild != NULL ? guild->getName().toUtf8() : ""));
			row.push_back(CGmInfoCell::number(isInGame(characters[i]) ? 1 : 0));
			row.push_back(CGmInfoCell::date(0));
			rows.push_back(row);
			charIds.push_back(charId);
		}
		CGmWindow::sendSection(_Request, "characters", rows, vector<CGmInfoItem>());
		CGmWindow::sendLastOnline(_Request, charIds);
	}

	void gradesUnknown(CCharacter *gm) NL_OVERRIDE
	{
		_Request.answer(false, "CSR_NOT_AVAILABLE");
	}

private:
	CGmRequest _Request;
};


//-----------------------------------------------------------------------------
// Search window
//-----------------------------------------------------------------------------

static TGmInfoRow getResultRow(uint32 charId, const string &name)
{
	TGmInfoRow row;
	row.push_back(CGmInfoCell::number(charId));
	row.push_back(CGmInfoCell::text(name));
	return row;
}

//-----------------------------------------------
/// The only character that was found is opened too
static void sendResult(const CGmRequest &request, uint32 order, const vector<TGmInfoRow> &rows)
{
	CCharacter *gm = request.getGm();
	if (gm == NULL)
		return;
	// he can have lost it while the history was looked for
	if (!gmMay(gm))
	{
		request.refuse();
		return;
	}
	CGmWindow::sendSection(request, "result", rows, vector<CGmInfoItem>());
	if (rows.size() == 1)
		sendOpen(gm, order, "player", (uint32)rows[0][0].Value, rows[0][1].Str);
}

/// Adds a deleted character that has a history to what was found
class CGmDeletedHistoryCallback : public IBackupFileReceiveCallback
{
public:
	CGmDeletedHistoryCallback(const CGmRequest &request, uint32 order, const CEntityId &character, const vector<TGmInfoRow> &rows)
		: _Request(request), _Order(order), _Character(character), _Rows(rows) {}

	void callback(const CFileDescription &fileDescription, IStream &dataStream) NL_OVERRIDE
	{
		CCharacter *gm = _Request.getGm();
		if (gm == NULL)
			return;
		if (!fileDescription.FileName.empty() && fileDescription.FileSize != 0 && gmMaySeeCharacter(gm, _Character))
		{
			// his name is only in the history
			TGmInfoRow row = getResultRow((uint32)_Character.getShortId(), _Request.Name);
			row.push_back(CGmInfoCell::number(0));
			row.push_back(CGmInfoCell::text(""));
			row.push_back(CGmInfoCell::text(""));
			row.push_back(CGmInfoCell::number(0));
			_Rows.insert(_Rows.begin(), row);
		}
		sendResult(_Request, _Order, _Rows);
	}

private:
	CGmRequest			_Request;
	uint32				_Order;
	CEntityId			_Character;
	vector<TGmInfoRow>	_Rows;
};

/// The number that was searched can be the id of a deleted character, whose history stays readable. A GM who may not see it
/// only gets what else was found.
class CGmDeletedCharacterCallback : public IGmGradeCallback
{
public:
	CGmDeletedCharacterCallback(const CGmRequest &request, uint32 order, const CEntityId &character, const vector<TGmInfoRow> &rows)
		: _Request(request), _Order(order), _Character(character), _Rows(rows) {}

	void gradesChecked(CCharacter *gm, bool allowed) NL_OVERRIDE
	{
		if (allowed && gmMaySeeCharacter(gm, _Character) && GM_HISTORY::isAvailable())
			GM_HISTORY::requestForCharacter(_Character, new CGmDeletedHistoryCallback(_Request, _Order, _Character, _Rows));
		else
			sendResult(_Request, _Order, _Rows);
	}

private:
	CGmRequest			_Request;
	uint32				_Order;
	CEntityId			_Character;
	vector<TGmInfoRow>	_Rows;
};

/// What a search found. It is sent when the grade of the GM is compared with those of all accounts in it.
class CGmSearch : public CRefCount
{
public:
	struct CHit
	{
		CEntityId	Character;
		uint32		UserId;			// 0 when the GM may not see the account
		string		UserName;
		string		Name;
		bool		OnlyByAccount;	// found by nothing but its account
	};

	CGmSearch(const CGmRequest &request, uint32 number) : _Request(request), _Order(getNextOrder()), _Number(number), _Waiting(0), _IsAnswered(false) {}

	void start(CCharacter *gm, const vector<CHit> &hits);
	void accountChecked(CCharacter *gm, uint32 userId, bool allowed);
	void gradesUnknown();

private:
	void finish(CCharacter *gm);

	CGmRequest		_Request;
	uint32			_Order;		// what the GM opens meanwhile stays
	uint32			_Number;
	vector<CHit>	_Hits;
	set<uint32>		_Refused;	// accounts of a higher grade
	uint			_Waiting;
	bool			_IsAnswered;
};

class CGmSearchGradeCallback : public IGmGradeCallback
{
public:
	CGmSearchGradeCallback(CGmSearch *search, uint32 userId) : _Search(search), _UserId(userId) {}

	void gradesChecked(CCharacter *gm, bool allowed) NL_OVERRIDE { _Search->accountChecked(gm, _UserId, allowed); }
	void gradesUnknown(CCharacter *gm) NL_OVERRIDE { _Search->gradesUnknown(); }

private:
	CSmartPtr<CGmSearch>	_Search;
	uint32					_UserId;
};

//-----------------------------------------------
void CGmSearch::start(CCharacter *gm, const vector<CHit> &hits)
{
	_Hits = hits;
	map<uint32, CEntityId> accounts;
	for (uint i = 0; i < _Hits.size(); ++i)
	{
		if (_Hits[i].UserId != 0)
			accounts[_Hits[i].UserId] = _Hits[i].Character;
	}
	if (accounts.empty())
	{
		finish(gm);
		return;
	}
	_Waiting = (uint)accounts.size();
	for (map<uint32, CEntityId>::const_iterator it = accounts.begin(); it != accounts.end() && !_IsAnswered; ++it)
		compareGrades(gm, it->second, new CGmSearchGradeCallback(this, it->first));
}

//-----------------------------------------------
void CGmSearch::accountChecked(CCharacter *gm, uint32 userId, bool allowed)
{
	if (!allowed)
		_Refused.insert(userId);
	if (--_Waiting == 0)
		finish(gm);
}

//-----------------------------------------------
void CGmSearch::gradesUnknown()
{
	if (!_IsAnswered)
		_Request.answer(false, "CSR_NOT_AVAILABLE");
	_IsAnswered = true;
}

//-----------------------------------------------
void CGmSearch::finish(CCharacter *gm)
{
	_IsAnswered = true;
	vector<TGmInfoRow> rows;
	for (uint i = 0; i < _Hits.size(); ++i)
	{
		const CHit &hit = _Hits[i];
		const bool showAccount = hit.UserId != 0 && _Refused.find(hit.UserId) == _Refused.end();
		if (hit.OnlyByAccount && !showAccount)
			continue;
		if (rows.size() == GM_INFO::MaxSearchResults)
		{
			CGmWindow::addField(rows, "more");
			break;
		}
		const CGuild *guild = getCharacterGuild(hit.Character);
		TGmInfoRow row = getResultRow((uint32)hit.Character.getShortId(), hit.Name);
		row.push_back(CGmInfoCell::number(showAccount ? hit.UserId : 0));
		row.push_back(CGmInfoCell::text(showAccount ? hit.UserName : ""));
		row.push_back(CGmInfoCell::text(guild != NULL ? guild->getName().toUtf8() : ""));
		row.push_back(CGmInfoCell::number(isInGame(hit.Character) ? 1 : 0));
		rows.push_back(row);
	}
	// the number of an account can also be that of a deleted character
	const CEntityId numbered = getCharacterId(_Number);
	if (_Number != 0 && getNameListEntry(numbered) == NULL)
		compareGrades(gm, numbered, new CGmDeletedCharacterCallback(_Request, _Order, numbered, rows));
	else
		sendResult(_Request, _Order, rows);
}

//-----------------------------------------------
static bool isSameLetter(ucchar letter, ucchar lowerLetter)
{
	return toLower(letter) == lowerLetter;
}

//-----------------------------------------------
/// Without copies: a search looks at the names of all characters. The name of the shard in brackets is left out.
static bool nameContains(const ucstring &entityName, const ucstring &lowerText)
{
	const ucstring::const_iterator end = find(entityName.begin(), entityName.end(), (ucchar)'(');
	return std::search(entityName.begin(), end, lowerText.begin(), lowerText.end(), isSameLetter) != end;
}

//-----------------------------------------------
static void search(const CGmRequest &request, CCharacter *gm)
{
	if (!isNameListReady())
	{
		request.answer(false, "CSR_NOT_AVAILABLE");
		return;
	}

	const ucstring text = toLower(ucstring::makeFromUtf8(request.Name));
	uint32 number = 0;
	if (request.Name.find_first_not_of("0123456789") == string::npos)
		fromString(request.Name, number);
	if (text.size() < 2 && number == 0)
	{
		sendResult(request, 0, vector<TGmInfoRow>());
		return;
	}

	const CEntityId exactId = findCharacter(gm, request.Name);
	// what fits exactly comes first: a part of a name can be in more names than are shown
	vector<CGmSearch::CHit> hits, partHits;
	const CEntityIdTranslator::TEntityCont &entities = CEntityIdTranslator::getInstance()->getRegisteredEntities();
	for (CEntityIdTranslator::TEntityCont::const_iterator it = entities.begin(); it != entities.end(); ++it)
	{
		const CEntityIdTranslator::CEntity &entity = it->second;
		const uint32 charId = (uint32)it->first.getShortId();
		const bool isExact = it->first == exactId || (number != 0 && charId == number);
		const bool accountFits = nlstricmp(entity.UserName, request.Name) == 0 || (number != 0 && entity.UId == number);
		if (!isExact && !accountFits && partHits.size() > GM_INFO::MaxSearchResults)
			continue;
		const bool isPart = nameContains(entity.EntityName, text);
		if (!isExact && !accountFits && !isPart)
			continue;

		CGmSearch::CHit hit;
		hit.Character = it->first;
		hit.UserId = gmMaySeeAccount(gm, entity.UId) ? entity.UId : 0;
		hit.UserName = entity.UserName;
		hit.Name = entity.EntityName.toUtf8();
		hit.OnlyByAccount = !isExact && !isPart;
		if (isExact || accountFits)
			hits.push_back(hit);
		else
			partHits.push_back(hit);
	}
	hits.insert(hits.end(), partHits.begin(), partHits.end());
	CSmartPtr<CGmSearch> found = new CGmSearch(request, number);
	found->start(gm, hits);
}

//-----------------------------------------------
/// True when the name of the character is also that of an account it does not belong to
static bool isNameOfOtherAccount(CCharacter *gm, const string &name, const CEntityId &character)
{
	const uint32 userId = PlayerManager.getPlayerId(character);
	const CEntityIdTranslator::TEntityCont &entities = CEntityIdTranslator::getInstance()->getRegisteredEntities();
	for (CEntityIdTranslator::TEntityCont::const_iterator it = entities.begin(); it != entities.end(); ++it)
	{
		if (it->second.UId != userId && nlstricmp(it->second.UserName, name) == 0)
			return gmMaySeeAccount(gm, it->second.UId);
	}
	return false;
}


//-----------------------------------------------------------------------------
// Guild window
//-----------------------------------------------------------------------------

/// value is id and name of the member, then what is left of it
static void requestMemberAction(const CGmRequest &request, const string &value)
{
	vector<string> fields;
	explode(value, string("\t"), fields);
	uint32 memberId;
	if (fields.size() < 2 || !fromString(fields[0], memberId) || fields[1].empty())
	{
		request.refuseMalformed();
		return;
	}
	const CEntityId member = getCharacterId(memberId);
	if (request.Action == "remove" && fields.size() == 2 && !request.Reason.empty())
	{
		GM_GUILD::removeMember(request, request.Id, request.Name, member, fields[1]);
		return;
	}
	if (request.Action == "grade" && fields.size() == 3)
	{
		const CGuildGrade::TGuildGrade grade = CGuildGrade::fromString(fields[2]);
		if (grade == CGuildGrade::Member || grade == CGuildGrade::Officer || grade == CGuildGrade::HighOfficer)
		{
			GM_GUILD::setGrade(request, request.Id, request.Name, member, fields[1], grade);
			return;
		}
	}
	uint32 leaderId;
	if (request.Action == "leader" && fields.size() == 3 && !request.Reason.empty() && fromString(fields[2], leaderId))
	{
		GM_GUILD::setLeader(request, request.Id, request.Name, member, fields[1], getCharacterId(leaderId));
		return;
	}
	request.refuseMalformed();
}

//-----------------------------------------------
static void requestGuild(const CGmRequest &request, const string &value)
{
	const string &action = request.Action;
	if (action == "overview" || action == "members" || action == "items" || action == "item")
	{
		CGuild *guild = CGuildManager::getInstance()->getGuildFromId(request.Id);
		if (guild != NULL)
			GM_GUILD::sendSection(request, guild, action, value);
		else
			request.answer(false, "CSR_BAD_GUILD");
		return;
	}

	if (!GM_HISTORY::isAvailable())
		request.answer(false, "CSR_NOT_AVAILABLE");
	else if (action == "history")
		GM_HISTORY::send(request);
	else if (action == "rename")
		GM_GUILD::rename(request, request.Id, request.Name, ucstring::makeFromUtf8(value));
	else if (action == "description")
		GM_GUILD::setDescription(request, request.Id, request.Name, ucstring::makeFromUtf8(value));
	else if (action == "add")
		GM_GUILD::addMember(request, request.Id, request.Name, value);
	else
		requestMemberAction(request, value);
}


//-----------------------------------------------------------------------------
// CGmWindow
//-----------------------------------------------------------------------------

void CGmWindow::open(CCharacter *gm, const string &command, const CEntityId &target, const string &text)
{
	if (!gmMay(gm, command))
	{
		nlwarning("ADMIN: Player %s has no right for '%s'", gm->getId().toString().c_str(), command.c_str());
		CCharacter::sendDynamicSystemMessage(gm->getEntityRowId(), "CSR_BAD_RIGHTS");
		return;
	}
	if (text.empty() && target.getType() != RYZOMID::player)
	{
		if (command == "playerinfo")
			sendOpen(gm, getNextOrder(), "search", 0, text);
		else
			CCharacter::sendDynamicSystemMessage(gm->getEntityRowId(), "CSR_BAD_TARGET");
		return;
	}

	if (command == "guildinfo")
	{
		CGuild *guild = text.empty() ? getCharacterGuild(target) : CGuildManager::getInstance()->getGuildByName(ucstring::makeFromUtf8(text));
		if (guild == NULL)
			guild = CGuildManager::getInstance()->getGuildFromId(parseGuildId(text));
		if (guild != NULL)
			sendOpen(gm, getNextOrder(), "guild", guild->getId(), guild->getName().toUtf8());
		else
			CCharacter::sendDynamicSystemMessage(gm->getEntityRowId(), "CSR_BAD_GUILD");
		return;
	}

	if (!isNameListReady())
	{
		CCharacter::sendDynamicSystemMessage(gm->getEntityRowId(), "CSR_NOT_AVAILABLE");
		return;
	}
	const CEntityId character = text.empty() ? target : findCharacter(gm, text);
	const string name = CEntityIdTranslator::getInstance()->getByEntity(character).toUtf8();
	if (!name.empty() && (text.empty() || !isNameOfOtherAccount(gm, text, character)))
		sendOpen(gm, getNextOrder(), "player", (uint32)character.getShortId(), name);
	else
		sendOpen(gm, getNextOrder(), "search", 0, text);
}

//-----------------------------------------------
static bool isUtf8(const string &text)
{
	return CUtfStringView(text).toUtf8(true) == text;
}

//-----------------------------------------------
void CGmWindow::request(CCharacter *gm, CGmRequest gmRequest, const string &subject, const string &value)
{
	if (!gmMay(gm, gmRequest.Window == "guild" ? "guildinfo" : ""))
	{
		gmRequest.refuse();
		return;
	}

	// a search has a text, the others an id and a name
	const string::size_type tab = subject.find('\t');
	const bool isSearch = gmRequest.Window == "search";
	const bool hasSubject = isSearch || (tab != string::npos && fromString(subject.substr(0, tab), gmRequest.Id));
	gmRequest.Name = isSearch ? subject : subject.substr(tab + 1);
	// 0 is the number of a typed command, from which less is asked
	if (gmRequest.Request == 0 || !hasSubject || !isUtf8(subject) || !isUtf8(value) || !isUtf8(gmRequest.Reason)
		|| CUtfStringView(gmRequest.Reason).count() > GM_INFO::MaxReasonLength)
	{
		gmRequest.refuseMalformed();
		return;
	}

	const string &action = gmRequest.Action;
	if (gmRequest.Window == "guild")
	{
		requestGuild(gmRequest, value);
	}
	else if (gmRequest.Window == "search" && action == "result")
	{
		search(gmRequest, gm);
	}
	else if (gmRequest.Window == "account" && action == "characters")
	{
		if (!gmMaySeeAccount(gm, gmRequest.Id))
			gmRequest.refuse();
		else if (!isNameListReady())
			gmRequest.answer(false, "CSR_NOT_AVAILABLE");
		else
			compareGrades(gm, getCharacterId(gmRequest.Id << 4), new CGmAccountCallback(gmRequest));
	}
	else if (gmRequest.Window != "player")
	{
		gmRequest.refuseMalformed();
	}
	else if (action == "overview" || action == "skills" || action == "fame" || action == "missions" || action == "animals"
		|| action == "items" || action == "item")
	{
		readCharacter(gmRequest, gm, value);
	}
	else if (action != "history")
	{
		GM_PLAYER::request(gmRequest, getCharacterId(gmRequest.Id), value);
	}
	else if (!gmMaySeeCharacter(gm, getCharacterId(gmRequest.Id)))
	{
		gmRequest.refuse();
	}
	else if (!GM_HISTORY::isAvailable() || (getGmCharacterState(getCharacterId(gmRequest.Id)) != GmCharacterOn && !isNameListReady()))
	{
		gmRequest.answer(false, "CSR_NOT_AVAILABLE");
	}
	else
	{
		GM_HISTORY::send(gmRequest);
	}
}

//-----------------------------------------------
/// The window learns the new name when its character or guild was renamed
static string getSubjectName(const CGmRequest &request)
{
	string name;
	if (request.Window == "player")
	{
		name = CEntityIdTranslator::getInstance()->getByEntity(getCharacterId(request.Id)).toUtf8();
	}
	else if (request.Window == "guild")
	{
		CGuild *guild = CGuildManager::getInstance()->getGuildFromId(request.Id);
		if (guild != NULL)
			name = guild->getName().toUtf8();
	}
	return name.empty() ? request.Name : name;
}

//-----------------------------------------------
void CGmWindow::sendSection(const CGmRequest &request, const string &section, const vector<TGmInfoRow> &rows, const vector<CGmInfoItem> &items)
{
	CCharacter *gm = request.getGm();
	if (gm == NULL)
		return;

	const uint count = (uint)max(rows.size(), items.size());
	CGmInfoMsg msg;
	msg.Kind = CGmInfoMsg::Section;
	msg.Request = request.Request;
	msg.Window = request.Window;
	msg.Id = request.Id;
	msg.Name = getSubjectName(request);
	msg.SectionName = section;
	msg.Parts = (uint16)max((count + GM_INFO::MaxPartRows - 1) / GM_INFO::MaxPartRows, 1u);
	for (msg.Part = 0; msg.Part < msg.Parts; ++msg.Part)
	{
		const uint first = msg.Part * GM_INFO::MaxPartRows;
		const uint last = first + GM_INFO::MaxPartRows;
		msg.Rows.assign(rows.begin() + min(first, (uint)rows.size()), rows.begin() + min(last, (uint)rows.size()));
		msg.Items.assign(items.begin() + min(first, (uint)items.size()), items.begin() + min(last, (uint)items.size()));
		PlayerManager.sendImpulseToClient(gm->getId(), "COMMAND:GM_INFO", msg);
	}
}

//-----------------------------------------------
CGmInfoItem CGmWindow::getItem(CCharacter *gm, const CGameItemPtr &itemPtr)
{
	CGameItemPtr item = itemPtr;
	CChatMessageItem link;
	CCharacter::fillItemLink(item, link);

	CGmInfoItem result;
	result.ItemId = item->getItemId().getRawId();
	result.SheetId = link.SheetId;
	result.Quality = link.Quality;
	result.Quantity = link.Quantity;
	result.Weight = link.Weight;
	result.UserColor = link.UserColor;
	result.NameId = item->sendNameId(gm);
	result.Enchant = link.Enchant;
	result.RMClassType = link.RMClassType;
	result.RMFaberStatType = link.RMFaberStatType;
	return result;
}

//-----------------------------------------------
void CGmWindow::sendItem(const CGmRequest &request, const CGameItemPtr &item, CCharacter *itemUser)
{
	sendItem(request, item, itemUser->getSkills());
}

//-----------------------------------------------
void CGmWindow::sendItem(const CGmRequest &request, const CGameItemPtr &itemPtr, const CSkills &skills)
{
	CCharacter *gm = request.getGm();
	if (gm == NULL)
		return;

	CGameItemPtr item = itemPtr;
	CGmInfoMsg msg;
	msg.Kind = CGmInfoMsg::Item;
	msg.Request = request.Request;
	msg.Window = request.Window;
	msg.Id = request.Id;
	msg.Name = getSubjectName(request);
	CCharacter::fillItemInfos(item, skills, gm->currentSessionId(), msg.ItemInfo);
	CCharacter::fillItemLink(item, msg.ItemInfo);
	// also the text of a scroll and a link or script: the client runs them only at the very start of the text
	if (!item->getCustomText().empty())
		msg.ItemInfo.Info.CustomText = ucstring("\n") + item->getCustomText();
	msg.ItemInfo.NameId = item->sendNameId(gm);
	msg.ItemInfo.CreatorName = CEntityIdTranslator::getInstance()->getByEntity(item->getCreator());
	msg.ItemInfo.Info.CreatorName = CEntityIdTranslator::getInstance()->getEntityNameStringId(item->getCreator());
	PlayerManager.sendImpulseToClient(gm->getId(), "COMMAND:GM_INFO", msg);
}

//-----------------------------------------------
void CGmWindow::sendLastOnline(const CGmRequest &request, const vector<uint32> &charIds)
{
	const uint32 requestId = addPending(request);
	// without the SU the window has no dates
	if (!IShardUnifierEvent::getInstance()->requestCharacterInfos(requestId, charIds, 0))
		removePending(requestId);
}

//-----------------------------------------------
uint32 CGmWindow::addPending(const CGmRequest &request)
{
	static uint32 lastRequestId = 0;
	if (++lastRequestId == 0)
		++lastRequestId;
	PendingRequests[lastRequestId] = request;
	return lastRequestId;
}

//-----------------------------------------------
void CGmWindow::removePending(uint32 requestId)
{
	PendingRequests.erase(requestId);
}

//-----------------------------------------------
/// Takes a request out, false when it is not there
static bool takePending(uint32 requestId, CGmRequest &request)
{
	TPendingRequests::iterator it = PendingRequests.find(requestId);
	if (it == PendingRequests.end())
		return false;
	request = it->second;
	PendingRequests.erase(it);
	return true;
}

//-----------------------------------------------
void CGmWindow::characterInfos(uint32 requestId, const vector<ENTITYLOC::TCharacterDate> &dates, const ENTITYLOC::TAccountInfo &account)
{
	// gmCheckGrades has its own numbers
	if (account.getUserId() != 0)
	{
		gmAccountInfo(requestId, account);
		return;
	}

	CGmRequest request;
	if (!takePending(requestId, request))
		return;
	CCharacter *gm = request.getGm();
	if (gm == NULL)
		return;
	const bool allowed = request.Window == "guild" ? gmMay(gm, "guildinfo") : gmMay(gm) && gmMaySeeAccount(gm, request.Id);
	if (!allowed)
	{
		request.refuse();
		return;
	}

	vector<TGmInfoRow> rows;
	for (uint i = 0; i < dates.size(); ++i)
	{
		rows.push_back(TGmInfoRow(1, CGmInfoCell::number(dates[i].getCharId())));
		rows.back().push_back(CGmInfoCell::date(dates[i].getLastPlayedDate()));
	}
	sendSection(request, "lastOnline", rows, vector<CGmInfoItem>());
}

//-----------------------------------------------
static const char *getRenameText(bool guild, CHARSYNC::TCharacterNameResult result)
{
	switch (result.getValue())
	{
	case CHARSYNC::TCharacterNameResult::cnr_ok:
		return "CSR_RENAME_OK";
	case CHARSYNC::TCharacterNameResult::cnr_already_exist:
		return guild ? "GUILD_NAME_ALREADY_EXISTS" : "CSR_NAME_EXISTS";
	case CHARSYNC::TCharacterNameResult::cnr_renamed_meanwhile:
		return guild ? "GUILD_BAD_SESSION" : "CSR_RENAMED_MEANWHILE";
	case CHARSYNC::TCharacterNameResult::cnr_not_available:
		return "CSR_NOT_AVAILABLE";
	default:
		return guild ? "GUILD_INVALID_NAME" : "CSR_BAD_NAME";
	}
}

//-----------------------------------------------
void CGmWindow::renameResult(uint32 requestId, bool guild, uint32 id, const ucstring &newName, CHARSYNC::TCharacterNameResult result)
{
	CGmRequest request;
	if (!takePending(requestId, request))
	{
		// the SU was gone meanwhile
		if (guild)
			CGuildManager::getInstance()->renameAnswered(id);
		return;
	}

	const bool ok = result == CHARSYNC::TCharacterNameResult::cnr_ok;
	if (guild)
		GM_GUILD::renameResult(request, id, newName, ok, getRenameText(guild, result));
	else
		GM_PLAYER::renameResult(request, getCharacterId(id), newName, ok, getRenameText(guild, result));
}

//-----------------------------------------------
void CGmWindow::dropPending(bool renames)
{
	// a rename may be done: the window says that its result is unknown
	for (TPendingRequests::iterator it = PendingRequests.begin(); it != PendingRequests.end();)
	{
		if ((it->second.Action == "rename") == renames)
			PendingRequests.erase(it++);
		else
			++it;
	}
}
