// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - a TIKI model with everything it names loaded: the .tik,
// its skeleton (.skb) and one animation file per alias (.ska, or .tan for a
// vertex-animated model).
//
// The server (engine/fakkcompat, chunk 4.2) and the renderer (chunk 5.6)
// both load models through LoadTikiModel, so they agree on what retail
// agrees on: animations are numbered in alias order, an animation whose
// file does not load is left out, bounds enclose every frame plus the .tik
// origin, and surface flags and skin counts come from the "surface" lines.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "fakk/skeletal.h"
#include "fakk/tan.h"
#include "fakk/tiki.h"

namespace fakk {

struct TikiAnimData {
    std::unique_ptr<SkaAnim>  ska;
    std::unique_ptr<TanModel> tan;
    // The .tik server commands with "first", "last" and "end" resolved
    // against the frame count (openmohaa's TIKI_FixFrameNum).
    std::vector<TikiCommand> commands;
    // The client frame commands, resolved the same way (cgame's
    // Frame_Commands, chunk 6.1).
    std::vector<TikiCommand> clientCommands;

    int numFrames() const;
};

struct LoadedTiki {
    std::string               name;          // as asked for
    bool                      tiki = false;  // the .tik parsed
    TikiModel                 def;           // anims sorted by alias, unloadable ones removed
    bool                      skeletal = false;
    SkbModel                  skb;
    std::vector<TikiAnimData> anims;         // parallel to def.anims
    std::vector<std::string>  surfaces;      // the .skb surfaces, or the first .tan's
    std::vector<int32_t>      surfaceFlags;  // from the .tik "surface" lines
    std::vector<int32_t>      surfaceSkins;  // shaders given per surface (0: none)
    std::vector<std::string>  tags;          // the skeleton's bones, or the .tan tags
    float                     mins[3] = {0, 0, 0};
    float                     maxs[3] = {0, 0, 0};
};

using TikiLog = std::function<void(const std::string &message)>;

// Loads name (case and slashes as given; ".tik" models only: a brush model
// or sprite name leaves out.tiki false). reader reads any game file; log
// receives the problems a developer would want to see.
void LoadTikiModel(const std::string &name, const TikiFileReader &reader, LoadedTiki &out, const TikiLog &log);

} // namespace fakk
