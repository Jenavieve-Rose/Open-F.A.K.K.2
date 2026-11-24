/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - rb_api.h: the seam between the renderer's front end and
 * its drawing back ends (chunk 5.2).
 *
 * The front end (engine/renderer: Quake3e's tr_*.c with Ritual's additions)
 * decides what to draw and with which pipeline state; a back end
 * (engine/renderer_vk, engine/renderer_mtl) turns that into Vulkan or Metal
 * commands. The cut is where Quake3e's tr_*.c met its vk.c: the front end
 * fills the tesselator (tess), describes pipelines with rbPipelineDef_t and
 * keeps their registry (tr_pipelines.c), and calls the back end only
 * through the table *rb. No Vulkan or Metal type appears in this header or
 * in the front end (audit A5.1).
 *
 * The types below are Quake3e's vk.h types, renamed: the GLSL (and the MSL
 * converted from it) is written against them. */
#ifndef RB_API_H
#define RB_API_H

/* Depth runs from 1 (near) to 0 (far) in every back end: the front end's
 * projection matrix (tr_main.c) and the back ends' depth tests and clears
 * agree on it. */
#define USE_REVERSED_DEPTH

#define RB_DESC_STORAGE      0
#define RB_DESC_UNIFORM      0
#define RB_DESC_TEXTURE0     1
#define RB_DESC_TEXTURE1     2
#define RB_DESC_TEXTURE2     3
#define RB_DESC_FOG_COLLAPSE 4
#define RB_DESC_COUNT        5

#define RB_DESC_TEXTURE_BASE RB_DESC_TEXTURE0
#define RB_DESC_FOG_ONLY     RB_DESC_TEXTURE1
#define RB_DESC_FOG_DLIGHT   RB_DESC_TEXTURE1

typedef enum {
	TYPE_COLOR_BLACK,
	TYPE_COLOR_WHITE,
	TYPE_COLOR_GREEN,
	TYPE_COLOR_RED,
	TYPE_FOG_ONLY,
	TYPE_DOT,

	TYPE_SIGNLE_TEXTURE_LIGHTING,
	TYPE_SIGNLE_TEXTURE_LIGHTING_LINEAR,

	TYPE_SIGNLE_TEXTURE_DF,

	TYPE_GENERIC_BEGIN, // start of non-env/env shader pairs
	TYPE_SIGNLE_TEXTURE = TYPE_GENERIC_BEGIN,
	TYPE_SIGNLE_TEXTURE_ENV,

	TYPE_SIGNLE_TEXTURE_IDENTITY,
	TYPE_SIGNLE_TEXTURE_IDENTITY_ENV,

	TYPE_SIGNLE_TEXTURE_FIXED_COLOR,
	TYPE_SIGNLE_TEXTURE_FIXED_COLOR_ENV,

	TYPE_SIGNLE_TEXTURE_ENT_COLOR,
	TYPE_SIGNLE_TEXTURE_ENT_COLOR_ENV,

	TYPE_MULTI_TEXTURE_ADD2_IDENTITY,
	TYPE_MULTI_TEXTURE_ADD2_IDENTITY_ENV,
	TYPE_MULTI_TEXTURE_MUL2_IDENTITY,
	TYPE_MULTI_TEXTURE_MUL2_IDENTITY_ENV,

	TYPE_MULTI_TEXTURE_ADD2_FIXED_COLOR,
	TYPE_MULTI_TEXTURE_ADD2_FIXED_COLOR_ENV,
	TYPE_MULTI_TEXTURE_MUL2_FIXED_COLOR,
	TYPE_MULTI_TEXTURE_MUL2_FIXED_COLOR_ENV,

	TYPE_MULTI_TEXTURE_MUL2,
	TYPE_MULTI_TEXTURE_MUL2_ENV,
	TYPE_MULTI_TEXTURE_ADD2_1_1,
	TYPE_MULTI_TEXTURE_ADD2_1_1_ENV,
	TYPE_MULTI_TEXTURE_ADD2,
	TYPE_MULTI_TEXTURE_ADD2_ENV,

	TYPE_MULTI_TEXTURE_MUL3,
	TYPE_MULTI_TEXTURE_MUL3_ENV,
	TYPE_MULTI_TEXTURE_ADD3_1_1,
	TYPE_MULTI_TEXTURE_ADD3_1_1_ENV,
	TYPE_MULTI_TEXTURE_ADD3,
	TYPE_MULTI_TEXTURE_ADD3_ENV,

	TYPE_BLEND2_ADD,
	TYPE_BLEND2_ADD_ENV,
	TYPE_BLEND2_MUL,
	TYPE_BLEND2_MUL_ENV,
	TYPE_BLEND2_ALPHA,
	TYPE_BLEND2_ALPHA_ENV,
	TYPE_BLEND2_ONE_MINUS_ALPHA,
	TYPE_BLEND2_ONE_MINUS_ALPHA_ENV,
	TYPE_BLEND2_MIX_ALPHA,
	TYPE_BLEND2_MIX_ALPHA_ENV,

	TYPE_BLEND2_MIX_ONE_MINUS_ALPHA,
	TYPE_BLEND2_MIX_ONE_MINUS_ALPHA_ENV,

	TYPE_BLEND2_DST_COLOR_SRC_ALPHA,
	TYPE_BLEND2_DST_COLOR_SRC_ALPHA_ENV,

	TYPE_BLEND3_ADD,
	TYPE_BLEND3_ADD_ENV,
	TYPE_BLEND3_MUL,
	TYPE_BLEND3_MUL_ENV,
	TYPE_BLEND3_ALPHA,
	TYPE_BLEND3_ALPHA_ENV,
	TYPE_BLEND3_ONE_MINUS_ALPHA,
	TYPE_BLEND3_ONE_MINUS_ALPHA_ENV,
	TYPE_BLEND3_MIX_ALPHA,
	TYPE_BLEND3_MIX_ALPHA_ENV,
	TYPE_BLEND3_MIX_ONE_MINUS_ALPHA,
	TYPE_BLEND3_MIX_ONE_MINUS_ALPHA_ENV,

	TYPE_BLEND3_DST_COLOR_SRC_ALPHA,
	TYPE_BLEND3_DST_COLOR_SRC_ALPHA_ENV,

	TYPE_GENERIC_END = TYPE_BLEND3_MIX_ONE_MINUS_ALPHA_ENV

} rbShaderType_t;

