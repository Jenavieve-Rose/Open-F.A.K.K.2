// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the FAKK2 game import table, version 4 (chunk 4.1).
//
// game_import_t is Ritual's type (game/fgame/g_public.h through
// engine/server/g_public.h), so every member assigned here is checked by the
// compiler against the signature the game module was built with (A4.1). Most
// entries are the server's own functions; where Ritual's parameter types
// differ from the engine's (non-const vectors, int sizes, a printf-style
// tail), a small adapter sits between them.

#include "fc_local.h"

#include <cstddef>
#include <type_traits>

namespace fc {
namespace {

game_import_t g_import;

// --- call counting (T4.1) ---------------------------------------------------
// Every entry goes through a shim with the entry's own signature, so the
// table type still checks each function (A4.1); the shim counts its calls.
// The printf-style entries count themselves.

constexpr int kSlots = int( sizeof( game_import_t ) / sizeof( void * ) );
int           g_calls[ kSlots ];
const char   *g_names[ kSlots ];

#define FC_SLOT( member ) int( offsetof( game_import_t, member ) / sizeof( void * ) )

template <int Id, auto F> struct Shim;
template <int Id, typename R, typename... A, R ( *F )( A... )> struct Shim<Id, F> {
    static R Call( A... args )
    {
        g_calls[ Id ]++;
        return F( args... );
    }
};

#define FC_SET( member, fn )                                                                                       \
    ( gi.member = &Shim<FC_SLOT( member ), fn>::Call, g_names[ FC_SLOT( member ) ] = #member )
#define FC_SET_VARIADIC( member, fn ) ( gi.member = fn, g_names[ FC_SLOT( member ) ] = #member )
#define FC_COUNT( member ) ( g_calls[ FC_SLOT( member ) ]++ )

// --- printing and errors -------------------------------------------------

PORT_PRINTF( 1, 2 ) void G_Printf( const char *fmt, ... )
{
    FC_COUNT( Printf );
    char    text[ MAXPRINTMSG ];
    va_list ap;
    va_start( ap, fmt );
    Q_vsnprintf( text, sizeof( text ), fmt, ap );
    va_end( ap );
    Com_Printf( "%s", text );
}

PORT_PRINTF( 1, 2 ) void G_DPrintf( const char *fmt, ... )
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
PORT_PRINTF( 1, 2 ) void G_DebugPrintf( const char *fmt, ... )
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

PORT_PRINTF( 2, 3 ) void G_Error( int errorLevel, const char *fmt, ... )
{
    FC_COUNT( Error );
    char    text[ MAXPRINTMSG ];
    va_list ap;
    va_start( ap, fmt );
    Q_vsnprintf( text, sizeof( text ), fmt, ap );
    va_end( ap );
    Com_Error( errorLevel, "%s", text );
}

int G_Milliseconds( void )
{
    return Sys_Milliseconds();
}

void *G_Malloc( int size )
{
    // zeroed: Ritual's game reads fields it never set (a new Actor's first
    // move direction), so memory reused from a freed block made two runs of
    // the same input differ (suite T4.7)
    void *p = Z_TagMalloc( size, TAG_GAME );
    if ( p ) {
        Com_Memset( p, 0, size_t( size ) );
    }
    return p;
}

void G_Free( void *block )
{
    Z_Free( block );
}

// --- cvars and commands ---------------------------------------------------

// Ritual's CVAR_RESETSTRING (2048) makes the default the given value even if
// the cvar exists; the engine uses that bit for something else.
constexpr int kRitualResetString = 2048;

cvar_t *G_cvar( const char *var_name, const char *value, int flags )
{
    const bool reset = ( flags & kRitualResetString ) != 0;
    cvar_t    *var   = Cvar_Get( var_name, value, flags & ~kRitualResetString );
    if ( reset && var && value && Q_stricmp( var->resetString, value ) ) {
        Z_Free( var->resetString );
        var->resetString = CopyString( value );
    }
    return var;
}

void G_cvar_set( const char *var_name, const char *value )
{
    Cvar_Set( var_name, value );
}

int G_argc( void )
{
    return Cmd_Argc();
}

char *G_argv( int n )
{
    return Cmd_Argv( n );
}

const char *G_args( void )
{
    return Cmd_Args();
}

// A command with no function: the command system hands it to the game
// (SV_GameCommand). Registering it gives the console its completion.
void G_AddCommand( const char *cmd )
{
    Cmd_AddCommand( cmd, nullptr );
}

// Text the game sends to the console (G_ExitLevel's "gamemap", a script's
// "restart") waits here until the server ends the frame; see
// FC_TakeGameCommands.
std::string g_gameCommands;

void G_SendConsoleCommand( const char *text )
{
    if ( text ) {
        g_gameCommands += text;
    }
}

void G_DebugGraph( float, int )
{
    // no graph overlay in a headless engine; the client draws one in phase 6
}

// --- files ----------------------------------------------------------------

int G_FS_ReadFile( const char *name, void **buf, qboolean quiet )
{
    return int( FS_ReadFileEx( name, buf, quiet ) );
}

void G_FS_FreeFile( void *buf )
{
    FS_FreeFile( buf );
}

void G_FS_WriteFile( const char *qpath, const void *buffer, int size )
{
    FS_WriteFile( qpath, buffer, size );
}

fileHandle_t G_FS_FOpenFileWrite( const char *qpath )
{
    return FS_FOpenFileWrite_HomeData( qpath );
}

fileHandle_t G_FS_FOpenFileAppend( const char *filename )
{
    return FS_FOpenFileAppend_HomeData( filename );
}

char *G_FS_PrepFileWrite( const char *filename )
{
    return const_cast<char *>( FS_PrepFileWrite( filename ) );
}

int G_FS_Write( const void *buffer, int len, fileHandle_t f )
{
    return len > 0 ? int( FS_Write( buffer, size_t( len ), f ) ) : 0;
}

int G_FS_Read( void *buffer, int len, fileHandle_t f )
{
    return len > 0 ? int( FS_Read( buffer, size_t( len ), f ) ) : 0;
}

void G_FS_FCloseFile( fileHandle_t f )
{
    FS_FCloseFile( f );
}

int G_FS_FTell( fileHandle_t f )
{
    return FS_FTell( f );
}

int G_FS_FSeek( fileHandle_t f, long offset, int origin )
{
    return FS_Seek( f, offset, origin );
}

void G_FS_Flush( fileHandle_t f )
{
    FS_Flush( f );
}

const char *G_GetArchiveFileName( const char *filename, const char *extension )
{
    static char name[ MAX_QPATH ];
    SV_GetArchiveName( filename, extension, name, sizeof( name ) );
    return name;
}

const char *G_GameDir( void )
{
    return FS_Gamedir();
}

// --- server ---------------------------------------------------------------

PORT_PRINTF( 2, 3 ) void G_SendServerCommand( int clientnum, const char *fmt, ... )
{
    FC_COUNT( SendServerCommand );
    char    text[ MAX_STRING_CHARS * 4 ];
    va_list ap;
    va_start( ap, fmt );
    Q_vsnprintf( text, sizeof( text ), fmt, ap );
    va_end( ap );
    SV_GameSendServerCommand( clientnum, "%s", text );
}

void G_setConfigstring( int index, const char *val )
{
    SV_SetConfigstring( index, val );
    if ( index > CS_MODELS && index < CS_MODELS + MAX_MODELS ) {
        FC_ModelChanged( index - CS_MODELS );
    }
}

char *G_getConfigstring( int index )
{
    return SV_GetConfigstring( index );
}

void G_setUserinfo( int index, const char *val )
{
    SV_SetUserinfo( index, val );
}

void G_getUserinfo( int index, char *buffer, int bufferSize )
{
    SV_GetUserinfo( index, buffer, bufferSize );
}

void G_SetBrushModel( gentity_t *ent, const char *name )
{
    SV_SetBrushModel( ent, name );
}

// Ritual's trace_t carries the hit entity's pointer as well as its number.
void FillEnt( trace_t *t )
{
    t->ent = ( t->entityNum >= 0 && t->entityNum < ENTITYNUM_MAX_NORMAL ) ? SV_GentityNum( t->entityNum ) : nullptr;
}

void G_trace( trace_t *result, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end,
              int passEntityNum, int contentmask, qboolean cylinder )
{
    SV_Trace( result, start, mins ? mins : vec3_origin, maxs ? maxs : vec3_origin, end, passEntityNum, contentmask,
              cylinder );
    FillEnt( result );
}

int G_pointcontents( const vec3_t point, int passEntityNum )
{
    return SV_PointContents( point, passEntityNum );
}

// The number of the world brush a point is inside, or -1.
int G_pointbrushnum( const vec3_t point, int /*passEntityNum*/ )
{
    return CM_PointBrushNum( point, 0 );
}

qboolean G_inPVS( vec3_t p1, vec3_t p2 )
{
    return SV_inPVS( p1, p2 );
}

qboolean G_inPVSIgnorePortals( vec3_t p1, vec3_t p2 )
{
    return SV_inPVSIgnorePortals( p1, p2 );
}

void G_AdjustAreaPortalState( gentity_t *ent, qboolean open )
{
    SV_AdjustAreaPortalState( ent, open );
}

qboolean G_AreasConnected( int area1, int area2 )
{
    return CM_AreasConnected( area1, area2 );
}

void G_linkentity( gentity_t *ent )
{
    SV_LinkEntity( ent );
}

void G_unlinkentity( gentity_t *ent )
{
    SV_UnlinkEntity( ent );
}

int G_AreaEntities( vec3_t mins, vec3_t maxs, int *list, int maxcount )
{
    return SV_AreaEntities( mins, maxs, list, maxcount );
}

void G_ClipToEntity( trace_t *trace, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end,
                     int entityNum, int contentmask )
{
    SV_ClipToEntity( trace, start, mins ? mins : vec3_origin, maxs ? maxs : vec3_origin, end, entityNum,
                     contentmask );
    FillEnt( trace );
}

int G_imageindex( const char *name )
{
    return SV_ImageIndex( name );
}

int G_itemindex( const char *name )
{
    return SV_ItemIndex( name );
}

int G_soundindex( const char *name )
{
    return SV_SoundIndex( name );
}

int G_modelindex( const char *name )
{
    return SV_ModelIndex( name );
}

void G_SetLightStyle( int i, const char *data )
{
    SV_SetLightStyle( i, data );
}

// A brush model ("*3") takes its inline model's bounds; anything else gets
// the model index of its name. The game sizes TIKI models itself.
void G_setmodel( gentity_t *ent, const char *name )
{
    if ( !name || !name[ 0 ] ) {
        ent->s.modelindex = 0;
        return;
    }
    if ( name[ 0 ] == '*' ) {
        SV_SetBrushModel( ent, name );
        return;
    }
    ent->s.modelindex = SV_ModelIndex( name );
}

PORT_PRINTF( 2, 3 ) void G_centerprintf( gentity_t *ent, const char *fmt, ... )
{
    FC_COUNT( centerprintf );
    char    text[ 2048 ];
    va_list ap;
    va_start( ap, fmt );
    Q_vsnprintf( text, sizeof( text ), fmt, ap );
    va_end( ap );
    PF_centerprintf( ent, "%s", text );
}

PORT_PRINTF( 4, 5 ) void G_locationprintf( gentity_t *ent, int x, int y, const char *fmt, ... )
{
    FC_COUNT( locationprintf );
    char    text[ 2048 ];
    va_list ap;
    va_start( ap, fmt );
    Q_vsnprintf( text, sizeof( text ), fmt, ap );
    va_end( ap );
    PF_locationprintf( ent, x, y, "%s", text );
}

void G_Sound( vec3_t *org, int entnum, int channel, const char *sound_name, float volume, float attenuation )
{
    SV_Sound( org, entnum, channel, sound_name, volume, attenuation );
}

void G_StopSound( int entnum, int channel )
{
    SV_StopSound( entnum, channel );
}

unsigned short G_CalcCRC( const unsigned char *start, int count )
{
    return CRC_Block( const_cast<unsigned char *>( start ), count );
}

qboolean G_GlobalAlias_Add( const char *alias, const char *name, const char *parameters )
{
    return ::Alias_Add( alias, name, parameters );
}

const char *G_GlobalAlias_FindRandom( const char *alias )
{
    return ::Alias_FindRandom( alias );
}

void G_GlobalAlias_Dump( void )
{
    ::Alias_Dump();
}

void G_GlobalAlias_Clear( void )
{
    ::Alias_Clear();
}

void G_LocateGameData( gentity_t *gEnts, int numGEntities, int sizeofGEntity_t, playerState_t *clients,
                       int sizeofGameClient )
{
    SV_LocateGameData( gEnts, numGEntities, sizeofGEntity_t, clients, sizeofGameClient );
}

void G_SetFarPlane( int farplane )
{
    SV_SetFarPlane( farplane );
}

void G_SetSkyPortal( qboolean skyportal )
{
    SV_SetSkyPortal( skyportal );
}

void Fill( game_import_t &gi )
{
    FC_SET_VARIADIC( Printf, G_Printf );
    FC_SET_VARIADIC( DPrintf, G_DPrintf );
    FC_SET_VARIADIC( DebugPrintf, G_DebugPrintf );
    FC_SET_VARIADIC( Error, G_Error );
    FC_SET( Milliseconds, G_Milliseconds );
    FC_SET( Malloc, G_Malloc );
    FC_SET( Free, G_Free );
    FC_SET( cvar, G_cvar );
    FC_SET( cvar_set, G_cvar_set );
    FC_SET( argc, G_argc );
    FC_SET( argv, G_argv );
    FC_SET( args, G_args );
    FC_SET( AddCommand, G_AddCommand );
    FC_SET( FS_ReadFile, G_FS_ReadFile );
    FC_SET( FS_FreeFile, G_FS_FreeFile );
    FC_SET( FS_WriteFile, G_FS_WriteFile );
    FC_SET( FS_FOpenFileWrite, G_FS_FOpenFileWrite );
    FC_SET( FS_FOpenFileAppend, G_FS_FOpenFileAppend );
    FC_SET( FS_PrepFileWrite, G_FS_PrepFileWrite );
    FC_SET( FS_Write, G_FS_Write );
    FC_SET( FS_Read, G_FS_Read );
    FC_SET( FS_FCloseFile, G_FS_FCloseFile );
    FC_SET( FS_FTell, G_FS_FTell );
    FC_SET( FS_FSeek, G_FS_FSeek );
    FC_SET( FS_Flush, G_FS_Flush );
    FC_SET( GetArchiveFileName, G_GetArchiveFileName );
    FC_SET( SendConsoleCommand, G_SendConsoleCommand );
    FC_SET( DebugGraph, G_DebugGraph );
    FC_SET_VARIADIC( SendServerCommand, G_SendServerCommand );
    FC_SET( setConfigstring, G_setConfigstring );
    FC_SET( getConfigstring, G_getConfigstring );
    FC_SET( setUserinfo, G_setUserinfo );
    FC_SET( getUserinfo, G_getUserinfo );
    FC_SET( SetBrushModel, G_SetBrushModel );
    FC_SET( trace, G_trace );
    FC_SET( pointcontents, G_pointcontents );
    FC_SET( pointbrushnum, G_pointbrushnum );
    FC_SET( inPVS, G_inPVS );
    FC_SET( inPVSIgnorePortals, G_inPVSIgnorePortals );
    FC_SET( AdjustAreaPortalState, G_AdjustAreaPortalState );
    FC_SET( AreasConnected, G_AreasConnected );
    FC_SET( linkentity, G_linkentity );
    FC_SET( unlinkentity, G_unlinkentity );
    FC_SET( AreaEntities, G_AreaEntities );
    FC_SET( ClipToEntity, G_ClipToEntity );
    FC_SET( imageindex, G_imageindex );
    FC_SET( itemindex, G_itemindex );
    FC_SET( soundindex, G_soundindex );
    FC_SET( modelindex, G_modelindex );
    FC_SET( SetLightStyle, G_SetLightStyle );
    FC_SET( GameDir, G_GameDir );
    FC_SET( IsModel, IsModel );
    FC_SET( setmodel, G_setmodel );
    FC_SET( NumAnims, NumAnims );
    FC_SET( NumSkins, NumSkins );
    FC_SET( NumSurfaces, NumSurfaces );
    FC_SET( NumTags, NumTags );
    FC_SET( InitCommands, InitCommands );
    FC_SET( CalculateBounds, CalculateBounds );
    FC_SET( Anim_NameForNum, Anim_NameForNum );
    FC_SET( Anim_NumForName, Anim_NumForName );
    FC_SET( Anim_Random, Anim_Random );
    FC_SET( Anim_NumFrames, Anim_NumFrames );
    FC_SET( Anim_Time, Anim_Time );
    FC_SET( Anim_Delta, Anim_Delta );
    FC_SET( Anim_AbsoluteDelta, Anim_AbsoluteDelta );
    FC_SET( Anim_Flags, Anim_Flags );
    FC_SET( Anim_HasCommands, Anim_HasCommands );
    FC_SET( Frame_Commands, Frame_Commands );
    FC_SET( Frame_Delta, Frame_Delta );
    FC_SET( Frame_Time, Frame_Time );
    FC_SET( Frame_Bounds, Frame_Bounds );
    FC_SET( Surface_NameToNum, Surface_NameToNum );
    FC_SET( Surface_NumToName, Surface_NumToName );
    FC_SET( Surface_Flags, Surface_Flags );
    FC_SET( Surface_NumSkins, Surface_NumSkins );
    FC_SET( Tag_NumForName, Tag_NumForName );
    FC_SET( Tag_NameForNum, Tag_NameForNum );
    FC_SET( Tag_Orientation, Tag_Orientation );
    FC_SET( Tag_OrientationEx, Tag_OrientationEx );
    FC_SET( Alias_Add, Alias_Add );
    FC_SET( Alias_FindRandom, Alias_FindRandom );
    FC_SET( Alias_Dump, Alias_Dump );
    FC_SET( Alias_Clear, Alias_Clear );
    FC_SET( Alias_FindDialog, Alias_FindDialog );
    FC_SET( Alias_GetList, Alias_GetList );
    FC_SET( Alias_UpdateDialog, Alias_UpdateDialog );
    FC_SET( Alias_AddActorDialog, Alias_AddActorDialog );
    FC_SET( NameForNum, NameForNum );
    FC_SET( GlobalAlias_Add, G_GlobalAlias_Add );
    FC_SET( GlobalAlias_FindRandom, G_GlobalAlias_FindRandom );
    FC_SET( GlobalAlias_Dump, G_GlobalAlias_Dump );
    FC_SET( GlobalAlias_Clear, G_GlobalAlias_Clear );
    FC_SET_VARIADIC( centerprintf, G_centerprintf );
    FC_SET_VARIADIC( locationprintf, G_locationprintf );
    FC_SET( Sound, G_Sound );
    FC_SET( StopSound, G_StopSound );
    FC_SET( SoundLength, SoundLength );
    FC_SET( SoundAmplitudes, SoundAmplitudes );
    FC_SET( CalcCRC, G_CalcCRC );

    // the debug-line buffer the game fills and a client draws (sv_game.c)
    gi.DebugLines    = &DebugLines;
    gi.numDebugLines = &numDebugLines;
    FC_SET( LocateGameData, G_LocateGameData );
    FC_SET( SetFarPlane, G_SetFarPlane );
    FC_SET( SetSkyPortal, G_SetSkyPortal );
}

// game_import_t is a struct of pointers only; T4.1 counts them.
static_assert( sizeof( game_import_t ) % sizeof( void * ) == 0, "game_import_t holds pointers only" );
static_assert( std::is_trivially_copyable<game_import_t>::value, "game_import_t is plain data" );

} // namespace
} // namespace fc

extern "C" {

void *FC_GameImports( void )
{
    static bool filled = false;
    if ( !filled ) {
        fc::Fill( fc::g_import );
        filled = true;
    }
    return &fc::g_import;
}

int FC_NumImports( void )
{
    return int( sizeof( game_import_t ) / sizeof( void * ) );
}

// The console text the game sent since the last call, or "" (and clears it).
// The server appends it to the command buffer after each frame, as the
// original engine's Cbuf_AddText did; runframes runs it between frames.
const char *FC_TakeGameCommands( void )
{
    static std::string taken;
    taken.swap( fc::g_gameCommands );
    fc::g_gameCommands.clear();
    return taken.c_str();
}

// Prints each import's call count: "importcalls <name> <count>".
void FC_PrintImportCalls( void )
{
    FC_GameImports();
    for ( int i = 0; i < fc::kSlots; i++ ) {
        if ( fc::g_names[ i ] ) {
            Com_Printf( "importcalls %s %d\n", fc::g_names[ i ], fc::g_calls[ i ] );
        }
    }
}

int FC_NumFilledImports( void )
{
    const void *const *entries = reinterpret_cast<const void *const *>( FC_GameImports() );
    int                filled  = 0;
    for ( int i = 0; i < FC_NumImports(); i++ ) {
        filled += entries[ i ] != nullptr;
    }
    return filled;
}

} // extern "C"
