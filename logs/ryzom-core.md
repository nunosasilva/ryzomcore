# ryzom-core

## 2026-12-24 — ✨ the profile of a player is a native window, made of boxes and of the answers of the API

The tab "Info" of the identity window and the profile opened from the friend list or the target window are no web page any more: `profile.xml` and `profile.lua` read and save through ryzom-openapi (`GET /api/v1/profile`, `GET /ryzom/v1/profile/note`, `POST /app/v1/profile`). A profile already read is shown at once, and one small call checks its version at each opening. Before the first answer the page is drawn with signs that nobody can read in place of the texts. The title follows the game (`UI:VARIABLES:PLAYER_TITLE`). The rewards of the game masters stay on the web page, opened by a button. `docs/ui/profile-window.md`.

What it is made of can be used by any window:

- **Boxes** `vbox`, `hbox`, `grid` (`nel/src/gui/group_box.cpp`, `box_layout.cpp`, `box_widget.cpp`, `box_frame.cpp`): the children are placed by the box, no position is written; frames, scroll bar, separator, percents. Styles of a page in `widgets.xml` (`header`, `note`, `line_label`...). `docs/ui/boxes.md`.
- **`<api>`**, and the attributes `api` and `links` of any element (`api_parser.cpp`, `api_binding.lua`, `ui_links.lua`, `ryzom_api.lua`): the XML names the address and the fields, without a script. `docs/ui/api.md`.
- **Texts of the players**: `bbcode.lua` writes HTML from its own list of tags only; `trusted="false"` on a `html` group refuses Lua, action handlers, interface templates and the identity of the player, `link_target` opens its links in another group. Languages `[fr]` `[en]`... of a biography, English when the one of the client is missing.
- **Emojis** outside the chat: element `emoji_text`, pictures in the bbCode, `emoji_button` opens the picker for any edit box (`emoji_picker_open` with `field`). Lua: `getEmoji`, `emojisToNames`, `getTitleName`.
- **Pictures**: `keep_ratio` and `placeholder` of a `bitmap`.

Fixed on the way:

- A text typed in an edit box that starts with `ui` was shown as a translation key.
- A web picture that cannot be downloaded always gave the red cross: its `placeholder` stays (red cross by default).
- In a `html` page, a blank before the address of a link (` ah:...`) hid an action handler from the check of the trusted pages.
- In a paragraph, what follows a text of several lines is on the same base line, and goes to the next line when there is no room left.

[MEASURED] Lua tests (`ryzom/client/tests/lua/`): 78, 20409, 31, 93 and 36 checks. The layout is the same as the one of `pynel/interface` on 24000 windows made at random. The client was built four times (dev, Linux) and tested by User on the live server on 2026-12-24: own profile, 16 profiles of other players, saving, title, emojis, API cut, nine traps in a biography (none ran), pictures at a dead address; no Lua error. Once the game is loaded, a reading takes 113 to 167 ms, 13 bytes when nothing has changed; a save about 420 ms. The unit test `ut_gui_box_layout` was run with a reduced copy of gtest, not in the real `nel_unit_test`. Windows and macOS not built. The new textures `box_header_border` and `box_header_back` (ryzom-data) need a new atlas.

## 2026-12-24 — 🐛 the title of an NPC is back in the target infos sent to the web apps

The field 12 of `target_infos` (`CCharacter::getTargetInfos()`) was always empty for an NPC: since the merge `6d26fbf6ff` (2026-10-25) of core4, `CAIAliasTranslator::buildBotTree()` cut the name at the `$` before it stored it in the alias-to-name table, and the title is what follows that `$`. The table keeps the full name again, as in `ryzom/rtz`, with the spelling of the primitive. `setNameForNPCAliases()`, `removeNPCAlias()` and `sendAliasToIOS()` now cut the title themselves, so the alias removal and the names sent to the IOS do not change. `ai_alias_translator.cpp` and `creature.cpp` pass a syntax-only g++ check. EGS not built here, not tested on a shard. `docs/target-infos.md`.

## 2026-12-23 — 🐛 the logger service shows the right number of logs in memory

`doHourlyProcess()` (`logger_service.cpp`) cleared the logs in memory but not their counter `_LogInfosSize`: the number displayed by the service ("There are N log entry in memory", "Processing N logs still in memory...") grew without end. The counter is now reset with the logs. Display only, no log was lost. `logger_service.cpp` passes a syntax-only g++ check. LGS not built here, not tested on a shard.

## 2026-12-23 — 🐛 the logger service keeps the logs in memory when its clients reconnect

When a client registered and no other was connected (restart of the only connected service, network cut), `registerClient()` (`logger_service.cpp`) cleared the logs in memory without writing them. The next hourly process then deleted the `minutely_*` files that held them: every log received since the last `hourly_*` file was lost. The logs are now written in an `hourly_*` file with `doHourlyProcess()` before the definitions of the new client replace the old ones. Found and checked by reading the code; `logger_service.cpp` passes a syntax-only g++ check. LGS not built here, no test run, not tested on a shard. `docs/logger-binlogs.md`.

## 2026-12-23 — 🐛 the logger service keeps all the minutely logs left by a crash

