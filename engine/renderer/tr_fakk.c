/*
===========================================================================
Open-F.A.K.K.2 - the renderer entry points FAKK2 has and Quake 3 does not
(chunks 5.3 and 5.8): Ritual fonts, swipes, debug lines, sprites added by
the cgame, shader sizes and the noise function.

The font code follows openmohaa's renderergl1/tr_font.cpp (the .RitualFont
format, Copyright (C) 2024 the OpenMoHAA team); swipes are new code, as
openmohaa's never stored their points.

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later.
===========================================================================
*/
#include "tr_local.h"

/*
=============================================================================

SHADER QUERIES, BOXES, NOISE, ENTITIES

=============================================================================
*/

static const image_t *R_ShaderImage( qhandle_t hShader ) {
	const shader_t *shader = hShader ? R_GetShaderByHandle( hShader ) : tr.defaultShader;

	if ( shader->stages[0] && shader->stages[0]->bundle[0].image[0] ) {
		return shader->stages[0]->bundle[0].image[0];
	}
	return tr.defaultImage;
}

int RE_GetShaderWidth( qhandle_t hShader ) {
	return R_ShaderImage( hShader )->uploadWidth;
}

int RE_GetShaderHeight( qhandle_t hShader ) {
	return R_ShaderImage( hShader )->uploadHeight;
}

// A filled rectangle in the current 2D colour (the cgame's R_DrawBox).
void RE_DrawBox( float x, float y, float w, float h ) {
	RE_StretchPic( x, y, w, h, 0, 0, 1, 1, tr.whiteShader->index );
}

float RE_Noise( float x, float y, float z, float t ) {
	return R_NoiseGet4f( x, y, z, t );
}

void RE_AddRefSpriteToScene( const refEntity_t *ent ) {
	refEntity_t sprite = *ent;

	sprite.reType = RT_SPRITE;
	RE_AddRefEntityToScene( &sprite );
}

// The scene's copy of an entity the cgame added this frame, found by its
// entity number (FAKK2's R_GetRenderEntity), or NULL.
refEntity_t *RE_GetRenderEntity( int entityNumber ) {
	int i;

	for ( i = 0; i < r_numentities; i++ ) {
		if ( backEndData->entities[i].e.entityNumber == entityNumber ) {
			return &backEndData->entities[i].e;
		}
	}
	return NULL;
}

rbKind_t RE_BackEnd( void ) {
	return RB_VULKAN;
}


/*
=============================================================================

DEBUG LINES

The cgame's bounding boxes and paths (cg_showbbox and the like): kept until
the next scene and drawn there as thin camera-facing quads.

=============================================================================
*/

#define MAX_DEBUG_LINES 1024

typedef struct {
	vec3_t	start, end;
	byte	color[4];
} debugLine_t;

static debugLine_t	r_debugLines[MAX_DEBUG_LINES];
static int			r_numDebugLines;

void RE_DebugLine( const vec3_t start, const vec3_t end, float r, float g, float b, float alpha ) {
	debugLine_t *line;

	if ( r_numDebugLines >= MAX_DEBUG_LINES ) {
		return;
	}
	line = &r_debugLines[r_numDebugLines++];
	VectorCopy( start, line->start );
	VectorCopy( end, line->end );
	line->color[0] = (byte)( Com_Clamp( 0, 1, r ) * 255 );
	line->color[1] = (byte)( Com_Clamp( 0, 1, g ) * 255 );
	line->color[2] = (byte)( Com_Clamp( 0, 1, b ) * 255 );
	line->color[3] = (byte)( Com_Clamp( 0, 1, alpha ) * 255 );
}

// Called by RE_RenderScene before the view is drawn.
void R_AddDebugLines( const refdef_t *fd ) {
	int i, j;

	for ( i = 0; i < r_numDebugLines; i++ ) {
		const debugLine_t *line = &r_debugLines[i];
		polyVert_t	verts[4];
		vec3_t		dir, toEye, side;
		float		width;

		VectorSubtract( line->end, line->start, dir );
		VectorSubtract( fd->vieworg, line->start, toEye );
		CrossProduct( dir, toEye, side );
		if ( VectorNormalize( side ) == 0 ) {
			continue;
		}
		width = 0.25f + VectorLength( toEye ) * 0.0015f;
		VectorScale( side, width, side );

		VectorAdd( line->start, side, verts[0].xyz );
		VectorSubtract( line->start, side, verts[1].xyz );
		VectorSubtract( line->end, side, verts[2].xyz );
		VectorAdd( line->end, side, verts[3].xyz );
		for ( j = 0; j < 4; j++ ) {
			verts[j].st[0] = ( j == 1 || j == 2 ) ? 1.0f : 0.0f;
			verts[j].st[1] = ( j >= 2 ) ? 1.0f : 0.0f;
			memcpy( verts[j].modulate, line->color, 4 );
		}
		RE_AddPolyToScene( tr.whiteShader->index, 4, verts, 0 );
	}
	r_numDebugLines = 0;
}


