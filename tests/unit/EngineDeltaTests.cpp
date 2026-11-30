// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - entityState_t and playerState_t delta coding: 100,000
// random pairs of each round-trip exactly. (Suite T1.6)
//
// The member lists below are written from the structures in q_shared.h, not
// from msg.cpp, so a field missing from the codec's tables fails the test.

#include "EngineSupport.h"

#include <cstddef>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

enum Kind { INT, FLOAT, BYTE };

struct Member {
    size_t offset;
    Kind   kind;
};

size_t KindSize(Kind kind)
{
    return kind == BYTE ? 1 : 4;
}

#define ADD(list, type, field, kind) list.push_back({offsetof(type, field), kind})
#define ADD_N(list, type, field, n, kind)                                                       \
    for (size_t i_ = 0; i_ < (n); ++i_) {                                                       \
        list.push_back({offsetof(type, field) + i_ * KindSize(kind), kind});                    \
    }

std::vector<Member> EntityMembers()
{
    std::vector<Member> m;
    ADD(m, entityState_t, eType, INT);
    ADD(m, entityState_t, eFlags, INT);
    for (size_t t = 0; t < 2; ++t) {
        const size_t base = t == 0 ? offsetof(entityState_t, pos) : offsetof(entityState_t, apos);
        m.push_back({base + offsetof(trajectory_t, trType), INT});
        m.push_back({base + offsetof(trajectory_t, trTime), INT});
        m.push_back({base + offsetof(trajectory_t, trDuration), INT});
        for (size_t i = 0; i < 3; ++i) {
            m.push_back({base + offsetof(trajectory_t, trBase) + 4 * i, FLOAT});
            m.push_back({base + offsetof(trajectory_t, trDelta) + 4 * i, FLOAT});
        }
    }
    ADD_N(m, entityState_t, netorigin, 3, FLOAT);
    ADD_N(m, entityState_t, origin, 3, FLOAT);
    ADD_N(m, entityState_t, origin2, 3, FLOAT);
    ADD_N(m, entityState_t, netangles, 3, FLOAT);
    ADD_N(m, entityState_t, angles, 3, FLOAT);
    ADD(m, entityState_t, constantLight, INT);
    ADD(m, entityState_t, loopSound, INT);
    ADD(m, entityState_t, loopSoundVolume, FLOAT);
    ADD(m, entityState_t, loopSoundMinDist, FLOAT);
    ADD(m, entityState_t, parent, INT);
    ADD(m, entityState_t, tag_num, INT);
    ADD(m, entityState_t, attach_use_angles, INT);
    ADD_N(m, entityState_t, attach_offset, 3, FLOAT);
    ADD(m, entityState_t, modelindex, INT);
    ADD(m, entityState_t, skinNum, INT);
    ADD(m, entityState_t, anim, INT);
    ADD(m, entityState_t, frame, INT);
    ADD(m, entityState_t, crossblend_time, INT);
    ADD(m, entityState_t, torso_anim, INT);
    ADD(m, entityState_t, torso_frame, INT);
    ADD(m, entityState_t, torso_crossblend_time, INT);
    ADD_N(m, entityState_t, bone_tag, NUM_BONE_CONTROLLERS, INT);
    ADD_N(m, entityState_t, bone_angles, NUM_BONE_CONTROLLERS * 3, FLOAT);
    ADD_N(m, entityState_t, surfaces, MAX_MODEL_SURFACES, BYTE);
    ADD(m, entityState_t, clientNum, INT);
    ADD(m, entityState_t, groundEntityNum, INT);
    ADD(m, entityState_t, solid, INT);
    ADD(m, entityState_t, scale, FLOAT);
    ADD(m, entityState_t, alpha, FLOAT);
    ADD(m, entityState_t, renderfx, INT);
    return m;
}

// Not sent over the network (engine- and game-local).
size_t EntityLocalBytes()
{
    const entityState_t *e = nullptr;
    return sizeof(e->number) + sizeof(e->bone_quat) + sizeof(e->bindparent) + sizeof(e->quat) + sizeof(e->mat);
}

