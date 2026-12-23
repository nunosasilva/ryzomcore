// NeL - MMORPG Framework <http://dev.ryzom.com/projects/nel/>
// Copyright (C) 2010-2019  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2010  Matt RAYKOWSKI (sfb) <matt.raykowski@gmail.com>
// Copyright (C) 2012-2019  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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

#include "nel/sound/complex_source.h"
#include "nel/sound/complex_sound.h"

using namespace std;
using namespace NLMISC;

namespace NLSOUND
{

CComplexSource::CComplexSource	(CComplexSound *soundPattern, bool spawn, TSpawnEndCallback cb, void *cbUserParam, NL3D::CCluster *cluster, CGroupController *groupController)
:	CSourceCommon(soundPattern, spawn, cb, cbUserParam, cluster, groupController),
	_Source1(nullptr)
    ,
	_Source2(nullptr)
    ,
	_Source2Started(false),
	_StopScheduled(false),
	_ChildrenEnd(0),
	_Muted(false),
	_UnmutePending(false),
	_StartTime1(0),
	_LastSparseEvent(false),
	_SparseFirstWaits(false)
{
	nlassert(soundPattern->getSoundType() == CSound::SOUND_COMPLEX);
	_PatternSound = static_cast<CComplexSound*>(soundPattern);

	// read original parameters
	_Gain = soundPattern->getGain();
	_Pitch = soundPattern->getPitch();
	_Looping = soundPattern->getLooping();
	_Priority = soundPattern->getPriority();
	_TickPerSecond = soundPattern->getTicksPerSecond();
}

CComplexSource::~CComplexSource()
{
	// the one who deletes the source knows that it ends: no spawn end
	stopInt();
}


TSoundId CComplexSource::getSound()
{
	return _PatternSound;
}
/*
void CComplexSource::setPriority( TSoundPriority pr, bool redispatch)
{
}

void CComplexSource::	setLooping( bool l )
{
}
bool CComplexSource::getLooping() const
{
	return false;
}
*/

bool CComplexSource::isPlaying()
{
	return _Playing;
}

void CComplexSource::play()
{
	// chained and sparse start their children anew and would lose the ones playing; all-in-one replays its own
	if (_Playing && _PatternSound->getPatternMode() != CComplexSound::MODE_ALL_IN_ONE)
		stopInt();
	// a user var applied here can mute or unmute the source, so the gain is read after it
	CSourceCommon::play();
	if (_Gain == 0)
	{
		// a muted sound that does not loop still ends at its time, also the replay of an all-in-one whose stop was set
		// for the play before; an unmute plays it from its start instead
		CAudioMixerUser *mixer = CAudioMixerUser::instance();
		mixer->removeEvents(this);
		_UnmutePending = false;
		_StopScheduled = false;
		_Muted = true;
		if (!_Looping)
			mixer->addEvent(this, _PlayStart + _PatternSound->getPlayedDuration(_Pitch));
	}
	else if (!playStuf())
	{
		stop();
	}
}

uint32 CComplexSource::playedDuration(USource *child)
{
	return child->getSound()->getPlayedDuration(child->getPitch());
}

USource *CComplexSource::createChild(CSound *sound, TBankWait &wait)
{
	CAudioMixerUser *mixer = CAudioMixerUser::instance();
	wait = BankWaitNone;
	USource *child = mixer->createSource(sound, false, nullptr, nullptr, _Cluster, nullptr, _GroupController);
	if (child == nullptr)
	{
		// a spawned source ends in finite time: it waits only for a bank that loads
		CAudioMixerUser::TSampleState state = mixer->getCreateFailure();
		if (state == CAudioMixerUser::SampleComing)
			wait = BankWaitComing;
		else if (state == CAudioMixerUser::SampleNotComing && !_RootSpawn)
			wait = BankWaitNotComing;
		return nullptr;
	}
	static_cast<CSourceCommon *>(child)->setRootSpawn(_RootSpawn);
	child->setPriority(_Priority);
	child->setPos(_Position);
	child->setPitch(child->getSound()->getPitch() * _Pitch);
	return child;
}

bool CComplexSource::playStuf()
{
	CAudioMixerUser *mixer = CAudioMixerUser::instance();
	NLMISC::TTime now = NLMISC::CTime::getLocalTime();

	_Muted = false;
	// this play is the unmute: the pending unmute event would read as the stop of an all-in-one sound
	if (_UnmutePending)
	{
		mixer->removeEvents(this);
		_UnmutePending = false;
	}

	switch (_PatternSound->getPatternMode())
	{
	case CComplexSound::MODE_CHAINED:
		{
			_SoundSeqIndex = 0;
			_FadeFactor = 1.0f;
			const vector<uint32>	&soundSeq = _PatternSound->getSoundSeq();
			if (soundSeq.empty())
				return false;

			CSound *sound = mixer->getSoundId(_PatternSound->getSound(soundSeq[_SoundSeqIndex++]));
			TBankWait wait;
			_Source2 = createChild(sound, wait);
			if (_Source2 == nullptr)
			{
				_BankWait = wait;
				return wait != BankWaitNone;
			}

			if (_PatternSound->doFadeIn())
				_FadeLength = min(uint32(_PatternSound->getFadeLength()/_TickPerSecond), playedDuration(_Source2) /2);
			else
				_FadeLength = 0;

			_Source2->setRelativeGain(0);
			_Source2->play();
			_Source2Started = true;
			_StartTime2 = now;

			// register for fade in.
			mixer->registerUpdate(this);
		}
		return true;
	case CComplexSound::MODE_SPARSE:
		{
			// use Source1, sound sequence, delay sequence and event.
			_SoundSeqIndex = 0;
			_DelaySeqIndex = 0;
			_LastSparseEvent = false;

			const std::vector<uint32> &delaySeq = _PatternSound->getDelaySeq();

			if (!delaySeq.empty() && delaySeq[_DelaySeqIndex] != 0)
			{
				// begin with a delay
				mixer->addEvent(this, uint64(now + delaySeq[_DelaySeqIndex++]/_TickPerSecond));
				return true;
			}

			if (!delaySeq.empty())
				_DelaySeqIndex = 1;
			if (_PatternSound->getSoundSeq().empty())
				return false;
			playSparseChild(true);
		}
		return true;
	case CComplexSound::MODE_ALL_IN_ONE:
		{
			_ChildrenEnd = now;
			// children still waiting for their bank are created by the retry, not a second time here
			if (_AllSources.empty() && _MissingSounds.empty())
			{
				// create the sources
				const std::vector<NLMISC::TStringId> &sounds = _PatternSound->getSounds();
				std::vector<NLMISC::TStringId>::const_iterator first(sounds.begin()), last(sounds.end());
				for (; first != last; ++first)
					playAllInOneChild(*first);
			}
			else
			{
				// just replay the existing source. The stop set for the play before would end this one at its time.
				if (_StopScheduled)
				{
					mixer->removeEvents(this);
					_StopScheduled = false;
				}
				std::vector<USource	*>::iterator first(_AllSources.begin()), last(_AllSources.end());

				for (; first != last; ++first)
				{
					(*first)->setRelativeGain(_Gain*_Gain*_Gain);
					(*first)->setPos(_Position);
					(*first)->setPitch((*first)->getSound()->getPitch() * _Pitch);
					(*first)->play();
					_ChildrenEnd = max(_ChildrenEnd, now + playedDuration(*first));
				}
			}

			updateAllInOneWait();
			scheduleAllInOneStop();
			return !_AllSources.empty() || !_MissingSounds.empty();
		}
	default:
		nldebug("Unknow pattern mode. Can't play.");
	}
	return false;
}

void CComplexSource::chainNext(CSound *sound2)
{
	CAudioMixerUser *mixer = CAudioMixerUser::instance();
	NLMISC::TTime now = NLMISC::CTime::getLocalTime();
	uint32 duration1 = playedDuration(_Source1);

	if (sound2 != nullptr)
	{
		//nldebug("CS : Chaining to sound %s", CStringMapper::unmap(sound2->getName()).c_str());
		TBankWait wait;
		_Source2 = createChild(sound2, wait);
		if (_Source2)
		{
			_Source2Started = false;
			// determine the XFade length (if next sound is too short), from the variant a context child resolved to.
			_FadeLength = minof<uint32>(uint32(_PatternSound->getFadeLength()/_TickPerSecond), playedDuration(_Source2) / 2, duration1 / 2);
			// there is a next sound, add event for xfade; a bank that arrived late starts it at once.
			mixer->addEvent(this, max(now, NLMISC::TTime(_StartTime1 + duration1 - _FadeLength)));
			return;
		}
		if (wait != BankWaitNone)
		{
			// the current sound plays on, the next one is created when its bank arrives
			_BankWait = wait;
			return;
		}
	}

	// no sound after, just set an event at end of current sound to stop the complex sound.
	nldebug("Setting last event for sound %s in %u millisec.", CStringMapper::unmap(_Source1->getSound()->getName()).c_str(), duration1);
	_FadeLength = min(uint32(_PatternSound->getFadeLength()/_TickPerSecond), duration1 / 2);
	if (_PatternSound->doFadeOut())
	{
		// set the event to begin fade out.
		mixer->addEvent(this, max(now, NLMISC::TTime(_StartTime1 + duration1 - _FadeLength)));
	}
	else
	{
		// set the event at end of sound.
		mixer->addEvent(this, max(now, NLMISC::TTime(_StartTime1 + duration1)));
	}
}

void CComplexSource::playSparseChild(bool firstChild)
{
	CAudioMixerUser *mixer = CAudioMixerUser::instance();
	NLMISC::TTime now = NLMISC::CTime::getLocalTime();
	const std::vector<uint32> &delaySeq = _PatternSound->getDelaySeq();
	const vector<uint32>	&soundSeq = _PatternSound->getSoundSeq();

	// wrap around sound sequence until there are delays...
	if (_SoundSeqIndex >= soundSeq.size())
		_SoundSeqIndex = 0;

	CSound *sound = mixer->getSoundId(_PatternSound->getSound(soundSeq[_SoundSeqIndex++]));
	TBankWait wait;
	_Source1 = createChild(sound, wait);
	// a child that can never play is skipped, as if it had played with duration 0
	uint32 duration = 0;
	if (_Source1 != nullptr)
	{
		_Source1->setRelativeGain(_Gain*_Gain*_Gain);
		_Source1->play();
		_StartTime1 = now;
		duration = playedDuration(_Source1);
	}
	else if (wait != BankWaitNone)
	{
		// the retry plays this child when its bank arrives
		_BankWait = wait;
		_SparseFirstWaits = firstChild;
		return;
	}

	// register event for next sound.
	if (!delaySeq.empty() && _DelaySeqIndex < delaySeq.size())
	{
		// event for next sound.
		mixer->addEvent(this, uint64(now + duration + delaySeq[_DelaySeqIndex++]/_TickPerSecond));
		_LastSparseEvent = _DelaySeqIndex >= delaySeq.size() && !_Looping;
	}
	else
	{
		// event for stop; a first child without a delay after it ends a looping sound too, as it always did
		_LastSparseEvent = firstChild || !_Looping;
		mixer->addEvent(this, now + duration);
	}
}

void CComplexSource::playAllInOneChild(const NLMISC::TStringId &name)
{
	TBankWait wait;
	USource *source = createChild(CAudioMixerUser::instance()->getSoundId(name), wait);
	if (source != nullptr)
	{
		source->setRelativeGain(_Gain*_Gain*_Gain);
		source->play();
		_AllSources.push_back(source);
		_ChildrenEnd = max(_ChildrenEnd, NLMISC::CTime::getLocalTime() + playedDuration(source));
	}
	else if (wait != BankWaitNone)
	{
		_MissingSounds.push_back(std::make_pair(name, wait));
	}
}

void CComplexSource::updateAllInOneWait()
{
	_BankWait = BankWaitNone;
	for (uint i = 0; i < _MissingSounds.size(); ++i)
		_BankWait = max(_BankWait, _MissingSounds[i].second);
	// a waiting composite child makes its parent wait
	for (uint i = 0; i < _AllSources.size(); ++i)
	{
		CSourceCommon *child = static_cast<CSourceCommon *>(_AllSources[i]);
		if (child->isPlaying())
			_BankWait = max(_BankWait, child->getBankWait());
	}
}

void CComplexSource::scheduleAllInOneStop()
{
	// A child whose bank loads holds the stop, which is set once; children created late by the retries end late, so
	// the stop is due when the last child started ends.
	if (_Looping || _StopScheduled || _BankWait == BankWaitComing)
		return;
	_StopScheduled = true;
	NLMISC::TTime stopTime = max(_ChildrenEnd, NLMISC::TTime(_PlayStart + _PatternSound->getPlayedDuration(_Pitch)));
	CAudioMixerUser::instance()->addEvent(this, stopTime);
}

void CComplexSource::retryWaiting()
{
	_BankWait = BankWaitNone;
	switch (_PatternSound->getPatternMode())
	{
	case CComplexSound::MODE_CHAINED:
		if (_Source1 == nullptr)
		{
			// the first sound failed
			if (!playStuf())
				stop();
		}
		else
		{
			// a later sound failed: _SoundSeqIndex is past it, the looping wrap included
			const vector<uint32>	&soundSeq = _PatternSound->getSoundSeq();
			chainNext(CAudioMixerUser::instance()->getSoundId(_PatternSound->getSound(soundSeq[_SoundSeqIndex - 1])));
		}
		break;
	case CComplexSound::MODE_SPARSE:
		// the same child again, without the first delay
		--_SoundSeqIndex;
		playSparseChild(_SparseFirstWaits);
		break;
	case CComplexSound::MODE_ALL_IN_ONE:
		{
			std::vector<std::pair<NLMISC::TStringId, TBankWait> > missing;
			missing.swap(_MissingSounds);
			for (uint i = 0; i < missing.size(); ++i)
				playAllInOneChild(missing[i].first);
			updateAllInOneWait();
			scheduleAllInOneStop();
			// nothing plays or waits any more
			if (_AllSources.empty() && _MissingSounds.empty())
				stop();
		}
		break;
	default:
		break;
	}
}

void CComplexSource::stop()
{
	if (!stopInt())
		return;
	endSpawn();
}

bool CComplexSource::stopInt()
{
	CAudioMixerUser *mixer = CAudioMixerUser::instance();
	if (_Source1)
	{
//		_Source1->stop();
//		mixer->removeSource(_Source1);
		delete _Source1;

		_Source1 = nullptr;
	}
	if (_Source2)
	{
//		_Source2->stop();
//		mixer->removeSource(_Source2);
		delete _Source2;

		_Source2 = nullptr;
	}
	_Source2Started = false;

	std::vector<USource	*>::iterator first(_AllSources.begin()), last(_AllSources.end());
	for (; first != last; ++first)
	{
		if ((*first)->isPlaying())
			(*first)->stop();
		delete *first;
	}
	_AllSources.clear();
	_MissingSounds.clear();
	_StopScheduled = false;
	_Muted = false;
	_UnmutePending = false;

	mixer->unregisterUpdate(this);
	mixer->removeEvents(this);

	if (!_Playing)
		return false;
	CSourceCommon::stop();
	return true;
}

/*void CComplexSource::unregisterSpawnCallBack()
{
}
*/
void CComplexSource::setPos( const NLMISC::CVector& pos )
{
	CSourceCommon::setPos(pos);

	if (_Source1 != nullptr)
		_Source1->setPos(pos);
	if (_Source2 != nullptr)
		_Source2->setPos(pos);

	std::vector<USource	*>::iterator first(_AllSources.begin()), last(_AllSources.end());
	for (; first != last; ++first)
	{
		(*first)->setPos(pos);
	}
}

void CComplexSource::setVelocity( const NLMISC::CVector& vel )
{
	CSourceCommon::setVelocity(vel);

	if (_Source1 != nullptr)
		_Source1->setVelocity(vel);
	if (_Source2 != nullptr)
		_Source2->setVelocity(vel);

	std::vector<USource	*>::iterator first(_AllSources.begin()), last(_AllSources.end());
	for (; first != last; ++first)
	{
		(*first)->setVelocity(vel);
	}
}
/*void CComplexSource::getVelocity( NLMISC::CVector& vel ) const
{
}
*/
void CComplexSource::setDirection( const NLMISC::CVector& dir )
{
	CSourceCommon::setDirection(dir);

	if (_Source1 != nullptr)
		_Source1->setDirection(dir);
	if (_Source2 != nullptr)
		_Source2->setDirection(dir);

	std::vector<USource	*>::iterator first(_AllSources.begin()), last(_AllSources.end());
	for (; first != last; ++first)
	{
		(*first)->setDirection(dir);
	}
}
/*
void CComplexSource::getDirection( NLMISC::CVector& dir ) const
{
}
*/
void CComplexSource::setGain( float gain )
{
	CSourceCommon::setGain(gain);
	updateGain();
}

void CComplexSource::setRelativeGain( float gain )
{
	CSourceCommon::setRelativeGain(gain);
	updateGain();
}

void CComplexSource::updateGain()
{
	// children keep their sheet gain and get the source's gain as relative gain
	float gain = _Gain*_Gain*_Gain;

	// update the gain of the played source.
	if (_PatternSound->getPatternMode() == CComplexSound::MODE_CHAINED)
	{
		// set sub source volume with fade value.
		if (_Source1 != nullptr)
			_Source1->setRelativeGain((1.0f - _FadeFactor) * gain);
		if (_Source2 != nullptr)
			_Source2->setRelativeGain(_FadeFactor * gain);

	}
	else
	{
		if (_Source1 != nullptr)
			_Source1->setRelativeGain(gain);
		if (_Source2 != nullptr)
			_Source2->setRelativeGain(gain);
	}

	std::vector<USource	*>::iterator first(_AllSources.begin()), last(_AllSources.end());
	for (; first != last; ++first)
	{
		(*first)->setRelativeGain(gain);
	}

	// Called inside the mixer's walk of a user var's sources and inside play(), where a stop would break the walk or be
	// undone: the children start from an event.
	if (_Muted && _Playing && !_UnmutePending)
	{
		_UnmutePending = true;
		CAudioMixerUser::instance()->addEvent(this, NLMISC::CTime::getLocalTime());
	}
}

/*
void CComplexSource::setPitch( float pitch )
{
}
float CComplexSource::getPitch() const
{
	return 0;
}
*/
/*
void CComplexSource::setSourceRelativeMode( bool mode )
{
}
bool CComplexSource::getSourceRelativeMode() const
{
	return false;
}
*/

uint32 CComplexSource::getTime()
{
	// evaluate the elapsed time.
	if (!_Playing || _PlayStart == 0)	// not started ?
		return 0;

	TTime now = NLMISC::CTime::getLocalTime();

	TTime delta = now - _PlayStart;

	return uint32(delta);
}


/// Mixer update implementation.
void CComplexSource::onUpdate()
{
	// do the cross fade :
	//	- lower sound1, louder sound2,
	//	- when max reach, stop the update, swap the sound, delete sound1 and set event for next fade.

	// can only occur for chained mode.
	nlassert(_PatternSound->getPatternMode() == CComplexSound::MODE_CHAINED);

	CAudioMixerUser *mixer = CAudioMixerUser::instance();

	// compute xfade factor.
	TTime now = NLMISC::CTime::getLocalTime();
	if (_FadeLength > 0)
	{
		_FadeFactor = float((double(now) - double(_StartTime2)) / double(_FadeLength)) ;
//		_FadeFactor = (_FadeFactor*_FadeFactor);
	}
	else
		_FadeFactor = 1.0f;

	float gain = _Gain*_Gain*_Gain;
//	nldebug("Fade factor = %f", _FadeFactor);
	if (_FadeFactor >= 1.0)
	{
		_FadeFactor = 1.0f;
		// remove from the update list
		mixer->unregisterUpdate(this);
		// fade end !
		if (_Source1)
		{
//			_Source1->stop();
//			mixer->removeSource(_Source1);
			delete _Source1;
			_Source1 = nullptr;
		}
		if (_Source2)
		{
			// set max volume
			_Source2->setRelativeGain(gain);
			// 'swap' the source
			_Source1 = _Source2;
			_FadeFactor = 0.0f;
			_StartTime1 = _StartTime2;
			_Source2 = nullptr;
			_Source2Started = false;
			// if there is a next sound available, program an event for the next xfade.
			CSound	*sound2 = nullptr;
//			_SoundSeqIndex++;
			const vector<uint32>	&soundSeq = _PatternSound->getSoundSeq();
			if (_SoundSeqIndex < soundSeq.size())
			{
				sound2 = mixer->getSoundId(_PatternSound->getSound(soundSeq[_SoundSeqIndex++]));
			}
			else if (_Looping)
			{
				// restart the sound sequence
				_SoundSeqIndex = 0;
				sound2 = mixer->getSoundId(_PatternSound->getSound(soundSeq[_SoundSeqIndex++]));
			}

			chainNext(sound2);
		}
		else if (_PatternSound->doFadeOut())
		{
			// the fade out of the last sound ended
			stop();
		}
	}
	else
	{
//		nldebug("XFade : %4.3f <=> %4.3f (Fade Len = %6.3f", (1.0f-_FadeFactor)*_Gain, _FadeFactor*_Gain, _FadeLength/1000.0f);

		// do the xfade
		if (_Source1)
		{
			// lower the sound 1.
			_Source1->setRelativeGain((1.0f - _FadeFactor) * gain);

		}
		if (_Source2)
		{
			// lower the sound 1.
//			_Source2->setRelativeGain(float(sqrt(_FadeFactor)) * _Gain);
			_Source2->setRelativeGain(_FadeFactor * gain);
		}
	}
}
/// Mixer event implementation.
void CComplexSource::onEvent()
{
	CAudioMixerUser *mixer = CAudioMixerUser::instance();
	NLMISC::TTime now = NLMISC::CTime::getLocalTime();

	if (_Muted)
	{
		// the end of a muted sound
		if (!_UnmutePending)
		{
			stop();
			return;
		}
		_UnmutePending = false;
		// the end set while muted does not hold for the play the unmute starts
		mixer->removeEvents(this);
		if (_Gain > 0)
		{
			if (!playStuf())
				stop();
		}
		else if (!_Looping)
		{
			mixer->addEvent(this, _PlayStart + _PatternSound->getPlayedDuration(_Pitch));
		}
		return;
	}

	switch (_PatternSound->getPatternMode())
	{
	case CComplexSound::MODE_CHAINED:
		{
			// either it's time to begin a new xfade, or to end this sound.
			if (_Source2 != nullptr)
			{
				// start new cross fade.?
				_StartTime2 = now;
				// mute the source2
				_Source2->setRelativeGain(0);
				_Source2->setPitch(_Source2->getSound()->getPitch() * _Pitch);
				_Source2->setPos(_Position);
				// start the source 2
				_Source2->play();
				_Source2Started = true;
				// register for update.
				mixer->registerUpdate(this);
			}
			else
			{
				if (_PatternSound->doFadeOut())
				{
					// set in update list for fade out.
					_StartTime2 = now;
					mixer->registerUpdate(this);
				}
				else
				{
					// end the sound.
					stop();
				}
			}
		}
		break;
	case CComplexSound::MODE_SPARSE:
		{
			if (_Source1 != nullptr)
			{
//				_Source1->stop();
//				mixer->removeSource(_Source1);
				delete _Source1;
				_Source1 = nullptr;
			}

			const std::vector<uint32> &delaySeq = _PatternSound->getDelaySeq();
			const vector<uint32>	&soundSeq = _PatternSound->getSoundSeq();

			if (_Looping && _DelaySeqIndex >= delaySeq.size())
			{
				_DelaySeqIndex = 1;
/*				if (!delaySeq.empty() && delaySeq[0] == 0)
					_DelaySeqIndex = 1;
				else
					_DelaySeqIndex = 0;
*/			}

			if (!soundSeq.empty() && !_LastSparseEvent)
			{
				playSparseChild(false);
			}
			else
			{
				// this is the event for stop !
				stop();
			}
		}
		break;
	case CComplexSound::MODE_ALL_IN_ONE:
		// just call the stop method.
		stop();
		break;
	default:
		nlassert(false);
	}
}


void CComplexSource::checkup()
{
	if (_Muted)
		return;

	// a looping child is restarted only while its sample is loaded, and a chained next sound only once its fade began
	if (_Source1 != nullptr && _Source1->getSound()->getLooping() && !_Source1->isPlaying() && isChildLoaded(_Source1))
		_Source1->play();
	if (_Source2 != nullptr && _Source2Started && _Source2->getSound()->getLooping() && !_Source2->isPlaying() && isChildLoaded(_Source2))
		_Source2->play();

	std::vector<USource	*>::iterator first(_AllSources.begin()), last(_AllSources.end());
	for (; first != last; ++first)
	{
		USource *source = *first;
		if (source == nullptr)
			continue;
		if (source->getSound()->getLooping() && !source->isPlaying() && isChildLoaded(source))
			source->play();
		if (source->getSound()->getSoundType() != CSound::SOUND_SIMPLE)
			static_cast<CSourceCommon*>(source)->checkup();
	}
}

void CComplexSource::setCluster(NL3D::CCluster *cluster)
{
	CSourceCommon::setCluster(cluster);
	if (_Source1 != nullptr)
		static_cast<CSourceCommon *>(_Source1)->setCluster(cluster);
	if (_Source2 != nullptr)
		static_cast<CSourceCommon *>(_Source2)->setCluster(cluster);
	std::vector<USource	*>::iterator first(_AllSources.begin()), last(_AllSources.end());
	for (; first != last; ++first)
	{
		if (*first != nullptr)
			static_cast<CSourceCommon *>(*first)->setCluster(cluster);
	}
}



} // NLSOUND
