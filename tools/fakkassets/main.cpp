// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - fakkassets: inspect and validate a retail "fakk" data folder.
//
//   fakkassets census <fakk-dir>   file counts per extension
//   fakkassets verify <fakk-dir>   header checks for every .bsp and .ftx
//
// Exit status: 0 success, 1 validation failure, 2 usage or I/O error.

#include "fakk/bsp.h"
#include "fakk/ftx.h"
#include "fakk/gamedata.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {

int Usage()
{
    std::fprintf(stderr, "usage: fakkassets census <fakk-dir>\n"
                         "       fakkassets verify <fakk-dir>\n");
    return 2;
}

int Census(const fakk::GameData &data)
{
    for (const auto &pak : data.paks) {
        std::printf("%s: %zu entries\n", pak->path().c_str(), pak->entries().size());
    }

    std::vector<std::pair<std::string, size_t>> rows;
    for (const auto &item : data.census()) {
        rows.emplace_back(item.first, item.second);
    }
    std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });

    std::printf("\n%zu files\n", data.fileCount());
    for (const auto &row : rows) {
        std::printf("%8zu  %s\n", row.second, row.first.empty() ? "(none)" : row.first.c_str());
    }
    return 0;
}

int Verify(const fakk::GameData &data)
{
    size_t bspOk = 0, bspBad = 0, ftxOk = 0, ftxBad = 0, ftxExact = 0;

    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.isDirectory()) {
                continue;
            }
            const std::string    ext = entry.extension();
            std::vector<uint8_t> head;
            std::string          error;

            if (ext == "bsp") {
                fakk::BspHeader header;
                const bool      ok = pak->readPrefix(entry, fakk::kBspHeaderSize, head, &error)
                                  && fakk::ParseBspHeader(head.data(), head.size(), header, &error)
                                  && fakk::ValidateBspLumps(header, entry.uncompressedSize, &error);
                if (ok) {
                    ++bspOk;
                } else {
                    ++bspBad;
                    std::printf("FAIL %s: %s\n", entry.name.c_str(), error.c_str());
                }
            } else if (ext == "ftx") {
                fakk::FtxHeader header;
                const bool      ok = pak->readPrefix(entry, fakk::kFtxHeaderSize, head, &error)
                                  && fakk::ParseFtxHeader(head.data(), head.size(), header, &error)
                                  && fakk::ValidateFtxSize(header, entry.uncompressedSize, &error);
                if (ok) {
                    ++ftxOk;
                    if (entry.uncompressedSize == fakk::kFtxHeaderSize + fakk::FtxBaseLevelBytes(header)) {
                        ++ftxExact;
                    }
                } else {
                    ++ftxBad;
                    std::printf("FAIL %s: %s\n", entry.name.c_str(), error.c_str());
                }
            }
        }
    }

    std::printf("bsp: %zu ok, %zu failed\n", bspOk, bspBad);
    std::printf("ftx: %zu ok, %zu failed (%zu are exactly header plus one level)\n", ftxOk, ftxBad, ftxExact);
    return (bspBad == 0 && ftxBad == 0) ? 0 : 1;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc != 3) {
        return Usage();
    }
    const std::string command = argv[1];
    if (command != "census" && command != "verify") {
        return Usage();
    }

    fakk::GameData data;
    std::string    error;
    if (!fakk::OpenGameData(argv[2], data, &error)) {
        std::fprintf(stderr, "fakkassets: %s\n", error.c_str());
        return 2;
    }
    return command == "census" ? Census(data) : Verify(data);
}
