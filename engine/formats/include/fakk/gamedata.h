// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - locating and summarising a retail "fakk" data folder.
#pragma once

#include "fakk/pak.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fakk {

struct GameData {
    std::string                           directory;
    std::vector<std::unique_ptr<PakFile>> paks; // ascending name order: later paks override earlier ones

    // Number of file (non-directory) entries across all paks.
    size_t fileCount() const;

    // File counts keyed by lower-case extension ("" for none).
    std::map<std::string, size_t> census() const;

    // Looks a file up the way the engine does: the last pak that has it wins.
    // *pak receives the archive that owns the returned entry.
    const PakEntry *find(std::string_view name, const PakFile **pak = nullptr) const;
};

// True if `directory` looks like a FAKK2 data folder (contains pak0.pk3).
bool LooksLikeGameDirectory(const std::string &directory);

// Opens every .pk3 directly inside `directory`. Fails if there is none or any
// archive is unreadable.
bool OpenGameData(const std::string &directory, GameData &out, std::string *error);

} // namespace fakk
