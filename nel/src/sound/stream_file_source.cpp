/**
 * \file stream_file_source.cpp
 * \brief CStreamFileSource
 * \date 2012-04-11 09:57GMT
 * \author Jan Boon (Kaetemi)
 * CStreamFileSource
 */

// NeL - MMORPG Framework <https://wiki.ryzom.dev/>
// Copyright (C) 2012-2020  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
//
// This source file has been modified by the following contributors:
// Copyright (C) 2018  Winch Gate Property Limited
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
#include <nel/sound/stream_file_source.h>

// STL includes

// NeL includes
// #include <nel/misc/debug.h>
#include <nel/misc/atomic.h>
#include <nel/misc/big_file.h>
#include <nel/misc/thread.h>

// Project includes
#include <nel/sound/audio_mixer_user.h>
#include <nel/sound/audio_decoder.h>

using namespace std;
// using namespace NLMISC;

namespace NLSOUND {

namespace {

/// A synchronous play is music meant to start at once, before a long load; without data in this time it does not play
const NLMISC::TTime SyncPlayTimeout = 3000;

} // anonymous namespace

/**
 * The decoding of one play: the decoder thread fills a ring of at most three blocks in memory, counted together with
 * the filled driver buffers, and never calls the driver; the sound thread moves the blocks to the driver buffers.
 * A play that ends or stops leaves it to the mixer, which deletes it once its thread has ended, so the next play
 * never waits for it and never shares its settings.
 */
class CStreamFileSource::CDecoding : public NLMISC::IRunnable
{
public:
	/// The three blocks hold 600 ms of the file: the decoder and the sound thread both have to be on time, also while
	/// the game loads or the sound thread loads a sample bank. A stream the caller fills keeps its shorter blocks.
	static const uint BlocksPerSecond = 5;

	CDecoding(const std::string &path, bool async, bool looping, uint32 startPosition)
		: Path(path), Async(async), StartPosition(startPosition), Thread(nullptr), Stop(false), Looping(looping),
		FormatReady(false), Channels(0), BitsPerSample(0), Frequency(0), Read(0), Filled(0), UsedBuffers(0),
		LastSize(0), PitchInv(1.0f), Ended(false), FirstFilled(0)
	{
		for (uint i = 0; i < 3; ++i)
			BlockSize[i] = 0;
	}

	virtual void getName(std::string &result) const NL_OVERRIDE { result = "CStreamFileSource"; }
	virtual void run() NL_OVERRIDE;

	const std::string Path;
	const bool Async;
	/// In milliseconds
	const uint32 StartPosition;
	NLMISC::IThread *Thread;
	NLMISC::CAtomicBool Stop;
	NLMISC::CAtomicBool Looping;