std::vector<Member> PlayerMembers()
{
    std::vector<Member> m;
    ADD(m, playerState_t, commandTime, INT);
    ADD(m, playerState_t, pm_type, INT);
    ADD(m, playerState_t, bobCycle, INT);
    ADD(m, playerState_t, pm_flags, INT);
    ADD(m, playerState_t, pm_time, INT);
    ADD(m, playerState_t, pm_runtime, INT);
    ADD_N(m, playerState_t, origin, 3, FLOAT);
    ADD_N(m, playerState_t, velocity, 3, FLOAT);
    ADD(m, playerState_t, gravity, INT);
    ADD(m, playerState_t, speed, INT);
    ADD_N(m, playerState_t, delta_angles, 3, INT);
    ADD(m, playerState_t, groundEntityNum, INT);
    ADD(m, playerState_t, walking, INT);
    ADD(m, playerState_t, groundPlane, INT);
    ADD(m, playerState_t, feetfalling, INT);
    ADD_N(m, playerState_t, falldir, 3, FLOAT);
    ADD(m, playerState_t, groundTrace.allsolid, INT);
    ADD(m, playerState_t, groundTrace.startsolid, INT);
    ADD(m, playerState_t, groundTrace.fraction, FLOAT);
    ADD_N(m, playerState_t, groundTrace.endpos, 3, FLOAT);
    ADD_N(m, playerState_t, groundTrace.plane.normal, 3, FLOAT);
    ADD(m, playerState_t, groundTrace.plane.dist, FLOAT);
    ADD(m, playerState_t, groundTrace.plane.type, BYTE);
    ADD(m, playerState_t, groundTrace.plane.signbits, BYTE);
    ADD_N(m, playerState_t, groundTrace.plane.pad, 2, BYTE);
    ADD(m, playerState_t, groundTrace.surfaceFlags, INT);
    ADD(m, playerState_t, groundTrace.contents, INT);
    ADD(m, playerState_t, groundTrace.entityNum, INT);
    ADD(m, playerState_t, clientNum, INT);
    ADD_N(m, playerState_t, viewangles, 3, FLOAT);
    ADD(m, playerState_t, viewheight, INT);
    ADD_N(m, playerState_t, stats, MAX_STATS, INT);
    ADD_N(m, playerState_t, activeItems, MAX_ACTIVE_ITEMS, INT);
    ADD_N(m, playerState_t, inventory_name_index, MAX_INVENTORY, INT);
    ADD_N(m, playerState_t, ammo_name_index, MAX_AMMO, INT);
    ADD_N(m, playerState_t, ammo_amount, MAX_AMMOCOUNT, INT);
    ADD_N(m, playerState_t, max_ammo_amount, MAX_AMMOCOUNT, INT);
    ADD(m, playerState_t, current_music_mood, INT);
    ADD(m, playerState_t, fallback_music_mood, INT);
    ADD(m, playerState_t, music_volume, FLOAT);
    ADD(m, playerState_t, music_volume_fade_time, FLOAT);
    ADD(m, playerState_t, reverb_type, INT);
    ADD(m, playerState_t, reverb_level, FLOAT);
    ADD_N(m, playerState_t, blend, 4, FLOAT);
    ADD(m, playerState_t, fov, FLOAT);
    ADD_N(m, playerState_t, camera_origin, 3, FLOAT);
    ADD_N(m, playerState_t, camera_angles, 3, FLOAT);
    ADD(m, playerState_t, camera_time, FLOAT);
    ADD_N(m, playerState_t, camera_offset, 3, FLOAT);
    ADD_N(m, playerState_t, damage_angles, 3, FLOAT);
    ADD(m, playerState_t, camera_flags, INT);
    return m;
}

size_t PlayerLocalBytes()
{
    const playerState_t *p = nullptr;
    return sizeof(p->ping) + sizeof(p->groundTrace.ent);
}

