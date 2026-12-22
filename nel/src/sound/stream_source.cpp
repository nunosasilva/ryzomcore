// NeL - MMORPG Framework <https://wiki.ryzom.dev/>
// Copyright (C) 2010-2012  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
//
// This source file has been modified by the following contributors:
// Copyright (C) 2010  Matt RAYKOWSKI (sfb) <matt.raykowski@gmail.com>
// Copyright (C) 2019  Winch Gate Property Limited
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
#include "nel/sound/stream_source.h"

// Project includes
#include "nel/sound/driver/buffer.h"
#include "nel/sound/audio_mixer_user.h"
#include "nel/sound/stream_sound.h"
#include "nel/sound/clustered_sound.h"

// using namespace std;
using namespace NLMISC;

// #define NLSOUND_DEBUG_STREAM

namespace NLSOUND {

CStreamSource::CStreamSource(CStreamSound *streamSound, bool spawn, TSpawnEndCallback cb, void *cbUserParam, NL3D::CCluster *cluster, CGroupController *groupController)
	: CSourceCommon(streamSound, spawn, cb, cbUserParam, cluster, groupController), 
	m_StreamSound(streamSound), 
	m_Alpha(0.0f), 
	m_Track(nullptr)
    , 
	m_FreeBuffers(3),
	m_NextBuffer(0),
	m_UnsubmittedBuffers(0),
	m_LockedBuffer(nullptr),
	m_LockedBufferDropped(false),
	m_RejectedSince(0),
	m_RejectedQueueTime(0),
	m_RejectedLossCount(0),
	m_LastSize(0),
	m_BytesPerSecond(0),
	m_BytesPerFrame(0),
	m_PlayedFrames(0),
	m_WaitingForPlay(false),
	m_PitchInv(1.0f),
	m_Music(false)
{
	nlassert(m_StreamSound != nullptr);

	// get a local copy of the stream sound parameter
	m_Alpha = m_StreamSound->getAlpha();//m_Buffers
	m_PitchInv = 1.0f / _Pitch;
	
	// create the three buffer objects
	CAudioMixerUser *mixer = CAudioMixerUser::instance();
	ISoundDriver *driver = mixer->getSoundDriver();
	m_Buffers[0] = driver->createBuffer();
	m_Buffers[0]->setStorageMode(IBuffer::StorageSoftware);
	m_Buffers[1] = driver->createBuffer();
	m_Buffers[1]->setStorageMode(IBuffer::StorageSoftware);
	m_Buffers[2] = driver->createBuffer();
	m_Buffers[2]->setStorageMode(IBuffer::StorageSoftware);
}

CStreamSource::~CStreamSource()
{
	// a waiting source must leave the waiting list
	if (_Playing || m_WaitingForPlay)
		stopInt();

	if (m_Buffers[0] != nullptr) { delete m_Buffers[0]; m_Buffers[0] = nullptr; }
	if (m_Buffers[1] != nullptr) { delete m_Buffers[1]; m_Buffers[1] = nullptr; }
	if (m_Buffers[2] != nullptr) { delete m_Buffers[2]; m_Buffers[2] = nullptr; }
}

void CStreamSource::initPhysicalSource()
{
	CAudioMixerUser *mixer = CAudioMixerUser::instance();
	CTrack *track = m_Music ? mixer->getFreeMusicTrack(this) : mixer->getFreeTrack(this);
	if (track != nullptr)
	{
		nlassert(track->hasPhysicalSource());
		m_Track = track;
		getPhysicalSource()->setStreaming(true);
	}
}

void CStreamSource::releasePhysicalSource()
{
	if (hasPhysicalSource())
	{
		CAudioMixerUser *mixer = CAudioMixerUser::instance();
		ISource *pSource = getPhysicalSource();
		nlassert(pSource != NULL);

		// free the track
		pSource->stop();
		pSource->setStreaming(false);
		if (mixer)
		{
			if (m_Music)
				mixer->freeMusicTrack(m_Track);
			else
				mixer->freeTrack(m_Track);
		}
		m_Track = nullptr;
	}
}

uint32 CStreamSource::getTime()
{
	CAutoMutex<CMutex> autoMutex(m_BufferMutex);
	
	if (hasPhysicalSource())
		return getPhysicalSource()->getTime();
	else
		return 0;
}

bool CStreamSource::isPlaying()
{
	return _Playing;
}

/// Set looping on/off for future playbacks (default: off)
void CStreamSource::setLooping(bool l)
{
	CSourceCommon::setLooping(l);

	//CAutoMutex<CMutex> autoMutex(m_BufferMutex);
	//
	//CSourceCommon::setLooping(l);
	//if (hasPhysicalSource())
	//	getPhysicalSource()->setLooping(l);
}

CVector CStreamSource::getVirtualPos() const
{
	if (getCluster() != nullptr)
	{
		// need to check the cluster status
		const CClusteredSound::CClusterSoundStatus *css = CAudioMixerUser::instance()->getClusterSoundStatus(getCluster());
		if (css != nullptr)
		{
			// there is some data here, update the virtual position of the sound.
			float dist = (css->Position - getPos()).norm();
			CVector vpos(CAudioMixerUser::instance()->getClusterListenPos() + css->Direction * (css->Dist + dist));
			vpos = _Position * (1-css->PosAlpha) + vpos*(css->PosAlpha);
			return vpos;
		}
	}

	return getPos();
}

void CStreamSource::play()
{
	// a spawned source is deleted by stop(), which must not run under the buffer mutex
	if (!playInt())
		stop();
}

bool CStreamSource::playInt()
{
	nlassert(!_Playing);
	bool play = false;
	CAudioMixerUser *mixer = CAudioMixerUser::instance();
	
	{
		CAutoMutex<CMutex> autoMutex(m_BufferMutex);
		
		//if ((mixer->getListenPosVector() - _Position).sqrnorm() > m_StreamSound->getMaxDistance() * m_StreamSound->getMaxDistance())
		if ((_RelativeMode ? getPos().sqrnorm() : (mixer->getListenPosVector() - getPos()).sqrnorm()) > m_StreamSound->getMaxDistance() * m_StreamSound->getMaxDistance())
		{
			// Source is too far to play
			m_WaitingForPlay = false;
#ifdef NLSOUND_DEBUG_STREAM
			nldebug("CStreamSource %p : play FAILED, source is too far away !", (CAudioMixerUser::IMixerEvent*)this);
#endif
			return false;
		}
		
		CAudioMixerUser *mixer = CAudioMixerUser::instance();

		// a play outside the mixer's waiting pass that waits again is queued again below
		mixer->removeSourceWaitingForPlay(this);

		// a caller of the mixer front gets no refused unlock back: a stream whose first blocks the driver refused
		// has nothing to play, and takes no track
		if (!m_UnsubmittedBuffers)
		{
			m_WaitingForPlay = false;
			nlwarning("AM: Cannot play a stream without a buffer the driver accepted");
			return false;
		}

		if (!hasPhysicalSource())
			initPhysicalSource();

		if (hasPhysicalSource())
		{
			ISource *pSource = getPhysicalSource();
			nlassert(pSource != NULL);

			// a source that refuses the first buffers starts with the first one it takes; one that refuses them for good
			// ends once the stall time that submitBuffers() starts is over
			submitBuffers();
			
			// pSource->setPos( _Position, false);
			pSource->setPos(getVirtualPos(), false);
			pSource->setMinMaxDistances(m_StreamSound->getMinDistance(), m_StreamSound->getMaxDistance(), false);
			if (!m_Buffers[0]->isStereo())
			{
				applyDirection(_Direction); // because there is a workaround inside; not setDirection, which takes the mutex held here
				pSource->setVelocity(_Velocity);
			}
			else
			{
				pSource->setDirection(NLMISC::CVector::I);
				pSource->setCone(float(Pi * 2), float(Pi * 2), 1.0f);
				pSource->setVelocity(NLMISC::CVector::Null);
			}
			pSource->setGain(getFinalGain());
			pSource->setSourceRelativeMode(_RelativeMode);
			// pSource->setLooping(_Looping);
			pSource->setPitch(_Pitch);
			pSource->setAlpha(m_Alpha);
			// the first samples already have the cluster's gain and filters, and none a former owner of the track left
			mixer->applyClusterStatus(*this, *pSource);

			// and play the sound
			play = pSource->play();
			// nldebug("CStreamSource %p : REAL play done", (CAudioMixerUser::IMixerEvent*)this);
		}
		else
		{
			// a music fader that has no track left plays nothing
			if (_Priority == HighestPri && !m_Music)
			{
				// This sound is not discardable, add it in waiting playlist
				mixer->addSourceWaitingForPlay(this);
				m_WaitingForPlay = true;
				return true;
			}
			else
			{
				// No source available, kill.
				m_WaitingForPlay = false;
				return false;
			}
		}
		
		if (play)
		{
			// the mixer sets the gain or the pitch of a source with a user controlled variable when it is registered,
			// which takes the buffer mutex again: it is registered once the mutex is released
			NLMISC::TStringId userVarControler = _UserVarControler;
			_UserVarControler = CStringMapper::emptyId();
			CSourceCommon::play();
			_UserVarControler = userVarControler;
			m_WaitingForPlay = false;
#ifdef NLSOUND_DEBUG_STREAM
			// Dump source info
			nlwarning("--- DUMP SOURCE INFO ---");
			nlwarning(" * getLooping: %s", getPhysicalSource()->getLooping() ? "YES" : "NO");
			nlwarning(" * isPlaying: %s", getPhysicalSource()->isPlaying() ? "YES" : "NO");
			nlwarning(" * isStopped: %s", getPhysicalSource()->isStopped() ? "YES" : "NO");
			nlwarning(" * isPaused: %s", getPhysicalSource()->isPaused() ? "YES" : "NO");
			nlwarning(" * getPos: %f, %f, %f", getPhysicalSource()->getPos().x, getPhysicalSource()->getPos().y, getPhysicalSource()->getPos().z);
			NLMISC::CVector v;
			getPhysicalSource()->getVelocity(v);
			nlwarning(" * getVelocity: %f, %f, %f", v.x, v.y, v.z);
			getPhysicalSource()->getDirection(v);
			nlwarning(" * getDirection: %f, %f, %f", v.x, v.y, v.z);
			nlwarning(" * getGain: %f", getPhysicalSource()->getGain());
			nlwarning(" * getPitch: %f", getPhysicalSource()->getPitch());
			nlwarning(" * getSourceRelativeMode: %s", getPhysicalSource()->getSourceRelativeMode() ? "YES" : "NO");
			float a, b, c;
			getPhysicalSource()->getMinMaxDistances(a, b);
			nlwarning(" * getMinMaxDistances: %f, %f", a, b);
			getPhysicalSource()->getCone(a, b, c);
			nlwarning(" * getCone: %f, %f", a, b, c);
			nlwarning(" * getDirect: %s", getPhysicalSource()->getDirect() ? "YES" : "NO");
			nlwarning(" * getDirectGain: %f", getPhysicalSource()->getDirectGain());
			nlwarning(" * isDirectFilterEnabled: %s", getPhysicalSource()->isDirectFilterEnabled() ? "YES" : "NO");
			nlwarning(" * getEffect: %s", getPhysicalSource()->getEffect() ? "YES" : "NO");
			nlwarning(" * getEffectGain: %f", getPhysicalSource()->getEffectGain());
			nlwarning(" * isEffectFilterEnabled: %s", getPhysicalSource()->isEffectFilterEnabled() ? "YES" : "NO");
#endif
		}
		else
		{
			// stopInt() only releases the track of a playing source
			releasePhysicalSource();
			m_WaitingForPlay = false;
			// a refused start is no stall of a later play
			m_RejectedSince = 0;
		}
	}

	if (play)
	{
		if (_UserVarControler != CStringMapper::emptyId())
			mixer->addUserControledSource(this, _UserVarControler);
	}
	else
	{
		nlwarning("Failed to play physical sound source. This is a serious error");
	}
	return play;
}

void CStreamSource::stopInt()
{
	CAutoMutex<CMutex> autoMutex(m_BufferMutex);
	
	// nldebug("CStreamSource %p : stop", (CAudioMixerUser::IMixerEvent*)this);
	// nlassert(_Playing);

	if (m_WaitingForPlay)
	{
		nlassert(!_Playing); // cannot already be playing if waiting for play
		CAudioMixerUser *mixer = CAudioMixerUser::instance();
		mixer->removeSourceWaitingForPlay(this);
	}
	
	// a waiting source has buffers filled too, which a next play must not queue
	m_FreeBuffers = 3;
	m_NextBuffer = 0;
	m_UnsubmittedBuffers = 0;
	m_LockedBufferDropped = m_LockedBuffer != nullptr;
	m_RejectedSince = 0;
	m_QueuedFrames.clear();
	m_PlayedFrames = 0;

	if (!_Playing)
	{
		m_WaitingForPlay = false;
		return;
	}
	
	if (hasPhysicalSource())
		releasePhysicalSource();
	
	CSourceCommon::stop();
	
	m_WaitingForPlay = false;
}

/// Stop playing
void CStreamSource::stop()
{
	stopInt();
	
	endSpawn();
}

void CStreamSource::setPos(const NLMISC::CVector& pos)
{
	CAutoMutex<CMutex> autoMutex(m_BufferMutex);

	CSourceCommon::setPos(pos);
	if (hasPhysicalSource())
		getPhysicalSource()->setPos(getVirtualPos());
}

void CStreamSource::setVelocity(const NLMISC::CVector& vel)
{
	CAutoMutex<CMutex> autoMutex(m_BufferMutex);

	CSourceCommon::setVelocity(vel);
	if (hasPhysicalSource())
		getPhysicalSource()->setVelocity(vel);
}

/*
 * Set the direction vector (3D mode only, ignored in stereo mode) (default: (0,0,0) as non-directional)
 */
void CStreamSource::setDirection(const NLMISC::CVector& dir)
{
	CAutoMutex<CMutex> autoMutex(m_BufferMutex);

	CSourceCommon::setDirection(dir);
	applyDirection(dir);
}

/*
 * Give the direction to the physical source. The buffer mutex is held by the caller.
 */
void CStreamSource::applyDirection(const NLMISC::CVector &dir)
{
	// Set the direction
	if (hasPhysicalSource())
	{
		if (!m_Buffers[0]->isStereo())
		{
			if (dir.isNull()) // workaround // For what?
			{
				getPhysicalSource()->setCone(float(Pi * 2), float(Pi * 2), 1.0f); // because the direction with 0 is not enough for a non-directional source!
				getPhysicalSource()->setDirection(CVector::I);  // Don't send a 0 vector, DSound will complain. Send (1,0,0), it's omnidirectional anyway.
			}
			else
			{
				getPhysicalSource()->setCone(m_StreamSound->getConeInnerAngle(), m_StreamSound->getConeOuterAngle(), m_StreamSound->getConeOuterGain());
				getPhysicalSource()->setDirection(dir);
			}
		}
	}
}

void CStreamSource::updateFinalGain()
{
	CAutoMutex<CMutex> autoMutex(m_BufferMutex);
	
	if (hasPhysicalSource())
		getPhysicalSource()->setGain(getFinalGain());
}

void CStreamSource::setPitch(float pitch)
{
	CAutoMutex<CMutex> autoMutex(m_BufferMutex);
	if (m_RejectedSince && pitch > 0.0f && getPitch() > 0.0f)
	{
		// the queued buffers that did not play yet play at the new pitch
		TTime waited = CTime::getLocalTime() - m_RejectedSince;
		if (waited >= 0 && waited < (TTime)m_RejectedQueueTime)
			m_RejectedQueueTime = (uint32)waited + (uint32)((float)(m_RejectedQueueTime - (uint32)waited) / (m_PitchInv * pitch));
	}
	m_PitchInv = 1.0f / pitch;
	CSourceCommon::setPitch(pitch);
	if (hasPhysicalSource())
		getPhysicalSource()->setPitch(pitch);
}

void CStreamSource::setSourceRelativeMode(bool mode)
{
	CAutoMutex<CMutex> autoMutex(m_BufferMutex);

	CSourceCommon::setSourceRelativeMode(mode);
	if (hasPhysicalSource())
		getPhysicalSource()->setSourceRelativeMode(mode);
}

/// Set the sample format. (channels = 1, 2, ...; bitsPerSample = 8, 16; frequency = samples per second, 44100, ...)
void CStreamSource::setFormat(uint8 channels, uint8 bitsPerSample, uint32 frequency)
{
	nlassert(!_Playing);

	m_Buffers[0]->setFormat(IBuffer::FormatPcm, channels, bitsPerSample, frequency);
	m_Buffers[1]->setFormat(IBuffer::FormatPcm, channels, bitsPerSample, frequency);
	m_Buffers[2]->setFormat(IBuffer::FormatPcm, channels, bitsPerSample, frequency);

	m_BytesPerSecond = ((uint)bitsPerSample * (uint)frequency * (uint)channels) / 8;
	m_BytesPerFrame = ((uint)bitsPerSample * (uint)channels) / 8;
}

/// Return the sample format information.
void CStreamSource::getFormat(uint8 &channels, uint8 &bitsPerSample, uint32 &frequency) const
{
	IBuffer::TBufferFormat bufferFormat;

	m_Buffers[0]->getFormat(bufferFormat, channels, bitsPerSample, frequency);
}

void CStreamSource::updateAvailableBuffers()
{
	// a reused voice can still hold buffers of its old queue
	uint used = m_UnsubmittedBuffers + (hasPhysicalSource() ? getPhysicalSource()->countStreamingBuffers() : 0);
	m_FreeBuffers = used < 3 ? 3 - used : 0;
}

void CStreamSource::submitBuffers()
{
	if (!hasPhysicalSource())
		return;
	ISource *pSource = getPhysicalSource();
	while (m_UnsubmittedBuffers)
	{
		uint queued = pSource->countStreamingBuffers();
		IBuffer *buffer = m_Buffers[(m_NextBuffer + 3 - m_UnsubmittedBuffers) % 3];
		if (!pSource->submitStreamingBuffer(buffer))
		{
			// The source plays what it has and takes the buffer later. If it stops taking any, the stream ends once
			// the queued buffers would have played, and not before one buffer would have: an XAudio2 ring of flushed
			// buffers refuses with an empty queue until the voice releases them.
			startRejection(queued);
			return;
		}
		--m_UnsubmittedBuffers;
		m_RejectedSince = 0;
		m_QueuedFrames.push_back(m_BytesPerFrame ? buffer->getSize() / m_BytesPerFrame : 0);
	}
}

void CStreamSource::countPlayedFrames()
{
	uint queued = hasPhysicalSource() ? getPhysicalSource()->countStreamingBuffers() : 0;
	while (m_QueuedFrames.size() > queued)
	{
		m_PlayedFrames += m_QueuedFrames.front();
		m_QueuedFrames.pop_front();
	}
	// a driver that counts the frames it played tells where in a buffer it is, also a paused one
	uint64 frames;
	if (hasPhysicalSource() && getPhysicalSource()->getPlayedFrames(frames))
		m_PlayedFrames = frames;
}

void CStreamSource::startRejection(uint queued)
{
	// no time from before, during or at the switch of a device loss counts: the device took no buffer then
	ISoundDriver *driver = CAudioMixerUser::instance()->getSoundDriver();
	uint32 lossCount = driver->getAudioDeviceLossCount();
	TTime now = CTime::getLocalTime();
	// a clock that went back (timeGetTime wraps, without a performance counter) starts the timeout again
	if (m_RejectedSince && m_RejectedLossCount == lossCount && !driver->isAudioDeviceLost() && now >= m_RejectedSince)
		return;
	m_RejectedSince = now;
	m_RejectedLossCount = lossCount;
	// the queued buffers are not all as long as the last one written, the longest bounds them
	uint longest = std::max(m_Buffers[0]->getSize(), std::max(m_Buffers[1]->getSize(), m_Buffers[2]->getSize()));
	uint waited = queued ? queued : 1;
	// a pitch controller starts at 0, where nothing plays: the time is counted at the normal speed
	float pitchInv = getPitch() > 0.0f ? m_PitchInv : 1.0f;
	m_RejectedQueueTime = m_BytesPerSecond ? (uint32)((1000.0f * ((float)(waited * longest) / (float)m_BytesPerSecond)) * pitchInv) : 0;
}

bool CStreamSource::rejectionExpired() const
{
	if (!m_RejectedSince)
		return false;
	// the next refusal or stall check starts the timeout again
	ISoundDriver *driver = CAudioMixerUser::instance()->getSoundDriver();
	if (m_RejectedLossCount != driver->getAudioDeviceLossCount() || driver->isAudioDeviceLost())
		return false;
	// one that went back expires at none: the next refusal starts it again
	TTime now = CTime::getLocalTime();
	return now >= m_RejectedSince && now - m_RejectedSince > (TTime)m_RejectedQueueTime;
}

uint CStreamSource::countUsedBuffers()
{
	CAutoMutex<CMutex> autoMutex(m_BufferMutex);
	submitBuffers();
	countPlayedFrames();
	return m_UnsubmittedBuffers + (hasPhysicalSource() ? getPhysicalSource()->countStreamingBuffers() : 0);
}

bool CStreamSource::isSubmissionStalled()
{
	CAutoMutex<CMutex> autoMutex(m_BufferMutex);
	// the waiting buffer is offered once more before it gives up
	submitBuffers();
	if (m_RejectedSince)
		startRejection(hasPhysicalSource() ? getPhysicalSource()->countStreamingBuffers() : 0);
	return rejectionExpired();
}

/// Get a writable pointer to the buffer of specified size. Use capacity to specify the required bytes. Returns NULL when all the buffer space is already filled. Call setFormat() first.
uint8 *CStreamSource::lock(uint capacity)
{
	CAutoMutex<CMutex> autoMutex(m_BufferMutex);
	submitBuffers();
	updateAvailableBuffers();
	if (m_FreeBuffers > 0)
	{
		// a stop before unlock() resets the buffer order, unlock() then knows the buffer from here
		m_LockedBuffer = m_Buffers[m_NextBuffer];
		m_LockedBufferDropped = false;
		return m_LockedBuffer->lock(capacity);
	}
	return nullptr;
}

/// Notify that you are done writing to the locked buffer, so it can be copied over to hardware if needed. Set size to the number of bytes actually written to the buffer. Returns true if ok.
bool CStreamSource::unlock(uint size)
{
	CAutoMutex<CMutex> autoMutex(m_BufferMutex);
	nlassert(m_LockedBuffer);
	IBuffer *buffer = m_LockedBuffer;
	m_LockedBuffer = nullptr;
	bool result = buffer->unlock(size);

	// a buffer the driver could not load is not queued, it would be refused for good; the next lock() fills it again,
	// and the stream ends like one whose buffers are refused when the driver loads none of them
	if (size > 0 && !result && !m_LockedBufferDropped)
		startRejection(hasPhysicalSource() ? getPhysicalSource()->countStreamingBuffers() : 0);
	if (size > 0 && result && !m_LockedBufferDropped)
	{
		// without a track nothing is refused, the timer only counts load errors then
		if (!hasPhysicalSource())
			m_RejectedSince = 0;
		++m_NextBuffer; m_NextBuffer %= 3;
		++m_UnsubmittedBuffers;
		m_LastSize = size;
		submitBuffers();
		updateAvailableBuffers();
	}

	return result;
}

/// Get the recommended buffer size to use with lock()/unlock()
void CStreamSource::getRecommendedBufferSize(uint &samples, uint &bytes) const
{
	IBuffer::TBufferFormat bufferFormat;
	uint8 channels;
	uint8 bitsPerSample;
	uint32 frequency;
	m_Buffers[0]->getFormat(bufferFormat, channels, bitsPerSample, frequency);

	samples = frequency / BuffersPerSecond;
	bytes = ((uint)bitsPerSample * samples * (uint)channels) / 8;
}

/// Get the recommended sleep time based on the size of the last submitted buffer and the available buffer space
uint32 CStreamSource::getRecommendedSleepTime() const
{
	CAutoMutex<CMutex> autoMutex(const_cast<CStreamSource *>(this)->m_BufferMutex);
	if (m_FreeBuffers > 0) return 0;
	uint32 sleepTime = (uint32)((1000.0f * ((float)m_LastSize) / (float)m_BytesPerSecond) * m_PitchInv);
	clamp(sleepTime, (uint32)0, (uint32)MaxSleepTime);
	return sleepTime;
}

/// Return if there are still buffers available for playback.
bool CStreamSource::hasFilledBuffersAvailable() const
{
	CStreamSource *self = const_cast<CStreamSource *>(this);
	CAutoMutex<CMutex> autoMutex(self->m_BufferMutex);
	self->submitBuffers();
	self->updateAvailableBuffers();
	// buffers the source refuses for good do not play
	return m_FreeBuffers < 3 && !rejectionExpired();
}

void CStreamSource::preAllocate(uint capacity)
{
	uint8 *b0 = m_Buffers[0]->lock(capacity);
	memset(b0, 0, capacity);
	m_Buffers[0]->unlock(capacity);
	uint8 *b1 = m_Buffers[1]->lock(capacity);
	memset(b1, 0, capacity);
	m_Buffers[1]->unlock(capacity);
	uint8 *b2 = m_Buffers[2]->lock(capacity);
	memset(b2, 0, capacity);
	m_Buffers[2]->unlock(capacity);
}

} /* namespace NLSOUND */

/* end of file */
