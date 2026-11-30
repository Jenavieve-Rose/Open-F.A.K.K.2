/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - the port's changes to FAKK2's option menus.
 *
 * The retail Video/Audio and Advanced Options menus (ui/options.urc,
 * ui/advancedoptions.urc) offer settings of a 2000-era OpenGL and Miles
 * engine: colour depth, texture bits, 3dfx drivers, EAX/A3D. The port edits
 * the menu text as it loads, so no menu file of Ritual's (or of a fan patch
 * that replaces them) is shipped or needs changing: obsolete settings go,
 * and the renderer (Metal/Vulkan), anti-aliasing, anisotropic filtering and
 * the sound back end (PHASE/OpenAL Soft) take their places. The resolution
 * list offers the display's own modes and borderless full screen. The main
 * and quit menus show the port's version where retail showed "1.4". */
#pragma once

#include <string>
#include <utility>
#include <vector>

struct menuPatchOptions_t {
    bool metal = false; // the Metal renderer exists (macOS)
    bool phase = false; // the PHASE sound back end was built (macOS)
    // the display's full-screen sizes in points, largest first
    std::vector<std::pair<int, int>> resolutions;
    // what the main and quit menus show in their top right corner, in place
    // of the retail "1.4" ("" leaves it)
    std::string version;
};

/* Edits the text of menu file `filename` in place; returns true when it
 * changed. Menus other than those above, and widgets that are not found,
 * are left alone. Plain C++ with no engine calls, so the tests drive it. */
bool CL_PatchMenuSource(const char *filename, std::string &text, const menuPatchOptions_t &options);

/* The options for this machine (cl_ui.cpp): the back ends built and the
 * display's modes. */
void CL_GetMenuPatchOptions(menuPatchOptions_t &options);

/* What the resolution menu shows for the current settings: "desktop" for
 * borderless full screen, else "<width>x<height>" (ui_resolution). */
std::string CL_ResolutionName(bool borderless, int width, int height);
