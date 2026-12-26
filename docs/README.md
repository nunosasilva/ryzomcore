# ryzom-core docs

- [hairstyle_hat_clip.md](hairstyle_hat_clip.md) — per-character clipping of a hairstyle
  mesh against an equipped hat's volume.

- [build-version-info.md](build-version-info.md): build-time generation of the client version string and build date, and when `macosx-build/build.sh` reconfigures.
- [character-save-versions.md](character-save-versions.md): the version number of a character save and the fixes applied once when the EGS loads an older one (`CCharacterVersionAdapter`).
- [chat.md](chat.md): chat sharing of items, actions, positions and macros, quotes, mentions, emoji and the chat window, from client request to IOS delivery.
- [client-pacs-primitives.md](client-pacs-primitives.md): lifecycle of the client PACS move container and of every `UMovePrimitive` handle held by client objects.
- [logger-binlogs.md](logger-binlogs.md): what the `.binlog` files of the logger service hold (events, contexts), what is not logged, and their retention.
- [macos-build.md](macos-build.md): macOS client build scripts and the two-Mac `lipo` assembly pipeline (fv/steam).
- [crash-debug-logs.md](crash-debug-logs.md): the `nlcrashdbg` macro for temporary crash investigation logs, tagged with the crash group id so the crash report tool can pick them up in `client.log`.
- [needcheck-flag.md](needcheck-flag.md): `CPath::requestFileCheck`, the empty `needcheck.flag` file in the logs folder that tells the launcher to rescan the files when a required file is missing, and where it is called.
- [server-tick-and-player-position.md](server-tick-and-player-position.md): global tick (tick service tocks) and path of a client position to `movePlayer`.
- [gpms-player-speed-check.md](gpms-player-speed-check.md): speed budget of `CWorldPositionManager::movePlayer`, its variables, server-stall detection and known limits.
- [hairstyle_hat_clip.md](hairstyle_hat_clip.md): per-character clipping of a hairstyle mesh against an equipped hat's volume.
- [quic-frontend.md](quic-frontend.md): what QUIC is, the QUIC transport of the frontend service (MsQuic, `WITH_MSQUIC`), and why its code must stay C++11 for the server build.
- [rytranszulip-players.md](rytranszulip-players.md): how RyTransZulip writes in Zulip in the name of the players (account creation, group, permissions of the bot, instance ids in `rtz.ini`).
- [sound-driver-selection.md](sound-driver-selection.md): what the `Auto` sound driver stands for (OpenAL everywhere, XAudio2 fallback on Windows), its limits, and the OpenAL Soft version.
- [shard-admin-tools.md](shard-admin-tools.md): `ryzom/server/tools/shard_admin.py`, the Python replacement of the PHP shard admin tools (kick all players, stop the EGS, shutdown broadcast, connected players, get/send any EGS command) through the admin service; the EGS ark commands for missions and web tools (`resetInventory`).
- [vulkan-static-build.md](vulkan-static-build.md): building the client with `libnel*` and the 3D drivers linked in (static NeL and drivers), and running it in a normal install.
- [log-password-masking.md](log-password-masking.md): `NLMISC::maskPasswords`, which hides the value of `password=`, `pass=`, `pwd=` in the logged command lines and module parameters, and where it is used.
- [target-infos.md](target-infos.md): the fields of `target_infos`, the description of the target of a player that the EGS sends to the web apps, and where the title of an NPC comes from.
- [world-builder.md](world-builder.md): the World Builder, the in-game editor for the scenes of Ark and the fixed decor: rights, keys, saving and merging through Ark (`mSceneEditor`), its files in `save`, the new Lua functions and known limits.
- [ui/README.md](ui/README.md): the XML/Lua interface: how to write a complete window, the boxes that place the elements (`ui/boxes.md`), the data of ryzom-openapi in a window (`ui/api.md`), the native profile window (`ui/profile-window.md`), with the reference of every view, ctrl and group, the styles and templates, the action handlers, the expressions and the Lua functions.
