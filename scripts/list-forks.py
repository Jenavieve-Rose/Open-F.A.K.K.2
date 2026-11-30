#!/usr/bin/env python3 -I
# SPDX-License-Identifier: GPL-2.0-or-later
# Prints the "Forked files" section of docs/UPSTREAM.md: every file under the
# forked engine folders with its upstream original and whether it changed.
#
#   scripts/list-forks.py            print the section (the engine core from
#                                    openmohaa, and the renderer from Quake3e)
#   scripts/list-forks.py --write    replace the section in docs/UPSTREAM.md
#   scripts/list-forks.py --check    exit 1 if docs/UPSTREAM.md is out of date
#
# Audit items A1.5 and A5.6 run --check.
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FORKED = ["client", "qcommon", "server", "sys", "null", "sdl"]
VENDOR = "vendor/openmohaa"
BEGIN, END = "<!-- forks:begin -->", "<!-- forks:end -->"

# Files imported in chunk 1.1 and removed since, with the reason.
REMOVED = {
    "qcommon/alias.c": "4.4: replaced by engine/fakkcompat/fc_alias.c, FAKK2's alias lists in Ritual's layout",
    "qcommon/alias.h": "4.4: Ritual's game/shared/alias.h is the one header",
    "qcommon/bg_compat.cpp": "1.7: MOHAA protocol shims, replaced by the FAKK2 structures",
    "qcommon/bg_compat.h": "1.7: MOHAA protocol shims, replaced by the FAKK2 structures",
    "qcommon/cm_trace_lbd.cpp": "1.7: MOHAA leaning trace, not in FAKK2",
    "qcommon/common_light.c": "1.7: duplicate of common.c for the MOHAA tools",
    "qcommon/json.h": "1.2: used only by the cURL update checker",
    "qcommon/json.hpp": "1.2: used only by the cURL update checker",
    "qcommon/localization.h": "1.2: MOHAA string localisation",
    "sys/sys_autoupdater.c": "1.2: cURL updater",
    "sys/sys_curl.c": "1.2: cURL updater",
    "sys/sys_curl.h": "1.2: cURL updater",
    "sys/sys_update_checker.cpp": "1.2: cURL updater",
    "sys/sys_update_checker.h": "1.2: cURL updater",
    "sys/win_localization.cpp": "1.2: MOHAA string localisation",
    "sys/win_localization.h": "1.2: MOHAA string localisation",
    "sdl/sdl_icon.h": "phase 1 audit: openmohaa window icon; the app bundle has its own",
    "sdl/sdl_snd.c": "7.1: Quake III's DMA sound output; engine/sound's back ends replaced it",
    "sys/con_win32.c": "phase 1 audit: Windows platform layer",
    "sys/new/sys_win32_new.c": "phase 1 audit: Windows platform layer",
    "sys/sys_win32.c": "phase 1 audit: Windows platform layer",
    "sys/win_bounds.cpp": "phase 1 audit: Windows platform layer",
    "sys/win_manifest.xml": "phase 1 audit: Windows platform layer",
    "sys/win_resource.h": "phase 1 audit: Windows platform layer",
    "sys/win_resource.rc": "phase 1 audit: Windows platform layer",
}


def upstream_of(rel):
    for candidate in (
        os.path.join(VENDOR, "code", rel),
        os.path.join(VENDOR, "code", "fgame", os.path.basename(rel)),
    ):
        if os.path.isfile(os.path.join(ROOT, candidate)):
            return candidate
    return None


def changed_lines(a, b):
    out = subprocess.run(["diff", "-u", a, b], cwd=ROOT, capture_output=True, text=True, errors="replace").stdout
    added = removed = 0
    for line in out.splitlines():
        if line.startswith("+") and not line.startswith("+++"):
            added += 1
        elif line.startswith("-") and not line.startswith("---"):
            removed += 1
    return added, removed


# The renderer (phase 5): engine/renderer and engine/renderer_vk come from
# Quake3e's code/renderervk; chunk 5.2 renamed two files when it cut the
# back-end interface, and tr_noise.c is openmohaa's renderercommon copy.
RENDERER_TOPS = ["renderer", "renderer_vk"]
QUAKE3E = "vendor/quake3e/code/renderervk"
RENDERER_RENAMES = {"renderer/tr_vbo.c": "vk_vbo.c", "renderer/tr_flares.c": "vk_flares.c"}
RENDERER_OTHER = {"renderer/tr_noise.c": "vendor/openmohaa/code/renderercommon/tr_noise.c"}


def renderer_upstream(rel):
    if rel in RENDERER_OTHER:
        return RENDERER_OTHER[rel]
    name = RENDERER_RENAMES.get(rel, rel.split("/", 1)[1])
    candidate = os.path.join(QUAKE3E, name)
    return candidate if os.path.isfile(os.path.join(ROOT, candidate)) else None


