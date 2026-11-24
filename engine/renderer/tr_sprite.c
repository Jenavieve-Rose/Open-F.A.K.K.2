/*
===========================================================================
Copyright (C) 2023 the OpenMoHAA team
Copyright (C) 2026 Open-F.A.K.K.2

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later.
===========================================================================
*/
// tr_sprite.c - FAKK2 sprite models (chunk 5.8).
//
// A sprite model is a .spr name whose shader (the name without .spr) is
// drawn as a quad the size of its first image, times the shader's
// spritescale and the entity's scale, turned to the camera as the shader's
// spritegen says. Ported from openmohaa's renderergl1/tr_sprite.c onto
// Quake3e's tesselator.

#include "tr_local.h"

/*
=====================
R_RegisterSprite
=====================
*/
sprite_t *R_RegisterSprite( const char *name ) {
	char		shaderName[MAX_QPATH];
	shader_t	*shader;
	image_t		*image = NULL;
	sprite_t	*spr;

	COM_StripExtension( name, shaderName, sizeof( shaderName ) );
	shader = R_FindShader( shaderName, LIGHTMAP_NONE, qtrue );
	if ( !shader || shader->defaultShader ) {
		ri.Printf( PRINT_DEVELOPER, "R_RegisterSprite: no shader for %s\n", name );
		return NULL;
	}
	if ( shader->stages[0] ) {
		image = shader->stages[0]->bundle[0].image[0];
	}
	if ( !image ) {
		ri.Printf( PRINT_DEVELOPER, "R_RegisterSprite: shader %s has no image\n", shaderName );
		return NULL;
	}

	spr = ri.Hunk_Alloc( sizeof( *spr ), h_low );
	spr->shader = shader;
	spr->width = image->width;
	spr->height = image->height;
	spr->origin_x = spr->width * 0.5f;
	spr->origin_y = spr->height * 0.5f;
	spr->scale = shader->spriteScale > 0 ? shader->spriteScale : 1.0f;
	return spr;
}


/*
=====================
RB_SurfaceSpriteModel
=====================
*/
void RB_SurfaceSpriteModel( void ) {
	const trRefEntity_t	*ent = backEnd.currentEntity;
	const model_t		*model = R_GetModelByHandle( ent->e.hModel );
	const sprite_t		*sprite;
	vec3_t				up, right, norm;
	vec3_t				left;
	float				scale;
	color4ub_t			color;
	const vec3_t		*viewAxis = backEnd.viewParms.or.axis;

	if ( model->type != MOD_SPRITE || !model->sprite ) {
		return;
	}
	sprite = model->sprite;
	scale = sprite->scale * ( ent->e.scale > 0 ? ent->e.scale : 1.0f );

	switch ( sprite->shader->spriteGen ) {
	case SPRITE_PARALLEL_ORIENTED: {
		// the view plane, turned by the entity's roll (its axis[1] in the
		// plane of the view's right and up)
		const float y = ent->e.axis[1][1], z = ent->e.axis[1][2];
		const float len = sqrtf( y * y + z * z );
		const float cr = len > 0 ? y / len : 1.0f;
		const float sr = len > 0 ? z / len : 0.0f;
		int i;

		for ( i = 0; i < 3; i++ ) {
			up[i] = viewAxis[2][i] * cr - viewAxis[1][i] * sr;
			right[i] = viewAxis[1][i] * cr + viewAxis[2][i] * sr;
		}
		break;
	}
	case SPRITE_ORIENTED:
		VectorCopy( ent->e.axis[1], right );
		VectorCopy( ent->e.axis[2], up );
		break;
	case SPRITE_PARALLEL_UPRIGHT:
		if ( viewAxis[0][2] > 0.999f || viewAxis[0][2] < -0.999f ) {
			return; // looking straight up or down: the sprite is edge-on
		}
		VectorSet( up, 0.0f, 0.0f, 1.0f );
		VectorSet( right, viewAxis[0][1], -viewAxis[0][0], 0.0f );
		VectorNormalize( right );
		VectorSet( norm, -right[1], right[0], 0.0f );
		(void)norm;
		break;
	case SPRITE_PARALLEL:
	default:
		VectorCopy( viewAxis[2], up );
		if ( backEnd.viewParms.portalView == PV_MIRROR ) {
			VectorCopy( viewAxis[1], right );
		} else {
			VectorNegate( viewAxis[1], right );
		}
		break;
	}

	VectorScale( up, sprite->origin_y * scale, up );
	VectorScale( right, sprite->origin_x * scale, right );
	// RB_AddQuadStamp spans origin +/- left and +/- up
	VectorNegate( right, left );

	memcpy( color.rgba, ent->e.shaderRGBA, sizeof( color.rgba ) );
	RB_AddQuadStamp( ent->e.origin, left, up, color );
}
