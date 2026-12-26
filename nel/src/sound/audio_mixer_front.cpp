// NeL - MMORPG Framework <http://dev.ryzom.com/projects/nel/>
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

#include "stdsound.h"

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <limits>
#include <new>
#include <stdexcept>

#ifdef NL_OS_WINDOWS
#	include <objbase.h>
#else
#	include <errno.h>
#	include <string.h>
#	include <fcntl.h>
#	include <poll.h>
#	include <unistd.h>
#endif

#include "nel/misc/big_file.h"
#include "nel/misc/command.h"
#include "nel/misc/mem_displayer.h"
#include "nel/misc/progress_callback.h"
#include "nel/3d/cluster.h"
#include "nel/3d/scene_user.h"
#include "nel/sound/audio_mixer_front.h"
#include "nel/sound/audio_mixer_user.h"
#include "nel/sound/audio_decoder.h"
#include "nel/sound/driver/sound_driver.h"
#include "nel/sound/background_sound_manager.h"
#include "nel/sound/music_sound_manager.h"
#include "nel/sound/sample_bank_manager.h"
#include "nel/sound/stream_file_source.h"

using namespace std;
using namespace NLMISC;

namespace NLSOUND {

namespace {

/// The engine runs one tick every this many ms
const uint SoundThreadUpdateInterval = 10;

/// A sound thread that made no progress for this many ms is stalled: the caller gives up on it, also when it waits for its end
const uint SoundThreadStallTime = 3000;

/// Every sound thread object, also of an engine on the caller, whose decoders are threads: they are stopped before
/// the process exits
CMutex s_ThreadsMutex;
std::vector<CSoundThread *> s_Threads;
/// Held by whoever stops or frees thread objects, so an exit on another thread neither waits on nor frees one that a
/// mixer release or the stalled thread cleanup frees
CMutex s_FreeThreadsMutex;
/// The sound threads whose front is gone, that stalled or still close their engine: freed once their thread ended
std::vector<CSoundThread *> s_Stalled;

/// The front of the one engine of the process, for the console commands, which run on the caller like the game
CAudioMixerFront *s_EngineFront = nullptr;

/// Free the stalled sound threads that ended; true when none is left, so an engine can start
bool freeEndedStalledThreads()
{
	CAutoMutex<CMutex> freeLock(s_FreeThreadsMutex);
	std::vector<CSoundThread *> ended;
	{
		CAutoMutex<CMutex> lock(s_ThreadsMutex);
		for (uint i = 0; i < s_Stalled.size();)
		{
			bool finished;
			{
				CAutoMutex<CMutex> threadLock(s_Stalled[i]->m_QueueMutex);
				finished = s_Stalled[i]->m_Finished;
			}
			if (finished)
			{
				ended.push_back(s_Stalled[i]);
				s_Stalled[i] = s_Stalled.back();
				s_Stalled.pop_back();
			}
			else
			{
				++i;
			}
		}
	}
	for (uint i = 0; i < ended.size(); ++i)
	{
		// the thread ended: this only joins it
		ended[i]->stop();
		delete ended[i];
	}
	CAutoMutex<CMutex> lock(s_ThreadsMutex);
	return s_Stalled.empty();
}

/// The ms since last, which it moves on to now. A clock that went back (timeGetTime wraps after 49 days) counts as
/// one step; one that jumped forward (the gettimeofday fallback on Unix), or a pause of the whole process (a debugger,
/// standby), counts as a stall time at most.
uint32 elapsedSince(TTime &last)
{
	TTime now = CTime::getLocalTime();
	TTime elapsed = now >= last ? now - last : (TTime)SoundThreadUpdateInterval;
	last = now;
	return (uint32)std::min(elapsed, (TTime)SoundThreadStallTime);
}

/// The engine calls this on the sound thread when a spawned source ended, before it deletes the source
void spawnEnded(USource *source, void *userParam)
{
	nlunreferenced(source);
	CSourceState *state = static_cast<CSourceState *>(userParam);
	state->Engine = nullptr;
	state->Ended = true;
}

/// A void engine call without argument
class CEngineCall0 : public ISoundCommand
{
public:
	typedef void (CAudioMixerUser::*TMethod)();
	explicit CEngineCall0(TMethod method) : m_Method(method) { }
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE { (engine.*m_Method)(); }

private:
	TMethod m_Method;
};

/// A void engine call with one argument, which it keeps as a value of its own (a string, not the caller's reference)
template <class P1, class V1>
class CEngineCall1 : public ISoundCommand
{
public:
	typedef void (CAudioMixerUser::*TMethod)(P1);
	CEngineCall1(TMethod method, const V1 &value1) : m_Method(method), m_Value1(value1) { }
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE { (engine.*m_Method)(m_Value1); }

private:
	TMethod m_Method;
	V1 m_Value1;
};

/// A void engine call with two arguments
template <class P1, class P2, class V1, class V2>
class CEngineCall2 : public ISoundCommand
{
public:
	typedef void (CAudioMixerUser::*TMethod)(P1, P2);
	CEngineCall2(TMethod method, const V1 &value1, const V2 &value2) : m_Method(method), m_Value1(value1), m_Value2(value2) { }
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE { (engine.*m_Method)(m_Value1, m_Value2); }

private:
	TMethod m_Method;
	V1 m_Value1;
	V2 m_Value2;
};

ISoundCommand *engineCall(void (CAudioMixerUser::*method)())
{
	return new CEngineCall0(method);
}

template <class P1, class V1>
ISoundCommand *engineCall(void (CAudioMixerUser::*method)(P1), const V1 &value1)
{
	return new CEngineCall1<P1, V1>(method, value1);
}

template <class P1, class P2, class V1, class V2>
ISoundCommand *engineCall(void (CAudioMixerUser::*method)(P1, P2), const V1 &value1, const V2 &value2)
{
	return new CEngineCall2<P1, P2, V1, V2>(method, value1, value2);
}

/// The value of an engine getter without argument
template <class R>
class CEngineQuery0 : public CQueryCommand<R>
{
public:
	typedef R (CAudioMixerUser::*TMethod)();
	explicit CEngineQuery0(TMethod method) : m_Method(method) { }
	virtual R compute(CAudioMixerUser &engine) NL_OVERRIDE { return (engine.*m_Method)(); }

private:
	TMethod m_Method;
};

/// The value of a const engine getter without argument
template <class R>
class CEngineConstQuery0 : public CQueryCommand<R>
{
public:
	typedef R (CAudioMixerUser::*TMethod)() const;
	explicit CEngineConstQuery0(TMethod method) : m_Method(method) { }
	virtual R compute(CAudioMixerUser &engine) NL_OVERRIDE { return (engine.*m_Method)(); }

private:
	TMethod m_Method;
};

/// The value of an engine call with one argument
template <class R, class P1, class V1>
class CEngineQuery1 : public CQueryCommand<R>
{
public:
	typedef R (CAudioMixerUser::*TMethod)(P1);
	CEngineQuery1(TMethod method, const V1 &value1) : m_Method(method), m_Value1(value1) { }
	virtual R compute(CAudioMixerUser &engine) NL_OVERRIDE { return (engine.*m_Method)(m_Value1); }

private:
	TMethod m_Method;
	V1 m_Value1;
};

/// The value of an engine call with four arguments, the music plays
template <class R, class P1, class P2, class P3, class P4, class V1, class V2, class V3, class V4>
class CEngineQuery4 : public CQueryCommand<R>
{
public:
	typedef R (CAudioMixerUser::*TMethod)(P1, P2, P3, P4);
	CEngineQuery4(TMethod method, const V1 &value1, const V2 &value2, const V3 &value3, const V4 &value4)
		: m_Method(method), m_Value1(value1), m_Value2(value2), m_Value3(value3), m_Value4(value4) { }
	virtual R compute(CAudioMixerUser &engine) NL_OVERRIDE { return (engine.*m_Method)(m_Value1, m_Value2, m_Value3, m_Value4); }

private:
	TMethod m_Method;
	V1 m_Value1;
	V2 m_Value2;
	V3 m_Value3;
	V4 m_Value4;
};

/// What an engine call fills into the list or text it gets
template <class T>
class CEngineFill : public CQueryCommand<T>
{
public:
	typedef void (CAudioMixerUser::*TMethod)(T &);
	explicit CEngineFill(TMethod method) : m_Method(method) { }
	virtual T compute(CAudioMixerUser &engine) NL_OVERRIDE
	{
		T result;
		(engine.*m_Method)(result);
		return result;
	}

private:
	TMethod m_Method;
};

template <class R>
CQueryCommand<R> *engineQuery(R (CAudioMixerUser::*method)())
{
	return new CEngineQuery0<R>(method);
}

template <class R>
CQueryCommand<R> *engineQuery(R (CAudioMixerUser::*method)() const)
{
	return new CEngineConstQuery0<R>(method);
}

template <class R, class P1, class V1>
CQueryCommand<R> *engineQuery(R (CAudioMixerUser::*method)(P1), const V1 &value1)
{
	return new CEngineQuery1<R, P1, V1>(method, value1);
}

template <class R, class P1, class P2, class P3, class P4, class V1, class V2, class V3, class V4>
CQueryCommand<R> *engineQuery(R (CAudioMixerUser::*method)(P1, P2, P3, P4), const V1 &value1, const V2 &value2, const V3 &value3, const V4 &value4)
{
	return new CEngineQuery4<R, P1, P2, P3, P4, V1, V2, V3, V4>(method, value1, value2, value3, value4);
}

template <class T>
CQueryCommand<T> *engineFill(void (CAudioMixerUser::*method)(T &))
{
	return new CEngineFill<T>(method);
}

/// A call on the engine source of a front, which the engine may have deleted
template <class A>
class CSourceCall : public ISoundCommand
{
public:
	typedef void (USource::*TMethod)(A);
	CSourceCall(const TSourceStatePtr &state, TMethod method, A value) : m_State(state), m_Method(method), m_Value(value) { }
	virtual void run(CAudioMixerUser &) NL_OVERRIDE
	{
		if (m_State->Engine)
			(m_State->Engine->*m_Method)(m_Value);
	}

private:
	TSourceStatePtr m_State;
	TMethod m_Method;
	A m_Value;
};

template <class A>
ISoundCommand *sourceCall(const TSourceStatePtr &state, void (USource::*method)(A), A value)
{
	return new CSourceCall<A>(state, method, value);
}

/// The command that does nothing: the pass that runs it shows the caller where the thread is
class CNoCommand : public ISoundCommand
{
public:
	virtual void run(CAudioMixerUser &) NL_OVERRIDE { }
};

/// Delete the engine source of a front the game deleted
class CDeleteSource : public ISoundCommand
{
public:
	explicit CDeleteSource(const TSourceStatePtr &state) : m_State(state) { }
	virtual void run(CAudioMixerUser &) NL_OVERRIDE
	{
		delete m_State->Engine;
		m_State->Engine = nullptr;
		m_State->Ended = true;
	}

private:
	TSourceStatePtr m_State;
};

class CPlaySource : public ISoundCommand
{
public:
	CPlaySource(const TSourceStatePtr &state, uint32 generation) : m_State(state), m_Generation(generation) { }
	virtual void run(CAudioMixerUser &) NL_OVERRIDE
	{
		if (!m_State->Engine)
			return;
		m_State->EngineGeneration = m_Generation;
		m_State->Engine->play();
		// the time first: the caller reads it once it sees the generation, never the time of the play before
		m_State->Time = 0;
		m_State->StartedGeneration = (int)m_Generation;
	}

private:
	TSourceStatePtr m_State;
	uint32 m_Generation;
};

class CStopSource : public ISoundCommand
{
public:
	CStopSource(const TSourceStatePtr &state, uint32 generation, uint32 stops) : m_State(state), m_Generation(generation), m_Stops(stops) { }
	virtual void run(CAudioMixerUser &) NL_OVERRIDE
	{
		if (!m_State->Engine)
			return;
		m_State->EngineGeneration = m_Generation;
		m_State->Engine->stop();
		m_State->EndedGeneration = (int)m_Generation;
		if (m_State->Blocks)
		{
			CAutoMutex<CMutex> lock(m_State->Blocks->Mutex);
			m_State->Blocks->EngineStops = m_Stops;
		}
	}

private:
	TSourceStatePtr m_State;
	uint32 m_Generation;
	uint32 m_Stops;
};

/// Pause or resume a stream file source; another source does nothing
class CPauseSource : public ISoundCommand
{
public:
	CPauseSource(const TSourceStatePtr &state, bool pause) : m_State(state), m_Pause(pause) { }
	virtual void run(CAudioMixerUser &) NL_OVERRIDE
	{
		CStreamFileSource *source = dynamic_cast<CStreamFileSource *>(m_State->Engine);
		if (!source)
			return;
		if (m_Pause)
			source->pause();
		else
			source->resume();
	}

private:
	TSourceStatePtr m_State;
	bool m_Pause;
};

class CSetStreamFormat : public ISoundCommand
{
public:
	CSetStreamFormat(const TSourceStatePtr &state, uint8 channels, uint8 bitsPerSample, uint32 frequency)
		: m_State(state), m_Channels(channels), m_BitsPerSample(bitsPerSample), m_Frequency(frequency) { }
	virtual void run(CAudioMixerUser &) NL_OVERRIDE
	{
		if (m_State->Engine)
			static_cast<CStreamSource *>(m_State->Engine)->setFormat(m_Channels, m_BitsPerSample, m_Frequency);
	}

private:
	TSourceStatePtr m_State;
	uint8 m_Channels;
	uint8 m_BitsPerSample;
	uint32 m_Frequency;
};

/// A block a caller streamed, which the command owns
class CSubmitStreamBlock : public ISoundCommand
{
public:
	CSubmitStreamBlock(const TSourceStatePtr &state, uint32 stops) : m_State(state), m_Stops(stops) { }
	virtual void run(CAudioMixerUser &) NL_OVERRIDE { CSoundThread::submitStreamBlock(*m_State, Block, m_Stops); }