def renderer_section():
    rows = []
    for top in RENDERER_TOPS:
        for base, _, files in os.walk(os.path.join(ROOT, "engine", top)):
            for name in files:
                if name == ".DS_Store":
                    continue
                rel = os.path.relpath(os.path.join(base, name), os.path.join(ROOT, "engine"))
                src = renderer_upstream(rel)
                if src is None:
                    rows.append((rel, "—", "new", ""))
                    continue
                shown = "`" + src.replace("vendor/", "", 1) + "`"
                with open(os.path.join(ROOT, src), "rb") as f1, open(os.path.join(ROOT, "engine", rel), "rb") as f2:
                    same = f1.read() == f2.read()
                if same:
                    rows.append((rel, shown, "unchanged", ""))
                else:
                    added, removed = changed_lines(src, os.path.join("engine", rel))
                    rows.append((rel, shown, "modified", f"+{added} −{removed}"))
    lines = [
        "",
        "## Forked files: Quake3e renderer (phase 5)",
        "",
        "Chunk 5.2 copied Quake3e's Vulkan renderer (`code/renderervk` at the commit above) into `engine/renderer` "
        "(the front end, `tr_*.c`) and `engine/renderer_vk` (the back end, `vk.c`, and its GLSL), unifdef'd to the "
        "Vulkan build, and cut the back-end interface `engine/renderer/rb_api.h` at the seam: `vk_vbo.c` and "
        "`vk_flares.c` became the front end's `tr_vbo.c` and `tr_flares.c`. `tr_noise.c` is openmohaa's "
        "`code/renderercommon` copy. Ritual's FAKK2 features came from openmohaa's `renderergl1` as new files "
        "(`tr_fakk.c`, `tr_sprite.c`, `tr_tikidata.cpp`). The Metal back end, `engine/renderer_mtl`, is new; its "
        "shaders are generated from the same GLSL at build time (`cmake/msl.cmake`). Line counts are against the "
        "vendor copies; `git log -- engine/<path>` gives the reasons. Generated by `scripts/list-forks.py --write`.",
        "",
        "| File under `engine/` | Upstream file | Status | Lines changed |",
        "| --- | --- | --- | --- |",
    ]
    for rel, src, status, delta in sorted(rows):
        lines.append(f"| `{rel}` | {src} | {status} | {delta} |")
    for base, _, files in os.walk(os.path.join(ROOT, "engine", "renderer_mtl")):
        for name in sorted(files):
            if name != ".DS_Store":
                rel = os.path.relpath(os.path.join(base, name), os.path.join(ROOT, "engine"))
                lines.append(f"| `{rel}` | — | new | |")
    return lines


def section():
    rows = []
    for top in FORKED:
        for base, _, files in os.walk(os.path.join(ROOT, "engine", top)):
            for name in files:
                if name == ".DS_Store":
                    continue
                rel = os.path.relpath(os.path.join(base, name), os.path.join(ROOT, "engine"))
                src = upstream_of(rel)
                if src is None:
                    rows.append((rel, "—", "new", ""))
                    continue
                with open(os.path.join(ROOT, src), "rb") as f1, open(os.path.join(ROOT, "engine", rel), "rb") as f2:
                    same = f1.read() == f2.read()
                if same:
                    rows.append((rel, "`" + src[len(VENDOR) + 1:] + "`", "unchanged", ""))
                else:
                    added, removed = changed_lines(src, os.path.join("engine", rel))
                    rows.append((rel, "`" + src[len(VENDOR) + 1:] + "`", "modified", f"+{added} −{removed}"))
    lines = [
        BEGIN,
        "## Forked files: openmohaa engine core (phase 1)",
        "",
        "Chunk 1.1 copied `code/qcommon`, `code/server`, `code/sys`, `code/sdl` and `code/null` from the "
        "`vendor/openmohaa` snapshot above (openmohaa 0.83.0) into `engine/`, with `g_public.h` and `bg_public.h` "
        "from `code/fgame` as the interim game API; phase 4 replaced those two with Ritual's FAKK2 game interface "
        "(`game/fgame/g_public.h`, through `engine/fakkcompat`). Forked files keep their upstream licence notices "
        "(GPL-2.0-or-later; minizip under its zlib-style licence). Line counts are against the vendor copy; "
        "`git log -- engine/<path>` gives the reasons. Generated by `scripts/list-forks.py --write`.",
        "",
        "| File under `engine/` | Upstream file | Status | Lines changed |",
        "| --- | --- | --- | --- |",
    ]
    for rel, src, status, delta in sorted(rows):
        lines.append(f"| `{rel}` | {src} | {status} | {delta} |")
    lines += ["", "### Imported and then removed", "", "| File | Reason |", "| --- | --- |"]
    for rel in sorted(REMOVED):
        if os.path.exists(os.path.join(ROOT, "engine", rel)):
            continue
        lines.append(f"| `{rel}` | {REMOVED[rel]} |")
    lines += renderer_section()
    lines.append(END)
    return "\n".join(lines) + "\n"


def main():
    text = section()
    doc_path = os.path.join(ROOT, "docs", "UPSTREAM.md")
    mode = sys.argv[1] if len(sys.argv) > 1 else ""
    if mode == "":
        sys.stdout.write(text)
        return 0
    with open(doc_path, encoding="utf-8") as f:
        doc = f.read()
    if BEGIN in doc:
        start = doc.index(BEGIN)
        end = doc.index(END) + len(END) + 1
        new_doc = doc[:start] + text + doc[end:]
    else:
        new_doc = doc.rstrip("\n") + "\n\n" + text
    if mode == "--check":
        if new_doc != doc:
            print("docs/UPSTREAM.md forked-file list is out of date: run scripts/list-forks.py --write")
            return 1
        return 0
    if mode == "--write":
        with open(doc_path, "w", encoding="utf-8") as f:
            f.write(new_doc)
        return 0
    print("usage: list-forks.py [--write | --check]", file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())
