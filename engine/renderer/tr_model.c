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
// tr_model.c -- model loading and caching
//
// Open-F.A.K.K.2 (chunk 5.6): Quake3e's MD3, MDR and IQM loaders are gone.
// FAKK2 models are the map's brush models, TIKI models (.tik, loaded and
// posed by tr_tikidata.cpp through engine/formats) and sprites (.spr,
// tr_sprite.c). The list of models, its handles and RE_BeginRegistration
// are Quake3e's.

#include "tr_local.h"
#include "tr_tikidata.h"

// TIKI surface flags (game/shared/q_shared.h, MDL_SURFACE_*): the low two
// bits offset the skin, then nodraw; crossfade draws two skins at once.
#define MDL_SURFACE_SKINOFFSET_MASK	3
#define MDL_SURFACE_NODRAW			( 1 << 2 )
#define MDL_SURFACE_CROSSFADE_SKINS	( 1 << 6 )

/*
** R_GetModelByHandle
*/
model_t	*R_GetModelByHandle( qhandle_t index ) {
	// out of range gets the default model
	if ( index < 1 || index >= tr.numModels ) {
		return tr.models[0];
	}
	return tr.models[index];
}

/*
** R_AllocModel
*/
model_t *R_AllocModel( void ) {
	model_t		*mod;

	if ( tr.numModels >= MAX_MOD_KNOWN ) {
		return NULL;
	}

	mod = ri.Hunk_Alloc( sizeof( *tr.models[tr.numModels] ), h_low );
	mod->index = tr.numModels;
	tr.models[tr.numModels] = mod;
	tr.numModels++;

	return mod;
}


/*
================
TIKI file access for tr_tikidata.cpp
================
*/
static int R_TikiReadFile( const char *path, void **buffer ) {
	void	*data;
	int		len;
	void	*copy;

	*buffer = NULL;
	len = ri.FS_ReadFile( path, &data );
	if ( len < 0 || !data ) {
		return -1;
	}
	copy = malloc( len > 0 ? len : 1 );
	if ( copy ) {
		memcpy( copy, data, len );
	}
	ri.FS_FreeFile( data );
	if ( !copy ) {
		return -1;
	}
	*buffer = copy;
	return len;
}

static void R_TikiLog( const char *message ) {
	ri.Printf( PRINT_DEVELOPER, "%s\n", message );
}


/*
================
R_LoadTiki
================
*/
static qboolean R_LoadTiki( model_t *mod, const char *name ) {
	rtiki_t	*tiki;
	int		i, j;

	tiki = RT_Load( name, R_TikiReadFile, R_TikiLog );
	if ( !tiki ) {
		return qfalse;
	}

	mod->type = MOD_TIKI;
	mod->tiki = tiki;
	mod->numLods = 1;
	mod->numSurfaces = RT_NumSurfaces( tiki );
	mod->surfaces = ri.Hunk_Alloc( mod->numSurfaces * sizeof( *mod->surfaces ), h_low );

	for ( i = 0; i < mod->numSurfaces; i++ ) {
		tikiSurface_t *surf = &mod->surfaces[i];
		const int flags = RT_SurfaceFlags( tiki, i );
		const int numShaders = RT_SurfaceNumShaders( tiki, i );

		surf->surfaceType = SF_TIKI;
		surf->model = mod;
		surf->index = i;
		surf->numShaders = numShaders;
		surf->shaders = ri.Hunk_Alloc( ( numShaders > 0 ? numShaders : 1 ) * sizeof( shader_t * ), h_low );
		if ( numShaders <= 0 ) {
			surf->numShaders = 1;
			surf->shaders[0] = tr.defaultShader;
			continue;
		}
		for ( j = 0; j < numShaders; j++ ) {
			const char *shaderName = RT_SurfaceShader( tiki, i, j );
			shader_t *sh;

			// .tik "surface" flags nomipmaps / nopicmip pick the image
			// flags; everything else in a TIKI shader is lit by vertex
			sh = R_FindShader( shaderName, LIGHTMAP_NONE, ( flags & ( 1 << 8 ) ) ? qfalse : qtrue );
			surf->shaders[j] = sh->defaultShader ? tr.defaultShader : sh;
		}
	}
	return qtrue;
}


