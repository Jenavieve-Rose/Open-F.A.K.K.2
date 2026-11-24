// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - suite T4: the server running Ritual's game code headless
// (phase 4). Each test runs fakkded on the retail data with a script of
// console commands in a fresh home folder:
//
//   sv_manualframes 1, sv_seed 1   frames advance only on "runframes", and
//                                  the game's random numbers start the same
//   statehash [verbose [entnum]]   a hash of every entity, the player and
//                                  the collision world, with the player's
//                                  origin, health and inventory
//   replay_play <file>             one recorded usercmd per frame
//
// Goldens (tests/oracle) are rewritten with FAKK2_UPDATE_GOLDEN=1; review the
// diff before committing.

#include "TestSupport.h"

#include "fakk/gamedata.h"
#include "fakk/save.h"
#include "fakk/tiki.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>

namespace {

struct Run {
    int         status = -1;
    std::string log;
};

std::string ReadText(const std::string &path)
{
    std::ifstream      in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

bool WriteText(const std::string &path, const std::string &text)
{
    return fakktest::WriteBytes(path, fakktest::Bytes(text));
}

// A home folder for one test, with fakk/ (and fakk/save/) made.
std::string MakeHome(const char *label)
{
    const std::string home = fakktest::MakeTempDirectory(label);
    fakktest::MakeDirectories(home + "/fakk/save");
    return home;
}

// Runs fakkded with `script` exec'd from the home folder, then quits.
Run RunServer(const std::string &dataDir, const std::string &home, const std::string &script)
{
    Run run;
    const std::string tool = fakktest::FindTool("fakkded");
    XCTAssertFalse(tool.empty(), "fakkded not found near %s", fakktest::ExecutableDirectory().c_str());
    if (tool.empty()) {
        return run;
    }
    WriteText(home + "/fakk/t4.cfg", script);
    run.status = fakktest::RunProcess(tool,
                                      {"+set", "dedicated", "1", "+set", "developer", "1", "+set", "fs_homepath", home,
                                       "+set", "sv_manualframes", "1", "+set", "sv_seed", "1", "+exec", "t4.cfg", "+quit"},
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

// "statehash <hash> entities <n> time <ms> map <map> player <x y z> health <h> inventory <names>"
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

// The origin of entity `entnum` in each "statehash verbose" line for it.
std::vector<std::vector<float>> EntityOrigins(const std::string &log, int entnum)
{
    std::vector<std::vector<float>> out;
    const std::string               prefix = "stateentity " + std::to_string(entnum) + " ";
    for (const std::string &line : LinesStartingWith(log, prefix)) {
        const size_t at = line.find(" origin ");
        if (at == std::string::npos) {
            continue;
        }
        std::istringstream in(line.substr(at + 8));
        std::vector<float> o(3);
        in >> o[0] >> o[1] >> o[2];
        out.push_back(o);
    }
    return out;
}

// The origin of the entity whose model is `model` ("*3", "models/x.tik") in
// each "statehash verbose" (the first such entity).
std::vector<std::vector<float>> ModelOrigins(const std::string &log, const std::string &model)
{
    std::vector<std::vector<float>> out;
    bool                            found = false;
    std::istringstream              lines(log);
    for (std::string line; std::getline(lines, line);) {
        if (line.compare(0, 10, "statehash ") == 0) {
            found = false;
            continue;
        }
        if (found || line.compare(0, 12, "stateentity ") != 0
            || line.find(" name " + model + " model ") == std::string::npos) {
            continue;
        }
        const size_t       at = line.find(" origin ");
        std::istringstream in(line.substr(at + 8));
        std::vector<float> o(3);
        in >> o[0] >> o[1] >> o[2];
        out.push_back(o);
        found = true;
    }
    return out;
}

// Entity models ("name" field) in each verbose statehash, in order.
std::vector<std::multiset<std::string>> EntityModels(const std::string &log)
{
    std::vector<std::multiset<std::string>> out;
    std::multiset<std::string>              current;
    std::istringstream                      lines(log);
    for (std::string line; std::getline(lines, line);) {
        if (line.compare(0, 12, "stateentity ") == 0) {
            std::istringstream in(line);
            std::string        word, num, key, name;
            in >> word >> num >> key >> name;
            current.insert(key == "name" ? name : "");
        } else if (line.compare(0, 10, "statehash ") == 0) {
            out.push_back(current);
            current.clear();
        }
    }
    return out;
}

float Distance(const float *a, const float *b)
{
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

constexpr int kUse = 32;   // BUTTON_USE in the game's q_shared.h

// One replay line per frame: "buttons weapon pitch yaw roll forward right up".
std::string ReplayLines(int frames, int buttons, int yaw, int forward)
{
    std::string text;
    char        line[96];
    for (int i = 0; i < frames; i++) {
        std::snprintf(line, sizeof(line), "%d 0 0 %d 0 %d 0 0\n", buttons, yaw, forward);
        text += line;
    }
    return text;
}

// A fixed walk round the training start room: forward, turn, strafe, jump,
// use; frames [from, to). Yaw is relative to frame `base`'s: a client's
// command angles start at zero when it connects, so a replay resumed after a
// load is relative to where the view was.
std::string TrainingReplay(int from = 0, int to = 600, int base = -1)
{
    auto yawAt = [](int i) { return (i / 60) * 3000; };
    std::string text;
    char        line[96];
    for (int i = from; i < to; i++) {
        const int yaw     = yawAt(i) - (base >= 0 ? yawAt(base) : 0);
        const int forward = (i % 120) < 90 ? 127 : -64;
        const int right   = (i % 200) > 150 ? 100 : 0;
        const int up      = (i % 97) == 0 ? 127 : 0;
        // use at 75, 225 and 375; one at 525 would start the trainer's
        // dialog, whose head twitches draw rand() in an order a load does not
        // keep (docs/audit-phase4.md, T4.5)
        const int buttons = (i % 150) == 75 && i < 450 ? kUse : 0;
        std::snprintf(line, sizeof(line), "%d 0 0 %d 0 %d %d %d\n", buttons, yaw, forward, right, up);
        text += line;
    }
    return text;
}

std::string Lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool UpdateGolden()
{
    return std::getenv("FAKK2_UPDATE_GOLDEN") != nullptr;
}

// Compares `actual` with a golden file, or rewrites it under FAKK2_UPDATE_GOLDEN.
void CheckGolden(const std::string &relative, const std::string &header, const std::string &actual)
{
    const std::string path = fakktest::ProjectPath(relative.c_str());
    if (UpdateGolden()) {
        XCTAssertTrue(WriteText(path, header + actual), "cannot write %s", path.c_str());
        return;
    }
    std::string expected = ReadText(path);
    // drop the comment header
    std::istringstream in(expected);
    std::string        body;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (!line.empty() && line[0] == '#') {
            continue;
        }
        body += line + "\n";
    }
    if (body == actual) {
        return;
    }
    std::istringstream a(body), b(actual);
    std::string        la, lb;
    int                n = 0;
    while (true) {
        const bool ga = static_cast<bool>(std::getline(a, la));
        const bool gb = static_cast<bool>(std::getline(b, lb));
        n++;
        if (!ga && !gb) {
            break;
        }
        if (!ga || !gb || la != lb) {
            XCTFail("%s line %d differs:\n  golden: %s\n  now:    %s", relative.c_str(), n, ga ? la.c_str() : "(end)",
                    gb ? lb.c_str() : "(end)");
            return;
        }
    }
}

std::vector<std::string> RetailMaps(const std::string &dataDir)
{
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(dataDir, data, &error), "%s", error.c_str());
    std::set<std::string> maps;
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.key.compare(0, 5, "maps/") == 0 && entry.extension() == "bsp"
                && entry.key.find('/', 5) == std::string::npos) {
                maps.insert(entry.key.substr(5, entry.key.size() - 9));
            }
        }
    }
    return {maps.begin(), maps.end()};
}

