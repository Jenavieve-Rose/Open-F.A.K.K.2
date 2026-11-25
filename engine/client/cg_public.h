/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - the client game interface the client speaks (chunk 6.1).
 *
 * As engine/server/g_public.h does for the game module, this uses Ritual's
 * own declaration (game/cgame/cg_public.h): clientGameImport_t, version 3,
 * clientGameExport_t and snapshot_t. Nothing is restated, so the import table
 * engine/fakkcompat/fc_cgame.cpp fills is the table type cgame was compiled
 * against (audit A6.1). The structures it names have FAKK2 layouts in
 * engine/qcommon/q_shared.h and game/cgame/tr_types.h. */
#pragma once

#include "../qcommon/q_shared.h"
#include "../../game/cgame/tr_types.h"
#include "../server/bg_public.h"
#include "../qcommon/cm_public.h"
#include "../../game/shared/port_compat.h"
#include "../../game/cgame/cg_public.h"

#if CGAME_IMPORT_API_VERSION != 3
#error the FAKK2 client game interface is version 3
#endif
