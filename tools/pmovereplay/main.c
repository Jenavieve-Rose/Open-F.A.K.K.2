/* SPDX-License-Identifier: GPL-2.0-or-later
 * Open-F.A.K.K.2 - fakkpmovereplay (T3.9): plays scripted usercmd_t streams
 * through Ritual's Pmove (game/shared/bg_pmove.c) in a small box world and
 * prints a hash of the final player state for each stream, one per line.
 *
 * The build makes two copies, one at -O0 and one at -O2 (Debug and Release
 * code generation); scripts/compare-pmove.cmake runs both and requires the
 * same lines, so floating-point results do not depend on optimisation.
 *
 * The world is a floor at z = 0, walls at x and y = +-1024, a 16-unit step,
 * a 64-unit crate and a 24-unit-deep pool. Traces sweep the player's box
 * against these axis-aligned solids (slab method), so they are exact and
 * deterministic without collision code from the engine. */
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "q_shared.h"
#include "bg_public.h"

/* What the game module supplies to the shared code (g_main.cpp). */
void Com_Error( int level, const char *error, ... )
{
    va_list ap;
    va_start( ap, error );
    vfprintf( stderr, error, ap );
    va_end( ap );
    exit( 1 );
}

void Com_Printf( const char *msg, ... )
{
    va_list ap;
    va_start( ap, msg );
    vfprintf( stderr, msg, ap );
    va_end( ap );
}

typedef struct {
    vec3_t mins, maxs;
    int    contents;
} box_t;

static const box_t world[] = {
    { { -4096, -4096, -64 }, { 4096, 4096, 0 }, CONTENTS_SOLID },      /* floor */
    { { 1024, -4096, -64 }, { 1088, 4096, 512 }, CONTENTS_SOLID },     /* walls */
    { { -1088, -4096, -64 }, { -1024, 4096, 512 }, CONTENTS_SOLID },
    { { -4096, 1024, -64 }, { 4096, 1088, 512 }, CONTENTS_SOLID },
    { { -4096, -1088, -64 }, { 4096, -1024, 512 }, CONTENTS_SOLID },
    { { 200, -128, 0 }, { 400, 128, 16 }, CONTENTS_SOLID },            /* step */
    { { -300, 300, 0 }, { -236, 364, 64 }, CONTENTS_SOLID },           /* crate */
    { { -800, -800, 0 }, { -500, -500, 24 }, CONTENTS_WATER },         /* pool */
};
#define NUM_BOXES ( int )( sizeof( world ) / sizeof( world[ 0 ] ) )

/* Sweeps the box [mins, maxs] from start to end against one solid. */
static void ClipBox( trace_t *tr, const box_t *b, const vec3_t start, const vec3_t mins, const vec3_t maxs,
                     const vec3_t end )
{
    float enter = -1, leave = 1;
    int   axis = -1, sign = 0, i;
    int   inside = 1;

    for ( i = 0; i < 3; i++ ) {
        const float lo = b->mins[ i ] - maxs[ i ];
        const float hi = b->maxs[ i ] - mins[ i ];
        const float s = start[ i ], e = end[ i ];
        float       f1, f2;

        if ( s <= lo || s >= hi ) {
            inside = 0;
        }
        if ( s == e ) {
            if ( s <= lo || s >= hi ) {
                return;
            }
            continue;
        }
        if ( s < e ) {
            f1 = ( lo - s ) / ( e - s );
            f2 = ( hi - s ) / ( e - s );
            if ( f1 > enter ) {
                enter = f1;
                axis  = i;
                sign  = -1;
            }
        } else {
            f1 = ( hi - s ) / ( e - s );
            f2 = ( lo - s ) / ( e - s );
            if ( f1 > enter ) {
                enter = f1;
                axis  = i;
                sign  = 1;
            }
        }
        if ( f2 < leave ) {
            leave = f2;
        }
    }
    if ( inside ) {
        tr->startsolid = qtrue;
        if ( leave >= 1 ) {
            tr->allsolid = qtrue;
        }
        tr->fraction = 0;
        return;
    }
    if ( axis < 0 || enter > leave || enter < 0 || enter >= tr->fraction ) {
        return;
    }
    tr->fraction = enter;
    memset( &tr->plane, 0, sizeof( tr->plane ) );
    tr->plane.normal[ axis ] = ( float )sign;
    tr->plane.dist           = sign > 0 ? b->maxs[ axis ] : -b->mins[ axis ];
    tr->entityNum            = ENTITYNUM_WORLD;
    tr->contents             = b->contents;
}

