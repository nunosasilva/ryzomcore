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

#ifndef RY_GM_INFO_H
#define RY_GM_INFO_H

#include "chat_message.h"

namespace GM_INFO
{
	enum
	{
		Version = 1,
		MaxReasonLength = 200,
		MaxPartRows = 50,		// rows and items of one message: a long list does not hold up the next one
		MaxSearchResults = 100,
		MaxHistoryRows = 200
	};

	const uint32 MinPenaltyTime = 1;				// seconds
	const uint32 MaxPenaltyTime = 30 * 24 * 60 * 60;
}

/// One value of a row of the GM windows
class CGmInfoCell
{
public:
	enum TType
	{
		Text,		// shown as it is
		Key,		// a translation key
		StringId,	// a dynamic string of the receiver
		Place,		// a place name id
		Title,		// a title id, the number is the gender
		Number,
		Date,		// seconds since 1970, 0 when there is none
		NbTypes
	};

	CGmInfoCell() : Type(Text), Value(0) {}

	static CGmInfoCell text(const std::string &str) { return CGmInfoCell(Text, str, 0); }
	static CGmInfoCell key(const std::string &str) { return CGmInfoCell(Key, str, 0); }
	static CGmInfoCell stringId(uint32 id) { return CGmInfoCell(StringId, "", id); }
	static CGmInfoCell place(const std::string &str) { return CGmInfoCell(Place, str, 0); }
	static CGmInfoCell title(const std::string &str, uint32 gender) { return CGmInfoCell(Title, str, gender); }
	static CGmInfoCell number(sint64 value) { return CGmInfoCell(Number, "", value); }
	static CGmInfoCell date(uint32 value) { return CGmInfoCell(Date, "", value); }

	void serial(NLMISC::IStream &stream)
	{
		stream.serialEnum(Type);
		if (Type < Text || Type >= NbTypes)
			throw NLMISC::EInvalidDataStream(stream);
		if (Type <= Title && Type != StringId)
			stream.serial(Str);
		if (Type >= Title || Type == StringId)
			stream.serial(Value);
	}

	TType		Type;
	std::string	Str;	// UTF-8
	sint64		Value;

private:
	CGmInfoCell(TType type, const std::string &str, sint64 value) : Type(type), Str(str), Value(value) {}
};

typedef std::vector<CGmInfoCell> TGmInfoRow;

/// An item in a slot of a player's or guild's inventory, as the page of items shows it
class CGmInfoItem
{
public:
	CGmInfoItem()
	: Slot(0), ItemId(0), Quality(0), Quantity(0), Weight(0), UserColor(0), NameId(0), Enchant(0),
	  RMClassType(0), RMFaberStatType(0), Worn(0)
	{
	}

	void serial(NLMISC::IStream &stream)
	{
		stream.serial(Slot);
		stream.serial(ItemId);
		stream.serial(SheetId);
		stream.serial(Quality);
		stream.serial(Quantity);
		stream.serial(Weight);
		stream.serial(UserColor);
		stream.serial(NameId);
		stream.serial(Enchant);
		stream.serial(RMClassType);
		stream.serial(RMFaberStatType);
		stream.serial(Worn);
	}

	uint32				Slot;
	uint64				ItemId;
	NLMISC::CSheetId	SheetId;
	uint32				Quality;
	uint32				Quantity;
	uint32				Weight;
	sint32				UserColor;
	uint32				NameId;
	uint32				Enchant;
	sint32				RMClassType;
	sint32				RMFaberStatType;
	uint8				Worn;
};

/// COMMAND:GM_INFO, what the EGS answers to a GM window
class CGmInfoMsg
{
public:
	enum TKind
	{
		Open,		// open the window of the subject, Request is 0 and Order counts up
		Section,	// rows and items of a section, one part of Parts
		Item,		// the details of one item
		Result,		// an action is done or refused
		NbKinds
	};

	CGmInfoMsg() : Kind(Section), Request(0), Order(0), Id(0), Part(0), Parts(1), Ok(false) {}

	void serial(NLMISC::IStream &stream)
	{
		stream.serialVersion(GM_INFO::Version);
		stream.serialEnum(Kind);
		if (Kind < Open || Kind >= NbKinds)
			throw NLMISC::EInvalidDataStream(stream);
		stream.serial(Request);
		stream.serial(Window);
		stream.serial(Id);
		stream.serial(Name);
		switch (Kind)
		{
		case Open:
			stream.serial(Order);
			break;
		case Section:
			stream.serial(SectionName);
			stream.serial(Part);
			stream.serial(Parts);
			serialRows(stream);
			stream.serialCont(Items);
			break;
		case Item:
			stream.serial(ItemInfo);
			break;
		case Result:
			stream.serial(SectionName);
			stream.serial(Ok);
			break;
		default:
			break;
		}
	}

	TKind						Kind;
	uint32						Request;		// number the client gave its request
	uint32						Order;			// Open: number of the opening, of this EGS
	std::string					Window;			// player, account, guild, search
	uint32						Id;				// character id, user id or guild id
	std::string					Name;			// UTF-8, search: the text
	std::string					SectionName;	// Result: the action
	uint16						Part;
	uint16						Parts;
	std::vector<TGmInfoRow>		Rows;
	std::vector<CGmInfoItem>	Items;
	CChatMessageItem			ItemInfo;
	bool						Ok;

private:
	void serialRows(NLMISC::IStream &stream)
	{
		uint32 count = (uint32)Rows.size();
		stream.serial(count);
		if (count > GM_INFO::MaxPartRows)
			throw NLMISC::EInvalidDataStream(stream);
		Rows.resize(count);
		for (uint i = 0; i < count; ++i)
			stream.serialCont(Rows[i]);
	}
};

#endif // RY_GM_INFO_H
