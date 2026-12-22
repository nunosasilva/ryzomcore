// NeL - MMORPG Framework <http://dev.ryzom.com/projects/nel/>
// Copyright (C) 2008-2014  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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
#include "listener_xaudio2.h"
#include "source_xaudio2.h"
#include "effect_xaudio2.h"
#include "sound_driver_xaudio2.h"

// PKEY_Device_FriendlyName is defined in this file
#include <initguid.h>
#include <functiondiscoverykeys_devpkey.h>

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

using namespace std;
using namespace NLMISC;

/// Sample rate for master voice (device).
/// Default (0) under windows is 44100 (CD) or 48000 (DVD). 
/// Note 1: OpenAL driver uses 22050 at the moment.
/// Note 2: 44100 seems to be the optimal value here.
//#define NLSOUND_XAUDIO2_MASTER_SAMPLE_RATE 44100
#define NLSOUND_XAUDIO2_MASTER_SAMPLE_RATE XAUDIO2_DEFAULT_SAMPLERATE

namespace NLSOUND {

// ******************************************************************

#ifndef NL_STATIC
class CSoundDriverXAudio2NelLibrary : public NLMISC::INelLibrary { 
	void onLibraryLoaded(bool /* firstTime */) { } 
	void onLibraryUnloaded(bool /* lastTime */) { }  
};
NLMISC_DECL_PURE_LIB(CSoundDriverXAudio2NelLibrary)

HINSTANCE CSoundDriverXAudio2DllHandle = NULL;
BOOL WINAPI DllMain(HANDLE hModule, DWORD /* ul_reason_for_call */, LPVOID /* lpReserved */)
{
	CSoundDriverXAudio2DllHandle = (HINSTANCE)hModule;
	return TRUE;
}
#endif /* #ifndef NL_STATIC */

// ***************************************************************************

#ifndef NL_STATIC
#ifdef NL_COMP_MINGW
extern "C" {
#endif
#endif

// ***************************************************************************

#ifdef NL_STATIC
ISoundDriver* createISoundDriverInstanceXAudio2
#else
__declspec(dllexport) ISoundDriver *NLSOUND_createISoundDriverInstance
#endif
	(ISoundDriver::IStringMapperProvider *stringMapper)
{
	return new CSoundDriverXAudio2(stringMapper);
}

// ******************************************************************

#ifdef NL_STATIC
uint32 interfaceVersionXAudio2()
#else
__declspec(dllexport) uint32 NLSOUND_interfaceVersion()
#endif
{
	return ISoundDriver::InterfaceVersion;
}

// ******************************************************************

#ifdef NL_STATIC
void outputProfileXAudio2
#else
__declspec(dllexport) void NLSOUND_outputProfile
#endif
	(string &out)
{
	CSoundDriverXAudio2::getInstance()->writeProfile(out);
}

// ******************************************************************

#ifdef NL_STATIC
ISoundDriver::TDriver getDriverTypeXAudio2()
#else
__declspec(dllexport) ISoundDriver::TDriver NLSOUND_getDriverType()
#endif
{
	return ISoundDriver::DriverXAudio2;
}

// ******************************************************************

#ifndef NL_STATIC
#ifdef NL_COMP_MINGW
}
#endif
#endif

// ******************************************************************

#ifdef NL_DEBUG

/// Set by a command, applied by the sound thread, which can replace the engine at any time:
/// 0 for none, else the configuration below to apply
enum { DebugConfigurationNone, DebugConfigurationDisabled, DebugConfigurationHeavy };
static CAtomicInt s_DebugConfiguration;

static XAUDIO2_DEBUG_CONFIGURATION NLSOUND_XAUDIO2_DEBUG_CONFIGURATION_DISABLED = {
  0, 0, true, true, true, true
};

NLMISC_CATEGORISED_COMMAND(nel, xa2DebugDisable, "", "")
{
	human; quiet; log; args; rawCommandString;
	s_DebugConfiguration = DebugConfigurationDisabled;
	return true;
}

static XAUDIO2_DEBUG_CONFIGURATION NLSOUND_XAUDIO2_DEBUG_CONFIGURATION_HEAVY = {
	(UINT32)(~XAUDIO2_LOG_FUNC_CALLS & ~XAUDIO2_LOG_LOCKS & ~XAUDIO2_LOG_MEMORY), 0, true, true, true, true
};

NLMISC_CATEGORISED_COMMAND(nel, xa2DebugHeavy, "", "")
{
	human; quiet; log; args; rawCommandString;
	s_DebugConfiguration = DebugConfigurationHeavy;
	return true;
}

#endif /* NL_DEBUG */

// ******************************************************************

const CXAudio2Dll *CXAudio2Dll::get()
{
	// a failed load stays failed: no second attempt and no second warning for every driver made; threads may ask at
	// once, the function-local statics are safe there because the Windows 10 SDK this driver needs (nel.cmake) is
	// for MSVC 2015 and later, which initialise them thread-safe
	static CXAudio2Dll dll;
	static bool loaded = dll.load();
	return loaded ? &dll : NULL;
}

bool CXAudio2Dll::load()
{
	// the copy of the system only, never one next to the program
	wchar_t directory[MAX_PATH];
	UINT length = GetSystemDirectoryW(directory, MAX_PATH);
	if (!length || length >= MAX_PATH)
		return false;
	NLMISC::CLibrary library;
	// without ownership the library is not freed with the CLibrary
	if (!library.loadLibrary(wideToUtf8(directory) + "\\xaudio2_9.dll", false, false, false))
		return false;
	CreateWithVersionInfo = (TCreateWithVersionInfo)library.getSymbolAddress("XAudio2CreateWithVersionInfo");
	Create = (TCreate)library.getSymbolAddress("XAudio2Create");
	CreateReverb = (TCreateReverb)library.getSymbolAddress("CreateAudioReverb");
	Initialize3D = (TInitialize3D)library.getSymbolAddress("X3DAudioInitialize");
	Calculate3D = (TCalculate3D)library.getSymbolAddress("X3DAudioCalculate");
	return (CreateWithVersionInfo || Create) && CreateReverb && Initialize3D && Calculate3D;
}

HRESULT CXAudio2Dll::createEngine(IXAudio2 **xaudio2) const
{
	// the version the SDK's XAudio2Create passes
	if (CreateWithVersionInfo)
		return CreateWithVersionInfo(xaudio2, 0, XAUDIO2_DEFAULT_PROCESSOR, NTDDI_VERSION);
	return Create(xaudio2, 0, XAUDIO2_DEFAULT_PROCESSOR);
}

// ******************************************************************

CSoundDriverXAudio2::CSoundDriverXAudio2(ISoundDriver::IStringMapperProvider * /* stringMapper */)
	: _XAudio2(NULL), _MasteringVoice(NULL), m_EngineCallback(NULL), m_DeviceEnumerator(NULL), m_DeviceNotifier(NULL),
	m_DeviceLost(false), m_DefaultDeviceChanged(false), m_ReopenAttempts(0), m_ReopenTime(0), m_DeviceLossCount(0), _Listener(NULL),
	_SoundDriverOk(false), _CoInitOk(false), _CoInitThread(0), _OperationSetCounter(65536),
	_PerformanceCommit3DCounter(0), _PerformanceADPCMBufferSize(0), 
	_PerformancePCMBufferSize(0), _PerformanceSourcePlayCounter(0)
{
	nlwarning(NLSOUND_XAUDIO2_PREFIX "Creating CSoundDriverXAudio2");
	nlcrashdbg(6524326, "driver created, thread=%u", (unsigned int)getThreadId());

	memset(&_X3DAudioHandle, 0, sizeof(_X3DAudioHandle));
	memset(&_EmptyListener, 0, sizeof(_EmptyListener));

	_EmptyListener.OrientFront.x = 0.0f;
	_EmptyListener.OrientFront.y = 0.0f;
	_EmptyListener.OrientFront.z = 1.0f;
	_EmptyListener.OrientTop.x = 0.0f;
	_EmptyListener.OrientTop.y = 1.0f;
	_EmptyListener.OrientTop.z = 0.0f;
	_EmptyListener.Position.x = 0.0f;
	_EmptyListener.Position.y = 0.0f;
	_EmptyListener.Position.z = 0.0f;
	_EmptyListener.Velocity.x = 0.0f;
	_EmptyListener.Velocity.y = 0.0f;
	_EmptyListener.Velocity.z = 0.0f;	
	
	HRESULT hr;

	// before anything that would have to be undone
	const CXAudio2Dll *dll = CXAudio2Dll::get();
	if (!dll)
		throw ESoundDriver(NLSOUND_XAUDIO2_PREFIX "XAudio2 2.9 needs Windows 10 (xaudio2_9.dll not found)");

	// Windows
#ifdef NL_OS_WINDOWS // CoInitializeEx not on xbox, lol
	hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
	if (hr == RPC_E_CHANGED_MODE) { nlwarning(NLSOUND_XAUDIO2_PREFIX "CoInitializeEx COINIT_APARTMENTTHREADED"); hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED); }
	_CoInitOk = (hr == S_OK) || (hr == S_FALSE);
	_CoInitThread = getThreadId();
	if (!_CoInitOk) { release(); throw ESoundDriver(NLSOUND_XAUDIO2_PREFIX "FAILED CoInitializeEx"); return; }
#endif

