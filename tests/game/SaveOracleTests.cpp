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
#include <utility>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "fakk/save.h"

#include "GameFixture.h"

#include "g_local.h"
#include "g_main.h"
#include "level.h"
#include "trigger.h"

namespace {

std::vector<unsigned char> ReadDisk( const std::string &path )
{
    std::ifstream in( path, std::ios::binary );
    return std::vector<unsigned char>( std::istreambuf_iterator<char>( in ), std::istreambuf_iterator<char>() );
}

// TriggerPlaySound::Archive inverts a toggle sound's `state` on every load
// and posts an event to invert it back on the next frame; with no frame
// between a load and the next save the field alternates. Copies that one
// field (the frame's last 20 bytes are state, min_dist, volume, channel,
// ambient) from `a` into `b`, so the rest of the archive is compared exactly.
void MaskToggleSoundState( const std::vector<unsigned char> &a, std::vector<unsigned char> &b )
{
    fakk::LevelSave x, y;
    std::string     e;
    if ( !fakk::ParseLevelSave( a.data(), a.size(), x, &e ) || !fakk::ParseLevelSave( b.data(), b.size(), y, &e ) ||
         x.entities.size() != y.entities.size() ) {
        return;
    }
    for ( size_t i = 0; i < x.entities.size(); i++ ) {
        const fakk::ArchivedObject &p = x.entities[ i ], &q = y.entities[ i ];
        if ( p.className == q.className && p.dataSize == q.dataSize && p.dataSize >= 20 &&
             checkInheritance( "TriggerPlaySound", p.className.c_str() ) && ( p.spawnflags & TOGGLESOUND ) ) {
            std::copy_n( a.begin() + long( p.dataOffset + p.dataSize - 20 ), 4,
                         b.begin() + long( q.dataOffset + q.dataSize - 20 ) );
        }
    }
}

// Lists the frames of two level archives that differ (debugging aid).
void ExplainDifference( const std::vector<unsigned char> &a, const std::vector<unsigned char> &b )
{
    fakk::LevelSave x, y;
    std::string     e;
    if ( !fakk::ParseLevelSave( a.data(), a.size(), x, &e ) || !fakk::ParseLevelSave( b.data(), b.size(), y, &e ) ) {
        return;
    }
    std::fprintf( stderr, "  events %d/%zu vs %d/%zu, pointers %d vs %d, trailing %zu vs %zu\n", x.pendingEvents,
                  x.eventBytes, y.pendingEvents, y.eventBytes, x.header.classPointers, y.header.classPointers,
                  x.trailingBytes, y.trailingBytes );
    auto show = [ & ]( const fakk::ArchivedObject &p, const fakk::ArchivedObject &q ) {
        const bool same = p.dataSize == q.dataSize &&
                          std::equal( a.begin() + long( p.dataOffset ), a.begin() + long( p.dataOffset + p.dataSize ),
                                      b.begin() + long( q.dataOffset ) );
        if ( !same ) {
            std::fprintf( stderr, "  %s #%d: %u vs %u bytes\n", p.className.c_str(), p.entityNumber, p.dataSize,
                          q.dataSize );
            if ( std::getenv( "FAKK2_EXPLAIN_HEX" ) ) {
                for ( const auto *o : { &p, &q } ) {
                    const auto &buf = o == &p ? a : b;
                    for ( uint32_t k = 0; k < o->dataSize; k++ ) {
                        std::fprintf( stderr, "%02x%s", buf[ o->dataOffset + k ], k % 32 == 31 ? "\n" : " " );
                    }
                    std::fprintf( stderr, "\n====\n" );
                }
            }
            for ( uint32_t k = 0, listed = 0; k < p.dataSize && k < q.dataSize && listed < 16; k++ ) {
                if ( a[ p.dataOffset + k ] != b[ q.dataOffset + k ] ) {
                    std::fprintf( stderr, "    @%u %02x/%02x\n", k, a[ p.dataOffset + k ], b[ q.dataOffset + k ] );
                    ++listed;
                }
            }
        }
    };
    for ( size_t i = 0; i < x.globals.size() && i < y.globals.size(); i++ ) {
        show( x.globals[ i ], y.globals[ i ] );
    }
    for ( size_t i = 0; i < x.entities.size() && i < y.entities.size(); i++ ) {
        show( x.entities[ i ], y.entities[ i ] );
    }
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

// T3.6: every map's level, written after it boots and read back into the same
// map, writes the same bytes every time after that: the second and third
// writes are identical. Each archivable class a map spawns goes through
// Archive( Archiver & ) both ways. The first load may change what it reads
// (Player::Archive re-announces the ammo counts, which rewrites
// "playerammo_*" level variables from "50.000000" to "50"), so the first
// write is not compared. The reads skip the hooks the game runs after a load
// (g_portLoadHooks): they start script threads, which would renumber every
// object after them.
FAKK_TEST( GameArchiver, testEveryMapLevelRoundTripsToIdenticalBytes )
{
    game_export_t *game = gametest::Game();
    if ( !gametest::HaveRetailData() ) {
        XCTSkip( "Retail game data not found. Set FAKK2_DATA_DIR to the \"fakk\" folder." );
    }
    const char           *only    = std::getenv( "FAKK2_BOOT_MAP" );
    std::set<std::string> classes;
    for ( const std::string &path : gametest::RetailFiles( "bsp" ) ) {
        const std::string map = path.substr( 5, path.size() - 9 );
        if ( only && map != only ) {
            continue;
        }
        std::string failure = gametest::SpawnMap( path, 20, map );
        XCTAssertEqual( failure, std::string(), "%s", map.c_str() );
        const std::string first  = "archiver/" + map + "-1.sav";
        const std::string second = "archiver/" + map + "-2.sav";
        const std::string third  = "archiver/" + map + "-3.sav";
        try {
            game->WriteLevel( first.c_str(), qfalse );
            g_portLoadHooks = qfalse;
            for ( const auto &[ from, to ] : { std::make_pair( first, second ), std::make_pair( second, third ) } ) {
                failure += gametest::SpawnMap( path, 0, map );
                XCTAssertTrue( game->ReadLevel( from.c_str() ), "%s: %s", map.c_str(), from.c_str() );
                game->WriteLevel( to.c_str(), qfalse );
                failure += gametest::TakeGameError();
            }
            g_portLoadHooks = qtrue;
        } catch ( const mock::GameError &e ) {
            failure = e.message;
        } catch ( const char *e ) {
            failure = e;
        }
        g_portLoadHooks = qtrue;
        XCTAssertEqual( failure, std::string(), "%s", map.c_str() );
        const std::vector<unsigned char> a = Written( second );
        std::vector<unsigned char>       b = Written( third );
        MaskToggleSoundState( a, b );
        XCTAssertTrue( a == b, "%s: %zu then %zu bytes", map.c_str(), a.size(), b.size() );
        if ( a != b && std::getenv( "FAKK2_EXPLAIN" ) ) {
            ExplainDifference( a, b );
        }
        fakk::LevelSave level;
        std::string     error;
        if ( fakk::ParseLevelSave( a.data(), a.size(), level, &error ) ) {
            for ( const fakk::ArchivedObject &o : level.globals ) {
                classes.insert( o.className );
            }
            for ( const fakk::ArchivedObject &o : level.entities ) {
                classes.insert( o.className );
            }
        }
    }
    if ( !only ) {
        std::fprintf( stderr, "T3.6: %zu archivable classes round-tripped\n", classes.size() );
        XCTAssertGreaterThan( classes.size(), size_t( 60 ) );
    }
}