At startup, `consolidatePreviousFiles()` (`logger_service.cpp`) loaded every `minutely_*.binlog` left by a crash or a kill in the same storage. `loadLogs()` replaces the content of the storage, so only the last file went in the rebuilt `hourly_*` file, and the others were deleted: up to an hour of logs lost. Each file is now loaded in its own storage, in the order of the dates of their names, and appended with the new `CLogStorage::mergeLogs()` (`log_storage.h`). [MEASURED] standalone program on `log_storage.h` with 4 files: the old way keeps 2 logs, the new one the 8, also after a save and a reload; two definitions with the same name and different params are both kept. `logger_service.cpp` passes a syntax-only g++ check. LGS not built here, not tested on a shard. `docs/logger-binlogs.md`.

## 2026-12-23 — 📝 the XML/Lua interface, how to write a complete window

New `docs/ui/`: a guide with a complete example window (XML and Lua) and its pitfalls (`README.md`), and the reference of the 79 types of views, ctrls and groups with their attributes and Lua properties (`elements.md`), the styles and the 400 templates (`widgets.md`), the 783 action handlers and the procedures (`action-handlers.md`), the expressions, links and database (`expressions.md`), the Lua functions (`lua.md`). The tables are extracted by a script from `nel/src/gui`, `ryzom/client/src/interface_v3` and the files of `interfaces_v3`. [MEASURED] the types and attributes written in the 6151 elements of `interfaces_v3` were compared with the ones extracted from the code; the examples of the guide were checked by a script (types, attributes, styles, templates, parameters, handlers, Lua syntax). The example window was not displayed in the client.

## 2026-12-23 — 📝 what the game binlogs hold

New `docs/logger-binlogs.md`: the events really written by the logger service, what is not logged (dappers, XP gains, stack size changes, outpost results, ...), and the retention: the `hourly_*.binlog` files are never deleted by the service. The query example of the logger service README used `Item_Destroy`, which is not an event: now `Item_Delete`. Read from the code, no real file analysed.

## 2026-12-23 — 🐛 the items with an old atys.ryzom.com/start url are fixed at login

Character save version 30 (`CCharacterVersionAdapter::adaptToVersion30`): in the custom text of the items of every inventory of the character and of the player room, `http(s)://atys.ryzom.com/start/<app>.php` becomes `https://app.ryzom.com/<app>/index.php`, the query is kept. Guild chests and items on sale in the shops are not covered. [MEASURED] the url rewrite passes on sample texts in a standalone program, and `character_version_adapter.cpp` passes a syntax-only g++ check (libxml headers stubbed). EGS not built here, not tested in game. `docs/character-save-versions.md`.

## 2026-12-22 — 🐛 the SQL password is masked in the "Execute command" line too

The fix of 2026-12-20 missed one line: the commands of an object (macro `NLMISC_COMMAND_HANDLER_TABLE_BEGIN` of `nel/include/nel/misc/command.h`, used by `moduleManager.createModule`) log "Execute command: ..." with the raw command. [MEASURED] on arma, start of 2026-12-21 22:13: 7 lines with the password in clear (`session_browser_server.log`, `shard_unifier_service.log`). The macro now logs `NLMISC::maskPasswords(rawCommandString)` (`command.h` includes `string_common.h`); the command still gets the real value. Test: `ut_misc_command` (`objectCommandNeverLogsAPassword`).

Same build, lines found by reading the code (not seen in the logs of arma): new `NLMISC::maskPasswordValue(name, value)` (`***` when the name ends with a password key) for `displayConfigFile` (`CConfigFile::display`), the display of a string variable (`variable.h`) and "Setting variable ... from config file" (`variable.cpp`); `maskPasswords` on the commands logged by `as_module.cpp`, `aes_module.cpp`, `spm_server_patch_manager.cpp`, `ss_service_comms_manager.cpp`, the `SystemCmd` lines of the IOS and the AIS, and the command `test` of the naming service. Tests: `ut_misc_string_common` (`maskPasswordValueByName`), `ut_misc_variable` (`passwordVariableIsNeverDisplayed`).

[MEASURED] a standalone harness built with the real NeL sources (libxml headers stubbed): the old macro prints the password, the new one `***`, a password variable shows `***`; the other changed `.cpp` files only pass a compile or syntax check. nel_unit_test not built here (no gtest). Deployed on arma and the password changed the same day (the one in the old logs is dead); [MEASURED] after the start: the new password is in none of the 115 log files written since, 7 "Execute command" lines show `***`. `docs/log-password-masking.md`.

## 2026-12-20 — 🐛 the SQL password of the shard database is no longer written in the service logs

