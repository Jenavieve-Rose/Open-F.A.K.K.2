// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - suite T8: the campaign (phase 8). The smoke and save
// tests run fakkded headless, as suite T4 does (sv_manualframes, statehash);
// the language test runs openfakk2 with a window, as suite T6 does. The order
// of the levels and how each one is left are in Campaign.h.
//
// CTest runs the suite as "campaign" (fakktests CampaignTests); the plain
// "unit" test leaves it out. The two-hour soak (T8.4) runs only with
// FAKK2_RUN_SOAK=1, and the speed test (T8.5) is in RendererTests beside
// T5.7, whose budget it applies to every campaign map.

#include "Campaign.h"
#include "TestSupport.h"

#include "fakk/pak.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace {

struct Run {
    int         status = -1;
    std::string log;
};

std::string MakeHome(const char *label)
{
    const std::string home = fakktest::MakeTempDirectory(label);
    fakktest::MakeDirectories(home + "/fakk/save");
    return home;
}

// Runs fakkded with `script` exec'd from the home folder, then quits.
Run RunServer(const std::string &dataDir, const std::string &home, const std::string &script)
{
    Run               run;
    const std::string tool = fakktest::FindTool("fakkded");
    XCTAssertFalse(tool.empty(), "fakkded not found near %s", fakktest::ExecutableDirectory().c_str());
    if (tool.empty()) {
        return run;
    }
    fakktest::WriteBytes(home + "/fakk/t8.cfg", fakktest::Bytes(script));
    run.status = fakktest::RunProcess(tool,
                                      {"+set", "dedicated", "1", "+set", "developer", "1", "+set", "fs_homepath", home,
                                       "+set", "sv_manualframes", "1", "+set", "sv_seed", "1", "+exec", "t8.cfg", "+quit"},
                                      {{"FAKK2_DATA_DIR", dataDir}}, &run.log);
    XCTAssertEqual(run.status, 0, "fakkded exited with %d", run.status);
    return run;
}

std::vector<std::string> LinesStartingWith(const std::string &log, const std::string &prefix)
{
    std::vector<std::string> out;
    std::istringstream       lines(log);
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.compare(0, prefix.size(), prefix) == 0) {
            out.push_back(line);
        }
    }
    return out;
}

// The log cut at lines "<marker> <name>": name -> the lines after it.
std::map<std::string, std::string> SplitLog(const std::string &log, const std::string &marker)
{
    std::map<std::string, std::string> parts;
    std::string                        current;
    std::istringstream                 lines(log);
    for (std::string line; std::getline(lines, line);) {
        if (line.compare(0, marker.size() + 1, marker + " ") == 0) {
            current = line.substr(marker.size() + 1);
        } else if (!current.empty()) {
            parts[current] += line + "\n";
        }
    }
    return parts;
}

struct StateHash {
    std::string hash, map, inventory;
    int         entities = 0, time = 0, health = 0;
    float       origin[3] = {0, 0, 0};
};

std::vector<StateHash> StateHashes(const std::string &log)
{
    static const std::regex pattern(
        R"(statehash ([0-9a-f]{8}) entities (\d+) time (\d+) map (\S+) player (\S+) (\S+) (\S+) health (-?\d+) inventory ?(.*))");
    std::vector<StateHash> out;
    for (const std::string &line : LinesStartingWith(log, "statehash ")) {
        std::smatch m;
        if (!std::regex_match(line, m, pattern)) {
            continue;
        }
        StateHash h;
        h.hash      = m[1];
        h.entities  = std::stoi(m[2]);
        h.time      = std::stoi(m[3]);
        h.map       = m[4];
        h.origin[0] = std::stof(m[5]);
        h.origin[1] = std::stof(m[6]);
        h.origin[2] = std::stof(m[7]);
        h.health    = std::stoi(m[8]);
        h.inventory = m[9];
        out.push_back(h);
    }
    return out;
}

