// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - TIKI model definitions: the .tik text and the compiled
// .cik cache (chunk 2.6).
//
// The text grammar follows openmohaa's TIKI parser (code/tiki/tiki_parse.cpp)
// narrowed to the FAKK2 dialect measured on the retail files: `$include` and
// `$define` with `$name$` substitution; `setup` (scale, lod_scale, lod_bias,
// radius, origin, lightoffset, path, skelmodel, surface); `init` with server
// and client command blocks; and `animations`, each line an alias, a file and
// flags, optionally followed by server and client frame-command blocks.
// FAKK2 adds `+nodraw` and `-nodraw` on surface lines. Anything else is
// recorded as an unknown keyword rather than skipped silently.
//
// `path` is one model-wide value: the last one set, in any file of the
// include chain, applies to every later file name (resolving per file, as
// openmohaa does, leaves 19 more retail references missing). Inside a frame
// command block, `(` and `)` are passed through as commands at the current
// frame and the lines between them carry no frame number (the client's
// emitter definitions). The end of the file closes any open block, which
// fourteen retail files rely on; each is recorded as a warning.
//
// A .cik file is a 4-byte version (1) followed by Ritual's dtiki_t, its
// surfaces (dtikisurface_t), animation definitions (dtikianimdef_t) and
// commands (dtikicmd_t), as laid out in qfiles.h with 32-bit pointers.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace fakk {

// Frame numbers with a special meaning (openmohaa tiki_shared.h).
constexpr int32_t kTikiFrameLast  = -5;
constexpr int32_t kTikiFrameEnd   = -4;
constexpr int32_t kTikiFrameEntry = -3;
constexpr int32_t kTikiFrameExit  = -2;
constexpr int32_t kTikiFrameEvery = -1;
constexpr int32_t kTikiFrameFirst = 0;

// Limits (qfiles.h and openmohaa tiki_shared.h).
constexpr size_t kTikiMaxIncludeDepth  = 8;
constexpr size_t kTikiMaxAnims         = 4095; // MAX_TIKI_ALIASES
constexpr size_t kTikiMaxSurfaces      = 32;   // TIKI_MAX_SURFACES
constexpr size_t kTikiMaxSkins         = 4;    // MAX_TIKI_SKINS
constexpr size_t kTikiMaxCommands      = 128;  // TIKI_MAX_COMMANDS, per block
constexpr size_t kTikiMaxArgs          = 32;   // MAX_ARGS_PER_CMD
constexpr size_t kTikiMaxAliasLength   = 48;   // MAX_ANIMDEFNAME
constexpr size_t kTikiMaxPathLength    = 128;  // MAX_ANIMFULLNAME

// Surface flags (qfiles.h MDL_SURFACE_*).
constexpr int32_t kTikiSurfSkin1     = 1 << 0;
constexpr int32_t kTikiSurfSkin2     = 1 << 1;
constexpr int32_t kTikiSurfNoDraw    = 1 << 2;
constexpr int32_t kTikiSurfCrossfade = 1 << 6;
constexpr int32_t kTikiSurfNoDamage  = 1 << 7;
constexpr int32_t kTikiSurfNoMipmaps = 1 << 8;
constexpr int32_t kTikiSurfNoPicmip  = 1 << 9;

// Animation flags (qfiles.h MDL_ANIM_* plus the parser's own).
constexpr int32_t kTikiAnimDeltaDriven   = 1 << 0;
constexpr int32_t kTikiAnimDefaultAngles = 1 << 3;
constexpr int32_t kTikiAnimNoTimeCheck   = 1 << 4;
constexpr int32_t kTikiAnimDontRepeat    = 1 << 5;
constexpr int32_t kTikiAnimRandom        = 1 << 6;

struct TikiCommand {
    int32_t                  frame = kTikiFrameFirst; // init commands: kTikiFrameFirst
    std::vector<std::string> args;                    // args[0] is the command
    int32_t                  line  = 0;
};

constexpr size_t kTikiMaxEmitterCommands = 4096; // commands per block once ( ) groups are counted

struct TikiSurface {
    std::string              name;    // "all" applies to every surface
    std::vector<std::string> shaders; // one per skin; a name with a '.' is a texture path
    int32_t                  setFlags   = 0;
    int32_t                  clearFlags = 0;
    float                    damage     = 1;
};

struct TikiAnim {
    std::string              alias;
    std::string              file;       // resolved against `path`
    int32_t                  flags      = 0;
    float                    weight     = 1;
    int32_t                  crossblend = -1; // milliseconds; -1: default
    std::vector<TikiCommand> server;
    std::vector<TikiCommand> client;
};

struct TikiProblem {
    std::string file;
    int32_t     line = 0;
    std::string message;
};

struct TikiModel {
    std::string              name;
    float                    scale    = 1;
    float                    lodScale = 1;
    float                    lodBias  = 0;
    float                    radius   = 0;
    float                    origin[3]      = {0, 0, 0};
    float                    lightOffset[3] = {0, 0, 0};
    std::string              path;
    std::string              skelModel; // resolved; "" for vertex-animated models
    std::vector<TikiSurface> surfaces;
    std::vector<TikiCommand> initServer;
    std::vector<TikiCommand> initClient;
    std::vector<TikiAnim>    anims;
    std::vector<std::string> includes;  // every file pulled in by $include
    std::vector<TikiProblem> unknown;   // unknown keywords, flags and frame specifiers
    std::vector<TikiProblem> warnings;  // structure the retail parser tolerated (a block closed by the end of file)
};

// Returns a file's bytes by game path, or false.
using TikiFileReader = std::function<bool(const std::string &path, std::string &text)>;

// Parses `name` and everything it includes. Hard errors (unreadable file,
// bad syntax, a limit exceeded) fail; unknown keywords are collected in
// out.unknown and do not.
bool ParseTiki(const std::string &name, const TikiFileReader &reader, TikiModel &out, std::string *error);

// Whether a .tik "surface" line's name applies to a model surface: "all",
// the surface's own name (any case), or a name with a '*' after its first
// character, which takes every surface starting with the text before it
// (vmama_base.tik's "leg*", as retail's TIKI loader read it).
bool TikiSurfaceMatches(const std::string &pattern, const std::string &surface);

// ---------------------------------------------------------------------------
// .cik

struct CikCommand {
    int32_t                  frame = 0;
    std::vector<std::string> args;
};

struct CikSurface {
    std::string              name;
    std::vector<std::string> shaders;
    int32_t                  flags  = 0;
    float                    damage = 1;
};

struct CikAnim {
    std::string             alias;
    std::string             file;
    float                   weight    = 1;
    int32_t                 blendTime = 0;
    int32_t                 flags     = 0;
    std::vector<CikCommand> client;
    std::vector<CikCommand> server;
};

struct CikModel {
    std::string             name;
    int32_t                 numTags = 0;
    float                   loadScale = 1, lodScale = 1, lodBias = 0, radius = 0;
    float                   lightOffset[3] = {0, 0, 0}, loadOrigin[3] = {0, 0, 0};
    float                   mins[3] = {0, 0, 0}, maxs[3] = {0, 0, 0};
    std::string             skelName;
    std::vector<CikSurface> surfaces;
    std::vector<CikAnim>    anims;
    std::vector<CikCommand> initClient;
    std::vector<CikCommand> initServer;
};

bool LoadCik(const uint8_t *data, size_t size, CikModel &out, std::string *error);

} // namespace fakk
