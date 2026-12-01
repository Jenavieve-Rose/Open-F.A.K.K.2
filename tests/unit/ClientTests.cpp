// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - suite T6: the client, client game, input and interface
// (phase 6). Each test runs openfakk2, the game itself (server, client,
// cgame and renderer in one process), on the retail data in a fresh home
// folder, with a window, then reads its console log:
//
//   +map <name>              starts a local game; the client connects
//   activeAction "<cmds>"    runs once the client is first active
//   clientstate              "clientstate <n> <name> <client ms>"
//   cgimportcalls            "cgimportcalls <import> <calls>", per import
//
// `wait` counts milliseconds in this engine (openmohaa's Cbuf), not frames,
// and holds up the whole command buffer, so what a key binds would run only
// after the script; scripts that press keys step with "after <ms> <cmd>"
// instead, and read "clientcmd" (the newest user command).
// The window is 1280 by 720 and never full screen, whatever the retail
// config.cfg says. The suite is CTest's "client" test (fakktests
// ClientTests); the plain "unit" test leaves it out. It skips when
// openfakk2 or the retail data is missing.

#include "TestSupport.h"

#include "fakk/audio.h"
#include "fakk/gamedata.h"

#include <algorithm>
#include <map>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct Game {
    int         status = -1;
    std::string log;
};

#define FAKK_REQUIRE_OPENFAKK2()                                                                                   \
    if (fakktest::FindTool("openfakk2").empty()) {                                                                 \
        XCTSkip("openfakk2 is not built (cmake/Client.cmake)");                                                    \
    }

// Runs openfakk2 on `map`; `action` runs once the client is first active
// and must end with quit.
Game RunGame(const std::string &dataDir, const char *label, const std::string &map, const std::string &action)
{
    Game              game;
    const std::string home = fakktest::MakeTempDirectory(label);
    fakktest::MakeDirectories(home + "/fakk");
    // net_enabled 0: no UDP socket, which would collide with suite T4's
    // servers; the client reaches the local server through the loopback
    // config: a file nobody has, so only default.cfg binds keys (the retail
    // folder's config.cfg holds its player's own binds)
    const std::vector<std::string> args = {"+set", "net_enabled", "0",  "+set", "developer",  "1",
                                           "+set", "fs_homepath", home, "+set", "r_fullscreen", "0",
                                           "+set", "r_width",     "1280", "+set", "r_height",   "720",
                                           "+set", "config",      "t6-none.cfg",
                                           "+set", "activeAction", action, "+map", map};
    game.status = fakktest::RunProcess(fakktest::FindTool("openfakk2"), args, {{"FAKK2_DATA_DIR", dataDir}, {"FAKK2_NO_DIALOGS", "1"}},
                                       &game.log);
    XCTAssertEqual(game.status, 0, "openfakk2 %s exited with %d:\n%s", map.c_str(), game.status,
                   game.log.size() > 3000 ? game.log.substr(game.log.size() - 3000).c_str() : game.log.c_str());
    return game;
}

std::vector<std::string> LinesStartingWith(const std::string &log, const std::string &prefix)
{
    std::vector<std::string> out;
    std::istringstream       lines(log);
    std::string              line;
    while (std::getline(lines, line)) {
        if (line.compare(0, prefix.size(), prefix) == 0) {
            out.push_back(line);
        }
    }
    return out;
}

} // namespace

// T6.1: every entry of the client game import table is filled and called.
// Ritual's clientGameImport_t (version 3) has 123 functions after apiversion
// (the design doc's "129" was a miscount; tests/cgame/CGameLayoutTests and
// fc_cgame_layout.h pin the table's size). A level start calls about half;
// cgimportexercise (engine/fakkcompat/fc_cgame_exercise.cpp) calls the rest
// through the same table and checks their answers, and its "error" form calls
// Error, which drops the client to disconnected with the renderer intact.
FAKK_TEST(ClientTests, testImportTableIsComplete)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    // say: the server answers with a print, a reliable command to fetch again;
    // cg_shadows 1: blob shadows are what calls CM_MarkFragments (the default
    // is now Complex, 3, which draws no marks)
    const Game game = RunGame(dataDir, "t6-imports", "training",
                              "set cg_shadows 1;say t6;wait 1000;cgimportexercise a b;wait 1000;cgimportexercise error;wait 1000;"
                              "cgimportcalls;clientstate;quit");
    for (const std::string &line : LinesStartingWith(game.log, "cgimportexercise fail ")) {
        XCTFail("%s", line.c_str());
    }
    XCTAssertEqual(LinesStartingWith(game.log, "cgimportexercise done 0").size(), std::size_t(1),
                   "the exercise did not finish");
    XCTAssertTrue(game.log.find("ERROR: cgimportexercise: Error through the import table") != std::string::npos);
    XCTAssertEqual(LinesStartingWith(game.log, "clientstate 1 disconnected").size(), std::size_t(1),
                   "Error did not drop the client");
    XCTAssertTrue(game.log.find("Validation Error") == std::string::npos, "Vulkan validation errors");

    const std::vector<std::string> calls = LinesStartingWith(game.log, "cgimportcalls ");
    XCTAssertEqual(calls.size(), std::size_t(123), "cgimportcalls listed %zu imports", calls.size());
    for (const std::string &line : calls) {
        std::istringstream in(line.substr(14));
        std::string        name;
        long               n = 0;
        in >> name >> n;
        XCTAssertTrue(n > 0, "nothing called %s", name.c_str());
    }
}

// T6.2: the client reaches the active state on five maps in under 15 seconds
// each, from process start (renderer start-up included). The five are the
// maps the retail qconsole.log oracle covers.
FAKK_TEST(ClientTests, testConnectReachesActiveOnFiveMaps)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    for (const char *map : {"training", "fakkhouse", "homes1", "creeperpens", "landersroost"}) {
        const Game game = RunGame(dataDir, "t6-connect", map, "clientstate;quit");
        const std::vector<std::string> states = LinesStartingWith(game.log, "clientstate ");
        XCTAssertEqual(states.size(), std::size_t(1), "%s: no clientstate line", map);
        if (states.size() != 1) {
            continue;
        }
        int  state = -1, ms = -1;
        char name[32] = {};
        XCTAssertEqual(std::sscanf(states[0].c_str(), "clientstate %d %31s %d", &state, name, &ms), 3);
        XCTAssertEqual(std::string(name), std::string("active"), "%s: %s", map, states[0].c_str());
        XCTAssertTrue(ms >= 0 && ms < 15000, "%s: active after %d ms", map, ms);
        std::printf("T6.2 %s active after %d ms\n", map, ms);
    }
}

