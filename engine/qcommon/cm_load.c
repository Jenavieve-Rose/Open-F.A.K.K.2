/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
// cmodel.c -- model loading

#include "cm_local.h"

#ifdef BSPC

#include "../bspc/l_qfiles.h"

void SetPlaneSignbits (cplane_t *out) {
	int	bits, j;

	// for fast box on planeside test
	bits = 0;
	for (j=0 ; j<3 ; j++) {
		if (out->normal[j] < 0) {
			bits |= 1<<j;
		}
	}
	out->signbits = bits;
}
#endif //BSPC

// to allow boxes to be treated as brush models, we allocate
// some extra indexes along with those needed by the map
#define	BOX_BRUSHES		1
#define	BOX_SIDES		6
#define	BOX_LEAFS		2
#define	BOX_PLANES		12

#define	LL(x) x=LittleLong(x)


clipMap_t	cm;
int			c_pointcontents;
int			c_traces, c_brush_traces, c_patch_traces, c_terrain_patch_traces;


byte		*cmod_base;

#ifndef BSPC
cvar_t		*cm_noAreas;
cvar_t		*cm_noCurves;
cvar_t		*cm_playerCurveClip;
cvar_t		*cm_FCMcacheall;
cvar_t		*cm_FCMdebug;
cvar_t		*cm_ter_usesphere;
#endif

cmodel_t	box_model;
cplane_t	*box_planes;
cbrush_t	*box_brush;

static unsigned int numleafbrushes;
static unsigned int g_iNumSideEquations;



void	CM_InitBoxHull (void);
void	CM_FloodAreaConnections (void);
int		CM_LoadLump( fileHandle_t handle, lump_t *lump, gamelump_t *glump, int size );
void	CM_FreeLump( gamelump_t *lump );


/*
===============================================================================

					MAP LOADING

===============================================================================
*/

/*
=================
CMod_LoadShaders
=================
*/
void CMod_LoadShaders( gamelump_t *l, int **shaderSubdivisions ) {
	dshader_t		*in;
	cshader_t		*out;
	obfuscation_t	*obfuscationList;
	int				i, count;

	*shaderSubdivisions = NULL;

	in = ( dshader_t * )l->buffer;
	if ( l->length % sizeof( dshader_t ) ) {
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	}
	count = l->length / sizeof( dshader_t );

	if (count < 1) {
		Com_Error (ERR_DROP, "Map with no shaders");
	}

	cm.shaders = Hunk_Alloc( count * sizeof( *cm.shaders ), h_dontcare);
	cm.numShaders = count;
	cm.fencemasks = NULL;

	*shaderSubdivisions = Hunk_AllocateTempMemory( count * sizeof( *shaderSubdivisions ) );
	obfuscationList = CM_SetupObfuscationMapping();

	out = cm.shaders;
	for ( i=0 ; i<count ; i++, in++, out++ ) {
		Q_strncpyz( out->shader, in->shader, sizeof( out->shader ) );
		out->contentFlags = LittleLong( in->contentFlags );
		out->surfaceFlags = LittleLong( in->surfaceFlags );
		out->mask = CM_GetFenceMask( in->fenceMaskImage );
		out->obfuscationWidthDensity = 0;
		if (out->contentFlags & CONTENTS_DONOTENTER) {
			CM_ObfuscationForShader(obfuscationList, out->shader, &out->obfuscationWidthDensity, &out->obfuscationHeightDensity);
		}
		( *shaderSubdivisions )[ i ] = LittleLong( in->subdivisions );
	}

	CM_ReleaseObfuscationMapping(obfuscationList);
}


/*
=================
CMod_LoadSubmodels
=================
*/
void CMod_LoadSubmodels( gamelump_t *l ) {
	dmodel_t	*in;
	cmodel_t	*out;
	int			i, j, count;
	int			*indexes;

	in = ( dmodel_t * )l->buffer;
	if (l->length % sizeof(*in))
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	count = l->length / sizeof(*in);

	if (count < 1)
		Com_Error (ERR_DROP, "Map with no models");
	cm.cmodels = Hunk_Alloc( count * sizeof( *cm.cmodels ), h_dontcare);
	cm.numSubModels = count;

	if ( count > MAX_SUBMODELS ) {
		Com_Error( ERR_DROP, "MAX_SUBMODELS exceeded" );
	}

	for ( i=0 ; i<count ; i++, in++, out++)
	{
		out = &cm.cmodels[i];

		for (j=0 ; j<3 ; j++)
		{	// spread the mins / maxs by a pixel
			out->mins[j] = LittleFloat (in->mins[j]) - 1;
			out->maxs[j] = LittleFloat (in->maxs[j]) + 1;
		}

		if ( i == 0 ) {
			continue;	// world model doesn't need other info
		}

		// make a "leaf" just to hold the model's brushes and surfaces
		out->leaf.numLeafBrushes = LittleLong( in->numBrushes );
		if( out->leaf.numLeafBrushes )
		{
			indexes = Hunk_Alloc( out->leaf.numLeafBrushes * 4, h_dontcare);
			out->leaf.firstLeafBrush = indexes - cm.leafbrushes;
			for( j = 0; j < out->leaf.numLeafBrushes; j++ ) {
				indexes[ j ] = LittleLong( in->firstBrush ) + j;
			}
		}
		else
		{
			out->leaf.firstLeafBrush = -1;
		}

		out->leaf.numLeafSurfaces = LittleLong( in->numSurfaces );
		if( out->leaf.numLeafSurfaces )
		{
			indexes = Hunk_Alloc( out->leaf.numLeafSurfaces * 4, h_dontcare);
			out->leaf.firstLeafSurface = indexes - cm.leafsurfaces;
			for( j = 0; j < out->leaf.numLeafSurfaces; j++ ) {
				indexes[ j ] = LittleLong( in->firstSurface ) + j;
			}
		}
		else
		{
			out->leaf.numLeafSurfaces = -1;
		}
	}
}


/*
=================
CMod_LoadNodes

=================
*/
void CMod_LoadNodes( gamelump_t *l ) {
	dnode_t		*in;
	int			child;
	cNode_t		*out;
	int			i, j, count;

	in = ( dnode_t * )l->buffer;
	if (l->length % sizeof(*in))
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	count = l->length / sizeof(*in);

	if (count < 1)
		Com_Error (ERR_DROP, "Map has no nodes");
	cm.nodes = Hunk_Alloc( count * sizeof( *cm.nodes ), h_dontcare);
	cm.numNodes = count;

	out = cm.nodes;

	for (i=0 ; i<count ; i++, out++, in++)
	{
		int planeNum = LittleLong( in->planeNum );
		if ( planeNum < 0 || planeNum >= cm.numPlanes ) {
			Com_Error( ERR_DROP, "CMod_LoadNodes: bad planeNum %i in %s", planeNum, cm.name );
		}
		out->plane = cm.planes + planeNum;
		for (j=0 ; j<2 ; j++)
		{
			child = LittleLong (in->children[j]);
			// children index nodes (>= 0) or leafs (-(leaf + 1)); leafs are loaded first
			if ( child >= count || ( child < 0 && -( child + 1 ) >= cm.numLeafs ) ) {
				Com_Error( ERR_DROP, "CMod_LoadNodes: bad child %i in %s", child, cm.name );
			}
			out->children[j] = child;
		}
	}
}

