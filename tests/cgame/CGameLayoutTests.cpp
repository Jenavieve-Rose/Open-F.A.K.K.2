// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - A6.1, cgame's half: the types cgame shares with the
// client, as Ritual's headers compile them, have the layouts the engine is
// checked against (engine/fakkcompat/fc_cgame_layout.h).
#include <cstddef>
#include "TestSupport.h"
#include "cg_local.h"
#include "../../engine/fakkcompat/fc_cgame_layout.h"

FC_CHECK_CGAME_LAYOUT( glconfig_t, true );

FAKK_TEST( CGameLayout, testSharedTypesMatchTheEngine )
{
    // The static_asserts above are the test; this records that it ran.
    XCTAssertEqual(sizeof(clientGameImport_t), fc_layout::kClientGameImport);
    XCTAssertEqual((sizeof(clientGameImport_t) - sizeof(int)) / sizeof(void *) , std::size_t(123));
}
