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
  viewquad <shader> <x> <y> <w> <h>   a test quad over that part of the screen (render pixels;
                                  with a map, a polygon in front of the camera); viewquad clear
  viewspawn [n]                   the camera at the map's nth player start, at eye height
  viewflythrough <seconds> [warmup]   move the camera through the map's spawn points and
                                  path nodes in real time, then print frame statistics
  viewpoint <n> [count]           the camera at the nth point of that path (or the nth of
                                  count points spread along it), facing the next
  viewbench <seconds> [warmup]    draw from the current camera as fast as possible, then
                                  print frame statistics
  viewwindow <w> <h> [fullscreen] resize the window (points), or switch to fullscreen
  vid_restart                     restart the renderer on r_renderer, keeping the scene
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
#include "../../engine/sdl/sdl_window.h"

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
	qboolean    skyAuto;		// viewsky auto was asked for (redone after vid_restart)
	float       farplane;		// the map's distance fog (worldspawn farplane), 0 for none
	vec3_t      farplaneColor;
	qboolean    farplaneCull;
	qboolean    entitiesShown;	// viewentities was asked for (redone after vid_restart)

	// viewflythrough and viewbench: a timed run with frame statistics
	int         runKind;		// 0 none, 1 fly-through, 2 bench
	int64_t     runStart, runLast, runLength, runWarmup;	// nanoseconds
	int         runFrames;
	double      runMaxMs;
	int         numPath;
	vec3_t      path[256];
} fv;

static cvar_t *r_renderer;
extern int     cmd_wait; // engine/qcommon/cmd.c: holds the command buffer

void SmokeClient_Init( void ); // tools/sdlsmoke/client_seam.c: the client cvars the SDL input code reads

static rbKind_t Fakkview_BackEnd( void )
{
	if ( !Q_stricmp( r_renderer->string, "metal" ) ) {
		return RB_METAL;
	}
	return RB_VULKAN;
}

// Metal where asked for and built; Vulkan otherwise (chunk 5.15)
static qboolean Fakkview_StartRenderer( void )
{
	if ( CLR_Start( Fakkview_BackEnd() ) ) {
		return qtrue;
	}
	if ( Fakkview_BackEnd() == RB_METAL ) {
		Com_Printf( "r_renderer metal: Metal did not start, falling back to Vulkan\n" );
		return CLR_Start( RB_VULKAN );
	}
	return qfalse;
}

// --- commands ---------------------------------------------------------------------

static void Fakkview_ReadWorldspawn( void );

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
	Fakkview_ReadWorldspawn();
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
	m->anim      = 0;
	m->time      = Cmd_Argc() > 7 ? (float)atof( Cmd_Argv( 7 ) ) : 0.0f;
	if ( !m->handle ) {
		Com_Printf( "viewmodel: %s did not load\n", m->name );
		return;
	}
	if ( Cmd_Argc() > 6 ) {
		// the animation: a number, an alias, or "auto" (the first with at
		// least 10 frames, else the longest); with an alias or auto, time
		// is a fraction of the animation, 0 to 1
		const char *a = Cmd_Argv( 6 );
		if ( a[0] >= '0' && a[0] <= '9' ) {
			m->anim = atoi( a );
		} else {
			int i, frames, best = 0, bestFrames = 0, chosen = -1;
			if ( !Q_stricmp( a, "auto" ) ) {
				for ( i = 0; ( frames = re->ModelAnimNumFrames( m->handle, i ) ) >= 0; i++ ) {
					if ( frames >= 10 ) {
						chosen = i;
						break;
					}
					if ( frames > bestFrames ) {
						bestFrames = frames;
						best = i;
					}
				}
				m->anim = chosen >= 0 ? chosen : best;
			} else {
				m->anim = re->ModelAnimNumForName( m->handle, a );
				if ( m->anim < 0 ) {
					Com_Printf( "viewmodel: %s has no animation %s\n", m->name, a );
					m->anim = 0;
				}
			}
			frames  = re->ModelAnimNumFrames( m->handle, m->anim );
			m->time = ( frames > 1 ? m->time * (float)( frames - 1 ) : 0.0f ) / 20.0f; // a frame, as a time at 20 fps
			Com_DPrintf( "viewmodel %s anim %d frame %d of %d\n", m->name, m->anim, (int)( m->time * 20.0f ), frames );
		}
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
	float farplane;
	vec3_t farplaneColor;
	qboolean farplaneCull;
} mapEntity_t;

