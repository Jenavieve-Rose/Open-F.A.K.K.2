# Menu layouts (.urc)

**Source:** `UILayout::ProcessCommands` in `fakk2.exe` (the same loader survives in openmohaa's `code/uilib/uilayout.cpp`); `fakk2-master/docs/GUI Documentation.doc`. The command vocabulary is the UI event table among `fakk2.exe`'s strings (each event's name, argument names and description), and the widget classes are the executable's `UI*` classes.

**Grammar.** `menu <name> <width> <height> <direction> [<motion time>]`; container commands (`bgfill`, `fullscreen`, `fadein`, ...); `include <file>` (processed in place) and `postinclude <file>` (after this file); `resource <Class> { <command> [args] ... }`; `end.` stops the file. Each command takes the rest of its line. An unknown class stopped the file; a command no widget accepted was skipped.

**Checks.** Include depth ≤ 8, widgets ≤ 1,024, commands ≤ 256 per widget, arguments ≤ 32; a resource without its block or left open fails.

**Retail data.** 53 menus load. Every shader, sound, alias and font they name resolves; one `alpha` command (in `ui/emitter2.urc`) no widget accepts is reviewed in `tests/golden/ui-report.txt`.
