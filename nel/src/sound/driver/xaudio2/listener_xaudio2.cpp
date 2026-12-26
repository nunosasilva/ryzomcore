// NeL - MMORPG Framework <http://dev.ryzom.com/projects/nel/>
// Copyright (C) 2008  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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

#include "stdxaudio2.h"

// Project includes
#include "sound_driver_xaudio2.h"
#include "listener_xaudio2.h"

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

using namespace std;
using namespace NLMISC;

namespace NLSOUND {

CListenerXAudio2::CListenerXAudio2(CSoundDriverXAudio2 *soundDriver)
: _DryVoice(NULL), _FilterVoice(NULL), m_PreparedDryVoice(NULL), m_PreparedFilterVoice(NULL), _ListenerOk(false), _SoundDriver(soundDriver),
_DopplerScaler(1.0f), _Pos(0.0f, 0.0f, 0.0f), _RolloffScaler(1.0f)
{
	nlwarning(NLSOUND_XAUDIO2_PREFIX "Initializing CListenerXAudio2");

	memset(&_Listener, 0, sizeof(_Listener));

	_Listener.OrientFront.x = 0.0f;
	_Listener.OrientFront.y = 0.0f;
	_Listener.OrientFront.z = 1.0f;
	_Listener.OrientTop.x = 0.0f;
	_Listener.OrientTop.y = 1.0f;
	_Listener.OrientTop.z = 0.0f;
	_Listener.Position.x = 0.0f;
	_Listener.Position.y = 0.0f;
	_Listener.Position.z = 0.0f;
	_Listener.Velocity.x = 0.0f;
	_Listener.Velocity.y = 0.0f;
	_Listener.Velocity.z = 0.0f;

	if (!prepareVoices(soundDriver->getXAudio2(), soundDriver->getMasteringVoice()))
		{ release(); _SoundDriver = NULL; throw ESoundDriver(NLSOUND_XAUDIO2_PREFIX "FAILED CreateSubmixVoice!"); return; }
	swapVoices();
	
	_ListenerOk = true;
}

CListenerXAudio2::~CListenerXAudio2()
{
	nlwarning(NLSOUND_XAUDIO2_PREFIX "Destroying CListenerXAudio2");
	CSoundDriverXAudio2 *soundDriver = _SoundDriver;
	release();
	if (soundDriver) soundDriver->removeListener(this);
}

#define NLSOUND_XAUDIO2_RELEASE_EX(pointer, command) if (_ListenerOk) nlassert(pointer); \
	if (pointer) { command; pointer = NULL; }

void CListenerXAudio2::release()
{
	NLSOUND_XAUDIO2_RELEASE_EX(_FilterVoice, _FilterVoice->DestroyVoice())
	NLSOUND_XAUDIO2_RELEASE_EX(_DryVoice, _DryVoice->DestroyVoice())
	releasePreparedVoices();
	_SoundDriver = NULL;
	_ListenerOk = false;
}

/// (Internal) Make the voices of the listener on an engine, kept aside until swapVoices().
bool CListenerXAudio2::prepareVoices(IXAudio2 *xaudio2, IXAudio2MasteringVoice *masteringVoice)
{
	HRESULT hr;
	XAUDIO2_VOICE_DETAILS voice_details;
	masteringVoice->GetVoiceDetails(&voice_details);

	if (FAILED(hr = xaudio2->CreateSubmixVoice(&m_PreparedDryVoice, voice_details.InputChannels, voice_details.InputSampleRate, 0, 9010, NULL, NULL)))
	{
		nlwarning(NLSOUND_XAUDIO2_PREFIX "FAILED CreateSubmixVoice _DryVoice (0x%08x)", (uint32)hr);
		m_PreparedDryVoice = NULL;
		return false;
	}

	if (FAILED(hr = xaudio2->CreateSubmixVoice(&m_PreparedFilterVoice, voice_details.InputChannels, voice_details.InputSampleRate, 0, 9000, NULL, NULL)))
	{
		nlwarning(NLSOUND_XAUDIO2_PREFIX "FAILED CreateSubmixVoice _FilterVoice (0x%08x)", (uint32)hr);
		m_PreparedFilterVoice = NULL;
		releasePreparedVoices();
		return false;
	}

	XAUDIO2_VOICE_SENDS voiceSends;
	XAUDIO2_SEND_DESCRIPTOR sendDescriptor;
	voiceSends.pSends = &sendDescriptor;
	voiceSends.SendCount = 1;
	sendDescriptor.Flags = 0;
	sendDescriptor.pOutputVoice = m_PreparedDryVoice;
	if (FAILED(hr = m_PreparedFilterVoice->SetOutputVoices(&voiceSends)))
	{
		nlwarning(NLSOUND_XAUDIO2_PREFIX "FAILED SetOutputVoices _FilterVoice (0x%08x)", (uint32)hr);
		releasePreparedVoices();
		return false;
	}
	return true;
}

/// (Internal) Use the prepared voices, the ones in use become the prepared ones.
void CListenerXAudio2::swapVoices()
{
	// the gain is the volume of the dry voice, which a voice of a dead engine still tells
	float gain = 1.0f;
	if (_DryVoice) _DryVoice->GetVolume(&gain);
	std::swap(_DryVoice, m_PreparedDryVoice);
	std::swap(_FilterVoice, m_PreparedFilterVoice);
	_DryVoice->SetVolume(gain);
}

/// (Internal) Destroy the prepared voices.
void CListenerXAudio2::releasePreparedVoices()
{
	// the filter voice sends to the dry voice
	if (m_PreparedFilterVoice) { m_PreparedFilterVoice->DestroyVoice(); m_PreparedFilterVoice = NULL; }
	if (m_PreparedDryVoice) { m_PreparedDryVoice->DestroyVoice(); m_PreparedDryVoice = NULL; }
}

/// \name Listener properties
//@{
/// Set the position vector (default: (0,0,0)) (3D mode only)
void CListenerXAudio2::setPos(const NLMISC::CVector& pos)
{
	_Pos = pos;
	NLSOUND_XAUDIO2_X3DAUDIO_VECTOR_FROM_VECTOR(_Listener.Position, pos);
}

/** Get the position vector.
 * See setPos() for details.
 */
const NLMISC::CVector &CListenerXAudio2::getPos() const
{
	return _Pos;
}

/// Set the velocity vector (3D mode only, ignored in stereo mode) (default: (0,0,0))
void CListenerXAudio2::setVelocity(const NLMISC::CVector& vel)
{
	NLSOUND_XAUDIO2_X3DAUDIO_VECTOR_FROM_VECTOR(_Listener.Velocity, vel);
}

/// Get the velocity vector
void CListenerXAudio2::getVelocity(NLMISC::CVector& vel) const
{
	NLSOUND_XAUDIO2_VECTOR_FROM_X3DAUDIO_VECTOR(vel, _Listener.Velocity);
}

/// Set the orientation vectors (3D mode only, ignored in stereo mode) (default: (0,1,0), (0,0,-1))
void CListenerXAudio2::setOrientation(const NLMISC::CVector& front, const NLMISC::CVector& up)
{
	// nldebug("--- orientation --- %s --- %s ---", front.toString().c_str(), up.toString().c_str());

	NLSOUND_XAUDIO2_X3DAUDIO_VECTOR_FROM_VECTOR(_Listener.OrientFront, front);
	NLSOUND_XAUDIO2_X3DAUDIO_VECTOR_FROM_VECTOR(_Listener.OrientTop, up);
}

/// Get the orientation vectors
void CListenerXAudio2::getOrientation(NLMISC::CVector& front, NLMISC::CVector& up) const
{
	NLSOUND_XAUDIO2_VECTOR_FROM_X3DAUDIO_VECTOR(front, _Listener.OrientFront);
	NLSOUND_XAUDIO2_VECTOR_FROM_X3DAUDIO_VECTOR(up, _Listener.OrientTop);
}

/** Set the gain (volume value inside [0 , 1]). (default: 1)
 * 0.0 -> silence
 * 0.5 -> -6dB
 * 1.0 -> no attenuation
 * values > 1 (amplification) not supported by most drivers
 */
void CListenerXAudio2::setGain(float gain)
{
	_DryVoice->SetVolume(gain);
}

/// Get the gain
float CListenerXAudio2::getGain() const
{
	float gain;
	_DryVoice->GetVolume(&gain);
	return gain;
}

//@}

/// \name Global properties
//@{
/// Set the doppler factor (default: 1) to exaggerate or not the doppler effect
void CListenerXAudio2::setDopplerFactor(float f)
{
	// nlinfo(NLSOUND_XAUDIO2_PREFIX "setDopplerFactor %f", f);
	_DopplerScaler = f;
}

/// Set the rolloff factor (default: 1) to scale the distance attenuation effect
void CListenerXAudio2::setRolloffFactor(float f)
{
	nlassert(!_SoundDriver->getOption(ISoundDriver::OptionManualRolloff));

	// nlinfo(NLSOUND_XAUDIO2_PREFIX "setRolloffFactor %f", f);
	_RolloffScaler = f;
}

//@}

} /* namespace NLSOUND */

/* end of file */
