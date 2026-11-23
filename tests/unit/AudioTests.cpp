// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - sounds, soundtracks, lip-sync data and alias lists (chunk 2.8, test T2.9).

#include "TestSupport.h"

#include "fakk/audio.h"
#include "fakk/gamedata.h"
#include "fakk/script.h"
#include "fakk/tiki.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace {

std::string Decimal(double v, int places)
{
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.*f", places, v);
    return buffer;
}

std::vector<uint8_t> Le16(uint32_t v) { return {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8)}; }
std::vector<uint8_t> Le32(uint32_t v)
{
    return {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v >> 16),
            static_cast<uint8_t>(v >> 24)};
}

// A RIFF/WAVE file from chunks.
std::vector<uint8_t> Riff(const std::vector<std::pair<std::string, std::vector<uint8_t>>> &chunks)
{
    std::vector<uint8_t> body = {'W', 'A', 'V', 'E'};
    for (const auto &c : chunks) {
        body.insert(body.end(), c.first.begin(), c.first.end());
        const auto n = Le32(static_cast<uint32_t>(c.second.size()));
        body.insert(body.end(), n.begin(), n.end());
        body.insert(body.end(), c.second.begin(), c.second.end());
        if (c.second.size() & 1) {
            body.push_back(0);
        }
    }
    std::vector<uint8_t> file = {'R', 'I', 'F', 'F'};
    const auto           n    = Le32(static_cast<uint32_t>(body.size()));
    file.insert(file.end(), n.begin(), n.end());
    file.insert(file.end(), body.begin(), body.end());
    return file;
}

std::vector<uint8_t> Fmt(uint16_t format, uint16_t channels, uint32_t rate, uint16_t bits)
{
    std::vector<uint8_t> f;
    for (const auto &part : {Le16(format), Le16(channels), Le32(rate), Le32(rate * channels * bits / 8),
                             Le16(static_cast<uint16_t>(channels * bits / 8)), Le16(bits)}) {
        f.insert(f.end(), part.begin(), part.end());
    }
    return f;
}

} // namespace


