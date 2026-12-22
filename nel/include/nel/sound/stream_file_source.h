/**
 * \file stream_file_source.h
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

#ifndef NLSOUND_STREAM_FILE_SOURCE_H
#define NLSOUND_STREAM_FILE_SOURCE_H
#include <nel/misc/types_nl.h>

// STL includes

// NeL includes
#include <nel/misc/time_nl.h>

// Project includes
#include <nel/sound/stream_source.h>
#include <nel/sound/stream_file_sound.h>

namespace NLSOUND {
	class IAudioDecoder;

/**
 * \brief CStreamFileSource
 * \date 2012-04-11 09:57GMT
 * \author Jan Boon (Kaetemi)
 * CStreamFileSource
 */
class CStreamFileSource : public CStreamSource
{
public:
	CStreamFileSource(CStreamFileSound *streamFileSound = nullptr, bool spawn = false, TSpawnEndCallback cb = nullptr, void *cbUserParam = nullptr, NL3D::CCluster *cluster = nullptr, CGroupController *groupController = nullptr);
	virtual ~CStreamFileSource() NL_OVERRIDE;

	/// Return the source type
	TSOURCE_TYPE					getType() const NL_OVERRIDE								{ return SOURCE_STREAM_FILE; }

	/// \name Playback control
	//@{
	/// Play
	virtual void					play() NL_OVERRIDE;
	/// Stop playing
	virtual void					stop() NL_OVERRIDE;
	/// Get playing state. Return false even if the source has stopped on its own.
	virtual bool					isPlaying() NL_OVERRIDE;
	/// Set looping on/off, also for the current play
	virtual void					setLooping(bool l) NL_OVERRIDE;
	/// Pause (following legacy music channel implementation)
	void pause();
	/// Resume (following legacy music channel implementation)
	void resume();
	/// check if song ended (following legacy music channel implementation)
	bool isEnded();
	/// check if still loading (following legacy music channel implementation)
	bool isLoadingAsync();
	//@}

	/// The next play() starts at this position of the file, in milliseconds
	void setStartPosition(uint32 position) { m_StartPosition = position; }
	/// Milliseconds of the file played so far, behind by at most one block
	uint32 getPosition() const;
	/// The last play reached the driver: a file that fails or gives no data never does
	bool hasPlayed() const { return m_Played; }

	/// Move the decoded blocks to the driver and follow the play state. Called by the mixer on each update.
	/// Return false when the source deleted itself.
	bool updateStream();

private:
	class CDecoding;
	/// The decoding of the current play ends; its thread goes to the mixer, which deletes it once it has ended
	void retireDecoding();
	/// The play ends on its own: the decoder ended or failed, or the driver takes no more buffers.
	/// Return false when the source deleted itself.
	bool endPlay();

private:
	CStreamFileSource(const CStreamFileSource &);
	CStreamFileSource &operator=(const CStreamFileSource &);

private:
	inline CStreamFileSound *getStreamFileSound() { return static_cast<CStreamFileSound *>(m_StreamSound); }

	/// The decoding of the current play, NULL when nothing plays
	CDecoding *m_Decoding;
	/// The play waits for its first block before it asks for a track
	bool m_Starting;
	/// When the play started: a synchronous play gives up when no data came in time
	NLMISC::TTime m_PlayTime;
	/// The driver buffers have the format of the current decoding
	bool m_FormatApplied;
	bool m_Paused;
	bool m_Played;
	uint32 m_StartPosition;
	/// Start position of the current play
	uint32 m_PlayStartPosition;

}; /* class CStreamFileSource */

} /* namespace NLSOUND */

#endif /* #ifndef NLSOUND_STREAM_FILE_SOURCE_H */

/* end of file */