// used with cg_shadows == 2
typedef enum {
	SHADOW_DISABLED,
	SHADOW_EDGES,
	SHADOW_FS_QUAD,
} rbShadowPhase_t;

typedef enum {
	TRIANGLE_LIST = 0,
	TRIANGLE_STRIP,
	LINE_LIST,
	POINT_LIST
} rbTopology_t;

typedef enum {
	DEPTH_RANGE_NORMAL,		// [0..1]
	DEPTH_RANGE_ZERO,		// [0..0]
	DEPTH_RANGE_ONE,		// [1..1]
	DEPTH_RANGE_WEAPON,		// [0..0.3]
	DEPTH_RANGE_COUNT
}  rbDepthRange_t;

typedef enum {
	RENDER_PASS_MAIN = 0,
	RENDER_PASS_SCREENMAP,
	RENDER_PASS_POST_BLOOM,
	RENDER_PASS_COUNT
} renderPass_t;

typedef struct {
	rbShaderType_t shader_type;
	unsigned int state_bits; // GLS_XXX flags
	cullType_t face_culling;
	qboolean polygon_offset;
	qboolean mirror;
	rbShadowPhase_t shadow_phase;
	rbTopology_t primitives;
	int line_width;
	int fog_stage; // off, fog-in / fog-out
	int abs_light;
	int allow_discard;
	int acff; // none, rgb, rgba, alpha
	struct {
		byte rgb;
		byte alpha;
	} color;
} rbPipelineDef_t;

// this structure must be in sync with shader uniforms!
typedef struct rbUniform_s {
	// light/env parameters:
	vec4_t eyePos;				// vertex
	union {
		struct {
			vec4_t pos;			// vertex: light origin
			vec4_t color;		// fragment: rgb + 1/(r*r)
			vec4_t vector;		// fragment: linear dynamic light
		} light;
		struct {
			vec4_t color[3];	// ent.color[3]
		} ent;
	};
	// fog parameters:
	vec4_t fogDistanceVector;	// vertex
	vec4_t fogDepthVector;		// vertex
	vec4_t fogEyeT;				// vertex
	vec4_t fogColor;			// fragment
} rbUniform_t;

