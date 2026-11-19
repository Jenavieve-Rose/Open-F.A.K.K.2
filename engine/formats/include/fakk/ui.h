// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - menu layouts (.urc) and Ritual fonts (.RitualFont) (chunk 2.9).
//
// URC grammar (UILayout::ProcessCommands; the same loader survives in
// openmohaa's uilib/uilayout.cpp):
//   menu <name> <width> <height> <direction> [<motion time>]
//   <container command> [args]            e.g. bgfill, fullscreen, fadein
//   include <file>                        processed in place
//   postinclude <file>                    processed after this file
//   resource <Class> { <command> [args] ... }
//   end.                                  stops the file
// Each command takes the rest of its line. A widget class is UI<Class> in
// fakk2.exe. The command vocabulary is the UI event table in fakk2.exe's
// strings (name, argument names, description); the retail loader silently
// skipped a command no widget accepted, and those are reported here.
//
// RitualFont (R_LoadFont_sgl, openmohaa renderergl1/tr_font.cpp):
//   RitFont
//   height <f>  aspect <f>
//   indirections { 256 glyph indexes, -1 for none }
//   locations { 256 x { x y width height } }      pixels in a 256-wide page
// The page image is gfx/fonts/<name>.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace fakk {

constexpr size_t kUrcMaxIncludeDepth = 8;
constexpr size_t kUrcMaxWidgets      = 1024;
constexpr size_t kUrcMaxCommands     = 256; // per widget, and at menu level
constexpr size_t kUrcMaxArgs         = 32;

struct UrcCommand {
    std::vector<std::string> args; // args[0] is the command
    std::string              file;
    int32_t                  line = 0;
};

struct UrcWidget {
    std::string             className; // as written
    std::vector<UrcCommand> commands;
    std::string             file;
    int32_t                 line = 0;

    // The last command of that name (later lines override earlier ones).
    const UrcCommand *find(const std::string &command) const;
};

struct UrcProblem {
    std::string file;
    int32_t     line = 0;
    std::string message;
};

struct UrcMenu {
    std::string              name;
    float                    width      = 0;
    float                    height     = 0;
    std::string              direction;  // from_top, from_bottom, from_left, from_right or anything (none)
    float                    motionTime = 0;
    std::vector<UrcCommand>  commands;   // container commands
    std::vector<UrcWidget>   widgets;
    std::vector<std::string> includes;   // every file read, include and postinclude
    std::vector<UrcProblem>  unknown;    // commands no widget accepts, unknown classes
};

using UrcFileReader = std::function<bool(const std::string &path, std::string &text)>;

// Hard errors: an unreadable file (the top one or an include), a resource
// without its block, a block left open, a limit exceeded.
bool ParseUrc(const std::string &name, const UrcFileReader &reader, UrcMenu &out, std::string *error);

// The UI event names and widget classes from fakk2.exe.
bool IsUrcCommand(const std::string &command);
bool IsUrcWidgetClass(const std::string &className);

struct FontGlyph {
    float x = 0, y = 0, width = 0, height = 0;
};

struct RitualFont {
    float                     height = 0;
    float                     aspect = 0;
    std::array<int16_t, 256>  indirection{}; // character -> glyph, or -1
    std::array<FontGlyph, 256> glyphs{};

    // The glyph a character draws, or nullptr.
    const FontGlyph *glyph(unsigned char c) const
    {
        return indirection[c] >= 0 ? &glyphs[static_cast<size_t>(indirection[c])] : nullptr;
    }
};

bool LoadRitualFont(const std::string &text, RitualFont &out, std::string *error);

} // namespace fakk
