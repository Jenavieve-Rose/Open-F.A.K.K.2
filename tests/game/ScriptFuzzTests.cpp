// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - standard audit S5 for phase 3: the game's own parsers (the
// Script tokeniser behind .scr files and the StateMap reader behind .st
// files) on mutated retail files. A seeded mutation run, so it is the same
// every time; a malformed file must end in a game error, never a crash or a
// sanitizer report. FAKK2_FUZZ_ROUNDS sets mutations per file (default 20).
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "GameFixture.h"

#include "g_local.h"
#include "actor.h"
#include "characterstate.h"
#include "script.h"

namespace {

struct Rng {
    uint64_t state;
    uint32_t Next()
    {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        return uint32_t( state >> 33 );
    }
    size_t Below( size_t n ) { return n ? Next() % n : 0; }
};

// One mutation: byte flips, inserted tokens the parsers treat specially,
// deleted runs, or a cut.
std::string Mutate( std::string text, Rng &rng )
{
    static const char *const tokens[] = { "\"", "{", "}", "//", "/*", "\\", ":", "$", "\n", "\0", "::", "*",
                                          "local.", "\xff", "goto", "end" };
    const int steps = 1 + int( rng.Below( 4 ) );
    for ( int i = 0; i < steps && !text.empty(); i++ ) {
        const size_t at = rng.Below( text.size() );
        switch ( rng.Below( 4 ) ) {
            case 0:
                text[ at ] = char( rng.Next() );
                break;
            case 1: {
                const char *t = tokens[ rng.Below( sizeof( tokens ) / sizeof( tokens[ 0 ] ) ) ];
                text.insert( at, t[ 0 ] ? std::string( t ) : std::string( 1, '\0' ) );
                break;
            }
            case 2:
                text.erase( at, rng.Below( 64 ) );
                break;
            default:
                text.resize( at );
                break;
        }
    }
    return text;
}

void Tokenise( const char *qpath )
{
    Script script;
    script.LoadFile( qpath );
    int guard = 0;
    while ( script.TokenAvailable( true ) && guard++ < 1000000 ) {
        script.SkipNonToken( true );
        while ( script.TokenAvailable( false ) ) {
            script.GetToken( false );
        }
    }
}

int Rounds()
{
    const char *env = std::getenv( "FAKK2_FUZZ_ROUNDS" );
    return env ? std::atoi( env ) : 20;
}

} // namespace

FAKK_TEST( GameParserFuzz, testMutatedScriptsAndStateMachinesNeverCrash )
{
    gametest::Game();
    if ( !gametest::HaveRetailData() ) {
        XCTSkip( "Retail game data not found. Set FAKK2_DATA_DIR to the \"fakk\" folder." );
    }
    Rng rng{ 0x46414b4b32ULL }; // "FAKK2"
    int runs = 0, refused = 0;
    for ( const char *ext : { "scr", "st" } ) {
        for ( const std::string &file : gametest::RetailFiles( ext ) ) {
            std::string original;
            XCTAssertTrue( gametest::ReadGameFile( file, &original ) );
            for ( int round = 0; round < Rounds(); round++ ) {
                const std::string mutated = Mutate( original, rng );
                const std::string qpath   = "fuzz/" + file;
                mock::PutFile( qpath, std::vector<unsigned char>( mutated.begin(), mutated.end() ) );
                try {
                    if ( std::string( ext ) == "scr" ) {
                        Tokenise( qpath.c_str() );
                    } else {
                        Container<Conditional *> conditionals;
                        StateMap map( qpath.c_str(), ( Condition<Class> * )Actor::Conditions, &conditionals );
                        for ( int i = 1; i <= conditionals.NumObjects(); i++ ) {
                            delete conditionals.ObjectAt( i );
                        }
                    }
                } catch ( const char * ) {
                    ++refused;
                } catch ( const mock::GameError & ) {
                    ++refused;
                }
                ++runs;
            }
        }
    }
    std::fprintf( stderr, "S5: %d mutated files parsed, %d refused with a game error\n", runs, refused );
    XCTAssertEqual( runs, ( 141 + 61 ) * Rounds() );
}
