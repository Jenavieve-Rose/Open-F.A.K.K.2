// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - T3.11, T2.12 client half: every client-side TIKI command
// (init and frame commands) names an event cgame registers. cgame's code is
// linked in directly (cgameobj); its event table is built the way CG_Init
// builds it, with no engine needed.
#include <algorithm>
#include <cctype>
#include <set>
#include <string>

#include "fakk/gamedata.h"
#include "fakk/tiki.h"

#include "TestSupport.h"

#include "cg_local.h"
#include "listener.h"

namespace {

std::string Lower( std::string s )
{
    std::transform( s.begin(), s.end(), s.begin(), []( unsigned char c ) { return char( std::tolower( c ) ); } );
    return s;
}

} // namespace

FAKK_TEST( CGameEvents, testEveryClientTikiCommandIsARegisteredEvent )
{
    FAKK_REQUIRE_RETAIL_DATA( directory );
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue( fakk::OpenGameData( directory, data, &error ), "%s", error.c_str() );
    auto reader = [ &data ]( const std::string &path, std::string &text ) {
        const fakk::PakFile  *pak   = nullptr;
        const fakk::PakEntry *entry = data.find( path, &pak );
        std::vector<uint8_t>  bytes;
        if ( !entry || !pak->read( *entry, bytes, nullptr ) ) {
            return false;
        }
        text.assign( bytes.begin(), bytes.end() );
        return true;
    };
    std::set<std::string> commands;
    for ( const auto &pak : data.paks ) {
        for ( const fakk::PakEntry &entry : pak->entries() ) {
            fakk::TikiModel model;
            if ( entry.extension() != "tik" || !fakk::ParseTiki( entry.name, reader, model, nullptr ) ) {
                continue;
            }
            for ( const fakk::TikiCommand &c : model.initClient ) {
                commands.insert( Lower( c.args[ 0 ] ) );
            }
            for ( const fakk::TikiAnim &a : model.anims ) {
                for ( const fakk::TikiCommand &c : a.client ) {
                    commands.insert( Lower( c.args[ 0 ] ) );
                }
            }
        }
    }
    XCTAssertEqual( commands.size(), size_t( 97 ) ); // as gathered in phase 2
    // Client commands in retail TIKI files that no cgame event answers, in
    // Ritual's source either (reviewed 2026-11-23): the shipped client
    // printed them as unknown and went on.
    const std::set<std::string> known = { "accelerate", "flickeralpha", "forwardvelocity", "quickparticle",
                                          "trailcolor", "trailradius", "trailtime" };
    std::set<std::string>       unknown;
    for ( const std::string &command : commands ) {
        if ( !Event::Exists( command.c_str() ) ) {
            unknown.insert( command );
        }
    }
    XCTAssertEqual( unknown, known );
}