	// XAudio2
	const char *failure = NULL;
	if (FAILED(hr = dll->createEngine(&_XAudio2)))
	{
		failure = NLSOUND_XAUDIO2_PREFIX "XAudio2 failed to initialize";
	}
	else
	{
		m_EngineCallback = new CEngineCallbackXAudio2();
		// without it a lost device goes unnoticed
		if (FAILED(hr = _XAudio2->RegisterForCallbacks(m_EngineCallback)))
			failure = NLSOUND_XAUDIO2_PREFIX "FAILED RegisterForCallbacks";
		// the devices are listed and opened by their id, also before initDevice
		else if (FAILED(hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void **)&m_DeviceEnumerator)))
		{
			m_DeviceEnumerator = NULL;
			failure = NLSOUND_XAUDIO2_PREFIX "FAILED CoCreateInstance MMDeviceEnumerator";
		}
	}
	if (failure)
	{
		release();
#ifdef NL_OS_WINDOWS
		// a constructor that throws runs no destructor
		CoUninitialize();
		_CoInitOk = false;
#endif
		throw ESoundDriver(std::string(failure));
	}
}

CSoundDriverXAudio2::~CSoundDriverXAudio2()
{
	release();
	
	// Windows
#ifdef NL_OS_WINDOWS
	// a stalled sound thread frees the driver the caller made: the caller's COM stays as it is
	if (_CoInitOk && _CoInitThread == getThreadId()) CoUninitialize();
	_CoInitOk = false;
#else
	nlassert(!_CoInitOk);
#endif
	
	nlinfo(NLSOUND_XAUDIO2_PREFIX "Destroying CSoundDriverXAudio2");
}

