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
#include "gm_history.h"

#include "nel/misc/algo.h"
#include "nel/misc/eid_translator.h"
#include "game_share/backup_service_interface.h"
#include "game_share/ryzom_entity_id.h"

#include "guild_manager/guild.h"
#include "player_manager/character.h"
#include "player_manager/gm_window.h"

using namespace std;
using namespace NLMISC;

enum THistoryField
{
	hf_date,
	hf_gm_name,
	hf_gm_id,
	hf_name,
	hf_action,
	hf_values,
	hf_reason,
	nb_history_fields
};

//-----------------------------------------------
static string getHistoryFile(const string &kind, uint32 id)
{
	return toString("gm_history/%s_%u.txt", kind.c_str(), id);
}

//-----------------------------------------------
static string escapeField(const string &text)
{
	string result;
	for (string::const_iterator it = text.begin(); it != text.end(); ++it)
	{
		switch (*it)
		{
		case '\\':	result += "\\\\";	break;
		case '\t':	result += "\\t";	break;
		case '\n':	result += "\\n";	break;
		case '\r':	result += "\\r";	break;
		default:	result += *it;		break;
		}
	}
	return result;
}

//-----------------------------------------------
static string unescapeField(const string &text)
{
	string result;
	for (string::const_iterator it = text.begin(); it != text.end(); ++it)
	{
		if (*it != '\\' || it + 1 == text.end())
		{
			result += *it;
			continue;
		}
		++it;
		switch (*it)
		{
		case 't':	result += '\t';	break;
		case 'n':	result += '\n';	break;
		case 'r':	result += '\r';	break;
		default:	result += *it;	break;
		}
	}
	return result;
}

//-----------------------------------------------
static void addLine(const string &file, const CGmRequest &request, const string &name, const string &values)
{
	const bool hasGm = request.Gm != CEntityId::Unknown;
	string line = toString(CTime::getSecondsSince1970());
	line += "\t" + (hasGm ? CEntityIdTranslator::getInstance()->getByEntity(request.Gm).toUtf8() : string());
	line += "\t" + toString(hasGm ? (uint32)request.Gm.getShortId() : 0);
	line += "\t" + escapeField(name);
	line += "\t" + escapeField(request.Action);
	line += "\t" + escapeField(values);
	line += "\t" + escapeField(request.Reason);

	if (!GM_HISTORY::isAvailable())
	{
		// the backup service left while the action waited for an answer, the change stays
		nlwarning("ADMIN: not written to '%s': %s", file.c_str(), line.c_str());
		if (hasGm)
			CCharacter::sendDynamicSystemMessage(request.Gm, "CSR_HISTORY_NOT_WRITTEN");
		return;
	}
	BsiGlobal.append(file, line);
}

/// Sends the lines of a character once the grades are compared
class CGmHistoryGradeCallback : public IGmGradeCallback
{
public:
	CGmHistoryGradeCallback(const CGmRequest &request, const CEntityId &character, const vector<TGmInfoRow> &rows)
		: _Request(request), _Character(character), _Rows(rows) {}

	void gradesChecked(CCharacter *gm, bool allowed) NL_OVERRIDE
	{
		if (allowed && gmMaySeeCharacter(gm, _Character))
			CGmWindow::sendSection(_Request, "history", _Rows, vector<CGmInfoItem>());
		else
			_Request.refuse();
	}

	void gradesUnknown(CCharacter *gm) NL_OVERRIDE
	{
		_Request.answer(false, "CSR_NOT_AVAILABLE");
	}

private:
	CGmRequest			_Request;
	CEntityId			_Character;
	vector<TGmInfoRow>	_Rows;
};

/// Reads the file of a character or a guild, which does not exist before the first action
class CGmHistoryFileCallback : public IBackupFileReceiveCallback
{
public:
	explicit CGmHistoryFileCallback(const CGmRequest &request) : _Request(request) {}

	void callback(const CFileDescription &fileDescription, IStream &dataStream) NL_OVERRIDE
	{
		CCharacter *gm = _Request.getGm();
		if (gm == NULL)
			return;

		string text;
		if (!fileDescription.FileName.empty() && fileDescription.FileSize != 0)
		{
			text.resize(fileDescription.FileSize);
			dataStream.serialBuffer((uint8 *)&text[0], (uint)text.size());
		}
		vector<TGmInfoRow> rows;
		readRows(text, rows);

		if (_Request.Window == "guild")
		{
			if (gmMay(gm, "guildinfo"))
				CGmWindow::sendSection(_Request, "history", rows, vector<CGmInfoItem>());
			else
				_Request.refuse();
			return;
		}
		const CEntityId character(RYZOMID::player, _Request.Id, 0, 0);
		gmCheckGrades(gm, vector<CEntityId>(1, character), new CGmHistoryGradeCallback(_Request, character, rows));
	}

private:
	/// the newest line comes first
	static void readRows(const string &text, vector<TGmInfoRow> &rows)
	{
		vector<string> lines;
		explode(text, string("\n"), lines, true);
		for (uint i = (uint)lines.size(); i > 0 && rows.size() < GM_INFO::MaxHistoryRows; --i)
		{
			vector<string> fields;
			explode(lines[i - 1], string("\t"), fields);
			uint32 date;
			if (fields.size() != nb_history_fields || !fromString(fields[hf_date], date))
				continue;
			TGmInfoRow row;
			row.push_back(CGmInfoCell::date(date));
			row.push_back(CGmInfoCell::text(fields[hf_gm_name]));
			row.push_back(CGmInfoCell::text(unescapeField(fields[hf_name])));
			row.push_back(CGmInfoCell::text(unescapeField(fields[hf_action])));
			row.push_back(CGmInfoCell::text(unescapeField(fields[hf_values])));
			row.push_back(CGmInfoCell::text(unescapeField(fields[hf_reason])));
			rows.push_back(row);
		}
	}

	CGmRequest _Request;
};


namespace GM_HISTORY
{

//-----------------------------------------------
bool isAvailable()
{
	return BsiGlobal.isConnected();
}

//-----------------------------------------------
void addForCharacter(const CGmRequest &request, const CEntityId &character, const string &name, const string &values)
{
	addLine(getHistoryFile("char", (uint32)character.getShortId()), request, name, values);
}

//-----------------------------------------------
void addForGuild(const CGmRequest &request, const CGuild *guild, const string &values)
{
	addLine(getHistoryFile("guild", guild->getId()), request, guild->getName().toUtf8(), values);
}

//-----------------------------------------------
void send(const CGmRequest &request)
{
	BsiGlobal.requestFile(getHistoryFile(request.Window == "guild" ? "guild" : "char", request.Id), new CGmHistoryFileCallback(request));
}

//-----------------------------------------------
void requestForCharacter(const CEntityId &character, IBackupFileReceiveCallback *callback)
{
	BsiGlobal.requestFile(getHistoryFile("char", (uint32)character.getShortId()), callback);
}

} // namespace GM_HISTORY
