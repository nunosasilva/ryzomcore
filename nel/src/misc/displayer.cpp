// NeL - MMORPG Framework <http://dev.ryzom.com/projects/nel/>
// Copyright (C) 2010  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2014-2023  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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

#include "stdmisc.h"

#include "nel/misc/types_nl.h"
#include <algorithm>

#ifndef NL_OS_WINDOWS
#	define IsDebuggerPresent() false
#endif

#ifdef NL_OS_WINDOWS
#	include <io.h>
#	include <fcntl.h>
#	include <sys/types.h>
#	include <sys/stat.h>
#else
#	include <cerrno>
#	include <unistd.h>
#endif // NL_OS_WINDOWS

#if defined(NL_HAVE_BREAKPAD) && defined(NL_OS_UNIX) && !defined(NL_OS_MAC)
#   include "client/linux/handler/exception_handler.h"
#endif

#include "nel/misc/path.h"
#include "nel/misc/mutex.h"
#include "nel/misc/report.h"
#include "nel/misc/system_utils.h"
#include "nel/misc/time_nl.h"
#include "nel/misc/variable.h"

#include "nel/misc/debug.h"

#include "nel/misc/displayer.h"

using namespace std;

#ifdef DEBUG_NEW
	#define new DEBUG_NEW
#endif