/*
=============================================================================

SWIPES

A swipe is the trail of a blade: the cgame sends pairs of points (the base
and tip of the blade) with the time of each, between SwipeBegin and
SwipeEnd, every frame. They are drawn as a strip that fades out with age:
a point life milliseconds old is gone. The strip's texture runs from the
oldest pair (s = 0) to the newest (s = 1).

=============================================================================
*/

#define MAX_SWIPES			32
#define MAX_SWIPE_POINTS	256

typedef struct {
	vec3_t	points[2];
	float	time;
} swipePoint_t;

typedef struct {
	surfaceType_t	surfaceType;	// SF_SWIPE
	float			time;			// "now", from SwipeBegin
	float			life;
	qhandle_t		shader;
	int				numPoints;
	swipePoint_t	points[MAX_SWIPE_POINTS];
} swipe_t;

static swipe_t	r_swipes[MAX_SWIPES];
static int		r_numSwipes;
static int		r_swipeFrame = -1;
static swipe_t	*r_openSwipe;

void RE_SwipeBegin( float thistime, float life, qhandle_t shader ) {
	swipe_t *swipe;

	if ( r_swipeFrame != tr.frameCount ) {
		r_numSwipes = 0;
		r_swipeFrame = tr.frameCount;
	}
	r_openSwipe = NULL;
	if ( r_numSwipes >= MAX_SWIPES ) {
		return;
	}
	swipe = &r_swipes[r_numSwipes++];
	swipe->surfaceType = SF_SWIPE;
	swipe->time = thistime;
	swipe->life = life;
	swipe->shader = shader;
	swipe->numPoints = 0;
	r_openSwipe = swipe;
}

void RE_SwipePoint( vec3_t p1, vec3_t p2, float time ) {
	swipePoint_t *pt;

	if ( !r_openSwipe || r_openSwipe->numPoints >= MAX_SWIPE_POINTS ) {
		return;
	}
	pt = &r_openSwipe->points[r_openSwipe->numPoints++];
	VectorCopy( p1, pt->points[0] );
	VectorCopy( p2, pt->points[1] );
	pt->time = time;
}

void RE_SwipeEnd( void ) {
	r_openSwipe = NULL;
}

// Called by R_RenderView with the world's entity selected.
void R_AddSwipeSurfaces( void ) {
	int i;

	if ( r_swipeFrame != tr.frameCount ) {
		return; // nothing sent this frame
	}
	for ( i = 0; i < r_numSwipes; i++ ) {
		const swipe_t *swipe = &r_swipes[i];
		if ( swipe->numPoints < 2 || swipe->life <= 0 ) {
			continue;
		}
		R_AddDrawSurf( (surfaceType_t *)&swipe->surfaceType, R_GetShaderByHandle( swipe->shader ), 0, 0 );
	}
}

void RB_SurfaceSwipe( const surfaceType_t *surface ) {
	const swipe_t	*swipe = (const swipe_t *)surface;
	int				i, n, base;

#ifdef USE_VBO
	VBO_Flush();
	tess.surfType = SF_SWIPE;
#endif

	n = swipe->numPoints;
	RB_CHECKOVERFLOW( n * 2, ( n - 1 ) * 6 );

	base = tess.numVertexes;
	for ( i = 0; i < n; i++ ) {
		const swipePoint_t	*pt = &swipe->points[i];
		float				f = 1.0f - ( swipe->time - pt->time ) / swipe->life;
		byte				a;
		int					k;

		f = f < 0 ? 0 : ( f > 1 ? 1 : f );
		a = (byte)( f * 255 );
		for ( k = 0; k < 2; k++ ) {
			const int v = base + i * 2 + k;
			VectorCopy( pt->points[k], tess.xyz[v] );
			tess.texCoords[0][v][0] = n > 1 ? (float)i / (float)( n - 1 ) : 0.0f;
			tess.texCoords[0][v][1] = (float)k;
			tess.texCoords[1][v][0] = tess.texCoords[0][v][0];
			tess.texCoords[1][v][1] = tess.texCoords[0][v][1];
			tess.vertexColors[v].rgba[0] = a;
			tess.vertexColors[v].rgba[1] = a;
			tess.vertexColors[v].rgba[2] = a;
			tess.vertexColors[v].rgba[3] = a;
		}
	}
	for ( i = 0; i < n - 1; i++ ) {
		const int v = base + i * 2;
		glIndex_t *idx = &tess.indexes[tess.numIndexes];
		idx[0] = v;
		idx[1] = v + 1;
		idx[2] = v + 2;
		idx[3] = v + 1;
		idx[4] = v + 3;
		idx[5] = v + 2;
		tess.numIndexes += 6;
	}
	tess.numVertexes += n * 2;
}


