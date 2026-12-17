#!/bin/bash
# Configures and compiles the Ryzom client for macOS. Entry point for the
# whole macOS build pipeline: makes sure the environment and third-party
# libs are ready, then builds ryzom_client itself.
#
# Usage: ./build.sh [fv|steam]   (defaults to fv)
#
# MACOS_ARCHITECTURES/MACOS_DEPLOYMENT_TARGET let the caller build for a
# single old-arch machine (e.g. x86_64 on a pre-Big Sur clang that can't
# parse a "11.0" deployment target) instead of the default universal2 build.

set -e
set -o pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
export EXTERNAL_PATH="${EXTERNAL_PATH:-${SCRIPT_DIR}/external}"
JOBS="${JOBS:-$(sysctl -n hw.ncpu)}"

MACOS_ARCHITECTURES="${MACOS_ARCHITECTURES:-x86_64;arm64}"
MACOS_DEPLOYMENT_TARGET="${MACOS_DEPLOYMENT_TARGET:-11.0}"

# Modern macOS SDKs don't ship system libs as real .dylib files on disk
# (they only live in the dyld shared cache) — linking against them needs
# the SDK's .tbd stub instead. Resolved dynamically rather than hard-coding
# an SDK version that would break on the next Xcode update.
SDK_PATH="$(xcrun --sdk macosx --show-sdk-path)"

# Force our own CMake (installed by setup-environment.sh) ahead of any
# system one (e.g. MacPorts' /opt/local/bin/cmake) — relying on the user's
# shell PATH being set up right is what caused the wrong cmake to be picked
# up before.
OWN_CMAKE_BIN="${SCRIPT_DIR}/cmake/CMake.app/Contents/bin"
if [ -x "${OWN_CMAKE_BIN}/cmake" ]; then
	export PATH="${OWN_CMAKE_BIN}:${PATH}"
fi

# Same for xcbeautify (installed by setup-environment.sh), if present.
OWN_XCBEAUTIFY_DIR="${SCRIPT_DIR}/xcbeautify/release"
if [ -x "${OWN_XCBEAUTIFY_DIR}/xcbeautify" ]; then
	export PATH="${OWN_XCBEAUTIFY_DIR}:${PATH}"
fi

# Same MacPorts/Homebrew shadowing issue as build-externals.sh: without
# this, CMake finds /opt/local's own (x86_64-only) zlib/libpng/libjpeg/...
# ahead of our universal2 static libs under EXTERNAL_PATH.
export PKG_CONFIG_LIBDIR=""
export PKG_CONFIG_PATH=""
CMAKE_SYSTEM_IGNORE_PATH="/opt/local;/opt/local/include;/opt/local/lib;/usr/local;/usr/local/include;/usr/local/lib;/sw;/opt"

RYZOM_CLIENT_TYPE="${1:-fv}"
case "${RYZOM_CLIENT_TYPE}" in
	fv)
		FINAL_VERSION=ON
		RYZOM_STEAM=OFF
		RYZOM_PATCH=ON
		;;
	steam)
		FINAL_VERSION=ON
		RYZOM_STEAM=ON
		RYZOM_PATCH=OFF
		# CMakeModules/FindSteam.cmake resolves the SDK purely via
		# $STEAM_DIR — same mechanism as ryzom-docker's Linux build script.
		# The SDK itself is Valve-licensed and can't be fetched here.
		if [ -z "${STEAM_DIR:-}" ] || { [ ! -f "${STEAM_DIR}/public/steam_api.h" ] && [ ! -f "${STEAM_DIR}/public/steam/steam_api.h" ]; }; then
			echo "ERROR: Steamworks SDK not found." >&2
			echo "       Set STEAM_DIR to a local Steamworks SDK checkout, e.g.:" >&2
			echo "       STEAM_DIR=/path/to/steamworks_sdk ./build.sh steam" >&2
			exit 1
		fi
		;;
	*)
		echo "ERROR: unknown build type '${RYZOM_CLIENT_TYPE}' (expected fv|steam)" >&2
		exit 1
		;;
esac