/*
=================
CM_BoundBrush

=================
*/
void CM_BoundBrush( cbrush_t *b ) {
	b->bounds[0][0] = -b->sides[0].plane->dist;
	b->bounds[1][0] = b->sides[1].plane->dist;

	b->bounds[0][1] = -b->sides[2].plane->dist;
	b->bounds[1][1] = b->sides[3].plane->dist;

	b->bounds[0][2] = -b->sides[4].plane->dist;
	b->bounds[1][2] = b->sides[5].plane->dist;
}


/*
=================
CMod_LoadBrushes

=================
*/
void CMod_LoadBrushes( gamelump_t *l ) {
	dbrush_t	*in;
	cbrush_t	*out;
	int			i, count;

	in = ( dbrush_t * )l->buffer;
	if (l->length % sizeof(*in)) {
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	}
	count = l->length / sizeof(*in);

	cm.brushes = Hunk_Alloc( ( BOX_BRUSHES + count ) * sizeof( *cm.brushes ), h_dontcare);
	cm.numBrushes = count;

	out = cm.brushes;

	for ( i=0 ; i<count ; i++, out++, in++ ) {
		int firstSide = LittleLong(in->firstSide);
		out->numsides = LittleLong(in->numSides);
		// CM_BoundBrush reads the six axial sides every brush starts with
		if ( firstSide < 0 || out->numsides < 6 || firstSide > cm.numBrushSides - out->numsides ) {
			Com_Error( ERR_DROP, "CMod_LoadBrushes: bad sides %i+%i in %s", firstSide, out->numsides, cm.name );
		}
		out->sides = cm.brushsides + firstSide;

		out->shaderNum = LittleLong( in->shaderNum );
		if ( out->shaderNum < 0 || out->shaderNum >= cm.numShaders ) {
			Com_Error( ERR_DROP, "CMod_LoadBrushes: bad shaderNum: %i", out->shaderNum );
		}
		out->contents = cm.shaders[out->shaderNum].contentFlags;

		CM_BoundBrush( out );
	}

}

/*
=================
CMod_LoadLeafs
=================
*/
void CMod_LoadLeafs( gamelump_t *l )
{
	int			i;
	cLeaf_t		*out;
	dleaf_t 	*in;
	int			count;

	in = ( dleaf_t * )l->buffer;
	if( l->length % sizeof( *in ) )
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	count = l->length / sizeof(*in);

	if (count < 1)
		Com_Error (ERR_DROP, "Map with no leafs");

	cm.leafs = Hunk_Alloc( ( BOX_LEAFS + count ) * sizeof( *cm.leafs ), h_dontcare);
	cm.numLeafs = count;

	out = cm.leafs;
	for( i = 0; i<count; i++, in++, out++ )
	{
		out->cluster = LittleLong( in->cluster );
		out->area = LittleLong( in->area );
		out->firstLeafBrush = LittleLong( in->firstLeafBrush );
		out->numLeafBrushes = LittleLong( in->numLeafBrushes );
		out->firstLeafSurface = LittleLong( in->firstLeafSurface );
		out->numLeafSurfaces = LittleLong( in->numLeafSurfaces );
		out->firstLeafTerrain = LittleLong( in->firstTerraPatch );
		out->numLeafTerrains = LittleLong( in->numTerraPatches );

		// the area count sizes the numAreas^2 portal table allocated below
		if( out->area < -1 || out->area >= MAX_MAP_AREAS || out->cluster < -1 || out->cluster >= MAX_MAP_LEAFS )
			Com_Error( ERR_DROP, "CM_LoadMap: leaf %i has a bad cluster or area in %s", i, cm.name );
		if( out->cluster >= cm.numClusters )
			cm.numClusters = out->cluster + 1;
		if( out->area >= cm.numAreas )
			cm.numAreas = out->area + 1;
	}

	cm.areas = Hunk_Alloc( cm.numAreas * sizeof( *cm.areas ), h_dontcare);
	cm.areaPortals = Hunk_Alloc( cm.numAreas * cm.numAreas * sizeof( *cm.areaPortals ), h_dontcare);
}

/*
=================
CMod_LoadLeafsOld
=================
*/
void CMod_LoadLeafsOld( gamelump_t *l )
{
	int				i;
	cLeaf_t			*out;
	dleaf_t_ver17 	*in;
	int				count;

	in = ( dleaf_t_ver17 * )l->buffer;
	if( l->length % sizeof( *in ) )
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	count = l->length / sizeof( *in );

	if( count < 1 )
		Com_Error( ERR_DROP, "Map with no leafs" );

	cm.leafs = Hunk_Alloc( ( BOX_LEAFS + count ) * sizeof( *cm.leafs ), h_dontcare);
	cm.numLeafs = count;

	out = cm.leafs;
	for( i = 0; i<count; i++, in++, out++ )
	{
		out->cluster = LittleLong( in->cluster );
		out->area = LittleLong( in->area );
		out->firstLeafBrush = LittleLong( in->firstLeafBrush );
		out->numLeafBrushes = LittleLong( in->numLeafBrushes );
		out->firstLeafSurface = LittleLong( in->firstLeafSurface );
		out->numLeafSurfaces = LittleLong( in->numLeafSurfaces );

		// the area count sizes the numAreas^2 portal table allocated below
		if( out->area < -1 || out->area >= MAX_MAP_AREAS || out->cluster < -1 || out->cluster >= MAX_MAP_LEAFS )
			Com_Error( ERR_DROP, "CM_LoadMap: leaf %i has a bad cluster or area in %s", i, cm.name );
		if( out->cluster >= cm.numClusters )
			cm.numClusters = out->cluster + 1;
		if( out->area >= cm.numAreas )
			cm.numAreas = out->area + 1;
	}

	cm.areas = Hunk_Alloc( cm.numAreas * sizeof( *cm.areas ), h_dontcare);
	cm.areaPortals = Hunk_Alloc( cm.numAreas * cm.numAreas * sizeof( *cm.areaPortals ), h_dontcare);
}

