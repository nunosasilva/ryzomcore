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

#ifndef NLSOUND_SOUND_DRIVER_XAUDIO2_H //todo: support MAKEINTRESOURCE for music files?
#define NLSOUND_SOUND_DRIVER_XAUDIO2_H

#include "nel/misc/atomic.h"
#include "nel/misc/time_nl.h"

// Project includes
#include "source_xaudio2.h"
#include "buffer_xaudio2.h"
//#include "music_channel_xaudio2.h"

namespace NLSOUND {
	class IListener;
	class ISource;
	class IMusicChannel;
	class IBuffer;
	class CListenerXAudio2;
	class CSampleVoiceXAudio2;
	class CMusicChannelXAudio2;
	class CEffectXAudio2;

/// The functions of xaudio2_9.dll, which the driver loads at run time: where it is missing (before Windows 10) the
/// driver cannot be made, the program still starts.
struct CXAudio2Dll
{
	typedef HRESULT (WINAPI *TCreateWithVersionInfo)(IXAudio2 **xaudio2, UINT32 flags, XAUDIO2_PROCESSOR processor, DWORD ntddiVersion);
	typedef HRESULT (WINAPI *TCreate)(IXAudio2 **xaudio2, UINT32 flags, XAUDIO2_PROCESSOR processor);
	typedef HRESULT (WINAPI *TCreateReverb)(IUnknown **apo);
	typedef HRESULT (__cdecl *TInitialize3D)(UINT32 speakerChannelMask, FLOAT32 speedOfSound, X3DAUDIO_HANDLE instance);
	typedef void (__cdecl *TCalculate3D)(const X3DAUDIO_HANDLE instance, const X3DAUDIO_LISTENER *listener,
		const X3DAUDIO_EMITTER *emitter, UINT32 flags, X3DAUDIO_DSP_SETTINGS *dspSettings);

	/// The newer creation export, the older one when the DLL has only that
	TCreateWithVersionInfo CreateWithVersionInfo;
	TCreate Create;
	TCreateReverb CreateReverb;
	TInitialize3D Initialize3D;
	TCalculate3D Calculate3D;

	/// The functions, NULL when the DLL or one of them is missing. Loaded by the first call; the DLL is never freed,
	/// the threads of XAudio2 may run on after the engine is released.
	static const CXAudio2Dll *get();
	HRESULT createEngine(IXAudio2 **xaudio2) const;

private:
	bool load();
};

/// Takes the critical error of the engine it is registered with. It runs on the thread of the engine and only
/// leaves word for the sound thread.
class CEngineCallbackXAudio2 : public IXAudio2EngineCallback
{
public:
	/// The error once the engine had a critical one, 0 before: its device is gone, it plays nothing more.
	NLMISC::CAtomicInt CriticalError;

	void STDMETHODCALLTYPE OnProcessingPassStart() { }
	void STDMETHODCALLTYPE OnProcessingPassEnd() { }
	// an error is a failure code, never 0
	void STDMETHODCALLTYPE OnCriticalError(HRESULT error) { CriticalError.store((int)error); }
};

/// Takes the device changes Windows tells, on a thread of its audio service, and only leaves word for the sound
/// thread. A COM object: the enumerator it is registered with holds references.
class CDeviceNotifierXAudio2 : public IMMNotificationClient
{
public:
	/// 1 when the default output device changed.
	NLMISC::CAtomicInt DefaultDeviceChanged;
	/// 1 when an output device was added or became active.
	NLMISC::CAtomicInt DeviceAdded;

	CDeviceNotifierXAudio2() : DefaultDeviceChanged(0), DeviceAdded(0), m_References(1) { }

	ULONG STDMETHODCALLTYPE AddRef();
	ULONG STDMETHODCALLTYPE Release();
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **object);
	HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR deviceId);
	HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR deviceId);
	HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR deviceId) { nlunreferenced(deviceId); return S_OK; }
	HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR deviceId, DWORD newState);
	HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR deviceId, const PROPERTYKEY key) { nlunreferenced(deviceId); nlunreferenced(key); return S_OK; }

private:
	LONG m_References;
};

/**
 * \brief CSoundDriverXAudio2
 * \date 2008-08-20 10:52GMT
 * \author Jan Boon (Kaetemi)
 * CSoundDriverXAudio2 is an implementation of the ISoundDriver interface to run on XAudio2.
 */