# Separate build dir per type: sharing one dir would let CMake's cached
# FIND_PATH/FIND_LIBRARY results (e.g. STEAM_INCLUDE_DIR) go stale across
# fv/steam reconfigures, silently keeping a wrong SDK path.
BUILD_DIR="${BUILD_DIR:-${SCRIPT_DIR}/build-${RYZOM_CLIENT_TYPE}}"

echo "=============================================="
echo " Ryzom macOS client build"
echo "=============================================="
echo " Type     : ${RYZOM_CLIENT_TYPE}"
echo " Jobs     : ${JOBS}"
echo "=============================================="

if ! command -v cmake >/dev/null 2>&1; then
	echo "ERROR: cmake not found on PATH." >&2
	echo "       Run ./macosx-build/setup-environment.sh first, then export the PATH it prints." >&2
	exit 1
fi

# Always run: it skips every dependency that is already built, so this only
# costs time when one is missing, and a dependency added later (OpenAL Soft,
# 2026-12) also reaches checkouts whose externals were built before.
echo ">>> Checking external dependencies under ${EXTERNAL_PATH}..."
"${SCRIPT_DIR}/build-externals.sh"

# True when version $1 >= $2 (numeric major.minor[.patch]), as in
# build-externals.sh.
version_ge()
{
	local IFS=.
	local a=($1) b=($2) i x y
	for i in 0 1 2; do
		x="${a[$i]:-0}"
		y="${b[$i]:-0}"
		[ "$x" -gt "$y" ] && return 0
		[ "$x" -lt "$y" ] && return 1
	done
	return 0
}

# OpenAL. build-externals.sh builds a static OpenAL Soft for a deployment
# target of 10.14 or later, and only installs its headers below that.
# - static: only for a driver that can link it. core4's
#   nel/src/sound/driver/openal/CMakeLists.txt defines AL_ALEXT_PROTOTYPES for
#   a static OPENAL_LIBRARY; the older driver defines its own alGenEffects,
#   ... pointers in ext_al.cpp, which collide with the library's functions.
#   A static library does not bring the frameworks of its CoreAudio backend:
#   they go through LDFLAGS, which nel.cmake folds into the linker flags (it
#   overwrites CMAKE_EXE_LINKER_FLAGS, like CMAKE_CXX_FLAGS).
# - headers: core4 below 10.14. OpenAL Soft's headers (its <efx.h>, which
#   needs its own al.h/alc.h) with Apple's OpenAL.framework at run time.
# - framework: the older driver, Apple's OpenAL.framework and headers as
#   before; the include dir is given so CMake cannot pick OpenAL Soft's al.h
#   from the externals instead.
OPENAL_DRIVER_CMAKE="${REPO_ROOT}/nel/src/sound/driver/openal/CMakeLists.txt"
OPENAL_FRAMEWORK_HEADERS="${SDK_PATH}/System/Library/Frameworks/OpenAL.framework/Headers"
if grep -q AL_ALEXT_PROTOTYPES "${OPENAL_DRIVER_CMAKE}" && version_ge "${MACOS_DEPLOYMENT_TARGET}" 10.14 && [ -f "${EXTERNAL_PATH}/lib/libopenal.a" ]; then
	OPENAL_MODE=static
	OPENAL_CMAKE_ARGS=(-DOPENAL_INCLUDE_DIR="${EXTERNAL_PATH}/include/AL" -DOPENAL_LIBRARY="${EXTERNAL_PATH}/lib/libopenal.a")
	export LDFLAGS="${LDFLAGS:+${LDFLAGS} }-framework AudioToolbox -framework AudioUnit -framework ApplicationServices -framework CoreAudio"
elif grep -q AL_ALEXT_PROTOTYPES "${OPENAL_DRIVER_CMAKE}"; then
	if [ ! -f "${EXTERNAL_PATH}/include/AL/efx.h" ]; then
		echo "ERROR: ${EXTERNAL_PATH}/include/AL/efx.h not found (OpenAL Soft headers, see build-externals.sh)." >&2
		exit 1
	fi
	OPENAL_MODE=headers
	OPENAL_CMAKE_ARGS=(-DOPENAL_INCLUDE_DIR="${EXTERNAL_PATH}/include/AL")
else
	OPENAL_MODE=framework
	OPENAL_CMAKE_ARGS=(-DOPENAL_INCLUDE_DIR="${OPENAL_FRAMEWORK_HEADERS}")
