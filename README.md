<p align="center">
  <img src="docs/readme/hero-banner.jpg" alt="Heavy Metal: F.A.K.K.2 key art" width="100%">
</p>

<h1 align="center">Open-F.A.K.K.2</h1>

<p align="center">
  <b>A native port of Ritual Entertainment's <i>Heavy Metal: F.A.K.K.2</i> (2000) for macOS, Windows and Linux</b><br>
  Ritual's own game code, rebuilt for 64-bit, on a modern engine with Metal, Vulkan, PHASE spatial audio, OpenAL Soft and SDL 3.
</p>

<p align="center">
  <img alt="version" src="https://img.shields.io/badge/version-1.0.6-c0392b">
  <img alt="phase" src="https://img.shields.io/badge/phases-all%2010%20closed-e67e22">
  <img alt="macOS" src="https://img.shields.io/badge/macOS-Apple%20Silicon-black">
  <img alt="Windows" src="https://img.shields.io/badge/Windows-x86__64%20%7C%20arm64-0078d4">
  <img alt="Linux" src="https://img.shields.io/badge/Linux-x86__64%20%7C%20arm64-f1c40f">
  <img alt="renderers" src="https://img.shields.io/badge/renderers-Metal%20%7C%20Vulkan-2980b9">
  <img alt="audio" src="https://img.shields.io/badge/audio-PHASE%20%7C%20OpenAL%20Soft-8e44ad">
  <img alt="licence" src="https://img.shields.io/badge/licence-GPL--2.0--or--later-27ae60">
</p>

<p align="center">
  <img src="docs/readme/port-main-menu.png" alt="The port's main menu" width="49%">
  <img src="docs/readme/port-cliff1.jpg" alt="Julie on cliff1, rendered by the port" width="49%">
</p>
<p align="center"><sub>Left: the main menu running in the port. Right: the first frame of <code>cliff1</code>, rendered by the Metal back end.</sub></p>

> **You need your own copy of the game.** No game data is included in this repository, and none may be committed. The port reads the `fakk` folder from a retail install.

> **Build it yourself.** Open-F.A.K.K.2 is released as source only.
> - **macOS** (Apple Silicon): one script builds the app: [docs/PLAYING.md](docs/PLAYING.md).
> - **Windows** and **Linux** (x86_64 or arm64): build with CMake, Vulkan and OpenAL Soft: [docs/PLAYING-WINDOWS-LINUX.md](docs/PLAYING-WINDOWS-LINUX.md).
>
> The Mac is where the port is made and played through. Windows x86_64 has run with retail data; Linux builds and passes its data-free tests.

---

## Contents