namespace NLMISC
{

CVariable<bool> StdDisplayerColor("nel", "StdDisplayerColor", "Enable colors in std displayer", true, 0, true);

static const char *LogTypeToString[][8] = {
	{ "", "ERR", "WRN", "INF", "DBG", "STT", "AST", "UKN" },
	{ "", "Error", "Warning", "Information", "Debug", "Statistic", "Assert", "Unknown" },
	{ "", "A fatal error occurs. The program must quit", "", "", "", "", "A failed assertion occurs", "" },
};

const char *IDisplayer::logTypeToString (CLog::TLogType logType, bool longFormat)
{
	if (logType < CLog::LOG_NO || logType > CLog::LOG_UNKNOWN)
		return "<NotDefined>";

	return LogTypeToString[longFormat?1:0][logType];
}

const char *IDisplayer::dateToHumanString ()
{
	time_t date;
	time (&date);
	return dateToHumanString (date);
}

namespace
{
const char *cachedHumanDate(time_t date)
{
	// localtime() re-reads the timezone file here (~2 us); a logging burst
	// has many lines in the same second, so only convert when it changes.
	// Cache per thread so concurrent displayers do not share a buffer.
	static thread_local char cstime[25];
	static thread_local time_t lastDate = (time_t)-1;
	if (date == lastDate)
		return cstime;
	lastDate = date;

	struct tm tmBuf;
#ifdef NL_OS_WINDOWS
	struct tm *tms = localtime_s(&tmBuf, &date) == 0 ? &tmBuf : nullptr;
#else
	struct tm *tms = localtime_r(&date, &tmBuf);
#endif
	if (tms)
		strftime (cstime, sizeof(cstime), "%Y/%m/%d %H:%M:%S", tms);
	else
		smprintf (cstime, sizeof(cstime), "bad date %d", (uint32)date);
	return cstime;
}
}

const char *IDisplayer::dateToHumanString (time_t date)
{
	return cachedHumanDate(date);
}

// The displayers of every thread format their dates here, each in a buffer of its own
void IDisplayer::dateToHumanString (time_t date, char *buffer, uint size)
{
	if (buffer == NULL || size == 0)
		return;
	const char *cached = cachedHumanDate(date);
	size_t len = strlen(cached);
	if (len >= size)
		len = (size_t)size - 1;
	memcpy(buffer, cached, len);
	buffer[len] = '\0';
}

const char *IDisplayer::dateToComputerString (time_t date)
{
	static char cstime[25];
	smprintf (cstime, 25, "%ld", &date);
	return cstime;
}

const char *IDisplayer::HeaderString ()
{
	static char header[1024];
	HeaderString(header, 1024);
	return header;
}

void IDisplayer::HeaderString (char *buffer, uint size)
{
	char date[25];
	dateToHumanString(time(NULL), date, 25);
	smprintf(buffer, size, "\nLog Starting [%s]\n", date);
}


IDisplayer::IDisplayer(const char *displayerName)
{
	_Mutex = new CMutex (string(displayerName)+"DISP");
	DisplayerName = displayerName;
}

IDisplayer::~IDisplayer()
{
	_Mutex->enter();
	_Mutex->leave();
	delete _Mutex;
}

namespace
{

/// The mutex of a displayer and the thread in its doDisplay(), for one display: released however doDisplay() ends
class CDisplayingThread
{
public:
	CDisplayingThread(CMutex &mutex, CTDS &displayingThread, IDisplayer *displayer)
	    : m_Mutex(mutex)
	    , m_DisplayingThread(displayingThread)
	{
		m_Mutex.enter();
		m_DisplayingThread.setPointer(displayer);
	}
	~CDisplayingThread()
	{
		m_DisplayingThread.setPointer(NULL);
		m_Mutex.leave();
	}

private:
	CMutex &m_Mutex;
	CTDS &m_DisplayingThread;
};

}

CMutex *IDisplayer::displayMutex()
{
	return m_DisplayingThread.getPointer() ? NULL : _Mutex;
}

/*
 * Display the string where it does.
 */
void IDisplayer::display ( const CLog::TDisplayInfo& args, const char *message )
{
	// A message that doDisplay() logs (a displayer that sends its lines with code that logs) reaches this displayer
	// again on the same thread, from inside doDisplay(): this displayer does not display that one, and the other
	// displayers of its log do. The mutex would throw or block there, and one that let the thread in would recurse
	// without end. The slot is set for this thread only while this thread is in doDisplay(): the test needs no lock.
	if (m_DisplayingThread.getPointer())
		return;

	CDisplayingThread displaying(*_Mutex, m_DisplayingThread, this);
	try
	{
		doDisplay( args, message );
	}
	catch (const Exception &)
	{
		// silence
	}
}


// Log format : "<LogType> <ThreadNo> <FileName> <Line> <ProcessName> : <Msg>"
void CStdDisplayer::doDisplay ( const CLog::TDisplayInfo& args, const char *message )
{
	bool needSpace = false;
	//stringstream ss;
	string str;
#if defined(NL_OS_UNIX) && !defined(__EMSCRIPTEN__)
	bool colorSet = false;
#endif

	if (args.LogType != CLog::LOG_NO)
	{
#if defined(NL_OS_UNIX) && !defined(__EMSCRIPTEN__)
		if (StdDisplayerColor.get())
		{
			if (args.LogType == CLog::LOG_ERROR || args.LogType == CLog::LOG_ASSERT) { str += "\e[0;30m\e[41m"; colorSet = true; } // black text, red background
			else if (args.LogType == CLog::NL_LOG_WARNING) { str += "\e[0;91m"; colorSet = true; } // bright red text
			else if (args.LogType == CLog::NL_LOG_DEBUG) { str += "\e[0;34m"; colorSet = true; } // blue text
		}
#endif
		//ss << logTypeToString(args.LogType);
		str += logTypeToString(args.LogType);
		needSpace = true;
	}

	// Write thread identifier
	if ( args.ThreadId != 0 )
	{
		//ss << setw(5) << args.ThreadId;
		if (needSpace) { str += " "; needSpace = false; }
#ifdef NL_OS_WINDOWS
		str += NLMISC::toString("%5x", args.ThreadId);
#else
		str += NLMISC::toString("%08x", args.ThreadId);
#endif
		needSpace = true;
	}

	if (args.FileName != nullptr)
	{
		//if (needSpace) { ss << " "; needSpace = false; }
		if (needSpace) { str += " "; needSpace = false; }
		//ss << CFile::getFilename(args.FileName);
		str += CFile::getFilename(args.FileName);
		needSpace = true;
	}

	if (args.Line != -1)
	{
		//if (needSpace) { ss << " "; needSpace = false; }
		if (needSpace) { str += " "; needSpace = false; }
		//ss << args.Line;
		str += NLMISC::toString(args.Line);
		needSpace = true;
	}

	if (args.FuncName != nullptr)
	{
		//if (needSpace) { ss << " "; needSpace = false; }
		if (needSpace) { str += " "; needSpace = false; }
		//ss << args.FuncName;
		str += args.FuncName;
		needSpace = true;
	}

	if (!args.ProcessName.empty())
	{
		//if (needSpace) { ss << " "; needSpace = false; }
		if (needSpace) { str += " "; needSpace = false; }
		//ss << args.ProcessName;
		str += args.ProcessName;
		needSpace = true;
	}

	//if (needSpace) { ss << " : "; needSpace = false; }
	if (needSpace) { str += " : "; needSpace = false; }

	//ss << message;
	str += message;

//	string s = ss.str();

	static bool consoleMode = true;

#if defined(NL_OS_WINDOWS)
	static bool consoleModeTest = false;
	if (!consoleModeTest)
	{
		HANDLE handle = CreateFileA ("CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, 0);
		consoleMode = handle != INVALID_HANDLE_VALUE;
		if (consoleMode)
			CloseHandle (handle);
		consoleModeTest = true;
	}
#endif // NL_OS_WINDOWS

#if defined(NL_OS_UNIX) && !defined(__EMSCRIPTEN__)
	if (colorSet)
	{
		str += "\e[0m";
	}
#endif

	// Printf ?
	if (consoleMode)
	{
#ifndef NL_OS_WINDOWS
		// we don't use cout because sometimes, it crashs because cout isn't already init, printf doesn t crash.
		if (!str.empty())
			printf ("%s", str.c_str());

		if (!args.CallstackAndLog.empty())
			printf ("%s", args.CallstackAndLog.c_str());
#else
		// we don't use cout because sometimes, it crashs because cout isn't already init, printf doesn t crash.
		if (!str.empty())
			wprintf(L"%s", nlUtf8ToWide(str));

		if (!args.CallstackAndLog.empty())
			wprintf(L"%s", nlUtf8ToWide(args.CallstackAndLog));
#endif
		// Do not flush every line: on a terminal stdout is already line
		// buffered, and when it is redirected the default buffering keeps a
		// log burst from turning into one write() syscall per message. Only
		// errors and asserts reach the console immediately. Redirected stdout
		// may therefore hold buffered lines until exit (or the stdio buffer is
		// full) and those lines are not part of a crash report; NLMISC_LOG_FLUSH
		// controls the file displayer, not stdout.
		if (args.LogType == CLog::LOG_ERROR || args.LogType == CLog::LOG_ASSERT)
			fflush(stdout);
	}

#ifdef NL_OS_WINDOWS
	// display the string in the debugger is the application is started with the debugger
	if (IsDebuggerPresent ())
	{
		//stringstream ss2;
		string str2;
		needSpace = false;

		if (args.FileName != NULL) str2 += args.FileName;

		if (args.Line != -1)
		{
			str2 += "(" + NLMISC::toString(args.Line) + ")";
			needSpace = true;
		}

		if (needSpace) { str2 += " : "; needSpace = false; }

		if (args.FuncName != NULL) str2 += string(args.FuncName) + " ";

		if (args.LogType != CLog::LOG_NO)
		{
			str2 += logTypeToString(args.LogType);
			needSpace = true;
		}

		// Write thread identifier
		if ( args.ThreadId != 0 )
		{
			str2 += NLMISC::toString("%5x: ", args.ThreadId);
		}

		str2 += message;

		const sint maxOutString = 2*1024;

		if(str2.size() < maxOutString)
		{
			//////////////////////////////////////////////////////////////////
			// WARNING: READ THIS !!!!!!!!!!!!!!!! ///////////////////////////
			// If at the release time, it freezes here, it's a microsoft bug:
			// http://support.microsoft.com/support/kb/articles/q173/2/60.asp
			OutputDebugStringW(nlUtf8ToWide(str2));
		}
		else
		{
			sint count = 0;
			uint n = (uint)strlen(message);
			std::string s(&str2.c_str()[0], (str2.size() - n));
			OutputDebugStringW(nlUtf8ToWide(s));

			for(;;)
			{

				if((n - count) < maxOutString )
				{
					s = std::string(&message[count], (n - count));
					OutputDebugStringW(nlUtf8ToWide(s));
					OutputDebugStringW(L"\n");
					break;
				}
				else
				{
					s = std::string(&message[count] , count + maxOutString);
					OutputDebugStringW(nlUtf8ToWide(s));
					OutputDebugStringW(L"\n\t\t\t");
					count += maxOutString;
				}
			}
		}

		// OutputDebugString is a big shit, we can't display big string in one time, we need to split
		uint32 pos = 0;
		string splited;
		for(;;)
		{
			if (pos+1000 < args.CallstackAndLog.size ())
			{
				splited = args.CallstackAndLog.substr (pos, 1000);
				OutputDebugStringW(nlUtf8ToWide(splited));
				pos += 1000;
			}
			else
			{
				splited = args.CallstackAndLog.substr (pos);
				OutputDebugStringW(nlUtf8ToWide(splited));
				break;
			}
		}
	}
#endif
}

namespace
{
	/// Marks that the calling thread is inside CFileDisplayer's file/state code.
	/// The crash signal handler only tries to claim this flag without waiting;
	/// a normal thread waits for that short flush if it comes in at the wrong
	/// moment, so it cannot mutate _PendingLines while the handler reads it.
	class CFileDisplayGuard
	{
	public:
		explicit CFileDisplayGuard(std::atomic<bool> &inDisplay) : _InDisplay(inDisplay)
		{
			while (_InDisplay.exchange(true, std::memory_order_acquire))
			{
				// The crash handler holds this for one write() of the pending
				// lines; a concurrent flush() holds it for the same reason.
			}
		}
		~CFileDisplayGuard()
		{
			_InDisplay.store(false, std::memory_order_release);
		}
	private:
		std::atomic<bool> &_InDisplay;
		CFileDisplayGuard(const CFileDisplayGuard &);
		CFileDisplayGuard &operator=(const CFileDisplayGuard &);
	};
}

CFileDisplayer::CFileDisplayer (const std::string &filename, bool eraseLastLog, const char *displayerName, bool raw) :
	IDisplayer (displayerName), _NeedHeader(true), _LastLogSizeChecked(0), _Raw(raw), _LastFlushTime(0), _FileDescriptor(-1), _InDisplay(false)
{
	_FilePointer = (FILE*)1;
	setParam (filename, eraseLastLog);
}

CFileDisplayer::CFileDisplayer () :
	IDisplayer (""), _NeedHeader(true), _LastLogSizeChecked(0), _Raw(false), _LastFlushTime(0), _FileDescriptor(-1), _InDisplay(false)
{
	_FilePointer = (FILE*)1;
}

CFileDisplayer::~CFileDisplayer ()
{
	// Wait for a crash-signal flush that already claimed the state, then keep
	// the flag set: the object does not exist after this destructor.
	while (_InDisplay.exchange(true, std::memory_order_acquire))
	{
	}
	if (_FilePointer > (FILE*)1)
	{
		flushPending ();
		fclose(_FilePointer);
		_FilePointer = nullptr;
		_FileDescriptor = -1;
	}
}

void CFileDisplayer::flushPending ()
{
	if (_FilePointer > (FILE*)1 && !_PendingLines.empty())
	{
		if (fwrite(_PendingLines.data(), 1, _PendingLines.size(), _FilePointer) != _PendingLines.size())
		{
#ifndef NL_OS_WINDOWS
			printf("Unable to write log file '%s': %s\n", _FileName.c_str(), strerror(errno));
#else
			wprintf(L"Unable to write log file '%s': %s\n", nlUtf8ToWide(_FileName), _wcserror(errno));
#endif
		}
		fflush(_FilePointer);
		_PendingLines.clear();
	}
}

void CFileDisplayer::flush ()
{
	CFileDisplayGuard displayGuard(_InDisplay);
	flushPending();
}

void CFileDisplayer::flushForCrashSignal ()
{
	// Try to claim the buffer without waiting: if a thread is inside
	// doDisplay() or flush(), its stdio/file state cannot be touched safely.
	if (_InDisplay.exchange(true, std::memory_order_acquire))
		return;
	if (_FilePointer > (FILE*)1 && !_PendingLines.empty() && _FileDescriptor >= 0)
	{
		{
			const char *data = _PendingLines.data();
			size_t remaining = _PendingLines.size();
			while (remaining > 0)
			{
#ifdef NL_OS_WINDOWS
				int written = _write(_FileDescriptor, data, (unsigned)std::min(remaining, (size_t)0x40000000));
#else
				ssize_t written = write(_FileDescriptor, data, remaining);
#endif
				if (written < 0)
				{
					if (errno == EINTR)
						continue;
					break;
				}
				if (written == 0)
					break;
				data += written;
				remaining -= (size_t)written;
			}
			if (remaining == 0)
				_PendingLines.clear();
		}
	}
	_InDisplay.store(false, std::memory_order_release);
}

void CFileDisplayer::setParam (const std::string &filename, bool eraseLastLog)
{
	CFileDisplayGuard displayGuard(_InDisplay);
	_FileName = filename;

	if (filename.empty())
	{
		// can't do nlwarning or infinite recurs
		printf ("CFileDisplayer::setParam(): Can't create file with empty filename\n");
		return;
	}

	if (eraseLastLog)
	{
/*		ofstream ofs (filename.c_str(), ios::out | ios::trunc);
		if (!ofs.is_open())
		{
			// can't do nlwarning or infinite recurs
			printf ("CFileDisplayer::setParam(): Can't open and clear the log file '%s'\n", filename.c_str());
		}*/

		// Erase all the derived log files
		int i = 0;
		bool fileExist = true;
		while (fileExist)
		{
			string fileToDelete = CFile::getPath (filename) + CFile::getFilenameWithoutExtension (filename) +
				toString ("%03d.", i) + CFile::getExtension (filename);
			fileExist = CFile::isExists (fileToDelete);
			if (fileExist)
				CFile::deleteFile (fileToDelete);
			i++;
		}
	}

	if (_FilePointer > (FILE*)1)
	{
		flushPending ();
		fclose (_FilePointer);
		_FilePointer = (FILE*)1;
		_FileDescriptor = -1;
		_LastFlushTime = 0;
	}
	_PendingLines.clear();
}

// Log format: "2000/01/15 12:05:30 <ProcessName> <LogType> <ThreadId> <FileName> <Line> : <Msg>"
void CFileDisplayer::doDisplay ( const CLog::TDisplayInfo& args, const char *message )
{
	bool needSpace = false;
	//stringstream ss;
	string str;

	// if the filename is not set, don't log (guarded: setParam() may change it on another thread)
	{
		CFileDisplayGuard displayGuard(_InDisplay);
		if (_FileName.empty())
			return;
	}

	if (args.Date != 0 && !_Raw)
	{
		str += dateToHumanString(args.Date);
		needSpace = true;
	}

	if (args.LogType != CLog::LOG_NO && !_Raw)
	{
		if (needSpace) { str += " "; needSpace = false; }
		str += logTypeToString(args.LogType);
		needSpace = true;
	}

	// Write thread identifier
	if ( args.ThreadId != 0 && !_Raw)
	{
		if (needSpace) { str += " "; needSpace = false; }
#ifdef NL_OS_WINDOWS
		str += NLMISC::toString("%4x", args.ThreadId);
#else
		str += NLMISC::toString("%4u", args.ThreadId);
#endif
		needSpace = true;
	}

	if (!args.ProcessName.empty() && !_Raw)
	{
		if (needSpace) { str += " "; needSpace = false; }
		str += args.ProcessName;
		needSpace = true;
	}

	if (args.FileName != nullptr && !_Raw)
	{
		if (needSpace) { str += " "; needSpace = false; }
		str += CFile::getFilename(args.FileName);
		needSpace = true;
	}

	if (args.Line != -1 && !_Raw)
	{
		if (needSpace) { str += " "; needSpace = false; }
		str += NLMISC::toString(args.Line);
		needSpace = true;
	}

	if (args.FuncName != nullptr && !_Raw)
	{
		if (needSpace) { str += " "; needSpace = false; }
		str += args.FuncName;
		needSpace = true;
	}

	if (needSpace) { str += " : "; needSpace = false; }

	str += message;

	CFileDisplayGuard displayGuard(_InDisplay);
	if (_FilePointer > (FILE *)1)
	{
		// if the file is too big (>5mb), rename it and create another one (check only after 20 lines to speed up)
		if (_LastLogSizeChecked++ > 20)
		{
			// Reset the counter, otherwise ftell() (an lseek syscall) is done
			// for every line after the first 20.
			_LastLogSizeChecked = 0;
			long res = ftell(_FilePointer);
			if (res >= 0 && (long long)res + (long long)_PendingLines.size() > 5LL * 1024 * 1024)
			{
				// Keep the pending lines in the file before it is renamed.
				flushPending();
				fclose(_FilePointer);
				_FileDescriptor = -1;
				std::string newFileName = CFile::findNewFile(_FileName);
#ifndef NL_OS_WINDOWS
				if (rename(_FileName.c_str(), CFile::findNewFile(_FileName).c_str()) != 0)
					printf("Can't rename the log file '%s' to '%s'", _FileName.c_str(), CFile::findNewFile(_FileName).c_str());
#else
				if (_wrename(nlUtf8ToWide(_FileName), nlUtf8ToWide(newFileName)) != 0)
					wprintf(L"Can't rename the log file '%s' to '%s'", nlUtf8ToWide(_FileName), nlUtf8ToWide(newFileName));
#endif
				_FilePointer = (FILE *)1;
				_LastLogSizeChecked = 0;
				_LastFlushTime = 0;
			}
		}
	}

	if (_FilePointer == (FILE*)1)
	{
		_FilePointer = nlfopen (_FileName, "at");
		if (_FilePointer != nullptr)
#ifdef NL_OS_WINDOWS
			_FileDescriptor = _fileno(_FilePointer);
#else
			_FileDescriptor = fileno(_FilePointer);
#endif
		if (_FilePointer == nullptr)
#ifndef NL_OS_WINDOWS
			printf ("Can't open log file '%s': %s\n", _FileName.c_str(), strerror (errno));
#else
			wprintf(L"Can't open log file '%s': %s\n", nlUtf8ToWide(_FileName), _wcserror(errno));
#endif
	}

	if (_FilePointer != nullptr)
	{
		if (_NeedHeader)
		{
			char hs[1024];
			HeaderString(hs, 1024);
			_PendingLines += hs;
			_NeedHeader = false;
		}

		if (!str.empty())
			_PendingLines += str;

		if (!args.CallstackAndLog.empty())
			_PendingLines += args.CallstackAndLog;

		// Flushing every line costs one write() syscall per message, which
		// shows up as jitter during the bursts of a zone load. Keep the lines
		// in _PendingLines and flush once per second; errors and asserts still
		// go out immediately. The crash handler writes _PendingLines with a
		// raw write() so it does not call stdio from a signal handler.
		//
		// NLMISC_LOG_FLUSH is for hunting a crash in that last second: with it
		// set, every line reaches the file before the next one is written, so
		// a debug/DBG line that was being emitted when the process died is not
		// lost. It costs one write() per line, so it stays opt-in.
		static const bool flushEveryLine = getenv("NLMISC_LOG_FLUSH") != NULL;
		const bool forceFlush = flushEveryLine ||
			args.LogType == CLog::LOG_ERROR || args.LogType == CLog::LOG_ASSERT;
		if (forceFlush)
		{
			flushPending();
		}
		else
		{
			const sint64 now = (sint64)CTime::getLocalTime();
			if (_LastFlushTime == 0 || now < _LastFlushTime || now - _LastFlushTime >= 1000)
			{
				flushPending();
				_LastFlushTime = now;
			}
		}
	}
}

// Log format in clipboard: "2000/01/15 12:05:30 <LogType> <ProcessName> <FileName> <Line>: <Msg>"
// Log format on the screen: in debug   "<ProcessName> <FileName> <Line>: <Msg>"
//                           in release "<Msg>"
void CMsgBoxDisplayer::doDisplay ( const CLog::TDisplayInfo& args, const char *message)
{
	bool needSpace = false;
	string str;

	// create the string for the clipboard

	if (args.Date != 0)
	{
		str += dateToHumanString(args.Date);
		needSpace = true;
	}

	if (args.LogType != CLog::LOG_NO)
	{
		if (needSpace) { str += " "; needSpace = false; }
		str += logTypeToString(args.LogType);
		needSpace = true;
	}

	if (!args.ProcessName.empty())
	{
		if (needSpace) { str += " "; needSpace = false; }
		str += args.ProcessName;
		needSpace = true;
	}

	if (args.FileName != nullptr)
	{
		if (needSpace) { str += " "; needSpace = false; }
		str += CFile::getFilename(args.FileName);
		needSpace = true;
	}

	if (args.Line != -1)
	{
		if (needSpace) { str += " "; needSpace = false; }
		str += NLMISC::toString(args.Line);
		needSpace = true;
	}

	if (args.FuncName != nullptr)
	{
		if (needSpace) { str += " "; needSpace = false; }
		str += args.FuncName;
		needSpace = true;
	}

	if (needSpace) { str += ": "; needSpace = false; }

	str += message;

	// the clipboard is the user's: an application whose windows must not show on the desktop shown
	// (setReportToolEnabled) leaves it as it is
	if (isReportToolEnabled())
		CSystemUtils::copyTextToClipboard(str);

	// create the string on the screen
	needSpace = false;
	string str2;

#ifdef NL_DEBUG
	if (!args.ProcessName.empty())
	{
		if (needSpace) { str2 += " "; needSpace = false; }
		str2 += args.ProcessName;
		needSpace = true;
	}

	if (args.FileName != nullptr)
	{
		if (needSpace) { str2 += " "; needSpace = false; }
		str2 += CFile::getFilename(args.FileName);
		needSpace = true;
	}

	if (args.Line != -1)
	{
		if (needSpace) { str2 += " "; needSpace = false; }
		str2 += NLMISC::toString(args.Line);
		needSpace = true;
	}

	if (args.FuncName != nullptr)
	{
		if (needSpace) { str2 += " "; needSpace = false; }
		str2 += args.FuncName;
		needSpace = true;
	}

	if (needSpace) { str2 += ": "; needSpace = false; }

#endif // NL_DEBUG

	str2 += message;
	str2 += "\n\n(this message was copied in the clipboard)";

/*	if (IsDebuggerPresent ())
	{
		// Must break in assert call
		DebugNeedAssert = true;
	}
	else
*/	{

		// Display the report

		string body;

		body += toString(LogTypeToString[2][args.LogType]) + "\n";
		body += "ProcName: " + args.ProcessName + "\n";
		char date[25];
		dateToHumanString(args.Date, date, 25);
		body += "Date: " + string(date) + "\n";
		if(args.FileName == nullptr)
			body += "File: <Unknown>\n";
		else
			body += "File: " + string(args.FileName) + "\n";
		body += "Line: " + toString(args.Line) + "\n";
		if (args.FuncName == nullptr)
			body += "FuncName: <Unknown>\n";
		else
			body += "FuncName: " + string(args.FuncName) + "\n";
		body += "Reason: " + toString(message);

		body += args.CallstackAndLog;

		string subject;

		// procname is host/service_name-sid we only want the service_name to avoid redondant mail
		string procname;
		string::size_type pos = args.ProcessName.find ("/");
		if (pos == string::npos)
		{
			procname =  args.ProcessName;
		}
		else
		{
			string::size_type pos2 = args.ProcessName.find ("-", pos+1);
			if (pos2 == string::npos)
			{
				procname =  args.ProcessName.substr (pos+1);
			}
			else
			{
				procname =  args.ProcessName.substr (pos+1, pos2-pos-1);
			}
		}

		subject += procname + " NeL " + toString(LogTypeToString[0][args.LogType]) + " " + (args.FileName?string(args.FileName):"") + " " + toString(args.Line) + " " + (args.FuncName?string(args.FuncName):"");

		// Check the envvar NEL_IGNORE_ASSERT
		if (getenv ("NEL_IGNORE_ASSERT") == nullptr)
		{

			#if defined(NL_HAVE_BREAKPAD) && defined(NL_OS_UNIX) && !defined(NL_OS_MAC)
				google_breakpad::ExceptionHandler::WriteMinidump(getLogDirectory().empty() ? "." : getLogDirectory(), NULL, NULL);
			#endif

			// A fatal error ends the program, in every build, unless the report tool asked and the answer was to go on.
			// The answer of a report without the tool (none, switched off, or an application without windows), or
			// of a tool that gave none, is the default one: to abort, once the report file is written.
			const TReportResult defaultResult = args.LogType == CLog::LOG_ERROR ? ReportAbort : NL_REPORT_DEFAULT;

			// yoyo: allow only to send the crash report once. Because users usually click ignore,
			// which create noise into list of bugs (once a player crash, it will surely continues to do it).
			TReportResult reportResult = report(args.ProcessName + " NeL " + toString(logTypeToString(args.LogType, true)),
			    subject, body, NL_REPORT_SYNCHRONOUS, !isCrashAlreadyReported(), defaultResult);

			switch (reportResult)
			{
			case ReportAlwaysIgnore:
				IgnoreNextTime = true;
				break;
			case ReportBreak:
				INelContext::getInstance().setDebugNeedAssert(true);
				break;
			case ReportAbort:
				// a fatal error ends the program in nlFatalError or nlError, once the displayers after this one (the
				// log file of the application, a dashboard) have the line too
				if (args.LogType == CLog::LOG_ERROR)
				{
					INelContext::getInstance().setAbortAfterError(true);
					break;
				}
#		ifdef NL_OS_WINDOWS
#		ifndef NL_COMP_MINGW
				// disable the Windows popup telling that the application aborted and disable the dr watson report.
				_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#		endif
#		endif
				// this abort is reported: the handler of crash signals does not report it again
				markEndOfProgramReported();
				abort();
				break;

			default:
				break;
			}

			// no more sent mail for crash
			setCrashAlreadyReported(true);
		}
	}
}

} // NLMISC