#define NLSOUND_XAUDIO2_RELEASE(pointer) if (_SoundDriverOk) nlassert(pointer); \
	/*if (pointer) {*/ delete pointer; pointer = NULL; /*}*/
#define NLSOUND_XAUDIO2_RELEASE_EX(pointer, command) if (_SoundDriverOk) nlassert(pointer); \
	if (pointer) { command; pointer = NULL; }

void CSoundDriverXAudio2::release()
{
	nlinfo(NLSOUND_XAUDIO2_PREFIX "Releasing CSoundDriverXAudio2");

	// WARNING: Only internal resources are released here,
	// the created instances must still be released by the user!

	// before CoUninitialize, which the destructor calls next
	if (m_DeviceNotifier)
	{
		m_DeviceEnumerator->UnregisterEndpointNotificationCallback(m_DeviceNotifier);
		m_DeviceNotifier->Release();
		m_DeviceNotifier = NULL;
	}
	if (m_DeviceEnumerator) { m_DeviceEnumerator->Release(); m_DeviceEnumerator = NULL; }

	// Release internal resources of all remaining ISource instances
	if (!_Sources.empty())
	{
		nlwarning(NLSOUND_XAUDIO2_PREFIX "_Sources.size(): '%u'", (uint32)_Sources.size());
		set<CSourceXAudio2 *>::iterator it(_Sources.begin()), end(_Sources.end());
		for (; it != end; ++it) (*it)->release();
		_Sources.clear();
	}
	// Release internal resources of all remaining IBuffer instances
	if (!_Buffers.empty())
	{
		nlwarning(NLSOUND_XAUDIO2_PREFIX "_Buffers.size(): '%u'", (uint32)_Buffers.size());
		// release() erases the buffer from _Buffers
		set<CBufferXAudio2 *>::iterator it(_Buffers.begin()), end(_Buffers.end());
		while (it != end) (*it++)->release();
		_Buffers.clear();
	}
	// Release internal resources of all remaining IEffect instances
	if (!_Effects.empty())
	{
		nlwarning(NLSOUND_XAUDIO2_PREFIX "_Effects.size(): '%u'", (uint32)_Effects.size());
		set<CEffectXAudio2 *>::iterator it(_Effects.begin()), end(_Effects.end());
		for (; it != end; ++it) (*it)->release();
		_Effects.clear();
	}
	// Release internal resources of the IListener instance
	if (_Listener) { nlwarning(NLSOUND_XAUDIO2_PREFIX "_Listener: !NULL"); _Listener->release(); _Listener = NULL; }
	
	// XAudio2
	NLSOUND_XAUDIO2_RELEASE_EX(_MasteringVoice, _MasteringVoice->DestroyVoice());
	if (_XAudio2 && m_EngineCallback) _XAudio2->UnregisterForCallbacks(m_EngineCallback);
	NLSOUND_XAUDIO2_RELEASE_EX(_XAudio2, _XAudio2->Release());
	delete m_EngineCallback;
	m_EngineCallback = NULL;
	m_DeviceName.clear();
	m_DeviceId.clear();
	_SoundDriverOk = false;
}

/// (Internal) The friendly name of an output device, empty when it cannot be read.
static std::string getEndpointName(IMMDevice *device)
{
	std::string deviceName;
	IPropertyStore *properties = NULL;
	if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &properties)))
	{
		PROPVARIANT value;
		PropVariantInit(&value);
		if (SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &value)) && value.vt == VT_LPWSTR)
			deviceName = wideToUtf8(value.pwszVal);
		PropVariantClear(&value);
		properties->Release();
	}
	return deviceName;
}

/// (Internal) The id of an output device, empty when it cannot be read.
static std::wstring getEndpointId(IMMDevice *device)
{
	std::wstring deviceId;
	LPWSTR id = NULL;
	if (SUCCEEDED(device->GetId(&id)))
	{
		deviceId = id;
		CoTaskMemFree(id);
	}
	return deviceId;
}

