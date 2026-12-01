# Upstream sources

The folders under `vendor/` are pristine copies of donor code. They are never edited: changes are made in the forked copies under `engine/` and `game/`. `scripts/vendor-hash.sh --check` (run by `scripts/audit.sh`) fails if any file under `vendor/` changes.

Tree hash = SHA-256 of the sorted `shasum -a 256` list of every file in the folder.

| Folder | Origin | Version | Files | Tree hash (SHA-256) | Licence | Copied |
| --- | --- | --- | --- | --- | --- | --- |
| `vendor/ritual` | `fakk2-master/source/source` — Ritual Entertainment's released F.A.K.K.2 tools and source, game version 1.02 | 1.02 | 231 | `798444b10a506ab171538538b783f7cbd3ff5e006cb08f0f3b99a1097dc1bc3b` | Ritual limited licence (`game/LICENSE-ritual.md`) | 2026-11-17 |
| `vendor/openmohaa` | `openmohaa-main` snapshot of https://github.com/openmoh/openmohaa | 0.83.0 (`cmake/identity.cmake`) | 2482 | `7251362f8252c9507fd7d8359df8537cbdad320bb5d397136568244a4f0e3389` | GPL-2.0 (`COPYING.txt`) | 2026-11-17 (exclusions widened 2026-11-19) |
| `vendor/quake3e` | `code/renderervk` and `COPYING.txt` from https://github.com/ec-/Quake3e | commit `dec793de9677bc9c16c7027e8905c2d4f4643a19` (2026-11-15) | 47 | `9934442906688c47fb5d8c5cfbb03ddf04f01c6b9802e34145e7f0e82afbda24` | GPL-2.0 (`COPYING.txt`) | 2026-11-17 |
| `vendor/minimp3` | `minimp3.h`, `minimp3_ex.h`, `LICENSE` and `README.md` from https://github.com/lieff/minimp3 | commit `ea99364f61c14656440e8d77e9c233ccf3124633` (2026-07-27) | 4 | `f6b6f73152fbda11a92a73080aead1f596b7782f39a6bcc7b7238615cbf24b3e` | CC0-1.0 (`LICENSE`) | 2026-11-19 |
| `vendor/sdl3` | https://github.com/libsdl-org/SDL, the build subset: `CMakeLists.txt`, `cmake/`, `include/`, `src/`, `wayland-protocols/`, `build-scripts/` (the SDL 3 rename scripts), `docs/README-migration.md`, `docs/README-cmake.md`, `LICENSE.txt`, `README.md`, `WhatsNew.txt` | 3.4.20, tag `release-3.4.20`, commit `f00dc919ca35b9756316e86c4777392de442f9b2` (2026-11-03) | 1563 | `9c1100d143d4a87c9c4554bd332b9598b62fca3ad2bac4e6f234ebd07f7f4a2c` | zlib (`LICENSE.txt`) | 2026-11-19 |
| `vendor/zlib` | the top-level `*.c`, `*.h`, `LICENSE`, `README` and `ChangeLog` from https://github.com/madler/zlib | 1.3.2, tag `v1.3.2`, commit `da607da739fa6047df13e66a2af6b8bec7c2a498` (2026-02-17) | 29 | `0d0ae21d61cc76aac97aaae8eb299bfa14ea98822554989bfb453f9f30980d44` | zlib (`LICENSE`) | 2026-11-19 |
| `vendor/vulkan-headers` | `include/` (the C headers), `LICENSE.md` and `README.md` from https://github.com/KhronosGroup/Vulkan-Headers | 1.4.363 (`VK_HEADER_VERSION` 363) | 36 | `5ed5361c188075d85ff1ec2da344562143fa71ac1d2c1e7f03949f2327b44fb6` | Apache-2.0 or MIT (`LICENSE.md`) | 2026-11-24 |
| `vendor/openal-soft` | `include/AL/*.h` (al.h, alc.h, alext.h, efx.h, efx-presets.h) and `COPYING` of OpenAL Soft, as installed by Homebrew from https://openal-soft.org/openal-releases/openal-soft-1.25.2.tar.bz2 (SHA-256 `1dbaac44e7579d5bc8847ca8db4b2e8b9fd3961041f35ee20def4958301e1089`). Headers only: the library is loaded at run time (engine/sound/snd_openal.cpp) | 1.25.2 | 6 | `679e474e3d667fc310cb3a81eece5cedad4c293db166b9459c70f5632bc820f0` | headers public domain (their own notice); library LGPL-2.0 or later (`COPYING`) | 2026-11-30 |

