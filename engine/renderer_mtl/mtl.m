// SPDX-License-Identifier: GPL-2.0-or-later
/*
===========================================================================
Open-F.A.K.K.2 - the Metal back end (chunks 5.12 to 5.14).

Draws what the front end (engine/renderer) asks for through rb_api.h, with
Metal on macOS. It follows Quake3e's vk.c, the Vulkan back end, step for
step: the same shaders (SPIR-V converted to MSL at build time,
cmake/msl.cmake), the same choice of shader functions and specialization
constants per pipeline definition (taken from vk.c's create_pipeline), the
same geometry layout and the same gamma pass. What differs is Metal's:
- descriptor sets become texture, sampler and buffer indices, from the
  generated binding table (mtl_bindings.c);
- Vulkan's clip space has +Y down and Metal's +Y up: the converted vertex
  shaders flip it, so front faces wind the other way here;
- clearing depth inside a frame starts a new render pass;
- every frame renders to an offscreen target that the gamma pass draws to
  the drawable (Vulkan's r_fbo path), and screenshots read the gamma
  pass's capture target;
- bloom, the screen map and flare tests are not drawn (FAKK2 uses none of
  the first two; flares fall back to always visible).

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later. The pipeline selection code below is from Quake3e's
vk.c (GPL-2.0-or-later, the Quake3e contributors).
===========================================================================
*/
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#undef ALIGN // the Darwin headers' ALIGN; q_shared.h has its own
#include "../renderer/tr_local.h"
#include "mtl_bindings.h"

#if !__has_feature( objc_arc )
#error "mtl.m is built with ARC"
#endif

#define MTL_FRAMES_IN_FLIGHT	3
#define MTL_STREAM_SIZE			( 32 * 1024 * 1024 )	// per frame: vertices, indices, uniforms
#define MTL_VERTEX_BUFFER_BASE	16						// vertex bindings 0..7 at buffer 16..23
#define MTL_UNIFORM_ALIGN		256

// The shader functions, by the names vk.c gives its modules (same shape as
// Vk_Instance.modules, so the selection code below is vk.c's).
static const struct {
	struct {
		const char *gen[3][2][2][2];	// tx[0,1,2], cl[0,1], env[0,1], fog[0,1]
		const char *ident1[2][2][2];	// tx[0,1], env[0,1], fog[0,1]
		const char *fixed[2][2][2];		// tx[0,1], env[0,1], fog[0,1]
		const char *light[2];			// fog[0,1]
	} vert;
	struct {
		const char *gen0_df;
		const char *gen[3][2][2];		// tx[0,1,2], cl[0,1], fog[0,1]
		const char *ident1[2][2];		// tx[0,1], fog[0,1]
		const char *fixed[2][2];		// tx[0,1], fog[0,1]
		const char *ent[1][2];			// tx[0], fog[0,1]
		const char *light[2][2];		// linear[0,1], fog[0,1]
	} frag;
	const char *color_fs, *color_vs, *fog_fs, *fog_vs, *dot_fs, *dot_vs, *gamma_fs, *gamma_vs;
} mtl_modules = {
	{
		{ { { { "vert_tx0", "vert_tx0_fog" }, { "vert_tx0_env", "vert_tx0_env_fog" } },
			{ { NULL, NULL }, { NULL, NULL } } },
		  { { { "vert_tx1", "vert_tx1_fog" }, { "vert_tx1_env", "vert_tx1_env_fog" } },
			{ { "vert_tx1_cl", "vert_tx1_cl_fog" }, { "vert_tx1_cl_env", "vert_tx1_cl_env_fog" } } },
		  { { { "vert_tx2", "vert_tx2_fog" }, { "vert_tx2_env", "vert_tx2_env_fog" } },
			{ { "vert_tx2_cl", "vert_tx2_cl_fog" }, { "vert_tx2_cl_env", "vert_tx2_cl_env_fog" } } } },
		{ { { "vert_tx0_ident1", "vert_tx0_ident1_fog" }, { "vert_tx0_ident1_env", "vert_tx0_ident1_env_fog" } },
		  { { "vert_tx1_ident1", "vert_tx1_ident1_fog" }, { "vert_tx1_ident1_env", "vert_tx1_ident1_env_fog" } } },
		{ { { "vert_tx0_fixed", "vert_tx0_fixed_fog" }, { "vert_tx0_fixed_env", "vert_tx0_fixed_env_fog" } },
		  { { "vert_tx1_fixed", "vert_tx1_fixed_fog" }, { "vert_tx1_fixed_env", "vert_tx1_fixed_env_fog" } } },
		{ "vert_light", "vert_light_fog" },
	},
	{
		"frag_tx0_df",
		{ { { "frag_tx0", "frag_tx0_fog" }, { NULL, NULL } },
		  { { "frag_tx1", "frag_tx1_fog" }, { "frag_tx1_cl", "frag_tx1_cl_fog" } },
		  { { "frag_tx2", "frag_tx2_fog" }, { "frag_tx2_cl", "frag_tx2_cl_fog" } } },
		{ { "frag_tx0_ident1", "frag_tx0_ident1_fog" }, { "frag_tx1_ident1", "frag_tx1_ident1_fog" } },
		{ { "frag_tx0_fixed", "frag_tx0_fixed_fog" }, { "frag_tx1_fixed", "frag_tx1_fixed_fog" } },
		{ { "frag_tx0_ent", "frag_tx0_ent_fog" } },
		{ { "frag_light", "frag_light_fog" }, { "frag_light_line", "frag_light_line_fog" } },
	},
	"color_frag_spv", "color_vert_spv", "fog_frag_spv", "fog_vert_spv", "dot_frag_spv", "dot_vert_spv",
	"gamma_frag_spv", "gamma_vert_spv",
};

// A pipeline definition, compiled
typedef struct {
	id<MTLRenderPipelineState>	state;
	id<MTLDepthStencilState>	depth;
	MTLCullMode					cull;
	MTLPrimitiveType			primitive;
	float						depthBias, slopeBias;
	MTLTriangleFillMode			fill;
	const mtlModuleBindings_t	*vs, *fs;
} mtlPipeline_t;

static struct {
	id<MTLDevice>				device;
	id<MTLCommandQueue>			queue;
	id<MTLLibrary>				library;
	CAMetalLayer				*layer;
	dispatch_semaphore_t		inFlight;

	// render targets
	id<MTLTexture>				color, depth, capture;
	id<MTLTexture>				colorMS;		// r_ext_multisample: the scene renders here and resolves into color
	NSUInteger					samples;		// 1 without multisampling
	int							width, height;

	// per frame
	id<MTLBuffer>				stream[MTL_FRAMES_IN_FLIGHT];
	int							frameIndex;
	uint32_t					streamOffset;
	qboolean					streamOverflow;
	id<MTLCommandBuffer>		cmd;
	id<MTLRenderCommandEncoder>	enc;
	qboolean					frameOpen;
	qboolean					frameSubmitted;

	// static geometry (the world VBO)
	id<MTLBuffer>				vbo;

	// pipelines: one per registry entry (one render pass here)
	mtlPipeline_t				pipelines[RB_MAX_PIPELINES];
	uint32_t					currentPipeline;
	id<MTLRenderPipelineState>	gammaPipeline, capturePipeline;

	// bound resources
	const image_t				*images[RB_DESC_COUNT];
	uint32_t					uniformOffset;
	qboolean					uniformValid;
	float						mvp[16];

	id<MTLBuffer>				indexBuffer;
	uint32_t					indexOffset;
	uint32_t					numIndexes;

	rbDepthRange_t				depthRange;
	MTLScissorRect				scissor;

	// the gamma pass's sampler (the images carry their own)
	id<MTLSamplerState>			clampSampler, linearSampler;

	id<MTLTexture>				white;
	qboolean					captureRequested;
	int							pipelineCount;
} mtl;

static void mtl_frame_check( const char *what );
static void mtl_update_descriptor_set( image_t *image, qboolean mipmap );

/*
=============================================================================

PIPELINES

=============================================================================
*/

static const mtlModuleBindings_t *mtl_bindings( const char *name )
{
	int i;
	for ( i = 0; i < mtl_numModuleBindings; i++ ) {
		if ( !strcmp( mtl_moduleBindings[i].name, name ) ) {
			return &mtl_moduleBindings[i];
		}
	}
	ri.Error( ERR_FATAL, "Metal: no shader %s in fakk2.metallib", name );
	return NULL;
}

static id<MTLFunction> mtl_function( const char *name, const floatint_t *spec, int numSpec, const int *specIsFloat )
{
	NSError *error = nil;
	id<MTLFunction> f;

	if ( spec ) {
		MTLFunctionConstantValues *values = [MTLFunctionConstantValues new];
		int i;
		for ( i = 0; i < numSpec; i++ ) {
			if ( specIsFloat[i] ) {
				[values setConstantValue:&spec[i].f type:MTLDataTypeFloat atIndex:i];
			} else {
				[values setConstantValue:&spec[i].i type:MTLDataTypeInt atIndex:i];
			}
		}
		f = [mtl.library newFunctionWithName:[NSString stringWithUTF8String:name] constantValues:values error:&error];
	} else {
		f = [mtl.library newFunctionWithName:[NSString stringWithUTF8String:name]];
	}
	if ( !f ) {
		ri.Error( ERR_FATAL, "Metal: shader %s: %s", name, error ? error.localizedDescription.UTF8String : "missing" );
	}
	return f;
}

static MTLBlendFactor mtl_src_blend( unsigned bits )
{
	switch ( bits & GLS_SRCBLEND_BITS ) {
	case GLS_SRCBLEND_ZERO:					return MTLBlendFactorZero;
	case GLS_SRCBLEND_ONE:					return MTLBlendFactorOne;
	case GLS_SRCBLEND_DST_COLOR:			return MTLBlendFactorDestinationColor;
	case GLS_SRCBLEND_ONE_MINUS_DST_COLOR:	return MTLBlendFactorOneMinusDestinationColor;
	case GLS_SRCBLEND_SRC_ALPHA:			return MTLBlendFactorSourceAlpha;
	case GLS_SRCBLEND_ONE_MINUS_SRC_ALPHA:	return MTLBlendFactorOneMinusSourceAlpha;
	case GLS_SRCBLEND_DST_ALPHA:			return MTLBlendFactorDestinationAlpha;
	case GLS_SRCBLEND_ONE_MINUS_DST_ALPHA:	return MTLBlendFactorOneMinusDestinationAlpha;
	case GLS_SRCBLEND_ALPHA_SATURATE:		return MTLBlendFactorSourceAlphaSaturated;
	default:								return MTLBlendFactorOne;
	}
}

static MTLBlendFactor mtl_dst_blend( unsigned bits )
{
	switch ( bits & GLS_DSTBLEND_BITS ) {
	case GLS_DSTBLEND_ZERO:					return MTLBlendFactorZero;
	case GLS_DSTBLEND_ONE:					return MTLBlendFactorOne;
	case GLS_DSTBLEND_SRC_COLOR:			return MTLBlendFactorSourceColor;
	case GLS_DSTBLEND_ONE_MINUS_SRC_COLOR:	return MTLBlendFactorOneMinusSourceColor;
	case GLS_DSTBLEND_SRC_ALPHA:			return MTLBlendFactorSourceAlpha;
	case GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA:	return MTLBlendFactorOneMinusSourceAlpha;
	case GLS_DSTBLEND_DST_ALPHA:			return MTLBlendFactorDestinationAlpha;
	case GLS_DSTBLEND_ONE_MINUS_DST_ALPHA:	return MTLBlendFactorOneMinusDestinationAlpha;
	default:								return MTLBlendFactorZero;
	}
}

