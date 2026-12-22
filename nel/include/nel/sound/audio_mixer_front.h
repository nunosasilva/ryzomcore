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

#ifndef NL_AUDIO_MIXER_FRONT_H
#define NL_AUDIO_MIXER_FRONT_H

#include <nel/misc/types_nl.h>

#include <map>
#include <memory>
#include <vector>

#include <nel/misc/atomic.h>
#include <nel/misc/mutex.h>
#include <nel/misc/smart_ptr.h>
#include <nel/misc/thread.h>
#include <nel/misc/time_nl.h>
#include <nel/misc/vector.h>
#include <nel/sound/u_audio_mixer.h>
#include <nel/sound/u_listener.h>
#include <nel/sound/u_group_controller.h>
#include <nel/sound/u_stream_source.h>
#include <nel/sound/clustered_sound.h>

namespace NLSOUND {

class CAudioMixerUser;
class CAudioMixerFront;
struct CInitError;

/// A call on the engine, run on the sound thread in post order; whoever holds it last deletes it
class ISoundCommand
{
public:
	virtual ~ISoundCommand() { }
	virtual void run(CAudioMixerUser &engine) = 0;
};

/// The value a query computes, held by the caller and by the command: a command a stalled thread runs late still
/// writes into memory of its own
template <class T>
struct CQueryResult
{
	explicit CQueryResult(const T &value) : crefs(0), Value(value) { }

	/// The reference count, under the name NLMISC::CSmartPtr counts with, atomic as the two holders are on two threads
	mutable NLMISC::CAtomicInt crefs;
	T Value;

private:
	CQueryResult(const CQueryResult &);
	CQueryResult &operator=(const CQueryResult &);
};

/// A command that computes a value for the caller
template <class T>
class CQueryCommand : public ISoundCommand
{
public:
	virtual T compute(CAudioMixerUser &engine) = 0;
	virtual void run(CAudioMixerUser &engine) NL_OVERRIDE { Result->Value = compute(engine); }

	/// Set by CAudioMixerFront::query()
	NLMISC::CSmartPtr<CQueryResult<T> > Result;
};

/**
 * Wakes the one thread that waits on it. A wake before the wait is kept, and wakes in a row count as one, so waking
 * never blocks.
 */
class CSoundThreadEvent
{
public:
	CSoundThreadEvent();
	~CSoundThreadEvent();

	/// False when the system could not make it: then the sound runs on the caller, nothing waits on it
	bool isMade() const;
	void wake();
	/// Wait until woken, at most timeoutMs
	void wait(uint32 timeoutMs);

private:
	CSoundThreadEvent(const CSoundThreadEvent &);
	CSoundThreadEvent &operator=(const CSoundThreadEvent &);

#ifdef NL_OS_WINDOWS
	/// An auto-reset event
	void *m_Event;
#else
	/// A non-blocking pipe: a byte in it is a wake
	int m_Pipe[2];
#endif
};

/**
 * The blocks a game streams into a stream source: the caller fills them, the sound thread copies them into the
 * driver buffers of the engine source, so no driver call runs on the caller.
 */
struct CStreamBlocks
{
	CStreamBlocks() : crefs(0), Stops(0), EngineStops(0), Pending(0), EngineUsed(0), EngineFilled(false) { }

	/// The reference count, under the name NLMISC::CSmartPtr counts with: the front and the engine side hold it
	mutable NLMISC::CAtomicInt crefs;

	/// The engine source holds as many buffers as before the rework: the caller and the engine share that count
	static const uint Count = 3;

