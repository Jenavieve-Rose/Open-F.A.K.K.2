# Phase 1 audit record

Standard audit S1 to S10, phase audit A1 and suite T1, run on 17 November 2026 on an Apple M4 Pro under macOS 27.2 with Xcode 27, against the phase diff `af3de80..phase-1-gate`.

## Standard audit

| Id | Result | Evidence |
| --- | --- | --- |
| S1 | Pass | Debug and Release builds of every target, `fakkengine` and `fakkded` included: 0 errors, 0 warnings. The engine builds under its own warning set (project warnings without `-Wconversion`'s narrowing families, plus `-Wformat=2`), warnings as errors |
| S2 | Pass | `scripts/run-tests.sh --analyze`: 0 findings. The first run reported 29 in the forked engine; see the findings below |
| S3 | Pass | `scripts/run-tests.sh --sanitize`: 82 of 82 unit tests pass under ASan and UBSan, including the 100,000-pair delta round trips and the headless boot, on the final commit. The UI test T0.8 passed under the sanitizers on `2ab8370`; on the final run its runner timed out enabling macOS automation mode (screen locked), and neither the app nor `tests/ui` changed after `2ab8370` |
| S4 | Pass | `scripts/audit.sh`: no pointer-to-integer casts; zone headers are 16-byte aligned (static assert) and sizes and totals are `size_t`; A1.2 below |
| S5 | Pass | `scripts/fuzz.sh 600`, 10 minutes per target, no sanitizer reports. Format readers: pk3 814,080 inputs, bsp 16,722,432, ftx 16,665,600, sav 16,667,904, spv 17,112,064, ssv 16,869,120. Engine (new `tests/fuzz/fuzz_engine.cpp`): msg 16,116,224 (5,765,147 refused with `ERR_DROP`), huff 16,644,096, text 16,374,784, zip 11,915,008. A 15-second smoke run of `msg` found two undefined shifts in `MSG_ReadBits`, fixed in `8becac0` before the full run |
| S6 | Pass | `scripts/audit.sh`: SPDX header on every new file; every forked file keeps its upstream GPL (or minizip zlib-style) notice; no retail data in the tree or in `git ls-files` |
| S7 | Pass | `scripts/vendor-hash.sh --check`: all three `vendor/` copies unchanged. `scripts/list-forks.py --check`: `docs/UPSTREAM.md` lists all 76 forked files (55 modified, 20 unchanged, 1 new) and the 22 imported then removed |
| S8 | Pass | No untracked TODO in new code, no inline assembly or Win32 constructs (the Windows platform layer was removed). 35 upstream TODO/FIXME lines remain as written in forked files, which the audit exempts and counts |
| S9 | Pass, with a minor | Every new function with logic has a test: the write guard, zone totals and trailer, hunk budget, pack census, language overlay, delta codec and Huffman bounds. Engine line coverage from the unit tests is 18% overall: `huffman.cpp` 89%, `unzip.c` 58%, `memory.c` 47%, `msg.cpp` 46%, `files.cpp` 35%, `cvar.c` 29%. Collision and server code (`cm_*`, `sv_*`) is 0 to 11%: it needs a loaded map and game module, from phases 3 and 4 |
| S10 | Pass | Design doc: chunks 1.1 to 1.8, T1 and A1 ticked; decision log extended; T1.7 stays in the deferred register |

## Phase audit A1

| Id | Result | Evidence |
| --- | --- | --- |
| A1.1 | Pass | `scripts/audit.sh` greps the forked engine for GameSpy, botlib, CD keys, cURL, Mumble, VoIP, Opus, QVM, Recast, the MOHAA protocol switches, target-game, master-server, updater and Win32 tokens: none. Removed along the way: `cl_cdkey`, `CDKEY_LEN`, `CL_CDKeyValidate`, the botlib `Sys_` prototypes, `SV_AuthorizeIpPacket`, `AS_GAMESPY`, `LEGACY_PROTOCOL`, the rankings `qint64` |
| A1.2 | Pass, one recorded exception | No `long`, `size_t`, `intptr_t` or pointer field in `entityState_t`, `usercmd_t`, `trajectory_t`, `cplane_t`, `gameState_t` or `qfiles.h`. Exception: `trace_t.ent`, embedded in `playerState_t`, is a pointer because Ritual's game API (v4) has it there. It is in memory only: the delta codec skips it (`EngineDeltaTests`) and no file format stores it |
| A1.3 | Pass | `-Wformat=2` is in the engine warning set; printf attributes added to the server's print functions |
| A1.4 | Pass | `FS_IsSafeWritePath` refuses empty and absolute paths, drive letters, `..` components, `::` and control characters. Every write, append, pipe, rename, remove and `FS_PrepFileWrite` checks it (audit script); `EngineFilesystemTests` proves traversal and absolute writes create nothing |
| A1.5 | Pass | `docs/UPSTREAM.md` names the openmohaa 0.83.0 snapshot and its tree hash, and lists every forked file with its status, generated and checked by `scripts/list-forks.py` |

## Suite T1

| Id | Result | Test |
| --- | --- | --- |
| T1.1 | Pass | 0 warnings; `nm` on `libfakkengine.a` and `fakkded` finds no GameSpy, botlib, VM, cURL, Mumble or VoIP symbols (`scripts/audit.sh`) |
| T1.2 | Pass | `EngineCoreTests`, 17 tests: cvars (set, read-only, latch), `COM_Parse`, `COM_ParseExt`, the command tokeniser, info strings, message bits in both modes, Huffman round trips and overflow, `Com_Filter`, segment distance |
| T1.3 | Pass | `EngineMemoryTests`, 7 tests: 16-byte alignment from every allocator, 2.25 GB on one tag, tag free, one-byte overrun detection, the 256 MB hunk budget |
| T1.4 | Pass | The engine counts 12,246 files in pak0, pak1, pak4 and pak5, equal to `fakkassets census` |
| T1.5 | Pass | pak5 > pak4 > pak1 > pak0 on real files; `deu/pak1.pk3` overlays pak1 only; write path > retail folder > pk3 on a mirror of the retail folder |
| T1.6 | Pass | 100,000 random `entityState_t` and 100,000 `playerState_t` pairs round-trip byte for byte |
| T1.7 | Deferred | To chunk 6.3, as planned (deferred register) |
| T1.8 | Pass | `fakkded +set dedicated 1 +exec default.cfg +quit` exits 0 in about 0.4 s with no error or warning lines |
| T1.9 | Pass | 40 pk3 and 10 loose files resolve through mixed-case and backslash paths, on the boot volume and on a case-sensitive APFS disk image |

## Findings

No blockers. Bugs found and fixed during the audit, all in code inherited from openmohaa or ioquake3:

- **Major, fixed** `SV_VerifyPaks_f` read `nClientChkSum[-1]` when a client sent a `cp` command with no checksums (analyzer).
- **Major, fixed** `MSG_ReadBits` shifted the Huffman tree's NYT symbol (256) into the sign bit on corrupt packets (fuzzer).
- **Major, fixed** `Com_Filter` copied pattern segments into a fixed buffer without a bound, and `?`, `[` and an unterminated set could read past the end of a string (analyzer).
- **Minor, fixed** `MSG_ReadBits` sign-extended with the wrong width, so signed fields whose width is not a multiple of 8 came back unsigned; the write-side overflow statistics overflowed on 31-bit fields (tests, UBSan).
- **Minor, fixed** `Huff_Compress` silently truncated data that expands; it is now bounded by the buffer and flags overflow.
- **Minor, fixed** `PointToSegmentDistanceSquared` used a shadowed, uninitialised vector; `FS_ListFilteredFiles` compared names against the whole `;`-separated extension list; `SV_SpawnServer` dropped bots with an uninitialised reason; `SV_PointContents` rotated box entities.
- **Minor, open** Engine coverage is low outside the phase 1 surfaces (S9); the collision and server tests arrive with maps in phases 3 and 4.

## Deviations

- The GameSpy and cURL removal commits (chunk 1.2) landed before the engine first built green, because the import did not compile until the FAKK2 structures were in (chunk 1.7). Every later removal was built green on its own.
- The Windows platform layer was removed, which the plan did not list: the port is macOS-only.
- The network protocol is FAKK2's (`PROTOCOL_VERSION 1`); the MOHAA protocol-15 paths went with it.
