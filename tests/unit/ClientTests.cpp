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
