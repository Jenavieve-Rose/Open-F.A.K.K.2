// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - TIKI text and .cik cache (chunk 2.6; tests T2.5, T2.7).

#include "TestSupport.h"

#include "fakk/gamedata.h"
#include "fakk/skeletal.h"
#include "fakk/tiki.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace {

std::string Lower(std::string s)
{
    for (char &c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

fakk::TikiFileReader PakReader(const fakk::GameData &data)
{
    return [&data](const std::string &path, std::string &text) {
        const fakk::PakFile  *pak   = nullptr;
        const fakk::PakEntry *entry = data.find(path, &pak);
        std::vector<uint8_t>  bytes;
        if (!entry || !pak->read(*entry, bytes, nullptr)) {
            return false;
        }
        text.assign(bytes.begin(), bytes.end());
        return true;
    };
}

fakk::TikiFileReader MapReader(const std::map<std::string, std::string> &files)
{
    return [&files](const std::string &path, std::string &text) {
        auto it = files.find(path);
        if (it == files.end()) {
            return false;
        }
        text = it->second;
        return true;
    };
}

} // namespace


// T2.7: every .tik parses with no unknown keyword; references, the tolerated
// structural slips and the .cik caches are checked against the retail data.
FAKK_TEST(TikiTests, testEveryRetailTikiParsesAndMatchesItsCompiledCache)
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(directory, data, &error), "%s", error.c_str());
    const auto reader = PakReader(data);

    std::set<std::string> report; // warnings and missing references, reviewed in tests/golden
    size_t tik = 0, cik = 0, cikCompared = 0, cikAgree = 0, skeletalPairs = 0;
    std::set<std::string> referenced;
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            const std::string ext = entry.extension();
            if (ext == "cik") {
                std::vector<uint8_t> bytes;
                fakk::CikModel       model;
                XCTAssertTrue(pak->read(entry, bytes, &error));
                XCTAssertTrue(fakk::LoadCik(bytes.data(), bytes.size(), model, &error), "%s: %s", entry.name.c_str(),
                              error.c_str());
                ++cik;
                continue;
            }
            if (ext != "tik") {
                continue;
            }
            fakk::TikiModel model;
            XCTAssertTrue(fakk::ParseTiki(entry.name, reader, model, &error), "%s", error.c_str());
            for (const fakk::TikiProblem &u : model.unknown) {
                XCTFail("%s:%d %s", u.file.c_str(), u.line, u.message.c_str());
            }
            for (const fakk::TikiProblem &w : model.warnings) {
                report.insert("warning " + w.file + ":" + std::to_string(w.line) + " " + w.message);
            }
            auto check = [&](const std::string &file) {
                referenced.insert(Lower(file));
                if (!data.find(file)) {
                    report.insert("missing " + file + " <- " + entry.name);
                }
            };
            if (!model.skelModel.empty()) {
                check(model.skelModel);
            }
            for (const fakk::TikiAnim &anim : model.anims) {
                check(anim.file);
            }
            ++tik;

            // The cache Ritual's tools compiled from the same text lists the same animations.
            const std::string     cikName = entry.key.substr(0, entry.key.size() - 3) + "cik";
            const fakk::PakFile  *cikPak  = nullptr;
            if (const fakk::PakEntry *cikEntry = data.find(cikName, &cikPak)) {
                std::vector<uint8_t> bytes;
                fakk::CikModel       compiled;
                cikPak->read(*cikEntry, bytes, nullptr);
                if (fakk::LoadCik(bytes.data(), bytes.size(), compiled, nullptr)) {
                    std::vector<std::string> a, b;
                    for (const auto &x : model.anims) {
                        a.push_back(Lower(x.alias + "=" + x.file));
                    }
                    for (const auto &x : compiled.anims) {
                        b.push_back(Lower(x.alias + "=" + x.file));
                    }
                    std::sort(a.begin(), a.end());
                    std::sort(b.begin(), b.end());
                    ++cikCompared;
                    if (a == b) {
                        ++cikAgree;
                    } else {
                        report.insert("cache differs " + cikName);
                    }
                }
            }

            // T2.5: every animation a skeletal TIKI pairs with its mesh has the mesh's bone count.
            std::string skbText;
            fakk::SkbModel skb;
            if (!model.skelModel.empty() && reader(model.skelModel, skbText)
                && fakk::LoadSkb(reinterpret_cast<const uint8_t *>(skbText.data()), skbText.size(), skb, nullptr)) {
                for (const fakk::TikiAnim &anim : model.anims) {
                    std::string   skaText;
                    fakk::SkaAnim ska;
                    if (reader(anim.file, skaText)
                        && fakk::LoadSka(reinterpret_cast<const uint8_t *>(skaText.data()), skaText.size(), ska, nullptr)) {
                        XCTAssertEqual(static_cast<size_t>(ska.numBones), skb.bones.size(), "%s: %s", entry.name.c_str(),
                                       anim.file.c_str());
                        ++skeletalPairs;
                    }
                }
            }
        }
    }
    XCTAssertEqual(tik, 853u);
    XCTAssertEqual(cik, 786u);
    XCTAssertEqual(cikCompared, 776u);
    XCTAssertEqual(cikAgree, 774u);
    XCTAssertGreaterThan(skeletalPairs, 13000u);

    // Files no loader can read are not used by any TIKI.
    for (const char *corrupt : {"models/monster/grawlix/marktest.ska", "models/players/newjulie/marktest.ska",
                                "models/monster/spad/body/back/body_unhide.tan"}) {
        XCTAssertEqual(referenced.count(corrupt), 0u, "%s is referenced", corrupt);
    }

    std::ostringstream fresh;
    fresh << "# Open-F.A.K.K.2 TIKI report (test T2.7, TikiTests.cpp).\n"
             "# Structure the retail parser tolerated, references to files the retail data does\n"
             "# not contain, and compiled caches that disagree with their text. Reviewed; every\n"
             "# line is a fault in Ritual's data, not in the parser.\n";
    for (const std::string &line : report) {
        fresh << line << "\n";
    }
    const std::string path = fakktest::ProjectPath("tests/golden/tiki-report.txt");
    if (std::getenv("FAKK2_UPDATE_GOLDEN")) {
        std::ofstream(path, std::ios::trunc) << fresh.str();
    } else {
        std::ifstream      in(path);
        std::ostringstream stored;
        stored << in.rdbuf();
        XCTAssertEqual(stored.str(), fresh.str(), "tests/golden/tiki-report.txt is out of date");
    }
}