// Reads the next { } block of the entity string; qfalse at the end.
static qboolean Fakkview_NextEntity( mapEntity_t *e )
{
	char key[MAX_TOKEN_CHARS], value[MAX_TOKEN_CHARS];

	Com_Memset( e, 0, sizeof( *e ) );
	e->scale = 1.0f;
	e->farplaneCull = qtrue; // worldspawn: "whether or not the far plane should cull, default is yes"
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
		} else if ( !Q_stricmp( key, "farplane" ) ) {
			e->farplane = (float)atof( value );
		} else if ( !Q_stricmp( key, "farplane_color" ) ) {
			sscanf( value, "%f %f %f", &e->farplaneColor[0], &e->farplaneColor[1], &e->farplaneColor[2] );
		} else if ( !Q_stricmp( key, "farplane_cull" ) ) {
			e->farplaneCull = atoi( value ) ? qtrue : qfalse;
		}
	}
}

// The map's distance fog, from its worldspawn, as the game sends it to the
// client game (worldspawn.cpp, cg_view.c).
static void Fakkview_ReadWorldspawn( void )
{
	mapEntity_t e;

	fv.farplane = 0;
	VectorClear( fv.farplaneColor );
	fv.farplaneCull = qtrue;
	while ( Fakkview_NextEntity( &e ) ) {
		if ( !Q_stricmp( e.classname, "worldspawn" ) ) {
			fv.farplane     = e.farplane;
			VectorCopy( e.farplaneColor, fv.farplaneColor );
			fv.farplaneCull = e.farplaneCull;
		}
	}
	if ( fv.farplane > 0 ) {
		Com_Printf( "farplane %g color %g %g %g cull %d\n", (double)fv.farplane, (double)fv.farplaneColor[0],
			(double)fv.farplaneColor[1], (double)fv.farplaneColor[2], fv.farplaneCull );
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
		fv.skyAuto   = qfalse;
		return;
	}
	fv.skyAuto = qtrue;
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
	fv.entitiesShown = qtrue;
	re->EndRegistration(); // their pipelines too, as a level load's registration ends
	Com_Printf( "viewentities: %d models\n", added );
}

#define FAKKVIEW_EYE_HEIGHT 64.0f

// viewspawn [n]: the camera where the player would start, looking the way
// the start faces.
static void Fakkview_ViewSpawn_f( void )
{
	mapEntity_t e;
	int         want = Cmd_Argc() > 1 ? atoi( Cmd_Argv( 1 ) ) : 0, n = 0;

	if ( !re || !fv.worldLoaded ) {
		return;
	}
	qboolean    found = qfalse;

	// read to the end of the entity string, so the next reader starts at its top
	while ( Fakkview_NextEntity( &e ) ) {
		if ( e.hasOrigin && !Q_stricmpn( e.classname, "info_player", 11 ) && n++ == want ) {
			VectorCopy( e.origin, fv.origin );
			fv.origin[2] += FAKKVIEW_EYE_HEIGHT;
			VectorSet( fv.angles, 0, e.angles[1], 0 );
			found = qtrue;
		}
	}
	if ( found ) {
		Com_Printf( "viewspawn %g %g %g %g\n", (double)fv.origin[0], (double)fv.origin[1], (double)fv.origin[2],
			(double)fv.angles[1] );
	} else {
		Com_Printf( "viewspawn: the map has %d player starts\n", n );
	}
}

static int64_t Fakkview_Now( void )
{
	return (int64_t)SDL_GetTicksNS();
}

static void Fakkview_StartRun( int kind, const char *usage )
{
	if ( Cmd_Argc() < 2 ) {
		Com_Printf( "usage: %s\n", usage );
		return;
	}
	fv.runKind   = kind;
	fv.runLength = (int64_t)( atof( Cmd_Argv( 1 ) ) * 1e9 );
	fv.runWarmup = Cmd_Argc() > 2 ? (int64_t)( atof( Cmd_Argv( 2 ) ) * 1e9 ) : 0;
	fv.runStart  = Fakkview_Now();
	fv.runLast   = fv.runStart;
	fv.runFrames = 0;
	fv.runMaxMs  = 0;
	cmd_wait     = 0x7fffffff; // hold the script until the run ends
}

