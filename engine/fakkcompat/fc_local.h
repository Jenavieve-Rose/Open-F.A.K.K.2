// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - engine/fakkcompat internals: the engine headers, the
// FAKK2 game interface, and the functions each source file contributes to
// the import table (fc_game.cpp assembles it).
#pragma once

// The standard headers before the engine's (q_shared.h defines min/max-like
// macros and ALIGN).
#include <cstdarg>
#include <string>
#include <vector>

#include "fc_engine.h"

#include "fakkcompat.h"

namespace fc {

// --- fc_tiki.cpp: models by integer handle (chunk 4.2) ---

qboolean    IsModel( int index );
const char *NameForNum( int modelindex );
int         NumAnims( int modelindex );
int         NumSkins( int modelindex );
int         NumSurfaces( int modelindex );
int         NumTags( int modelindex );
qboolean    InitCommands( int modelindex, tiki_cmd_t *tiki_cmd );
void        CalculateBounds( int modelindex, float scale, vec3_t mins, vec3_t maxs );

const char *Anim_NameForNum( int modelindex, int animnum );
int         Anim_NumForName( int modelindex, const char *name );
int         Anim_Random( int modelindex, const char *name );
int         Anim_NumFrames( int modelindex, int animnum );
float       Anim_Time( int modelindex, int animnum );
void        Anim_Delta( int modelindex, int animnum, vec3_t delta );
void        Anim_AbsoluteDelta( int modelindex, int animnum, vec3_t delta );
int         Anim_Flags( int modelindex, int animnum );
qboolean    Anim_HasCommands( int modelindex, int animnum );

qboolean Frame_Commands( int modelindex, int animnum, int framenum, tiki_cmd_t *tiki_cmd );
void     Frame_Delta( int modelindex, int animnum, int framenum, vec3_t delta );
float    Frame_Time( int modelindex, int animnum, int framenum );
void     Frame_Bounds( int modelindex, int animnum, int framenum, float scale, vec3_t mins, vec3_t maxs );

int         Surface_NameToNum( int modelindex, const char *name );
const char *Surface_NumToName( int modelindex, int num );
int         Surface_Flags( int modelindex, int num );
int         Surface_NumSkins( int modelindex, int num );

int           Tag_NumForName( int modelindex, const char *name );
const char   *Tag_NameForNum( int modelindex, int num );
orientation_t Tag_Orientation( int modelindex, int anim, int frame, int num, float scale, int *bone_tag,
                               vec4_t *bone_quat );
orientation_t Tag_OrientationEx( int modelindex, int anim, int frame, int num, float scale, int *bone_tag,
                                 vec4_t *bone_quat, int crossblend_anim, int crossblend_frame, float crossblend_lerp,
                                 qboolean uselegs, qboolean usetorso, int torso_anim, int torso_frame,
                                 int torso_crossblend_anim, int torso_crossblend_frame, float torso_crossblend_lerp );

// The client game's model queries (chunk 6.1).
int           Anim_CrossblendTime( int modelindex, int animnum );
float         Frame_Radius( int modelindex, int animnum, int framenum );
orientation_t Tag_NamedOrientation( int modelindex, int anim, int frame, float scale, const char *tagName,
                                    int *bone_tag, vec4_t *bone_quat );
orientation_t Tag_LerpedOrientation( int modelindex, const refEntity_t *ent, int tagnum );
// Per-model alias lists (fc_alias.c holds the list code).
qboolean    Alias_Add( int modelindex, const char *alias, const char *name, const char *parameters );
const char *Alias_FindRandom( int modelindex, const char *alias );
void        Alias_Dump( int modelindex );
void        Alias_Clear( int modelindex );
const char *Alias_FindDialog( int modelindex, const char *alias, int random, int entity_number );
void       *Alias_GetList( int modelindex );
void        Alias_UpdateDialog( int model_index, const char *alias, int number_of_times_played,
                                byte been_played_this_loop, int last_time_played );
void        Alias_AddActorDialog( int model_index, const char *alias, int actor_number, int number_of_times_played,
                                  byte been_played_this_loop, int last_time_played );

// Sound lengths and lip-sync amplitudes (chunk 4.4), from the phase 2 decoders.
float SoundLength( const char *path );
byte *SoundAmplitudes( const char *name, int *number_of_amplitudes );

// Reads a game file through the engine's search path.
bool ReadGameFile( const std::string &path, std::string &out );

// A line for each loaded model with its counts: the TIKI parity dump (T4.2).
std::string DescribeModel( int modelindex );
// The same for a model named directly, without a configstring slot.
std::string DescribeModelFile( const char *name );

} // namespace fc