// Copies the compiled example maps (with their scripts and path files) into
// home/fakk/maps/example; returns their names ("example/doors", ...).
std::vector<std::string> InstallExampleMaps(const std::string &examples, const std::string &home)
{
    std::vector<std::string> maps;
    const std::string        target = home + "/fakk/maps/example";
    fakktest::MakeDirectories(target);
    for (const std::string &name : fakktest::ListDirectory(examples)) {
        if (fakktest::HasExtension(name, "bsp") || fakktest::HasExtension(name, "scr")
            || fakktest::HasExtension(name, "pth")) {
            fakktest::CopyDiskFile(examples + "/" + name, target + "/" + name);
        }
        if (fakktest::HasExtension(name, "bsp")) {
            maps.push_back("example/" + name.substr(0, name.size() - 4));
        }
    }
    std::sort(maps.begin(), maps.end());
    return maps;
}

// Lines that report a problem: what T4.3 and T4.11 hold to a reviewed list.
bool IsProblemLine(const std::string &line)
{
    static const std::regex problem(
        "error|warning|does not exist|not valid|no model|null game script|could not|cannot|couldn't|"
        "out of range|unknown|not found|missing|precache\\.scr|re-targeted",
        std::regex::icase);
    static const std::regex benign("TIKI had no Initialization commands|CM_SetBorderInward|^statehash|^stateentity");
    return std::regex_search(line, problem) && !std::regex_search(line, benign);
}

std::string Normalized(std::string line)
{
    static const std::regex numbers("-?[0-9]+(\\.[0-9]+)?");
    return std::regex_replace(line, numbers, "N");
}

} // namespace