	std::vector<uint8> Block;

private:
	TSourceStatePtr m_State;
	uint32 m_Stops;
};

class CBindGroup : public ISoundCommand
{
public:
	CBindGroup(const TGroupStatePtr &group, const std::string &path) : m_Group(group), m_Path(path) { }
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE { m_Group->Engine = engine.getGroupController(m_Path); }

private:
	TGroupStatePtr m_Group;
	std::string m_Path;
};

class CSetGroupGain : public ISoundCommand
{
public:
	CSetGroupGain(const TGroupStatePtr &group, float gain) : m_Group(group), m_Gain(gain) { }
	virtual void run(CAudioMixerUser &) NL_OVERRIDE
	{
		if (m_Group->Engine)
			m_Group->Engine->setGain(m_Gain);
	}

private:
	TGroupStatePtr m_Group;
	float m_Gain;
};

class CGetGroupGain : public CQueryCommand<float>
{
public:
	explicit CGetGroupGain(const TGroupStatePtr &group) : m_Group(group) { }
	virtual float compute(CAudioMixerUser &) NL_OVERRIDE { return m_Group->Engine ? m_Group->Engine->getGain() : 1.0f; }

private:
	TGroupStatePtr m_Group;
};

} // anonymous namespace

// ******************************************************************

CSourceFront::CSourceFront(CAudioMixerFront *mixer, TSoundId sound, bool spawn, TSpawnEndCallback cb, void *cbUserParam)
	: m_Mixer(mixer), m_State(new CSourceState()), m_Id(0), m_Sound(sound), m_Spawn(spawn), m_SpawnCallback(cb),
	m_SpawnUserParam(cbUserParam), m_Looping(false), m_Playing(false), m_Dirty(false), m_RelativeMode(false),
	m_InitialGain(1.0f), m_Gain(1.0f), m_RelativeGain(1.0f), m_Pitch(1.0f), m_Pos(NLMISC::CVector::Null),
	m_Velocity(NLMISC::CVector::Null), m_Direction(NLMISC::CVector::Null), m_Channels(0), m_BitsPerSample(0), m_Frequency(0),
	m_LockedStops(0), m_LastBlockSize(0)
{
}

CSourceFront::~CSourceFront()
{
	// The game deletes its own sources: the mixer must not deliver or flush this one any more
	m_Mixer->m_Fronts.erase(m_Id);
	if (m_Dirty)
		m_Mixer->m_Dirty.erase(std::remove(m_Mixer->m_Dirty.begin(), m_Mixer->m_Dirty.end(), this), m_Mixer->m_Dirty.end());
	// A spawned source that ended was deleted by the engine already
	if (m_State->Ended)
		return;
	m_Mixer->post(new CDeleteSource(m_State));
}

void CSourceFront::setPriority(TSoundPriority pr)
{
	m_Mixer->post(sourceCall(m_State, &USource::setPriority, pr));
}

void CSourceFront::setLooping(bool l)
{
	m_Looping = l;
	m_Mixer->post(sourceCall(m_State, &USource::setLooping, l));
}

void CSourceFront::play()
{
	m_Playing = true;
	uint32 generation = ++m_State->PlayGeneration;
	m_Mixer->post(new CPlaySource(m_State, generation));
}

void CSourceFront::stop()
{
	// the engine source drops its buffers at stop: the caller may fill them again at once
	uint32 stops = 0;
	if (m_State->Blocks)
	{
		CAutoMutex<CMutex> lock(m_State->Blocks->Mutex);
		stops = ++m_State->Blocks->Stops;
		m_State->Blocks->Pending = 0;
		m_State->Blocks->EngineUsed = 0;
		m_State->Blocks->EngineFilled = false;
	}
	m_Playing = false;
	uint32 generation = ++m_State->PlayGeneration;
	m_Mixer->post(new CStopSource(m_State, generation, stops));
}

bool CSourceFront::isPlaying()
{
	// The front stays playing until the engine publishes the end of this play
	if (m_Playing && (m_State->Ended || (uint32)m_State->EndedGeneration.load() == m_State->PlayGeneration || m_Mixer->isFailed()))
		m_Playing = false;
	return m_Playing;
}

uint32 CSourceFront::getTime()
{
	// 0 until the engine started this play, as a source that waits for a track today, and once it ended
	if ((uint32)m_State->StartedGeneration.load() != m_State->PlayGeneration || !isPlaying())
		return 0;
	return (uint32)m_State->Time.load();
}

void CSourceFront::markDirty()
{
	if (!m_Dirty)
	{
		m_Dirty = true;
		m_Mixer->markDirty(this);
	}
}

void CSourceFront::setPos(const NLMISC::CVector &pos)
{
	m_Pos = pos;
	markDirty();
}

void CSourceFront::setVelocity(const NLMISC::CVector &vel)
{
	m_Velocity = vel;
	markDirty();
}

void CSourceFront::setDirection(const NLMISC::CVector &dir)
{
	m_Direction = dir;
	markDirty();
}

void CSourceFront::setGain(float gain)
{
	// Not coalesced: a muted complex source can start its children on a gain change
	clamp(gain, 0.0f, 1.0f);
	m_InitialGain = m_Gain = gain;
	m_RelativeGain = 1.0f;
	m_Mixer->post(sourceCall(m_State, &USource::setGain, gain));
}

void CSourceFront::setRelativeGain(float gain)
{
	clamp(gain, 0.0f, 1.0f);
	m_RelativeGain = gain;
	m_Gain = m_InitialGain * gain;
	m_Mixer->post(sourceCall(m_State, &USource::setRelativeGain, gain));
}

void CSourceFront::setPitch(float pitch)
{
	m_Pitch = pitch;
	m_Mixer->post(sourceCall(m_State, &USource::setPitch, pitch));
}

void CSourceFront::setSourceRelativeMode(bool mode)
{
	m_RelativeMode = mode;
	m_Mixer->post(sourceCall(m_State, &USource::setSourceRelativeMode, mode));
}

void CSourceFront::pause()
{
	m_Mixer->post(new CPauseSource(m_State, true));
}

void CSourceFront::resume()
{
	m_Mixer->post(new CPauseSource(m_State, false));
}

// The caller fills blocks of its own; the sound thread copies them into the engine source (submitStreamBlock).
// Only a stream source has blocks: on another source these do nothing, as the engine source did.

void CSourceFront::setFormat(uint8 channels, uint8 bitsPerSample, uint32 frequency)
{
	if (!m_State->Blocks)
		return;
	m_Channels = channels;
	m_BitsPerSample = bitsPerSample;
	m_Frequency = frequency;
	m_Mixer->post(new CSetStreamFormat(m_State, channels, bitsPerSample, frequency));
}

void CSourceFront::getFormat(uint8 &channels, uint8 &bitsPerSample, uint32 &frequency) const
{
	if (!m_State->Blocks)
		return;
	channels = m_Channels;
	bitsPerSample = m_BitsPerSample;
	frequency = m_Frequency;
}

uint CSourceFront::countStreamBlocks() const
{
	CAutoMutex<CMutex> lock(m_State->Blocks->Mutex);
	return m_State->Blocks->Pending + m_State->Blocks->EngineUsed;
}

uint8 *CSourceFront::lock(uint capacity)
{
	if (capacity == 0 || !m_State->Blocks || m_Mixer->isFailed() || countStreamBlocks() >= CStreamBlocks::Count)
		return nullptr;
	{
		CAutoMutex<CMutex> lock(m_State->Blocks->Mutex);
		m_LockedStops = m_State->Blocks->Stops;
	}
	m_LockedBlock.resize(capacity);
	return &m_LockedBlock[0];
}

bool CSourceFront::unlock(uint size)
{
	if (!m_State->Blocks || size > m_LockedBlock.size())
		return false;
	if (size == 0)
		return true;
	m_LockedBlock.resize(size);
	m_LastBlockSize = size;
	uint32 stops;
	{
		CAutoMutex<CMutex> lock(m_State->Blocks->Mutex);
		stops = m_State->Blocks->Stops;
		if (stops != m_LockedStops)
			return true;
		++m_State->Blocks->Pending;
	}
	// a command, so the block meets the format, stop and play sent around it in their order
	CSubmitStreamBlock *submit = new CSubmitStreamBlock(m_State, stops);
	submit->Block.swap(m_LockedBlock);
	m_Mixer->post(submit);
	return true;
}

void CSourceFront::getRecommendedBufferSize(uint &samples, uint &bytes) const
{
	if (!m_State->Blocks)
		return;
	samples = m_Frequency / CStreamSource::BuffersPerSecond;
	bytes = ((uint)m_BitsPerSample * samples * (uint)m_Channels) / 8;
}

uint32 CSourceFront::getRecommendedSleepTime() const
{
	uint bytesPerSecond = ((uint)m_BitsPerSample * m_Frequency * (uint)m_Channels) / 8;
	if (!m_State->Blocks || bytesPerSecond == 0 || countStreamBlocks() < CStreamBlocks::Count)
		return 0;
	float sleepTime = (1000.0f * ((float)m_LastBlockSize) / (float)bytesPerSecond) / m_Pitch;
	// as a float: a pitch of 0 gives an infinite time, which does not fit in the integer
	return sleepTime < (float)CStreamSource::MaxSleepTime ? (uint32)sleepTime : CStreamSource::MaxSleepTime;
}

bool CSourceFront::hasFilledBuffersAvailable() const
{
	if (!m_State->Blocks || m_Mixer->isFailed())
		return false;
	CAutoMutex<CMutex> lock(m_State->Blocks->Mutex);
	return m_State->Blocks->Pending != 0 || m_State->Blocks->EngineFilled;
}

// ******************************************************************

CListenerFront::CListenerFront(CAudioMixerFront *mixer)
	: m_Mixer(mixer), m_Dirty(false), m_Gain(1.0f), m_Pos(NLMISC::CVector::Null), m_Velocity(NLMISC::CVector::Null),
	m_Front(NLMISC::CVector::J), m_Up(NLMISC::CVector::K)
{
}

void CListenerFront::markDirty()
{
	if (!m_Dirty)
	{
		m_Dirty = true;
		m_Mixer->markListenerDirty();
	}
}

void CListenerFront::setPos(const NLMISC::CVector &pos)
{
	m_Pos = pos;
	markDirty();
}

void CListenerFront::setVelocity(const NLMISC::CVector &vel)
{
	m_Velocity = vel;
	markDirty();
}

void CListenerFront::setOrientation(const NLMISC::CVector &front, const NLMISC::CVector &up)
{
	m_Front = front;
	m_Up = up;
	markDirty();
}

void CListenerFront::setGain(float gain)
{
	m_Gain = gain;
	markDirty();
}

// ******************************************************************

CGroupControllerFront::CGroupControllerFront(CAudioMixerFront *mixer)
	: m_Mixer(mixer), m_State(new CGroupState()), m_Bound(false), m_Gain(1.0f)
{
}

void CGroupControllerFront::bind(const std::string &path)
{
	if (m_Bound)
		return;
	m_Bound = true;
	m_Mixer->post(new CBindGroup(m_State, path));
	// a new engine node has gain 1
	if (m_Gain != 1.0f)
		m_Mixer->post(new CSetGroupGain(m_State, m_Gain));
}

void CGroupControllerFront::setGain(float gain)
{
	m_Gain = gain;
	if (m_Bound)
		m_Mixer->post(new CSetGroupGain(m_State, gain));
}

float CGroupControllerFront::getGain()
{
	// one that reaches no engine keeps the gain it was given
	if (m_Bound)
		m_Gain = m_Mixer->query(m_Gain, new CGetGroupGain(m_State));
	return m_Gain;
}

// ******************************************************************

UAudioMixer *UAudioMixer::createAudioMixer(bool threaded)
{
	// The first call calibrates the tick counter; it must not run on two threads at once
	CTime::ticksToSecond(CTime::getPerformanceTime());
	return new CAudioMixerFront(threaded, !freeEndedStalledThreads());
}

void UAudioMixer::stopAudioThreads()
{
	CAudioMixerFront::stopAudioThreadsOfAll();
}

// ******************************************************************

#ifdef NL_OS_WINDOWS

CSoundThreadEvent::CSoundThreadEvent()
{
	m_Event = CreateEventW(NULL, FALSE, FALSE, NULL);
	if (!m_Event)
		nlwarning("AM: Cannot create the event of the sound thread: %s", formatErrorMessage(getLastError()).c_str());
}

CSoundThreadEvent::~CSoundThreadEvent()
{
	if (m_Event)
		CloseHandle(m_Event);
}

bool CSoundThreadEvent::isMade() const
{
	return m_Event != NULL;
}

void CSoundThreadEvent::wake()
{
	if (m_Event)
		SetEvent(m_Event);
}

void CSoundThreadEvent::wait(uint32 timeoutMs)
{
	if (m_Event)
		WaitForSingleObject(m_Event, timeoutMs);
}

#else

CSoundThreadEvent::CSoundThreadEvent()
{
	if (pipe(m_Pipe) != 0)
	{
		nlwarning("AM: Cannot create the event of the sound thread: %s", strerror(errno));
		m_Pipe[0] = m_Pipe[1] = -1;
		return;
	}
	for (uint i = 0; i < 2; ++i)
	{
		// a process this one starts must not hold the pipe; a failed read of the flags must not be written back
		int statusFlags = fcntl(m_Pipe[i], F_GETFL, 0);
		int fdFlags = fcntl(m_Pipe[i], F_GETFD, 0);
		if (statusFlags == -1 || fdFlags == -1
			|| fcntl(m_Pipe[i], F_SETFL, statusFlags | O_NONBLOCK) == -1
			|| fcntl(m_Pipe[i], F_SETFD, fdFlags | FD_CLOEXEC) == -1)
		{
			nlwarning("AM: Cannot set up the event of the sound thread: %s", strerror(errno));
			close(m_Pipe[0]);
			close(m_Pipe[1]);
			m_Pipe[0] = m_Pipe[1] = -1;
			return;
		}
	}
}

CSoundThreadEvent::~CSoundThreadEvent()
{
	if (m_Pipe[0] != -1)
	{
		close(m_Pipe[0]);
		close(m_Pipe[1]);
	}
}

bool CSoundThreadEvent::isMade() const
{
	return m_Pipe[0] != -1;
}

void CSoundThreadEvent::wake()
{
	if (m_Pipe[0] == -1)
		return;
	// a full pipe holds a wake already
	char wakeByte = 0;
	while (write(m_Pipe[1], &wakeByte, 1) == -1 && errno == EINTR)
		;
}

void CSoundThreadEvent::wait(uint32 timeoutMs)
{
	if (m_Pipe[0] == -1)
		return;
	pollfd pfd;
	pfd.fd = m_Pipe[0];
	pfd.events = POLLIN;
	pfd.revents = 0;
	// a signal ends the wait early; the waiter looks at its condition and the time and waits again
	poll(&pfd, 1, (int)timeoutMs);
	// the wakes so far count as one
	char wakeBytes[64];
	while (read(m_Pipe[0], wakeBytes, sizeof(wakeBytes)) > 0)
		;
}

#endif

// ******************************************************************

CSoundThread::CSoundThread(CAudioMixerUser *engine)
	: m_Engine(engine), m_Thread(nullptr), m_Posted(0), m_Done(0), m_Quit(false), m_Finished(false), m_Idle(true),
	m_Release(false), m_Failed(false)
{
	CAutoMutex<CMutex> lock(s_ThreadsMutex);
	s_Threads.push_back(this);
	// Also for an exit path that does not call stopAudioThreads itself
	static bool atExitRegistered = false;
	if (!atExitRegistered)
	{
		atExitRegistered = atexit(UAudioMixer::stopAudioThreads) == 0;
		if (!atExitRegistered)
			nlwarning("AM: Cannot stop the sound threads at exit");
	}
}

void CSoundThread::lastUpdate()
{
	// an engine whose init threw stays on hold, half made, and gets no update
	if (m_Idle)
		return;
	try
	{
		m_Engine->update();
	}
	catch (const std::exception &e)
	{
		nlwarning("AM: The last sound update failed: %s", e.what());
	}
}

CSoundThread::~CSoundThread()
{
	nlassert(!m_Thread);
	{
		CAutoMutex<CMutex> lock(s_ThreadsMutex);
		s_Threads.erase(std::remove(s_Threads.begin(), s_Threads.end(), this), s_Threads.end());
	}
	// the commands of a thread that stalled, or that never started
	for (uint i = 0; i < m_Queue.size(); ++i)
		delete m_Queue[i];
	for (uint i = 0; i < m_Running.size(); ++i)
		delete m_Running[i];
	delete m_Engine;
}

void CSoundThread::start()
{
	if (!m_WakeSoundThread.isMade() || !m_WakeCaller.isMade())
	{
		nlwarning("AM: The sound thread does not start without its events, the sound runs on the caller");
		return;
	}
	m_Quit = false;
	m_Finished = false;
	m_Thread = IThread::create(this);
	try
	{
		m_Thread->start();
	}
	catch (const EThread &e)
	{
		// the engine then runs on the caller, as with threaded off
		nlwarning("AM: The sound thread does not start, the sound runs on the caller: %s", e.what());
		delete m_Thread;
		m_Thread = nullptr;
		return;
	}
	m_Thread->setPriority(ThreadPriorityHighest);
}

bool CSoundThread::stop()
{
	if (!m_Thread)
		return true;
	{
		CAutoMutex<CMutex> lock(m_QueueMutex);
		m_Quit = true;
	}
	m_WakeSoundThread.wake();
	// in steps: at exit another thread may wait on the same event and take a wake
	uint32 waited = 0;
	TTime lastCheck = CTime::getLocalTime();
	m_QueueMutex.enter();
	while (!m_Finished)
	{
		m_QueueMutex.leave();
		if (waited >= SoundThreadStallTime)
		{
			nlwarning("AM: The sound thread did not stop within %u ms", SoundThreadStallTime);
			return false;
		}
		m_WakeCaller.wait(SoundThreadUpdateInterval);
		waited += elapsedSince(lastCheck);
		m_QueueMutex.enter();
	}
	m_QueueMutex.leave();
	m_Thread->wait();
	delete m_Thread;
	m_Thread = nullptr;
	return true;
}

void CSoundThread::run()
{
#ifdef NL_OS_WINDOWS
	// the drivers call COM on this thread (XAudio2, the device lists); the main thread is in the multithreaded apartment
	HRESULT comInit = CoInitializeEx(NULL, COINIT_MULTITHREADED);
#endif
	TTime nextTick = CTime::getLocalTime();
	bool broken = false;
	for (;;)
	{
		uint64 target;
		bool quit;
		TTime now = CTime::getLocalTime();
		m_QueueMutex.enter();
		for (;;)
		{
			// a clock that went back (timeGetTime wraps after 49 days) ticks at once
			if (nextTick > now + SoundThreadUpdateInterval)
				nextTick = now;
			if (!m_Queue.empty() || m_Quit || nextTick <= now)
				break;
			m_QueueMutex.leave();
			m_WakeSoundThread.wait((uint32)(nextTick - now));
			now = CTime::getLocalTime();
			m_QueueMutex.enter();
		}
		m_Running.swap(m_Queue);
		target = m_Posted;
		quit = m_Quit;
		m_QueueMutex.leave();

		for (uint i = 0; i < m_Running.size() && !m_Failed; ++i)
		{
			try
			{
				m_Running[i]->run(*m_Engine);
			}
			catch (const std::exception &e)
			{
				nlwarning("AM: A sound command failed: %s", e.what());
			}
		}
		for (uint i = 0; i < m_Running.size(); ++i)
			delete m_Running[i];
		m_Running.clear();
		// a stall ended: the caller went on without this engine
		if (m_Failed)
			break;

		// the caller reads the sound data into the engine: no pass touches it meanwhile
		bool idle = m_Idle;
		now = CTime::getLocalTime();
		if (now >= nextTick)
		{
			try
			{
				if (!broken && !idle)
					m_Engine->update();
			}
			catch (const std::exception &e)
			{
				// it shows no more progress, so the watchdog ends this engine and the sound starts again
				nlwarning("AM: The sound update failed: %s", e.what());
				broken = true;
			}
			nextTick += SoundThreadUpdateInterval;
			// A tick that took longer than the interval does not make the next ones run back to back
			if (nextTick < now)
				nextTick = now + SoundThreadUpdateInterval;
		}
		if (!broken)
			m_Engine->markProgress();

		if (!idle)
			publish();
		{
			CAutoMutex<CMutex> lock(m_QueueMutex);
			m_Done = target;
		}
		m_WakeCaller.wake();

		if (quit || m_Failed)
			break;
	}
	// An engine whose update failed is released all the same: one left alive keeps its driver and the mixer singleton,
	// and the restart could open no second one
	if (m_Failed)
	{
		// the caller went on without this engine: freed on its own thread, the caller only joins it once it ended,
		// and waits for neither its decoders nor its driver
		delete m_Engine;
		m_Engine = nullptr;
	}
	else
	{
		// the last update of a released mixer: here, as a bank still loading reads through this thread's files
		if (!broken)
			lastUpdate();
		if (m_Release)
		{
			delete m_Engine;
			m_Engine = nullptr;
		}
	}
	// A bank that still loads reads through this thread's big file handles, closed just below: the engine that goes on
	// on the caller (only after stopAudioThreads, on the way to exit) keeps the samples it has
	if (m_Engine && m_Engine->getSampleBankManager())
		m_Engine->getSampleBankManager()->endLoads();
	CBigFile::getInstance().currentThreadFinished();
#ifdef NL_OS_WINDOWS
	if (SUCCEEDED(comInit))
		CoUninitialize();
#endif
	{
		CAutoMutex<CMutex> lock(m_QueueMutex);
		m_Finished = true;
	}
	m_WakeCaller.wake();
}

void CSoundThread::submitStreamBlock(CSourceState &state, const std::vector<uint8> &block, uint32 stops)
{
	{
		// a stop sent after it dropped it, and its count with it
		CAutoMutex<CMutex> lock(state.Blocks->Mutex);
		if (stops != state.Blocks->Stops)
			return;
	}
	uint used = 0;
	bool filled = false;
	if (state.Engine)
	{
		CStreamSource *source = static_cast<CStreamSource *>(state.Engine);
		// the caller locks only while the engine has a free buffer, counting the blocks still queued
		uint8 *buffer = source->lock((uint)block.size());
		if (buffer)
		{
			memcpy(buffer, &block[0], block.size());
			source->unlock((uint)block.size());
		}
		else
		{
			nlwarning("AM: A stream source has no free buffer for a block");
		}
		used = source->countUsedBuffers();
		filled = source->hasFilledBuffersAvailable();
	}
	CAutoMutex<CMutex> lock(state.Blocks->Mutex);
	if (stops != state.Blocks->Stops)
		return;
	--state.Blocks->Pending;
	state.Blocks->EngineUsed = used;
	state.Blocks->EngineFilled = filled;
}

void CSoundThread::publish()
{
	for (uint i = 0; i < m_EngineSources.size();)
	{
		CSourceState *state = m_EngineSources[i];
		if (!state->Engine)
		{
			m_EngineSources[i] = m_EngineSources.back();
			m_EngineSources.pop_back();
			continue;
		}
		if (state->Engine->isPlaying())
			state->Time = (int)state->Engine->getTime();
		else if ((uint32)state->EndedGeneration.load() != state->EngineGeneration && !static_cast<CSourceCommon *>(state->Engine)->isWaitingForTrack())
			state->EndedGeneration = (int)state->EngineGeneration;
		if (state->Blocks)
		{
			// the engine plays its buffers empty between the blocks the caller sends
			CStreamSource *source = static_cast<CStreamSource *>(state->Engine);
			// as a music stream ends: a driver that takes no more buffers would keep the caller's blocks for ever
			if (source->isPlaying() && source->isSubmissionStalled())
			{
				nlwarning("AM: The sound driver takes no more buffers of a stream source, it stops");
				source->stop();
				// a spawned source deletes itself at its stop, and spawnEnded cleared the state
				if (!state->Engine)
					continue;
			}
			uint used = source->countUsedBuffers();
			bool filled = source->hasFilledBuffersAvailable();
			CAutoMutex<CMutex> lock(state->Blocks->Mutex);
			if (state->Blocks->EngineStops == state->Blocks->Stops)
			{
				state->Blocks->EngineUsed = used;
				state->Blocks->EngineFilled = filled;
			}
		}
		++i;
	}

	CAudioMixerUser &engine = *m_Engine;
	CMixerSnapshot snapshot;
	snapshot.Polyphony = engine.getPolyphony();
	snapshot.SourcesInstanceCount = engine.getSourcesInstanceCount();
	snapshot.PlayingSourcesCount = engine.getPlayingSourcesCount();
	snapshot.AvailableTracksCount = engine.getAvailableTracksCount();
	snapshot.UsedTracksCount = engine.getUsedTracksCount();
	snapshot.MutedPlayingSourcesCount = engine.getMutedPlayingSourcesCount();
	snapshot.MusicEnded = engine.isMusicEnded();
	snapshot.EventMusicEnded = engine.isEventMusicEnded();
	snapshot.UserMusicEnded = engine.isUserMusicEnded();
	snapshot.UserMusicPlayed = engine.hasUserMusicPlayed();
	snapshot.UserMusicPosition = engine.getUserMusicPosition();
	snapshot.DeviceChosen = engine.isDeviceChosen();
	snapshot.GameFadeId = engine.getGameFade(snapshot.GameMusicFade, snapshot.GameGroupFade);
	snapshot.RootEnvironmentFx = engine.getRootEnvironmentFx(snapshot.RootEnvironmentCluster);
	CAutoMutex<CMutex> lock(m_QueueMutex);
	m_Published = snapshot;
}

// ******************************************************************

CAudioMixerFront::CAudioMixerFront(bool threaded, bool failed)
	: m_Threaded(threaded), m_SoundThread(failed ? nullptr : new CSoundThread(new CAudioMixerUser())), m_Failed(failed),
	m_Starting(false), m_StartTicket(0),
	m_SeenProgress(0), m_StallTime(0), m_LastCheck(0), m_PlayTicket(0), m_Listener(this), m_ListenerDirty(false), m_NextId(1), m_GameFadeId(0), m_Driver(NumDrivers),
	m_ClusteredSound(nullptr), m_PackedSheetUpdate(false), m_CloseInBackground(false)
{
	// the init reads them from the engine; until then the per frame setters compare with these
	memset(&m_BackgroundFlags, 0, sizeof(m_BackgroundFlags));
	m_BackgroundMusicTimeConstraint = false;
	m_UseOcclusionObstruction = false;
	m_UseReverb = false;
	m_BackgroundPlaying = false;
	if (failed)
	{
		nlinfo("AM: An earlier sound thread still runs, the engine is made once it ended");
		// it opens no device, so the device asked for was not lost
		m_Snapshot.DeviceChosen = true;
	}
	else
		s_EngineFront = this;
}

CAudioMixerFront::~CAudioMixerFront()
{
	if (s_EngineFront == this)
		s_EngineFront = nullptr;
	// its group sources are fronts of this mixer
	delete m_ClusteredSound;
	m_ClusteredSound = nullptr;
	// a failed engine runs no command: the fronts only end on the caller
	releaseFronts();
	for (std::map<std::string, CGroupControllerFront *>::iterator it = m_GroupControllers.begin(); it != m_GroupControllers.end(); ++it)
		delete it->second;
	for (uint i = 0; i < m_EarlyCommands.size(); ++i)
		delete m_EarlyCommands[i];
	if (!m_SoundThread)
		return;
	// a device that still opens: the thread frees the engine once it opened, the caller does not wait for it
	if (m_Starting)
	{
		m_SoundThread->m_Failed = true;
		m_SoundThread->m_WakeSoundThread.wake();
	}

	{
		// not held at the cleanup below: with C++11 the NeL mutex is not recursive
		CAutoMutex<CMutex> freeLock(s_FreeThreadsMutex);
		bool inlineEngine = isInline();
		if (!m_Failed && inlineEngine)
		{
			m_SoundThread->lastUpdate();
			delete m_SoundThread;
			return;
		}
		bool inBackground = !m_Failed && m_CloseInBackground;
		{
			CAutoMutex<CMutex> lock(m_SoundThread->m_QueueMutex);
			m_SoundThread->m_Release = true;
			// A running thread frees its engine and closes the device on its own, which can take seconds: the
			// caller does not wait, the next mixer makes its engine once this thread ended
			if (inBackground)
				m_SoundThread->m_Quit = true;
		}
		if (inBackground)
		{
			m_SoundThread->m_WakeSoundThread.wake();
		}
		else if (!m_Failed)
		{
			// a thread that ended freed its engine
			if (m_SoundThread->stop())
			{
				delete m_SoundThread;
				return;
			}
			fail();
		}

		// The thread still runs in the engine: it is freed once it ended
		CAutoMutex<CMutex> lock(s_ThreadsMutex);
		s_Stalled.push_back(m_SoundThread);
	}
	freeEndedStalledThreads();
}

bool CAudioMixerFront::checkProgress()
{
	if (m_Failed)
		return false;
	if (isInline())
		return true;
	uint32 progress = m_SoundThread->m_Engine->getProgress();
	// the real time since the last look, on the call() path and per frame alike
	uint32 elapsed = elapsedSince(m_LastCheck);
	// one step of the whole stall time is a pause of the whole process: the sound thread stood still with the caller,
	// so the count starts again and only later looks can end it
	if (progress != m_SeenProgress || elapsed >= SoundThreadStallTime)
	{
		m_SeenProgress = progress;
		m_StallTime = 0;
		return true;
	}
	m_StallTime += elapsed;
	if (m_StallTime < SoundThreadStallTime)
		return true;
	fail();
	return false;
}

void CAudioMixerFront::fail()
{
	if (m_Failed)
		return;
	nlwarning("AM: The sound thread made no progress for %u ms, the sound is off until it can start again", SoundThreadStallTime);
	m_Failed = true;
	// a stall in the init published nothing: no device was opened, so the device asked for was not lost
	if (m_SoundThread->m_Idle)
		m_Snapshot.DeviceChosen = true;
	m_SoundThread->m_Failed = true;
	m_SoundThread->m_WakeSoundThread.wake();
	for (std::map<uint64, CSourceFront *>::iterator it = m_Fronts.begin(); it != m_Fronts.end(); ++it)
	{
		if (it->second->m_Spawn)
			it->second->m_State->Ended = true;
	}
}

bool CAudioMixerFront::isRestartDue()
{
	// a front that opens its device, also once an earlier thread ended, is no failed one
	if (!m_Failed || m_Starting)
		return false;
	if (!m_SoundThread)
		return freeEndedStalledThreads();
	CAutoMutex<CMutex> lock(m_SoundThread->m_QueueMutex);
	return m_SoundThread->m_Finished;
}

void CAudioMixerFront::startThread()
{
	if (!m_Threaded || m_SoundThread->m_Thread)
		return;
	m_SeenProgress = m_SoundThread->m_Engine->getProgress();
	m_StallTime = 0;
	m_LastCheck = CTime::getLocalTime();
	m_SoundThread->start();
	// the driver is then made on the caller: it stays there, a later init does not move it onto a thread
	if (!m_SoundThread->m_Thread)
		m_Threaded = false;
}

void CAudioMixerFront::stopAudioThreadsOfAll()
{
	{
		// not held at the cleanup below: with C++11 the NeL mutex is not recursive
		CAutoMutex<CMutex> freeLock(s_FreeThreadsMutex);
		std::vector<CSoundThread *> threads;
		{
			CAutoMutex<CMutex> lock(s_ThreadsMutex);
			threads = s_Threads;
		}
		for (uint i = 0; i < threads.size(); ++i)
		{
			// A stalled engine would destroy the statics under its thread: leave without running them
			if (!threads[i]->stop())
				_exit(EXIT_FAILURE);
			// its decoders are threads too, which a song keeps running: they end with the sources, before the statics
			if (threads[i]->m_Engine)
			{
				threads[i]->m_Engine->reset();
				// the fronts get no publish any more: they end here, and their blocks with them
				for (uint j = 0; j < threads[i]->m_EngineSources.size(); ++j)
				{
					CSourceState *state = threads[i]->m_EngineSources[j];
					state->Engine = nullptr;
					state->Ended = true;
					if (state->Blocks)
					{
						CAutoMutex<CMutex> lock(state->Blocks->Mutex);
						state->Blocks->Pending = 0;
						state->Blocks->EngineUsed = 0;
						state->Blocks->EngineFilled = false;
					}
				}
				threads[i]->m_EngineSources.clear();
			}
		}
	}
	freeEndedStalledThreads();
}

namespace {

/// What one clustered sound update changed, in one command, so no engine update sees the new status with the group
/// sources of the old one. It owns the lists, so the per-frame ones are not copied into it.
class CApplyClusterUpdate : public ISoundCommand
{
public:
	typedef std::pair<TSourceStatePtr, CClusteredSound::CClusterUpdate::CMove> TMove;

