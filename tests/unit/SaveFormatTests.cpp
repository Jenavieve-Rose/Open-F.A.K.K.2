// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - tests for the retail save-game reader on synthetic files. (Suite T0)

#include "TestSupport.h"

#include <algorithm>

#include "fakk/save.h"

using fakktest::PutU32;

namespace {

using Bytes = std::vector<uint8_t>;

void PutString(Bytes &out, const std::string &s)
{
    PutU32(out, static_cast<uint32_t>(s.size()));
    out.insert(out.end(), s.begin(), s.end());
}

void PutObject(Bytes &out, const std::string &cls, int32_t index, uint32_t dataSize, int32_t entnum = -1)
{
    PutU32(out, entnum >= 0 ? fakk::kArchiveTypeEntity : fakk::kArchiveTypeObject);
    PutU32(out, dataSize);
    PutString(out, cls);
    if (entnum >= 0) {
        PutU32(out, static_cast<uint32_t>(entnum));
        PutU32(out, 1); // spawnflags
    }
    PutU32(out, static_cast<uint32_t>(index));
    out.insert(out.end(), dataSize, 0xAB);
}

void PutHeader(Bytes &out, int32_t classPointers)
{
    PutU32(out, fakk::kArchiveIdent);
    PutU32(out, fakk::kArchiveVersion);
    PutString(out, "FAKK Archive Version 4");
    PutU32(out, static_cast<uint32_t>(classPointers));
}

struct LevelSpec {
    int32_t                  savegameVersion = fakk::kSavegameVersion;
    int32_t                  events          = 2;
    size_t                   eventBytes      = 13;
    std::vector<std::string> globals = std::vector<std::string>(std::begin(fakk::kLevelGlobalClasses),
                                                                std::end(fakk::kLevelGlobalClasses));
    std::string              world   = "World";
    std::vector<int32_t>     entnums = {0, 5, 7};
    int32_t                  slots   = 10;
    int32_t                  repeatIndexAt = -1; // reuse the previous index at this entity
};

Bytes BuildLevel(const LevelSpec &spec)
{
    Bytes out;
    PutHeader(out, 64);
    PutU32(out, 4);
    PutU32(out, static_cast<uint32_t>(spec.savegameVersion));
    PutU32(out, static_cast<uint32_t>(spec.events));
    out.insert(out.end(), spec.eventBytes, 0x01); // untyped event block
    int32_t index = 1;
    for (const std::string &cls : spec.globals) {
        PutObject(out, cls, index++, 8);
    }
    PutU32(out, static_cast<uint32_t>(spec.slots));
    PutU32(out, static_cast<uint32_t>(spec.entnums.size()));
    PutObject(out, spec.world, index++, 16, 1022);
    for (size_t i = 0; i < spec.entnums.size(); ++i) {
        const int32_t use = static_cast<int32_t>(i) == spec.repeatIndexAt ? index - 1 : index;
        PutObject(out, "Player", use, 12, spec.entnums[i]);
        index = use + 1;
    }
    out.insert(out.end(), 5, 0x02); // alias table
    return out;
}

bool Parse(const Bytes &bytes, fakk::LevelSave &save, std::string &error)
{
    return fakk::ParseLevelSave(bytes.data(), bytes.size(), save, &error);
}

} // namespace


FAKK_TEST(SaveFormatTests, testWalksAWellFormedLevelSave)
{
    fakk::LevelSave save;
    std::string     error;
    XCTAssertTrue(Parse(BuildLevel(LevelSpec()), save, error), "%s", error.c_str());
    XCTAssertEqual(save.header.info, std::string("FAKK Archive Version 4"));
    XCTAssertEqual(save.header.classPointers, 64);
    XCTAssertEqual(save.gameApiVersion, 4);
    XCTAssertEqual(save.pendingEvents, 2);
    XCTAssertEqual(save.eventBytes, 13u);
    XCTAssertEqual(save.globals.size(), 9u);
    XCTAssertEqual(save.globals[2].className, std::string("Level"));
    XCTAssertEqual(save.entitySlots, 10);
    XCTAssertEqual(save.entities.size(), 4u);
    XCTAssertEqual(save.entities[0].entityNumber, 1022);
    XCTAssertEqual(save.entities[2].entityNumber, 5);
    XCTAssertEqual(save.entities[2].spawnflags, 1);
    XCTAssertEqual(save.entities[2].dataSize, 12u);
    XCTAssertEqual(save.trailingBytes, 5u);
}

FAKK_TEST(SaveFormatTests, testRejectsBadHeaders)
{
    Bytes                bytes = BuildLevel(LevelSpec());
    fakk::LevelSave      save;
    std::string          error;

    Bytes badIdent = bytes;
    badIdent[0]    = 'X';
    XCTAssertFalse(Parse(badIdent, save, error));

    Bytes badVersion = bytes;
    badVersion[4]    = 5;
    XCTAssertFalse(Parse(badVersion, save, error));
    XCTAssertTrue(error.find("archive version") != std::string::npos);

    LevelSpec oldSave;
    oldSave.savegameVersion = 7;
    XCTAssertFalse(Parse(BuildLevel(oldSave), save, error));
    XCTAssertTrue(error.find("savegame version") != std::string::npos);

    for (size_t cut : {size_t(3), size_t(20), size_t(40)}) {
        XCTAssertFalse(Parse(Bytes(bytes.begin(), bytes.begin() + static_cast<long>(cut)), save, error));
    }
}

