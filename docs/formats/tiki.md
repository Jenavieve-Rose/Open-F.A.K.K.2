# TIKI model definitions (.tik) and caches (.cik)

**Source:** `fakk2-master/docs/TIKI Model System.doc`; the grammar as openmohaa's `code/tiki/tiki_parse.cpp` reads it; the compiled cache layout is Ritual's `qcommon/qfiles.h` (`dtiki_t`, `dtikisurface_t`, `dtikianimdef_t`, `dtikicmd_t`) with 32-bit pointers.

**Text.** `TIKI`, then `$include file`, `$define name value` (used as `$name$`), `setup { scale, lod_scale, lod_bias, radius, origin, lightoffset, path, skelmodel, surface <name> <flags | shader | damage | +nodraw | -nodraw> }`, `init { server { ... } client { ... } }` and `animations { alias file [flags] [{ server { frame command ... } client { ... } }] }`. Frame specifiers: a number, `start`/`first`, `end`/`last`, `every`, `exit`, `entry`/`enter`. `path` is one model-wide value across includes. Emitter groups `(` ... `)` pass through as commands. The end of the file closes open blocks (14 retail files rely on it; each is a reviewed warning).

**Cache.** A 4-byte version (1), then `dtiki_t`: name, counts, init command lists, surface offset, scales, light offset, origin, bounds, radius, skeleton name, and a table of animation offsets. Surface and animation offsets count from file offset 4; command argument offsets count from their animation.

**Checks.** Include depth ≤ 8, animations ≤ 4,095, surfaces ≤ 32, skins ≤ 4, commands ≤ 128 per block, arguments ≤ 32; unknown keywords are reported, not skipped.

**Retail data.** 853 .tik parse with no unknown keyword; 786 .cik load, and 774 of the 776 with a text twin list the same animations. Missing referenced files are reviewed in `tests/golden/tiki-report.txt`.
