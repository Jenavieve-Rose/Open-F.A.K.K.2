// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - TAN, SKB and SKA loaders and the pose evaluator
// (chunks 2.4 and 2.5; tests T2.4, T2.5 and T2.6).

#import "TestSupport.h"

#include "fakk/gamedata.h"
#include "fakk/skeletal.h"
#include "fakk/tan.h"

#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace {

// Retail files no reader can load: two empty or inconsistent test
// animations and a zero-filled model, none referenced by any TIKI file
// (TikiTests checks that).
const std::set<std::string> kCorruptSka = {"models/monster/grawlix/marktest.ska", "models/players/newjulie/marktest.ska"};
const std::set<std::string> kCorruptTan = {"models/monster/spad/body/back/body_unhide.tan"};
// A test animation whose float quaternions are up to 0.0084 from unit length.
const std::set<std::string> kLooseQuats = {"models/monster/horde/horde_test.ska"};

template <typename Fn> void ForEachEntry(const fakk::GameData &data, const char *ext, Fn fn)
{
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.extension() == ext) {
                std::vector<uint8_t> bytes;
                pak->read(entry, bytes, nullptr);
                fn(entry, bytes);
            }
        }
    }
}

bool ReadData(const fakk::GameData &data, const std::string &name, std::vector<uint8_t> &out)
{
    const fakk::PakFile  *pak   = nullptr;
    const fakk::PakEntry *entry = data.find(name, &pak);
    return entry && pak->read(*entry, out, nullptr);
}

} // namespace

@interface ModelTests : XCTestCase
@end

@implementation ModelTests {
    fakk::GameData _data;
}

- (BOOL)openRetail
{
    const std::string directory = fakktest::RetailDataDirectory();
    if (directory.empty()) {
        return NO;
    }
    std::string error;
    XCTAssertTrue(fakk::OpenGameData(directory, _data, &error), @"%s", error.c_str());
    return YES;
}

// T2.4
- (void)testEveryTanLoadsAndItsVerticesSitInsideEachFramesBounds
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    [self openRetail];
    size_t loaded = 0, total = 0;
    ForEachEntry(_data, "tan", [&](const fakk::PakEntry &entry, const std::vector<uint8_t> &bytes) {
        ++total;
        fakk::TanModel model;
        std::string    error;
        const bool     ok = fakk::LoadTan(bytes.data(), bytes.size(), model, &error);
        if (kCorruptTan.count(entry.key)) {
            XCTAssertFalse(ok, @"%s", entry.name.c_str());
            return;
        }
        XCTAssertTrue(ok, @"%s: %s", entry.name.c_str(), error.c_str());
        if (!ok) {
            return;
        }
        ++loaded;
        std::vector<float> xyz;
        for (const fakk::TanSurface &surface : model.surfaces) {
            for (size_t f = 0; f < model.frames.size(); ++f) {
                fakk::TanFramePositions(model, surface, f, xyz);
                const fakk::TanFrame &frame = model.frames[f];
                for (size_t i = 0; i < xyz.size(); ++i) {
                    const int c = static_cast<int>(i % 3);
                    if (xyz[i] < frame.bounds[0][c] - 1e-3f || xyz[i] > frame.bounds[1][c] + 1e-3f) {
                        XCTFail(@"%s surface %s frame %zu: vertex outside the stored bounds", entry.name.c_str(),
                                surface.name.c_str(), f);
                        return;
                    }
                }
            }
        }
    });
    XCTAssertEqual(total, 576u);
    XCTAssertEqual(loaded, 575u);
}