namespace {

struct ClientCmd {
    int   buttons = -1, forward = 0, right = 0, up = 0;
    float yaw = 0, pitch = 0;
};

std::vector<ClientCmd> ClientCmds(const std::string &log)
{
    std::vector<ClientCmd> cmds;
    for (const std::string &line : LinesStartingWith(log, "clientcmd buttons ")) {
        ClientCmd c;
        if (std::sscanf(line.c_str(), "clientcmd buttons %d forward %d right %d up %d yaw %f pitch %f", &c.buttons,
                        &c.forward, &c.right, &c.up, &c.yaw, &c.pitch) == 6) {
            cmds.push_back(c);
        }
    }
    return cmds;
}

// FAKK2's button bits (engine/qcommon/q_shared.h, Ritual's bg_public.h)
constexpr int kAttackRight = 1 << 0;
constexpr int kAttackLeft  = 1 << 1;

} // namespace

// T1.7 (deferred from phase 1): default.cfg runs with no unknown command.
FAKK_TEST(ClientTests, testDefaultConfigHasNoUnknownCommands)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    const Game        game  = RunGame(dataDir, "t1-default", "training", "quit");
    const std::size_t start = game.log.find("execing default.cfg");
    XCTAssertTrue(start != std::string::npos, "default.cfg did not run");
    const std::size_t end = game.log.find("execing ", start + 1);
    const std::string run = game.log.substr(start, end == std::string::npos ? std::string::npos : end - start);
    XCTAssertTrue(run.find("Unknown command") == std::string::npos, "%s", run.c_str());
    XCTAssertTrue(run.find("isn't a valid key") == std::string::npos, "%s", run.c_str());
}

// T6.6, second half: default.cfg's attack binds set the usercmd_t bits, the
// keys and buttons going in as SDL events (in_event): MOUSE1 the left hand,
// MOUSE2 and CTRL the right, W forward; mouse motion turns.
FAKK_TEST(ClientTests, testAttackBindsSetUsercmdBits)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    const Game game = RunGame(dataDir, "t6-buttons", "landersroost",
                              "after 100 clientcmd;"
                              "after 150 in_event button 1 1;after 300 clientcmd;after 350 in_event button 1 0;"
                              "after 400 in_event button 3 1;after 550 clientcmd;after 600 in_event button 3 0;"
                              "after 650 in_event key Left Ctrl 1;after 800 clientcmd;"
                              "after 850 in_event key Left Ctrl 0;"
                              "after 900 in_event key W 1;after 1050 clientcmd;after 1100 in_event key W 0;"
                              "after 1150 in_event motion 200 0;after 1300 clientcmd;after 1350 quit");
    const std::vector<ClientCmd> cmds = ClientCmds(game.log);
    XCTAssertEqual(cmds.size(), std::size_t(6));
    if (cmds.size() != 6) {
        return;
    }
    XCTAssertEqual(cmds[0].buttons & (kAttackLeft | kAttackRight), 0, "attacking before any press");
    XCTAssertEqual(cmds[1].buttons & (kAttackLeft | kAttackRight), kAttackLeft, "MOUSE1");
    XCTAssertEqual(cmds[2].buttons & (kAttackLeft | kAttackRight), kAttackRight, "MOUSE2");
    XCTAssertEqual(cmds[3].buttons & (kAttackLeft | kAttackRight), kAttackRight, "CTRL");
    XCTAssertTrue(cmds[4].forward > 0, "W: forward %d", cmds[4].forward);
    XCTAssertTrue(cmds[5].yaw != cmds[4].yaw, "mouse motion did not turn");
}

// T6.7: a game controller (SDL's virtual gamepad, in_virtualpad) plugged in
// while playing, its default binds (Key_SetDefaultPadBinds) driving the
// player, pulled out and plugged in again.
FAKK_TEST(ClientTests, testControllerMappingAndHotPlug)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    const Game game = RunGame(dataDir, "t6-pad", "landersroost",
                              "in_virtualpad attach;"
                              "after 300 in_virtualpad button a 1;after 450 clientcmd;"
                              "after 500 in_virtualpad button a 0;"
                              "after 550 in_virtualpad axis righttrigger 32767;after 700 clientcmd;"
                              "after 750 in_virtualpad axis righttrigger -32768;"
                              "after 800 in_virtualpad axis lefty -32767;after 950 clientcmd;"
                              "after 1000 in_virtualpad axis lefty 0;"
                              "after 1050 clientcmd;after 1100 in_virtualpad axis rightx 32767;after 1300 clientcmd;"
                              "after 1350 in_virtualpad axis rightx 0;"
                              "after 1400 in_virtualpad detach;after 1600 clientcmd;"
                              "after 1700 in_virtualpad attach;"
                              "after 2000 in_virtualpad axis lefttrigger 32767;after 2150 clientcmd;after 2200 quit");
    const std::vector<std::string> plugged = LinesStartingWith(game.log, "Game controller: ");
    const std::vector<std::string> expected = {"Game controller: none",
                                               "Game controller: Open-F.A.K.K.2 virtual gamepad",
                                               "Game controller: none",
                                               "Game controller: Open-F.A.K.K.2 virtual gamepad"};
    XCTAssertTrue(plugged == expected, "controllers seen: %zu", plugged.size());

    const std::vector<ClientCmd> cmds = ClientCmds(game.log);
    XCTAssertEqual(cmds.size(), std::size_t(7));
    if (cmds.size() != 7) {
        return;
    }
    XCTAssertTrue(cmds[0].up > 0, "A: up %d", cmds[0].up);
    XCTAssertEqual(cmds[1].buttons & (kAttackLeft | kAttackRight), kAttackRight, "right trigger");
    XCTAssertTrue(cmds[2].forward > 0, "left stick up: forward %d", cmds[2].forward);
    XCTAssertTrue(cmds[4].yaw != cmds[3].yaw, "right stick did not turn");
    XCTAssertEqual(cmds[5].buttons & (kAttackLeft | kAttackRight), 0, "a button held after unplugging");
    XCTAssertEqual(cmds[6].buttons & (kAttackLeft | kAttackRight), kAttackLeft, "left trigger after plugging in");
}

