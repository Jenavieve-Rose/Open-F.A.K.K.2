// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - T3.4: every retail .scr tokenises with the game's Script
// class, and every command resolves to a registered event, by the rules
// ScriptThread::ProcessCommand uses (game/fgame/scriptmaster.cpp).
//
// The 146 .scr entries in the paks are 141 files (five are overridden by a
// later pak). Not thread scripts, so not run here: ui/*.scr (menus, read by
// the client), global/inventory.scr, tom.scr and aldie.scr (inventory
// definitions, read by the client) and global/emitters.scr (cgame).
//
// Commands no build of the game ever knew (dead AI scripts, typos in map
// scripts) are listed in tests/golden/script-unresolved.txt: Ritual's own
// source has no event of those names, so the retail game printed "Unknown
// command" if a thread reached them. The test fails when that list changes in
// either direction.
#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "GameFixture.h"

#include "g_local.h"
#include "script.h"
#include "scriptmaster.h"
#include "scriptvariable.h"

namespace {

bool IsThreadScript( const std::string &file )
{
    static const std::set<std::string> other = { "global/inventory.scr", "global/tom.scr", "global/aldie.scr",
                                                 "global/emitters.scr" };
    return file.compare( 0, 3, "ui/" ) != 0 && !other.count( file );
}

std::set<std::string> KnownUnresolved()
{
    std::set<std::string> out;
    std::ifstream         in( fakktest::ProjectPath( "tests/golden/script-unresolved.txt" ) );
    std::string           line;
    while ( std::getline( in, line ) ) {
        if ( !line.empty() && line[ 0 ] != '#' ) {
            out.insert( line );
        }
    }
    return out;
}

// The command a line names: the first token, or the second after a target
// ($name, *entnum) or a variable (game.x, local.y ...).
bool CommandResolves( const std::vector<std::string> &argv, std::string *command )
{
    const std::string &name = argv[ 0 ];
    // local.x needs a running thread to resolve; every thread has the group.
    const bool variable = Director.GetVarGroup( name.c_str() ) || name.compare( 0, 6, "local." ) == 0;
    if ( name[ 0 ] == '$' || name[ 0 ] == '*' || variable ) {
        if ( argv.size() < 2 ) {
            *command = name;
            return false;
        }
        *command = argv[ 1 ];
        if ( name[ 0 ] != '$' && name[ 0 ] != '*' &&
             ScriptVariable().isVariableCommand( command->c_str() ) ) {
            return true;
        }
        return Event::Exists( command->c_str() );
    }
    *command = name;
    return Event::Exists( name.c_str() );
}

} // namespace

FAKK_TEST( GameScriptCorpus, testEveryScriptTokenisesAndResolves )
{
    gametest::Game();
    if ( !gametest::HaveRetailData() ) {
        XCTSkip( "Retail game data not found. Set FAKK2_DATA_DIR to the \"fakk\" folder." );
    }
    const std::vector<std::string> files = gametest::RetailFiles( "scr" );
    XCTAssertEqual( gametest::RetailEntryCount( "scr" ), size_t( 146 ) );
    XCTAssertEqual( files.size(), size_t( 141 ) );

    std::set<std::string> unknown;
    int                   commands = 0;
    int                   scripts  = 0;
    for ( const std::string &file : files ) {
        if ( !IsThreadScript( file ) ) {
            continue;
        }
        ++scripts;
        try {
            Script script;
            script.LoadFile( file.c_str() );
            while ( script.TokenAvailable( true ) ) {
                script.SkipNonToken( true );
                if ( !script.TokenAvailable( true ) ) {
                    break;
                }
                const int                line = script.GetLineNumber();
                std::vector<std::string> argv;
                while ( script.TokenAvailable( false ) ) {
                    argv.push_back( script.GetToken( false ) );
                }
                if ( argv.empty() || argv[ 0 ].back() == ':' ) {
                    continue; // a label
                }
                ++commands;
                std::string command;
                if ( !CommandResolves( argv, &command ) ) {
                    unknown.insert( file + ":" + std::to_string( line ) + ": " + command );
                }
            }
        } catch ( const char *error ) {
            XCTFail( "%s: %s", file.c_str(), error );
        } catch ( const mock::GameError &error ) {
            XCTFail( "%s: %s", file.c_str(), error.message.c_str() );
        }
    }
    XCTAssertEqual( scripts, 136 ); // 141 less ui/bind.scr and the four above
    XCTAssertGreaterThan( commands, 10000 );
    const std::set<std::string> known = KnownUnresolved();
    for ( const std::string &u : unknown ) {
        XCTAssertTrue( known.count( u ) == 1, "unknown command, not in the golden list: %s", u.c_str() );
    }
    for ( const std::string &k : known ) {
        XCTAssertTrue( unknown.count( k ) == 1, "golden entry no longer unresolved: %s", k.c_str() );
    }
}