	/// Guards the counts only, never held across a driver call
	NLMISC::CMutex Mutex;
	/// Stops the caller sent: a block queued before the last one is dropped, as the engine drops its buffers
	uint32 Stops;
	/// Stops the engine source ran: until it ran the last one, what it holds is no count for the caller
	uint32 EngineStops;
	/// Unlocked by the caller since the last stop, still in the command queue
	uint Pending;
	/// Buffers the engine source holds filled and not yet played, published by the sound thread
	uint EngineUsed;
	bool EngineFilled;

private:
	CStreamBlocks(const CStreamBlocks &);
	CStreamBlocks &operator=(const CStreamBlocks &);
};

/**
 * State of one source that the sound thread publishes and the caller reads.
 * Shared by the front and the engine side, so neither outlives the other's writes.
 */
struct CSourceState
{
	CSourceState() : crefs(0), PlayGeneration(0), EndedGeneration(0), StartedGeneration(0), Time(0), Ended(false), Engine(nullptr), EngineGeneration(0) { }

	/// The reference count, under the name NLMISC::CSmartPtr counts with: the front and the engine side hold it
	mutable NLMISC::CAtomicInt crefs;

	/// Generation of the last play or stop the caller sent, written by the caller only
	uint32 PlayGeneration;
	/// Generation whose end the engine published, a uint32 stored as int
	NLMISC::CAtomicInt EndedGeneration;
	/// Generation whose start the engine published, a uint32 stored as int
	NLMISC::CAtomicInt StartedGeneration;
	/// Engine play time of the started generation, in ms, a uint32 stored as int
	NLMISC::CAtomicInt Time;
	/// A spawned source ended and was deleted by the engine
	NLMISC::CAtomicBool Ended;

	/// Engine source and the generation it plays, touched only on the sound thread
	USource *Engine;
	uint32 EngineGeneration;
	/// Set before the front gets the source, for a stream source only
	NLMISC::CSmartPtr<CStreamBlocks> Blocks;

private:
	CSourceState(const CSourceState &);
	CSourceState &operator=(const CSourceState &);
};

typedef NLMISC::CSmartPtr<CSourceState> TSourceStatePtr;

/**
 * The caller's side of a source.
 * Holds every value the caller sets, so the getters never wait for the sound thread.
 */
class CSourceFront : public UStreamSource
{
public:
	CSourceFront(CAudioMixerFront *mixer, TSoundId sound, bool spawn, TSpawnEndCallback cb, void *cbUserParam);
	virtual ~CSourceFront() NL_OVERRIDE;

	virtual TSoundId getSound() NL_OVERRIDE { return m_Sound; }
	virtual void setPriority(TSoundPriority pr) NL_OVERRIDE;
	virtual void setLooping(bool l) NL_OVERRIDE;
	virtual bool getLooping() const NL_OVERRIDE { return m_Looping; }
	virtual void play() NL_OVERRIDE;
	virtual void stop() NL_OVERRIDE;
	virtual bool isPlaying() NL_OVERRIDE;
	virtual void unregisterSpawnCallBack() NL_OVERRIDE { m_SpawnCallback = nullptr; }
	virtual uint32 getTime() NL_OVERRIDE;
	virtual void setPos(const NLMISC::CVector &pos) NL_OVERRIDE;
	virtual const NLMISC::CVector &getPos() const NL_OVERRIDE { return m_Pos; }
	virtual void setVelocity(const NLMISC::CVector &vel) NL_OVERRIDE;
	virtual void getVelocity(NLMISC::CVector &vel) const NL_OVERRIDE { vel = m_Velocity; }
	virtual void setDirection(const NLMISC::CVector &dir) NL_OVERRIDE;
	virtual void getDirection(NLMISC::CVector &dir) const NL_OVERRIDE { dir = m_Direction; }
	virtual void setGain(float gain) NL_OVERRIDE;
	virtual float getGain() const NL_OVERRIDE { return m_Gain; }
	virtual void setRelativeGain(float gain) NL_OVERRIDE;
	virtual float getRelativeGain() const NL_OVERRIDE { return m_RelativeGain; }
	virtual void setPitch(float pitch) NL_OVERRIDE;
	virtual float getPitch() const NL_OVERRIDE { return m_Pitch; }
	virtual void setSourceRelativeMode(bool mode) NL_OVERRIDE;
	virtual bool getSourceRelativeMode() const NL_OVERRIDE { return m_RelativeMode; }

