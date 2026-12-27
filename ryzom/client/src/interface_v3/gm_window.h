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

#ifndef CL_GM_WINDOW_H
#define CL_GM_WINDOW_H

#include "nel/misc/types_nl.h"

#include <string>

class CGmInfoMsg;

/// Between the server and the GM windows, whose content is in gm_window.lua
namespace GM_WINDOW
{
	/// Comfort only: the server checks each request itself
	bool isAllowed();
	/// Returns the number that the answer will have, never 0
	uint32 sendRequest(std::string window, std::string action, std::string subject, std::string value, std::string reason);
	void receive(const CGmInfoMsg &msg);
	/// Closes and empties the windows
	void reset();
}

#endif // CL_GM_WINDOW_H
