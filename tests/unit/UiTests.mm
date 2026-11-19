// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - menu layouts and fonts (chunk 2.9, test T2.10).

#import "TestSupport.h"

#include "fakk/audio.h"
#include "fakk/gamedata.h"
#include "fakk/script.h"
#include "fakk/shader.h"
#include "fakk/ui.h"

#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace {

fakk::UrcFileReader MapReader(const std::map<std::string, std::string> &files)
{
    return [&files](const std::string &path, std::string &text) {
        auto it = files.find(path);
        if (it == files.end()) {
            return false;
        }
        text = it->second;
        return true;
    };
}

std::string FontText(const std::string &indirections, const std::string &glyph)
{
    std::string text = "RitFont\nheight 16\naspect 1\nindirections {\n" + indirections + "}\nlocations {\n";
    for (int i = 0; i < 256; ++i) {
        text += glyph + "\n";
    }
    return text + "}\n";
}

std::string Repeat(const std::string &s, int n)
{
    std::string out;
    for (int i = 0; i < n; ++i) {
        out += s;
    }
    return out;
}

} // namespace

@interface UiTests : XCTestCase
@end

@implementation UiTests

// T2.10: the 53 menus and 17 fonts load; what the menus name exists.
- (void)testEveryRetailMenuAndFontLoads
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(directory, data, &error), @"%s", error.c_str());
    auto reader = [&](const std::string &path, std::string &text) {
        const fakk::PakFile  *pak   = nullptr;
        const fakk::PakEntry *entry = data.find(path, &pak);
        std::vector<uint8_t>  bytes;
        if (!entry || !pak->read(*entry, bytes, nullptr)) {
            return false;
        }
        text.assign(bytes.begin(), bytes.end());
        return true;
    };
    auto exists = [&](const std::string &path) { return data.find(path) != nullptr; };

    std::vector<std::string> scripts;
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.extension() == "shader") {
                scripts.push_back(entry.key);
            }
        }
    }
    fakk::ShaderLibrary library;
    XCTAssertTrue(fakk::LoadShaderLibrary(scripts, reader, library, &error), @"%s", error.c_str());

    std::set<std::string> report;
    size_t fonts = 0, menus = 0, widgets = 0;
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            const std::string ext = entry.extension();
            if (ext == "ritualfont") {
                std::string text;
                XCTAssertTrue(reader(entry.key, text));
                fakk::RitualFont font;
                XCTAssertTrue(fakk::LoadRitualFont(text, font, &error), @"%s: %s", entry.name.c_str(), error.c_str());
                XCTAssertTrue(font.glyph('0') != nullptr, @"%s", entry.name.c_str());
                const std::string stem = entry.key.substr(6, entry.key.size() - 6 - 11); // fonts/<stem>.ritualfont
                if (fakk::ResolveTexture("gfx/fonts/" + stem, exists).empty()) {
                    report.insert("missing font image gfx/fonts/" + stem + " <- " + entry.name);
                }
                ++fonts;
                continue;
            }
            if (ext != "urc") {
                continue;
            }
            fakk::UrcMenu menu;
            XCTAssertTrue(fakk::ParseUrc(entry.key, reader, menu, &error), @"%s", error.c_str());
            for (const fakk::UrcProblem &u : menu.unknown) {
                report.insert("unknown " + u.file + ":" + std::to_string(u.line) + " " + u.message);
            }
            // Sound names: a file, or an alias the menu caches.
            fakk::AliasList aliases;
            std::vector<const fakk::UrcCommand *> commands;
            for (const fakk::UrcCommand &c : menu.commands) {
                commands.push_back(&c);
            }
            for (const fakk::UrcWidget &w : menu.widgets) {
                for (const fakk::UrcCommand &c : w.commands) {
                    commands.push_back(&c);
                }
            }
            for (const fakk::UrcCommand *c : commands) {
                fakk::SoundAlias alias;
                if (fakk::EqualsNoCase(c->args[0], "aliascache") && fakk::ParseAlias(c->args, alias, nullptr)) {
                    if (!exists(alias.file)) {
                        report.insert("missing " + alias.file + " <- " + c->file);
                    }
                    for (const std::string &p : alias.problems) {
                        report.insert("alias " + c->file + ":" + std::to_string(c->line) + " " + p);
                    }
                    aliases.add(alias);
                }
            }
            for (const fakk::UrcWidget &w : menu.widgets) {
                for (const fakk::UrcCommand &c : w.commands) {
                    const std::string &k     = c.args[0];
                    const std::string  where = " <- " + c.file + ":" + std::to_string(c.line);
                    auto shader = [&](size_t i) {
                        if (c.args.size() > i && !fakk::ShaderResolves(library, c.args[i], exists)) {
                            report.insert("unresolved shader " + c.args[i] + where);
                        }
                    };
                    static const std::set<std::string> kShaders = {
                        "shader", "tileshader", "hovershader", "checked_shader", "unchecked_shader", "statbar_shader",
                        "statbar_shader_flash", "statbar_tileshader", "statbar_tileshader_flash", "thumbshader",
                        "leftshader", "rightshader"};
                    if (kShaders.count(k)) {
                        shader(1);
                    } else if (k == "menushader" || k == "selmenushader") {
                        shader(2);
                    } else if ((k == "clicksound" || k == "hoversound") && c.args.size() > 1) {
                        if (!exists(c.args[1]) && aliases.candidates(c.args[1]).empty()) {
                            report.insert("missing sound " + c.args[1] + where);
                        }
                    } else if (k == "font" && c.args.size() > 1) {
                        if (!exists("fonts/" + c.args[1] + ".ritualfont")) {
                            report.insert("missing font " + c.args[1] + where);
                        }
                    } else if (k == "filename" && c.args.size() > 1 && !exists(c.args[1])) {
                        report.insert("missing " + c.args[1] + where);
                    }
                }
            }
            widgets += menu.widgets.size();
            ++menus;
        }
    }
    XCTAssertEqual(menus, 53u);
    XCTAssertEqual(fonts, 17u);
    XCTAssertGreaterThan(widgets, 800u);

    std::ostringstream fresh;
    fresh << "# Open-F.A.K.K.2 menu report (test T2.10, UiTests.mm).\n"
             "# Menu commands no widget accepts (the retail loader skipped them), and shaders,\n"
             "# sounds, fonts and font images the data lacks. Reviewed; all are faults in Ritual's data.\n";
    for (const std::string &line : report) {
        fresh << line << "\n";
    }
    const std::string path = fakktest::ProjectPath("tests/golden/ui-report.txt");
    if (std::getenv("FAKK2_UPDATE_GOLDEN")) {
        std::ofstream(path, std::ios::trunc) << fresh.str();
    } else {
        std::ifstream      in(path);
        std::ostringstream stored;
        stored << in.rdbuf();
        XCTAssertEqual(stored.str(), fresh.str(), @"tests/golden/ui-report.txt is out of date");
    }
}