// viewflythrough <seconds> [warmup]: the camera visits the player starts and
// the path nodes in the order the map lists them (its spawn points alone
// when it has no path nodes), at eye height, facing where it goes.
// The camera path: the player starts and the path nodes, in map order, at
// eye height (the spawn points alone when there are no path nodes).
static void Fakkview_BuildPath( void )
{
	mapEntity_t e;

	fv.numPath = 0;
	// read to the end of the entity string, so the next reader starts at its top
	while ( Fakkview_NextEntity( &e ) ) {
		if ( fv.numPath < (int)ARRAY_LEN( fv.path ) && e.hasOrigin
			&& ( !Q_stricmpn( e.classname, "info_player", 11 ) || !Q_stricmpn( e.classname, "info_pathnode", 13 ) ) ) {
			VectorCopy( e.origin, fv.path[fv.numPath] );
			fv.path[fv.numPath][2] += FAKKVIEW_EYE_HEIGHT;
			fv.numPath++;
		}
	}
	if ( fv.numPath == 0 ) {
		VectorCopy( fv.origin, fv.path[0] );
		fv.numPath = 1;
	}
}

static void Fakkview_ViewFlythrough_f( void )
{
	if ( !re || !fv.worldLoaded ) {
		return;
	}
	Fakkview_BuildPath();
	Fakkview_StartRun( 1, "viewflythrough <seconds> [warmup]" );
}

// viewpoint <n> [count]: the camera at a point of the camera path, facing
// the next one. With count, the nth of count points spread evenly along the
// path (suite T5.5 views a level from count places).
static void Fakkview_ViewPoint_f( void )
{
	int    n, count, i, next;
	vec3_t dir;

	if ( !re || !fv.worldLoaded || Cmd_Argc() < 2 ) {
		return;
	}
	Fakkview_BuildPath();
	n     = atoi( Cmd_Argv( 1 ) );
	count = Cmd_Argc() > 2 ? atoi( Cmd_Argv( 2 ) ) : 0;
	i     = count > 0 ? (int)( (long long)n * fv.numPath / count ) : n;
	i     = i % fv.numPath;
	next  = ( i + 1 ) % fv.numPath;
	VectorCopy( fv.path[i], fv.origin );
	VectorSubtract( fv.path[next], fv.path[i], dir );
	if ( VectorLength( dir ) > 1.0f ) {
		vectoangles( dir, fv.angles );
		fv.angles[0] = 0;
		fv.angles[2] = 0;
	}
	Com_Printf( "viewpoint %d of %d: %g %g %g %g\n", i, fv.numPath, (double)fv.origin[0], (double)fv.origin[1],
		(double)fv.origin[2], (double)fv.angles[1] );
}

static void Fakkview_ViewBench_f( void )
{
	Fakkview_StartRun( 2, "viewbench <seconds> [warmup]" );
}

// Places the fly-through camera at time t in [0, 1].
static void Fakkview_FlyCamera( double t )
{
	double    at;
	int       i;
	vec3_t    dir;
	const int last = fv.numPath - 1;

	if ( last <= 0 ) {
		VectorCopy( fv.path[0], fv.origin );
		return;
	}
	at = t * last;
	i  = (int)at;
	if ( i >= last ) {
		i = last - 1;
	}
	at -= i;
	fv.origin[0] = fv.path[i][0] + ( fv.path[i + 1][0] - fv.path[i][0] ) * (float)at;
	fv.origin[1] = fv.path[i][1] + ( fv.path[i + 1][1] - fv.path[i][1] ) * (float)at;
	fv.origin[2] = fv.path[i][2] + ( fv.path[i + 1][2] - fv.path[i][2] ) * (float)at;
	VectorSubtract( fv.path[i + 1], fv.path[i], dir );
	if ( VectorLength( dir ) > 1.0f ) {
		vectoangles( dir, fv.angles );
		fv.angles[0] = 0;
		fv.angles[2] = 0;
	}
}

// After each drawn frame of a run: the frame time, and the end of the run.
static void Fakkview_RunFrame( void )
{
	const int64_t now     = Fakkview_Now();
	const int64_t elapsed = now - fv.runStart;
	const double  ms      = (double)( now - fv.runLast ) / 1e6;

	fv.runLast = now;
	if ( elapsed > fv.runWarmup ) {
		fv.runFrames++;
		if ( ms > fv.runMaxMs ) {
			fv.runMaxMs = ms;
		}
	}
	if ( elapsed >= fv.runLength + fv.runWarmup ) {
		const double seconds = (double)( elapsed - fv.runWarmup ) / 1e9;
		Com_Printf( "%s frames %d seconds %.2f avg_fps %.1f max_ms %.2f\n",
			fv.runKind == 1 ? "viewflythrough" : "viewbench", fv.runFrames, seconds,
			seconds > 0 ? fv.runFrames / seconds : 0.0, fv.runMaxMs );
		fv.runKind = 0;
		cmd_wait   = 0;
		return;
	}
	if ( fv.runKind == 1 ) {
		double t = (double)( elapsed - fv.runWarmup ) / (double)fv.runLength;
		Fakkview_FlyCamera( t < 0 ? 0 : t );
	}
}