	virtual void setFormat(uint8 channels, uint8 bitsPerSample, uint32 frequency) NL_OVERRIDE;
	virtual void getFormat(uint8 &channels, uint8 &bitsPerSample, uint32 &frequency) const NL_OVERRIDE;
	virtual uint8 *lock(uint capacity) NL_OVERRIDE;
	virtual bool unlock(uint size) NL_OVERRIDE;
	virtual void getRecommendedBufferSize(uint &samples, uint &bytes) const NL_OVERRIDE;
	virtual uint32 getRecommendedSleepTime() const NL_OVERRIDE;
	virtual bool hasFilledBuffersAvailable() const NL_OVERRIDE;

	/// Not in USource: the stream_file sample pauses and resumes a stream file source
	void pause();
	void resume();

private:
	friend class CAudioMixerFront;

	/// Put the position, velocity and direction on the mixer's dirty list once
	void markDirty();
	/// Filled blocks the caller has in hand: in the ring and in the engine source
	uint countStreamBlocks() const;

	CAudioMixerFront *m_Mixer;
	TSourceStatePtr m_State;
	uint64 m_Id;

	TSoundId m_Sound;
	bool m_Spawn;
	TSpawnEndCallback m_SpawnCallback;
	void *m_SpawnUserParam;

	bool m_Looping;
	bool m_Playing;
	bool m_Dirty;
	bool m_RelativeMode;
	/// The gain set last, which the relative gain scales into m_Gain, as the engine source does
	float m_InitialGain;
	float m_Gain;
	float m_RelativeGain;
	float m_Pitch;
	NLMISC::CVector m_Pos;
	NLMISC::CVector m_Velocity;
	NLMISC::CVector m_Direction;

	/// Stream format, set by setFormat()
	uint8 m_Channels;
	uint8 m_BitsPerSample;
	uint32 m_Frequency;
	/// The block lock() handed out, and the size of the last one unlocked
	std::vector<uint8> m_LockedBlock;
	/// The stop count at lock(): a block locked before a stop is dropped at unlock(), as the engine source does
	uint32 m_LockedStops;
	uint m_LastBlockSize;
};

/// The caller's side of the listener
class CListenerFront : public UListener
{
public:
	explicit CListenerFront(CAudioMixerFront *mixer);

	virtual void setPos(const NLMISC::CVector &pos) NL_OVERRIDE;
	virtual const NLMISC::CVector &getPos() const NL_OVERRIDE { return m_Pos; }
	virtual void setVelocity(const NLMISC::CVector &vel) NL_OVERRIDE;
	virtual void getVelocity(NLMISC::CVector &vel) const NL_OVERRIDE { vel = m_Velocity; }
	virtual void setOrientation(const NLMISC::CVector &front, const NLMISC::CVector &up) NL_OVERRIDE;
	virtual void getOrientation(NLMISC::CVector &front, NLMISC::CVector &up) const NL_OVERRIDE { front = m_Front; up = m_Up; }
	virtual void setGain(float gain) NL_OVERRIDE;
	virtual float getGain() const NL_OVERRIDE { return m_Gain; }

private:
	friend class CAudioMixerFront;

	void markDirty();

	CAudioMixerFront *m_Mixer;
	bool m_Dirty;
	float m_Gain;
	NLMISC::CVector m_Pos;
	NLMISC::CVector m_Velocity;
	NLMISC::CVector m_Front;
	NLMISC::CVector m_Up;
};

/// The engine node of a group controller, touched only on the sound thread, which looks it up. Shared by the front and
/// the commands, so none of them outlives it.
struct CGroupState
{
	CGroupState() : crefs(0), Engine(nullptr) { }

	/// The reference count, under the name NLMISC::CSmartPtr counts with
	mutable NLMISC::CAtomicInt crefs;
	UGroupController *Engine;

private:
	CGroupState(const CGroupState &);
	CGroupState &operator=(const CGroupState &);
};

typedef NLMISC::CSmartPtr<CGroupState> TGroupStatePtr;

/// The caller's side of one node of the group controller tree
class CGroupControllerFront : public UGroupController
{
public:
	explicit CGroupControllerFront(CAudioMixerFront *mixer);

