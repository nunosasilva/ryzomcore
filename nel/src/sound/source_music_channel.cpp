/**
 * \file source_music_channel.cpp
 * \brief CSourceMusicChannel
 * \date 2012-04-11 16:08GMT
 * \author Jan Boon (Kaetemi)
 * CSourceMusicChannel
 */

// NeL - MMORPG Framework <https://wiki.ryzom.dev/>
// Copyright (C) 2012  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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
#include <nel/sound/source_music_channel.h>

// STL includes

// NeL includes
// #include <nel/misc/debug.h>
#include <nel/sound/stream_file_source.h>

// Project includes

using namespace std;
// using namespace NLMISC;

namespace NLSOUND {

CSourceMusicChannel::CSourceMusicChannel() : m_Source(nullptr)
    , m_Gain(1.0f), m_StartPosition(0), m_Played(false)
{
	
}

CSourceMusicChannel::~CSourceMusicChannel()
{
	nlassert(!m_Source);
	delete m_Source;
	m_Source = nullptr;
}

bool CSourceMusicChannel::play(const std::string &filepath, bool async, bool loop)
{
	// delete previous source if any, its decoder thread ends on its own
	// cleared before the new one, whose buffers can throw
	delete m_Source;
	m_Source = nullptr;

	m_Sound.setMusicFilePath(filepath, async, loop);

	m_Source = new CStreamFileSource(&m_Sound, false, nullptr, nullptr, nullptr, nullptr);
	m_Source->setMusic(true);
	m_Source->setSourceRelativeMode(true);
	m_Source->setPos(NLMISC::CVector::Null);
	m_Source->setRelativeGain(m_Gain);
	m_Source->setStartPosition(m_StartPosition);
	m_StartPosition = 0;

	m_Source->play();

	return m_Source->isPlaying();
}

void CSourceMusicChannel::stop()
{
	// the decoder and its track buffers are freed now, not at the next song: a fader polls no stopped channel
	if (m_Source)
	{
		m_Played = m_Source->hasPlayed();
		delete m_Source;
		m_Source = nullptr;
	}
}

void CSourceMusicChannel::reset()
{
	// forces the source to be deleted, happens when audio mixer is reset
	delete m_Source;
	m_Source = nullptr;
}

void CSourceMusicChannel::pause()
{
	if (m_Source)
		m_Source->pause();
}

void CSourceMusicChannel::resume()
{
	if (m_Source)
		m_Source->resume();
}

bool CSourceMusicChannel::isEnded()
{
	if (m_Source)
	{
		if (m_Source->isEnded())
		{
			m_Played = m_Source->hasPlayed();
			delete m_Source;
			m_Source = nullptr;
			return true;
		}
		return false;
	}
	return true;
}

bool CSourceMusicChannel::isLoadingAsync()
{
	if (m_Source)
		return m_Source->isLoadingAsync();
	return false;
}

void CSourceMusicChannel::setStartPosition(uint32 position)
{
	m_StartPosition = position;
}

bool CSourceMusicChannel::hasPlayed()
{
	if (m_Source)
		return m_Source->hasPlayed();
	return m_Played;
}

uint32 CSourceMusicChannel::getPosition()
{
	if (m_Source)
		return m_Source->getPosition();
	return 0;
}

void CSourceMusicChannel::setVolume(float gain)
{
	m_Gain = gain;
	if (m_Source)
		m_Source->setRelativeGain(gain);
}

} /* namespace NLSOUND */

/* end of file */
