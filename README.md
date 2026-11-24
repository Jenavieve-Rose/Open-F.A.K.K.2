# Open-F.A.K.K.2

A native Apple Silicon port of Heavy Metal: F.A.K.K.2, built from Ritual's released game source and the OpenMoHAA engine.

Plan, phases, test suites and audit checklists: [design doc](https://claude.ai/artifact/TT7XQojU2mSuLu3HRN3Fkk).

**Status: phase 4.** Every asset type in the retail data loads through a bounds-checked reader in `engine/formats`: maps, images, models and animations (with a CPU pose evaluator), TIKI definitions, shaders, sounds, soundtracks, lip-sync data, sound lists, menus and fonts. Ritual's game code builds as 64-bit `fgame` and `cgame` modules. The headless server `fakkded` loads `fgame` through Ritual's own game interface (`engine/fakkcompat`) and plays the game without a client: every retail and example map spawns and runs, levels change with the player's health, inventory and script variables, games save and load (the retail saves included), and a recorded run replays to the same state hash. The tree builds with CMake on macOS, Windows and Linux, and the platform layer is on SDL 3. There is no renderer or client yet (phases 5 and 6).

You need your own copy of the game. No game data is included or may be committed.

## Build

CMake 3.25 or later and Ninja, from the pinned sources under `vendor/` (SDL 3, zlib, minimp3); nothing else is fetched.

**macOS** (Apple Silicon, Xcode 27). The Xcode project is generated into `build/macos`; the Vulkan probe needs the Homebrew `vulkan-headers`, `vulkan-loader` and `molten-vk` packages.

```bash
cmake --preset macos
```

```bash
cmake --build --preset macos-debug
```

```bash
open build/macos/OpenFAKK2.xcodeproj
```

**Windows** (x86_64 or arm64, Visual Studio 2022 with the C++ tools; run from its developer prompt for the matching architecture):

```bash
cmake --preset windows-x64
```

```bash
cmake --build --preset windows-x64-debug
```

**Linux** (x86_64 or arm64, clang, and SDL's X11/Wayland/audio development packages; `.github/workflows/ci.yml` lists them):

```bash
cmake --preset linux-x64
```

```bash
cmake --build --preset linux-x64-debug
```

Use `windows-arm64` or `linux-arm64` on arm64 machines, and `-release` for Release builds.

## Test

On macOS, the XCTest suites (unit and UI tests) and CTest:

```bash
./scripts/run-tests.sh
```

```bash
./scripts/run-tests.sh --sanitize
```

```bash
./scripts/run-tests.sh --analyze
```

```bash
./scripts/audit.sh
```

```bash
./scripts/fuzz.sh 600
```

On Windows and Linux, the same unit tests, the headless boot and the SDL 3 smoke test:

```bash
ctest --preset linux-x64-debug
```

The unit tests are portable C++ (`tests/unit/fakktest.h`); on macOS XCTest runs them, elsewhere the `fakktests` command does. Suite T4 (`ServerGameTests`) runs `fakkded` on the retail data with scripts of console commands; `fakktests ServerGameTests` runs it alone. The game-module tests (suite T3) are `fakkgametests`, which links Ritual's fgame code to a mock engine (`tests/game`), and `fakkcgametests` for cgame; CTest runs both, with the Pmove determinism check and the module export check. `FAKK2_BOOT_MAP` and `FAKK2_SAVE_SLOT` limit the map and save tests to one map or slot. The UI test (T0.8) drives the app, so the first run asks for permission to control the computer and needs an unlocked screen. The Vulkan probe is skipped when no Vulkan loader is installed.

Tests that read retail data look for `Heavy Metal - FAKK 2/fakk` beside this folder and are skipped when it is absent. Set `FAKK2_DATA_DIR` to use another location.

## Asset check

```bash
build/macos/Debug/fakkassets verify "../Heavy Metal - FAKK 2/fakk"
```

loads every file of every type the engine reads and reports any that fail. The formats are described in [docs/formats](docs/formats/README.md).

## Headless engine

`fakkded` finds the retail data the way the app does: `FAKK2_DATA_DIR`, then the folder chosen in the app. It writes only under `~/Library/Application Support/Open-F.A.K.K.2` (or `fs_homepath`).

```bash
FAKK2_DATA_DIR="../Heavy Metal - FAKK 2/fakk" build/macos/Debug/fakkded +set dedicated 1 +exec default.cfg +quit
```

With the game module beside it, it plays: `map <name>`, `savegame [slot]`, `loadgame [slot]`. A local client stands in for the player (`sv_localclient`, on by default). For tests and debugging, `sv_manualframes 1` stops the clock so that only `runframes <n>` advances the game, `sv_seed <n>` fixes the random seed, `replay_record` / `replay_play` record and replay the player's commands, and `statehash [verbose]` prints a hash of every entity, the player and the collision world. `tikiquery` and `tikidump` print the engine's answers to the game's model queries.

```bash
FAKK2_DATA_DIR="../Heavy Metal - FAKK 2/fakk" build/macos/Debug/fakkded +set dedicated 1 +set sv_manualframes 1 +map training +runframes 600 +statehash +quit
```

## Behaviour oracle

The retail game's save files record the state Ritual's game code produced under the original engine. `tests/oracle/retail-saves.txt` lists every object in each save slot; suite T4 loads each slot in `fakkded`, runs it and writes it back. Ritual's compiled TIKI caches (`.cik`) check the engine's model answers (`tests/oracle/tiki-queries.txt`), and `tests/oracle/map-problems.txt` lists the faults the shipped maps print. Goldens are rewritten with `FAKK2_UPDATE_GOLDEN=1`. Regenerate the save manifest after adding saves with:

```bash
build/macos/Debug/fakkassets saves "../Heavy Metal - FAKK 2/fakk" > tests/oracle/retail-saves.txt
```

## Donor engine check

Builds the untouched openmohaa snapshot for arm64 and checks it reaches its console (chunk 0.8). The donor still uses SDL2, which it takes from Homebrew, outside this tree: `brew install cmake ninja bison sdl2 openal-soft`.

```bash
./scripts/build-openmohaa.sh --smoke
```

## Layout

| Path | Contents |
| --- | --- |
| `app/macos` | App entry point and data-folder picker |
| `engine/formats` | Bounds-checked readers for every retail asset type ([docs/formats](docs/formats/README.md)) |
| `engine/qcommon`, `engine/server`, `engine/sys`, `engine/null` | The forked engine core (`fakkengine`); `engine/sys/fakkded_main.c` is the headless tool; `engine/server/sv_level.c` runs levels, saves, the local client and the test commands |
| `engine/fakkcompat` | Ritual's game interface on the engine: the import table, models by integer handle (TIKI queries), alias lists, sound lengths and lip-sync amplitudes |
| `engine/sdl` | The SDL 3 platform layer: window, input and sound device (`fakksdl`) |
| `engine/client` | Client headers the platform layer needs now (`keycodes.h`); the client itself from phase 6 |
| `tools/fakkassets` | `census`, `verify` and `saves` commands over a `fakk` folder |
| `tools/sdlsmoke` | `fakksdlsmoke`, the SDL 3 smoke test (T2.16) |
| `tests/unit` | Test suites T0 to T2 and T4 in portable C++, run by XCTest on macOS and by `fakktests` everywhere |
| `tests/game`, `tests/cgame` | Suite T3: the game code against a mock engine (`fakkgametests`, `fakkcgametests`) |
| `tools/pmovereplay` | `fakkpmovereplay`, scripted player movement through Pmove at -O0 and -O2 (T3.9) |
| `tests/golden` | Reviewed reports of faults in Ritual's data (including script commands and state machines the game never registered) and reference results (collision, skeletal tags) |
| `tests/ui` | XCUITest for the app shell (T0.8) |
| `tests/oracle` | Retail save-game manifest, the behaviour oracle (T0.9); TIKI query and map-problem goldens (T4.2, T4.3) |
| `tests/fuzz` | Mutation fuzzers for every format reader and the engine's network, text and pk3 parsers (`scripts/fuzz.sh`) |
| `CMakeLists.txt`, `CMakePresets.json`, `cmake/` | The build for every target on every system |
| `scripts` | Test, audit, fuzz, vendor-hash, fork-list and openmohaa build scripts |
| `vendor` | Pristine copies, never edited: Ritual, openmohaa, Quake3e, SDL 3, zlib and minimp3; [docs/UPSTREAM.md](docs/UPSTREAM.md) pins them and lists every forked file |
| `game` | Ritual's game code, ported to 64-bit: `fgame`, `cgame` and the code they share. Every behaviour change is in [docs/DEVIATIONS.md](docs/DEVIATIONS.md); the scripted part of the port replays with `scripts/port/run.sh --check` |
| `docs` | Upstream manifest, format descriptions, phase audit records and profiles, and the Vulkan probe report |

## Licence

New code is GPL-2.0-or-later ([COPYING](COPYING)). Files forked from openmohaa and ioquake3 keep their upstream GPL notices (minizip keeps its zlib-style licence). Ritual's game source, in `vendor/ritual` and once imported under `game/`, stays under Ritual's licence ([game/LICENSE-ritual.md](game/LICENSE-ritual.md)) and keeps its original headers.