	CApplyClusterUpdate() : StatusChanged(false), RootCluster(nullptr), EnvironmentChanged(false), EnvironmentSize(0.0f) { }
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE
	{
		if (StatusChanged)
			engine.setClusterStatus(Status, RootCluster);
		for (uint i = 0; i < Moves.size(); ++i)
		{
			const TMove &move = Moves[i];
			CSourceCommon *source = static_cast<CSourceCommon *>(move.first->Engine);
			if (!source)
				continue;
			source->setCluster(move.second.Cluster);
			source->setPos(move.second.Pos);
			source->setRelativeGain(move.second.RelativeGain);
		}
		for (uint i = 0; i < Departures.size(); ++i)
		{
			if (Departures[i]->Engine)
				Departures[i]->Engine->stop();
		}
		for (uint i = 0; i < Checkups.size(); ++i)
		{
			if (Checkups[i]->Engine && Checkups[i]->Engine->isPlaying())
				static_cast<CSourceCommon *>(Checkups[i]->Engine)->checkup();
		}
		if (EnvironmentChanged)
			engine.setEnvironment(Environment, EnvironmentSize);
		engine.setClusterListenPos(ListenerPos);
	}

	std::vector<TMove> Moves;
	std::vector<TSourceStatePtr> Departures;
	std::vector<TSourceStatePtr> Checkups;
	bool StatusChanged;
	CClusteredSound::TClusterStatusMap Status;
	NL3D::CCluster *RootCluster;
	bool EnvironmentChanged;
	NLMISC::TStringId Environment;
	float EnvironmentSize;
	NLMISC::CVector ListenerPos;
};

} // anonymous namespace

void CAudioMixerFront::sendClusterUpdate(CClusteredSound::CClusterUpdate &update)
{
	CUniquePtr<CApplyClusterUpdate> command(new CApplyClusterUpdate());
	command->Moves.reserve(update.Moves.size());
	for (uint i = 0; i < update.Moves.size(); ++i)
	{
		// the engine sets them: the front only keeps the values its getters return
		CSourceFront *front = static_cast<CSourceFront *>(update.Moves[i].Source);
		front->m_Pos = update.Moves[i].Pos;
		front->m_RelativeGain = update.Moves[i].RelativeGain;
		front->m_Gain = front->m_InitialGain * front->m_RelativeGain;
		command->Moves.push_back(CApplyClusterUpdate::TMove(front->m_State, update.Moves[i]));
	}
	command->Departures.reserve(update.Departures.size());
	for (uint i = 0; i < update.Departures.size(); ++i)
		command->Departures.push_back(static_cast<CSourceFront *>(update.Departures[i])->m_State);
	command->Checkups.reserve(update.Checkups.size());
	for (uint i = 0; i < update.Checkups.size(); ++i)
		command->Checkups.push_back(static_cast<CSourceFront *>(update.Checkups[i])->m_State);
	command->StatusChanged = update.StatusChanged;
	if (update.StatusChanged)
		command->Status.swap(update.Status);
	command->RootCluster = update.RootCluster;
	command->EnvironmentChanged = update.EnvironmentChanged;
	command->Environment = update.Environment;
	command->EnvironmentSize = update.EnvironmentSize;
	command->ListenerPos = update.ListenerPos;
	post(command.release());
}

void CAudioMixerFront::post(ISoundCommand *command)
{
	// owned before the flush, which can throw
	CUniquePtr<ISoundCommand> owned(command);
	if (m_Failed)
		return;
	flushDirty();
	if (isInline())
	{
		owned->run(*m_SoundThread->m_Engine);
		return;
	}
	{
		CAutoMutex<CMutex> lock(m_SoundThread->m_QueueMutex);
		m_SoundThread->m_Queue.push_back(owned.get());
		owned.release();
		++m_SoundThread->m_Posted;
	}
	m_SoundThread->m_WakeSoundThread.wake();
}

bool CAudioMixerFront::call(ISoundCommand *command, uint patience)
{
	CUniquePtr<ISoundCommand> owned(command);
	if (m_Failed)
		return false;
	flushDirty();
	if (isInline())
	{
		owned->run(*m_SoundThread->m_Engine);
		return true;
	}
	CSoundThread *thread = m_SoundThread;
	uint64 ticket;
	{
		CAutoMutex<CMutex> lock(thread->m_QueueMutex);
		thread->m_Queue.push_back(owned.get());
		owned.release();
		ticket = ++thread->m_Posted;
	}
	thread->m_WakeSoundThread.wake();
	// on a thread that stood still before, the calls of a frame do not each wait
	bool waited = m_StallTime >= patience;
	thread->m_QueueMutex.enter();
	while (thread->m_Done < ticket)
	{
		// an exit on another thread stopped the thread after it took its last queue
		if (thread->m_Finished)
		{
			thread->m_QueueMutex.leave();
			return false;
		}
		thread->m_QueueMutex.leave();
		if (!checkProgress() || (waited && m_StallTime >= patience))
			return false;
		// at least once: after a pause of the whole process the caller can be the first to go on
		thread->m_WakeCaller.wait(SoundThreadUpdateInterval);
		waited = true;
		thread->m_QueueMutex.enter();
	}
	thread->m_QueueMutex.leave();
	return true;
}

void CAudioMixerFront::markDirty(CSourceFront *source)
{
	m_Dirty.push_back(source);
}

void CAudioMixerFront::markListenerDirty()
{
	m_ListenerDirty = true;
}

namespace {

/// The moves of one frame in one command: one queue entry and one wake, however many sources moved
class CMoveSources : public ISoundCommand
{
public:
	struct CMove
	{
		TSourceStatePtr State;
		NLMISC::CVector Pos;
		NLMISC::CVector Velocity;
		NLMISC::CVector Direction;
	};

