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

#ifndef NLSOUND_EFFECT_XAUDIO2_H
#define NLSOUND_EFFECT_XAUDIO2_H

namespace NLSOUND {
	class CSoundDriverXAudio2;

/**
 * \brief CEffectXAudio2
 * \date 2008-09-25 07:46GMT
 * \author Jan Boon (Kaetemi)
 * CEffectXAudio2
 */
class CEffectXAudio2
{
protected:
	// outside pointers
	CSoundDriverXAudio2 *_SoundDriver;

	// pointers
	IXAudio2SubmixVoice *_DryVoice;
	IXAudio2SubmixVoice *_FilterVoice;
	IUnknown *_Effect; // set by subclass
	/// The voices and effect made on a new engine until they are used, then the old ones until they are destroyed.
	IXAudio2SubmixVoice *m_PreparedDryVoice;
	IXAudio2SubmixVoice *m_PreparedFilterVoice;
	IUnknown *m_PreparedEffect;
	/// Channels of the voices, 0 for those of the listener.
	uint m_Channels;

public:
	CEffectXAudio2(CSoundDriverXAudio2 *soundDriver, uint channels);
	virtual ~CEffectXAudio2();
	virtual void release();

	/// (Internal) Make the voices of the effect on an engine, sending to the dry voice of its listener, kept aside until swapVoices().
	virtual bool prepareVoices(IXAudio2 *xaudio2, IXAudio2Voice *listenerDryVoice);
	/// (Internal) Use the prepared voices, the ones in use become the prepared ones.
	virtual void swapVoices();
	/// (Internal) Destroy the prepared voices.
	void releasePreparedVoices();

	inline IUnknown *getEffect() { return _Effect; }
	inline IXAudio2Voice *getDryVoice() { return _DryVoice; }
	inline IXAudio2Voice *getFilterVoice() { return _FilterVoice; }

}; /* class CEffectXAudio2 */

/**
 * \brief CReverbEffectXAudio2
 * \date 2008-09-17 17:27GMT
 * \author Jan Boon (Kaetemi)
 * CReverbEffectXAudio2
 */
class CReverbEffectXAudio2 : public IReverbEffect, public CEffectXAudio2
{
protected:
	// user data
	/// Parameters of the reverb (eax environment) effect.
	XAUDIO2FX_REVERB_PARAMETERS _ReverbParams;
	/// The environment and room size that were set, applied again on the voice of a new engine.
	CEnvironment m_Environment;
	float m_RoomSize;

	/// (Internal) Make a reverb in the effect chain of a voice. NULL on failure.
	static IUnknown *createReverb(IXAudio2SubmixVoice *voice);

public:
	CReverbEffectXAudio2(CSoundDriverXAudio2 *soundDriver);
	virtual ~CReverbEffectXAudio2();
	virtual void release();

	virtual bool prepareVoices(IXAudio2 *xaudio2, IXAudio2Voice *listenerDryVoice);
	virtual void swapVoices();
	
	/// Set the environment (you have full control now, have fun)
	virtual void setEnvironment(const CEnvironment &environment = CEnvironment(), float roomSize = 100.0f);

}; /* class CReverbEffectXAudio2 */

} /* namespace NLSOUND */

#endif /* #ifndef NLSOUND_EFFECT_XAUDIO2_H */

/* end of file */
