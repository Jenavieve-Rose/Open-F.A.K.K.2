// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - shared set-up for the game-module tests (suite T3).
#pragma once

#include <string>

#include "TestSupport.h"
#include "MockEngine.h"

namespace gametest {

// GetGameAPI with the mock imports, then Init, once per process. Later calls
// return the same table. The retail data is attached when it is present.
game_export_t *Game();

// True when the retail data was found and attached to the mock engine.
bool HaveRetailData();

} // namespace gametest