// T4.1: every entry of the import table is filled, and each is called: by the
// game during play, or by "importexercise" for the few the retail game code
// never calls. gi.Error drops the server with its message. (A4.1, the
// signatures, is a compile-time check: engine/fakkcompat/fc_game.cpp assigns
// each entry through its exact member type.)
FAKK_TEST(ServerGameTests, testEveryImportIsFilledAndCalled)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    const std::string home = MakeHome("t41");
    const Run         run  = RunServer(dataDir, home,
                                       "map training\nrunframes 300\nsavegame t41\nloadgame t41\nrunframes 20\n"
                                       "script map intro\nrunframes 50\ntikiquery models/julie.tik\n"
                                       "importexercise\ntikistats\nimportcalls\n");
    XCTAssertTrue(run.log.find("tikistats models") != std::string::npos, "%s", run.log.c_str());
    XCTAssertTrue(run.log.find("imports 105 of 105") != std::string::npos, "tikistats: %s",
                  LinesStartingWith(run.log, "tikistats").empty() ? "(none)"
                                                                  : LinesStartingWith(run.log, "tikistats")[0].c_str());
    XCTAssertTrue(run.log.find("importexercise done") != std::string::npos);
    XCTAssertTrue(run.log.find("importexercise FS_Read 6 abcdef") != std::string::npos);
    const std::vector<std::string> calls = LinesStartingWith(run.log, "importcalls ");
    XCTAssertEqual(calls.size(), 103u);   // 105 entries: 103 functions and two data pointers
    for (const std::string &line : calls) {
        std::istringstream in(line);
        std::string        word, name;
        int                count = 0;
        in >> word >> name >> count;
        if (name != "Error") {
            XCTAssertGreaterThan(count, 0, "import %s was never called", name.c_str());
        }
    }

    const Run error = RunServer(dataDir, MakeHome("t41e"), "map training\nimportexercise error\necho after the drop\n");
    XCTAssertTrue(error.log.find("ERROR: importexercise: gi.Error 7") != std::string::npos, "%s", error.log.c_str());
    XCTAssertTrue(error.log.find("Server crashed: importexercise: gi.Error 7") != std::string::npos);
    XCTAssertTrue(error.log.find("after the drop") != std::string::npos);
}

// T4.2: the engine's answers to the game's TIKI queries for every model, as
// "tikidump" prints them, equal the reviewed golden file. The review: the
// retail .cik caches Ritual's tools compiled hold each model's animations in
// numbering order and its bounds; every cache agrees but two whose sources
// changed after they were compiled (lochnar's animations are missing from the
// retail data; obj_bcl's bcl.tan is newer than its cache).
FAKK_TEST(ServerGameTests, testTikiQueriesMatchTheRetailCachesAndTheGolden)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    const Run run = RunServer(dataDir, MakeHome("t42"), "tikidump\n");

    struct Dumped {
        std::vector<std::string> anims;
        float                    bounds[6] = {};
        std::string              text;
    };
    std::map<std::string, Dumped> models;
    std::string                   current;
    std::string                   golden;
    static const std::regex       header(R"(tiki (.+?\.tik) anims \d+ .* bounds (\S+) (\S+) (\S+) (\S+) (\S+) (\S+))");
    static const std::regex       anim(R"(tiki   \d+ (\S+) frames .*)");
    for (const std::string &line : LinesStartingWith(run.log, "tiki ")) {
        std::smatch m;
        if (std::regex_match(line, m, header)) {
            current = Lower(m[1]);
            for (int i = 0; i < 6; i++) {
                models[current].bounds[i] = std::stof(m[2 + i]);
            }
        } else if (std::regex_match(line, m, anim) && !current.empty()) {
            models[current].anims.push_back(Lower(m[1]));
        }
        golden += line.substr(5) + "\n";
    }
    XCTAssertTrue(run.log.find("tikidump 847 models") != std::string::npos);
    XCTAssertEqual(models.size(), 847u);

    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(dataDir, data, &error), "%s", error.c_str());
    const std::set<std::string> stale = {"models/lochnar.tik", "models/obj_bcl.tik"};
    size_t                      compared = 0, agree = 0;
    std::set<std::string>       disagree;
    for (const auto &[name, dumped] : models) {
        const std::string     cikName = name.substr(0, name.size() - 3) + "cik";
        const fakk::PakFile  *pak     = nullptr;
        const fakk::PakEntry *entry   = data.find(cikName, &pak);
        std::vector<uint8_t>  bytes;
        fakk::CikModel        cik;
        if (!entry || !pak->read(*entry, bytes, nullptr) || !fakk::LoadCik(bytes.data(), bytes.size(), cik, nullptr)) {
            continue;
        }
        compared++;
        std::vector<std::string> order;
        for (const fakk::CikAnim &a : cik.anims) {
            order.push_back(Lower(a.alias));
        }
        bool same = order == dumped.anims;
        for (int i = 0; i < 3; i++) {
            same = same && std::fabs(cik.mins[i] - dumped.bounds[i]) <= 0.002f + 1e-5f * std::fabs(cik.mins[i]);
            same = same && std::fabs(cik.maxs[i] - dumped.bounds[3 + i]) <= 0.002f + 1e-5f * std::fabs(cik.maxs[i]);
        }
        if (same) {
            agree++;
        } else {
            disagree.insert(name);
        }
    }
    XCTAssertEqual(compared, 771u);
    XCTAssertEqual(agree, 769u);
    for (const std::string &name : stale) {
        XCTAssertTrue(disagree.count(name) != 0, "%s agrees with its cache now; update the stale list", name.c_str());
    }
    for (const std::string &name : disagree) {
        XCTAssertTrue(stale.count(name) != 0, "%s disagrees with its .cik", name.c_str());
    }

    CheckGolden("tests/oracle/tiki-queries.txt",
                "# Open-F.A.K.K.2 TIKI query parity (suite T4.2): \"tikidump\" on the retail data.\n"
                "# Per model: counts and bounds, then per animation (in retail's alias order) its\n"
                "# frames, total time, first frame time, total delta and flags. Reviewed against the\n"
                "# retail .cik caches (anim order and bounds agree for 769 of 771; the lochnar and\n"
                "# obj_bcl caches predate their sources).\n",
                golden);
}