std::string Lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool OpenData(const std::string &dataDir, fakk::GameData &data)
{
    std::string error;
    const bool  ok = fakk::OpenGameData(dataDir, data, &error);
    XCTAssertTrue(ok, "%s", error.c_str());
    return ok;
}

// The 30 maps of retail pak0, each with the step that first reaches it.
std::vector<campaign::Step> Pak0Levels()
{
    std::vector<campaign::Step> out;
    std::set<std::string>       seen;
    for (const campaign::Step &step : campaign::Steps()) {
        if (std::string(step.map).compare(0, 3, "maf") != 0 && seen.insert(step.map).second) {
            out.push_back(step);
        }
    }
    return out;
}

// Maps of one pak (as T0 lists them: maps/<name>.bsp at the top level).
std::vector<std::string> PakMaps(const fakk::GameData &data, const std::string &pakName)
{
    std::set<std::string> maps;
    for (const auto &pak : data.paks) {
        const std::string &path = pak->path();
        if (path.size() < pakName.size() || path.compare(path.size() - pakName.size(), pakName.size(), pakName) != 0) {
            continue;
        }
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.key.compare(0, 5, "maps/") == 0 && entry.extension() == "bsp"
                && entry.key.find('/', 5) == std::string::npos) {
                maps.insert(entry.key.substr(5, entry.key.size() - 9));
            }
        }
    }
    return {maps.begin(), maps.end()};
}

} // namespace

// T8.1: every step of the campaign, in the order the levels' own exits chain
// them (Campaign.h), loads at its spawn spot, visits four checkpoints spread
// through the level (path nodes: the player is put there and the game runs a
// second), then fires the level's exit: the player walks into its
// trigger_changelevel, or its closing script thread runs. The exit must load
// the next level. The player takes no damage (nodamage), so a checkpoint
// beside a monster, or a long cinematic, cannot end the run. Then each of
// the 19 maps of the community pak4 loads and runs.
FAKK_TEST(CampaignTests, testEveryLevelReachesItsExit)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    fakk::GameData data;
    if (!OpenData(dataDir, data)) {
        return;
    }
    XCTAssertEqual(Pak0Levels().size(), 30u, "the 30 maps of pak0");

    const std::vector<campaign::Step> &steps = campaign::Steps();
    std::string                        script;
    for (size_t i = 0; i < steps.size(); i++) {
        const campaign::Step &step = steps[i];
        std::string           error;
        const auto            entities = campaign::MapEntities(data, step.map, &error);
        XCTAssertFalse(entities.empty(), "%s: %s", step.map, error.c_str());
        if (step.kind == campaign::Exit::Trigger) {
            XCTAssertFalse(campaign::TriggerOrigin(entities, step.exit).empty(), "%s has no trigger_changelevel to %s",
                           step.map, step.exit);
        }
        script += "echo STEP " + std::to_string(i) + "\n" + campaign::MapCommand(step) +
                  "\nrunframes 100\nscript $player nodamage\nstatehash\n";
        for (const std::string &origin : campaign::Checkpoints(entities, 4)) {
            script += "script $player origin \"" + origin + "\"\nrunframes 20\nstatehash\n";
        }
        script += campaign::ExitCommands(step, entities) + "runframes " + std::to_string(step.frames) + "\nstatehash\n";
    }
    const std::vector<std::string> pak4 = PakMaps(data, "pak4.pk3");
    XCTAssertEqual(pak4.size(), 19u, "the 19 maps of pak4");
    script += "echo STEP done\n";
    for (const std::string &map : pak4) {
        script += "echo PAK4 " + map + "\nmap " + map + "\nrunframes 100\nstatehash\n";
    }

    const Run  run     = RunServer(dataDir, MakeHome("t81"), script);
    const auto perStep = SplitLog(run.log, "STEP");
    for (size_t i = 0; i < steps.size(); i++) {
        const campaign::Step &step   = steps[i];
        const auto            it     = perStep.find(std::to_string(i));
        const auto            hashes = it == perStep.end() ? std::vector<StateHash>() : StateHashes(it->second);
        XCTAssertGreaterThanOrEqual(hashes.size(), 2u, "step %zu (%s) did not run", i, step.map);
        if (hashes.size() < 2) {
            continue;
        }
        for (size_t k = 0; k + 1 < hashes.size(); k++) {
            XCTAssertEqual(Lower(hashes[k].map), std::string(step.map), "step %zu: sample %zu left %s early", i, k,
                           step.map);
            XCTAssertGreaterThan(hashes[k].health, 0, "step %zu (%s): the player died at sample %zu", i, step.map, k);
        }
        const StateHash &last = hashes.back();
        if (step.kind == campaign::Exit::None) {
            XCTAssertEqual(Lower(last.map), std::string(step.map), "%s", step.map);
        } else {
            XCTAssertEqual(Lower(last.map), std::string(step.next), "step %zu: %s's exit (%s) did not reach %s", i,
                           step.map, step.exit, step.next);
        }
        std::printf("T8.1: %-16s -> %-16s (%s)\n", step.map, last.map.c_str(),
                    step.kind == campaign::Exit::Trigger ? "trigger" : step.kind == campaign::Exit::Thread ? "thread" : "end");
    }
    const auto perPak4 = SplitLog(run.log, "PAK4");
    for (const std::string &map : pak4) {
        const auto it     = perPak4.find(map);
        const auto hashes = it == perPak4.end() ? std::vector<StateHash>() : StateHashes(it->second);
        XCTAssertEqual(hashes.size(), 1u, "pak4 %s did not run", map.c_str());
        if (hashes.size() == 1) {
            XCTAssertEqual(Lower(hashes[0].map), map);
            XCTAssertGreaterThan(hashes[0].entities, 1, "%s spawned nothing", map.c_str());
        }
    }
}

