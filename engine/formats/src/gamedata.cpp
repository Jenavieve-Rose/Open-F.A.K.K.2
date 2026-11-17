// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - locating and summarising a retail "fakk" data folder.

#include "fakk/gamedata.h"

#include <algorithm>
#include <dirent.h>
#include <sys/stat.h>
#include <utility>

namespace fakk {

namespace {

bool HasPk3Extension(const std::string &name)
{
    if (name.size() < 5) {
        return false;
    }
    return NormalizePakPath(name.substr(name.size() - 4)) == ".pk3";
}

} // namespace

size_t GameData::fileCount() const
{
    size_t count = 0;
    for (const auto &pak : paks) {
        for (const PakEntry &entry : pak->entries()) {
            if (!entry.isDirectory()) {
                ++count;
            }
        }
    }
    return count;
}

std::map<std::string, size_t> GameData::census() const
{
    std::map<std::string, size_t> counts;
    for (const auto &pak : paks) {
        for (const PakEntry &entry : pak->entries()) {
            if (!entry.isDirectory()) {
                ++counts[entry.extension()];
            }
        }
    }
    return counts;
}

const PakEntry *GameData::find(std::string_view name, const PakFile **owner) const
{
    for (auto it = paks.rbegin(); it != paks.rend(); ++it) {
        if (const PakEntry *entry = (*it)->find(name)) {
            if (owner) {
                *owner = it->get();
            }
            return entry;
        }
    }
    return nullptr;
}

bool LooksLikeGameDirectory(const std::string &directory)
{
    struct stat st;
    const std::string pak0 = directory + "/pak0.pk3";
    return stat(pak0.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool OpenGameData(const std::string &directory, GameData &out, std::string *error)
{
    out.directory = directory;
    out.paks.clear();

    DIR *dir = opendir(directory.c_str());
    if (!dir) {
        if (error) {
            *error = directory + ": cannot open directory";
        }
        return false;
    }
    std::vector<std::string> names;
    while (const dirent *item = readdir(dir)) {
        const std::string name = item->d_name;
        if (HasPk3Extension(name)) {
            names.push_back(name);
        }
    }
    closedir(dir);

    if (names.empty()) {
        if (error) {
            *error = directory + ": no .pk3 archives found";
        }
        return false;
    }

    // Order by case-folded name so pak0 < pak1 < ... regardless of how the
    // files are capitalised on disk.
    std::vector<std::pair<std::string, std::string>> ordered;
    ordered.reserve(names.size());
    for (const std::string &name : names) {
        ordered.emplace_back(NormalizePakPath(name), name);
    }
    std::sort(ordered.begin(), ordered.end());

    for (const auto &item : ordered) {
        auto pak = PakFile::Open(directory + "/" + item.second, error);
        if (!pak) {
            out.paks.clear();
            return false;
        }
        out.paks.push_back(std::move(pak));
    }
    return true;
}

} // namespace fakk
