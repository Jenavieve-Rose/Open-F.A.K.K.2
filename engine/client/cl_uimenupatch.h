/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - the port's changes to FAKK2's option menus.
 *
 * The retail Video/Audio and Advanced Options menus (ui/options.urc,
 * ui/advancedoptions.urc) offer settings of a 2000-era OpenGL and Miles
 * engine: colour depth, texture bits, 3dfx drivers, EAX/A3D. The port edits
 * the menu text as it loads, so no menu file of Ritual's (or of a fan patch
 * that replaces them) is shipped or needs changing: obsolete settings go,
 * and the renderer (Metal/Vulkan), anti-aliasing, anisotropic filtering and
 * the sound back end (PHASE/OpenAL Soft) take their places. */
#pragma once

#include <string>

struct menuPatchOptions_t {
    bool metal = false; // the Metal renderer exists (macOS)
    bool phase = false; // the PHASE sound back end was built (macOS)
};

/* Edits the text of menu file `filename` in place; returns true when it
 * changed. Menus other than the two above, and widgets that are not found,
 * are left alone. Plain C++ with no engine calls, so the tests drive it. */
bool CL_PatchMenuSource(const char *filename, std::string &text, const menuPatchOptions_t &options);
