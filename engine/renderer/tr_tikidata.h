/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - TIKI models as the renderer draws them (chunk 5.6).
 *
 * tr_tikidata.cpp loads a model with fakk::LoadTikiModel (engine/formats),
 * the loader the server uses, so animation numbers and bounds agree with the
 * game's. It evaluates poses (the phase 2 skeletal evaluator, or a lerp
 * between .tan frames) and writes a surface's vertices for the front end's
 * tesselator (tr_tiki.c). Plain C, so the C front end can call it. */
#ifndef TR_TIKIDATA_H
#define TR_TIKIDATA_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct rtiki_s rtiki_t;

/* Reads a game file into a malloc'd buffer the caller frees with free();
 * returns the length, or -1. */
typedef int ( *rtikiReadFile_t )( const char *path, void **buffer );
typedef void ( *rtikiLog_t )( const char *message );

/* NULL when the file is not a .tik or does not parse; the reason is logged. */
rtiki_t *RT_Load( const char *name, rtikiReadFile_t reader, rtikiLog_t log );
void     RT_Free( rtiki_t *model );

int         RT_IsSkeletal( const rtiki_t *m );
int         RT_NumSurfaces( const rtiki_t *m );
const char *RT_SurfaceName( const rtiki_t *m, int surf );
int         RT_SurfaceFlags( const rtiki_t *m, int surf );     /* TIKI_SURF_* from the .tik */
int         RT_SurfaceNumShaders( const rtiki_t *m, int surf );
const char *RT_SurfaceShader( const rtiki_t *m, int surf, int skin );
int         RT_SurfaceMaxVerts( const rtiki_t *m, int surf );
int         RT_SurfaceMaxIndexes( const rtiki_t *m, int surf );
int         RT_NumAnims( const rtiki_t *m );
int         RT_AnimNumFrames( const rtiki_t *m, int anim );
int         RT_AnimNumForName( const rtiki_t *m, const char *name ); // -1 if none
void        RT_Bounds( const rtiki_t *m, float mins[3], float maxs[3] ); /* unscaled, as the .cik caches */
float       RT_Radius( const rtiki_t *m );
float       RT_Scale( const rtiki_t *m );                      /* the .tik scale */
void        RT_Origin( const rtiki_t *m, float origin[3] );    /* the .tik origin */
void        RT_LodParms( const rtiki_t *m, float *lodScale, float *lodBias );
int         RT_NumTags( const rtiki_t *m );
const char *RT_TagName( const rtiki_t *m, int tag );

#define RT_NUM_BONE_CONTROLLERS 5

/* The animation state of one entity, from refEntity_t. */
typedef struct {
    int   anim, oldanim, frame, oldframe;
    float backlerp;                      /* 0 = frame, 1 = oldframe */
    int   crossblendAnim, crossblendFrame, crossblendOldFrame;
    float crossblendBacklerp;
    float crossblendLerp;                /* < 0: none; 0..1: how far into the blend */
    int   uselegs, usetorso;
    int   torsoAnim, torsoOldAnim, torsoFrame, torsoOldFrame;
    float torsoBacklerp;
    int   torsoCrossblendAnim, torsoCrossblendFrame, torsoCrossblendOldFrame;
    float torsoCrossblendBacklerp;
    float torsoCrossblendLerp;
    int   boneTag[RT_NUM_BONE_CONTROLLERS];
    float boneQuat[RT_NUM_BONE_CONTROLLERS][4];
} rtikiPose_t;

/* Writes surface surf in the given pose, in model space times the .tik scale
 * and moved by the .tik origin. lodFraction (0..1] keeps that share of the
 * vertices (never fewer than the surface's minimum LOD) and collapses the
 * rest onto them (Ritual's collapse maps). xyz and normal have a stride of
 * four floats; st of two. Returns the vertex count; *numIndexes receives the
 * index count, triangles that collapse to nothing left out. poseKey names the
 * pose for this frame (entity and frame), so a model with many surfaces is
 * posed once. 0 when the model, anim or surface is out of range. */
int RT_Surface( rtiki_t *m, const rtikiPose_t *pose, long long poseKey, int surf, float lodFraction, float *xyz,
                float *normal, float *st, int *indexes, int *numIndexes );

/* Forgets the cached poses (a new frame number makes old keys unused anyway;
 * this frees their memory). */
void RT_ClearPoseCache( void );

#ifdef __cplusplus
}
#endif

#endif
