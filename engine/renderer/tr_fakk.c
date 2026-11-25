/*
===========================================================================
Open-F.A.K.K.2 - the renderer entry points FAKK2 has and Quake 3 does not
(chunks 5.3 and 5.8): Ritual fonts, swipes, debug lines, sprites added by
the cgame, shader sizes and the noise function; and the interface's 2D
(chunk 6.4): windows, clipping, tiled, triangle and rotated pictures.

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

/*
=============================================================================

THE INTERFACE'S 2D (chunk 6.4)

uilib draws each widget in its own window: Set2DWindow gives the widget's
viewport in pixels (OpenGL's way, from the bottom) and the coordinates its
drawing uses (an orthographic projection), and Scissor clips to a rectangle.
openmohaa's renderer set the viewport, scissor and projection; this one maps
each picture into the window and clips it here, before it reaches either
back end. Interface pictures are axis-aligned rectangles, so clipping one is
exact (its texture coordinates are cut in proportion); triangles and rotated
pictures are only dropped when wholly outside. Every frame starts in screen
pixels without clipping (RE_BeginFrame), which is what cgame draws in.

=============================================================================
*/

static struct {
	qboolean	active;
	float		ox, oy;			// screen = o + coordinate * s
	float		sx, sy;
	float		x0, y0, x1, y1;	// the clip rectangle, screen pixels from the top
} r2d;

void R_Reset2DWindow( void ) {
	r2d.active = qfalse;
}

void RE_Set2DWindow( int x, int y, int w, int h, float left, float right, float bottom, float top, float n, float f ) {
	const float screenTop = (float)( glConfig.vidHeight - ( y + h ) );

	(void)n;
	(void)f;
	if ( right == left || bottom == top ) {
		return;
	}
	r2d.active = qtrue;
	r2d.sx = (float)w / ( right - left );
	r2d.sy = (float)h / ( bottom - top );
	r2d.ox = (float)x - left * r2d.sx;
	r2d.oy = screenTop - top * r2d.sy;
	r2d.x0 = (float)x;
	r2d.y0 = screenTop;
	r2d.x1 = (float)( x + w );
	r2d.y1 = screenTop + (float)h;
}

void RE_Scissor( int x, int y, int width, int height ) {
	if ( !r2d.active ) {
		r2d.active = qtrue;
		r2d.ox = r2d.oy = 0;
		r2d.sx = r2d.sy = 1;
	}
	r2d.x0 = (float)x;
	r2d.y0 = (float)( glConfig.vidHeight - ( y + height ) );
	r2d.x1 = r2d.x0 + (float)width;
	r2d.y1 = r2d.y0 + (float)height;
}

static void R_2DPoint( float x, float y, float out[2] ) {
	out[0] = r2d.active ? r2d.ox + x * r2d.sx : x;
	out[1] = r2d.active ? r2d.oy + y * r2d.sy : y;
}

// Maps a picture into the window and clips it; qfalse when nothing is left.
qboolean R_2DWindowPic( float *x, float *y, float *w, float *h, float *s1, float *t1, float *s2, float *t2 ) {
	float a[2], b[2], ds, dt;

	if ( !r2d.active ) {
		return qtrue;
	}
	R_2DPoint( *x, *y, a );
	R_2DPoint( *x + *w, *y + *h, b );
	if ( b[0] <= a[0] || b[1] <= a[1] ) {
		return qfalse;
	}
	ds = ( *s2 - *s1 ) / ( b[0] - a[0] );
	dt = ( *t2 - *t1 ) / ( b[1] - a[1] );
	if ( a[0] < r2d.x0 ) { *s1 += ( r2d.x0 - a[0] ) * ds; a[0] = r2d.x0; }
	if ( a[1] < r2d.y0 ) { *t1 += ( r2d.y0 - a[1] ) * dt; a[1] = r2d.y0; }
	if ( b[0] > r2d.x1 ) { *s2 -= ( b[0] - r2d.x1 ) * ds; b[0] = r2d.x1; }
	if ( b[1] > r2d.y1 ) { *t2 -= ( b[1] - r2d.y1 ) * dt; b[1] = r2d.y1; }
	if ( b[0] <= a[0] || b[1] <= a[1] ) {
		return qfalse;
	}
	*x = a[0];
	*y = a[1];
	*w = b[0] - a[0];
	*h = b[1] - a[1];
	return qtrue;
}

