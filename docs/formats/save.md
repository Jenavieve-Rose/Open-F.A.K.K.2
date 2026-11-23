# Save games (.sav, .spv, .ssv)

**Source:** Ritual's `fgame/archive.cpp` (the Archiver, archive version 4, built without `ARCHIVE_USE_TYPES`) and `fgame/g_main.cpp` (`SAVEGAME_VERSION` 8, `PERSISTANT_VERSION` 1).

**Container (.sav, .spv).** `u32 "FAKK"`, `u32 version`, a string (u32 length, bytes), an i32 class-pointer count, then the body. Each object is `u32 type` (15 object, 21 entity), `u32 data size`, the class name, for an entity `i32 entnum` and `i32 spawnflags`, `i32 index`, then data. Field values inside an object are untyped, so the reader checks object framing and does not decode contents. A `.sav` holds the level globals, then the entities; a `.spv` the persistent player data.

**.ssv.** Written by the closed engine: 200 fixed bytes (map name at 72, slot name at 136, a count at 200), then a tail not yet decoded.

**Checks.** Every size and count lies inside the file; strings are at most 4,096 bytes; each object index lies in 1..class-pointer count and is used once.

**Role.** The retail saves are the behaviour oracle (design doc, section 8): `tests/oracle/retail-saves.txt` records every slot, and the ported game code must read them and write the same object sequence back.