// Vertex input, as vk.c's push_bind/push_attr build it
static MTLVertexDescriptor *mtl_vd;
static void push_bind( uint32_t binding, uint32_t stride )
{
	mtl_vd.layouts[MTL_VERTEX_BUFFER_BASE + binding].stride = stride;
	mtl_vd.layouts[MTL_VERTEX_BUFFER_BASE + binding].stepFunction = MTLVertexStepFunctionPerVertex;
}
static void push_attr( uint32_t location, uint32_t binding, MTLVertexFormat format )
{
	mtl_vd.attributes[location].format = format;
	mtl_vd.attributes[location].bufferIndex = MTL_VERTEX_BUFFER_BASE + binding;
	mtl_vd.attributes[location].offset = 0;
}

static void mtl_create_pipeline( const rbPipelineDef_t *def, mtlPipeline_t *out )
{
	const char *const *vs_module = NULL;
	const char *const *fs_module = NULL;
	floatint_t frag_spec_data[11];
	static const int specIsFloat[11] = { 0, 1, 1, 0, 0, 0, 0, 0, 1, 1, 0 };
	unsigned int atest_bits;
	unsigned int state_bits = def->state_bits;
	MTLRenderPipelineDescriptor *pd = [MTLRenderPipelineDescriptor new];
	MTLDepthStencilDescriptor *dd = [MTLDepthStencilDescriptor new];
	NSError *error = nil;

	mtl_vd = [MTLVertexDescriptor vertexDescriptor];

	switch ( def->shader_type ) {

		case TYPE_SIGNLE_TEXTURE_LIGHTING:
			vs_module = &mtl_modules.vert.light[0];
			fs_module = &mtl_modules.frag.light[0][0];
			break;

		case TYPE_SIGNLE_TEXTURE_LIGHTING_LINEAR:
			vs_module = &mtl_modules.vert.light[0];
			fs_module = &mtl_modules.frag.light[1][0];
			break;

		case TYPE_SIGNLE_TEXTURE_DF:
			state_bits |= GLS_DEPTHMASK_TRUE;
			vs_module = &mtl_modules.vert.ident1[0][0][0];
			fs_module = &mtl_modules.frag.gen0_df;
			break;

		case TYPE_SIGNLE_TEXTURE_FIXED_COLOR:
			vs_module = &mtl_modules.vert.fixed[0][0][0];
			fs_module = &mtl_modules.frag.fixed[0][0];
			break;

		case TYPE_SIGNLE_TEXTURE_FIXED_COLOR_ENV:
			vs_module = &mtl_modules.vert.fixed[0][1][0];
			fs_module = &mtl_modules.frag.fixed[0][0];
			break;

		case TYPE_SIGNLE_TEXTURE_ENT_COLOR:
			vs_module = &mtl_modules.vert.fixed[0][0][0];
			fs_module = &mtl_modules.frag.ent[0][0];
			break;

		case TYPE_SIGNLE_TEXTURE_ENT_COLOR_ENV:
			vs_module = &mtl_modules.vert.fixed[0][1][0];
			fs_module = &mtl_modules.frag.ent[0][0];
			break;

		case TYPE_SIGNLE_TEXTURE:
			vs_module = &mtl_modules.vert.gen[0][0][0][0];
			fs_module = &mtl_modules.frag.gen[0][0][0];
			break;

		case TYPE_SIGNLE_TEXTURE_ENV:
			vs_module = &mtl_modules.vert.gen[0][0][1][0];
			fs_module = &mtl_modules.frag.gen[0][0][0];
			break;

		case TYPE_SIGNLE_TEXTURE_IDENTITY:
			vs_module = &mtl_modules.vert.ident1[0][0][0];
			fs_module = &mtl_modules.frag.ident1[0][0];
			break;

		case TYPE_SIGNLE_TEXTURE_IDENTITY_ENV:
			vs_module = &mtl_modules.vert.ident1[0][1][0];
			fs_module = &mtl_modules.frag.ident1[0][0];
			break;

		case TYPE_MULTI_TEXTURE_ADD2_IDENTITY:
		case TYPE_MULTI_TEXTURE_MUL2_IDENTITY:
			vs_module = &mtl_modules.vert.ident1[1][0][0];
			fs_module = &mtl_modules.frag.ident1[1][0];
			break;

		case TYPE_MULTI_TEXTURE_ADD2_IDENTITY_ENV:
		case TYPE_MULTI_TEXTURE_MUL2_IDENTITY_ENV:
			vs_module = &mtl_modules.vert.ident1[1][1][0];
			fs_module = &mtl_modules.frag.ident1[1][0];
			break;

		case TYPE_MULTI_TEXTURE_ADD2_FIXED_COLOR:
		case TYPE_MULTI_TEXTURE_MUL2_FIXED_COLOR:
			vs_module = &mtl_modules.vert.fixed[1][0][0];
			fs_module = &mtl_modules.frag.fixed[1][0];
			break;

		case TYPE_MULTI_TEXTURE_ADD2_FIXED_COLOR_ENV:
		case TYPE_MULTI_TEXTURE_MUL2_FIXED_COLOR_ENV:
			vs_module = &mtl_modules.vert.fixed[1][1][0];
			fs_module = &mtl_modules.frag.fixed[1][0];
			break;

		case TYPE_MULTI_TEXTURE_MUL2:
		case TYPE_MULTI_TEXTURE_ADD2_1_1:
		case TYPE_MULTI_TEXTURE_ADD2:
			vs_module = &mtl_modules.vert.gen[1][0][0][0];
			fs_module = &mtl_modules.frag.gen[1][0][0];
			break;

		case TYPE_MULTI_TEXTURE_MUL2_ENV:
		case TYPE_MULTI_TEXTURE_ADD2_1_1_ENV:
		case TYPE_MULTI_TEXTURE_ADD2_ENV:
			vs_module = &mtl_modules.vert.gen[1][0][1][0];
			fs_module = &mtl_modules.frag.gen[1][0][0];
			break;

		case TYPE_MULTI_TEXTURE_MUL3:
		case TYPE_MULTI_TEXTURE_ADD3_1_1:
		case TYPE_MULTI_TEXTURE_ADD3:
			vs_module = &mtl_modules.vert.gen[2][0][0][0];
			fs_module = &mtl_modules.frag.gen[2][0][0];
			break;

		case TYPE_MULTI_TEXTURE_MUL3_ENV:
		case TYPE_MULTI_TEXTURE_ADD3_1_1_ENV:
		case TYPE_MULTI_TEXTURE_ADD3_ENV:
			vs_module = &mtl_modules.vert.gen[2][0][1][0];
			fs_module = &mtl_modules.frag.gen[2][0][0];
			break;

		case TYPE_BLEND2_ADD:
		case TYPE_BLEND2_MUL:
		case TYPE_BLEND2_ALPHA:
		case TYPE_BLEND2_ONE_MINUS_ALPHA:
		case TYPE_BLEND2_MIX_ALPHA:
		case TYPE_BLEND2_MIX_ONE_MINUS_ALPHA:
		case TYPE_BLEND2_DST_COLOR_SRC_ALPHA:
			vs_module = &mtl_modules.vert.gen[1][1][0][0];
			fs_module = &mtl_modules.frag.gen[1][1][0];
			break;

		case TYPE_BLEND2_ADD_ENV:
		case TYPE_BLEND2_MUL_ENV:
		case TYPE_BLEND2_ALPHA_ENV:
		case TYPE_BLEND2_ONE_MINUS_ALPHA_ENV:
		case TYPE_BLEND2_MIX_ALPHA_ENV:
		case TYPE_BLEND2_MIX_ONE_MINUS_ALPHA_ENV:
		case TYPE_BLEND2_DST_COLOR_SRC_ALPHA_ENV:
			vs_module = &mtl_modules.vert.gen[1][1][1][0];
			fs_module = &mtl_modules.frag.gen[1][1][0];
			break;

		case TYPE_BLEND3_ADD:
		case TYPE_BLEND3_MUL:
		case TYPE_BLEND3_ALPHA:
		case TYPE_BLEND3_ONE_MINUS_ALPHA:
		case TYPE_BLEND3_MIX_ALPHA:
		case TYPE_BLEND3_MIX_ONE_MINUS_ALPHA:
		case TYPE_BLEND3_DST_COLOR_SRC_ALPHA:
			vs_module = &mtl_modules.vert.gen[2][1][0][0];
			fs_module = &mtl_modules.frag.gen[2][1][0];
			break;

		case TYPE_BLEND3_ADD_ENV:
		case TYPE_BLEND3_MUL_ENV:
		case TYPE_BLEND3_ALPHA_ENV:
		case TYPE_BLEND3_ONE_MINUS_ALPHA_ENV:
		case TYPE_BLEND3_MIX_ALPHA_ENV:
		case TYPE_BLEND3_MIX_ONE_MINUS_ALPHA_ENV:
		case TYPE_BLEND3_DST_COLOR_SRC_ALPHA_ENV:
			vs_module = &mtl_modules.vert.gen[2][1][1][0];
			fs_module = &mtl_modules.frag.gen[2][1][0];
			break;

		case TYPE_COLOR_BLACK:
		case TYPE_COLOR_WHITE:
		case TYPE_COLOR_GREEN:
		case TYPE_COLOR_RED:
			vs_module = &mtl_modules.color_vs;
			fs_module = &mtl_modules.color_fs;
			break;

		case TYPE_FOG_ONLY:
			vs_module = &mtl_modules.fog_vs;
			fs_module = &mtl_modules.fog_fs;
			break;

		case TYPE_DOT:
			vs_module = &mtl_modules.dot_vs;
			fs_module = &mtl_modules.dot_fs;
			break;

		default:
			ri.Error(ERR_DROP, "create_pipeline: unknown shader type %i\n", def->shader_type);
			return;
	}

	if ( def->fog_stage ) {
		switch ( def->shader_type ) {
			case TYPE_FOG_ONLY:
			case TYPE_DOT:
			case TYPE_SIGNLE_TEXTURE_DF:
			case TYPE_COLOR_BLACK:
			case TYPE_COLOR_WHITE:
			case TYPE_COLOR_GREEN:
			case TYPE_COLOR_RED:
				break;
			default:
				// switch to fogged modules
				vs_module++;
				fs_module++;
				break;
		}
	}


	// ---- specialization data ----
	//Com_Memset( vert_spec_data, 0, sizeof( vert_spec_data ) );
	Com_Memset( frag_spec_data, 0, sizeof( frag_spec_data ) );

	//vert_spec_data[0] = def->clipping_plane ? 1 : 0;

	// fragment shader specialization data
	atest_bits = state_bits & GLS_ATEST_BITS;
	switch ( atest_bits ) {
		case GLS_ATEST_GT_0:
			frag_spec_data[0].i = 1; // not equal
			frag_spec_data[1].f = 0.0f;
			break;
		case GLS_ATEST_LT_80:
			frag_spec_data[0].i = 2; // less than
			frag_spec_data[1].f = 0.5f;
			break;
		case GLS_ATEST_GE_80:
			frag_spec_data[0].i = 3; // greater or equal
			frag_spec_data[1].f = 0.5f;
			break;
		default:
			frag_spec_data[0].i = 0;
			frag_spec_data[1].f = 0.0f;
			break;
	};

	// depth fragment threshold
	frag_spec_data[2].f = 0.85f;

	// no alpha to coverage: the targets are single-sampled

	// constant color
	switch ( def->shader_type ) {
		default: frag_spec_data[4].i = 0; break;
		case TYPE_COLOR_WHITE: frag_spec_data[4].i = 1; break;
		case TYPE_COLOR_GREEN: frag_spec_data[4].i = 2; break;
		case TYPE_COLOR_RED:   frag_spec_data[4].i = 3; break;
	}

	// abs lighting
	switch ( def->shader_type ) {
		case TYPE_SIGNLE_TEXTURE_LIGHTING:
		case TYPE_SIGNLE_TEXTURE_LIGHTING_LINEAR:
			frag_spec_data[5].i = def->abs_light ? 1 : 0;
		default:
			break;
	}

	// multutexture mode
	switch ( def->shader_type ) {
		case TYPE_MULTI_TEXTURE_MUL2_IDENTITY:
		case TYPE_MULTI_TEXTURE_MUL2_IDENTITY_ENV:
		case TYPE_MULTI_TEXTURE_MUL2_FIXED_COLOR:
		case TYPE_MULTI_TEXTURE_MUL2_FIXED_COLOR_ENV:
		case TYPE_MULTI_TEXTURE_MUL2:
		case TYPE_MULTI_TEXTURE_MUL2_ENV:
		case TYPE_MULTI_TEXTURE_MUL3:
		case TYPE_MULTI_TEXTURE_MUL3_ENV:
		case TYPE_BLEND2_MUL:
		case TYPE_BLEND2_MUL_ENV:
		case TYPE_BLEND3_MUL:
		case TYPE_BLEND3_MUL_ENV:
			frag_spec_data[6].i = 0;
			break;

		case TYPE_MULTI_TEXTURE_ADD2_IDENTITY:
		case TYPE_MULTI_TEXTURE_ADD2_IDENTITY_ENV:
		case TYPE_MULTI_TEXTURE_ADD2_FIXED_COLOR:
		case TYPE_MULTI_TEXTURE_ADD2_FIXED_COLOR_ENV:
		case TYPE_MULTI_TEXTURE_ADD2_1_1:
		case TYPE_MULTI_TEXTURE_ADD2_1_1_ENV:
		case TYPE_MULTI_TEXTURE_ADD3_1_1:
		case TYPE_MULTI_TEXTURE_ADD3_1_1_ENV:
			frag_spec_data[6].i = 1;
			break;

		case TYPE_MULTI_TEXTURE_ADD2:
		case TYPE_MULTI_TEXTURE_ADD2_ENV:
		case TYPE_MULTI_TEXTURE_ADD3:
		case TYPE_MULTI_TEXTURE_ADD3_ENV:
		case TYPE_BLEND2_ADD:
		case TYPE_BLEND2_ADD_ENV:
		case TYPE_BLEND3_ADD:
		case TYPE_BLEND3_ADD_ENV:
			frag_spec_data[6].i = 2;
			break;

		case TYPE_BLEND2_ALPHA:
		case TYPE_BLEND2_ALPHA_ENV:
		case TYPE_BLEND3_ALPHA:
		case TYPE_BLEND3_ALPHA_ENV:
			frag_spec_data[6].i = 3;
			break;

		case TYPE_BLEND2_ONE_MINUS_ALPHA:
		case TYPE_BLEND2_ONE_MINUS_ALPHA_ENV:
		case TYPE_BLEND3_ONE_MINUS_ALPHA:
		case TYPE_BLEND3_ONE_MINUS_ALPHA_ENV:
			frag_spec_data[6].i = 4;
			break;

		case TYPE_BLEND2_MIX_ALPHA:
		case TYPE_BLEND2_MIX_ALPHA_ENV:
		case TYPE_BLEND3_MIX_ALPHA:
		case TYPE_BLEND3_MIX_ALPHA_ENV:
			frag_spec_data[6].i = 5;
			break;

		case TYPE_BLEND2_MIX_ONE_MINUS_ALPHA:
		case TYPE_BLEND2_MIX_ONE_MINUS_ALPHA_ENV:
		case TYPE_BLEND3_MIX_ONE_MINUS_ALPHA:
		case TYPE_BLEND3_MIX_ONE_MINUS_ALPHA_ENV:
			frag_spec_data[6].i = 6;
			break;

		case TYPE_BLEND2_DST_COLOR_SRC_ALPHA:
		case TYPE_BLEND2_DST_COLOR_SRC_ALPHA_ENV:
		case TYPE_BLEND3_DST_COLOR_SRC_ALPHA:
		case TYPE_BLEND3_DST_COLOR_SRC_ALPHA_ENV:
			frag_spec_data[6].i = 7;
			break;

		default:
			break;
	}

	frag_spec_data[8].f = ((float)def->color.rgb) / 255.0;
	frag_spec_data[9].f = ((float)def->color.alpha) / 255.0;

	if ( def->fog_stage ) {
		frag_spec_data[10].i = def->acff;
	} else {
		frag_spec_data[10].i = 0;
	}


	// ---- vertex input ----
	switch ( def->shader_type ) {

		case TYPE_FOG_ONLY:
		case TYPE_DOT:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			break;

		case TYPE_COLOR_BLACK:
		case TYPE_COLOR_WHITE:
		case TYPE_COLOR_GREEN:
		case TYPE_COLOR_RED:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			break;

		case TYPE_SIGNLE_TEXTURE_DF:
		case TYPE_SIGNLE_TEXTURE_IDENTITY:
		case TYPE_SIGNLE_TEXTURE_FIXED_COLOR:
		case TYPE_SIGNLE_TEXTURE_ENT_COLOR:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 2, sizeof( vec2_t ) );					// st0 array
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 2, 2, MTLVertexFormatFloat2 );
			break;

		case TYPE_SIGNLE_TEXTURE:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 1, sizeof( color4ub_t ) );				// color array
			push_bind( 2, sizeof( vec2_t ) );					// st0 array
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 1, 1, MTLVertexFormatUChar4Normalized );
			push_attr( 2, 2, MTLVertexFormatFloat2 );
			break;

		case TYPE_SIGNLE_TEXTURE_ENV:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 1, sizeof( color4ub_t ) );				// color array
			//push_bind( 2, sizeof( vec2_t ) );					// st0 array
			push_bind( 5, sizeof( vec4_t ) );					// normals
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 1, 1, MTLVertexFormatUChar4Normalized );
			//push_attr( 2, 2, MTLVertexFormatUChar4Normalized );
			push_attr( 5, 5, MTLVertexFormatFloat4 );
			break;

		case TYPE_SIGNLE_TEXTURE_IDENTITY_ENV:
		case TYPE_SIGNLE_TEXTURE_FIXED_COLOR_ENV:
		case TYPE_SIGNLE_TEXTURE_ENT_COLOR_ENV:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 5, sizeof( vec4_t ) );					// normals
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 5, 5, MTLVertexFormatFloat4 );
			break;

		case TYPE_SIGNLE_TEXTURE_LIGHTING:
		case TYPE_SIGNLE_TEXTURE_LIGHTING_LINEAR:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 1, sizeof( vec2_t ) );					// st0 array
			push_bind( 2, sizeof( vec4_t ) );					// normals array
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 1, 1, MTLVertexFormatFloat2 );
			push_attr( 2, 2, MTLVertexFormatFloat4 );
			break;

		case TYPE_MULTI_TEXTURE_MUL2_IDENTITY:
		case TYPE_MULTI_TEXTURE_ADD2_IDENTITY:
		case TYPE_MULTI_TEXTURE_MUL2_FIXED_COLOR:
		case TYPE_MULTI_TEXTURE_ADD2_FIXED_COLOR:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 2, sizeof( vec2_t ) );					// st0 array
			push_bind( 3, sizeof( vec2_t ) );					// st1 array
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 2, 2, MTLVertexFormatFloat2 );
			push_attr( 3, 3, MTLVertexFormatFloat2 );
			break;

		case TYPE_MULTI_TEXTURE_MUL2_IDENTITY_ENV:
		case TYPE_MULTI_TEXTURE_ADD2_IDENTITY_ENV:
		case TYPE_MULTI_TEXTURE_MUL2_FIXED_COLOR_ENV:
		case TYPE_MULTI_TEXTURE_ADD2_FIXED_COLOR_ENV:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 3, sizeof( vec2_t ) );					// st1 array
			push_bind( 5, sizeof( vec4_t ) );					// normals
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 3, 3, MTLVertexFormatFloat2 );
			push_attr( 5, 5, MTLVertexFormatFloat4 );
			break;

		case TYPE_MULTI_TEXTURE_MUL2:
		case TYPE_MULTI_TEXTURE_ADD2_1_1:
		case TYPE_MULTI_TEXTURE_ADD2:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 1, sizeof( color4ub_t ) );				// color array
			push_bind( 2, sizeof( vec2_t ) );					// st0 array
			push_bind( 3, sizeof( vec2_t ) );					// st1 array
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 1, 1, MTLVertexFormatUChar4Normalized );
			push_attr( 2, 2, MTLVertexFormatFloat2 );
			push_attr( 3, 3, MTLVertexFormatFloat2 );
			break;

		case TYPE_MULTI_TEXTURE_MUL2_ENV:
		case TYPE_MULTI_TEXTURE_ADD2_1_1_ENV:
		case TYPE_MULTI_TEXTURE_ADD2_ENV:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 1, sizeof( color4ub_t ) );				// color array
			//push_bind( 2, sizeof( vec2_t ) );					// st0 array
			push_bind( 3, sizeof( vec2_t ) );					// st1 array
			push_bind( 5, sizeof( vec4_t ) );					// normals
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 1, 1, MTLVertexFormatUChar4Normalized );
			//push_attr( 2, 2, MTLVertexFormatFloat2 );
			push_attr( 3, 3, MTLVertexFormatFloat2 );
			push_attr( 5, 5, MTLVertexFormatFloat4 );
			break;

		case TYPE_MULTI_TEXTURE_MUL3:
		case TYPE_MULTI_TEXTURE_ADD3_1_1:
		case TYPE_MULTI_TEXTURE_ADD3:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 1, sizeof( color4ub_t ) );				// color array
			push_bind( 2, sizeof( vec2_t ) );					// st0 array
			push_bind( 3, sizeof( vec2_t ) );					// st1 array
			push_bind( 4, sizeof( vec2_t ) );					// st2 array
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 1, 1, MTLVertexFormatUChar4Normalized );
			push_attr( 2, 2, MTLVertexFormatFloat2 );
			push_attr( 3, 3, MTLVertexFormatFloat2 );
			push_attr( 4, 4, MTLVertexFormatFloat2 );
			break;

		case TYPE_MULTI_TEXTURE_MUL3_ENV:
		case TYPE_MULTI_TEXTURE_ADD3_1_1_ENV:
		case TYPE_MULTI_TEXTURE_ADD3_ENV:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 1, sizeof( color4ub_t ) );				// color array
			//push_bind( 2, sizeof( vec2_t ) );					// st0 array
			push_bind( 3, sizeof( vec2_t ) );					// st1 array
			push_bind( 4, sizeof( vec2_t ) );					// st2 array
			push_bind( 5, sizeof( vec4_t ) );					// normals
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 1, 1, MTLVertexFormatUChar4Normalized );
			//push_attr( 2, 2, MTLVertexFormatFloat2 );
			push_attr( 3, 3, MTLVertexFormatFloat2 );
			push_attr( 4, 4, MTLVertexFormatFloat2 );
			push_attr( 5, 5, MTLVertexFormatFloat4 );
			break;

		case TYPE_BLEND2_ADD:
		case TYPE_BLEND2_MUL:
		case TYPE_BLEND2_ALPHA:
		case TYPE_BLEND2_ONE_MINUS_ALPHA:
		case TYPE_BLEND2_MIX_ALPHA:
		case TYPE_BLEND2_MIX_ONE_MINUS_ALPHA:
		case TYPE_BLEND2_DST_COLOR_SRC_ALPHA:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 1, sizeof( color4ub_t ) );				// color0 array
			push_bind( 2, sizeof( vec2_t ) );					// st0 array
			push_bind( 3, sizeof( vec2_t ) );					// st1 array
			push_bind( 6, sizeof( color4ub_t ) );				// color1 array
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 1, 1, MTLVertexFormatUChar4Normalized );
			push_attr( 2, 2, MTLVertexFormatFloat2 );
			push_attr( 3, 3, MTLVertexFormatFloat2 );
			push_attr( 6, 6, MTLVertexFormatUChar4Normalized );
			break;

		case TYPE_BLEND2_ADD_ENV:
		case TYPE_BLEND2_MUL_ENV:
		case TYPE_BLEND2_ALPHA_ENV:
		case TYPE_BLEND2_ONE_MINUS_ALPHA_ENV:
		case TYPE_BLEND2_MIX_ALPHA_ENV:
		case TYPE_BLEND2_MIX_ONE_MINUS_ALPHA_ENV:
		case TYPE_BLEND2_DST_COLOR_SRC_ALPHA_ENV:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 1, sizeof( color4ub_t ) );				// color0 array
			//push_bind( 2, sizeof( vec2_t ) );					// st0 array
			push_bind( 3, sizeof( vec2_t ) );					// st1 array
			push_bind( 5, sizeof( vec4_t ) );					// normals
			push_bind( 6, sizeof( color4ub_t ) );				// color1 array
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 1, 1, MTLVertexFormatUChar4Normalized );
			//push_attr( 2, 2, MTLVertexFormatFloat2 );
			push_attr( 3, 3, MTLVertexFormatFloat2 );
			push_attr( 5, 5, MTLVertexFormatFloat4 );
			push_attr( 6, 6, MTLVertexFormatUChar4Normalized );
			break;

		case TYPE_BLEND3_ADD:
		case TYPE_BLEND3_MUL:
		case TYPE_BLEND3_ALPHA:
		case TYPE_BLEND3_ONE_MINUS_ALPHA:
		case TYPE_BLEND3_MIX_ALPHA:
		case TYPE_BLEND3_MIX_ONE_MINUS_ALPHA:
		case TYPE_BLEND3_DST_COLOR_SRC_ALPHA:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 1, sizeof( color4ub_t ) );				// color0 array
			push_bind( 2, sizeof( vec2_t ) );					// st0 array
			push_bind( 3, sizeof( vec2_t ) );					// st1 array
			push_bind( 4, sizeof( vec2_t ) );					// st2 array
			push_bind( 6, sizeof( color4ub_t ) );				// color1 array
			push_bind( 7, sizeof( color4ub_t ) );				// color2 array
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 1, 1, MTLVertexFormatUChar4Normalized );
			push_attr( 2, 2, MTLVertexFormatFloat2 );
			push_attr( 3, 3, MTLVertexFormatFloat2 );
			push_attr( 4, 4, MTLVertexFormatFloat2 );
			push_attr( 6, 6, MTLVertexFormatUChar4Normalized );
			push_attr( 7, 7, MTLVertexFormatUChar4Normalized );
			break;

		case TYPE_BLEND3_ADD_ENV:
		case TYPE_BLEND3_MUL_ENV:
		case TYPE_BLEND3_ALPHA_ENV:
		case TYPE_BLEND3_ONE_MINUS_ALPHA_ENV:
		case TYPE_BLEND3_MIX_ALPHA_ENV:
		case TYPE_BLEND3_MIX_ONE_MINUS_ALPHA_ENV:
		case TYPE_BLEND3_DST_COLOR_SRC_ALPHA_ENV:
			push_bind( 0, sizeof( vec4_t ) );					// xyz array
			push_bind( 1, sizeof( color4ub_t ) );				// color0 array
			//push_bind( 2, sizeof( vec2_t ) );					// st0 array
			push_bind( 3, sizeof( vec2_t ) );					// st1 array
			push_bind( 4, sizeof( vec2_t ) );					// st2 array
			push_bind( 5, sizeof( vec4_t ) );					// normals
			push_bind( 6, sizeof( color4ub_t ) );				// color1 array
			push_bind( 7, sizeof( color4ub_t ) );				// color2 array
			push_attr( 0, 0, MTLVertexFormatFloat4 );
			push_attr( 1, 1, MTLVertexFormatUChar4Normalized );
			//push_attr( 2, 2, MTLVertexFormatFloat2 );
			push_attr( 3, 3, MTLVertexFormatFloat2 );
			push_attr( 4, 4, MTLVertexFormatFloat2 );
			push_attr( 5, 5, MTLVertexFormatFloat4 );
			push_attr( 6, 6, MTLVertexFormatUChar4Normalized );
			push_attr( 7, 7, MTLVertexFormatUChar4Normalized );
			break;

		default:
			ri.Error( ERR_DROP, "%s: invalid shader type - %i", __func__, def->shader_type );
			break;
	}


	pd.vertexFunction = mtl_function( *vs_module, NULL, 0, NULL );
	pd.fragmentFunction = mtl_function( *fs_module, frag_spec_data, 11, specIsFloat );
	pd.vertexDescriptor = mtl_vd;
	pd.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
	pd.rasterSampleCount = mtl.samples > 1 ? mtl.samples : 1;
	pd.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
	pd.stencilAttachmentPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
	if ( def->primitives == LINE_LIST ) {
		pd.inputPrimitiveTopology = MTLPrimitiveTopologyClassLine;
	} else if ( def->primitives == POINT_LIST || def->shader_type == TYPE_DOT ) {
		pd.inputPrimitiveTopology = MTLPrimitiveTopologyClassPoint;
	} else {
		pd.inputPrimitiveTopology = MTLPrimitiveTopologyClassTriangle;
	}

	// blending and colour writes (vk.c)
	if ( def->shadow_phase == SHADOW_EDGES || def->shader_type == TYPE_SIGNLE_TEXTURE_DF || def->shader_type == TYPE_DOT ) {
		pd.colorAttachments[0].writeMask = MTLColorWriteMaskNone;
	} else {
		pd.colorAttachments[0].writeMask = MTLColorWriteMaskAll;
	}
	if ( state_bits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS ) ) {
		pd.colorAttachments[0].blendingEnabled = YES;
		pd.colorAttachments[0].sourceRGBBlendFactor = mtl_src_blend( state_bits );
		pd.colorAttachments[0].sourceAlphaBlendFactor = mtl_src_blend( state_bits );
		pd.colorAttachments[0].destinationRGBBlendFactor = mtl_dst_blend( state_bits );
		pd.colorAttachments[0].destinationAlphaBlendFactor = mtl_dst_blend( state_bits );
		pd.colorAttachments[0].rgbBlendOperation = MTLBlendOperationAdd;
		pd.colorAttachments[0].alphaBlendOperation = MTLBlendOperationAdd;
	}

	out->state = [mtl.device newRenderPipelineStateWithDescriptor:pd error:&error];
	if ( !out->state ) {
		ri.Error( ERR_FATAL, "Metal: pipeline %s/%s: %s", *vs_module, *fs_module, error.localizedDescription.UTF8String );
	}

	// depth and stencil (vk.c; depth is reversed)
	dd.depthWriteEnabled = ( state_bits & GLS_DEPTHMASK_TRUE ) ? YES : NO;
	if ( state_bits & GLS_DEPTHTEST_DISABLE ) {
		dd.depthCompareFunction = MTLCompareFunctionAlways;
	} else {
		dd.depthCompareFunction = ( state_bits & GLS_DEPTHFUNC_EQUAL ) ? MTLCompareFunctionEqual : MTLCompareFunctionGreaterEqual;
	}
	if ( def->shadow_phase != SHADOW_DISABLED ) {
		MTLStencilDescriptor *sd = [MTLStencilDescriptor new];
		if ( def->shadow_phase == SHADOW_EDGES ) {
			sd.stencilCompareFunction = MTLCompareFunctionAlways;
			sd.depthStencilPassOperation = ( def->face_culling == CT_FRONT_SIDED ) ? MTLStencilOperationIncrementClamp : MTLStencilOperationDecrementClamp;
		} else {
			sd.stencilCompareFunction = MTLCompareFunctionNotEqual;
			sd.depthStencilPassOperation = MTLStencilOperationKeep;
		}
		sd.stencilFailureOperation = MTLStencilOperationKeep;
		sd.depthFailureOperation = MTLStencilOperationKeep;
		sd.readMask = 255;
		sd.writeMask = 255;
		dd.frontFaceStencil = sd;
		dd.backFaceStencil = sd;
	}
	out->depth = [mtl.device newDepthStencilStateWithDescriptor:dd];

	// culling; Quake 3 winds front faces clockwise, which the Y flip turns
	// counter-clockwise (mtl_draw sets the winding)
	switch ( def->face_culling ) {
	case CT_TWO_SIDED:	out->cull = MTLCullModeNone; break;
	case CT_BACK_SIDED:	out->cull = def->mirror ? MTLCullModeBack : MTLCullModeFront; break;
	default:			out->cull = def->mirror ? MTLCullModeFront : MTLCullModeBack; break;
	}
	out->fill = ( state_bits & GLS_POLYMODE_LINE ) ? MTLTriangleFillModeLines : MTLTriangleFillModeFill;
	switch ( def->primitives ) {
	case LINE_LIST:			out->primitive = MTLPrimitiveTypeLine; break;
	case POINT_LIST:		out->primitive = MTLPrimitiveTypePoint; break;
	case TRIANGLE_STRIP:	out->primitive = MTLPrimitiveTypeTriangleStrip; break;
	default:				out->primitive = MTLPrimitiveTypeTriangle; break;
	}
	if ( def->shader_type == TYPE_DOT ) {
		out->primitive = MTLPrimitiveTypePoint;
	}
	if ( def->polygon_offset ) {
		out->depthBias = -r_offsetUnits->value;
		out->slopeBias = -r_offsetFactor->value;
	} else {
		out->depthBias = out->slopeBias = 0.0f;
	}
	out->vs = mtl_bindings( *vs_module );
	out->fs = mtl_bindings( *fs_module );
	mtl.pipelineCount++;
}