/*
====================
RE_RegisterModel

Loads in a model for the given name

Zero will be returned if the model fails to load.
An entry will be retained for failed models as an
optimization to prevent disk rescanning if they are
asked for again.
====================
*/
qhandle_t RE_RegisterModel( const char *name ) {
	model_t		*mod;
	qhandle_t	hModel;
	const char	*ext;

	if ( !name || !name[0] ) {
		ri.Printf( PRINT_ALL, "RE_RegisterModel: NULL name\n" );
		return 0;
	}

	if ( strlen( name ) >= MAX_QPATH ) {
		ri.Printf( PRINT_ALL, "Model name exceeds MAX_QPATH\n" );
		return 0;
	}

	//
	// search the currently loaded models (the map's "*N" brush models are
	// registered by R_LoadSubmodels)
	//
	for ( hModel = 1 ; hModel < tr.numModels; hModel++ ) {
		mod = tr.models[hModel];
		if ( !Q_stricmp( mod->name, name ) ) {
			if( mod->type == MOD_BAD ) {
				return 0;
			}
			return hModel;
		}
	}

	// allocate a new model_t
	if ( ( mod = R_AllocModel() ) == NULL ) {
		ri.Printf( PRINT_WARNING, "RE_RegisterModel: R_AllocModel() failed for '%s'\n", name);
		return 0;
	}

	Q_strncpyz( mod->name, name, sizeof( mod->name ) );
	mod->type = MOD_BAD;
	mod->numLods = 0;

	// Open-F.A.K.K.2: each model loaded, for the verbose log (com_verbose)
	ri.Printf( PRINT_DEVELOPER, "...model %s\n", name );

	ext = COM_GetExtension( name );
	if ( !Q_stricmp( ext, "tik" ) ) {
		if ( R_LoadTiki( mod, name ) ) {
			return mod->index;
		}
	} else if ( !Q_stricmp( ext, "spr" ) ) {
		mod->sprite = R_RegisterSprite( name );
		if ( mod->sprite ) {
			mod->type = MOD_SPRITE;
			mod->numLods = 1;
			return mod->index;
		}
	}

	ri.Printf( PRINT_DEVELOPER, "RE_RegisterModel: %s did not load\n", name );
	return 0;
}


/*
================
R_ModelShutdown

TIKI data lives outside the hunk: free it when the hunk's models go.
================
*/
void R_ModelShutdown( void ) {
	int i;

	for ( i = 1; i < tr.numModels; i++ ) {
		model_t *mod = tr.models[i];
		if ( mod && mod->type == MOD_TIKI && mod->tiki ) {
			RT_Free( mod->tiki );
			mod->tiki = NULL;
			mod->type = MOD_BAD;
		}
	}
	RT_ClearPoseCache();
}


//=============================================================================

/*
** RE_BeginRegistration
*/
void RE_BeginRegistration( glconfig_t *glconfigOut ) {
	static int registrations;

	R_Init();

	// R_Init clears tr; the count must outlive it
	tr.registrationCount = ++registrations;

	*glconfigOut = glConfig;

	tr.viewCluster = -1;		// force markleafs to regenerate

	R_ClearFlares();

	RE_ClearScene();

	tr.registered = qtrue;
}

//=============================================================================

/*
===============
R_ModelInit
===============
*/
void R_ModelInit( void ) {
	model_t		*mod;

	// leave a space for NULL model
	tr.numModels = 0;

	mod = R_AllocModel();
	mod->type = MOD_BAD;
}


/*
================
R_Modellist_f
================
*/
void R_Modellist_f( void ) {
	static const char *types[] = { "bad", "brush", "tiki", "sprite" };
	int		i;
	model_t	*mod;

	for ( i = 1 ; i < tr.numModels; i++ ) {
		mod = tr.models[i];
		ri.Printf( PRINT_ALL, "%4i : %-6s %s\n", i, types[mod->type], mod->name );
	}
	ri.Printf( PRINT_ALL, "%i models\n", tr.numModels - 1 );
}


/*
====================
R_ModelBounds
====================
*/
void R_ModelBounds( qhandle_t handle, vec3_t mins, vec3_t maxs ) {
	model_t		*model;

	model = R_GetModelByHandle( handle );

	if ( model->type == MOD_BRUSH ) {
		VectorCopy( model->bmodel->bounds[0], mins );
		VectorCopy( model->bmodel->bounds[1], maxs );
		return;
	}
	if ( model->type == MOD_TIKI ) {
		const float scale = RT_Scale( model->tiki );
		RT_Bounds( model->tiki, mins, maxs );
		VectorScale( mins, scale, mins );
		VectorScale( maxs, scale, maxs );
		return;
	}
	if ( model->type == MOD_SPRITE ) {
		const float r = 0.5f * MAX( model->sprite->width, model->sprite->height ) * model->sprite->scale;
		VectorSet( mins, -r, -r, -r );
		VectorSet( maxs, r, r, r );
		return;
	}

	VectorClear( mins );
	VectorClear( maxs );
}


