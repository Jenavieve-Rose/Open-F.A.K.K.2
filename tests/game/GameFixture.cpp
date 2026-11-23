// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - shared set-up for the game-module tests (suite T3).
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
