// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - retail save games (.sav, .spv, .ssv).

#include "fakk/save.h"

#include "fakk/bytes.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <set>

namespace fakk {

const char *const kLevelGlobalClasses[9] = {
    "Game",          "ScriptVariableList", "Level",       "ScriptLibrarian", "GravPathManager",
    "CameraManager", "PathSearch",         "ScriptMaster", "LightStyleClass",
};

namespace {

constexpr uint32_t kMaxStringLength = 4096;

bool Fail(std::string *error, const std::string &message)
{
    if (error) {
        *error = message;
    }
    return false;
}

bool ReadString(ByteReader &in, std::string &out)
{
    const uint32_t length = in.u32();
    if (!in.ok() || length > kMaxStringLength || length > in.remaining()) {
        return false;
    }
    out.resize(length);
    return length == 0 || in.bytes(&out[0], length);
}

std::string FixedString(const uint8_t *data, size_t length)
{
    size_t n = 0;
    while (n < length && data[n] != 0) {
        ++n;
    }
    return std::string(reinterpret_cast<const char *>(data), n);
}

// Reads one object frame at the cursor and moves past its data.
bool ReadObject(ByteReader &in, ArchivedObject &out, std::string *error)
{
    out             = ArchivedObject();
    out.frameOffset = in.offset();
    out.type        = in.u32();
    out.dataSize    = in.u32();
    if (!in.ok()) {
        return Fail(error, "object frame truncated at " + std::to_string(out.frameOffset));
    }
    if (out.type != kArchiveTypeObject && out.type != kArchiveTypeEntity) {
        return Fail(error, "expected an object at " + std::to_string(out.frameOffset) + ", found type "
                               + std::to_string(out.type));
    }
    if (!ReadString(in, out.className) || out.className.empty()) {
        return Fail(error, "bad class name at " + std::to_string(out.frameOffset));
    }
    if (out.isEntity()) {
        out.entityNumber = in.i32();
        out.spawnflags   = in.i32();
    }
    out.index      = in.i32();
    out.dataOffset = in.offset();
    if (!in.ok() || !in.skip(out.dataSize)) {
        return Fail(error, out.className + " at " + std::to_string(out.frameOffset) + " runs past the end of the file");
    }
    return true;
}

// The pending-event block before the first object is untyped. Its end is the
// "Game" object frame, which this finds by its exact framing.
bool FindGameFrame(const uint8_t *data, size_t size, size_t from, size_t &at)
{
    static const uint8_t kName[] = {4, 0, 0, 0, 'G', 'a', 'm', 'e'};
    for (size_t pos = from; pos + 8 + sizeof(kName) <= size; ++pos) {
        if (data[pos] != kArchiveTypeObject || data[pos + 1] || data[pos + 2] || data[pos + 3]) {
            continue;
        }
        bool match = true;
        for (size_t i = 0; i < sizeof(kName) && match; ++i) {
            match = data[pos + 8 + i] == kName[i];
        }
        if (match) {
            at = pos;
            return true;
        }
    }
    return false;
}

bool CheckIndex(const ArchivedObject &obj, const ArchiveHeader &header, std::set<int32_t> &seen, std::string *error)
{
    if (obj.index < 1 || obj.index > header.classPointers) {
        return Fail(error, obj.className + " has index " + std::to_string(obj.index) + " outside 1.."
                               + std::to_string(header.classPointers));
    }
    if (!seen.insert(obj.index).second) {
        return Fail(error, "object index " + std::to_string(obj.index) + " is used twice");
    }
    return true;
}

bool ReadWholeFile(const std::string &path, std::vector<uint8_t> &out, std::string *error)
{
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) {
        return Fail(error, path + ": cannot open");
    }
    out.clear();
    uint8_t buffer[65536];
    for (;;) {
        const size_t n = std::fread(buffer, 1, sizeof buffer, f);
        out.insert(out.end(), buffer, buffer + n);
        if (n < sizeof buffer) {
            break; // end of file or an error, told apart below
        }
    }
    const bool ok = !std::ferror(f);
    std::fclose(f);
    return ok || Fail(error, path + ": read error");
}

} // namespace