	virtual void setGain(float gain) NL_OVERRIDE;
	/// The gain of the engine node, which a game fade changes on the sound thread
	virtual float getGain() NL_OVERRIDE;

	/// Have the sound thread look the engine node up, and give it the gain set before; once
	void bind(const std::string &path);
	const TGroupStatePtr &state() const { return m_State; }

private:
	CAudioMixerFront *m_Mixer;
	TGroupStatePtr m_State;
	bool m_Bound;
	float m_Gain;
};

/// State the sound thread publishes after each pass, copied by the front's update()
struct CMixerSnapshot
{
	CMixerSnapshot() : Polyphony(0), SourcesInstanceCount(0), PlayingSourcesCount(0), AvailableTracksCount(0),
		UsedTracksCount(0), MutedPlayingSourcesCount(0), MusicEnded(true), EventMusicEnded(true), UserMusicEnded(true), UserMusicPlayed(false),
		UserMusicPosition(0), DeviceChosen(false), GameMusicFade(1.0f), GameGroupFade(1.0f), GameFadeId(0),
		RootEnvironmentCluster(nullptr), RootEnvironmentFx(NLMISC::CStringMapper::emptyId()) { }
	uint Polyphony;
	uint SourcesInstanceCount;
	uint PlayingSourcesCount;
	uint AvailableTracksCount;
	uint UsedTracksCount;
	uint MutedPlayingSourcesCount;
	bool MusicEnded;
	bool EventMusicEnded;
	bool UserMusicEnded;
	bool UserMusicPlayed;
	uint32 UserMusicPosition;
	bool DeviceChosen;
	float GameMusicFade;
	float GameGroupFade;
	uint32 GameFadeId;
	/// The environment fx the background zones chose for the root cluster, which the caller writes into its scene
	NL3D::CCluster *RootEnvironmentCluster;
	NLMISC::TStringId RootEnvironmentFx;
};

/**
 * The sound thread, its engine and what it shares with the caller.
 * A front whose sound thread stalled cannot free it: the thread still runs in it, and may run the commands it took
 * once the driver call returns. The front leaves it on a list in nlsound, which frees it after the thread ended.
 */
class CSoundThread : public NLMISC::IRunnable
{
public:
	explicit CSoundThread(CAudioMixerUser *engine);
	virtual ~CSoundThread() NL_OVERRIDE;

	/// Start the thread on the engine; without it the engine runs on the caller
	void start();
	/// Stop the thread; false when it did not end within the bound (a stalled engine)
	bool stop();
	virtual void run() NL_OVERRIDE;
	virtual void getName(std::string &result) const NL_OVERRIDE { result = "CSoundThread"; }
	/// Publish the engine's state for the caller, on the sound thread, or on the caller without a thread
	void publish();
	/// The last update of a released mixer; a throw in it is only logged, the engine is released all the same
	void lastUpdate();

	CAudioMixerUser *m_Engine;
	NLMISC::IThread *m_Thread;

	NLMISC::CMutex m_QueueMutex;
	CSoundThreadEvent m_WakeSoundThread;
	CSoundThreadEvent m_WakeCaller;
	/// Owned until the thread took them
	std::vector<ISoundCommand *> m_Queue;
	/// Commands posted and commands run, so a synchronous call knows when its command ran
	uint64 m_Posted;
	uint64 m_Done;
	bool m_Quit;
	/// The thread left its loop
	bool m_Finished;
	/// The engine is being initialized: the thread runs only its commands, the caller reads the sound data meanwhile
	NLMISC::CAtomicBool m_Idle;
	/// The thread frees the engine when it ends: the driver made its COM objects on it, which go before its CoUninitialize
	bool m_Release;
	/// The caller gave up on the thread after it made no progress: it runs nothing more
	NLMISC::CAtomicBool m_Failed;
	CMixerSnapshot m_Published;