/*
=================
CMod_LoadPlanes
=================
*/
void CMod_LoadPlanes( gamelump_t *l )
{
	int			i, j;
	cplane_t	*out;
	dplane_t 	*in;
	int			count;
	int			bits;

	in = ( dplane_t * )l->buffer;
	if( l->length % sizeof( *in ) )
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	count = l->length / sizeof( *in );

	if (count < 1)
		Com_Error (ERR_DROP, "Map with no planes");
	cm.planes = Hunk_Alloc( ( BOX_PLANES + count ) * sizeof( *cm.planes ), h_dontcare);
	cm.numPlanes = count;

	out = cm.planes;

	for ( i=0 ; i<count ; i++, in++, out++)
	{
		bits = 0;
		for (j=0 ; j<3 ; j++)
		{
			out->normal[j] = LittleFloat (in->normal[j]);
			if (out->normal[j] < 0)
				bits |= 1<<j;
		}

		out->dist = LittleFloat (in->dist);
		out->type = PlaneTypeForNormal( out->normal );
		out->signbits = bits;
	}
}

/*
=================
CMod_LoadLeafBrushes
=================
*/
void CMod_LoadLeafBrushes( gamelump_t *l )
{
	int			i;
	int			*out;
	int		 	*in;
	int			count;

	in = ( int * )l->buffer;
	if( l->length % sizeof( *in ) )
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	count = l->length / sizeof(*in);

	cm.leafbrushes = Hunk_Alloc( (count + BOX_BRUSHES) * sizeof( *cm.leafbrushes ), h_dontcare);
	cm.numLeafBrushes = count;

	out = cm.leafbrushes;

	for ( i=0 ; i<count ; i++, in++, out++) {
		*out = LittleLong( *in );
	}
}

/*
=================
CMod_LoadLeafSurfaces
=================
*/
void CMod_LoadLeafSurfaces( gamelump_t *l )
{
	int			i;
	int			*out;
	int		 	*in;
	int			count;

	in = ( int * )l->buffer;
	if( l->length % sizeof( *in ) )
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	count = l->length / sizeof(*in);

	cm.leafsurfaces = Hunk_Alloc( count * sizeof( *cm.leafsurfaces ), h_dontcare);
	cm.numLeafSurfaces = count;

	out = cm.leafsurfaces;

	for ( i=0 ; i<count ; i++, in++, out++) {
		*out = LittleLong (*in);
	}
}

/*
=================
CMod_LoadSideEquations
=================
*/
void CMod_LoadSideEquations( gamelump_t *l )
{
	int					i, j;
	int					count;
	dsideequation_t		*out;
	dsideequation_t		*in;

	in = ( dsideequation_t * )l->buffer;
	if( l->length % sizeof( *in ) ) {
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	}
	count = l->length / sizeof( *in );

	if( !count )
	{
		cm.numSideEquations = 0;
		cm.sideequations = NULL;
		return;
	}

	cm.sideequations = Hunk_Alloc( count * sizeof( *cm.sideequations ), h_dontcare);
	cm.numSideEquations = count;

	out = cm.sideequations;

	for( i = 0; i<count; i++, in++, out++ ) {
		for( j = 0; j < 4; j++ ) {
			out->fSeq[ j ] = LittleFloat( in->fSeq[ j ] );
			out->fTeq[ j ] = LittleFloat( in->fTeq[ j ] );
		}
	}
}

/*
=================
CMod_LoadBrushSides
=================
*/
void CMod_LoadBrushSides( gamelump_t *l )
{
	int				i;
	cbrushside_t	*out;
	dbrushside_t 	*in;
	int				count;
	int				num;

	in = ( dbrushside_t * )l->buffer;
	if( l->length % sizeof( *in ) ) {
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	}
	count = l->length / sizeof(*in);

	cm.brushsides = Hunk_Alloc( ( BOX_SIDES + count ) * sizeof( *cm.brushsides ), h_dontcare);
	cm.numBrushSides = count;

	out = cm.brushsides;

	for ( i=0 ; i<count ; i++, in++, out++) {
		num = LittleLong( in->planeNum );
		if ( num < 0 || num >= cm.numPlanes ) {
			Com_Error( ERR_DROP, "CMod_LoadBrushSides: bad planeNum %i in %s", num, cm.name );
		}
		out->plane = &cm.planes[num];
		out->shaderNum = LittleLong( in->shaderNum );
		if ( out->shaderNum < 0 || out->shaderNum >= cm.numShaders ) {
			Com_Error( ERR_DROP, "CMod_LoadBrushSides: bad shaderNum: %i", out->shaderNum );
		}
		out->surfaceFlags = cm.shaders[out->shaderNum].surfaceFlags;

		num = LittleLong( in->equationNum );
		if ( num < 0 || ( num && num >= cm.numSideEquations ) ) {
			Com_Error( ERR_DROP, "CMod_LoadBrushSides: bad equationNum %i in %s", num, cm.name );
		}
		if( num ) {
			out->pEq = &cm.sideequations[ num ];
		} else {
			out->pEq = NULL;
		}
	}
}


/*
=================
CMod_LoadEntityString
=================
*/
void CMod_LoadEntityString( gamelump_t *l ) {
	cm.entityString = Hunk_Alloc( l->length, h_dontcare);
	cm.numEntityChars = l->length;
	Com_Memcpy( cm.entityString, l->buffer, l->length );
}

/*
=================
CMod_LoadVisibility
=================
*/
#define	VIS_HEADER	8
void CMod_LoadVisibility( gamelump_t *l ) {
	int		len;
	byte	*buf;

    len = l->length;
	if ( !len ) {
		cm.clusterBytes = ( cm.numClusters + 31 ) & ~31;
		cm.visibility = Hunk_Alloc( cm.clusterBytes, h_dontcare);
		Com_Memset( cm.visibility, 255, cm.clusterBytes );
		return;
	}
	buf = ( byte * )l->buffer;

	if ( len < VIS_HEADER ) {
		Com_Error( ERR_DROP, "CMod_LoadVisibility: short lump in %s", cm.name );
	}
	cm.vised = qtrue;
	cm.visibility = Hunk_Alloc( len, h_dontcare);
	cm.numClusters = LittleLong( ( ( int * )buf )[ 0 ] );
	cm.clusterBytes = LittleLong( ( ( int * )buf )[ 1 ] );
	if ( cm.numClusters < 0 || cm.clusterBytes < ( cm.numClusters + 7 ) / 8
		|| (long long)cm.numClusters * cm.clusterBytes > len - VIS_HEADER ) {
		Com_Error( ERR_DROP, "CMod_LoadVisibility: header does not match the lump in %s", cm.name );
	}
	Com_Memcpy( cm.visibility, buf + VIS_HEADER, len - VIS_HEADER );
}

//==================================================================


