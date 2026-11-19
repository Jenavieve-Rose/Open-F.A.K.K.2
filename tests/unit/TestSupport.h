// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - shared helpers for the unit tests.
#pragma once

#import <XCTest/XCTest.h>

#include <cstdint>
#include <string>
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
        XCTSkip(@"Retail game data not found. Set FAKK2_DATA_DIR to the \"fakk\" folder.");        \
    }

// Skips the calling test when the example maps are not on this machine.
#define FAKK_REQUIRE_EXAMPLE_MAPS(directoryVariable)                                                \
    const std::string directoryVariable = fakktest::ExampleMapsDirectory();                         \
    if (directoryVariable.empty()) {                                                                \
        XCTSkip(@"Example maps not found. Set FAKK2_EXAMPLES_DIR to fakk2-master/fakk/maps/example."); \
    }
