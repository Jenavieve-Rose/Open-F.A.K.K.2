# Phase 2 audit record

Standard audit S1 to S10, phase audit A2 and suite T2, run on 23 November 2026 on an Apple M4 Pro under macOS 27.2.1 with Xcode 27.2, against the phase diff `phase-1-gate..phase-2-gate`. Windows and Linux evidence comes from CI run 45152140454 (`.github/workflows/ci.yml`) on the gate commit: Windows x86_64 and arm64 (MSVC 14.52, Visual Studio 18), Linux x86_64 and arm64 (Ubuntu 24.04, clang), plus the macOS job.

## Standard audit

| Id | Result | Evidence |
| --- | --- | --- |
| S1 | Pass | Debug and Release of every target build with 0 errors and 0 warnings on macOS arm64 (Xcode and Ninja), Windows x86_64 and arm64 (MSVC) and Linux x86_64 and arm64 (clang); a mingw-w64 cross-build is clean too. One warning policy for all three compilers lives in `cmake/Warnings.cmake`. The only build-log noise is wayland-scanner's DTD validation notes on SDL's vendored protocol XML, which are not compiler diagnostics |
| S2 | Pass | `scripts/run-tests.sh --analyze`: 0 findings in project or forked code. The analyzer reports 3 in vendored zlib 1.3.2, all reviewed as false positives: `gzfread` and `gzfwrite` divide by `size` only when `len` is nonzero, which needs a nonzero `size` (`gzread.c:464`, `gzwrite.c:303`), and a dead store to `ret` in `gz_vacate`'s caller is upstream style (`gzwrite.c:480`). Vendored code is not changed (S7) |
| S3 | Pass | `scripts/run-tests.sh --sanitize`: all 117 XCTest unit tests pass under ASan and UBSan (115 pass, 2 skip as deferred), including every retail-data test, on the final tree. Plain run on the final tree: 117 (115 + 2 skipped); CTest 3 of 3 (unit, fakkded boot, SDL 3 smoke). The UI test T0.8 passed in the CMake-built project on 22 November (117 tests with the then 116 unit tests); on the final run its runner timed out enabling macOS automation mode (screen locked), and neither the app nor `tests/ui` changed in between |
| S4 | Pass | `scripts/audit.sh`: no pointer-to-integer casts, no `long` in `engine/formats`; every size read from a file is a fixed-width type widened to `size_t` after its limit check (A2.2) |
| S5 | Pass | `scripts/fuzz.sh 600`, 10 minutes per target under ASan and UBSan, no sanitizer report. pk3 214,016 inputs, sav 386,048, spv 392,192, ssv 389,376, bsp 384,512, ftx 391,936, tga 397,312, tan 386,560, skb 262,144, ska 390,400, cik 384,768, tiki 355,840, shader 364,288, sound 272,896, audiotext 382,464, urc 372,992, font 199,936; engine msg 367,360 (131,255 refused with `ERR_DROP`), huff 388,608, text 324,096, zip 367,872. The custom driver runs instead of libFuzzer (deviations) |
| S6 | Pass | `scripts/audit.sh`: SPDX line on every new file, upstream notice kept on every forked file, no retail data in the tree or in `git ls-files`; the fuzz seeds are synthetic (A2.5) |
| S7 | Pass | `scripts/vendor-hash.sh --check`: ritual, openmohaa, quake3e, minimp3, sdl3 and zlib match their recorded tree hashes. The openmohaa hash changed once, deliberately, when its SDL2 sources, prebuilt libraries and `FindSDL2.cmake` were removed (A2.8). `scripts/list-forks.py --check`: `docs/UPSTREAM.md` lists all 82 forked files (55 modified, 22 unchanged, 5 new) |
| S8 | Pass | No untracked TODO in new code and no inline assembly. Win32 constructs and platform `#if` blocks appear only in the platform layer and the reviewed donor files (A2.6). 36 upstream TODO/FIXME lines remain as written in forked files |
| S9 | Pass, with a minor | Every new function with logic has a test. Line coverage from the `fakktests` run (115 tests, before the A2.2 test was added): `shader.cpp` 91%, `script.cpp` 89%, `audio.cpp` 89%, `ui.cpp` 87%, `bsp.cpp` 87%, `save.cpp` 87%, `image.cpp` 86%, `tiki.cpp` 86%, `skeletal.cpp` 84%, `pak.cpp` 79%, `tan.cpp` 74%; `ftx.cpp` and `gamedata.cpp` 100%. Engine: `cm_patch.c` 85%, `cm_load.c` 59%, `files.cpp` 43%, `cm_trace.c` 28%; 42% overall. The uncovered lines are mostly error returns for malformed files, which the fuzzer reaches instead |
| S10 | Pass | Design doc: chunks 2.1 to 2.13, T2 (except the deferred T2.12, T2.13 and T2.15) and A2 ticked; decision log extended; T2.12 and T2.13 stay in the deferred register and T2.15 joins it |