std::vector<std::string> ListSaveSlots(const std::string &saveDirectory)
{
    std::vector<std::string> slots;
    std::error_code                     ec;
    std::filesystem::directory_iterator dir(std::filesystem::u8path(saveDirectory), ec);
    for (; !ec && dir != std::filesystem::directory_iterator(); dir.increment(ec)) {
        const std::string name = dir->path().filename().u8string();
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".sav") == 0) {
            slots.push_back(name.substr(0, name.size() - 4));
        }
    }
    std::sort(slots.begin(), slots.end());
    return slots;
}

bool OpenSaveSlot(const std::string &saveDirectory, const std::string &base, SaveSlot &out, std::string *error)
{
    out      = SaveSlot();
    out.base = base;
    const std::string stem = saveDirectory + "/" + base;
    std::vector<uint8_t> bytes;
    std::string          why;

    if (!ReadWholeFile(stem + ".sav", bytes, error)) {
        return false;
    }
    out.savBytes = bytes.size();
    if (!ParseLevelSave(bytes.data(), bytes.size(), out.level, &why)) {
        return Fail(error, base + ".sav: " + why);
    }
    if (!ReadWholeFile(stem + ".spv", bytes, error)) {
        return false;
    }
    out.spvBytes = bytes.size();
    if (!ParsePersistentSave(bytes.data(), bytes.size(), out.persistent, &why)) {
        return Fail(error, base + ".spv: " + why);
    }
    if (!ReadWholeFile(stem + ".ssv", bytes, error)) {
        return false;
    }
    out.ssvBytes = bytes.size();
    if (!ParseServerSaveInfo(bytes.data(), bytes.size(), out.server, &why)) {
        return Fail(error, base + ".ssv: " + why);
    }
    return true;
}

std::string DescribeSaveSlot(const SaveSlot &slot)
{
    std::string text;
    char        line[512];
    auto add = [&](const char *format, auto... args) {
        std::snprintf(line, sizeof line, format, args...);
        text += line;
    };
    const LevelSave &level = slot.level;
    add("[slot %s]\n", slot.base.c_str());
    add("bytes %zu %zu %zu\n", slot.savBytes, slot.spvBytes, slot.ssvBytes);
    add("server \"%s\" map %s slot %s tail %u %zu\n", slot.server.comment.c_str(), slot.server.mapName.c_str(),
        slot.server.saveName.c_str(), slot.server.tailCount, slot.server.tailBytes);
    add("archive objects %d api %d savegame %d\n", level.header.classPointers, level.gameApiVersion,
        level.savegameVersion);
    add("events %d bytes %zu\n", level.pendingEvents, level.eventBytes);
    for (const ArchivedObject &obj : level.globals) {
        add("global %s index %d size %u\n", obj.className.c_str(), obj.index, obj.dataSize);
    }
    add("world plus %zu entities, %d entity slots\n", level.entities.size() - 1, level.entitySlots);
    for (const ArchivedObject &obj : level.entities) {
        add("entity %d %d %s size %u\n", obj.entityNumber, obj.spawnflags, obj.className.c_str(), obj.dataSize);
    }
    add("aliases bytes %zu\n", level.trailingBytes);
    add("persistent objects %d gamevars size %u player bytes %zu\n", slot.persistent.header.classPointers,
        slot.persistent.gameVars.dataSize, slot.persistent.trailingBytes);
    return text;
}

bool ParseArchiveHeader(const uint8_t *data, size_t size, ArchiveHeader &out, std::string *error)
{
    ByteReader in(data, size);
    out = ArchiveHeader();
    if (in.u32() != kArchiveIdent || !in.ok()) {
        return Fail(error, "not a FAKK archive");
    }
    out.version = in.u32();
    if (out.version != kArchiveVersion) {
        return Fail(error, "archive version " + std::to_string(out.version) + ", expected 4");
    }
    if (!ReadString(in, out.info)) {
        return Fail(error, "archive info string truncated");
    }
    out.classPointers = in.i32();
    if (!in.ok() || out.classPointers < 0) {
        return Fail(error, "bad class-pointer count");
    }
    out.bodyOffset = in.offset();
    return true;
}

