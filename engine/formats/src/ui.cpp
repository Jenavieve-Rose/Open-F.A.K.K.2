// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - menu layouts (.urc) and Ritual fonts (.RitualFont) (chunk 2.9).
#include "fakk/ui.h"

#include "fakk/script.h"
#include "util.h"

#include <cmath>
#include <cstdlib>

namespace fakk {

using detail::SetError;

namespace {

// The UI event table in fakk2.exe's strings: UIWidget, UIWidgetContainer,
// UILayout, UIButton(Base), UIListBox, UILabel, UIPulldownMenuContainer,
// UISlider, UIField, UIMultiLineEdit, UICheckBox, UIBindButton,
// UIFakkBindList and UIFakkLabel. Signals sent between widgets (names
// starting with _ and the *_changed / *_pressed / *_selected ones) are left
// out: a layout file never sends them.
const char *const kCommands[] = {
    // UIWidget
    "size", "rect", "name", "title", "font", "bgcolor", "fgcolor", "borderstyle", "bordercolor", "shader",
    "tileshader", "hovershader", "fadein", "clicksound", "stretch", "initdata", "direction", "align", "stuffcommand",
    "linkcvar", "noparentclip", "noparentadjust", "hidecommand", "showcommand", "ordernumber", "aliascache", "enable",
    "hide",
    // UIWidgetContainer and UILayout
    "bgfill", "fullscreen", "vidmode", "menu",
    // UIButton
    "hoversound",
    // UIListBox and UILabel
    "additem", "linkstring",
    // UIPulldownMenuContainer
    "addpopup", "menushader", "selmenushader", "popup_highlight_fgcolor", "popup_highlight_bgcolor",
    "highlight_fgcolor", "highlight_bgcolor", "popup_fgcolor", "popup_bgcolor",
    // UISlider
    "autoinc", "autodec", "setrange", "slidertype", "stepsize", "thumbshader", "leftshader", "rightshader",
    // UIField and UIMultiLineEdit
    "updatecvar", "edit",
    // UICheckBox
    "checked_command", "unchecked_command", "checked_shader", "unchecked_shader",
    // UIBindButton and UIFakkBindList
    "bindcommand", "filename",
    // UIFakkLabel
    "playerstat", "maxplayerstat", "itemstat", "invmodelrender", "statbar", "statbar_tileshader",
    "statbar_tileshader_flash", "statbar_shader", "statbar_shader_flash",
};

// UI<name> classes in fakk2.exe a layout can instantiate.
const char *const kClasses[] = {
    "Widget", "Label", "FakkLabel", "Button", "BindButton", "CheckBox", "Field", "List", "ListBox", "ListCtrl",
    "MultiLineEdit", "Slider", "PulldownMenuContainer", "FakkBindList", "FAKKLoadGameClass", "PickFileClass",
    "StatusBar", "VertScroll", "Console", "FloatingConsole", "FloatingWindow", "Notepad", "WidgetContainer",
};

constexpr size_t kUrcMaxBytes = 1u << 20;

struct Parser {
    const UrcFileReader &reader;
    UrcMenu             &out;
    std::string         *error;

    bool fail(const std::string &file, int32_t line, const std::string &message)
    {
        SetError(error, file + ":" + std::to_string(line) + ": " + message);
        return false;
    }

    bool command(const std::string &file, const ScriptToken &first, ScriptCursor &cursor, std::vector<UrcCommand> &into)
    {
        UrcCommand c;
        c.file = file;
        c.line = first.line;
        c.args.push_back(first.text);
        for (std::string &a : cursor.restOfLine()) {
            c.args.push_back(std::move(a));
        }
        if (c.args.size() > kUrcMaxArgs || into.size() == kUrcMaxCommands) {
            return fail(file, first.line, "too many commands or arguments");
        }
        if (!IsUrcCommand(c.args[0])) {
            out.unknown.push_back({file, first.line, "command " + c.args[0]});
        }
        into.push_back(std::move(c));
        return true;
    }