	/// Copy a block a caller streamed into its engine source, on the sound thread
	static void submitStreamBlock(CSourceState &state, const std::vector<uint8> &block, uint32 stops);

	/// Sources the engine plays for fronts, touched only on the sound thread
	std::vector<TSourceStatePtr> m_EngineSources;

private:
	/// The commands of one pass, deleted after it, whether they ran or not
	std::vector<ISoundCommand *> m_Running;
};

/**
 * The mixer the game holds: records calls as commands for the engine, which runs on one sound thread.
 * With threaded = false (tools that never call update on time) the commands run at once on the caller.
 */
class CAudioMixerFront : public UAudioMixer
{
public:
	/// failed: a stalled engine still runs, so no other can start (one engine and driver per process); every call
	/// gives the no-driver answer until isRestartDue()
	CAudioMixerFront(bool threaded, bool failed);
	virtual ~CAudioMixerFront() NL_OVERRIDE;

	/// Run a command on the sound thread, in call order; the front owns it from the call on
	void post(ISoundCommand *command);
	/// The ms a caller waits for a sound thread that makes no progress before it goes on without the answer: the game
	/// does not stand still for a driver call that hangs
	static const uint CallPatience = 100;

	/// Run a command on the sound thread and wait until it ran; false when the engine failed, or made no progress for
	/// the patience in ms. The thread still runs the command then, in its order, once it goes on: a command owns its
	/// values.
	bool call(ISoundCommand *command, uint patience = CallPatience);
	/// The value a command computes on the sound thread, or failValue when call() came back without it
	template <class T>
	T query(const T &failValue, CQueryCommand<T> *command)
	{
		CUniquePtr<CQueryCommand<T> > owned(command);
		NLMISC::CSmartPtr<CQueryResult<T> > result = new CQueryResult<T>(failValue);
		owned->Result = result;
		if (!call(owned.release()))
			return failValue;
		return result->Value;
	}
	/// Put a front on the dirty list once, flushed before the next command
	void markDirty(CSourceFront *source);
	void markListenerDirty();
	/// The sound thread made no progress for the watchdog time, or no engine could start: sound is off
	bool isFailed() const { return m_Failed; }
	/// The sound thread makes no progress right now: calls come back without an answer, which tells nothing about what
	/// they asked for
	bool isStalled() const { return m_StallTime >= CallPatience; }

	/// The clustered sound, on the caller like the scene it reads, NULL before initClusteredSound
	CClusteredSound *getClusteredSound() { return m_ClusteredSound; }
	/// Send what one clustered sound update changed; the engine applies it in one command
	void sendClusterUpdate(CClusteredSound::CClusterUpdate &update);
	/// Stop the sound thread of every mixer before the process exits (statics must not die under it)
	static void stopAudioThreadsOfAll();