/*
=============================================================================

DEVICE, TARGETS AND FRAMES

=============================================================================
*/

static id<MTLTexture> mtl_target( MTLPixelFormat format, int width, int height, MTLTextureUsage usage )
{
	MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format
		width:(NSUInteger)width height:(NSUInteger)height mipmapped:NO];
	td.usage = usage;
	td.storageMode = MTLStorageModePrivate;
	return [mtl.device newTextureWithDescriptor:td];
}

// The offscreen colour and depth targets and the capture target, at the
// drawable's size.
// The sample count r_ext_multisample asks for (2, 4 or 8), rounded down to
// one the device supports; 1 without multisampling.
static NSUInteger mtl_sample_count( void )
{
	NSUInteger want = r_ext_multisample->integer >= 8 ? 8 : r_ext_multisample->integer >= 4 ? 4 : r_ext_multisample->integer >= 2 ? 2 : 1;
	while ( want > 1 && ![mtl.device supportsTextureSampleCount:want] ) {
		want /= 2;
	}
	return want;
}

static id<MTLTexture> mtl_target_ms( MTLPixelFormat format, int width, int height, NSUInteger samples )
{
	MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format
		width:(NSUInteger)width height:(NSUInteger)height mipmapped:NO];
	td.textureType = MTLTextureType2DMultisample;
	td.sampleCount = samples;
	td.usage = MTLTextureUsageRenderTarget;
	td.storageMode = MTLStorageModePrivate;
	return [mtl.device newTextureWithDescriptor:td];
}