// viewwindow <w> <h> [fullscreen]: what a player does to the window
// (suite T5.12). The renderer follows the drawable size by itself.
static void Fakkview_ViewWindow_f( void )
{
	SDL_Window *window = SDLW_Window();
	int         w, h, pw, ph;

	if ( !window || Cmd_Argc() < 3 ) {
		Com_Printf( "usage: viewwindow <w> <h> [fullscreen]\n" );
		return;
	}
	if ( Cmd_Argc() > 3 && atoi( Cmd_Argv( 3 ) ) ) {
		SDL_SetWindowFullscreen( window, true );
	} else {
		SDL_SetWindowFullscreen( window, false );
		SDL_SyncWindow( window );
		SDL_SetWindowSize( window, atoi( Cmd_Argv( 1 ) ), atoi( Cmd_Argv( 2 ) ) );
	}
	SDL_SyncWindow( window );
	SDL_GetWindowSize( window, &w, &h );
	SDL_GetWindowSizeInPixels( window, &pw, &ph );
	Com_Printf( "viewwindow %dx%d points, %dx%d pixels\n", w, h, pw, ph );
}

// vid_restart: the renderer again, on r_renderer's back end, with the same
// map, camera and scene (the back-end switch, chunk 5.15).
static void Fakkview_VidRestart_f( void )
{
	char      map[MAX_QPATH];
	const int hadWorld = fv.worldLoaded;
	const int hadSky = fv.skyAuto, hadEntities = fv.entitiesShown;
	vec3_t    sky, skyAngles;
	const int skyPortal = fv.skyPortal;

	Q_strncpyz( map, fv.mapName, sizeof( map ) );
	VectorCopy( fv.skyOrigin, sky );
	VectorCopy( fv.skyAngles, skyAngles );
	Cvar_Get( "r_renderer", "vulkan", CVAR_ARCHIVE | CVAR_LATCH );
	Cvar_Set( "r_renderer", Cvar_VariableString( "r_renderer" ) ); // apply a latched value

	CLR_Shutdown( REF_DESTROY_WINDOW );
	Hunk_Clear();
	fv.worldLoaded = qfalse;
	fv.numModels   = 0;
	fv.numQuads    = 0;
	fv.skyPortal   = qfalse;
	if ( !Fakkview_StartRenderer() ) {
		Com_Error( ERR_FATAL, "vid_restart: the renderer did not start" );
	}
	if ( hadWorld ) {
		Cmd_TokenizeString( va( "viewmap %s", map ) );
		Fakkview_ViewMap_f();
		if ( hadEntities ) {
			Fakkview_ViewEntities_f();
		}
		if ( hadSky ) {
			Cmd_TokenizeString( "viewsky auto" );
			Fakkview_ViewSky_f();
		} else if ( skyPortal ) {
			VectorCopy( sky, fv.skyOrigin );
			VectorCopy( skyAngles, fv.skyAngles );
			fv.skyPortal = qtrue;
		}
	}
}

// Holds the rest of the command buffer until n frames have been drawn.
// (The engine's own "wait" counts milliseconds, and the command buffer runs
// several times inside one Com_Frame, so it cannot count drawn frames.)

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
		ent.crossblend_lerp       = -1.0f; // no cross-blend, as the client game says it (cg_modelanim.c)
		ent.torso_crossblend_lerp = -1.0f;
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

