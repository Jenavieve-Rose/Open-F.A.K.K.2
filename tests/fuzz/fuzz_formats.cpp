// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - time-boxed mutation fuzzer for the engine/formats loaders
// (standard audit item S5). Apple's clang ships no libFuzzer runtime, so this
// is a small stand-alone driver built with AddressSanitizer and
// UndefinedBehaviorSanitizer by scripts/fuzz.sh. Any sanitizer report aborts
// the run with a non-zero exit, and the crashing input is kept.
//
//   fuzz_formats <pk3|bsp|ftx|sav|spv|ssv> <seconds> <work-dir> [seed]

#include "fakk/bsp.h"
#include "fakk/ftx.h"
#include "fakk/pak.h"
#include "fakk/save.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>
#include <zlib.h>

namespace {

using Bytes = std::vector<uint8_t>;

void PutU16(Bytes &out, uint32_t v)
{
    out.push_back(static_cast<uint8_t>(v & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

void PutU32(Bytes &out, uint32_t v)
{
    PutU16(out, v & 0xFFFF);
    PutU16(out, v >> 16);
}

Bytes Deflate(const Bytes &in)
{
    z_stream zs = {};
    deflateInit2(&zs, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    Bytes out(deflateBound(&zs, static_cast<uLong>(in.size())));
    zs.next_in   = const_cast<Bytef *>(in.data());
    zs.avail_in  = static_cast<uInt>(in.size());
    zs.next_out  = out.data();
    zs.avail_out = static_cast<uInt>(out.size());
    deflate(&zs, Z_FINISH);
    out.resize(zs.total_out);
    deflateEnd(&zs);
    return out;
}

// A small archive: one stored file, one deflated file, one directory.
Bytes SeedPk3()
{
    struct Item {
        std::string name;
        Bytes       data;
        bool        deflate;
    };
    const std::string text(300, 'a');
    const Item        items[] = {
        {"scripts/a.shader", Bytes(text.begin(), text.end()), false},
        {"maps/b.scr", Bytes(text.begin(), text.end()), true},
        {"textures/", Bytes(), false},
    };
    Bytes                 zip;
    std::vector<uint32_t> offsets, crcs, packed;
    for (const Item &item : items) {
        const Bytes payload = item.deflate ? Deflate(item.data) : item.data;
        offsets.push_back(static_cast<uint32_t>(zip.size()));
        crcs.push_back(static_cast<uint32_t>(crc32(0, item.data.data(), static_cast<uInt>(item.data.size()))));
        packed.push_back(static_cast<uint32_t>(payload.size()));
        PutU32(zip, 0x04034b50);
        PutU16(zip, 20);
        PutU16(zip, 0);
        PutU16(zip, item.deflate ? 8 : 0);
        PutU32(zip, 0);
        PutU32(zip, crcs.back());
        PutU32(zip, packed.back());
        PutU32(zip, static_cast<uint32_t>(item.data.size()));
        PutU16(zip, static_cast<uint32_t>(item.name.size()));
        PutU16(zip, 0);
        zip.insert(zip.end(), item.name.begin(), item.name.end());
        zip.insert(zip.end(), payload.begin(), payload.end());
    }
    const uint32_t central = static_cast<uint32_t>(zip.size());
    for (size_t i = 0; i < 3; ++i) {
        PutU32(zip, 0x02014b50);
        PutU16(zip, 20);
        PutU16(zip, 20);
        PutU16(zip, 0);
        PutU16(zip, items[i].deflate ? 8 : 0);
        PutU32(zip, 0);
        PutU32(zip, crcs[i]);
        PutU32(zip, packed[i]);
        PutU32(zip, static_cast<uint32_t>(items[i].data.size()));
        PutU16(zip, static_cast<uint32_t>(items[i].name.size()));
        PutU16(zip, 0);
        PutU16(zip, 0);
        PutU16(zip, 0);
        PutU16(zip, 0);
        PutU32(zip, 0);
        PutU32(zip, offsets[i]);
        zip.insert(zip.end(), items[i].name.begin(), items[i].name.end());
    }
    const uint32_t size = static_cast<uint32_t>(zip.size()) - central;
    PutU32(zip, 0x06054b50);
    PutU16(zip, 0);
    PutU16(zip, 0);
    PutU16(zip, 3);
    PutU16(zip, 3);
    PutU32(zip, size);
    PutU32(zip, central);
    PutU16(zip, 0);
    return zip;
}

Bytes SeedBsp()
{
    Bytes out;
    PutU32(out, fakk::kBspIdent);
    PutU32(out, static_cast<uint32_t>(fakk::kBspVersion));
    PutU32(out, 0);
    uint32_t offset = static_cast<uint32_t>(fakk::kBspHeaderSize);
    for (int i = 0; i < fakk::kBspLumpCount; ++i) {
        const uint32_t length = 2 * static_cast<uint32_t>(fakk::BspLumpRecordSize(i));
        PutU32(out, offset);
        PutU32(out, length);
        offset += length;
    }
    out.resize(offset, 0x5A);
    return out;
}

Bytes SeedFtx()
{
    Bytes out;
    PutU32(out, 8);
    PutU32(out, 4);
    PutU32(out, 1);
    out.resize(fakk::kFtxHeaderSize + 8 * 4 * 4, 0x7F);
    return out;
}

void PutString(Bytes &out, const std::string &s)
{
    PutU32(out, static_cast<uint32_t>(s.size()));
    out.insert(out.end(), s.begin(), s.end());
}

void PutObject(Bytes &out, const std::string &cls, uint32_t index, uint32_t size, int32_t entnum)
{
    PutU32(out, entnum >= 0 ? fakk::kArchiveTypeEntity : fakk::kArchiveTypeObject);
    PutU32(out, size);
    PutString(out, cls);
    if (entnum >= 0) {
        PutU32(out, static_cast<uint32_t>(entnum));
        PutU32(out, 0);
    }
    PutU32(out, index);
    out.insert(out.end(), size, 0x33);
}

void PutArchiveHeader(Bytes &out)
{
    PutU32(out, fakk::kArchiveIdent);
    PutU32(out, fakk::kArchiveVersion);
    PutString(out, "FAKK Archive Version 4");
    PutU32(out, 32);
}

Bytes SeedSav()
{
    Bytes out;
    PutArchiveHeader(out);
    PutU32(out, 4);
    PutU32(out, static_cast<uint32_t>(fakk::kSavegameVersion));
    PutU32(out, 1);
    out.insert(out.end(), 9, 0x01);
    uint32_t index = 1;
    for (const char *cls : fakk::kLevelGlobalClasses) {
        PutObject(out, cls, index++, 6, -1);
    }
    PutU32(out, 8);
    PutU32(out, 2);
    PutObject(out, "World", index++, 10, 1022);
    PutObject(out, "Player", index++, 10, 0);
    PutObject(out, "Entity", index++, 10, 3);
    out.insert(out.end(), 4, 0x02);
    return out;
}

Bytes SeedSpv()
{
    Bytes out;
    PutArchiveHeader(out);
    PutU32(out, static_cast<uint32_t>(fakk::kPersistentVersion));
    PutObject(out, "ScriptVariableList", 1, 12, -1);
    out.insert(out.end(), 6, 0x04);
    return out;
}

Bytes SeedSsv()
{
    Bytes out(240, 0);
    const char *map = "training", *slot = "training0000";
    std::memcpy(&out[72], map, std::strlen(map));
    std::memcpy(&out[136], slot, std::strlen(slot));
    out[200] = 3;
    return out;
}

void Mutate(Bytes &data, std::mt19937_64 &rng)
{
    static const uint32_t kInteresting[] = {0u, 1u, 0x7Fu, 0x80u, 0xFFu, 0x7FFFu, 0xFFFFu, 0x7FFFFFFFu,
                                            0x80000000u, 0xFFFFFFFFu, 0xFFFFFFFEu, 12u, 4096u, 4097u};
    const int rounds = 1 + static_cast<int>(rng() % 8);
    for (int r = 0; r < rounds; ++r) {
        if (data.empty()) {
            data.push_back(static_cast<uint8_t>(rng()));
            continue;
        }
        const size_t at = rng() % data.size();
        switch (rng() % 7) {
        case 0: data[at] ^= static_cast<uint8_t>(1u << (rng() % 8)); break;
        case 1: data[at] = static_cast<uint8_t>(rng()); break;
        case 2: { // overwrite a little-endian u32 with an interesting value
            const uint32_t v = kInteresting[rng() % (sizeof kInteresting / sizeof kInteresting[0])];
            for (size_t i = 0; i < 4 && at + i < data.size(); ++i) {
                data[at + i] = static_cast<uint8_t>(v >> (8 * i));
            }
            break;
        }
        case 3: data.resize(at); break; // truncate
        case 4: { // duplicate a chunk
            const size_t len = 1 + rng() % 64;
            const size_t end = at + len < data.size() ? at + len : data.size();
            const Bytes  chunk(data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(end));
            data.insert(data.begin() + static_cast<std::ptrdiff_t>(rng() % data.size()), chunk.begin(), chunk.end());
            break;
        }
        case 5: { // erase a chunk
            const size_t len = 1 + rng() % 64;
            const size_t end = at + len < data.size() ? at + len : data.size();
            data.erase(data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(end));
            break;
        }
        default: data.push_back(static_cast<uint8_t>(rng())); break;
        }
    }
}

bool WriteFile(const std::string &path, const Bytes &data)
{
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) {
        return false;
    }
    const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    return std::fclose(f) == 0 && ok;
}

void RunPk3(const std::string &path)
{
    std::string error;
    auto        pak = fakk::PakFile::Open(path, &error);
    if (!pak) {
        return;
    }
    for (const fakk::PakEntry &entry : pak->entries()) {
        Bytes out;
        pak->read(entry, out, &error);
        pak->readPrefix(entry, 16, out, &error);
        (void)entry.extension();
        (void)pak->find(entry.name);
    }
}

void RunSave(const std::string &target, const Bytes &data)
{
    std::string error;
    if (target == "sav") {
        fakk::LevelSave save;
        fakk::ParseLevelSave(data.data(), data.size(), save, &error);
    } else if (target == "spv") {
        fakk::PersistentSave save;
        fakk::ParsePersistentSave(data.data(), data.size(), save, &error);
    } else {
        fakk::ServerSaveInfo info;
        fakk::ParseServerSaveInfo(data.data(), data.size(), info, &error);
    }
}

void RunBsp(const Bytes &data)
{
    fakk::BspHeader header;
    std::string     error;
    if (fakk::ParseBspHeader(data.data(), data.size(), header, &error)) {
        fakk::ValidateBspLumps(header, data.size(), &error);
    }
}

void RunFtx(const Bytes &data)
{
    fakk::FtxHeader header;
    std::string     error;
    if (fakk::ParseFtxHeader(data.data(), data.size(), header, &error)) {
        (void)fakk::FtxBaseLevelBytes(header);
        fakk::ValidateFtxSize(header, data.size(), &error);
    }
}

} // namespace

int main(int argc, char **argv)
{
    if (argc < 4) {
        std::fprintf(stderr, "usage: %s <pk3|bsp|ftx> <seconds> <work-dir> [seed]\n", argv[0]);
        return 2;
    }
    const std::string target  = argv[1];
    const long        seconds = std::strtol(argv[2], nullptr, 10);
    const std::string work    = argv[3];
    const uint64_t    seed    = argc > 4 ? std::strtoull(argv[4], nullptr, 10) : std::random_device{}();

    Bytes base;
    if (target == "pk3") {
        base = SeedPk3();
    } else if (target == "bsp") {
        base = SeedBsp();
    } else if (target == "ftx") {
        base = SeedFtx();
    } else if (target == "sav") {
        base = SeedSav();
    } else if (target == "spv") {
        base = SeedSpv();
    } else if (target == "ssv") {
        base = SeedSsv();
    } else {
        std::fprintf(stderr, "unknown target %s\n", target.c_str());
        return 2;
    }

    std::mt19937_64 rng(seed);
    const auto      deadline = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    const std::string input  = work + "/current." + target; // left behind if a sanitizer aborts
    uint64_t        runs     = 0;
    while (std::chrono::steady_clock::now() < deadline) {
        for (int batch = 0; batch < 256; ++batch, ++runs) {
            Bytes data = base;
            Mutate(data, rng);
            if (target == "pk3") {
                if (!WriteFile(input, data)) {
                    std::perror(input.c_str());
                    return 2;
                }
                RunPk3(input);
            } else {
                WriteFile(input, data);
                if (target == "bsp") {
                    RunBsp(data);
                } else if (target == "ftx") {
                    RunFtx(data);
                } else {
                    RunSave(target, data);
                }
            }
        }
    }
    std::remove(input.c_str());
    std::printf("%s: %llu inputs in %ld s, seed %llu, no sanitizer reports\n", target.c_str(),
                static_cast<unsigned long long>(runs), seconds, static_cast<unsigned long long>(seed));
    return 0;
}
