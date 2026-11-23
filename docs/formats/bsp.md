# BSP maps (version 12)

**Source:** Ritual's `qcommon/qfiles.h` (`dheader_t` with ident "FAKK", version 12, 20 lumps; `dshader_t`, `dsurface_t`, `dleaf_t`, `dbrushside_t` and the light lumps), and the map compiler's output in `fakk2-master`.

**Layout.** A 172-byte header: ident, version, checksum, then 20 offset/length pairs. Lumps: shaders (76 bytes), planes, lightmaps (128×128×3 pages), surfaces, draw verts, draw indexes, leaf brushes, leaf surfaces, leafs (48), nodes, brush sides (8: plane, shader), brushes, fogs, models, entity text, visibility (cluster count, row size, bits), light grid, entity lights (56), entity-light visibility, light definitions (52).

**Checks.** Every lump length is a whole number of records and within its `kBspMax*` limit (from `qfiles.h`); every cross-lump index (shader, plane, child node, leaf range, brush side range, vertex and index ranges, fog, lightmap page, cluster, area, light definition) is in range, with -1 allowed where the format uses it. The engine's clip model has a FAKK path (`CM_LoadMapFAKK`) that widens the FAKK records to openmohaa's and runs the same checks.

**Retail data.** 49 maps load; so do the 32 example maps compiled with Ritual's tools. Collision is checked with 1,000 seeded traces per example map against a brute-force tracer (`tests/golden/collision-traces.txt`).