	std::vector<CMove> Moves;

	virtual void run(CAudioMixerUser &) NL_OVERRIDE
	{
		for (uint i = 0; i < Moves.size(); ++i)
		{
			const CMove &move = Moves[i];
			if (!move.State->Engine)
				continue;
			move.State->Engine->setPos(move.Pos);
			move.State->Engine->setVelocity(move.Velocity);
			move.State->Engine->setDirection(move.Direction);
		}
	}
};

class CMoveListener : public ISoundCommand
{
public:
	CMoveListener(const NLMISC::CVector &pos, const NLMISC::CVector &velocity, const NLMISC::CVector &front, const NLMISC::CVector &up, float gain)
		: m_Pos(pos), m_Velocity(velocity), m_Front(front), m_Up(up), m_Gain(gain) { }
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE
	{
		UListener *listener = engine.getListener();
		listener->setPos(m_Pos);
		listener->setVelocity(m_Velocity);
		listener->setOrientation(m_Front, m_Up);
		listener->setGain(m_Gain);
	}

private:
	NLMISC::CVector m_Pos;
	NLMISC::CVector m_Velocity;
	NLMISC::CVector m_Front;
	NLMISC::CVector m_Up;
	float m_Gain;
};

} // anonymous namespace

void CAudioMixerFront::flushDirty()
{
	if (m_Dirty.empty() && !m_ListenerDirty)
		return;

	// Swap first: the posts below flush again
	std::vector<CSourceFront *> dirty;
	dirty.swap(m_Dirty);
	// all flags before any post: an inline engine that throws loses this frame's moves, not the sources' next ones
	for (uint i = 0; i < dirty.size(); ++i)
		dirty[i]->m_Dirty = false;
	if (!dirty.empty())
	{
		CUniquePtr<CMoveSources> moves(new CMoveSources());
		moves->Moves.resize(dirty.size());
		for (uint i = 0; i < dirty.size(); ++i)
		{
			CSourceFront *source = dirty[i];
			CMoveSources::CMove &move = moves->Moves[i];
			move.State = source->m_State;
			move.Pos = source->m_Pos;
			move.Velocity = source->m_Velocity;
			move.Direction = source->m_Direction;
		}
		post(moves.release());
	}
	dirty.clear();
	m_Dirty.swap(dirty);

	// an engine before the end of its init has no driver listener: the listener waits for it
	if (m_ListenerDirty && m_SoundThread && !m_SoundThread->m_Idle)
	{
		m_ListenerDirty = false;
		m_Listener.m_Dirty = false;
		post(new CMoveListener(m_Listener.m_Pos, m_Listener.m_Velocity, m_Listener.m_Front, m_Listener.m_Up, m_Listener.m_Gain));
	}
}

void CAudioMixerFront::update()
{
	// the cluster traversal reads the scene, so it runs on the caller that renders it
	if (m_ClusteredSound && !m_Failed)
	{
		NL3D::CCluster *rootCluster = m_ClusteredSound->getRootCluster();
		// an fx chosen for the root of a previous scene is not for this one
		if (rootCluster && m_Snapshot.RootEnvironmentCluster == rootCluster)
			rootCluster->setEnvironmentFx(m_Snapshot.RootEnvironmentFx);
		m_ClusteredSound->update(m_Listener.m_Pos);
	}
	flushDirty();
	freeEndedStalledThreads();
	if (m_SoundThread && !m_Failed)
	{
		if (isInline())
		{
			// as on the thread: an engine on hold, half made by an init, gets no pass
			if (!m_SoundThread->m_Idle)
			{
				m_SoundThread->m_Engine->update();
				m_SoundThread->publish();
			}
		}
		else
		{
			checkProgress();
		}
	}
	// a failed engine keeps the values published last: the song neither ends nor moves for the caller
	if (!m_Failed)
	{
		CAutoMutex<CMutex> lock(m_SoundThread->m_QueueMutex);
		CMixerSnapshot asked = m_Snapshot;
		m_Snapshot = m_SoundThread->m_Published;
		if (m_SoundThread->m_Done < m_PlayTicket)
		{
			m_Snapshot.MusicEnded = asked.MusicEnded;
			m_Snapshot.EventMusicEnded = asked.EventMusicEnded;
			m_Snapshot.UserMusicEnded = asked.UserMusicEnded;
			m_Snapshot.UserMusicPlayed = asked.UserMusicPlayed;
			m_Snapshot.UserMusicPosition = asked.UserMusicPosition;
		}
	}
	deliverEnded();
}

void CAudioMixerFront::deliverEnded()
{
	for (std::map<uint64, CSourceFront *>::iterator it = m_Fronts.begin(); it != m_Fronts.end();)
	{
		CSourceFront *source = it->second;
		if (source->m_Spawn && source->m_State->Ended)
		{
			uint64 id = it->first;
			m_Fronts.erase(it);
			if (source->m_SpawnCallback)
				source->m_SpawnCallback(source, source->m_SpawnUserParam);
			delete source;
			// the callback can delete other sources
			it = m_Fronts.upper_bound(id);
		}
		else
		{
			++it;
		}
	}
}

namespace {

/// The engine's reset, with the states of the sources it deletes
class CResetEngine : public CQueryCommand<bool>
{
public:
	explicit CResetEngine(CSoundThread *thread) : m_Thread(thread) { }
	virtual bool compute(CAudioMixerUser &engine) NL_OVERRIDE
	{
		engine.reset();
		m_Thread->m_EngineSources.clear();
		return true;
	}

private:
	CSoundThread *m_Thread;
};

} // anonymous namespace

void CAudioMixerFront::releaseFronts()
{
	// The group sources are fronts too: the clustered sound must not keep them
	if (m_ClusteredSound)
		m_ClusteredSound->releaseSources();
	// The engine's reset deletes the sources it holds and ends the spawned ones; the fronts follow.
	// The states go in the same command: the thread publishes them after every command it runs.
	// a reset that throws keeps its sources: the engine frees them when it goes
	bool released = query(false, static_cast<CQueryCommand<bool> *>(new CResetEngine(m_SoundThread)));
	for (std::map<uint64, CSourceFront *>::iterator it = m_Fronts.begin(); it != m_Fronts.end(); ++it)
	{
		// the engine source of a stalled thread stays its own: it frees it when its engine goes
		if (released)
			it->second->m_State->Engine = nullptr;
		it->second->m_State->Ended = true;
	}
	// one at a time: a spawn callback can delete other sources, which then leave the map themselves
	while (!m_Fronts.empty())
	{
		CSourceFront *source = m_Fronts.begin()->second;
		m_Fronts.erase(m_Fronts.begin());
		if (source->m_Spawn && source->m_SpawnCallback)
			source->m_SpawnCallback(source, source->m_SpawnUserParam);
		delete source;
	}
	m_Dirty.clear();
}

// ******************************************************************

void CAudioMixerFront::setSamplePath(const std::string &path)
{
	callBeforeEngine(engineCall(&CAudioMixerUser::setSamplePath, path));
}

void CAudioMixerFront::setSamplePaths(const std::string &wavAssetPath, const std::string &bankBuildPath)
{
	callBeforeEngine(engineCall(&CAudioMixerUser::setSamplePaths, wavAssetPath, bankBuildPath));
}

void CAudioMixerFront::setPackedSheetOption(const std::string &path, bool update)
{
	m_PackedSheetPath = CPath::standardizePath(path, true);
	m_PackedSheetUpdate = update;
	callBeforeEngine(engineCall(&CAudioMixerUser::setPackedSheetOption, path, update));
}

// The driver and its device are made on the sound thread, so a driver that blocks there is ended by the watchdog. The
// sound data is read on the caller: it reads files through CPath and calls the progress callback, which draws the
// loading screen. The thread runs no pass meanwhile.

// A failed front gives the no-driver answer without a throw, so the game keeps it and can start the sound again.

/// What an init step threw, thrown again on the caller
class ISoundError
{
public:
	virtual ~ISoundError() { }
	virtual void rethrow() const = 0;
};

/// A copy of the exception itself: the copy constructor neither formats nor logs the text again, and the caller's
/// catch clauses see the same class
template <class E>
class CSoundError : public ISoundError
{
public:
	explicit CSoundError(const E &error) : m_Error(error) { }
	virtual void rethrow() const NL_OVERRIDE { throw m_Error; }

private:
	E m_Error;
};

/// Shared by the caller and the init step, like a query result
struct CInitError
{
	CInitError() : crefs(0), Error(nullptr), CaptureFailed(false) { }
	~CInitError() { delete Error; }