	// UAudioMixer
	virtual void setSamplePath(const std::string &path) NL_OVERRIDE;
	virtual void setSamplePaths(const std::string &wavAssetPath, const std::string &bankBuildPath) NL_OVERRIDE;
	virtual void setPackedSheetOption(const std::string &path, bool update) NL_OVERRIDE;
	virtual void init(uint maxTrack, bool useEax, bool useADPCM, NLMISC::IProgressCallback *progressCallBack, bool autoLoadSample, TDriver driverType, bool forceSoftware, bool manualRolloff) NL_OVERRIDE;
	virtual void initDriver(const std::string &driverName) NL_OVERRIDE;
	virtual void getDevices(std::vector<std::string> &devices) NL_OVERRIDE;
	virtual void initDevice(const std::string &deviceName, const CInitInfo &initInfo, NLMISC::IProgressCallback *progressCallback) NL_OVERRIDE;
	virtual void startInit(const std::string &driverName, const std::string &deviceName, const CInitInfo &initInfo) NL_OVERRIDE;
	virtual bool isStarting() NL_OVERRIDE;
	virtual TDriver getCurrentDriver() const NL_OVERRIDE;
	virtual std::string getCurrentDeviceName() const NL_OVERRIDE;
	virtual bool isDeviceChosen() const NL_OVERRIDE;
	virtual void initClusteredSound(NL3D::UScene *uscene, float minGain, float maxDistance, float portalInterpolate) NL_OVERRIDE;
	virtual void initClusteredSound(NL3D::CScene *scene, float minGain, float maxDistance, float portalInterpolate) NL_OVERRIDE;
	virtual void setPriorityReserve(TSoundPriority priorityChannel, uint reserve) NL_OVERRIDE;
	virtual void setLowWaterMark(uint value) NL_OVERRIDE;
	virtual void changeMaxTrack(uint maxTrack) NL_OVERRIDE;
	virtual void reset() NL_OVERRIDE;
	virtual uint32 loadSampleBank(bool async, const std::string &filename, std::vector<std::string> *notfoundfiles) NL_OVERRIDE;
	virtual bool unloadSampleBank(const std::string &filename) NL_OVERRIDE;
	virtual void reloadSampleBanks(bool async) NL_OVERRIDE;
	virtual uint32 getLoadedSampleSize() NL_OVERRIDE;
	virtual void getLoadedSampleBankInfo(std::vector<std::pair<std::string, uint> > &result) NL_OVERRIDE;
	virtual TSoundId getSoundId(const NLMISC::TStringId &name) NL_OVERRIDE;
	virtual UGroupController *getGroupController(const std::string &path) NL_OVERRIDE;
	virtual USource *createSource(const NLMISC::TStringId &name, bool spawn, TSpawnEndCallback cb, void *callbackUserParam, NL3D::CCluster *cluster, CSoundContext *context, UGroupController *groupController) NL_OVERRIDE;
	virtual USource *createSource(TSoundId id, bool spawn, TSpawnEndCallback cb, void *callbackUserParam, NL3D::CCluster *cluster, CSoundContext *context, UGroupController *groupController) NL_OVERRIDE;
	virtual void setListenerPos(const NLMISC::CVector &pos) NL_OVERRIDE;
	virtual UListener *getListener() NL_OVERRIDE { return &m_Listener; }
	virtual void update() NL_OVERRIDE;
	virtual void getSoundNames(std::vector<NLMISC::TStringId> &names) const NL_OVERRIDE;
	virtual uint getPolyphony() const NL_OVERRIDE;
	virtual uint getSourcesInstanceCount() const NL_OVERRIDE;
	virtual uint getPlayingSourcesCount() const NL_OVERRIDE;
	virtual uint getAvailableTracksCount() const NL_OVERRIDE;
	virtual uint getUsedTracksCount() const NL_OVERRIDE;
	virtual uint getMutedPlayingSourcesCount() const NL_OVERRIDE;
	virtual std::string getSourcesStats() const NL_OVERRIDE;
	virtual void getPlayingSoundsPos(bool virtualPos, std::vector<std::pair<bool, NLMISC::CVector> > &pos) NL_OVERRIDE;
	virtual void writeProfile(std::string &out) NL_OVERRIDE;
	virtual void setBackgroundFlagName(uint flagIndex, const std::string &flagName) NL_OVERRIDE;
	virtual void setBackgroundFlagShortName(uint flagIndex, const std::string &flagShortName) NL_OVERRIDE;
	virtual const std::string &getBackgroundFlagName(uint flagIndex) NL_OVERRIDE;
	virtual const std::string &getBackgroundFlagShortName(uint flagIndex) NL_OVERRIDE;
	virtual void setBackgroundFlags(const TBackgroundFlags &backgroundFlags) NL_OVERRIDE;
	virtual const TBackgroundFlags &getBackgroundFlags() NL_OVERRIDE { return m_BackgroundFlags; }
	virtual void setBackgroundFilterFades(const TBackgroundFilterFades &backgroundFilterFades) NL_OVERRIDE;
	virtual const TBackgroundFilterFades &getBackgroundFilterFades() NL_OVERRIDE { return m_BackgroundFilterFades; }
	virtual void loadBackgroundAudioFromPrimitives(const NLLIGO::IPrimitive &audioRoot) NL_OVERRIDE;
	virtual void loadBackgroundSound(const std::string &continent, NLLIGO::CLigoConfig &config) NL_OVERRIDE;
	virtual void playBackgroundSound() NL_OVERRIDE;
	virtual void stopBackgroundSound() NL_OVERRIDE;
	virtual void setUserVar(NLMISC::TStringId varName, float value) NL_OVERRIDE;
	virtual float getUserVar(NLMISC::TStringId varName) NL_OVERRIDE;
	virtual void startDriverBench() NL_OVERRIDE;
	virtual void endDriverBench() NL_OVERRIDE;
	virtual void displayDriverBench(NLMISC::CLog *log) NL_OVERRIDE;
	virtual bool playMusic(const std::string &fileName, uint xFadeTime, bool async, bool loop) NL_OVERRIDE;
	virtual void stopMusic(uint xFadeTime) NL_OVERRIDE;
	virtual bool isMusicEnded() NL_OVERRIDE;
	virtual void setMusicVolume(float gain) NL_OVERRIDE;
	virtual void enableBackgroundMusic(bool enable) NL_OVERRIDE;
	virtual void enableBackgroundMusicTimeConstraint(bool enable) NL_OVERRIDE;
	virtual bool playEventMusic(const std::string &fileName, uint xFadeTime, bool async, bool loop) NL_OVERRIDE;
	virtual void stopEventMusic(uint xFadeTime) NL_OVERRIDE;
	virtual void setEventMusicVolume(float gain) NL_OVERRIDE;
	virtual bool isEventMusicEnded() NL_OVERRIDE;
	virtual void getMusicExtensions(std::vector<std::string> &extensions) NL_OVERRIDE;
	virtual bool playUserMusic(const std::string &fileName, bool loop, uint32 startPosition, bool paused) NL_OVERRIDE;
	virtual void stopUserMusic() NL_OVERRIDE;
	virtual void pauseUserMusic() NL_OVERRIDE;
	virtual void resumeUserMusic() NL_OVERRIDE;
	virtual bool isUserMusicEnded() NL_OVERRIDE;
	virtual void setUserMusicVolume(float gain) NL_OVERRIDE;
	virtual uint32 getUserMusicPosition() NL_OVERRIDE;
	virtual bool hasUserMusicPlayed() NL_OVERRIDE;
	virtual uint32 fadeGameSound(float musicTarget, UGroupController *group, float groupTarget, uint timeMs) NL_OVERRIDE;
	virtual uint32 getGameFade(float &music, float &group) NL_OVERRIDE;
	virtual bool isRestartDue() NL_OVERRIDE;
	virtual void setCloseInBackground(bool closeInBackground) NL_OVERRIDE { m_CloseInBackground = closeInBackground; }

private:
	friend class CSourceFront;
	friend class CListenerFront;