FAKK_TEST(TikiTests, testGrammar)
{
    const std::map<std::string, std::string> files = {
        {"models/base.tik",
         "TIKI\n$define dir sound/test\nsetup\n{\n  scale 0.5\n  path models/test\n  skelmodel base.skb\n"
         "  surface body shader body.tga\n  surface body shader body2.tga\n  surface all flags nomipmaps\n"
         "  surface cape +nodraw damage 0.5\n  origin 1 2 3\n  lod_scale 2\n}\n"},
        {"models/test.tik",
         "TIKI\n$include models/base.tik\ninit\n{\n  server\n  {\n    classname Test\n  }\n  client\n  {\n"
         "    cache $dir$/a.wav\n  }\n}\nanimations\n{\n  idle idle.ska default_angles crossblend 200\n"
         "  run \"run fast.ska\" weight 2 notimecheck\n  {\n    server\n    {\n      first anim idle\n"
         "      5 sound $dir$/step.wav\n      exit stop\n    }\n    client\n    {\n      every tagspawn tag_a\n"
         "      (\n      count 1\n      life 0.5\n      )\n      last emitteroff\n    }\n  }\n}\n"},
    };
    fakk::TikiModel model;
    std::string     error;
    XCTAssertTrue(fakk::ParseTiki("models/test.tik", MapReader(files), model, &error), "%s", error.c_str());
    XCTAssertTrue(model.unknown.empty());
    XCTAssertTrue(model.warnings.empty());
    XCTAssertEqual(model.scale, 0.5f);
    XCTAssertEqual(model.lodScale, 2.0f);
    XCTAssertEqual(model.origin[2], 3.0f);
    XCTAssertEqual(model.skelModel, "models/test/base.skb");
    XCTAssertEqual(model.includes, std::vector<std::string>{"models/base.tik"});
    XCTAssertEqual(model.surfaces.size(), 3u);
    XCTAssertEqual(model.surfaces[0].shaders, (std::vector<std::string>{"models/test/body.tga", "models/test/body2.tga"}));
    XCTAssertEqual(model.surfaces[1].name, "all");
    XCTAssertEqual(model.surfaces[1].setFlags, fakk::kTikiSurfNoMipmaps);
    XCTAssertEqual(model.surfaces[2].setFlags, fakk::kTikiSurfNoDraw);
    XCTAssertEqual(model.surfaces[2].damage, 0.5f);
    XCTAssertEqual(model.initServer.size(), 1u);
    XCTAssertEqual(model.initClient[0].args, (std::vector<std::string>{"cache", "sound/test/a.wav"}));
    XCTAssertEqual(model.anims.size(), 2u);
    XCTAssertEqual(model.anims[0].file, "models/test/idle.ska");
    XCTAssertEqual(model.anims[0].flags, fakk::kTikiAnimDefaultAngles);
    XCTAssertEqual(model.anims[0].crossblend, 200);
    XCTAssertEqual(model.anims[1].file, "models/test/run fast.ska");
    XCTAssertEqual(model.anims[1].weight, 2.0f);
    const auto &server = model.anims[1].server;
    XCTAssertEqual(server.size(), 3u);
    XCTAssertEqual(server[0].frame, fakk::kTikiFrameFirst);
    XCTAssertEqual(server[1].frame, 5);
    XCTAssertEqual(server[1].args, (std::vector<std::string>{"sound", "sound/test/step.wav"}));
    XCTAssertEqual(server[2].frame, fakk::kTikiFrameExit);
    const auto &client = model.anims[1].client;
    XCTAssertEqual(client.size(), 6u); // every, (, count, life, ), last
    XCTAssertEqual(client[1].args[0], "(");
    XCTAssertEqual(client[2].frame, fakk::kTikiFrameEvery); // a group line takes the frame before it
    XCTAssertEqual(client[2].args, (std::vector<std::string>{"count", "1"}));
    XCTAssertEqual(client[5].frame, fakk::kTikiFrameLast);
}