static void mtl_create_targets( int width, int height )
{
	mtl.width = width;
	mtl.height = height;
	mtl.samples = mtl_sample_count();
	mtl.color = mtl_target( MTLPixelFormatRGBA8Unorm, width, height, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead );
	if ( mtl.samples > 1 ) {
		// multisampled scene targets; every pass resolves into color, which
		// the gamma and capture passes read as before
		mtl.colorMS = mtl_target_ms( MTLPixelFormatRGBA8Unorm, width, height, mtl.samples );
		mtl.depth = mtl_target_ms( MTLPixelFormatDepth32Float_Stencil8, width, height, mtl.samples );
	} else {
		mtl.colorMS = nil;
		mtl.depth = mtl_target( MTLPixelFormatDepth32Float_Stencil8, width, height, MTLTextureUsageRenderTarget );
	}
	mtl.capture = mtl_target( MTLPixelFormatRGBA8Unorm, width, height, MTLTextureUsageRenderTarget );
	rbs.captureActive = qtrue;
}

static void mtl_create_post_pipelines( void )
{
	// gamma pass (vk.c vk_create_post_process_pipeline, program 0 and 3)
	floatint_t spec[11];
	static const int specIsFloat[11] = { 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0 };
	MTLRenderPipelineDescriptor *pd = [MTLRenderPipelineDescriptor new];
	NSError *error = nil;

	Com_Memset( spec, 0, sizeof( spec ) );
	spec[0].f = 1.0f / r_gamma->value;
	spec[1].f = (float)( 1 << tr.overbrightBits );
	spec[2].f = r_greyscale->value;
	spec[7].i = r_dither->integer;
	spec[8].i = spec[9].i = spec[10].i = 255;

	pd.vertexFunction = mtl_function( mtl_modules.gamma_vs, NULL, 0, NULL );
	pd.fragmentFunction = mtl_function( mtl_modules.gamma_fs, spec, 11, specIsFloat );
	pd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
	mtl.gammaPipeline = [mtl.device newRenderPipelineStateWithDescriptor:pd error:&error];
	pd.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
	mtl.capturePipeline = [mtl.device newRenderPipelineStateWithDescriptor:pd error:&error];
	if ( !mtl.gammaPipeline || !mtl.capturePipeline ) {
		ri.Error( ERR_FATAL, "Metal: gamma pipeline: %s", error.localizedDescription.UTF8String );
	}
}