## Exclusions

These files were left out of the copies because the tree must hold no Windows binaries or game data (audit S6):

- `vendor/openmohaa`: the `build/` folder, `code/gamespy/qr2/querytest.exe`, `code/gamespy/pt/fpupdate/fpupdate.exe`, `code/thirdparty/libs/win32/SDL2.dll`, `code/thirdparty/libs/win64/SDL2.dll`. Phase 2 also removed the rest of `code/thirdparty/libs/` (SDL2 import and static libraries for Windows and macOS), `code/tools/ommap/libs/pakd.lib` and `jpeg6d.lib`, the SDL2 sources in `code/thirdparty/SDL2-2.32.8/`, and `code/thirdparty/recastnavigation/RecastDemo/cmake/FindSDL2.cmake` (audit S6 and A2.8: no binaries and no SDL2 in the tree).
- `vendor/sdl3`: `test/`, `examples/`, the IDE projects (`VisualC/`, `VisualC-GDK/`, `Xcode/`), `android-project/`, `Android.mk`, the rest of `docs/`, the two PNG images in `src/hidapi/documentation/`, and the upstream agent-instruction files (`AGENTS.md`, `CLAUDE.md`).
- `vendor/zlib`: everything outside the library sources (`contrib/`, `examples/`, `test/`, platform build folders, the PDF manuals).
- All copies: `.DS_Store` files.

## Updating a copy

1. Replace the folder with the new upstream files, applying the exclusions above.
2. Run `scripts/vendor-hash.sh` and record the new hash, version and date in the table.
3. Re-apply any forked changes under `engine/` or `game/` in a separate commit.

<!-- forks:begin -->
## Forked files: openmohaa engine core (phase 1)

Chunk 1.1 copied `code/qcommon`, `code/server`, `code/sys`, `code/sdl` and `code/null` from the `vendor/openmohaa` snapshot above (openmohaa 0.83.0) into `engine/`, with `g_public.h` and `bg_public.h` from `code/fgame` as the interim game API; phase 4 replaced those two with Ritual's FAKK2 game interface (`game/fgame/g_public.h`, through `engine/fakkcompat`). Forked files keep their upstream licence notices (GPL-2.0-or-later; minizip under its zlib-style licence). Line counts are against the vendor copy; `git log -- engine/<path>` gives the reasons. Generated by `scripts/list-forks.py --write`.