/*
=================
CMod_LoadPatches
=================
*/
#define	MAX_PATCH_VERTS		1024
void CMod_LoadPatches( gamelump_t *surfs, gamelump_t *verts, int *shaderSubdivisions ) {
	drawVert_t	*dv, *dv_p;
	dsurface_t	*in;
	int			count;
	int			i, j;
	int			c;
	cPatch_t	*patch;
	vec3_t		points[MAX_PATCH_VERTS];
	int			width, height;
	int			shaderNum;
	int			numVerts, firstVert;

	in = ( dsurface_t * )surfs->buffer;
	if( surfs->length % sizeof( *in ) )
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	cm.numSurfaces = count = surfs->length / sizeof(*in);
	cm.surfaces = Hunk_Alloc( cm.numSurfaces * sizeof( cm.surfaces[0] ), h_dontcare);
	memset( cm.surfaces, 0, cm.numSurfaces * sizeof( cm.surfaces[ 0 ] ) );

	dv = ( drawVert_t * )verts->buffer;
	if( verts->length % sizeof( *dv ) )
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	numVerts = verts->length / sizeof( *dv );

	// scan through all the surfaces, but only load patches,
	// not planar faces
	for ( i = 0 ; i < count ; i++, in++ ) {
		if ( LittleLong( in->surfaceType ) != MST_PATCH ) {
			assert(cm.surfaces[ i ] == 0);
			continue;		// ignore other surfaces
		}

		shaderNum = LittleLong( in->shaderNum );
		if ( shaderNum < 0 || shaderNum >= cm.numShaders ) {
			Com_Error( ERR_DROP, "CMod_LoadPatches: bad shaderNum %i in %s", shaderNum, cm.name );
		}
		if( !( cm.shaders[ shaderNum ].contentFlags & CONTENTS_SOLID ) &&
			!( cm.shaders[ shaderNum ].contentFlags & MASK_CLIP ) )
		{
			cm.surfaces[ i ] = NULL;
			continue;
		}

		cm.surfaces[ i ] = patch = Hunk_Alloc( sizeof( *patch ), h_dontcare);
		assert( cm.surfaces[ i ] != ( cPatch_t * )0 );
		assert( cm.surfaces[ i ] != ( cPatch_t * )0x4 );

		// load the full drawverts onto the stack
		width = LittleLong( in->patchWidth );
		height = LittleLong( in->patchHeight );
		if ( width < 1 || height < 1 || width > MAX_PATCH_VERTS || height > MAX_PATCH_VERTS ) {
			Com_Error( ERR_DROP, "CMod_LoadPatches: bad patch size %ix%i in %s", width, height, cm.name );
		}
		c = width * height;
		if ( c > MAX_PATCH_VERTS ) {
			Com_Error( ERR_DROP, "ParseMesh: MAX_PATCH_VERTS" );
		}
		firstVert = LittleLong( in->firstVert );
		if ( firstVert < 0 || firstVert > numVerts - c ) {
			Com_Error( ERR_DROP, "CMod_LoadPatches: vertices out of range in %s", cm.name );
		}

		dv_p = dv + firstVert;
		for ( j = 0 ; j < c ; j++, dv_p++ ) {
			points[j][0] = LittleFloat( dv_p->xyz[0] );
			points[j][1] = LittleFloat( dv_p->xyz[1] );
			points[j][2] = LittleFloat( dv_p->xyz[2] );
		}

		shaderNum = LittleLong( in->shaderNum );
		patch->shaderNum = shaderNum;
		patch->contents = cm.shaders[ shaderNum ].contentFlags;
		patch->surfaceFlags = cm.shaders[ shaderNum ].surfaceFlags;

		patch->subdivisions = shaderSubdivisions[ shaderNum ];
		if( patch->subdivisions < MIN_MAP_SUBDIVISIONS ) {
			patch->subdivisions = MIN_MAP_SUBDIVISIONS;
		}

		// create the internal facet structure
		patch->pc = CM_GeneratePatchCollide( width, height, points, patch->subdivisions );

	}

	Hunk_FreeTempMemory( shaderSubdivisions );
}

/*
=================
CMod_LoadTerrain
=================
*/
void CMod_LoadTerrain( gamelump_t *lump ) {
	int				numTerraPatches;
	int				i;
	cTerraPatch_t	*terraPatches;

	if( !lump->length )
		return;

	terraPatches = ( cTerraPatch_t * )lump->buffer;
	if( lump->length % sizeof( *terraPatches ) )
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	numTerraPatches = lump->length / sizeof( *terraPatches );
	cm.numTerrain = numTerraPatches;
	cm.terrain = ( cTerrain_t * )Hunk_Alloc( cm.numTerrain * sizeof( cm.terrain[ 0 ] ), h_dontcare);

	// Prepare collision
	CM_PrepareGenerateTerrainCollide();

	for( i = 0; i < numTerraPatches; i++ ) {
		CM_SwapTerraPatch(&terraPatches[i]);
		// Generate collision
		CM_GenerateTerrainCollide( &terraPatches[ i ], &cm.terrain[ i ].tc );
		cm.terrain[ i ].contents = cm.shaders[ terraPatches[ i ].iShader ].contentFlags;
		cm.terrain[ i ].surfaceFlags = cm.shaders[ terraPatches[ i ].iShader ].surfaceFlags;
		cm.terrain[ i ].shaderNum = terraPatches[ i ].iShader;
	}
}

/*
=================
CMod_LoadTerrainIndexes
=================
*/
void CMod_LoadTerrainIndexes( gamelump_t *lump ) {
	int		i;
	short	*in;

	if( !lump->length ) {
		cm.numLeafTerrains = 0;
		cm.leafterrains = NULL;
		return;
	}

	if( lump->length % sizeof( short ) ) {
		Com_Error( ERR_DROP, "CMod_LoadTerrainIndexes: funny lump size" );
	}

	cm.numLeafTerrains = lump->length / sizeof( short );
	cm.leafterrains = ( cTerrain_t ** )Hunk_Alloc( cm.numLeafTerrains * sizeof( cTerrain_t * ), h_dontcare);

	in = ( short * )lump->buffer;

	for( i = 0; i < cm.numLeafTerrains; i++, in++ )
	{
		cm.leafterrains[ i ] = &cm.terrain[ LittleShort( *in ) ];
	}
}