bool ParseLevelSave(const uint8_t *data, size_t size, LevelSave &out, std::string *error)
{
    out = LevelSave();
    if (!ParseArchiveHeader(data, size, out.header, error)) {
        return false;
    }
    ByteReader in(data, size);
    in.seek(out.header.bodyOffset);
    out.gameApiVersion  = in.i32();
    out.savegameVersion = in.i32();
    out.pendingEvents   = in.i32();
    if (!in.ok()) {
        return Fail(error, "level header truncated");
    }
    if (out.savegameVersion != kSavegameVersion) {
        return Fail(error, "savegame version " + std::to_string(out.savegameVersion) + ", expected "
                               + std::to_string(kSavegameVersion));
    }
    if (out.pendingEvents < 0) {
        return Fail(error, "negative pending-event count");
    }

    size_t gameAt = 0;
    if (!FindGameFrame(data, size, in.offset(), gameAt)) {
        return Fail(error, "no Game object after the event block");
    }
    out.eventBytes = gameAt - in.offset();
    if (out.pendingEvents == 0 && out.eventBytes != 0) {
        return Fail(error, "event bytes present with no pending events");
    }
    in.seek(gameAt);

    std::set<int32_t> seen;
    for (const char *expected : kLevelGlobalClasses) {
        ArchivedObject obj;
        if (!ReadObject(in, obj, error)) {
            return false;
        }
        if (obj.className != expected || obj.isEntity()) {
            return Fail(error, "expected " + std::string(expected) + ", found " + obj.className);
        }
        if (!CheckIndex(obj, out.header, seen, error)) {
            return false;
        }
        out.globals.push_back(obj);
    }

    out.entitySlots          = in.i32();
    const int32_t savedCount = in.i32();
    if (!in.ok() || out.entitySlots <= 0 || savedCount < 0 || savedCount > out.entitySlots) {
        return Fail(error, "bad entity counts");
    }

    std::set<int32_t> entnums;
    for (int32_t i = 0; i <= savedCount; ++i) { // the world, then each saved entity
        ArchivedObject obj;
        if (!ReadObject(in, obj, error)) {
            return false;
        }
        if (!obj.isEntity()) {
            return Fail(error, obj.className + " saved where an entity was expected");
        }
        if (!CheckIndex(obj, out.header, seen, error)) {
            return false;
        }
        if (obj.entityNumber < 0 || !entnums.insert(obj.entityNumber).second) {
            return Fail(error, "bad or repeated entity number " + std::to_string(obj.entityNumber));
        }
        out.entities.push_back(obj);
    }
    if (out.entities.front().className != "World") {
        return Fail(error, "first entity is " + out.entities.front().className + ", not World");
    }
    out.trailingBytes = in.remaining();
    return true;
}

bool ParsePersistentSave(const uint8_t *data, size_t size, PersistentSave &out, std::string *error)
{
    out = PersistentSave();
    if (!ParseArchiveHeader(data, size, out.header, error)) {
        return false;
    }
    ByteReader in(data, size);
    in.seek(out.header.bodyOffset);
    out.version = in.i32();
    if (!in.ok() || out.version != kPersistentVersion) {
        return Fail(error, "persistent version " + std::to_string(out.version) + ", expected "
                               + std::to_string(kPersistentVersion));
    }
    if (!ReadObject(in, out.gameVars, error)) {
        return false;
    }
    if (out.gameVars.className != "ScriptVariableList") {
        return Fail(error, "expected ScriptVariableList, found " + out.gameVars.className);
    }
    std::set<int32_t> seen;
    if (!CheckIndex(out.gameVars, out.header, seen, error)) {
        return false;
    }
    out.trailingBytes = in.remaining();
    return true;
}

bool ParseServerSaveInfo(const uint8_t *data, size_t size, ServerSaveInfo &out, std::string *error)
{
    // Layout seen in every retail .ssv: two unidentified u32s, three 64-byte
    // strings, then a u32 count and a tail whose layout is not identified.
    if (size < kServerSaveFixedSize) {
        return Fail(error, "server save is " + std::to_string(size) + " bytes, shorter than 204");
    }
    out.comment  = FixedString(data + 8, 64);
    out.mapName  = FixedString(data + 72, 64);
    out.saveName = FixedString(data + 136, 64);
    ByteReader tail(data, size);
    tail.seek(200);
    out.tailCount = tail.u32();
    out.tailBytes = size - kServerSaveFixedSize;
    if (out.mapName.empty() || out.saveName.empty()) {
        return Fail(error, "server save has no map or slot name");
    }
    return true;
}

} // namespace fakk
