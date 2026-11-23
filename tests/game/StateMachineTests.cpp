// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - T3.5: all 61 retail state machines (.st) load with the
// condition table of the class that runs them (Actor for ai/, Player for
// global/), with no unknown state, condition, behaviour or command.
//
// Five retail files are machines the game never loads; each must still fail
// with the error recorded in tests/golden/statemap-unloadable.txt.
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "GameFixture.h"

#include "g_local.h"
#include "actor.h"
#include "characterstate.h"
#include "player.h"

struct PlayerTestAccess {
    static Condition<Class> *Conditions() { return ( Condition<Class> * )Player::Conditions; }
};

namespace {

std::map<std::string, std::string> KnownUnloadable()
{
    std::map<std::string, std::string> out;
    std::ifstream                      in( fakktest::ProjectPath( "tests/golden/statemap-unloadable.txt" ) );
    std::string                        line;
    while ( std::getline( in, line ) ) {
        const size_t colon = line.find( ": " );
        if ( !line.empty() && line[ 0 ] != '#' && colon != std::string::npos ) {
            out[ line.substr( 0, colon ) ] = line.substr( colon + 2 );
        }
    }
    return out;
}

std::string Trim( std::string s )
{
    while ( !s.empty() && ( s.back() == '\n' || s.back() == ' ' ) ) {
        s.pop_back();
    }
    return s;
}

} // namespace

FAKK_TEST( GameStateMachines, testEveryStateMachineLoads )
{
    gametest::Game();
    if ( !gametest::HaveRetailData() ) {
        XCTSkip( "Retail game data not found. Set FAKK2_DATA_DIR to the \"fakk\" folder." );
    }
    const std::vector<std::string> files = gametest::RetailFiles( "st" );
    XCTAssertEqual( files.size(), size_t( 61 ) );

    const std::map<std::string, std::string> known = KnownUnloadable();
    XCTAssertEqual( known.size(), size_t( 5 ) );
    int loaded = 0;
    int states = 0;
    for ( const std::string &file : files ) {
        const bool        actor      = file.compare( 0, 3, "ai/" ) == 0;
        Condition<Class> *conditions = actor ? ( Condition<Class> * )Actor::Conditions : PlayerTestAccess::Conditions();
        Container<Conditional *> conditionals;
        try {
            // The constructor resolves every condition, behaviour, movetype
            // and next-state name, and throws on the first it cannot.
            StateMap *map = new StateMap( file.c_str(), conditions, &conditionals );
            XCTAssertTrue( known.count( file ) == 0, "%s loaded, but the golden list expects it to fail", file.c_str() );
            Container<const char *> anims;
            map->GetAllAnims( &anims );
            states += anims.NumObjects();
            delete map;
            ++loaded;
        } catch ( const char *error ) {
            const std::string message = Trim( error );
            const auto        it      = known.find( file );
            if ( it == known.end() ) {
                XCTFail( "%s", message.c_str() );
            } else {
                XCTAssertEqual( message, file + ": " + it->second );
            }
        }
        for ( int i = 1; i <= conditionals.NumObjects(); i++ ) {
            delete conditionals.ObjectAt( i );
        }
    }
    XCTAssertEqual( loaded, 56 ); // 61 less the five above
    XCTAssertGreaterThan( states, 0 );
}