/*
=================
CM_ValidateMap

Range-checks the index lists the loaders above store without dereferencing:
leaf brush and surface lists, leaf clusters and areas, and submodel ranges.
=================
*/
static void CM_ValidateMap( void ) {
	int i;

	for ( i = 0; i < cm.numLeafBrushes; i++ ) {
		if ( cm.leafbrushes[i] < 0 || cm.leafbrushes[i] >= cm.numBrushes ) {
			Com_Error( ERR_DROP, "CM_LoadMap: leaf brush %i out of range in %s", i, cm.name );
		}
	}
	for ( i = 0; i < cm.numLeafSurfaces; i++ ) {
		if ( cm.leafsurfaces[i] < 0 || cm.leafsurfaces[i] >= cm.numSurfaces ) {
			Com_Error( ERR_DROP, "CM_LoadMap: leaf surface %i out of range in %s", i, cm.name );
		}
	}
	for ( i = 0; i < cm.numLeafs; i++ ) {
		const cLeaf_t *leaf = &cm.leafs[i];
		if ( leaf->firstLeafBrush < 0 || leaf->numLeafBrushes < 0
			|| leaf->firstLeafBrush > cm.numLeafBrushes - leaf->numLeafBrushes
			|| leaf->firstLeafSurface < 0 || leaf->numLeafSurfaces < 0
			|| leaf->firstLeafSurface > cm.numLeafSurfaces - leaf->numLeafSurfaces
			|| leaf->numLeafTerrains < 0 || ( leaf->numLeafTerrains
				&& ( leaf->firstLeafTerrain < 0 || leaf->firstLeafTerrain > cm.numLeafTerrains - leaf->numLeafTerrains ) ) ) {
			Com_Error( ERR_DROP, "CM_LoadMap: leaf %i lists out of range in %s", i, cm.name );
		}
		if ( leaf->cluster >= cm.numClusters || leaf->area >= MAX_MAP_AREAS ) {
			Com_Error( ERR_DROP, "CM_LoadMap: leaf %i cluster or area out of range in %s", i, cm.name );
		}
	}
	if ( cm.numAreas > MAX_MAP_AREAS ) {
		Com_Error( ERR_DROP, "CM_LoadMap: too many areas in %s", cm.name );
	}
}

static void CM_ValidateSubmodelLumps( const gamelump_t *l ) {
	const dmodel_t *in = ( const dmodel_t * )l->buffer;
	int i, count;

	if ( l->length % sizeof( *in ) ) {
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	}
	count = l->length / sizeof( *in );
	for ( i = 0; i < count; i++, in++ ) {
		int firstSurface = LittleLong( in->firstSurface ), numSurfaces = LittleLong( in->numSurfaces );
		int firstBrush = LittleLong( in->firstBrush ), numBrushes = LittleLong( in->numBrushes );
		if ( firstSurface < 0 || numSurfaces < 0 || firstSurface > cm.numSurfaces - numSurfaces
			|| firstBrush < 0 || numBrushes < 0 || firstBrush > cm.numBrushes - numBrushes ) {
			Com_Error( ERR_DROP, "CM_LoadMap: model %i out of range in %s", i, cm.name );
		}
	}
}

/*
===============================================================================

FAKK2 MAPS (BSP version 12)

Heavy Metal: F.A.K.K.2 maps use Ritual's 20-lump layout (qfiles.h in the
released game source, vendor/ritual/qcommon). Planes, nodes, brushes, leaf
lists, models, entities, visibility, surfaces and draw vertices share the
in-memory layout above. Three records are narrower than MOHAA's and are
widened here before the shared loaders see them: shaders have no fence-mask
image, leafs have no terrain or static-model lists, and brush sides have no
side equation. FAKK2 maps have no side equations or terrain lumps.

===============================================================================
*/

#define FAKK_BSP_IDENT		(('K'<<24)+('K'<<16)+('A'<<8)+'F')	// "FAKK"
#define FAKK_BSP_VERSION	12

enum {
	FAKK_LUMP_SHADERS,
	FAKK_LUMP_PLANES,
	FAKK_LUMP_LIGHTMAPS,
	FAKK_LUMP_SURFACES,
	FAKK_LUMP_DRAWVERTS,
	FAKK_LUMP_DRAWINDEXES,
	FAKK_LUMP_LEAFBRUSHES,
	FAKK_LUMP_LEAFSURFACES,
	FAKK_LUMP_LEAFS,
	FAKK_LUMP_NODES,
	FAKK_LUMP_BRUSHSIDES,
	FAKK_LUMP_BRUSHES,
	FAKK_LUMP_FOGS,
	FAKK_LUMP_MODELS,
	FAKK_LUMP_ENTITIES,
	FAKK_LUMP_VISIBILITY,
	FAKK_LUMP_LIGHTGRID,
	FAKK_LUMP_ENTLIGHTS,
	FAKK_LUMP_ENTLIGHTSVIS,
	FAKK_LUMP_LIGHTDEFS,
	FAKK_HEADER_LUMPS
};

typedef struct {
	int		ident;
	int		version;
	int		checksum;
	lump_t	lumps[ FAKK_HEADER_LUMPS ];
} fakk_dheader_t;

typedef struct {
	char	shader[ 64 ];
	int		surfaceFlags;
	int		contentFlags;
	int		subdivisions;
} fakk_dshader_t;

typedef struct {
	int		cluster;
	int		area;
	int		mins[ 3 ];
	int		maxs[ 3 ];
	int		firstLeafSurface;
	int		numLeafSurfaces;
	int		firstLeafBrush;
	int		numLeafBrushes;
} fakk_dleaf_t;

typedef struct {
	int		planeNum;
	int		shaderNum;
} fakk_dbrushside_t;

_Static_assert( sizeof( fakk_dheader_t ) == 172, "FAKK2 BSP header" );
_Static_assert( sizeof( fakk_dshader_t ) == 76, "FAKK2 dshader_t" );
_Static_assert( sizeof( fakk_dleaf_t ) == 48, "FAKK2 dleaf_t" );
_Static_assert( sizeof( fakk_dbrushside_t ) == 8, "FAKK2 dbrushside_t" );
_Static_assert( sizeof( dsurface_t ) == 108, "dsurface_t is shared with FAKK2" );
_Static_assert( sizeof( drawVert_t ) == 44, "drawVert_t is shared with FAKK2" );

/*
=================
CM_FakkWidenLump

Copies a lump of narrow FAKK2 records into temporary memory as the MOHAA
record the shared loader expects, zero-filling the fields FAKK2 lacks.
Free the result with CM_FreeLump before the source lump.
=================
*/
static void CM_FakkWidenLump( const gamelump_t *in, int inSize, gamelump_t *out, int outSize ) {
	int count, i;

	if ( in->length % inSize ) {
		Com_Error( ERR_DROP, "CM_LoadMap: funny lump size in %s", cm.name );
	}
	count = in->length / inSize;
	out->length = count * outSize;
	out->buffer = NULL;
	if ( !count ) {
		return;
	}
	out->buffer = Hunk_AllocateTempMemory( out->length );
	Com_Memset( out->buffer, 0, out->length );
	for ( i = 0; i < count; i++ ) {
		Com_Memcpy( ( byte * )out->buffer + i * outSize, ( const byte * )in->buffer + i * inSize, inSize );
	}
}