/*
====================
R_ModelAnimNumForName, R_ModelAnimNumFrames
====================
*/
int R_ModelAnimNumForName( qhandle_t handle, const char *name ) {
	const model_t *model = R_GetModelByHandle( handle );
	return ( model->type == MOD_TIKI && model->tiki ) ? RT_AnimNumForName( model->tiki, name ) : -1;
}

int R_ModelAnimNumFrames( qhandle_t handle, int anim ) {
	const model_t *model = R_GetModelByHandle( handle );
	if ( model->type != MOD_TIKI || !model->tiki || anim < 0 || anim >= RT_NumAnims( model->tiki ) ) {
		return -1;
	}
	return RT_AnimNumFrames( model->tiki, anim );
}


/*
====================
R_ModelName

The file a model handle was registered from, or NULL for an unused handle
(Open-F.A.K.K.2, chunk 6.1: cgame's TIKI_GetHandle names models by file).
====================
*/
const char *R_ModelName( qhandle_t handle ) {
	if ( handle < 1 || handle >= tr.numModels ) {
		return NULL;
	}
	return tr.models[handle]->name;
}


/*
====================
R_ModelRadius
====================
*/
float R_ModelRadius( qhandle_t handle ) {
	model_t	*model = R_GetModelByHandle( handle );
	vec3_t	mins, maxs;
	float	r0, r1;

	if ( model->type == MOD_TIKI && RT_Radius( model->tiki ) > 0 ) {
		return RT_Radius( model->tiki ) * RT_Scale( model->tiki );
	}
	R_ModelBounds( handle, mins, maxs );
	r0 = VectorLength( mins );
	r1 = VectorLength( maxs );
	return r0 > r1 ? r0 : r1;
}


/*
=================
R_TikiFogNum
=================
*/
static int R_TikiFogNum( const trRefEntity_t *ent, float radius ) {
	int			i, j;
	const fog_t	*fog;

	if ( tr.refdef.rdflags & RDF_NOWORLDMODEL ) {
		return 0;
	}
	for ( i = 1 ; i < tr.world->numfogs ; i++ ) {
		fog = &tr.world->fogs[i];
		for ( j = 0 ; j < 3 ; j++ ) {
			if ( ent->e.origin[j] - radius >= fog->bounds[1][j] ) {
				break;
			}
			if ( ent->e.origin[j] + radius <= fog->bounds[0][j] ) {
				break;
			}
		}
		if ( j == 3 ) {
			return i;
		}
	}
	return 0;
}


/*
=================
R_TikiLodFraction

The share of a surface's vertices to keep: all of them up close, fewer as
the model's projected size shrinks. The .tik lodscale and lodbias and the
r_lodscale and r_lodbias cvars move the curve.
=================
*/
static float R_TikiLodFraction( const trRefEntity_t *ent, const model_t *mod, float radius ) {
	float	lodScale, lodBias, dist, projected, f;
	vec3_t	delta;

	if ( ent->e.renderfx & RF_DEPTHHACK ) {
		return 1.0f; // the first-person weapon
	}
	RT_LodParms( mod->tiki, &lodScale, &lodBias );
	VectorSubtract( ent->e.origin, tr.viewParms.or.origin, delta );
	dist = VectorLength( delta );
	if ( dist < 1.0f ) {
		return 1.0f;
	}
	// radius on screen as a share of the view's width
	projected = radius / ( dist * tan( DEG2RAD( tr.viewParms.fovX * 0.5f ) ) );
	f = projected * 4.0f * lodScale * r_lodscale->value + lodBias + r_lodbias->value * 0.1f;
	if ( f > 1.0f ) {
		f = 1.0f;
	}
	if ( f < 0.05f ) {
		f = 0.05f;
	}
	return f;
}