// The state struct holds Objective-C references, which ARC releases when
// they are set to nil: no memset over it.
static void mtl_reset_state( void )
{
	int i;

	for ( i = 0; i < RB_MAX_PIPELINES; i++ ) {
		mtl.pipelines[i].state = nil;
		mtl.pipelines[i].depth = nil;
		mtl.pipelines[i].vs = mtl.pipelines[i].fs = NULL;
	}
	for ( i = 0; i < MTL_FRAMES_IN_FLIGHT; i++ ) {
		mtl.stream[i] = nil;
	}
	mtl.cmd = nil;
	mtl.enc = nil;
	mtl.vbo = nil;
	mtl.indexBuffer = nil;
	mtl.color = mtl.depth = mtl.capture = mtl.white = nil;
	mtl.colorMS = nil;
	mtl.gammaPipeline = mtl.capturePipeline = nil;
	mtl.clampSampler = nil;
	mtl.linearSampler = nil;
	Com_Memset( mtl.images, 0, sizeof( mtl.images ) );
	mtl.frameIndex = 0;
	mtl.streamOffset = 0;
	mtl.streamOverflow = qfalse;
	mtl.frameOpen = qfalse;
	mtl.frameSubmitted = qfalse;
	mtl.currentPipeline = ~0U;
	mtl.uniformOffset = 0;
	mtl.uniformValid = qfalse;
	mtl.indexOffset = 0;
	mtl.numIndexes = 0;
	mtl.depthRange = DEPTH_RANGE_COUNT;
	mtl.pipelineCount = 0;
}

static void mtl_initialize( void )
{
	NSError *error = nil;
	NSString *path;
	int i, width, height;
	const char *libPath;

	mtl_reset_state();

	mtl.layer = (__bridge CAMetalLayer *)ri.MTL_GetLayer();
	if ( !mtl.layer ) {
		ri.Error( ERR_FATAL, "Metal: the window has no Metal layer" );
	}
	mtl.device = mtl.layer.device ? mtl.layer.device : MTLCreateSystemDefaultDevice();
	if ( !mtl.device ) {
		ri.Error( ERR_FATAL, "Metal: no device" );
	}
	mtl.layer.device = mtl.device;
	mtl.layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
	mtl.layer.framebufferOnly = YES;
	mtl.layer.maximumDrawableCount = 3;
	mtl.layer.displaySyncEnabled = ri.Cvar_VariableIntegerValue( "r_swapInterval" ) ? YES : NO;
	mtl.queue = [mtl.device newCommandQueue];
	mtl.inFlight = dispatch_semaphore_create( MTL_FRAMES_IN_FLIGHT );

	// the shaders: fakk2.metallib beside the program (fakkview), or in the
	// app's Resources
	libPath = ri.Cvar_VariableString( "r_metalLibrary" );
	if ( libPath && libPath[0] ) {
		path = [NSString stringWithUTF8String:libPath];
	} else {
		NSString *exe = [[NSBundle mainBundle] executablePath];
		path = [[exe stringByDeletingLastPathComponent] stringByAppendingPathComponent:@"fakk2.metallib"];
		if ( ![[NSFileManager defaultManager] fileExistsAtPath:path] ) {
			path = [[NSBundle mainBundle] pathForResource:@"fakk2" ofType:@"metallib"];
		}
	}
	mtl.library = path ? [mtl.device newLibraryWithURL:[NSURL fileURLWithPath:path] error:&error] : nil;
	if ( !mtl.library ) {
		ri.Error( ERR_FATAL, "Metal: could not load fakk2.metallib (%s)", error ? error.localizedDescription.UTF8String : "not found" );
	}

	for ( i = 0; i < MTL_FRAMES_IN_FLIGHT; i++ ) {
		mtl.stream[i] = [mtl.device newBufferWithLength:MTL_STREAM_SIZE options:MTLResourceStorageModeShared];
	}

	// the offscreen targets at the render size InitOpenGL chose (the
	// drawable's, or r_renderWidth by r_renderHeight with r_renderScale);
	// the gamma pass scales them to the drawable, as vk.c's does
	ri.Window_DrawableSize( &width, &height );
	mtl.layer.drawableSize = CGSizeMake( width, height );
	mtl_create_targets( glConfig.vidWidth > 0 ? glConfig.vidWidth : width, glConfig.vidHeight > 0 ? glConfig.vidHeight : height );

	// state the front end reads
	rbs.active = qtrue;
	rbs.fboActive = qtrue;
	rbs.clearAttachment = qtrue;
	rbs.fragmentStores = qfalse;
	rbs.wideLines = qfalse;
	rbs.maxBoundDescriptorSets = 8;
	rbs.renderPassIndex = RENDER_PASS_MAIN;

	glConfig.maxTextureSize = 8192;
	glConfig.maxActiveTextures = 8;
	glConfig.textureCompression = TC_NONE;
	glConfig.textureEnvAddAvailable = qtrue;
	Q_strncpyz( glConfig.vendor_string, "Apple", sizeof( glConfig.vendor_string ) );
	Q_strncpyz( glConfig.renderer_string, mtl.device.name.UTF8String, sizeof( glConfig.renderer_string ) );
	Q_strncpyz( glConfig.version_string, "Metal", sizeof( glConfig.version_string ) );
	glConfig.extensions_string[0] = '\0';

	mtl_create_post_pipelines();
	mtl.frameIndex = 0;

	// Open-F.A.K.K.2: what the Metal back end started with, always printed
	// (console and log), whatever com_verbose says.
	ri.Printf( PRINT_ALL, "----- [Metal] initialized -----\n" );
	ri.Printf( PRINT_ALL, "[Metal] device: %s (%s memory, %llu MB working set)\n", mtl.device.name.UTF8String,
		mtl.device.hasUnifiedMemory ? "unified" : "discrete",
		(unsigned long long)( mtl.device.recommendedMaxWorkingSetSize / ( 1024 * 1024 ) ) );
	ri.Printf( PRINT_ALL, "[Metal] drawable: %dx%d BGRA8, up to %d drawables\n", width, height,
		(int)mtl.layer.maximumDrawableCount );
	ri.Printf( PRINT_ALL, "[Metal] targets: %dx%d RGBA8 + Depth32Float_Stencil8, MSAA: %dx\n", mtl.width, mtl.height,
		(int)mtl.samples );
	ri.Printf( PRINT_ALL, "[Metal] API validation: %s\n",
		ri.Cvar_VariableIntegerValue( "r_validation" ) ? "requested" : "off" );
	ri.Printf( PRINT_ALL, "-------------------------------\n" );
}

static void mtl_init_descriptors( void )
{
	// Metal binds textures directly; nothing to allocate
}

static void mtl_wait_idle( void )
{
	if ( mtl.cmd && mtl.frameSubmitted ) {
		[mtl.cmd waitUntilCompleted];
	}
	{
		// wait for every frame in flight
		int i;
		for ( i = 0; i < MTL_FRAMES_IN_FLIGHT; i++ ) {
			dispatch_semaphore_wait( mtl.inFlight, DISPATCH_TIME_FOREVER );
		}
		for ( i = 0; i < MTL_FRAMES_IN_FLIGHT; i++ ) {
			dispatch_semaphore_signal( mtl.inFlight );
		}
	}
}

static void mtl_release_resources( void )
{
	uint32_t i;

	mtl_wait_idle();
	for ( i = rbs.pipelines_world_base; i < RB_MAX_PIPELINES; i++ ) {
		if ( mtl.pipelines[i].state ) {
			mtl.pipelineCount--;
		}
		mtl.pipelines[i].state = nil;
		mtl.pipelines[i].depth = nil;
	}
	mtl.vbo = nil;
}