static void CM_LoadFakkLump( fileHandle_t h, fakk_dheader_t *header, int lumpNum, gamelump_t *glump ) {
	CM_LoadLump( h, &header->lumps[ lumpNum ], glump, 0 );
}

/*
=================
CM_LoadMapFAKK

Loads the collision data of a FAKK2 (version 12) map from an open file.
=================
*/
static void CM_LoadMapFAKK( fileHandle_t h, int fileLength ) {
	fakk_dheader_t	header;
	gamelump_t		lump, wide, lump2;
	int				*shaderSubdivisions;
	int				i;

	FS_Seek( h, 0, FS_SEEK_SET );
	if ( fileLength < ( int )sizeof( header ) || FS_Read( &header, sizeof( header ), h ) != ( int )sizeof( header ) ) {
		Com_Error( ERR_DROP, "CM_LoadMap: %s is shorter than its header", cm.name );
	}
	for ( i = 0; i < ( int )( sizeof( header ) / 4 ); i++ ) {
		( ( int * )&header )[ i ] = LittleLong( ( ( int * )&header )[ i ] );
	}
	for ( i = 0; i < FAKK_HEADER_LUMPS; i++ ) {
		const lump_t *l = &header.lumps[ i ];
		if ( l->filelen < 0 || l->fileofs < 0 || ( l->filelen && ( l->fileofs < ( int )sizeof( header )
			|| l->fileofs > fileLength - l->filelen ) ) ) {
			Com_Error( ERR_DROP, "CM_LoadMap: lump %i of %s is out of range", i, cm.name );
		}
	}

	CM_LoadFakkLump( h, &header, FAKK_LUMP_SHADERS, &lump );
	CM_FakkWidenLump( &lump, sizeof( fakk_dshader_t ), &wide, sizeof( dshader_t ) );
	CMod_LoadShaders( &wide, &shaderSubdivisions );
	CM_FreeLump( &wide );
	CM_FreeLump( &lump );

	CM_LoadFakkLump( h, &header, FAKK_LUMP_PLANES, &lump );
	CMod_LoadPlanes( &lump );
	CM_FreeLump( &lump );

	// CMod_LoadPatches frees shaderSubdivisions, so the two lumps are
	// released after it in the reverse order of their allocation
	CM_LoadFakkLump( h, &header, FAKK_LUMP_SURFACES, &lump );
	CM_LoadFakkLump( h, &header, FAKK_LUMP_DRAWVERTS, &lump2 );
	CMod_LoadPatches( &lump, &lump2, shaderSubdivisions );
	CM_FreeLump( &lump2 );
	CM_FreeLump( &lump );

	CM_LoadFakkLump( h, &header, FAKK_LUMP_LEAFBRUSHES, &lump );
	CMod_LoadLeafBrushes( &lump );
	CM_FreeLump( &lump );

	CM_LoadFakkLump( h, &header, FAKK_LUMP_LEAFSURFACES, &lump );
	CMod_LoadLeafSurfaces( &lump );
	CM_FreeLump( &lump );

	CM_LoadFakkLump( h, &header, FAKK_LUMP_LEAFS, &lump );
	CM_FakkWidenLump( &lump, sizeof( fakk_dleaf_t ), &wide, sizeof( dleaf_t ) );
	CMod_LoadLeafs( &wide );
	CM_FreeLump( &wide );
	CM_FreeLump( &lump );

	CM_LoadFakkLump( h, &header, FAKK_LUMP_NODES, &lump );
	CMod_LoadNodes( &lump );
	CM_FreeLump( &lump );

	cm.numSideEquations = 0;
	cm.sideequations = NULL;

	CM_LoadFakkLump( h, &header, FAKK_LUMP_BRUSHSIDES, &lump );
	CM_FakkWidenLump( &lump, sizeof( fakk_dbrushside_t ), &wide, sizeof( dbrushside_t ) );
	CMod_LoadBrushSides( &wide );
	CM_FreeLump( &wide );
	CM_FreeLump( &lump );

	CM_LoadFakkLump( h, &header, FAKK_LUMP_BRUSHES, &lump );
	CMod_LoadBrushes( &lump );
	CM_FreeLump( &lump );

	CM_LoadFakkLump( h, &header, FAKK_LUMP_MODELS, &lump );
	CM_ValidateSubmodelLumps( &lump );
	CMod_LoadSubmodels( &lump );
	CM_FreeLump( &lump );

	CM_LoadFakkLump( h, &header, FAKK_LUMP_ENTITIES, &lump );
	CMod_LoadEntityString( &lump );
	CM_FreeLump( &lump );

	CM_LoadFakkLump( h, &header, FAKK_LUMP_VISIBILITY, &lump );
	CMod_LoadVisibility( &lump );
	CM_FreeLump( &lump );

	cm.numTerrain = 0;
	cm.terrain = NULL;
	cm.numLeafTerrains = 0;
	cm.leafterrains = NULL;
}

//==================================================================

unsigned CM_Checksum( dheader_t *header ) {
	/*
	unsigned checksums[16];
	checksums[0] = CM_LumpChecksum(&header->lumps[LUMP_SHADERS]);
	checksums[1] = CM_LumpChecksum(&header->lumps[LUMP_LEAFS]);
	checksums[2] = CM_LumpChecksum(&header->lumps[LUMP_LEAFBRUSHES]);
	checksums[3] = CM_LumpChecksum(&header->lumps[LUMP_LEAFSURFACES]);
	checksums[4] = CM_LumpChecksum(&header->lumps[LUMP_PLANES]);
	checksums[5] = CM_LumpChecksum(&header->lumps[LUMP_BRUSHSIDES]);
	checksums[6] = CM_LumpChecksum(&header->lumps[LUMP_BRUSHES]);
	checksums[7] = CM_LumpChecksum(&header->lumps[LUMP_MODELS]);
	checksums[8] = CM_LumpChecksum(&header->lumps[LUMP_NODES]);
	checksums[9] = CM_LumpChecksum(&header->lumps[LUMP_SURFACES]);
	checksums[10] = CM_LumpChecksum(&header->lumps[LUMP_DRAWVERTS]);

	return LittleLong(Com_BlockChecksum(checksums, 11 * 4));
	*/
	return LittleLong(header->checksum);
}

/*
==================
CM_LoadLump

Loads a lump from the BSP file
==================
*/
int CM_LoadLump( fileHandle_t handle, lump_t *lump, gamelump_t *glump, int size )
{
	glump->buffer = NULL;
	glump->length = lump->filelen;

	if( lump->filelen ) {
		glump->buffer = Hunk_AllocateTempMemory( lump->filelen );

		if( FS_Seek( handle, lump->fileofs, FS_SEEK_SET ) < 0 ) {
			Com_Error( ERR_DROP, "CM_LoadLump: Error seeking to lump." );
		}

		FS_Read( glump->buffer, lump->filelen, handle );

		if( size ) {
			return lump->filelen / size;
		}
	}

	return 0;
}