// T4.3 and T4.4: the 49 retail and 32 example maps load and run 600 frames
// with an idle player; the problems they print are exactly the reviewed list
// (each a defect of the shipped data, see the golden file); the entity count
// holds steady.
FAKK_TEST(ServerGameTests, testEveryMapLoadsAndRunsSixHundredIdleFrames)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    FAKK_REQUIRE_EXAMPLE_MAPS(examples);
    const std::string        home = MakeHome("t43");
    std::vector<std::string> maps = RetailMaps(dataDir);
    XCTAssertEqual(maps.size(), 49u);
    const std::vector<std::string> example = InstallExampleMaps(examples, home);
    XCTAssertEqual(example.size(), 32u);
    maps.insert(maps.end(), example.begin(), example.end());

    std::string script;
    for (const std::string &map : maps) {
        script += "echo MAPSTART " + map + "\nmap " + map +
                  "\nrunframes 200\nstatehash\nrunframes 200\nstatehash\nrunframes 200\nstatehash\n";
    }
    const Run run = RunServer(dataDir, home, script);

    // split the log by map
    std::map<std::string, std::string> perMap;
    std::string                        current;
    std::istringstream                 lines(run.log);
    for (std::string line; std::getline(lines, line);) {
        if (line.compare(0, 9, "MAPSTART ") == 0) {
            current = line.substr(9);
            continue;
        }
        if (!current.empty()) {
            perMap[current] += line + "\n";
        }
    }

    std::string problems;
    for (const std::string &map : maps) {
        const std::string             &log    = perMap[map];
        const std::vector<StateHash>   hashes = StateHashes(log);
        XCTAssertEqual(hashes.size(), 3u, "%s did not run its frames", map.c_str());
        if (hashes.size() != 3) {
            continue;
        }
        XCTAssertEqual(Lower(hashes[0].map), Lower(map));
        XCTAssertEqual(hashes[2].time - hashes[0].time, 400 * 50, "%s", map.c_str());
        // T4.4: no growth; the last two samples agree within a few effects
        XCTAssertLessThanOrEqual(hashes[2].entities, hashes[0].entities + 8, "%s grows: %d -> %d", map.c_str(),
                                 hashes[0].entities, hashes[2].entities);
        XCTAssertLessThanOrEqual(std::abs(hashes[2].entities - hashes[1].entities), 8, "%s: %d -> %d", map.c_str(),
                                 hashes[1].entities, hashes[2].entities);
        std::set<std::string> seen;
        std::istringstream    mapLines(log);
        for (std::string line; std::getline(mapLines, line);) {
            if (IsProblemLine(line) && seen.insert(Normalized(line)).second) {
                problems += map + ": " + Normalized(line) + "\n";
            }
        }
    }
    CheckGolden("tests/oracle/map-problems.txt",
                "# Open-F.A.K.K.2 map sweep (suites T4.3, T4.4): every problem the 49 retail and 32\n"
                "# example maps print while loading and running 600 idle frames (numbers as N).\n"
                "# Each is a defect of the shipped data, reviewed in docs/audit-phase4.md: missing\n"
                "# models (item_healthmush_glowing.tik, weapon_Flamethrower's), script calls to events\n"
                "# the shipped game lacks (maf208, bcl_escape), targets a map does not have, and\n"
                "# degenerate patches. An unknown classname, a script error or a missing model that\n"
                "# is not listed here fails the test.\n",
                problems);
}

