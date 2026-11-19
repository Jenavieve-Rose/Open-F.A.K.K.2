// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - headless boot: fakkded mounts the retail data, runs
// default.cfg and quits cleanly. (Suite T1.8)

#include "TestSupport.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <sstream>

FAKK_TEST(EngineBootTests, testHeadlessBootExitsCleanlyWithinFiveSeconds)
{
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);

    // fakkded is built beside the tests (the test targets depend on it).
    const std::string tool = fakktest::FindTool("fakkded");
    XCTAssertFalse(tool.empty(), "fakkded not found near %s", fakktest::ExecutableDirectory().c_str());
    if (tool.empty()) {
        return;
    }
    const std::string writePath = fakktest::MakeTempDirectory("t18");

    std::string log;
    const auto  start  = std::chrono::steady_clock::now();
    const int   status = fakktest::RunProcess(
        tool, {"+set", "dedicated", "1", "+set", "fs_homepath", writePath, "+exec", "default.cfg", "+quit"},
        {{"FAKK2_DATA_DIR", fakkDir}}, &log);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

    XCTAssertEqual(status, 0, "%s", log.c_str());
    XCTAssertLessThan(seconds, 5.0);
    XCTAssertTrue(log.find("12246 files in pk3 files") != std::string::npos, "%s", log.c_str());
    XCTAssertTrue(log.find("execing default.cfg") != std::string::npos, "%s", log.c_str());
    XCTAssertTrue(log.find("Common Initialization Complete") != std::string::npos, "%s", log.c_str());

    std::istringstream lines(log);
    for (std::string line; std::getline(lines, line);) {
        std::string lower = line;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        XCTAssertFalse(lower.find("error") != std::string::npos || lower.find("warning") != std::string::npos,
                       "log line: %s", line.c_str());
    }
}