static void mtl_shutdown( refShutdownCode_t code )
{
	int i;
	(void)code;

	mtl_wait_idle();
	for ( i = 0; i < RB_MAX_PIPELINES; i++ ) {
		mtl.pipelines[i].state = nil;
		mtl.pipelines[i].depth = nil;
	}
	Com_Memset( mtl.images, 0, sizeof( mtl.images ) );
	mtl.cmd = nil;
	mtl.enc = nil;
	mtl.color = mtl.depth = mtl.capture = nil;
	mtl.colorMS = nil;
	mtl.white = nil;
	mtl.vbo = nil;
	for ( i = 0; i < MTL_FRAMES_IN_FLIGHT; i++ ) {
		mtl.stream[i] = nil;
	}
	mtl.clampSampler = nil;
	mtl.linearSampler = nil;
	mtl.gammaPipeline = mtl.capturePipeline = nil;
	mtl.library = nil;
	mtl.queue = nil;
	mtl.device = nil;
	mtl.layer = nil;
	mtl.inFlight = nil;
	rbs.active = qfalse;
	rbs.captureActive = qfalse;
	rbs.pipelines_count = 0;
	ri.Window_Shutdown( code == REF_UNLOAD_DLL || code == REF_DESTROY_WINDOW ? qtrue : qfalse );
}

static void mtl_queue_wait_idle( void )
{
	mtl_wait_idle();
}

static void mtl_info( void )
{
	ri.Printf( PRINT_ALL, " Metal device: %s\n", mtl.device.name.UTF8String );
	ri.Printf( PRINT_ALL, " targets: %dx%d RGBA8 + Depth32Float_Stencil8, drawable BGRA8, %d sample%s\n", mtl.width, mtl.height,
		(int)mtl.samples, mtl.samples > 1 ? "s" : "" );
	ri.Printf( PRINT_ALL, "pipeline handles: %i\n", mtl.pipelineCount );
	ri.Printf( PRINT_ALL, "pipeline descriptors: %i, base: %i\n", rbs.pipelines_count, rbs.pipelines_world_base );
}

// Starts a render pass on the offscreen targets; colour and depth either
// kept or cleared.
static void mtl_begin_pass( qboolean clearColor, const float *color, qboolean clearDepth )
{
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];

	if ( mtl.enc ) {
		[mtl.enc endEncoding];
		mtl.enc = nil;
	}
	if ( mtl.colorMS ) {
		// the samples are kept for a later pass of the frame to load, and
		// resolved into color each time
		rp.colorAttachments[0].texture = mtl.colorMS;
		rp.colorAttachments[0].resolveTexture = mtl.color;
		rp.colorAttachments[0].storeAction = MTLStoreActionStoreAndMultisampleResolve;
	} else {
		rp.colorAttachments[0].texture = mtl.color;
		rp.colorAttachments[0].storeAction = MTLStoreActionStore;
	}
	rp.colorAttachments[0].loadAction = clearColor ? MTLLoadActionClear : MTLLoadActionLoad;
	if ( color ) {
		rp.colorAttachments[0].clearColor = MTLClearColorMake( color[0], color[1], color[2], color[3] );
	}
	rp.depthAttachment.texture = mtl.depth;
	rp.depthAttachment.loadAction = clearDepth ? MTLLoadActionClear : MTLLoadActionLoad;
	rp.depthAttachment.storeAction = MTLStoreActionStore;
	rp.depthAttachment.clearDepth = 0.0; // reversed depth
	rp.stencilAttachment.texture = mtl.depth;
	rp.stencilAttachment.loadAction = clearDepth ? MTLLoadActionClear : MTLLoadActionLoad;
	rp.stencilAttachment.storeAction = MTLStoreActionStore;
	rp.stencilAttachment.clearStencil = 0;

	mtl.enc = [mtl.cmd renderCommandEncoderWithDescriptor:rp];
	[mtl.enc setFrontFacingWinding:MTLWindingClockwise]; // as vk.c; the flipped Y lands on the same pixels
	mtl.currentPipeline = ~0U;
	mtl.depthRange = DEPTH_RANGE_COUNT;
}

static void mtl_begin_frame( void )
{
	int width, height;

	if ( mtl.frameOpen ) {
		return;
	}
	dispatch_semaphore_wait( mtl.inFlight, DISPATCH_TIME_FOREVER );
	// Open-F.A.K.K.2: vertical sync (r_swapInterval) follows the setting
	mtl.layer.displaySyncEnabled = ri.Cvar_VariableIntegerValue( "r_swapInterval" ) ? YES : NO;
	mtl.frameIndex = ( mtl.frameIndex + 1 ) % MTL_FRAMES_IN_FLIGHT;
	mtl.streamOffset = 0;
	mtl.streamOverflow = qfalse;
	mtl.frameSubmitted = qfalse;

	// a resized or moved window: the drawable follows it; the offscreen
	// targets keep the render size until vid_restart, as with Vulkan
	ri.Window_DrawableSize( &width, &height );
	if ( width > 0 && height > 0 && ( width != (int)mtl.layer.drawableSize.width || height != (int)mtl.layer.drawableSize.height ) ) {
		mtl.layer.drawableSize = CGSizeMake( width, height );
	}

	mtl.cmd = [mtl.queue commandBuffer];
	{
		dispatch_semaphore_t sem = mtl.inFlight;
		[mtl.cmd addCompletedHandler:^( id<MTLCommandBuffer> buffer ) {
			(void)buffer;
			dispatch_semaphore_signal( sem );
		}];
	}
	mtl.frameOpen = qtrue;
	mtl_begin_pass( qtrue, NULL, qtrue );
	mtl.uniformValid = qfalse;
	Com_Memset( mtl.images, 0, sizeof( mtl.images ) );
}

static void mtl_post_pass( id<MTLTexture> target, id<MTLRenderPipelineState> pipeline )
{
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
	id<MTLRenderCommandEncoder> enc;

	rp.colorAttachments[0].texture = target;
	rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
	rp.colorAttachments[0].storeAction = MTLStoreActionStore;
	enc = [mtl.cmd renderCommandEncoderWithDescriptor:rp];
	[enc setRenderPipelineState:pipeline];
	{
		// r_renderScale 3 and 4 keep the render's aspect in the drawable
		const int scaleMode = ( target == mtl.capture ) ? 0 : r_renderScale->integer;
		const double tw = (double)target.width, th = (double)target.height;
		MTLViewport vp = { 0, 0, tw, th, 0, 1 };
		if ( ( scaleMode == 3 || scaleMode == 4 ) && mtl.width > 0 && mtl.height > 0 ) {
			const double s = MIN( tw / mtl.width, th / mtl.height );
			vp.width = mtl.width * s;
			vp.height = mtl.height * s;
			vp.originX = ( tw - vp.width ) * 0.5;
			vp.originY = ( th - vp.height ) * 0.5;
		}
		[enc setViewport:vp];
	}
	[enc setFragmentTexture:mtl.color atIndex:(NSUInteger)mtl_bindings( mtl_modules.gamma_fs )->texture[0]];
	[enc setFragmentSamplerState:( target != mtl.capture && ( r_renderScale->integer == 2 || r_renderScale->integer == 4 ) ) ? mtl.linearSampler : mtl.clampSampler
		atIndex:(NSUInteger)mtl_bindings( mtl_modules.gamma_fs )->sampler[0]];
	[enc drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
	[enc endEncoding];
}

static void mtl_end_frame( void )
{
	id<CAMetalDrawable> drawable;

	if ( !mtl.frameOpen ) {
		return;
	}
	if ( mtl.enc ) {
		[mtl.enc endEncoding];
		mtl.enc = nil;
	}
	if ( !mtl.clampSampler ) {
		MTLSamplerDescriptor *sd = [MTLSamplerDescriptor new];
		sd.minFilter = sd.magFilter = MTLSamplerMinMagFilterNearest;
		sd.sAddressMode = sd.tAddressMode = MTLSamplerAddressModeClampToEdge;
		mtl.clampSampler = [mtl.device newSamplerStateWithDescriptor:sd];
		sd.minFilter = sd.magFilter = MTLSamplerMinMagFilterLinear;
		mtl.linearSampler = [mtl.device newSamplerStateWithDescriptor:sd];
	}

	// screenshots: the gamma pass into the capture target too
	if ( backEnd.screenshotMask && mtl.capture ) {
		mtl_post_pass( mtl.capture, mtl.capturePipeline );
	}

	if ( !ri.Window_IsMinimized() ) {
		drawable = [mtl.layer nextDrawable];
		if ( drawable ) {
			mtl_post_pass( drawable.texture, mtl.gammaPipeline );
			[mtl.cmd presentDrawable:drawable];
		}
	}
	[mtl.cmd commit];
	mtl.frameSubmitted = qtrue;
	mtl.frameOpen = qfalse;
}

static void mtl_present_frame( void )
{
	// presented with the command buffer (mtl_end_frame)
}

static void mtl_begin_main_render_pass( void )
{
	if ( mtl.frameOpen && !mtl.enc ) {
		mtl_begin_pass( qfalse, NULL, qfalse );
	}
}

static void mtl_end_render_pass( void )
{
	if ( mtl.enc ) {
		[mtl.enc endEncoding];
		mtl.enc = nil;
	}
}

static void mtl_clear_color( const vec4_t color )
{
	if ( mtl.frameOpen ) {
		mtl_begin_pass( qtrue, color, qfalse );
	}
}

static void mtl_clear_depth( qboolean clear_stencil )
{
	(void)clear_stencil;
	if ( mtl.frameOpen ) {
		mtl_begin_pass( qfalse, NULL, qtrue );
	}
}

static qboolean mtl_bloom( void )
{
	return qfalse; // not drawn on Metal (r_bloom)
}

static void mtl_update_post_process_pipelines( void )
{
	if ( mtl.device ) {
		mtl_create_post_pipelines();
	}
}

static void mtl_reset_depth_range( void )
{
	mtl.depthRange = DEPTH_RANGE_COUNT;
}

static qboolean mtl_frame_complete( void )
{
	return mtl.frameSubmitted;
}

static void mtl_read_pixels( byte *buffer, uint32_t width, uint32_t height )
{
	id<MTLBuffer> staging;
	id<MTLCommandBuffer> cmd;
	id<MTLBlitCommandEncoder> blit;
	const byte *data;
	byte *dst;
	uint32_t y, x;

	if ( mtl.cmd && mtl.frameSubmitted ) {
		[mtl.cmd waitUntilCompleted];
	}
	staging = [mtl.device newBufferWithLength:(NSUInteger)width * height * 4 options:MTLResourceStorageModeShared];
	cmd = [mtl.queue commandBuffer];
	blit = [cmd blitCommandEncoder];
	[blit copyFromTexture:mtl.capture sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake( 0, 0, 0 )
		sourceSize:MTLSizeMake( width, height, 1 ) toBuffer:staging destinationOffset:0
		destinationBytesPerRow:(NSUInteger)width * 4 destinationBytesPerImage:(NSUInteger)width * height * 4];
	[blit endEncoding];
	[cmd commit];
	[cmd waitUntilCompleted];

	// RGB, bottom row first, as vk_read_pixels writes it
	data = (const byte *)staging.contents;
	for ( y = 0; y < height; y++ ) {
		dst = buffer + ( height - 1 - y ) * width * 3;
		for ( x = 0; x < width; x++ ) {
			dst[x * 3 + 0] = data[( y * width + x ) * 4 + 0];
			dst[x * 3 + 1] = data[( y * width + x ) * 4 + 1];
			dst[x * 3 + 2] = data[( y * width + x ) * 4 + 2];
		}
	}
}

/*
=============================================================================

IMAGES

=============================================================================
*/

static void mtl_create_image( image_t *image, int width, int height, int mip_levels )
{
	MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
		width:(NSUInteger)width height:(NSUInteger)height mipmapped:mip_levels > 1];
	id<MTLTexture> tex;

	td.mipmapLevelCount = (NSUInteger)( mip_levels > 0 ? mip_levels : 1 );
	td.usage = MTLTextureUsageShaderRead;
	td.storageMode = MTLStorageModeShared;
	tex = [mtl.device newTextureWithDescriptor:td];
	if ( image->handle ) {
		CFRelease( image->handle );
	}
	image->handle = (__bridge_retained void *)tex;
	image->view = NULL;
	if ( image->descriptor ) { // the sampler is made at first use, for the image's current wrap mode
		CFRelease( image->descriptor );
		image->descriptor = NULL;
	}
	mtl_frame_check( "create_image" );
}