// T4.5: a game saved at frame 300 and loaded, in the same process and in a
// new one, runs to frame 600 into the state of the uninterrupted run. The
// player is idle while training's script runs its intro (the trainer talks,
// cameras move). Saves hold no random state, so with sv_seed set the game's
// rand() restarts from the seed after a load, and the uninterrupted run
// "reseed"s at the same frame. (With the player moving, the trainer's head
// twitches at frame 530 draw different numbers after a load: an open
// finding, docs/audit-phase4.md.)
FAKK_TEST(ServerGameTests, testSaveAtFrameThreeHundredResumesTheSameRun)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    const std::string home  = MakeHome("t45");
    const Run         whole = RunServer(dataDir, home, "map training\nrunframes 300\nreseed\nrunframes 300\nstatehash\n");
    const Run         inProcess =
        RunServer(dataDir, home, "map training\nrunframes 300\nsavegame t45\nloadgame t45\nrunframes 300\nstatehash\n");
    const Run newProcess = RunServer(dataDir, home, "loadgame t45\nrunframes 300\nstatehash\n");

    const auto a = StateHashes(whole.log), b = StateHashes(inProcess.log), c = StateHashes(newProcess.log);
    XCTAssertEqual(a.size(), 1u);
    XCTAssertEqual(b.size(), 1u);
    XCTAssertEqual(c.size(), 1u);
    if (a.size() == 1 && b.size() == 1 && c.size() == 1) {
        XCTAssertEqual(b[0].hash, a[0].hash, "save and load in one process");
        XCTAssertEqual(c[0].hash, a[0].hash, "load in a new process");
        XCTAssertEqual(a[0].time, b[0].time);
        XCTAssertEqual(a[0].time, c[0].time);
    }
}

// T4.6: leaving intro for training through the game's own level change keeps
// the player's health and inventory and the game's script variables.
FAKK_TEST(ServerGameTests, testLevelTransitionKeepsHealthInventoryAndVariables)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    const Run run = RunServer(dataDir, MakeHome("t46"),
                              "map intro\nrunframes 10\nscript game.t46 = 46\nscript $player health 55\n"
                              "script $player item weapon_sword.tik\nrunframes 5\nstatehash\n"
                              "script map training\nrunframes 200\nstatehash\n"
                              "script $player health game.t46\nrunframes 2\nstatehash\n");
    const auto hashes = StateHashes(run.log);
    XCTAssertEqual(hashes.size(), 3u, "%s", run.log.c_str());
    if (hashes.size() != 3) {
        return;
    }
    XCTAssertEqual(hashes[0].map, std::string("intro"));
    XCTAssertEqual(hashes[0].health, 55);
    XCTAssertTrue(hashes[0].inventory.find("GreenSword") != std::string::npos, "%s", hashes[0].inventory.c_str());
    XCTAssertEqual(hashes[1].map, std::string("training"));
    XCTAssertEqual(hashes[1].health, 55);
    XCTAssertEqual(hashes[1].inventory, hashes[0].inventory);
    XCTAssertEqual(hashes[2].health, 46, "game.t46 did not survive the level change");
}

// T4.7: the same replay, run three times in new processes, gives one hash at
// every sample.
FAKK_TEST(ServerGameTests, testOneReplayRunThreeTimesGivesOneHash)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    std::string script = "map training\nreplay_play walk.rpl\n";
    for (int i = 0; i < 6; i++) {
        script += "runframes 100\nstatehash\n";
    }
    std::vector<std::vector<StateHash>> runs;
    for (int i = 0; i < 3; i++) {
        const std::string home = MakeHome("t47");
        WriteText(home + "/fakk/walk.rpl", TrainingReplay());
        runs.push_back(StateHashes(RunServer(dataDir, home, script).log));
    }
    XCTAssertEqual(runs[0].size(), 6u);
    for (int i = 1; i < 3; i++) {
        XCTAssertEqual(runs[i].size(), runs[0].size());
        for (size_t k = 0; k < runs[0].size() && k < runs[i].size(); k++) {
            XCTAssertEqual(runs[i][k].hash, runs[0][k].hash, "run %d, sample %zu", i + 1, k + 1);
        }
    }
    // and the samples differ from one another: the replay moves things
    if (runs[0].size() == 6) {
        XCTAssertNotEqual(runs[0][0].hash, runs[0][5].hash);
    }
}