/// Return a list of available devices for the user. The value at index 0 is empty, and is used for automatic device selection.
void CSoundDriverXAudio2::getDevices(std::vector<std::string> &devices)
{
	devices.push_back(""); // empty

	// release() has already let go of the enumerator
	IMMDeviceCollection *collection = NULL;
	if (!m_DeviceEnumerator || FAILED(m_DeviceEnumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection)))
	{
		nldebug("XA2: No audio devices");
		return;
	}
	UINT deviceCount = 0;
	collection->GetCount(&deviceCount);
	nldebug("XA2: Listing devices: ");
	for (UINT i = 0; i < deviceCount; ++i)
	{
		IMMDevice *device = NULL;
		if (FAILED(collection->Item(i, &device)))
			continue;
		std::string deviceName = getEndpointName(device);
		device->Release();
		nldebug("XA2:   - %s", deviceName.c_str());
		devices.push_back(deviceName);
	}
	collection->Release();
}

/// (Internal) The id and name of the default output device. False when there is none.
bool CSoundDriverXAudio2::getDefaultDevice(std::wstring &deviceId, std::string &deviceName)
{
	// the role of games, the one the notifier follows
	IMMDevice *device = NULL;
	if (FAILED(m_DeviceEnumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)))
		return false;
	deviceId = getEndpointId(device);
	deviceName = getEndpointName(device);
	device->Release();
	return !deviceId.empty();
}

/// (Internal) The id of the first output device of that name. False when there is none.
bool CSoundDriverXAudio2::findDevice(const std::string &deviceName, std::wstring &deviceId)
{
	IMMDeviceCollection *collection = NULL;
	if (FAILED(m_DeviceEnumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection)))
		return false;
	UINT deviceCount = 0;
	collection->GetCount(&deviceCount);
	for (UINT i = 0; i < deviceCount && deviceId.empty(); ++i)
	{
		IMMDevice *device = NULL;
		if (FAILED(collection->Item(i, &device)))
			continue;
		if (getEndpointName(device) == deviceName)
			deviceId = getEndpointId(device);
		device->Release();
	}
	collection->Release();
	return !deviceId.empty();
}

/// Initialize the driver with a user selected device. If device.empty(), the default or most appropriate device is used.
void CSoundDriverXAudio2::initDevice(const std::string &device, TSoundOptions options)
{
	nlinfo(NLSOUND_XAUDIO2_PREFIX "Initializing CSoundDriverXAudio2");

	// list of supported options in this driver
	const sint supportedOptions = 
		OptionAllowADPCM
		| OptionSoftwareBuffer
		| OptionManualRolloff
		| OptionLocalBufferCopy
		| OptionHasBufferStreaming
		| OptionReverbEffect
		| OptionFilterEffect;

	// list of forced options in this driver
	// always use software buffer, always have local copy
	const sint forcedOptions = 
		OptionSoftwareBuffer
		| OptionManualRolloff
		| OptionLocalBufferCopy;

	// set the options
	_Options = (TSoundOptions)(((sint)options & supportedOptions) | forcedOptions);

#ifdef NL_OS_WINDOWS // CoInitializeEx not on xbox, lol
	if (!_CoInitOk) { throw ESoundDriver(NLSOUND_XAUDIO2_PREFIX "FAILED CoInitializeEx"); return; }
#endif

	HRESULT hr;

	// Registered before the default device is read, so a change in between is not lost. Without the notifications a
	// lost device is still found, by the critical error of the engine.
	m_DeviceNotifier = new CDeviceNotifierXAudio2();
	if (FAILED(hr = m_DeviceEnumerator->RegisterEndpointNotificationCallback(m_DeviceNotifier)))
	{
		nlwarning(NLSOUND_XAUDIO2_PREFIX "FAILED RegisterEndpointNotificationCallback (0x%08x), a new default device is not followed", (uint32)hr);
		m_DeviceNotifier->Release();
		m_DeviceNotifier = NULL;
	}

	// XAudio2
	std::wstring deviceId;
	std::string deviceName;
	if (!device.empty() && findDevice(device, deviceId))
	{
		m_ChosenDevice = device;
		deviceName = device;
	}
	else
	{
		if (!device.empty())
			nldebug("XA2: Device '%s' not found", device.c_str());
		m_ChosenDevice.clear();
		if (!getDefaultDevice(deviceId, deviceName))
			{ release(); throw ESoundDriver(NLSOUND_XAUDIO2_PREFIX "No default output device"); return; }
	}
	_MasteringVoice = createMasteringVoice(_XAudio2, deviceId);
	if (!_MasteringVoice)
		{ release(); throw ESoundDriver(NLSOUND_XAUDIO2_PREFIX "FAILED CreateMasteringVoice _MasteringVoice!"); return; }
	m_DeviceName = deviceName;
	m_DeviceId = deviceId;

	// a default device that changed while the mastering voice was made is followed by the next update
	std::wstring defaultId;
	std::string defaultName;
	if (m_DeviceNotifier && m_ChosenDevice.empty() && getDefaultDevice(defaultId, defaultName) && defaultId != m_DeviceId)
		m_DeviceNotifier->DefaultDeviceChanged.store(1);

	// X3DAudio
	// speed of sound in meters per second for dry air at approximately 20C, used with X3DAudioInitialize
	// #define X3DAUDIO_SPEED_OF_SOUND 343.5f
	DWORD channelMask = 0;
	// without them the 3D sources would read an uninitialized handle
	if (FAILED(_MasteringVoice->GetChannelMask(&channelMask))
		|| FAILED(CXAudio2Dll::get()->Initialize3D(channelMask, X3DAUDIO_SPEED_OF_SOUND, _X3DAudioHandle)))
		{ release(); throw ESoundDriver(NLSOUND_XAUDIO2_PREFIX "FAILED X3DAudioInitialize"); return; }
	
	_SoundDriverOk = true;
}

