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
  viewsky [auto|off|x y z [p y r]] the sky portal camera (auto: the map's sky origin)
  viewentities                    add the map's TIKI models (first frame, no game)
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

#define MAX_VIEW_MODELS 512
#define MAX_VIEW_QUADS  64

typedef struct {
	qhandle_t handle;
	vec3_t    origin;
	vec3_t    angles;
	float     scale;
	int       anim;
	float     time;
	qboolean  fromMap;		// spawned by viewentities, re-tested for the sky each frame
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
	qboolean    skyPortal;		// a sky camera is set (viewsky)
	vec3_t      skyOrigin;
	vec3_t      skyAngles;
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
		fv.skyPortal  = qfalse;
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
	VectorSet( m->angles, 0, (float)atof( Cmd_Argv( 5 ) ), 0 );
	m->scale     = 1.0f;
	m->fromMap   = qfalse;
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

// --- the map's own entities, as the game would show them ---------------------

typedef struct {
	char classname[64];
	char model[MAX_QPATH];
	char script[256];
	vec3_t origin, angles;
	float scale;
	qboolean hasOrigin;
} mapEntity_t;

// Reads the next { } block of the entity string; qfalse at the end.
static qboolean Fakkview_NextEntity( mapEntity_t *e )
{
	char key[MAX_TOKEN_CHARS], value[MAX_TOKEN_CHARS];

	Com_Memset( e, 0, sizeof( *e ) );
	e->scale = 1.0f;
	if ( !re->GetEntityToken( key, sizeof( key ) ) || key[0] != '{' ) {
		return qfalse;
	}
	for ( ;; ) {
		if ( !re->GetEntityToken( key, sizeof( key ) ) || key[0] == '}' ) {
			return qtrue;
		}
		if ( !re->GetEntityToken( value, sizeof( value ) ) ) {
			return qfalse;
		}
		if ( !Q_stricmp( key, "classname" ) ) {
			Q_strncpyz( e->classname, value, sizeof( e->classname ) );
		} else if ( !Q_stricmp( key, "model" ) ) {
			Q_strncpyz( e->model, value, sizeof( e->model ) );
		} else if ( !Q_stricmp( key, "script" ) ) {
			Q_strncpyz( e->script, value, sizeof( e->script ) );
		} else if ( !Q_stricmp( key, "origin" ) ) {
			e->hasOrigin = sscanf( value, "%f %f %f", &e->origin[0], &e->origin[1], &e->origin[2] ) == 3;
		} else if ( !Q_stricmp( key, "angle" ) ) {
			e->angles[1] = (float)atof( value );
		} else if ( !Q_stricmp( key, "angles" ) ) {
			sscanf( value, "%f %f %f", &e->angles[0], &e->angles[1], &e->angles[2] );
		} else if ( !Q_stricmp( key, "scale" ) ) {
			e->scale = (float)atof( value );
		}
	}
}

// viewsky [auto | off | x y z [pitch yaw roll]]: the sky portal camera.
// auto finds the map's sky origin: a script_skyorigin, or an entity whose
// script sets "rendereffects +skyorigin" (what the game does).
static void Fakkview_ViewSky_f( void )
{
	mapEntity_t e;

	if ( Cmd_Argc() >= 4 ) {
		fv.skyOrigin[0] = (float)atof( Cmd_Argv( 1 ) );
		fv.skyOrigin[1] = (float)atof( Cmd_Argv( 2 ) );
		fv.skyOrigin[2] = (float)atof( Cmd_Argv( 3 ) );
		VectorClear( fv.skyAngles );
		if ( Cmd_Argc() >= 7 ) {
			fv.skyAngles[0] = (float)atof( Cmd_Argv( 4 ) );
			fv.skyAngles[1] = (float)atof( Cmd_Argv( 5 ) );
			fv.skyAngles[2] = (float)atof( Cmd_Argv( 6 ) );
		}
		fv.skyPortal = qtrue;
		return;
	}
	if ( Cmd_Argc() == 2 && !Q_stricmp( Cmd_Argv( 1 ), "off" ) ) {
		fv.skyPortal = qfalse;
		return;
	}
	if ( !re || !fv.worldLoaded ) {
		return;
	}
	fv.skyPortal = qfalse;
	while ( Fakkview_NextEntity( &e ) ) {
		if ( e.hasOrigin && ( !Q_stricmp( e.classname, "script_skyorigin" ) || Q_stristr( e.script, "+skyorigin" ) ) ) {
			VectorCopy( e.origin, fv.skyOrigin );
			VectorCopy( e.angles, fv.skyAngles );
			fv.skyPortal = qtrue;
		}
	}
	if ( fv.skyPortal ) {
		Com_Printf( "viewsky %g %g %g\n", (double)fv.skyOrigin[0], (double)fv.skyOrigin[1], (double)fv.skyOrigin[2] );
	} else {
		Com_Printf( "viewsky: the map has no sky origin\n" );
	}
}

// viewentities: every entity of the map with a TIKI model, standing in its
// first animation's first frame. Not the game: nothing moves or thinks.
static void Fakkview_ViewEntities_f( void )
{
	mapEntity_t e;
	int         added = 0;

	if ( !re || !fv.worldLoaded ) {
		return;
	}
	while ( Fakkview_NextEntity( &e ) ) {
		viewModel_t *m;
		const char  *ext = COM_GetExtension( e.model );

		if ( !e.hasOrigin || Q_stricmp( ext, "tik" ) || fv.numModels >= MAX_VIEW_MODELS ) {
			continue;
		}
		m = &fv.models[fv.numModels];
		Com_sprintf( m->name, sizeof( m->name ), "models/%s", e.model );
		m->handle = re->RegisterModel( m->name );
		if ( !m->handle ) {
			Q_strncpyz( m->name, e.model, sizeof( m->name ) );
			m->handle = re->RegisterModel( m->name );
		}
		if ( !m->handle ) {
			continue;
		}
		VectorCopy( e.origin, m->origin );
		VectorCopy( e.angles, m->angles );
		m->scale   = e.scale > 0 ? e.scale : 1.0f;
		m->anim    = 0;
		m->time    = 0;
		m->fromMap = qtrue;
		fv.numModels++;
		added++;
	}
	Com_Printf( "viewentities: %d models\n", added );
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
		VectorCopy( m->angles, angles );
		AnglesToAxis( angles, ent.axis );
		ent.scale          = m->scale;
		ent.anim           = m->anim;
		ent.oldanim        = m->anim;
		ent.frame          = (short)( m->time * 20.0f ); // TIKI frames are indexed; the renderer reads the time
		ent.oldframe       = ent.frame;
		ent.entityNumber   = i;
		ent.shaderRGBA[0]  = ent.shaderRGBA[1] = ent.shaderRGBA[2] = ent.shaderRGBA[3] = 255;
		ent.shaderTime     = 0;
		ent.renderfx       = RF_LIGHTING_ORIGIN;
		// what the server does (sv_snapshot.c): seen from the sky origin and
		// not from the view, an entity is drawn in the sky portal only
		if ( fv.skyPortal && re->inPVS( fv.skyOrigin, m->origin ) && !re->inPVS( fv.origin, m->origin ) ) {
			ent.renderfx |= RF_SKYENTITY;
		}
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
		if ( fv.skyPortal ) {
			rd.sky_portal = qtrue;
			rd.sky_alpha  = 1.0f;
			VectorCopy( fv.skyOrigin, rd.sky_origin );
			AnglesToAxis( fv.skyAngles, rd.sky_axis );
		}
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
	Cmd_AddCommand( "viewsky", Fakkview_ViewSky_f );
	Cmd_AddCommand( "viewentities", Fakkview_ViewEntities_f );

	// Metal where asked for and built; Vulkan otherwise (chunk 5.15)
	if ( !CLR_Start( Fakkview_BackEnd() ) && ( Fakkview_BackEnd() == RB_VULKAN || !CLR_Start( RB_VULKAN ) ) ) {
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
