# Vulkan driver environment knobs

The Vulkan driver reads the environment variables below; most are read once at
startup in `CDriverVulkan::CDriverVulkan()`
(`nel/src/3d/driver/vulkan/driver_vulkan.cpp`), a few diagnostics are read
lazily on first use. Every recognized variable that is set is logged once at
startup (`Vulkan: environment NAME=value`, or
`Vulkan: NAME=value ignored in final build`). Values are sanitized and
truncated, path-like values are reported only as `<set>`, and the pipeline
cache path/tag variables are only reported when the opt-in on-disk cache is
enabled.

## Development vs final builds

`FINAL_VERSION` is a build option (`-DFINAL_VERSION=ON` for a release build;
the CMake default is ON, the development/static harness builds use OFF). In a
final build all **Developer A/B** variables are ignored and the default
behaviour is used, so a stray variable in a player's or packager's environment
cannot silently change rendering. Variables in the **Diagnostics and tooling**
and **Pipeline cache** tables below are still honoured in both build modes.

## Developer A/B knobs (ignored when `FINAL_VERSION=ON`)

| variable | effect |
|---|---|
| `NLVK_MEGA=0` | Use the simple fallback shader where possible instead of the mega path. |
| `NLVK_MEGA=1` | Force the mega path on material classes `canUseMegaPath()` normally declines. |
| `NLVK_GPUSKIN=0` | Disable `glsl3vi` GPU skinning; use CPU skinning. |
| `NLVK_NOVP=1` | Report no vertex programs (forces engine fallbacks; debug). |
| `NLVK_NOUBO=1` | Disable builtin UBO support (`supportBuiltinUBO()` false). |
| `NLVK_NOCLIP=1` | Disable clip distances / user clip planes. |
| `NLVK_NOQUERIES=1` | Disable occlusion queries. |
| `NLVK_NOCULL=1` | Disable face culling (diagnostic). |
| `NLVK_TESTTRI=1` | Draw an extra debug test triangle at frame start. |
| `NLVK_TEXTEST=1` | Run the texture blit self-test. |
| `NLVK_FORCECLEAR=1` | Force the main render-pass clear colour to magenta `(1,0,1,1)`. |
| `NLVK_VB_SHADOW=<any>` | Set (any value, conventionally `=0`) to disable the cached host shadow for `CpuReadWrite` vertex buffers. |
| `NLVK_NO_VB_SNAPSHOT=<any>` | Set (any value, conventionally `=1`) to disable the CpuReadWrite shadow-to-ring snapshot (falls back to persistent/sync or write-through). |
| `NLVK_NO_PARTIAL_UPLOAD=<any>` | Set (any value, conventionally `=1`) to disable the partial-write host-shadow path for `PartialWrite`/`UnsynchronizedWrite` vertex buffers (write-through fallback). |
| `NLVK_NO_TEX_CLEAR=<any>` | Set (any value, conventionally `=1`) to skip zero-clearing freshly created images (leaves undefined pixels). |
| `NLVK_VB_UNCACHED=<any>` | Set (any value, conventionally `=1`) to request uncached host memory for `CpuReadWrite` vertex buffers (A/B for the cached-memory fix). |
| `NLVK_VB_INFLIGHT=N` | For positive `N`, add `N` frames of margin before deferred vertex-buffer frees run (`0`/unset disables the margin). |
| `NL3D_FARDBG=1` | Fill the far terrain atlas with a magenta sentinel and report unwritten texels. The old name `RYZOM_FARDBG` is also accepted in development builds. |

`NLVK_MEGA` matches exact `"0"` and `"1"`; `NLVK_GPUSKIN` matches only exact
`"0"`. The other variables test presence unless noted.

## Diagnostics and tooling (honoured in final builds)

| variable | effect |
|---|---|
| `NLVK_VALIDATION=1` | Enable Khronos Vulkan validation layers. Requires the validation layer to be installed; driver init fails if it is unavailable. |
| `NLVK_STATS=1` | Log the periodic `Vulkan stats:` frame/draw breakdown. |
| `NLVK_TEXDBG=<substr>\|1` | Log texture create/share/region-upload events for matching share names (or all). |
| `NLVK_PRESENT_LOG=1` | Log present/acquire/submit results. |
| `NLVK_RT_FEEDBACK_DBG=1` | Log render-target feedback-loop diagnostics. |
| `NLVK_VP_DUMP=<dir>` | Write rejected GLSL sources to `<dir>/failN.glsl` if shader compilation fails. |
| `NLVK_SCREENSHOT=<path>` | Enable the built-in screenshot debug hook; writes binary PPM (P6) captures (`<path>` for a single dump, `<path>.<frame>.ppm` in sequence mode). |
| `NLVK_SCREENSHOT_SEQ=1` | With `NLVK_SCREENSHOT`, dump every 600 frames (`NLVK_SCREENSHOT_EVERY` overrides). |
| `NLVK_SCREENSHOT_EVERY=N` | Dump every `N` frames (requires `NLVK_SCREENSHOT`). |
| `NLVK_SCREENSHOT_FRAME=N` | Frame number for the single dump (default 120); also the minimum frame in sequence/every mode. |

Several diagnostics are presence-tested (`getenv(...) != NULL`): `NLVK_VALIDATION`,
`NLVK_STATS`, `NLVK_PRESENT_LOG`, `NLVK_RT_FEEDBACK_DBG` and
`NLVK_SCREENSHOT_SEQ` are enabled even when set to `0` (use unset to disable).
`NLVK_TEXDBG` matches its value (`1` = all, otherwise a name substring), and
`NLVK_SCREENSHOT_FRAME` is parsed as a number.

## Pipeline cache

The on-disk pipeline cache is **off by default** (opt-in with
`NLVK_PIPELINE_CACHE=1`; any nonzero value enables it, `=0` is the explicit-off
spelling). When disabled, the driver still uses an in-memory Vulkan pipeline
cache for the session.

| variable | effect |
|---|---|
| `NLVK_PIPELINE_CACHE=1` | Opt in to the on-disk pipeline cache (`=0` is explicit off). |
| `NLVK_PIPELINE_CACHE_PATH=<path>` | Explicit pipeline cache file path. |
| `NLVK_PIPELINE_CACHE_DIR=<dir>` | Directory for the default pipeline cache file. |
| `NLVK_PIPELINE_CACHE_TAG=<tag>` | Override the build/GPU cache tag (normally set from `RYZOM_VERSION`/client version). |

When `Driver3D` is explicitly Vulkan, the client checks/sets
`NLVK_PIPELINE_CACHE_PATH`, `NLVK_PIPELINE_CACHE_DIR` and
`NLVK_PIPELINE_CACHE_TAG` before driver creation (`ryzom/client/src/init.cpp`);
it does not set `NLVK_PIPELINE_CACHE` itself.

## Harness use

The QA and debugging scripts under `tmp/harness-runs/` are development-build
harnesses (`FINAL_VERSION=OFF`) and rely on `NLVK_MEGA`, `NLVK_GPUSKIN`,
`NLVK_VALIDATION`, `NLVK_STATS`, `NLVK_TEXDBG`, `NLVK_VB_INFLIGHT` and the other
development knobs described above. Do not use a `FINAL_VERSION=ON` build for
those A/B runs.
