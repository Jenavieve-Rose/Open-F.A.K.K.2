// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the FAKK2 client game import table, version 3 (chunk 6.1).
//
// clientGameImport_t is Ritual's type (game/cgame/cg_public.h through
// engine/client/cg_public.h), so every member assigned here is checked by the
// compiler against the signature cgame was built with (audit A6.1). As in
// fc_game.cpp, each entry goes through a shim with the entry's own signature
// that counts its calls (suite T6.1).
//
// Where the answers come from:
//   console, cvars, files, memory   the engine core
//   snapshots, commands, user cmds  the client (engine/client/cl_cgame.cpp)
//   collision                        the client's copy of the map (cm_*.c)
//   drawing                          the renderer (cl_renderer.h)
//   models                           fc_tiki.cpp, by "tiki handle" (a model
//                                    file the renderer registered)
//   aliases                          fc_alias.c: the global list, and each
//                                    tiki handle's own list
//   sound, music, lip-sync           nothing yet: phase 7 brings audio, and
//                                    until then these are counted no-ops

#include "fc_local.h"

#include "../client/client.h"
#include "fc_cgame_layout.h"

#include <cmath>
#include <cstddef>
#include <map>
#include <string>
#include <type_traits>

namespace fc {
namespace {

clientGameImport_t g_cimport;

// --- call counting (T6.1) ---------------------------------------------------

constexpr int kSlots = int( ( sizeof( clientGameImport_t ) - offsetof( clientGameImport_t, Printf ) ) / sizeof( void * ) );
int           g_calls[ kSlots ];
const char   *g_names[ kSlots ];

#define FC_SLOT( member ) \
    int( ( offsetof( clientGameImport_t, member ) - offsetof( clientGameImport_t, Printf ) ) / sizeof( void * ) )

template <int Id, auto F> struct Shim;
template <int Id, typename R, typename... A, R ( *F )( A... )> struct Shim<Id, F> {
    static R Call( A... args )
    {
        g_calls[ Id ]++;
        return F( args... );
    }
};

#define FC_SET( member, fn ) \
    ( cgi.member = &Shim<FC_SLOT( member ), fn>::Call, g_names[ FC_SLOT( member ) ] = #member )
#define FC_SET_VARIADIC( member, fn ) ( cgi.member = fn, g_names[ FC_SLOT( member ) ] = #member )
#define FC_COUNT( member ) ( g_calls[ FC_SLOT( member ) ]++ )

// --- printing and errors -------------------------------------------------

PORT_PRINTF( 1, 2 ) void CG_Printf( const char *fmt, ... )
{
    FC_COUNT( Printf );
    char    text[ MAXPRINTMSG ];
    va_list ap;
    va_start( ap, fmt );
    Q_vsnprintf( text, sizeof( text ), fmt, ap );
    va_end( ap );
    Com_Printf( "%s", text );
}

PORT_PRINTF( 1, 2 ) void CG_DPrintf( const char *fmt, ... )
{
    FC_COUNT( DPrintf );
    char    text[ MAXPRINTMSG ];
    va_list ap;
    va_start( ap, fmt );
    Q_vsnprintf( text, sizeof( text ), fmt, ap );
    va_end( ap );
    Com_DPrintf( "%s", text );
}

// Ritual's debug printing: shown at developer 2 and above.
PORT_PRINTF( 1, 2 ) void CG_DebugPrintf( const char *fmt, ... )
{
    FC_COUNT( DebugPrintf );
    if ( !developer || developer->integer < 2 ) {
        return;
    }
    char    text[ MAXPRINTMSG ];
    va_list ap;
    va_start( ap, fmt );
    Q_vsnprintf( text, sizeof( text ), fmt, ap );
    va_end( ap );
    Com_Printf( "%s", text );
}

PORT_PRINTF( 2, 3 ) void CG_Error( int errorLevel, const char *fmt, ... )
{
    FC_COUNT( Error );
    char    text[ MAXPRINTMSG ];
    va_list ap;
    va_start( ap, fmt );
    Q_vsnprintf( text, sizeof( text ), fmt, ap );
    va_end( ap );
    Com_Error( errorLevel, "%s", text );
}

// --- general services ------------------------------------------------------

// zeroed, as the game's is (fc_game.cpp G_Malloc): Ritual's code reads
// fields it never set
void *CG_Malloc( int size )
{
    // Ritual's cgame asks for zero bytes (an empty list) and expects a block
    void *p = Z_TagMalloc( size > 0 ? size : 1, TAG_CGAME );
    if ( p && size > 0 ) {
        Com_Memset( p, 0, size_t( size ) );
    }
    return p;
}

void CG_Free( void *block )
{
    Z_Free( block );
}

int CG_Milliseconds( void )
{
    return Sys_Milliseconds();
}

// Ritual's CVAR_RESETSTRING (fc_game.cpp): the default is replaced.
constexpr int kRitualResetString = 2048;

cvar_t *CG_Cvar_Get( const char *var_name, const char *value, int flags )
{
    const bool reset = ( flags & kRitualResetString ) != 0;
    cvar_t    *var   = Cvar_Get( var_name, value, flags & ~kRitualResetString );
    if ( reset && var && value && Q_stricmp( var->resetString, value ) ) {
        Z_Free( var->resetString );
        var->resetString = CopyString( value );
    }
    return var;
}

void CG_Cvar_Set( const char *var_name, const char *value )
{
    Cvar_Set( var_name, value );
}

int CG_Argc( void )
{
    return Cmd_Argc();
}

char *CG_Argv( int n )
{
    return Cmd_Argv( n );
}

char *CG_Args( void )
{
    return Cmd_Args();
}

// cgame's commands run through CL_GameCommand (cge->CG_ConsoleCommand)
void CG_AddCommand( const char *cmd )
{
    Cmd_AddCommand( cmd, nullptr );
}

int CG_FS_ReadFile( const char *name, void **buf, qboolean quiet )
{
    return int( FS_ReadFileEx( name, buf, quiet ) );
}

void CG_FS_FreeFile( void *buf )
{
    FS_FreeFile( buf );
}

void CG_FS_WriteFile( const char *qpath, const void *buffer, int size )
{
    FS_WriteFile( qpath, buffer, size );
}

// FAKK2's text files go where its other files go, in the game folder under
// the home path (cgame's emitter dump, "dump/emitter.txt"); openmohaa's
// FS_WriteTextFile writes beside the game folders instead. cgame passes the
// length with the terminating NUL, which a text file leaves out.
void CG_FS_WriteTextFile( const char *qpath, const void *buffer, int size )
{
    if ( size > 0 && buffer && static_cast<const char *>( buffer )[ size - 1 ] == '\0' ) {
        size--;
    }
    FS_WriteFile( qpath, buffer, size );
}

void CG_SendConsoleCommand( const char *text )
{
    Cbuf_AddText( text );
}

void CG_UpdateLoadingScreen( void )
{
    CL_UpdateLoadingScreen();
}

void CG_SendClientCommand( const char *s )
{
    CL_AddReliableCommand( s, qfalse );
}

// --- collision ---------------------------------------------------------------

void CG_CM_LoadMap( const char *name )
{
    CL_CM_LoadMap( name );
}

clipHandle_t CG_CM_InlineModel( int index )
{
    return CM_InlineModel( index );
}

int CG_CM_NumInlineModels( void )
{
    return CM_NumInlineModels();
}

int CG_CM_PointContents( const vec3_t p, int headnode )
{
    return CM_PointContents( p, headnode );
}

int CG_CM_TransformedPointContents( const vec3_t p, int headnode, vec3_t origin, vec3_t angles )
{
    return CM_TransformedPointContents( p, headnode, origin, angles );
}

void CG_CM_BoxTrace( trace_t *results, const vec3_t start, const vec3_t end, const vec3_t mins, const vec3_t maxs,
                     int headnode, int brushmask, qboolean cylinder )
{
    // cgame traces points with NULL bounds, as the game does (fc_game.cpp G_trace)
    CM_BoxTrace( results, start, end, mins ? mins : vec3_origin, maxs ? maxs : vec3_origin, headnode, brushmask,
                 cylinder );
}

void CG_CM_TransformedBoxTrace( trace_t *results, const vec3_t start, const vec3_t end, const vec3_t mins,
                                const vec3_t maxs, int headnode, int brushmask, const vec3_t origin,
                                const vec3_t angles, qboolean cylinder )
{
    CM_TransformedBoxTrace( results, start, end, mins ? mins : vec3_origin, maxs ? maxs : vec3_origin, headnode,
                            brushmask, origin, angles, cylinder );
}

clipHandle_t CG_CM_TempBoxModel( const vec3_t mins, const vec3_t maxs, int contents )
{
    return CM_TempBoxModel( mins, maxs, contents );
}

int CG_CM_MarkFragments( int numPoints, const vec3_t *points, const vec3_t projection, int maxPoints,
                         vec3_t pointBuffer, int maxFragments, markFragment_t *fragmentBuffer )
{
    if ( !re ) {
        return 0;
    }
    return re->MarkFragments( numPoints, points, projection, maxPoints, pointBuffer, maxFragments, fragmentBuffer );
}

// --- sound, music and lip-sync (phase 7: engine/sound) -------------------------

void CG_S_StartSound( vec3_t origin, int entnum, int channel, sfxHandle_t sfx, float volume, float min_dist )
{
    S_StartSound( origin, entnum, channel, sfx, volume, min_dist );
}

// FAKK2 1.0 made this take a name or a global alias (cg_public.h's change log)
void CG_S_StartLocalSound( const char *sound_name )
{
    S_StartLocalSound( sound_name, 1 /* CHAN_LOCAL */ );
}

void CG_S_StopSound( int entnum, int channel )
{
    S_StopSound( entnum, channel );
}

void CG_S_ClearLoopingSounds( void )
{
    S_ClearLoopingSounds();
}

void CG_S_AddLoopingSound( const vec3_t origin, const vec3_t velocity, sfxHandle_t sfx, float volume, float min_dist )
{
    S_AddLoopingSound( origin, velocity, sfx, volume, min_dist );
}

// The listener, and whether its head is under water (the underwater filter,
// chunk 7.5): the view origin's contents in the world model.
void CG_S_Respatialize( int entityNum, vec3_t origin, vec3_t axis[ 3 ] )
{
    // Ritual's cgame negates the listener's yaw "because of the miles sound
    // system" (cg_view.c), which Miles must have undone; the sound core
    // takes a true axis, so mirror it back across the x-z plane (heard from
    // the wrong side otherwise). Roll comes back mirrored, which only the
    // damage tilt uses.
    vec3_t fixed[ 3 ];
    for ( int i = 0; i < 3; i++ ) {
        VectorCopy( axis[ i ], fixed[ i ] );
        fixed[ i ][ 1 ] = -fixed[ i ][ 1 ];
    }
    VectorNegate( fixed[ 1 ], fixed[ 1 ] ); // left stays left of forward
    S_Respatialize( entityNum, origin, fixed );
    S_SetUnderwater( cl.snap.valid && ( CM_PointContents( origin, 0 ) & CONTENTS_FLUID ) ? qtrue : qfalse );
}

void CG_S_BeginRegistration( void )
{
    S_BeginRegistration();
}

sfxHandle_t CG_S_RegisterSound( const char *sample )
{
    return S_RegisterSound( sample );
}

void CG_S_EndRegistration( void )
{
    S_EndRegistration();
}

void CG_S_UpdateEntity( int entityNum, const vec3_t origin, const vec3_t velocity, qboolean use_listener )
{
    S_UpdateEntity( entityNum, origin, velocity, use_listener );
}

void CG_S_SetReverb( int reverb_type, float reverb_level )
{
    S_SetReverb( reverb_type, reverb_level );
}

void CG_S_SetGlobalAmbientVolumeLevel( float volume )
{
    S_SetGlobalAmbientVolumeLevel( volume );
}

void CG_MUSIC_NewSoundtrack( const char *name )
{
    MUSIC_NewSoundtrack( name );
}

void CG_MUSIC_UpdateMood( int current_mood, int fallback_mood )
{
    MUSIC_UpdateMood( current_mood, fallback_mood );
}

void CG_MUSIC_UpdateVolume( float volume, float fade_time )
{
    MUSIC_UpdateVolume( volume, fade_time );
}

// Lip-sync (chunk 7.3): the .lip file's length and its mouth levels, the
// same answers the server game gets from gi.SoundLength and
// gi.SoundAmplitudes (fc_tiki.cpp).
float CG_get_lip_length( const char *name )
{
    return SoundLength( name );
}

byte *CG_get_lip_amplitudes( const char *name, int *number_of_amplitudes )
{
    int  count  = 0;
    byte *levels = SoundAmplitudes( name, &count );
    if ( number_of_amplitudes ) {
        *number_of_amplitudes = count;
    }
    return levels;
}

float *CG_get_camera_offset( qboolean *lookactive, qboolean *resetview )
{
    return get_camera_offset( lookactive, resetview );
}

// --- renderer ------------------------------------------------------------------

// The client begins registration before cgame starts (CL_StartHunkUsers) and
// ends it after CG_Init returns; Ritual's cgame calls neither.
void CG_BeginRegistration( void ) {}

void CG_EndRegistration( void )
{
    re->EndRegistration();
}

void CG_R_ClearScene( void )
{
    re->ClearScene();
}

// Open-F.A.K.K.2 (chunk 6.6): widescreen field of view. FAKK2's cgame
// (cg_view.c, CG_CalcFov) keeps the horizontal angle (camera_fov, 90 in
// play) and derives the vertical from the window, so a window wider than 4:3
// loses picture at the top and bottom. With cl_widescreenFov 1 (the
// default) the angle is read as a 4:3 one and the view widens instead
// ("Hor+"); 0 keeps retail's view. Ritual's code is unchanged.
void CG_R_RenderScene( const refdef_t *fd )
{
    static cvar_t *cl_widescreenFov;

    if ( !cl_widescreenFov ) {
        cl_widescreenFov = Cvar_Get( "cl_widescreenFov", "1", CVAR_ARCHIVE );
    }
    if ( cl_widescreenFov->integer && fd->height > 0 && fd->width * 3 > fd->height * 4 && fd->fov_x > 0
         && fd->fov_x < 170 ) {
        refdef_t     wide   = *fd;
        const double toRad  = M_PI / 360.0;
        const double tanY   = tan( fd->fov_x * toRad ) * 0.75; // the 4:3 view's vertical half angle
        const double aspect = (double)fd->width / fd->height;

        wide.fov_y = (float)( atan( tanY ) / toRad );
        wide.fov_x = (float)( atan( tanY * aspect ) / toRad );
        re->RenderScene( &wide );
        return;
    }
    re->RenderScene( fd );
}

void CG_R_LoadWorldMap( const char *mapname )
{
    re->LoadWorld( mapname );
}

qhandle_t CG_R_RegisterModel( const char *name )
{
    return re->RegisterModel( name );
}

qhandle_t CG_R_RegisterSkin( const char *name )
{
    return re->RegisterSkin( name );
}

qhandle_t CG_R_RegisterShader( const char *name )
{
    return re->RegisterShader( name );
}

qhandle_t CG_R_RegisterShaderNoMip( const char *name )
{
    return re->RegisterShaderNoMip( name );
}

void CG_R_AddRefEntityToScene( refEntity_t *ent )
{
    re->AddRefEntityToScene( ent );
}

void CG_R_AddRefSpriteToScene( refEntity_t *ent )
{
    re->AddRefSpriteToScene( ent );
}

void CG_R_AddLightToScene( vec3_t origin, float intensity, float r, float g, float b, int type )
{
    re->AddLightToScene( origin, intensity, r, g, b, type );
}

void CG_R_AddPolyToScene( qhandle_t hShader, int numVerts, const polyVert_t *verts, int renderfx )
{
    re->AddPolyToScene( hShader, numVerts, verts, renderfx );
}

void CG_R_SetColor( const vec4_t rgba )
{
    re->SetColor( rgba );
}

void CG_R_DrawStretchPic( float x, float y, float w, float h, float s1, float t1, float s2, float t2, qhandle_t hShader )
{
    re->DrawStretchPic( x, y, w, h, s1, t1, s2, t2, hShader );
}

refEntity_t *CG_R_GetRenderEntity( int entityNumber )
{
    return re->GetRenderEntity( entityNumber );
}

void CG_R_ModelBounds( clipHandle_t model, vec3_t mins, vec3_t maxs )
{
    re->ModelBounds( model, mins, maxs );
}

float CG_R_ModelRadius( clipHandle_t model )
{
    return re->ModelRadius( model );
}

float CG_R_Noise( float x, float y, float z, float t )
{
    return re->Noise( x, y, z, t );
}

void CG_R_DebugLine( vec3_t start, vec3_t end, float r, float g, float b, float alpha )
{
    re->DebugLine( start, end, r, g, b, alpha );
}

void CG_R_SwipeBegin( float thistime, float life, qhandle_t shader )
{
    re->SwipeBegin( thistime, life, shader );
}

void CG_R_SwipePoint( vec3_t p1, vec3_t p2, float time )
{
    re->SwipePoint( p1, p2, time );
}

void CG_R_SwipeEnd( void )
{
    re->SwipeEnd();
}

int CG_R_GetShaderWidth( qhandle_t shader )
{
    return re->GetShaderWidth( shader );
}

int CG_R_GetShaderHeight( qhandle_t shader )
{
    return re->GetShaderHeight( shader );
}

void CG_R_DrawBox( float x, float y, float w, float h )
{
    re->DrawBox( x, y, w, h );
}

// --- data shared with the client ------------------------------------------------

void CG_GetGameState( gameState_t *gamestate )
{
    CL_GetGameState( gamestate );
}

int CG_GetSnapshot( int snapshotNumber, snapshot_t *snapshot )
{
    return CL_GetSnapshot( snapshotNumber, snapshot );
}

void CG_GetCurrentSnapshotNumber( int *snapshotNumber, int *serverTime )
{
    CL_GetCurrentSnapshotNumber( snapshotNumber, serverTime );
}

// glconfig_t as cgame was compiled: its strings are sized by FAKK2's
// MAX_STRING_CHARS (1024, game/shared/q_shared.h), the engine's by
// openmohaa's (2048), so the two layouts differ and the fields are copied.
constexpr int kFakk2StringChars = 1024;
struct Fakk2Glconfig {
    char                 renderer_string[ kFakk2StringChars ];
    char                 vendor_string[ kFakk2StringChars ];
    char                 version_string[ kFakk2StringChars ];
    char                 extensions_string[ kFakk2StringChars * 2 ];
    int                  maxTextureSize;
    int                  maxActiveTextures;
    int                  colorBits, depthBits, stencilBits;
    glDriverType_t       driverType;
    glHardwareType_t     hardwareType;
    qboolean             deviceSupportsGamma;
    textureCompression_t textureCompression;
    qboolean             textureEnvAddAvailable;
    int                  vidWidth, vidHeight;
    float                windowAspect;
    int                  displayFrequency;
    qboolean             isFullscreen;
    qboolean             stereoEnabled;
    qboolean             smpActive;
};

void CG_GetGlconfig( glconfig_t *glconfig )
{
    glconfig_t engine;
    CL_GetGlconfig( &engine );

    Fakk2Glconfig *out = reinterpret_cast<Fakk2Glconfig *>( glconfig );
    Q_strncpyz( out->renderer_string, engine.renderer_string, sizeof( out->renderer_string ) );
    Q_strncpyz( out->vendor_string, engine.vendor_string, sizeof( out->vendor_string ) );
    Q_strncpyz( out->version_string, engine.version_string, sizeof( out->version_string ) );
    Q_strncpyz( out->extensions_string, engine.extensions_string, sizeof( out->extensions_string ) );
    out->maxTextureSize         = engine.maxTextureSize;
    out->maxActiveTextures      = engine.maxActiveTextures;
    out->colorBits              = engine.colorBits;
    out->depthBits              = engine.depthBits;
    out->stencilBits            = engine.stencilBits;
    out->driverType             = engine.driverType;
    out->hardwareType           = engine.hardwareType;
    out->deviceSupportsGamma    = engine.deviceSupportsGamma;
    out->textureCompression     = engine.textureCompression;
    out->textureEnvAddAvailable = engine.textureEnvAddAvailable;
    out->vidWidth               = engine.vidWidth;
    out->vidHeight              = engine.vidHeight;
    out->windowAspect           = engine.windowAspect;
    out->displayFrequency       = engine.displayFrequency;
    out->isFullscreen           = engine.isFullscreen;
    out->stereoEnabled          = engine.stereoEnabled;
    out->smpActive              = engine.smpActive;
}

qboolean CG_GetParseEntityState( int parseEntityNumber, entityState_t *state )
{
    return CL_GetParseEntityState( parseEntityNumber, state );
}

int CG_GetCurrentCmdNumber( void )
{
    return CL_GetCurrentCmdNumber();
}

qboolean CG_GetUserCmd( int cmdNumber, usercmd_t *ucmd )
{
    return CL_GetUserCmd( cmdNumber, ucmd );
}

qboolean CG_GetServerCommand( int serverCommandNumber )
{
    return CL_GetServerCommand( serverCommandNumber );
}

// --- aliases -------------------------------------------------------------------

qboolean CG_Alias_Add( const char *alias, const char *name, const char *parameters )
{
    return ::Alias_Add( alias, name, parameters );
}

const char *CG_Alias_FindRandom( const char *alias )
{
    return ::Alias_FindRandom( alias );
}

void CG_Alias_Dump( void )
{
    ::Alias_Dump();
}

void CG_Alias_Clear( void )
{
    ::Alias_Clear();
}

// --- models --------------------------------------------------------------------

// The renderer handles a model was registered under, by name: TIKI_GetHandle
// turns one into a tiki handle.
int CG_TIKI_GetHandle( qhandle_t handle )
{
    if ( !re || handle <= 0 ) {
        return -1;
    }
    const char *name = re->ModelName ? re->ModelName( handle ) : nullptr;
    return name ? FC_ClientTikiHandle( name ) : -1;
}

void CG_FlushAll( void )
{
    // the loaded models are shared with the server and stay for later levels
}

const char *CG_TIKI_NameForNum( int tikihandle )
{
    return NameForNum( tikihandle );
}

orientation_t CG_Tag_LerpedOrientation( int tikihandle, refEntity_t *model, int tagnum )
{
    return Tag_LerpedOrientation( tikihandle, model, tagnum );
}

void Fill( clientGameImport_t &cgi )
{
    cgi.apiversion = CGAME_IMPORT_API_VERSION;

    FC_SET_VARIADIC( Printf, CG_Printf );
    FC_SET_VARIADIC( DPrintf, CG_DPrintf );
    FC_SET_VARIADIC( DebugPrintf, CG_DebugPrintf );
    FC_SET( Malloc, CG_Malloc );
    FC_SET( Free, CG_Free );
    FC_SET_VARIADIC( Error, CG_Error );
    FC_SET( Milliseconds, CG_Milliseconds );
    FC_SET( Cvar_Get, CG_Cvar_Get );
    FC_SET( Cvar_Set, CG_Cvar_Set );
    FC_SET( Argc, CG_Argc );
    FC_SET( Argv, CG_Argv );
    FC_SET( Args, CG_Args );
    FC_SET( AddCommand, CG_AddCommand );
    FC_SET( FS_ReadFile, CG_FS_ReadFile );
    FC_SET( FS_FreeFile, CG_FS_FreeFile );
    FC_SET( FS_WriteFile, CG_FS_WriteFile );
    FC_SET( FS_WriteTextFile, CG_FS_WriteTextFile );
    FC_SET( SendConsoleCommand, CG_SendConsoleCommand );
    FC_SET( UpdateLoadingScreen, CG_UpdateLoadingScreen );
    FC_SET( SendClientCommand, CG_SendClientCommand );

    FC_SET( CM_LoadMap, CG_CM_LoadMap );
    FC_SET( CM_InlineModel, CG_CM_InlineModel );
    FC_SET( CM_NumInlineModels, CG_CM_NumInlineModels );
    FC_SET( CM_PointContents, CG_CM_PointContents );
    FC_SET( CM_TransformedPointContents, CG_CM_TransformedPointContents );
    FC_SET( CM_BoxTrace, CG_CM_BoxTrace );
    FC_SET( CM_TransformedBoxTrace, CG_CM_TransformedBoxTrace );
    FC_SET( CM_TempBoxModel, CG_CM_TempBoxModel );
    FC_SET( CM_MarkFragments, CG_CM_MarkFragments );

    FC_SET( S_StartSound, CG_S_StartSound );
    FC_SET( S_StartLocalSound, CG_S_StartLocalSound );
    FC_SET( S_StopSound, CG_S_StopSound );
    FC_SET( S_ClearLoopingSounds, CG_S_ClearLoopingSounds );
    FC_SET( S_AddLoopingSound, CG_S_AddLoopingSound );
    FC_SET( S_Respatialize, CG_S_Respatialize );
    FC_SET( S_BeginRegistration, CG_S_BeginRegistration );
    FC_SET( S_RegisterSound, CG_S_RegisterSound );
    FC_SET( S_EndRegistration, CG_S_EndRegistration );
    FC_SET( S_UpdateEntity, CG_S_UpdateEntity );
    FC_SET( S_SetReverb, CG_S_SetReverb );
    FC_SET( S_SetGlobalAmbientVolumeLevel, CG_S_SetGlobalAmbientVolumeLevel );
    FC_SET( MUSIC_NewSoundtrack, CG_MUSIC_NewSoundtrack );
    FC_SET( MUSIC_UpdateMood, CG_MUSIC_UpdateMood );
    FC_SET( MUSIC_UpdateVolume, CG_MUSIC_UpdateVolume );
    FC_SET( get_lip_length, CG_get_lip_length );
    FC_SET( get_lip_amplitudes, CG_get_lip_amplitudes );
    FC_SET( get_camera_offset, CG_get_camera_offset );

    FC_SET( BeginRegistration, CG_BeginRegistration );
    FC_SET( EndRegistration, CG_EndRegistration );
    FC_SET( R_ClearScene, CG_R_ClearScene );
    FC_SET( R_RenderScene, CG_R_RenderScene );
    FC_SET( R_LoadWorldMap, CG_R_LoadWorldMap );
    FC_SET( R_RegisterModel, CG_R_RegisterModel );
    FC_SET( R_RegisterSkin, CG_R_RegisterSkin );
    FC_SET( R_RegisterShader, CG_R_RegisterShader );
    FC_SET( R_RegisterShaderNoMip, CG_R_RegisterShaderNoMip );
    FC_SET( R_AddRefEntityToScene, CG_R_AddRefEntityToScene );
    FC_SET( R_AddRefSpriteToScene, CG_R_AddRefSpriteToScene );
    FC_SET( R_AddLightToScene, CG_R_AddLightToScene );
    FC_SET( R_AddPolyToScene, CG_R_AddPolyToScene );
    FC_SET( R_SetColor, CG_R_SetColor );
    FC_SET( R_DrawStretchPic, CG_R_DrawStretchPic );
    FC_SET( R_GetRenderEntity, CG_R_GetRenderEntity );
    FC_SET( R_ModelBounds, CG_R_ModelBounds );
    FC_SET( R_ModelRadius, CG_R_ModelRadius );
    FC_SET( R_Noise, CG_R_Noise );
    FC_SET( R_DebugLine, CG_R_DebugLine );
    FC_SET( R_SwipeBegin, CG_R_SwipeBegin );
    FC_SET( R_SwipePoint, CG_R_SwipePoint );
    FC_SET( R_SwipeEnd, CG_R_SwipeEnd );
    FC_SET( R_GetShaderWidth, CG_R_GetShaderWidth );
    FC_SET( R_GetShaderHeight, CG_R_GetShaderHeight );
    FC_SET( R_DrawBox, CG_R_DrawBox );

    FC_SET( GetGameState, CG_GetGameState );
    FC_SET( GetSnapshot, CG_GetSnapshot );
    FC_SET( GetCurrentSnapshotNumber, CG_GetCurrentSnapshotNumber );
    FC_SET( GetGlconfig, CG_GetGlconfig );
    FC_SET( GetParseEntityState, CG_GetParseEntityState );
    FC_SET( GetCurrentCmdNumber, CG_GetCurrentCmdNumber );
    FC_SET( GetUserCmd, CG_GetUserCmd );
    FC_SET( GetServerCommand, CG_GetServerCommand );

    FC_SET( Alias_Add, CG_Alias_Add );
    FC_SET( Alias_FindRandom, CG_Alias_FindRandom );
    FC_SET( Alias_Dump, CG_Alias_Dump );
    FC_SET( Alias_Clear, CG_Alias_Clear );

    FC_SET( TIKI_GetHandle, CG_TIKI_GetHandle );
    FC_SET( NumAnims, NumAnims );
    FC_SET( NumSkins, NumSkins );
    FC_SET( NumSurfaces, NumSurfaces );
    FC_SET( NumTags, NumTags );
    FC_SET( InitCommands, InitCommands );
    FC_SET( CalculateBounds, CalculateBounds );
    FC_SET( FlushAll, CG_FlushAll );
    FC_SET( TIKI_NameForNum, CG_TIKI_NameForNum );

    FC_SET( Anim_NameForNum, Anim_NameForNum );
    FC_SET( Anim_NumForName, Anim_NumForName );
    FC_SET( Anim_Random, Anim_Random );
    FC_SET( Anim_NumFrames, Anim_NumFrames );
    FC_SET( Anim_Time, Anim_Time );
    FC_SET( Anim_Delta, Anim_Delta );
    FC_SET( Anim_Flags, Anim_Flags );
    FC_SET( Anim_CrossblendTime, Anim_CrossblendTime );
    FC_SET( Anim_HasCommands, Anim_HasCommands );

    FC_SET( Frame_Commands, Frame_Commands );
    FC_SET( Frame_Delta, Frame_Delta );
    FC_SET( Frame_Time, Frame_Time );
    FC_SET( Frame_Bounds, Frame_Bounds );
    FC_SET( Frame_Radius, Frame_Radius );

    FC_SET( Surface_NameToNum, Surface_NameToNum );
    FC_SET( Surface_NumToName, Surface_NumToName );
    FC_SET( Surface_Flags, Surface_Flags );
    FC_SET( Surface_NumSkins, Surface_NumSkins );

    FC_SET( Tag_NumForName, Tag_NumForName );
    FC_SET( Tag_NameForNum, Tag_NameForNum );
    FC_SET( Tag_Orientation, Tag_Orientation );
    FC_SET( Tag_OrientationEx, Tag_OrientationEx );
    FC_SET( Tag_NamedOrientation, Tag_NamedOrientation );
    FC_SET( Tag_LerpedOrientation, CG_Tag_LerpedOrientation );

    FC_SET( TIKI_Alias_Add, Alias_Add );
    FC_SET( TIKI_Alias_FindRandom, Alias_FindRandom );
    FC_SET( TIKI_Alias_Dump, Alias_Dump );
    FC_SET( TIKI_Alias_Clear, Alias_Clear );
    FC_SET( TIKI_Alias_FindDialog, Alias_FindDialog );
}

static_assert( std::is_trivially_copyable<clientGameImport_t>::value, "clientGameImport_t is plain data" );

// The engine's view of every type crossing the table matches cgame's (A6.1).
FC_CHECK_CGAME_LAYOUT( Fakk2Glconfig, false );

} // namespace
} // namespace fc

extern "C" {

void *FC_CGameImports( void )
{
    static bool filled = false;
    if ( !filled ) {
        fc::Fill( fc::g_cimport );
        filled = true;
    }
    return &fc::g_cimport;
}

// The function entries: every member after apiversion.
int FC_NumCGameImports( void )
{
    return fc::kSlots;
}

int FC_NumFilledCGameImports( void )
{
    const clientGameImport_t *cgi = static_cast<const clientGameImport_t *>( FC_CGameImports() );
    const void *const *entries = reinterpret_cast<const void *const *>( &cgi->Printf );
    int                filled  = 0;
    for ( int i = 0; i < fc::kSlots; i++ ) {
        filled += entries[ i ] != nullptr;
    }
    return filled;
}

// Prints each import's call count: "cgimportcalls <name> <count>".
void FC_PrintCGameImportCalls( void )
{
    FC_CGameImports();
    for ( int i = 0; i < fc::kSlots; i++ ) {
        if ( fc::g_names[ i ] ) {
            Com_Printf( "cgimportcalls %s %d\n", fc::g_names[ i ], fc::g_calls[ i ] );
        }
    }
}

} // extern "C"