/*
=================
R_AddTikiSurfaces

Ritual's rules for which shader a TIKI surface draws with: the entity's
customShader replaces every surface's (unless RF_CUSTOMSHADERPASS, which
draws it as a pass over the normal one); otherwise the skin is the entity's
skinNum plus the surface's skin-offset bits, falling back to the first; the
crossfade bit draws two neighbouring skins (openmohaa R_AddSkelSurfaces).
=================
*/
void R_AddTikiSurfaces( trRefEntity_t *ent ) {
	model_t		*mod = tr.currentModel;
	vec3_t		bounds[2];
	float		scale, radius;
	int			i, fogNum;
	qboolean	personalModel;
	shader_t	*shader;

	personalModel = (ent->e.renderfx & RF_THIRD_PERSON) && (tr.viewParms.portalView == PV_NONE);

	scale = RT_Scale( mod->tiki ) * ( ent->e.scale > 0 ? ent->e.scale : 1.0f );
	RT_Bounds( mod->tiki, bounds[0], bounds[1] );
	VectorScale( bounds[0], scale, bounds[0] );
	VectorScale( bounds[1], scale, bounds[1] );

	if ( R_CullLocalBox( (const vec3_t *)bounds ) == CULL_OUT ) {
		return;
	}

	if ( !personalModel || r_shadows->integer > 1 ) {
		R_SetupEntityLighting( &tr.refdef, ent );
	}

	radius = RadiusFromBounds( bounds[0], bounds[1] );
	fogNum = R_TikiFogNum( ent, radius );
	ent->lodFraction = R_TikiLodFraction( ent, mod, radius );

	for ( i = 0; i < mod->numSurfaces; i++ ) {
		tikiSurface_t	*surf = &mod->surfaces[i];
		const int		bits = i < MAX_MODEL_SURFACES ? ent->e.surfaces[i] : 0;
		int				skin;

		if ( bits & MDL_SURFACE_NODRAW ) {
			continue;
		}

		skin = ent->e.skinNum + ( bits & MDL_SURFACE_SKINOFFSET_MASK );
		if ( skin < 0 || skin >= surf->numShaders ) {
			skin = 0;
		}

		if ( ent->e.customShader && !( ent->e.renderfx & RF_CUSTOMSHADERPASS ) ) {
			shader = R_GetShaderByHandle( ent->e.customShader );
		} else {
			shader = surf->shaders[skin];
		}

		// Open-F.A.K.K.2: the shadows cg_shadows asks for (Quake3e's tr_mesh.c
		// adds them for MD3s; FAKK2's characters are TIKIs). The cgame marks
		// what casts them: 2 (stencil) for models with RF_SHADOW_PRECISE, 3
		// (complex: the model squashed onto the ground below it, the
		// projectionShadow shader) with RF_SHADOW_PLANE and the plane's
		// height; 1 is a blob the cgame lays itself (markShadow). Added even
		// when the model itself is not drawn, as Quake3e does
		if ( !personalModel && r_shadows->integer == 2 && fogNum == 0
			&& ( ent->e.renderfx & RF_SHADOW_PRECISE ) && !( ent->e.renderfx & RF_DEPTHHACK )
			&& shader->sort == SS_OPAQUE ) {
			R_AddDrawSurf( (void *)surf, tr.shadowShader, 0, 0 );
		}
		if ( r_shadows->integer == 3 && fogNum == 0 && ( ent->e.renderfx & RF_SHADOW_PLANE )
			&& shader->sort == SS_OPAQUE ) {
			R_AddDrawSurf( (void *)surf, tr.projectionShadowShader, 0, 0 );
		}

		if ( !personalModel ) {
			if ( ( bits & MDL_SURFACE_CROSSFADE_SKINS ) && surf->numShaders > 1 && !ent->e.customShader ) {
				skin = ent->e.skinNum + ( bits & 2 );
				if ( skin < 0 || skin + 1 >= surf->numShaders ) {
					skin = 0;
				}
				R_AddDrawSurf( (void *)surf, surf->shaders[skin], fogNum, 0 );
				R_AddDrawSurf( (void *)surf, surf->shaders[skin + 1], fogNum, 0 );
			} else {
				R_AddDrawSurf( (void *)surf, shader, fogNum, 0 );
				tr.needScreenMap |= shader->hasScreenMap;
			}
		}

		if ( ent->e.customShader && ( ent->e.renderfx & RF_CUSTOMSHADERPASS ) ) {
			R_AddDrawSurf( (void *)surf, R_GetShaderByHandle( ent->e.customShader ), fogNum, 0 );
		}
	}
}


