// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - shared set-up for the game-module tests (suite T3).
#pragma once

#include <string>
#include <vector>

#include "TestSupport.h"
#include "MockEngine.h"

namespace gametest {

// GetGameAPI with the mock imports, then Init, once per process. Later calls
// return the same table. The retail data is attached when it is present.
game_export_t *Game();

// The game's reported error after a call (G_ExitWithError stores it in
// globals.error_message instead of throwing), or ""; clears it.
std::string TakeGameError();

// What the server does to start a map: clears configstrings, cleans the last
// level up, loads the BSP at `bspPath` (kept alive while the level runs),
// spawns its entities as `mapName` and runs `frames` 50 ms frames. Returns
// the game's error, or "".
std::string SpawnMap( const std::string &bspPath, int frames, const std::string &mapName );

// True when the retail data was found and attached to the mock engine.
bool HaveRetailData();

// Every file in the retail paks with this extension (lower case, no dot),
// as game paths, sorted; empty without the retail data.
std::vector<std::string> RetailFiles( const char *extension );

// Entries with this extension across all paks, counting overridden copies.
size_t RetailEntryCount( const char *extension );

// A retail file's bytes through the mock engine's file system.
bool ReadGameFile( const std::string &qpath, std::string *out );

} // namespace gametest