static void WorldTrace( trace_t *tr, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end,
                        int passEntityNum, int contentMask, qboolean cylinder )
{
    vec3_t zero = { 0, 0, 0 };
    float  backoff;
    int    i;

    memset( tr, 0, sizeof( *tr ) );
    tr->fraction  = 1;
    tr->entityNum = ENTITYNUM_NONE;
    if ( !mins ) {
        mins = zero;
    }
    if ( !maxs ) {
        maxs = zero;
    }
    for ( i = 0; i < NUM_BOXES; i++ ) {
        if ( world[ i ].contents & contentMask ) {
            ClipBox( tr, &world[ i ], start, mins, maxs, end );
        }
    }
    /* Stop a little short of the surface, as the engine's traces do. */
    if ( tr->fraction < 1 && !tr->startsolid ) {
        float length = 0;
        for ( i = 0; i < 3; i++ ) {
            length += ( end[ i ] - start[ i ] ) * ( end[ i ] - start[ i ] );
        }
        backoff = length > 0 ? 0.03125f / ( float )sqrt( length ) : 0;
        tr->fraction -= backoff;
        if ( tr->fraction < 0 ) {
            tr->fraction = 0;
        }
    }
    for ( i = 0; i < 3; i++ ) {
        tr->endpos[ i ] = start[ i ] + tr->fraction * ( end[ i ] - start[ i ] );
    }
}

static int WorldContents( const vec3_t p, int passEntityNum )
{
    int i, contents = 0;
    for ( i = 0; i < NUM_BOXES; i++ ) {
        const box_t *b = &world[ i ];
        if ( p[ 0 ] > b->mins[ 0 ] && p[ 0 ] < b->maxs[ 0 ] && p[ 1 ] > b->mins[ 1 ] && p[ 1 ] < b->maxs[ 1 ] &&
             p[ 2 ] > b->mins[ 2 ] && p[ 2 ] < b->maxs[ 2 ] ) {
            contents |= b->contents;
        }
    }
    return contents;
}

/* FNV-1a over the bytes of the fields Pmove writes. */
static unsigned long long Hash( const playerState_t *ps, const pmove_t *pm )
{
    unsigned long long h = 1469598103934665603ULL;
    const void        *parts[]  = { ps->origin, ps->velocity, &ps->pm_flags, &ps->pm_time, &ps->groundEntityNum,
                                    &ps->walking, &ps->groundPlane, ps->viewangles, &ps->viewheight,
                                    &ps->bobCycle, &pm->moveresult, &pm->waterlevel };
    const size_t       sizes[]  = { sizeof( vec3_t ), sizeof( vec3_t ), sizeof( int ), sizeof( int ), sizeof( int ),
                                    sizeof( qboolean ), sizeof( qboolean ), sizeof( vec3_t ), sizeof( int ),
                                    sizeof( int ), sizeof( int ), sizeof( int ) };
    size_t             i, k;

    for ( i = 0; i < sizeof( sizes ) / sizeof( sizes[ 0 ] ); i++ ) {
        const unsigned char *b = ( const unsigned char * )parts[ i ];
        for ( k = 0; k < sizes[ i ]; k++ ) {
            h = ( h ^ b[ k ] ) * 1099511628211ULL;
        }
    }
    return h;
}

/* A stream: `frames` commands of 50 ms. The pattern function fills each. */
typedef void ( *pattern_t )( int frame, usercmd_t *cmd );