	/// The sound, or its name for the engine to look up in the same wait
	USource *createFront(TSoundId sound, const NLMISC::TStringId &name, bool spawn, TSpawnEndCallback cb, void *callbackUserParam, NL3D::CCluster *cluster, CSoundContext *context, UGroupController *groupController);
	/// Flush every dirty front and the listener into the queue, in the order they became dirty
	void flushDirty();
	/// Start the sound thread, before the driver: the driver and its device live on it
	void startThread();
	/// Let the thread run only commands until the init ended; false when the engine failed
	bool holdEngine();
	/// Make the engine of a front made while an earlier sound thread still ran; false while one runs
	bool makeEngine();
	/// A setter that the engine needs before its init: kept until the engine is made, when an earlier thread still runs
	void callBeforeEngine(ISoundCommand *command);
	/// Run an init step on the sound thread; what it throws is thrown again on the caller. False when the engine failed.
	bool runInitStep(ISoundCommand *step);
	/// Whether the music plays; path is empty for a file that is not there
	bool queryPlay(const std::string &path, CQueryCommand<bool> *command);
	/// Load the sound data on the caller and preload the sample banks on the engine; false when the engine failed. later:
	/// takes the names of these banks instead of loading them
	bool initBanks(NLMISC::IProgressCallback *progressCallback, std::vector<std::string> *later);
	/// The end of an init whose device opened: the sound data, the driver for the getter, the engine's first pass
	/// wait: the preload banks are loaded when it returns; else the sound thread loads them beside the caller
	void endInit(NLMISC::IProgressCallback *progressCallback, bool wait);
	/// True while commands run on the caller: before init ends, without a thread, after the thread stopped
	bool isInline() const { return m_SoundThread->m_Thread == nullptr; }
	/// The watchdog: false once the sound thread made no progress for the stall time, then the engine is failed
	bool checkProgress();
	/// Give up on the sound thread: sound off, every wait ends, the spawned fronts end at the next update()
	void fail();
	/// Call the spawn end callbacks and free the ended spawned fronts, on the caller
	void deliverEnded();
	/// Free every remaining front, as the engine's reset does with its sources
	void releaseFronts();
	/// Take the background flags the engine read from its mixer config, before the thread runs
	void readBackgroundFlags();

