/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - the layouts of the types the client and cgame share
 * (chunk 6.1, audit A6.1).
 *
 * cgame is compiled against Ritual's headers (game/shared, game/cgame), the
 * engine against its own (engine/qcommon/q_shared.h) and Ritual's tr_types.h
 * with the engine's limits. Each structure passed across the import table
 * must have one layout on both sides. These are the sizes and offsets as
 * cgame compiles them, measured on 64-bit macOS; engine/fakkcompat/fc_cgame.cpp
 * asserts the engine's types against them, and tests/cgame/CGameLayoutTests
 * asserts cgame's, so a change on either side fails a build or a test.
 *
 * Two types differ on purpose: glconfig_t's strings are sized by
 * MAX_STRING_CHARS (FAKK2 1024, engine 2048), so fc_cgame.cpp copies it
 * field by field; and the engine's cvar_t has fields after FAKK2's, which
 * cgame never sees (it reads a cvar_t through a pointer). */
#pragma once

#include <cstddef>

namespace fc_layout {

constexpr std::size_t kGlconfig            = 5188;
constexpr std::size_t kGlconfigVidWidth    = 5160;
constexpr std::size_t kRefdef              = 444;
constexpr std::size_t kRefdefVieworg       = 24;
constexpr std::size_t kRefdefAreamask      = 80;
constexpr std::size_t kRefdefTime          = 72;
constexpr std::size_t kRefEntity           = 384;
constexpr std::size_t kRefEntityOrigin     = 68;
constexpr std::size_t kRefEntityScale      = 92;
constexpr std::size_t kRefEntitySurfaces   = 204;
constexpr std::size_t kRefEntityBoneQuat   = 260;
constexpr std::size_t kRefEntityRadius     = 372;
constexpr std::size_t kPolyVert            = 24;
constexpr std::size_t kSnapshot            = 127200;
constexpr std::size_t kSnapshotPs          = 48;
constexpr std::size_t kSnapshotEntities    = 1108;
constexpr std::size_t kSnapshotSounds      = 126048;
constexpr std::size_t kGameState           = 20804;
constexpr std::size_t kPlayerState         = 1056;
constexpr std::size_t kEntityState         = 488;
constexpr std::size_t kUsercmd             = 20;
constexpr std::size_t kTrace               = 64;
constexpr std::size_t kTraceEnt            = 56;
constexpr std::size_t kCvar                = 64;   // the engine's is larger; see above
constexpr std::size_t kCvarString          = 8;
constexpr std::size_t kCvarModified        = 36;
constexpr std::size_t kCvarValue           = 44;
constexpr std::size_t kCvarInteger         = 48;
constexpr std::size_t kOrientation         = 48;
constexpr std::size_t kTikiCmd             = 11272;
constexpr std::size_t kMarkFragment        = 8;
constexpr std::size_t kServerSound         = 36;
constexpr std::size_t kClientGameImport    = 992;  // apiversion and 123 functions
constexpr std::size_t kClientGameExport    = 48;

} // namespace fc_layout

// Checks a set of types against the numbers above; each side expands it with
// its own types in scope. GLCONFIG is the type to check for glconfig_t's
// layout (the engine passes its FAKK2 mirror); CVAR_SIZE_OK says whether
// cvar_t's size is checked exactly.
#define FC_CHECK_CGAME_LAYOUT( GLCONFIG, CVAR_SIZE_OK )                                                        \
    static_assert( sizeof( GLCONFIG ) == fc_layout::kGlconfig, "glconfig_t" );                                  \
    static_assert( offsetof( GLCONFIG, vidWidth ) == fc_layout::kGlconfigVidWidth, "glconfig_t.vidWidth" );     \
    static_assert( sizeof( refdef_t ) == fc_layout::kRefdef, "refdef_t" );                                      \
    static_assert( offsetof( refdef_t, vieworg ) == fc_layout::kRefdefVieworg, "refdef_t.vieworg" );            \
    static_assert( offsetof( refdef_t, areamask ) == fc_layout::kRefdefAreamask, "refdef_t.areamask" );         \
    static_assert( offsetof( refdef_t, time ) == fc_layout::kRefdefTime, "refdef_t.time" );                     \
    static_assert( sizeof( refEntity_t ) == fc_layout::kRefEntity, "refEntity_t" );                             \
    static_assert( offsetof( refEntity_t, origin ) == fc_layout::kRefEntityOrigin, "refEntity_t.origin" );      \
    static_assert( offsetof( refEntity_t, scale ) == fc_layout::kRefEntityScale, "refEntity_t.scale" );         \
    static_assert( offsetof( refEntity_t, surfaces ) == fc_layout::kRefEntitySurfaces, "refEntity_t.surfaces" ); \
    static_assert( offsetof( refEntity_t, bone_quat ) == fc_layout::kRefEntityBoneQuat, "refEntity_t.bone_quat" ); \
    static_assert( offsetof( refEntity_t, radius ) == fc_layout::kRefEntityRadius, "refEntity_t.radius" );      \
    static_assert( sizeof( polyVert_t ) == fc_layout::kPolyVert, "polyVert_t" );                                \
    static_assert( sizeof( snapshot_t ) == fc_layout::kSnapshot, "snapshot_t" );                                \
    static_assert( offsetof( snapshot_t, ps ) == fc_layout::kSnapshotPs, "snapshot_t.ps" );                     \
    static_assert( offsetof( snapshot_t, entities ) == fc_layout::kSnapshotEntities, "snapshot_t.entities" );   \
    static_assert( offsetof( snapshot_t, sounds ) == fc_layout::kSnapshotSounds, "snapshot_t.sounds" );         \
    static_assert( sizeof( gameState_t ) == fc_layout::kGameState, "gameState_t" );                             \
    static_assert( sizeof( playerState_t ) == fc_layout::kPlayerState, "playerState_t" );                       \
    static_assert( sizeof( entityState_t ) == fc_layout::kEntityState, "entityState_t" );                       \
    static_assert( sizeof( usercmd_t ) == fc_layout::kUsercmd, "usercmd_t" );                                   \
    static_assert( sizeof( trace_t ) == fc_layout::kTrace, "trace_t" );                                         \
    static_assert( offsetof( trace_t, ent ) == fc_layout::kTraceEnt, "trace_t.ent" );                           \
    static_assert( !( CVAR_SIZE_OK ) || sizeof( cvar_t ) == fc_layout::kCvar, "cvar_t" );                       \
    static_assert( offsetof( cvar_t, string ) == fc_layout::kCvarString, "cvar_t.string" );                     \
    static_assert( offsetof( cvar_t, modified ) == fc_layout::kCvarModified, "cvar_t.modified" );               \
    static_assert( offsetof( cvar_t, value ) == fc_layout::kCvarValue, "cvar_t.value" );                        \
    static_assert( offsetof( cvar_t, integer ) == fc_layout::kCvarInteger, "cvar_t.integer" );                  \
    static_assert( sizeof( orientation_t ) == fc_layout::kOrientation, "orientation_t" );                       \
    static_assert( sizeof( tiki_cmd_t ) == fc_layout::kTikiCmd, "tiki_cmd_t" );                                 \
    static_assert( sizeof( markFragment_t ) == fc_layout::kMarkFragment, "markFragment_t" );                    \
    static_assert( sizeof( server_sound_t ) == fc_layout::kServerSound, "server_sound_t" );                     \
    static_assert( sizeof( clientGameImport_t ) == fc_layout::kClientGameImport, "clientGameImport_t" );        \
    static_assert( sizeof( clientGameExport_t ) == fc_layout::kClientGameExport, "clientGameExport_t" )