#define TESS_XYZ   (1)
#define TESS_RGBA0 (2)
#define TESS_RGBA1 (4)
#define TESS_RGBA2 (8)
#define TESS_ST0   (16)
#define TESS_ST1   (32)
#define TESS_ST2   (64)
#define TESS_NNN   (128)
#define TESS_VPOS  (256)  // uniform with eyePos
#define TESS_ENV   (512)  // mark shader stage with environment mapping
#define TESS_ENT0  (1024) // uniform with ent.color[0]
#define TESS_ENT1  (2048) // uniform with ent.color[1]
#define TESS_ENT2  (4096) // uniform with ent.color[2]

/* Texture addressing, as the back ends sample images (values as Vulkan's
 * VkSamplerAddressMode, which vk.c passes on). */
typedef enum {
	RB_ADDRESS_REPEAT = 0,
	RB_ADDRESS_CLAMP_TO_EDGE = 2,
	RB_ADDRESS_CLAMP_TO_BORDER = 3
} rbAddressMode_t;

/* Texel formats of uploaded images. */
typedef enum {
	RB_FORMAT_RGBA8,	/* 32-bit, the default */
	RB_FORMAT_BGRA8,
	RB_FORMAT_RGB8,
	RB_FORMAT_RGBA4,	/* r_texturebits 16, with alpha */
	RB_FORMAT_RGB5A1	/* r_texturebits 16, opaque */
} rbFormat_t;

/* Which index buffer rb_bind_index_buffer means. */
typedef enum {
	RB_BUFFER_STATIC,	/* the world VBO's (tr_vbo.c) */
	RB_BUFFER_STREAM	/* this frame's geometry buffer */
} rbBuffer_t;

#define RB_MAX_PIPELINES ( ( 1024 + 128 ) * 2 )

/* What the front end and the back ends share. The front end owns the
 * pipeline registry and the standard pipelines' indices; a back end fills
 * in its state (active, fboActive, ...) and compiles registry entries into
 * its own pipeline objects on first use. */
typedef struct {
	/* back-end state the front end reads */
	qboolean		active;				/* the device is up */
	qboolean		fboActive;			/* offscreen rendering with a gamma pass (r_fbo) */
	qboolean		clearAttachment;	/* colour can be cleared in a pass (r_fastsky) */
	qboolean		offscreenRender;
	qboolean		fragmentStores;		/* flares' visibility test can run */
	qboolean		wideLines;			/* lines wider than one pixel (debug views) */
	qboolean		captureActive;		/* screenshots are taken after the gamma pass */
	renderPass_t	renderPassIndex;	/* the pass being recorded */
	uint32_t		maxBoundDescriptorSets;
	int				textureFilterMin, textureFilterMax;	/* r_textureMode, GL_ names */

	/* the current model-view matrix (column-major), which rb_update_mvp(NULL) uses */
	float			modelview_transform[16];

	/* the pipeline registry (tr_pipelines.c) */
	rbPipelineDef_t	pipelines[RB_MAX_PIPELINES];
	uint32_t		pipelines_count;
	uint32_t		pipelines_world_base;	/* entries before it outlive a map */

	/* standard pipelines, by index into the registry */
	uint32_t		skybox_pipeline;
	uint32_t		shadow_volume_pipelines[2][2];	/* front/back side, normal/mirror */
	uint32_t		shadow_finish_pipeline;
	uint32_t		fog_pipelines[2][3][2];			/* fogPass, cullType, polygonOffset */
	uint32_t		dlight_pipelines[2][3][2];		/* additive, cullType, polygonOffset */
	uint32_t		dlight_pipelines_x[3][2][2][2];	/* cullType, polygonOffset, fogStage, absLight */
	uint32_t		dlight1_pipelines_x[3][2][2][2];
	uint32_t		tris_debug_pipeline;
	uint32_t		tris_mirror_debug_pipeline;
	uint32_t		tris_debug_green_pipeline;
	uint32_t		tris_mirror_debug_green_pipeline;
	uint32_t		tris_debug_red_pipeline;
	uint32_t		tris_mirror_debug_red_pipeline;
	uint32_t		normals_debug_pipeline;
	uint32_t		surface_debug_pipeline_solid;
	uint32_t		surface_debug_pipeline_outline;
	uint32_t		images_debug_pipeline;
	uint32_t		images_debug_pipeline2;
	uint32_t		surface_beam_pipeline;
	uint32_t		surface_axis_pipeline;
	uint32_t		dot_pipeline;
} rbState_t;