FAKK_TEST(TikiTests, testUnknownKeywordsAreReportedAndErrorsFail)
{
    std::map<std::string, std::string> files = {
        {"a.tik", "setup\n{\n  scale 1\n  sparkle 3\n  surface s glitter\n}\nanimations\n{\n  idle i.ska shiny\n}\n"},
    };
    fakk::TikiModel model;
    std::string     error;
    XCTAssertTrue(fakk::ParseTiki("a.tik", MapReader(files), model, &error), "%s", error.c_str());
    XCTAssertEqual(model.unknown.size(), 3u);

    const char *bad[] = {
        "setup\n{\n  scale big\n}\n",                    // not a number
        "$include a.tik\n",                              // includes itself
        "$include missing.tik\n",                        // unreadable include
        "animations\n{\n  idle\n}\n",                    // no file
        "setup\n{\n  origin 1 2\n}\n",                   // too few values
        "anim \"unterminated\n",                         // quote
    };
    for (const char *text : bad) {
        files["a.tik"] = text;
        XCTAssertFalse(fakk::ParseTiki("a.tik", MapReader(files), model, &error), "accepted: %s", text);
    }

    // The end of the file closes open blocks, with a warning.
    files["a.tik"] = "animations\n{\n  idle i.ska\n  {\n    server\n    {\n      first anim idle\n";
    XCTAssertTrue(fakk::ParseTiki("a.tik", MapReader(files), model, &error), "%s", error.c_str());
    XCTAssertEqual(model.anims.size(), 1u);
    XCTAssertEqual(model.warnings.size(), 3u);

    // Limits: too many arguments on one command.
    std::string many = "init\n{\n  server\n  {\n    cmd";
    for (int i = 0; i < 40; ++i) {
        many += " x";
    }
    files["a.tik"] = many + "\n  }\n}\n";
    XCTAssertFalse(fakk::ParseTiki("a.tik", MapReader(files), model, &error));
}

FAKK_TEST(TikiTests, testMalformedCikIsRefused)
{
    std::vector<uint8_t> junk(400, 0);
    fakk::CikModel       model;
    std::string          error;
    XCTAssertFalse(fakk::LoadCik(junk.data(), junk.size(), model, &error)); // version 0
    junk[0] = 1;
    junk[4] = 'x';
    // A surface count beyond the limit.
    junk[132] = 0xff;
    XCTAssertFalse(fakk::LoadCik(junk.data(), junk.size(), model, &error));
}


// T2.12: every TIKI frame command names a registered game or client event.
// The command names are gathered from the retail data now; the event tables
// they are checked against arrive with the game modules (deferred register).
FAKK_TEST(TikiTests, testEveryFrameCommandNamesARegisteredEvent)
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(directory, data, &error), "%s", error.c_str());
    const auto            reader = PakReader(data);
    std::set<std::string> server, client;
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            fakk::TikiModel model;
            if (entry.extension() != "tik" || !fakk::ParseTiki(entry.name, reader, model, nullptr)) {
                continue;
            }
            for (const fakk::TikiCommand &c : model.initServer) server.insert(Lower(c.args[0]));
            for (const fakk::TikiCommand &c : model.initClient) client.insert(Lower(c.args[0]));
            for (const fakk::TikiAnim &a : model.anims) {
                for (const fakk::TikiCommand &c : a.server) server.insert(Lower(c.args[0]));
                for (const fakk::TikiCommand &c : a.client) client.insert(Lower(c.args[0]));
            }
        }
    }
    XCTAssertGreaterThan(server.size(), 50u);
    XCTAssertGreaterThan(client.size(), 20u);
    XCTSkip("DEFERRED: needs chunk 3.2 (the fgame and cgame event tables); %zu server and %zu client command names "
            "gathered",
            server.size(), client.size());
}
