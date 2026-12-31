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

#ifndef RY_GM_HISTORY_H
#define RY_GM_HISTORY_H

#include "nel/misc/entity_id.h"

#include <string>

struct CGmRequest;
class CGuild;
class IBackupFileReceiveCallback;

/// What GMs did to a character or a guild: a text file for each in the folder gm_history of the backup service.
/// One line for each action, never executed, only shown.
namespace GM_HISTORY
{
	/// True when the backup service is there. An action is refused without it: it could not be written down.
	bool isAvailable();

	/// name is that of the character at the time of the action, values what was changed
	void addForCharacter(const CGmRequest &request, const NLMISC::CEntityId &character, const std::string &name, const std::string &values);
	void addForGuild(const CGmRequest &request, const CGuild *guild, const std::string &values);

	/// Sends the newest lines as the section "history" of the window that asked
	void send(const CGmRequest &request);
	/// Reads the file of a character, which is empty when no GM did anything to it
	void requestForCharacter(const NLMISC::CEntityId &character, IBackupFileReceiveCallback *callback);
}

#endif // RY_GM_HISTORY_H
