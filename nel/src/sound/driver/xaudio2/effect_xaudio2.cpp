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
#include "effect_xaudio2.h"

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

using namespace std;
using namespace NLMISC;

namespace NLSOUND {

CEffectXAudio2::CEffectXAudio2(CSoundDriverXAudio2 *soundDriver, uint channels) : _SoundDriver(soundDriver), _DryVoice(NULL), _FilterVoice(NULL), _Effect(NULL),
m_PreparedDryVoice(NULL), m_PreparedFilterVoice(NULL), m_PreparedEffect(NULL), m_Channels(channels)
{
	// not virtual here: a subclass adds its part in its own constructor
	if (!CEffectXAudio2::prepareVoices(soundDriver->getXAudio2(), soundDriver->getListener()->getDryVoice()))
		{ release(); _SoundDriver = NULL; return; }
	CEffectXAudio2::swapVoices();
}

/// (Internal) Make the voices of the effect on an engine, sending to the dry voice of its listener, kept aside until swapVoices().
bool CEffectXAudio2::prepareVoices(IXAudio2 *xaudio2, IXAudio2Voice *listenerDryVoice)
{
	HRESULT hr;

	XAUDIO2_VOICE_DETAILS voice_details;
	listenerDryVoice->GetVoiceDetails(&voice_details);

	uint channels = m_Channels ? m_Channels : voice_details.InputChannels;

	// Mix voice
	{
		if (FAILED(hr = xaudio2->CreateSubmixVoice(&m_PreparedDryVoice, channels, min(max(20000, (int)voice_details.InputSampleRate), 48000), 0, 4510, NULL, NULL)))
			{ m_PreparedDryVoice = NULL; nlwarning(NLSOUND_XAUDIO2_PREFIX "FAILED CreateSubmixVoice _DryVoice!"); return false; }
		
		XAUDIO2_VOICE_SENDS voiceSends;
		XAUDIO2_SEND_DESCRIPTOR sendDescriptor;
		voiceSends.pSends = &sendDescriptor;
		voiceSends.SendCount = 1;
		sendDescriptor.Flags = 0;
		sendDescriptor.pOutputVoice = listenerDryVoice;
		if (FAILED(hr = m_PreparedDryVoice->SetOutputVoices(&voiceSends)))
			{ releasePreparedVoices(); nlwarning(NLSOUND_XAUDIO2_PREFIX "FAILED SetOutputVoices _DryVoice!"); return false; }

		if (channels == 1)
		{
			FLOAT32 outputMatrix[32];
			for (uint32 i = 0; i < voice_details.InputChannels; ++i)
				outputMatrix[i] = 1.0f;
			m_PreparedDryVoice->SetOutputMatrix(sendDescriptor.pOutputVoice, 1, voice_details.InputChannels, outputMatrix);
		}
	}

	// Filter dummy voice
	{
		if (FAILED(hr = xaudio2->CreateSubmixVoice(&m_PreparedFilterVoice, channels, voice_details.InputSampleRate, 0, 4500, NULL, NULL)))
			{ m_PreparedFilterVoice = NULL; releasePreparedVoices(); nlwarning(NLSOUND_XAUDIO2_PREFIX "FAILED CreateSubmixVoice _FilterVoice!"); return false; }

		XAUDIO2_VOICE_SENDS voiceSends;
		XAUDIO2_SEND_DESCRIPTOR sendDescriptor;
		voiceSends.pSends = &sendDescriptor;
		voiceSends.SendCount = 1;
		sendDescriptor.Flags = 0;
		sendDescriptor.pOutputVoice = m_PreparedDryVoice;
		if (FAILED(hr = m_PreparedFilterVoice->SetOutputVoices(&voiceSends)))
			{ releasePreparedVoices(); nlwarning(NLSOUND_XAUDIO2_PREFIX "FAILED SetOutputVoices _FilterVoice!"); return false; }
	}
	return true;
}

/// (Internal) Use the prepared voices, the ones in use become the prepared ones.
void CEffectXAudio2::swapVoices()
{
	std::swap(_DryVoice, m_PreparedDryVoice);
	std::swap(_FilterVoice, m_PreparedFilterVoice);
	std::swap(_Effect, m_PreparedEffect);
}

/// (Internal) Destroy the prepared voices.
void CEffectXAudio2::releasePreparedVoices()
{
	// the filter voice sends to the dry voice, the dry voice holds a reference on the effect
	if (m_PreparedFilterVoice) { m_PreparedFilterVoice->DestroyVoice(); m_PreparedFilterVoice = NULL; }
	if (m_PreparedDryVoice) { m_PreparedDryVoice->DestroyVoice(); m_PreparedDryVoice = NULL; }
	if (m_PreparedEffect) { m_PreparedEffect->Release(); m_PreparedEffect = NULL; }
}

CEffectXAudio2::~CEffectXAudio2()
{
	CSoundDriverXAudio2 *soundDriver = _SoundDriver;
	release();
	if (soundDriver) soundDriver->removeEffect(this);
}

void CEffectXAudio2::release() // called by driver or destructor, whichever is first
{
	if (_FilterVoice) { _FilterVoice->DestroyVoice(); _FilterVoice = NULL; }
	if (_DryVoice) { _DryVoice->DestroyVoice(); _DryVoice = NULL; }
	releasePreparedVoices();
	_SoundDriver = NULL;
}

CReverbEffectXAudio2::CReverbEffectXAudio2(CSoundDriverXAudio2 *soundDriver) : CEffectXAudio2(soundDriver, 1), m_RoomSize(100.0f)
{
	// FIXME: Reverb must be within [20000, 48000] Hz and has limited input and output channel configurations...

	if (_DryVoice)
	{
		_Effect = createReverb(_DryVoice);
		if (!_Effect)
			{ release(); return; }

		setEnvironment();
	}
}

/// (Internal) Make a reverb in the effect chain of a voice. NULL on failure.
IUnknown *CReverbEffectXAudio2::createReverb(IXAudio2SubmixVoice *voice)
{
	HRESULT hr;

	// the debug variant of the reverb went with XAudio2 2.7
	IUnknown *effect = NULL;
	if (FAILED(hr = CXAudio2Dll::get()->CreateReverb(&effect)))
		{ nlwarning(NLSOUND_XAUDIO2_PREFIX "CreateAudioReverb FAILED"); return NULL; }

	XAUDIO2_VOICE_DETAILS voice_details;
	voice->GetVoiceDetails(&voice_details);
	XAUDIO2_EFFECT_DESCRIPTOR effect_descriptor;
	effect_descriptor.InitialState = TRUE;
	effect_descriptor.OutputChannels = voice_details.InputChannels; // FIXME
	effect_descriptor.pEffect = effect;
	XAUDIO2_EFFECT_CHAIN effect_chain;
	effect_chain.EffectCount = 1;
	effect_chain.pEffectDescriptors = &effect_descriptor;
	if (FAILED(hr = voice->SetEffectChain(&effect_chain)))
		{ effect->Release(); nlwarning(NLSOUND_XAUDIO2_PREFIX "SetEffectChain FAILED"); return NULL; }
	return effect;
}

/// (Internal) Make the voices and the reverb on an engine, kept aside until swapVoices().
bool CReverbEffectXAudio2::prepareVoices(IXAudio2 *xaudio2, IXAudio2Voice *listenerDryVoice)
{
	if (!CEffectXAudio2::prepareVoices(xaudio2, listenerDryVoice))
		return false;
	m_PreparedEffect = createReverb(m_PreparedDryVoice);
	if (!m_PreparedEffect)
	{
		releasePreparedVoices();
		return false;
	}
	return true;
}

/// (Internal) Use the prepared voices and reverb, with the environment that was set.
void CReverbEffectXAudio2::swapVoices()
{
	CEffectXAudio2::swapVoices();
	// the parameters are scaled to the rate of the voice, which follows the device
	setEnvironment(m_Environment, m_RoomSize);
}

CReverbEffectXAudio2::~CReverbEffectXAudio2()
{
	// not release(), the base destructor still needs the driver to unregister
	if (_Effect) { _Effect->Release(); _Effect = NULL; }
}

void CReverbEffectXAudio2::release()
{
	CEffectXAudio2::release();
	if (_Effect) { _Effect->Release(); _Effect = NULL; }
}

// To the extent possible under law, the author(s) have dedicated all
// copyright and related and neighboring rights to this software to the
// public domain worldwide.
// This software is distributed without any warranty.
/// Set the environment (you have full control now, have fun)
void CReverbEffectXAudio2::setEnvironment(const CEnvironment &environment, float roomSize)
{
	m_Environment = environment;
	m_RoomSize = roomSize;
	CEnvironment env = environment;
	env.resize(roomSize);

	// Scale parameters to voice sampling rate, see
	// https://learn.microsoft.com/en-us/windows/win32/api/xaudio2fx/ns-xaudio2fx-xaudio2fx_reverb_parameters
	float scaleRate = 1.0f;
	{
		XAUDIO2_VOICE_DETAILS voice_details;
		_DryVoice->GetVoiceDetails(&voice_details);
		scaleRate = (float)voice_details.InputSampleRate / 48000.0f;
	}
	float invScaleRate = 1.0f / scaleRate;

	// Unused params
	_ReverbParams.LowEQCutoff = 4;
	_ReverbParams.HighEQCutoff = 6;
	_ReverbParams.RearDelay = (BYTE)((float)XAUDIO2FX_REVERB_DEFAULT_REAR_DELAY * invScaleRate);
	clamp(_ReverbParams.RearDelay, (BYTE)0, (BYTE)5);
	_ReverbParams.PositionLeft = XAUDIO2FX_REVERB_DEFAULT_POSITION;
	_ReverbParams.PositionRight = XAUDIO2FX_REVERB_DEFAULT_POSITION;
	_ReverbParams.PositionMatrixLeft = XAUDIO2FX_REVERB_DEFAULT_POSITION_MATRIX;
	_ReverbParams.PositionMatrixRight = XAUDIO2FX_REVERB_DEFAULT_POSITION_MATRIX;
	_ReverbParams.RoomFilterFreq = 5000.0f * scaleRate;
	clamp(_ReverbParams.RoomFilterFreq, XAUDIO2FX_REVERB_MIN_ROOM_FILTER_FREQ, XAUDIO2FX_REVERB_MAX_ROOM_FILTER_FREQ);
	_ReverbParams.WetDryMix = 100.0f;
	// the late field stays on: before XAudio2 2.9 it could not be turned off
	_ReverbParams.DisableLateField = FALSE;

	// Directly mapped
	_ReverbParams.Density = env.Density;
	_ReverbParams.RoomFilterMain = env.RoomFilter;
	_ReverbParams.RoomFilterHF = env.RoomFilterHF;
	_ReverbParams.ReverbGain = env.LateReverb;
	_ReverbParams.ReflectionsGain = env.Reflections;

	// Room size from meters to feet
	_ReverbParams.RoomSize = env.RoomSize * 3.2808399f * invScaleRate;
	clamp(_ReverbParams.RoomSize, XAUDIO2FX_REVERB_MIN_ROOM_SIZE, XAUDIO2FX_REVERB_MAX_ROOM_SIZE);

	// Conversions, see ReverbConvertI3DL2ToNative in case of errors
	if (env.DecayHFRatio >= 1.0f)
	{
		_ReverbParams.HighEQGain = XAUDIO2FX_REVERB_DEFAULT_HIGH_EQ_GAIN;
		sint32 index = (sint32)(log10f(env.DecayHFRatio) * -4.0f) + 8;
		clamp(index, XAUDIO2FX_REVERB_MIN_LOW_EQ_GAIN, XAUDIO2FX_REVERB_MAX_LOW_EQ_GAIN);
		_ReverbParams.LowEQGain = (BYTE)index;
		_ReverbParams.DecayTime = std::max(0.1f, env.DecayTime * env.DecayHFRatio * invScaleRate);
	}
	else
	{
		_ReverbParams.LowEQGain = XAUDIO2FX_REVERB_DEFAULT_LOW_EQ_GAIN;
		sint32 index = (sint32)(log10f(env.DecayHFRatio) * 4.0f) + 8;
		clamp(index, XAUDIO2FX_REVERB_MIN_HIGH_EQ_GAIN, XAUDIO2FX_REVERB_MAX_HIGH_EQ_GAIN);
		_ReverbParams.HighEQGain = (BYTE)index;
		_ReverbParams.DecayTime = std::max(0.1f, env.DecayTime * invScaleRate);
	}

	sint32 reflections_delay = (sint32)(env.ReflectionsDelay * invScaleRate * 1000.0f);
	clamp(reflections_delay, XAUDIO2FX_REVERB_MIN_REFLECTIONS_DELAY + 1, XAUDIO2FX_REVERB_MAX_REFLECTIONS_DELAY - 1);
	_ReverbParams.ReflectionsDelay = (UINT32)reflections_delay;

	sint32 reverb_delay = (sint32)(env.LateReverbDelay * invScaleRate * 1000.0f);
	clamp(reverb_delay, XAUDIO2FX_REVERB_MIN_REVERB_DELAY + 1, XAUDIO2FX_REVERB_MAX_REVERB_DELAY - 1);
	_ReverbParams.ReverbDelay = (BYTE)reverb_delay;

	_ReverbParams.EarlyDiffusion = (BYTE)(env.Diffusion * 0.15f);
	_ReverbParams.LateDiffusion = _ReverbParams.EarlyDiffusion;

	_DryVoice->SetEffectParameters(0, &_ReverbParams, sizeof(_ReverbParams), 0);
}

} /* namespace NLSOUND */

/* end of file */