static void R_PolyPic( int numVerts, const float xy[][2], const float st[][2], qhandle_t hShader ) {
	polyPicCommand_t *cmd;
	float screen[4][2];
	float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
	int i;

	if ( !tr.registered ) {
		return;
	}
	for ( i = 0; i < numVerts; i++ ) {
		R_2DPoint( xy[i][0], xy[i][1], screen[i] );
		minx = MIN( minx, screen[i][0] );
		miny = MIN( miny, screen[i][1] );
		maxx = MAX( maxx, screen[i][0] );
		maxy = MAX( maxy, screen[i][1] );
	}
	// wholly outside the clip rectangle
	if ( r2d.active && ( maxx <= r2d.x0 || maxy <= r2d.y0 || minx >= r2d.x1 || miny >= r2d.y1 ) ) {
		return;
	}
	cmd = R_GetCommandBuffer( sizeof( *cmd ) );
	if ( !cmd ) {
		return;
	}
	cmd->commandId = RC_POLY_PIC;
	cmd->shader = R_GetShaderByHandle( hShader );
	cmd->numVerts = numVerts;
	for ( i = 0; i < numVerts; i++ ) {
		cmd->xy[i][0] = screen[i][0];
		cmd->xy[i][1] = screen[i][1];
		cmd->st[i][0] = st[i][0];
		cmd->st[i][1] = st[i][1];
	}
}

// A picture repeated across the rectangle, its texture anchored to the
// coordinate origin (openmohaa's Draw_TilePic).
void RE_DrawTilePic( float x, float y, float w, float h, qhandle_t hShader ) {
	const image_t *image = R_ShaderImage( hShader );
	const float pw = image->uploadWidth > 0 ? (float)image->uploadWidth : 1.0f;
	const float ph = image->uploadHeight > 0 ? (float)image->uploadHeight : 1.0f;
	const float xy[4][2] = { { x, y }, { x + w, y }, { x + w, y + h }, { x, y + h } };
	const float st[4][2] = { { x / pw, y / ph }, { ( x + w ) / pw, y / ph }, { ( x + w ) / pw, ( y + h ) / ph },
		{ x / pw, ( y + h ) / ph } };

	R_PolyPic( 4, xy, st, hShader );
}

void RE_DrawTrianglePic( const vec2_t points[3], const vec2_t texCoords[3], qhandle_t hShader ) {
	R_PolyPic( 3, (const float (*)[2])points, (const float (*)[2])texCoords, hShader );
}

// A picture turned about its centre: sx and sy are the cosine and sine of
// the angle (openmohaa's Draw_StretchPic2, used for rotating meters).
void RE_DrawStretchPic2( float x, float y, float w, float h, float s1, float t1, float s2, float t2, float sx, float sy,
	qhandle_t hShader ) {
	const float cx = x + w * 0.5f, cy = y + h * 0.5f;
	const float hw = w * 0.5f, hh = h * 0.5f;
	const float corner[4][2] = { { -hw, -hh }, { hw, -hh }, { hw, hh }, { -hw, hh } };
	const float st[4][2] = { { s1, t1 }, { s2, t1 }, { s2, t2 }, { s1, t2 } };
	float xy[4][2];
	int i;

	for ( i = 0; i < 4; i++ ) {
		xy[i][0] = cx + corner[i][0] * sx - corner[i][1] * sy;
		xy[i][1] = cy + corner[i][0] * sy + corner[i][1] * sx;
	}
	R_PolyPic( 4, xy, st, hShader );
}

// Whether an image file is there, by the names the image loader tries.
qboolean RE_ImageExists( const char *name ) {
	// FAKK2 ships its pictures as .ftx under the .tga names shaders use
	static const char *const extensions[] = { "", ".ftx", ".tga", ".jpg", ".png" };
	char path[MAX_QPATH];
	int i;

	if ( !name || !name[0] ) {
		return qfalse;
	}
	for ( i = 0; i < ARRAY_LEN( extensions ); i++ ) {
		Q_strncpyz( path, name, sizeof( path ) );
		if ( extensions[i][0] ) {
			COM_StripExtension( name, path, sizeof( path ) );
			Q_strcat( path, sizeof( path ), extensions[i] );
		}
		if ( ri.FS_FileExists( path ) ) {
			return qtrue;
		}
	}
	return qfalse;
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

// virtualScreen: NULL for pixels, or the horizontal and vertical scale from
// the coordinates to the screen, a 0 meaning the screen over 640 by 480
// (openmohaa's R_DrawString)
void RE_DrawString( fontheader_t *font, const char *text, float x, float y, int maxLen, const float *virtualScreen ) {
	const float	sx = !virtualScreen ? 1.0f : virtualScreen[0] ? virtualScreen[0] : glConfig.vidWidth / 640.0f;
	const float	sy = !virtualScreen ? 1.0f : virtualScreen[1] ? virtualScreen[1] : glConfig.vidHeight / 480.0f;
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
