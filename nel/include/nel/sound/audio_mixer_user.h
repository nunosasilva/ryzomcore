// NeL - MMORPG Framework <http://dev.ryzom.com/projects/nel/>
// Copyright (C) 2010-2016  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2010  Matt RAYKOWSKI (sfb) <matt.raykowski@gmail.com>
// Copyright (C) 2012-2021  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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

#ifndef NL_AUDIO_MIXER_USER_H
#define NL_AUDIO_MIXER_USER_H
#include <nel/misc/types_nl.h>

#include <vector>
#include <list>
#include <numeric>

#include <nel/misc/time_nl.h>
#include <nel/misc/atomic.h>
#include <nel/misc/stream.h>
#include <nel/misc/singleton.h>
#include <nel/sound/u_audio_mixer.h>
#include <nel/georges/u_form.h>

#include "driver/source.h"
#include "nel/sound/listener_user.h"
//#include "background_sound_manager.h"
#include "nel/sound/mixing_track.h"
#include "nel/sound/sound.h"
#include "nel/sound/music_channel_fader.h"
#include "nel/sound/group_controller_root.h"
#include "nel/sound/clustered_sound.h"

// Current version is 2, Ryzom Live uses 1
// Provided to allow compatibility with old binary files
#define NLSOUND_SHEET_VERSION_BUILT 1

namespace NLMISC {
	class IThread;
	class IRunnable;
}

namespace NLLIGO {
	class CLigoConfig;
}

namespace NLSOUND {
	class CSimpleSource;
	class CEnvSoundUser;
	class CEnvEffect;
	class CSampleBankManager;
	class CSoundBank;
	class CSourceCommon;
	class CStreamFileSource;
	class CBackgroundSoundManager;
	class CMusicSoundManager;
	class IReverbEffect;

/**
 * Implementation of UAudioMixer
 *
 * The logical sources (_Sources) are the sources representing all entities in the world, from
 * the client's point of view.
 * The tracks (_Tracks) are the physical sources played by the sound driver. Their number
 * is small.
 *
 * When there are more sources than tracks, the process of choosing which sources go into
 * the tracks is called "balancing". The source are auto-balanced according to the
 * argument passed to init(). The sources are also balanced when
 * - Adding a new source
 * - Removing a new source
 * - Entering/Exiting from an envsound area
 *
 * Important: The user is responsible for deleting the sources that have been allocated by
 * createSource(), before deleting the audio mixer object.
 *
 * \author Olivier Cado
 * \author Nevrax France
 * \date 2001
 */
class CAudioMixerUser : public UAudioMixer, public ISoundDriver::IStringMapperProvider, public NLMISC::CManualSingleton<CAudioMixerUser>
{
public:

	/// Where a sample that is not loaded can come from
	enum TSampleState
	{
		/// a bank that holds it is loading
		SampleComing,
		/// the banks that hold it are not loading, or their load failed
		SampleNotComing,
		/// no bank holds it
		SampleNever,
		/// a creation failure with another cause
		SampleOther
	};

	/// Constructor
	CAudioMixerUser();
	/// Return the audio mixer object
	static CAudioMixerUser *instance() { return getInstance(); }
	/// Destructor
	virtual ~CAudioMixerUser() NL_OVERRIDE;

	//@{
	/// @name IStringMapperProvider implementation
	/// map a string
	NLMISC::TStringId map(const std::string &str) NL_OVERRIDE			{ return NLMISC::CStringMapper::map(str);}
	/// unmap a string
	const std::string &unmap(const NLMISC::TStringId &stringId) NL_OVERRIDE		{ return NLMISC::CStringMapper::unmap(stringId);}
	//@}


	/** Initialization
	 *
	 * In case of failure, can throw one of these ESoundDriver (Exception) objects:
	 * ESoundDriverNotFound, ESoundDriverCorrupted, ESoundDriverOldVersion, ESoundDriverUnknownVersion.
	 *
	 * The sources will be auto-balanced every "balance_period" calls to update()
	 * (set 0 for "never auto-balance")
	 * 
	 * Deprecated by initDriver/getDevices/initDevice.
	 */
	virtual void		init(uint maxTrack = 32, bool useEax = true, bool useADPCM = true, NLMISC::IProgressCallback *progressCallBack = nullptr, bool autoLoadSample = false, TDriver driverType = DriverAuto, bool forceSoftware = false, bool manualRolloff = true) NL_OVERRIDE;
	