// T2.5
- (void)testEverySkbAndSkaLoadsWithNormalisedQuaternions
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    [self openRetail];
    size_t skb = 0, skbTotal = 0;
    ForEachEntry(_data, "skb", [&](const fakk::PakEntry &entry, const std::vector<uint8_t> &bytes) {
        ++skbTotal;
        fakk::SkbModel model;
        std::string    error;
        XCTAssertTrue(fakk::LoadSkb(bytes.data(), bytes.size(), model, &error), @"%s: %s", entry.name.c_str(),
                      error.c_str());
        skb += !model.bones.empty();
    });
    XCTAssertEqual(skbTotal, 37u);
    XCTAssertEqual(skb, 37u);

    size_t ska = 0, skaTotal = 0;
    float  worst = 0;
    ForEachEntry(_data, "ska", [&](const fakk::PakEntry &entry, const std::vector<uint8_t> &bytes) {
        ++skaTotal;
        fakk::SkaAnim anim;
        std::string   error;
        const bool    ok = fakk::LoadSka(bytes.data(), bytes.size(), anim, &error);
        if (kCorruptSka.count(entry.key)) {
            XCTAssertFalse(ok, @"%s", entry.name.c_str());
            return;
        }
        XCTAssertTrue(ok, @"%s: %s", entry.name.c_str(), error.c_str());
        ska += ok;
        for (const fakk::SkaFrame &frame : anim.frames) {
            for (const fakk::BonePose &bone : frame.bones) {
                const float len = std::sqrt(bone.quat[0] * bone.quat[0] + bone.quat[1] * bone.quat[1]
                                            + bone.quat[2] * bone.quat[2] + bone.quat[3] * bone.quat[3]);
                if (kLooseQuats.count(entry.key)) {
                    XCTAssertLessThan(std::fabs(len - 1), 0.01f, @"%s", entry.name.c_str());
                } else {
                    worst = std::fmax(worst, std::fabs(len - 1));
                }
            }
        }
    });
    XCTAssertEqual(skaTotal, 1278u);
    XCTAssertEqual(ska, 1276u);
    XCTAssertLessThan(worst, 0.001f);
}

// T2.6: tags against the independent Python reference, and the evaluator's
// conventions against the bounds Ritual's exporter stored in every frame.
- (void)testPoseMatchesTheReferenceTagValues
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    [self openRetail];
    std::ifstream in(fakktest::ProjectPath("tests/golden/skeletal-tags.txt"));
    XCTAssertTrue(in.good());

    std::map<std::string, fakk::SkbModel> models;
    std::map<std::string, fakk::SkaAnim>  anims;
    const std::map<std::string, std::string> folders = {
        {"julie_base.skb", "models/players/newjulie"}, {"gruff_base.skb", "models/npc/gruff"},
        {"otto_base.skb", "models/npc/otto"},          {"creeper_base.skb", "models/monster/creeper"},
        {"edenfem_base.skb", "models/npc/edenfemale"},
    };
    std::string line;
    size_t      checked = 0;
    std::set<std::string> pairs;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::istringstream row(line);
        std::string        modelName, animName, bone;
        float              time = 0, expected[12];
        row >> modelName >> animName >> time >> bone;
        for (float &v : expected) {
            row >> v;
        }
        for (char &c : bone) {
            c = c == '_' ? ' ' : c;
        }
        const std::string folder = folders.at(modelName);
        std::vector<uint8_t> bytes;
        std::string          error;
        if (!models.count(modelName)) {
            XCTAssertTrue(ReadData(_data, folder + "/" + modelName, bytes));
            XCTAssertTrue(fakk::LoadSkb(bytes.data(), bytes.size(), models[modelName], &error), @"%s", error.c_str());
        }
        const std::string animKey = folder + "/" + animName + ".ska";
        if (!anims.count(animKey)) {
            XCTAssertTrue(ReadData(_data, animKey, bytes));
            XCTAssertTrue(fakk::LoadSka(bytes.data(), bytes.size(), anims[animKey], &error), @"%s", error.c_str());
        }
        const fakk::SkbModel &model = models[modelName];
        fakk::PoseInput        input;
        input.legs.to = {&anims[animKey], time, true};
        std::vector<fakk::BoneTransform> pose;
        XCTAssertTrue(fakk::EvaluatePose(model, input, pose, &error), @"%s", error.c_str());
        // Bone names in the golden file had spaces turned into underscores;
        // TAG_ names never contain either, so match on both spellings.
        int32_t index = model.findBone(bone);
        if (index < 0) {
            std::string underscored = bone;
            for (char &c : underscored) {
                c = c == ' ' ? '_' : c;
            }
            index = model.findBone(underscored);
        }
        XCTAssertGreaterThanOrEqual(index, 0, @"%s has no bone %s", modelName.c_str(), bone.c_str());
        if (index < 0) {
            continue;
        }
        const fakk::BoneTransform &t = pose[static_cast<size_t>(index)];
        const float actual[12] = {t.origin[0],  t.origin[1],  t.origin[2],  t.axis[0][0], t.axis[0][1], t.axis[0][2],
                                  t.axis[1][0], t.axis[1][1], t.axis[1][2], t.axis[2][0], t.axis[2][1], t.axis[2][2]};
        for (int k = 0; k < 12; ++k) {
            XCTAssertEqualWithAccuracy(actual[k], expected[k], 0.01f, @"%s %s t=%.3f %s value %d", modelName.c_str(),
                                       animName.c_str(), time, bone.c_str(), k);
        }
        pairs.insert(modelName + animName);
        ++checked;
    }
    XCTAssertEqual(pairs.size(), 15u); // 5 models x 3 animations
    XCTAssertGreaterThan(checked, 400u);

    // Hand-checked against the model: Julie stands about 100 units tall,
    // her head near the top and both feet near the floor.
    const fakk::SkbModel &julie = models["julie_base.skb"];
    fakk::PoseInput        idle;
    idle.legs.to = {&anims["models/players/newjulie/stand_idle.ska"], 0, true};
    std::vector<fakk::BoneTransform> pose;
    fakk::EvaluatePose(julie, idle, pose, nullptr);
    XCTAssertEqualWithAccuracy(pose[static_cast<size_t>(julie.findBone("Bip01 Pelvis"))].origin[2], 61.84f, 0.01f);
    XCTAssertEqualWithAccuracy(pose[static_cast<size_t>(julie.findBone("Bip01 Head"))].origin[2], 89.72f, 0.01f);
    XCTAssertLessThan(pose[static_cast<size_t>(julie.findBone("Bip01 L Foot"))].origin[2], 10.0f);
    XCTAssertLessThan(pose[static_cast<size_t>(julie.findBone("Bip01 R Foot"))].origin[2], 10.0f);
}

