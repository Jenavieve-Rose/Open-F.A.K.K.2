// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - shared set-up for the game-module tests (suite T3).
#include <algorithm>
#include <set>

#include "fakk/bsp.h"
#include "fakk/gamedata.h"

#include "GameFixture.h"

#include "g_main.h"

namespace gametest {
namespace {
bool g_retail = false;
}

game_export_t *Game()
{
    static game_export_t *api = [] {
        mock::Reset();
        const std::string dir = fakktest::RetailDataDirectory();
        if ( !dir.empty() ) {
            std::string error;
            g_retail = mock::UseGameData( dir, &error );
        }
        game_export_t *table = GetGameAPI( mock::Imports() );
        table->Init( 0, 1234 );
        return table;
    }();
    return api;
}

std::string TakeGameError()
{
    game_export_t *game = Game();
    if ( !game->error_message ) {
        return "";
    }
    std::string message = game->error_message;
    game->error_message = nullptr;
    return message.empty() ? "(empty error)" : message;
}

bool HaveRetailData()
{
    Game();
    return g_retail;
}

} // namespace gametest

namespace gametest {

std::vector<std::string> RetailFiles( const char *extension )
{
    std::vector<std::string> out;
    const std::string        dir = fakktest::RetailDataDirectory();
    if ( dir.empty() ) {
        return out;
    }
    fakk::GameData data;
    std::string    error;
    if ( !fakk::OpenGameData( dir, data, &error ) ) {
        return out;
    }
    std::set<std::string> names;
    for ( const auto &pak : data.paks ) {
        for ( const fakk::PakEntry &entry : pak->entries() ) {
            if ( !entry.isDirectory() && entry.extension() == extension ) {
                names.insert( entry.key );
            }
        }
    }
    return std::vector<std::string>( names.begin(), names.end() );
}

size_t RetailEntryCount( const char *extension )
{
    const std::string dir = fakktest::RetailDataDirectory();
    fakk::GameData    data;
    std::string       error;
    if ( dir.empty() || !fakk::OpenGameData( dir, data, &error ) ) {
        return 0;
    }
    size_t count = 0;
    for ( const auto &pak : data.paks ) {
        for ( const fakk::PakEntry &entry : pak->entries() ) {
            count += !entry.isDirectory() && entry.extension() == extension;
        }
    }
    return count;
}

bool ReadGameFile( const std::string &qpath, std::string *out )
{
    Game();
    void *buffer = nullptr;
    const int length = mock::Imports()->FS_ReadFile( qpath.c_str(), &buffer, qtrue );
    if ( length < 0 || !buffer ) {
        return false;
    }
    out->assign( static_cast<const char *>( buffer ), size_t( length ) );
    mock::Imports()->FS_FreeFile( buffer );
    return true;
}

} // namespace gametest

namespace gametest {

std::string SpawnMap( const std::string &path, int frames, const std::string &mapName )
{
    game_export_t *game = Game();
    std::string    bytes;
    if ( !ReadGameFile( path, &bytes ) ) {
        return "cannot read " + path;
    }
    // The engine keeps the map loaded while the level runs; the game holds
    // pointers into it (the entity string, for Level::Restart).
    static fakk::BspMap map;
    map = fakk::BspMap();
    std::string error;
    if ( !fakk::LoadBsp( reinterpret_cast<const uint8_t *>( bytes.data() ), bytes.size(), map, &error ) ) {
        return "bsp: " + error;
    }
    mock::NewMap();
    try {
        game->Cleanup(); // the server cleans the last level up before spawning
        game->SpawnEntities( mapName.c_str(), map.entities.c_str(), 0 );
        const std::string spawnError = TakeGameError();
        if ( !spawnError.empty() ) {
            return "spawn: " + spawnError;
        }
        for ( int i = 1; i <= frames; i++ ) {
            game->RunFrame( i * 50, 50 );
        }
    } catch ( const mock::GameError &e ) {
        return e.message;
    } catch ( const char *e ) {
        return e;
    }
    return TakeGameError();
}

} // namespace gametest
