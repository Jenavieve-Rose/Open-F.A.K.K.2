// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - T3.11: the phase 2 checks that waited for the game code.
//
// T2.12 (server half): every server-side TIKI command (init and frame
// commands) names an event fgame registers. The client half runs against
// cgame in fakkcgametests (tests/cgame).
// T2.13: every classname in every retail map resolves the way
// SpawnArgs::getClassDef resolves it: a class ID or class name the game
// registers, or one of the names it handles itself.
#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <vector>

#include "fakk/bsp.h"
#include "fakk/gamedata.h"
#include "fakk/tiki.h"

#include "GameFixture.h"

#include "g_local.h"
#include "g_spawn.h"

namespace {

std::string Lower( std::string s )
{
    std::transform( s.begin(), s.end(), s.begin(), []( unsigned char c ) { return char( std::tolower( c ) ); } );
    return s;
}

} // namespace

FAKK_TEST( GameDataCrossChecks, testEveryServerTikiCommandIsARegisteredEvent )
{
    gametest::Game();
    if ( !gametest::HaveRetailData() ) {
        XCTSkip( "Retail game data not found. Set FAKK2_DATA_DIR to the \"fakk\" folder." );
    }
    auto reader = []( const std::string &path, std::string &text ) { return gametest::ReadGameFile( path, &text ); };
    std::set<std::string> commands;
    int                   models = 0;
    for ( const std::string &tik : gametest::RetailFiles( "tik" ) ) {
        fakk::TikiModel model;
        if ( !fakk::ParseTiki( tik, reader, model, nullptr ) ) {
            continue;
        }
        ++models;
        for ( const fakk::TikiCommand &c : model.initServer ) {
            commands.insert( Lower( c.args[ 0 ] ) );
        }
        for ( const fakk::TikiAnim &a : model.anims ) {
            for ( const fakk::TikiCommand &c : a.server ) {
                commands.insert( Lower( c.args[ 0 ] ) );
            }
        }
    }
    XCTAssertGreaterThan( models, 800 );
    XCTAssertEqual( commands.size(), size_t( 239 ) ); // as gathered in phase 2
    for ( const std::string &command : commands ) {
        XCTAssertTrue( Event::Exists( command.c_str() ), "server TIKI command '%s' is not an fgame event",
                       command.c_str() );
    }
}

FAKK_TEST( GameDataCrossChecks, testEveryMapClassnameIsInTheSpawnTable )
{
    gametest::Game();
    if ( !gametest::HaveRetailData() ) {
        XCTSkip( "Retail game data not found. Set FAKK2_DATA_DIR to the \"fakk\" folder." );
    }
    // Each entity goes through SpawnArgs::getClassDef, as G_SpawnEntities
    // sends it: a registered class ID or name, or a model whose TIKI names
    // the class (or leaves it an Object). What must not happen is the
    // fallbacks for a broken entity: no model, or a model that is not a
    // valid TIKI.
    const char *broken[] = { "no model was set", "TIKI was not valid", "model was not a TIKI" };
    std::set<std::string> classnames, unresolved;
    int                   entities = 0;
    for ( const std::string &path : gametest::RetailFiles( "bsp" ) ) {
        std::string  bytes;
        fakk::BspMap map;
        if ( !gametest::ReadGameFile( path, &bytes ) ||
             !fakk::LoadBsp( reinterpret_cast<const uint8_t *>( bytes.data() ), bytes.size(), map, nullptr ) ) {
            XCTFail( "%s does not load", path.c_str() );
            continue;
        }
        mock::NewMap();
        const char *data = map.entities.c_str();
        while ( true ) {
            SpawnArgs args;
            data = args.Parse( data );
            if ( !data ) {
                break;
            }
            const char *classname = args.getArg( "classname" );
            if ( !classname ) {
                continue;
            }
            ++entities;
            classnames.insert( classname );
            const size_t logFrom = mock::Log().size();
            qboolean     wasStatic = qfalse;
            ClassDef    *cls       = args.getClassDef( &wasStatic );
            bool         ok        = cls != nullptr || wasStatic || !Port_stricmp( classname, "light" );
            for ( size_t i = logFrom; i < mock::Log().size(); i++ ) {
                for ( const char *b : broken ) {
                    ok = ok && mock::Log()[ i ].find( b ) == std::string::npos;
                }
            }
            if ( !ok ) {
                unresolved.insert( path + ": " + classname );
            }
        }
    }
    XCTAssertEqual( classnames.size(), size_t( 365 ) ); // as gathered in phase 2
    XCTAssertGreaterThan( entities, 10000 );
    // Retail's one broken entity: a second weapon_Flamethrower in
    // mp_cemetery with no model, parked at 99999 99999 99999. The game logs
    // it and spawns a plain Object.
    const std::set<std::string> known = { "maps/mp_cemetery.bsp: weapon_Flamethrower" };
    XCTAssertEqual( unresolved, known );
}