	/// Initialize the NeL Sound Driver with given driverName.
	virtual void		initDriver(const std::string &driverName) NL_OVERRIDE;
	/// Get the available devices on the loaded driver.
	virtual void		getDevices(std::vector<std::string> &devices) NL_OVERRIDE;
	/// Initialize the selected device on the currently initialized driver. Leave deviceName empty to select the default device.
	virtual void		initDevice(const std::string &deviceName, const CInitInfo &initInfo, NLMISC::IProgressCallback *progressCallback = nullptr) NL_OVERRIDE;
	/// Without a sound thread the device opens at once
	virtual void		startInit(const std::string &driverName, const std::string &deviceName, const CInitInfo &initInfo) NL_OVERRIDE;
	virtual bool		isStarting() NL_OVERRIDE { return false; }
	/// The part of initDevice that opens the device and makes the tracks: it calls only the driver.
	void				initOutput(const std::string &deviceName, const CInitInfo &initInfo);
	/// The part of initDevice that reads the sound data through CPath and preloads the sample banks.
	/// With preloadBanks, the sample banks to preload are listed there instead of loaded
	void				initBanks(NLMISC::IProgressCallback *progressCallback, std::vector<std::string> *preloadBanks = nullptr);
	/// The init info of the deprecated init().
	static CInitInfo	makeInitInfo(uint maxTrack, bool useEax, bool useADPCM, bool autoLoadSample, bool forceSoftware, bool manualRolloff);
	/// The driver that initDriver made, NumDrivers without one.
	virtual TDriver		getCurrentDriver() const NL_OVERRIDE;
	/// The device that initDevice opened, by its name of getDevices(), if the driver tells.
	virtual std::string	getCurrentDeviceName() const NL_OVERRIDE;
	virtual bool		isDeviceChosen() const NL_OVERRIDE;


	/// Never called: the clustered sound reads the scene, so it lives in the front on the caller
	virtual void		initClusteredSound(NL3D::UScene *uscene, float minGain, float maxDistance, float portalInterpolate) NL_OVERRIDE { nlunreferenced(uscene); nlunreferenced(minGain); nlunreferenced(maxDistance); nlunreferenced(portalInterpolate); }
	virtual void		initClusteredSound(NL3D::CScene *scene, float minGain, float maxDistance, float portalInterpolate) NL_OVERRIDE { nlunreferenced(scene); nlunreferenced(minGain); nlunreferenced(maxDistance); nlunreferenced(portalInterpolate); }

	/** Set the priority channel reserve.
	 *	Each priority channel can be assign a restrictive reserve value.
	 *	This value is used when the number free track available for playing drop
	 *	under the low water mark value (see setLowWaterMark).
	 *	The mixer count the number of playing source in each priority channel.
	 *	A priority channel can orverflow it's reserve value only if the low water
	 *	mark is not reach.
	 *	In other word, when the number of played source increase, you can control
	 *	a 'smooth' cut in priority layer. The idea is to try to keep some free track
	 *	for the HighestPri source.
	 *	By default, reserve are set for each channel to the number of available tracks.
	 */
	virtual void		setPriorityReserve(TSoundPriority priorityChannel, uint reserve) NL_OVERRIDE;
	/** Set the Low water mark.
	 *	This value is use to mute sound source that try to play when there priority
	 *	channel is full (see setPriorityReserve).
	 *	Set a value 1 to 4 to keep some extra track available when a
	 *	HighestPri source need to play.
	 *	By default, the value is set to 0, witch mean no special treatment is done
	 *	and the mixer will mute sound with no user control at all.
	 *	Note also that the availability of a track is not guarantie if the sum of
	 *	the priority reserve (see setPriorityReserve) is grater than the number od
	 *	available tracks (witch is almos alwais the case). But this value will help
	 *	the mixer make it's best.
	 */
	virtual void		setLowWaterMark(uint value) NL_OVERRIDE;

	virtual	void		changeMaxTrack(uint maxTrack) NL_OVERRIDE;

	/// Resets the audio system (deletes all the sources, include envsounds)
	virtual void				reset() NL_OVERRIDE;
	/// Load environmental effects
//	virtual void				loadEnvEffects( const char *filename );

	void						buildSampleBankList();
	bool						useAPDCM()	{	return _UseADPCM;};
	/** Load buffers. Returns the number of buffers successfully loaded.
	 * If you specify a non null notfoundfiles vector, it is filled with the names of missing files if any.
	 * You can call this method several times, to load several sound banks.
	 */
	virtual uint32				loadSampleBank(bool async, const std::string &name, std::vector<std::string> *notfoundfiles = nullptr) NL_OVERRIDE;
	/** Unload buffers.
	*/
	virtual bool				unloadSampleBank( const std::string &name) NL_OVERRIDE;
	virtual void				reloadSampleBanks(bool async) NL_OVERRIDE;
	/// The sample bank file the caller found in its search paths, empty when it found none; true when it changed
	bool						setSampleBankPath(const std::string &name, const std::string &path);
	virtual uint32				getLoadedSampleSize() NL_OVERRIDE;
	virtual void				getLoadedSampleBankInfo(std::vector<std::pair<std::string, uint> > &result) NL_OVERRIDE;