| File under `engine/` | Upstream file | Status | Lines changed |
| --- | --- | --- | --- |
| `client/cg_public.h` | — | new |  |
| `client/cl_cgame.cpp` | `code/client/cl_cgame.cpp` | modified | +149 −785 |
| `client/cl_input.cpp` | `code/client/cl_input.cpp` | modified | +111 −206 |
| `client/cl_inv.cpp` | `code/client/cl_inv.cpp` | modified | +32 −20 |
| `client/cl_inv.h` | `code/client/cl_inv.h` | modified | +18 −14 |
| `client/cl_invrender.cpp` | `code/client/cl_invrender.cpp` | modified | +321 −90 |
| `client/cl_invrender.h` | `code/client/cl_invrender.h` | modified | +18 −1 |
| `client/cl_keys.cpp` | `code/client/cl_keys.cpp` | modified | +100 −58 |
| `client/cl_localization.c` | — | new |  |
| `client/cl_lv.h` | — | new |  |
| `client/cl_main.cpp` | `code/client/cl_main.cpp` | modified | +840 −4246 |
| `client/cl_net_chan.cpp` | `code/client/cl_net_chan.cpp` | modified | +4 −107 |
| `client/cl_parse.cpp` | `code/client/cl_parse.cpp` | modified | +38 −513 |
| `client/cl_renderer.c` | — | new |  |
| `client/cl_renderer.h` | — | new |  |
| `client/cl_scrn.cpp` | `code/client/cl_scrn.cpp` | modified | +68 −372 |
| `client/cl_snd.cpp` | — | new |  |
| `client/cl_ui.cpp` | `code/client/cl_ui.cpp` | modified | +706 −2837 |
| `client/cl_ui.h` | `code/client/cl_ui.h` | modified | +3 −44 |
| `client/cl_uiapi.h` | — | new |  |
| `client/cl_uibind.cpp` | `code/client/cl_uibind.cpp` | unchanged |  |
| `client/cl_uibind.h` | `code/client/cl_uibind.h` | unchanged |  |
| `client/cl_uifilepicker.cpp` | `code/client/cl_uifilepicker.cpp` | modified | +1 −1 |
| `client/cl_uifilepicker.h` | `code/client/cl_uifilepicker.h` | unchanged |  |
| `client/cl_uigmbox.cpp` | `code/client/cl_uigmbox.cpp` | modified | +10 −5 |
| `client/cl_uigmbox.h` | `code/client/cl_uigmbox.h` | modified | +14 −0 |
| `client/cl_uiloadsave.cpp` | `code/client/cl_uiloadsave.cpp` | modified | +61 −38 |
| `client/cl_uiloadsave.h` | `code/client/cl_uiloadsave.h` | unchanged |  |
| `client/cl_uimaprunner.cpp` | `code/client/cl_uimaprunner.cpp` | modified | +1 −1 |
| `client/cl_uimaprunner.h` | `code/client/cl_uimaprunner.h` | unchanged |  |
| `client/cl_uimenupatch.cpp` | — | new |  |
| `client/cl_uimenupatch.h` | — | new |  |
| `client/cl_uiminicon.cpp` | `code/client/cl_uiminicon.cpp` | modified | +31 −0 |
| `client/cl_uiminicon.h` | `code/client/cl_uiminicon.h` | modified | +3 −0 |
| `client/cl_uisoundpicker.cpp` | `code/client/cl_uisoundpicker.cpp` | modified | +1 −1 |
| `client/cl_uisoundpicker.h` | `code/client/cl_uisoundpicker.h` | unchanged |  |
| `client/cl_uistd.cpp` | `code/client/cl_uistd.cpp` | modified | +101 −89 |
| `client/cl_uistd.h` | `code/client/cl_uistd.h` | unchanged |  |
| `client/cl_uiview3d.cpp` | `code/client/cl_uiview3d.cpp` | modified | +40 −669 |
| `client/cl_uiview3d.h` | `code/client/cl_uiview3d.h` | modified | +0 −7 |
| `client/client.h` | `code/client/client.h` | modified | +71 −446 |
| `client/keycodes.h` | `code/client/keycodes.h` | unchanged |  |
| `client/keys.h` | `code/client/keys.h` | modified | +5 −0 |
| `client/usignal.cpp` | `code/client/usignal.cpp` | modified | +17 −0 |
| `null/null_client.c` | `code/null/null_client.c` | modified | +5 −23 |
| `null/null_cm.c` | `code/null/null_cm.c` | unchanged |  |
| `null/null_input.c` | `code/null/null_input.c` | modified | +2 −1 |
| `null/null_server.c` | `code/null/null_server.c` | unchanged |  |
| `null/null_snddma.c` | `code/null/null_snddma.c` | modified | +7 −67 |
| `null/null_sys.c` | `code/null/null_sys.c` | unchanged |  |
| `null/null_tiki.c` | `code/null/null_tiki.c` | modified | +12 −5 |
| `qcommon/cm_fencemask.c` | `code/qcommon/cm_fencemask.c` | modified | +4 −8 |
| `qcommon/cm_load.c` | `code/qcommon/cm_load.c` | modified | +335 −63 |
| `qcommon/cm_local.h` | `code/qcommon/cm_local.h` | modified | +1 −1 |
| `qcommon/cm_patch.c` | `code/qcommon/cm_patch.c` | modified | +3 −3 |
| `qcommon/cm_patch.h` | `code/qcommon/cm_patch.h` | unchanged |  |
| `qcommon/cm_polylib.c` | `code/qcommon/cm_polylib.c` | modified | +10 −2 |
| `qcommon/cm_polylib.h` | `code/qcommon/cm_polylib.h` | unchanged |  |
| `qcommon/cm_public.h` | `code/qcommon/cm_public.h` | modified | +1 −2 |
| `qcommon/cm_terrain.c` | `code/qcommon/cm_terrain.c` | modified | +5 −23 |
| `qcommon/cm_terrain.h` | `code/qcommon/cm_terrain.h` | unchanged |  |
| `qcommon/cm_test.c` | `code/qcommon/cm_test.c` | modified | +1 −1 |
| `qcommon/cm_trace.c` | `code/qcommon/cm_trace.c` | modified | +10 −17 |
| `qcommon/cm_trace_obfuscation.cpp` | `code/qcommon/cm_trace_obfuscation.cpp` | unchanged |  |
| `qcommon/cmd.c` | `code/qcommon/cmd.c` | modified | +39 −1 |
| `qcommon/common.c` | `code/qcommon/common.c` | modified | +155 −429 |
| `qcommon/crc.c` | `code/qcommon/crc.c` | unchanged |  |
| `qcommon/crc.h` | `code/qcommon/crc.h` | unchanged |  |
| `qcommon/cvar.c` | `code/qcommon/cvar.c` | modified | +3 −10 |
| `qcommon/files.cpp` | `code/qcommon/files.cpp` | modified | +327 −172 |
| `qcommon/huffman.cpp` | `code/qcommon/huffman.cpp` | modified | +25 −6 |
| `qcommon/ioapi.c` | `code/qcommon/ioapi.c` | unchanged |  |
| `qcommon/ioapi.h` | `code/qcommon/ioapi.h` | unchanged |  |
| `qcommon/md4.c` | `code/qcommon/md4.c` | unchanged |  |
| `qcommon/md5.c` | `code/qcommon/md5.c` | modified | +2 −2 |
| `qcommon/memory.c` | `code/qcommon/memory.c` | modified | +148 −44 |
| `qcommon/msg.cpp` | `code/qcommon/msg.cpp` | modified | +616 −3067 |
| `qcommon/net_chan.c` | `code/qcommon/net_chan.c` | modified | +12 −23 |
| `qcommon/net_ip.c` | `code/qcommon/net_ip.c` | modified | +12 −12 |
| `qcommon/q_math.c` | `code/qcommon/q_math.c` | modified | +12 −80 |
| `qcommon/q_platform.h` | `code/qcommon/q_platform.h` | modified | +21 −49 |
| `qcommon/q_shared.c` | `code/qcommon/q_shared.c` | modified | +10 −69 |
| `qcommon/q_shared.h` | `code/qcommon/q_shared.h` | modified | +2161 −2321 |
| `qcommon/q_version.h` | `code/qcommon/q_version.h` | modified | +12 −4 |
| `qcommon/qcommon.h` | `code/qcommon/qcommon.h` | modified | +62 −174 |
| `qcommon/qfiles.h` | `code/qcommon/qfiles.h` | modified | +1 −29 |
| `qcommon/surfaceflags.h` | `code/qcommon/surfaceflags.h` | unchanged |  |
| `qcommon/unzip.c` | `code/qcommon/unzip.c` | unchanged |  |
| `qcommon/unzip.h` | `code/qcommon/unzip.h` | unchanged |  |
| `sdl/sdl_client.h` | — | new |  |
| `sdl/sdl_input.c` | `code/sdl/sdl_input.c` | modified | +471 −188 |
| `sdl/sdl_mouse.c` | `code/sdl/sdl_mouse.c` | modified | +48 −17 |
| `sdl/sdl_window.c` | — | new |  |
| `sdl/sdl_window.h` | — | new |  |
| `server/bg_public.h` | `code/fgame/bg_public.h` | modified | +52 −832 |
| `server/g_public.h` | `code/fgame/g_public.h` | modified | +17 −957 |
| `server/server.h` | `code/server/server.h` | modified | +45 −118 |
| `server/sv_ccmds.c` | `code/server/sv_ccmds.c` | modified | +11 −1184 |
| `server/sv_client.c` | `code/server/sv_client.c` | modified | +41 −502 |
| `server/sv_game.c` | `code/server/sv_game.c` | modified | +45 −1024 |
| `server/sv_init.c` | `code/server/sv_init.c` | modified | +23 −749 |
| `server/sv_level.c` | — | new |  |
| `server/sv_main.c` | `code/server/sv_main.c` | modified | +42 −188 |
| `server/sv_net_chan.c` | `code/server/sv_net_chan.c` | modified | +1 −126 |
| `server/sv_snapshot.c` | `code/server/sv_snapshot.c` | modified | +44 −377 |
| `server/sv_snd.c` | `code/server/sv_snd.c` | modified | +18 −23 |
| `server/sv_world.c` | `code/server/sv_world.c` | modified | +80 −105 |
| `sys/con_log.c` | `code/sys/con_log.c` | modified | +1 −1 |
| `sys/con_passive.c` | `code/sys/con_passive.c` | unchanged |  |
| `sys/con_tty.c` | `code/sys/con_tty.c` | modified | +4 −4 |
| `sys/con_win32.c` | `code/sys/con_win32.c` | modified | +8 −3 |
| `sys/fakkded_main.c` | — | new |  |
| `sys/new/sys_local_new.h` | `code/sys/new/sys_local_new.h` | modified | +5 −8 |
| `sys/new/sys_main_new.c` | `code/sys/new/sys_main_new.c` | modified | +82 −31 |
| `sys/new/sys_unix_new.c` | `code/sys/new/sys_unix_new.c` | modified | +3 −3 |
| `sys/new/sys_win32_new.c` | `code/sys/new/sys_win32_new.c` | unchanged |  |
| `sys/openfakk2_main.c` | — | new |  |
| `sys/sys_loadlib.h` | `code/sys/sys_loadlib.h` | modified | +7 −12 |
| `sys/sys_local.h` | `code/sys/sys_local.h` | modified | +28 −16 |
| `sys/sys_main.c` | `code/sys/sys_main.c` | modified | +72 −175 |
| `sys/sys_openal.c` | — | new |  |
| `sys/sys_osx.m` | `code/sys/sys_osx.m` | modified | +45 −0 |
| `sys/sys_osx_gamedata.m` | — | new |  |
| `sys/sys_osx_log.c` | — | new |  |
| `sys/sys_unix.c` | `code/sys/sys_unix.c` | modified | +15 −7 |
| `sys/sys_win32.c` | `code/sys/sys_win32.c` | modified | +2 −2 |