// T2.9: every sound decodes; every soundtrack, lip-sync file, sound manager
// file and alias parses; what they name exists. Faults in Ritual's data are
// reviewed in tests/golden/audio-report.txt.
FAKK_TEST(AudioTests, testEveryRetailSoundAndSoundListLoads)
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(directory, data, &error), "%s", error.c_str());
    auto readText = [&](const std::string &path, std::string &text) {
        const fakk::PakFile  *pak   = nullptr;
        const fakk::PakEntry *entry = data.find(path, &pak);
        std::vector<uint8_t>  bytes;
        if (!entry || !pak->read(*entry, bytes, nullptr)) {
            return false;
        }
        text.assign(bytes.begin(), bytes.end());
        return true;
    };
    auto exists = [&](const std::string &path) { return data.find(path) != nullptr; };

    std::set<std::string>         report;
    std::map<std::string, double> lengths; // the sound each game path finds, in seconds
    size_t wav = 0, mp3 = 0, mus = 0, lip = 0, snd = 0, riffMp3 = 0, loops = 0;
    std::vector<std::pair<std::string, std::string>> lips; // name, text
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            const std::string ext = entry.extension();
            if (ext != "wav" && ext != "mp3" && ext != "mus" && ext != "lip" && ext != "snd") {
                continue;
            }
            std::vector<uint8_t> bytes;
            XCTAssertTrue(pak->read(entry, bytes, &error));
            const std::string text(bytes.begin(), bytes.end());
            if (ext == "wav" || ext == "mp3") {
                fakk::Sound sound;
                XCTAssertTrue(fakk::DecodeSound(bytes.data(), bytes.size(), sound, &error), "%s: %s",
                              entry.name.c_str(), error.c_str());
                // sound/misc/null.wav is empty on purpose: aliases use it for silence.
                XCTAssertTrue(sound.frames() > 0 || entry.key == "sound/misc/null.wav", "%s", entry.name.c_str());
                // The engine finds the last pak's copy; so does this table.
                lengths[entry.key] = sound.seconds();
                if (ext == "wav") {
                    ++wav;
                    XCTAssertFalse(sound.mp3, "%s", entry.name.c_str());
                    loops += sound.loopStart >= 0;
                } else {
                    ++mp3;
                    XCTAssertTrue(sound.mp3, "%s", entry.name.c_str());
                    riffMp3 += bytes.size() >= 4 && std::memcmp(bytes.data(), "RIFF", 4) == 0;
                }
                // A fact chunk gives the encoder's frame count; the decoder may add up
                // to one frame of padding (1,152 samples).
                if (sound.factFrames != 0) {
                    const double extra = static_cast<double>(sound.frames()) - sound.factFrames;
                    if (extra < 0 || extra >= 1152) {
                        report.insert("fact " + entry.name + " " + std::to_string(sound.factFrames) + " frames, decoded "
                                      + std::to_string(sound.frames()));
                    }
                }
            } else if (ext == "mus") {
                fakk::Soundtrack track;
                XCTAssertTrue(fakk::ParseSoundtrack(entry.name, text, track, &error), "%s", error.c_str());
                for (const fakk::AudioProblem &p : track.unknown) {
                    report.insert("soundtrack " + p.file + ":" + std::to_string(p.line) + " " + p.message);
                }
                for (const fakk::MusicSong &song : track.songs) {
                    if (!exists(song.file)) {
                        report.insert("missing " + song.file + " <- " + entry.name);
                    }
                }
                ++mus;
            } else if (ext == "lip") {
                fakk::LipSync sync;
                XCTAssertTrue(fakk::ParseLipSync(text, sync, &error), "%s: %s", entry.name.c_str(), error.c_str());
                XCTAssertGreaterThan(sync.rate(), 15.0f, "%s", entry.name.c_str());
                XCTAssertLessThan(sync.rate(), 30.0f, "%s", entry.name.c_str());
                lips.emplace_back(entry.key, text);
                ++lip;
            } else {
                fakk::SoundManagerFile file;
                XCTAssertTrue(fakk::ParseSoundManagerFile(entry.name, text, file, &error), "%s", error.c_str());
                XCTAssertTrue(file.unknown.empty(), "%s", entry.name.c_str());
                for (const fakk::SoundEntity &e : file.entities) {
                    const std::string *sound = e.value("sound");
                    if (sound && !sound->empty() && !exists(*sound)) {
                        report.insert("missing " + *sound + " <- " + entry.name);
                    }
                }
                ++snd;
            }
        }
    }
    XCTAssertEqual(wav, 1691u);
    XCTAssertEqual(mp3, 1396u);
    XCTAssertEqual(riffMp3, 880u);
    XCTAssertEqual(mus, 50u);
    XCTAssertEqual(lip, 1137u);
    XCTAssertEqual(snd, 34u);
    XCTAssertGreaterThan(loops, 50u);

    // A lip-sync file's length is its sound's: within 0.1 seconds.
    size_t matched = 0;
    for (const auto &[name, text] : lips) {
        fakk::LipSync sync;
        fakk::ParseLipSync(text, sync, nullptr);
        const std::string stem = name.substr(0, name.size() - 3);
        auto              it   = lengths.find(stem + "wav");
        if (it == lengths.end()) {
            it = lengths.find(stem + "mp3");
        }
        if (it == lengths.end()) {
            report.insert("lip without a sound " + name);
            continue;
        }
        if (std::fabs(it->second - sync.seconds) > 0.1) {
            report.insert("lip length " + name + " " + Decimal(sync.seconds, 3) + " s, sound " + Decimal(it->second, 3) + " s");
        }
        ++matched;
    }
    XCTAssertGreaterThan(matched, 1000u);

    // Aliases: TIKI init blocks and level scripts.
    size_t aliases = 0;
    auto   checkAlias = [&](const std::vector<std::string> &args, const std::string &where, fakk::AliasList &list) {
        fakk::SoundAlias alias;
        if (!fakk::ParseAlias(args, alias, &error)) {
            report.insert("alias " + where + " " + error);
            return;
        }
        for (const std::string &p : alias.problems) {
            report.insert("alias " + where + " " + p);
        }
        if (!exists(alias.file)) {
            report.insert("missing " + alias.file + " <- " + where);
        }
        list.add(alias);
        ++aliases;
    };
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            const std::string ext = entry.extension();
            if (ext == "tik") {
                fakk::TikiModel model;
                if (!fakk::ParseTiki(entry.name, readText, model, nullptr)) {
                    continue;
                }
                fakk::AliasList list;
                for (const auto *block : {&model.initServer, &model.initClient}) {
                    for (const fakk::TikiCommand &c : *block) {
                        if (fakk::EqualsNoCase(c.args[0], "alias") || fakk::EqualsNoCase(c.args[0], "aliascache")) {
                            checkAlias(c.args, entry.name, list);
                        }
                    }
                }
                for (const std::string &d : list.duplicates) {
                    report.insert("duplicate alias " + d + " <- " + entry.name);
                }
            } else if (ext == "scr") {
                std::string text;
                readText(entry.key, text);
                std::vector<fakk::ScriptToken> tokens;
                XCTAssertTrue(fakk::Tokenize(text, tokens, &error), "%s: %s", entry.name.c_str(), error.c_str());
                fakk::ScriptCursor cursor(tokens);
                fakk::AliasList    list;
                while (!cursor.atEnd()) {
                    const fakk::ScriptToken &first = cursor.next();
                    std::vector<std::string> args  = cursor.restOfLine();
                    if (fakk::EqualsNoCase(first.text, "alias") || fakk::EqualsNoCase(first.text, "aliascache")) {
                        args.insert(args.begin(), first.text);
                        checkAlias(args, entry.name + ":" + std::to_string(first.line), list);
                    }
                }
            }
        }
    }
    XCTAssertGreaterThan(aliases, 450u);

    std::ostringstream fresh;
    fresh << "# Open-F.A.K.K.2 audio report (test T2.9, AudioTests.cpp).\n"
             "# Soundtrack lines the retail loader printed and skipped, files the soundtracks,\n"
             "# sound manager files and aliases name that the data lacks, lip-sync files with no\n"
             "# sound or another length, and fact chunks that disagree with the decoded stream.\n"
             "# Reviewed; all are faults in Ritual's data.\n";
    for (const std::string &line : report) {
        fresh << line << "\n";
    }
    const std::string path = fakktest::ProjectPath("tests/golden/audio-report.txt");
    if (std::getenv("FAKK2_UPDATE_GOLDEN")) {
        std::ofstream(path, std::ios::trunc) << fresh.str();
    } else {
        std::ifstream      in(path);
        std::ostringstream stored;
        stored << in.rdbuf();
        XCTAssertEqual(stored.str(), fresh.str(), "tests/golden/audio-report.txt is out of date");
    }
}