	/// Load sounds. Returns the number of sounds successfully loaded.
//	virtual void				loadSoundBank( const std::string &path );


	// Load environment sounds ; treeRoot can be null if you don't want an access to the envsounds
//	virtual	void				loadEnvSounds( const char *filename, UEnvSound **treeRoot=NULL );
	/// Get a TSoundId from a name (returns NULL if not found)
	virtual TSoundId			getSoundId( const NLMISC::TStringId &name ) NL_OVERRIDE;

	/// Gets the group controller for the given group tree path with separator '/', if it doesn't exist yet it will be created.
	/// Examples: "music", "effects", "dialog", "music/background", "music/loading", "music/player", etcetera
	virtual UGroupController *getGroupController(const std::string &path) NL_OVERRIDE;

	/** Add a logical sound source (returns NULL if name not found).
	 * If spawn is true, the source will auto-delete after playing. If so, the return USource* pointer
	 * is valid only before the time when calling play() plus the duration of the sound. You can
	 * pass a callback function that will be called (if not NULL) just before deleting the spawned
	 * source.
	 */
	virtual USource				*createSource( const NLMISC::TStringId &name, bool spawn=false, TSpawnEndCallback cb = nullptr, void *cbUserParam = nullptr, NL3D::CCluster *cluster = nullptr, CSoundContext *context = nullptr, UGroupController *groupController = nullptr) NL_OVERRIDE;
	/// Add a logical sound source (by sound id). To remove a source, just delete it. See createSource(const char*)
	virtual USource				*createSource( TSoundId id, bool spawn=false, TSpawnEndCallback cb = nullptr, void *cbUserParam = nullptr, NL3D::CCluster *cluster = nullptr, CSoundContext *context = nullptr, UGroupController *groupController = nullptr) NL_OVERRIDE;
	/// Add a source which was created by an EnvSound
	void						addSource( CSourceCommon *source );
	/** Delete a logical sound source. If you don't call it, the source will be auto-deleted
	 * when deleting the audio mixer object
	 */
	virtual void				removeSource( CSourceCommon *source );

	/// Put source into a track
//	void						giveTrack( CSimpleSource *source );
	/// Release track
//	void						releaseTrack( CSimpleSource *source );

	/** Use this method to set the listener position instead of using getListener->setPos();
	 * It's because we have to update the background sounds in this case.
	 */
	virtual void				setListenerPos (const NLMISC::CVector &pos) NL_OVERRIDE;

	/// Return the listener interface
	virtual UListener			*getListener() NL_OVERRIDE	{ return &_Listener; }


	/// Update audio mixer (call evenly)
	virtual void				update() NL_OVERRIDE;


	/// Return the names of the sounds (call this method after loadSounds())
	virtual void				getSoundNames( std::vector<NLMISC::TStringId> &names ) const NL_OVERRIDE;
	/// Return the number of mixing tracks (voices)
	virtual uint				getPolyphony() const NL_OVERRIDE { return (uint)_Tracks.size(); }
	/// Return the number of sources instance.
	virtual uint				getSourcesInstanceCount() const NL_OVERRIDE { return (uint)_Sources.size(); }
	/// Return the number of playing sources (slow)
	virtual uint				getPlayingSourcesCount() const NL_OVERRIDE;
	uint 						countPlayingSimpleSources() const; // debug
	uint						countSimpleSources() const; // debug
	/// Return the number of available tracks
	virtual uint				getAvailableTracksCount() const NL_OVERRIDE;
	/// Return the number of used tracks
	virtual uint				getUsedTracksCount() const NL_OVERRIDE;
	/// Return the number muted playing source
	virtual uint				getMutedPlayingSourcesCount() const NL_OVERRIDE		{ return _PlayingSourcesMuted; }

	/// Return a string showing the playing sources (slow)
	virtual std::string			getSourcesStats() const NL_OVERRIDE;


	/// Take a listener's move into account
	void						applyListenerMove( const NLMISC::CVector& listenerpos );
	/// Return the root of the envsounds tree
//	CEnvSoundUser				*getEnvSounds()							{ return _EnvSounds; }
	/// Return the listen pos vector
	const NLMISC::CVector&		getListenPosVector() const				{ return _ListenPosition; }
	/** Same as removeSource() but does not delete the object (e.g. when not allocated by new,
	 * as the CAmbiantSource channels)
	 */
//	void						removeMySource( USource *source );
	/// Add ambiant sound pointer for later deletion
//	void						addAmbiantSound( CSound *sound )		{ _AmbSounds.insert( sound ); }
	// Allow to load sound files (nss) when the corresponding wave file is missing (see CSound)
	//static void					allowMissingWave( bool b )				{ CSound::allowMissingWave( b ); }

