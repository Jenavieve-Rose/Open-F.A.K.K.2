/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - the game module interface the server speaks (chunk 4.1).
 *
 * The engine uses Ritual's own declaration of the FAKK2 game interface,
 * version 4 (game/fgame/g_public.h): game_import_t with 123 functions,
 * game_export_t, and the server's view of gentity_t. Nothing is restated, so
 * the import table the engine fills is the table type the game module was
 * compiled against (audit A4.1); the structures it names (entityState_t,
 * playerState_t, usercmd_t, trace_t, orientation_t, tiki_cmd_t, debugline_t)
 * have FAKK2 layouts in engine/qcommon/q_shared.h, and tests/game/LayoutTests
 * compares the two compilations' sizes and offsets.
 *
 * This replaces openmohaa's version 15 header, the interim API of phase 1. */
#pragma once

#include "bg_public.h"
#include "../../game/shared/port_compat.h"
#include "../../game/fgame/g_public.h"

#if GAME_API_VERSION != 4
#error the FAKK2 game interface is version 4
#endif