// The levels follow one another in pixels, RGBA8 (the front end converts
// to 16-bit formats only for r_texturebits 16, which Metal ignores).
static void mtl_upload_image_data( image_t *image, int x, int y, int width, int height, int miplevels, byte *pixels,
	int size, qboolean update )
{
	id<MTLTexture> tex = (__bridge id<MTLTexture>)image->handle;
	int level = 0, offset = 0;
	(void)update;

	if ( !tex ) {
		return;
	}
	while ( level < miplevels && level < (int)tex.mipmapLevelCount ) {
		const int bytes = width * height * 4;
		if ( offset + bytes > size ) {
			break;
		}
		[tex replaceRegion:MTLRegionMake2D( (NSUInteger)x, (NSUInteger)y, (NSUInteger)width, (NSUInteger)height )
			mipmapLevel:(NSUInteger)level withBytes:pixels + offset bytesPerRow:(NSUInteger)width * 4];
		offset += bytes;
		if ( width == 1 && height == 1 ) {
			break;
		}
		x >>= 1;
		y >>= 1;
		width = width > 1 ? width >> 1 : 1;
		height = height > 1 ? height >> 1 : 1;
		level++;
	}
}

// vk_find_sampler's choices: GL filter names to Metal's
static id<MTLSamplerState> mtl_sampler( rbAddressMode_t address, int magFilter, int minFilter, qboolean mipmap )
{
	MTLSamplerDescriptor *sd = [MTLSamplerDescriptor new];
	MTLSamplerAddressMode mode;

	switch ( address ) {
	case RB_ADDRESS_CLAMP_TO_EDGE:		mode = MTLSamplerAddressModeClampToEdge; break;
	case RB_ADDRESS_CLAMP_TO_BORDER:	mode = MTLSamplerAddressModeClampToBorderColor; break;
	default:							mode = MTLSamplerAddressModeRepeat; break;
	}
	sd.sAddressMode = sd.tAddressMode = sd.rAddressMode = mode;
	sd.borderColor = MTLSamplerBorderColorTransparentBlack;
	sd.magFilter = ( magFilter == GL_NEAREST ) ? MTLSamplerMinMagFilterNearest : MTLSamplerMinMagFilterLinear;
	switch ( minFilter ) {
	case GL_NEAREST:				sd.minFilter = MTLSamplerMinMagFilterNearest; sd.mipFilter = MTLSamplerMipFilterNotMipmapped; break;
	case GL_LINEAR:					sd.minFilter = MTLSamplerMinMagFilterLinear; sd.mipFilter = MTLSamplerMipFilterNotMipmapped; break;
	case GL_NEAREST_MIPMAP_NEAREST:	sd.minFilter = MTLSamplerMinMagFilterNearest; sd.mipFilter = MTLSamplerMipFilterNearest; break;
	case GL_LINEAR_MIPMAP_NEAREST:	sd.minFilter = MTLSamplerMinMagFilterLinear; sd.mipFilter = MTLSamplerMipFilterNearest; break;
	case GL_NEAREST_MIPMAP_LINEAR:	sd.minFilter = MTLSamplerMinMagFilterNearest; sd.mipFilter = MTLSamplerMipFilterLinear; break;
	default:						sd.minFilter = MTLSamplerMinMagFilterLinear; sd.mipFilter = MTLSamplerMipFilterLinear; break;
	}
	if ( !mipmap ) {
		sd.mipFilter = MTLSamplerMipFilterNotMipmapped;
	}
	if ( mipmap && sd.mipFilter == MTLSamplerMipFilterLinear && r_ext_texture_filter_anisotropic->integer ) {
		sd.maxAnisotropy = (NSUInteger)( r_ext_max_anisotropy->integer > 1 ? r_ext_max_anisotropy->integer : 1 );
	}
	return [mtl.device newSamplerStateWithDescriptor:sd];
}

static void mtl_update_descriptor_set( image_t *image, qboolean mipmap )
{
	id<MTLSamplerState> s;

	if ( mipmap ) {
		s = mtl_sampler( image->wrapClampMode, gl_filter_max, gl_filter_min, qtrue );
	} else {
		s = mtl_sampler( image->wrapClampMode, GL_LINEAR, GL_LINEAR, qfalse );
	}
	if ( image->descriptor ) {
		CFRelease( image->descriptor );
	}
	image->descriptor = (__bridge_retained void *)s;
}

static void mtl_destroy_image( image_t *image )
{
	if ( image->handle ) {
		CFRelease( image->handle );
		image->handle = NULL;
	}
	if ( image->descriptor ) {
		CFRelease( image->descriptor );
		image->descriptor = NULL;
	}
	image->view = NULL;
}

static void mtl_texture_mode_changed( void )
{
	int i;

	mtl_wait_idle();
	for ( i = 0; i < tr.numImages; i++ ) {
		image_t *img = tr.images[i];
		if ( img->flags & IMGFLAG_MIPMAP ) {
			mtl_update_descriptor_set( img, qtrue );
		}
	}
}

/*
=============================================================================

DRAWING

=============================================================================
*/

static void mtl_frame_check( const char *what )
{
	(void)what;
}

static void mtl_compile_pipeline( uint32_t pipeline )
{
	if ( pipeline < rbs.pipelines_count && !mtl.pipelines[pipeline].state ) {
		mtl_create_pipeline( &rbs.pipelines[pipeline], &mtl.pipelines[pipeline] );
	}
}

static void mtl_bind_pipeline( uint32_t pipeline )
{
	mtlPipeline_t *p;

	if ( pipeline >= rbs.pipelines_count ) {
		ri.Error( ERR_FATAL, "%s(%i): NULL pipeline", __func__, pipeline );
	}
	mtl_compile_pipeline( pipeline );
	if ( !mtl.enc || mtl.currentPipeline == pipeline ) {
		return;
	}
	p = &mtl.pipelines[pipeline];
	[mtl.enc setRenderPipelineState:p->state];
	[mtl.enc setDepthStencilState:p->depth];
	[mtl.enc setCullMode:p->cull];
	[mtl.enc setTriangleFillMode:p->fill];
	[mtl.enc setDepthBias:p->depthBias slopeScale:p->slopeBias clamp:0.0f];
	mtl.currentPipeline = pipeline;
}

// Copies count * size bytes into this frame's stream buffer; the offset,
// or ~0U when the buffer is full (the frame then draws less, as vk.c's
// does until its buffer grows).
static uint32_t mtl_stream( const void *src, uint32_t size, uint32_t align )
{
	const uint32_t offset = PAD( mtl.streamOffset, align );

	if ( offset + size > MTL_STREAM_SIZE ) {
		if ( !mtl.streamOverflow ) {
			ri.Printf( PRINT_WARNING, "Metal: frame geometry over %d bytes\n", MTL_STREAM_SIZE );
		}
		mtl.streamOverflow = qtrue;
		return ~0U;
	}
	Com_Memcpy( (byte *)mtl.stream[mtl.frameIndex].contents + offset, src, size );
	mtl.streamOffset = offset + size;
	return offset;
}

static void mtl_bind_attr( int index, uint32_t itemSize, const void *src )
{
	const uint32_t offset = mtl_stream( src, tess.numVertexes * itemSize, 32 );
	if ( offset != ~0U && mtl.enc ) {
		[mtl.enc setVertexBuffer:mtl.stream[mtl.frameIndex] offset:offset atIndex:(NSUInteger)( MTL_VERTEX_BUFFER_BASE + index )];
	}
}

static void mtl_bind_vbo_attr( int index, uint32_t offset )
{
	if ( mtl.enc && mtl.vbo ) {
		[mtl.enc setVertexBuffer:mtl.vbo offset:offset atIndex:(NSUInteger)( MTL_VERTEX_BUFFER_BASE + index )];
	}
}

static void mtl_bind_geometry( uint32_t flags )
{
	if ( ( flags & ( TESS_XYZ | TESS_RGBA0 | TESS_ST0 | TESS_ST1 | TESS_ST2 | TESS_NNN | TESS_RGBA1 | TESS_RGBA2 ) ) == 0 ) {
		return;
	}
#ifdef USE_VBO
	if ( tess.vboIndex ) {
		const shaderStage_t *st = tess.shader->stages[tess.vboStage];
		if ( flags & TESS_XYZ )   mtl_bind_vbo_attr( 0, tess.shader->vboOffset );
		if ( flags & TESS_RGBA0 ) mtl_bind_vbo_attr( 1, st->rgb_offset[0] );
		if ( flags & TESS_ST0 )   mtl_bind_vbo_attr( 2, st->tex_offset[0] );
		if ( flags & TESS_ST1 )   mtl_bind_vbo_attr( 3, st->tex_offset[1] );
		if ( flags & TESS_ST2 )   mtl_bind_vbo_attr( 4, st->tex_offset[2] );
		if ( flags & TESS_NNN )   mtl_bind_vbo_attr( 5, tess.shader->normalOffset );
		if ( flags & TESS_RGBA1 ) mtl_bind_vbo_attr( 6, st->rgb_offset[1] );
		if ( flags & TESS_RGBA2 ) mtl_bind_vbo_attr( 7, st->rgb_offset[2] );
		return;
	}
#endif
	if ( flags & TESS_XYZ )   mtl_bind_attr( 0, sizeof( tess.xyz[0] ), &tess.xyz[0] );
	if ( flags & TESS_RGBA0 ) mtl_bind_attr( 1, sizeof( color4ub_t ), tess.svars.colors[0][0].rgba );
	if ( flags & TESS_ST0 )   mtl_bind_attr( 2, sizeof( vec2_t ), tess.svars.texcoordPtr[0] );
	if ( flags & TESS_ST1 )   mtl_bind_attr( 3, sizeof( vec2_t ), tess.svars.texcoordPtr[1] );
	if ( flags & TESS_ST2 )   mtl_bind_attr( 4, sizeof( vec2_t ), tess.svars.texcoordPtr[2] );
	if ( flags & TESS_NNN )   mtl_bind_attr( 5, sizeof( tess.normal[0] ), tess.normal );
	if ( flags & TESS_RGBA1 ) mtl_bind_attr( 6, sizeof( color4ub_t ), tess.svars.colors[1][0].rgba );
	if ( flags & TESS_RGBA2 ) mtl_bind_attr( 7, sizeof( color4ub_t ), tess.svars.colors[2][0].rgba );
}

static void mtl_bind_lighting( int stage, int bundle )
{
#ifdef USE_VBO
	if ( tess.vboIndex ) {
		mtl_bind_vbo_attr( 0, tess.shader->vboOffset );
		mtl_bind_vbo_attr( 1, tess.shader->stages[stage]->tex_offset[bundle] );
		mtl_bind_vbo_attr( 2, tess.shader->normalOffset );
		return;
	}
#endif
	(void)stage;
	mtl_bind_attr( 0, sizeof( tess.xyz[0] ), &tess.xyz[0] );
	mtl_bind_attr( 1, sizeof( vec2_t ), tess.svars.texcoordPtr[bundle] );
	mtl_bind_attr( 2, sizeof( tess.normal[0] ), tess.normal );
}

