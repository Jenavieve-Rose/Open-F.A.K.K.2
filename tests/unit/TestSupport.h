// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - shared helpers for the unit tests.
#pragma once

#include "fakktest.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace fakktest {

struct ZipItem {
    std::string          name;
    std::vector<uint8_t> data;
    bool                 deflate    = false;
    bool                 corruptCrc = false;
};

// Builds a zip archive in memory.
std::vector<uint8_t> BuildZip(const std::vector<ZipItem> &items, const std::string &comment = std::string());

// Writes bytes to a new temporary file and returns its path.
std::string WriteTempFile(const std::vector<uint8_t> &bytes, const char *extension);

std::vector<uint8_t> Bytes(const std::string &text);

void PutU16(std::vector<uint8_t> &out, uint16_t value);
void PutU32(std::vector<uint8_t> &out, uint32_t value);

// A new, empty directory under the system temporary folder.
std::string MakeTempDirectory(const char *label);
bool        MakeDirectories(const std::string &path);
void        RemoveTree(const std::string &path);
bool        CopyDiskFile(const std::string &from, const std::string &to);
// A symbolic link where the system allows one, else a hard link, else a copy.
bool        LinkFile(const std::string &target, const std::string &link);
bool        WriteBytes(const std::string &path, const std::vector<uint8_t> &bytes);
bool        IsDirectory(const std::string &path);
std::string ParentDirectory(const std::string &path);
// name ends in "." + extension (lower case), ignoring case.
bool HasExtension(const std::string &name, const char *extension);
// File names in a directory, sorted; empty when it cannot be read.
std::vector<std::string> ListDirectory(const std::string &path);

// The folder of the running test binary.
std::string ExecutableDirectory();
// A tool built beside the tests (fakkded, fakkassets), or "".
std::string FindTool(const char *name);
// Runs a program, waits, and returns its exit status; output gets stdout and stderr.
int RunProcess(const std::string &program, const std::vector<std::string> &arguments,
               const std::vector<std::pair<std::string, std::string>> &environment, std::string *output);

// Path of the retail "fakk" folder, or "" when it is not available.
// Order: $FAKK2_DATA_DIR, then "Heavy Metal - FAKK 2/fakk" beside the project.
std::string RetailDataDirectory();

// Folder of the 32 compiled example maps from Ritual's released tools
// ("fakk2-master/fakk/maps/example" beside the project, or
// $FAKK2_EXAMPLES_DIR), or "" when absent.
std::string ExampleMapsDirectory();

// Absolute path of a file in the project tree, given relative to its root.
std::string ProjectPath(const char *relative);

} // namespace fakktest

// Skips the calling test when the retail game data is not on this machine.
#define FAKK_REQUIRE_RETAIL_DATA(directoryVariable)                                                 \
    const std::string directoryVariable = fakktest::RetailDataDirectory();                          \
    if (directoryVariable.empty()) {                                                                \
        XCTSkip("Retail game data not found. Set FAKK2_DATA_DIR to the \"fakk\" folder.");        \
    }

// True in a sanitized build (FAKK2_SANITIZE), where speed checks do not hold.
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define FAKK_SANITIZED 1
#endif
#endif
#if !defined(FAKK_SANITIZED) && defined(__SANITIZE_ADDRESS__)
#define FAKK_SANITIZED 1
#endif
#ifndef FAKK_SANITIZED
#define FAKK_SANITIZED 0
#endif

// Skips the calling test when the example maps are not on this machine.
#define FAKK_REQUIRE_EXAMPLE_MAPS(directoryVariable)                                                \
    const std::string directoryVariable = fakktest::ExampleMapsDirectory();                         \
    if (directoryVariable.empty()) {                                                                \
        XCTSkip("Example maps not found. Set FAKK2_EXAMPLES_DIR to fakk2-master/fakk/maps/example."); \
    }