	/// Set the global path to the sample banks
	virtual void				setSamplePath(const std::string& path) NL_OVERRIDE;
	virtual void				setSamplePaths(const std::string &wavAssetPath, const std::string &bankBuildPath) NL_OVERRIDE;
	virtual void				setPackedSheetOption(const std::string &path, bool update) NL_OVERRIDE;
	std::string					&getPackedSheetPath()						{return _PackedSheetPath; }
	bool						getPackedSheetUpdate()						{return _UpdatePackedSheet; }


	CBackgroundSoundManager		*getBackgroundSoundManager()				{ return _BackgroundSoundManager; }
	/// Write profiling information about the mixer to the output stream.
	virtual void				writeProfile(std::string& out) NL_OVERRIDE;
	/// Write the tracks and the sources they play, one line each
	void						writeTrackInfo(std::string &out);

	virtual void				setBackgroundFlagName(uint flagIndex, const std::string &flagName) NL_OVERRIDE;
	virtual void				setBackgroundFlagShortName(uint flagIndex, const std::string &flagShortName) NL_OVERRIDE;
	virtual const std::string	&getBackgroundFlagName(uint flagIndex) NL_OVERRIDE;
	virtual const std::string	&getBackgroundFlagShortName(uint flagIndex) NL_OVERRIDE;
//	virtual void				loadBackgroundSoundFromRegion (const NLLIGO::CPrimRegion &region);
//	virtual void				loadBackgroundEffectsFromRegion (const NLLIGO::CPrimRegion &region);
//	virtual void				loadBackgroundSamplesFromRegion (const NLLIGO::CPrimRegion &region);
	virtual void				loadBackgroundAudioFromPrimitives(const NLLIGO::IPrimitive &audioRoot) NL_OVERRIDE;
	virtual void				loadBackgroundSound (const std::string &continent, NLLIGO::CLigoConfig &config) NL_OVERRIDE;
	virtual void				playBackgroundSound () NL_OVERRIDE;
	virtual void				stopBackgroundSound () NL_OVERRIDE;

	/// The audible clusters of the caller's last traversal, NULL for a cluster that is not audible
	const CClusteredSound::CClusterSoundStatus *getClusterSoundStatus(NL3D::CCluster *cluster) const;
	/// The root cluster of the scene in use, NULL without one
	NL3D::CCluster				*getRootCluster() const	{ return m_RootCluster; }
	/// Take the caller's audible clusters; a NULL root cluster detaches
	void						setClusterStatus(CClusteredSound::TClusterStatusMap &status, NL3D::CCluster *rootCluster);
	/// The listener position the cluster status was computed for
	void						setClusterListenPos(const NLMISC::CVector &pos)	{ m_ClusterListenPos = pos; }
	const NLMISC::CVector		&getClusterListenPos() const	{ return m_ClusterListenPos; }
	/// Set the position, gain and filters a cluster status gives a source's track
	void						applyClusterStatus(CSourceCommon &source, ISource &isource);
	/// The background zones chose an environment fx for the root cluster; the caller writes it into the scene
	void						setRootEnvironmentFx(NL3D::CCluster *rootCluster, NLMISC::TStringId fx)	{ m_RootEnvironmentCluster = rootCluster; m_RootEnvironmentFx = fx; }
	NLMISC::TStringId			getRootEnvironmentFx(NL3D::CCluster *&rootCluster) const	{ rootCluster = m_RootEnvironmentCluster; return m_RootEnvironmentFx; }

//	virtual void				setBackgroundSoundDayNightRatio (float ratio) { CBackgroundSoundManager::setDayNightRatio(ratio); }

	/// Return the sound driver.
	ISoundDriver				*getSoundDriver();
	inline CSoundBank			*getSoundBank() { return _SoundBank; }
	inline CSampleBankManager	*getSampleBankManager() { return _SampleBankManager; }


	void						bufferUnloaded(IBuffer *buffer);
	/// A sample bank loaded, failed or unloaded: the sources that wait for one are retried at the next update
	void						sampleBanksChanged()		{ _SampleBanksChanged = true; }
	/// Why the last createSource gave no source
	TSampleState				getCreateFailure() const	{ return _CreateFailure; }
	/// createSource for the game: a simple sound whose sample is in a sample bank gets a source while the bank is not
	/// loaded, and its play decides
	USource						*createGameSource(TSoundId id, bool spawn, TSpawnEndCallback cb, void *cbUserParam, NL3D::CCluster *cluster, CSoundContext *context, UGroupController *groupController);