FAKK_TEST(SaveFormatTests, testRejectsWrongObjectOrderAndMissingGame)
{
    fakk::LevelSave save;
    std::string     error;

    LevelSpec swapped;
    std::swap(swapped.globals[1], swapped.globals[2]);
    XCTAssertFalse(Parse(BuildLevel(swapped), save, error));
    XCTAssertTrue(error.find("expected ScriptVariableList") != std::string::npos, "%s", error.c_str());

    LevelSpec noGame;
    noGame.globals[0] = "Gamf";
    XCTAssertFalse(Parse(BuildLevel(noGame), save, error));
    XCTAssertTrue(error.find("no Game object") != std::string::npos);

    LevelSpec noWorld;
    noWorld.world = "Entity";
    XCTAssertFalse(Parse(BuildLevel(noWorld), save, error));
    XCTAssertTrue(error.find("not World") != std::string::npos);
}

FAKK_TEST(SaveFormatTests, testRejectsBadIndicesAndEntityNumbers)
{
    fakk::LevelSave save;
    std::string     error;

    LevelSpec repeatIndex;
    repeatIndex.repeatIndexAt = 1;
    XCTAssertFalse(Parse(BuildLevel(repeatIndex), save, error));
    XCTAssertTrue(error.find("used twice") != std::string::npos);

    LevelSpec repeatEntity;
    repeatEntity.entnums = {0, 5, 5};
    XCTAssertFalse(Parse(BuildLevel(repeatEntity), save, error));
    XCTAssertTrue(error.find("entity number") != std::string::npos);

    LevelSpec tooMany;
    tooMany.slots = 2;
    XCTAssertFalse(Parse(BuildLevel(tooMany), save, error));
    XCTAssertTrue(error.find("entity counts") != std::string::npos);

    LevelSpec eventsWithoutCount;
    eventsWithoutCount.events = 0;
    XCTAssertFalse(Parse(BuildLevel(eventsWithoutCount), save, error));
}

FAKK_TEST(SaveFormatTests, testRejectsAnObjectRunningPastTheEnd)
{
    Bytes bytes = BuildLevel(LevelSpec());
    bytes.resize(bytes.size() - 5 - 12 + 4); // cut into the last entity's data
    fakk::LevelSave save;
    std::string     error;
    XCTAssertFalse(Parse(bytes, save, error));
    XCTAssertTrue(error.find("past the end") != std::string::npos, "%s", error.c_str());
}

FAKK_TEST(SaveFormatTests, testPersistentSave)
{
    Bytes bytes;
    PutHeader(bytes, 3);
    PutU32(bytes, fakk::kPersistentVersion);
    PutObject(bytes, "ScriptVariableList", 1, 20);
    bytes.insert(bytes.end(), 7, 0);

    fakk::PersistentSave save;
    std::string          error;
    XCTAssertTrue(fakk::ParsePersistentSave(bytes.data(), bytes.size(), save, &error), "%s", error.c_str());
    XCTAssertEqual(save.gameVars.dataSize, 20u);
    XCTAssertEqual(save.trailingBytes, 7u);

    Bytes badVersion;
    PutHeader(badVersion, 3);
    PutU32(badVersion, 2);
    XCTAssertFalse(fakk::ParsePersistentSave(badVersion.data(), badVersion.size(), save, &error));
    XCTAssertTrue(error.find("persistent version") != std::string::npos);

    Bytes wrongClass;
    PutHeader(wrongClass, 3);
    PutU32(wrongClass, fakk::kPersistentVersion);
    PutObject(wrongClass, "Level", 1, 4);
    XCTAssertFalse(fakk::ParsePersistentSave(wrongClass.data(), wrongClass.size(), save, &error));
}

FAKK_TEST(SaveFormatTests, testServerSaveInfo)
{
    Bytes bytes(204 + 36, 0);
    const std::string comment = "Starting Somewhere", map = "somewhere", slot = "somewhere0000";
    std::copy(comment.begin(), comment.end(), bytes.begin() + 8);
    std::copy(map.begin(), map.end(), bytes.begin() + 72);
    std::copy(slot.begin(), slot.end(), bytes.begin() + 136);
    bytes[200] = 3;

    fakk::ServerSaveInfo info;
    std::string          error;
    XCTAssertTrue(fakk::ParseServerSaveInfo(bytes.data(), bytes.size(), info, &error), "%s", error.c_str());
    XCTAssertEqual(info.comment, comment);
    XCTAssertEqual(info.mapName, map);
    XCTAssertEqual(info.saveName, slot);
    XCTAssertEqual(info.tailCount, 3u);
    XCTAssertEqual(info.tailBytes, 36u);

    XCTAssertFalse(fakk::ParseServerSaveInfo(bytes.data(), 203, info, &error));
    Bytes noMap = bytes;
    std::fill(noMap.begin() + 72, noMap.begin() + 136, 0);
    XCTAssertFalse(fakk::ParseServerSaveInfo(noMap.data(), noMap.size(), info, &error));
}