/// (Internal) Make a mastering voice on a device of an engine. NULL on failure.
IXAudio2MasteringVoice *CSoundDriverXAudio2::createMasteringVoice(IXAudio2 *xaudio2, const std::wstring &deviceId)
{
	IXAudio2MasteringVoice *masteringVoice = NULL;
	if (FAILED(xaudio2->CreateMasteringVoice(&masteringVoice, XAUDIO2_DEFAULT_CHANNELS, NLSOUND_XAUDIO2_MASTER_SAMPLE_RATE, 0, deviceId.c_str(), NULL, AudioCategory_GameEffects)))
		return NULL;
	// with the reverb, every submix runs at the reverb's rate: a faster device made the engine crash in Release()
	if (getOption(OptionReverbEffect))
	{
		XAUDIO2_VOICE_DETAILS details;
		masteringVoice->GetVoiceDetails(&details);
		UINT32 sampleRate = details.InputSampleRate;
		if (sampleRate > XAUDIO2FX_REVERB_MAX_FRAMERATE)
			sampleRate = XAUDIO2FX_REVERB_MAX_FRAMERATE;
		else if (sampleRate < XAUDIO2FX_REVERB_MIN_FRAMERATE)
			sampleRate = XAUDIO2FX_REVERB_MIN_FRAMERATE;
		if (sampleRate != details.InputSampleRate)
		{
			masteringVoice->DestroyVoice();
			masteringVoice = NULL;
			if (FAILED(xaudio2->CreateMasteringVoice(&masteringVoice, XAUDIO2_DEFAULT_CHANNELS, sampleRate, 0, deviceId.c_str(), NULL, AudioCategory_GameEffects)))
				return NULL;
		}
	}
	return masteringVoice;
}

ULONG STDMETHODCALLTYPE CDeviceNotifierXAudio2::AddRef()
{
	return InterlockedIncrement(&m_References);
}

ULONG STDMETHODCALLTYPE CDeviceNotifierXAudio2::Release()
{
	ULONG references = InterlockedDecrement(&m_References);
	if (!references)
		delete this;
	return references;
}

HRESULT STDMETHODCALLTYPE CDeviceNotifierXAudio2::QueryInterface(REFIID iid, void **object)
{
	if (iid == __uuidof(IUnknown) || iid == __uuidof(IMMNotificationClient))
	{
		AddRef();
		*object = static_cast<IMMNotificationClient *>(this);
		return S_OK;
	}
	*object = NULL;
	return E_NOINTERFACE;
}

HRESULT STDMETHODCALLTYPE CDeviceNotifierXAudio2::OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR deviceId)
{
	nlunreferenced(deviceId);
	// the driver opens the default device of this role
	if (flow == eRender && role == eConsole)
		DefaultDeviceChanged.store(1);
	return S_OK;
}

HRESULT STDMETHODCALLTYPE CDeviceNotifierXAudio2::OnDeviceAdded(LPCWSTR deviceId)
{
	nlunreferenced(deviceId);
	DeviceAdded.store(1);
	return S_OK;
}

HRESULT STDMETHODCALLTYPE CDeviceNotifierXAudio2::OnDeviceStateChanged(LPCWSTR deviceId, DWORD newState)
{
	nlunreferenced(deviceId);
	if (newState == DEVICE_STATE_ACTIVE)
		DeviceAdded.store(1);
	return S_OK;
}

