// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - fakktests: runs the unit tests from the command line.
//
//   fakktests [--list] [Suite | Suite/testName ...]
//
// With no names every test runs. Exit status: 0 when nothing failed
// (skipped tests do not fail), 1 otherwise.
#include "fakktest.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

namespace {

int g_failures = 0;

void CountFailure(const char *file, int line, const std::string &message)
{
    ++g_failures;
    std::fprintf(stderr, "%s:%d: error: %s\n", file, line, message.c_str());
}

// Names select suites or suite/test; a name starting with '-' leaves one out.
bool Selected(const fakktest::TestCase &test, const std::set<std::string> &names)
{
    bool anyIncluded = false;
    for (const std::string &name : names) {
        if (name[0] == '-') {
            if (name.substr(1) == test.suite || name.substr(1) == test.suite + "/" + test.name) {
                return false;
            }
        } else {
            anyIncluded = true;
        }
    }
    return !anyIncluded || names.count(test.suite) || names.count(test.suite + "/" + test.name);
}

} // namespace

int main(int argc, char **argv)
{
    std::set<std::string> names;
    bool                  list = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--list") == 0) {
            list = true;
        } else {
            names.insert(argv[i]);
        }
    }
    fakktest::SetFailureHandler(CountFailure);

    size_t ran = 0, failed = 0, skipped = 0;
    std::set<std::string> matchedNames;
    for (const fakktest::TestCase &test : fakktest::Registry()) {
        if (!Selected(test, names)) {
            continue;
        }
        matchedNames.insert(test.suite);
        matchedNames.insert(test.suite + "/" + test.name);
        if (list) {
            std::printf("%s/%s\n", test.suite.c_str(), test.name.c_str());
            continue;
        }
        const int  before = g_failures;
        const auto start  = std::chrono::steady_clock::now();
        std::printf("[ RUN  ] %s/%s\n", test.suite.c_str(), test.name.c_str());
        std::fflush(stdout);
        bool        skip = false;
        std::string why;
        try {
            if (fakktest::TestFunction setUp = fakktest::SetUpFor(test.suite)) {
                setUp();
            }
            test.body();
        } catch (const fakktest::Skip &s) {
            skip = true;
            why  = s.message;
        } catch (const std::exception &e) {
            CountFailure(test.file, test.line, std::string("uncaught exception: ") + e.what());
        }
        const double seconds =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        ++ran;
        if (g_failures != before) {
            ++failed;
            std::printf("[ FAIL ] %s/%s (%.3f s)\n", test.suite.c_str(), test.name.c_str(), seconds);
        } else if (skip) {
            ++skipped;
            std::printf("[ SKIP ] %s/%s: %s\n", test.suite.c_str(), test.name.c_str(), why.c_str());
        } else {
            std::printf("[   OK ] %s/%s (%.3f s)\n", test.suite.c_str(), test.name.c_str(), seconds);
        }
        std::fflush(stdout);
    }
    for (const std::string &name : names) {
        if (name[0] != '-' && !matchedNames.count(name)) {
            std::fprintf(stderr, "fakktests: no test or suite named %s\n", name.c_str());
            return 1;
        }
    }
    if (!list) {
        std::printf("%zu tests: %zu passed, %zu failed, %zu skipped\n", ran, ran - failed - skipped, failed, skipped);
    }
    return failed == 0 ? 0 : 1;
}
