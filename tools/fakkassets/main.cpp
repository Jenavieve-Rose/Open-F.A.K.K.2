// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - fakkassets: inspect and validate a retail "fakk" data folder.
//
//   fakkassets census <fakk-dir>   file counts per extension
//   fakkassets verify <fakk-dir>   load every asset of every type the engine reads
//                                  (maps, images, models, animations, TIKI and
//                                  .cik, shaders, sounds, soundtracks, lip-sync,
//                                  sound manager files, menus and fonts)
//   fakkassets saves  <fakk-dir>   walk every save slot in <fakk-dir>/save and
//                                  print the oracle manifest (tests/oracle/retail-saves.txt)
//
// Exit status: 0 success, 1 validation failure, 2 usage or I/O error.

#include "fakk/audio.h"
#include "fakk/bsp.h"
#include "fakk/ftx.h"
#include "fakk/gamedata.h"
#include "fakk/image.h"
#include "fakk/save.h"
#include "fakk/shader.h"
#include "fakk/skeletal.h"
#include "fakk/tan.h"
#include "fakk/tiki.h"
#include "fakk/ui.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

int Usage()
{
    std::fprintf(stderr, "usage: fakkassets census <fakk-dir>\n"
                         "       fakkassets verify <fakk-dir>\n"
                         "       fakkassets saves  <fakk-dir>\n");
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

// Files in the retail data no reader can load. None is used: the TIKI test
// (tests/unit/TikiTests.mm) checks that no model names them.
const std::set<std::string> kKnownCorrupt = {
    "models/monster/grawlix/marktest.ska",
    "models/players/newjulie/marktest.ska",
    "models/monster/spad/body/back/body_unhide.tan",
};

// Loads one asset with the loader for its extension. Returns false (with
// *handled false) for extensions no loader reads.
bool LoadAsset(const fakk::GameData &data, const fakk::PakEntry &entry, const std::vector<uint8_t> &bytes,
               bool *handled, std::string *error)
{
    const std::string ext  = entry.extension();
    const uint8_t    *p    = bytes.data();
    const size_t      n    = bytes.size();
    const std::string text(bytes.begin(), bytes.end());
    auto              read = [&data](const std::string &path, std::string &out) {
        const fakk::PakFile  *pak = nullptr;
        const fakk::PakEntry *e   = data.find(path, &pak);
        std::vector<uint8_t>  b;
        if (!e || !pak->read(*e, b, nullptr)) {
            return false;
        }
        out.assign(b.begin(), b.end());
        return true;
    };
    *handled = true;
    if (ext == "bsp") {
        fakk::BspMap map;
        return fakk::LoadBsp(p, n, map, error);
    }
    if (ext == "ftx" || ext == "tga") {
        fakk::Image image;
        return ext == "ftx" ? fakk::DecodeFtx(p, n, image, error) : fakk::DecodeTga(p, n, image, error);
    }
    if (ext == "tan") {
        fakk::TanModel model;
        return fakk::LoadTan(p, n, model, error);
    }
    if (ext == "skb") {
        fakk::SkbModel model;
        return fakk::LoadSkb(p, n, model, error);
    }
    if (ext == "ska") {
        fakk::SkaAnim anim;
        return fakk::LoadSka(p, n, anim, error);
    }
    if (ext == "tik") {
        fakk::TikiModel model;
        if (!fakk::ParseTiki(entry.key, read, model, error)) {
            return false;
        }
        if (!model.unknown.empty()) {
            *error = model.unknown.front().message;
            return false;
        }
        return true;
    }
    if (ext == "cik") {
        fakk::CikModel model;
        return fakk::LoadCik(p, n, model, error);
    }
    if (ext == "shader") {
        fakk::ShaderFile file;
        return fakk::ParseShaderFile(entry.name, text, file, error);
    }
    if (ext == "wav" || ext == "mp3") {
        fakk::Sound sound;
        return fakk::DecodeSound(p, n, sound, error);
    }
    if (ext == "mus") {
        fakk::Soundtrack track;
        return fakk::ParseSoundtrack(entry.name, text, track, error);
    }
    if (ext == "lip") {
        fakk::LipSync sync;
        return fakk::ParseLipSync(text, sync, error);
    }
    if (ext == "snd") {
        fakk::SoundManagerFile file;
        return fakk::ParseSoundManagerFile(entry.name, text, file, error);
    }
    if (ext == "urc") {
        fakk::UrcMenu menu;
        return fakk::ParseUrc(entry.key, read, menu, error);
    }
    if (ext == "ritualfont") {
        fakk::RitualFont font;
        return fakk::LoadRitualFont(text, font, error);
    }
    *handled = false;
    return false;
}

int Verify(const fakk::GameData &data)
{
    struct Count {
        size_t ok = 0, failed = 0, known = 0;
    };
    std::map<std::string, Count> counts;
    size_t                       skipped = 0;

    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.isDirectory()) {
                continue;
            }
            std::vector<uint8_t> bytes;
            std::string          error;
            bool                 handled = true;
            const bool ok = pak->read(entry, bytes, &error) && LoadAsset(data, entry, bytes, &handled, &error);
            if (!handled) {
                ++skipped;
                continue;
            }
            Count &c = counts[entry.extension()];
            if (ok) {
                ++c.ok;
            } else if (kKnownCorrupt.count(entry.key)) {
                ++c.known;
                std::printf("KNOWN %s: %s\n", entry.name.c_str(), error.c_str());
            } else {
                ++c.failed;
                std::printf("FAIL %s: %s\n", entry.name.c_str(), error.c_str());
            }
        }
    }

    size_t failed = 0;
    for (const auto &[ext, c] : counts) {
        std::printf("%-10s %6zu ok, %zu failed%s\n", ext.c_str(), c.ok, c.failed,
                    c.known ? (", " + std::to_string(c.known) + " known corrupt and unused").c_str() : "");
        failed += c.failed;
    }
    std::printf("%zu files of other types not checked\n", skipped);
    return failed == 0 ? 0 : 1;
}

int Saves(const std::string &fakkDirectory)
{
    const std::string saveDirectory = fakkDirectory + "/save";
    const auto        slots         = fakk::ListSaveSlots(saveDirectory);
    if (slots.empty()) {
        std::fprintf(stderr, "fakkassets: no .sav files in %s\n", saveDirectory.c_str());
        return 2;
    }
    std::printf("# Open-F.A.K.K.2 retail save oracle. Generated by: fakkassets saves <fakk-dir>\n");
    std::printf("# Each slot was written by the retail game; see engine/formats/include/fakk/save.h.\n\n");
    int failed = 0;
    for (const std::string &base : slots) {
        fakk::SaveSlot slot;
        std::string    error;
        if (!fakk::OpenSaveSlot(saveDirectory, base, slot, &error)) {
            std::fprintf(stderr, "FAIL %s\n", error.c_str());
            ++failed;
            continue;
        }
        std::printf("%s\n", fakk::DescribeSaveSlot(slot).c_str());
    }
    return failed == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc != 3) {
        return Usage();
    }
    const std::string command = argv[1];
    if (command != "census" && command != "verify" && command != "saves") {
        return Usage();
    }
    if (command == "saves") {
        return Saves(argv[2]);
    }

    fakk::GameData data;
    std::string    error;
    if (!fakk::OpenGameData(argv[2], data, &error)) {
        std::fprintf(stderr, "fakkassets: %s\n", error.c_str());
        return 2;
    }
    return command == "census" ? Census(data) : Verify(data);
}
