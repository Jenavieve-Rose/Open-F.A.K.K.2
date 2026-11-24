/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - what the renderer takes from FAKK2 rather than from the
 * engine's openmohaa headers, and the few Quake3e types the engine lacks.
 *
 * The game fills refEntity_t.renderfx with the bits in Ritual's
 * game/shared/q_shared.h. The engine's q_shared.h is openmohaa's, whose bits
 * agree up to RF_WRAP_FRAMES and then move (openmohaa dropped
 * RF_PORTALENTITY and RF_DUALENTITY), so every RF_ value is set again here. */
#ifndef TR_FAKK_H
#define TR_FAKK_H

#include "../qcommon/q_shared.h"

#undef RF_THIRD_PERSON
#undef RF_FIRST_PERSON
#undef RF_DEPTHHACK
#undef RF_VIEWLENSFLARE
#undef RF_FRAMELERP
#undef RF_BEAM
#undef RF_DONTDRAW
#undef RF_LENSFLARE
#undef RF_EXTRALIGHT
#undef RF_DETAIL
#undef RF_SHADOW
#undef RF_PORTALSURFACE
#undef RF_SKYORIGIN
#undef RF_SKYENTITY
#undef RF_LIGHTOFFSET
#undef RF_CUSTOMSHADERPASS
#undef RF_MINLIGHT
#undef RF_FULLBRIGHT
#undef RF_LIGHTING_ORIGIN
#undef RF_SHADOW_PLANE
#undef RF_WRAP_FRAMES
#undef RF_PORTALENTITY
#undef RF_DUALENTITY
#undef RF_ADDITIVE_DLIGHT
#undef RF_LIGHTSTYLE_DLIGHT
#undef RF_SHADOW_PRECISE
#undef RF_INVISIBLE
#undef RF_ALWAYSDRAW
#undef RF_PRECISESHADOW
#undef RF_FLAGS_NOT_INHERITED
#undef RF_FORCENOLOD

/* game/shared/q_shared.h (Ritual), lines 1388-1423 */
#define RF_THIRD_PERSON      ( 1 << 0 )
#define RF_FIRST_PERSON      ( 1 << 1 )
#define RF_DEPTHHACK         ( 1 << 2 )
#define RF_VIEWLENSFLARE     ( 1 << 3 )
#define RF_FRAMELERP         ( 1 << 4 )
#define RF_BEAM              ( 1 << 5 )
#define RF_DONTDRAW          ( 1 << 7 )
#define RF_LENSFLARE         ( 1 << 8 )
#define RF_EXTRALIGHT        ( 1 << 9 )
#define RF_DETAIL            ( 1 << 10 )
#define RF_SHADOW            ( 1 << 11 )
#define RF_PORTALSURFACE     ( 1 << 12 )
#define RF_SKYORIGIN         ( 1 << 13 )
#define RF_SKYENTITY         ( 1 << 14 )
#define RF_LIGHTOFFSET       ( 1 << 15 )
#define RF_CUSTOMSHADERPASS  ( 1 << 16 )
#define RF_MINLIGHT          ( 1 << 17 )
#define RF_FULLBRIGHT        ( 1 << 18 )
#define RF_LIGHTING_ORIGIN   ( 1 << 19 )
#define RF_SHADOW_PLANE      ( 1 << 20 )
#define RF_WRAP_FRAMES       ( 1 << 21 )
#define RF_PORTALENTITY      ( 1 << 22 )
#define RF_DUALENTITY        ( 1 << 23 )
#define RF_ADDITIVE_DLIGHT   ( 1 << 24 )
#define RF_LIGHTSTYLE_DLIGHT ( 1 << 25 )
#define RF_SHADOW_PRECISE    ( 1 << 26 )
#define RF_INVISIBLE         ( 1 << 27 )
#define RF_FLAGS_NOT_INHERITED                                                                                 \
    ( RF_LENSFLARE | RF_VIEWLENSFLARE | RF_BEAM | RF_EXTRALIGHT | RF_SKYORIGIN | RF_SHADOW | RF_SHADOW_PRECISE |  \
      RF_SHADOW_PLANE )

/* Quake3e has no crosshair entity flag in FAKK2; nothing sets it. */
#define RF_CROSSHAIR 0
/* Quake3e's noshadow flag: FAKK2 casts shadows only on request (RF_SHADOW). */
#define RF_NOSHADOW 0

/* Quake3e types and limits the openmohaa headers do not have */
typedef union {
    byte     rgba[4];
    uint32_t u32;
} color4ub_t;

#ifndef QALIGN
#define QALIGN( x ) Q_ALIGN( x )
#endif

/* Quake3e cvar flags: archived without a default; developer-only */
#ifndef CVAR_ARCHIVE_ND
#define CVAR_ARCHIVE_ND CVAR_ARCHIVE
#endif
#ifndef CVAR_DEVELOPER
#define CVAR_DEVELOPER 0
#endif

#ifndef CONTENTS_NODE
#define CONTENTS_NODE -1 /* a BSP node, not a leaf (marks and light code) */
#endif

#ifndef MAX_UINT
#define MAX_UINT ( (unsigned)( ~0 ) )
#endif

/* Quake3e's q_shared.c helpers (tr_qcompat.c), under the names its code uses */
const char   *R_ParseExt( const char **data_p, qboolean allowLineBreaks );
const char   *R_Parse( const char **data_p );
void          R_SkipRestOfLine( const char **data );
qboolean      R_SkipBracedSection( const char **program, int depth );
void          R_BeginParseSession( const char *name );
int           R_GetCurrentParseLine( void );
int           R_Compress( char *data_p );
int           R_Split( char *in, char **out, int count, int sep );
float         R_atof( const char *s );
char         *R_stradd( char *dst, const char *src );
const char   *R_stristr( const char *s, const char *find );
unsigned long R_GenerateHashValue( const char *fname, unsigned int size );
int           log2pad( int x, int min );
#define COM_ParseExt( d, a )             R_ParseExt( d, a )
#define COM_Parse( d )                   R_Parse( d )
#define SkipRestOfLine( d )              R_SkipRestOfLine( d )
#define SkipBracedSection( d, n )        R_SkipBracedSection( d, n )
#define COM_BeginParseSession( n )       R_BeginParseSession( n )
#define COM_GetCurrentParseLine()        R_GetCurrentParseLine()
#define COM_Compress( d )                R_Compress( d )
#define Com_Split( i, o, c, s )          R_Split( i, o, c, s )
#define Q_atof( s )                      R_atof( s )
#define Q_stradd( d, s )                 R_stradd( d, s )
#define Q_stristr( s, f )                R_stristr( s, f )
#define Com_GenerateHashValue( f, s )    R_GenerateHashValue( f, s )
#define myftol( x )                      ( (int)( x ) )
#define SGN( x )                         ( ( ( x ) >= 0 ) ? !!( x ) : -1 )

#ifndef Vector4Set
#define Vector4Set( v, x, y, z, w ) ( ( v )[0] = ( x ), ( v )[1] = ( y ), ( v )[2] = ( z ), ( v )[3] = ( w ) )
#endif

#ifndef MAX_VIDEO_HANDLES
#define MAX_VIDEO_HANDLES 16
#endif

#endif