/*
=============================================================================

RITUAL FONTS

fonts/<name>.RitualFont: 256 indirections (character to glyph, -1 for
none), 256 glyph rectangles on a 256-unit page, the line height and the
page's aspect; the page is the shader gfx/fonts/<name>. Text is drawn in the
current 2D colour.

=============================================================================
*/

#define MAX_LOADED_FONTS 32

static fontheader_t	r_fonts[MAX_LOADED_FONTS];
static int			r_numFonts;

static qboolean R_ParseFont( fontheader_t *font, const char *name, const char *text ) {
	const char	*p = text;
	const char	*token;
	int			i;

	for ( ;; ) {
		token = COM_ParseExt( &p, qtrue );
		if ( !token[0] ) {
			break;
		}
		if ( !Q_stricmp( token, "RitFont" ) ) {
			continue;
		}
		if ( !Q_stricmp( token, "height" ) ) {
			font->height = Q_atof( COM_ParseExt( &p, qtrue ) );
		} else if ( !Q_stricmp( token, "aspect" ) ) {
			font->aspectRatio = Q_atof( COM_ParseExt( &p, qtrue ) );
		} else if ( !Q_stricmp( token, "indirections" ) ) {
			if ( Q_stricmp( COM_ParseExt( &p, qtrue ), "{" ) ) {
				return qfalse;
			}
			for ( i = 0; i < 256; i++ ) {
				token = COM_ParseExt( &p, qtrue );
				if ( !token[0] ) {
					return qfalse;
				}
				font->indirection[i] = atoi( token );
				if ( font->indirection[i] < -1 || font->indirection[i] > 255 ) {
					font->indirection[i] = -1;
				}
			}
			if ( Q_stricmp( COM_ParseExt( &p, qtrue ), "}" ) ) {
				return qfalse;
			}
		} else if ( !Q_stricmp( token, "locations" ) ) {
			if ( font->aspectRatio == 0 ) {
				ri.Printf( PRINT_WARNING, "WARNING: aspect must come before locations in font '%s'\n", name );
				return qfalse;
			}
			if ( Q_stricmp( COM_ParseExt( &p, qtrue ), "{" ) ) {
				return qfalse;
			}
			for ( i = 0; i < 256; i++ ) {
				if ( Q_stricmp( COM_ParseExt( &p, qtrue ), "{" ) ) {
					return qfalse;
				}
				font->locations[i].pos[0] = Q_atof( COM_ParseExt( &p, qtrue ) ) / 256.0f;
				font->locations[i].pos[1] = Q_atof( COM_ParseExt( &p, qtrue ) ) * font->aspectRatio / 256.0f;
				font->locations[i].size[0] = Q_atof( COM_ParseExt( &p, qtrue ) ) / 256.0f;
				font->locations[i].size[1] = Q_atof( COM_ParseExt( &p, qtrue ) ) * font->aspectRatio / 256.0f;
				if ( Q_stricmp( COM_ParseExt( &p, qtrue ), "}" ) ) {
					return qfalse;
				}
			}
			if ( Q_stricmp( COM_ParseExt( &p, qtrue ), "}" ) ) {
				return qfalse;
			}
		} else {
			ri.Printf( PRINT_WARNING, "WARNING: unknown token '%s' in font '%s'\n", token, name );
			return qfalse;
		}
	}
	return font->height > 0 && font->aspectRatio > 0;
}

