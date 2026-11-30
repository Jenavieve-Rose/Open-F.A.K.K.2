# Phase 7 audit record

Standard audit S1 to S10, phase audit A7 and suite T7, run on 30 November 2026 on an Apple M4 Pro under macOS 27.2.1 with Xcode 27.2, against the phase diff `phase-6-gate..phase-7-gate`: the sound system in `engine/sound` (the core, the OpenAL Soft back end and the PHASE back end), the streaming decoder in `engine/formats`, the client's sound calls (`cl_main.cpp`, `cl_cgame.cpp`, `cl_snd.cpp`, the interface's sounds in `cl_ui.cpp`), the client game's sound and lip-sync imports (`fc_cgame.cpp`) and suite T7.

No CI was run for this gate (the user stopped GitHub Actions on 24 November 2026). Windows evidence is a local mingw-w64 cross-build; Linux was not built (no toolchain on this machine). The renderer's fly-through tests (T5.6, T5.7, T5.15, T5.16) were not re-run, by the user's instruction of 24 November 2026.

Suite T7 (`tests/unit/SoundTests.cpp`, CTest test `sound`) starts the engine's file system on the retail data and drives the sound core directly. OpenAL Soft's loopback device renders exactly the sound of each `S_Update`, as mono float at 22,050 Hz (the rate of the sounds the scenes use, so nothing is resampled): a scene is the same samples on every run. PHASE renders only to a device, so its tests run in real time on the default output at low volume. T6.11, T6.12 and T7.9 run the game itself (`tests/unit/ClientTests.cpp`, CTest test `client`).