// T4.8: the example maps' mechanisms reach their end states: doors open to a
// use, exploders fire, the falling rock runs its path, a pushed box moves and
// a teleporter (training's, as example/teleporter has no trigger) moves the
// player to its destination.
FAKK_TEST(ServerGameTests, testExampleMechanismsReachTheirEndStates)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    FAKK_REQUIRE_EXAMPLE_MAPS(examples);
    const std::string home = MakeHome("t48");
    InstallExampleMaps(examples, home);
    WriteText(home + "/fakk/doors.rpl", ReplayLines(12, 0, 0, 0) + ReplayLines(110, 0, 0, 127) + ReplayLines(12, kUse, 0, 0));
    WriteText(home + "/fakk/push.rpl", ReplayLines(1, 0, -8192, 0) + ReplayLines(20, 0, -8192, 127) + ReplayLines(240, kUse, -8192, 127));

    // doors: walk to them and press use
    {
        const Run  run    = RunServer(dataDir, home,
                                      "map example/doors\nrunframes 5\nstatehash verbose\n"
                                      "replay_play doors.rpl\nrunframes 200\nstatehash verbose\n");
        const auto door1 = ModelOrigins(run.log, "*1"), door2 = ModelOrigins(run.log, "*2");
        XCTAssertEqual(door1.size(), 2u);
        XCTAssertEqual(door2.size(), 2u);
        if (door1.size() == 2 && door2.size() == 2) {
            XCTAssertGreaterThan(Distance(door1[0].data(), door1[1].data()), 50.0f, "door 1 did not open");
            XCTAssertGreaterThan(Distance(door2[0].data(), door2[1].data()), 50.0f, "door 2 did not open");
        }
    }
    // exploder: the player stands in its trigger; an explosion appears (a
    // send-once effect, gone after a frame or two, so every frame is sampled)
    {
        std::string script = "map example/exploder\nrunframes 5\nstatehash verbose\nscript $player origin \"0 0 16\"\n";
        for (int i = 0; i < 120; i++) {
            script += "runframes 1\nstatehash verbose\n";
        }
        const Run  run    = RunServer(dataDir, home, script);
        const auto models = EntityModels(run.log);
        XCTAssertEqual(models.size(), 121u);
        auto explosions = [](const std::multiset<std::string> &m) {
            return m.count("models/fx_explosion.tik");
        };
        size_t frames = 0;
        for (size_t i = 1; i < models.size(); i++) {
            frames += explosions(models[i]) > 0;
        }
        XCTAssertTrue(!models.empty() && explosions(models[0]) == 0);
        XCTAssertGreaterThan(frames, 0u, "the exploder never fired");
    }
    // falling rock: it follows its path towards t8 (-248 -88 40)
    {
        const Run run = RunServer(dataDir, home,
                                  "map example/fallingrock\nrunframes 5\nstatehash verbose\n"
                                  "script $player origin \"188 -332 8\"\nrunframes 120\nstatehash verbose\n");
        const auto rock = ModelOrigins(run.log, "*2");
        XCTAssertEqual(rock.size(), 2u);
        if (rock.size() == 2) {
            XCTAssertGreaterThan(Distance(rock[0].data(), rock[1].data()), 100.0f, "the rock did not fall");
        }
    }
    // push object: walk into the box holding use; it slides east
    {
        const Run run = RunServer(dataDir, home,
                                  "map example/pushobject\nrunframes 5\nscript $box1 origin \"40 -440 64\"\n"
                                  "script $player origin \"-60 -440 8\"\nrunframes 2\nstatehash verbose\n"
                                  "replay_play push.rpl\nrunframes 300\nstatehash verbose\n");
        const auto box = ModelOrigins(run.log, "*5");   // $box1
        XCTAssertEqual(box.size(), 2u);
        if (box.size() == 2) {
            XCTAssertGreaterThan(box[1][0] - box[0][0], 50.0f, "the box did not move: %.1f -> %.1f", box[0][0],
                                 box[1][0]);
        }
    }
    // teleporter: training's trigger_teleport sends the player to (944 -496)
    {
        const Run run = RunServer(dataDir, home,
                                  "map training\nrunframes 5\nscript $player origin \"1952 -3872 40\"\n"
                                  "runframes 120\nstatehash\n");
        const auto hashes = StateHashes(run.log);
        XCTAssertEqual(hashes.size(), 1u);
        if (hashes.size() == 1) {
            const float destination[3] = {944, -496, hashes[0].origin[2]};
            XCTAssertLessThan(Distance(hashes[0].origin, destination), 64.0f, "player at %.0f %.0f",
                              hashes[0].origin[0], hashes[0].origin[1]);
        }
    }
}

