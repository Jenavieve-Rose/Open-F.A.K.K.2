# Phase 8 audit record

Standard audit S1 to S10, phase audit A8 and suite T8, run on 30 November and 1 December 2026 on an Apple M4 Pro under macOS 27.2.1 with Xcode 27.2, against the phase diff `phase-7-gate..phase-8-gate`: suite T8 (`tests/unit/Campaign.h`, `tests/unit/CampaignTests.cpp`, T8.5 in `tests/unit/RendererTests.cpp`, `scripts/soak.sh`), the gate on test commands (`engine/qcommon/cmd.c`), the autorelease pool round each frame on macOS (`engine/sys`), the interface leaks fixed (`engine/uilib`, `engine/client`), and the play-testing commits made between the phase 7 gate and this phase (vertical sync, quick save keys, model shadows, PHASE walls, the fountain stutter).

No CI was run for this gate (the user stopped GitHub Actions on 24 November 2026). Windows evidence is a local mingw-w64 cross-build; Linux was not built (no toolchain on this machine).

Suite T8 walks the campaign in the order the levels' own exits chain them, read from the data rather than guessed from map names: a level ends in a `trigger_changelevel` brush or in a script thread (its last cinematic, or that cinematic's skip thread) that runs `map <next>`. `Campaign.h` holds the 38 steps: the 30 maps of retail `pak0` (the hub, cemetery, five times; fakkhouse and homes1 twice), and, because the community 1.4 `pak4.pk3` ships its own `maps/blood.scr`, blood's exit through pak4's maf207, maf208 and maf211 back to cemetery. That is what a retail 1.4 install does.

The gate was closed at the user's word ("complete phase 8") with the items that need the user, other machines or more work left open below: the manual playthrough (T8.2) and the scene review (T8.7, chunk 8.4) are the user's; the deferred register (T8.8) needs Windows and Linux machines; the soak (T8.4) shows memory still creeping (BUG-003); T7.12 stays open from phase 7.

## Standard audit

| Id | Result | Evidence |
| --- | --- | --- |
| S1 | Pass | Every target builds with 0 errors and 0 warnings on macOS arm64 (Ninja Debug and Release) and in the mingw-w64 cross-build (`build/p8-mingw.log`, `openfakk2.exe` and `fakktests.exe` included; `SoundTests.cpp` had used `getrusage`, now `std::clock`). Linux not built |
| S2 | Pass | `clang --analyze` file by file over the phase's changed sources (`build/p8-analyze.log`): 0 findings in new code. `fc_commands.cpp:65` (moved-from string) is inside `std::sort`'s comparator, a libc++ false positive; `cl_ui.cpp`'s three dead stores are openmohaa's, reviewed in phase 6 |
| S3 | Pass, one flake | `build/sanitize` (ASan and UBSan): `fakkgametests` 20 of 20, `fakkcgametests` 3 of 3, `fakktests` without Sound, Renderer and Client 136 of 138 (2 skipped), SoundTests 19 of 20. The first run found a container overflow in `LoadSfx` after `snd_restart` (fixed, Findings); the remaining failure, `testSwitchingBackEndsKeepsMusicAndLeaksNothing` ("restart 9: the music plays"), passed twice on its own. Renderer and client suites were not run sanitized (fly-throughs and a window; as in phases 5 and 6) |
| S4 | Pass | `scripts/audit.sh`: no pointer-to-integer casts, no `long` in `engine/formats` |
| S5 | Pass | `scripts/fuzz.sh 600 soundstream`: 4,578,304 inputs in 600 s, no sanitizer report (`build/p8-fuzz-soundstream.log`). This closes phase 7's open S5. `fuzz.sh` now leaves the client's own sources out of the engine library it links |
| S6 | Pass | `scripts/audit.sh`: SPDX line on every new file; no retail data in the tree (the campaign order in `Campaign.h` is map names and entity origins read at run time) |
| S7 | Pass | `scripts/vendor-hash.sh --check`: vendored trees match. `scripts/list-forks.py --check`: current after regenerating (the forked interface files touched by the leak fixes) |
| S8 | Pass, after fixes | `scripts/audit.sh` 40 of 40 (`build/p8-audit.txt`). The first run failed on the play-testing commits after the phase 7 gate: `#ifdef __APPLE__` in `cl_main.cpp`, `cl_keys.cpp` and `cl_ui.cpp`, now `PLATFORM_HAS_METAL`, `PLATFORM_DEFAULT_RENDERER` and `PLATFORM_COMMAND_KEY_SAVES` in `q_platform.h`; and a stale fork list |
| S9 | Pass | Every chunk done has a test (T8 below); every fix made during the phase came from a test, the soak or the leak run (Findings) |
| S10 | Pass | Design doc ticked for what passed; BUG-003 parked in the bug tracker; deviations in `docs/DEVIATIONS.md` (Campaign) |

## Phase audit A8

