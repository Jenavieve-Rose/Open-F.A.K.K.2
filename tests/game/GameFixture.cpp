// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - shared set-up for the game-module tests (suite T3).
#include <algorithm>
#include <set>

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
