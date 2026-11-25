/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - engine/fakkcompat: where FAKK2 and openmohaa meet (phase 4).
 *
 * The server hands Ritual's game module (fgame) the version 4 game import
 * table built here: 123 functions, declared by game/fgame/g_public.h. Models
 * are addressed by integer index (their CS_MODELS configstring slot); the
 * table below maps each index to the TIKI model loaded through engine/formats,
 * and answers the game's animation, frame, surface and tag queries from it.
 * Alias lists (fc_alias.c) have Ritual's layout, which the game reads.
 *
 * Callable from C (the server) and C++. */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

struct game_import_t_tag;

/* The import table for GetGameAPI; filled once, valid for the process. */
void *FC_GameImports( void );

/* Number of entries in the import table and how many are non-null (T4.1). */
int FC_NumImports( void );
int FC_NumFilledImports( void );

/* Prints "importcalls <name> <count>" for every import (the importcalls
 * command): suite T4.1 requires each to have been called. */
void FC_PrintImportCalls( void );

/* Console text the game sent (gi.SendConsoleCommand) since the last call,
 * or "", for the server to run; valid until the next call. */
const char *FC_TakeGameCommands( void );

/* Forgets every model handle and alias list: the server calls it whenever
 * the CS_MODELS configstrings are cleared (a new map). */
void FC_ClearModels( void );

/* A model handle's TIKI was (re)assigned: drop what was loaded for it. */
void FC_ModelChanged( int modelindex );

/* Console commands of the compat layer (tikiquery, tikistats). */
void FC_AddCommands( void );

/* Supplied by the server (sv_level.c): level time in milliseconds, the clock
 * dialog timeouts are measured with. */
int FC_LevelTimeMsec( void );

/* The level time (milliseconds) a level archive (.sav) recorded, or -1: a
 * load resumes the server clock there. */
int FC_SavedLevelTime( const char *qpath );

// Whether a .sav is a level archive this game reads: the "FAKK" magic,
// archive version 4, game API 4, savegame version 8, and every object frame
// in bounds (engine/formats ParseLevelSave). Otherwise false, with the reason.
qboolean FC_CheckLevelArchive( const char *qpath, char *why, int whySize );

/* The client game (chunk 6.1): its version 3 import table, filled once and
 * valid for the process; the tiki handle for a model file name (TIKI_GetHandle:
 * -1 for anything but a .tik); and forgetting those handles when cgame shuts
 * down. */
void *FC_CGameImports( void );
int FC_NumCGameImports( void );
int FC_NumFilledCGameImports( void );
void FC_PrintCGameImportCalls( void );
/* T6.1's exercise (fc_cgame_exercise.cpp): the cgimportexercise command,
 * and its drawing half, which the screen runs after cgame draws a frame. */
void FC_CGameExerciseCommand( void );
void FC_CGameExerciseDraw( void );
int FC_ClientTikiHandle( const char *name );
/* A client tiki handle's animations, for the interface's 3D models
 * (cl_invrender.cpp): the number for a name (-1 if none), and an
 * animation's length in seconds and its frames. */
int FC_ClientAnimNumForName( int tikiHandle, const char *name );
float FC_ClientAnimTime( int tikiHandle, int anim );
int FC_ClientAnimNumFrames( int tikiHandle, int anim );
void FC_ClearClientModels( void );

/* Validation the model table does on every handle the game passes (A4.2):
 * the number of stale or out-of-range handles seen so far. */
int FC_BadHandleCount( void );

#ifdef __cplusplus
}
#endif