	bool m_Threaded;
	/// NULL for a front made while an earlier sound thread still ran, until makeEngine()
	CSoundThread *m_SoundThread;
	/// Also set while startInit() opens the device: the front answers without the engine and waits for nothing
	bool m_Failed;
	/// startInit() opens the device until the thread did the command of this ticket, which keeps what it throws here
	bool m_Starting;
	uint64 m_StartTicket;
	NLMISC::CSmartPtr<CInitError> m_StartError;
	/// What startInit() opens once the earlier sound thread ended, on a front made while it ran
	std::string m_StartDriver;
	std::string m_StartDevice;
	CInitInfo m_StartInfo;
	/// The setters of callBeforeEngine(), run on the engine when it is made
	std::vector<ISoundCommand *> m_EarlyCommands;
	/// The engine's progress count as the watchdog saw it last, the ms it has not changed since, and when it looked
	uint32 m_SeenProgress;
	uint32 m_StallTime;
	NLMISC::TTime m_LastCheck;

	CMixerSnapshot m_Snapshot;
	/// The last music asked for without an answer: until its command ran, the published music state is the one before it
	uint64 m_PlayTicket;
	CListenerFront m_Listener;
	bool m_ListenerDirty;
	std::vector<CSourceFront *> m_Dirty;
	std::map<uint64, CSourceFront *> m_Fronts;
	/// By path. One handed out while the engine failed or opened its device reaches the engine once it is asked for again
	std::map<std::string, CGroupControllerFront *> m_GroupControllers;
	uint64 m_NextId;
	uint32 m_GameFadeId;
	std::string m_BackgroundFlagNames[TBackgroundFlags::NB_BACKGROUND_FLAGS];
	std::string m_BackgroundFlagShortNames[TBackgroundFlags::NB_BACKGROUND_FLAGS];
	TBackgroundFlags m_BackgroundFlags;
	TBackgroundFilterFades m_BackgroundFilterFades;
	bool m_BackgroundMusicTimeConstraint;
	/// What the driver of the engine has of the init info, for the clustered sound
	bool m_UseOcclusionObstruction;
	bool m_UseReverb;
	/// The background sound was asked to play, which the client does each frame; the engine's reset stops it
	bool m_BackgroundPlaying;
	/// Driver chosen at init, read by the getter
	TDriver m_Driver;
	CClusteredSound *m_ClusteredSound;
	/// The packed sheet option, for the sound_group sheets the clustered sound loads on the caller
	std::string m_PackedSheetPath;
	bool m_PackedSheetUpdate;
	/// The delete does not wait for the thread to free the engine and close the device
	bool m_CloseInBackground;
};

} // NLSOUND

#endif // NL_AUDIO_MIXER_FRONT_H

/* end of file */