## Phase audit A2

| Id | Result | Evidence |
| --- | --- | --- |
| A2.1 | Pass | `scripts/audit.sh`: no `reinterpret_cast` of file bytes to a structure and no `memcpy` from file bytes into one in `engine/formats/src`; only `char` views appear. Every loader reads through `fakk::ByteReader`, which latches on underrun |
| A2.2 | Pass, after one fix | Review of every allocation in `engine/formats/src` (`resize`, `reserve`, vector construction): each count is checked against a named `kMax…` limit (declared in the format headers under `engine/formats/include/fakk`) and against the bytes left before it is used. One gap found and fixed: the pk3 reader allocated an entry's 32-bit uncompressed size unchecked, so a crafted archive could ask for 4 GiB. It now refuses entries over `kPakMaxEntryBytes` (256 MiB; the largest retail file is 12.6 MB), proven by `PakTests/testEntryOverTheSizeLimitIsRefused` |
| A2.3 | Pass | `fakkformats` is a static library that needs only zlib (minimp3 is compiled into it). `scripts/audit.sh` runs `nm -u` on `libfakkformats.a` and finds no `Com_`, `Cvar_`, `Cmd_`, `FS_`, `Z_`, `Sys_`, `CM_`, `SV_` or `Hunk_` symbol; `fakkassets` links it without `fakkengine` |
| A2.4 | Pass | `docs/formats/`: a README and 14 pages (pk3, bsp, images, tan, skeletal, tiki, shader, sound, soundtrack, lipsync, sound-lists, urc, ritualfont, save), each with a **Source:** line naming the Ritual header, tool source or `fakk2.exe` table it came from |
| A2.5 | Pass | No binary file under `tests/`; every fuzz seed is built in `tests/fuzz/fuzz_formats.cpp` from the format's layout, and each target checks its seeds load before it runs |
| A2.6 | Pass, with a reviewed allowlist | Platform `#if` blocks appear in `engine/sys`, `engine/sdl` and these donor files only: `q_platform.h`, `q_shared.h`, `q_shared.c`, `qcommon.h`, `common.c`, `files.cpp`, `net_ip.c` and `ioapi.h` (the platform header, the socket back end and C runtime differences, restored with the Windows layer), plus three test helpers (`TestSupport.cpp`, `EngineFilesystemTests.cpp`, `fakktest.h`). The renderer and audio back ends arrive in phases 4 and 5 |
| A2.7 | Pass | `docs/UPSTREAM.md` pins ritual, openmohaa, quake3e, minimp3 (commit `ea99364`, 2026-07-27), SDL 3.4.20 (commit `f00dc91`, 2026-11-03) and zlib 1.3.2 (commit `da607da`, 2026-02-17) by version, commit and tree hash; `scripts/vendor-hash.sh` hashes all six |
| A2.8 | Pass | `scripts/audit.sh`: no file named `*sdl2*` outside `build/`, no `SDL.h` include and no SDL2-only API (`SDL_Keysym`, `SDL_WINDOWEVENT`, `SDL_GameController`, `SDL_RWops`, `SDL_CreateRGBSurface`, the `SDL_version` struct) in our sources; `fakksdlsmoke` links no SDL2 library and contains SDL 3. openmohaa's SDL2 sources, its prebuilt `thirdparty/libs` binaries and `FindSDL2.cmake` were removed from the vendor copy |