fontheader_t *RE_LoadFont( const char *name ) {
	fontheader_t	*font;
	char			*text;
	int				i, len;

	for ( i = 0; i < r_numFonts; i++ ) {
		if ( !Q_stricmp( r_fonts[i].name, name ) ) {
			font = &r_fonts[i];
			if ( font->trhandle != tr.registrationCount ) {
				// a new registration: the shader handle is stale
				font->shader = (void *)(intptr_t)RE_RegisterShaderNoMip( va( "gfx/fonts/%s", name ) );
				font->trhandle = tr.registrationCount;
			}
			return font;
		}
	}
	if ( r_numFonts >= MAX_LOADED_FONTS ) {
		ri.Printf( PRINT_WARNING, "RE_LoadFont: too many fonts; %s not loaded\n", name );
		return NULL;
	}
	len = ri.FS_ReadFile( va( "fonts/%s.RitualFont", name ), (void **)&text );
	if ( len <= 0 || !text ) {
		ri.Printf( PRINT_WARNING, "RE_LoadFont: couldn't load font %s\n", name );
		return NULL;
	}

	font = &r_fonts[r_numFonts];
	Com_Memset( font, 0, sizeof( *font ) );
	for ( i = 0; i < 256; i++ ) {
		font->indirection[i] = -1;
	}
	Q_strncpyz( font->name, name, sizeof( font->name ) );
	{
		// the file need not end in a NUL
		char *copy = ri.Hunk_AllocateTempMemory( len + 1 );
		qboolean ok;
		memcpy( copy, text, len );
		copy[len] = 0;
		ri.FS_FreeFile( text );
		ok = R_ParseFont( font, name, copy );
		ri.Hunk_FreeTempMemory( copy );
		if ( !ok ) {
			ri.Printf( PRINT_WARNING, "WARNING: error parsing font %s\n", name );
			return NULL;
		}
	}
	font->shader = (void *)(intptr_t)RE_RegisterShaderNoMip( va( "gfx/fonts/%s", name ) );
	font->trhandle = tr.registrationCount;
	r_numFonts++;
	return font;
}

static int R_FontGlyph( const fontheader_t *font, unsigned char c ) {
	int g = font->indirection[c];

	if ( g < 0 ) {
		g = font->indirection['?'];
	}
	return g;
}

void RE_DrawString( fontheader_t *font, const char *text, float x, float y, int maxLen, qboolean virtualScreen ) {
	const float	sx = virtualScreen ? glConfig.vidWidth / 640.0f : 1.0f;
	const float	sy = virtualScreen ? glConfig.vidHeight / 480.0f : 1.0f;
	const float	startx = x;
	qhandle_t	shader;
	int			i;

	if ( !font || !text ) {
		return;
	}
	if ( font->trhandle != tr.registrationCount ) {
		RE_LoadFont( font->name );
	}
	shader = (qhandle_t)(intptr_t)font->shader;

	for ( i = 0; text[i] && ( maxLen < 0 || i < maxLen ); i++ ) {
		const unsigned char c = (unsigned char)text[i];
		const letterloc_t *loc;
		int g;

		if ( c == '\n' ) {
			x = startx;
			y += font->height;
			continue;
		}
		if ( c == '\r' ) {
			x = startx;
			continue;
		}
		if ( c == '\t' ) {
			g = font->indirection[' '];
			if ( g >= 0 ) {
				x += font->locations[g].size[0] * 256.0f * 3.0f;
			}
			continue;
		}
		g = R_FontGlyph( font, c );
		if ( g < 0 ) {
			continue;
		}
		loc = &font->locations[g];
		RE_StretchPic( x * sx, y * sy, loc->size[0] * 256.0f * sx, font->height * sy,
			loc->pos[0], loc->pos[1], loc->pos[0] + loc->size[0], loc->pos[1] + loc->size[1], shader );
		x += loc->size[0] * 256.0f;
	}
}

float RE_GetFontHeight( const fontheader_t *font ) {
	return font ? font->height : 0.0f;
}

float RE_GetFontStringWidth( const fontheader_t *font, const char *text ) {
	float	width = 0;
	int		i, g;

	if ( !font || !text ) {
		return 0;
	}
	for ( i = 0; text[i]; i++ ) {
		const unsigned char c = (unsigned char)text[i];
		if ( c == '\t' ) {
			g = font->indirection[' '];
			if ( g >= 0 ) {
				width += font->locations[g].size[0] * 3.0f;
			}
			continue;
		}
		g = R_FontGlyph( font, c );
		if ( g >= 0 ) {
			width += font->locations[g].size[0];
		}
	}
	return width * 256.0f;
}

void R_ShutdownFonts( void ) {
	r_numFonts = 0;
}