// T4.9 (T3.10): AI path-finding reaches its goals on a real map. Training's
// own script moves the trainer between rooms by warping her to
// $trainer_locationN_start and walking her to $trainer_locationN_idle; each
// walk ends at the node (whose position a warp gives). Example/patrol's
// creeper walks its two-node patrol.
FAKK_TEST(ServerGameTests, testActorsWalkTheirPathsToTheirGoals)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    constexpr int trainer = 122;
    std::string   script  = "map training\nrunframes 20\nscript $player origin \"1952 -3872 40\"\n";
    for (int n = 1; n <= 7; n++) {
        const std::string loc = "$trainer_location" + std::to_string(n);
        script += "script $trainer warpto " + loc + "_idle\nrunframes 2\nstatehash verbose 122\n";
        script += "script $trainer warpto " + loc + "_start\nrunframes 2\nstatehash verbose 122\n";
        script += "script $trainer walkto " + loc + "_idle\nrunframes 300\nstatehash verbose 122\n";
    }
    const Run  run     = RunServer(dataDir, MakeHome("t49"), script);
    const auto origins = EntityOrigins(run.log, trainer);
    XCTAssertEqual(origins.size(), 21u, "%s", run.log.c_str());
    for (size_t i = 0; i + 2 < origins.size(); i += 3) {
        const auto &goal = origins[i], &start = origins[i + 1], &end = origins[i + 2];
        XCTAssertGreaterThan(Distance(goal.data(), start.data()), 150.0f, "location %zu", i / 3 + 1);
        XCTAssertLessThan(Distance(goal.data(), end.data()), 16.0f, "location %zu: ended %.1f from its node",
                          i / 3 + 1, Distance(goal.data(), end.data()));
    }

    FAKK_REQUIRE_EXAMPLE_MAPS(examples);
    const std::string home = MakeHome("t49p");
    InstallExampleMaps(examples, home);
    std::string patrol = "map example/patrol\n";
    for (int i = 0; i < 12; i++) {
        patrol += "runframes 50\nstatehash verbose 1\n";
    }
    const auto creeper = EntityOrigins(RunServer(dataDir, home, patrol).log, 1);
    XCTAssertEqual(creeper.size(), 12u);
    float lowest = 1e9f, highest = -1e9f;
    for (const auto &o : creeper) {
        lowest  = std::min(lowest, o[1]);
        highest = std::max(highest, o[1]);
    }
    XCTAssertGreaterThan(highest - lowest, 500.0f, "the creeper did not patrol");
}

// T4.10: scripted camera sequences run to completion. Needs the client's
// camera (chunk 6.5).
FAKK_TEST(ServerGameTests, testCameraSequencesRunToCompletion)
{
    XCTSkip("DEFERRED: needs chunk 6.5 (scripted cameras on the client)");
}

// T4.11, with T3.12's byte half: each retail save slot loads in fakkded and
// runs 600 frames with no new problem lines and the player alive in the
// level. Saved straight after loading, the slot writes back a .spv identical
// to retail's, a .ssv whose portal state is identical, and a .sav with the
// same objects; whole-.sav identity cannot hold (docs/DEVIATIONS.md: retail
// saves contain uninitialised memory, client-added aliases, and the post-load
// hooks add events).
FAKK_TEST(ServerGameTests, testEveryRetailSaveLoadsRunsAndWritesBack)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    const std::string retailSaves = dataDir + "/save";
    const std::string home        = MakeHome("t411");
    std::vector<std::string> slots;
    for (const std::string &name : fakktest::ListDirectory(retailSaves)) {
        fakktest::CopyDiskFile(retailSaves + "/" + name, home + "/fakk/save/" + name);
        if (fakktest::HasExtension(name, "sav")) {
            slots.push_back(name.substr(0, name.size() - 4));
        }
    }
    XCTAssertEqual(slots.size(), 9u);
    std::string script;
    for (const std::string &slot : slots) {
        script += "echo SLOT " + slot + "\nloadgame " + slot + "\nstatehash\nsavegame rt_" + slot +
                  "\nrunframes 600\nstatehash\n";
    }
    const Run run = RunServer(dataDir, home, script);

    std::map<std::string, std::string> perSlot;
    std::string                        current;
    std::istringstream                 lines(run.log);
    for (std::string line; std::getline(lines, line);) {
        if (line.compare(0, 5, "SLOT ") == 0) {
            current = line.substr(5);
        } else if (!current.empty()) {
            perSlot[current] += line + "\n";
        }
    }
    for (const std::string &slot : slots) {
        const std::string &log    = perSlot[slot];
        const auto         hashes = StateHashes(log);
        XCTAssertEqual(hashes.size(), 2u, "%s", slot.c_str());
        XCTAssertTrue(log.find("Loaded " + slot) != std::string::npos, "%s did not load", slot.c_str());
        if (hashes.size() == 2) {
            XCTAssertEqual(hashes[1].map, hashes[0].map, "%s", slot.c_str());
            XCTAssertGreaterThan(hashes[1].health, 0, "%s: the player died", slot.c_str());
            XCTAssertEqual(hashes[1].time - hashes[0].time, 600 * 50);
        }
        // problems beyond the ones the map sweep reviewed for this map
        const std::string reviewed = ReadText(fakktest::ProjectPath("tests/oracle/map-problems.txt"));
        const std::string map      = hashes.empty() ? std::string() : hashes[0].map;
        std::istringstream slotLines(log);
        for (std::string line; std::getline(slotLines, line);) {
            if (IsProblemLine(line) && line.find("stuck in world") == std::string::npos) {
                XCTAssertTrue(reviewed.find(map + ": " + Normalized(line) + "\n") != std::string::npos, "%s: %s",
                              slot.c_str(), line.c_str());
            }
        }

        // write-back
        const std::string saves = home + "/fakk/save";
        const std::string spvRetail = ReadText(saves + "/" + slot + ".spv");
        XCTAssertTrue(!spvRetail.empty() && spvRetail == ReadText(saves + "/rt_" + slot + ".spv"), "%s.spv differs",
                      slot.c_str());
        const std::string ssvRetail = ReadText(saves + "/" + slot + ".ssv");
        const std::string ssvOurs   = ReadText(saves + "/rt_" + slot + ".ssv");
        XCTAssertTrue(ssvRetail.size() > 200 && ssvRetail.substr(200) == ssvOurs.substr(std::min<size_t>(200, ssvOurs.size())),
                      "%s.ssv portal state differs", slot.c_str());
        fakk::SaveSlot retail, ours;
        std::string    error;
        XCTAssertTrue(fakk::OpenSaveSlot(saves, slot, retail, &error), "%s", error.c_str());
        XCTAssertTrue(fakk::OpenSaveSlot(saves, "rt_" + slot, ours, &error), "%s", error.c_str());
        XCTAssertEqual(ours.level.entities.size(), retail.level.entities.size(), "%s", slot.c_str());
        for (size_t i = 0; i < retail.level.entities.size() && i < ours.level.entities.size(); i++) {
            const auto &a = retail.level.entities[i], &b = ours.level.entities[i];
            XCTAssertTrue(a.className == b.className && a.entityNumber == b.entityNumber && a.spawnflags == b.spawnflags,
                          "%s entity %zu: %s %d vs %s %d", slot.c_str(), i, a.className.c_str(), a.entityNumber,
                          b.className.c_str(), b.entityNumber);
        }
        XCTAssertEqual(ours.level.globals.size(), retail.level.globals.size());
    }
}

