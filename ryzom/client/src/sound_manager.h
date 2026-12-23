// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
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



#ifndef NL_SOUND_MANAGER_H
#define NL_SOUND_MANAGER_H

//////////////
// INCLUDES //
//////////////
// misc
#include "nel/misc/types_nl.h"
#include "nel/misc/vector.h"
#include "nel/misc/config_file.h"
#include "nel/misc/fast_id_map.h"
// game_share
#include "nel/misc/entity_id.h"
// sound
#include "nel/sound/u_audio_mixer.h"
#include "nel/sound/u_listener.h"

extern class CSoundManager *SoundMngr;

///////////
// USING //
///////////
using std::string;
using NLSOUND::USource;

namespace NLMISC
{
	class IProgressCallback;
}

/**
 * class managing all the sounds for the client
 * \author David Fleury
 * \author Nevrax France
 * \date 2001
 */
class CSoundManager
{
private:
	/// Load the positioned sounds
	//void loadPositionedSounds();

public:

	// Loading music XFade
	enum	{LoadingMusicXFade= 1000};

public:

	/**
	 * constructor
	 * \param string& samplePath The path to directory containing the .wav sample files
	 * \param vector& sampleBanks The list of sample banks to load
	 */
	CSoundManager(NLMISC::IProgressCallback *progressCallBack = nullptr);


	/// destructor
	~CSoundManager();

	/// Return the audio mixer instance pointer.
	NLSOUND::UAudioMixer *getMixer();


	/// spawn a new source to the world but sound manager don't keep any link and the sound will be automatically deleted when finnished
	bool	spawnSource( const NLMISC::TStringId &soundName, const NLMISC::CVector &position );

	/**
	 * set the listener position
	 * \param CVector & new position
	 */
	inline void setListenerPos( const NLMISC::CVector &pos)
	{
		if(!_ListenerPosSet || _ListenerPos != pos)
		{
			_AudioMixer->setListenerPos( pos );
			_ListenerPos = pos;
			_ListenerPosSet = true;
		}
	}

	/**
	 * set the listener orientation
	 * \param CVector& new orientation 'front'
	 * \param CVector& new orientation 'up'
	 */
	inline void setListenerOrientation( const NLMISC::CVector &front, const NLMISC::CVector &up = NLMISC::CVector(0.0f,0.0f,1.0f) )
	{
		if(!_ListenerOrientationSet || _ListenerFront != front || _ListenerUp != up)
		{
			_AudioMixer->getListener()->setOrientation( front, up );
			_ListenerFront = front;
			_ListenerUp = up;
			_ListenerOrientationSet = true;
		}
	}


	/** Get the gain value for the sound emited by the user entity
	 *	This value come from the UserEntitySoundLevel var in config file.
	 */
	float getUserEntitySoundLevel() {return _UserEntitySoundLevel; }

	/// Make the mixer again; its device opens in the background, the game goes on meanwhile without sound
	void reset ();
	/// What the game loaded into a new mixer of the running game: the interface sounds and the sounds of the place
	void reloadGameSounds();
	/// When the device of the mixer opened; 0 when it did not open
	NLMISC::TTime getDeviceOpenedTime() const { return _DeviceOpenedTime; }

	void setFilterState(uint filter, bool state);

	void playBackgroundSound ();
	void stopBackgroundSound ();

	void update ();

	// called at outgame time
	void updateAudioMixerOnly();

	/// Return the number of sources
	uint		getSourcesInstanceCount() const		{ if (_AudioMixer) return _AudioMixer->getSourcesInstanceCount(); else return 0; };
	/// Return the number of playing sources
	uint		getPlayingSourcesCount() const { if (_AudioMixer) return _AudioMixer->getPlayingSourcesCount(); else return 0; };
	/// Return the memory size for samples.
	uint		getLoadingSamplesSize() const	{ if (_AudioMixer) return _AudioMixer->getLoadedSampleSize(); else return 0; };

	/// Load all stuffs for a continent (must be "lesfalaises", "tryker" ... look ryzom.world for good name)
	void		loadContinent (const std::string &name, const NLMISC::CVector& pos);

	/// Draw the sounds/cluster/audio path for debugging purpose
	void		drawSounds(float camHeight);

	/// Play Music (see UAudioMixer for detail). NB: the background music system is disabled until the music is stopped
	void		playMusic(const string &fileName, uint xFadeTime= 2000, bool async= true, bool loop=true);
	/// Stop Music. NB: the background music system is then reenabled
	void		stopMusic(uint xFadeTime= 2000);
	/// The music player's song, on a channel of its own (see UAudioMixer). reset() plays it on in the new mixer.
	bool		playUserMusic(const string &fileName, bool loop, uint32 startPosition = 0, bool paused = false);
	void		stopUserMusic();
	void		pauseUserMusic();
	void		resumeUserMusic();
	bool		isUserMusicEnded();
	bool		hasUserMusicPlayed();
	/// False when no user song plays on
	bool		getUserMusicPosition(uint32 &position);
	/// set game music volume (0-1) (outgame and ingame music)
	void		setGameMusicVolume(float val);
	/// set user music volume (0-1) (mp3 player)
	void		setUserMusicVolume(float val);

