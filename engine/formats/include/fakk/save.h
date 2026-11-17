// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - retail save games (.sav, .spv, .ssv).
//
// The retail game writes three files per save slot:
//   .sav  the level: every saved object, written by Ritual's fgame Archiver
//   .spv  persistent player data carried between levels, same container
//   .ssv  a record written by the closed engine: 200 fixed bytes, then a
//         variable tail that starts with a u32 count (not yet decoded)
//
// Container layout, from vendor/ritual/fgame/archive.cpp (archive version 4,
// built without ARCHIVE_USE_TYPES, 32-bit size_t):
//   u32 "FAKK", u32 version, string info, i32 class-pointer count, body...
//   string = u32 length + bytes, no terminator
//   object = u32 type (15 object, 21 entity), u32 data size, string class,
//            [entity: i32 entnum, i32 spawnflags], i32 index, data
// Field values inside an object are untyped, so this reader walks object
// frames and checks their framing; it does not decode object contents.
// These files are the behaviour oracle: the ported game code must read them
// and write the same object sequence back (design doc, section 8).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace fakk {

constexpr uint32_t kArchiveIdent         = 0x4B4B4146u; // "FAKK", little-endian
constexpr uint32_t kArchiveVersion       = 4;
constexpr uint32_t kArchiveTypeObject    = 15;          // ARC_Object
constexpr uint32_t kArchiveTypeEntity    = 21;          // ARC_Entity
constexpr int32_t  kSavegameVersion      = 8;           // g_main.cpp SAVEGAME_VERSION
constexpr int32_t  kPersistentVersion    = 1;           // g_main.cpp PERSISTANT_VERSION
constexpr size_t   kServerSaveFixedSize  = 204;         // through the tail's count

// The objects G_ArchiveLevel writes before the entities, in order.
extern const char *const kLevelGlobalClasses[9];

struct ArchiveHeader {
    uint32_t    version       = 0;
    std::string info;               // "FAKK Archive Version 4"
    int32_t     classPointers = 0;  // number of object indices in the file
    size_t      bodyOffset    = 0;
};

struct ArchivedObject {
    uint32_t    type         = 0;
    std::string className;
    int32_t     index        = 0;
    int32_t     entityNumber = -1;   // entities only
    int32_t     spawnflags   = 0;    // entities only
    size_t      frameOffset  = 0;    // where the frame starts in the file
    size_t      dataOffset   = 0;
    uint32_t    dataSize     = 0;

    bool isEntity() const { return type == kArchiveTypeEntity; }
};

struct LevelSave {
    ArchiveHeader               header;
    int32_t                     gameApiVersion  = 0;
    int32_t                     savegameVersion = 0;
    int32_t                     pendingEvents   = 0;
    size_t                      eventBytes      = 0;  // the untyped event block
    std::vector<ArchivedObject> globals;              // kLevelGlobalClasses
    int32_t                     entitySlots     = 0;  // globals.num_entities
    std::vector<ArchivedObject> entities;             // the world, then each saved entity
    size_t                      trailingBytes   = 0;  // alias table after the entities
};

struct PersistentSave {
    ArchiveHeader  header;
    int32_t        version = 0;
    ArchivedObject gameVars;                          // ScriptVariableList
    size_t         trailingBytes = 0;                 // per-player persistent data
};

struct ServerSaveInfo {
    std::string comment;   // the title shown in the load menu
    std::string mapName;
    std::string saveName;  // slot name, e.g. "training0000"
    uint32_t    tailCount = 0;
    size_t      tailBytes = 0;
};

// One save slot: <dir>/<base>.sav, .spv and .ssv, e.g. base "config_training0000".
struct SaveSlot {
    std::string    base;
    size_t         savBytes = 0, spvBytes = 0, ssvBytes = 0;
    LevelSave      level;
    PersistentSave persistent;
    ServerSaveInfo server;
};

// Slot base names in a save folder (every .sav), sorted.
std::vector<std::string> ListSaveSlots(const std::string &saveDirectory);

bool OpenSaveSlot(const std::string &saveDirectory, const std::string &base, SaveSlot &out, std::string *error);

// Canonical text for one slot, as recorded in tests/oracle/retail-saves.txt:
// a "[slot <base>]" line, file sizes, counts, the global objects and one
// "entity <entnum> <spawnflags> <class>" line per saved entity, in file order.
std::string DescribeSaveSlot(const SaveSlot &slot);

bool ParseArchiveHeader(const uint8_t *data, size_t size, ArchiveHeader &out, std::string *error);

// Walks a .sav file and checks every object frame, index and entity number.
bool ParseLevelSave(const uint8_t *data, size_t size, LevelSave &out, std::string *error);

bool ParsePersistentSave(const uint8_t *data, size_t size, PersistentSave &out, std::string *error);

bool ParseServerSaveInfo(const uint8_t *data, size_t size, ServerSaveInfo &out, std::string *error);

} // namespace fakk