// T8.3: two saves on each of pak0's 30 maps, 60 in all: one just after the
// level starts, one at a checkpoint half way through. Before each save the
// test sets the player's health and a level script variable to values of
// its own; a new process then loads each slot, and the player's map,
// position, health and inventory, and the script variable, must be what was
// saved. Then the two other ways a game is saved: quick save (Cmd+S, F5's
// "savegame quick", loaded by a bare "loadgame") and the auto-save the
// level scripts make (stuffcmd "savegame": a new slot <map><4 digits>),
// and retail's autosavegame, which makes the next such slot.
FAKK_TEST(CampaignTests, testSavesRestorePositionHealthInventoryAndScript)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    fakk::GameData data;
    if (!OpenData(dataDir, data)) {
        return;
    }
    const std::vector<campaign::Step> levels = Pak0Levels();
    const std::string                 home   = MakeHome("t83");

    struct Point {
        std::string slot, map;
        int         health = 0, mark = 0;
    };
    std::vector<Point> points;
    std::string        save;
    for (const campaign::Step &level : levels) {
        std::string error;
        const auto  middle = campaign::Checkpoints(campaign::MapEntities(data, level.map, &error), 1);
        save += campaign::MapCommand(level) + "\nrunframes 100\nscript $player nodamage\n";
        for (int half = 0; half < 2; half++) {
            Point p;
            p.map    = level.map;
            p.mark   = int(points.size()) + 1;
            p.health = 40 + (p.mark * 7) % 55;
            p.slot   = "t83_" + std::to_string(p.mark);
            if (half == 1 && !middle.empty()) {
                save += "script $player origin \"" + middle[0] + "\"\nrunframes 40\n";
            }
            save += "script $player health " + std::to_string(p.health) + "\nscript level.t83 = " + std::to_string(p.mark) +
                    "\nrunframes 2\necho SAVE " + p.slot + "\nstatehash\nsavegame " + p.slot + "\n";
            points.push_back(p);
        }
    }
    XCTAssertEqual(points.size(), 60u);
    // quick save and auto-save, on homes1
    save += "map homes1\nrunframes 100\nscript $player health 77\nrunframes 2\necho SAVE quick\nstatehash\nsavegame quick\n"
            "script $player health 66\nrunframes 2\necho SAVE auto\nstatehash\nscript stuffcmd savegame\nrunframes 2\n"
            // retail's autosavegame (queued after gamemap, stuffcmd by add-on paks' scripts)
            "script stuffcmd autosavegame\nrunframes 2\n";
    const Run saved = RunServer(dataDir, home, save);

    std::string load;
    for (const Point &p : points) {
        load += "echo LOAD " + p.slot + "\nloadgame " + p.slot + "\nstatehash\nlevelvars\n";
    }
    load += "echo LOAD quick\nloadgame\nstatehash\necho LOAD auto\nloadgame homes10000\nstatehash\n";
    const Run loaded = RunServer(dataDir, home, load);

    const auto before = SplitLog(saved.log, "SAVE");
    const auto after  = SplitLog(loaded.log, "LOAD");
    auto       check  = [&](const std::string &slot, const char *what) -> bool {
        const auto a = before.count(slot) ? StateHashes(before.at(slot)) : std::vector<StateHash>();
        const auto b = after.count(slot) ? StateHashes(after.at(slot)) : std::vector<StateHash>();
        XCTAssertFalse(a.empty(), "%s: not saved", slot.c_str());
        XCTAssertFalse(b.empty(), "%s: not loaded", slot.c_str());
        if (a.empty() || b.empty()) {
            return false;
        }
        const StateHash &s = a.front(), &l = b.front();
        XCTAssertEqual(Lower(l.map), Lower(s.map), "%s (%s)", slot.c_str(), what);
        float d = 0;
        for (int i = 0; i < 3; i++) {
            d = std::max(d, std::fabs(l.origin[i] - s.origin[i]));
        }
        XCTAssertLessThanOrEqual(d, 1.0f, "%s (%s on %s): the player is %.1f units from where it was saved", slot.c_str(),
                                 what, s.map.c_str(), d);
        XCTAssertEqual(l.health, s.health, "%s (%s on %s): health", slot.c_str(), what, s.map.c_str());
        XCTAssertEqual(l.inventory, s.inventory, "%s (%s on %s): inventory", slot.c_str(), what, s.map.c_str());
        return true;
    };
    int restored = 0;
    for (const Point &p : points) {
        if (!check(p.slot, "save")) {
            continue;
        }
        const std::string vars = after.at(p.slot);
        // levelvars prints a number variable as a float ("t83 = 7.000000")
        XCTAssertTrue(vars.find("\nt83 = " + std::to_string(p.mark) + ".000000\n") != std::string::npos,
                      "%s on %s: the level variable t83 is not %d", p.slot.c_str(), p.map.c_str(), p.mark);
        const int savedHealth = StateHashes(before.at(p.slot)).front().health;
        XCTAssertEqual(savedHealth, p.health, "%s: the health set", p.slot.c_str());
        restored++;
    }
    std::printf("T8.3: %d of %zu save points restored\n", restored, points.size());
    check("quick", "quick save");
    XCTAssertTrue(saved.log.find("Saved homes10000 (homes1)") != std::string::npos, "the auto-save made no slot");
    check("auto", "auto-save");
    XCTAssertTrue(saved.log.find("Saved homes10001 (homes1)") != std::string::npos, "autosavegame made no slot");
}

