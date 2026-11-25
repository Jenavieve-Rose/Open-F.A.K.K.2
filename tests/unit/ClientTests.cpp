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
// `wait` counts milliseconds in this engine (openmohaa's Cbuf), not frames.
// The window is 1280 by 720 and never full screen, whatever the retail
// config.cfg says. The suite is CTest's "client" test (fakktests
// ClientTests); the plain "unit" test leaves it out. It skips when
// openfakk2 or the retail data is missing.

#include "TestSupport.h"

#include <map>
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
    const std::vector<std::string> args = {"+set", "net_enabled", "0",  "+set", "developer",  "1",
                                           "+set", "fs_homepath", home, "+set", "r_fullscreen", "0",
                                           "+set", "r_width",     "1280", "+set", "r_height",   "720",
                                           "+set", "activeAction", action, "+map", map};
    game.status = fakktest::RunProcess(fakktest::FindTool("openfakk2"), args, {{"FAKK2_DATA_DIR", dataDir}},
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

// T6.1, first half: every entry of the client game import table is filled.
// Ritual's clientGameImport_t (version 3) has 123 functions after apiversion
// (the design doc's "129" was a miscount; tests/cgame/CGameLayoutTests and
// fc_cgame_layout.h pin the table's size).
FAKK_TEST(ClientTests, testImportTableIsComplete)
{
    FAKK_REQUIRE_OPENFAKK2();
    FAKK_REQUIRE_RETAIL_DATA(dataDir);

    const Game game = RunGame(dataDir, "t6-imports", "training", "cgimportcalls;quit");
    const std::vector<std::string> calls = LinesStartingWith(game.log, "cgimportcalls ");
    XCTAssertEqual(calls.size(), std::size_t(123), "cgimportcalls listed %zu imports", calls.size());

    // The ones every level start exercises: the snapshot, renderer and
    // model paths the client and cgame depend on.
    std::map<std::string, long> count;
    for (const std::string &line : calls) {
        std::istringstream in(line.substr(14));
        std::string        name;
        long               n = 0;
        in >> name >> n;
        count[name] = n;
    }
    for (const char *name : {"GetGameState", "GetGlconfig", "CM_LoadMap", "R_LoadWorldMap", "R_RegisterModel",
                             "TIKI_GetHandle", "InitCommands", "Alias_Add"}) {
        XCTAssertTrue(count[name] > 0, "cgame never called %s", name);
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
