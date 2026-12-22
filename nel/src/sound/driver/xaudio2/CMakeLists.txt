FILE(GLOB SRC *.cpp *.h *.def *.rc)

SOURCE_GROUP("" FILES
		sound_driver_xaudio2.cpp
		sound_driver_xaudio2.h
		stdxaudio2.cpp
		stdxaudio2.h
		driver_xaudio2.def
		resources.rc)

SOURCE_GROUP(sfx FILES
        buffer_xaudio2.cpp
        buffer_xaudio2.h
		listener_xaudio2.cpp
		listener_xaudio2.h
		source_xaudio2.cpp
		source_xaudio2.h)
		
SOURCE_GROUP(sfx\\utility FILES
        adpcm_xaudio2.cpp
		adpcm_xaudio2.h)

SOURCE_GROUP(efx FILES
        effect_xaudio2.cpp
        effect_xaudio2.h)
		
NL_TARGET_DRIVER(nel_drv_xaudio2_win ${SRC})

# XAudio2 2.9 of the Windows 10 SDK; xaudio2_9.dll is loaded at run time, so nothing links against it
TARGET_COMPILE_DEFINITIONS(nel_drv_xaudio2_win PRIVATE _WIN32_WINNT=0x0A00)

TARGET_LINK_LIBRARIES(nel_drv_xaudio2_win NeL::misc NeL::snd_lowlevel)

NL_DEFAULT_PROPS(nel_drv_xaudio2_win "NeL, Driver, Sound: XAudio2")
NL_ADD_RUNTIME_FLAGS(nel_drv_xaudio2_win)
NL_ADD_LIB_SUFFIX(nel_drv_xaudio2_win)

IF(WITH_PCH)
  target_precompile_headers(nel_drv_xaudio2_win PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/stdxaudio2.h)
ENDIF()

IF(WITH_INSTALL_LIBRARIES OR NOT WITH_STATIC_DRIVERS)
  INSTALL(TARGETS nel_drv_xaudio2_win RUNTIME DESTINATION ${NL_DRIVER_PREFIX} LIBRARY DESTINATION ${NL_DRIVER_PREFIX} ARCHIVE DESTINATION ${NL_LIB_PREFIX} COMPONENT driverssound)
  IF(WITH_NEL_MAXPLUGIN)
    INSTALL(TARGETS nel_drv_xaudio2_win LIBRARY DESTINATION maxplugin RUNTIME DESTINATION maxplugin COMPONENT driverssound)
  ENDIF()
ENDIF()