size_t MemberBytes(const std::vector<Member> &members)
{
    size_t total = 0;
    for (const Member &m : members) {
        total += KindSize(m.kind);
    }
    return total;
}

struct Random {
    uint64_t state;
    uint32_t next()
    {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return static_cast<uint32_t>(state >> 16);
    }
    uint32_t below(uint32_t n) { return next() % n; }
};

// Values that exercise every float path: small whole numbers (the short
// form), negative zero, ordinary floats, and arbitrary bit patterns
// including infinities and NaNs.
uint32_t RandomFloatBits(Random &rng)
{
    float value;
    switch (rng.below(5)) {
    case 0: value = static_cast<float>(static_cast<int>(rng.below(8192)) - 4096); break;
    case 1: value = -0.0f; break;
    case 2: value = static_cast<float>(static_cast<int32_t>(rng.next())) / 1024.0f; break;
    case 3: value = static_cast<float>(rng.below(100000)) + 0.5f; break;
    default: {
        uint32_t bits = rng.next();
        return bits;
    }
    }
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

uint32_t RandomIntBits(Random &rng)
{
    switch (rng.below(4)) {
    case 0: return rng.below(256);
    case 1: return static_cast<uint32_t>(-static_cast<int32_t>(rng.below(1024)));
    case 2: return rng.below(65536);
    default: return rng.next();
    }
}

void Mutate(void *state, const std::vector<Member> &members, Random &rng, size_t changes)
{
    for (size_t c = 0; c < changes; ++c) {
        const Member &m = members[rng.below(static_cast<uint32_t>(members.size()))];
        unsigned char *p = static_cast<unsigned char *>(state) + m.offset;
        if (m.kind == BYTE) {
            *p = static_cast<unsigned char>(rng.next());
        } else {
            const uint32_t bits = m.kind == FLOAT ? RandomFloatBits(rng) : RandomIntBits(rng);
            std::memcpy(p, &bits, sizeof(bits));
        }
    }
}

void FillRandom(void *state, size_t size, Random &rng)
{
    unsigned char *p = static_cast<unsigned char *>(state);
    for (size_t i = 0; i < size; ++i) {
        p[i] = static_cast<unsigned char>(rng.next());
    }
}

size_t ChangeCount(Random &rng, size_t memberCount)
{
    switch (rng.below(4)) {
    case 0: return 0;
    case 1: return 1 + rng.below(3);
    case 2: return 1 + rng.below(20);
    default: return 1 + rng.below(static_cast<uint32_t>(memberCount));
    }
}

const int kPairs = 100000;

// What a read leaves in the fields FAKK2 does not send: derived from the
// angles and bone angles that are sent, as Ritual's client derives them
// (MSG_ReadDeltaEntity).
entityState_t AfterRead(entityState_t s)
{
    EulerToQuat(s.angles, s.quat);
    AnglesToAxis(s.angles, s.mat);
    for (int i = 0; i < NUM_BONE_CONTROLLERS; i++) {
        if (s.bone_tag[i] >= 0) {
            EulerToQuat(s.bone_angles[i], s.bone_quat[i]);
        } else {
            s.bone_quat[i][0] = s.bone_quat[i][1] = s.bone_quat[i][2] = 0;
            s.bone_quat[i][3] = 1;
        }
    }
    return s;
}

} // namespace


FAKK_SETUP(EngineDeltaTests)
{
    enginetest::CoreInit();
}

FAKK_TEST(EngineDeltaTests, testMemberListsCoverTheStructures)
{
    // Every byte of entityState_t is either sent or listed as local.
    XCTAssertEqual(MemberBytes(EntityMembers()) + EntityLocalBytes(), sizeof(entityState_t));
    // playerState_t holds a pointer, so allow its alignment padding only.
    const size_t covered = MemberBytes(PlayerMembers()) + PlayerLocalBytes();
    XCTAssertLessThanOrEqual(covered, sizeof(playerState_t));
    XCTAssertLessThan(sizeof(playerState_t) - covered, alignof(playerState_t));
}