## Suite T2

| Id | Result | Test |
| --- | --- | --- |
| T2.1 | Pass | `BspReaderTests`: all 49 retail and 32 example maps load, every cross-lump index in range; corrupt indexes are refused |
| T2.2 | Pass | `CollisionTests`: hand-derived letterbox traces match the map source; 1,000 seeded `CM_BoxTrace` results per example map match a brute-force brush tracer and the reviewed digests in `tests/golden/collision-traces.txt`; all 49 retail maps load into the clip model |
| T2.3 | Pass | `ImageTests`: 3,303 FTX and 22 TGA decode; dimensions and alpha flag match their headers |
| T2.4 | Pass, one recorded file | `ModelTests`: 575 of 576 TAN load within TIKI limits and every decoded vertex sits inside its frame's stored bounds. `body_unhide.tan` is zero-filled in the retail data and is listed as known-corrupt; no TIKI uses it |
| T2.5 | Pass, one recorded file | `ModelTests`: 37 SKB and 1,276 of 1,278 SKA load with quaternions normalised within 0.001; all 13,253 TIKI-paired animations match their mesh's bone count. The two `marktest.ska` files are corrupt and unused |
| T2.6 | Pass | `ModelTests/testPoseMatchesTheReferenceTagValues`: 5 models × 3 animations match `tests/golden/skeletal-tags.txt` within 0.01 units; the values come from an independent Python evaluator (`scripts/skeletal-reference.py`) and were hand-checked |
| T2.7 | Pass | `TikiTests`: 853 .tik parse with zero unknown keywords and 786 .cik load; references to files the data lacks are reviewed in `tests/golden/tiki-report.txt` |
| T2.8 | Pass | `ShaderTests`: 63 scripts parse with zero unknown keywords; every map shader resolves or is reviewed in `tests/golden/shader-report.txt` |
| T2.9 | Pass | `AudioTests`: 1,691 WAV and 1,396 MP3 decode; 50 .mus, 1,137 .lip and 34 .snd parse; Ritual's data faults are reviewed in `tests/golden/audio-report.txt` |
| T2.10 | Pass | `UiTests`: 53 URC files and 17 fonts load; reviewed in `tests/golden/ui-report.txt` |
| T2.11 | Pass, with a deviation | S5: every binary loader, 10 minutes under ASan and UBSan, zero crashes, with the custom driver instead of libFuzzer |
| T2.12 | Deferred | To chunk 3.2. `TikiTests/testEveryFrameCommandNamesARegisteredEvent` gathers the 239 server and 97 client command names now and skips until the event tables exist |
| T2.13 | Deferred | To chunk 3.2. `BspReaderTests/testEveryMapClassnameIsInTheSpawnTable` gathers 365 classnames and skips until the spawn table exists |
| T2.14 | Pass | Debug and Release with warnings as errors and 0 warnings on macOS arm64, Windows x86_64 and arm64, and Linux x86_64 and arm64 (S1) |
| T2.15 | Deferred (retail half) | Every data-free T0 to T2 test passes on Windows x86_64 and arm64 and Linux x86_64 and arm64, Debug and Release, with the fakkded boot test. The runners have no game data and it cannot be uploaded, so the retail-data tests skip there. That half is in the deferred register until a Windows or Linux machine with the data runs `fakktests` with `FAKK2_DATA_DIR` set, at the latest at the phase 9 gate |
| T2.16 | Pass | `fakksdlsmoke` opens a window, reports its pixel size and scale and reads a scripted key press, mouse click and wheel step through the ported input code, on macOS (cocoa, 640×480), Windows x86_64 and arm64 and Linux x86_64 and arm64 (X11 under xvfb), Debug and Release; it has no skip path, so a pass means every check ran. `fakkded` boots to its console on synthetic data on all five |