/*
==================
CM_FreeLump

Free a previously allocated lump
==================
*/
void CM_FreeLump( gamelump_t *lump )
{
	if( lump->buffer )
	{
		Hunk_FreeTempMemory( lump->buffer );
		lump->buffer = NULL;
		lump->length = 0;
	}
}


/*
==================
CM_LoadMap

Loads in the map and all submodels
==================
*/
void CM_LoadMap( const char *name, qboolean clientload, int *checksum ) {
	gamelump_t		lump, lump2;
	int				*shaderSubdivisions;
	int				i;
	dheader_t		header;
	int				length;
	fileHandle_t	h;
	static unsigned	last_checksum;

	if ( !name || !name[0] ) {
		Com_Error( ERR_DROP, "CM_LoadMap: NULL name" );
	}

#ifndef BSPC
	cm_noAreas = Cvar_Get( "cm_noAreas", "0", CVAR_CHEAT );
	cm_noCurves = Cvar_Get( "cm_noCurves", "0", CVAR_CHEAT );
	cm_playerCurveClip = Cvar_Get( "cm_playerCurveClip", "1", CVAR_ARCHIVE | CVAR_CHEAT );
	cm_FCMcacheall = Cvar_Get( "cm_FCMcacheall", "0", CVAR_CHEAT );
	cm_FCMdebug = Cvar_Get( "cm_FCMdebug", "0", CVAR_CHEAT );
	cm_ter_usesphere = Cvar_Get( "cm_ter_usesphere", "1", CVAR_CHEAT );
#endif
	Com_DPrintf( "CM_LoadMap( %s, %i )\n", name, clientload );

	if ( !strcmp( cm.name, name ) && clientload ) {
		*checksum = last_checksum;
		return;
	}

	// free old stuff
	Com_Memset( &cm, 0, sizeof( cm ) );
	CM_ClearLevelPatches();

	if ( !name[0] ) {
		cm.numLeafs = 1;
		cm.numClusters = 1;
		cm.numAreas = 1;
		cm.cmodels = Hunk_Alloc( sizeof( *cm.cmodels ), h_dontcare);
		*checksum = 0;
		return;
	}

	// clear aliases
	Alias_Clear();

	//
	// load the file
	//
#ifndef BSPC
	length = (int)(FS_FOpenFileRead( name, &h, qtrue, qtrue ));
#else
	length = LoadQuakeFile((quakefile_t *) name, (void **)&buf);
#endif

	if( length <= 0 ) {
		Com_Error( ERR_DROP, "Couldn't load %s", name );
	}

	Com_Memset( &header, 0, sizeof( header ) );
	FS_Read( &header, sizeof( dheader_t ), h );

	last_checksum = LittleLong(header.checksum);
	*checksum = last_checksum;

	if ( LittleLong( header.ident ) == FAKK_BSP_IDENT && LittleLong( header.version ) == FAKK_BSP_VERSION ) {
		// name the map now so load errors can say which one failed
		Q_strncpyz( cm.name, name, sizeof( cm.name ) );
		CM_LoadMapFAKK( h, length );
		FS_FCloseFile( h );
		CM_ValidateMap();
		CM_InitBoxHull();
		CM_FloodAreaConnections();
		if ( clientload ) {
			cm.name[0] = 0;
		}
		return;
	}

	for (i=0 ; i<sizeof(dheader_t)/4 ; i++) {
		((int *)&header)[i] = LittleLong ( ((int *)&header)[i]);
	}

	if ( header.version < BSP_MIN_VERSION || header.version > BSP_MAX_VERSION ) {
		Com_Error (ERR_DROP, "CM_LoadMap: %s has wrong version number (%i should be between %i and %i)"
		, name, header.version, BSP_MIN_VERSION, BSP_MAX_VERSION );
	}

	cmod_base = ( byte * )&header;

	// load into heap
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_SHADERS ), &lump, 0);
	CMod_LoadShaders( &lump, &shaderSubdivisions );
	CM_FreeLump( &lump );
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_PLANES ), &lump, 0 );
	CMod_LoadPlanes( &lump );
	CM_FreeLump( &lump );
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_SURFACES ), &lump, 0 );
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_DRAWVERTS ), &lump2, 0 );
	CMod_LoadPatches( &lump, &lump2, shaderSubdivisions );
	CM_FreeLump( &lump2 );
	CM_FreeLump( &lump );
	cm.numLeafBrushes = CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_LEAFBRUSHES ), &lump, sizeof( int ) );
	CMod_LoadLeafBrushes( &lump );
	CM_FreeLump( &lump );
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_LEAFSURFACES ), &lump, 0 );
	CMod_LoadLeafSurfaces( &lump );
	CM_FreeLump( &lump );
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_LEAFS ), &lump, 0 );
	if( header.version >= 18 ) {
		CMod_LoadLeafs( &lump );
	} else {
		CMod_LoadLeafsOld( &lump );
	}
	CM_FreeLump( &lump );
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_NODES ), &lump, 0 );
	CMod_LoadNodes( &lump );
	CM_FreeLump( &lump );
	g_iNumSideEquations = CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_SIDEEQUATIONS ), &lump, 32 );
	CMod_LoadSideEquations( &lump );
	CM_FreeLump( &lump );
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_BRUSHSIDES ), &lump, 0 );
	CMod_LoadBrushSides( &lump );
	CM_FreeLump( &lump );
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_BRUSHES ), &lump, 0 );
	CMod_LoadBrushes( &lump );
	CM_FreeLump( &lump );
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_MODELS ), &lump, 0 );
	CMod_LoadSubmodels( &lump );
	CM_FreeLump( &lump );
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_ENTITIES ), &lump, 0 );
	CMod_LoadEntityString( &lump );
	CM_FreeLump( &lump );
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_VISIBILITY ), &lump, 0 );
	CMod_LoadVisibility( &lump );
	CM_FreeLump( &lump );
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_TERRAIN ), &lump, 0 );
	CMod_LoadTerrain( &lump );
	CM_FreeLump( &lump );
	CM_LoadLump( h, Q_GetLumpByVersion( &header, LUMP_TERRAININDEXES ), &lump, 0 );
	CMod_LoadTerrainIndexes( &lump );
	CM_FreeLump( &lump );
	FS_FCloseFile( h );
	CM_ValidateMap();
	CM_InitBoxHull();
	CM_FloodAreaConnections();

	// allow this to be cached if it is loaded by the server
	if ( !clientload ) {
		Q_strncpyz( cm.name, name, sizeof( cm.name ) );
	}

}