### Imported and then removed

| File | Reason |
| --- | --- |
| `qcommon/alias.c` | 4.4: replaced by engine/fakkcompat/fc_alias.c, FAKK2's alias lists in Ritual's layout |
| `qcommon/alias.h` | 4.4: Ritual's game/shared/alias.h is the one header |
| `qcommon/bg_compat.cpp` | 1.7: MOHAA protocol shims, replaced by the FAKK2 structures |
| `qcommon/bg_compat.h` | 1.7: MOHAA protocol shims, replaced by the FAKK2 structures |
| `qcommon/cm_trace_lbd.cpp` | 1.7: MOHAA leaning trace, not in FAKK2 |
| `qcommon/common_light.c` | 1.7: duplicate of common.c for the MOHAA tools |
| `qcommon/json.h` | 1.2: used only by the cURL update checker |
| `qcommon/json.hpp` | 1.2: used only by the cURL update checker |
| `qcommon/localization.h` | 1.2: MOHAA string localisation |
| `sdl/sdl_icon.h` | phase 1 audit: openmohaa window icon; the app bundle has its own |
| `sdl/sdl_snd.c` | 7.1: Quake III's DMA sound output; engine/sound's back ends replaced it |
| `sys/sys_autoupdater.c` | 1.2: cURL updater |
| `sys/sys_curl.c` | 1.2: cURL updater |
| `sys/sys_curl.h` | 1.2: cURL updater |
| `sys/sys_update_checker.cpp` | 1.2: cURL updater |
| `sys/sys_update_checker.h` | 1.2: cURL updater |
| `sys/win_bounds.cpp` | phase 1 audit: Windows platform layer |
| `sys/win_localization.cpp` | 1.2: MOHAA string localisation |
| `sys/win_localization.h` | 1.2: MOHAA string localisation |
| `sys/win_manifest.xml` | phase 1 audit: Windows platform layer |
| `sys/win_resource.h` | phase 1 audit: Windows platform layer |
| `sys/win_resource.rc` | phase 1 audit: Windows platform layer |