namespace {

// Runs openfakk2 on a script: `lines` go into <home>/fakk/t6.cfg, which runs
// from the command line (no level: the menus) or, with `map`, once the
// client is first active. The home folder comes back for the screenshots.
Game RunScript(const std::string &dataDir, const char *label, int width, int height,
               const std::vector<std::string> &lines, const std::string &map, std::string *homeOut,
               const std::vector<std::string> &extra = {})
{
    Game              game;
    const std::string home = fakktest::MakeTempDirectory(label);
    fakktest::MakeDirectories(home + "/fakk");
    {
        std::ofstream cfg(home + "/fakk/t6.cfg");
        for (const std::string &line : lines) {
            cfg << line << "\n";
        }
    }
    std::vector<std::string> args = {"+set", "net_enabled", "0", "+set", "developer", "1",
                                     "+set", "fs_homepath", home, "+set", "r_fullscreen", "0",
                                     "+set", "r_width", std::to_string(width), "+set", "r_height", std::to_string(height),
                                     "+set", "config", "t6-none.cfg"};
    args.insert(args.end(), extra.begin(), extra.end());
    if (map.empty()) {
        args.insert(args.end(), {"+exec", "t6.cfg"});
    } else {
        args.insert(args.end(), {"+set", "activeAction", "exec t6.cfg", "+map", map});
    }
    game.status = fakktest::RunProcess(fakktest::FindTool("openfakk2"), args,
                                       {{"FAKK2_DATA_DIR", dataDir}, {"FAKK2_NO_DIALOGS", "1"}}, &game.log);
    XCTAssertEqual(game.status, 0, "openfakk2 %s exited with %d:\n%s", label, game.status,
                   game.log.size() > 3000 ? game.log.substr(game.log.size() - 3000).c_str() : game.log.c_str());
    if (homeOut) {
        *homeOut = home;
    }
    return game;
}

// The log from `marker` on (the lines the script caused)
std::string LogFrom(const std::string &log, const std::string &marker)
{
    const std::size_t at = log.find(marker);
    return at == std::string::npos ? std::string() : log.substr(at);
}

// A screenshot the renderer wrote: 24-bit uncompressed TGA
struct Tga {
    int                  width = 0, height = 0;
    std::vector<uint8_t> bgr;
};

bool ReadTga(const std::string &path, Tga &out)
{
    std::ifstream        in(path, std::ios::binary);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (b.size() < 18 || b[2] != 2 || b[16] != 24) {
        return false;
    }
    out.width  = b[12] | (b[13] << 8);
    out.height = b[14] | (b[15] << 8);
    if (b.size() < 18 + std::size_t(out.width) * out.height * 3) {
        return false;
    }
    out.bgr.assign(b.begin() + 18, b.begin() + 18 + std::size_t(out.width) * out.height * 3);
    return true;
}

// Distinct colours among a grid of samples: a blank screen has one
std::size_t SampledColours(const Tga &t)
{
    std::set<uint32_t> colours;
    for (int y = 0; y < t.height; y += std::max(1, t.height / 64)) {
        for (int x = 0; x < t.width; x += std::max(1, t.width / 64)) {
            const uint8_t *p = &t.bgr[(std::size_t(y) * t.width + x) * 3];
            colours.insert(uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16);
        }
    }
    return colours.size();
}

// Lines in the scripted part of a log that tell of a problem
std::vector<std::string> ProblemLines(const std::string &log, const std::set<std::string> &allowedUnknown)
{
    std::vector<std::string> out;
    std::istringstream       lines(log);
    std::string              line;
    while (std::getline(lines, line)) {
        if (line.rfind("Unknown command \"", 0) == 0) {
            const std::string name = line.substr(17, line.find('"', 17) - 17);
            if (!allowedUnknown.count(name)) {
                out.push_back(line);
            }
        } else if (line.find("WARNING") != std::string::npos || line.find("ERROR") != std::string::npos
                   || line.find("Couldn't find") != std::string::npos || line.find("Could not") != std::string::npos
                   || line.find("Backtrace") != std::string::npos) {
            out.push_back(line);
        }
    }
    return out;
}

} // namespace

// T6.3: client prediction. With one input held (walking, strafing, a jump)
// on cliff1, every miss cgame reports between its predicted player and the
// server's (cg_showmiss) while the input is held is under a unit, and the
// player does move. Pressing, releasing or changing input can miss by a few
// units: Ritual's server sets
// the player's speed from the animation state machine each think
// (player.cpp, Player::ClientMove: ps.speed = animspeed), which the client
// learns a snapshot later; the gate record (docs/audit-phase6.md) says so.
FAKK_TEST(ClientTests, testPredictionStaysWithinOneUnit)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    struct Move {
        const char *name, *key;
        bool        travels;
    };
    for (const Move &move : {Move{"forward", "W", true}, Move{"strafe", "D", true}, Move{"jump", "Space", false}}) {
        const std::vector<std::string> lines = {
            "set cg_showmiss 1",
            "clientorigin",
            std::string("after 300 in_event key ") + move.key + " 1",
            "after 1300 echo t63-steady",
            "after 2700 echo t63-end",
            std::string("after ") + (move.travels ? "2800" : "400") + " in_event key " + move.key + " 0",
            "after 3300 clientorigin",
            "after 3400 quit",
        };
        const Game game = RunScript(dataDir, "t6-predict", 1280, 720, lines, "cliff1", nullptr);

        const std::vector<std::string> origins = LinesStartingWith(game.log, "clientorigin ");
        XCTAssertEqual(origins.size(), std::size_t(2), "%s: origins", move.name);
        if (origins.size() == 2 && move.travels) {
            float a[3] = {}, b[3] = {};
            std::sscanf(origins[0].c_str(), "clientorigin %f %f %f", &a[0], &a[1], &a[2]);
            std::sscanf(origins[1].c_str(), "clientorigin %f %f %f", &b[0], &b[1], &b[2]);
            const float moved = std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]));
            XCTAssertGreaterThan(moved, 64.0f, "%s: moved %.1f", move.name, moved);
        }
        // the misses while the input is held and settled (a second after the
        // press, until just before the release), and all of them
        float             steady = 0, worst = 0;
        const std::string held   = LogFrom(game.log, "t63-steady");
        const std::string during = held.substr(0, held.find("t63-end"));
        for (const std::string &line : LinesStartingWith(during, "Prediction miss: ")) {
            steady = std::max(steady, std::stof(line.substr(17)));
        }
        for (const std::string &line : LinesStartingWith(game.log, "Prediction miss: ")) {
            worst = std::max(worst, std::stof(line.substr(17)));
        }
        XCTAssertLessThan(steady, 1.0f, "%s: prediction miss %.3f while held", move.name, steady);
        std::printf("T6.3 %s: worst miss %.3f units held, %.3f at the press or release\n", move.name, steady, worst);
    }
}

