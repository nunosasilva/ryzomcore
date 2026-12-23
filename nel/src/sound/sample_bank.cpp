// NeL - MMORPG Framework <http://dev.ryzom.com/projects/nel/>
// Copyright (C) 2010  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2010  Matt RAYKOWSKI (sfb) <matt.raykowski@gmail.com>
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

#include "stdsound.h"

#include "nel/sound/sample_bank.h"
#include "nel/sound/sample_bank_manager.h"
#include "nel/sound/driver/sound_driver.h"
#include "nel/sound/driver/buffer.h"
#include "nel/misc/path.h"
#include "nel/misc/file.h"
#include "nel/sound/background_sound_manager.h"
#include "nel/sound/sound_bank.h"


using namespace std;
using namespace NLMISC;


namespace NLSOUND {


// ********************************************************

CSampleBank::CSampleBank(NLMISC::TStringId name, CSampleBankManager *sampleBankManager)
	: _SampleBankManager(sampleBankManager), _Name(name), _Loaded(false), _LoadingDone(true), _ByteSize(0),
	_LoadFile(nullptr), _LoadSeekStart(0), _LoadNext(0)
{
	// without its case, as its file is found and the sample index names it
	_SampleBankManager->m_Banks.insert(make_pair(CStringMapper::map(toLowerAscii(CStringMapper::unmap(name))), this));
}


// ********************************************************

CSampleBank::~CSampleBank()
{
	// the slices load on this thread: the load ends here with the samples it has
	if (!_LoadingDone)
		endLoad();

	if (_Loaded)
		unload();

	// remove the bank from the list of known banks
	for (CSampleBankManager::TSampleBankContainer::iterator 
		it(_SampleBankManager->m_Banks.begin()), 
		end(_SampleBankManager->m_Banks.end()); it != end; ++it)
	{
		if (it->second == this)
		{
			_SampleBankManager->m_Banks.erase(it);
			break;
		}
	}


	// delete all the samples.
	while (!_Samples.empty())
	{
		delete _Samples.begin()->second;
		_Samples.erase(_Samples.begin());
	}

	_Samples.clear();
}


// ********************************************************

void CSampleBank::load(bool async)
{
	//nlinfo("Loading sample bank %s %", CStringMapper::unmap(_Name).c_str(), async?"":"Asynchronously");

	if (_Loaded)
	{
		// the slices only go on in mixer updates: a synchronous load loads the rest now
		if (!async && !_LoadingDone)
		{
			while (loadNextSample())
			{
			}
			return;
		}
		nlwarning("Trying to load an already loaded bank : %s", CStringMapper::unmap(_Name).c_str ());
		return;
	}


	// Load the sample bank from the builded sample_bank file.
	string bankName(CStringMapper::unmap(_Name)+".sample_bank");
	_LoadFileName = _SampleBankManager->getSampleBankPath(_Name);
	if (_LoadFileName.empty())
	{
		nlwarning("Could not find sample bank [%s]", bankName.c_str());
		return;
	}

	_Loaded = true;
	_LoadingDone = false;
	_LoadNext = 0;
	try
	{
		_LoadFile = new CIFile();
		// each slice reads its own samples: a big file member would else be read whole on open
		_LoadFile->setCacheFileOnOpen(false);
		_LoadFile->allowBNPCacheFileOnOpen(false);
		if (!_LoadFile->open(_LoadFileName))
			throw EFileNotOpened(_LoadFileName);
		_LoadFile->serial(_LoadHeader);
		// each sample is read by its index in every list
		uint count = (uint)_LoadHeader.Name.size();
		if (_LoadHeader.Freq.size() != count || _LoadHeader.OffsetMono16.size() != count || _LoadHeader.OffsetAdpcm.size() != count
			|| _LoadHeader.SizeMono16.size() != count || _LoadHeader.SizeAdpcm.size() != count)
			throw EStream(*_LoadFile, "damaged sample bank header");
		_LoadSeekStart = _LoadFile->getPos();
	}
	catch(const Exception &e)
	{
		loadFailed(e);
		return;
	}

	if (async)
	{
		// the samples load in slices, one per mixer update
		_SampleBankManager->m_AudioMixer->registerUpdate(this);
		return;
	}
	while (loadNextSample())
	{
	}
}

// ********************************************************

bool CSampleBank::loadNextSample()
{
	if (_LoadNext >= _LoadHeader.Name.size())
	{
		endLoad();
		return false;
	}

	uint i = _LoadNext++;
	CAudioMixerUser::TSampleBankHeader &sbh = _LoadHeader;
	IBuffer *ibuffer = nullptr;
	try
	{
		ibuffer = _SampleBankManager->m_AudioMixer->getSoundDriver()->createBuffer();
		nlassert(ibuffer);

		TStringId	nameId = CStringMapper::map(CFile::getFilenameWithoutExtension(sbh.Name[i]));
		ibuffer->setName(nameId);

		bool filled;
		if (_SampleBankManager->m_AudioMixer->useAPDCM())
		{
			readSample(sbh.OffsetAdpcm[i], sbh.SizeAdpcm[i]);
			ibuffer->setFormat(IBuffer::FormatDviAdpcm, 1, 16, sbh.Freq[i]);
			filled = ibuffer->fill(&_LoadData[0], sbh.SizeAdpcm[i]);
			if (!filled)
				nlwarning("AM: ibuffer->fill returned false with FormatADPCM");
		}
		else
		{
			readSample(sbh.OffsetMono16[i], sbh.SizeMono16[i]);
			ibuffer->setFormat(IBuffer::FormatPcm, 1, 16, sbh.Freq[i]);
			filled = ibuffer->fill(&_LoadData[0], sbh.SizeMono16[i]);
			if (!filled)
				nlwarning("AM: ibuffer->fill returned false with FormatPCM");
		}
		// a big bank read from a slow disk is no hung sound thread for the watchdog
		_SampleBankManager->m_AudioMixer->markProgress();
		if (!filled)
		{
			// a buffer the driver refused plays nothing: the sample is missing from the bank, the others still load
			delete ibuffer;
			return true;
		}

		_ByteSize += ibuffer->getSize();

		_Samples[nameId] = ibuffer;

		// Warn the sound bank that the sample are available.
		CAudioMixerUser::getInstance()->getSoundBank()->bufferLoaded(nameId, ibuffer);
		// the bank owns it now
		ibuffer = nullptr;
	}
	catch(const Exception &e)
	{
		// a buffer that is not in the bank yet
		delete ibuffer;
		loadFailed(e);
		return false;
	}
	return true;
}

// ********************************************************

void CSampleBank::readSample(uint32 offset, uint32 size)
{
	// a damaged header would else allocate any size before the read fails
	if ((uint64)_LoadSeekStart + offset + size > _LoadFile->getFileSize())
		throw EStream(*_LoadFile, "sample outside the sample bank");
	// at least one byte, so &_LoadData[0] is a valid source for an empty sample too
	_LoadData.resize(std::max(size, (uint32)1));
	if (!_LoadFile->seek(_LoadSeekStart + offset, CIFile::begin))
		throw EStream(*_LoadFile, "sample offset outside the sample bank");
	_LoadFile->serialBuffer(&_LoadData[0], size);
}

// ********************************************************

void CSampleBank::loadFailed(const NLMISC::Exception &e)
{
	// loading failed !
	nlwarning("Exception %s during loading of sample bank %s", e.what(), _LoadFileName.c_str());
	endLoad();

	if (_SampleBankManager->m_AudioMixer->getPackedSheetUpdate())
	{
		nlinfo("Deleting offending sound bank, you need to restart to recreate it!");
		CFile::deleteFile(_LoadFileName);
	}
}

// ********************************************************

void CSampleBank::endLoad()
{
	_SampleBankManager->m_AudioMixer->unregisterUpdate(this);
	delete _LoadFile;
	_LoadFile = nullptr;
	// a loaded bank keeps neither the buffer of its biggest sample nor its file header
	contReset(_LoadData);
	_LoadHeader = CAudioMixerUser::TSampleBankHeader();
	_SampleBankManager->m_LoadedSize += _ByteSize;
	_LoadingDone = true;
	// the sources that wait for one of its samples play, or stop waiting when it failed
	_SampleBankManager->m_AudioMixer->sampleBanksChanged();
}

// ********************************************************

void CSampleBank::onUpdate()
{
	// the loading banks share a part of the sound thread's pass: the streams and fades go on while big banks load
	bool complete = false;
	for (;;)
	{
		if (CTime::getLocalTime() >= _SampleBankManager->m_LoadSliceEnd)
			return;
		// a sample that fails ends the load as well, which loadFailed has logged
		complete = _LoadNext >= _LoadHeader.Name.size();
		if (!loadNextSample())
			break;
	}

	// Force an update in the background manager (can restar stopped sound).
	_SampleBankManager->m_AudioMixer->getBackgroundSoundManager()->updateBackgroundStatus();

	if (complete)
		nlinfo("Sample bank %s loaded.", CStringMapper::unmap(_Name).c_str());
}

// ********************************************************

bool				CSampleBank::unload()
{
	vector<IBuffer*> vec;
	TSampleTable::iterator it;

	if (!_Loaded)
	{
		nlwarning("Trying to unload an already unloaded bank : %s", CStringMapper::unmap(_Name).c_str ());
		return  true;
	}

	// the slices load on this thread: the load ends here with the samples it has, as in the destructor
	if (!_LoadingDone)
		endLoad();

	//nlinfo("Unloading sample bank %s", CStringMapper::unmap(_Name).c_str());

	for (it = _Samples.begin(); it != _Samples.end(); ++it)
	{
		IBuffer *buffer = it->second;
		if (buffer)
		{
			const NLMISC::TStringId & bufferName = buffer->getName();
			
			CAudioMixerUser *audioMixer = _SampleBankManager->m_AudioMixer;
			// Warn the mixer to stop any track playing this buffer.
			audioMixer->bufferUnloaded(buffer);

			// Warn the sound banks about this buffer.
			audioMixer->getSoundBank()->bufferUnloaded(bufferName);
			
			// delete
			it->second = nullptr;
			delete buffer;
		}
	}
	// the sample count of a next load counts only the samples it loaded
	_Samples.clear();

	_Loaded = false;

	_SampleBankManager->m_LoadedSize -= _ByteSize;
	_ByteSize = 0;
	_SampleBankManager->m_AudioMixer->sampleBanksChanged();

	return true;
}

// ********************************************************

bool				CSampleBank::isLoaded()
{
	return _Loaded;
}

// ********************************************************

IBuffer*			CSampleBank::getSample(const NLMISC::TStringId &name)
{
	{
/*		// dump the sample list.
		TSampleTable::iterator it (_Samples.begin()), last(_Samples.end());
		std::string s;

//		while (first != last)
		for (it = _Samples.begin(); it != _Samples.end(); ++it)
		{
			s += std::string(" [")+it->first+"] ";
			//first++;
		}

		nldebug("getSample(%s) : sample list = [%s]", name, s.c_str());
*/
	}

	// Find sound
	TSampleTable::iterator iter = _Samples.find(name);
	if ( iter == _Samples.end() )
	{
		return nullptr;
	}
	else
	{
		return (*iter).second;
	}
}

// ********************************************************

uint				CSampleBank::countSamples()
{
	return (uint)_Samples.size();
}

// ********************************************************

uint				CSampleBank::getSize()
{
	uint size = 0;

	TSampleTable::const_iterator iter;
	for (iter = _Samples.begin(); iter != _Samples.end(); iter++)
	{
		size +=	(*iter).second->getSize();
	}

	return size;
}



} // namespace NLSOUND