## Forked files: Quake3e renderer (phase 5)

Chunk 5.2 copied Quake3e's Vulkan renderer (`code/renderervk` at the commit above) into `engine/renderer` (the front end, `tr_*.c`) and `engine/renderer_vk` (the back end, `vk.c`, and its GLSL), unifdef'd to the Vulkan build, and cut the back-end interface `engine/renderer/rb_api.h` at the seam: `vk_vbo.c` and `vk_flares.c` became the front end's `tr_vbo.c` and `tr_flares.c`. `tr_noise.c` is openmohaa's `code/renderercommon` copy. Ritual's FAKK2 features came from openmohaa's `renderergl1` as new files (`tr_fakk.c`, `tr_sprite.c`, `tr_tikidata.cpp`). The Metal back end, `engine/renderer_mtl`, is new; its shaders are generated from the same GLSL at build time (`cmake/msl.cmake`). Line counts are against the vendor copies; `git log -- engine/<path>` gives the reasons. Generated by `scripts/list-forks.py --write`.

| File under `engine/` | Upstream file | Status | Lines changed |
| --- | --- | --- | --- |
| `renderer/rb_api.h` | — | new |  |
| `renderer/tr_backend.c` | `quake3e/code/renderervk/tr_backend.c` | modified | +121 −849 |
| `renderer/tr_bsp.c` | `quake3e/code/renderervk/tr_bsp.c` | modified | +232 −303 |
| `renderer/tr_bspfile.cpp` | — | new |  |
| `renderer/tr_bspfile.h` | — | new |  |
| `renderer/tr_cmds.c` | `quake3e/code/renderervk/tr_cmds.c` | modified | +12 −96 |
| `renderer/tr_common.h` | `quake3e/code/renderervk/tr_common.h` | modified | +4 −19 |
| `renderer/tr_curve.c` | `quake3e/code/renderervk/tr_curve.c` | modified | +20 −20 |
| `renderer/tr_fakk.c` | — | new |  |
| `renderer/tr_fakk.h` | — | new |  |
| `renderer/tr_flares.c` | `quake3e/code/renderervk/vk_flares.c` | modified | +15 −17 |
| `renderer/tr_image.c` | `quake3e/code/renderervk/tr_image.c` | modified | +109 −434 |
| `renderer/tr_imagefile.cpp` | — | new |  |
| `renderer/tr_imagefile.h` | — | new |  |
| `renderer/tr_init.c` | `quake3e/code/renderervk/tr_init.c` | modified | +170 −905 |
| `renderer/tr_light.c` | `quake3e/code/renderervk/tr_light.c` | unchanged |  |
| `renderer/tr_local.h` | `quake3e/code/renderervk/tr_local.h` | modified | +188 −144 |
| `renderer/tr_main.c` | `quake3e/code/renderervk/tr_main.c` | modified | +100 −25 |
| `renderer/tr_marks.c` | `quake3e/code/renderervk/tr_marks.c` | modified | +1 −1 |
| `renderer/tr_model.c` | `quake3e/code/renderervk/tr_model.c` | modified | +430 −957 |
| `renderer/tr_noise.c` | `openmohaa/code/renderercommon/tr_noise.c` | unchanged |  |
| `renderer/tr_pipelines.c` | — | new |  |
| `renderer/tr_public.h` | — | new |  |
| `renderer/tr_qcompat.c` | — | new |  |
| `renderer/tr_scene.c` | `quake3e/code/renderervk/tr_scene.c` | modified | +57 −78 |
| `renderer/tr_shade.c` | `quake3e/code/renderervk/tr_shade.c` | modified | +169 −436 |
| `renderer/tr_shade_calc.c` | `quake3e/code/renderervk/tr_shade_calc.c` | modified | +113 −11 |
| `renderer/tr_shader.c` | `quake3e/code/renderervk/tr_shader.c` | modified | +479 −362 |
| `renderer/tr_shadows.c` | `quake3e/code/renderervk/tr_shadows.c` | modified | +21 −107 |
| `renderer/tr_sky.c` | `quake3e/code/renderervk/tr_sky.c` | modified | +6 −49 |
| `renderer/tr_sprite.c` | — | new |  |
| `renderer/tr_surface.c` | `quake3e/code/renderervk/tr_surface.c` | modified | +41 −260 |
| `renderer/tr_tikidata.cpp` | — | new |  |
| `renderer/tr_tikidata.h` | — | new |  |
| `renderer/tr_vbo.c` | `quake3e/code/renderervk/vk_vbo.c` | modified | +8 −9 |
| `renderer/tr_world.c` | `quake3e/code/renderervk/tr_world.c` | modified | +12 −2 |
| `renderer_vk/shaders/blend.frag` | `quake3e/code/renderervk/shaders/blend.frag` | unchanged |  |
| `renderer_vk/shaders/bloom.frag` | `quake3e/code/renderervk/shaders/bloom.frag` | unchanged |  |
| `renderer_vk/shaders/blur.frag` | `quake3e/code/renderervk/shaders/blur.frag` | unchanged |  |
| `renderer_vk/shaders/color.frag` | `quake3e/code/renderervk/shaders/color.frag` | unchanged |  |
| `renderer_vk/shaders/color.vert` | `quake3e/code/renderervk/shaders/color.vert` | unchanged |  |
| `renderer_vk/shaders/dot.frag` | `quake3e/code/renderervk/shaders/dot.frag` | unchanged |  |
| `renderer_vk/shaders/dot.vert` | `quake3e/code/renderervk/shaders/dot.vert` | unchanged |  |
| `renderer_vk/shaders/fog.frag` | `quake3e/code/renderervk/shaders/fog.frag` | unchanged |  |
| `renderer_vk/shaders/fog.vert` | `quake3e/code/renderervk/shaders/fog.vert` | unchanged |  |
| `renderer_vk/shaders/gamma.frag` | `quake3e/code/renderervk/shaders/gamma.frag` | unchanged |  |
| `renderer_vk/shaders/gamma.vert` | `quake3e/code/renderervk/shaders/gamma.vert` | unchanged |  |
| `renderer_vk/shaders/gen_frag.tmpl` | `quake3e/code/renderervk/shaders/gen_frag.tmpl` | unchanged |  |
| `renderer_vk/shaders/gen_vert.tmpl` | `quake3e/code/renderervk/shaders/gen_vert.tmpl` | unchanged |  |
| `renderer_vk/shaders/light_frag.tmpl` | `quake3e/code/renderervk/shaders/light_frag.tmpl` | unchanged |  |
| `renderer_vk/shaders/light_vert.tmpl` | `quake3e/code/renderervk/shaders/light_vert.tmpl` | unchanged |  |
| `renderer_vk/shaders/variants.txt` | — | new |  |
| `renderer_vk/vk.c` | `quake3e/code/renderervk/vk.c` | modified | +412 −382 |
| `renderer_vk/vk.h` | `quake3e/code/renderervk/vk.h` | modified | +36 −247 |
| `renderer_mtl/mtl.m` | — | new | |
| `renderer_mtl/mtl_bindings.h` | — | new | |
<!-- forks:end -->