class CSoundDriverXAudio2 : public ISoundDriver, public NLMISC::CManualSingleton<CSoundDriverXAudio2>
{
protected:
	// pointers
	/// Pointer to XAudio2.
	IXAudio2 *_XAudio2;
	/// Pointer to XAudio2 Mastering Voice.
	IXAudio2MasteringVoice *_MasteringVoice;
	/// The name of the device the mastering voice is on
	std::string m_DeviceName;
	/// The device that initDevice was asked by its name and found. Empty when the default device is in use.
	std::string m_ChosenDevice;
	/// The DeviceID of the device the mastering voice is on
	std::wstring m_DeviceId;
	/// The callback of _XAudio2, made and deleted with it.
	CEngineCallbackXAudio2 *m_EngineCallback;
	/// Device enumerator of Windows, made with the driver: the devices are listed and opened by their id. The notifier
	/// registered with it is NULL when the registration failed: only a lost device is handled then.
	IMMDeviceEnumerator *m_DeviceEnumerator;
	CDeviceNotifierXAudio2 *m_DeviceNotifier;
	/// The output device is lost, as updateDevice found it; the streaming sources read it through isAudioDeviceLost
	NLMISC::CAtomicBool m_DeviceLost;
	/// The default device changed and the output is not on it yet
	bool m_DefaultDeviceChanged;
	/// Attempts left to make at the short interval
	uint m_ReopenAttempts;
	/// Time of the last attempt, 0 to make the next one at once
	NLMISC::TTime m_ReopenTime;
	/// Number of times the sources were moved to another engine, read by the streaming sources
	NLMISC::CAtomicInt m_DeviceLossCount;

	// system vars
	/// If XAudio2 is fully initialized.
	bool _SoundDriverOk;
	/// If CoInitializeEx has been called.
	bool _CoInitOk;
	/// The thread that called CoInitializeEx, the only one that may uninitialize it.
	size_t _CoInitThread;
	/// Empty 3D Listener.
	X3DAUDIO_LISTENER _EmptyListener;
	/// Listener created by client code.
	CListenerXAudio2 *_Listener;
	/// Array with the allocated buffers created by client code.
	std::set<CBufferXAudio2 *> _Buffers;
	/// Array with the allocated sources created by client code.
	std::set<CSourceXAudio2 *> _Sources;
	/// Array with the allocated effects created by client code.
	std::set<CEffectXAudio2 *> _Effects;
	/// Initialization Handle of X3DAudio.
	X3DAUDIO_HANDLE _X3DAudioHandle; //I
	/// Operation set counter
	uint32 _OperationSetCounter;

	// performance stats
	uint _PerformancePCMBufferSize;
	uint _PerformanceADPCMBufferSize;
	uint _PerformanceSourcePlayCounter;
	uint _PerformanceCommit3DCounter;
	
	// user init vars
	/// Driver options
	TSoundOptions _Options;
	
public:
	/// (Internal) Constructor for CSoundDriverXAudio2.
	CSoundDriverXAudio2(ISoundDriver::IStringMapperProvider *stringMapper);
	/// (Internal) Destructor for CSoundDriverXAudio2.
	virtual ~CSoundDriverXAudio2();
	/// (Internal) Release all resources owned by CSoundDriverXAudio2.
	void release();

	/// (Internal) Register a data buffer with the performance counters.
	inline void performanceRegisterBuffer(IBuffer::TBufferFormat bufferFormat, uint size) 
	{ 
		switch (bufferFormat)
		{
		case IBuffer::FormatPcm: _PerformancePCMBufferSize += size; break;
		case IBuffer::FormatDviAdpcm: _PerformanceADPCMBufferSize += size; break;
		}
	}
	/// (Internal) Remove a data buffer from the performance counters.
	inline void performanceUnregisterBuffer(IBuffer::TBufferFormat bufferFormat, uint size) 
	{ 
		switch (bufferFormat)
		{
		case IBuffer::FormatPcm: _PerformancePCMBufferSize -= size; break;
		case IBuffer::FormatDviAdpcm: _PerformanceADPCMBufferSize -= size; break;
		}
	}
	/// (Internal) Increase the source play counter by one.
	inline void performanceIncreaseSourcePlayCounter() { ++_PerformanceSourcePlayCounter; }
	/// (Internal) Increase the commit 3d counter by one.
	inline void performanceIncreaseCommit3DCounter() { ++_PerformanceCommit3DCounter; }
	
	/// (Internal) Initialize uninitialized sources with this format (so xaudio2 voices don't need to be created at runtime)
	void initSourcesFormat(IBuffer::TBufferFormat bufferFormat, uint8 channels, uint8 bitsPerSample);
	