FAKK_TEST(AudioTests, testWavDecodesPcmAndReadsTheLoopPoint)
{
    // 8-bit mono: 128 is silence.
    const auto eight = Riff({{"fmt ", Fmt(1, 1, 22050, 8)}, {"data", {128, 255, 0}}});
    fakk::Sound sound;
    std::string error;
    XCTAssertTrue(fakk::DecodeWav(eight.data(), eight.size(), sound, &error), "%s", error.c_str());
    XCTAssertEqual(sound.samples, (std::vector<int16_t>{0, 127 * 256, -128 * 256}));
    XCTAssertEqual(sound.sourceBits, 8u);
    XCTAssertEqual(sound.loopStart, -1);

    // 16-bit stereo with a cue point at frame 1 and an odd-sized chunk before the data.
    std::vector<uint8_t> cue = Le32(1);
    for (uint32_t v : {0u, 0u, 0u, 0u, 0u, 1u}) {
        const auto b = Le32(v);
        cue.insert(cue.end(), b.begin(), b.end());
    }
    const auto stereo = Riff({{"fmt ", Fmt(1, 2, 44100, 16)},
                              {"LIST", {1, 2, 3}},
                              {"data", {0x01, 0x00, 0xff, 0xff, 0x00, 0x80, 0xff, 0x7f}},
                              {"cue ", cue}});
    XCTAssertTrue(fakk::DecodeWav(stereo.data(), stereo.size(), sound, &error), "%s", error.c_str());
    XCTAssertEqual(sound.channels, 2u);
    XCTAssertEqual(sound.frames(), 2u);
    XCTAssertEqual(sound.samples, (std::vector<int16_t>{1, -1, -32768, 32767}));
    XCTAssertEqual(sound.loopStart, 1);
    XCTAssertEqual(sound.seconds(), 2.0 / 44100.0);
}