OpenAL Soft is loaded at run time (Homebrew's 1.25.2 here); the build needs only its headers, vendored in `vendor/openal-soft`.

The gate was closed at the user's word ("finish up, skip the tests") after one full plain CTest run on the phase's code (`build/p7-ctest.log`): 10 of 11 tests pass, and the `sound` test fails in one of its 19 tests (T7.12, below). The last two source changes after that run (OpenAL Soft loaded through the platform layer's `sys_loadlib.h`, two comments reworded) were built on macOS and mingw-w64 but not tested again. The sanitized runs (S3), the fuzz run of the new decoder (S5) and the PHASE listening check (T7.12) were not done; they are open below.

## Standard audit

| Id | Result | Evidence |
| --- | --- | --- |
| S1 | Pass | Every target builds with 0 errors and 0 warnings on macOS arm64 (Ninja Debug, `FAKK2_BUILD_PHASE` on) and in the mingw-w64 cross-build (`fakksound`, `fakktests`, `openfakk2`). Linux not built |
| S2 | Pass | `clang --analyze` file by file from the Ninja compile database over `engine/sound/*`, `audiostream.cpp`, `cl_snd.cpp`, `fc_cgame.cpp` and `cl_ui.cpp` (`build/p7-analyze.log`): 0 findings in new code; `cl_ui.cpp`'s three dead stores are openmohaa's, reviewed in phase 6 |
| S3 | Open | Not run at this gate (the user's instruction): the sanitized XCTest run, `build/sanitize` and `build/sanitize-client` |
| S4 | Pass | `scripts/audit.sh`: no pointer-to-integer casts, no `long` in `engine/formats` (two comments reworded) |
| S5 | Open | A fuzz target for the streaming decoder, `soundstream`, was added to `tests/fuzz/fuzz_formats.cpp`; `scripts/fuzz.sh` was not run |
| S6 | Pass | `scripts/audit.sh`: SPDX line on every new file; no retail data in the tree. OpenAL Soft's headers are public domain, its library LGPL (`vendor/openal-soft/COPYING`) |
| S7 | Pass | `scripts/vendor-hash.sh --check`: 8 of 8 vendored trees match, `vendor/openal-soft` (OpenAL Soft 1.25.2's headers) added to `docs/UPSTREAM.md`. `scripts/list-forks.py --check`: current (`null_snddma.c` cut to `S_ClearSoundBuffer`; `sdl_snd.c` and `sdl_dma.h`, Quake III's DMA output, removed; `sys_openal.c` new) |
| S8 | Pass, after fixes | `scripts/audit.sh` 40 of 40: no untracked TODO, no assembly; the first run found `<windows.h>` and platform `#if`s in `snd_openal.cpp`, now in the platform layer (`sys_loadlib.h`, `engine/sys/sys_openal.c`); `SoundTests.cpp`'s macOS-only PHASE block is allowed as `RendererTests.cpp`'s Metal tests are |
| S9 | Pass | Every chunk has a test (T7 below, with checks added for chunks 7.5 and 7.8); every fix made during the phase came from a test (Findings) |
| S10 | Pass | Design doc ticked for what passed; T7.10 to the deferred register; deviations in `docs/DEVIATIONS.md` (Sound) |

## Phase audit A7

| Id | Result | Evidence |
| --- | --- | --- |
| A7.1 | Pass | The sound system takes no lock. OpenAL Soft is driven only from the game thread. PHASE's two callbacks (a sound event's start completion, a push stream buffer's completion) touch one `atomic_int` each and nothing else (`snd_phase.m`) |
| A7.2 | Pass, fuzzing open | `fakk::SoundStream` checks the RIFF chunks and the format (rate, channels, bits) on open, indexes MP3 frames from their headers, and ends a stream at a damaged frame or a format change; read from the start it gives exactly `DecodeSound`'s samples (T7.4, 235 tracks). Its fuzz target is in place; the run is S5 |
| A7.3 | Pass | No Miles or EAX file, header, library or call is built or linked: `nm openfakk2` shows no `AIL_`, `EAXSet`, `EAXGet` or `mss32`, and `otool -L` lists no OpenAL or Miles library (OpenAL Soft is loaded at run time). The tree holds only openmohaa's 24-line Miles placeholders (`vendor/openmohaa/code/client/snd_miles_new.*`, not built) and OpenAL Soft's own EAX-emulation declarations in openmohaa's unused copy of its headers; EFX's "EAX reverb" is OpenAL's standard effect |
| A7.4 | Pass | The app bundle carries `Resources/Licenses/OpenAL-Soft-COPYING.txt` (LGPL) and `minimp3-LICENSE.txt` (CC0; minimp3 replaced libmad in chunk 2.8) (`cmake/MacApp.cmake`) |
| A7.5 | Pass | PHASE, AVFAudio and Objective-C appear only in `engine/sound/snd_phase.m`, built only on macOS with `FAKK2_BUILD_PHASE` |
| A7.6 | Pass | The core decides everything (channels, voices, gains, music) and hands each back end the same voice table (`snd_backend.h`); outside `snd_backend_t` the only back-end branch is `ChooseBackend` picking one. T7.11 compared PHASE's own objects with the core's table every frame |

## Suite T7

| Id | Result | Test |
| --- | --- | --- |
| T7.1 | Pass | `testOpensTheLoopbackDeviceWithoutHardware`, `testOpensTheDefaultOutput` |
| T7.2 | Pass | `testScriptedSceneMatchesTheReferenceMix`: a 10-second scene (override, CHAN_AUTO, stop, a loop, an entity walking away, a volume change, the game's pause with an interface sound through it) against a reference mixer that writes the channel model and curve out plainly: RMS error 0.73%. OpenAL Soft's mono-to-mono gain measures 1.0000 |
| T7.3 | Pass | `testAttenuationFollowsTheDocumentedCurve`: 5 minimum distances by 7 distances, all within 1% of min(1, minDist/d) |
| T7.4 | Pass | `testEveryMusicTrackStreamsEndToEnd`: 235 tracks (9 more are named by soundtracks but absent from the paks), streamed samples identical to the whole decode, played to their end, no underrun |
| T7.5 | Pass | `testMoodChangesFollowEverySoundtrack`: 297 mood changes over all 50 `.mus` files; `testInterruptCutsAndRestartRewinds` |
| T7.6 | Pass | `testLipDataMatchesEveryLipFile`: 1,137 of 1,137 |
| T7.7 | Pass | `testSixtyFourSoundsKeepTheLoopsAlive`, `testTenMapChangesLeakNoSource` |
| T7.8 | Pass | T6.11 `testMouthsFollowDialogueAmplitude`: six lines on fakkhouse, correlation 0.81 to 0.98, the mouth one or two lip samples (50 to 100 ms) ahead of the sound. T6.12 `testMenuNavigationPlaysItsSounds`: hover voice lines and the click |
| T7.9 | Pass | `testOutputDeviceChangeMidGame`: from the default (AirPlay) to another device and back, music and level sounds playing on; `testPhaseOutputChangeKeepsPlaying` |
| T7.10 | Deferred | Windows and Linux CI is stopped by the user; deferred register, re-run by phase 9. The mingw-w64 cross-build links |
| T7.11 | Pass | `testPhaseHoldsTheMixerStateEveryFrame`: 688 voice states over 500 frames, position, gain and play state as the core set them |
| T7.12 | Fail, open | Under PHASE: T7.7 passes (`testPhaseKeepsTheLoopsAlive`) and T7.9 passes, but the streaming test counts one or two underruns per track (`testPhaseStreamsEveryTrackWithoutUnderrun`). Whether the music really drops out or the count is wrong (`snd_phase.m` counts a stream with nothing queued; PHASE may report buffers rendered before they are heard) is not known. The listening check of five scenes was not done |
| T7.13 | Pass | `testSwitchingBackEndsKeepsMusicAndLeaksNothing`: ten `snd_restart`s between OpenAL Soft and PHASE |
| 7.5 | Pass | `testReverbAndUnderwaterChangeTheSound`: a cave rings on after a shot; under water the high-frequency share falls from 0.30 to 0.025 |
| 7.8 | Pass | `testSpatialAudioSwitches`: `s_hrtf` and `s_speaker_type 1` turn OpenAL Soft's HRTF on and off; PHASE binaural or channel based. Head tracking needs AirPods to check |

## Findings

- **Major, fixed** The core asked the back end whether a voice had finished before the back end had seen it, so every one-shot was freed at once (T7.1).
- **Major, fixed** A stopped OpenAL source counts every queued buffer as played, so the music's refill loop never filled and hung the game (T7.4's first run); sources are rewound, and the refill is bounded.
- **Major, fixed** Other creatures' footsteps (`CHAN_LOCAL`) were played at the listener at full volume; only the listener's entity and local sounds are unpositioned (play-test of homes1).
- **Minor, fixed** OpenAL Soft's HRTF request was sent only when an extension check, made with no device open, passed; it never was (the chunk 7.8 check).
- **Open** T7.12's PHASE stream underruns (above).
- **Open** S3 sanitizers, S5 fuzzing, the T7.12 listening check.

## Deviations

`docs/DEVIATIONS.md`, Sound (phase 7). Ritual's code is unchanged.