1. [At a glance](#at-a-glance)
2. [Build](#build)
3. [Play](#play)
4. [The game](#the-game)
5. [Ritual Entertainment](#ritual-entertainment)
6. [How Ritual made F.A.K.K.2](#how-ritual-made-fakk2)
7. [Why port it, and how](#why-port-it-and-how)
8. [Architecture](#architecture)
9. [Where the code comes from](#where-the-code-comes-from)
10. [Roadmap and progress](#roadmap-and-progress)
11. [The renderer](#the-renderer)
12. [Sound](#sound)
13. [Asset formats](#asset-formats)
14. [Testing](#testing)
15. [Changes to Ritual's code](#changes-to-rituals-code)
16. [Test](#test)
17. [Tools](#tools)
18. [Repository layout](#repository-layout)
19. [Gallery](#gallery)
20. [Credits and licence](#credits-and-licence)

---

## At a glance

| | |
| --- | --- |
| **Version** | 1.0.6 (`engine/qcommon/q_version.h`, `CMakeLists.txt`) |
| **Status** | Version 1.0.6, released 9 December 2026 as source only (1.0.1 added the auto-save on every level change that 1.0.0 lacked; 1.0.2 fixes the Kreeper Pen turn wheel, camera control on ledges, wall hugs and pipes, gives saved games their pictures, brings Angus's voice up in Lander's Roost, restores the Eden skies and gives doors their sounds; 1.0.3 fixes a crash a damaged map's curved surfaces could cause and a crash on a fatal error when the home folder can't be written; 1.0.4 puts bullet holes on walls, makes ropes swing at full length, textures the Vymish Mama's legs, keeps every character's speech clear through walls, lights the training hall's glowing pads and shows the aiming reticle; 1.0.5 stops blood splats and bullet holes flickering, keeps a burning creature's flames from drowning out every other sound and raises the music a little; 1.0.6 lets Windows and Linux find the game through FAKK2_DATA_DIR, quiets the start-up log and shows what the renderer and sound started with in the console): build it on your own Mac with `scripts/build-app.sh` ([docs/PLAYING.md](docs/PLAYING.md)), or on Windows or Linux with CMake ([docs/PLAYING-WINDOWS-LINUX.md](docs/PLAYING-WINDOWS-LINUX.md)). Every level of the campaign reaches its exit, saves restore on every map, six languages play, and a two-hour session runs without a crash. Display, controller and sound settings are in the game's Options menus. All ten phases of the plan are closed. One known problem: leaves on some plants and trees may flicker (not yet reproduced) |
| **Platforms** | macOS on Apple Silicon (the lead platform: built and tested on an M4 Pro, macOS 27, Xcode 27) |
| **Windows and Linux** | Windows and Linux, x86_64 and arm64, built with CMake: [docs/PLAYING-WINDOWS-LINUX.md](docs/PLAYING-WINDOWS-LINUX.md). Windows x86_64 has run with retail data; neither is packaged or played through |
| **Renderers** | Metal (macOS default) and Vulkan (MoltenVK on macOS; the only back end elsewhere) |
| **Audio** | Apple PHASE (macOS default, with wall occlusion and reflections) and OpenAL Soft |
| **Game code** | Ritual's own `fgame` and `cgame`, version 1.02, ported to 64-bit |
| **Engine donors** | [openmohaa](https://github.com/openmoh/openmohaa) 0.83.0 (engine core, client, interface) and [Quake3e](https://github.com/ec-/Quake3e) (Vulkan renderer) |
| **Tests** | 219 test cases (196 unit, 20 game, 3 client game), a two-hour soak, mutation fuzzers for every reader, and the retail save games as a behaviour oracle |
| **Build** | CMake presets, from pinned sources under `vendor/`; nothing is downloaded |

---

## Build

CMake 3.24 or later and Ninja, from the pinned sources under `vendor/` (SDL 3, zlib, minimp3, Vulkan headers); nothing is fetched.

**Players on a Mac** (Apple Silicon, macOS 14 or later, Xcode and [Homebrew](https://brew.sh)). Open-F.A.K.K.2 is released as source only, so you build your own copy. One script checks the tools, builds Release, and shows the self-contained `Open-F.A.K.K.2.app` in Finder for you to drag to Applications; `--install-deps` first installs any missing Homebrew packages. Run it again after updating the source: your saves and settings stay in `~/Library/Application Support/Open-F.A.K.K.2`.

```bash
scripts/build-app.sh --install-deps
```

**Players on Windows and Linux** (x86_64 or arm64). Build with the CMake presets below, add OpenAL Soft for sound, and point the game at your `fakk` folder with `FAKK2_DATA_DIR`. [docs/PLAYING-WINDOWS-LINUX.md](docs/PLAYING-WINDOWS-LINUX.md) has every step.

**macOS developers** (Apple Silicon, Xcode 27). The Xcode project is generated into `build/macos`. The Vulkan back end needs the Homebrew `vulkan-headers`, `vulkan-loader` and `molten-vk` packages; OpenAL Soft (`openal-soft`) is loaded at run time when chosen.

```bash
cmake --preset macos
```

```bash
cmake --build --preset macos-debug
```

```bash
open build/macos/OpenFAKK2.xcodeproj
```

For a fast Release build of the game with Ninja:

```bash
cmake --preset macos-ninja-release
```

```bash
cmake --build --preset macos-ninja-release
```

**Windows and Linux:** [docs/PLAYING-WINDOWS-LINUX.md](docs/PLAYING-WINDOWS-LINUX.md) has the full steps: what to install, building, sound, pointing the game at your data, and where it keeps its files. In short:

**Windows** (x86_64 or arm64, Visual Studio 2022 or later with the C++ tools, and the Vulkan SDK; run from its developer prompt for the matching architecture):

```bash
cmake --preset windows-x64
```

```bash
cmake --build --preset windows-x64-debug
```

**Linux** (x86_64 or arm64, clang, glslang and SPIRV-Tools, and SDL's X11/Wayland/audio development packages; the guide and `.github/workflows/ci.yml` list them):

```bash
cmake --preset linux-x64
```

```bash
cmake --build --preset linux-x64-debug
```

Use `windows-arm64` or `linux-arm64` on arm64 machines, and `-release` for Release builds.

---

## Play

**Players:** [docs/PLAYING.md](docs/PLAYING.md) (Mac) and [docs/PLAYING-WINDOWS-LINUX.md](docs/PLAYING-WINDOWS-LINUX.md) cover building and installing, the first start, where saves and logs live, keys, known problems and how to report one. The rest of this section is for developers.

On its first start on macOS the game finds your retail install (or asks you to choose it) and copies every pak under its `fakk` folder, in their folders, into `~/Library/Application Support/Open-F.A.K.K.2/Game`; later starts add paks the install gains. The install's `default.cfg` is not used: the game writes its own (standard controls, highest picture settings, Metal and PHASE on macOS, excessive violence on). It plays from that copy afterwards; your install is not changed, and on an APFS disk the copy takes no extra space. Delete the `Game` folder to set it up again. `FAKK2_DATA_DIR` instead reads a `fakk` folder in place, as the tests do. The port writes only under `~/Library/Application Support/Open-F.A.K.K.2` (or `fs_homepath`).

```bash
open build/macos-ninja-release/openfakk2.app
```

```bash
FAKK2_DATA_DIR="../Heavy Metal - FAKK 2/fakk" build/macos-ninja-release/openfakk2
```

| Setting | Default | Choices |
| --- | --- | --- |
| `r_renderer` | `metal` on macOS, `vulkan` elsewhere | `metal`, `vulkan` |
| `s_backend` | `phase` on macOS, `openal` elsewhere | `phase`, `openal` |
| `com_maxfps` | 120 | any frame rate |
| Vertical sync, graphics quality | on, highest | the Video menu |
| Quick save, quick load | Cmd+S, Cmd+L on the Mac (F6, F9 elsewhere) | |
| Full screen | Cmd+Return | |

`openfakk2.app` declares itself a game, so macOS gives it Game Mode in full screen. Set `MTL_HUD_ENABLED=1` for Apple's Metal performance HUD.

---

## The game

<img src="docs/readme/keyart-julie.jpg" alt="Julie, F.A.K.K.2 key art" align="right" width="340">

*Heavy Metal: F.A.K.K.2* is a third-person action game set in the *Heavy Metal* universe. It was made by Ritual Entertainment in Dallas, published by Gathering of Developers, and went gold on 31 July 2000 for Windows 95, 98 and NT. Loki Software later brought it to Linux.

The game is a sequel to the animated film *Heavy Metal 2000*. Julie, the film's heroine, lives on the planet F.A.K.K.², whose name stands for *Federation-Assigned Ketogenic Killzone*, level 2. When the alien warlord Gith raids the town of Eden, he harvests its people, whose bodies carry the water of life, to resurrect Lord Tyler, the film's villain. Julie takes up sword, shield and guns to stop him.

The game was built on an early snapshot of id Software's Quake III Arena engine, which Ritual extended with skeletal animation, a scripting language, a particle system, an in-game cinematic camera and sound tools. Critics praised it as one of the best-looking games of 2000.

<br clear="right">

<table>
  <tr>
    <td><img src="docs/readme/shot-1.jpg" alt="Julie in a cavern with crystals"></td>
    <td><img src="docs/readme/shot-2.jpg" alt="A creature in the swamp"></td>
    <td><img src="docs/readme/shot-3.jpg" alt="A Gith soldier with a rifle"></td>
  </tr>
  <tr>
    <td><img src="docs/readme/shot-4.jpg" alt="Julie in combat in Eden"></td>
    <td><img src="docs/readme/shot-5.jpg" alt="A beast breathing green fire"></td>
    <td><img src="docs/readme/shot-6.jpg" alt="Julie facing a giant pod"></td>
  </tr>
</table>
<p align="center"><sub>Ritual's press screenshots of the retail game.</sub></p>

### From film to game

<table>
  <tr>
    <td width="25%"><img src="docs/readme/movie-ha0071.jpg" alt="Heavy Metal 2000 still"></td>
    <td width="25%"><img src="docs/readme/movie-hg0292.jpg" alt="Heavy Metal 2000 still"></td>
    <td width="25%"><img src="docs/readme/movie-hr0060.jpg" alt="Heavy Metal 2000 still"></td>
    <td width="25%"><img src="docs/readme/movie-hx009.jpg" alt="Heavy Metal 2000 still"></td>
  </tr>
</table>
<p align="center"><sub>Stills from <i>Heavy Metal 2000</i>, the animated film the game continues.</sub></p>

Kevin Eastman, owner of *Heavy Metal* magazine and co-creator of the *Teenage Mutant Ninja Turtles*, approached Ritual in the summer of 1997 through his agent. The film was then called *Heavy Metal: F.A.K.K. 2*. It was renamed *Heavy Metal 2000* before release, but the game kept the old name: it already had two magazine covers. Ritual proposed a sequel rather than a film adaptation, and Eastman gave the team control of the story, including the return of Lord Tyler. The team received a crate holding every issue of the magazine for reference.

<table>
  <tr>
    <td width="33%"><img src="docs/readme/royo-julie.jpg" alt="Luis Royo painting of Julie"></td>
    <td width="33%"><img src="docs/readme/heavy-metal-cd-cover.jpg" alt="Heavy Metal bonus CD special cover"></td>
    <td width="33%"><img src="docs/readme/pm-comic.png" alt="An excerpt from the F.A.K.K.2 comic"></td>
  </tr>
  <tr>
    <td><sub>Julie, painted by Luis Royo.</sub></td>
    <td><sub><i>Heavy Metal</i>'s Summer 2000 bonus CD special.</sub></td>
    <td><sub>From the F.A.K.K.2 comic by Joel Thompson, printed in <i>Heavy Metal</i> magazine.</sub></td>
  </tr>
</table>

### The cast

<table>
  <tr>
    <td><img src="docs/readme/sketch-1.jpg" alt="Concept sketch" width="150"></td>
    <td><img src="docs/readme/sketch-2.jpg" alt="Concept sketch" width="150"></td>
    <td><img src="docs/readme/sketch-3.jpg" alt="Concept sketch" width="150"></td>
    <td><img src="docs/readme/sketch-4.jpg" alt="Concept sketch" width="150"></td>
    <td><img src="docs/readme/sketch-5.jpg" alt="Concept sketch" width="150"></td>
    <td><img src="docs/readme/sketch-6.jpg" alt="Concept sketch" width="150"></td>
  </tr>
</table>
<p align="center"><sub>Ritual's character sheets for the Gith army and the creatures of F.A.K.K.², including the Fleshbinder, the Almighty Gith, the Soul Harvester and Sawyer Noggin.</sub></p>

---

## Ritual Entertainment

<p align="center">
  <img src="docs/readme/ritualcom-top.png" alt="ritual.com header, 1998" width="373"><br>
  <img src="docs/readme/ritualcom-bottom.png" alt="ritual.com navigation totems" width="373">
</p>
<p align="center"><sub>The ritual.com front page as it looked in 1998–2000: carved wood, vines and tiki totems.</sub></p>

Ritual Entertainment was a game developer in Dallas, Texas. It began in 1996 as **Hipnotic Interactive**, founded by developers who had worked on *Duke Nukem 3D* at 3D Realms, among them level designer Richard "Levelord" Gray. Its first game was *Scourge of Armagon*, the first official mission pack for id Software's *Quake*. The studio renamed itself Ritual in 1997 and went on to build *SiN*, *Heavy Metal: F.A.K.K.2*, *Star Trek: Elite Force II* and the *SiN Episodes*. The casual-games publisher MumboJumbo bought it in January 2007, and the Ritual studio as it was is gone.

```mermaid
timeline
    title Ritual Entertainment, 1996 to 2007
    1996 : Hipnotic Interactive founded in Dallas
    1997 : Quake Mission Pack 1 - Scourge of Armagon
         : Renamed Ritual Entertainment
         : Heavy Metal deal with Kevin Eastman
    1998 : SiN (Activision), on a modified Quake II engine
         : SinCTF, a free multiplayer add-on
    1999 : Quake III code snapshot arrives (February)
         : F.A.K.K.2 technology demo at E3 (May)
    2000 : Heavy Metal - F.A.K.K.2 goes gold (31 July)
         : Its engine work is licensed on as the UberTools
    2003 : Star Trek - Elite Force II (Activision)
    2004 : Counter-Strike - Condition Zero, Deleted Scenes campaign
    2006 : SiN Episodes - Emergence (Steam)
    2007 : Acquired by MumboJumbo
```

<table>
  <tr>
    <td width="33%"><img src="docs/readme/sin-thrall-battle.jpg" alt="SiN"></td>
    <td width="33%"><img src="docs/readme/sin-sined.jpg" alt="SinEd level editor"></td>
    <td width="33%" align="center"><img src="docs/readme/uberengine-coming.png" alt="UberEngine logo" height="110"> <img src="docs/readme/ritualcom-gith-wants.png" alt="Gith wants you" height="110"><br><img src="docs/readme/ritualcom-hilites.png" alt="Ritual hi-lites" height="110"></td>
  </tr>
  <tr>
    <td><sub><i>SiN</i> (1998), where Ritual built the systems F.A.K.K.2 inherited: the scripting language, the model definitions and the spline camera.</sub></td>
    <td><sub>SinEd, Ritual's level editor for <i>SiN</i>.</sub></td>
    <td><sub>Graphics from ritual.com: the ÜberEngine teaser, the "Gith wants you" recruiting poster, and the "Ritual Hi-Lites" news banner.</sub></td>
  </tr>
</table>

### Ritual's engine family

F.A.K.K.2's engine work did not stay with F.A.K.K.2. Ritual licensed its tools and Quake III modifications as the **ÜberTools**; Rogue Entertainment built *American McGee's Alice* on them, and 2015, Inc. built *Medal of Honor: Allied Assault* on the same lineage. That is why this port can take its engine core from **openmohaa**, the open-source re-creation of the *Medal of Honor: Allied Assault* engine: the TIKI model system, the Morpheus script engine and the interface library are F.A.K.K.2's descendants.

```mermaid
flowchart TB
    Q1["id Quake engine<br/>(1996)"] --> SOA["Scourge of Armagon<br/>(1997)"]
    Q1 --> SIN0["SiN, early<br/>(Quake 1 base)"]
    Q2["id Quake II engine<br/>(1997)"] --> SIN["SiN (1998)<br/>Morpheus scripts, DEF models,<br/>spline cameras"]
    SIN0 --> SIN
    SIN --> UBE["UberEngine<br/>(unfinished)"]
    Q3["id Quake III snapshot<br/>(February 1999)"] --> FAKK["Heavy Metal: F.A.K.K.2 (2000)<br/>TIKI, skeletal animation, Ghost,<br/>Zound, cinematic camera"]
    SIN --> FAKK
    FAKK --> UT["ÜberTools<br/>(licensed engine)"]
    UT --> ALICE["American McGee's Alice<br/>(2000)"]
    UT --> MOHAA["Medal of Honor:<br/>Allied Assault (2002)"]
    UT --> EF2["Star Trek:<br/>Elite Force II (2003)"]
    MOHAA --> OM["openmohaa<br/>(open source)"]
    FAKK -. "game code 1.02" .-> PORT["Open-F.A.K.K.2"]
    OM -. "engine core, client, interface" .-> PORT
    Q3E["Quake3e<br/>(open source)"] -. "Vulkan renderer" .-> PORT
    style PORT fill:#c0392b,color:#fff,stroke:#7b241c
    style FAKK fill:#e67e22,color:#fff,stroke:#a04000
```

---

## How Ritual made F.A.K.K.2

Most of this section comes from **Scott Alden's postmortem** of the game, published on Gamasutra on 20 December 2000.

<img src="docs/readme/pm-hm-cover.png" alt="Heavy Metal: F.A.K.K.2 box art" align="right" width="160">

| Fact sheet | |
| --- | --- |
| Publisher | Gathering of Developers |
| Release | 31 July 2000 (gold) |
| Project length | 18 months of full production, from March 1999 |
| Team | 18 at the start, 11 at the finish |
| Budget | about US$2 million |
| Engine | id Software's Quake III engine, snapshot of February 1999 |
| Source | 364,825 lines of code in 11,519 files |
| Scripts | nearly 10,000 lines of Morpheus script |
| Development PCs | 450 MHz Pentium II, 256 MB RAM, TNT2 Ultra, 13 GB disk |
| Software | Visual C++ 6.0, Photoshop 5.0, 3D Studio Max 3.1, Deep Paint 3D, Miles Sound System |

<br clear="right">

### A team that turned over

Preproduction started in 1997 with two programmers and two level designers, alongside the *SiN* crunch. When *SiN* shipped in late 1998, the full team formed with eighteen people. By the time the game went gold, eleven were left, and only one person, art director Robert Atkins, had been on the project from the first day to the last.

```mermaid
xychart-beta
    title "F.A.K.K.2 team by discipline: start of production (bars) vs. gold (line)"
    x-axis ["Programmers", "Artists", "Level designers", "Sound", "Support", "Project manager"]
    y-axis "People" 0 --> 6
    bar [5, 5, 5, 1, 1, 1]
    line [3, 3, 3, 1, 1, 0]
```

### The engine choice

Ritual first meant to use its own **UberEngine** (the Quake II code from *SiN* with a new renderer and network layer), but it was not ready. The team weighed LithTech and Unreal, then took a limited Quake III licence when an early snapshot of the code became available at the last moment. Alden called it the best decision of the project: the team knew the Quake family, the level designers kept their editor, and the *SiN* game code dropped straight in, scripting language included. The code arrived in late February 1999 and a technology demo was ready for E3 in early May.

<table>
  <tr>
    <td width="25%"><img src="docs/readme/e3-1.jpg" alt="E3 1999 build"></td>
    <td width="25%"><img src="docs/readme/e3-2.jpg" alt="E3 1999 build"></td>
    <td width="25%"><img src="docs/readme/e3-3.jpg" alt="E3 1999 build"></td>
    <td width="25%"><img src="docs/readme/e3-4.jpg" alt="E3 1999 build"></td>
  </tr>
</table>
<p align="center"><sub>Screens from Ritual's E3 1999 technology demo, three months after the Quake III code arrived.</sub></p>

### The systems Ritual added to Quake III

Nearly every system Ritual built was driven by plain text files, so artists and designers could change the game without a recompile, and most could be edited inside the running game.

| System | What it did | Where it lives in this port |
| --- | --- | --- |
| **Skeletal animation and LOD** | Bones instead of vertex animation, with level of detail. Lead animator Darrin Hart hand-animated 11,000 frames; about 6,500 shipped | `engine/formats` (`.skb`, `.ska` readers), `engine/renderer` (skinning), the CPU pose evaluator in the server |
| **TIKI** | Text definitions of every model, with events fired on chosen animation frames (sounds, effects). Ported from *SiN*'s DEF system | `engine/formats` (`.tik`), `engine/fakkcompat` (model queries by handle) |
| **Morpheus** | The scripting language, named after *The Matrix*. About 500 commands in *SiN*, about 700 in F.A.K.K.2 | Ritual's own code in `game/fgame` |
| **Ghost** | A particle system written from scratch, about 50 commands. The Uzi alone fires five systems: smoke, shells, muzzle flash, tracer and debris | Ritual's code in `game/cgame`, drawn by `engine/renderer` |
| **Cinematic camera** | *SiN*'s spline cameras, extended with in-game path editing, actor tracking and field-of-view control | `game/fgame`, `.cam` files |
| **Zound** | An in-game tool to place sound and music triggers and mood changes without rebuilding the level | `engine/sound`, `.mus` soundtracks |

```mermaid
pie showData
    title Darrin Hart's hand-made animation frames
    "Shipped in the game" : 6500
    "Made but not used" : 4500
```

<table>
  <tr>
    <td width="33%"><img src="docs/readme/pm-ghost-menu.png" alt="The Ghost particle system menu"></td>
    <td width="33%"><img src="docs/readme/pm-ghost-action.png" alt="The Ghost particle system in action"></td>
    <td width="33%"><img src="docs/readme/pm-q3radiant-shield.png" alt="Q3Radiant showing the Shield Generator puzzle"></td>
  </tr>
  <tr>
    <td><sub>The Ghost particle editor, inside the game.</sub></td>
    <td><sub>Ghost effects in a fight.</sub></td>
    <td><sub>Q3Radiant, the level editor, on the Shield Generator puzzle.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/readme/pm-3dsmax-julie.png" alt="3D Studio Max showing Julie in the battlesuit"></td>
    <td align="center"><img src="docs/readme/pm-julie-flightsuit.png" alt="Julie in her flightsuit" height="256"> <img src="docs/readme/pm-gith-recruiter.png" alt="The Gith Recruiter" height="256"></td>
    <td><img src="docs/readme/pm-julies-house.png" alt="Julie's house"></td>
  </tr>
  <tr>
    <td><sub>3D Studio Max: Julie in the battlesuit, with its armour attachments.</sub></td>
    <td><sub>Julie in her flightsuit, and the Gith Recruiter.</sub></td>
    <td><sub>Julie's house in Eden.</sub></td>
  </tr>
</table>

### Bosses and concept art

<table>
  <tr>
    <td align="center"><img src="docs/readme/pm-lord-tyler-concept.png" alt="Lord Tyler" height="300"></td>
    <td align="center"><img src="docs/readme/pm-lord-tyler-sketch.png" alt="Concept sketch of Lord Tyler" height="300"></td>
    <td align="center"><img src="docs/readme/pm-soul-harvester-sketch.png" alt="Concept sketch of the Soul Harvester" height="300"></td>
  </tr>
  <tr>
    <td><sub>Lord Tyler, the final boss, "on a good day".</sub></td>
    <td><sub>Concept sketch of Lord Tyler.</sub></td>
    <td><sub>Concept sketch of the Soul Harvester, a mini-boss.</sub></td>
  </tr>
</table>

### What went right, what went wrong

```mermaid
quadrantChart
    title Alden's postmortem: what helped and what hurt
    x-axis Small effect --> Large effect
    y-axis Went wrong --> Went right
    quadrant-1 Biggest wins
    quadrant-2 Helped
    quadrant-3 Minor problems
    quadrant-4 Biggest problems
    Quake III engine: [0.92, 0.94]
    In-game tools: [0.78, 0.84]
    Creative control: [0.55, 0.72]
    Single-player focus: [0.48, 0.64]
    Graphics focus: [0.70, 0.78]
    No project manager: [0.88, 0.10]
    Team turnover: [0.84, 0.16]
    Short game no multiplayer: [0.62, 0.24]
    No demo before release: [0.40, 0.30]
    Complex systems: [0.58, 0.34]
```

<sub>The positions are this README's reading of the postmortem's emphasis, not numbers from it. The postmortem lists five things that went right and five that went wrong; the worst was a stretch of twelve months without a project manager, which ended in a five-month crunch and one month of seven-day, 12- to 16-hour weeks.</sub>

### The 1999 trailer

<table>
  <tr>
    <td width="25%"><img src="docs/readme/trailer-ritual-logo.jpg" alt="Ritual logo"></td>
    <td width="25%"><img src="docs/readme/trailer-book.jpg" alt="The Heavy Metal book"></td>
    <td width="25%"><img src="docs/readme/trailer-swing.jpg" alt="Julie on the cliffs"></td>
    <td width="25%"><img src="docs/readme/trailer-dome.jpg" alt="A temple dome"></td>
  </tr>
  <tr>
    <td><img src="docs/readme/trailer-town.jpg" alt="The pool of the water of life"></td>
    <td><img src="docs/readme/trailer-dialogue.jpg" alt="Dialogue in Eden"></td>
    <td><img src="docs/readme/trailer-creature.jpg" alt="A painted creature"></td>
    <td><img src="docs/readme/trailer-boss.jpg" alt="Animated Julie"></td>
  </tr>
</table>
<p align="center"><sub>Frames from Ritual's official 1999 trailer, made from an early build.</sub></p>

---

## Why port it, and how

The retail game is a 32-bit Windows program from 2000. It needs the OpenGL drivers of its day, the Miles Sound System and an x86 CPU. None of that exists on an Apple Silicon Mac, and Ritual's engine source was never released: only the **game code** (`fgame`, `cgame`) came out, as part of the F.A.K.K.2 SDK, version 1.02.

So the port keeps Ritual's game code, which holds the gameplay, the AI, the scripts and the cinematics, and puts a new engine under it:

1. **Keep the game exactly as Ritual wrote it.** Ritual's code is ported to 64-bit, not rewritten. Every change in behaviour is logged in [docs/DEVIATIONS.md](docs/DEVIATIONS.md) with what it was, what it is and why.
2. **Supply the engine Ritual's code expects.** The F.A.K.K.2 game interface (API version 4) is implemented in `engine/fakkcompat` on top of openmohaa's engine core, which descends from the same engine family.
3. **Prove it with the retail data.** The retail game's save files record what Ritual's code produced under the original engine. The tests load every save, run it and write it back, and check every map, model, sound and script in the retail `pak` files.
4. **Native on modern hardware.** Metal and PHASE on the Mac, Vulkan and OpenAL Soft elsewhere, SDL 3 for windows and input, built for arm64 and x86_64.
5. **Nothing hidden.** Donor sources sit untouched under `vendor/` with pinned hashes, every forked file is listed in [docs/UPSTREAM.md](docs/UPSTREAM.md), and each phase closes with a written audit record.

| | Retail F.A.K.K.2 (2000) | Open-F.A.K.K.2 1.0.0 |
| --- | --- | --- |
| CPU | 32-bit x86 | 64-bit arm64 (and x86_64) |
| Operating system | Windows 95, 98, NT | macOS on Apple Silicon; Windows and Linux build |
| Graphics API | OpenGL 1.x | Metal, Vulkan |
| Audio | Miles Sound System | Apple PHASE, OpenAL Soft |
| Platform layer | Win32 | SDL 3 |
| Build | Visual C++ 6.0 projects | CMake presets (Xcode, Ninja, MSVC) |
| Saves | `.sav`, `.ssv`, `.spv` | The same files; retail saves load |

---

## Architecture

The game runs as one program, `openfakk2`, holding a local server and a client. Ritual's `fgame` runs inside the server and Ritual's `cgame` inside the client, exactly as on Windows; they talk to the engine only through Ritual's own interface tables.

```mermaid
flowchart TB
    subgraph APP["openfakk2.app (Game Mode on macOS)"]
        direction TB
        subgraph RITUAL["Ritual's game code, 64-bit"]
            FGAME["fgame<br/>gameplay, AI, Morpheus scripts,<br/>cinematics, saves"]
            CGAME["cgame<br/>HUD, Ghost particles,<br/>view effects, lip-sync"]
        end
        COMPAT["engine/fakkcompat<br/>Ritual's game API v4:<br/>import tables, TIKI queries, aliases"]
        subgraph ENGINE["Engine (forked from openmohaa)"]
            SERVER["engine/server<br/>levels, saves, local client"]
            CLIENT["engine/client<br/>snapshots, input, prediction"]
            UI["engine/uilib + corepp + script<br/>menus and interface"]
            QCOMMON["engine/qcommon<br/>files, cvars, collision, memory"]
        end
        FORMATS["engine/formats<br/>bounds-checked readers<br/>for every retail asset type"]
        subgraph REND["Renderer"]
            FRONT["engine/renderer<br/>front end (Quake3e)<br/>+ Ritual's features"]
            RB{{"rb_api.h<br/>back-end seam"}}
            MTL["engine/renderer_mtl<br/>Metal<br/>(macOS default)"]
            VK["engine/renderer_vk<br/>Vulkan<br/>(MoltenVK on macOS)"]
        end
        subgraph SND["Sound"]
            SCORE["engine/sound<br/>mixer core, streaming,<br/>soundtracks, lip-sync"]
            PHASE["PHASE<br/>(macOS default)"]
            OAL["OpenAL Soft"]
        end
        SDL["engine/sdl<br/>SDL 3: window, input, devices"]
    end
    PAK[("Retail data<br/>fakk/*.pk3")]

    FGAME <--> COMPAT
    CGAME <--> COMPAT
    COMPAT <--> SERVER
    COMPAT <--> CLIENT
    SERVER <--> CLIENT
    CLIENT --> UI
    CLIENT --> FRONT
    CLIENT --> SCORE
    SERVER --> QCOMMON
    CLIENT --> QCOMMON
    QCOMMON --> FORMATS
    FORMATS --> PAK
    FRONT --> RB
    RB --> MTL
    RB --> VK
    SCORE --> PHASE
    SCORE --> OAL
    CLIENT --> SDL

    style RITUAL fill:#e67e22,color:#fff
    style FGAME fill:#f39c12,color:#000
    style CGAME fill:#f39c12,color:#000
    style COMPAT fill:#c0392b,color:#fff
    style FORMATS fill:#c0392b,color:#fff
    style MTL fill:#2c3e50,color:#fff
    style PHASE fill:#2c3e50,color:#fff
```

### One frame

```mermaid
sequenceDiagram
    autonumber
    participant SDL as SDL 3
    participant CL as Client
    participant SV as Server
    participant FG as fgame (Ritual)
    participant CG as cgame (Ritual)
    participant R as Renderer (Metal / Vulkan)
    participant S as Sound (PHASE / OpenAL Soft)
    SDL->>CL: keys, mouse, controller, window events
    CL->>SV: user command (local loopback)
    SV->>FG: G_ClientThink, G_RunFrame
    FG-->>SV: entity states, sounds, music moods
    SV-->>CL: snapshot
    CL->>CG: CG_DrawActiveFrame
    CG->>R: refdefs, TIKI models, Ghost particles, HUD
    CG->>S: positioned sounds, lip-sync amplitudes
    CL->>R: menus and console
    R-->>SDL: present the drawable
    S-->>S: mix, occlude by the level's walls, stream music
```

---

## Where the code comes from

About 370,000 lines of C, C++ and Objective-C, not counting the pristine copies under `vendor/`.

```mermaid
pie showData
    title Lines of code by origin (directories outside vendor/)
    "Ritual's game code, ported (game/)" : 180710
    "openmohaa engine, forked (engine/)" : 117196
    "Quake3e renderer, forked (engine/renderer*)" : 37949
    "Written for the port (formats, fakkcompat, sound, Metal, tools)" : 19553
    "Tests and fuzzers (tests/)" : 15159
```

```mermaid
xychart-beta horizontal
    title "Lines of code per subsystem"
    x-axis ["fgame", "qcommon", "renderer", "cgame", "shared", "client", "uilib", "corepp", "unit tests", "server", "renderer_vk", "formats", "sys", "sound", "fakkcompat", "script", "game tests", "renderer_mtl", "sdl"]
    y-axis "Lines" 0 --> 140000
    bar [134527, 40493, 28973, 25168, 21015, 19642, 18983, 16676, 10717, 10426, 8976, 6793, 5470, 4717, 4105, 3138, 2856, 2017, 2011]
```

| Donor | Version | What the port takes | Licence |
| --- | --- | --- | --- |
| Ritual F.A.K.K.2 SDK | game 1.02, 231 files | `fgame`, `cgame` and shared game code | Ritual's limited licence ([game/LICENSE-ritual.md](game/LICENSE-ritual.md)) |
| [openmohaa](https://github.com/openmoh/openmohaa) | 0.83.0 | Engine core, server, client, interface library, script engine | GPL-2.0 |
| [Quake3e](https://github.com/ec-/Quake3e) | commit `dec793d` | Vulkan renderer (`renderervk`) | GPL-2.0 |
| [SDL](https://github.com/libsdl-org/SDL) | 3.4.20 | Windows, input, audio devices | zlib |
| [zlib](https://github.com/madler/zlib) | 1.3.2 | `pk3` decompression | zlib |
| [minimp3](https://github.com/lieff/minimp3) | `ea99364` | MP3 music and speech | CC0 |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) | 1.4.363 | Vulkan API headers | Apache-2.0 or MIT |
| [OpenAL Soft](https://openal-soft.org) | 1.25.2 | Headers; the library loads at run time | LGPL (library) |

Every copy is pinned by SHA-256 tree hash in [docs/UPSTREAM.md](docs/UPSTREAM.md), and `scripts/vendor-hash.sh --check` fails the audit if a single vendored file changes.

---

## Roadmap and progress

The port was planned in ten phases, 0 to 9; phase 9 closed with version 1.0.0, and the last items left open in the plan were closed on 9 December 2026 with version 1.0.5. Each phase has its own test suite (T*n*), a code audit checklist (A*n*) and the ten standard audit items (S1 to S10: warnings, static analysis, sanitizers, 64-bit safety, fuzzing, licences and more). A phase closes only when its gate passes, and its record is kept in `docs/audit-phaseN.md`.

```mermaid
gantt
    title Open-F.A.K.K.2 phases (2026)
    dateFormat YYYY-MM-DD
    axisFormat %d %b
    section Foundations
    0 Scaffold - app shell, format library, tests     :done, p0, 2026-11-16, 2d
    1 Engine core - openmohaa fork, headless engine   :done, p1, 2026-11-17, 1d
    2 Every asset format, SDL 3, CMake, Windows, Linux :done, p2, 2026-11-18, 6d
    section Game
    3 Ritual's game code at 64-bit                     :done, p3, 2026-11-23, 1d
    4 Server plays the game headless                   :done, p4, 2026-11-24, 1d
    section Presentation
    5 Renderer - Vulkan and Metal                      :done, p5, 2026-11-24, 1d
    6 Client, input and interface                      :done, p6, 2026-11-25, 1d
    7 Sound - OpenAL Soft and PHASE                    :done, p7, 2026-11-26, 5d
    section Release
    8 Campaign parity                                  :done, p8, 2026-11-30, 2d
    9 macOS release (1.0.0)                            :done, p9, 2026-12-01, 1d
```

| Phase | Gate | What it delivered |
| --- | --- | --- |
| 0 | 17 Nov 2026 | App shell, the bounds-checked format library, the asset tool, the test harness and audit scripts |
| 1 | 17 Nov 2026 | The engine core forked from openmohaa (`fakkengine`) and the headless engine `fakkded` |
| 2 | 23 Nov 2026 | A reader for every asset type in the retail data; SDL 3; CMake presets; Windows and Linux builds |
| 3 | 23 Nov 2026 | Ritual's `fgame` and `cgame` ported to 64-bit and tested against a mock engine |
| 4 | 24 Nov 2026 | Ritual's game interface in the server: every map spawns and runs, levels change, saves load (retail saves included), replays are deterministic |
| 5 | 24 Nov 2026 | The renderer: Quake3e's Vulkan back end, a native Metal back end, Ritual's features on a shared front end |
| 6 | 25 Nov 2026 | The client, SDL 3 input, the menus and HUD; the game is playable |
| 7 | 30 Nov 2026 | Sound: the mixer core, OpenAL Soft and PHASE back ends, music streaming, lip-sync, reverb and wall occlusion |
| 8 | 1 Dec 2026 | Campaign parity: the 38-step campaign walked through each level's own exit, 60 save points, six languages, the community 1.4 content, a two-hour soak without a crash, and the speed budget on every map |
| 9 | 1 Dec 2026 | Version 1.0.0, source only: a self-contained Mac app from one build script, first-start checks of the game data, a session log and symbolicated crash reports, the build number and commit in the version, the player guide |

```mermaid
xychart-beta
    title "Commits per phase"
    x-axis ["P0", "P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8", "P9"]
    y-axis "Commits" 0 --> 35
    bar [4, 18, 15, 32, 13, 15, 12, 2, 15, 11]
```

<sub>Phase 7's work landed as two large commits. Phase 8 counts the play-testing fixes made after that gate (vertical sync, quick save keys, model shadows, PHASE doors and more) and the campaign suite.</sub>

---

## The renderer

<p align="center">
  <img src="docs/readme/port-swipe-beam.jpg" alt="Sword swipe and beam effects, before and after" width="100%">
</p>
<p align="center"><sub>Ritual's sword swipe and beam effects in the port, checked frame by frame against the retail game.</sub></p>

The renderer is split at a back-end seam, `engine/renderer/rb_api.h`:

* **The front end** (`engine/renderer`) is Quake3e's Vulkan renderer, with Ritual's features ported over from openmohaa's: skeletal TIKI models, Ghost sprites and beams, sword swipes, the sky portal, fog, model shadows and F.A.K.K.2's shader keywords. BSP version 12 maps load through `engine/formats`.
* **The Vulkan back end** (`engine/renderer_vk`) is Quake3e's, unchanged in design. Its 74 SPIR-V shader modules are built from source by `cmake/spirv.cmake` and validated with `spirv-val`. It runs natively on Windows and Linux, and on macOS through MoltenVK.
* **The Metal back end** (`engine/renderer_mtl`) is written for the port. It draws the same geometry with the same pipelines, converts Vulkan's descriptor sets to Metal argument indices from a generated binding table, flips clip-space Y, and runs the gamma pass into the drawable. It is the default on macOS (`r_renderer metal`).

Suite T5 renders every retail map with both back ends at a fixed 1280×720 and compares the images:

```mermaid
pie showData
    title Metal vs. Vulkan, retail maps
    "Byte-identical frames" : 70
    "Small differences" : 11
```

<table>
  <tr>
    <td width="50%"><img src="docs/readme/port-hud.jpg" alt="HUD with water and weapons"></td>
    <td width="50%"><img src="docs/readme/port-sword-swipe.png" alt="Sword swipe in Lander's Roost"></td>
  </tr>
  <tr>
    <td><sub>The HUD: health and water gauges, and the weapon in each hand.</sub></td>
    <td><sub>A sword swipe in Lander's Roost.</sub></td>
  </tr>
</table>

---

## Sound

The retail game used the Miles Sound System. The port has its own mixer core (`engine/sound`) with two interchangeable back ends behind `snd_backend_t`:

```mermaid
flowchart LR
    G["fgame / cgame<br/>sounds, music moods,<br/>dialogue"] --> CORE["engine/sound core<br/>channels, priorities,<br/>attenuation, streaming"]
    MUS[".mus soundtracks<br/>.mp3 / .wav"] --> DEC["engine/formats<br/>stream decoder<br/>(minimp3)"] --> CORE
    LIP[".lip files"] --> CORE
    CORE -->|"s_backend phase<br/>(macOS default)"| PH["Apple PHASE<br/>spatial audio, binaural,<br/>wall occlusion, reflections"]
    CORE -->|"s_backend openal"| AL["OpenAL Soft<br/>HRTF, EAX reverb"]
    CORE --> MOUTH["Lip-sync amplitudes<br/>to cgame"]
    BSP["Level geometry<br/>(opaque surfaces,<br/>16-unit grid)"] --> PH
```

| Measured in suite T7 | Result |
| --- | --- |
| Music tracks streamed end to end | 235, sample-identical to a whole decode, no underrun (OpenAL Soft) |
| Mood changes across every soundtrack | 297 over all 50 `.mus` files |
| Lip-sync files matched | 1,137 of 1,137 |
| Mouth movement vs. dialogue | correlation 0.81 to 0.98 on six lines in Julie's house |
| Scripted 10-second scene vs. a reference mixer | RMS error 0.73 |
| Attenuation | 5 minimum distances × 7 distances, all within 1% of the documented curve |
| Under water | high-frequency share falls from 0.30 to 0.025 |
| PHASE wall geometry | 12k to 30k triangles a level, about 2 ms to build, 0.1 ms a frame |
| Back-end switches | ten `snd_restart`s between PHASE and OpenAL Soft, music keeps playing, nothing leaks |

---

## Asset formats

Every asset type the engine reads has a bounds-checked reader in `engine/formats`, a page in [docs/formats](docs/formats/README.md) naming the Ritual header it comes from, unit tests, and a mutation fuzzer.

| Format | Extensions | What it holds |
| --- | --- | --- |
| [pk3](docs/formats/pk3.md) | `.pk3` | Zip archives holding all game data |
| [bsp](docs/formats/bsp.md) | `.bsp` | Maps, version 12: geometry, lightmaps, brushes, entities, terrain |
| [images](docs/formats/images.md) | `.ftx`, `.tga` | Ritual's texture format and Targa |
| [tan](docs/formats/tan.md) | `.tan` | Vertex-animated models (Ritual's MD3 successor) |
| [skeletal](docs/formats/skeletal.md) | `.skb`, `.ska` | Skeletal meshes and animations |
| [tiki](docs/formats/tiki.md) | `.tik`, `.cik` | Model definitions and Ritual's compiled caches |
| [shader](docs/formats/shader.md) | `.shader` | Surface shaders with F.A.K.K.2 keywords |
| [sound](docs/formats/sound.md) | `.wav`, `.mp3` | Effects, speech, music |
| [soundtrack](docs/formats/soundtrack.md) | `.mus` | Music moods and their tracks |
| [lipsync](docs/formats/lipsync.md) | `.lip` | Mouth amplitudes for dialogue |
| [sound-lists](docs/formats/sound-lists.md) | `.snd`, aliases | Sound aliases and their parameters |
| [urc](docs/formats/urc.md) | `.urc`, `.inc` | Menu and HUD layouts |
| [ritualfont](docs/formats/ritualfont.md) | `.RitualFont` | Bitmap fonts |
| [save](docs/formats/save.md) | `.sav`, `.spv`, `.ssv` | Save games, screenshots, save records |

`fakkassets verify` loads every file of every type above from a retail `fakk` folder and reports any that fail.

---

## Testing

### The oracle

There is no way to run Ritual's original engine beside the port, so the port is checked against what the original engine left behind:

* **The retail save games.** Each save records the state Ritual's code produced under the original engine: every object, script variable and player stat. Suite T4 loads each slot in `fakkded`, runs it and writes it back. `tests/oracle/retail-saves.txt` lists every object in each slot.
* **Ritual's compiled TIKI caches** (`.cik` in `pak0`) record the original engine's answers about animation order and bounds; the port's answers must match (`tests/oracle/tiki-queries.txt`).
* **The faults Ritual's own maps print** are reviewed and kept as goldens (`tests/oracle/map-problems.txt`), so a new message is a regression, not noise.
* **Footage of the retail game** is the reference for the renderer and for frame-by-frame effect checks.
* **The levels' own exits.** Suite T8 reads the campaign's order from the data: each level's `trigger_changelevel` brushes and the script threads of its closing cinematics. It walks all 38 steps, from the intro to the end credits, through the exit the game itself uses (`tests/unit/Campaign.h`).

### The suites

```mermaid
xychart-beta horizontal
    title "Unit test cases per suite (tests/unit)"
    x-axis ["Sound (T7)", "Renderer (T5)", "Engine core", "Client (T6)", "Pak", "Server (T4)", "Headers", "Filesystem", "Save format", "Memory", "Delta", "Models", "Audio", "Retail data", "Campaign (T8)", "TIKI", "Shaders", "Game data", "UI", "Geometry", "Retail saves", "Images", "Collision", "BSP", "Animation"]
    y-axis "Test cases" 0 --> 22
    bar [21, 21, 18, 16, 13, 11, 11, 8, 7, 7, 7, 6, 6, 5, 5, 4, 4, 4, 3, 3, 3, 3, 3, 3, 3]
```

```mermaid
xychart-beta
    title "Unit tests at each phase gate"
    x-axis ["P0", "P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8"]
    y-axis "Unit tests" 0 --> 220
    line [44, 82, 117, 115, 127, 146, 160, 191, 196]
```

On top of the unit tests: `fakkgametests` (20 tests) runs Ritual's game code against a mock engine, `fakkcgametests` (3) does the same for the client game, `fakkpmovereplay` checks that player movement is identical at `-O0` and `-O2`, an XCUITest drives the app shell, and two mutation fuzzers cover every format reader and the engine's network, text and pk3 parsers. Fuzzing at the phase 0 gate alone ran nearly 86 million inputs without a sanitizer report.

### The standard audit

| Item | What every phase gate checks |
| --- | --- |
| S1 | Debug and Release of every target: 0 errors, 0 warnings, warnings as errors |
| S2 | Clang static analyzer: 0 findings in project code |
| S3 | All tests under AddressSanitizer and UndefinedBehaviorSanitizer |
| S4 | 64-bit safety: no pointer-to-integer casts, sizes checked before use |
| S5 | Mutation fuzzing, 10 minutes per reader |
| S6 | Licences: SPDX headers, upstream notices kept, no retail data in the tree |
| S7 to S10 | Upstream manifest, untracked TODOs and platform code, documentation, performance |

---

## Changes to Ritual's code

Ritual's code is ported, not rewritten, and every change to what it does is logged in [docs/DEVIATIONS.md](docs/DEVIATIONS.md): 87 entries so far. Most fix crashes and undefined behaviour that 32-bit Windows let slide, or replace what the original engine did with its modern equivalent.

```mermaid
pie showData
    title Logged deviations by area (86)
    "Client and interface" : 21
    "Sound" : 15
    "Engine" : 11
    "Printed text" : 10
    "Renderer" : 10
    "Memory" : 9
    "Arithmetic" : 6
    "Saves" : 3
    "Build" : 1
```

---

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

The unit tests are portable C++ (`tests/unit/fakktest.h`); on macOS XCTest runs them, elsewhere the `fakktests` command does. Suite T4 (`ServerGameTests`) runs `fakkded` on the retail data with scripts of console commands; `fakktests ServerGameTests` runs it alone. Suites T5 (renderer), T6 (client), T7 (sound) and T8 (campaign) are the CTest tests `renderer`, `client`, `sound` and `campaign`. The game-module tests (suite T3) are `fakkgametests`, which links Ritual's fgame code to a mock engine (`tests/game`), and `fakkcgametests` for cgame. `FAKK2_BOOT_MAP` and `FAKK2_SAVE_SLOT` limit the map and save tests to one map or slot. The renderer's fly-through tests (T8.5's speed check among them) run only with `FAKK2_RUN_FLYTHROUGHS=1`, and the two-hour soak (T8.4, `scripts/soak.sh`) only with `FAKK2_RUN_SOAK=1`. The commands the tests drive the game with (`after`, `in_event`, `statehash`, `runframes` and the rest) answer only with `developer 1`. The UI test (T0.8) drives the app, so the first run asks for permission to control the computer and needs an unlocked screen.

Tests that read retail data look for `Heavy Metal - FAKK 2/fakk` beside this folder and are skipped when it is absent. Set `FAKK2_DATA_DIR` to use another location. Goldens are rewritten with `FAKK2_UPDATE_GOLDEN=1`; regenerate the save manifest after adding saves with:

```bash
build/macos/Debug/fakkassets saves "../Heavy Metal - FAKK 2/fakk" > tests/oracle/retail-saves.txt
```

---

## Tools

| Tool | What it does |
| --- | --- |
| `openfakk2`, `openfakk2.app` | The game |
| `fakkded` | The headless engine: plays the game with no window, for tests and debugging |
| `fakkview` | The renderer alone: loads a map and runs scripted camera paths (suite T5) |
| `fakkassets` | `census`, `verify` and `saves` over a `fakk` folder |
| `fakkpmovereplay` | Scripted player movement through Pmove at two optimisation levels |
| `fakksdlsmoke` | The SDL 3 smoke test |

```bash
build/macos/Debug/fakkassets verify "../Heavy Metal - FAKK 2/fakk"
```

`fakkded` plays the game without a client: `map <name>`, `savegame [slot]`, `loadgame [slot]`. For tests, `sv_manualframes 1` stops the clock so only `runframes <n>` advances the game, `sv_seed <n>` fixes the random seed, `replay_record` / `replay_play` record and replay the player's commands, and `statehash [verbose]` prints a hash of every entity, the player and the collision world.

```bash
FAKK2_DATA_DIR="../Heavy Metal - FAKK 2/fakk" build/macos/Debug/fakkded +set dedicated 1 +set sv_manualframes 1 +map training +runframes 600 +statehash +quit
```

The untouched openmohaa donor can be built and smoke-tested on its own (it still uses SDL2 from Homebrew: `brew install cmake ninja bison sdl2 openal-soft`):

```bash
./scripts/build-openmohaa.sh --smoke
```

---

## Repository layout

| Path | Contents |
| --- | --- |
| `app/macos`, `app/icon` | The macOS app shell, data-folder picker, the game's icon and `openfakk2.app`'s Info.plist |
| `engine/formats` | Bounds-checked readers for every retail asset type ([docs/formats](docs/formats/README.md)) |
| `engine/qcommon`, `engine/server`, `engine/sys`, `engine/null` | The forked engine core; `engine/sys/fakkded_main.c` and `openfakk2_main.c` are the programs |
| `engine/fakkcompat` | Ritual's game interface on the engine: import tables, TIKI queries by handle, aliases, sound lengths, lip-sync, the cgame seam |
| `engine/client` | The single-player client of a local server, with the renderer loader `cl_renderer.c` |
| `engine/uilib`, `engine/corepp`, `engine/script` | The interface library, its class system and script engine (from openmohaa) |
| `engine/renderer` | The renderer front end (Quake3e) with Ritual's features, and the back-end seam `rb_api.h` |
| `engine/renderer_vk`, `engine/renderer_mtl` | The Vulkan and Metal back ends |
| `engine/sound` | The sound core and the OpenAL Soft and PHASE back ends |
| `engine/sdl` | The SDL 3 platform layer: window, input, sound devices |
| `game` | Ritual's game code ported to 64-bit: `fgame`, `cgame` and shared code. The scripted part of the port replays with `scripts/port/run.sh --check` |
| `tools` | `fakkassets`, `fakkview`, `pmovereplay`, `sdlsmoke` |
| `tests/unit` | Suites T0 to T2 and T4 to T8 in portable C++ (`Campaign.h`: the campaign's order and exits) |
| `tests/game`, `tests/cgame` | Suite T3: Ritual's game code against a mock engine |
| `tests/oracle`, `tests/golden` | The retail save manifest, TIKI and map-problem goldens, reviewed reference results |
| `tests/fuzz`, `tests/ui` | Mutation fuzzers; the app-shell UI test |
| `CMakeLists.txt`, `CMakePresets.json`, `cmake/` | The build for every target on every system |
| `scripts` | Test, audit, fuzz, vendor-hash, fork-list and donor build scripts |
| `vendor` | Pristine copies, never edited; [docs/UPSTREAM.md](docs/UPSTREAM.md) pins them and lists every forked file |
| `docs` | Upstream manifest, deviations, format pages, phase audit records, profiles, and this README's images (`docs/readme`) |

---

## Gallery

<table>
  <tr>
    <td width="33%"><img src="docs/readme/press-1.jpg" alt="Press screenshot"></td>
    <td width="33%"><img src="docs/readme/press-2.jpg" alt="Press screenshot"></td>
    <td width="33%"><img src="docs/readme/press-3.jpg" alt="Press screenshot"></td>
  </tr>
  <tr>
    <td><img src="docs/readme/press-4.jpg" alt="Press screenshot"></td>
    <td><img src="docs/readme/press-5.jpg" alt="Press screenshot"></td>
    <td><img src="docs/readme/press-6.jpg" alt="Press screenshot"></td>
  </tr>
  <tr>
    <td><img src="docs/readme/shot-7.jpg" alt="Press screenshot"></td>
    <td><img src="docs/readme/fakkhouse-cinematic.jpg" alt="Julie on a hill above the landscape"></td>
    <td><img src="docs/readme/pm-happy-mask.png" alt="Julie fighting the Happy Mask Hourde"></td>
  </tr>
  <tr>
    <td><img src="docs/readme/pm-hm2000-scene.png" alt="Heavy Metal 2000: Julie and Germaine"></td>
    <td><img src="docs/readme/orb-wallpaper.jpg" alt="Heavy Metal F.A.K.K.2 wallpaper"></td>
    <td><img src="docs/readme/royo-wallpaper.jpg" alt="Luis Royo wallpaper"></td>
  </tr>
</table>

---

## Credits and licence

**Heavy Metal: F.A.K.K.2** was made by **Ritual Entertainment** and published by Gathering of Developers in 2000. *Heavy Metal*, Julie and the F.A.K.K.² universe come from Kevin Eastman, Simon Bisley and *Heavy Metal* magazine. This project is a fan port; it is not affiliated with or endorsed by any of them, and it includes none of the game's data.

The engine stands on the work of **id Software** (the Quake III Arena engine, released under the GPL), the **openmohaa** team, the **Quake3e** contributors and the authors of SDL, zlib, minimp3 and OpenAL Soft.

**Images** in this README are Ritual Entertainment's press screenshots, wallpapers and concept art; artwork by Luis Royo; stills from *Heavy Metal 2000*; frames from Ritual's 1999 trailer; illustrations from Scott Alden's [Gamasutra postmortem](https://web.archive.org/web/2001/http://www.gamasutra.com/features/20001220/alden_01.htm) (20 December 2000) and graphics from ritual.com, both as kept by the [Internet Archive](https://web.archive.org/web/20000304014643/http://www.ritual.com/); and screenshots of this port. They belong to their owners and are shown here to document the game's history.

**Licence.** New code is GPL-2.0-or-later ([COPYING](COPYING)). Files forked from openmohaa, Quake3e and ioquake3 keep their upstream GPL notices (minizip keeps its zlib-style licence). Ritual's game source, in `vendor/ritual` and under `game/`, stays under Ritual's licence ([game/LICENSE-ritual.md](game/LICENSE-ritual.md)) and keeps its original headers.

**Source only.** No built program is distributed: whether a binary that combines the GPL engine with Ritual's game code may be passed on was answered no, so each player builds their own copy (`scripts/build-app.sh`; see [docs/PLAYING.md](docs/PLAYING.md)). Releases carry the source archive alone, and neither the source nor the app holds any of the game's data.

Plan, phases, test suites, audit checklists and the bug tracker: [design doc](https://claude.ai/artifact/TT7XQojU2mSuLu3HRN3Fkk).