extern rbState_t rbs;

struct image_s;

/* A drawing back end. Quake3e's vk_* functions, one entry each. */
typedef struct rbBackEnd_s {
	const char	*name;

	/* lifetime */
	void		(*initialize)( void );
	void		(*init_descriptors)( void );
	void		(*shutdown)( refShutdownCode_t code );
	void		(*release_resources)( void );		/* this map's: images, world pipelines */
	void		(*wait_idle)( void );
	void		(*queue_wait_idle)( void );
	void		(*info)( void );						/* gfxinfo lines: formats, memory */

	/* images */
	void		(*create_image)( struct image_s *image, int width, int height, int mip_levels );
	void		(*upload_image_data)( struct image_s *image, int x, int y, int width, int height, int miplevels,
					byte *pixels, int size, qboolean update );
	void		(*update_descriptor_set)( struct image_s *image, qboolean mipmap );
	void		(*destroy_image)( struct image_s *image );
	void		(*texture_mode_changed)( void );		/* rbs.textureFilterMin/Max changed */

	/* pipelines (definitions live in rbs.pipelines) */
	void		(*compile_pipeline)( uint32_t pipeline );	/* for the current render pass, ahead of use */
	void		(*update_post_process_pipelines)( void );

	/* frames and passes */
	void		(*begin_frame)( void );
	void		(*end_frame)( void );
	void		(*present_frame)( void );
	void		(*begin_main_render_pass)( void );
	void		(*end_render_pass)( void );
	void		(*clear_color)( const vec4_t color );
	void		(*clear_depth)( qboolean clear_stencil );
	qboolean	(*bloom)( void );
	void		(*reset_depth_range)( void );			/* the next draw sets the viewport again */
	qboolean	(*frame_complete)( void );				/* the last frame finished: it can be read */
	void		(*read_pixels)( byte *buffer, uint32_t width, uint32_t height );	/* RGBA, bottom row first */

	/* drawing */
	void		(*bind_pipeline)( uint32_t pipeline );
	void		(*bind_index)( void );
	void		(*bind_index_ext)( const int numIndexes, const uint32_t *indexes );
	void		(*bind_geometry)( uint32_t flags );
	void		(*bind_lighting)( int stage, int bundle );
	void		(*draw_geometry)( rbDepthRange_t depth_range, qboolean indexed );
	void		(*update_mvp)( const float *m );
	void		(*reset_descriptor)( int index );
	void		(*bind_image)( int index, const struct image_s *image );	/* NULL: none */
	void		(*bind_screen_map)( int index );
	uint32_t	(*push_uniform)( const rbUniform_t *uniform );

	/* static geometry (tr_vbo.c) */
	qboolean	(*alloc_vbo)( const byte *vbo_data, int vbo_size );
	uint32_t	(*tess_index)( uint32_t numIndexes, const void *src );
	void		(*bind_index_buffer)( rbBuffer_t buffer, uint32_t offset );
	void		(*draw_indexed)( uint32_t indexCount, uint32_t firstIndex );

	/* flares: the depth test runs on the GPU (vk_flares.c) */
	void		(*draw_dot)( uint32_t storage_offset );
	uint32_t	(*storage_alignment)( void );
	uint32_t	(*read_storage)( uint32_t offset );

	/* live back-end objects, for the leak checks (T5.8, T5.17) */
	void		(*resources)( int *pipelines, int *buffers );

	/* a level's registration has ended and its pipelines exist: the
	   moment to keep the driver's pipeline cache (chunk 5.5) */
	void		(*registration_done)( void );
} rbBackEnd_t;

extern const rbBackEnd_t *rb;

/* The back ends this build has (NULL when not built). */
const rbBackEnd_t *VK_BackEnd( void );
const rbBackEnd_t *MTL_BackEnd( void );

/* tr_pipelines.c: the pipeline registry */
uint32_t	rb_find_pipeline_ext( uint32_t base, const rbPipelineDef_t *def, qboolean use );
void		rb_get_pipeline_def( uint32_t pipeline, rbPipelineDef_t *def );
void		rb_alloc_persistent_pipelines( void );
void		rb_release_world_pipelines( void );	/* after rb->release_resources */
void		rb_create_pipelines( void );			/* the standard ones, after rb->initialize */

#endif