// With a world loaded, viewquad's quads are polygons just in front of the
// camera, covering the same part of the screen: they are drawn at the
// scene's time (viewtime), where 2D pictures use the wall clock.
static void Fakkview_AddQuads( int width, int height )
{
	const float dist = 8.0f;
	const float tx   = (float)tan( (double)fv.fov / 360.0 * M_PI );
	const float ty   = tx * (float)height / (float)width;
	vec3_t      axis[3];
	int         i, k;

	AnglesToAxis( fv.angles, axis );
	for ( i = 0; i < fv.numQuads; i++ ) {
		const viewQuad_t *q = &fv.quads[i];
		const float       sx[4] = { q->x, q->x + q->w, q->x + q->w, q->x };
		const float       sy[4] = { q->y, q->y, q->y + q->h, q->y + q->h };
		const float       st[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
		polyVert_t        verts[4];

		for ( k = 0; k < 4; k++ ) {
			// screen x to the left axis (axis[1] points left), screen y down
			const float right = ( 2.0f * sx[k] / (float)width - 1.0f ) * tx * dist;
			const float down  = ( 2.0f * sy[k] / (float)height - 1.0f ) * ty * dist;
			VectorMA( fv.origin, dist, axis[0], verts[k].xyz );
			VectorMA( verts[k].xyz, -right, axis[1], verts[k].xyz );
			VectorMA( verts[k].xyz, -down, axis[2], verts[k].xyz );
			verts[k].st[0]       = st[k][0];
			verts[k].st[1]       = st[k][1];
			verts[k].modulate[0] = verts[k].modulate[1] = verts[k].modulate[2] = verts[k].modulate[3] = 255;
		}
		re->AddPolyToScene( q->shader, 4, verts, 0 );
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
		Fakkview_AddQuads( width, height );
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
		rd.farplane_distance = fv.farplane;
		VectorCopy( fv.farplaneColor, rd.farplane_color );
		rd.farplane_cull = fv.farplaneCull;
		if ( fv.skyPortal ) {
			rd.sky_portal = qtrue;
			rd.sky_alpha  = 1.0f;
			VectorCopy( fv.skyOrigin, rd.sky_origin );
			AnglesToAxis( fv.skyAngles, rd.sky_axis );
		}
		re->RenderScene( &rd );
	}
	if ( !fv.worldLoaded ) {
		for ( i = 0; i < fv.numQuads; i++ ) {
			const viewQuad_t *q = &fv.quads[i];
			re->SetColor( NULL );
			re->DrawStretchPic( q->x, q->y, q->w, q->h, 0, 0, 1, 1, q->shader );
		}
	}
	re->EndFrame( NULL, NULL );
	fv.frameCount++;
}

// --- engine hooks -------------------------------------------------------------------

// Runs a config file's commands now, one by one: Cbuf_Execute would also run
// what the command line queued (the test script) before the renderer starts.
static void Fakkview_RunConfig( const char *name )
{
	char       *text, *p, *line;
	long        len;
	qboolean    inQuote;

	len = FS_ReadFile( name, (void **)&text );
	if ( len <= 0 || !text ) {
		return;
	}
	for ( p = line = text, inQuote = qfalse;; p++ ) {
		if ( *p == '"' ) {
			inQuote = !inQuote;
		}
		if ( *p == '\0' || *p == '\n' || *p == '\r' || ( *p == ';' && !inQuote ) ) {
			const char end = *p;
			*p = '\0';
			Cmd_ExecuteString( line );
			if ( end == '\0' ) {
				break;
			}
			if ( end != ';' ) {
				inQuote = qfalse;
			}
			line = p + 1;
		}
	}
	FS_FreeFile( text );
}

static void Fakkview_Init( void )
{
	// The game as first installed plus this command line: not the player's
	// config.cfg or autoexec.cfg, which the engine runs from the data folder
	// (and which set the window, LOD and frame rate). Suite T5's images must
	// not depend on them.
	Cvar_Restart( qfalse );
	Fakkview_RunConfig( "default.cfg" );
	Com_StartupVariable( NULL );

	SmokeClient_Init();
	r_renderer = Cvar_Get( "r_renderer", "vulkan", CVAR_ARCHIVE | CVAR_LATCH );
	fv.fov     = 90.0f;
	// Com_Frame sleeps to pace frames (at the server's 20 Hz in a dedicated
	// build, else at com_maxfps). No server runs in fakkview: frames are
	// paced by the swapchain (r_swapInterval) instead.
	Cvar_Set( "sv_fps", "1000" );
	Cvar_Set( "com_maxfps", "0" );
	Com_StartupVariable( "com_maxfps" ); // unless the command line says otherwise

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
	Cmd_AddCommand( "viewspawn", Fakkview_ViewSpawn_f );
	Cmd_AddCommand( "viewflythrough", Fakkview_ViewFlythrough_f );
	Cmd_AddCommand( "viewpoint", Fakkview_ViewPoint_f );
	Cmd_AddCommand( "viewbench", Fakkview_ViewBench_f );
	Cmd_AddCommand( "viewwindow", Fakkview_ViewWindow_f );
	Cmd_AddCommand( "vid_restart", Fakkview_VidRestart_f );

	if ( !Fakkview_StartRenderer() ) {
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
	if ( fv.runKind ) {
		Fakkview_RunFrame();
	}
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