	void						setBackgroundFlags(const TBackgroundFlags &backgroundFlags) NL_OVERRIDE;
	void						setBackgroundFilterFades(const TBackgroundFilterFades &backgroundFilterFades) NL_OVERRIDE;
	const TBackgroundFlags		&getBackgroundFlags() NL_OVERRIDE;
	const TBackgroundFilterFades &getBackgroundFilterFades() NL_OVERRIDE;


//	bool						setPlaying(CSimpleSource *source);
//	void						unsetPlaying(CSimpleSource *source);

	/// Get a free track for a CSimpleSource, or steal one if needed.
	CTrack *getFreeTrack(CSourceCommon *source);
	/// Free a track.
	void freeTrack(CTrack *track);
	/// A track of the music channels, none when all are in use
	CTrack *getFreeMusicTrack(CSourceCommon *source);
	void freeMusicTrack(CTrack *track);

	///// Get a free track without a source! Steal one if if you want when no tracks are available! Used by music channel, etc.
	//CTrack *getFreeTrackWithoutSource(bool steal);
	///// Free a track that has no source. Used by music channel, etc.
	//void freeTrackWithoutSource(CTrack *track);

	void						incPlayingSource()	{ ++_PlayingSources; };
	void						decPlayingSource()	{ --_PlayingSources; };
	void						incPlayingSourceMuted()	{ ++_PlayingSourcesMuted; };
	void						decPlayingSourceMuted()	{ --_PlayingSourcesMuted; };

	void		setUserVar(NLMISC::TStringId varName, float value) NL_OVERRIDE;
	float		getUserVar(NLMISC::TStringId varName) NL_OVERRIDE;

	// music
	virtual bool	playMusic(const std::string &fileName, uint xFadeTime= 0, bool async= true, bool loop=true) NL_OVERRIDE;
	virtual void	stopMusic(uint xFadeTime= 0) NL_OVERRIDE;
	virtual bool	isMusicEnded() NL_OVERRIDE;
	virtual void	setMusicVolume(float gain) NL_OVERRIDE;
	virtual void	enableBackgroundMusic(bool enable) NL_OVERRIDE;
	virtual void	enableBackgroundMusicTimeConstraint(bool enable) NL_OVERRIDE;
	CMusicSoundManager *getBackgroundMusicManager() const {return _BackgroundMusicManager;}
	// Event music
	virtual bool	playEventMusic(const std::string &fileName, uint xFadeTime= 0, bool async= true, bool loop=true) NL_OVERRIDE;
	virtual void	stopEventMusic(uint xFadeTime= 0) NL_OVERRIDE;
	virtual void	setEventMusicVolume(float gain) NL_OVERRIDE;
	virtual bool	isEventMusicEnded() NL_OVERRIDE;
	// User music
	virtual bool	playUserMusic(const std::string &fileName, bool loop, uint32 startPosition = 0, bool paused = false) NL_OVERRIDE;
	virtual void	stopUserMusic() NL_OVERRIDE;
	virtual void	pauseUserMusic() NL_OVERRIDE;
	virtual void	resumeUserMusic() NL_OVERRIDE;
	virtual bool	isUserMusicEnded() NL_OVERRIDE;
	virtual void	setUserMusicVolume(float gain) NL_OVERRIDE;
	virtual uint32	getUserMusicPosition() NL_OVERRIDE;
	virtual bool	hasUserMusicPlayed() NL_OVERRIDE;
	// Game fade
	virtual uint32	fadeGameSound(float musicTarget, UGroupController *group, float groupTarget, uint timeMs) NL_OVERRIDE;
	virtual uint32	getGameFade(float &music, float &group) NL_OVERRIDE;
	/// The fade request with the id the front chose
	void			setGameFade(float musicTarget, UGroupController *group, float groupTarget, uint timeMs, uint32 id);
	/// The front answers it; UAudioMixer declares it pure
	virtual bool	isRestartDue() NL_OVERRIDE { return false; }
	/// Without a sound thread nothing closes beside the caller
	virtual void	setCloseInBackground(bool closeInBackground) NL_OVERRIDE { nlunreferenced(closeInBackground); }
	/// Count one step of work, after each pass and in long loads; the front's watchdog reads it from the caller
	void			markProgress() { m_Progress.fetchAdd(1); }
	uint32			getProgress() const { return (uint32)m_Progress.load(); }
	/// Get audio/container extensions that are currently supported by nel or the used driver implementation.
	virtual void getMusicExtensions(std::vector<std::string> &extensions) NL_OVERRIDE;

	inline IReverbEffect *getReverbEffect() { return _ReverbEffect; }
	inline bool useReverb() const { return m_EnableReverb; }
	inline bool useOcclusionObstruction() const { return m_EnableOcclusionObstruction; }

