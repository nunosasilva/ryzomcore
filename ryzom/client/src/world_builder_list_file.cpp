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



#include "stdpch.h"
#include "world_builder_list_file.h"

#include <cerrno>

#include "nel/misc/common.h"
#include "nel/misc/file.h"
#include "nel/misc/path.h"

#ifndef NL_OS_WINDOWS
#	include <fcntl.h>
#endif

using namespace std;
using namespace NLMISC;

static const char *DecorListFolder = "save/";
static const char *DecorListPrefix = "decor-changes_";
static const char *DecorListExtension = ".tsv";
// the byte order mark an editor may put before UTF-8 text, as CI18N::readTextFile knows it
static const std::string Utf8Header = "\xEF\xBB\xBF";

static std::string encodeNamePart(const std::string &text)
{
	std::string part;
	for (std::string::size_type i = 0; i < text.size(); ++i)
	{
		uint8 c = (uint8)text[i];
		if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
			part += (char)c;
		else
			part += toString("-%02x", (uint)c);
	}
	return part;
}

std::string decorListFileName(const std::string &application, const std::string &loginHost, uint32 charId, uint32 firstConnection)
{
	return std::string(DecorListFolder) + DecorListPrefix + encodeNamePart(application) + "_" + encodeNamePart(loginHost) + "_" +
		toString(charId) + "_" + toString(firstConnection) + DecorListExtension;
}

// the first connection as decorListFileName writes it: "0" or digits without a leading zero, at most 2^32 - 1
static bool isFirstConnectionPart(const std::string &part)
{
	static const std::string maxPart = "4294967295";
	if (part.empty() || part.size() > maxPart.size() || part.find_first_not_of("0123456789") != std::string::npos)
		return false;
	if (part[0] == '0')
		return part.size() == 1;
	return part.size() < maxPart.size() || part <= maxPart;
}

// fileName, without its folder, is a decor change list of the char id of that application and login host, of any first
// connection
static bool isDecorListOfChar(const std::string &fileName, const std::string &application, const std::string &loginHost, uint32 charId)
{
	std::string::size_type prefix = strlen(DecorListPrefix), extension = strlen(DecorListExtension);
	if (fileName.size() <= prefix + extension || fileName.compare(0, prefix, DecorListPrefix) != 0 ||
		fileName.compare(fileName.size() - extension, extension, DecorListExtension) != 0)
		return false;
	std::vector<std::string> parts;
	explode(fileName.substr(prefix, fileName.size() - prefix - extension), std::string("_"), parts, false);
	return parts.size() == 4 && parts[0] == encodeNamePart(application) && parts[1] == encodeNamePart(loginHost) &&
		parts[2] == toString(charId) && isFirstConnectionPart(parts[3]);
}

void findDecorListsOfChar(const std::string &application, const std::string &loginHost, uint32 charId, std::vector<std::string> &files)
{
	std::vector<std::string> content;
	CPath::getPathContent(DecorListFolder, false, false, true, content);
	for (uint i = 0; i < content.size(); ++i)
	{
		if (isDecorListOfChar(CFile::getFilename(content[i]), application, loginHost, charId))
			files.push_back(content[i]);
	}
}

static bool readTextFile(const std::string &fileName, std::vector<std::string> &lines)
{
	std::string text;
	CIFile f;
	if (!f.open(fileName) || !f.readAll(text))
	{
		nlwarning("WorldBuilder: can't read '%s'", fileName.c_str());
		return false;
	}
	// an editor may have saved the file with a UTF-8 byte order mark, which would hide the header
	if (text.compare(0, Utf8Header.size(), Utf8Header) == 0)
		text.erase(0, Utf8Header.size());
	explode(text, std::string("\n"), lines, true);
	// a file edited on Windows may have CRLF line ends; its blank lines go as explode drops the LF ones
	for (uint i = (uint)lines.size(); i-- > 0; )
	{
		if (!lines[i].empty() && lines[i][lines[i].size() - 1] == '\r')
			lines[i].resize(lines[i].size() - 1);
		if (lines[i].empty())
			lines.erase(lines.begin() + i);
	}
	return true;
}

// CIFile takes its size from CFile::getFileSize as a sint32. The byte at 2^31 - 1, LONG_MAX where long has 32 bits, is
// there only in a file of 2^31 bytes or more. Only a missing file is none: a held one, or one a 32-bit build can't
// open for its size (EOVERFLOW), is there.
static bool isListFileSizeReadable(const std::string &fileName, bool &exists)
{
	FILE *f = nlfopen(fileName, "rb");
	exists = f != NULL || errno != ENOENT;
	if (!f)
	{
		if (exists)
			nlwarning("WorldBuilder: can't open '%s': %s", fileName.c_str(), strerror(errno));
		return !exists;
	}
	bool readable = fseek(f, 0x7fffffffL, SEEK_SET) == 0 && fgetc(f) == EOF && feof(f) && !ferror(f);
	fclose(f);
	if (!readable)
		nlwarning("WorldBuilder: '%s' has 2 GB or more, or can't be read", fileName.c_str());
	return readable;
}