FAKK_TEST(AudioTests, testMalformedSoundsAreRejected)
{
    std::vector<uint8_t> loopPastEnd = Le32(1);
    for (uint32_t v : {0u, 0u, 0u, 0u, 0u, 9u}) {
        const auto b = Le32(v);
        loopPastEnd.insert(loopPastEnd.end(), b.begin(), b.end());
    }
    const std::vector<std::vector<uint8_t>> bad = {
        {},
        {'R', 'I', 'F', 'F'},
        Riff({{"data", {0, 0}}}),                                     // no fmt
        Riff({{"fmt ", Fmt(1, 1, 22050, 16)}}),                       // no data
        Riff({{"fmt ", Fmt(2, 1, 22050, 4)}, {"data", {0, 0}}}),      // MS ADPCM
        Riff({{"fmt ", Fmt(1, 3, 22050, 16)}, {"data", {0, 0}}}),     // three channels
        Riff({{"fmt ", Fmt(1, 1, 96000, 16)}, {"data", {0, 0}}}),     // rate
        Riff({{"fmt ", Fmt(1, 1, 22050, 24)}, {"data", {0, 0, 0}}}),  // 24-bit
        Riff({{"fmt ", Fmt(1, 1, 22050, 16)}, {"data", {0, 0}}, {"cue ", loopPastEnd}}),
        Riff({{"fmt ", Fmt(0x55, 1, 22050, 0)}, {"data", {1, 2, 3, 4}}}), // MP3 with no frames
        std::vector<uint8_t>(4096, 0),                                    // no MP3 frames
        {'I', 'D', '3', 3, 0, 0, 0x7f, 0x7f, 0x7f, 0x7f},                // ID3 tag past the end
    };
    for (size_t i = 0; i < bad.size(); ++i) {
        fakk::Sound sound;
        std::string error;
        XCTAssertFalse(fakk::DecodeSound(bad[i].data(), bad[i].size(), sound, &error), "case %zu accepted", i);
    }
    // A chunk length past the end.
    auto truncated = Riff({{"fmt ", Fmt(1, 1, 22050, 16)}, {"data", {0, 0, 0, 0}}});
    truncated.resize(truncated.size() - 2);
    fakk::Sound sound;
    XCTAssertFalse(fakk::DecodeWav(truncated.data(), truncated.size(), sound, nullptr));
}

FAKK_TEST(AudioTests, testSoundtrackGrammar)
{
    const std::string text = "// comment\npath sound/music/test\nnormal normal.mp3\naction act.mp3\n"
                             "!normal loop\n!normal volume .5\n!action interrupt\n!action fadetime 4\n"
                             "!action restart\n!normal volume\n!ghost loop\n!action sparkle\n";
    fakk::Soundtrack track;
    std::string      error;
    XCTAssertTrue(fakk::ParseSoundtrack("t.mus", text, track, &error), "%s", error.c_str());
    XCTAssertEqual(track.songs.size(), 2u);
    XCTAssertEqual(track.songs[0].file, "sound/music/test/normal.mp3");
    XCTAssertTrue(track.songs[0].loop);
    XCTAssertEqual(track.songs[0].volume, 0.0f); // "volume" with no number read as 0
    XCTAssertTrue(track.songs[1].interrupt && track.songs[1].restart);
    XCTAssertEqual(track.songs[1].fadeTime, 4.0f);
    XCTAssertEqual(track.unknown.size(), 3u);
    XCTAssertFalse(fakk::ParseSoundtrack("t.mus", "path x\n", track, &error)); // no songs

    std::string many;
    for (int i = 0; i < 20; ++i) {
        many += "s" + std::to_string(i) + " f.mp3\n";
    }
    XCTAssertTrue(fakk::ParseSoundtrack("t.mus", many, track, &error));
    XCTAssertEqual(track.songs.size(), fakk::kMusicMaxSongs);
}