	//@{
	//\name Reverb environment functions
	/// Add a reverb environment.
	void addEnvironment(const std::string &name, const IReverbEffect::CEnvironment &environment);
	/// Set the current reverb environment.
	void setEnvironment(NLMISC::TStringId environmentName, float roomSize);
	/// Set the current reverb environment.
	inline void setEnvironment(const std::string &environmentName, float roomSize) { setEnvironment(NLMISC::CStringMapper::map(environmentName), roomSize); }
	/// Get a reverb environment
	const IReverbEffect::CEnvironment & getEnvironment(NLMISC::TStringId environmentName);
	/// Get a reverb environment
	inline const IReverbEffect::CEnvironment & getEnvironment(const std::string &environmentName) { return getEnvironment(NLMISC::CStringMapper::map(environmentName)); }
	//@}

private:
	enum	TMusicChannel
	{
		GeneralMusicChannel= 0,
		EventMusicChannel= 1,
		UserMusicChannel= 2
	};
	bool	playMusicChannel(TMusicChannel chan, const std::string &fileName, uint xFadeTime, bool async, bool loop, uint32 startPosition = 0);
	/// Advance the game fade and the ducks of the general and the event music channel, and apply them
	void	updateMusicVolumes();
	void	applyMusicVolumes();


public:
	/// Interface for registering object in the mixer update.
	class IMixerUpdate : public NLMISC::CDbgRefCount<IMixerUpdate>
	{
	public:
		virtual void onUpdate() =0;
		virtual ~IMixerUpdate()
		{
			//nldebug("Destroying IMixerUpdate %p", this);
		}
	};

	/// Register an object in the update list.
	void						registerUpdate(IMixerUpdate *pmixerUpdate);
	/// Unregister an object from the update list.
	void						unregisterUpdate(IMixerUpdate *pmixerUpdate);

	/// Intergace for registering object in the mixer eventlist.
	class IMixerEvent : public NLMISC::CDbgRefCount<IMixerEvent>
	{
	public:
		virtual void onEvent() =0;
		virtual ~IMixerEvent()
		{
//			nldebug("Destroying IMixerEvent %p", this);
		}

	};

	/// Add an event in the future.
	void						addEvent(IMixerEvent *pmixerEvent, const NLMISC::TTime &date);
	/// Remove any event programmed for this object.
	void						removeEvents(IMixerEvent *pmixerEvent);

	/// Add a source for play as possible (for non discadable sound)
	void						addSourceWaitingForPlay(CSourceCommon *source);
	void						removeSourceWaitingForPlay(CSourceCommon *source);
	/// File streams, which the update moves from their decoders to the driver
	void						addStreamFileSource(CStreamFileSource *source);
	void						removeStreamFileSource(CStreamFileSource *source);
	/// A decoder thread told to stop: deleted with its runnable once it has ended, never waited for while it runs
	void						retireThread(NLMISC::IThread *thread, NLMISC::IRunnable *runnable);

	/// Read all user controled var sheets
	void						initUserVar();
	void						addUserControledSource(CSourceCommon *source, NLMISC::TStringId varName);
	void						removeUserControledSource(CSourceCommon *source, NLMISC::TStringId varName);


	virtual void startDriverBench() NL_OVERRIDE;
	virtual void endDriverBench() NL_OVERRIDE;
	virtual void displayDriverBench(NLMISC::CLog *log) NL_OVERRIDE;

private:

	// utility function for automatic sample bank loading.
	bool tryToLoadSampleBank(const std::string &sampleName);

	typedef CHashSet<IMixerUpdate*, THashPtr<IMixerUpdate*> >						TMixerUpdateContainer;
//	typedef std::multimap<NLMISC::TTime, IMixerEvent*>									TTimedEventContainer;
	typedef std::multimap<NLMISC::TTime, NLMISC::CDbgPtr<IMixerEvent> >					TTimedEventContainer;
	typedef std::multimap<IMixerEvent*, TTimedEventContainer::iterator>					TEventContainer;

	/// Identify the parameter controled by user var.
	enum TControledParamId
	{
		gain_control,
		pitch_control,
		nb_control,
		bad_control
	};

	struct CControledSources
	{
		/// The user var name
		NLMISC::TStringId				Name;
		/// Witch parameter to control
		TControledParamId				ParamId;
		/// The controled sounds names.
		std::vector<NLMISC::TStringId>	SoundNames;
		/// Current parameter value
		float							Value;
		/// All the sources controled by this variable
		std::set<CSourceCommon*>		Sources;

		void serial (NLMISC::IStream &s);
	};