/// (Internal) Find a lost device and a new default device, and move to another device when that is due.
void CSoundDriverXAudio2::updateDevice()
{
	if (!_SoundDriverOk)
		return;

#ifdef NL_DEBUG
	switch (s_DebugConfiguration.exchange(DebugConfigurationNone))
	{
	case DebugConfigurationDisabled:
		_XAudio2->SetDebugConfiguration(&NLSOUND_XAUDIO2_DEBUG_CONFIGURATION_DISABLED);
		break;
	case DebugConfigurationHeavy:
		_XAudio2->SetDebugConfiguration(&NLSOUND_XAUDIO2_DEBUG_CONFIGURATION_HEAVY);
		break;
	}
#endif

	bool defaultDeviceChanged = false;
	bool deviceAdded = false;
	if (m_DeviceNotifier)
	{
		defaultDeviceChanged = m_DeviceNotifier->DefaultDeviceChanged.exchange(0) != 0;
		deviceAdded = m_DeviceNotifier->DeviceAdded.exchange(0) != 0;
	}

	sint error = m_EngineCallback->CriticalError.load();
	if (!m_DeviceLost && error)
	{
		m_DeviceLost = true;
		if (m_ChosenDevice.empty())
			nlwarning(NLSOUND_XAUDIO2_PREFIX "The output device '%s' is lost (0x%08x). There is no sound until a default device can be opened", m_DeviceName.c_str(), (uint32)error);
		else
			nlwarning(NLSOUND_XAUDIO2_PREFIX "The output device '%s' is lost (0x%08x). It was chosen by name: the output follows the default device from now on", m_DeviceName.c_str(), (uint32)error);
		// the choice ends with the loss: no later attempt opens the lost device by name, until another device is
		// chosen in the options
		m_ChosenDevice.clear();
		m_ReopenAttempts = DeviceReopenAttempts;
		m_ReopenTime = 0;
	}

	NLMISC::TTime interval = DeviceReopenInterval;
	if (m_DeviceLost)
	{
		// an added device may be the one that was lost, a new default device is one to open
		if (defaultDeviceChanged || deviceAdded)
			m_ReopenAttempts = DeviceReopenAttempts;
		// After these attempts the next event is waited for. The device is still tried now and then: one that is
		// there and cannot be opened, because another program has it for itself, can be opened without any event.
		if (!m_ReopenAttempts)
			interval = DeviceReopenIdleInterval;
	}
	else
	{
		// The output follows the default device. A device chosen by name stays where it is.
		if (defaultDeviceChanged && m_ChosenDevice.empty())
		{
			m_DefaultDeviceChanged = true;
			m_ReopenTime = 0;
		}
		if (!m_DefaultDeviceChanged)
			return;
		// A new default device that another program holds for itself frees without an event: it is tried again
		// while it is not the one in use.
		interval = DeviceReopenIdleInterval;
	}

	NLMISC::TTime now = NLMISC::CTime::getLocalTime();
	if (m_ReopenTime && now >= m_ReopenTime && (now - m_ReopenTime) < interval)
		return;
	m_ReopenTime = now;

	if (!m_DeviceLost)
	{
		std::wstring defaultId;
		std::string defaultName;
		if (getDefaultDevice(defaultId, defaultName) && m_DeviceId == defaultId)
		{
			m_DefaultDeviceChanged = false;
			return;
		}
	}
	bool firstAttempt = (m_ReopenAttempts == DeviceReopenAttempts) || !m_DeviceLost;
	if (m_ReopenAttempts)
		--m_ReopenAttempts;
	if (!switchDevice() && firstAttempt)
		nlinfo(NLSOUND_XAUDIO2_PREFIX "The output cannot be moved to the default device yet");
}

/// (Internal) Move the output to the default device on a new engine. False when it cannot be done now: what plays stays.
bool CSoundDriverXAudio2::switchDevice()
{
	// the listener is made right after initDevice, sources and effects send to its voices
	if (!_Listener)
		return false;

	// The new engine and every voice that does not belong to a source are made on the side. A failure releases
	// only them: the old engine, working or dead, is untouched.
	std::wstring deviceId;
	std::string deviceName;
	if (!getDefaultDevice(deviceId, deviceName))
		return false;
	const CXAudio2Dll *dll = CXAudio2Dll::get();
	IXAudio2 *xaudio2 = NULL;
	if (FAILED(dll->createEngine(&xaudio2)))
		return false;
	CEngineCallbackXAudio2 *engineCallback = new CEngineCallbackXAudio2();
	// without it a lost device goes unnoticed
	bool registered = SUCCEEDED(xaudio2->RegisterForCallbacks(engineCallback));
	IXAudio2MasteringVoice *masteringVoice = NULL;
	X3DAUDIO_HANDLE x3dAudioHandle;
	bool initialized3D = false;
	if (registered && (masteringVoice = createMasteringVoice(xaudio2, deviceId)) != NULL)
	{
		DWORD channelMask = 0;
		initialized3D = SUCCEEDED(masteringVoice->GetChannelMask(&channelMask))
			&& SUCCEEDED(dll->Initialize3D(channelMask, X3DAUDIO_SPEED_OF_SOUND, x3dAudioHandle));
	}
	bool prepared = initialized3D && _Listener->prepareVoices(xaudio2, masteringVoice);
	std::set<CEffectXAudio2 *>::iterator effectIt(_Effects.begin()), effectEnd(_Effects.end());
	for (; prepared && effectIt != effectEnd; ++effectIt)
		prepared = (*effectIt)->prepareVoices(xaudio2, _Listener->getPreparedDryVoice());
	// a device that went away again while the engine was made
	if (!prepared || engineCallback->CriticalError.load())
	{
		for (effectIt = _Effects.begin(); effectIt != effectEnd; ++effectIt)
			(*effectIt)->releasePreparedVoices();
		_Listener->releasePreparedVoices();
		if (masteringVoice) masteringVoice->DestroyVoice();
		xaudio2->UnregisterForCallbacks(engineCallback);
		xaudio2->Release();
		delete engineCallback;
		return false;
	}

	// A working engine is frozen, so the position of every voice holds while it is read; a dead one is frozen.
	bool deviceLost = m_DeviceLost;
	if (!deviceLost)
		_XAudio2->StopEngine();
	std::swap(_XAudio2, xaudio2);
	std::swap(_MasteringVoice, masteringVoice);
	std::swap(m_EngineCallback, engineCallback);
	memcpy(_X3DAudioHandle, x3dAudioHandle, sizeof(_X3DAudioHandle));
	m_DeviceName = deviceName;
	m_DeviceId = deviceId;
	_Listener->swapVoices();
	for (effectIt = _Effects.begin(); effectIt != effectEnd; ++effectIt)
		(*effectIt)->swapVoices();
	std::set<CSourceXAudio2 *>::iterator sourceIt(_Sources.begin()), sourceEnd(_Sources.end());
	for (; sourceIt != sourceEnd; ++sourceIt)
		(*sourceIt)->moveToEngine(deviceLost);

	// the source voices that sent to the old voices are gone
	for (effectIt = _Effects.begin(); effectIt != effectEnd; ++effectIt)
		(*effectIt)->releasePreparedVoices();
	_Listener->releasePreparedVoices();
	masteringVoice->DestroyVoice();
	xaudio2->UnregisterForCallbacks(engineCallback);
	xaudio2->Release();
	delete engineCallback;

	m_DeviceLost = false;
	m_DefaultDeviceChanged = false;
	m_ReopenAttempts = 0;
	++m_DeviceLossCount;
	if (deviceLost)
		nlinfo(NLSOUND_XAUDIO2_PREFIX "The output is back, on the default device: '%s'", m_DeviceName.c_str());
	else
		nlinfo(NLSOUND_XAUDIO2_PREFIX "The output follows the default device: '%s'", m_DeviceName.c_str());
	return true;
}

