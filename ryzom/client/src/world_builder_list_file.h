// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010-2021  Winch Gate Property Limited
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



#ifndef CL_WORLD_BUILDER_LIST_FILE_H
#define CL_WORLD_BUILDER_LIST_FILE_H

#include <string>
#include <vector>

#include "nel/misc/types_nl.h"

/** The files of the world builder's decor change list and builder groups, one per character, and the palette's. These
  * functions show no message: they return whether they worked, and the caller names the file in its message.
  */

/** save/decor-changes_<application>_<login host>_<char id>_<first connection>.tsv. Application and login host keep only
  * [a-z0-9], every other byte is '-' and its two hex digits, so no two of them meet on a file system blind to case and
  * the name splits at its '_' into exactly these parts.
  */
std::string decorListFileName(const std::string &application, const std::string &loginHost, uint32 charId, uint32 firstConnection);

/// The decor change lists of the char id in the save folder, of any first connection
void findDecorListsOfChar(const std::string &application, const std::string &loginHost, uint32 charId, std::vector<std::string> &files);

/** The lines of the file, whatever its header. False for a file that is there but can't be read, or that has 2^31 bytes
  * or more, which NeL's file size, a sint32, would read as empty or as its first bytes. A missing or empty file has no
  * lines. exists: the file is there.
  */
bool readListLines(const std::string &fileName, std::vector<std::string> &lines, bool &exists);

/// readListLines, also false for a file whose header is not this one: a file this client does not know is never replaced
bool readListFile(const std::string &fileName, const std::string &header, std::vector<std::string> &lines);

/// The lines go to a new backup next to the file, never over an existing one; backup is the name tried last.
bool backUpListFile(const std::string &fileName, const std::vector<std::string> &lines, std::string &backup);

/// Writes text over fileName, which keeps its old text when the write fails.
bool replaceListFile(const std::string &fileName, const std::string &text);

/// Moves the file onto a new backup next to it, never over an existing one; backup is the name tried last.
bool moveListToBackup(const std::string &fileName, std::string &backup);

#endif // CL_WORLD_BUILDER_LIST_FILE_H
