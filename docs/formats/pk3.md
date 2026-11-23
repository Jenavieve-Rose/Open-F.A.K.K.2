# pk3 archives

**Source:** PKWARE's ZIP application note (local headers, central directory, end record). Ritual's engine read paks through Gilles Vollant's minizip (`engine/qcommon/unzip.c`); `engine/formats` has its own reader so tools and tests need no engine.

**Layout.** The end-of-central-directory record is found by scanning back over the comment (at most 65,535 bytes). Each central entry gives the method (0 stored, 8 deflate), CRC-32, sizes and the local header offset. The local header's name and extra lengths place the data.

**Checks.** Entry counts, name lengths and offsets are range-checked against the file; a deflated entry inflates to exactly its stated size and its CRC-32 must match. Names are case- and separator-folded (`key`) for lookups. `GameData` opens `pak*.pk3` in case-folded name order and the last pak holding a name wins, as the engine does.

**Retail data.** pak0, pak1, pak4 and pak5: 12,246 files. Language folders (`deu`, `fra`, ...) hold a `pak1.pk3` that overlays the base pak1 only.