bool readListLines(const std::string &fileName, std::vector<std::string> &lines, bool &exists)
{
	lines.clear();
	if (!isListFileSizeReadable(fileName, exists))
		return false;
	// isExists, as fileExists opens the file and so takes a held one for a missing one; CIFile can't open an empty
	// file, which is read as one without lines
	return !exists || readTextFile(fileName, lines) || !CFile::isExists(fileName) || CFile::getFileSize(fileName) == 0;
}

bool readListFile(const std::string &fileName, const std::string &header, std::vector<std::string> &lines)
{
	bool exists;
	return readListLines(fileName, lines, exists) && (lines.empty() || lines[0] == header);
}

static bool writeTextFile(const std::string &fileName, const std::string &text)
{
	CFile::createDirectoryTree(CFile::getPath(fileName));
	// the .new of replaceListFile: COFile's own temporary file would stay behind after a failed rename
	try
	{
		COFile f;
		if (f.open(fileName))
		{
			f.serialBuffer((uint8 *)text.c_str(), (uint)text.size());
			if (f.close())
				return true;
		}
		nlwarning("WorldBuilder: can't write '%s'", fileName.c_str());
	}
	catch (const Exception &e)
	{
		nlwarning("WorldBuilder: error while writing '%s': %s", fileName.c_str(), e.what());
	}
	return false;
}

/** The list files of one character can be written by two clients only in the login gap (one account online twice),
  * and the palette is the player's own: a failed write must leave the last good file. The text goes next to the file
  * under this process's name, so two clients never write one temporary file, and once written whole replaces the file
  * in one step.
  */
bool replaceListFile(const std::string &fileName, const std::string &text)
{
	std::string newFile = toString("%s.%u.new", fileName.c_str(), (uint)getpid());
	if (writeTextFile(newFile, text) && CFile::replaceFile(fileName, newFile))
		return true;
	if (CFile::isExists(newFile))
		CFile::deleteFile(newFile);
	return false;
}

// Only when no file of that name is there, so two clients never take one backup name; errno says why not. Off
// Windows by open's O_EXCL, which POSIX guarantees, as a libc's fopen need not know "x".
static FILE *createNewFile(const std::string &fileName)
{
#ifdef NL_OS_WINDOWS
	return nlfopen(fileName, "wbx");
#else
	int fd = open(fileName.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0644);
	if (fd < 0)
		return NULL;
	FILE *f = fdopen(fd, "wb");
	if (!f)
	{
		int error = errno;
		close(fd);
		CFile::deleteFile(fileName);
		errno = error;
	}
	return f;
#endif
}

// A new file under the next name findNewFile gives for the backup of fileName; findNewFile gives the last number again
// when all are taken, which ends the tries.
static FILE *createBackupFile(const std::string &fileName, std::string &backup)
{
	backup.clear();
	for (;;)
	{
		std::string next = CFile::findNewFile(fileName + ".bak");
		if (next == backup)
			break;
		backup = next;
		FILE *f = createNewFile(backup);
		if (f)
			return f;
		if (errno != EEXIST)
			break;
	}
	nlwarning("WorldBuilder: can't create '%s': %s", backup.c_str(), strerror(errno));
	return NULL;
}

bool backUpListFile(const std::string &fileName, const std::vector<std::string> &lines, std::string &backup)
{
	FILE *f = createBackupFile(fileName, backup);
	if (!f)
		return false;
	std::string text;
	join(lines, "\n", text);
	text += "\n";
	bool written = fwrite(text.c_str(), 1, text.size(), f) == text.size() && !ferror(f);
	written = fclose(f) == 0 && written;
	if (!written)
	{
		nlwarning("WorldBuilder: can't write '%s'", backup.c_str());
		CFile::deleteFile(backup);
	}
	return written;
}

// the backup name is taken by a file of this call's own first, which the move then replaces: two clients never move
// onto one name, and no other file is replaced
bool moveListToBackup(const std::string &fileName, std::string &backup)
{
	FILE *f = createBackupFile(fileName, backup);
	if (!f)
		return false;
	if (fclose(f) == 0 && CFile::replaceFile(backup, fileName))
		return true;
	CFile::deleteFile(backup);
	return false;
}