- (void)testUrcGrammar
{
    const std::map<std::string, std::string> files = {
        {"ui/a.urc", "menu \"main\" 640 480 from_top 0.5\nbgfill 0 0 0 1\ninclude \"ui/b.inc\"\npostinclude ui/c.inc\n"
                     "resource\nButton\n{\nname \"Go\"\nrect 1 2 3 4\n// stuffcommand \"x\"\nstuffcommand \"map test\"\n"
                     "sparkle 1\n}\nend.\nresource\nLabel\n{\n}\n"},
        {"ui/b.inc", "resource\nLabel\n{\nshader textures/menu/a\n}\nend.\n"},
        {"ui/c.inc", "resource\nCheckBox\n{\nchecked_shader a\n}\n"},
    };
    fakk::UrcMenu menu;
    std::string   error;
    XCTAssertTrue(fakk::ParseUrc("ui/a.urc", MapReader(files), menu, &error), @"%s", error.c_str());
    XCTAssertEqual(menu.name, "main");
    XCTAssertEqual(menu.width, 640.0f);
    XCTAssertEqual(menu.direction, "from_top");
    XCTAssertEqual(menu.motionTime, 0.5f);
    XCTAssertEqual(menu.commands.size(), 1u);
    XCTAssertEqual(menu.widgets.size(), 3u); // b.inc's, a.urc's button, then c.inc's (postinclude); not the one after end.
    XCTAssertEqual(menu.widgets[0].className, "Label");
    XCTAssertEqual(menu.widgets[1].find("stuffcommand")->args, (std::vector<std::string>{"stuffcommand", "map test"}));
    XCTAssertEqual(menu.widgets[2].className, "CheckBox");
    XCTAssertEqual(menu.unknown.size(), 1u);
    XCTAssertEqual(menu.unknown[0].message, "command sparkle");
    XCTAssertEqual(menu.includes, (std::vector<std::string>{"ui/a.urc", "ui/b.inc", "ui/c.inc"}));

    // An unknown class stops the file, as the retail loader did.
    XCTAssertTrue(fakk::ParseUrc("x", MapReader({{"x", "menu m 1 1\nresource\nGizmo\n{\n}\nresource\nLabel\n{\n}\n"}}),
                                 menu, &error));
    XCTAssertEqual(menu.widgets.size(), 0u);
    XCTAssertEqual(menu.unknown.size(), 1u);

    const char *bad[] = {
        "resource\nLabel\n{\n}\n",                      // no menu line
        "menu m 1 1\nresource\nLabel\nname x\n",        // no block
        "menu m 1 1\nresource\nLabel\n{\nname x\n",     // not closed
        "menu m 1 1\ninclude missing.inc\n",            // unreadable include
        "menu m\n",                                     // menu without a size
        "menu m 1 1\ninclude x\n",                      // includes itself forever
    };
    for (const char *text : bad) {
        XCTAssertFalse(fakk::ParseUrc("x", MapReader({{"x", text}}), menu, &error), @"accepted: %s", text);
    }
}

- (void)testRitualFonts
{
    const std::string indirections = Repeat("-1 ", 48) + "0 1 2 3 4 5 6 7 8 9 " + Repeat("-1 ", 198);
    fakk::RitualFont  font;
    std::string       error;
    XCTAssertTrue(fakk::LoadRitualFont(FontText(indirections, "{ 1 2 3 4 }"), font, &error), @"%s", error.c_str());
    XCTAssertEqual(font.height, 16.0f);
    XCTAssertTrue(font.glyph('A') == nullptr);
    XCTAssertTrue(font.glyph('0') == &font.glyphs[0]);
    XCTAssertEqual(font.glyph('9')->width, 3.0f);

    const std::string bad[] = {
        FontText(Repeat("-1 ", 255), "{ 1 2 3 4 }"),                          // 255 indirections
        FontText(Repeat("-1 ", 255) + "256 ", "{ 1 2 3 4 }"),                 // index out of range
        FontText(indirections, "{ 1 2 3 }"),                                  // short glyph
        FontText(indirections, "{ 1 2 -3 4 }"),                               // negative size
        "RitFont\nheight 16\nindirections {\n" + indirections + "}\nlocations {\n}\n", // no aspect before locations
        "RitFont\nheight 16\naspect 1\n",                                     // no tables
        "Font\n",
        FontText(indirections, "{ 1 2 3 4 }") + "kerning 2\n",
    };
    for (const std::string &text : bad) {
        XCTAssertFalse(fakk::LoadRitualFont(text, font, &error), @"accepted: %s", text.substr(0, 60).c_str());
    }
}

@end