FAKK_TEST(EngineDeltaTests, testRandomEntityStatesRoundTrip)
{
    const std::vector<Member> members = EntityMembers();
    std::vector<byte>         buffer(MAX_MSGLEN);
    Random                    rng{0x0FA4C2E0E7175ull};

    for (int pair = 0; pair < kPairs; ++pair) {
        entityState_t from, to, decoded;
        FillRandom(&from, sizeof(from), rng);
        from.number = static_cast<int>(rng.below(MAX_GENTITIES - 1));
        to = from;
        Mutate(&to, members, rng, ChangeCount(rng, members.size()));

        msg_t msg;
        MSG_Init(&msg, buffer.data(), buffer.size());
        MSG_WriteDeltaEntity(&msg, &from, &to, qtrue);
        XCTAssertFalse(msg.overflowed);

        MSG_BeginReading(&msg);
        const int number = MSG_ReadEntityNum(&msg);
        XCTAssertEqual(number, to.number);
        std::memset(&decoded, 0xEE, sizeof(decoded));
        MSG_ReadDeltaEntity(&msg, &from, &decoded, number);

        const entityState_t expected = AfterRead(to);
        if (std::memcmp(&decoded, &expected, sizeof(expected)) != 0) {
            XCTFail("entity pair %d did not round-trip", pair);
            return;
        }
    }
}

FAKK_TEST(EngineDeltaTests, testRandomPlayerStatesRoundTrip)
{
    const std::vector<Member> members = PlayerMembers();
    std::vector<byte>         buffer(MAX_MSGLEN);
    Random                    rng{0x9A7E57A7E5ull};

    for (int pair = 0; pair < kPairs; ++pair) {
        playerState_t from, to, decoded;
        FillRandom(&from, sizeof(from), rng);
        to = from;
        Mutate(&to, members, rng, ChangeCount(rng, members.size()));

        msg_t msg;
        MSG_Init(&msg, buffer.data(), buffer.size());
        MSG_WriteDeltaPlayerstate(&msg, &from, &to);
        XCTAssertFalse(msg.overflowed);

        MSG_BeginReading(&msg);
        std::memset(&decoded, 0xEE, sizeof(decoded));
        MSG_ReadDeltaPlayerstate(&msg, &from, &decoded);

        if (std::memcmp(&decoded, &to, sizeof(to)) != 0) {
            XCTFail("player pair %d did not round-trip", pair);
            return;
        }
    }
}

FAKK_TEST(EngineDeltaTests, testPlayerStateFromNullDeltasAgainstZero)
{
    Random        rng{0x11ull};
    playerState_t zero, to, decoded;
    std::memset(&zero, 0, sizeof(zero));
    to = zero;
    Mutate(&to, PlayerMembers(), rng, 60);

    std::vector<byte> buffer(MAX_MSGLEN);
    msg_t             msg;
    MSG_Init(&msg, buffer.data(), buffer.size());
    MSG_WriteDeltaPlayerstate(&msg, NULL, &to);
    MSG_BeginReading(&msg);
    MSG_ReadDeltaPlayerstate(&msg, NULL, &decoded);
    XCTAssertEqual(std::memcmp(&decoded, &to, sizeof(to)), 0);
}

