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

#include <cstdio>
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

    // say: the server answers with a print, a reliable command to fetch again
    const Game game = RunGame(dataDir, "t6-imports", "training",
                              "say t6;wait 1000;cgimportexercise a b;wait 1000;cgimportexercise error;wait 1000;"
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