	friend struct CControledSources;
	friend class CUserVarSerializer;

protected:
	/// List of object to update.
	TMixerUpdateContainer							_UpdateList;
	/// List of update to add or remove (bool param of the pair).
	std::vector<std::pair<IMixerUpdate*, bool> >	_UpdateEventList;
	/// List of event ordered by time.
	TTimedEventContainer							_EventList;
	/// List of event ordered by event ptr with there respective multimap iterator.
	TEventContainer									_Events;
	/// List of update for the event list.
	std::list<std::pair<NLMISC::TTime, IMixerEvent*> >	_EventListUpdate;
	/// Fill a vector of position and mute flag for all playing sound source.
	virtual void				getPlayingSoundsPos(bool virtualPos, std::vector<std::pair<bool, NLMISC::CVector> > &pos) NL_OVERRIDE;

	typedef CHashMap<NLMISC::TStringId, CControledSources, NLMISC::CStringIdHashMapTraits>	TUserVarControlsContainer;
	/// Container for all user controler and currently controled playing source
	TUserVarControlsContainer	_UserVarControls;

private:
	/// flag for automatic sample bank loading.
	bool						_AutoLoadSample;
	/// The sounds createSource warned about
	std::set<NLMISC::TStringId>	_WarnedSounds;
	TSampleState				_CreateFailure;
	bool						_SampleBanksChanged;
	/// Retry the playing sources that wait for a sample bank
	void						retryWaitingSources();
	/// waitForBank: a simple sound whose sample is in a sample bank gets a source while the bank is not loaded; set
	/// only while the caller waits, so with autoLoadSample a missing bank is loaded then
	USource						*createSource(TSoundId id, bool spawn, TSpawnEndCallback cb, void *cbUserParam, NL3D::CCluster *cluster, CSoundContext *context, UGroupController *groupController, bool waitForBank);
	/// flag for usage of ADPCM mixing
	bool						_UseADPCM;
	/// flag for usage of eax
	bool						m_EnableReverb;
	bool						m_EnableOcclusionObstruction;

	/// The vector of curently free tracks.
	std::vector<CTrack *>		_FreeTracks;
	/// The tracks of the music channels, two per fader for the cross fade: a looping sound or changeMaxTrack cannot take them, and they have no reverb
	std::vector<CTrack *>		_MusicTracks;
	std::vector<CTrack *>		_FreeMusicTracks;

	/// The list of non discardable sound to play as soon as possible in order of arrival.
	std::list<CSourceCommon *>	_SourceWaitingForPlay;
	std::vector<CStreamFileSource *>	_StreamFileSources;
	/// Stopped decoder threads and their runnables
	std::vector<std::pair<NLMISC::IThread *, NLMISC::IRunnable *> >	_RetiredThreads;
	/// Delete the retired threads that have ended, or wait for all of them
	void						deleteRetiredThreads(bool wait);

	/// Table of track reserve for each priority
	uint32						_PriorityReserve[NbSoundPriorities];
	/// Table of current playing source for each priority
	uint32						_ReserveUsage[NbSoundPriorities];
	/// Low water mark. After this number of free voice is reach, reserve can't be overloaded.
	uint32						_LowWaterMark;

	/// The sound driver instance
	ISoundDriver				*_SoundDriver;
	/// What names the sound driver in a message: its library file, or the name of its type when it is linked in
	std::string					m_SoundDriverName;
	/// The driver was asked as DriverAuto: initDevice may take another one when it cannot open a device
	bool						m_AutoDriver;
	/// initDevice replaces a failed OpenAL with XAudio2: initDriver takes no other driver then
	bool						m_DriverFallback;

	/// The sound bank used, contains georges sound sheets
	CSoundBank					*_SoundBank;
	/// Sample bank manager, contains loaded sample banks
	CSampleBankManager			*_SampleBankManager;

	/// The number of music fading channels
	static const uint			_NbMusicChannelFaders = 3;

	/// Music channel faders
	CMusicChannelFader			_MusicChannelFaders[_NbMusicChannelFaders];

	/// Volume the caller set for the general and the event music channel, before the fade and the ducks
	float						_MusicVolume;
	float						_EventMusicVolume;
	/// Game fade of the general music channel and of its group, current value and target
	float						_GameMusicFade;
	float						_GameMusicFadeTarget;
	float						_GameGroupFade;
	float						_GameGroupFadeTarget;
	UGroupController			*_GameFadeGroup;
	/// Fade speed per ms
	float						_GameFadeRate;
	/// Id of the last fade request applied
	uint32						_GameFadeId;
	/// Duck of the general channel while an event music is wanted and while the user music plays
	float						_EventMusicDuck;
	float						_UserMusicDuck;
	bool						_EventMusicWanted;
	bool						_UserMusicPaused;
	/// A song that played before the mixer was made again keeps the duck while its decoder starts
	bool						_UserMusicRestored;
	/// Time of the last volume ramp step
	NLMISC::TTime				_MusicVolumeTime;
	/// Steps of work done, see markProgress()
	NLMISC::CAtomicInt			m_Progress;

