# Building Open-F.A.K.K.2 on Windows and Linux

The Mac is the platform Open-F.A.K.K.2 is made and play-tested on ([PLAYING.md](PLAYING.md)). Windows and Linux build from the same source with CMake, using Vulkan for graphics and OpenAL Soft for sound. There is no one-step script and no installer for them: you build with CMake and run the program from the build folder.

**How far each platform has been tried:**

| | |
| --- | --- |
| Windows x86_64 | Built with Visual Studio and run with retail data on an NVIDIA card; the tests that need the game's data pass. Not played through |
| Windows arm64 | Builds; not run |
| Linux x86_64 and arm64 | Build, and pass the tests that need no game data; not run with retail data |

Reports from either platform help: see [Reporting a problem](#reporting-a-problem).

Like the Mac version, this is **source only**: you build your own copy and play it with the data from your own copy of F.A.K.K.2.

## What you need

| | Windows | Linux |
| --- | --- | --- |
| Compiler | Visual Studio 2022 or later with **Desktop development with C++** (it includes CMake and Ninja) | clang, CMake 3.24 or later, Ninja |
| Shader tools | The [Vulkan SDK](https://vulkan.lunarg.com/sdk/home) (for `glslangValidator` and `spirv-val`) | `glslang-tools` and `spirv-tools` |
| Graphics driver | A Vulkan driver (current NVIDIA, AMD and Intel drivers include one) | The Vulkan loader and a driver (`libvulkan1`, plus `mesa-vulkan-drivers` or your GPU vendor's) |
| Sound | OpenAL Soft's `soft_oal.dll` (see [Sound](#sound)) | OpenAL Soft (`libopenal1`) |
| The game | Your own F.A.K.K.2 installation: the `fakk` folder with `pak0.pk3` and `pak1.pk3`. Version 1.02 is what the port is tested with | The same; a copy of a Windows install works |
| Disk | About 2 GB for the build | About 2 GB for the build |

SDL 3, zlib, the Vulkan headers and OpenAL Soft's headers come with the source; nothing else needs installing.

On Debian or Ubuntu, this installs everything the Linux build needs, along with SDL's X11, Wayland and audio development packages:

```bash
sudo apt install git cmake ninja-build clang glslang-tools spirv-tools libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev libegl-dev libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev libopenal1 libvulkan1 mesa-vulkan-drivers
```

Other distributions name these packages differently; `.github/workflows/ci.yml` is the list the project builds with.

## Build

### Windows

Open **Developer PowerShell for VS** for your architecture (x64, or arm64 on an arm64 PC), then:

```powershell
git clone https://github.com/Jenavieve-Rose/Open-F.A.K.K.2.git
cd Open-F.A.K.K.2
cmake --preset windows-x64
cmake --build --preset windows-x64-release
```

On an arm64 PC, use `windows-arm64` and `windows-arm64-release`. The game is built in `build\windows-x64\Release`: `openfakk2.exe` with the game modules `fgame.dll` and `cgame.dll` beside it. Keep the three together.

### Linux

```bash
git clone https://github.com/Jenavieve-Rose/Open-F.A.K.K.2.git
```

```bash
cd Open-F.A.K.K.2
```

```bash
cmake --preset linux-x64
```

```bash
cmake --build --preset linux-x64-release
```

On arm64, use `linux-arm64` and `linux-arm64-release`. The game is built in `build/linux-x64/Release`: `openfakk2` with the game modules `fgame.so` and `cgame.so` beside it. Keep the three together.

The presets also build the test programs. To build only the game, add `-DFAKK2_BUILD_TESTS=OFF` to the first `cmake` command.

## Sound

The game loads OpenAL Soft when it starts.

- **Windows:** download the binary release from [openal-soft.org](https://openal-soft.org/#download) and copy `bin\Win64\soft_oal.dll` beside `openfakk2.exe`. An `OpenAL32.dll` that OpenAL Soft installed system-wide works too. On an arm64 PC the DLL must be an arm64 build of OpenAL Soft.
- **Linux:** the `libopenal1` package (or your distribution's OpenAL Soft package).

## Run

Tell the game where your F.A.K.K.2 data is. There are three ways; use one.

1. **`FAKK2_DATA_DIR`** pointing at your `fakk` folder (the one holding `pak0.pk3`). The folder is read where it is.
2. **`+set fs_basepath`** with your installation folder (the one holding `fakk`).
3. **Copy your `fakk` folder** beside `openfakk2`.

Windows, from the repository folder:

```powershell
$env:FAKK2_DATA_DIR = "C:\Games\Heavy Metal FAKK2\fakk"
.\build\windows-x64\Release\openfakk2.exe
```

Linux, from the repository folder:

```bash
FAKK2_DATA_DIR="$HOME/games/fakk2/fakk" build/linux-x64/Release/openfakk2
```

Change the paths to where your installation is. Your installation is never changed: the game writes only in its own folders (below).

The game starts with Vulkan and OpenAL Soft. Open the console with ` (the key left of 1) to see the `[Vulkan]` and `[OpenAL Soft]` summaries of what each started with.

## Where your files are

| What | Windows | Linux |
| --- | --- | --- |
| Saves, settings, screenshots | `%APPDATA%\Open-F.A.K.K.2\fakk` | `Open-F.A.K.K.2` folders under `~/.config`, `~/.local/share` and `~/.local/state` (or the `XDG_` folders you set) |

`+set fs_homepath <folder>` keeps everything in one folder you choose instead. Saves from the retail game load in Open-F.A.K.K.2: copy them into the `save` folder.

## Updating

```bash
git pull
```

```bash
cmake --build --preset linux-x64-release
```

On Windows, run `git pull` and `cmake --build --preset windows-x64-release` in Developer PowerShell. Saves and settings are kept.

## Reporting a problem

Start the game with `+set logfile 1`; it then writes everything the console prints to `qconsole.log` in its own folder (see [Where your files are](#where-your-files-are)). Attach that file, and say which platform, CPU and graphics card you used. The log names your home folder in file paths; look it over before you share it.

## Licence

The same as on the Mac: the engine is under the GNU GPL v2 ([COPYING](../COPYING)), the game code is Ritual Entertainment's under Ritual's own terms ([game/LICENSE-ritual.md](../game/LICENSE-ritual.md)), and the project publishes source only. Each player builds a copy for their own use. F.A.K.K.2's data stays yours.
