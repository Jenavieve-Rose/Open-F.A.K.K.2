# File formats

One page per format the engine reads (audit item A2.4). Each names the Ritual header or document the layout comes from, what the loader in `engine/formats` checks, and what the retail data holds. The loaders read every byte through `fakk::ByteReader` (`engine/formats/include/fakk/bytes.h`), check every count against a named limit before allocating, and refuse an index that points outside its table.

| Page | Extensions | Loader | Tests |
| --- | --- | --- | --- |
| [pk3.md](pk3.md) | `.pk3` | `fakk/pak.h`, `fakk/gamedata.h` | T0 (PakTests, GameDataTests) |
| [bsp.md](bsp.md) | `.bsp` | `fakk/bsp.h`; the clip model in `engine/qcommon/cm_load.c` | T2.1, T2.2 |
| [images.md](images.md) | `.ftx`, `.tga` | `fakk/image.h`, `fakk/ftx.h` | T2.3 |
| [tan.md](tan.md) | `.tan` | `fakk/tan.h` | T2.4 |
| [skeletal.md](skeletal.md) | `.skb`, `.ska` | `fakk/skeletal.h` | T2.5, T2.6 |
| [tiki.md](tiki.md) | `.tik`, `.cik` | `fakk/tiki.h` | T2.7 |
| [shader.md](shader.md) | `.shader` | `fakk/shader.h` | T2.8 |
| [sound.md](sound.md) | `.wav`, `.mp3` | `fakk/audio.h` | T2.9 |
| [soundtrack.md](soundtrack.md) | `.mus` | `fakk/audio.h` | T2.9 |
| [lipsync.md](lipsync.md) | `.lip` | `fakk/audio.h` | T2.9 |
| [sound-lists.md](sound-lists.md) | `.snd`, alias lines | `fakk/audio.h` | T2.9 |
| [urc.md](urc.md) | `.urc`, `.inc` | `fakk/ui.h` | T2.10 |
| [ritualfont.md](ritualfont.md) | `.RitualFont` | `fakk/ui.h` | T2.10 |
| [save.md](save.md) | `.sav`, `.spv`, `.ssv` | `fakk/save.h` | T0.9 |

`fakkassets verify <fakk-dir>` loads every file of every type above. Game-code inputs (`.scr` scripts, `.st` state machines, `.cam` camera paths, `.pth` path nodes) are read by the game modules and arrive in phase 3.
