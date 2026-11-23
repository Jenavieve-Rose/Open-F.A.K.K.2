# Shader scripts

**Source:** `fakk2-master/docs/shader_manual_new.doc` ("Quake 3: Arena Shader Manual with FAKK2 Additions"). The accepted vocabulary is the one the retail renderer recognised: each keyword and enumerated value appears among `fakk2.exe`'s strings.

**Grammar.** Name, `{`, general keywords (`surfaceparm`, `cull`, `deformVertexes`, `sort`, `fogparms`, `skyparms`, ...), stages in `{ }` (`map`, `clampmap`, `animMap`, `nextbundle`, `blendFunc`, `rgbGen`, `alphaGen`, `tcGen`, `tcMod`, `alphaFunc`, `depthFunc`, ...), `}`. FAKK2's `if <0|1|mtex|no_mtex>` ... `endif` blocks are kept per stage. `q3map_*` and `qer_*` lines belong to the compiler and editor.

**Resolution.** No shaderlist ships, so every `scripts/*.shader` loads; the first definition of a name wins (Quake III's text search). A texture reference resolves as written, then with `.ftx`, then with `.tga`. A shader name resolves to a script or an image.

**Checks.** Stages ≤ 8, animMap frames ≤ 64 (retail scripts use up to 47), shaders ≤ 4,096 per file; a stage inside a stage, an unclosed block or a stray `endif` fails. The renderer's deform and tcMod limits (3 and 4) are the renderer's to apply in phase 5.

**Retail data.** 63 files, 1,590 shaders. Four lines the renderer would not recognise, four unresolved map shaders, missing images and duplicates are reviewed in `tests/golden/shader-report.txt`.