	/// (Internal) Returns the listener for this driver.
	inline CListenerXAudio2 *getListener() { return _Listener; }
	/// (Internal) Returns the XAudio2 interface.
	inline IXAudio2 *getXAudio2() { return _XAudio2; }
	/// (Internal) Returns the XAudio2 Mastering Voice interface.
	inline IXAudio2MasteringVoice *getMasteringVoice() { return _MasteringVoice; }
	/// (Internal) Returns the handle to X3DAudio.
	inline X3DAUDIO_HANDLE &getX3DAudio() { return _X3DAudioHandle; }
	/// (Internal) Returns an X3DAudio listener at 0 position.
	inline X3DAUDIO_LISTENER *getEmptyListener() { return &_EmptyListener; }
	/// (Internal) Returns if EAX is enabled.
	inline bool useReverb() { return getOption(OptionReverbEffect); }
	/// (Internal) Returns a unique operation set id.
	inline uint32 getUniqueOperationSet() { return ++_OperationSetCounter; }
	
	/// (Internal) Create an XAudio2 source voice of the specified format.
	IXAudio2SourceVoice *createSourceVoice(IBuffer::TBufferFormat bufferFormat, uint8 channels, uint8 bitsPerSample, IXAudio2VoiceCallback *callback);
	/// (Internal) Destroy an XAudio2 source voice.
	void destroySourceVoice(IXAudio2SourceVoice *sourceVoice);

	/// Return a list of available devices for the user. The value at index 0 is empty, and is used for automatic device selection.
	virtual void getDevices(std::vector<std::string> &devices);
	/// Initialize the driver with a user selected device. If device.empty(), the default or most appropriate device is used.
	virtual void initDevice(const std::string &device, TSoundOptions options);
	/// The device that is open, by its name of getDevices().
	virtual std::string getDeviceName() const { return m_DeviceName; }
	virtual bool isDeviceChosen() const { return !m_ChosenDevice.empty(); }
	/// True from the critical error of the engine until the sources are on a new one.
	virtual bool isAudioDeviceLost() const { return m_DeviceLost || (m_EngineCallback && m_EngineCallback->CriticalError.load() != 0); }
	virtual uint32 getAudioDeviceLossCount() const { return (uint32)m_DeviceLossCount.load(); }

	/// (Internal) The id and name of the default output device. False when there is none.
	bool getDefaultDevice(std::wstring &deviceId, std::string &deviceName);
	/// (Internal) The id of the first output device of that name. False when there is none.
	bool findDevice(const std::string &deviceName, std::wstring &deviceId);
	/// (Internal) Make a mastering voice on a device of an engine. NULL on failure.
	IXAudio2MasteringVoice *createMasteringVoice(IXAudio2 *xaudio2, const std::wstring &deviceId);
	/// (Internal) Find a lost device and a new default device, and move to another device when that is due.
	void updateDevice();
	/// (Internal) Move the output to the default device on a new engine. False when it cannot be done now: what plays stays.
	bool switchDevice();

	/// Return options that are enabled (including those that cannot be disabled on this driver).
	virtual TSoundOptions getOptions();
	/// Return if an option is enabled (including those that cannot be disabled on this driver).
	virtual bool getOption(TSoundOptions option);
	
	/// Create the listener instance
	virtual	IListener *createListener();
	/// Create a source, destroy with delete
	virtual	ISource *createSource();
	/// Create a sound buffer, destroy with delete
	virtual	IBuffer *createBuffer();
	/// Create a reverb effect
	virtual IReverbEffect *createReverbEffect();
	/// Return the maximum number of sources that can created
	virtual uint countMaxSources();
	/// Return the maximum number of effects that can be created
	virtual uint countMaxEffects();
	
	/// Commit all the changes made to 3D settings of listener and sources.
	virtual void commit3DChanges();
	
	/// Write information about the driver to the output stream.
	virtual void writeProfile(std::string& out) ;
	
	/// Does not create a sound loader... that's really awesome but what does it do?
	virtual void startBench();
	virtual void endBench();
	virtual void displayBench(NLMISC::CLog *log);

	/// Get audio/container extensions that are supported natively by the driver implementation.
	virtual void getMusicExtensions(std::vector<std::string> & /* extensions */) const { }
	/// Return if a music extension is supported by the driver's music channel.
	virtual bool isMusicExtensionSupported(const std::string & /* extension */) const { return false; }
	
	/// (Internal) Remove a buffer (should be called by the destructor of the buffer class).
	void removeBuffer(CBufferXAudio2 *buffer);	
	/// (Internal) Remove a source (should be called by the destructor of the source class).
	void removeSource(CSourceXAudio2 *source);
	/// (Internal) Remove the listener (should be called by the destructor of the listener class)
	inline void removeListener(CListenerXAudio2 *listener) { nlassert(_Listener == listener); _Listener = NULL; }
	/// (Internal) Remove an effect (should be called by the destructor of the effect class)
	void removeEffect(CEffectXAudio2 *effect);

}; /* class CSoundDriverXAudio2 */

} /* namespace NLSOUND */

#endif /* #ifndef NLSOUND_SOUND_DRIVER_XAUDIO2_H */

/* end of file */