The `StartCommands` of the shard services (cfg_creator templates `shard_unifier_service_default.cfg`, `session_browser_server.cfg`: `moduleManager.createModule ... ring_db(host=.. user=.. password=SECRET ..)`) were logged in clear at every start: `CCommandRegistry::execute` ("Executing command : '...'") and `moduleManager.createModule` ("Creating module ... with params '...'") printed the whole line [read in the code]. New `NLMISC::maskPasswords` (`nel/src/misc/string_common.cpp`, `.h`) returns a copy of a string where the value of every `password=`, `pass=` or `pwd=` key (any case, also inside a word: `mypassword=`) is replaced by `***`; the value is quoted (backslash escape, an unclosed quote runs to the end) or ends at a space, tab, `)` or `,`. Used at the two sites and at the other leak sites of the same path: the two other "Executing command" lines of `command.cpp` (`executeParsed`, `executeArgs`), `ADMIN: Executing command from network` (`admin.cpp`), the parse warnings of `TParsedCommandLine::_parseParamList` and `TParsedCommandLine::toString` (`module_common.cpp`), which prints the `ring_db`/`nel_db` params in the "Failed to connect to database using ..." warnings and the `initModule with` debug lines of the shard unifier, session browser and simulation services. Only the logged text changes, the commands get the real value. Tests: `ut_misc_string_common` (`maskPasswords*`) and `ut_misc_command` (`executeNeverLogsAPasswordButPassesIt`). [MEASURED] the changed `.cpp` files pass a syntax-only g++ check (libxml headers stubbed) and the `maskPasswords*` cases pass in a standalone harness against `string_common.cpp`; nel_unit_test not built here (no gtest, no build dir): to be run by the next NeL build. Not tested in a running service: the fix needs a rebuild of NeL and of the shard services and their redeploy on arma; the existing logs still hold the password. The "thrown an exception" line of `ICommand::execute` is masked too. Documented in `docs/log-password-masking.md`.

## 2026-12-20 — ✨ new EGS ark command resetInventory

`resetInventory <uid> <inventory>` (`mission_manager/missions_commands.cpp`, next to `deleteInventoryItems`) deletes every item of the `bag`, `pet_animal1` .. `pet_animal7` or `player_room` inventory of an online character: it aborts the exchange, then unlocks and deletes every item, except the pet tickets (`PET_ANIMAL_TICKET`): a pet keeps a pointer on its ticket (`_PlayerPets[].ItemPtr`), so deleting it would leave the pet with a dead item. Any other inventory name prints `ERR: Invalid inventory`, a missing inventory `ERR: Inventory not found`, success `OK`. Documented in `docs/shard-admin-tools.md`. Not built here (EGS not buildable in the sandbox): to be checked by the next EGS build.

## 2026-12-19 — 🗑️ send_characters_to_web removed

`ryzom/server/tools/send_characters_to_web/` (`send_characters_to_web.sh`, `send_character_to_web.sh`) is removed: it copied the XML of the characters by scp to `app@app` of the old infrastructure. The RIBS service `sync_send` of kamitemple on arma replaces it (tick, guilds, outposts and characters as XML, pushed to a write-only rsync module of app and checked there; chantier `synchro-donnees-shard`, decision 16). No CMake target or other file referenced the folder (git grep).

## 2026-12-15 — 🐛 bnp_make unpacks a bnp with an empty entry

`CBigFile::BNP::unpack` read and wrote each entry with `fread(ptr, Size, 1, ...)` / `fwrite(ptr, Size, 1, ...)` and took a result other than 1 for an error; for an entry of 0 bytes both return 0, so the empty `bot_names.txt` of a gamedev.bnp threw `EWriteError` and `bnp_make -u` aborted (SIGABRT, "Write Error in file '.../current/bot_names.txt'") [MEASURED by User, stderr of the build-live run of 2026-12-15 00:13]. Fix (`nel/src/misc/big_file.cpp`): an entry of size 0 is only created, nothing is read or written. `big_file.cpp` passes a syntax-only g++ check; NeL not built here.

## 2026-12-15 — 🐛 bnp_make unpacks the old live bnps again: Latin-1 entry names are accepted

Since 5dd9cad3b5 (28 Oct 2026), `CBigFile::BNP::unpack` refused a whole bnp when one entry name failed `CFile::isSafeFilename`, which wants strict UTF-8. The live `construction_01045.bnp` has the entry `g_sol-\xE9curie.dds` (Latin-1): `bnp_make -u` printed "entry 87 has the unsafe name ..., nothing unpacked" and the build-live data of gingo packed `construction.bnp` with the files of ryzom-data only (live 1052: 16.5 MB -> 5.9 MB, 266 files lost) [MEASURED by User, RIBS log and live.hist]. Fix (`nel/src/misc/big_file.cpp`, `isSafeBnpEntryName`): a name that fails is read again as Latin-1 (one byte, one code point) and must pass the same `isSafeFilename` checks (no separator, no `..`, no control or C1 byte, no Windows-forbidden character); the bytes written are those of the bnp. [MEASURED] the rule on sample names (Latin-1, UTF-8, `../x`, `a/b`, `a\b`, `..`, C1, control, `:`, empty, trailing dot): all as expected; `big_file.cpp` passes a syntax-only g++ check. NeL not built here.

## 2026-12-15 — 🐛 the NeL tools link again: nelgui links OpenSSL after curl

The tools build (ryzom-tools-builder container, build-live of gingo) failed at the link of `zone_painter`: the static `/usr/local/lib/libcurl.a` had undefined references to OpenSSL (`SSL_alert_desc_string_long`, `OpenSSL_version`, `RAND_load_file`, `OCSP_basic_verify`, `BIO_f_ssl`…) [MEASURED by User, in the build log]. `zone_painter` gets curl through `NeL::gui`, and `nelgui` linked `CURL::libcurl` with no OpenSSL after it, while `nelweb` links `CURL::libcurl`, `OpenSSL::SSL`, `OpenSSL::Crypto`; with static libraries the order counts, so the last `libcurl.a` of the link line had no OpenSSL after it [read in the code; the exact link line was not read]. Why the client links anyway was not found. Fix: `nelgui` links `OpenSSL::SSL` and `OpenSSL::Crypto` right after `CURL::libcurl`, as `nelweb` does. Not compiled here: to be checked by the next tools build.