static void Walk( int f, usercmd_t *c ) { c->forwardmove = 64; }
static void RunAndTurn( int f, usercmd_t *c )
{
    c->forwardmove = 127;
    c->angles[ YAW ] = ( short )ANGLE2SHORT( f * 3.5f );
}
static void Jumps( int f, usercmd_t *c )
{
    c->forwardmove = 127;
    c->rightmove   = ( f / 20 ) % 2 ? 60 : -60;
    c->upmove      = ( f % 15 ) < 2 ? 127 : 0;
}
static void IntoTheWall( int f, usercmd_t *c )
{
    c->forwardmove = 127;
    c->rightmove   = 40;
    c->angles[ YAW ] = ( short )ANGLE2SHORT( 10 );
}
static void Crouch( int f, usercmd_t *c )
{
    c->forwardmove = ( f / 10 ) % 2 ? 100 : -100;
    c->upmove      = ( f / 30 ) % 2 ? -127 : 0;
    c->angles[ YAW ] = ( short )ANGLE2SHORT( 180 + f );
}
static void Swim( int f, usercmd_t *c )
{
    c->forwardmove = 100;
    c->angles[ YAW ]   = ( short )ANGLE2SHORT( 225 );
    c->angles[ PITCH ] = ( short )ANGLE2SHORT( ( f % 40 ) < 20 ? 30 : -30 );
    c->upmove          = ( f % 40 ) < 20 ? 0 : 127;
}

int main( void )
{
    static const struct {
        const char *name;
        pattern_t   pattern;
        float       x, y;
        int         frames;
    } streams[] = {
        { "walk", Walk, 0, 0, 200 },          { "run-and-turn", RunAndTurn, 0, 0, 400 },
        { "jumps", Jumps, -200, -100, 300 },   { "into-the-wall", IntoTheWall, 600, 0, 200 },
        { "crouch", Crouch, 100, 0, 240 },     { "swim", Swim, -400, -400, 300 },
    };
    size_t s;

    for ( s = 0; s < sizeof( streams ) / sizeof( streams[ 0 ] ); s++ ) {
        playerState_t ps;
        pmove_t       pm;
        int           f;

        memset( &ps, 0, sizeof( ps ) );
        ps.pm_type         = PM_NORMAL;
        ps.gravity         = 800;
        ps.speed           = 320;
        ps.origin[ 0 ]     = streams[ s ].x;
        ps.origin[ 1 ]     = streams[ s ].y;
        ps.origin[ 2 ]     = 1;
        ps.groundEntityNum = ENTITYNUM_NONE;
        memset( &pm, 0, sizeof( pm ) );
        for ( f = 1; f <= streams[ s ].frames; f++ ) {
            memset( &pm, 0, sizeof( pm ) );
            pm.ps            = &ps;
            pm.tracemask     = MASK_PLAYERSOLID;
            pm.trace         = WorldTrace;
            pm.pointcontents = WorldContents;
            pm.cmd.serverTime = f * 50;
            pm.cmd.msec       = 50;
            streams[ s ].pattern( f, &pm.cmd );
            /* What Player::ClientThink and SetMoveInfo set before Pmove: the
               view from the command's angles, and the player's box. */
            ps.viewangles[ PITCH ] = SHORT2ANGLE( pm.cmd.angles[ PITCH ] );
            ps.viewangles[ YAW ]   = SHORT2ANGLE( pm.cmd.angles[ YAW ] );
            ps.viewangles[ ROLL ]  = SHORT2ANGLE( pm.cmd.angles[ ROLL ] );
            VectorSet( pm.mins, -16, -16, 0 );
            VectorSet( pm.maxs, 16, 16, ( pm.cmd.upmove < 0 ) ? 56 : 92 );
            Pmove( &pm );
        }
        printf( "%s %016llx origin %.3f %.3f %.3f\n", streams[ s ].name, Hash( &ps, &pm ), ps.origin[ 0 ],
                ps.origin[ 1 ], ps.origin[ 2 ] );
    }
    return 0;
}
