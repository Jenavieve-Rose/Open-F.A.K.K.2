// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - shader scripts (chunk 2.7).
//
// Grammar and keywords: "Quake 3: Arena Shader Manual with FAKK2 Additions"
// (fakk2-master/docs/shader_manual_new.doc). The vocabulary below is the one
// the retail renderer recognises: every keyword and enumerated value used by
// the retail scripts appears among fakk2.exe's strings, except the one line
// listed in tests/golden/shader-report.txt. Lines starting with q3map or qer
// are for the map compiler and editor; the renderer skipped them, and so do
// we (they are kept for the editor image).
//
// `if <0|1|mtex|no_mtex>` ... `endif` blocks are kept: each stage and
// general line records the condition it sits under, so a renderer can pick
// the multi-texture or single-texture path.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace fakk {

constexpr size_t kShaderMaxStages     = 8;   // MAX_SHADER_STAGES
constexpr size_t kShaderMaxAnimFrames = 64;  // MAX_IMAGE_ANIMATIONS (openmohaa; retail scripts use up to 47)
constexpr size_t kShaderMaxDeforms    = 3;   // MAX_SHADER_DEFORMS
constexpr size_t kShaderMaxTcMods     = 4;   // TR_MAX_TEXMODS
constexpr size_t kShaderMaxPerFile    = 4096;

struct ShaderLine {
    std::vector<std::string> args;      // args[0] is the keyword, as written
    std::string              condition; // "", "0", "1", "mtex" or "no_mtex"
    int32_t                  line = 0;
};

struct ShaderStage {
    std::vector<std::string> textures;  // map, clampmap or animmap frames; "$lightmap" and "$whiteimage" are built in
    bool                     clamp = false;
    float                    animFrequency = 0;
    std::vector<ShaderLine>  lines;     // every keyword of the stage, map included
    std::string              condition;
    int32_t                  line = 0;
};

struct ShaderDef {
    std::string              name;
    std::string              file;
    int32_t                  line = 0;
    std::string              editorImage; // qer_editorimage
    std::vector<std::string> surfaceParms;
    std::vector<ShaderLine>  general;     // every general keyword line
    std::vector<ShaderStage> stages;
};

struct ShaderProblem {
    std::string file;
    int32_t     line = 0;
    std::string message;
};

struct ShaderFile {
    std::vector<ShaderDef>     shaders;
    std::vector<ShaderProblem> unknown; // keywords or values the renderer would not recognise
};

// Parses one .shader file. Syntax errors (unbalanced braces, a stage nested
// in a stage, a limit exceeded) fail; unknown keywords are reported.
bool ParseShaderFile(const std::string &name, const std::string &text, ShaderFile &out, std::string *error);

// The shaders of every script, by lower-case name. The first definition of
// a name wins, as in Quake III's shader text search; later ones are listed.
struct ShaderLibrary {
    std::map<std::string, ShaderDef>  byName;
    std::vector<ShaderProblem>        duplicates;
    std::vector<ShaderProblem>        unknown;

    const ShaderDef *find(const std::string &name) const;
};

using ShaderFileReader = std::function<bool(const std::string &path, std::string &text)>;

bool LoadShaderLibrary(const std::vector<std::string> &scripts, const ShaderFileReader &reader, ShaderLibrary &out,
                       std::string *error);

// How the renderer would find an image for a texture reference: the name as
// given, then with .ftx, then with .tga (FAKK2 ships converted textures as
// .ftx). `exists` answers whether a game path is in the data. Returns the
// path found, or "" when none is.
std::string ResolveTexture(const std::string &reference, const std::function<bool(const std::string &)> &exists);

// A shader name used by a map or model resolves when a script defines it or
// an image of that name exists.
bool ShaderResolves(const ShaderLibrary &library, const std::string &name,
                    const std::function<bool(const std::string &)> &exists);

} // namespace fakk