FAKK_TEST(EngineDeltaTests, testEntityRemoveAndUnchanged)
{
    entityState_t from, decoded;
    std::memset(&from, 0, sizeof(from));
    from.number = 77;
    from.origin[0] = 12.5f;

    std::vector<byte> buffer(MAX_MSGLEN);
    msg_t             msg;

    // Removal: to == NULL.
    MSG_Init(&msg, buffer.data(), buffer.size());
    MSG_WriteDeltaEntity(&msg, &from, NULL, qtrue);
    MSG_BeginReading(&msg);
    int number = MSG_ReadEntityNum(&msg);
    MSG_ReadDeltaEntity(&msg, &from, &decoded, number);
    XCTAssertEqual(decoded.number, MAX_GENTITIES - 1);

    // No change with force: the entity number and two bits.
    MSG_Init(&msg, buffer.data(), buffer.size());
    MSG_WriteDeltaEntity(&msg, &from, &from, qtrue);
    MSG_BeginReading(&msg);
    number = MSG_ReadEntityNum(&msg);
    MSG_ReadDeltaEntity(&msg, &from, &decoded, number);
    const entityState_t expected = AfterRead(from);
    XCTAssertEqual(std::memcmp(&decoded, &expected, sizeof(expected)), 0);

    // No change without force writes nothing.
    MSG_Init(&msg, buffer.data(), buffer.size());
    MSG_WriteDeltaEntity(&msg, &from, &from, qfalse);
    XCTAssertEqual(msg.cursize, 0u);
}

FAKK_TEST(EngineDeltaTests, testLocalFieldsAreNotSent)
{
    entityState_t from, to;
    std::memset(&from, 0, sizeof(from));
    from.number = 3;
    to = from;
    to.bone_quat[0][0] = 1.0f;
    to.bindparent      = 9;
    to.quat[3]         = 1.0f;
    to.mat[1][1]       = 1.0f;

    std::vector<byte> buffer(MAX_MSGLEN);
    msg_t             msg;
    MSG_Init(&msg, buffer.data(), buffer.size());
    MSG_WriteDeltaEntity(&msg, &from, &to, qfalse);
    XCTAssertEqual(msg.cursize, 0u, "bone_quat, bindparent, quat and mat are local to each side");
}

// The fields FAKK2 does not send are derived on read: the cgame slerps quat
// when an entity turns, and the renderer poses bone controllers (heads,
// torsos, lip-sync mouths) from bone_quat. Left at zero, turning actors
// snapped to yaw 0 and no controller reached the renderer.
FAKK_TEST(EngineDeltaTests, testReadDerivesQuatAndBoneQuats)
{
    entityState_t from, to, decoded;
    std::memset(&from, 0, sizeof(from));
    for (int i = 0; i < NUM_BONE_CONTROLLERS; i++) {
        from.bone_tag[i] = -1;
    }
    from.number = 12;
    to          = from;
    to.angles[YAW]               = 90.0f;
    to.bone_tag[0]               = 7;     // tag_mouth on kerrie.tik
    to.bone_angles[0][PITCH]     = 8.0f;  // a lip-sync level
    to.bone_quat[0][3]           = 0.0f;  // not sent: must be rebuilt

    std::vector<byte> buffer(MAX_MSGLEN);
    msg_t             msg;
    MSG_Init(&msg, buffer.data(), buffer.size());
    MSG_WriteDeltaEntity(&msg, &from, &to, qtrue);
    MSG_BeginReading(&msg);
    const int number = MSG_ReadEntityNum(&msg);
    MSG_ReadDeltaEntity(&msg, &from, &decoded, number);

    // yaw 90: (0, 0, -sin 45, cos 45), the game's MatToQuat of AnglesToAxis
    XCTAssertEqualWithAccuracy(decoded.quat[2], -std::sqrt(0.5f), 1e-5f);
    XCTAssertEqualWithAccuracy(decoded.quat[3], std::sqrt(0.5f), 1e-5f);
    XCTAssertEqualWithAccuracy(decoded.mat[0][1], 1.0f, 1e-5f); // forward is +Y
    float mouth[4];
    EulerToQuat(to.bone_angles[0], mouth);
    for (int k = 0; k < 4; k++) {
        XCTAssertEqualWithAccuracy(decoded.bone_quat[0][k], mouth[k], 1e-6f);
    }
    XCTAssertGreaterThan(std::fabs(decoded.bone_quat[0][1]), 0.05f); // pitch turns about Y
    // unused controllers hold the identity
    XCTAssertEqualWithAccuracy(decoded.bone_quat[1][3], 1.0f, 1e-6f);
}