/*
==================
CM_ClearMap
==================
*/
void CM_ClearMap( void ) {
	Com_Memset( &cm, 0, sizeof( cm ) );
	CM_ClearLevelPatches();
}

/*
==================
CM_ClipHandleToModel
==================
*/
cmodel_t	*CM_ClipHandleToModel( clipHandle_t handle ) {
	if ( handle < 0 ) {
		Com_Error( ERR_DROP, "CM_ClipHandleToModel: bad handle %i", handle );
	}
	if ( handle < cm.numSubModels ) {
		return &cm.cmodels[handle];
	}
	if ( handle == BOX_MODEL_HANDLE ) {
		return &box_model;
	}
	if ( handle < MAX_SUBMODELS ) {
		Com_Error( ERR_DROP, "CM_ClipHandleToModel: bad handle %i < %i < %i",
			cm.numSubModels, handle, MAX_SUBMODELS );
	}
	Com_Error( ERR_DROP, "CM_ClipHandleToModel: bad handle %i", handle + MAX_SUBMODELS );

	return NULL;

}

/*
==================
CM_InlineModel
==================
*/
clipHandle_t	CM_InlineModel( int index ) {
	if ( index < 0 || index >= cm.numSubModels ) {
		Com_Error (ERR_DROP, "CM_InlineModel: bad number");
	}
	return index;
}

int		CM_NumClusters( void ) {
	return cm.numClusters;
}

int		CM_NumInlineModels( void ) {
	return cm.numSubModels;
}

char	*CM_EntityString( void ) {
	return cm.entityString;
}

const char	*CM_MapTime( void ) {
	const char *com_token;
	char *data;

	data = CM_EntityString();
	if( !data || *data != '{' ) {
		return NULL;
	}

	while( 1 )
	{
		com_token = COM_Parse( &data );
		if( !data || *com_token == '}' ) {
			break;
		}

		if( !strcmp( com_token, "map_time" ) )
		{
			com_token = COM_Parse( &data );
			if( com_token && *com_token != '}' ) {
				return com_token;
			} else {
				return "";
			}
		}
	}

	return "";
}

int		CM_LeafCluster( int leafnum ) {
	if (leafnum < 0 || leafnum >= cm.numLeafs) {
		Com_Error (ERR_DROP, "CM_LeafCluster: bad number");
	}
	return cm.leafs[leafnum].cluster;
}

int		CM_LeafArea( int leafnum ) {
	if ( leafnum < 0 || leafnum >= cm.numLeafs ) {
		Com_Error (ERR_DROP, "CM_LeafArea: bad number");
	}
	return cm.leafs[leafnum].area;
}

//=======================================================================


/*
===================
CM_InitBoxHull

Set up the planes and nodes so that the six floats of a bounding box
can just be stored out and get a proper clipping hull structure.
===================
*/
void CM_InitBoxHull (void)
{
	int			i;
	int			side;
	cplane_t	*p;
	cbrushside_t	*s;

	box_planes = &cm.planes[cm.numPlanes];

	box_brush = &cm.brushes[cm.numBrushes];
	box_brush->numsides = 6;
	box_brush->sides = cm.brushsides + cm.numBrushSides;
	box_brush->contents = CONTENTS_BBOX;

	box_model.leaf.numLeafBrushes = 1;
//	box_model.leaf.firstLeafBrush = cm.numBrushes;
	box_model.leaf.firstLeafBrush = cm.numLeafBrushes;
	cm.leafbrushes[cm.numLeafBrushes] = cm.numBrushes;

	for (i=0 ; i<6 ; i++)
	{
		side = i&1;

		// brush sides
		s = &cm.brushsides[cm.numBrushSides+i];
		s->plane = 	cm.planes + (cm.numPlanes+i*2+side);
		s->surfaceFlags = 0;

		// planes
		p = &box_planes[i*2];
		p->type = i>>1;
		p->signbits = 0;
		VectorClear (p->normal);
		p->normal[i>>1] = 1;

		p = &box_planes[i*2+1];
		p->type = 3 + (i>>1);
		p->signbits = 0;
		VectorClear (p->normal);
		p->normal[i>>1] = -1;

		SetPlaneSignbits( p );
	}
}

/*
===================
CM_TempBoxModel

To keep everything totally uniform, bounding boxes are turned into small
BSP trees instead of being compared directly.
Capsules are handled differently though.
===================
*/
clipHandle_t CM_TempBoxModel( const vec3_t mins, const vec3_t maxs, int contents ) {
	box_planes[0].dist = maxs[0];
	box_planes[1].dist = -maxs[0];
	box_planes[2].dist = mins[0];
	box_planes[3].dist = -mins[0];
	box_planes[4].dist = maxs[1];
	box_planes[5].dist = -maxs[1];
	box_planes[6].dist = mins[1];
	box_planes[7].dist = -mins[1];
	box_planes[8].dist = maxs[2];
	box_planes[9].dist = -maxs[2];
	box_planes[10].dist = mins[2];
	box_planes[11].dist = -mins[2];

	VectorCopy( mins, box_brush->bounds[0] );
	VectorCopy( maxs, box_brush->bounds[1] );
	box_brush->contents = contents;

	return BOX_MODEL_HANDLE;
}

/*
===================
CM_ModelBounds
===================
*/
void CM_ModelBounds( clipHandle_t model, vec3_t mins, vec3_t maxs ) {
	cmodel_t	*cmod;

	cmod = CM_ClipHandleToModel( model );
	VectorCopy( cmod->mins, mins );
	VectorCopy( cmod->maxs, maxs );
}

/*
===================
CM_ModelBoundsFromName
===================
*/
void CM_ModelBoundsFromName( const char *name, vec3_t mins, vec3_t maxs ) {
	clipHandle_t h;

	if( !name ) {
		Com_Error( ERR_DROP, "SV_SetBrushModel: NULL" );
	}

	if( *name != '*' ) {
		Com_Error( ERR_DROP, "SV_SetBrushModel: %s isn't a brush model", name );
	}

	h = CM_InlineModel( atoi( name + 1 ) );
	CM_ModelBounds( h, mins, maxs );
}

/*
===================
CM_VisibilityPointer
===================
*/
byte *CM_VisibilityPointer( void )
{
	if( cm.vised ) {
		return cm.visibility;
	} else {
		return NULL;
	}
}

/*
===================
CM_PrintBSPFileSizes
===================
*/
void CM_PrintBSPFileSizes( void )
{
	Com_Printf("%6u   sideequations         %7zu\n", g_iNumSideEquations, g_iNumSideEquations * sizeof(dsideequation_t));
	Com_Printf("%6u   leafbrushes           %7zu\n", numleafbrushes, numleafbrushes * sizeof(int));
}