	/// Set the SFX global volume (don't impact on music volume)
	void		setSFXVolume(float val);

	/// Fade in/out game volume (game music and sfx volume)
	void		fadeInGameSound(sint32 timeFadeMs);
	void		fadeOutGameSound(sint32 timeFadeMs);
	void		setupFadeSound(float sfxFade, float musicFade);

	/// Start an Event music (always async). Don't restart if the same music is currently playing
	void		playEventMusic(const string &fileName, uint xFadeTime= 2000, bool loop=true);
	/// Stop the event music played. Stop the music only if it is the same music. Set empty filename to stop any music
	void		stopEventMusic(const string &fileName, uint xFadeTime= 2000);
	/// get the eventmusic played (empty if none or ended)
	const std::string	&getEventMusicPlayed() const {return _EventMusicPlayed;}

	/**
	 * Initialize the audio mixer, load the sound banks, called by the constructors
	 * \param string& sound buffer file (.nss)
	 */
	void init(NLMISC::IProgressCallback *progressCallBack = nullptr, bool openInBackground = false);

	/// The device 'SoundDevice' names was not there or was lost: the sound opens the default device until another device is chosen
	static bool DeviceChoiceLost;
	/// Another device or driver was chosen since the mixer opened: what that mixer lost is no reason to skip the new choice
	static bool DeviceChoiceChanged;

private:
	/// Before the mixer goes: a device asked for that its output lost keeps the next mixer on the default device
	void keepDeviceChoiceLost();
	/// The devices of the driver go to the log: the SoundDevice key takes one of these names
	void logDevices();
	/// The init of a mixer whose device is open
	void finishInit(const std::string &deviceName);
	/// The user song and a looping event music go on in a new mixer
	void replayMusic();

	// attributes------------------------------
	/// Pointer on the audio mixer object
	NLSOUND::UAudioMixer		*_AudioMixer;

	/// The root effects group controller for effects volume settings by the user
	NLSOUND::UGroupController	*_GroupControllerEffects;

	/// The root effects group controller for effects fading by the game
	NLSOUND::UGroupController	*_GroupControllerEffectsGame;

	/// Pointer on the root of the environmental sounds tree (if any)
	NLSOUND::UEnvSound			*_EnvSoundRoot;

	/// The current filter state.
	NLSOUND::UAudioMixer::TBackgroundFlags	_BackgroundFlags;

	/// all the step sounds
	//CStepSounds					_StepSounds;

	/// Gain value for user entity sound.
	float						_UserEntitySoundLevel;

	/// Music Player and outgame music: re-enable the background music after a while
	NLMISC::TTime				_EnableBackgroundMusicAtTime;

	// volume
	float						_SFXVolume;
	float						_GameMusicVolume;
	float						_UserMusicVolume;
	// if event music is possible
	bool						_EventMusicEnabled;
	// if event music is currently  playing, the name of it
	std::string					_EventMusicPlayed;
	// if the event music currently playing is looping
	bool						_EventMusicLoop;
	// the looping event music ended without being stopped: it could not be played. The name stays, so the
	// death music is not asked for again every frame, but the game music is no longer faded out for it
	bool						_EventMusicFailed;
	// the listener as last given to the mixer: a new mixer is given it again
	NLMISC::CVector				_ListenerPos;
	NLMISC::CVector				_ListenerFront;
	NLMISC::CVector				_ListenerUp;
	bool						_ListenerPosSet;
	bool						_ListenerOrientationSet;
	// the user song last asked for, while it is not stopped
	std::string					_UserMusicFile;
	bool						_UserMusicLoop;
	bool						_UserMusicPaused;
	bool						_UserMusicActive;
	// where the user song goes on in the mixer of reset()
	uint32						_UserMusicPosition;
	// the mixer of reset() opens its device: the user song and the event music wait for it
	bool						_Starting;
	// since when, and whether the player was told that it takes too long
	NLMISC::TTime				_StartingSince;
	bool						_StartingTold;
	NLMISC::TTime				_DeviceOpenedTime;
	// the game asked for the background sound, which a new mixer plays again
	bool						_BackgroundSoundPlaying;
	// the targets of the game fade during TP, which the mixer ramps
	float						_FadeGameMusicVolume;
	float						_FadeSFXVolume;
	void						updateVolume();
	void						setGameMusicMode(bool enableBackground);
	void						fadeGameSound(bool fadeIn,sint32 timeFadeMs);
	void						updateEventAndGameMusicVolume();
};






#endif // NL_SOUND_MANAGER_H

/* End of sound_manager.h */