    bool load(const std::string &file, size_t depth)
    {
        if (depth > kUrcMaxIncludeDepth) {
            SetError(error, file + ": includes nest deeper than " + std::to_string(kUrcMaxIncludeDepth));
            return false;
        }
        std::string text;
        if (!reader(file, text)) {
            SetError(error, "couldn't load " + file);
            return false;
        }
        if (text.size() > kUrcMaxBytes) {
            SetError(error, file + ": larger than " + std::to_string(kUrcMaxBytes) + " bytes");
            return false;
        }
        out.includes.push_back(file);
        std::vector<ScriptToken> tokens;
        if (!Tokenize(text, tokens, error)) {
            return false;
        }
        ScriptCursor cursor(tokens);
        std::string  postinclude;
        while (!cursor.atEnd()) {
            const ScriptToken &t = cursor.next();
            if (!t.quoted && t.text == "end.") {
                break;
            }
            if (!t.quoted && t.text == "include") {
                const std::vector<std::string> args = cursor.restOfLine();
                if (!args.empty() && !load(args[0], depth + 1)) {
                    return false;
                }
            } else if (!t.quoted && t.text == "postinclude") {
                const std::vector<std::string> args = cursor.restOfLine();
                if (!args.empty()) {
                    postinclude = args[0];
                }
            } else if (!t.quoted && t.text == "resource") {
                if (cursor.atEnd()) {
                    return fail(file, t.line, "resource without a class");
                }
                UrcWidget widget;
                widget.className = cursor.next().text;
                widget.file      = file;
                widget.line      = t.line;
                if (!IsUrcWidgetClass(widget.className)) {
                    // The retail loader printed "Failed to find resource type" and stopped the file.
                    out.unknown.push_back({file, t.line, "resource type " + widget.className});
                    break;
                }
                if (cursor.atEnd() || cursor.peek().text != "{") {
                    return fail(file, t.line, "resource " + widget.className + " without a { block }");
                }
                cursor.next();
                bool closed = false;
                while (!cursor.atEnd()) {
                    const ScriptToken &c = cursor.next();
                    if (!c.quoted && c.text == "}") {
                        closed = true;
                        break;
                    }
                    if (!command(file, c, cursor, widget.commands)) {
                        return false;
                    }
                }
                if (!closed) {
                    return fail(file, t.line, "resource " + widget.className + " is not closed");
                }
                if (out.widgets.size() == kUrcMaxWidgets) {
                    return fail(file, t.line, "more than " + std::to_string(kUrcMaxWidgets) + " widgets");
                }
                out.widgets.push_back(std::move(widget));
            } else if (!t.quoted && EqualsNoCase(t.text, "menu")) {
                std::vector<std::string> args = cursor.restOfLine();
                if (args.size() < 3) {
                    return fail(file, t.line, "menu needs a name, a width and a height");
                }
                out.name       = args[0];
                out.width      = static_cast<float>(std::atof(args[1].c_str()));
                out.height     = static_cast<float>(std::atof(args[2].c_str()));
                out.direction  = args.size() > 3 ? args[3] : "";
                out.motionTime = args.size() > 4 ? static_cast<float>(std::atof(args[4].c_str())) : 0;
                if (!std::isfinite(out.width) || !std::isfinite(out.height) || out.width < 0 || out.height < 0) {
                    return fail(file, t.line, "menu size out of range");
                }
            } else if (!command(file, t, cursor, out.commands)) {
                return false;
            }
        }
        if (!postinclude.empty()) {
            return load(postinclude, depth + 1);
        }
        return true;
    }
};

bool ParseFloatStrict(const std::string &s, float &out)
{
    char        *end = nullptr;
    const double v   = std::strtod(s.c_str(), &end);
    if (s.empty() || *end != '\0' || !std::isfinite(v) || std::fabs(v) > 1e6) {
        return false;
    }
    out = static_cast<float>(v);
    return true;
}

} // namespace

const UrcCommand *UrcWidget::find(const std::string &command) const
{
    const UrcCommand *found = nullptr;
    for (const UrcCommand &c : commands) {
        if (EqualsNoCase(c.args[0], command)) {
            found = &c;
        }
    }
    return found;
}

bool IsUrcCommand(const std::string &command)
{
    for (const char *c : kCommands) {
        if (EqualsNoCase(command, c)) {
            return true;
        }
    }
    return false;
}

bool IsUrcWidgetClass(const std::string &className)
{
    for (const char *c : kClasses) {
        if (EqualsNoCase(className, c)) {
            return true;
        }
    }
    return false;
}

bool ParseUrc(const std::string &name, const UrcFileReader &reader, UrcMenu &out, std::string *error)
{
    out = UrcMenu{};
    Parser parser{reader, out, error};
    if (!parser.load(name, 0)) {
        return false;
    }
    if (out.name.empty()) {
        SetError(error, name + ": no menu line");
        return false;
    }
    return true;
}

bool LoadRitualFont(const std::string &text, RitualFont &out, std::string *error)
{
    out = RitualFont{};
    out.indirection.fill(-1);
    if (text.size() > kUrcMaxBytes) {
        SetError(error, "font: larger than " + std::to_string(kUrcMaxBytes) + " bytes");
        return false;
    }
    std::vector<ScriptToken> tokens;
    if (!Tokenize(text, tokens, error)) {
        return false;
    }
    ScriptCursor cursor(tokens);
    auto         expect = [&](const char *what) {
        if (cursor.atEnd() || cursor.peek().text != what) {
            SetError(error, std::string("font: expected '") + what + "' on line " + std::to_string(cursor.line()));
            return false;
        }
        cursor.next();
        return true;
    };
    auto number = [&](float &v) {
        if (cursor.atEnd() || !ParseFloatStrict(cursor.peek().text, v)) {
            SetError(error, "font: expected a number on line " + std::to_string(cursor.line()));
            return false;
        }
        cursor.next();
        return true;
    };
    bool indirections = false, locations = false;
    if (!expect("RitFont")) {
        return false;
    }
    while (!cursor.atEnd()) {
        const std::string keyword = cursor.next().text;
        if (EqualsNoCase(keyword, "height")) {
            if (!number(out.height)) {
                return false;
            }
        } else if (EqualsNoCase(keyword, "aspect")) {
            if (!number(out.aspect)) {
                return false;
            }
        } else if (EqualsNoCase(keyword, "indirections")) {
            if (!expect("{")) {
                return false;
            }
            for (size_t i = 0; i < 256; ++i) {
                float v = 0;
                if (!number(v)) {
                    return false;
                }
                if (v < -1 || v > 255 || v != std::floor(v)) {
                    SetError(error, "font: indirection " + std::to_string(i) + " is out of range");
                    return false;
                }
                out.indirection[i] = static_cast<int16_t>(v);
            }
            if (!expect("}")) {
                return false;
            }
            indirections = true;
        } else if (EqualsNoCase(keyword, "locations")) {
            if (out.aspect == 0) {
                SetError(error, "font: aspect must come before locations");
                return false;
            }
            if (!expect("{")) {
                return false;
            }
            for (FontGlyph &g : out.glyphs) {
                if (!expect("{") || !number(g.x) || !number(g.y) || !number(g.width) || !number(g.height)
                    || !expect("}")) {
                    return false;
                }
                if (g.x < 0 || g.y < 0 || g.width < 0 || g.height < 0) {
                    SetError(error, "font: a glyph has a negative rectangle");
                    return false;
                }
            }
            if (!expect("}")) {
                return false;
            }
            locations = true;
        } else {
            SetError(error, "font: unknown token '" + keyword + "'");
            return false;
        }
    }
    if (!indirections || !locations || !(out.height > 0) || !(out.aspect > 0)) {
        SetError(error, "font: missing height, aspect, indirections or locations");
        return false;
    }
    return true;
}

} // namespace fakk