## 2026-12-14 — 🐛 the NeL tools build again: string_view.h includes <cstring>

The tools build (ryzom-tools-builder container, build-live of gingo) failed in `nel/tools/3d/pipeline_max/stored_text.cpp`: "'memcmp' was not declared in this scope" at `nel/include/nel/misc/string_view.h:88` and `:89` [MEASURED by User, in the build log]. `CStringView::operator==` and `!=` call `memcmp`, but the header did not include `<cstring>`; it worked only where another header brought it in first. Fix: `#include <cstring>` in `string_view.h`. A local g++ 15 compiles the header with and without the include, so the error was not reproduced here [MEASURED]: to be checked by the next tools build.

## 2026-12-11 — 🐛 the Windows client builds again with MSVC: ambiguous operator< on enum bounds checks

The Windows client build (ryzom-docker client_win64, MSVC under Wine) failed in `interface_manager.h(427)` and `(437)`: "error C2666: 'operator <': 2 overloads have similar conversions", between the built-in `operator<(uint, CHARACTERISTICS::TCharacteristics)` and `bool operator <(const CSessionId &,uint32)` of `r2_basic_types.h` [MEASURED in the build log]. The bounds checks added by core4 (0f6f9dc268) cast only the left side (`(uint)type < CHARACTERISTICS::NUM_CHARACTERISTICS`); `CSessionId` converts implicitly from `uint32`, so MSVC also counts its `operator<`. GCC built it. Fix: the right side is cast to `uint` too in the four `<` checks of that commit (`interface_manager.h` `isItemCaracRequirementMet` and `getCurrentPlayerCarac`, `skill_manager.h` `isTitleUnblocked` and `isTitleReserved`; the last two were not in the log, same pattern, the build stopped at the first file [HYPOTHESIS that they fail too]); the `>=` checks of the commit are left, `CSessionId` has no `operator>=`. Not compiled here: to be checked by the next Windows client build.

## 2026-12-11 — 🐛 the Linux client starts again on recent glibc: libm is no longer linked statically

The Linux client built after the merge of core4-rendor stopped at start: "symbol lookup error: ryzom_client: undefined symbol: __get_cpu_features, version GLIBC_PRIVATE" [MEASURED by User]. `nm -D ryzom_client` lists no imported math function (`pow`, `exp`, `log`, `sin`, `cos`, `floor`) [MEASURED by User]: the glibc math code is inside the program, so the libm.a of the Steam Runtime scout (old glibc) was linked; its code calls `__get_cpu_features`, which newer glibc no longer export. Cause [read in the code, not checked in the build log]: Lua is now found through `CMakeModules/FindLua.cmake` (core4, caf00c8fac; `CMakeLists.txt` calls `find_package(Lua REQUIRED)` with no version, and `WITH_LUA55` is off), which for Lua 5.3 includes CMake's own FindLua; that one does `find_library(LUA_MATH_LIBRARY m)`, and with `WITH_STATIC_EXTERNAL` the library suffixes put `.a` first (`CMakeModules/nel.cmake`), so it finds libm.a; the client links `${LUA_LIBRARIES}`. The old `FindLua53.cmake` had the same `find_library`; why it did not break before was not found [HYPOTHESIS]. Fix: `FindLua.cmake` sets `LUA_MATH_LIBRARY` to `m` (by name) after the search, in both of its branches: after CMake's module it replaces only the libm item of `LUA_LIBRARIES` (the libm.a path, or `LUA_MATH_LIBRARY-NOTFOUND`; the other items such as `dl` are kept), and its own Lua 5.5 search links `m`, so the linker takes the shared libm, as the static libxml2 dependencies already do for the C runtime libraries. Being plain variables set after the search, they also win over a libm.a already cached in `LUA_MATH_LIBRARY` by an existing build folder [DOC: a normal variable hides a cache entry of the same name]. No image rebuild: with the Makefile and Ninja generators CMake re-runs its configure when a module it loaded changes [DOC]. [MEASURED] with CMake 3.22 on a small test project (suffixes `.a .so`, a fake liblua.a): `LUA_LIBRARIES` = `liblua.a;m;dl` with `-DLUA_MATH_LIBRARY=.../libm.a` in the cache and without it, `liblua.a;m` with `WITH_LUA55` (own branch). The client was not compiled here: to be checked by the next client build (`nm -D ryzom_client` must list `pow@GLIBC_...` and the like).

## 2026-12-11 — 🐛 the Linux client links with a static libvorbisfile again