fi
echo ">>> OpenAL: ${OPENAL_MODE}"

mkdir -p "${BUILD_DIR}"

# CMakeModules/nel.cmake force-overwrites CMAKE_CXX_FLAGS from its own
# PLATFORM_CXXFLAGS (nel.cmake:1064), discarding whatever is passed via
# -DCMAKE_CXX_FLAGS on the command line — but PLATFORM_CXXFLAGS itself
# folds in $ENV{CXXFLAGS} (nel.cmake:527), so this is the only way to
# actually get a flag through to the compiler. libc++ must be explicit:
# below a 10.9 deployment target clang defaults to libstdc++, which recent
# SDKs no longer ship (nel.cmake only adds it for non-Xcode generators).
# CMake's own compiler check (at PROJECT(), before nel.cmake) only sees the
# -DCMAKE_CXX_FLAGS below, so CXXFLAGS is passed there too: without it, a
# fresh build dir with a 10.8 target (old-arch build) links the check against
# libstdc++ and fails with "ld: library not found for -lstdc++".
export CXXFLAGS="-stdlib=libc++"

# A configure rewrites config.h (BUILD_DATE), recompiling the files that
# include it, so it only runs when needed. DESCRIBE/BUILD_DATE for the client
# are generated at build time (CMakeModules/BuildInfo.cmake). The signature
# covers everything that feeds the cmake command below, including this
# script itself, so changing any of it reconfigures. A cached DESCRIBE would
# override the build-time value, so it also forces a configure that drops it.
# The OpenGL3 driver is built (Driver3D = "OpenGL3"), but Auto takes the classic OpenGL driver on macOS: with
# OpenGL 4.1 at most there is no buffer storage, and the per-buffer mode of the OpenGL3 driver is slower there.
# The configuration tool (RyzomConfiguration in the bundle, which Ryztart
# starts): built with the client when build-externals.sh built Qt 6 (not on
# the old-arch VM). Qt 6.8 runs from macOS 12 on: the tool is built for that
# version (QT_MACOS_MIN, also for crash_report), the client keeps its own.
QT6_PREFIX="${EXTERNAL_PATH}/qt6"
CMAKE_PREFIX="${EXTERNAL_PATH}"
QT_CMAKE_ARGS=(-DWITH_QT5=OFF -DWITH_QT6=OFF)
if [ -f "${QT6_PREFIX}/lib/cmake/Qt6/Qt6Config.cmake" ]; then
	echo ">>> Qt 6 found (${QT6_PREFIX}): the configuration tool is built"
	CMAKE_PREFIX="${EXTERNAL_PATH};${QT6_PREFIX}"
	# LIBRESOLV: Qt Network looks for libresolv with find_library, and with
	# WITH_STATIC_EXTERNAL nel.cmake lets it find only .a files; the SDK has a
	# libresolv.tbd only (without it: no Qt::Network, CMake error on
	# crash_report, which is built whenever Qt is on).
	QT_CMAKE_ARGS=(-DWITH_QT5=OFF -DWITH_QT6=ON -DQT_MACOS_MIN=12.0 "-DLIBRESOLV=${SDK_PATH}/usr/lib/libresolv.tbd")
else
	echo ">>> No Qt 6 under ${QT6_PREFIX}: no configuration tool in this build"
fi

CONFIGURE_SIGNATURE_FILE="${BUILD_DIR}/.configure_signature"
CONFIGURE_SIGNATURE="${RYZOM_CLIENT_TYPE}|${MACOS_ARCHITECTURES}|${MACOS_DEPLOYMENT_TARGET}|${CXXFLAGS}|${EXTERNAL_PATH}|${STEAM_DIR:-}|${OPENAL_MODE}|${LDFLAGS:-}|${QT_CMAKE_ARGS[*]}|$(shasum -a 256 "${BASH_SOURCE[0]}" | cut -d' ' -f1)"
NEED_CONFIGURE=0
if [ "${FORCE_CONFIGURE:-0}" = "1" ] \
	|| [ ! -f "${BUILD_DIR}/CMakeCache.txt" ] \
	|| grep -q '^DESCRIBE:' "${BUILD_DIR}/CMakeCache.txt" \
	|| [ "${CONFIGURE_SIGNATURE}" != "$(cat "${CONFIGURE_SIGNATURE_FILE}" 2>/dev/null)" ]; then
	NEED_CONFIGURE=1
