# Sound driver selection (Auto)

`NLSOUND::ISoundDriver::createDriver()` (`nel/src/sound/driver/sound_driver.cpp`) makes the sound driver that the client asks for with `DriverSound` in `client.cfg` (`Auto`, `OpenAL`, `XAudio2`, `FMod`, `DSound`; see `ryzom/client/src/sound_manager.cpp`).

## What Auto stands for

`getAutoDriver()`:

- static drivers (`NL_STATIC`, the client builds): the first driver of the build, in this order: FMod, OpenAL, XAudio2, DSound;
- driver DLLs: OpenAL on every platform, Windows included.

On Windows, when Auto resolves to OpenAL and the build also has XAudio2, `createDriver()` tries OpenAL first and makes XAudio2 when the OpenAL driver cannot be made (`ESoundDriver` thrown: driver DLL missing, wrong version, creation refused). The fallback is logged: `Sound driver OpenAL not available (...), falling back to XAudio2`. Not compiled nor tested yet (2026-12-11).

## Limits

- The fallback happens only at the creation of the driver. A driver that is made but whose device cannot be opened (`CAudioMixerUser::initDevice()`) does not fall back: the sound does not start.
- With static drivers the client is linked to the OpenAL import library: on Windows `OpenAL32.dll` must be next to the client, or the executable does not start at all (the fallback cannot help). The client builds of ryzom-docker are being changed to build OpenAL Soft 1.24.3 as a shared library and copy `OpenAL32.dll` / `libopenal.so.1` next to the client (not committed nor built yet, 2026-12-11); the shipped files come from `ryzom-externals`.

## OpenAL Soft version

1.24.3 (`CMakeModules/HunterConfig.cmake`, `vcpkg.json`, ryzom-docker images). 1.25 needs C++20 (OpenAL Soft ChangeLog, 1.25.0: "Updated library codebase to C++20") [DOC]; the Linux client builds in Steam Runtime scout with GCC 9 (ryzom-docker `client_linux/Dockerfile`) [MEASURED], which has only part of C++20 [HYPOTHESIS: 1.25 was not compiled there].
