/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - what the server needs from FAKK2's bg_public.h (chunk 4.1).
 *
 * The configstring layout below is Ritual's (game/shared/bg_public.h, with
 * MAX_MODELS, MAX_SOUNDS, MAX_IMAGES and MAX_LIGHTSTYLES from q_shared.h).
 * The game module writes model, sound and image names at these indexes, so
 * the server's modelindex, soundindex and imageindex must use the same ones;
 * tests/game/LayoutTests checks every value against the game's compilation.
 *
 * This replaces openmohaa's bg_public.h (MOHAA's player movement, teams and
 * a larger configstring table), the interim header of phase 1. */
#pragma once

#define GAME_VERSION "fakk-base-1"

#define MAX_CLIENT_ITEMS	( MAX_INVENTORY + MAX_AMMO )	/* Ritual's MAX_ITEMS */

/* The game's MAX_CLIENTS is 128 and sizes the CS_PLAYERS block; the engine
 * keeps its own client limit (MAX_CLIENTS, 64) for the client table. */
#define FAKK2_CS_CLIENTS	128

/* CS_SERVERINFO, CS_SYSTEMINFO and CS_NAME are in q_shared.h */
#define CS_SOUNDTRACK		8
#define CS_FOGINFO			9
#define CS_SKYINFO			10
#define CS_GAME_VERSION		11
#define CS_LEVEL_START_TIME	12		/* so the timer only shows the current level */
#define CS_MODELS			32
#define CS_SOUNDS			( CS_MODELS + MAX_MODELS )
#define CS_IMAGES			( CS_SOUNDS + MAX_SOUNDS )
#define CS_LIGHTSTYLES		( CS_IMAGES + MAX_IMAGES )
#define CS_PLAYERS			( CS_LIGHTSTYLES + MAX_LIGHTSTYLES )
#define CS_ITEMS			( CS_PLAYERS + FAKK2_CS_CLIENTS )	/* strings for item names */
#define CS_AMMO				( CS_ITEMS + MAX_CLIENT_ITEMS )	/* strings for ammo names */
#define CS_LOCATIONS		( CS_AMMO + MAX_AMMO )
#define CS_MAX				( CS_LOCATIONS + MAX_LOCATIONS )

/* playerState_t stats the client reads (Ritual bg_public.h, playerstat_t):
 * STAT_CINEMATIC is set while a cinematic runs, so escape sends
 * "skipcinematic"; the fade (ps.blend) adds rather than blends while
 * STAT_ADDFADE is set; STAT_LETTERBOX is the letterbox's height over
 * MAX_LETTERBOX_SIZE */
#define STAT_BOSSHEALTH		13		/* a boss's health, 0 to 100 (bosshud) */
#define STAT_CINEMATIC		14
#define STAT_ADDFADE		15
#define STAT_LETTERBOX		16
#define MAX_LETTERBOX_SIZE	0x7fff

/* playerState_t activeItems: the items in Julie's hands (Ritual bg_public.h),
 * which choose the HUD (cl_ui.cpp UI_Update); -1 for none */
#define ITEM_NAME_AMMO_LEFT		0
#define ITEM_NAME_AMMO_RIGHT	1
#define ITEM_NAME_WEAPON_LEFT	2
#define ITEM_NAME_WEAPON_RIGHT	3
#define ITEM_NAME_WEAPON_DUAL	4

/* playerState_t pm_flags the server reads (Ritual bg_public.h) */
#define PMF_CAMERA_VIEW		( 1<<8 )	/* use camera view instead of ps view */

#if ( CS_MAX ) > MAX_CONFIGSTRINGS
#error overflow: (CS_MAX) > MAX_CONFIGSTRINGS
#endif
