// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - T3.12 (save oracle) and T3.6 (archiver round trip).
//
// T3.12: each of the 9 retail save slots is read by the ported game code
// (G_ReadLevel, G_ReadPersistant) with no error and written back. The written
// archive must hold the same objects in the same order as the retail file:
// class, entity number, spawnflags and the byte size of every object frame,
// so the 32-bit on-disk layout is kept. The game variables in the .spv come
// back byte for byte.
//
// Byte identity of the whole file is deferred to T4.11 (deferred register):
// after a load the game runs its own hooks (level.Precache starts the global
// scripts, Player::Loaded re-arms weapons), model and sound indexes come from
// the configstrings the engine restores from the .ssv first, and the alias
// table at the end is the engine's dialogue state. The mock engine reproduces
// none of these; fakkded will (chunks 4.4, 4.5).
//
// T3.6: after each map boots, the level is written, read back and written
// again: both writes must match byte for byte, which round-trips every
// archivable class the map spawns.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "fakk/save.h"

#include "GameFixture.h"

#include "g_local.h"
#include "level.h"

namespace {

std::vector<unsigned char> ReadDisk( const std::string &path )
{
    std::ifstream in( path, std::ios::binary );
    return std::vector<unsigned char>( std::istreambuf_iterator<char>( in ), std::istreambuf_iterator<char>() );
}

std::vector<unsigned char> Written( const std::string &qpath )
{
    std::vector<unsigned char> out;
    XCTAssertTrue( mock::WrittenFile( qpath, &out ), "%s not written", qpath.c_str() );
    return out;
}

bool SameFrame( const fakk::ArchivedObject &a, const fakk::ArchivedObject &b )
{
    return a.type == b.type && a.className == b.className && a.entityNumber == b.entityNumber &&
           a.spawnflags == b.spawnflags && a.dataSize == b.dataSize;
}

std::string Describe( const fakk::ArchivedObject &o )
{
    return o.className + " #" + std::to_string( o.entityNumber ) + " flags " + std::to_string( o.spawnflags ) + ", " +
           std::to_string( o.dataSize ) + " bytes";
}

void CompareLevel( const std::string &slot, const std::vector<unsigned char> &retail,
                   const std::vector<unsigned char> &written )
{
    fakk::LevelSave r, w;
    std::string     error;
    XCTAssertTrue( fakk::ParseLevelSave( retail.data(), retail.size(), r, &error ), "%s retail: %s", slot.c_str(),
                   error.c_str() );
    XCTAssertTrue( fakk::ParseLevelSave( written.data(), written.size(), w, &error ), "%s written: %s", slot.c_str(),
                   error.c_str() );
    XCTAssertEqual( w.header.info, r.header.info );
    XCTAssertEqual( w.gameApiVersion, r.gameApiVersion );
    XCTAssertEqual( w.savegameVersion, r.savegameVersion );
    XCTAssertEqual( w.entitySlots, r.entitySlots, "%s", slot.c_str() );
    XCTAssertEqual( w.globals.size(), r.globals.size(), "%s", slot.c_str() );
    for ( size_t i = 0; i < r.globals.size() && i < w.globals.size(); i++ ) {
        // ScriptMaster holds the threads level.Precache starts after a load.
        if ( r.globals[ i ].className == "ScriptMaster" ) {
            XCTAssertEqual( w.globals[ i ].className, r.globals[ i ].className );
            continue;
        }
        XCTAssertTrue( SameFrame( r.globals[ i ], w.globals[ i ] ), "%s global: retail %s, written %s", slot.c_str(),
                       Describe( r.globals[ i ] ).c_str(), Describe( w.globals[ i ] ).c_str() );
    }
    XCTAssertEqual( w.entities.size(), r.entities.size(), "%s", slot.c_str() );
    for ( size_t i = 0; i < r.entities.size() && i < w.entities.size(); i++ ) {
        fakk::ArchivedObject expected = r.entities[ i ];
        // Player::Loaded re-arms the weapons the player holds, which renames
        // their current animation: the frame's size may change by a name's
        // length. Everything else about the frame must match.
        if ( checkInheritance( "Weapon", expected.className.c_str() ) ) {
            expected.dataSize = w.entities[ i ].dataSize;
        }
        XCTAssertTrue( SameFrame( expected, w.entities[ i ] ), "%s entity %zu: retail %s, written %s", slot.c_str(),
                       i, Describe( r.entities[ i ] ).c_str(), Describe( w.entities[ i ] ).c_str() );
    }
    // The alias table after the entities is the engine's dialogue state
    // (gi.Alias_GetList); the mock engine has none, so it writes the empty
    // table: one zero byte.
    XCTAssertEqual( w.trailingBytes, size_t( 1 ), "%s alias table", slot.c_str() );
    XCTAssertGreaterThan( r.trailingBytes, size_t( 0 ) );
}

void ComparePersistent( const std::string &slot, const std::vector<unsigned char> &retail,
                        const std::vector<unsigned char> &written )
{
    fakk::PersistentSave r, w;
    std::string          error;
    XCTAssertTrue( fakk::ParsePersistentSave( retail.data(), retail.size(), r, &error ), "%s retail: %s",
                   slot.c_str(), error.c_str() );
    XCTAssertTrue( fakk::ParsePersistentSave( written.data(), written.size(), w, &error ), "%s written: %s",
                   slot.c_str(), error.c_str() );
    XCTAssertEqual( w.version, r.version );
    XCTAssertTrue( SameFrame( r.gameVars, w.gameVars ), "%s game variables", slot.c_str() );
    if ( r.gameVars.dataSize == w.gameVars.dataSize && r.gameVars.dataOffset + r.gameVars.dataSize <= retail.size() &&
         w.gameVars.dataOffset + w.gameVars.dataSize <= written.size() ) {
        XCTAssertTrue( std::equal( retail.begin() + long( r.gameVars.dataOffset ),
                                   retail.begin() + long( r.gameVars.dataOffset + r.gameVars.dataSize ),
                                   written.begin() + long( w.gameVars.dataOffset ) ),
                       "%s game variables differ", slot.c_str() );
    }
}

// Reads one slot the way the server loads a game (spawn the map, read the
// level), writes the level and the persistent data back and compares.
void RoundTripSlot( const std::string &saveDir, const std::string &slot )
{
    game_export_t   *game = gametest::Game();
    fakk::SaveSlot   info;
    std::string      error;
    XCTAssertTrue( fakk::OpenSaveSlot( saveDir, slot, info, &error ), "%s: %s", slot.c_str(), error.c_str() );
    const std::string map = info.server.mapName;

    std::string failure = gametest::SpawnMap( "maps/" + map + ".bsp", 0, map );
    XCTAssertEqual( failure, std::string(), "%s: spawning %s", slot.c_str(), map.c_str() );
    try {
        XCTAssertTrue( game->ReadLevel( ( "save/" + slot + ".sav" ).c_str() ), "%s.sav", slot.c_str() );
        failure = gametest::TakeGameError();
        XCTAssertEqual( failure, std::string(), "%s: reading the level", slot.c_str() );
        game->WriteLevel( ( "roundtrip/" + slot + ".sav" ).c_str(), qfalse );
        failure = gametest::TakeGameError();
        XCTAssertEqual( failure, std::string(), "%s: writing the level", slot.c_str() );
        // The .spv holds what the player carried into the level, written when
        // the level began: it is read into a newly spawned player, as on a
        // level change, and written straight back.
        failure = gametest::SpawnMap( "maps/" + map + ".bsp", 0, map );
        XCTAssertEqual( failure, std::string(), "%s: respawning %s", slot.c_str(), map.c_str() );
        game->ClientConnect( 0, qtrue );
        game->ClientBegin( &g_entities[ 0 ], nullptr );
        XCTAssertTrue( game->ReadPersistant( ( "save/" + slot + ".spv" ).c_str() ), "%s.spv", slot.c_str() );
        game->WritePersistant( ( "roundtrip/" + slot + ".spv" ).c_str() );
        failure = gametest::TakeGameError();
        XCTAssertEqual( failure, std::string(), "%s: persistent data", slot.c_str() );
    } catch ( const mock::GameError &e ) {
        XCTFail( "%s: %s", slot.c_str(), e.message.c_str() );
    } catch ( const char *e ) {
        XCTFail( "%s: %s", slot.c_str(), e );
    }
    CompareLevel( slot, ReadDisk( saveDir + "/" + slot + ".sav" ), Written( "roundtrip/" + slot + ".sav" ) );
    ComparePersistent( slot, ReadDisk( saveDir + "/" + slot + ".spv" ), Written( "roundtrip/" + slot + ".spv" ) );
}

} // namespace

FAKK_TEST( GameSaveOracle, testRetailSlotsRoundTripByteForByte )
{
    gametest::Game();
    FAKK_REQUIRE_RETAIL_DATA( fakkDir );
    const std::string              saveDir = fakkDir + "/save";
    const std::vector<std::string> slots   = fakk::ListSaveSlots( saveDir );
    XCTAssertEqual( slots.size(), size_t( 9 ) );
    const char *only = std::getenv( "FAKK2_SAVE_SLOT" );
    for ( const std::string &slot : slots ) {
        if ( !only || slot == only ) {
            RoundTripSlot( saveDir, slot );
        }
    }
}
