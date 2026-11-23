// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - T3.8 (mock boot) and T3.7 (path files): G_InitGame, then
// G_SpawnEntities on each retail map's entity text, then frames, against the
// mock engine. Collision, TIKI and sound imports are recording stubs, so this
// checks the game code's own spawning, scripts and event flow, not physics.
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "fakk/bsp.h"

#include "GameFixture.h"

#include "g_local.h"
#include "level.h"
#include "navigate.h"

namespace {

std::string MapName( const std::string &path ) // maps/foo.bsp -> foo
{
    return path.substr( 5, path.size() - 9 );
}

// Spawns one map and runs `frames` server frames. Returns the error text, or
// "" on success.
std::string BootMap( const std::string &path, int frames, const std::string &mapName )
{
    game_export_t *game = gametest::Game();
    std::string    bytes;
    if ( !gametest::ReadGameFile( path, &bytes ) ) {
        return "cannot read " + path;
    }
    // The engine keeps the map loaded while the level runs; the game holds
    // pointers into it (the entity string, for Level::Restart).
    static fakk::BspMap map;
    map = fakk::BspMap();
    std::string  error;
    if ( !fakk::LoadBsp( reinterpret_cast<const uint8_t *>( bytes.data() ), bytes.size(), map, &error ) ) {
        return "bsp: " + error;
    }
    mock::NewMap();
    try {
        game->Cleanup(); // the server cleans the last level up before spawning
        game->SpawnEntities( mapName.c_str(), map.entities.c_str(), 0 );
        for ( int i = 1; i <= frames; i++ ) {
            game->RunFrame( i * 50, 50 );
        }
    } catch ( const mock::GameError &e ) {
        return e.message;
    } catch ( const char *e ) {
        return e;
    }
    return "";
}

bool LogHas( size_t from, const char *text )
{
    const auto &log = mock::Log();
    for ( size_t i = from; i < log.size(); i++ ) {
        if ( log[ i ].find( text ) != std::string::npos ) {
            return true;
        }
    }
    return false;
}

// T3.7: after a map with a .pth file has run its first frames, the file was
// read (same version, same node count and checksum as the map's nodes), and
// every connection names a node that exists.
void CheckPathFile( const std::string &mapPath, size_t logFrom )
{
    XCTAssertTrue( LogHas( logFrom, "Loading nodes..." ), "%s: path file not read", mapPath.c_str() );
    XCTAssertFalse( LogHas( logFrom, "rebuilding" ), "%s: path file rejected", mapPath.c_str() );
    XCTAssertFalse( LogHas( logFrom, "Expecting version" ), "%s: path file version", mapPath.c_str() );
    const int count = PathManager.NumNodes();
    XCTAssertGreaterThan( count, 0, "%s", mapPath.c_str() );
    int links = 0;
    for ( int i = 0; i <= ai_maxnode; i++ ) {
        PathNode *node = AI_GetNode( i );
        if ( !node ) {
            continue;
        }
        XCTAssertTrue( node->numChildren >= 0 && node->numChildren <= NUM_PATHSPERNODE );
        for ( int j = 0; j < node->numChildren; j++ ) {
            const int target = node->Child[ j ].node;
            XCTAssertTrue( target >= 0 && target <= ai_maxnode && AI_GetNode( target ) != nullptr,
                           "%s: node %d links to %d", mapPath.c_str(), i, target );
            ++links;
        }
    }
    XCTAssertGreaterThan( links, 0, "%s", mapPath.c_str() );
}

} // namespace

FAKK_TEST( GameMockBoot, testEveryRetailMapSpawns )
{
    gametest::Game();
    if ( !gametest::HaveRetailData() ) {
        XCTSkip( "Retail game data not found. Set FAKK2_DATA_DIR to the \"fakk\" folder." );
    }
    const std::vector<std::string> maps = gametest::RetailFiles( "bsp" );
    XCTAssertGreaterThan( maps.size(), size_t( 40 ) );
    XCTAssertEqual( maps.size(), size_t( 49 ) );
    std::set<std::string> paths;
    for ( const std::string &p : gametest::RetailFiles( "pth" ) ) {
        paths.insert( p );
    }
    XCTAssertEqual( paths.size(), size_t( 38 ) );

    const char *only    = std::getenv( "FAKK2_BOOT_MAP" );
    int         checked = 0;
    for ( const std::string &path : maps ) {
        if ( only && MapName( path ) != only ) {
            continue;
        }
        const size_t      logFrom = mock::Log().size();
        const std::string error   = BootMap( path, 20, MapName( path ) );
        XCTAssertEqual( error, std::string(), "%s", path.c_str() );
        if ( error.empty() && paths.count( "maps/" + MapName( path ) + ".pth" ) ) {
            CheckPathFile( path, logFrom );
            ++checked;
        }
    }
    if ( !only ) {
        XCTAssertEqual( checked, 38 ); // T3.7: every .pth loaded with its map
    }
}

FAKK_TEST( GameMockBoot, testEveryExampleMapSpawns )
{
    gametest::Game();
    FAKK_REQUIRE_EXAMPLE_MAPS( exampleDir );
    if ( !gametest::HaveRetailData() ) {
        XCTSkip( "Retail game data not found. Set FAKK2_DATA_DIR to the \"fakk\" folder." );
    }
    // exampleDir is <root>/maps/example; the game asks for maps/example/<name>.
    const std::string root = fakktest::ParentDirectory( fakktest::ParentDirectory( exampleDir ) );
    mock::AddLooseRoot( root );
    int count = 0;
    for ( const std::string &file : fakktest::ListDirectory( exampleDir ) ) {
        if ( !fakktest::HasExtension( file, "bsp" ) ) {
            continue;
        }
        const std::string name  = "example/" + file.substr( 0, file.size() - 4 );
        std::string       lower = "maps/" + name + ".bsp";
        std::transform( lower.begin(), lower.end(), lower.begin(), []( unsigned char c ) { return char( std::tolower( c ) ); } );
        const std::string error = BootMap( lower, 20, name );
        XCTAssertEqual( error, std::string(), "%s", name.c_str() );
        ++count;
    }
    XCTAssertEqual( count, 32 );
}