// T6.4: every menu the URC files define (36 files after pak overrides: 29
// in pak1, 7 in pak4, 17 in pak5, 53 in all) becomes current, draws, and
// says nothing amiss, at 4:3, 16:10 and 16:9. forcemenu shows each in turn
// (pushmenu waits out a menu's transition). The game's own commands, which
// Ritual's developer menus send (zound's "snd", animate2's "viewsetanim"),
// are unknown with no level loaded. Screenshots are checked to be the
// window's shape and not blank; how they compare with retail is in the gate
// record (the retail footage shows the main menu only).
FAKK_TEST(ClientTests, testEveryMenuShowsAtThreeAspects)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    const Game listing = RunScript(dataDir, "t6-menus", 1280, 720,
                                   {"after 500 echo t64-begin", "after 500 listmenus", "after 500 echo t64-end",
                                    "after 600 quit"},
                                   "", nullptr);
    std::vector<std::string> menus;
    {
        const std::string  from = LogFrom(listing.log, "t64-begin");
        std::istringstream lines(from);
        std::string        line;
        std::getline(lines, line);
        while (std::getline(lines, line) && line != "t64-end") {
            menus.push_back(line);
        }
    }
    XCTAssertEqual(menus.size(), std::size_t(36), "menus listed: %zu", menus.size());
    std::sort(menus.begin(), menus.end());
    menus.erase(std::unique(menus.begin(), menus.end()), menus.end()); // main.urc and main_bu.urc are both "main"

    const std::set<std::string> hudMenus = {"healthhud", "weaphud", "dualweaphud", "bosshud"};
    struct Size {
        int w, h;
    };
    for (const Size size : {Size{1024, 768}, Size{1280, 800}, Size{1280, 720}}) {
        // from 3 s, once start-up's slow first frames are over: a screenshot
        // asked for while the last is still pending is dropped
        std::vector<std::string> lines = {"echo t64-scan"};
        int                      t     = 3000;
        for (std::size_t i = 0; i < menus.size(); i++) {
            lines.push_back("after " + std::to_string(t) + " forcemenu " + menus[i]);
            lines.push_back("after " + std::to_string(t + 400) + " ui_currentmenu");
            lines.push_back("after " + std::to_string(t + 450) + " screenshot t64-" + std::to_string(i));
            t += 500;
        }
        lines.push_back("after " + std::to_string(t + 200) + " quit");
        std::string home;
        const Game  game = RunScript(dataDir, "t6-menus", size.w, size.h, lines, "", &home);
        const std::string scan = LogFrom(game.log, "t64-scan");

        const std::vector<std::string> current = LinesStartingWith(scan, "ui_currentmenu ");
        XCTAssertEqual(current.size(), menus.size(), "%dx%d", size.w, size.h);
        for (std::size_t i = 0; i < std::min(current.size(), menus.size()); i++) {
            XCTAssertEqual(current[i], "ui_currentmenu " + menus[i], "%dx%d", size.w, size.h);
        }
        for (const std::string &line : ProblemLines(scan, {"snd", "viewsetanim"})) {
            XCTFail("%dx%d: %s", size.w, size.h, line.c_str());
        }
        for (std::size_t i = 0; i < menus.size(); i++) {
            Tga shot;
            XCTAssertTrue(ReadTga(home + "/fakk/screenshots/t64-" + std::to_string(i) + ".tga", shot), "%dx%d %s",
                          size.w, size.h, menus[i].c_str());
            if (shot.width == 0) {
                continue;
            }
            XCTAssertEqual(shot.width * size.h, shot.height * size.w, "%s: %dx%d", menus[i].c_str(), shot.width,
                           shot.height);
            // the HUD menus show only in a level (UI_Update hides them
            // otherwise): T6.5 sees healthhud and weaphud in one
            if (hudMenus.count(menus[i])) {
                continue;
            }
            XCTAssertGreaterThan(SampledColours(shot), std::size_t(1), "%dx%d %s is blank", size.w, size.h,
                                 menus[i].c_str());
        }
        std::printf("T6.4 %dx%d: %zu menus shown\n", size.w, size.h, current.size());
    }
}

