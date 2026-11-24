// SPDX-License-Identifier: GPL-2.0-or-later
/*
===========================================================================
Open-F.A.K.K.2 - fakkview: the renderer under test (phase 5).

The engine core with a window and the renderer, and no client or server
game: console commands load a map, place the camera, put models and test
quads in the scene, and take screenshots. Suite T5 drives it with command
scripts, as suite T4 drives fakkded.

  fakkview +set fs_basepath <dir> +r_renderer vulkan|metal
           +viewmap training +viewpos 0 0 64 0 90 0 +wait 2 +screenshot t1 +quit

Commands (see Fakkview_Init):
  viewmap <name>                  load maps/<name>.bsp (the world only)
  viewunmap                       drop the world
  viewpos <x> <y> <z> <pitch> <yaw> <roll>
  viewfov <fov_x>                 horizontal field of view in degrees (90)
  viewtime <ms>                   the scene time shaders animate from
  viewmodel <tik> <x> <y> <z> <yaw> [anim] [time]   add a model; viewmodel clear
  viewquad <shader> <x> <y> <w> <h>   a 2D test quad; viewquad clear
  viewflythrough <seconds>        move the camera through the map's spawn points
  frames <n>                      draw n frames, then carry on with the script
  viewstats                       print the number of frames drawn
  shotpath                        print where screenshots are written

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later.
===========================================================================
*/
#include "../../engine/qcommon/q_shared.h"
#include "../../engine/qcommon/qcommon.h"
#include "../../engine/sys/sys_local.h"
#include "../../engine/client/cl_renderer.h"

#include <SDL3/SDL.h>

#define MAX_VIEW_MODELS 64
#define MAX_VIEW_QUADS  64

typedef struct {
	qhandle_t handle;
	vec3_t    origin;
	float     yaw;
	int       anim;
	float     time;
	char      name[MAX_QPATH];
} viewModel_t;

typedef struct {
	qhandle_t shader;
	float     x, y, w, h;
} viewQuad_t;

static struct {
	qboolean    started;
	qboolean    worldLoaded;
	char        mapName[MAX_QPATH];
	vec3_t      origin;
	vec3_t      angles;
	float       fov;
	int         time;
	qboolean    timeFixed;
	int         numModels;
	viewModel_t models[MAX_VIEW_MODELS];
	int         numQuads;
	viewQuad_t  quads[MAX_VIEW_QUADS];
	int         framesLeft;
	int         frameCount;
} fv;

static cvar_t *r_renderer;

void SmokeClient_Init( void ); // tools/sdlsmoke/client_seam.c: the client cvars the SDL input code reads

static rbKind_t Fakkview_BackEnd( void )
{
	if ( !Q_stricmp( r_renderer->string, "metal" ) ) {
		return RB_METAL;
	}
	return RB_VULKAN;
}

// --- commands ---------------------------------------------------------------------

static void Fakkview_ViewMap_f( void )
{
	char name[MAX_QPATH];

	if ( Cmd_Argc() != 2 ) {
		Com_Printf( "usage: viewmap <name>\n" );
		return;
	}
	if ( !re ) {
		return;
	}
	if ( fv.worldLoaded ) {
		// A new world needs a fresh registration, as a level change does.
		CLR_Shutdown( REF_KEEP_WINDOW );
		Hunk_Clear();
		{
			glconfig_t config;
			Com_Memset( &config, 0, sizeof( config ) );
			re->BeginRegistration( &config );
		}
		fv.numModels  = 0;
		fv.numQuads   = 0;
		fv.worldLoaded = qfalse;
	}
	Com_sprintf( name, sizeof( name ), "maps/%s.bsp", Cmd_Argv( 1 ) );
	re->LoadWorld( name );
	re->EndRegistration();
	Q_strncpyz( fv.mapName, Cmd_Argv( 1 ), sizeof( fv.mapName ) );
	fv.worldLoaded = qtrue;
	Com_Printf( "viewmap: %s loaded\n", name );
}

static void Fakkview_ViewUnmap_f( void )
{
	glconfig_t config;

	if ( !re ) {
		return;
	}
	CLR_Shutdown( REF_KEEP_WINDOW );
	Hunk_Clear();
	Com_Memset( &config, 0, sizeof( config ) );
	re->BeginRegistration( &config );
	fv.numModels   = 0;
	fv.numQuads    = 0;
	fv.worldLoaded = qfalse;
	fv.mapName[0]  = 0;
}

