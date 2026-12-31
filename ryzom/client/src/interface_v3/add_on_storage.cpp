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

#include "stdpch.h"
#include "add_on_storage.h"

#include "nel/misc/path.h"
#include "nel/misc/utf_string_view.h"

#ifndef NL_OS_WINDOWS
#include <sys/stat.h>
#endif

using namespace NLMISC;
using namespace NLGUI;
using namespace std;

// ***************************************************************************
const char *const CAddOnStorage::AddOnRoot = "uiaddon";
const char *const CAddOnStorage::SavedName = "saved";

static const uint	MaxNameLength = 64;					// without the extension
static const uint32	MaxFileSize = 8 * 1024 * 1024;
static const uint32	MaxTotalSize = 32 * 1024 * 1024;
static const uint	MaxFileCount = 50;

static const char *const	TmpExtension = ".tmp";


// ***************************************************************************
enum TFileKind
{
	NoFile,
	OrdinaryFile,
	OtherFile		// a directory, a device, a link, or a file with a second name (hard link): it can be a file elsewhere
};

/// The kind of a file as such, and its size. CFile::getFileSize() takes a '@' in a path for one in a big file, and has 32 bits.
static TFileKind	getFileInfo(const string &path, uint64 &size)
{
	size = 0;
#ifdef NL_OS_WINDOWS
	// a link is opened itself: one to a file that is not there yet would look like no file, and a write would make that file
	HANDLE file = CreateFileW(nlUtf8ToWide(path), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
	if (file == INVALID_HANDLE_VALUE)
	{
		const DWORD error = GetLastError();
		return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? NoFile : OtherFile;
	}
	BY_HANDLE_FILE_INFORMATION info;
	const bool ok = GetFileInformationByHandle(file, &info) != 0;
	CloseHandle(file);
	if (ok)
		size = ((uint64)info.nFileSizeHigh << 32) | info.nFileSizeLow;
	if (!ok || (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 || info.nNumberOfLinks != 1)
		return OtherFile;
#else
	struct stat info;
	if (lstat(path.c_str(), &info) != 0)
		return errno == ENOENT || errno == ENOTDIR ? NoFile : OtherFile;
	size = info.st_size;
	if (!S_ISREG(info.st_mode) || info.st_nlink != 1)
		return OtherFile;
#endif
	return OrdinaryFile;
}

/// Is a path below the directory of an add-on, taken as it is written, reached without a link?
static bool	isInAddOn(const string &addOnDirectory, const string &relativePath)
{
	// (the root of a drive ends with its slash already)
	return toLowerAscii(CFile::getResolvedPath(addOnDirectory + relativePath))
	    == toLowerAscii(CPath::standardizePath(CFile::getResolvedPath(addOnDirectory)) + relativePath);
}

/// The same for a saved file of an add-on, which must not be reached through a link either
static TFileKind	getFileKind(const string &addOnDirectory, const string &fileName, uint64 &size)
{
	const string relativePath = string(CAddOnStorage::SavedName) + "/" + fileName;
	const TFileKind kind = getFileInfo(addOnDirectory + relativePath, size);
	return kind == OrdinaryFile && !isInAddOn(addOnDirectory, relativePath) ? OtherFile : kind;
}

// ***************************************************************************
/// The text with a '?' for each byte that is no UTF-8, and for each zero byte
static string	repairText(const string &text)
{
	string result = text;
	string::size_type offset = 0;
	while (offset < text.size())
	{
		const string::size_type start = offset;
		uint32 c;
		if (!CUtfStringView::decodeStrict(text, offset, c) || c == 0)
		{
			result[start] = '?';
			offset = start + 1;
		}
	}
	return result;
}

// ***************************************************************************
/// Checks the name of a saved file and puts it in lowercase
static bool	checkName(string &name, string &error)
{
	name = toLowerAscii(name);
	const string extension = CFile::getExtension(name);
	const string base = name.substr(0, name.size() - min(name.size(), extension.size() + 1));
	if ((extension == "txt" || extension == "json") && !base.empty() && base.size() <= MaxNameLength
	    && base.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == string::npos && base[0] != '_' && base[0] != '-'
	    && !CFile::hasWindowsDeviceName(name))
	{
		return true;
	}
	error = toString("'%s' is no name for a saved file: use up to %u letters a-z, digits, '_' and '-', starting with a letter or "
	                 "digit, then .txt or .json, and no name of a Windows device", repairText(name.substr(0, 2 * MaxNameLength)).c_str(), MaxNameLength);
	return false;
}

// ***************************************************************************
static string	getFileDirectory(const string &file)
{
	// (getPath() looks for a backslash only where no slash is)
	return CPath::makePathAbsolute(CFile::getPath(CPath::standardizePath(file, false)), CPath::getCurrentPath(), true);
}

// ***************************************************************************
bool	CAddOnStorage::isAddOnFile(const string &file)
{
	return startsWith(toLowerAscii(getFileDirectory(file)), toLowerAscii(CPath::getFullPath(AddOnRoot)));
}

// ***************************************************************************
string	CAddOnStorage::getAddOnDirectory(const string &xmlFile, const string &luaFile, string &error)
{
	const string directory = getFileDirectory(xmlFile);
	if (!isAddOnFile(xmlFile) || directory.size() == CPath::getFullPath(AddOnRoot).size())
	{
		error = toString("no storage: '%s' needs its own folder below %s", xmlFile.c_str(), AddOnRoot);
		return "";
	}
	if (!startsWith(toLowerAscii(getFileDirectory(luaFile)), toLowerAscii(directory)))
	{
		error = toString("no storage: '%s' does not lie in '%s', the folder of the .xml", luaFile.c_str(), directory.c_str());
		return "";
	}
	return directory;
}

// ***************************************************************************
CAddOnStorage::CAddOnStorage(const string &addOnDirectory)
	: _AddOnDirectory(addOnDirectory)
{
}

// ***************************************************************************
bool	CAddOnStorage::hasDirectory() const
{
	uint64 size;
	return getFileInfo(_AddOnDirectory + SavedName, size) != NoFile;
}

// ***************************************************************************
bool	CAddOnStorage::checkDirectory(string &error) const
{
	if (CFile::isDirectory(getPath()) && isInAddOn(_AddOnDirectory, SavedName))
		return true;
	error = toString("'%s' is not a folder, or a link to another one", getPath().c_str());
	return false;
}

// ***************************************************************************
bool	CAddOnStorage::read(const string &name, string &text, bool &found, string &error) const
{
	found = false;
	string fileName = name;
	if (!checkName(fileName, error))
		return false;
	if (!hasDirectory())
		return true;
	if (!checkDirectory(error))
		return false;

	const string path = getPath() + fileName;
	uint64 size;
	const TFileKind kind = getFileKind(_AddOnDirectory, fileName, size);
	found = kind != NoFile;
	if (!found)
		return true;
	if (kind != OrdinaryFile)
	{
		error = toString("'%s' is not read: it is no file, a link, has a second name or cannot be opened", path.c_str());
		return false;
	}
	if (size > MaxFileSize)
	{
		error = toString("'%s' is larger than %u MB", path.c_str(), MaxFileSize / (1024 * 1024));
		return false;
	}
	FILE *file = nlfopen(path, "rb");
	if (!file)
	{
		error = toString("'%s' cannot be opened: %s", path.c_str(), strerror(errno));
		return false;
	}
	text.resize((size_t)size);
	const bool ok = text.empty() || fread(&text[0], 1, text.size(), file) == text.size();
	fclose(file);
	if (!ok)
	{
		error = toString("'%s' cannot be read", path.c_str());
		return false;
	}
	// an editor can put a byte order mark in front
	if (startsWith(text, "\xEF\xBB\xBF"))
		text.erase(0, 3);
	if (repairText(text) != text)
	{
		error = toString("'%s' is damaged: it is no UTF-8 text", path.c_str());
		return false;
	}
	return true;
}

// ***************************************************************************
bool	CAddOnStorage::write(const string &name, const string &text, string &error) const
{
	string fileName = name;
	if (!checkName(fileName, error))
		return false;
	if (text.size() > MaxFileSize)
	{
		error = toString("the text is larger than %u MB", MaxFileSize / (1024 * 1024));
		return false;
	}
	if (repairText(text) != text)
	{
		error = "the text is no UTF-8, or has a zero byte";
		return false;
	}

	// (not made when the directory of the add-on is gone)
	if (!hasDirectory() && !CFile::createDirectory(getPath()))
	{
		error = toString("'%s' cannot be created: %s", getPath().c_str(), strerror(errno));
		return false;
	}
	if (!checkDirectory(error))
		return false;

	vector<string> files;
	CPath::getPathContent(getPath(), false, false, true, files, NULL, true);
	uint count = 1;
	uint64 size, oldSize = 0, totalSize = text.size();
	bool isNew = true;
	for (uint i = 0; i < files.size(); ++i)
	{
		const string other = toLowerAscii(CFile::getFilename(files[i]));
		// (what a crash left of another write is no saved file)
		if (endsWith(other, TmpExtension))
			continue;
		getFileInfo(files[i], size);
		if (other == fileName)
		{
			isNew = false;
			oldSize = size;
			continue;
		}
		++count;
		totalSize += size;
	}
	// The player can have put more files there: what does not make it worse is still written
	if ((isNew && count > MaxFileCount) || (text.size() > oldSize && totalSize > MaxTotalSize))
	{
		error = toString("the add-on would have more than %u files or %u MB in '%s'", MaxFileCount, MaxTotalSize / (1024 * 1024), getPath().c_str());
		return false;
	}

	// The new text is complete before it replaces the old one, so a crash leaves one of the two
	const string path = getPath() + fileName;
	const string tmpPath = path + TmpExtension;
	const TFileKind tmpKind = getFileKind(_AddOnDirectory, fileName + TmpExtension, size);
	if (tmpKind == OtherFile || (tmpKind == OrdinaryFile && !CFile::deleteFile(tmpPath)))
	{
		error = toString("'%s' is in the way", tmpPath.c_str());
		return false;
	}
	FILE *file = nlfopen(tmpPath, "wb");
	if (!file)
	{
		error = toString("'%s' cannot be written: %s", tmpPath.c_str(), strerror(errno));
		return false;
	}
	errno = 0;
	bool ok = text.empty() || fwrite(text.data(), 1, text.size(), file) == text.size();
	ok = fclose(file) == 0 && ok;
	if (!ok || !CFile::replaceFile(path, tmpPath))
	{
		const string reason = ok ? "it cannot be replaced" : strerror(errno);
		CFile::deleteFile(tmpPath);
		error = toString("'%s' cannot be written, the file is as it was: %s", path.c_str(), reason.c_str());
		return false;
	}
	return true;
}

// ***************************************************************************
bool	CAddOnStorage::remove(const string &name, string &error) const
{
	string fileName = name;
	if (!checkName(fileName, error))
		return false;
	if (!hasDirectory())
		return true;
	if (!checkDirectory(error))
		return false;

	const string path = getPath() + fileName;
	uint64 size;
	const TFileKind kind = getFileKind(_AddOnDirectory, fileName, size);
	if (kind == NoFile)
		return true;
	if (kind == OrdinaryFile && CFile::deleteFile(path))
		return true;
	error = toString("'%s' cannot be removed", path.c_str());
	return false;
}

// ***************************************************************************
bool	CAddOnStorage::list(vector<string> &names, string &error) const
{
	names.clear();
	if (!hasDirectory())
		return true;
	if (!checkDirectory(error))
		return false;

	vector<string> files;
	CPath::getPathContent(getPath(), false, false, true, files);
	for (uint i = 0; i < files.size(); ++i)
	{
		// only what read() finds: other files the player put there have no name for the add-on
		string name = CFile::getFilename(files[i]);
		string noName;
		uint64 size;
		if (checkName(name, noName) && getFileKind(_AddOnDirectory, name, size) == OrdinaryFile)
			names.push_back(name);
	}
	// where the file system knows capitals, two files can have one name here
	std::sort(names.begin(), names.end());
	names.erase(std::unique(names.begin(), names.end()), names.end());
	return true;
}

// ***************************************************************************
// The functions of the table. Their upvalue is the directory of the add-on: a script cannot reach it.

static int	luaFailed(lua_State *ls, const string &error)
{
	lua_pushnil(ls);
	lua_pushlstring(ls, error.data(), error.size());
	return 2;
}

/// A text argument; a number is not taken for one. An error is returned to the script, never raised.
static bool	luaGetText(lua_State *ls, int index, string &text, string &error)
{
	if (lua_type(ls, index) != LUA_TSTRING)
	{
		error = toString("argument %d is not a string (the functions are called with a dot, not with a colon)", index);
		return false;
	}
	size_t length;
	const char *str = lua_tolstring(ls, index, &length);
	text.assign(str, length);
	return true;
}

static CAddOnStorage	luaGetStorage(lua_State *ls)
{
	return CAddOnStorage(lua_tostring(ls, lua_upvalueindex(1)));
}

static int	luaRead(lua_State *ls)
{
	string name, text, error;
	bool found = false;
	if (!luaGetText(ls, 1, name, error) || !luaGetStorage(ls).read(name, text, found, error))
		return luaFailed(ls, error);
	if (!found)
	{
		lua_pushnil(ls);
		return 1;
	}
	lua_pushlstring(ls, text.data(), text.size());
	return 1;
}

static int	luaWrite(lua_State *ls)
{
	string name, text, error;
	if (!luaGetText(ls, 1, name, error) || !luaGetText(ls, 2, text, error) || !luaGetStorage(ls).write(name, text, error))
		return luaFailed(ls, error);
	lua_pushboolean(ls, 1);
	return 1;
}

static int	luaRemove(lua_State *ls)
{
	string name, error;
	if (!luaGetText(ls, 1, name, error) || !luaGetStorage(ls).remove(name, error))
		return luaFailed(ls, error);
	lua_pushboolean(ls, 1);
	return 1;
}

static int	luaList(lua_State *ls)
{
	vector<string> names;
	string error;
	if (!luaGetStorage(ls).list(names, error))
		return luaFailed(ls, error);
	lua_newtable(ls);
	for (uint i = 0; i < names.size(); ++i)
	{
		lua_pushlstring(ls, names[i].data(), names[i].size());
		lua_rawseti(ls, -2, i + 1);
	}
	return 1;
}

static int	luaPath(lua_State *ls)
{
	const string path = luaGetStorage(ls).getPath();
	lua_pushlstring(ls, path.data(), path.size());
	return 1;
}

/// For each function of an add-on without storage; the upvalue is the reason
static int	luaNoStorage(lua_State *ls)
{
	lua_pushnil(ls);
	lua_pushvalue(ls, lua_upvalueindex(1));
	return 2;
}

// ***************************************************************************
void	CAddOnStorage::push(CLuaState &ls, const string &addOnDirectory, const string &error)
{
	static const struct
	{
		const char *Name;
		lua_CFunction Function;
	} functions[] = {
		{ "read", luaRead },
		{ "write", luaWrite },
		{ "remove", luaRemove },
		{ "list", luaList },
		{ "path", luaPath },
	};

	ls.newTable();
	for (uint i = 0; i < sizeof(functions) / sizeof(functions[0]); ++i)
	{
		ls.push(functions[i].Name);
		ls.push(addOnDirectory.empty() ? error : addOnDirectory);
		ls.pushCClosure(addOnDirectory.empty() ? luaNoStorage : functions[i].Function, 1);
		ls.setTable(-3);
	}
}