- (void)testSkinnedMeshesFillTheExportersFrameBounds
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    [self openRetail];
    struct Case {
        const char *model;
        const char *anim;
    };
    const Case cases[] = {
        {"models/players/newjulie/julie_base.skb", "models/players/newjulie/attack_1.ska"},
        {"models/players/newjulie/julie_base.skb", "models/players/newjulie/run_norm.ska"},
        {"models/npc/gruff/gruff_base.skb", "models/npc/gruff/walk.ska"},
        {"models/npc/otto/otto_base.skb", "models/npc/otto/otto_run.ska"},
        {"models/monster/creeper/creeper_base.skb", "models/monster/creeper/creeper_attack1.ska"},
        {"models/npc/edenfemale/edenfem_base.skb", "models/npc/edenfemale/walk.ska"},
    };
    for (const Case &c : cases) {
        std::vector<uint8_t> bytes;
        fakk::SkbModel       model;
        fakk::SkaAnim        anim;
        XCTAssertTrue(ReadData(_data, c.model, bytes) && fakk::LoadSkb(bytes.data(), bytes.size(), model, nullptr));
        XCTAssertTrue(ReadData(_data, c.anim, bytes) && fakk::LoadSka(bytes.data(), bytes.size(), anim, nullptr));
        for (size_t f = 0; f < anim.frames.size(); ++f) {
            std::vector<fakk::BoneTransform> pose;
            fakk::ComposePose(model, anim.frames[f].bones, pose);
            float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
            std::vector<float> xyz;
            for (const fakk::SkelSurface &surface : model.surfaces) {
                fakk::SkinSurface(surface, pose, xyz);
                for (size_t i = 0; i < xyz.size(); ++i) {
                    lo[i % 3] = std::fmin(lo[i % 3], xyz[i]);
                    hi[i % 3] = std::fmax(hi[i % 3], xyz[i]);
                }
            }
            for (int k = 0; k < 3; ++k) {
                XCTAssertEqualWithAccuracy(lo[k], anim.frames[f].bounds[0][k], 1.5f, @"%s frame %zu", c.anim, f);
                XCTAssertEqualWithAccuracy(hi[k], anim.frames[f].bounds[1][k], 1.5f, @"%s frame %zu", c.anim, f);
            }
        }
    }
}