static void Fakkview_ViewPos_f( void )
{
	int i;

	if ( Cmd_Argc() < 4 ) {
		Com_Printf( "usage: viewpos <x> <y> <z> [pitch yaw roll]\n" );
		return;
	}
	for ( i = 0; i < 3; i++ ) {
		fv.origin[i] = (float)atof( Cmd_Argv( 1 + i ) );
		fv.angles[i] = Cmd_Argc() > 4 + i ? (float)atof( Cmd_Argv( 4 + i ) ) : 0.0f;
	}
}

static void Fakkview_ViewFov_f( void )
{
	if ( Cmd_Argc() == 2 ) {
		fv.fov = (float)atof( Cmd_Argv( 1 ) );
	}
	Com_Printf( "viewfov %g\n", (double)fv.fov );
}

static void Fakkview_ViewTime_f( void )
{
	if ( Cmd_Argc() == 2 ) {
		fv.time      = atoi( Cmd_Argv( 1 ) );
		fv.timeFixed = qtrue;
	} else {
		fv.timeFixed = qfalse;
	}
}

static void Fakkview_ViewModel_f( void )
{
	viewModel_t *m;

	if ( Cmd_Argc() == 2 && !Q_stricmp( Cmd_Argv( 1 ), "clear" ) ) {
		fv.numModels = 0;
		return;
	}
	if ( Cmd_Argc() < 6 ) {
		Com_Printf( "usage: viewmodel <tik> <x> <y> <z> <yaw> [anim] [time]; viewmodel clear\n" );
		return;
	}
	if ( !re || fv.numModels >= MAX_VIEW_MODELS ) {
		return;
	}
	m = &fv.models[fv.numModels];
	Q_strncpyz( m->name, Cmd_Argv( 1 ), sizeof( m->name ) );
	m->handle    = re->RegisterModel( m->name );
	m->origin[0] = (float)atof( Cmd_Argv( 2 ) );
	m->origin[1] = (float)atof( Cmd_Argv( 3 ) );
	m->origin[2] = (float)atof( Cmd_Argv( 4 ) );
	m->yaw       = (float)atof( Cmd_Argv( 5 ) );
	m->anim      = Cmd_Argc() > 6 ? atoi( Cmd_Argv( 6 ) ) : 0;
	m->time      = Cmd_Argc() > 7 ? (float)atof( Cmd_Argv( 7 ) ) : 0.0f;
	if ( !m->handle ) {
		Com_Printf( "viewmodel: %s did not load\n", m->name );
		return;
	}
	fv.numModels++;
}

static void Fakkview_ViewQuad_f( void )
{
	viewQuad_t *q;

	if ( Cmd_Argc() == 2 && !Q_stricmp( Cmd_Argv( 1 ), "clear" ) ) {
		fv.numQuads = 0;
		return;
	}
	if ( Cmd_Argc() != 6 ) {
		Com_Printf( "usage: viewquad <shader> <x> <y> <w> <h>; viewquad clear\n" );
		return;
	}
	if ( !re || fv.numQuads >= MAX_VIEW_QUADS ) {
		return;
	}
	q         = &fv.quads[fv.numQuads++];
	q->shader = re->RegisterShaderNoMip( Cmd_Argv( 1 ) );
	q->x      = (float)atof( Cmd_Argv( 2 ) );
	q->y      = (float)atof( Cmd_Argv( 3 ) );
	q->w      = (float)atof( Cmd_Argv( 4 ) );
	q->h      = (float)atof( Cmd_Argv( 5 ) );
}

static void Fakkview_ViewStats_f( void )
{
	Com_Printf( "viewstats frames %d map %s\n", fv.frameCount, fv.mapName[0] ? fv.mapName : "-" );
}

// Holds the rest of the command buffer until n frames have been drawn.
// (The engine's own "wait" counts milliseconds, and the command buffer runs
// several times inside one Com_Frame, so it cannot count drawn frames.)
extern int cmd_wait; // engine/qcommon/cmd.c

static void Fakkview_Frames_f( void )
{
	fv.framesLeft = Cmd_Argc() == 2 ? atoi( Cmd_Argv( 1 ) ) : 1;
	if ( fv.framesLeft > 0 ) {
		cmd_wait = 0x7fffffff;
	}
}

// --- drawing ------------------------------------------------------------------------

