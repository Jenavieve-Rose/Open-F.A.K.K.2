# Playing Open-F.A.K.K.2 on a Mac

Open-F.A.K.K.2 runs Heavy Metal: F.A.K.K.2 natively on Apple Silicon Macs. It is released as **source only**: you build your own copy on your own Mac with one script, and play it with the game data from your own copy of F.A.K.K.2. No game data and no ready-made app are distributed (see [Licence](#licence)).

## What you need

| | |
| --- | --- |
| Mac | Apple Silicon (M1 or later), macOS 14 or later |
| Xcode | From the App Store; the script needs its Metal shader compiler. If it says the compiler is missing, run `xcodebuild -downloadComponent MetalToolchain` |
| Homebrew | From [brew.sh](https://brew.sh); the script installs the build tools and libraries it needs from there |
| The game | Your own F.A.K.K.2 installation: the `fakk` folder with `pak0.pk3` and `pak1.pk3`. Version 1.02 is what the port is tested with. A Windows install copied over, or one inside CrossOver or Wine, works |
| Disk | About 2 GB for the build; the game's copy takes no extra space on the same APFS disk, about 800 MB otherwise |

## Build and install

```bash
git clone https://github.com/Jenavieve-Rose/Open-F.A.K.K.2.git
```

```bash
cd Open-F.A.K.K.2
```

```bash
scripts/build-app.sh --install-deps
```

The script checks your Mac, installs any missing Homebrew packages, builds the game (a few minutes the first time), and opens the build folder in Finder with `Open-F.A.K.K.2.app` selected. Drag it to your Applications folder, or anywhere you like; the script never puts anything there itself. To update, build again and replace your copy (quit the game first); saves and settings are kept. `--no-open` builds without opening Finder.

## First start

Open the app. On its first start it looks for your F.A.K.K.2 installation in the usual places (beside the app, the Applications folders, `~/Games`, CrossOver bottles, `~/.wine`) and asks you to choose the folder if it finds none. Choose the installation folder or its `fakk` folder.

It then checks the installation:

- An installation without both `pak0.pk3` and `pak1.pk3`, or with a pak that is not a real pk3 (zip) file, is refused; the message names the file. Copy it again from your disc or download.
- When the copy cannot be made instantly (the installation is on another disk), it checks for free space first.

It copies every `.pk3` in your `fakk` folder and in the folders inside it (the language folders, `bin` and any others, keeping their layout) into its own folder, and plays from that copy from then on. Paks you add to your installation later are copied in on the next start. Your installation is never changed. The game does not use your installation's `default.cfg`: on the first start it writes its own, with the standard controls, the highest picture settings, Metal and PHASE, and excessive violence on. Change any of them in the options menus.

After a crash, the next start asks whether to use safe video settings. Answer No unless the crash came from a video setting.

## Where your files are

| What | Where |
| --- | --- |
| The app | Wherever you moved it; built in `build/macos-app/Open-F.A.K.K.2.app` |
| The game's copy of the data | `~/Library/Application Support/Open-F.A.K.K.2/Game/fakk` |
| Saves | `~/Library/Application Support/Open-F.A.K.K.2/fakk/save` |
| Settings | `~/Library/Application Support/Open-F.A.K.K.2/fakk/config.cfg` |
| Screenshots | `~/Library/Application Support/Open-F.A.K.K.2/fakk/screenshots` |
| Log of the last session (and the five before) | `~/Library/Logs/Open-F.A.K.K.2/openfakk2.log` |
| Crash reports (written by macOS) | `~/Library/Logs/DiagnosticReports/openfakk2-*.ips` |
| Debug symbols of your last ten builds | `~/Library/Application Support/Open-F.A.K.K.2/dSYMs` |

Saves from the retail game load in Open-F.A.K.K.2: copy them into the `save` folder.

To point the game at a different installation, delete the `Game` folder; the next start sets it up again.

## Updating

```bash
git pull
```

```bash
scripts/build-app.sh
```

Building again replaces the app and keeps your saves, settings and the game's copy of the data.

## Keys and settings

| | Mac | Retail (Windows) |
| --- | --- | --- |
| Quick save | Cmd+S, or Fn+F6 | F6 |
| Quick load | Cmd+L, or Fn+F9 | F9 |
| Full screen on and off | Cmd+Return | |
| Console | ` (the key left of 1) | ` |

With the Mac's top row set to media keys (the default), macOS takes F6 and F9 for itself unless Fn is held; hence Cmd+S and Cmd+L.

The game's Options menus hold the display settings (resolution, full screen or window, picture quality, vertical sync), the controls, and the sound settings. A few more are console settings:

| Setting | Default | Choices |
| --- | --- | --- |
| `r_renderer` | `metal` | `metal`, `vulkan` (through MoltenVK) |
| `s_backend` | `phase` (Apple's spatial audio) | `phase`, `openal` (OpenAL Soft) |
| `com_maxfps` | 120 | any frame rate |
| `fs_language` | the `fakk` folder's own language | `enu`, `deu`, `fra`, `esp`, `ita`, `rus` (a language folder of your installation) |

`fs_language` is read at start-up, then kept: start the game once with it, for example `open -a Open-F.A.K.K.2 --args +set fs_language deu`.

## How it differs from the original

- It is a native 64-bit Apple Silicon program with Metal graphics and PHASE sound; graphics quality starts at the highest setting, with vertical sync on.
- The frame rate is capped at 120 by default (`com_maxfps`).
- macOS gives it Game Mode in full screen.
- The menus show the port's version (for example "1.0.0") where retail showed "1.4".
- Places where Ritual's code relied on undefined behaviour of the 2000-era compiler and CPU now do one defined thing. Each change is listed in [DEVIATIONS.md](DEVIATIONS.md); a player should not notice them, apart from a few debug and error messages that print correctly now.

## Known problems

- **Memory use creeps up over long sessions** (about 70 MB over two hours of level changes). Quit and restart after a long session if the game slows down.
- **Some ambient sounds are too loud.** A few environment loops, such as the storm wind at the start of the map `cliff1`, play louder than the music, because they don't fade over distance.
- **Leaves on some plants and trees flicker.** Not yet reproduced; a report of where it happens helps.

## Reporting a problem

Attach `~/Library/Logs/Open-F.A.K.K.2/openfakk2.log`. It holds everything the console printed, and after a crash the signal and a backtrace. For a crash, also attach the newest `openfakk2-*.ips` from `~/Library/Logs/DiagnosticReports`. On the Mac that built the game, this turns it into function names, files and lines:

```bash
scripts/symbolicate.py ~/Library/Logs/DiagnosticReports/openfakk2-*.ips
```

The log and the crash report name your home folder in file paths; look them over before you share them.

## Removing it

Delete the app, then `~/Library/Application Support/Open-F.A.K.K.2` (this deletes your saves and the game's copy of the data) and `~/Library/Logs/Open-F.A.K.K.2`. Your F.A.K.K.2 installation is untouched.

## Licence

Open-F.A.K.K.2's engine is under the GNU GPL v2 ([COPYING](../COPYING)). The game code is Ritual Entertainment's, under Ritual's own terms ([game/LICENSE-ritual.md](../game/LICENSE-ritual.md)). The project's answer to whether a binary that combines the two may be distributed is no, so none is: the project publishes source only, and each player builds a copy for their own use. The app you build carries the licence texts of every library inside it, in `Contents/Resources/Licenses`. F.A.K.K.2's data stays yours: it is never part of the source or the app.
