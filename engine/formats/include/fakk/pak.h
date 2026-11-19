// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - read-only access to .pk3 (zip) archives.
#pragma once

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace fakk {

struct PakEntry {
    std::string name;             // as stored in the archive
    std::string key;              // lower-case, forward slashes; used for lookups
    uint32_t    compressedSize   = 0;
    uint32_t    uncompressedSize = 0;
    uint32_t    crc32            = 0;
    uint16_t    method           = 0; // 0 = stored, 8 = deflate
    uint64_t    localHeaderOffset = 0;

    bool isDirectory() const { return !name.empty() && name.back() == '/'; }
    // Lower-case extension without the dot, or "" if there is none.
    std::string extension() const;
};

// Lower-cases and converts backslashes to forward slashes, the way the game
// scripts expect paths to be matched.
std::string NormalizePakPath(std::string_view path);

class PakFile {
public:
    // Returns nullptr and sets *error on failure.
    static std::unique_ptr<PakFile> Open(const std::string &path, std::string *error);

    ~PakFile();
    PakFile(const PakFile &)            = delete;
    PakFile &operator=(const PakFile &) = delete;

    const std::string           &path() const { return path_; }
    const std::vector<PakEntry> &entries() const { return entries_; }

    // Case-insensitive, separator-insensitive lookup. nullptr if absent.
    const PakEntry *find(std::string_view name) const;

    // Reads and decompresses a whole entry, verifying its CRC-32.
    bool read(const PakEntry &entry, std::vector<uint8_t> &out, std::string *error) const;

    // Reads at most `maxBytes` from the start of an entry without
    // decompressing the rest. No CRC check. Used for header inspection.
    bool readPrefix(const PakEntry &entry, size_t maxBytes, std::vector<uint8_t> &out, std::string *error) const;

private:
    PakFile() = default;
    bool load(std::string *error);
    bool locateData(const PakEntry &entry, uint64_t &dataOffset, std::string *error) const;
    bool inflateEntry(const PakEntry &entry, size_t wanted, std::vector<uint8_t> &out, std::string *error) const;
    // Reads count bytes at offset. One reader at a time: several threads may share a pak.
    bool readAt(uint64_t offset, void *dst, size_t count) const;

    std::string           path_;
    mutable std::ifstream file_;
    mutable std::mutex    mutex_;
    uint64_t              fileSize_ = 0;
    std::vector<PakEntry> entries_;
    std::vector<uint32_t> sorted_; // entry indices ordered by key
};

} // namespace fakk