fi

# The list of the files of ryzom-core (names only, git ls-files) also
# configures again when it changed (2026-12-13): ryzom-core lists its sources
# with FILE(GLOB ...) without CONFIGURE_DEPENDS, so Xcode alone never sees a
# new or removed .cpp (left out, the link fails). An edit of a file does not
# change the list.
SOURCE_FILES_FILE="${BUILD_DIR}/.source_files"
SOURCE_FILES_SIGNATURE="$( (git -C "${REPO_ROOT}" ls-files 2>/dev/null || true) | shasum -a 256 | cut -d' ' -f1)"
if [ "${SOURCE_FILES_SIGNATURE}" != "$(cat "${SOURCE_FILES_FILE}" 2>/dev/null)" ]; then
	NEED_CONFIGURE=1
fi

if [ "${NEED_CONFIGURE}" = "1" ]; then
echo ">>> Configuring with CMake..."
# LIBXML2_STATIC_DEPENDENCIES: core4's CMakeLists.txt needs the libraries the
# static libxml2 links against and otherwise asks pkg-config for them. This
# script empties PKG_CONFIG_LIBDIR/PKG_CONFIG_PATH (see above), so on a Mac
# without pkg-config the configure stops, and one with MacPorts/Homebrew
# pkg-config may answer with a foreign libxml-2.0.pc. Our libxml2 is built
# without iconv, ICU and lzma (build-externals.sh): `nm -u` shows it needs only
# zlib and libSystem (2026-12-12). Older branches ignore the variable.
cmake -S "${REPO_ROOT}" -B "${BUILD_DIR}" \
	-GXcode \
	-Wno-deprecated \
	-DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
	-DCMAKE_OSX_ARCHITECTURES="${MACOS_ARCHITECTURES}" \
	-DCMAKE_OSX_DEPLOYMENT_TARGET=${MACOS_DEPLOYMENT_TARGET} \
	-DCMAKE_SYSTEM_IGNORE_PATH="${CMAKE_SYSTEM_IGNORE_PATH}" \
	-DCMAKE_PREFIX_PATH="${CMAKE_PREFIX}" \
	"${QT_CMAKE_ARGS[@]}" \
	-DWITH_RYZOM_CLIENT=ON \
	-DWITH_RYZOM_LIVE=ON \
	-DFINAL_VERSION=${FINAL_VERSION} \
	-DWITH_RYZOM_STEAM=${RYZOM_STEAM} \
	-DWITH_RYZOM_PATCH=${RYZOM_PATCH} \
	-DWITH_RYZOM_SERVER=OFF \
	-DWITH_RYZOM_TOOLS=OFF \
	-DWITH_NEL_TOOLS=OFF \
	-DWITH_NEL_TESTS=OFF \
	-DWITH_TESTING=OFF \
	-DWITH_NEL_SAMPLES=OFF \
	-DWITH_LUA51=OFF \
	-DWITH_LUA53=ON \
	-DLUA_INCLUDE_DIR="${EXTERNAL_PATH}/include" \
	-DLUA_LIBRARY="${EXTERNAL_PATH}/lib/liblua.a" \
	-DZLIB_LIBRARY="${EXTERNAL_PATH}/lib/libz.a" \
	-DZLIB_INCLUDE_DIR="${EXTERNAL_PATH}/include" \
	-DLIBXML2_LIBRARY="${EXTERNAL_PATH}/lib/libxml2.a" \
	-DLIBXML2_INCLUDE_DIR="${EXTERNAL_PATH}/include/libxml2" \
	-DLIBXML2_STATIC_DEPENDENCIES="${EXTERNAL_PATH}/lib/libz.a;m" \
	-DPNG_LIBRARY="${EXTERNAL_PATH}/lib/libpng16.a" \
	-DPNG_PNG_INCLUDE_DIR="${EXTERNAL_PATH}/include" \
	-DGIF_LIBRARY="${EXTERNAL_PATH}/lib/libgif.a" \
	-DGIF_INCLUDE_DIR="${EXTERNAL_PATH}/include" \
	-DJPEG_LIBRARY="${EXTERNAL_PATH}/lib/libjpeg.a" \
	-DJPEG_INCLUDE_DIR="${EXTERNAL_PATH}/include" \
	-DICONV_LIBRARIES="${SDK_PATH}/usr/lib/libiconv.tbd" \
	-DICONV_INCLUDE_DIR="${SDK_PATH}/usr/include" \
	-DOPENSSL_ROOT_DIR="${EXTERNAL_PATH}" \
	-DOPENSSL_INCLUDE_DIR="${EXTERNAL_PATH}/include" \
	-DOPENSSL_CRYPTO_LIBRARY="${EXTERNAL_PATH}/lib/libcrypto.a" \
	-DOPENSSL_SSL_LIBRARY="${EXTERNAL_PATH}/lib/libssl.a" \
	-DOGG_DIR="${EXTERNAL_PATH}" \
	-DVORBIS_DIR="${EXTERNAL_PATH}" \
	-DVORBISFILE_DIR="${EXTERNAL_PATH}" \
	-DLUABIND_DIR="${EXTERNAL_PATH}" \
	-DCURL_INCLUDE_DIR="${EXTERNAL_PATH}/include" \
	-DCURL_LIBRARY="${EXTERNAL_PATH}/lib/libcurl.a" \
	"${OPENAL_CMAKE_ARGS[@]}" \
	-DWITH_PCH=OFF \
	-DWITH_SYMBOLS=ON \
	-DWITH_UNIX_STRUCTURE=OFF \
	-DWITH_INSTALL_LIBRARIES=OFF \
	-DOpenGL_GL_PREFERENCE=LEGACY \
	-DWITH_SSE2=OFF \
	-DWITH_SSE3=OFF \
	-DWITH_STATIC=ON \
	-DWITH_STATIC_DRIVERS=ON \
	-DWITH_DRIVER_OPENGL3=ON \
	-UDESCRIBE \
	-DCMAKE_C_FLAGS="-Wno-everything" \
	-DCMAKE_CXX_FLAGS="${CXXFLAGS} -Wno-everything" \
	-DCMAKE_XCODE_ATTRIBUTE_GCC_WARN_INHIBIT_ALL_WARNINGS=YES \
	-DCMAKE_XCODE_ATTRIBUTE_ENABLE_USER_SCRIPT_SANDBOXING=NO