/// Return options that are enabled (including those that cannot be disabled on this driver).
ISoundDriver::TSoundOptions CSoundDriverXAudio2::getOptions()
{
	return _Options;
}

/// Return if an option is enabled (including those that cannot be disabled on this driver).
bool CSoundDriverXAudio2::getOption(ISoundDriver::TSoundOptions option)
{
	return ((uint)_Options & (uint)option) == (uint)option;
}

/// Tell sources without voice about a format
void CSoundDriverXAudio2::initSourcesFormat(IBuffer::TBufferFormat bufferFormat, uint8 channels, uint8 bitsPerSample)
{
	// a streaming source makes its voice with its first buffer, under its own lock
	std::set<CSourceXAudio2 *>::iterator it(_Sources.begin()), end(_Sources.end());
	for (; it != end; ++it) { if (!(*it)->isStreaming() && !(*it)->getSourceVoice()) { (*it)->initFormat(bufferFormat, channels, bitsPerSample); } }
}

/// (Internal) Create an XAudio2 source voice of the specified format.
IXAudio2SourceVoice *CSoundDriverXAudio2::createSourceVoice(IBuffer::TBufferFormat bufferFormat, uint8 channels, uint8 bitsPerSample, IXAudio2VoiceCallback *callback)
{
	nlassert(_Listener);

	HRESULT hr;

	WAVEFORMATEX wfe;
	wfe.cbSize = 0;

	if (bufferFormat == IBuffer::FormatDviAdpcm)
		nlassert(channels == 1 && bitsPerSample == 16);

	wfe.wFormatTag = WAVE_FORMAT_PCM; // DVI_ADPCM is converted in the driver

	wfe.nChannels = channels;
	wfe.wBitsPerSample = bitsPerSample;

	XAUDIO2_VOICE_DETAILS voice_details;
	_Listener->getDryVoice()->GetVoiceDetails(&voice_details);
	wfe.nSamplesPerSec = voice_details.InputSampleRate;

	wfe.nBlockAlign = wfe.nChannels * wfe.wBitsPerSample / 8;
	wfe.nAvgBytesPerSec = wfe.nSamplesPerSec * wfe.nBlockAlign;
	
	// TODO: Set callback (in CSourceXAudio2 maybe) for when error happens on voice, so we can restart it!
	IXAudio2SourceVoice *source_voice = NULL;

	if (FAILED(hr = _XAudio2->CreateSourceVoice(&source_voice, &wfe, 0, NLSOUND_MAX_PITCH, callback, NULL, NULL)))
	{
		if (source_voice) source_voice->DestroyVoice();
		nlwarning(NLSOUND_XAUDIO2_PREFIX "FAILED CreateSourceVoice (0x%08x)", (uint32)hr);
		return NULL;
	}

	return source_voice;
}

/// (Internal) Destroy an XAudio2 source voice.
void CSoundDriverXAudio2::destroySourceVoice(IXAudio2SourceVoice *sourceVoice)
{
	if (sourceVoice) sourceVoice->DestroyVoice();
}

/// Create the listener instance
IListener *CSoundDriverXAudio2::createListener()
{
	if (!_Listener) _Listener = new CListenerXAudio2(this);
	return static_cast<IListener *>(_Listener);
}

/// Create a source, destroy with delete
ISource *CSoundDriverXAudio2::createSource()
{
	CSourceXAudio2 *source = new CSourceXAudio2(this);
	_Sources.insert(source);
	return static_cast<ISource *>(source);
}

/// Create a sound buffer, destroy with delete
IBuffer *CSoundDriverXAudio2::createBuffer()
{
	CBufferXAudio2 *buffer = new CBufferXAudio2(this);
	_Buffers.insert(buffer);
	return static_cast<IBuffer *>(buffer);
}

