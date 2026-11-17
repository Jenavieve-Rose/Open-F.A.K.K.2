# Open-F.A.K.K.2

A native Apple Silicon port of Heavy Metal: F.A.K.K.2, built from Ritual's released game source and the OpenMoHAA engine.

Plan, phases, test suites and audit checklists: [design doc](https://claude.ai/artifact/TT7XQojU2mSuLu3HRN3Fkk).

**Status: phase 0.** The project builds an app shell that locates the retail data, a file-format library, an asset validator, a unit-test bundle (with a Vulkan probe) and a UI-test bundle. Pristine donor sources sit under `vendor/`. The engine is not ported yet.

You need your own copy of the game. No game data is included or may be committed.

## Build

Requires Xcode 27 on an Apple Silicon Mac, [XcodeGen](https://github.com/yonaskolb/XcodeGen), and for the Vulkan probe the Homebrew `vulkan-headers`, `vulkan-loader` and `molten-vk` packages.

```bash
./scripts/gen-xcodeproj.sh
```

```bash
open Open-F.A.K.K.2.xcodeproj
```

The project file is generated from `project.yml`. Edit that file, then regenerate.

## Test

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

The UI test (T0.8) drives the app, so the first run asks for permission to control the computer. The Vulkan probe is skipped when no Vulkan loader is installed.

Tests that read retail data look for `Heavy Metal - FAKK 2/fakk` beside this folder and are skipped when it is absent. Set `FAKK2_DATA_DIR` to use another location.

## Behaviour oracle

The retail game's save files record the state Ritual's game code produced under the original engine. `tests/oracle/retail-saves.txt` lists every object in each save slot; regenerate it after adding saves with:

```bash
build/DerivedData/Build/Products/Debug/fakkassets saves "../Heavy Metal - FAKK 2/fakk" > tests/oracle/retail-saves.txt
```

## Donor engine check

Builds the untouched openmohaa snapshot for arm64 and checks it reaches its console (chunk 0.8). Needs `brew install cmake ninja bison sdl2 openal-soft`.

```bash
./scripts/build-openmohaa.sh --smoke
```

## Layout

| Path | Contents |
| --- | --- |
| `app/macos` | App entry point and data-folder picker |
| `engine/formats` | Bounds-checked readers for `pk3`, BSP v12, FTX and retail save games |
| `tools/fakkassets` | `census`, `verify` and `saves` commands over a `fakk` folder |
| `tests/unit` | XCTest suite T0, including the Vulkan probe |
| `tests/ui` | XCUITest for the app shell (T0.8) |
| `tests/oracle` | Retail save-game manifest, the behaviour oracle (T0.9) |
| `tests/fuzz` | Mutation fuzzer for every format reader (`scripts/fuzz.sh`) |
| `scripts` | Project generation, test, audit, vendor-hash and openmohaa build scripts |
| `vendor` | Pristine Ritual, openmohaa and Quake3e sources, never edited ([docs/UPSTREAM.md](docs/UPSTREAM.md)) |
| `game` | Ritual's licence now; the ported game modules from phase 3 |
| `docs` | Upstream manifest and the Vulkan probe report |

## Licence

New code is GPL-2.0-or-later ([COPYING](COPYING)). Ritual's game source, in `vendor/ritual` and once imported under `game/`, stays under Ritual's licence ([game/LICENSE-ritual.md](game/LICENSE-ritual.md)) and keeps its original headers.