static uint32_t mtl_tess_index( uint32_t numIndexes, const void *src )
{
	return mtl_stream( src, numIndexes * sizeof( tess.indexes[0] ), 4 );
}

static void mtl_bind_index_buffer( rbBuffer_t buffer, uint32_t offset )
{
	mtl.indexBuffer = ( buffer == RB_BUFFER_STATIC ) ? mtl.vbo : mtl.stream[mtl.frameIndex];
	mtl.indexOffset = offset;
}

static void mtl_bind_index_ext( const int numIndexes, const uint32_t *indexes )
{
	const uint32_t offset = mtl_tess_index( numIndexes, indexes );
	if ( offset != ~0U ) {
		mtl_bind_index_buffer( RB_BUFFER_STREAM, offset );
		mtl.numIndexes = (uint32_t)numIndexes;
	} else {
		mtl.numIndexes = 0;
	}
}

static void mtl_bind_index( void )
{
#ifdef USE_VBO
	if ( tess.vboIndex ) {
		mtl.numIndexes = 0;
		return;
	}
#endif
	mtl_bind_index_ext( tess.numIndexes, tess.indexes );
}

static void mtl_update_mvp( const float *m )
{
	if ( m ) {
		Com_Memcpy( mtl.mvp, m, sizeof( mtl.mvp ) );
	} else {
		// vk.c get_mvp_transform: the model-view times the projection
		const float *p = backEnd.viewParms.projectionMatrix;
		float proj[16];
		Com_Memcpy( proj, p, sizeof( proj ) );
		proj[5] = -p[5]; // Vulkan's +Y down, as vk.c (the shaders flip it back)
		if ( backEnd.projection2D ) {
			const float width = (float)glConfig.vidWidth;
			const float height = (float)glConfig.vidHeight;
			Com_Memset( proj, 0, sizeof( proj ) );
			proj[0] = 2.0f / width;
			proj[5] = 2.0f / height;
			proj[10] = 0.0f;
			proj[12] = -1.0f;
			proj[13] = -1.0f;
			proj[14] = 1.0f;
			proj[15] = 1.0f;
			Com_Memcpy( mtl.mvp, proj, sizeof( mtl.mvp ) );
			return;
		}
		myGlMultMatrix( rbs.modelview_transform, proj, mtl.mvp );
	}
}

static void mtl_reset_descriptor( int index )
{
	if ( index >= 0 && index < RB_DESC_COUNT ) {
		mtl.images[index] = NULL;
	}
	if ( index == RB_DESC_UNIFORM ) {
		mtl.uniformValid = qfalse;
	}
}

static void mtl_bind_image( int index, const image_t *image )
{
	if ( index >= 0 && index < RB_DESC_COUNT ) {
		mtl.images[index] = image;
	}
}

static void mtl_bind_screen_map( int index )
{
	// no screen map on Metal: black
	mtl_bind_image( index, tr.blackImage );
}

static uint32_t mtl_push_uniform( const rbUniform_t *uniform )
{
	const uint32_t offset = mtl_stream( uniform, sizeof( *uniform ), MTL_UNIFORM_ALIGN );
	if ( offset != ~0U ) {
		mtl.uniformOffset = offset;
		mtl.uniformValid = qtrue;
	}
	return offset;
}

static qboolean mtl_alloc_vbo( const byte *vbo_data, int vbo_size )
{
	mtl.vbo = [mtl.device newBufferWithBytes:vbo_data length:(NSUInteger)vbo_size options:MTLResourceStorageModeShared];
	return mtl.vbo ? qtrue : qfalse;
}

// Viewport and scissor as vk.c's get_viewport and get_scissor_rect
static void mtl_update_depth_range( rbDepthRange_t depth_range )
{
	MTLViewport vp;
	MTLScissorRect sc;
	int x, y, w, h;

	if ( mtl.depthRange == depth_range ) {
		return;
	}
	mtl.depthRange = depth_range;

	if ( backEnd.projection2D ) {
		x = 0; y = 0; w = mtl.width; h = mtl.height;
	} else {
		x = backEnd.viewParms.viewportX;
		y = mtl.height - ( backEnd.viewParms.viewportY + backEnd.viewParms.viewportHeight );
		w = backEnd.viewParms.viewportWidth;
		h = backEnd.viewParms.viewportHeight;
	}
	vp.originX = x;
	vp.originY = y;
	vp.width = w;
	vp.height = h;
	switch ( depth_range ) {
	case DEPTH_RANGE_ZERO:		vp.znear = 1.0; vp.zfar = 1.0; break;
	case DEPTH_RANGE_ONE:		vp.znear = 0.0; vp.zfar = 0.0; break;
	case DEPTH_RANGE_WEAPON:	vp.znear = 0.6; vp.zfar = 1.0; break;
	default:					vp.znear = 0.0; vp.zfar = 1.0; break;
	}
	[mtl.enc setViewport:vp];

	if ( backEnd.viewParms.portalView != PV_NONE && !backEnd.projection2D ) {
		x = backEnd.viewParms.scissorX;
		y = mtl.height - backEnd.viewParms.scissorY - backEnd.viewParms.scissorHeight;
		w = backEnd.viewParms.scissorWidth;
		h = backEnd.viewParms.scissorHeight;
	}
	if ( x < 0 ) { w += x; x = 0; }
	if ( y < 0 ) { h += y; y = 0; }
	if ( x + w > mtl.width ) w = mtl.width - x;
	if ( y + h > mtl.height ) h = mtl.height - y;
	sc.x = (NSUInteger)x;
	sc.y = (NSUInteger)y;
	sc.width = (NSUInteger)( w > 0 ? w : 0 );
	sc.height = (NSUInteger)( h > 0 ? h : 0 );
	[mtl.enc setScissorRect:sc];
}

// The resources the current pipeline's shaders take, at their Metal indices
static void mtl_bind_resources( void )
{
	const mtlPipeline_t *p = &mtl.pipelines[mtl.currentPipeline];
	int set;

	if ( p->vs->push >= 0 ) {
		[mtl.enc setVertexBytes:mtl.mvp length:sizeof( mtl.mvp ) atIndex:(NSUInteger)p->vs->push];
	}
	if ( mtl.uniformValid ) {
		if ( p->vs->ubo >= 0 ) {
			[mtl.enc setVertexBuffer:mtl.stream[mtl.frameIndex] offset:mtl.uniformOffset atIndex:(NSUInteger)p->vs->ubo];
		}
		if ( p->fs->ubo >= 0 ) {
			[mtl.enc setFragmentBuffer:mtl.stream[mtl.frameIndex] offset:mtl.uniformOffset atIndex:(NSUInteger)p->fs->ubo];
		}
	}
	for ( set = 1; set < MTL_NUM_SETS; set++ ) {
		const image_t *img = mtl.images[set];
		if ( p->fs->texture[set] < 0 ) {
			continue;
		}
		if ( !img || !img->handle ) {
			img = tr.whiteImage; // vk.c fills unset descriptors with the white image
		}
		[mtl.enc setFragmentTexture:(__bridge id<MTLTexture>)img->handle atIndex:(NSUInteger)p->fs->texture[set]];
		if ( p->fs->sampler[set] >= 0 ) {
			if ( !img->descriptor ) {
				mtl_update_descriptor_set( (image_t *)img, ( img->flags & IMGFLAG_MIPMAP ) ? qtrue : qfalse );
			}
			[mtl.enc setFragmentSamplerState:(__bridge id<MTLSamplerState>)img->descriptor atIndex:(NSUInteger)p->fs->sampler[set]];
		}
	}
}

static void mtl_draw_indexed( uint32_t indexCount, uint32_t firstIndex )
{
	if ( !mtl.enc || !mtl.indexBuffer || mtl.currentPipeline == ~0U || mtl.streamOverflow ) {
		return;
	}
	mtl_bind_resources();
	[mtl.enc drawIndexedPrimitives:mtl.pipelines[mtl.currentPipeline].primitive indexCount:indexCount
		indexType:MTLIndexTypeUInt32 indexBuffer:mtl.indexBuffer
		indexBufferOffset:mtl.indexOffset + firstIndex * sizeof( uint32_t )];
}

static void mtl_draw_geometry( rbDepthRange_t depth_range, qboolean indexed )
{
	if ( !mtl.enc || mtl.currentPipeline == ~0U || mtl.streamOverflow ) {
		return;
	}
	mtl_update_depth_range( depth_range );
#ifdef USE_VBO
	if ( tess.vboIndex ) {
		VBO_RenderIBOItems();
		return;
	}
#endif
	mtl_bind_resources();
	if ( indexed ) {
		if ( mtl.numIndexes ) {
			[mtl.enc drawIndexedPrimitives:mtl.pipelines[mtl.currentPipeline].primitive indexCount:mtl.numIndexes
				indexType:MTLIndexTypeUInt32 indexBuffer:mtl.indexBuffer indexBufferOffset:mtl.indexOffset];
		}
	} else {
		[mtl.enc drawPrimitives:mtl.pipelines[mtl.currentPipeline].primitive vertexStart:0
			vertexCount:(NSUInteger)tess.numVertexes];
	}
}

static void mtl_draw_dot( uint32_t storage_offset )
{
	(void)storage_offset; // flare visibility tests are not run on Metal
}

static uint32_t mtl_storage_alignment( void )
{
	return 4;
}

static uint32_t mtl_read_storage( uint32_t offset )
{
	(void)offset;
	return 1; // flares always visible
}

// Metal keeps its own system cache of compiled pipeline states, and the
// shaders were compiled at build time: nothing to save.
static void mtl_registration_done( void )
{
}

static void mtl_resources( int *pipelines, int *buffers )
{
	*pipelines = mtl.pipelineCount;
	*buffers = mtl.vbo ? 1 : 0;
}

static const rbBackEnd_t mtl_backEnd = {
	"Metal",
	mtl_initialize,
	mtl_init_descriptors,
	mtl_shutdown,
	mtl_release_resources,
	mtl_wait_idle,
	mtl_queue_wait_idle,
	mtl_info,
	mtl_create_image,
	mtl_upload_image_data,
	mtl_update_descriptor_set,
	mtl_destroy_image,
	mtl_texture_mode_changed,
	mtl_compile_pipeline,
	mtl_update_post_process_pipelines,
	mtl_begin_frame,
	mtl_end_frame,
	mtl_present_frame,
	mtl_begin_main_render_pass,
	mtl_end_render_pass,
	mtl_clear_color,
	mtl_clear_depth,
	mtl_bloom,
	mtl_reset_depth_range,
	mtl_frame_complete,
	mtl_read_pixels,
	mtl_bind_pipeline,
	mtl_bind_index,
	mtl_bind_index_ext,
	mtl_bind_geometry,
	mtl_bind_lighting,
	mtl_draw_geometry,
	mtl_update_mvp,
	mtl_reset_descriptor,
	mtl_bind_image,
	mtl_bind_screen_map,
	mtl_push_uniform,
	mtl_alloc_vbo,
	mtl_tess_index,
	mtl_bind_index_buffer,
	mtl_draw_indexed,
	mtl_draw_dot,
	mtl_storage_alignment,
	mtl_read_storage,
	mtl_resources,
	mtl_registration_done,
};

const rbBackEnd_t *MTL_BackEnd( void )
{
	return &mtl_backEnd;
}