echo "${CONFIGURE_SIGNATURE}" >"${CONFIGURE_SIGNATURE_FILE}"
echo "${SOURCE_FILES_SIGNATURE}" >"${SOURCE_FILES_FILE}"
else
	echo ">>> Existing CMake configuration found, skipping reconfigure (FORCE_CONFIGURE=1 to force one)."
fi

echo ">>> Building (this will take a while)..."
# xcbeautify only reformats output lines it recognizes; anything it doesn't
# match is silently dropped, which can hide the real error in a parallel
# build. The full untouched output is always kept in BUILD_LOG so a failure
# can be inspected regardless of what xcbeautify chose to show.
BUILD_LOG="${BUILD_DIR}/build.log"
if command -v xcbeautify >/dev/null 2>&1; then
	BUILD_OK=1
	cmake --build "${BUILD_DIR}" --config Release -- -jobs "${JOBS}" 2>&1 | tee "${BUILD_LOG}" | xcbeautify || BUILD_OK=0
else
	BUILD_OK=1
	cmake --build "${BUILD_DIR}" --config Release -- -jobs "${JOBS}" 2>&1 | tee "${BUILD_LOG}" || BUILD_OK=0
fi

if [ "${BUILD_OK}" -eq 0 ]; then
	{
		echo "========== LAST BUILD LINES =========="
		tail -n 100 "${BUILD_LOG}"
		echo "======================================"
		echo "Full raw log: ${BUILD_LOG}"
	} >&2
	exit 1
fi

APP_PATH="$(find "${BUILD_DIR}" -maxdepth 6 -type d -name "Ryzom.app" | head -1)"

echo "=============================================="
echo " Build complete!"
if [ -n "${APP_PATH}" ]; then
	echo " App: ${APP_PATH}"
else
	echo " Ryzom.app not found under ${BUILD_DIR} — check the build output above."
fi
echo "=============================================="