	/// Intance of the background sound manager.
	CBackgroundSoundManager		*_BackgroundSoundManager;
	/// Array of filter name
	std::string					_BackgroundFilterNames[TBackgroundFlags::NB_BACKGROUND_FLAGS];
	/// Array of filter short names
	std::string					_BackgroundFilterShortNames[TBackgroundFlags::NB_BACKGROUND_FLAGS];

	/// Copy of the caller's audible clusters, the cluster pointers are keys only
	CClusteredSound::TClusterStatusMap	m_ClusterStatus;
	NL3D::CCluster				*m_RootCluster;
	NLMISC::CVector				m_ClusterListenPos;
	NL3D::CCluster				*m_RootEnvironmentCluster;
	NLMISC::TStringId			m_RootEnvironmentFx;

	/// The listener instance
	CListenerUser				_Listener;
	
	/// The reverb effect
	IReverbEffect				*_ReverbEffect;
	/// The default reverb environment
	IReverbEffect::CEnvironment	_DefaultEnvironment;
	/// The default reverb room size
	float						_DefaultRoomSize;
	/// Available reverb environments
	typedef std::map<NLMISC::TStringId, IReverbEffect::CEnvironment> TEnvironments;
	TEnvironments				_Environments;
	
	/// Listener position vector
	NLMISC::CVector				_ListenPosition;

	/// The path to the sample banks. This should be specified in the config file.
	std::string					_SampleBankPath;
	std::string					_SampleWavPath;
	/// The path to the packed sheet files
	std::string					_PackedSheetPath;
	/// A flag to update or not the packed sheet
	bool						_UpdatePackedSheet;


	// For debug purpose only (not called)
	void		debugLogEvent(const char *reason);

	// Instance of the background music manager
	CMusicSoundManager			*_BackgroundMusicManager;

	/// Group controller
	CGroupControllerRoot		_GroupController;

public:
	struct TSampleBankHeader
	{
		enum
		{
			// Mind to increment the version number each time the format change
			sample_bank_header_version = 7,
		};
		uint32						Version;
		std::vector<std::string>	Name;
		std::vector<uint32>			NbSample;
		std::vector<uint32>			Freq;
		std::vector<uint32>			OffsetMono16;
		std::vector<uint32>			OffsetAdpcm;
		std::vector<uint32>			SizeMono16;
		std::vector<uint32>			SizeAdpcm;

		TSampleBankHeader()
		{
			Version = sample_bank_header_version;
		}

		void addSample(const std::string &name, uint32 frequency, uint32 nbSample, uint32 sizeMono16, uint32 sizeAdpcm)
		{
			Name.push_back(name);
			Freq.push_back(frequency);
			NbSample.push_back(nbSample);
			uint32 off16;
			uint32 offAdpcm;
			off16 = std::accumulate(SizeMono16.begin(), SizeMono16.end(), 0);
			off16 = std::accumulate(SizeAdpcm.begin(), SizeAdpcm.end(), off16);
			OffsetMono16.push_back(off16);
			SizeMono16.push_back(sizeMono16);
			offAdpcm = std::accumulate(SizeMono16.begin(), SizeMono16.end(), 0);
			offAdpcm = std::accumulate(SizeAdpcm.begin(), SizeAdpcm.end(), offAdpcm);
			OffsetAdpcm.push_back(offAdpcm);
			SizeAdpcm.push_back(sizeAdpcm);
		}

		void serial(NLMISC::IStream &s)
		{
			s.serialCheck(Version);
			s.serialCont(Name);
			s.serialCont(Freq);
			s.serialCont(NbSample);
			s.serialCont(OffsetMono16);
			s.serialCont(OffsetAdpcm);
			s.serialCont(SizeMono16);
			s.serialCont(SizeAdpcm);
		}
	};

	/// Extension for sample bank list file
//	static const std::string	SampleBankListExt;

	/// All Logical sources
	TSourceContainer		_Sources;

	/// Number of source currently playing
	uint32					_PlayingSources;
	/// Number of source doing muted play
	uint32					_PlayingSourcesMuted;

public: // Temp (EDIT)
	/// Physical sources array
	std::vector<CTrack *>		_Tracks;
	/// Flag set in destructor
	bool						_Leaving;

	NLMISC::TTicks				_StartTime;

	uint32						curTime() { return (uint32) (NLMISC::CTime::getLocalTime() - _StartTime); }


#define NL_PROFILE_MIXER 1
#if NL_PROFILE_MIXER
public:

    double _UpdateTime;
    double _CreateTime;
	uint32 _UpdateCount;
	uint32 _CreateCount;
#endif

	friend struct displaySoundInfoClass;

};


/// Return the priority cstring (debug info)
const char *getPriorityStr( TSoundPriority p );


} // NLSOUND


#endif // NL_AUDIO_MIXER_USER_H

/* End of audio_mixer_user.h */
