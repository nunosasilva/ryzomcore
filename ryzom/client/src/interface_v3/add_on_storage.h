// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2026  Winch Gate Property Limited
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

#ifndef NL_ADD_ON_STORAGE_H
#define NL_ADD_ON_STORAGE_H

#include "nel/misc/types_nl.h"
#include "nel/gui/lua_helper.h"

#include <string>
#include <vector>


// ***************************************************************************
/**
 * The files an interface add-on saves: texts in the directory "saved" of its own directory below "uiaddon". The client
 * never loads anything from there itself (see CPath::setClosedDirectories), and the files are no programs.
 *
 * The functions return false and set error when they fail.
 */
class CAddOnStorage
{
public:

	/// Directory of the add-ons, and of the saved files in the one of an add-on
	static const char *const AddOnRoot;
	static const char *const SavedName;

	/// Is a file below AddOnRoot?
	static bool	isAddOnFile(const std::string &file);

	/** Directory of the add-on whose interface file loads a script. Empty, with error set, when it has none of its own:
	 *	the files are not below AddOnRoot, are directly in it, or the script belongs to another add-on.
	 */
	static std::string	getAddOnDirectory(const std::string &xmlFile, const std::string &luaFile, std::string &error);

	/// \param addOnDirectory as getAddOnDirectory() returns it
	explicit CAddOnStorage(const std::string &addOnDirectory);

	/// \param found false when there is no such file, which is no error
	bool	read(const std::string &name, std::string &text, bool &found, std::string &error) const;
	bool	write(const std::string &name, const std::string &text, std::string &error) const;
	bool	remove(const std::string &name, std::string &error) const;
	bool	list(std::vector<std::string> &names, std::string &error) const;

	/// Full path of the directory of the saved files, with a '/' at its end
	std::string	getPath() const { return _AddOnDirectory + SavedName + "/"; }

	/** Pushes the table with the functions an add-on calls (read, write, remove, list, path)
	 *	\param addOnDirectory empty for an add-on without storage: each function then returns nil and error
	 */
	static void	push(NLGUI::CLuaState &ls, const std::string &addOnDirectory, const std::string &error);

private:
	bool	hasDirectory() const;
	/// The directory of the saved files is there and is no link to another place
	bool	checkDirectory(std::string &error) const;

	std::string	_AddOnDirectory;
};


#endif // NL_ADD_ON_STORAGE_H

/* End of add_on_storage.h */