// A4.2: model handles out of range, empty, or naming a configstring that
// changed give empty or current answers, are counted, and crash nothing.
FAKK_TEST(ServerGameTests, testBadModelHandlesAreRefused)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    const Run run = RunServer(dataDir, MakeHome("a42"), "map training\nimportexercise handles\nstatehash\n");
    const auto lines = LinesStartingWith(run.log, "importexercise handles ");
    XCTAssertEqual(lines.size(), 1u, "%s", run.log.c_str());
    if (lines.size() == 1) {
        int answers = -1, bad = 0, axe = 0, flashbang = 0, back = 0;
        XCTAssertEqual(std::sscanf(lines[0].c_str(), "importexercise handles answers %d bad %d stale %d -> %d -> %d",
                                   &answers, &bad, &axe, &flashbang, &back),
                       5);
        XCTAssertEqual(answers, 0);
        XCTAssertGreaterThan(bad, 0);
        XCTAssertEqual(axe, 5);         // weapon_axe.tik's animations
        XCTAssertEqual(flashbang, 2);   // the slot now names weapon_flashbang.tik
        XCTAssertEqual(back, 5);
    }
    XCTAssertEqual(StateHashes(run.log).size(), 1u);
}

// A4.3: a save is the retail format: "FAKK", archive version 4, game API 4,
// savegame version 8, sizes fixed at 32 bits whatever the build (so 32-bit
// retail saves load, T4.11). A file that is not that is refused with a
// message before the running level is torn down.
FAKK_TEST(ServerGameTests, testForeignSavesAreRefusedWithAMessage)
{
    FAKK_REQUIRE_RETAIL_DATA(dataDir);
    const std::string home = MakeHome("a43");
    RunServer(dataDir, home, "map training\nrunframes 5\nsavegame good\n");
    const std::string saves = home + "/fakk/save/";
    const std::string good  = ReadText(saves + "good.sav");
    XCTAssertGreaterThan(good.size(), 64u);
    if (good.size() <= 64) {
        return;
    }
    auto forge = [&](const std::string &name, std::string bytes) {
        WriteText(saves + name + ".sav", bytes);
        fakktest::CopyDiskFile(saves + "good.ssv", saves + name + ".ssv");
        fakktest::CopyDiskFile(saves + "good.spv", saves + name + ".spv");
    };
    std::string magic = good;
    magic[0]          = 'X';
    forge("magic", magic);
    std::string version = good;
    version[42]         = 9;   // savegame version 9
    forge("version", version);
    std::string api = good;
    api[38]         = 3;       // game API 3
    forge("api", api);
    forge("truncated", good.substr(0, good.size() / 2));

    const Run run = RunServer(dataDir, home,
                              "map training\nrunframes 5\nloadgame magic\nloadgame version\nloadgame api\n"
                              "loadgame truncated\nstatehash\nloadgame good\nstatehash\n");
    for (const char *name : {"magic", "version", "api", "truncated"}) {
        XCTAssertTrue(run.log.find(std::string("loadgame ") + name + ": refused: ") != std::string::npos, "%s: %s",
                      name, run.log.c_str());
    }
    const auto hashes = StateHashes(run.log);
    XCTAssertEqual(hashes.size(), 2u);
    if (hashes.size() == 2) {
        XCTAssertEqual(hashes[0].map, std::string("training"));   // the running level carried on
        XCTAssertEqual(hashes[0].time, 400);
        XCTAssertTrue(run.log.find("Loaded good (training)") != std::string::npos);
    }
}
