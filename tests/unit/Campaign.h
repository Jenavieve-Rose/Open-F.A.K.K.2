// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the single-player campaign as suite T8 walks it (phase 8).
//
// The order is read from the game data, not guessed from map names: each
// level ends either in a trigger_changelevel brush the player walks into, or
// in a script thread (the level's last cinematic, or its skip thread) that
// runs "map <next>". With the community 1.4 pak4 installed, blood's exit goes
// through pak4's three maps (maf207, maf208, maf211) before cemetery: pak4
// ships its own maps/blood.scr. The hub, cemetery, is visited five times.

#pragma once

#include "fakk/bsp.h"
#include "fakk/gamedata.h"

#include <cstdio>
#include <map>
#include <regex>
#include <string>
#include <vector>

namespace campaign {

enum class Exit {
    Trigger, // the trigger_changelevel whose "map" is `exit` (its name before any $spawn)
    Thread,  // the script thread `exit` ("file::label")
    None,    // no exit: the end credits return to the menu; zoo is reached only from pak4
};

struct Step {
    const char *map;
    const char *spawn;  // spawn spot the previous level's exit names, or ""
    Exit        kind;
    const char *exit;
    const char *next;   // the map the exit loads
    int         frames; // frames the exit takes (a thread runs its cinematic)
};

// Campaign order on Normal, as the levels' own exits chain them.
inline const std::vector<Step> &Steps()
{
    static const std::vector<Step> steps = {
        {"intro", "", Exit::Thread, "maps/intro.scr::Main_Skipthread", "fakkhouse", 300},
        {"fakkhouse", "", Exit::Thread, "maps/fakkhouse_cinemas.scr::Trainer_Skipthread", "training", 300},
        {"training", "spawn_fakkhouse", Exit::Trigger, "fakkhouse", "fakkhouse", 100},
        {"fakkhouse", "spawn_training", Exit::Trigger, "homes1", "homes1", 100},
        {"homes1", "spawn_fakkhouse", Exit::Trigger, "landersroost", "landersroost", 100},
        {"landersroost", "spawn_homes1", Exit::Trigger, "homes1", "homes1", 100},
        {"homes1", "spawn_landersroost", Exit::Trigger, "creeperpens", "creeperpens", 100},
        {"creeperpens", "spawn_homes1", Exit::Thread, "maps/creeperpens_cinemas.scr::Skip_Post_Vmama_Cinema", "homes2good", 300},
        {"homes2good", "spawn_creeperpens", Exit::Trigger, "towncenter_good", "towncenter_good", 100},
        {"towncenter_good", "", Exit::Thread, "maps/towncenter_good_cinemas.scr::Pod_Skipthread", "under", 300},
        {"under", "", Exit::Trigger, "over", "over", 100},
        {"over", "", Exit::Trigger, "shield", "shield", 100},
        {"shield", "", Exit::Thread, "maps/shield_cinemas.scr::Shield_Skipthread", "homes2evil", 300},
        {"homes2evil", "", Exit::Trigger, "otto", "otto", 100},
        {"otto", "spawn_homes2evil", Exit::Trigger, "towncenter_evil", "towncenter_evil", 100},
        {"towncenter_evil", "spawn_otto", Exit::Thread, "maps/towncenter_evil_cinemas.scr::Harvester_Exit_Skipthread", "cliff1", 300},
        {"cliff1", "", Exit::Trigger, "cliff2", "cliff2", 100},
        {"cliff2", "spawn_cliff1", Exit::Thread, "maps/cliff2_cinemas.scr::Obadiah_Skipthread", "swamp1", 300},
        {"swamp1", "spawn_cliff2", Exit::Trigger, "swamp2", "swamp2", 100},
        {"swamp2", "spawn_swamp1", Exit::Trigger, "swamp3", "swamp3", 100},
        {"swamp3", "spawn_swamp2", Exit::Thread, "maps/swamp3_cinemas.scr::Spad_Defeated_Skipthread", "gruff", 300},
        {"gruff", "", Exit::Thread, "maps/gruff_cinemas.scr::Cliff_Dive_Skipthread", "gruff_cinema", 300},
        {"gruff_cinema", "", Exit::Thread, "maps/gruff_cinema.scr::Start_Cinematic_Skipthread", "cemetery", 300},
        {"cemetery", "spawn_gruff", Exit::Thread, "maps/cemetery.scr::fog_changelevel_thread", "fog", 300},
        {"fog", "", Exit::Trigger, "cemetery", "cemetery", 100},
        {"cemetery", "spawn_fog", Exit::Thread, "maps/cemetery.scr::water_changelevel_thread", "water", 300},
        {"water", "", Exit::Trigger, "cemetery", "cemetery", 100},
        {"cemetery", "spawn_water", Exit::Thread, "maps/cemetery.scr::blood_changelevel_thread", "blood", 300},
        // pak4's maps/blood.scr: on into the community levels
        {"blood", "", Exit::Thread, "maps/blood.scr::CHANGELEVEL_THREAD", "maf207", 300},
        {"maf207", "", Exit::Thread, "maps/maf207.scr::EXIT_CAMERA_ON_THREAD", "maf208", 600},
        {"maf208", "", Exit::Thread, "maps/maf208.scr::EndLevelFadeThread", "maf211", 600},
        {"maf211", "", Exit::Thread, "maps/maf211.scr::EXIT_CAMERA_ON_THREAD", "cemetery", 600},
        {"cemetery", "spawn_blood", Exit::Trigger, "oracleway", "oracleway", 100},
        {"oracleway", "", Exit::Trigger, "oracle", "oracle", 100},
        // the end-game cinematic runs about 190 seconds before "map end"
        {"oracle", "spawn_oracleway", Exit::Thread, "maps/oracle_cinemas.scr::EndGame_Cinema", "end", 4000},
        {"end", "", Exit::None, "", "", 600},
        // the other two of pak0's 30 maps: homes1 with full visibility (a
        // development build of homes1, same exits) and zoo, a test room
        {"homes1_fullvis", "", Exit::Trigger, "creeperpens", "creeperpens", 100},
        {"zoo", "", Exit::None, "", "", 100},
    };
    return steps;
}

using Entity = std::map<std::string, std::string>;

// The entity lump of maps/<map>.bsp, as key-value maps in file order.
inline std::vector<Entity> MapEntities(const fakk::GameData &data, const std::string &map, std::string *error)
{
    std::vector<Entity>   out;
    const fakk::PakFile  *pak   = nullptr;
    const fakk::PakEntry *entry = data.find("maps/" + map + ".bsp", &pak);
    if (!entry) {
        *error = "no maps/" + map + ".bsp";
        return out;
    }
    std::vector<uint8_t> bytes;
    fakk::BspMap         bsp;
    if (!pak->read(*entry, bytes, error) || !fakk::LoadBsp(bytes.data(), bytes.size(), bsp, error)) {
        return out;
    }
    static const std::regex block(R"(\{([^{}]*)\})"), pair(R"rx("([^"]*)"\s+"([^"]*)")rx");
    for (auto b = std::sregex_iterator(bsp.entities.begin(), bsp.entities.end(), block); b != std::sregex_iterator(); ++b) {
        const std::string body = (*b)[1];
        Entity            e;
        for (auto p = std::sregex_iterator(body.begin(), body.end(), pair); p != std::sregex_iterator(); ++p) {
            e[(*p)[1]] = (*p)[2];
        }
        out.push_back(e);
    }
    return out;
}

// Up to `count` path nodes spread through the level (the AI's walkable
// points, so the player stands on a floor): the checkpoints a smoke run visits.
inline std::vector<std::string> Checkpoints(const std::vector<Entity> &entities, int count)
{
    std::vector<std::string> nodes, out;
    for (const Entity &e : entities) {
        auto c = e.find("classname"), o = e.find("origin");
        if (c != e.end() && c->second == "info_pathnode" && o != e.end()) {
            nodes.push_back(o->second);
        }
    }
    for (int k = 1; k <= count && !nodes.empty(); k++) {
        float x = 0, y = 0, z = 0;
        std::sscanf(nodes[nodes.size() * size_t(k) / size_t(count + 1)].c_str(), "%f %f %f", &x, &y, &z);
        char origin[96];
        std::snprintf(origin, sizeof(origin), "%g %g %g", x, y, z + 1);
        out.push_back(origin);
    }
    return out;
}

// The origin of the trigger_changelevel to `target`, or "".
inline std::string TriggerOrigin(const std::vector<Entity> &entities, const std::string &target)
{
    for (const Entity &e : entities) {
        auto c = e.find("classname"), m = e.find("map"), o = e.find("origin");
        if (c != e.end() && c->second == "trigger_changelevel" && m != e.end() && o != e.end()
            && m->second.substr(0, m->second.find('$')) == target) {
            return o->second;
        }
    }
    return std::string();
}

// The console line that loads a step's level at its spawn spot.
inline std::string MapCommand(const Step &step)
{
    return std::string("map ") + step.map + (step.spawn[0] ? std::string("$") + step.spawn : std::string());
}

// Console lines that fire a step's exit (after which `frames` run).
inline std::string ExitCommands(const Step &step, const std::vector<Entity> &entities)
{
    switch (step.kind) {
    case Exit::Trigger:
        return "script $player origin \"" + TriggerOrigin(entities, step.exit) + "\"\n";
    case Exit::Thread:
        return std::string("script thread ") + step.exit + "\n";
    case Exit::None:
        break;
    }
    return std::string();
}

} // namespace campaign