## Findings

No blockers. Bugs found and fixed during the phase:

- **Major, fixed** The pk3 reader allocated an entry's uncompressed size from the file without a limit (A2.2 review).
- **Major, fixed** `cm_load.c`'s shared loaders lacked range checks on brush sides, leaf brushes and leaf surfaces; the FAKK2 path adds them (chunk 2.2).
- **Major, fixed** `con_win32.c` (ioquake3) drew the console input line from an unchecked `GetConsoleScreenBufferInfo`. With output on a pipe the call fails, and in MSVC Debug builds the uninitialised width sent the copy out of bounds: `fakkded`, the unit runner and the smoke test crashed on their first print (CI).
- **Minor, fixed** `B_Free` returned a `void` value (MSVC); `memory.c` aligned its zone header with a GCC attribute MSVC rejects (now C11 `_Alignas`); the format loaders listed folders with POSIX `dirent.h` (now `std::filesystem`); two Linux-only lines of `sys_unix.c` narrowed silently (CI).
- **Minor, fixed** Restoring the Windows branches of `files.cpp` reverted phase 1's `FS_ListFilteredFiles` extension fix and dropped an `#endif` in `check_filecase`; both repaired before the commit.
- **Minor, deferred** T2.15's retail-data half has not run on Windows or Linux (no data on the CI runners); deferred register.
- **Minor, fixed** CI process: a multi-line PowerShell step reported only its last command, which hid the Debug crash above behind a passing Release run; the Windows job now runs under `bash -e`. SDL's own `.gitignore` had kept seven `.hlsl` sources out of the commit, so CI's vendor hash differed; they are tracked now.
- **Minor, open** Engine coverage outside the phase 2 surfaces stays low (S9); traces and the filesystem gain tests with the game module in phase 3.

Ritual data faults found by the loaders (wrong `fact` lengths, lip-sync files with no sound, missing files, three corrupt and unused files) are data, not bugs; the golden reports under `tests/golden` record each one, and the loaders handle them as the retail engine did.

## Deviations

- **Build system.** XcodeGen (`project.yml`) gave way to CMake for every platform (chunk 2.11). On macOS the Xcode generator produces `build/macos/OpenFAKK2.xcodeproj` with the app, unit-test and UI-test bundles (`cmake/MacApp.cmake`); `scripts/gen-xcodeproj.sh` now just configures it.
- **Tests in C++.** The unit tests moved from Objective-C XCTest to portable C++ (`tests/unit/fakktest.h`) so they run on Windows and Linux. `XCTestAdapter.mm` keeps them visible to Xcode under their old suite and test names.
- **Fuzzing.** Apple clang ships no libFuzzer runtime, so T2.11 used the project's sanitized random-mutation driver (decision log, phase 1) rather than libFuzzer.
- **SDL files.** `sdl_glimp.c` and `sdl_gamma.c` were OpenGL-only and were deleted rather than ported; `sdl_window.c` makes a context-free window for Vulkan and Metal. The ported input and sound files reach the client through two seam headers (`sdl_client.h`, `sdl_dma.h`) until `engine/client` lands in phase 6.
- **Windows.** Phase 1 removed the Windows layer; chunk 2.13 restored `sys_win32.c`, `con_win32.c` and `sys_win32_new.c` and the `_WIN32` branches in qcommon from the donor. Windows builds with MSVC (`cl`) and Linux with clang, both through Ninja Multi-Config presets; MinGW is a local check only.
- **Gate order.** The Windows and Linux CI jobs first run when the phase branch is pushed, so chunk 2.13 and T2.14 to T2.16 were ticked from that run (the fifth on the branch; the first four found the bugs above) rather than before the tag.
- **T2.15.** Its retail-data half is deferred rather than passed, as above.