- (void)testLegsTorsoSplitAndCrossBlend
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    [self openRetail];
    std::vector<uint8_t> bytes;
    fakk::SkbModel       julie;
    fakk::SkaAnim        run, attack;
    XCTAssertTrue(ReadData(_data, "models/players/newjulie/julie_base.skb", bytes)
                  && fakk::LoadSkb(bytes.data(), bytes.size(), julie, nullptr));
    XCTAssertTrue(ReadData(_data, "models/players/newjulie/run_norm.ska", bytes)
                  && fakk::LoadSka(bytes.data(), bytes.size(), run, nullptr));
    XCTAssertTrue(ReadData(_data, "models/players/newjulie/attack_1.ska", bytes)
                  && fakk::LoadSka(bytes.data(), bytes.size(), attack, nullptr));

    std::vector<fakk::BoneTransform> legsOnly, torsoOnly, split;
    fakk::PoseInput                  in;
    in.legs.to = {&run, 0.2f, true};
    fakk::EvaluatePose(julie, in, legsOnly, nullptr);
    in.legs.to = {&attack, 0.2f, true};
    fakk::EvaluatePose(julie, in, torsoOnly, nullptr);
    in.legs.to  = {&run, 0.2f, true};
    in.torso.to = {&attack, 0.2f, true};
    fakk::EvaluatePose(julie, in, split, nullptr);

    // Leg bones (the pelvis chain down to the feet) follow the run.
    const int32_t foot = julie.findBone("Bip01 L Foot");
    for (int k = 0; k < 3; ++k) {
        XCTAssertEqualWithAccuracy(split[static_cast<size_t>(foot)].origin[k], legsOnly[static_cast<size_t>(foot)].origin[k], 1e-4f);
    }
    XCTAssertTrue(julie.bones[static_cast<size_t>(julie.findBone("Bip01 L Thigh"))].flags & fakk::kSkelBoneFlagLeg);
    XCTAssertFalse(julie.bones[static_cast<size_t>(julie.findBone("Bip01 Head"))].flags & fakk::kSkelBoneFlagLeg);

    // Cross-blend: weight 0 is the old animation, 1 the new, 0.5 between.
    std::vector<fakk::BoneTransform> b0, b1, bh;
    fakk::PoseInput                  blend;
    blend.legs.from  = {&run, 0.2f, true};
    blend.legs.to    = {&attack, 0.2f, true};
    blend.legs.blend = 0;
    fakk::EvaluatePose(julie, blend, b0, nullptr);
    blend.legs.blend = 1;
    fakk::EvaluatePose(julie, blend, b1, nullptr);
    blend.legs.blend = 0.5f;
    fakk::EvaluatePose(julie, blend, bh, nullptr);
    const int32_t hand = julie.findBone("Bip01 R Hand");
    for (int k = 0; k < 3; ++k) {
        XCTAssertEqualWithAccuracy(b0[static_cast<size_t>(hand)].origin[k], legsOnly[static_cast<size_t>(hand)].origin[k], 1e-4f);
        XCTAssertEqualWithAccuracy(b1[static_cast<size_t>(hand)].origin[k], torsoOnly[static_cast<size_t>(hand)].origin[k], 1e-4f);
    }
    // Half-way lies between the two (each coordinate within their range, with slack for the arc).
    for (int k = 0; k < 3; ++k) {
        const float lo = std::fmin(b0[static_cast<size_t>(hand)].origin[k], b1[static_cast<size_t>(hand)].origin[k]);
        const float hi = std::fmax(b0[static_cast<size_t>(hand)].origin[k], b1[static_cast<size_t>(hand)].origin[k]);
        XCTAssertGreaterThanOrEqual(bh[static_cast<size_t>(hand)].origin[k], lo - 5.0f);
        XCTAssertLessThanOrEqual(bh[static_cast<size_t>(hand)].origin[k], hi + 5.0f);
    }

    // A mismatched skeleton is refused.
    fakk::SkaAnim wrong = run;
    wrong.numBones      = 40;
    fakk::PoseInput bad;
    bad.legs.to = {&wrong, 0, true};
    std::string error;
    XCTAssertFalse(fakk::EvaluatePose(julie, bad, split, &error));
}

- (void)testMalformedModelsAreRefused
{
    std::string    error;
    fakk::SkbModel skb;
    fakk::SkaAnim  ska;
    fakk::TanModel tan;
    std::vector<uint8_t> junk(256, 0);
    XCTAssertFalse(fakk::LoadSkb(junk.data(), junk.size(), skb, &error));
    XCTAssertFalse(fakk::LoadSka(junk.data(), junk.size(), ska, &error));
    XCTAssertFalse(fakk::LoadTan(junk.data(), junk.size(), tan, &error));

    FAKK_REQUIRE_RETAIL_DATA(directory);
    [self openRetail];
    std::vector<uint8_t> bytes;
    XCTAssertTrue(ReadData(_data, "models/players/newjulie/julie_base.skb", bytes));
    // Bone count above TIKI_SKEL_MAXBONES, and a parent after its child.
    std::vector<uint8_t> many = bytes;
    many[76] = 200;
    XCTAssertFalse(fakk::LoadSkb(many.data(), many.size(), skb, &error));
    std::vector<uint8_t> order = bytes;
    order[92 + 72] = 5; // bone 1's parent -> bone 5
    XCTAssertFalse(fakk::LoadSkb(order.data(), order.size(), skb, &error));
    for (size_t cut : {size_t(100), bytes.size() / 2, bytes.size() - 1}) {
        XCTAssertFalse(fakk::LoadSkb(bytes.data(), cut, skb, &error), @"accepted %zu bytes", cut);
    }
}

@end