static void Fakkview_AddModels( int time )
{
	int i;

	for ( i = 0; i < fv.numModels; i++ ) {
		const viewModel_t *m = &fv.models[i];
		refEntity_t        ent;
		vec3_t             angles;

		Com_Memset( &ent, 0, sizeof( ent ) );
		ent.reType = RT_MODEL;
		ent.hModel = m->handle;
		VectorCopy( m->origin, ent.origin );
		VectorCopy( m->origin, ent.oldorigin );
		VectorCopy( m->origin, ent.lightingOrigin );
		VectorSet( angles, 0, m->yaw, 0 );
		AnglesToAxis( angles, ent.axis );
		ent.scale          = 1.0f;
		ent.anim           = m->anim;
		ent.oldanim        = m->anim;
		ent.frame          = (short)( m->time * 20.0f ); // TIKI frames are indexed; the renderer reads the time
		ent.oldframe       = ent.frame;
		ent.entityNumber   = i;
		ent.shaderRGBA[0]  = ent.shaderRGBA[1] = ent.shaderRGBA[2] = ent.shaderRGBA[3] = 255;
		ent.shaderTime     = 0;
		ent.renderfx       = RF_LIGHTING_ORIGIN;
		Com_Memset( ent.surfaces, 0, sizeof( ent.surfaces ) );
		(void)time;
		re->AddRefEntityToScene( &ent );
	}
}

static void Fakkview_Draw( void )
{
	refdef_t rd;
	int      width, height, i;

	if ( !re ) {
		return;
	}
	re->BeginFrame( STEREO_CENTER );
	{
		const glconfig_t *config = re->GetConfig();
		width  = config->vidWidth;
		height = config->vidHeight;
	}
	if ( fv.worldLoaded ) {
		re->ClearScene();
		Fakkview_AddModels( fv.time );
		Com_Memset( &rd, 0, sizeof( rd ) );
		rd.x      = 0;
		rd.y      = 0;
		rd.width  = width;
		rd.height = height;
		rd.fov_x  = fv.fov;
		rd.fov_y  = (float)( atan2( (double)height, (double)width / tan( (double)fv.fov / 360.0 * M_PI ) ) * 360.0 / M_PI );
		VectorCopy( fv.origin, rd.vieworg );
		AnglesToAxis( fv.angles, rd.viewaxis );
		rd.time = fv.time;
		Com_Memset( rd.areamask, 0, sizeof( rd.areamask ) );
		rd.farplane_distance = 0;
		re->RenderScene( &rd );
	}
	for ( i = 0; i < fv.numQuads; i++ ) {
		const viewQuad_t *q = &fv.quads[i];
		re->SetColor( NULL );
		re->DrawStretchPic( q->x, q->y, q->w, q->h, 0, 0, 1, 1, q->shader );
	}
	re->EndFrame( NULL, NULL );
	fv.frameCount++;
}

// --- engine hooks -------------------------------------------------------------------

static void Fakkview_Init( void )
{
	SmokeClient_Init();
	r_renderer = Cvar_Get( "r_renderer", "vulkan", CVAR_ARCHIVE | CVAR_LATCH );
	fv.fov     = 90.0f;

	Cmd_AddCommand( "viewmap", Fakkview_ViewMap_f );
	Cmd_AddCommand( "viewunmap", Fakkview_ViewUnmap_f );
	Cmd_AddCommand( "viewpos", Fakkview_ViewPos_f );
	Cmd_AddCommand( "viewfov", Fakkview_ViewFov_f );
	Cmd_AddCommand( "viewtime", Fakkview_ViewTime_f );
	Cmd_AddCommand( "viewmodel", Fakkview_ViewModel_f );
	Cmd_AddCommand( "viewquad", Fakkview_ViewQuad_f );
	Cmd_AddCommand( "frames", Fakkview_Frames_f );
	Cmd_AddCommand( "viewstats", Fakkview_ViewStats_f );

	if ( !CLR_Start( Fakkview_BackEnd() ) ) {
		Com_Error( ERR_FATAL, "fakkview: the renderer did not start" );
	}
	fv.started = qtrue;
}

static void Fakkview_Frame( void )
{
	SDL_Event e;

	while ( SDL_PollEvent( &e ) ) {
		if ( e.type == SDL_EVENT_QUIT ) {
			Cbuf_AddText( "quit\n" );
		}
	}
	if ( !fv.timeFixed ) {
		fv.time = Sys_Milliseconds();
	}
	Fakkview_Draw();
	if ( fv.framesLeft > 0 && --fv.framesLeft == 0 ) {
		cmd_wait = 0; // release the script
	}
}

static void Fakkview_Exit( void )
{
	if ( fv.started ) {
		CLR_Shutdown( REF_DESTROY_WINDOW );
		fv.started = qfalse;
	}
}

int main( int argc, char **argv )
{
	sys_initHook  = Fakkview_Init;
	sys_frameHook = Fakkview_Frame;
	sys_exitHook  = Fakkview_Exit;
	return Sys_Main( argc, argv );
}
