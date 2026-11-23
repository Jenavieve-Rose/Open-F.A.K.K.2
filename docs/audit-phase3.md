# Phase 3 audit record

Standard audit S1 to S10, phase audit A3 and suite T3, run on 23 November 2026 on an Apple M4 Pro under macOS 27.2.1 with Xcode 27.2, against the phase diff `phase-2-gate..phase-3-gate` (Ritual's game code imported into `game/`, ported to 64-bit, and the T3 test programs). Windows and Linux evidence comes from CI (`.github/workflows/ci.yml`) on the phase branch: Windows x86_64 and arm64 (MSVC), Linux x86_64 and arm64 (clang), plus the macOS job; the run number is in the design doc's gate line.

The game code runs against a mock engine (`tests/game/MockEngine.*`): printing, errors, memory, cvars, commands, files (retail data through `engine/formats`, writes in memory), configstrings, CRCs, TIKI commands and names (from the parsed .tik files), and traces that hit nothing; every other import is a generated recording stub (`scripts/gen-mock-imports.py`). Two programs link the game code directly: `fakkgametests` (fgame) and `fakkcgametests` (cgame).

## Standard audit

| Id | Result | Evidence |
| --- | --- | --- |
| S1 | Pass | Debug and Release of every target, including `fgame`, `cgame` and the T3 programs, build with 0 errors and 0 warnings on macOS arm64 (Xcode and Ninja), Windows x86_64 and arm64 (MSVC) and Linux x86_64 and arm64 (clang); a mingw-w64 cross-build (GCC) is clean too. The game code keeps the phase 3 warning set (`fakk2_game_warnings`): style warnings in Ritual's code are off, portability and undefined-behaviour warnings stay errors. GCC at -O2 found Ritual's float/int type punning, so the game code builds with `-fno-strict-aliasing`, as MSVC always treated it |
| S2 | Pass, reviewed | `scripts/run-tests.sh --analyze` (app scheme): unchanged from phase 2. `xcodebuild analyze` on the `fgame` and `cgame` schemes: 124 findings, all in Ritual's code. 65 are dead stores, kept as written. Two were real and are fixed: a script `%` by zero (crashed retail) and a script `/` whose quotient overflows `int` (`ScriptVariable::Var_Mod`, `Var_Div`; DEVIATIONS.md). One reads an uninitialised `orientation` in `ClientGameCommandManager::UpdateSpawnThing`, which nothing calls. The rest are false positives of three kinds: null dereferences after `gi.Error`, `cgi.Error` and `FileError`, which never return but are not declared so; values the analyzer thinks uninitialised that `Archiver` fills when loading; and `str`'s reference counting and `SafePtr`'s intrusive lists, which it cannot follow |
| S3 | Pass | `scripts/run-tests.sh --sanitize`: all 115 XCTest unit tests pass under ASan and UBSan, and the sanitized `fakkgametests` (now part of `--sanitize`) passes all its tests, including every retail-data test. Chunk 3.8 fixed what the sanitizers found (Findings). Plain run: 115 XCTest unit tests; CTest 8 of 8 (unit, fakkded boot, SDL 3 smoke, game, cgame, Pmove determinism, two export checks) |
| S4 | Pass | `scripts/audit.sh`: no pointer-to-integer casts. Every raw-archived type has a `static_assert` on its 32-bit size (chunk 3.5); `gclient_t`, the one whose layout differed, is archived field by field (chunk 3.6). No pointer value reaches a save (A3.3) |
| S5 | Pass | The phase changed no file-format or engine parser. Its new parsing surface is the game's own Script tokeniser and StateMap reader: `GameParserFuzz` runs seeded mutations of all 141 retail scripts and 61 state machines through them. With 500 mutations a file under ASan and UBSan (101,000 parses), no crash and no sanitizer report; malformed files end in a game error. The default run (20 a file) is in every `fakkgametests` run. The phase 2 format targets are unchanged |
| S6 | Pass | `scripts/audit.sh`: SPDX line on every new file; Ritual's files keep their original headers and `game/LICENSE-ritual.md`; no retail data in the tree or in `git ls-files`. Tests read retail data from the user's folder only |
| S7 | Pass | `scripts/vendor-hash.sh --check`: all six vendored trees match their recorded hashes; `vendor/ritual` is untouched. `scripts/port/run.sh --check`: the port scripts reproduce the tag `port-scripted` from `vendor/ritual` (A3.2). `scripts/list-forks.py --check` passes |
| S8 | Pass | No untracked TODO in new code and no inline assembly (Ritual's x87 blocks were replaced in chunk 3.4). Platform code in `game/` is the one portable block in `q_shared.h` and `port_compat.h` |
| S9 | Pass, with a minor | Every new function with logic has a test. Line coverage of the game code from one `fakkgametests` run is recorded below the tables. The mock engine has no collision, so movement, combat and AI code run only as far as an empty world takes them; phase 4 runs them against the real engine |
| S10 | Pass | Design doc: chunks 3.1 to 3.8, T3 (T3.10 deferred to chunk 4.3; T3.12's byte-for-byte half deferred to T4.11) and A3 ticked; T2.12 and T2.13 set to Passed; deferred register updated |

## Phase audit A3

| Id | Result | Evidence |
| --- | --- | --- |
| A3.1 | Pass | `diff -ru` of `vendor/ritual` (laid out by `scripts/port/00-import.sh`) against `game/`: 115 files, 2,256 lines added, 2,515 removed. Reviewed file by file in commit order (chunks 3.2 to 3.8). Every hunk that changes a numeric literal was listed mechanically (53) and checked: format attributes, `static_assert` sizes, removed assembly and `#pragma warning` lines, and the changes in DEVIATIONS.md. Three other hunks drop dead code with the same output (an unused `printf` argument twice; a branch on an array's address, always true). No gameplay constant or logic changed outside DEVIATIONS.md. Two additions are test seams with no effect on play: `Player`'s friend `PlayerTestAccess` (T3.5) and `g_portLoadHooks`, which the archiver tests clear (T3.6, T3.12) |
| A3.2 | Pass | `scripts/port/00-import.sh` to `06-explicit-specialisation.py` reproduce the scripted rewrites (chunk 3.2) from the pristine copy: `scripts/port/run.sh --check` matches the tag `port-scripted`. Later fixes are commits, each with its chunk in the message |
| A3.3 | Pass, after two fixes | Every `ArchiveRaw` site reviewed: the types hold no pointers (static size checks). The one pointer in a raw block, `ps.groundTrace.ent`, is written as the 4 bytes read from the save, never from memory (chunk 3.6). Two leaks of memory contents fixed: `GameScriptMarker` wrote its whole token buffer, whose tail held stack contents (often pointer values), and `Entity::groundplane` and `orientation` were written before being set. Entity numbers go to the engine as `ent - g_entities` (an index), never as an address |
| A3.4 | Pass | The x87 assembly removed in chunk 3.4 was `Q_rsqrt` and `BoxOnPlaneSide`; neither converts floats to integers. `GameMath` tests both: `Q_rsqrt` within its method's 0.18% and pinned bit for bit against an independent single-precision computation; `BoxOnPlaneSide` against a corner-by-corner check over 360 plane and box pairs. The conversions the port spelled out to keep x86's results (`AngleMod`, `Var_Div`: NaN and out of range become INT_MIN) are tested too, and Pmove's results are identical at -O0 and -O2 (T3.9) |
| A3.5 | Pass | `docs/DEVIATIONS.md` lists every behaviour change: printed text, saves, arithmetic, build and memory, each with retail behaviour, port behaviour and reason |

## Suite T3

| Id | Result | Test |
| --- | --- | --- |
| T3.1 | Pass | S1, and CTest `fgame-exports` and `cgame-exports` on every system: `nm` (macOS, Linux) or `link /dump /exports` (MSVC) lists exactly `GetGameAPI` and `GetCGameAPI`. On Linux a linker version script hides libstdc++'s inline functions |
| T3.2 | Pass | `GameClassSystem`: all 202 `CLASS_DECLARATION`s in the compiled sources register once, every superclass chain reaches `Class`, and the response lookup of 20 classes from across the module resolves each event to the nearest class's response |
| T3.3 | Pass | `GameContainers`: `str`, `Container`, `Vector`, `SafePtr` (cleared when its object is deleted) and `Listener` events (immediate, posted in time and post order, cancelled, dropped with their listener) |
| T3.4 | Pass, with a reviewed list | `GameScriptCorpus`: the 146 .scr entries in the paks are 141 files; the 136 thread scripts tokenise and every command resolves by `ScriptThread::ProcessCommand`'s rules. 84 commands in retail scripts name events no build registered (dead AI scripts, typos); they are listed in `tests/golden/script-unresolved.txt`, and the test fails if that list changes either way. The others are menu, inventory and emitter files read by other parsers |
| T3.5 | Pass, with a reviewed list | `GameStateMachines`: 56 of the 61 .st files load with the condition table of the class that runs them. The five that do not are machines the game never loads, whose conditions and movetypes are not in Ritual's source; `tests/golden/statemap-unloadable.txt` records each with its error |
| T3.6 | Pass | `GameArchiver`: each retail map's level, written after it boots and read back into the same map, writes the same bytes every time after that (second and third writes identical), covering 90 archivable classes. Two game behaviours are allowed for: the first read can rewrite `playerammo_*` level variables, and toggle sounds flip one field on every load until the next frame |
| T3.7 | Pass | `GameMockBoot`: all 38 .pth files load with their map (version, node count and checksum match), and every node's connections name nodes that exist |
| T3.8 | Pass | `GameMockBoot`: G_InitGame, then G_SpawnEntities and 20 frames, on all 49 retail maps and the 32 example maps, with no game error, plain and under ASan and UBSan |
| T3.9 | Pass | CTest `pmove-determinism`: six scripted command streams (walking, running and turning, jumps, a wall, crouching, swimming) through Pmove in a box world give identical final states from a -O0 and a -O2 build. On MSVC, whose Debug run-time checks cannot be combined with /O2, both copies use the configuration's flags, so the comparison is within each configuration |
| T3.10 | Deferred | To chunk 4.3 (needs the engine's collision world), as planned |
| T3.11 | Pass | T2.12: all 239 server-side TIKI commands are fgame events (`GameDataCrossChecks`); of the 97 client-side ones, 90 are cgame events and 7 are named by retail TIKI files but registered by no build, listed in the test (`fakkcgametests`). T2.13: every entity in every retail map resolves through `SpawnArgs::getClassDef` to a registered class or a TIKI-defined one, except one broken entity in `mp_cemetery` (no model, parked at 99999), recorded in the test |
| T3.12 | Pass (structural); byte half deferred | `GameSaveOracle`: all 9 retail slots load through `G_ReadLevel` with no error and write back with the same objects in the same order: class, entity number, spawnflags and frame size for every entity and global, except `ScriptMaster` and held weapons, which the post-load hooks change; the game variables in the .spv come back byte for byte. Whole-file byte identity needs what the mock lacks: the configstrings the engine restores from the .ssv, the engine's alias table, and a server frame between load and save. It is deferred to T4.11 |

Coverage (S9), lines, from one `fakkgametests` run over fgame and the shared code: 32.6% overall. The parts the T3 suites target are well covered: `game.cpp` and `gamecvars.cpp` 100%, `characterstate.cpp` 90%, `level.cpp` 84%, `worldspawn.cpp` 78%, `gamescript.cpp` 77%, `g_spawn.cpp` 73%, `archive.cpp` 71%, `script.cpp` 64%, `navigate.cpp` 63%, `scriptmaster.cpp` 59%, `entity.cpp` 54%, `listener.cpp` 51%. Gameplay code that needs a world, a player and timing is low: `actor.cpp` 20%, `player.cpp` 24%, `behavior.cpp` 6%, `weapon.cpp` 9%. `bg_pmove.c` shows 0% here because Pmove is tested by `fakkpmovereplay`, a separate program (T3.9).

## Findings

No blockers. Bugs found and fixed during the phase:

- **Major, fixed** `Entity::setModel` read the model name after freeing it when given the entity's own name, which every save load does (ASan, T3.12).
- **Major, fixed** `G_Error` threw the address of a local buffer; every `catch` read a dead stack frame (T3.4).
- **Major, fixed** The Release-only `Class::operator new` (never compiled for 64-bit before) kept a 4-byte header, so every game object was misaligned on 64-bit systems.
- **Major, fixed** Saves held stack contents, often pointer values, in each script position's token buffer, and uninitialised entity fields (A3.3, T3.6).
- **Major, fixed** The Script tokeniser read one byte past its buffer at the end of a file (ASan).
- **Minor, fixed** `Emitter`'s response table had no terminator; actor flags 32 to 63 shifted by 32 or more; an empty surface name read before its string; script `%` by zero crashed; `AngleMod` and `Var_Div` converted NaN and out-of-range floats to `int`, which C leaves undefined (UBSan, analyzer).
- **Minor, fixed** Ritual's Debug-only asserts fire on retail maps; the game code now builds with `NDEBUG` as retail did (`FAKK2_GAME_ASSERTS` brings them back).
- **Minor, fixed** CI and other compilers: MSVC lacked `max_align_t` in the global namespace and warned about an unused local; Linux exported libstdc++ inline functions from the modules; Xcode did not link modules with no sources of their own; GCC -O2 broke Ritual's type punning.
- **Minor, open** The mock engine has no collision, sound timing or animation timing, so movement, AI and animation code are exercised only lightly (S9); phase 4 runs the game code under the real engine.

Ritual data faults found by the T3 tests (84 unresolved script commands, 5 unloadable state machines, 7 unregistered client commands, one broken map entity) are data, not bugs; each is reviewed and recorded, and the game handles them as the retail game did.

## Deviations

- **T3.12.** Passed in its structural form; byte-for-byte identity of whole save files is deferred to T4.11, as above.
- **T3.9 on MSVC.** The -O0 and -O2 comparison runs on clang and GCC; MSVC compares within each configuration.
- **Test seams.** `PlayerTestAccess` and `g_portLoadHooks` are additions to Ritual's code that only the tests use (A3.1).
- **NDEBUG.** The game code is built without asserts in Debug too, matching the shipped build (DEVIATIONS.md, Build).
