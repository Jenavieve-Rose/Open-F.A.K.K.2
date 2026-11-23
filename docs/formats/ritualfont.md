# Ritual fonts (.RitualFont)

**Source:** `R_LoadFont` in `fakk2.exe` (its strings name `fonts/%s.RitualFont` and `gfx/fonts/%s`); the same reader survives as `R_LoadFont_sgl` in openmohaa's `code/renderergl1/tr_font.cpp`.

**Layout.** Text: `RitFont`, `height <f>`, `aspect <f>`, `indirections { 256 glyph numbers, -1 for none }`, `locations { 256 × { x y width height } }` in pixels of a 256-wide page. `aspect` must come before `locations`. The page image is `gfx/fonts/<name>` (`.ftx` or `.tga`).

**Checks.** Exactly 256 indirections in -1..255 and 256 non-negative rectangles; height and aspect positive; any other token fails.

**Retail data.** 17 fonts load. Eleven have their page image only under `gfx/fonts/oldfonts/` (reviewed in `tests/golden/ui-report.txt`); the menus use none of them.