// T6.5: from the main menu to a level, by scripted input: the pointer onto
// New Game (ui/main.urc: its button's centre, 1313 by 176 on the
// 1920-by-1080 grid) and a click start the intro level; Escape skips its
// cinematic and the next level's; the loading picture shows for both levels
// and the HUD (healthhud, weaphud) comes up on fakkhouse. Escape is pressed
// every two seconds, as a player would until the game answers: once in the
// level it opens and closes the main menu, and the HUD is sampled between.
FAKK_TEST(ClientTests, testMenuToLevelFlow)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    // The click is repeated, two seconds apart, and held for 300 ms: the menu
    // reads the button once a frame, and a slow build (sanitized) can take
    // longer than a short press
    std::vector<std::string> lines = {"after 1000 ui_currentmenu"};
    for (int t = 1500; t <= 5500; t += 2000) {
        lines.push_back("after " + std::to_string(t) + " in_event pointer 0.684 0.1625");
        lines.push_back("after " + std::to_string(t + 200) + " in_event button 1 1");
        lines.push_back("after " + std::to_string(t + 500) + " in_event button 1 0"); // held over several frames
    }
    for (int t = 8000; t <= 56000; t += 2000) {
        lines.push_back("after " + std::to_string(t) + " in_event key Escape 1");
        lines.push_back("after " + std::to_string(t + 50) + " in_event key Escape 0");
        lines.push_back("after " + std::to_string(t + 1000) + " mapname");
        lines.push_back("after " + std::to_string(t + 1010) + " ui_huds");
    }
    lines.push_back("after 58000 quit");
    const Game game = RunScript(dataDir, "t6-flow", 1280, 720, lines, "", nullptr);

    XCTAssertEqual(LinesStartingWith(game.log, "ui_currentmenu main").size(), std::size_t(1), "no main menu");
    const std::size_t intro     = game.log.find("loading screen: intro");
    const std::size_t fakkhouse = game.log.find("loading screen: fakkhouse");
    XCTAssertTrue(intro != std::string::npos, "New Game did not load the intro");
    if (intro == std::string::npos) {
        for (const char *prefix : {"ui_currentmenu", "DBGUI", "loading screen", "ERROR", "Server:"}) {
            for (const std::string &line : LinesStartingWith(game.log, prefix)) {
                std::printf("T6.5 log: %s\n", line.c_str());
            }
        }
    }
    XCTAssertTrue(fakkhouse != std::string::npos && fakkhouse > intro, "the intro did not go on to fakkhouse");
    bool hud = false;
    if (fakkhouse != std::string::npos) {
        for (const std::string &line : LinesStartingWith(game.log.substr(fakkhouse), "ui_huds ")) {
            hud = hud || line == "ui_huds healthhud weaphud";
        }
    }
    XCTAssertTrue(hud, "no HUD on fakkhouse");
    for (const std::string &line : ProblemLines(LogFrom(game.log, "ui_currentmenu main"), {})) {
        if (line.find("WARNING: reused image") == std::string::npos) {
            XCTFail("%s", line.c_str());
        }
    }
}

// T6.6, first half (the re-run of T1.7 with the client running): every
// command default.cfg binds resolves. With a level loaded, cmdlist lists
// the engine's and interface's commands; the one bound command it leaves
// out, holster, goes to the game, which runs it (an unknown one would come
// back as chat, "Julie: holster").
FAKK_TEST(ClientTests, testEveryDefaultBindResolves)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    std::set<std::string> bound;
    {
        std::ifstream cfg(dataDir + "/default.cfg");
        std::string   line;
        XCTAssertTrue(bool(cfg), "no default.cfg");
        while (std::getline(cfg, line)) {
            std::istringstream words(line);
            std::string        verb, key, rest;
            words >> verb;
            if (verb != "bind" && verb != "altbind" && verb != "ctrlbind") {
                continue;
            }
            words >> key;
            std::getline(words, rest);
            rest.erase(std::remove(rest.begin(), rest.end(), '"'), rest.end());
            std::istringstream parts(rest);
            std::string        part;
            while (std::getline(parts, part, ';')) {
                std::istringstream first(part);
                std::string        name;
                if (first >> name) {
                    bound.insert(name);
                }
            }
        }
    }
    XCTAssertGreaterThan(bound.size(), std::size_t(30));

    const Game game = RunScript(dataDir, "t6-binds", 1280, 720, {"echo t66-begin", "cmdlist", "holster", "after 1500 quit"},
                                "cliff1", nullptr);
    std::set<std::string> registered;
    {
        std::istringstream lines(LogFrom(game.log, "t66-begin"));
        std::string        line;
        while (std::getline(lines, line)) {
            registered.insert(line);
        }
    }
    const std::set<std::string> forwarded = {"holster"};
    for (const std::string &name : bound) {
        XCTAssertTrue(registered.count(name) || forwarded.count(name), "%s is bound but not a command", name.c_str());
    }
    XCTAssertTrue(game.log.find("Julie: holster") == std::string::npos, "the game did not know holster");
}

// T6.10: the console opens (the ` key), completes a command (cvarli + Tab
// gives cvarlist), runs it, scrolls (Page Up a page, the wheel down) and
// logs to the file (logfile 1: qconsole.log). ui_consolestate reads it.
FAKK_TEST(ClientTests, testConsoleOpensCompletesScrollsAndLogs)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    const std::vector<std::string> lines = {
        // five seconds in: the level's effects have loaded, so no line is
        // printed while it scrolls (a full console drops its oldest line for
        // each new one and moves the top to keep the view, T6.10)
        "after 4800 ui_consolestate",
        "after 4900 in_event key ` 1", "after 4950 in_event key ` 0",
        "after 5500 ui_consolestate",  "after 5600 in_event text cvarli",
        "after 5700 in_event key Tab 1", "after 5750 in_event key Tab 0",
        "after 5800 ui_consolestate",  "after 5900 in_event key Return 1",
        "after 5950 in_event key Return 0", "after 6200 ui_consolestate",
        "after 6300 in_event key PageUp 1", "after 6350 in_event key PageUp 0",
        "after 6500 ui_consolestate", "after 6600 in_event wheel down",
        "after 6700 ui_consolestate", "after 6800 quit",
    };
    std::string home;
    const Game  game = RunScript(dataDir, "t6-console", 1280, 720, lines, "landersroost", &home,
                                 {"+set", "logfile", "1", "+set", "com_verbose", "0"});

    struct State {
        int         open = -1, top = -1, items = -1, page = -1;
        std::string line;
    };
    std::vector<State> states;
    for (const std::string &text : LinesStartingWith(game.log, "ui_consolestate ")) {
        State s;
        char  rest[512] = {};
        if (std::sscanf(text.c_str(), "ui_consolestate open %d top %d items %d page %d line%511[^\n]", &s.open, &s.top,
                        &s.items, &s.page, rest) >= 4) {
            s.line = rest[0] == ' ' ? rest + 1 : rest;
            states.push_back(s);
        }
    }
    XCTAssertEqual(states.size(), std::size_t(6));
    if (states.size() != 6) {
        return;
    }
    XCTAssertEqual(states[0].open, 0, "open before the key");
    XCTAssertEqual(states[1].open, 1, "the ` key did not open it");
    XCTAssertEqual(states[2].line, std::string("cvarlist "), "Tab gave '%s'", states[2].line.c_str());
    XCTAssertTrue(game.log.find(" total cvars") != std::string::npos, "cvarlist did not run");
    XCTAssertEqual(states[4].top, states[3].top - states[3].page, "Page Up");
    XCTAssertGreaterThan(states[5].top, states[4].top, "the wheel");

    std::ifstream logFile(home + "/fakk/qconsole.log");
    std::string   logged((std::istreambuf_iterator<char>(logFile)), std::istreambuf_iterator<char>());
    XCTAssertTrue(logged.find(" total cvars") != std::string::npos, "qconsole.log lacks the cvarlist output");
}