	/// Guards the members below
	NLMISC::CMutex Mutex;
	bool FormatReady;
	uint8 Channels;
	uint8 BitsPerSample;
	uint32 Frequency;
	std::vector<uint8> Blocks[3];
	uint BlockSize[3];
	/// The oldest filled block, and the number of filled blocks
	uint Read;
	uint Filled;
	/// Filled driver buffers, set by the sound thread
	uint UsedBuffers;
	uint LastSize;
	float PitchInv;
	bool Ended;
	/// When the decoder filled its first block, 0 before
	NLMISC::TTime FirstFilled;

private:
	void decode(IAudioDecoder *decoder);
};

void CStreamFileSource::CDecoding::run()
{
	IAudioDecoder *decoder = nullptr;
	try
	{
		decoder = IAudioDecoder::createAudioDecoder(Path, Async, Looping);
		if (!decoder)
			nlwarning("Cannot play the music file '%s', it does not open or its format is unknown", Path.c_str());
		// the stream buffers of the sound drivers are mono or stereo
		else if (decoder->getChannels() != 1 && decoder->getChannels() != 2)
			nlwarning("Cannot play the music file '%s', its decoder gives %u channels and only mono and stereo are supported", Path.c_str(), (uint)decoder->getChannels());
		// a block holds a part of a second: a lower rate gives empty blocks
		else if (decoder->getSamplesPerSec() < BlocksPerSecond || (decoder->getBitsPerSample() != 8 && decoder->getBitsPerSample() != 16))
			nlwarning("Cannot play the music file '%s', its decoder gives %u Hz with %u bits", Path.c_str(), decoder->getSamplesPerSec(), (uint)decoder->getBitsPerSample());
		else
			decode(decoder);
	}
	catch (const std::exception &e)
	{
		// nothing above the thread catches: the play ends instead of the process
		nlwarning("Music file '%s' stops: %s", Path.c_str(), e.what());
	}
	delete decoder;
	{
		NLMISC::CAutoMutex<NLMISC::CMutex> autoMutex(Mutex);
		Ended = true;
	}
	// each play runs a new thread, its big file handles stay open until closed here
	NLMISC::CBigFile::getInstance().currentThreadFinished();
}

/// The time one block plays, at most CStreamSource::MaxSleepTime; a pitch controller starts at 0, where the time is endless
static uint32 blockSleep(uint size, uint bytesPerSecond, float pitchInv)
{
	float sleep = (1000.0f * (float)size / (float)bytesPerSecond) * pitchInv;
	// as a float: an infinite or too long time does not fit in the integer
	return sleep < (float)CStreamSource::MaxSleepTime ? (uint32)sleep : CStreamSource::MaxSleepTime;
}

void CStreamFileSource::CDecoding::decode(IAudioDecoder *decoder)
{
	uint8 channels = decoder->getChannels();
	uint8 bitsPerSample = decoder->getBitsPerSample();
	uint32 frequency = decoder->getSamplesPerSec();
	uint frameBytes = ((uint)bitsPerSample * (uint)channels) / 8;
	uint bytes = (frequency / BlocksPerSecond) * frameBytes;
	for (uint i = 0; i < 3; ++i)
		Blocks[i].resize(bytes * 2);
	{
		NLMISC::CAutoMutex<NLMISC::CMutex> autoMutex(Mutex);
		Channels = channels;
		BitsPerSample = bitsPerSample;
		Frequency = frequency;
		FormatReady = true;
	}

	uint64 startFrame = (uint64)StartPosition * frequency / 1000;
	if (startFrame && !decoder->setPosition(startFrame))
	{
		// no seek in this format: decode and drop up to the start
		uint64 left = startFrame * frameBytes;
		while (left && !Stop && !decoder->isMusicEnded())
		{
			uint32 maximum = (uint32)std::min((uint64)bytes * 2, left);
			uint32 result = decoder->getNextBytes(&Blocks[0][0], std::min((uint32)bytes, maximum), maximum);
			if (!result)
				break;
			left -= std::min((uint64)result, left);
		}
	}

	bool looping = Looping;
	decoder->setLooping(looping);
	while (!Stop)
	{
		bool newLooping = Looping;
		if (looping != newLooping)
		{
			decoder->setLooping(newLooping);
			looping = newLooping;
		}
		if (decoder->isMusicEnded())
			break;

		uint slot = 3;
		{
			NLMISC::CAutoMutex<NLMISC::CMutex> autoMutex(Mutex);
			if (Filled + UsedBuffers < 3)
				slot = (Read + Filled) % 3;
		}
		uint32 doSleep;
		if (slot < 3)
		{
			// decoded without the mutex, a slow file read never holds up the sound thread
			uint32 result = decoder->getNextBytes(&Blocks[slot][0], bytes, bytes * 2);
			// a part of a frame is no sound: a decoder that cannot decode returns one byte (audio_decoder_ffmpeg.cpp)
			result -= result % frameBytes;
			if (!result)
			{
				// a zero-byte block never reaches the driver
				if (!decoder->isMusicEnded())
					nlwarning("Music file '%s' gives no more data, it stops", Path.c_str());
				break;
			}
			NLMISC::CAutoMutex<NLMISC::CMutex> autoMutex(Mutex);
			BlockSize[slot] = result;
			++Filled;
			if (!FirstFilled)
				FirstFilled = NLMISC::CTime::getLocalTime();
			LastSize = result;
			// the sleep of CStreamSource::getRecommendedSleepTime: none while a block is free, else the time of the last one
			doSleep = Filled + UsedBuffers < 3 ? 0 : blockSleep(LastSize, frequency * frameBytes, PitchInv);
		}
		else
		{
			NLMISC::CAutoMutex<NLMISC::CMutex> autoMutex(Mutex);
			doSleep = blockSleep(LastSize, frequency * frameBytes, PitchInv);
		}
		// reduce sleeping time if nothing was buffered, at least 1 ms
		if (slot == 3)
			doSleep = std::max(doSleep >> 2, (uint32)1);
		NLMISC::nlSleep(doSleep);
	}
}

CStreamFileSource::CStreamFileSource(CStreamFileSound *streamFileSound, bool spawn, TSpawnEndCallback cb, void *cbUserParam, NL3D::CCluster *cluster, CGroupController *groupController)
: CStreamSource(streamFileSound, spawn, cb, cbUserParam, cluster, groupController), m_Decoding(nullptr),
	m_Starting(false), m_PlayTime(0), m_FormatApplied(false), m_Paused(false), m_Played(false), m_StartPosition(0), m_PlayStartPosition(0)
{
	CAudioMixerUser::instance()->addStreamFileSource(this);
}

CStreamFileSource::~CStreamFileSource()
{
	// not stop(), which deletes a spawned source
	stopInt();
	retireDecoding();
	CAudioMixerUser::instance()->removeStreamFileSource(this);
}

void CStreamFileSource::play()
{
	if (m_WaitingForPlay)
	{
		// a track freed for this source while it waited for one
		if (!playInt())
		{
			stop();
			return;
		}
		m_Played = !m_WaitingForPlay;
		if (m_Paused && hasPhysicalSource())
		{
			NLMISC::CAutoMutex<NLMISC::CMutex> autoMutex(m_BufferMutex);
			getPhysicalSource()->pause();
		}
		return;
	}
	if (m_Decoding)
	{
		nlwarning("Already playing");
		return;
	}

	// the caller looked the path up and warned when it found none, CPath is not used off the caller's thread
	CStreamFileSound *sound = getStreamFileSound();
	if (sound->getFilePath().empty())
	{
		stop();
		return;
	}
	m_Decoding = new CDecoding(sound->getFilePath(), sound->getAsync(), _Looping, m_StartPosition);
	m_PlayStartPosition = m_StartPosition;
	m_StartPosition = 0;
	m_Starting = true;
	m_PlayTime = NLMISC::CTime::getLocalTime();
	m_FormatApplied = false;
	m_Paused = false;
	m_Played = false;
	try
	{
		m_Decoding->Thread = NLMISC::IThread::create(m_Decoding);
		m_Decoding->Thread->start();
		m_Decoding->Thread->setPriority(NLMISC::ThreadPriorityHighest);
	}
	catch (const NLMISC::EThread &e)
	{
		nlwarning("Music file '%s' does not play, its decoder thread does not start: %s", sound->getFilePath().c_str(), e.what());
		delete m_Decoding->Thread;
		delete m_Decoding;
		m_Decoding = nullptr;
		stop();
	}
}

void CStreamFileSource::stop()
{
	CStreamSource::stopInt();
	retireDecoding();

	if (_Spawn)
	{
		if (_SpawnEndCb != nullptr)
			_SpawnEndCb(this, _CbUserParam);
		delete this;
	}
}

void CStreamFileSource::retireDecoding()
{
	m_Starting = false;
	m_Paused = false;
	if (m_Decoding)
	{
		m_Decoding->Stop = true;
		CAudioMixerUser::instance()->retireThread(m_Decoding->Thread, m_Decoding);
		m_Decoding = nullptr;
	}
}

bool CStreamFileSource::isPlaying()
{
	return m_Decoding != nullptr;
}

void CStreamFileSource::setLooping(bool l)
{
	CStreamSource::setLooping(l);
	if (m_Decoding)
		m_Decoding->Looping = l;
}

void CStreamFileSource::pause()
{
	if (m_Paused)
	{
		nlwarning("Already paused");
		return;
	}
	// voice, buffers, track and decoder stay: the resume goes on at the paused sample
	m_Paused = true;
	NLMISC::CAutoMutex<NLMISC::CMutex> autoMutex(m_BufferMutex);
	if (hasPhysicalSource())
		getPhysicalSource()->pause();
}

void CStreamFileSource::resume()
{
	if (!m_Paused)
	{
		nlwarning("Not paused");
		return;
	}
	m_Paused = false;
	// a start paused before it had its data waits for it from the resume, not from the play
	if (m_Starting)
		m_PlayTime = NLMISC::CTime::getLocalTime();
	NLMISC::CAutoMutex<NLMISC::CMutex> autoMutex(m_BufferMutex);
	if (hasPhysicalSource())
		getPhysicalSource()->play();
}

bool CStreamFileSource::isEnded()
{
	return m_Decoding == nullptr;
}

bool CStreamFileSource::isLoadingAsync()
{
	return m_Starting || m_WaitingForPlay;
}

uint32 CStreamFileSource::getPosition() const
{
	uint32 frequency = m_BytesPerFrame ? m_BytesPerSecond / m_BytesPerFrame : 0;
	return m_PlayStartPosition + (frequency ? (uint32)(m_PlayedFrames * 1000 / frequency) : 0);
}

bool CStreamFileSource::updateStream()
{
	if (!m_Decoding)
		return true;

	bool decoded;
	NLMISC::TTime firstFilled;
	{
		NLMISC::CAutoMutex<NLMISC::CMutex> autoMutex(m_Decoding->Mutex);
		if (m_Decoding->FormatReady && !m_FormatApplied)
		{
			setFormat(m_Decoding->Channels, m_Decoding->BitsPerSample, m_Decoding->Frequency);
			preAllocate((m_Decoding->Frequency / CDecoding::BlocksPerSecond) * (m_Decoding->BitsPerSample * m_Decoding->Channels / 8) * 2);
			m_FormatApplied = true;
		}
		while (m_Decoding->Filled)
		{
			uint size = m_Decoding->BlockSize[m_Decoding->Read];
			uint8 *buffer = lock(size);
			if (!buffer)
				break;
			memcpy(buffer, &m_Decoding->Blocks[m_Decoding->Read][0], size);
			// a block the driver did not load is offered again; one that keeps refusing ends the stream below
			if (!unlock(size))
				break;
			m_Decoding->Read = (m_Decoding->Read + 1) % 3;
			--m_Decoding->Filled;
		}
		// in the same hold that took the blocks, so the decoder never sees a free block before its driver copy counts
		m_Decoding->UsedBuffers = countUsedBuffers();
		m_Decoding->PitchInv = m_PitchInv;
		decoded = m_Decoding->Ended && !m_Decoding->Filled;
		firstFilled = m_Decoding->FirstFilled;
	}

	// also while it starts: an async stream whose blocks the driver does not load would decode for ever
	if (isSubmissionStalled())
	{
		nlwarning("Music file %s: the sound driver takes no more buffers, the stream ends", getStreamFileSound()->getFilePath().c_str());
		return endPlay();
	}

	if (m_Starting)
	{
		// a paused start keeps its blocks and asks for a track at the resume
		if (m_Paused)
			return true;
		// before the blocks: a first block the decoder gave late does not start the song either; one it gave in time
		// does, also when this update came late (an inline mixer in a long load)
		// (a resume moves the play time past a block filled while paused)
		NLMISC::TTime dataTime = firstFilled ? firstFilled : NLMISC::CTime::getLocalTime();
		// a clock that went back (timeGetTime wraps, without a performance counter) starts the wait again
		if (!firstFilled && dataTime < m_PlayTime)
			m_PlayTime = dataTime;
		if (!getStreamFileSound()->getAsync() && dataTime > m_PlayTime + SyncPlayTimeout)
		{
			nlwarning("Music file '%s' gave no data in %u ms, it does not play", getStreamFileSound()->getFilePath().c_str(), (uint)SyncPlayTimeout);
			return endPlay();
		}
		if (m_UnsubmittedBuffers)
		{
			m_Starting = false;
			if (!playInt())
				return endPlay();
			m_Played = !m_WaitingForPlay;
			return true;
		}
		if (decoded)
			return endPlay();
		return true;
	}

	// a stream plays until it is stopped; a driver that stopped it could not move it to another output device
	if (_Playing && hasPhysicalSource() && getPhysicalSource()->isStopped())
	{
		nlwarning("Music file %s: the sound driver stopped the stream, it ends", getStreamFileSound()->getFilePath().c_str());
		return endPlay();
	}
	if (decoded && !hasFilledBuffersAvailable())
		return endPlay();
	return true;
}

bool CStreamFileSource::endPlay()
{
	bool spawn = _Spawn;
	stop();
	return !spawn;
}

} /* namespace NLSOUND */

/* end of file */