	mutable CAtomicInt crefs;
	ISoundError *Error;
	/// The step threw, and keeping what it threw failed too: never a success for the caller
	bool CaptureFailed;

private:
	CInitError(const CInitError &);
	CInitError &operator=(const CInitError &);
};

namespace {

/// Runs an init step on the sound thread and keeps what it throws for the caller
class CInitStep : public ISoundCommand
{
public:
	CInitStep(ISoundCommand *step, CInitError *error) : m_Step(step), m_Error(error) { }
	virtual ~CInitStep() { delete m_Step; }
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE
	{
		// until the step ran or what it threw is kept
		m_Error->CaptureFailed = true;
		try
		{
			m_Step->run(engine);
			m_Error->CaptureFailed = false;
		}
		// the most derived first, so each is thrown again as its own class
		catch (const ESoundDriverNoEnvironmentEffects &e) { keep(e); }
		catch (const ESoundDriverNoADPCM &e) { keep(e); }
		catch (const ESoundDriverNoBufferStreaming &e) { keep(e); }
		catch (const ESoundDriverNoManualRolloff &e) { keep(e); }
		catch (const ESoundDriverNotFound &e) { keep(e); }
		catch (const ESoundDriverCorrupted &e) { keep(e); }
		catch (const ESoundDriverOldVersion &e) { keep(e); }
		catch (const ESoundDriverUnknownVersion &e) { keep(e); }
		catch (const ESoundDriverDeviceNotFound &e) { keep(e); }
		catch (const ESoundDriverCantCreateDriver &e) { keep(e); }
		catch (const ESoundDriverGenBuf &e) { keep(e); }
		catch (const ESoundDriverGenSrc &e) { keep(e); }
		catch (const ESoundDriverNotSupp &e) { keep(e); }
		catch (const ESoundDriver &e) { keep(e); }
		// another NeL exception arrives as an NLMISC::Exception, no caller catches a narrower one
		catch (const NLMISC::Exception &e) { keep(e); }
		catch (const std::bad_alloc &e) { keep(e); }
		// any other arrives as a runtime_error with its text: outside the NeL catch clauses, as it was
		catch (const std::exception &e) { keep(std::runtime_error(e.what())); }
	}

private:
	template <class E>
	void keep(const E &error)
	{
		m_Error->Error = new CSoundError<E>(error);
		m_Error->CaptureFailed = false;
	}

