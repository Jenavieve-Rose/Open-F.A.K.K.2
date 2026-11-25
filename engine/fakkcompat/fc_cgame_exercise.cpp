// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - suite T6.1, second half: every client game import is
// exercised (chunk 6.2).
//
// A level start calls about half of the table. The HUD, swipes, lights and
// most model queries wait on the interface (6.4), weapons and dialogue, so the
// console command
//
//   cgimportexercise <a> <b>      (needs an active client)
//   cgimportexercise error        (calls Error with ERR_DROP; the client drops)
//
// calls the rest through the table cgame gets, so each call counts in
// cgimportcalls, and checks what comes back against the engine where there is
// an answer to check: names that go round to numbers and back, a tag posed
// three ways, a file written and read back, a trace against the world. The
// drawing imports run inside the next frame, after cgame has drawn. Each
// failure prints "cgimportexercise fail <what>"; the end prints
// "cgimportexercise done <failures>". The model it uses is julie.tik.
//
// The command changes state a running game relies on (it clears the global
// alias list), so it is for tests that quit afterwards.

#include "fc_local.h"

#include "../client/client.h"

#include <cmath>
#include <cstring>

namespace {

int g_failures;
int g_drawPending;

void Fail( const char *what )
{
    g_failures++;
    Com_Printf( "cgimportexercise fail %s\n", what );
}

#define CHECK( cond )                                                                                                  \
    do {                                                                                                               \
        if ( !( cond ) ) {                                                                                             \
            Fail( #cond );                                                                                             \
        }                                                                                                              \
    } while ( 0 )

const clientGameImport_t &Table( void )
{
    return *static_cast<const clientGameImport_t *>( FC_CGameImports() );
}

bool Near( const orientation_t &a, const orientation_t &b )
{
    for ( int i = 0; i < 3; i++ ) {
        if ( std::fabs( a.origin[ i ] - b.origin[ i ] ) > 0.01f ) {
            return false;
        }
        for ( int j = 0; j < 3; j++ ) {
            if ( std::fabs( a.axis[ i ][ j ] - b.axis[ i ][ j ] ) > 0.001f ) {
                return false;
            }
        }
    }
    return true;
}

void ResetBones( refEntity_t &ent )
{
    std::memset( &ent, 0, sizeof( ent ) );
    for ( int i = 0; i < NUM_BONE_CONTROLLERS; i++ ) {
        ent.bone_tag[ i ] = -1;
    }
    ent.scale   = 1.0f;
    ent.uselegs = qtrue;
}

int JulieHandle( const clientGameImport_t &cgi )
{
    return cgi.TIKI_GetHandle( cgi.R_RegisterModel( "models/julie.tik" ) );
}

void Core( const clientGameImport_t &cgi )
{
    cgi.DebugPrintf( "cgimportexercise debug print\n" );

    void *block = cgi.Malloc( 16 );
    CHECK( block && static_cast<const unsigned char *>( block )[ 15 ] == 0 );
    cgi.Free( block );

    const int before = Sys_Milliseconds();
    CHECK( cgi.Milliseconds() >= before );

    cgi.Cvar_Get( "fc_exercise", "1", 0 );
    cgi.Cvar_Set( "fc_exercise", "2" );
    CHECK( Cvar_VariableIntegerValue( "fc_exercise" ) == 2 );

    CHECK( cgi.Argc() == 3 );
    CHECK( !std::strcmp( cgi.Argv( 1 ), "a" ) && !std::strcmp( cgi.Argv( 2 ), "b" ) );
    CHECK( !std::strcmp( cgi.Args(), "a b" ) );

    static const char text[] = "fc exercise\n";
    cgi.FS_WriteFile( "fc_exercise.dat", text, int( sizeof( text ) - 1 ) );
    cgi.FS_WriteTextFile( "fc_exercise.txt", text, int( sizeof( text ) - 1 ) );
    for ( const char *name : { "fc_exercise.dat", "fc_exercise.txt" } ) {
        void     *buf = nullptr;
        const int len = cgi.FS_ReadFile( name, &buf, qtrue );
        CHECK( len == int( sizeof( text ) - 1 ) && buf && !std::memcmp( buf, text, sizeof( text ) - 1 ) );
        if ( buf ) {
            cgi.FS_FreeFile( buf );
        }
    }

    cgi.SendConsoleCommand( "set fc_exercise_console 1\n" );
    cgi.SendClientCommand( "fc_exercise" ); // the game prints that it does not know it
}

void Sound( const clientGameImport_t &cgi )
{
    // phase 7 brings audio: these are counted no-ops until then
    vec3_t origin = { 0, 0, 0 };
    cgi.S_BeginRegistration();
    const sfxHandle_t sfx = cgi.S_RegisterSound( "sound/null.wav" );
    cgi.S_EndRegistration();
    cgi.S_StartSound( origin, 0, 0, sfx, 1.0f, 64.0f );
    cgi.S_StartLocalSound( "sound/null.wav" );
    cgi.S_StopSound( 0, 0 );
    cgi.S_SetGlobalAmbientVolumeLevel( 1.0f );
    int amplitudes = -1;
    CHECK( cgi.get_lip_length( "sound/null.wav" ) == 0.0f );
    CHECK( !cgi.get_lip_amplitudes( "sound/null.wav", &amplitudes ) && amplitudes == 0 );
}

void Client( const clientGameImport_t &cgi )
{
    // the newest snapshot's first entity, as the client parsed it
    if ( cl.snap.valid && cl.snap.numEntities > 0 ) {
        entityState_t state;
        const int     n = cl.snap.parseEntitiesNum;
        CHECK( cgi.GetParseEntityState( n, &state ) );
        CHECK( state.number == cl.parseEntities[ n & ( MAX_PARSE_ENTITIES - 1 ) ].number );
    } else {
        Fail( "no entities in the snapshot" );
    }
    // the newest reliable command again (cgame has run it already)
    // (the test says something first, so the server has sent a print)
    if ( clc.serverCommandSequence > 0 ) {
        CHECK( cgi.GetServerCommand( clc.serverCommandSequence ) );
    } else {
        Fail( "no server command yet" );
    }
}

void Renderer( const clientGameImport_t &cgi )
{
    cgi.BeginRegistration();
    cgi.R_RegisterSkin( "models/julie.tik" );
    cgi.EndRegistration();
    const float noise = cgi.R_Noise( 1.5f, 2.5f, 3.5f, 0.25f );
    CHECK( std::isfinite( noise ) && noise == cgi.R_Noise( 1.5f, 2.5f, 3.5f, 0.25f ) );
    const qhandle_t white = cgi.R_RegisterShaderNoMip( "white" );
    CHECK( cgi.R_GetShaderWidth( white ) > 0 && cgi.R_GetShaderHeight( white ) > 0 );
}

void Models( const clientGameImport_t &cgi )
{
    const int h = JulieHandle( cgi );
    if ( h < 0 ) {
        Fail( "julie.tik has no tiki handle" );
        return;
    }
    const char *tiki = cgi.TIKI_NameForNum( h );
    CHECK( tiki && std::strstr( tiki, "julie" ) );

    // animations: a name goes to its number and back
    CHECK( cgi.NumAnims( h ) > 0 );
    const char *anim = cgi.Anim_NameForNum( h, 0 );
    CHECK( anim && cgi.Anim_NumForName( h, anim ) == 0 );
    CHECK( anim && cgi.Anim_Random( h, anim ) >= 0 );
    CHECK( cgi.Anim_Time( h, 0 ) >= 0.0f );
    vec3_t delta, mins, maxs;
    cgi.Anim_Delta( h, 0, delta );
    cgi.Frame_Delta( h, 0, 0, delta );
    cgi.Frame_Bounds( h, 0, 0, 1.0f, mins, maxs );
    CHECK( mins[ 0 ] <= maxs[ 0 ] && mins[ 1 ] <= maxs[ 1 ] && mins[ 2 ] <= maxs[ 2 ] );
    CHECK( cgi.Frame_Radius( h, 0, 0 ) > 0.0f );
    cgi.CalculateBounds( h, 1.0f, mins, maxs );
    CHECK( mins[ 0 ] <= maxs[ 0 ] && mins[ 1 ] <= maxs[ 1 ] && mins[ 2 ] <= maxs[ 2 ] );

    // surfaces and skins
    CHECK( cgi.NumSurfaces( h ) > 0 );
    const char *surface = cgi.Surface_NumToName( h, 0 );
    CHECK( surface && cgi.Surface_NameToNum( h, surface ) == 0 );
    cgi.Surface_Flags( h, 0 );
    CHECK( cgi.Surface_NumSkins( h, 0 ) >= 0 );
    CHECK( cgi.NumSkins( h ) >= 0 );

    // tags: one tag posed three ways agrees
    CHECK( cgi.NumTags( h ) > 0 );
    const char *tag = cgi.Tag_NameForNum( h, 0 );
    CHECK( tag && cgi.Tag_NumForName( h, tag ) == 0 );
    refEntity_t ent;
    ResetBones( ent );
    const orientation_t plain = cgi.Tag_Orientation( h, 0, 0, 0, 1.0f, ent.bone_tag, ent.bone_quat );
    const orientation_t ex = cgi.Tag_OrientationEx( h, 0, 0, 0, 1.0f, ent.bone_tag, ent.bone_quat, 0, 0, 0.0f, qtrue,
                                                    qfalse, 0, 0, 0, 0, 0.0f );
    const orientation_t named = cgi.Tag_NamedOrientation( h, 0, 0, 1.0f, tag ? tag : "", ent.bone_tag, ent.bone_quat );
    const orientation_t lerped = cgi.Tag_LerpedOrientation( h, &ent, 0 );
    CHECK( Near( plain, ex ) );
    CHECK( Near( plain, named ) );
    CHECK( Near( plain, lerped ) );

    // this model's aliases
    CHECK( cgi.TIKI_Alias_Add( h, "fc_exercise", "sound/null.wav", "" ) );
    const char *found = cgi.TIKI_Alias_FindRandom( h, "fc_exercise" );
    CHECK( found && !std::strcmp( found, "sound/null.wav" ) );
    cgi.TIKI_Alias_FindDialog( h, "fc_exercise", 0, 0 );
    cgi.TIKI_Alias_Dump( h );
    cgi.TIKI_Alias_Clear( h );
    CHECK( !cgi.TIKI_Alias_FindRandom( h, "fc_exercise" ) );

    // the global list, cleared last
    CHECK( cgi.Alias_Add( "fc_exercise", "sound/null.wav", "" ) );
    found = cgi.Alias_FindRandom( "fc_exercise" );
    CHECK( found && !std::strcmp( found, "sound/null.wav" ) );
    cgi.Alias_Dump();
    cgi.Alias_Clear();
    CHECK( !cgi.Alias_FindRandom( "fc_exercise" ) );

    cgi.FlushAll();
}

void Done( void )
{
    Com_Printf( "cgimportexercise done %d\n", g_failures );
}

} // namespace

extern "C" {

void FC_CGameExerciseCommand( void )
{
    const clientGameImport_t &cgi = Table();
    if ( Cmd_Argc() == 2 && !Q_stricmp( Cmd_Argv( 1 ), "error" ) ) {
        Com_Printf( "cgimportexercise error\n" );
        cgi.Error( ERR_DROP, "cgimportexercise: Error through the import table" );
        return;
    }
    if ( clc.state != CA_ACTIVE || !cls.cgameStarted ) {
        Com_Printf( "cgimportexercise: the client is not active\n" );
        return;
    }
    g_failures = 0;
    Core( cgi );
    Sound( cgi );
    Client( cgi );
    Renderer( cgi );
    Models( cgi );
    g_drawPending = 1; // FC_CGameExerciseDraw finishes in the next frame
}

// Called by the screen after cgame has drawn an active frame: a small scene
// of its own (a light, a debug line, a swipe), then 2D over it.
void FC_CGameExerciseDraw( void )
{
    if ( !g_drawPending ) {
        return;
    }
    g_drawPending                 = 0;
    const clientGameImport_t &cgi = Table();

    refdef_t fd;
    std::memset( &fd, 0, sizeof( fd ) );
    fd.width  = cls.glconfig.vidWidth;
    fd.height = cls.glconfig.vidHeight;
    fd.fov_x  = 90.0f;
    fd.fov_y  = float( 2.0 * RAD2DEG( std::atan( float( fd.height ) / float( fd.width ) ) ) );
    VectorCopy( cl.snap.ps.origin, fd.vieworg );
    fd.vieworg[ 2 ] += float( cl.snap.ps.viewheight );
    AnglesToAxis( cl.viewangles, fd.viewaxis );
    fd.time = cl.serverTime;

    vec3_t ahead, side;
    VectorMA( fd.vieworg, 64.0f, fd.viewaxis[ 0 ], ahead );
    VectorMA( ahead, 16.0f, fd.viewaxis[ 1 ], side );

    cgi.R_ClearScene();
    cgi.R_AddLightToScene( ahead, 200.0f, 1.0f, 1.0f, 1.0f, 0 );
    cgi.R_DebugLine( ahead, side, 1.0f, 0.0f, 0.0f, 1.0f );
    const float now = float( cl.serverTime ) / 1000.0f;
    cgi.R_SwipeBegin( now, 0.5f, cgi.R_RegisterShader( "white" ) );
    cgi.R_SwipePoint( ahead, side, now );
    cgi.R_SwipePoint( side, ahead, now );
    cgi.R_SwipeEnd();
    cgi.R_GetRenderEntity( 0 );
    cgi.R_RenderScene( &fd );

    static const vec4_t red = { 1.0f, 0.0f, 0.0f, 1.0f };
    cgi.R_SetColor( red );
    cgi.R_DrawBox( 8, 8, 16, 16 );
    cgi.R_DrawStretchPic( 32, 8, 16, 16, 0, 0, 1, 1, 0 );
    cgi.R_SetColor( nullptr );
    Done();
}

} // extern "C"
