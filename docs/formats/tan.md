# TAN vertex-animated models (version 2)

**Source:** Ritual's `qcommon/qfiles.h`: `tikiHeader_t` (ident "TAN ", version 2), `tikiFrame_t`, `tikiSurface_t`, `tikiTag_t`, `tikiTagData_t`, and the `TIKI_*` limits.

**Layout.** A 176-byte header (name, frame, tag and surface counts, total time and delta, frame and surface offsets, 16 tag offsets, end offset). Frames are 68 bytes: bounds, scale, offset, delta, radius, frame time. Each tag holds a name and per-frame origin and axes. Each surface (104-byte header) holds triangles, a collapse map (each vertex collapses onto itself or a lower one), texture coordinates, and per frame per vertex three packed unsigned shorts and a latitude/longitude normal. Positions decode as `value × frame.scale + frame.offset`.

**Checks.** Frames 1..2048, tags ≤ 16, surfaces ≤ 32, vertices ≤ 1,200, triangles ≤ 4,096; every offset and range lies inside the end offset; triangle and collapse indexes are in range.

**Retail data.** 575 of 576 load and every decoded vertex sits inside its frame's stored bounds. `models/monster/spad/body/back/body_unhide.tan` is not a TAN file and no TIKI names it.