	ISoundCommand *m_Step;
	CSmartPtr<CInitError> m_Error;
};

/// The driver and the device of startInit(): the caller does not wait for them
class CStartEngine : public ISoundCommand
{
public:
	CStartEngine(const std::string &driverName, const std::string &deviceName, const UAudioMixer::CInitInfo &initInfo) : m_DriverName(driverName), m_DeviceName(deviceName), m_InitInfo(initInfo) { }
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE
	{
		engine.initDriver(m_DriverName);
		engine.initOutput(m_DeviceName, m_InitInfo);
	}

private:
	std::string m_DriverName;
	std::string m_DeviceName;
	UAudioMixer::CInitInfo m_InitInfo;
};

class CInitDriverAndOutput : public ISoundCommand
{
public:
	CInitDriverAndOutput(UAudioMixer::TDriver driverType, const UAudioMixer::CInitInfo &initInfo) : m_DriverType(driverType), m_InitInfo(initInfo) { }
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE
	{
		engine.initDriver(ISoundDriver::getDriverName((ISoundDriver::TDriver)m_DriverType));
		engine.initOutput("", m_InitInfo);
	}

private:
	UAudioMixer::TDriver m_DriverType;
	UAudioMixer::CInitInfo m_InitInfo;
};

/// The preload runs on the engine, under the watchdog: making the buffers calls the driver
class CPreloadSampleBank : public ISoundCommand
{
public:
	CPreloadSampleBank(const std::string &name, bool async) : m_Name(name), m_Async(async) { }
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE
	{
		engine.loadSampleBank(m_Async, m_Name);
	}

private:
	std::string m_Name;
	bool m_Async;
};

} // anonymous namespace

bool CAudioMixerFront::initBanks(NLMISC::IProgressCallback *progressCallback, std::vector<std::string> *later)
{
	std::vector<std::string> preloadBanks;
	m_SoundThread->m_Engine->initBanks(progressCallback, &preloadBanks);
	if (later)
	{
		later->swap(preloadBanks);
		return true;
	}
	for (uint i = 0; i < preloadBanks.size(); ++i)
	{
		if (!runInitStep(new CPreloadSampleBank(preloadBanks[i], false)))
			return false;
		if (progressCallback)
			progressCallback->progress(float(i) / preloadBanks.size());
	}
	return true;
}

void CAudioMixerFront::init(uint maxTrack, bool useEax, bool useADPCM, NLMISC::IProgressCallback *progressCallBack, bool autoLoadSample, TDriver driverType, bool forceSoftware, bool manualRolloff)
{
	if (!holdEngine())
		return;
	// one that throws leaves no driver
	m_Driver = NumDrivers;
	CInitInfo initInfo = CAudioMixerUser::makeInitInfo(maxTrack, useEax, useADPCM, autoLoadSample, forceSoftware, manualRolloff);
	if (!runInitStep(new CInitDriverAndOutput(driverType, initInfo)))
		return;
	endInit(progressCallBack, true);
}

void CAudioMixerFront::endInit(NLMISC::IProgressCallback *progressCallback, bool wait)
{
	std::vector<std::string> later;
	if (!initBanks(progressCallback, wait ? nullptr : &later))
		return;
	// Auto takes XAudio2 when OpenAL opens no device
	m_Driver = m_SoundThread->m_Engine->getCurrentDriver();
	readBackgroundFlags();
	m_UseOcclusionObstruction = m_SoundThread->m_Engine->useOcclusionObstruction();
	m_UseReverb = m_SoundThread->m_Engine->useReverb();
	// what the caller reads until the first pass: the device that opened, above all
	m_SoundThread->publish();
	m_Snapshot = m_SoundThread->m_Published;
	m_SoundThread->m_Idle = false;
	// once the caller reads nothing of the engine any more; a source of a sample that still loads waits for it
	for (uint i = 0; i < later.size(); ++i)
		post(new CPreloadSampleBank(later[i], true));
}

void CAudioMixerFront::initDriver(const std::string &driverName)
{
	if (!holdEngine())
		return;
	m_Driver = NumDrivers;
	if (runInitStep(engineCall(&CAudioMixerUser::initDriver, driverName)))
		m_Driver = m_SoundThread->m_Engine->getCurrentDriver();
}

void CAudioMixerFront::getDevices(std::vector<std::string> &devices)
{
	devices = query(std::vector<std::string>(), engineFill(&CAudioMixerUser::getDevices));
}

void CAudioMixerFront::initDevice(const std::string &deviceName, const CInitInfo &initInfo, NLMISC::IProgressCallback *progressCallback)
{
	if (!holdEngine())
		return;
	m_Driver = NumDrivers;
	if (!runInitStep(engineCall(&CAudioMixerUser::initOutput, deviceName, initInfo)))
		return;
	// without a driver the engine made no managers: it stays on hold, the sound stays off
	if (!m_SoundThread->m_Engine->getSoundDriver())
		return;
	endInit(progressCallback, true);
}

void CAudioMixerFront::startInit(const std::string &driverName, const std::string &deviceName, const CInitInfo &initInfo)
{
	// an earlier thread still closes its device: isStarting() opens this one once it ended
	if (!m_SoundThread)
	{
		m_StartDriver = driverName;
		m_StartDevice = deviceName;
		m_StartInfo = initInfo;
		m_Starting = true;
		return;
	}
	if (!holdEngine())
		return;
	// without a thread nothing opens beside the caller
	if (isInline())
	{
		initDriver(driverName);
		initDevice(deviceName, initInfo, nullptr);
		return;
	}
	m_Driver = NumDrivers;
	m_StartError = new CInitError();
	post(new CInitStep(new CStartEngine(driverName, deviceName, initInfo), m_StartError));
	{
		CAutoMutex<CMutex> lock(m_SoundThread->m_QueueMutex);
		m_StartTicket = m_SoundThread->m_Posted;
	}
	// no watchdog meanwhile: nothing waits, and a driver that never returns only keeps the sound off
	m_Failed = true;
	m_Starting = true;
}

bool CAudioMixerFront::isStarting()
{
	if (!m_Starting)
		return false;
	if (!m_SoundThread)
	{
		m_Starting = false;
		try
		{
			if (!makeEngine())
			{
				m_Starting = true;
				return true;
			}
			startInit(m_StartDriver, m_StartDevice, m_StartInfo);
		}
		catch (const std::exception &e)
		{
			// without a thread the device opened on the caller and threw, as initDevice does: the front has no driver
			nlwarning("AM: The sound device did not open: %s", e.what());
		}
		// that engine is given up as a hung one, whose thread ended: no command reaches it, the restart is due
		if (!m_Starting && m_SoundThread && isInline() && m_Driver == NumDrivers)
		{
			m_Failed = true;
			m_Snapshot.DeviceChosen = true;
			CAutoMutex<CMutex> lock(m_SoundThread->m_QueueMutex);
			m_SoundThread->m_Finished = true;
		}
		return m_Starting;
	}
	{
		CAutoMutex<CMutex> lock(m_SoundThread->m_QueueMutex);
		// an exit on another thread stopped the thread: the front stays without engine
		if (m_SoundThread->m_Finished)
		{
			m_Starting = false;
			return false;
		}
		if (m_SoundThread->m_Done < m_StartTicket)
			return true;
	}
	m_Starting = false;
	CSmartPtr<CInitError> error = m_StartError;
	m_StartError = nullptr;
	// the sound data loads through waits on the engine
	m_Failed = false;
	try
	{
		if (error->Error)
			error->Error->rethrow();
		if (error->CaptureFailed)
			throw std::bad_alloc();
		// without a driver the engine made no managers
		if (m_SoundThread->m_Engine->getSoundDriver())
			endInit(nullptr, false);
	}
	catch (const std::exception &e)
	{
		nlwarning("AM: The sound device did not open: %s", e.what());
	}
	// A mixer that did not get its device or its sound data is given up as a hung one: no command reaches its half made
	// engine, the thread frees it, and the caller restarts the sound as after a stall
	if (m_Driver == NumDrivers && !m_Failed)
	{
		m_Failed = true;
		// it opened no device, so it lost none
		m_Snapshot.DeviceChosen = true;
		m_SoundThread->m_Failed = true;
		m_SoundThread->m_WakeSoundThread.wake();
	}
	return false;
}

bool CAudioMixerFront::holdEngine()
{
	// an init that waits: for an earlier thread that closes its device, as the delete of its mixer did not
	if (!m_SoundThread)
	{
		// it takes the place of a startInit() that waited for that thread
		m_Starting = false;
		TTime start = CTime::getLocalTime();
		while (!makeEngine())
		{
			if (CTime::getLocalTime() - start >= SoundThreadStallTime)
			{
				nlwarning("AM: An earlier sound thread did not end within %u ms, the sound stays off until it ended", SoundThreadStallTime);
				return false;
			}
			nlSleep(SoundThreadUpdateInterval);
		}
	}
	if (m_Failed)
		return false;
	m_SoundThread->m_Idle = true;
	if (!m_SoundThread->m_Thread)
	{
		startThread();
		return true;
	}
	// the pass that runs this command already sees the hold: once it ended, the thread touches the engine no more
	return call(new CNoCommand(), SoundThreadStallTime);
}

bool CAudioMixerFront::makeEngine()
{
	if (!freeEndedStalledThreads())
		return false;
	m_SoundThread = new CSoundThread(new CAudioMixerUser());
	m_Failed = false;
	s_EngineFront = this;
	// no thread runs yet: the setters run on the caller, in their order
	for (uint i = 0; i < m_EarlyCommands.size(); ++i)
	{
		// call() owns it, also when it throws
		ISoundCommand *command = m_EarlyCommands[i];
		m_EarlyCommands[i] = nullptr;
		call(command);
	}
	m_EarlyCommands.clear();
	return true;
}

void CAudioMixerFront::callBeforeEngine(ISoundCommand *command)
{
	if (m_SoundThread)
		call(command);
	else
		m_EarlyCommands.push_back(command);
}

bool CAudioMixerFront::runInitStep(ISoundCommand *step)
{
	CUniquePtr<ISoundCommand> owned(step);
	CSmartPtr<CInitError> error = new CInitError();
	CInitStep *initStep = new CInitStep(owned.get(), error);
	owned.release();
	// a device can take its time: only the watchdog ends the wait for a step of the init
	if (!call(initStep, SoundThreadStallTime))
		return false;
	if (error->Error)
		error->Error->rethrow();
	if (error->CaptureFailed)
		throw std::bad_alloc();
	return true;
}

void CAudioMixerFront::readBackgroundFlags()
{
	CAudioMixerUser *engine = m_SoundThread->m_Engine;
	for (uint i = 0; i < TBackgroundFlags::NB_BACKGROUND_FLAGS; ++i)
	{
		m_BackgroundFlagNames[i] = engine->getBackgroundFlagName(i);
		m_BackgroundFlagShortNames[i] = engine->getBackgroundFlagShortName(i);
	}
	m_BackgroundFlags = engine->getBackgroundFlags();
	m_BackgroundFilterFades = engine->getBackgroundFilterFades();
	m_BackgroundMusicTimeConstraint = engine->getBackgroundMusicManager()->isTimeConstraintEnabled();
}

UAudioMixer::TDriver CAudioMixerFront::getCurrentDriver() const
{
	// a sound thread that hung plays nothing any more
	return m_Failed ? NumDrivers : m_Driver;
}

std::string CAudioMixerFront::getCurrentDeviceName() const
{
	return const_cast<CAudioMixerFront *>(this)->query(std::string(), engineQuery(&CAudioMixerUser::getCurrentDeviceName));
}

bool CAudioMixerFront::isDeviceChosen() const
{
	// a failed engine tells the choice it published last
	return const_cast<CAudioMixerFront *>(this)->query(m_Snapshot.DeviceChosen, engineQuery(&CAudioMixerUser::isDeviceChosen));
}

void CAudioMixerFront::initClusteredSound(NL3D::UScene *uscene, float minGain, float maxDistance, float portalInterpolate)
{
	NL3D::CScene *scene = nullptr;
	if (uscene) scene = &(static_cast<NL3D::CSceneUser*>(uscene)->getScene());

	initClusteredSound(scene, minGain, maxDistance, portalInterpolate);
}

void CAudioMixerFront::initClusteredSound(NL3D::CScene *scene, float minGain, float maxDistance, float portalInterpolate)
{
	// a failed engine plays no group source: it detaches, but does not attach
	if (m_Failed)
		scene = nullptr;
	if (!m_ClusteredSound)
	{
		if (!scene)
			return;
		m_ClusteredSound = new CClusteredSound();
	}
	m_ClusteredSound->init(this, scene, portalInterpolate, maxDistance, minGain, m_UseOcclusionObstruction, m_UseReverb, m_PackedSheetPath, m_PackedSheetUpdate);
}

void CAudioMixerFront::setPriorityReserve(TSoundPriority priorityChannel, uint reserve)
{
	post(engineCall(&CAudioMixerUser::setPriorityReserve, priorityChannel, reserve));
}

void CAudioMixerFront::setLowWaterMark(uint value)
{
	post(engineCall(&CAudioMixerUser::setLowWaterMark, value));
}

void CAudioMixerFront::changeMaxTrack(uint maxTrack)
{
	post(engineCall(&CAudioMixerUser::changeMaxTrack, maxTrack));
}

void CAudioMixerFront::reset()
{
	releaseFronts();
	m_BackgroundPlaying = false;
}

namespace {

struct TLoadedBank
{
	TLoadedBank() : Size(0), PathChanged(false) { }
	uint32 Size;
	std::vector<std::string> NotFound;
	bool PathChanged;
};

class CLoadSampleBank : public CQueryCommand<TLoadedBank>
{
public:
	CLoadSampleBank(bool async, const std::string &filename, const std::string &path, bool listNotFound) : m_Async(async), m_Filename(filename), m_Path(path), m_ListNotFound(listNotFound) { }
	virtual TLoadedBank compute(CAudioMixerUser &engine) NL_OVERRIDE
	{
		TLoadedBank result;
		result.PathChanged = engine.setSampleBankPath(m_Filename, m_Path);
		result.Size = engine.loadSampleBank(m_Async, m_Filename, m_ListNotFound ? &result.NotFound : nullptr);
		return result;
	}

private:
	bool m_Async;
	std::string m_Filename;
	std::string m_Path;
	bool m_ListNotFound;
};

} // anonymous namespace

uint32 CAudioMixerFront::loadSampleBank(bool async, const std::string &filename, std::vector<std::string> *notfoundfiles)
{
	// the search paths are read on the caller (CPath has no lock): a bank file added, moved or gone since the banks were
	// looked up is taken as it is now, as the base found every bank by lookup
	std::string path = CPath::lookup(filename + ".sample_bank", false, false);
	TLoadedBank loaded = query(TLoadedBank(),
		static_cast<CQueryCommand<TLoadedBank> *>(new CLoadSampleBank(async, filename, path, notfoundfiles != nullptr)));
	if (notfoundfiles)
		notfoundfiles->insert(notfoundfiles->end(), loaded.NotFound.begin(), loaded.NotFound.end());
	// a sound group that failed for a sample of no bank can play now; without an answer the bank may be such a one
	if ((loaded.PathChanged || isStalled()) && m_ClusteredSound)
		m_ClusteredSound->forgetFailedSoundGroups();
	return loaded.Size;
}

bool CAudioMixerFront::unloadSampleBank(const std::string &filename)
{
	return query(false, engineQuery(&CAudioMixerUser::unloadSampleBank, filename));
}

void CAudioMixerFront::reloadSampleBanks(bool async)
{
	// it changes the search paths, which have no lock: the caller stays until it is done
	call(engineCall(&CAudioMixerUser::reloadSampleBanks, async), SoundThreadStallTime);
	if (m_ClusteredSound)
		m_ClusteredSound->forgetFailedSoundGroups();
}

uint32 CAudioMixerFront::getLoadedSampleSize()
{
	return query((uint32)0, engineQuery(&CAudioMixerUser::getLoadedSampleSize));
}

void CAudioMixerFront::getLoadedSampleBankInfo(std::vector<std::pair<std::string, uint> > &result)
{
	result = query(std::vector<std::pair<std::string, uint> >(), engineFill(&CAudioMixerUser::getLoadedSampleBankInfo));
}

TSoundId CAudioMixerFront::getSoundId(const NLMISC::TStringId &name)
{
	return query(TSoundId(nullptr), engineQuery(&CAudioMixerUser::getSoundId, name));
}

UGroupController *CAudioMixerFront::getGroupController(const std::string &path)
{
	CGroupControllerFront *&front = m_GroupControllers[path];
	if (!front)
		front = new CGroupControllerFront(this);
	// the game keeps the controllers it asked for: those of a failed engine keep their gain and reach none
	if (!m_Failed)
		front->bind(path);
	return front;
}

USource *CAudioMixerFront::createSource(const NLMISC::TStringId &name, bool spawn, TSpawnEndCallback cb, void *callbackUserParam, NL3D::CCluster *cluster, CSoundContext *context, UGroupController *groupController)
{
	return createFront(nullptr, name, spawn, cb, callbackUserParam, cluster, context, groupController);
}

USource *CAudioMixerFront::createSource(TSoundId id, bool spawn, TSpawnEndCallback cb, void *callbackUserParam, NL3D::CCluster *cluster, CSoundContext *context, UGroupController *groupController)
{
	return createFront(id, CStringMapper::emptyId(), spawn, cb, callbackUserParam, cluster, context, groupController);
}

namespace {

/// A source the engine made for a front, with the values it took from its sheet
struct CCreated
{
	CCreated() : Answered(false), Created(false), Sound(nullptr), Looping(false), Gain(1.0f), RelativeGain(1.0f), Pitch(1.0f), RelativeMode(false),
		Pos(NLMISC::CVector::Null), Velocity(NLMISC::CVector::Null), Direction(NLMISC::CVector::Null) { }
	/// The engine tried to make it
	bool Answered;
	bool Created;
	TSoundId Sound;
	CSoundContext Context;
	bool Looping;
	float Gain;
	float RelativeGain;
	float Pitch;
	bool RelativeMode;
	NLMISC::CVector Pos;
	NLMISC::CVector Velocity;
	NLMISC::CVector Direction;
};

class CCreateSource : public CQueryCommand<CCreated>
{
public:
	CCreateSource(const CCreated &request, bool hasContext, TSoundId sound, const NLMISC::TStringId &name, bool spawn,
		const TSourceStatePtr &state, NL3D::CCluster *cluster, const TGroupStatePtr &group, CSoundThread *thread)
		: m_Request(request), m_HasContext(hasContext), m_Sound(sound), m_Name(name), m_Spawn(spawn), m_State(state),
		m_Cluster(cluster), m_Group(group), m_Thread(thread) { }
	virtual CCreated compute(CAudioMixerUser &engine) NL_OVERRIDE
	{
		CCreated result = m_Request;
		result.Answered = true;
		result.Sound = m_Sound ? m_Sound : engine.getSoundId(m_Name);
		if (!result.Sound)
			return result;
		// A spawned source tells its end through the state; the front calls the game's callback in update()
		USource *source = engine.createGameSource(result.Sound, m_Spawn, m_Spawn ? spawnEnded : nullptr, m_Spawn ? m_State.getPtr() : nullptr, m_Cluster, m_HasContext ? &result.Context : nullptr, m_Group ? m_Group->Engine : nullptr);
		m_State->Engine = source;
		if (!source)
			return result;
		// a stream file source fills its buffers from its own decoder
		if (dynamic_cast<CStreamSource *>(source) && !dynamic_cast<CStreamFileSource *>(source))
			m_State->Blocks = new CStreamBlocks();
		m_Thread->m_EngineSources.push_back(m_State);
		// Values the engine source took from its sheet; a context sound gives the source of the sound it picked
		result.Created = true;
		result.Sound = source->getSound();
		result.Looping = source->getLooping();
		result.Gain = source->getGain();
		result.RelativeGain = source->getRelativeGain();
		result.Pitch = source->getPitch();
		result.RelativeMode = source->getSourceRelativeMode();
		result.Pos = source->getPos();
		source->getVelocity(result.Velocity);
		// the first flush sends the direction too: without the sheet's one every source would turn omnidirectional
		source->getDirection(result.Direction);
		return result;
	}

private:
	CCreated m_Request;
	bool m_HasContext;
	TSoundId m_Sound;
	NLMISC::TStringId m_Name;
	bool m_Spawn;
	TSourceStatePtr m_State;
	NL3D::CCluster *m_Cluster;
	TGroupStatePtr m_Group;
	CSoundThread *m_Thread;
};

} // anonymous namespace

USource *CAudioMixerFront::createFront(TSoundId sound, const NLMISC::TStringId &name, bool spawn, TSpawnEndCallback cb, void *callbackUserParam, NL3D::CCluster *cluster, CSoundContext *context, UGroupController *groupController)
{
	if (!sound && name == CStringMapper::emptyId())
		return nullptr;

	CSourceFront *front = new CSourceFront(this, sound, spawn, cb, callbackUserParam);
	TSourceStatePtr state = front->m_State;
	TGroupStatePtr group;
	if (groupController)
		group = static_cast<CGroupControllerFront *>(groupController)->state();
	// the engine reads the context and writes the random pick back into it
	bool hasContext = context != nullptr;
	CCreated request;
	if (hasContext)
		request.Context = *context;
	CCreated created;
	try
	{
		created = query(CCreated(), static_cast<CQueryCommand<CCreated> *>(
			new CCreateSource(request, hasContext, sound, name, spawn, state, cluster, group, m_SoundThread)));
	}
	catch (...)
	{
		// an inline engine that threw made no source either
		state->Ended = true;
		delete front;
		throw;
	}
	if (!created.Created)
	{
		// Nothing to delete in the engine. Without an answer the thread may still make it: the delete follows it then
		if (created.Answered || m_Failed)
			state->Ended = true;
		delete front;
		return nullptr;
	}
	if (hasContext)
		*context = created.Context;

	front->m_Sound = created.Sound;
	front->m_Looping = created.Looping;
	front->m_Gain = created.Gain;
	front->m_RelativeGain = created.RelativeGain;
	// a new engine source has its sound's gain, not yet scaled
	front->m_InitialGain = created.Gain;
	front->m_Pitch = created.Pitch;
	front->m_RelativeMode = created.RelativeMode;
	front->m_Pos = created.Pos;
	front->m_Velocity = created.Velocity;
	front->m_Direction = created.Direction;

	front->m_Id = m_NextId++;
	m_Fronts[front->m_Id] = front;
	return front;
}

void CAudioMixerFront::setListenerPos(const NLMISC::CVector &pos)
{
	// Not coalesced: it moves through the background zones, which load banks and start sources
	m_Listener.m_Pos = pos;
	post(engineCall(&CAudioMixerUser::setListenerPos, pos));
}

namespace {

typedef std::vector<NLMISC::TStringId> TSoundNames;

class CGetSoundNames : public CQueryCommand<TSoundNames>
{
public:
	virtual TSoundNames compute(CAudioMixerUser &engine) NL_OVERRIDE
	{
		TSoundNames result;
		engine.getSoundNames(result);
		return result;
	}
};

} // anonymous namespace

void CAudioMixerFront::getSoundNames(std::vector<NLMISC::TStringId> &names) const
{
	names = const_cast<CAudioMixerFront *>(this)->query(TSoundNames(), static_cast<CQueryCommand<TSoundNames> *>(new CGetSoundNames()));
}

uint CAudioMixerFront::getPolyphony() const { return m_Snapshot.Polyphony; }
uint CAudioMixerFront::getSourcesInstanceCount() const { return m_Snapshot.SourcesInstanceCount; }
uint CAudioMixerFront::getPlayingSourcesCount() const { return m_Snapshot.PlayingSourcesCount; }
uint CAudioMixerFront::getAvailableTracksCount() const { return m_Snapshot.AvailableTracksCount; }
uint CAudioMixerFront::getUsedTracksCount() const { return m_Snapshot.UsedTracksCount; }
uint CAudioMixerFront::getMutedPlayingSourcesCount() const { return m_Snapshot.MutedPlayingSourcesCount; }

std::string CAudioMixerFront::getSourcesStats() const
{
	return const_cast<CAudioMixerFront *>(this)->query(std::string(), engineQuery(&CAudioMixerUser::getSourcesStats));
}

namespace {

typedef std::vector<std::pair<bool, NLMISC::CVector> > TSoundPositions;

class CGetPlayingSoundsPos : public CQueryCommand<TSoundPositions>
{
public:
	explicit CGetPlayingSoundsPos(bool virtualPos) : m_VirtualPos(virtualPos) { }
	virtual TSoundPositions compute(CAudioMixerUser &engine) NL_OVERRIDE
	{
		TSoundPositions result;
		static_cast<UAudioMixer &>(engine).getPlayingSoundsPos(m_VirtualPos, result);
		return result;
	}

private:
	bool m_VirtualPos;
};

} // anonymous namespace

void CAudioMixerFront::getPlayingSoundsPos(bool virtualPos, std::vector<std::pair<bool, NLMISC::CVector> > &pos)
{
	pos = query(TSoundPositions(), static_cast<CQueryCommand<TSoundPositions> *>(new CGetPlayingSoundsPos(virtualPos)));
}

void CAudioMixerFront::writeProfile(std::string &out)
{
	out += query(std::string(), engineFill(&CAudioMixerUser::writeProfile));
}

void CAudioMixerFront::setBackgroundFlagName(uint flagIndex, const std::string &flagName)
{
	if (flagIndex < TBackgroundFlags::NB_BACKGROUND_FLAGS)
		m_BackgroundFlagNames[flagIndex] = flagName;
	post(engineCall(&CAudioMixerUser::setBackgroundFlagName, flagIndex, flagName));
}

void CAudioMixerFront::setBackgroundFlagShortName(uint flagIndex, const std::string &flagShortName)
{
	if (flagIndex < TBackgroundFlags::NB_BACKGROUND_FLAGS)
		m_BackgroundFlagShortNames[flagIndex] = flagShortName;
	post(engineCall(&CAudioMixerUser::setBackgroundFlagShortName, flagIndex, flagShortName));
}

const std::string &CAudioMixerFront::getBackgroundFlagName(uint flagIndex)
{
	static const std::string bad;
	return flagIndex < TBackgroundFlags::NB_BACKGROUND_FLAGS ? m_BackgroundFlagNames[flagIndex] : bad;
}

const std::string &CAudioMixerFront::getBackgroundFlagShortName(uint flagIndex)
{
	static const std::string bad;
	return flagIndex < TBackgroundFlags::NB_BACKGROUND_FLAGS ? m_BackgroundFlagShortNames[flagIndex] : bad;
}

void CAudioMixerFront::setBackgroundFlags(const TBackgroundFlags &backgroundFlags)
{
	// the client sets them every frame: only a change goes to the sound thread
	if (memcmp(m_BackgroundFlags.Flags, backgroundFlags.Flags, sizeof(backgroundFlags.Flags)) == 0)
		return;
	m_BackgroundFlags = backgroundFlags;
	post(engineCall(&CAudioMixerUser::setBackgroundFlags, backgroundFlags));
}

void CAudioMixerFront::setBackgroundFilterFades(const TBackgroundFilterFades &backgroundFilterFades)
{
	m_BackgroundFilterFades = backgroundFilterFades;
	post(engineCall(&CAudioMixerUser::setBackgroundFilterFades, backgroundFilterFades));
}

namespace {

/// Owns the copy of the caller's tree, which may be gone when a stalled thread runs the command
class CLoadBackgroundAudio : public ISoundCommand
{
public:
	explicit CLoadBackgroundAudio(NLLIGO::IPrimitive *root) : m_Root(root) { }
	virtual ~CLoadBackgroundAudio() { delete m_Root; }
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE { engine.loadBackgroundAudioFromPrimitives(*m_Root); }

private:
	NLLIGO::IPrimitive *m_Root;
};

/// Owns what the caller read, so a stalled thread that runs it late reads nothing of the caller's
class CLoadContinent : public ISoundCommand
{
public:
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE { engine.getBackgroundSoundManager()->loadContinent(Files); }