/// Create a reverb effect
IReverbEffect *CSoundDriverXAudio2::createReverbEffect()
{
	CReverbEffectXAudio2 *reverb = new CReverbEffectXAudio2(this);
	if (reverb->getEffect())
	{
		_Effects.insert(reverb);
		return static_cast<IReverbEffect *>(reverb);
	}
	else 
	{ 
		delete reverb;
		return NULL; 
	}
}

/// Return the maximum number of sources that can created
uint CSoundDriverXAudio2::countMaxSources()
{
	// the only limit is the user's cpu
	// keep similar to openal limit for now ...
	return 128;
}

/// Return the maximum number of effects that can be created
uint CSoundDriverXAudio2::countMaxEffects()
{
	// the only limit is the user's cpu
	// openal only allows 1 in software ...
	return 32;
}

/// Commit all the changes made to 3D settings of listener and sources
void CSoundDriverXAudio2::commit3DChanges()
{
	performanceIncreaseCommit3DCounter();

	// Sync up sources & listener 3d position.
	{
		std::set<CSourceXAudio2 *>::iterator it(_Sources.begin()), end(_Sources.end());
		for (; it != end; ++it) { (*it)->updateState(); (*it)->update3DChanges(); }
	}

	updateDevice();
}

/// Write information about the driver to the output stream.
void CSoundDriverXAudio2::writeProfile(std::string& out)
{
	XAUDIO2_PERFORMANCE_DATA performance;
	_XAudio2->GetPerformanceData(&performance);

	out = toString(NLSOUND_XAUDIO2_NAME)
		+ "\n\tPCMBufferSize: " + toString(_PerformancePCMBufferSize)
		+ "\n\tADPCMBufferSize: " + toString(_PerformanceADPCMBufferSize)
		+ "\n\tSourcePlayCounter: " + toString(_PerformanceSourcePlayCounter)
		+ "\n\tCommit3DCounter: " + toString(_PerformanceCommit3DCounter)
		+ "\nXAUDIO2_PERFORMANCE_DATA"
		+ "\n\tAudioCyclesSinceLastQuery: " + toString(performance.AudioCyclesSinceLastQuery)
		+ "\n\tTotalCyclesSinceLastQuery: " + toString(performance.TotalCyclesSinceLastQuery)
		+ "\n\tMinimumCyclesPerQuantum: " + toString(performance.MinimumCyclesPerQuantum)
		+ "\n\tMaximumCyclesPerQuantum: " + toString(performance.MaximumCyclesPerQuantum)
		+ "\n\tMemoryUsageInBytes: " + toString(performance.MemoryUsageInBytes)
		+ "\n\tCurrentLatencyInSamples: " + toString(performance.CurrentLatencyInSamples)
		+ "\n\tGlitchesSinceEngineStarted: " + toString(performance.GlitchesSinceEngineStarted)
		+ "\n\tActiveSourceVoiceCount: " + toString(performance.ActiveSourceVoiceCount)
		+ "\n\tTotalSourceVoiceCount: " + toString(performance.TotalSourceVoiceCount)
		+ "\n\tActiveSubmixVoiceCount: " + toString(performance.ActiveSubmixVoiceCount)
		+ "\n\tActiveXmaSourceVoices: " + toString(performance.ActiveXmaSourceVoices)
		+ "\n\tActiveXmaStreams: " + toString(performance.ActiveXmaStreams)
		+ "\n";
	return;
}

// Does not create a sound loader .. what does it do then?
void CSoundDriverXAudio2::startBench()
{
	NLMISC::CHTimer::startBench();
}

void CSoundDriverXAudio2::endBench()
{
	NLMISC::CHTimer::endBench();
}

void CSoundDriverXAudio2::displayBench(NLMISC::CLog *log)
{
	NLMISC::CHTimer::displayHierarchicalByExecutionPathSorted(log, CHTimer::TotalTime, true, 48, 2);
	NLMISC::CHTimer::displayHierarchical(log, true, 48, 2);
	NLMISC::CHTimer::displayByExecutionPath(log, CHTimer::TotalTime);
	NLMISC::CHTimer::display(log, CHTimer::TotalTime);
}

/// Remove a buffer (should be called by the friend destructor of the buffer class)
void CSoundDriverXAudio2::removeBuffer(CBufferXAudio2 *buffer)
{
	if (_Buffers.find(buffer) != _Buffers.end()) _Buffers.erase(buffer);
	else nlwarning("removeBuffer already called");
}

/// Remove a source (should be called by the friend destructor of the source class)
void CSoundDriverXAudio2::removeSource(CSourceXAudio2 *source)
{
	if (_Sources.find(source) != _Sources.end()) _Sources.erase(source);
	else nlwarning("removeSource already called");
}

/// (Internal) Remove an effect (should be called by the destructor of the effect class)
void CSoundDriverXAudio2::removeEffect(CEffectXAudio2 *effect)
{
	if (_Effects.find(effect) != _Effects.end()) _Effects.erase(effect);
	else nlwarning("removeEffect already called");
}

} /* namespace NLSOUND */

/* end of file */