// T6.9 runs T4.10, deferred from phase 4: scripted camera sequences run to
// completion. With no input, the intro level's camera sequence plays to its
// end and the level script loads fakkhouse (about 112 seconds here); and
// fakkhouse's opening cinematic, ten camera paths, ends and hands control
// back: the cinematic flag (STAT_CINEMATIC, stats[14]) and the letterbox
// (STAT_LETTERBOX, stats[16]) clear (about 100 seconds).
FAKK_TEST(ClientTests, testCameraSequencesRunToCompletion)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    {
        std::vector<std::string> lines;
        for (int t = 2000; t <= 160000; t += 2000) {
            lines.push_back("after " + std::to_string(t) + " echo t49-" + std::to_string(t));
        }
        lines.push_back("after 161000 quit");
        const Game        game  = RunScript(dataDir, "t6-cams", 1280, 720, lines, "intro", nullptr);
        const std::size_t next  = game.log.find("Server: fakkhouse");
        XCTAssertTrue(next != std::string::npos, "the intro did not end in fakkhouse");
        XCTAssertTrue(game.log.find("Loading camera path from 'cams/space_intro") != std::string::npos);
        if (next != std::string::npos) {
            const std::vector<std::string> ticks = LinesStartingWith(game.log.substr(0, next), "t49-");
            std::printf("T4.10 intro: fakkhouse after about %s ms\n", ticks.empty() ? "0" : ticks.back().substr(4).c_str());
        }
    }
    {
        std::vector<std::string> lines;
        for (int t = 5000; t <= 160000; t += 5000) {
            lines.push_back("after " + std::to_string(t) + " clientstats");
        }
        lines.push_back("after 161000 quit");
        const Game game = RunScript(dataDir, "t6-cams", 1280, 720, lines, "fakkhouse", nullptr);
        std::vector<int> cinematic, letterbox;
        for (const std::string &line : LinesStartingWith(game.log, "clientstats ")) {
            std::istringstream words(line.substr(line.find(" stats ") + 7));
            std::vector<int>   stats((std::istream_iterator<int>(words)), std::istream_iterator<int>());
            if (stats.size() > 16) {
                cinematic.push_back(stats[14]);
                letterbox.push_back(stats[16]);
            }
        }
        // 32 asked for; a slow (sanitized) build can run a line of other
        // output into a few of them
        XCTAssertGreaterThanOrEqual(cinematic.size(), std::size_t(20));
        if (cinematic.empty()) {
            return;
        }
        XCTAssertTrue(cinematic.front() & 1, "fakkhouse did not open with a cinematic");
        XCTAssertEqual(cinematic.back(), 0, "the cinematic did not end");
        XCTAssertEqual(letterbox.back(), 0, "the letterbox stayed");
        const auto ended = std::find(cinematic.begin(), cinematic.end(), 0);
        std::printf("T4.10 fakkhouse: cinematic over by %d ms\n", int(ended - cinematic.begin() + 1) * 5000);
    }
}

// T6.9 runs T5.9, deferred from phase 5: particle, beam and swipe effects.
// The retail footage (t5-references/video, 854 by 480) is too small to
// compare effects frame by frame, so, as T5.5 did for the levels, the test
// checks what can be measured and keeps pictures for review by eye: on
// homes1 the chimney and water emitters emit (cg_showemitters) and their
// particles live (cg_showtempmodels prints the count each frame); on
// cliff1 a sword swing draws its swipe and the chaingun its tracers,
// with no problem lines; the screenshots stay in the home folder printed.
FAKK_TEST(ClientTests, testEffectsEmitAndDraw)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    {
        const Game game = RunScript(dataDir, "t6-effects", 1280, 720,
                                    {"after 1000 set cg_showtempmodels 1", "after 1000 set cg_showemitters 1",
                                     "after 1500 set cg_showtempmodels 0", "after 1500 set cg_showemitters 0",
                                     "after 1600 quit"},
                                    "homes1", nullptr);
        int most = 0;
        for (const std::string &line : LinesStartingWith(game.log, "TC:")) {
            most = std::max(most, std::atoi(line.c_str() + 3));
        }
        std::set<std::string> emitters;
        std::istringstream    lines(game.log);
        for (std::string line; std::getline(lines, line);) {
            const std::size_t end = line.find(" tempmodels emitted");
            const std::size_t a   = line.find(':');
            const std::size_t b   = a == std::string::npos ? a : line.find(':', a + 1);
            if (end != std::string::npos && b != std::string::npos) {
                emitters.insert(line.substr(a + 1, b - a - 1));
            }
        }
        XCTAssertGreaterThan(most, 20, "temp models alive on homes1: %d", most);
        XCTAssertGreaterThanOrEqual(emitters.size(), std::size_t(3), "emitters emitting: %zu", emitters.size());
        std::printf("T5.9 homes1: %d temp models alive, %zu emitters emitting\n", most, emitters.size());
    }
    {
        std::string home;
        const Game  game = RunScript(dataDir, "t6-effects", 1280, 720,
                                     {"echo t59-begin", "give all", "after 500 use GreenSword right",
                                      "after 2000 in_event button 3 1", "after 2250 screenshot t59-swipe",
                                      "after 2300 in_event button 3 0", "after 3500 use Chaingun dual",
                                      "after 5500 in_event button 3 1", "after 6000 screenshot t59-beam",
                                      "after 6100 in_event button 3 0", "after 6600 quit"},
                                     "cliff1", &home, {"+set", "sv_cheats", "1"});
        for (const char *name : {"t59-swipe", "t59-beam"}) {
            Tga shot;
            XCTAssertTrue(ReadTga(home + "/fakk/screenshots/" + name + ".tga", shot), "%s", name);
        }
        for (const std::string &line : ProblemLines(LogFrom(game.log, "t59-begin"), {})) {
            if (line.find("WARNING: reused image") == std::string::npos) {
                XCTFail("%s", line.c_str());
            }
        }
        std::printf("T5.9 swipe and beam screenshots for review: %s/fakk/screenshots\n", home.c_str());
    }
}