// A8.2: the commands the port added for testing run only with developer set
// (engine/qcommon/cmd.c, Cmd_IsTestHook), and sv_manualframes and sv_seed
// do nothing without it. Without developer, fakkded refuses statehash and
// runframes, and the level's clock runs on its own; the retail game's own
// commands (a script line) still run.
FAKK_TEST(CampaignTests, testTestHooksNeedDeveloper)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    const std::string tool = fakktest::FindTool("fakkded");
    XCTAssertFalse(tool.empty());
    if (tool.empty()) {
        return;
    }
    const std::string home = MakeHome("a82");
    fakktest::WriteBytes(home + "/fakk/a82.cfg",
                         fakktest::Bytes("map training\nrunframes 10\nstatehash\nin_event key w 1\nafter 10 echo late\n"
                                         "script game.a82 = 82\ngamevars\n"));
    std::string log;
    const int   status = fakktest::RunProcess(tool,
                                              {"+set", "dedicated", "1", "+set", "developer", "0", "+set", "fs_homepath", home,
                                               "+set", "sv_manualframes", "1", "+exec", "a82.cfg", "+quit"},
                                              {{"FAKK2_DATA_DIR", dataDir}}, &log);
    XCTAssertEqual(status, 0);
    XCTAssertTrue(log.find("runframes is a test command; it runs with developer 1") != std::string::npos, "%s", log.c_str());
    XCTAssertTrue(log.find("statehash is a test command; it runs with developer 1") != std::string::npos);
    XCTAssertTrue(StateHashes(log).empty(), "statehash ran without developer");
    XCTAssertTrue(log.find("a82 = 82") != std::string::npos, "the retail script command did not run");
}

