// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - T3.11, T2.12 client half: every client-side TIKI command
// (init and frame commands) names an event cgame registers. cgame's code is
// linked in directly (cgameobj); its event table is built the way CG_Init
// builds it, with no engine needed.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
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

// T6.8: every client command in the retail .cik files (the compiled TIKI the
// engine loads; 786 of them) names an event cgame registers. The same seven
// commands no cgame event answers turn up as in the .tik sources above.
FAKK_TEST( CGameEvents, testEveryCikClientCommandIsARegisteredEvent )
{
    FAKK_REQUIRE_RETAIL_DATA( directory );
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue( fakk::OpenGameData( directory, data, &error ), "%s", error.c_str() );

    size_t                files = 0;
    std::set<std::string>              commands;
    std::map<std::string, std::string> firstFile; // a command -> the first .cik with it
    for ( const auto &pak : data.paks ) {
        for ( const fakk::PakEntry &entry : pak->entries() ) {
            if ( entry.extension() != "cik" ) {
                continue;
            }
            std::vector<uint8_t> bytes;
            fakk::CikModel       model;
            if ( !pak->read( entry, bytes, &error ) || !fakk::LoadCik( bytes.data(), bytes.size(), model, &error ) ) {
                XCTFail( "%s: %s", entry.name.c_str(), error.c_str() );
                continue;
            }
            ++files;
            for ( const fakk::CikCommand &c : model.initClient ) {
                if ( !c.args.empty() ) {
                    commands.insert( Lower( c.args[ 0 ] ) );
                    firstFile.emplace( Lower( c.args[ 0 ] ), entry.name );
                }
            }
            for ( const fakk::CikAnim &a : model.anims ) {
                for ( const fakk::CikCommand &c : a.client ) {
                    if ( !c.args.empty() ) {
                        commands.insert( Lower( c.args[ 0 ] ) );
                        firstFile.emplace( Lower( c.args[ 0 ] ), entry.name + " " + a.alias );
                    }
                }
            }
        }
    }
    XCTAssertEqual( files, size_t( 786 ) );
    XCTAssertTrue( !commands.empty() );

    // The seven above, and three names from models/fx_dirtstep.cik: its .tik
    // puts "cache <file>" lines among an animation's frame commands, and
    // Ritual's compiler took "cache" for the frame and the file for the
    // command, so the shipped client met these as unknown commands too.
    const std::set<std::string> known = { "accelerate",    "flickeralpha",  "forwardvelocity",
                                          "quickparticle", "trailcolor",    "trailradius",
                                          "trailtime",     "dirtcloud.spr", "dirtpiece.spr",
                                          "sound/monsters/vmama/dirt.wav" };
    std::set<std::string>       unknown;
    for ( const std::string &command : commands ) {
        if ( !Event::Exists( command.c_str() ) ) {
            unknown.insert( command );
        }
    }
    for ( const std::string &command : unknown ) {
        XCTAssertTrue( known.count( command ) != 0, "unregistered client command %s (%s)", command.c_str(),
                       firstFile[ command ].c_str() );
    }
    std::printf( "T6.8 %zu .cik files, %zu client commands, %zu without an event\n", files, commands.size(),
                 unknown.size() );
}