// T6.9 runs T5.10, deferred from phase 5: the HUD overlay. On cliff1, with
// the HUD and without (ui_hud 0), at 4:3 and 16:9: the HUD draws, and what
// it draws sits in the top corners as the HUD menus anchor it (healthhud
// "align top left", weaphud "align top right", the patch's 1080 grid). The
// screenshots stay in the home folder printed, for review against the
// footage.
FAKK_TEST(ClientTests, testHudDrawsInItsCorners)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    struct Size {
        int w, h;
    };
    for (const Size size : {Size{1024, 768}, Size{1280, 720}}) {
        std::string home;
        RunScript(dataDir, "t6-hud", size.w, size.h,
                  {"after 2000 screenshot t510-on", "after 2100 ui_hud 0", "after 2600 screenshot t510-off",
                   "after 2700 ui_hud 1", "after 2800 quit"},
                  "cliff1", &home);
        Tga on, off;
        XCTAssertTrue(ReadTga(home + "/fakk/screenshots/t510-on.tga", on));
        XCTAssertTrue(ReadTga(home + "/fakk/screenshots/t510-off.tga", off));
        if (on.width == 0 || on.width != off.width || on.height != off.height) {
            continue;
        }
        // where the two differ in the top third of the screen (TGA rows go
        // bottom up), left and right halves apart
        int left[4]  = {on.width, on.height, -1, -1}; // min x, min y from the top, max x, max y
        int right[4] = {on.width, on.height, -1, -1};
        for (int row = on.height * 2 / 3; row < on.height; row++) {
            const int y = on.height - 1 - row;
            for (int x = 0; x < on.width; x++) {
                const uint8_t *a = &on.bgr[(std::size_t(row) * on.width + x) * 3];
                const uint8_t *b = &off.bgr[(std::size_t(row) * on.width + x) * 3];
                if (std::abs(a[0] - b[0]) + std::abs(a[1] - b[1]) + std::abs(a[2] - b[2]) < 60) {
                    continue;
                }
                int *box = x < on.width / 2 ? left : right;
                box[0]   = std::min(box[0], x);
                box[1]   = std::min(box[1], y);
                box[2]   = std::max(box[2], x);
                box[3]   = std::max(box[3], y);
            }
        }
        const int slack = on.width / 50;
        XCTAssertTrue(left[2] >= 0, "%dx%d: no health HUD", size.w, size.h);
        XCTAssertTrue(right[2] >= 0, "%dx%d: no weapon HUD", size.w, size.h);
        XCTAssertLessThanOrEqual(left[0], slack, "%dx%d: health HUD starts at x %d", size.w, size.h, left[0]);
        XCTAssertLessThanOrEqual(left[1], slack, "%dx%d: health HUD starts at y %d", size.w, size.h, left[1]);
        XCTAssertGreaterThanOrEqual(right[2], on.width - 1 - slack, "%dx%d: weapon HUD ends at x %d", size.w, size.h,
                                    right[2]);
        XCTAssertLessThanOrEqual(right[1], slack, "%dx%d: weapon HUD starts at y %d", size.w, size.h, right[1]);
        std::printf("T5.10 %dx%d: health HUD %d..%d x %d..%d, weapon HUD %d..%d x %d..%d (%s/fakk/screenshots)\n",
                    size.w, size.h, left[0], left[2], left[1], left[3], right[0], right[2], right[1], right[3],
                    home.c_str());
    }
}

// --- phase 7: sound (T6.11 and T6.12, re-run as T7.8; T7.9) -----------------------

// T6.11: characters' mouths follow the dialogue's amplitude. On fakkhouse,
// kerrie's lines play in the first minute. s_liptrace prints, each frame,
// how far into a line the sound is and the speaker's mouth controller from
// the snapshot; the test lines that up with the line's .lip levels (20 a
// second, LIP_SYNC_HZ) and asks for a close match at a small lag (the
// controller reaches the client a snapshot after the server set it).
FAKK_TEST(ClientTests, testMouthsFollowDialogueAmplitude)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    const Game game = RunScript(dataDir, "t6-lips", 1280, 720, {"set s_liptrace 1", "after 75000 quit"}, "fakkhouse",
                                nullptr, {"+set", "s_volume", "0.3"});
    struct Sample {
        double time;
        double pitch;
    };
    std::map<std::string, std::vector<Sample>> lines;
    for (const std::string &line : LinesStartingWith(game.log, "liptrace ")) {
        char   sound[256] = {};
        int    serverTime = 0, ent = 0, tag = 0;
        double time = 0, pitch = 0;
        if (std::sscanf(line.c_str(), "liptrace %d %d %lf %255s %d %lf", &serverTime, &ent, &time, sound, &tag, &pitch) == 6
            && tag >= 0) {
            lines[sound].push_back({time, pitch});
        }
    }
    XCTAssertGreaterThanOrEqual(lines.size(), std::size_t(2), "dialogue lines traced on fakkhouse");
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(dataDir, data, &error), "%s", error.c_str());
    int    matched        = 0;
    double sumCorrelation = 0;
    for (const auto &[sound, samples] : lines) {
        const std::string     lipName = sound.substr(0, sound.rfind('.')) + ".lip";
        const fakk::PakFile  *pak     = nullptr;
        const fakk::PakEntry *entry   = data.find(lipName, &pak);
        if (!entry || samples.size() < 20) {
            continue;
        }
        std::vector<uint8_t> bytes;
        fakk::LipSync        lip;
        XCTAssertTrue(pak->read(*entry, bytes, &error) && fakk::ParseLipSync(std::string(bytes.begin(), bytes.end()), lip, &error),
                      "%s", lipName.c_str());
        // the best correlation between mouth and level over lags of -3..3 lip samples
        double best = -1;
        int    bestLag = 0;
        for (int lag = -3; lag <= 3; lag++) {
            std::vector<double> a, b;
            for (const Sample &s : samples) {
                const int i = int(s.time * 20.0) - lag;
                if (i >= 0 && i < int(lip.levels.size())) {
                    a.push_back(s.pitch);
                    b.push_back(std::min<int>(lip.levels[std::size_t(i)], 255));
                }
            }
            if (a.size() < 10) {
                continue;
            }
            double ma = 0, mb = 0;
            for (std::size_t k = 0; k < a.size(); k++) {
                ma += a[k];
                mb += b[k];
            }
            ma /= double(a.size());
            mb /= double(b.size());
            double sab = 0, saa = 0, sbb = 0;
            for (std::size_t k = 0; k < a.size(); k++) {
                sab += (a[k] - ma) * (b[k] - mb);
                saa += (a[k] - ma) * (a[k] - ma);
                sbb += (b[k] - mb) * (b[k] - mb);
            }
            const double r = saa > 0 && sbb > 0 ? sab / std::sqrt(saa * sbb) : 0;
            if (r > best) {
                best    = r;
                bestLag = lag;
            }
        }
        std::printf("T6.11: %s: %zu frames, correlation %.3f at a lag of %d lip samples\n", sound.c_str(), samples.size(),
                    best, bestLag);
        XCTAssertGreaterThan(best, 0.7, "%s: the mouth does not follow the line", sound.c_str());
        sumCorrelation += best;
        XCTAssertLessThanOrEqual(std::abs(bestLag), 2, "%s: the mouth is out of step with the sound", sound.c_str());
        matched++;
    }
    XCTAssertGreaterThanOrEqual(matched, 2);
    XCTAssertGreaterThan(matched ? sumCorrelation / matched : 0, 0.85, "the mean correlation over the lines");
}