/*
=================
RB_SurfaceTiki

Poses the entity's model (once per entity and frame: the pose cache in
tr_tikidata.cpp) and writes the surface into the tesselator.
=================
*/
void RB_SurfaceTiki( tikiSurface_t *surf ) {
	const trRefEntity_t	*ent = backEnd.currentEntity;
	const refEntity_t	*e = &ent->e;
	rtikiPose_t			pose;
	int					maxVerts, maxIndexes, numVerts, numIndexes, i, c;
	int					base;
	float				st[2 * SHADER_MAX_VERTEXES];
	int					indexes[SHADER_MAX_INDEXES];
	long long			key;
	float				scale;

#ifdef USE_VBO
	VBO_Flush();
	tess.surfType = SF_TIKI;
#endif

	maxVerts = RT_SurfaceMaxVerts( surf->model->tiki, surf->index );
	maxIndexes = RT_SurfaceMaxIndexes( surf->model->tiki, surf->index );
	if ( maxVerts <= 0 || maxVerts > SHADER_MAX_VERTEXES || maxIndexes > SHADER_MAX_INDEXES ) {
		return;
	}
	RB_CHECKOVERFLOW( maxVerts, maxIndexes );

	Com_Memset( &pose, 0, sizeof( pose ) );
	pose.anim = e->anim;
	pose.oldanim = e->oldanim;
	pose.frame = e->frame;
	pose.oldframe = e->oldframe;
	pose.backlerp = e->backlerp;
	pose.crossblendAnim = e->crossblend_anim;
	pose.crossblendFrame = e->crossblend_frame;
	pose.crossblendOldFrame = e->crossblend_oldframe;
	pose.crossblendBacklerp = e->crossblend_backlerp;
	pose.crossblendLerp = e->crossblend_lerp;
	pose.uselegs = e->uselegs;
	pose.usetorso = e->usetorso;
	pose.torsoAnim = e->torso_anim;
	pose.torsoOldAnim = e->torso_oldanim;
	pose.torsoFrame = e->torso_frame;
	pose.torsoOldFrame = e->torso_oldframe;
	pose.torsoBacklerp = e->torso_backlerp;
	pose.torsoCrossblendAnim = e->torso_crossblend_anim;
	pose.torsoCrossblendFrame = e->torso_crossblend_frame;
	pose.torsoCrossblendOldFrame = e->torso_crossblend_oldframe;
	pose.torsoCrossblendBacklerp = e->torso_crossblend_backlerp;
	pose.torsoCrossblendLerp = e->torso_crossblend_lerp;
	if ( !pose.uselegs && !pose.usetorso ) {
		pose.uselegs = 1; // the cgame always poses the legs without a torso anim
	}
	for ( i = 0; i < RT_NUM_BONE_CONTROLLERS && i < NUM_BONE_CONTROLLERS; i++ ) {
		pose.boneTag[i] = ( e->bone_quat[i][0] || e->bone_quat[i][1] || e->bone_quat[i][2] ) ? e->bone_tag[i] : -1;
		for ( c = 0; c < 4; c++ ) {
			pose.boneQuat[i][c] = e->bone_quat[i][c];
		}
	}

	// one pose per entity per scene: a frame draws several scenes (the
	// interface's inventory and HUD models each have one), whose entities
	// count from 0 again, so the scene is part of the key
	key = ( (long long)tr.frameCount * 64 + ( backEnd.viewParms.frameSceneNum & 63 ) ) * ( MAX_REFENTITIES + 1 )
		+ ( ent - backEnd.refdef.entities );

	base = tess.numVertexes;
	numVerts = RT_Surface( surf->model->tiki, &pose, key, surf->index, ent->lodFraction,
		tess.xyz[base], tess.normal[base], st, indexes, &numIndexes );
	if ( numVerts <= 0 ) {
		return;
	}

	scale = e->scale > 0 ? e->scale : 1.0f;
	for ( i = 0; i < numVerts; i++ ) {
		if ( scale != 1.0f ) {
			VectorScale( tess.xyz[base + i], scale, tess.xyz[base + i] );
		}
		tess.texCoords[0][base + i][0] = st[i * 2];
		tess.texCoords[0][base + i][1] = st[i * 2 + 1];
		tess.texCoords[1][base + i][0] = st[i * 2];
		tess.texCoords[1][base + i][1] = st[i * 2 + 1];
	}
	for ( i = 0; i < numIndexes; i++ ) {
		tess.indexes[tess.numIndexes + i] = base + indexes[i];
	}
	tess.numIndexes += numIndexes;
	tess.numVertexes += numVerts;
}