FAKK_TEST(AudioTests, testLipSyncAndSoundManagerFiles)
{
    fakk::LipSync sync;
    std::string   error;
    XCTAssertTrue(fakk::ParseLipSync("1.5\r\n3\r\n4\r\n0\r\n", sync, &error), "%s", error.c_str());
    XCTAssertEqual(sync.seconds, 1.5f);
    XCTAssertEqual(sync.levels, (std::vector<uint16_t>{3, 4, 0}));
    for (const char *bad : {"", "abc\n1\n", "0\n1\n", "1.0\n-3\n", "1.0\n2.5\n", "1.0\n70000\n"}) {
        XCTAssertFalse(fakk::ParseLipSync(bad, sync, &error), "accepted: %s", bad);
    }

    fakk::SoundManagerFile file;
    XCTAssertTrue(fakk::ParseSoundManagerFile(
                      "t.snd",
                      "// header\nspawn TriggerSpeaker origin \"1 2 3\" sound \"sound/a.wav\"\nspawn Lamp x 1\nend\n",
                      file, &error),
                  "%s", error.c_str());
    XCTAssertEqual(file.entities.size(), 2u);
    XCTAssertEqual(*file.entities[0].value("ORIGIN"), "1 2 3");
    XCTAssertEqual(file.unknown.size(), 1u);
    for (const char *bad : {"spawn TriggerSpeaker origin \"1 2 3\"\n", "spawn TriggerSpeaker origin\nend\n",
                            "wait 1\nend\n"}) {
        XCTAssertFalse(fakk::ParseSoundManagerFile("t.snd", bad, file, &error), "accepted: %s", bad);
    }
}

FAKK_TEST(AudioTests, testAliasParametersAndWeightedChoice)
{
    fakk::SoundAlias alias;
    std::string      error;
    XCTAssertTrue(fakk::ParseAlias({"aliascache", "snd_idle1", "a.wav", "weight", ".25", "maxuse", "2", "timeout",
                                    "1.5", "stop", "global"},
                                   alias, &error),
                  "%s", error.c_str());
    XCTAssertEqual(alias.weight, 0.25f);
    XCTAssertEqual(alias.maxUse, 2);
    XCTAssertEqual(alias.timeout, 1.5f);
    XCTAssertTrue(alias.stop && alias.global);
    XCTAssertTrue(alias.problems.empty());
    // Faults are printed and the alias kept, with defaults (models/tyler.tik has `weight` and no value).
    XCTAssertTrue(fakk::ParseAlias({"alias", "x", "a.wav", "sparkle", "weight", "-1", "maxuse", "timeout", "stop"},
                                   alias, &error));
    XCTAssertEqual(alias.problems, (std::vector<std::string>{"Unknown parameter for x alias",
                                                             "Weight value out of range in x alias",
                                                             "Maximum use value out of range in x alias",
                                                             "Timeout value out of range in x alias"}));
    XCTAssertEqual(alias.weight, 1.0f);
    XCTAssertTrue(alias.stop);
    XCTAssertFalse(fakk::ParseAlias({"alias", "x"}, alias, &error));

    fakk::AliasList list;
    auto make = [](const char *name, const char *file, float weight) {
        fakk::SoundAlias a;
        a.name   = name;
        a.file   = file;
        a.weight = weight;
        return a;
    };
    list.add(make("snd_idle1", "a.wav", 1));
    list.add(make("snd_idle2", "b.wav", 3));
    list.add(make("snd_idlex", "c.wav", 1));
    list.add(make("snd_idle", "d.wav", 0));
    list.add(make("SND_IDLE1", "e.wav", 1)); // replaces snd_idle1, a duplicate
    XCTAssertEqual(list.aliases.size(), 4u);
    XCTAssertEqual(list.duplicates.size(), 1u);
    XCTAssertEqual(list.candidates("snd_idle").size(), 3u); // not snd_idlex
    XCTAssertEqual(list.pick("snd_idle", 0.0f)->file, "e.wav");
    XCTAssertEqual(list.pick("snd_idle", 0.3f)->file, "b.wav");
    XCTAssertEqual(list.pick("snd_idle", 0.99f)->file, "b.wav");
    XCTAssertTrue(list.pick("nothing", 0.5f) == nullptr);
}