// T6.12: menu navigation plays its sounds. From the main menu, the pointer
// over Load Game, Controls and New Game (each a `hoversound`, an alias of
// Julie's voice lines), then a click on Options (`clicksound`
// select.wav). s_show 1 prints each sound as it starts.
FAKK_TEST(ClientTests, testMenuNavigationPlaysItsSounds)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    const std::vector<std::string> lines = {
        "set s_show 1",
        "after 1500 in_event pointer 0.684 0.296",  // Load Game
        "after 3500 in_event pointer 0.684 0.429",  // Controls
        "after 5500 in_event pointer 0.684 0.1625", // New Game
        "after 7500 in_event pointer 0.684 0.5625", // Options
        "after 7700 in_event button 1 1",
        "after 8000 in_event button 1 0",
        "after 9000 ui_currentmenu",
        "after 9200 snd_voices",
        "after 9500 quit"};
    const Game game = RunScript(dataDir, "t6-menusnd", 1280, 720, lines, "", nullptr, {"+set", "s_volume", "0.3"});
    const std::vector<std::string> started = LinesStartingWith(game.log, "sound ");
    auto played = [&](const std::string &prefix) {
        for (const std::string &line : started) {
            if (line.compare(0, 6 + prefix.size(), "sound " + prefix) == 0) {
                return true;
            }
        }
        return false;
    };
    int voiceLines = 0;
    for (const std::string &line : started) {
        voiceLines += line.find("sound/dialog/menu/") != std::string::npos;
    }
    for (const std::string &line : started) {
        std::printf("T6.12: %s\n", line.c_str());
    }
    XCTAssertGreaterThanOrEqual(voiceLines, 4, "a voice line for each button the pointer crossed");
    XCTAssertTrue(played("sound/misc/menu/select.wav"), "the click on Options");
    XCTAssertEqual(LinesStartingWith(game.log, "ui_currentmenu options").size(), std::size_t(1), "Options opened");
    XCTAssertEqual(game.log.find("WARNING: sound"), std::string::npos, "every menu sound loaded");
}

// T7.9: changing the output device mid-game neither crashes nor goes silent.
// A first run lists the devices; a second plays homes1, moves to another
// device, then back to the system default, and the music plays on. It
// exercises OpenAL Soft's device switching, so it pins that back end (PHASE,
// the macOS default, always follows the system output).
FAKK_TEST(ClientTests, testOutputDeviceChangeMidGame)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    const Game list = RunScript(dataDir, "t7-devices", 1280, 720, {"after 1000 snd_devices", "after 1200 quit"}, "",
                                nullptr, {"+set", "s_volume", "0", "+set", "s_backend", "openal"});
    std::vector<std::string> devices;
    bool                     inList = false;
    std::string              current;
    std::istringstream       in(list.log);
    for (std::string line; std::getline(in, line);) {
        if (line.rfind("Output devices", 0) == 0) {
            inList = true;
        } else if (inList && line.rfind("  ", 0) == 0) {
            devices.push_back(line.substr(2));
        } else if (inList && line.rfind("Current: ", 0) == 0) {
            current = line.substr(9);
            inList  = false;
        }
    }
    std::string other;
    for (const std::string &d : devices) {
        if (d != current && other.empty()) {
            other = d;
        }
    }
    if (other.empty()) {
        XCTSkip("one output device only (%s)", current.c_str());
    }
    const std::vector<std::string> lines = {"after 3000 snd_voices",
                                            "after 3500 set s_device \"" + other + "\"",
                                            "after 6000 snd_voices",
                                            "after 6500 set s_device \"\"",
                                            "after 9000 snd_voices",
                                            "after 9500 quit"};
    const Game game = RunScript(dataDir, "t7-switch", 1280, 720, lines, "homes1", nullptr,
                                {"+set", "s_volume", "0.2", "+set", "s_backend", "openal"});
    XCTAssertTrue(game.log.find("Sound: now on " + other) != std::string::npos, "moved to %s", other.c_str());
    // the music's voice, and how far into its song it is, at each listing
    std::vector<double> musicTimes;
    for (const std::string &line : LinesStartingWith(game.log, "sndvoice ")) {
        if (line.find(" music 1 ") != std::string::npos) {
            const std::size_t at = line.rfind(" time ");
            musicTimes.push_back(std::atof(line.c_str() + at + 6));
        }
    }
    XCTAssertEqual(musicTimes.size(), std::size_t(3), "the music playing at each listing");
    if (musicTimes.size() == 3) {
        XCTAssertGreaterThan(musicTimes[1], musicTimes[0] + 1.5, "the music went on through the first change");
        XCTAssertGreaterThan(musicTimes[2], musicTimes[1] + 1.5, "and through the second");
    }
    std::size_t voicesAfter = 0;
    for (const std::string &line : LinesStartingWith(game.log, "sndstats ")) {
        voicesAfter = std::size_t(std::atoi(line.c_str() + 16));
    }
    XCTAssertGreaterThan(voicesAfter, std::size_t(3), "the level's sounds play on");
}
