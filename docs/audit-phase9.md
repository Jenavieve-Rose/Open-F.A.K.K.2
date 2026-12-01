# Phase 9 audit record

Standard audit S1 to S10, phase audit A9 and suite T9, run on 1 December 2026 on an Apple M4 Pro under macOS 27.2.1 with Xcode 27.2, against the phase diff `phase-8-gate..v1.0.0`: the self-contained app (`cmake/GameApp.cmake`, `cmake/BundleLibs.cmake`), the player build (`scripts/build-app.sh`, the `macos-app` preset), the session log and crash symbolication (`engine/sys/sys_osx_log.c`, `scripts/symbolicate.py`), the first-start checks (`engine/sys/sys_osx_gamedata.m`), the generated default.cfg (`engine/qcommon/files.cpp`), the build number in the version (`cmake/GitRevision.cmake`), and the player guide (`docs/PLAYING.md`).

Phase 9 was rescoped on 1 December 2026 by the user: the release is **source only** (no Developer ID, no DMG, no distributed binary; the licence question was answered no), and Windows and Linux move past 1.0. It closed the same day at the user's word ("complete 9.8 bump and release") as version 1.0.0, with the items listed under Open left for after 1.0. Chunk 9.2 (settings) is met by the game's own Options menus, which hold the display, controller and sound settings (the user, 1 December 2026); the renderer, sound back end and language (`fs_language`) are console settings, documented in `docs/PLAYING.md`. No CI was run (stopped by the user on 24 November 2026). The gate commit is `5cbb556` (`phase-9-gate`). At the user's word the release tag `v1.0.0` was then moved forward the same day onto the follow-up fixes: settings documented, the silent doors noted for both sound back ends, 1.02 named as the tested version, the first-start check no longer warning on a 1.02 installation, then requiring `pak0.pk3` and `pak1.pk3`, the copy taking every pak folder of the installation (not only the language folders) and adding new paks on later starts, and the installation's `default.cfg` no longer copied (the game uses only the one it writes itself).

## Standard audit

| Id | Result | Evidence |
| --- | --- | --- |
| S1 | Pass | Every macOS target builds with 0 errors and 0 compiler warnings (Ninja Debug, Release and the `macos-app` preset, the last also from a fresh clone). Windows and Linux not built (out of 1.0) |
| S2 | Pass | `clang --analyze` file by file over the phase's 11 changed C, C++ and Objective-C sources: one finding, the deliberate null write in the developer-only `crash` command (`common.c`, chunk 9.5) |
| S3 | Not run | No sanitized run this phase; the changes are build scripts and macOS start-up code outside the sanitized suites |
| S4 | Pass | `scripts/audit.sh` |
| S5 | Not applicable | No new parser of untrusted input (the first-start check reads four bytes of each pak) |
| S6 | Pass | `scripts/audit.sh`; the app carries the licence text of every library inside it (A9.2). The README's documentation images (`docs/readme`) stay at the user's word |
| S7 | Pass | `scripts/vendor-hash.sh --check`: vendored trees unchanged. `scripts/list-forks.py --check`: current |
| S8 | Pass | `scripts/audit.sh`: 0 checks failed |
| S9 | Pass | Each chunk was tested on the built app (T9 below); the two bugs found on the way came from those tests (Findings) |
| S10 | Pass | Design doc ticked for what passed; open items below and in the design doc |

## Phase audit A9

| Id | Result | Evidence |
| --- | --- | --- |
| A9.1 | Pass | `codesign -d --entitlements -` on the app: none (ad-hoc signature; no hardened runtime, which a build made on the player's own Mac does not need) |
| A9.2 | Pass | `Contents/Resources/Licenses`: GPL, Ritual's licence, SDL 3, zlib, minimp3, the Vulkan loader, MoltenVK, OpenAL Soft |
| A9.3 | Pass | `strings` over the app's binaries: no `/Users/` path (the debug map is stripped; symbols stay in the kept dSYMs) |
| A9.4 | Pass | The console shows e.g. `Open-F.A.K.K.2 0.9.0+138.8aaf0ca`; `CFBundleVersion` is the build number and the About box's notice names the commit |
| A9.5 | Pass | Windows and Linux out of 1.0: their build files stay; the deferred register's T2.15, T5.13, T7.10 and T8.8 move past 1.0 |

## Suite T9

| Id | Result | Evidence |
| --- | --- | --- |
| T9.1 | Pass | `codesign --verify --deep --strict` on the app |
| T9.2 | Stand-in passed | A fresh clone from GitHub, built with the guide's command, then a first start in an empty home folder: the data was copied, fakkhouse loaded, 5 minutes ran with no errors, the game quit cleanly. Not run in a real new user account (needs the user's password) |
| T9.3 | Pass | No pk3, dll or exe in the app; no pk3, dll, exe, pak, save or `.cik` among the 5,179 tracked files |
| T9.4 | Pass | A quick save was byte-identical and `config.cfg` carried over after the app was replaced and started again (both copies 0.9.0 at `8aaf0ca`) |
| T9.5 | Pass | `otool -L`: every non-system library is `@rpath` inside the app |
| T9.6 | Not completed | The full regression on the Release build was started against the game's data copy and stopped at the user's word during the sound suite. The unit, boot, SDL, game, cgame, pmove and export suites passed on the Debug build during the phase |
| T9.7 | Open | A fresh, unmodified retail copy is still to be added and compared (the data used so far is a modified install) |

## Findings

| Found by | Problem | Fix |
| --- | --- | --- |
| Launch with `lsof` (9.3) | The bundled Vulkan loader also loaded every MoltenVK and Mesa driver installed on the machine, so two MoltenVKs ran in one process (duplicate Objective-C classes) | The renderer points `VK_DRIVER_FILES` at the bundle's own manifest unless the player chose drivers |
| Crash test (9.5) | After a crash, AppKit's "reopen windows?" alert stopped the next start before the game window, also before the first-start windows | Window state restoration is off (`ApplePersistenceIgnoreState`, `NSQuitAlwaysKeepsWindows`), registered before any AppKit window |
| First-start test (9.1) | The session log was not written when `~/Library` did not exist | The log creates each folder level |

## Open after 1.0

- T9.2 in a real new user account; T9.6's full regression; T9.7, a fresh retail copy.
- From phase 8: T8.2 playthrough and T8.7 scene review (the user's); BUG-001 (sliding doors silent, under PHASE and OpenAL Soft alike) and BUG-003 (memory creep over long sessions).
- Windows and Linux packages and their machine tests.