	CBackgroundSoundManager::CContinentFiles Files;
};

/// The audio primitives of the continent read last. A new mixer on the same continent takes a copy of them: to parse
/// the file again takes longer than a frame.
std::string s_AudioContinent;
CUniquePtr<NLLIGO::IPrimitive> s_AudioRoot;

class CGetDriverBench : public CQueryCommand<std::string>
{
public:
	virtual std::string compute(CAudioMixerUser &engine) NL_OVERRIDE
	{
		NLMISC::CLightMemDisplayer displayer;
		displayer.setParam(std::numeric_limits<uint32>::max());
		NLMISC::CLog benchLog;
		benchLog.addDisplayer(&displayer);
		engine.displayDriverBench(&benchLog);
		std::string text;
		displayer.write(text);
		return text;
	}
};

} // anonymous namespace

void CAudioMixerFront::loadBackgroundAudioFromPrimitives(const NLLIGO::IPrimitive &audioRoot)
{
	call(new CLoadBackgroundAudio(audioRoot.copy()));
}

void CAudioMixerFront::loadBackgroundSound(const std::string &continent, NLLIGO::CLigoConfig &config)
{
	if (s_AudioRoot.get() && s_AudioContinent == continent && !m_PackedSheetUpdate)
	{
		loadBackgroundAudioFromPrimitives(*s_AudioRoot);
		return;
	}
	// the files are found with CPath and parsed with the ligo config on the caller
	CUniquePtr<CLoadContinent> command(new CLoadContinent());
	CBackgroundSoundManager::readContinent(continent, config, m_PackedSheetPath, m_PackedSheetUpdate, command->Files);
	if (command->Files.Parsed)
	{
		const NLLIGO::IPrimitive *root = command->Files.Primitives.RootNode;
		s_AudioRoot.reset(root->copy());
		s_AudioContinent = continent;
	}
	call(command.release());
}

void CAudioMixerFront::playBackgroundSound()
{
	// an engine that is failed or still opens its device drops the play: the client asks again once it is open
	if (m_BackgroundPlaying || m_Failed)
		return;
	m_BackgroundPlaying = true;
	post(engineCall(&CAudioMixerUser::playBackgroundSound));
}

void CAudioMixerFront::stopBackgroundSound()
{
	m_BackgroundPlaying = false;
	post(engineCall(&CAudioMixerUser::stopBackgroundSound));
}

void CAudioMixerFront::setUserVar(NLMISC::TStringId varName, float value)
{
	post(engineCall(&CAudioMixerUser::setUserVar, varName, value));
}

float CAudioMixerFront::getUserVar(NLMISC::TStringId varName)
{
	// the engine's answer for a var no sound uses
	return query(1.0f, engineQuery(&CAudioMixerUser::getUserVar, varName));
}

void CAudioMixerFront::startDriverBench()
{
	call(engineCall(&CAudioMixerUser::startDriverBench));
}

void CAudioMixerFront::endDriverBench()
{
	call(engineCall(&CAudioMixerUser::endDriverBench));
}

void CAudioMixerFront::displayDriverBench(NLMISC::CLog *log)
{
	// written on the caller: a thread the watchdog gave up on runs the query later, when the log can be gone
	std::string bench = query(std::string(), static_cast<CQueryCommand<std::string> *>(new CGetDriverBench()));
	// line by line as text: the report holds percent signs, and one display takes at most 1024 bytes
	std::string::size_type start = 0;
	while (start < bench.size())
	{
		std::string::size_type end = bench.find('\n', start);
		end = end == std::string::npos ? bench.size() : end + 1;
		log->forceDisplayRaw("%s", bench.substr(start, end - start).c_str());
		start = end;
	}
}

/// Music files are looked up on the caller: CPath is not used off its thread. An empty path plays nothing.
static std::string lookupMusic(const std::string &fileName)
{
	std::string path = NLMISC::CPath::lookup(fileName, false, false);
	if (path.empty())
		nlwarning("Music file %s does not exist!", fileName.c_str());
	return path;
}

bool CAudioMixerFront::queryPlay(const std::string &path, CQueryCommand<bool> *command)
{
	// without an answer the music still starts once the thread goes on, when there is a file
	bool played = query(!path.empty(), command);
	if (m_Failed)
		return false;
	if (isStalled())
	{
		CAutoMutex<CMutex> lock(m_SoundThread->m_QueueMutex);
		m_PlayTicket = m_SoundThread->m_Posted;
	}
	return played;
}

bool CAudioMixerFront::playMusic(const std::string &fileName, uint xFadeTime, bool async, bool loop)
{
	std::string path = lookupMusic(fileName);
	bool played = queryPlay(path, engineQuery(&CAudioMixerUser::playMusic, path, xFadeTime, async, loop));
	// The music that just started is not ended for the caller, even before the next update
	m_Snapshot.MusicEnded = !played;
	return played;
}

void CAudioMixerFront::stopMusic(uint xFadeTime)
{
	post(engineCall(&CAudioMixerUser::stopMusic, xFadeTime));
}

bool CAudioMixerFront::isMusicEnded()
{
	return m_Snapshot.MusicEnded;
}

void CAudioMixerFront::setMusicVolume(float gain)
{
	post(engineCall(&CAudioMixerUser::setMusicVolume, gain));
}

bool UAudioMixer::getSongTitle(const std::string &filename, std::string &result, float &length)
{
	// Safe from any thread: only the decoder reads the file, no engine state is touched
	std::string artist, title;
	length = 0.0f;
	try
	{
		IAudioDecoder::getInfo(filename, artist, title, length);
	}
	catch (const std::exception &e)
	{
		// a file shorter than its header says throws from the decoder
		nlwarning("AM: Cannot read the song information of '%s': %s", filename.c_str(), e.what());
		artist.clear();
		title.clear();
		length = 0.0f;
	}
	if (!title.empty())
		result = artist.empty() ? title : artist + " - " + title;
	else if (!artist.empty())
		result = artist + " - " + CFile::getFilename(filename);
	else
		result = CFile::getFilename(filename);
	return true;
}

void CAudioMixerFront::enableBackgroundMusic(bool enable)
{
	post(engineCall(&CAudioMixerUser::enableBackgroundMusic, enable));
}

void CAudioMixerFront::enableBackgroundMusicTimeConstraint(bool enable)
{
	// set every frame too
	if (enable == m_BackgroundMusicTimeConstraint)
		return;
	m_BackgroundMusicTimeConstraint = enable;
	post(engineCall(&CAudioMixerUser::enableBackgroundMusicTimeConstraint, enable));
}

bool CAudioMixerFront::playEventMusic(const std::string &fileName, uint xFadeTime, bool async, bool loop)
{
	std::string path = lookupMusic(fileName);
	bool played = queryPlay(path, engineQuery(&CAudioMixerUser::playEventMusic, path, xFadeTime, async, loop));
	m_Snapshot.EventMusicEnded = !played;
	return played;
}

void CAudioMixerFront::stopEventMusic(uint xFadeTime)
{
	post(engineCall(&CAudioMixerUser::stopEventMusic, xFadeTime));
}

void CAudioMixerFront::setEventMusicVolume(float gain)
{
	post(engineCall(&CAudioMixerUser::setEventMusicVolume, gain));
}

bool CAudioMixerFront::isEventMusicEnded()
{
	return m_Snapshot.EventMusicEnded;
}

bool CAudioMixerFront::playUserMusic(const std::string &fileName, bool loop, uint32 startPosition, bool paused)
{
	std::string path = lookupMusic(fileName);
	bool played = queryPlay(path, engineQuery(&CAudioMixerUser::playUserMusic, path, loop, startPosition, paused));
	if (m_Failed)
	{
		// made while a stalled thread holds the device, or the thread stalled on it: the song waits, where it is to
		// start, for the mixer the restart makes. Told as ended, the caller would take the file for a broken one.
		m_Snapshot.UserMusicEnded = false;
		m_Snapshot.UserMusicPlayed = true;
		m_Snapshot.UserMusicPosition = startPosition;
		return true;
	}
	// until the thread publishes again, the snapshot tells of this song, not of the one before
	m_Snapshot.UserMusicEnded = !played;
	m_Snapshot.UserMusicPlayed = false;
	m_Snapshot.UserMusicPosition = startPosition;
	return played;
}

void CAudioMixerFront::stopUserMusic()
{
	post(engineCall(&CAudioMixerUser::stopUserMusic));
}

void CAudioMixerFront::pauseUserMusic()
{
	post(engineCall(&CAudioMixerUser::pauseUserMusic));
}

void CAudioMixerFront::resumeUserMusic()
{
	post(engineCall(&CAudioMixerUser::resumeUserMusic));
}

bool CAudioMixerFront::isUserMusicEnded()
{
	return m_Snapshot.UserMusicEnded;
}

void CAudioMixerFront::setUserMusicVolume(float gain)
{
	post(engineCall(&CAudioMixerUser::setUserMusicVolume, gain));
}

bool CAudioMixerFront::hasUserMusicPlayed()
{
	return m_Snapshot.UserMusicPlayed;
}

namespace {

/// The position of the user song and its end, read together
typedef std::pair<uint32, bool> TUserMusicPosition;

class CGetUserMusicPosition : public CQueryCommand<TUserMusicPosition>
{
public:
	virtual TUserMusicPosition compute(CAudioMixerUser &engine) NL_OVERRIDE
	{
		uint32 position = engine.getUserMusicPosition();
		return TUserMusicPosition(position, engine.isUserMusicEnded());
	}
};

} // anonymous namespace

uint32 CAudioMixerFront::getUserMusicPosition()
{
	// synchronous, so every play and pause sent before is in the value; a failed engine tells the one it published last.
	// The end is read with it, after it, so a song that ended since the snapshot does not tell its end position as one
	// to go on from
	TUserMusicPosition music = query(TUserMusicPosition(m_Snapshot.UserMusicPosition, m_Snapshot.UserMusicEnded),
		static_cast<CQueryCommand<TUserMusicPosition> *>(new CGetUserMusicPosition()));
	m_Snapshot.UserMusicEnded = music.second;
	return music.first;
}

namespace {

class CSetGameFade : public ISoundCommand
{
public:
	CSetGameFade(float musicTarget, const TGroupStatePtr &group, float groupTarget, uint timeMs, uint32 id)
		: m_MusicTarget(musicTarget), m_Group(group), m_GroupTarget(groupTarget), m_TimeMs(timeMs), m_Id(id) { }
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE { engine.setGameFade(m_MusicTarget, m_Group ? m_Group->Engine : nullptr, m_GroupTarget, m_TimeMs, m_Id); }

private:
	float m_MusicTarget;
	TGroupStatePtr m_Group;
	float m_GroupTarget;
	uint m_TimeMs;
	uint32 m_Id;
};

} // anonymous namespace

uint32 CAudioMixerFront::fadeGameSound(float musicTarget, UGroupController *group, float groupTarget, uint timeMs)
{
	uint32 id = ++m_GameFadeId;
	if (m_Failed)
	{
		// nothing plays: the fade is at its end at once, so a caller that waits for it does not wait in vain
		m_Snapshot.GameFadeId = id;
		m_Snapshot.GameMusicFade = musicTarget;
		m_Snapshot.GameGroupFade = groupTarget;
		return id;
	}
	TGroupStatePtr groupState;
	if (group)
		groupState = static_cast<CGroupControllerFront *>(group)->state();
	post(new CSetGameFade(musicTarget, groupState, groupTarget, timeMs, id));
	return id;
}

uint32 CAudioMixerFront::getGameFade(float &music, float &group)
{
	music = m_Snapshot.GameMusicFade;
	group = m_Snapshot.GameGroupFade;
	return m_Snapshot.GameFadeId;
}

void CAudioMixerFront::getMusicExtensions(std::vector<std::string> &extensions)
{
	// those of the decoders are known without an engine
	std::vector<std::string> decoders;
	IAudioDecoder::getMusicExtensions(decoders);
	extensions = query(decoders, engineFill(&CAudioMixerUser::getMusicExtensions));
}

NLMISC_CATEGORISED_COMMAND(nel, displaySoundInfo, "Display information about the audio mixer", "")
{
	nlunreferenced(rawCommandString);
	nlunreferenced(quiet);
	nlunreferenced(human);

	if(args.size() != 0) return false;

	if (s_EngineFront == nullptr)
	{
		log.displayNL ("No audio mixer available");
		return true;
	}

	string info = s_EngineFront->query(string(), engineFill(&CAudioMixerUser::writeTrackInfo));
	vector<string> lines;
	explode<string>(info, "\n", lines, true);
	for (uint i = 0; i < lines.size(); ++i)
		log.displayNL("%s", lines[i].c_str());
	return true;
}

#if !FINAL_VERSION

NLMISC_CATEGORISED_COMMAND(nel, displaySoundProfile, "Display information on sound driver", "")
{
	nlunreferenced(rawCommandString);
	nlunreferenced(args);
	nlunreferenced(quiet);
	nlunreferenced(human);

	if (s_EngineFront == nullptr)
	{
		log.displayNL ("No audio mixer available");
		return true;
	}

	string performance;
	s_EngineFront->writeProfile(performance);
	vector<string> pv;
	explode<string>(performance, "\n", pv, true);
	vector<string>::iterator it(pv.begin()), end(pv.end());
	for (; it != end; ++it) log.displayNL("%s", (*it).c_str());
	return true;
}

#endif /* !FINAL_VERSION */

} // NLSOUND

/* end of file */