| Id | Result | Evidence |
| --- | --- | --- |
| A8.1 | Pass | Every row of `docs/DEVIATIONS.md` read. Fixed: the `sv_seed` row (it now needs `developer`), the version label (0.8.0); added the Campaign (phase 8) section for the test-command gate |
| A8.2 | Pass | The 27 commands the port added for tests (`after`, `in_event`, `statehash`, `runframes`, `replay_*`, `importexercise` and the rest: `Cmd_IsTestHook` in `cmd.c`) answer "is a test command; it runs with developer 1" without `developer`; `sv_manualframes` and `sv_seed` do nothing without it (`testTestHooksNeedDeveloper`). Retail's own cheats stay as Ritual left them |
| A8.3 | Pass for the port's code | `leaks` on the Release game after three levels with `MallocStackLogging=lite` (`build/p8-leaks-transitions.txt`): 118 leaks, 7.9 KB, all in Apple's AudioToolbox and the client game's static initialisers. Before the fixes: 841 leaks, 39.8 KB (`UILabel` link strings, `USignal` connections and events, `UIGMBox`'s bold font, the inventory definitions). Not zero: the rest is outside this project's code |
| A8.4 | Pass | The bug tracker holds no crash: BUG-001 (doors silent under PHASE) open, BUG-002 fixed, BUG-003 (memory creep) open. No crash was found this phase; the two out-of-bounds reads found (`areaents`, `LoadSfx`) have tests (`testTestHooksNeedDeveloper` exercises the hook gate; T7.13 under ASan the sound one) |
| A8.5 | Pass | `engine/fakkcompat`: all 10 files (4,105 lines) read for unbounded copies, fixed buffers, casts and console-supplied indexes. Fixed: `areaents` indexed entities with an unchecked number from the console; a stale header comment in `fc_cgame.cpp` |

## Suite T8

| Id | Result | Test |
| --- | --- | --- |
| T8.1 | Pass | `CampaignTests/testEveryLevelReachesItsExit`: 38 of 38 exits load the next level after four path-node checkpoints, 19 of 19 pak4 maps run, in 23 s |
| T8.2 | Open | The manual playthrough on Normal is the user's |
| T8.3 | Pass | `testSavesRestorePositionHealthInventoryAndScript`: 60 of 60 save points (start and middle of each of the 30 maps) restore map, position within 1 unit, health, inventory and a level variable in a new process; quick save and the scripts' auto-save too |
| T8.4 | Fail, open | `scripts/soak.sh` (`FAKK2_RUN_SOAK=1`, `testTwoHourSoak`), 2 hours on the Release game, Metal and PHASE: no crash, exit 0, 120 levels loaded. Memory: median of minutes 31 to 60 1,200 MB, of the last 30 minutes 1,271 MB, growth 71 MB against a 50 MB bar. The growth slows (+51, +36, +29 MB a pass at the same quiet point), but is not shown to stop. Parked as BUG-003 |
| T8.5 | Pass | `RendererTests/testSpeedBudgetOnEveryCampaignMap` (`FAKK2_RUN_FLYTHROUGHS=1`, Release `fakkview`, 2560 by 1440, `viewflythrough 10 2`; `build/p8-speed.log`): all 30 pak0 maps (homes1_fullvis and zoo among them), Metal and Vulkan, hold the game's 120 fps cap (120.0 to 120.1 average); the worst frame is 10.0 ms on Metal and 14.4 ms on Vulkan (oracleway), against 33 ms. Because the cap holds everywhere, this shows the budget is met, not the headroom above it |
| T8.6 | Pass | `testEveryLanguageBootsToItsMenuAndDialogue`: for each of the six paks (enu, deu, fra, esp, ita, rus), `which` names that language's pak as the source of the menu buttons and of the voice lines the menu played |
| T8.7 | Open | The side-by-side review of 10 scenes (chunk 8.4) needs the original game and the user's sign-off |
| T8.8 | Open | The deferred register's rows that need other machines stay deferred to phase 9: T2.15's retail-data half and T7.10 (Windows and Linux, CI stopped by the user), and T5.13 |
| T8.9 | Pass, but for T7.12 | Plain CTest (`build/p8-ctest.log`): 11 of 12 pass in 34 minutes; `sound` fails only `testPhaseStreamsEveryTrackWithoutUnderrun`, phase 7's open T7.12. Sanitized: S3 above |

## Findings

- **Major, fixed** The main loop on macOS had no autorelease pool, so every Metal object the frame autoreleased (drawables, command buffers, descriptors) lived until exit: about 9 MB a minute (the soak). Each frame now runs inside `@autoreleasepool` (`Sys_FrameInPool`, `sys_osx.m`).
- **Major, fixed** `SV_GetConfigstring` returned a copy in memory nobody freed, about 1 MB a minute in play (the soak); it returns the server's own string.
- **Minor, fixed** The interface leaked on shutdown and map change: `UILabel` link strings, `USignal` connections and their events, `UIGMBox`'s bold font, the inventory definitions (A8.3).
- **Minor, fixed** After `snd_restart` the sound core kept loop requests that named sounds of the old list; ASan caught the read (`LoadSfx`, S3). Requests are cleared on shutdown and an unknown sound is skipped.
- **Minor, fixed** `areaents` took an entity number from the console unchecked (A8.5).
- **Minor, fixed** Test commands ran in any build; they now need `developer 1` (A8.2).
- **Fixed, tests** Play-testing commits after the phase 7 gate broke three tests: the game now defaults to its highest picture quality, so T5's comparisons pin phase 5's settings; model shadows are now off by default, so the import-table test turns them on to reach `CM_MarkFragments`; the console's longer start-up log scrolled the console test's lines away, so its schedule starts 5 s later and quiets the log.
- **Open** BUG-003, the soak's memory creep (T8.4).
- **Open** T8.2 and T8.7 (the user's), T8.8 (other machines), T7.12 (phase 7).

## Deviations

`docs/DEVIATIONS.md`, Campaign (phase 8). Ritual's code is unchanged.
