// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - time-boxed mutation fuzzer for the engine's untrusted-input
// parsers (standard audit item S5, phase 1). Built with AddressSanitizer and
// UndefinedBehaviorSanitizer by scripts/fuzz.sh, like fuzz_formats.
//
//   fuzz_engine <msg|huff|text|zip> <seconds> <work-dir> [seed]
//
//   msg   delta entityState_t / playerState_t decoding and raw message reads
//   huff  Huff_Decompress of connection packets
//   text  COM_Parse, COM_ParseExt, Cmd_TokenizeString, info strings, Com_Filter,
//         FS_IsSafeWritePath
//   zip   the minizip reader the filesystem loads pk3 files with
//
// ERR_DROP is the engine's answer to a bad packet: it is caught here on the
// engine's abortframe, as Com_Frame does, and counts as a handled input. The
// Run functions use only static C buffers, because longjmp skips destructors.

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmacro-redefined"
#include "q_shared.h"
#include "qcommon.h"
#include "unzip.h"
#pragma clang diagnostic pop

#include <chrono>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

extern "C" jmp_buf abortframe;

namespace {

using Bytes = std::vector<uint8_t>;

void CoreInit()
{
    Z_InitMemory();
    Cmd_Init();
    Cvar_Init();
    Com_InitHunkMemory();
    com_basegame = Cvar_Get("com_basegame", BASEGAME, CVAR_INIT);
    com_protocol = Cvar_Get("com_protocol", va("%i", PROTOCOL_VERSION), CVAR_INIT);
}

entityState_t BaselineEntity()
{
    entityState_t e;
    std::memset(&e, 0, sizeof(e));
    e.number    = 42;
    e.origin[0] = 128.0f;
    e.modelindex = 7;
    return e;
}

playerState_t BaselinePlayer()
{
    playerState_t p;
    std::memset(&p, 0, sizeof(p));
    p.origin[2] = 24.0f;
    p.stats[3]  = 100;
    return p;
}

// A real message: an entity delta, a player-state delta and a string.
Bytes SeedMsg()
{
    std::vector<byte> buffer(MAX_MSGLEN);
    msg_t             msg;
    MSG_Init(&msg, buffer.data(), buffer.size());

    entityState_t from = BaselineEntity(), to = from;
    to.origin[0] = 140.5f;
    to.angles[1] = 90.0f;
    to.frame     = 3;
    to.surfaces[5] = 1;
    MSG_WriteDeltaEntity(&msg, &from, &to, qtrue);

    playerState_t pfrom = BaselinePlayer(), pto = pfrom;
    pto.velocity[0] = 300.0f;
    pto.stats[3]    = 75;
    pto.ammo_amount[2] = 12;
    MSG_WriteDeltaPlayerstate(&msg, &pfrom, &pto);
    MSG_WriteString(&msg, "print \"hello\"");
    return Bytes(buffer.begin(), buffer.begin() + static_cast<long>(msg.cursize));
}

Bytes SeedHuff()
{
    std::vector<byte> buffer(MAX_MSGLEN);
    const char       *text = "\xff\xff\xff\xff\x02" "connect \"\\name\\Julie\\rate\\25000\\snaps\\20\\protocol\\1\"";
    const size_t      length = std::strlen(text);
    std::memcpy(buffer.data(), text, length);
    msg_t msg;
    std::memset(&msg, 0, sizeof(msg));
    msg.data    = buffer.data();
    msg.maxsize = buffer.size();
    msg.cursize = length;
    Huff_Compress(&msg, 13);
    return Bytes(buffer.begin(), buffer.begin() + static_cast<long>(msg.cursize));
}

Bytes SeedText()
{
    const char *text = "\\name\\Julie\\skill\\2\\model\\julie_base\n"
                       "maps/*.bsp pak[0-4].pk3 save/slot?/quick.ssv\n"
                       "{ \"key\" \"value\" } // comment\n/* block */ 42 3.5 -7\n";
    return Bytes(text, text + std::strlen(text));
}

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

// A stored zip with two files, enough for minizip's central directory walk.
Bytes SeedZip()
{
    struct Item {
        std::string name;
        std::string data;
    };
    const Item items[] = {{"scripts/a.scr", "print hello"}, {"maps/b.txt", std::string(300, 'x')}};
    Bytes      out, central;
    for (const Item &item : items) {
        const uint32_t offset = static_cast<uint32_t>(out.size());
        const uint32_t crc    = static_cast<uint32_t>(
            crc32(0, reinterpret_cast<const Bytef *>(item.data.data()), static_cast<uInt>(item.data.size())));
        PutU32(out, 0x04034b50); PutU16(out, 10); PutU16(out, 0); PutU16(out, 0); PutU16(out, 0); PutU16(out, 0);
        PutU32(out, crc); PutU32(out, static_cast<uint32_t>(item.data.size())); PutU32(out, static_cast<uint32_t>(item.data.size()));
        PutU16(out, static_cast<uint32_t>(item.name.size())); PutU16(out, 0);
        out.insert(out.end(), item.name.begin(), item.name.end());
        out.insert(out.end(), item.data.begin(), item.data.end());

        PutU32(central, 0x02014b50); PutU16(central, 20); PutU16(central, 10); PutU16(central, 0); PutU16(central, 0);
        PutU16(central, 0); PutU16(central, 0); PutU32(central, crc);
        PutU32(central, static_cast<uint32_t>(item.data.size())); PutU32(central, static_cast<uint32_t>(item.data.size()));
        PutU16(central, static_cast<uint32_t>(item.name.size())); PutU16(central, 0); PutU16(central, 0);
        PutU16(central, 0); PutU16(central, 0); PutU32(central, 0); PutU32(central, offset);
        central.insert(central.end(), item.name.begin(), item.name.end());
    }
    const uint32_t centralOffset = static_cast<uint32_t>(out.size());
    out.insert(out.end(), central.begin(), central.end());
    PutU32(out, 0x06054b50); PutU16(out, 0); PutU16(out, 0); PutU16(out, 2); PutU16(out, 2);
    PutU32(out, static_cast<uint32_t>(central.size())); PutU32(out, centralOffset); PutU16(out, 0);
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
        switch (rng() % 8) {
        case 0: data[at] ^= static_cast<uint8_t>(1u << (rng() % 8)); break;
        case 1: data[at] = static_cast<uint8_t>(rng()); break;
        case 2: {
            const uint32_t v = kInteresting[rng() % (sizeof kInteresting / sizeof kInteresting[0])];
            for (size_t i = 0; i < 4 && at + i < data.size(); ++i) {
                data[at + i] = static_cast<uint8_t>(v >> (8 * i));
            }
            break;
        }
        case 3: data.resize(at); break;
        case 4: {
            const size_t len = 1 + rng() % 64;
            const size_t end = at + len < data.size() ? at + len : data.size();
            const Bytes  chunk(data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(end));
            data.insert(data.begin() + static_cast<std::ptrdiff_t>(rng() % data.size()), chunk.begin(), chunk.end());
            break;
        }
        case 5: {
            const size_t len = 1 + rng() % 64;
            const size_t end = at + len < data.size() ? at + len : data.size();
            data.erase(data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(end));
            break;
        }
        case 6: { // special characters for the text parsers
            static const char kSpecial[] = "\\\"/*;{}[]?-\n\t.:%";
            data[at] = static_cast<uint8_t>(kSpecial[rng() % (sizeof kSpecial - 1)]);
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

void RunMsg(const byte *data, size_t size)
{
    // The message is exactly the input, so reads past it are caught by ASan.
    msg_t msg;
    MSG_Init(&msg, const_cast<byte *>(data), size);
    msg.cursize = size;
    MSG_BeginReading(&msg);

    entityState_t from = BaselineEntity(), to;
    const int     number = MSG_ReadEntityNum(&msg);
    MSG_ReadDeltaEntity(&msg, &from, &to, number);

    playerState_t pfrom = BaselinePlayer(), pto;
    MSG_ReadDeltaPlayerstate(&msg, &pfrom, &pto);
    MSG_ReadDeltaPlayerstate(&msg, NULL, &pto);

    (void)MSG_ReadString(&msg);
    (void)MSG_ReadBigString(&msg);
    (void)MSG_ReadStringLine(&msg);
    for (int bits = -31; bits <= 32; ++bits) {
        if (bits != 0) {
            (void)MSG_ReadBits(&msg, bits);
        }
    }
    byte sink[64];
    MSG_ReadData(&msg, sink, sizeof(sink));
    (void)MSG_ReadFloat(&msg);
    (void)MSG_ReadAngle16(&msg);
}

void RunHuff(const byte *data, size_t size)
{
    static byte  buffer[MAX_MSGLEN];
    const size_t length = size < sizeof(buffer) ? size : sizeof(buffer);
    std::memcpy(buffer, data, length);
    msg_t msg;
    std::memset(&msg, 0, sizeof(msg));
    msg.data    = buffer;
    msg.maxsize = sizeof(buffer);
    msg.cursize = length;
    Huff_Decompress(&msg, 13);
}

void RunText(const byte *data, size_t size)
{
    static char text[8192], copy[8192], pattern[4096], name[4096];
    const size_t length = size < sizeof(text) - 1 ? size : sizeof(text) - 1;
    for (size_t i = 0; i < length; ++i) {
        text[i] = data[i] ? static_cast<char>(data[i]) : ' ';
    }
    text[length] = 0;

    std::memcpy(copy, text, length + 1);
    char *cursor = copy;
    for (int i = 0; i < 256 && cursor; ++i) {
        const char *token = COM_Parse(&cursor);
        if (!token[0] && !cursor) {
            break;
        }
    }
    std::memcpy(copy, text, length + 1);
    cursor = copy;
    for (int i = 0; i < 256 && cursor && *cursor; ++i) {
        COM_ParseExt(&cursor, i & 1 ? qtrue : qfalse);
    }

    Cmd_TokenizeString(text);
    for (int i = 0; i < Cmd_Argc(); ++i) {
        (void)Cmd_Argv(i);
    }

    char info[MAX_INFO_STRING];
    Q_strncpyz(info, text, sizeof(info));
    (void)Info_Validate(info);
    (void)Info_ValueForKey(info, "name");
    if (Cmd_Argc() >= 2) {
        char key[MAX_INFO_KEY], value[MAX_INFO_VALUE];
        Q_strncpyz(key, Cmd_Argv(0), sizeof(key));
        Q_strncpyz(value, Cmd_Argv(1), sizeof(value));
        Info_SetValueForKey(info, key, value);
        Info_RemoveKey(info, key);
    }

    const size_t half = length / 2;
    std::memcpy(pattern, text, half);
    pattern[half] = 0;
    std::memcpy(name, text + half, length - half);
    name[length - half] = 0;
    (void)Com_Filter(pattern, name, qfalse);
    (void)Com_FilterPath(pattern, name, qtrue);
    (void)FS_IsSafeWritePath(text);
}

void RunZip(const char *path)
{
    unzFile zip = unzOpen(path);
    if (!zip) {
        return;
    }
    unz_global_info info;
    if (unzGetGlobalInfo(zip, &info) == UNZ_OK) {
        int status = unzGoToFirstFile(zip);
        for (uLong i = 0; i < info.number_entry && i < 64 && status == UNZ_OK; ++i) {
            unz_file_info file;
            char          name[256];
            if (unzGetCurrentFileInfo(zip, &file, name, sizeof(name), NULL, 0, NULL, 0) != UNZ_OK) {
                break;
            }
            if (unzOpenCurrentFile(zip) == UNZ_OK) {
                char chunk[512];
                for (int reads = 0; reads < 64 && unzReadCurrentFile(zip, chunk, sizeof(chunk)) > 0; ++reads) {
                }
                unzCloseCurrentFile(zip);
            }
            status = unzGoToNextFile(zip);
        }
    }
    unzClose(zip);
}

} // namespace

int main(int argc, char **argv)
{
    if (argc < 4) {
        std::fprintf(stderr, "usage: %s <msg|huff|text|zip> <seconds> <work-dir> [seed]\n", argv[0]);
        return 2;
    }
    const std::string target  = argv[1];
    const long        seconds = std::strtol(argv[2], nullptr, 10);
    const std::string work    = argv[3];
    const uint64_t    seed    = argc > 4 ? std::strtoull(argv[4], nullptr, 10) : std::random_device{}();

    CoreInit();
    Cvar_Set("developer", "0");

    Bytes base;
    if (target == "msg") {
        base = SeedMsg();
    } else if (target == "huff") {
        base = SeedHuff();
    } else if (target == "text") {
        base = SeedText();
    } else if (target == "zip") {
        base = SeedZip();
    } else {
        std::fprintf(stderr, "unknown target %s\n", target.c_str());
        return 2;
    }

    std::mt19937_64   rng(seed);
    const auto        deadline = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    const std::string input    = work + "/current." + target; // left behind if a sanitizer aborts
    volatile uint64_t runs = 0, dropped = 0;

    // Silence Com_Printf's ERR_DROP banners: they would dominate the run time.
    if (!std::freopen("/dev/null", "w", stdout)) {
        return 2;
    }
    while (std::chrono::steady_clock::now() < deadline) {
        for (int batch = 0; batch < 256; ++batch, ++runs) {
            Bytes data = base;
            Mutate(data, rng);
            if (!WriteFile(input, data)) {
                std::perror(input.c_str());
                return 2;
            }
            if (setjmp(abortframe)) {
                ++dropped;   // the engine refused the input with ERR_DROP
                continue;
            }
            if (target == "msg") {
                RunMsg(data.data(), data.size());
            } else if (target == "huff") {
                RunHuff(data.data(), data.size());
            } else if (target == "text") {
                RunText(data.data(), data.size());
            } else {
                RunZip(input.c_str());
            }
        }
    }
    std::remove(input.c_str());
    std::fprintf(stderr, "%s: %llu inputs (%llu refused with ERR_DROP) in %ld s, seed %llu, no sanitizer reports\n",
                 target.c_str(), static_cast<unsigned long long>(runs), static_cast<unsigned long long>(dropped), seconds,
                 static_cast<unsigned long long>(seed));
    return 0;
}