The Linux client build (ryzom-docker client_linux, fv) failed at the link of `ryzom_client`: `libvorbisfile.a` had undefined references to `vorbis_synthesis`, `vorbis_packet_blocksize`, `vorbis_synthesis_halfrate_p` and others of libvorbis [MEASURED in the build log]. The merge of core4-rendor (9ef12db0c0) changed the link of `nelsound` from `${VORBISFILE_LIBRARY} ${VORBIS_LIBRARY}` to `Vorbis::vorbis Vorbis::vorbisfile`; with static libraries the linker takes from an archive only the symbols needed by what comes before it, so libvorbis came too early [read in the diff 73a46633da..HEAD]. Fix: `nel/src/sound/CMakeLists.txt` links `Vorbis::vorbisfile` before `Vorbis::vorbis`, and `CMakeModules/FindVorbis.cmake` gives `Vorbis::vorbisfile` the interface link library `Vorbis::vorbis`, so every target that links vorbisfile gets vorbis after it. The Hunter build is unchanged (its `vorbis::vorbisfile` target carries its own dependencies [HYPOTHESIS, not checked]). Not compiled here: to be checked by the next client build.

## 2026-12-11 — 🐛 QUIC transceiver of the frontend service builds in C++11 again

The server build (ryzom-docker, gcc 4.8, C++11) failed in `ryzom/server/src/frontend_service/quic_transceiver.cpp`, code of core4 [MEASURED in the build log]: `std::make_unique` (C++14) in the two constructors of `CQuicTransceiver`, and `CSynchronized<...> s_QuicTransceivers;` built without a name, while before C++14 `CSynchronized` is `CUnfairSynchronized` (Linux) or `CFairSynchronized` (Windows), whose only constructor took a name. Fix: `m(new CQuicTransceiverImpl())`, and a default constructor for `CUnfairSynchronized` and `CFairSynchronized` in `nel/misc/mutex.h` (their mutexes already have one). New doc `docs/quic-frontend.md` (what QUIC is, the transport of the FES, the C++11 constraint). Not compiled here: to be checked by the next server build, which only reached 49 % (other C++14 code of core4 may follow) [HYPOTHESIS].

## 2026-12-11 — 🐛 bitmap_png.cpp builds with libpng 1.2 again

The server build (ryzom-docker, Steam Runtime scout, libpng 1.2) failed after the merge of core4-rendor: `CBitmap::readPNG()` (core4 commit 9c4c086746) casts to `png_alloc_size_t`, a type that libpng 1.2 does not have ("'png_alloc_size_t' was not declared in this scope", `bitmap_png.cpp:204`) [MEASURED in the build log]. `bitmap_png.cpp` now defines it as `png_uint_32`, the size type of `png_malloc()` in libpng 1.2, when `PNG_LIBPNG_VER < 10400` [HYPOTHESIS: the type appeared in libpng 1.4, not checked against the 1.2 headers]. No change with libpng 1.4 and newer. Not compiled here (no libpng headers in the sandbox): to be checked by the next server build.

## 2026-12-11 — 🔀 Merge of feature/core4-rendor into main/rendor-staging

`origin/feature/core4-rendor` (fec7809342) merged into `main/rendor-staging`. 19 files were in conflict (56 blocks), resolved after a review block by block:

- Sound (NeL OpenAL and XAudio2 drivers, vorbis decoder, mixer): core4's rework is kept (OpenAL device reopen without hold-on-disconnect, ring of submitted XAudio2 buffers, reverb HF limit from the environment flag, end of stream after 32 vorbis holes). Our lines of the #178 commits that git had merged outside the conflict blocks (OpenAL device-lost members, XAudio2 buffer wait functions) are removed with them: they no longer matched core4's headers. Core4's `CSourceXAudio2` replaces our 2026-10-26 guard of `updateState()` (a playing source without voice was marked stopped and returned): in core4 every path that destroys the voice (`release()` -> `stop()`, a format change in `preparePlay()`, a failed `restartVoice()`) sets `_IsPlaying = false` [read in the code, not run]. The `nlcrashdbg(6524326, ...)` lines "updateState: playing without voice" and "waitQueuedBuffers: destroy voice (flush timeout)" go away with our code; the lines of `release()`, of the format change, of the driver creation and of the refused sample rate in `preparePlay()` (added back by hand) stay.
- OpenAL Soft stays at 1.24.3 (core4's `HunterConfig.cmake`, `vcpkg.json`): 1.25 needs C++20, the Linux client builds in Steam Runtime scout with GCC 9.
- Sound driver `Auto`: OpenAL on every platform; on Windows `createDriver()` falls back to XAudio2 when the OpenAL driver cannot be made. The message of `ESoundDriverCantCreateDriver` for a driver not available on the platform is fixed (it used the comma operator and kept only the name). See `docs/sound-driver-selection.md`.
- `ryzom/client/src/login.cpp` (`selectShard`): our secure login (protocol 3, POST) is kept; core4's `HttpClient.lastError()` is added to both "error code 11" messages.
- `frontend_service.cpp`, `guild.cpp`, `p_thread.cpp`: core4's side (include order of `windows.h`, blank line, `nullptr`).

Not compiled nor tested at the time of the commit (decision of User).

## 2026-12-10 — 🔐 Shard database connections in TLS with a verified CA (option `ca`)

A MariaDB server that requires TLS 1.2 refused the shard: the libmysqlclient
5.5 it was linked with only speaks TLS 1.0 (yaSSL). The server build now links
MariaDB Connector/C (`libmariadb.so.3`, built in the ryzom-docker server image):
`CMakeModules/FindMySQL.cmake` also looks for the name `mariadb`, before the
static `mariadbclient`.

`CConnection::connect(const TParsedCommandLine &)` (`server_share/mysql_wrapper`)
reads a new optional parameter `ca=<CA file>` next to `host`, `user`, `password`,
`base`, `port`. Set, the connection requires TLS (`MYSQL_OPT_SSL_ENFORCE`) and
checks the certificate of the server against that CA (`MYSQL_OPT_SSL_CA`,
`MYSQL_OPT_SSL_VERIFY_SERVER_CERT`); a failed check fails the connection, it
never falls back to clear text. A server built against another client library
than MariaDB Connector/C does not connect at all when `ca` is set (warning,
fatal in SQL strict mode). Absent or empty: nothing changes.

`cfg_creator`: `create_cfgs.py` reads `[db_ring] ca` of `shard.ini` and gives
`sql.cfg` a `DBCaOpt` (` ca=<file>` or empty), added at the end of every
`ring_db(...)` and `nel_db(...)` of `shard_unifier_service_default.cfg` and
`session_browser_server.cfg`. Not compiled nor run yet.

## 2026-11-11 — 🐛 Player speed budget in GPMS, speed forced to 0 while afk

Moving while sit or afk was possible with a modified client: the server only forced the speed to 0 when sitting. `CCharacter::applyCurrentSpeed()` (extracted from `applyRegenAndClipCurrentValue`) now also does it while afk, `setAfkState()` recomputes it at once, and refuses afk on a mount. The client leaves afk when a move input is pressed, and no longer shows the "speed factor is zero" message while afk.

Forcing the speed to 0 exposed rubber-banding in `CWorldPositionManager::movePlayer`: a move was cancelled whenever two positions carried the same game tick (leaving afk, lag, mounting). The tick-based `maxDist` is replaced by a credit counted in real time (arrival time of the messages), with a floor, a reserve that grows while moving and a surplus for server stalls (the tick is global, a late tick is a stall of the whole server). New `gpms` variables (`SpeedBudget*`, `SpeedRunLogMinSeconds`) and a `SpeedRun` log of long runs above the speed limit. A client silent more than ~2 s still gets rubber-banding when its positions arrive in one burst: accepted, see `docs/gpms-player-speed-check.md` and `docs/server-tick-and-player-position.md`.

## 2026-10-30 — ✨ nlcrashdbg: debug logs tagged with a crash group id

Added the `nlcrashdbg(id, "format", ...)` macro in `nel/include/nel/misc/debug.h`.
It is an `nlinfo` prefixed with `CRASHDBG #<id>`, where `<id>` is the id of the
first report of a crash group. The tool that sends crash reports reads
`client.log`, so it can pick those lines up and send them with the report, and
they can all be removed with a grep once the crash is fixed. Not compiled in a
full client build or run yet. See `docs/crash-debug-logs.md`.

## 2026-10-06 — 🐛 Validate client-supplied values in EGS callbacks

Crash found from a dump: a `CLIENT:EXCHANGE:ADD` message with an invalid source
inventory (65535) made `CExchangeView::putItemInExchange()`
call `getItem()` on a NULL inventory (`CCharacter::getInventory()` returns NULL
for an unknown inventory). Hardened it and the other EGS callbacks that use
values read from client messages without checking them. `nlassert` does
nothing in release builds on Linux (`NLMISC_BREAKPOINT` is empty), so the code
went on with the bad value.

Exchange: `putItemInExchange()` and `putItemInFirstEmptyExchangeSlot()` check
the inventory, slot and exchange slot; `itemExchangeToBag()` checks the
exchange slot.

NULL pointers and out of range indexes: `sendItemInfos()` (guild and room
inventories) and `CGuild::getAndSyncItemInfoVersion()`, `buyPhraseByIndex()`,
`sellItem()`, `clientEventSetItemCustomText()` and its callback,
`cbClientPvPSetNeutralAllegianceGuild()`, `buildBuildingTradeList()`,
`CCharacterShoppingList::buyItem()` (faction points), `CRewardSharing`
(`userItemSelect()` for a user that is not a candidate, `userValidSelect()`
off by one), `cbClientMissionWake()` and `abandonMission()` (missing or invalid
template), `sendNpcMissionGiverIconDesc()` (missing creature),
`CR2GiveItem::giveItemGranted()` (character no more online),
`cbClientGuildSetGrade()` (grade >= `EndGuildGrade`).

Character creation: `checkCreateParams()` now refuses an unknown `People`
(`setStartStatistics()` dereferenced a NULL race sheet) and visual values that
do not fit the visual property bit fields (hair, colors, morph targets, eyes,
tattoo, gabarits). The official client only sends values inside these ranges.

`cbHarvestDeposit()` (`CLIENT:HARVEST:DEPOSIT`) returns early: the rest of the
function is dead code ending in `nlerror()`, which calls `abort()` on Linux.
The official client no longer sends this message, only a modified one could.

Also fixes `CTeamManager::joinLeagueDecline()`, which read the team invitor
instead of the league invitor when informing the players.

No debug/test steps: not reproducible on demand; validation relies on code-level
reasoning. Not compiled nor run when written.

## 2026-09-22 — ✨ Clip hairstyle mesh against equipped hat volume (HAT_SLOT)

`ajout_hat_slot__hair_clip_alpha.md`: wide hairstyles (`HEAD_SLOT`) visually poking
through hats (`HAT_SLOT`, added separately in `ajout_hat_slot.md`) are now fixed by
building, per character and only while both slots are occupied, a private (never
shape-bank-shared) copy of the hairstyle mesh with the geometry inside the hat's volume
actually cut away — a real geometric clip, computed once at equip time. New module
`ryzom/client/src/hairstyle_hat_clip.{h,cpp}`; see `docs/hairstyle_hat_clip.md` for the
full design (coordinate-space handling, the `<hatShapeName>_mask.shape` clipping-volume
convention, the clipping algorithm, and known limitations).

Driven from a new `CPlayerCL::updateVisible()` override (`player_cl.h`/`.cpp`), not from
`updateVisualPropertyVpa()`: the latter runs before the character's skeleton is fully
configured for the frame (bone world matrices still default/identity, character scale not
yet reflected), which produced three distinct "skeleton not ready" symptoms during
testing (unresolved bone matrices, halved-scale positions, and world-space coordinates
imprecise enough to swamp the sub-centimeter containment test on a large continent) before
landing on `updateVisible()` and an explicit recenter-on-the-bone-position step.

Two small public accessors added to the engine, both previously missing: `CMeshGeom::
getBonesName()` (`nel/include/nel/3d/mesh.h`) and `CMeshMRMSkinnedGeom::getLodGeomorphs()`
(`nel/include/nel/3d/mesh_mrm_skinned.h`, though `getGeomorphs()` already existed there
doing the same thing under a different name — worth deduplicating later, not done here).

`entity_cl.cpp`'s `SInstanceCL::updateCurrentFromLoading()` gained two `(IA_AGENT_DEBUG)`-
tagged log lines during testing (kept out of the final commit) to confirm
`KeepHiddenWhenLoaded` — already-existing engine plumbing — was being respected correctly
for hiding the normal (shared) hairstyle instance while a clipped one is active.

## 2026-09-23 — 🐛 Clear client PACS primitive handles before releasing the container

`releasePACS()` (`ryzom/client/src/pacs_client.cpp`), the only place where the
client destroys its PACS move container, now first calls
`EntitiesMngr.removeCollision()` (entity `_Primitive` and user entity
`_CheckPrimitive`) and the new `CEntityManager::removeShapePrimitives()`
(the `Primitive` of every Lua shape instance, IG zone shapes included). No
client entity or shape can keep a handle on a primitive freed with its
container, whatever path leads to the release (`CContinent::select()` or
`CContinent::unselect()`).

Before this, IG zone shapes were skipped by `CEntityManager::removeInstances()`
in `CContinent::unselect()` and kept dangling primitive handles, later passed to
`removePrimitive()` of the next container (notably from
`CEntityManager::release()` on FarTP reselect). The ownership guard in
`CMoveContainer::removePrimitive()` only compares addresses, and primitives are
plain `new`/`delete` objects, so a freed address reused by a live primitive of
the new container would have let a stale handle remove it.

Entity primitives are recreated as before by `CEntityManager::changeContinent()`.
Shape primitives are not recreated: a shape surviving its container keeps its
3D instance without collision. Shape primitives of a hibernated container
(indoor switch) are intentionally left in place and remain covered only by the
`removePrimitive()` ownership guard.

No debug/test steps: the crash is not reproducible on demand; validation relies
on the code-level reasoning (single container destruction point). Documented in
`docs/client-pacs-primitives.md`.

## 2026-09-22 — 🐛 Fix PACS removePrimitive use-after-free crash on FarTP

PACS removePrimitive crash chantier (`fix_pacs_remove_primitive_crash.md`): the Windows client crashed with EXCEPTION_ACCESS_VIOLATION_READ in `NLPACS::CMoveContainer::removePrimitive` (`freePrimitive`/`delete`, move_container.cpp:1499) during a FarTP character reselect (stack: removePrimitive <- releaseMainLoopReselect release.cpp:257 <- CFarTP::disconnectFromPreviousShard far_tp.cpp:1169). `removePrimitive` never checked that the primitive belonged to the container before dereferencing and deleting it, so a dangling `UMovePrimitive` handle (primitive already freed by a previous container, released by `releasePACS()` on every continent switch) hit the unconditional walk + delete. `removePrimitive` now returns early when the primitive is not in `_PrimitiveSet` (pointer comparison only, no dereference), making removal idempotent and safe across container recreations; a `nlwarning` traces the ignored dangling handles (client entity/continent lifecycle cleanup stays a separate topic). Valid removal paths are unchanged.

## 2026-09-16 — ✨ Add smoothing angle property to material

Added `CMaterial::_SmoothingAngle` (float, sentinel `-1.0` = never set) on
branch `feature/shape-smoothing-property`, purely as tool metadata for Ryzom
Forgery ("Patina") to store and retrieve the per-material normal-smoothing
angle the user set, directly inside the `.shape` itself, without an external
sidecar. Never read by rendering, which still relies solely on the
already-baked normals (`VertexBuffer.channels["Normal"]`).

`CMaterial::serial()` bumped from `serialVersion(9)` to `serialVersion(10)`,
serializing `_SmoothingAngle` only for `ver >= 10` (defaulting to `-1.0`
otherwise), following the same per-version branching pattern already used for
every other field added since version 2. A client older than version 10
refuses to load a `.shape` written with this new field (`ENewerStream`,
`_ThrowOnNewer` defaults to `true`) rather than silently corrupting it --
client/server rollout is handled entirely by Nuno.

Validated with a standalone round-trip test (`test_smoothing_angle.cpp`,
`CMemStream`, built via `ryzom-docker/build.sh tools`): default material ->
`getSmoothingAngle() == -1.0f`; round-trip of `42.5f` -> exact value
recovered. Test file and its temporary CMake target were removed after
validation, never committed. Required by
`project-todos/pynel/material_smoothing_angle_field.md` (Python mirror) and,
through it, `project-todos/forgery/smooth_normals.md` (Patina's per-material
Smoothing UI), both closed the same day this was validated end-to-end.

## 2026-09-09 — 🐛 Fix ryzom_export dragging in MFC on Windows

Building the NeL/Ryzom tools for Windows (`ryzom-docker`'s new `tools_win64` target) failed on `ryzom_export` with `fatal error C1083: Cannot open include file: 'afxwin.h'`. Its `master/easy_cfg.cpp`/`ContinentCfg.cpp` sources (added to the target by the previous `land_export` port above) are genuinely platform-independent, but on Windows they still `#include "stdafx.h"`, which resolves to `master/StdAfx.h` — the 3ds Max plugin's own precompiled header, which unconditionally pulls in `afxwin.h`/`afxext.h`/etc. unless `_CONSOLE` is defined (the standard MFC escape hatch for non-MFC targets sharing that file). `ryzom_export` never defined it.

Fixed in `ryzom/tools/leveldesign/export/CMakeLists.txt` by adding `TARGET_COMPILE_DEFINITIONS(ryzom_export PRIVATE _CONSOLE)`. `ryzom_export` isn't an MFC application and neither `easy_cfg.cpp` nor `ContinentCfg.cpp` actually use MFC, so this has no effect beyond skipping that unconditional include block — no need to install the optional MFC Visual Studio component in any build toolchain.

Validated end-to-end via `ryzom-docker`'s `tools_win64` target: the full NeL/Ryzom tools set (including `ryzom_export`, `land_export`, `zviewer`, and everything else) now builds successfully for Windows.

## 2026-09-06 — 🐧 Port land_export/ryzom_export to Linux

`ryzom_export` (the NeL/Ryzom level-design export library, `ryzom/tools/leveldesign/export/`) was only ever added to the CMake build under `IF(WIN32)`, so `land_export`/`ryzom_landexport` — which link against it for `CTools`'s file/directory utilities — failed to link on Linux with `cannot find -lryzom_export`.

Ported `CTools` (`export/tools.cpp`): every method now has a POSIX implementation alongside the existing Windows one (`#ifdef NL_OS_WINDOWS`/`#else`), built on `NLMISC::CPath`/`NLMISC::CFile` (`getCurrentPath`/`setCurrentPath`, `createDirectoryTree`, `fileExists`, `getFileModificationDate`, `getPathContent`, `copyFile`). `fileDateCmp`'s FILETIME overload converts the raw Windows FILETIME components (persisted in zone-region data) to a Unix epoch via the standard `(filetime - 116444736000000000) / 10000000` formula.

Ported `CExport::getAllFiles`/`CExport::searchFile` and the ad-hoc directory listing in `CExport::newExport` (`export.cpp`) from `WIN32_FIND_DATA`/`FindFirstFile`/`FindNextFile` to `NLMISC::CPath::getPathContent`-based enumeration, and replaced the remaining raw `GetCurrentDirectory`/`SetCurrentDirectory` calls in `doExport`/`generateIGFromFlora` with the now-portable `CTools::pwd`/`CTools::chdir`. Fixed several hardcoded `"\\"` path separators to `"/"` (`_OutIGDir`, `_InLandscapeDir`, `sContinentDir`, the plant-lookup path in `generateIGFromFlora`, and — found only once Nuno tested the tool for real — four more in `land_export_lib/export.cpp`'s `CExport::treatPattern`).

Discovered mid-port that `CExport::newExport` depends on `SContinentCfg`/`IEasyCFG` (`ryzom/tools/leveldesign/master/ContinentCfg.cpp`/`easy_cfg.cpp`), which live in the `master/` MFC app and were never compiled by any CMake target on any platform. Both files are otherwise fully portable (their `#include "stdafx.h"` is the only Windows-specific line, now guarded); added them directly to `ryzom_export`'s CMake sources instead of pulling in all of `master/`.

`ryzom/tools/leveldesign/CMakeLists.txt`'s `ADD_SUBDIRECTORY(export)` is now gated only by `IF(WITH_LIGO)` (previously also required `IF(WIN32)`); `land_export_lib/CMakeLists.txt` needed no change since it already linked `ryzom_export` unconditionally.

Validated end-to-end: `ryzom_export`, `ryzom_landexport` and `land_export` all build and link successfully via `ryzom-docker`'s tools build, and Nuno confirmed `land_export` runs correctly against real data.