// T8.4: a two-hour session (scripts/soak.sh). The game plays the campaign's
// levels in a loop, a minute each, the player running, turning and jumping,
// while the script samples the process's resident memory once a minute. No crash, and
// the memory after two hours within 50 MB of the sample at 30 minutes (the
// first loop through every level has then filled the caches). Runs only
// with FAKK2_RUN_SOAK=1; FAKK2_SOAK_MINUTES shortens it.
FAKK_TEST(CampaignTests, testTwoHourSoak)
{
    const char *run = std::getenv("FAKK2_RUN_SOAK");
    if (!run || std::string(run) != "1") {
        XCTSkip("the soak runs only with FAKK2_RUN_SOAK=1");
    }
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    const std::string script = fakktest::ProjectPath("scripts/soak.sh");
    const char       *minutes = std::getenv("FAKK2_SOAK_MINUTES");
    std::string       log;
    const int         status = fakktest::RunProcess("/bin/sh", {script, minutes ? minutes : "120"},
                                                    {{"FAKK2_DATA_DIR", dataDir}}, &log);
    std::printf("%s", log.c_str());
    XCTAssertEqual(status, 0, "the soak failed");
}

// T8.6: each of the six language paks (fakk/<language>/pak1.pk3, chosen with
// fs_language) boots to its own main menu and speaks its own dialogue. The
// game starts at the main menu with fs_language set, the pointer crosses
// three buttons (each plays one of Julie's voice lines, sound/dialog/menu/),
// and "which" names the pak each played line and the main menu's button
// images (textures/menu/b_*.ftx, the words drawn in that language) came
// from: the language's pak, not the English base pak1. The menu's layout,
// ui/main.urc, is the community 1.4 pak5's in every language, as in retail
// 1.4, where pak5 sits above the language's pak1 too.
FAKK_TEST(CampaignTests, testEveryLanguageBootsToItsMenuAndDialogue)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    if (fakktest::FindTool("openfakk2").empty()) {
        XCTSkip("openfakk2 is not built (cmake/Client.cmake)");
    }
    for (const char *language : {"enu", "deu", "fra", "esp", "ita", "rus"}) {
        const std::string pak = dataDir + "/" + language + "/pak1.pk3";
        if (!std::ifstream(pak).good()) {
            XCTFail("%s is missing", pak.c_str());
            continue;
        }
        const std::string home = fakktest::MakeTempDirectory("t86");
        fakktest::MakeDirectories(home + "/fakk");
        // hover Load Game, Controls and New Game, then ask where the files came from
        std::ofstream cfg(home + "/fakk/t8.cfg");
        cfg << "set s_show 1\n"
               "after 1500 in_event pointer 0.684 0.296\n"
               "after 3500 in_event pointer 0.684 0.429\n"
               "after 5500 in_event pointer 0.684 0.1625\n"
               "after 7500 ui_currentmenu\n"
               "after 7600 which textures/menu/b_newgame.ftx\n"
               "after 7610 which textures/menu/b_loadsave.ftx\n"
               "after 7620 which textures/menu/b_controls.ftx\n"
               "after 7630 which textures/menu/b_quit.ftx\n"
               "after 7700 exec t8-which.cfg\n"
               "after 9000 quit\n";
        cfg.close();
        // the lines to ask about are known only once played: ask about every
        // menu voice line of the pak, which is a short list
        std::ofstream which(home + "/fakk/t8-which.cfg");
        {
            std::string error;
            auto        file = fakk::PakFile::Open(pak, &error);
            XCTAssertTrue(file != nullptr, "%s", error.c_str());
            if (file) {
                for (const fakk::PakEntry &entry : file->entries()) {
                    if (entry.key.compare(0, 18, "sound/dialog/menu/") == 0 && !entry.isDirectory()) {
                        which << "which " << entry.key << "\n";
                    }
                }
            }
        }
        which.close();
        std::string                    log;
        const std::vector<std::string> args = {"+set", "net_enabled", "0", "+set", "developer", "1", "+set", "fs_homepath", home,
                                               "+set", "fs_language", language, "+set", "r_fullscreen", "0", "+set", "r_width",
                                               "1280", "+set", "r_height", "720", "+set", "config", "t8-none.cfg",
                                               "+set", "s_volume", "0.3", "+exec", "t8.cfg"};
        const int status = fakktest::RunProcess(fakktest::FindTool("openfakk2"), args,
                                                {{"FAKK2_DATA_DIR", dataDir}, {"FAKK2_NO_DIALOGS", "1"}}, &log);
        XCTAssertEqual(status, 0, "%s: openfakk2 exited with %d", language, status);
        XCTAssertEqual(LinesStartingWith(log, "ui_currentmenu main").size(), 1u, "%s: no main menu", language);

        // "which" prints: File "<name>" found in "<pak path>"
        auto servedFrom = [&](const std::string &name) {
            const std::string at = "File \"" + name + "\" found in \"";
            const size_t      p  = log.find(at);
            if (p == std::string::npos) {
                return std::string();
            }
            const size_t start = p + at.size();
            return log.substr(start, log.find('"', start) - start);
        };
        const std::string own = std::string("/") + language + "/pak1.pk3";
        std::string menu;
        for (const char *button : {"b_newgame", "b_loadsave", "b_controls", "b_quit"}) {
            menu = servedFrom(std::string("textures/menu/") + button + ".ftx");
            XCTAssertTrue(menu.find(own) != std::string::npos, "%s: %s came from %s", language, button, menu.c_str());
        }

        int voiceLines = 0;
        for (const std::string &line : LinesStartingWith(log, "sound ")) {
            const size_t at = line.find("sound/dialog/menu/");
            if (at == std::string::npos) {
                continue;
            }
            std::string name = line.substr(at);
            name             = name.substr(0, name.find_first_of(" \t"));
            const std::string from = servedFrom(name);
            XCTAssertTrue(from.find(own) != std::string::npos, "%s: %s came from %s", language, name.c_str(), from.c_str());
            voiceLines++;
        }
        XCTAssertGreaterThanOrEqual(voiceLines, 3, "%s: a voice line for each button the pointer crossed", language);
        XCTAssertEqual(log.find("WARNING: sound"), std::string::npos, "%s: every menu sound loaded", language);
        std::printf("T8.6: %s: main menu from %s, %d voice lines\n", language, menu.c_str(), voiceLines);
    }
}
