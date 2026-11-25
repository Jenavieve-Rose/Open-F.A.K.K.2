/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - the renderer's interface to the engine (chunk 5.2).
 *
 * refexport_t is everything the client, cgame (cg_public.h, R_*) and the
 * interface code call; refimport_t is everything the renderer needs from the
 * engine. Every renderer entry point goes through these two tables (A5.1).
 * The types the game passes in (refEntity_t, refdef_t, polyVert_t,
 * glconfig_t, fontheader_t) are Ritual's, from game/cgame/tr_types.h.
 *
 * Shaped after Quake3e's renderercommon/tr_public.h (GPL-2.0-or-later,
 * id Software and the Quake3e contributors). */
#ifndef TR_PUBLIC_H
#define TR_PUBLIC_H

#include "../qcommon/q_shared.h"
#include "../../game/cgame/tr_types.h"

#define REF_API_VERSION 5 /* FAKK2 */

/* Quake3e's cvar range checks and groups, which the engine's cvar code does
 * not have; the host (engine/client/cl_ref.c) implements them. */
typedef enum {
    CV_NONE = 0,
    CV_FLOAT,
    CV_INTEGER,
    CV_FSPATH,
    CV_MAX
} cvarValidator_t;

typedef enum {
    CVG_NONE = 0,
    CVG_RENDERER,
    CVG_LANGUAGE,
    CVG_MAX
} cvarGroup_t;

typedef enum {
    REF_KEEP_CONTEXT,     /* vid_restart that keeps the window */
    REF_KEEP_WINDOW,      /* destroy the device, keep the window */
    REF_DESTROY_WINDOW,
    REF_UNLOAD_DLL
} refShutdownCode_t;

/* Which drawing back end a renderer instance runs on (chunk 5.15). */
typedef enum {
    RB_VULKAN,
    RB_METAL,
    RB_COUNT
} rbKind_t;

typedef struct {
    /* --- lifetime --- */
    void (*Shutdown)( refShutdownCode_t code );
    void (*BeginRegistration)( glconfig_t *config );
    qhandle_t (*RegisterModel)( const char *name );
    qhandle_t (*RegisterSkin)( const char *name );
    qhandle_t (*RegisterShader)( const char *name );
    qhandle_t (*RegisterShaderNoMip)( const char *name );
    void (*LoadWorld)( const char *name );
    void (*EndRegistration)( void );

    /* --- the scene (cg_public.h R_*) --- */
    void (*ClearScene)( void );
    void (*AddRefEntityToScene)( const refEntity_t *re );
    void (*AddRefSpriteToScene)( const refEntity_t *re );
    void (*AddPolyToScene)( qhandle_t hShader, int numVerts, const polyVert_t *verts, int renderfx );
    void (*AddLightToScene)( const vec3_t org, float intensity, float r, float g, float b, int type );
    void (*RenderScene)( const refdef_t *fd );
    refEntity_t *(*GetRenderEntity)( int entityNumber );
    int (*LightForPoint)( vec3_t point, vec3_t ambientLight, vec3_t directedLight, vec3_t lightDir );

    /* --- 2D --- */
    void (*SetColor)( const float *rgba ); /* NULL = 1,1,1,1 */
    void (*DrawStretchPic)( float x, float y, float w, float h, float s1, float t1, float s2, float t2,
                            qhandle_t hShader );
    void (*DrawStretchRaw)( int x, int y, int w, int h, int cols, int rows, const byte *data, int client,
                            qboolean dirty );
    void (*DrawBox)( float x, float y, float w, float h );
    int (*GetShaderWidth)( qhandle_t hShader );
    int (*GetShaderHeight)( qhandle_t hShader );
    fontheader_t *(*LoadFont)( const char *name );
    void (*DrawString)( fontheader_t *font, const char *text, float x, float y, int maxLen,
                        const float *virtualScreen ); /* NULL: pixels; else the x and y scale, 0 = screen / 640x480 */
    float (*GetFontHeight)( const fontheader_t *font );
    float (*GetFontStringWidth)( const fontheader_t *font, const char *text );

    /* --- the interface's 2D (chunk 6.4): until the next frame, pictures
     * go into the window Set2DWindow gives (its viewport from the bottom of
     * the screen, as OpenGL has it, and the coordinates drawn in), clipped
     * to it and to Scissor's rectangle --- */
    void (*Set2DWindow)( int x, int y, int w, int h, float left, float right, float bottom, float top, float n,
                         float f );
    void (*Scissor)( int x, int y, int width, int height );
    void (*DrawTilePic)( float x, float y, float w, float h, qhandle_t hShader );
    void (*DrawTrianglePic)( const vec2_t points[3], const vec2_t texCoords[3], qhandle_t hShader );
    void (*DrawStretchPic2)( float x, float y, float w, float h, float s1, float t1, float s2, float t2, float sx,
                             float sy, qhandle_t hShader );
    qboolean (*ImageExists)( const char *name );
    qboolean (*LoadRawImage)( const char *name, byte **pic, int *width, int *height );
    void (*FreeRawImage)( byte *pic );

    /* --- effects --- */
    void (*SwipeBegin)( float thistime, float life, qhandle_t shader );
    void (*SwipePoint)( vec3_t p1, vec3_t p2, float time );
    void (*SwipeEnd)( void );
    void (*DebugLine)( const vec3_t start, const vec3_t end, float r, float g, float b, float alpha );
    float (*Noise)( float x, float y, float z, float t );

    /* --- frames --- */
    void (*BeginFrame)( stereoFrame_t stereoFrame );
    void (*EndFrame)( int *frontEndMsec, int *backEndMsec );

    /* --- queries --- */
    int (*MarkFragments)( int numPoints, const vec3_t *points, const vec3_t projection, int maxPoints,
                          vec3_t pointBuffer, int maxFragments, markFragment_t *fragmentBuffer );
    void (*ModelBounds)( qhandle_t model, vec3_t mins, vec3_t maxs );
    float (*ModelRadius)( qhandle_t model );
    /* the file a model was registered from, NULL for an unused handle */
    const char *(*ModelName)( qhandle_t model );
    /* Open-F.A.K.K.2: a TIKI model's animations, for hosts that pose models
       without the game (fakkview): the index of an alias (-1 if none), and
       an animation's frame count (-1 past the last animation) */
    int (*ModelAnimNumForName)( qhandle_t model, const char *name );
    int (*ModelAnimNumFrames)( qhandle_t model, int anim );
    qboolean (*GetEntityToken)( char *buffer, int size );
    qboolean (*inPVS)( const vec3_t p1, const vec3_t p2 );
    void (*RemapShader)( const char *oldShader, const char *newShader, const char *offsetTime );

    /* --- window and test hooks --- */
    const glconfig_t *(*GetConfig)( void );
    qboolean (*CanMinimize)( void );
    void (*SyncRender)( void );
    rbKind_t (*BackEnd)( void );
} refexport_t;

typedef struct {
    void (QDECL *Printf)( int printLevel, const char *fmt, ... ) Q_PRINTF_FUNC( 2, 3 );
    void (QDECL *Error)( int errorLevel, const char *fmt, ... ) Q_NO_RETURN Q_PRINTF_FUNC( 2, 3 );

    int (*Milliseconds)( void );
    int64_t (*Microseconds)( void );

    /* stack-based hunk allocator, as in Quake 3 */
    void *(*Hunk_Alloc)( int size, ha_pref pref );
    void *(*Hunk_AllocateTempMemory)( int size );
    void (*Hunk_FreeTempMemory)( void *block );

    void *(*Malloc)( int bytes ); /* zero-filled */
    void (*Free)( void *buf );
    void (*FreeAll)( void );

    cvar_t *(*Cvar_Get)( const char *name, const char *value, int flags );
    void (*Cvar_Set)( const char *name, const char *value );
    void (*Cvar_SetValue)( const char *name, float value );
    void (*Cvar_CheckRange)( cvar_t *cv, const char *minVal, const char *maxVal, cvarValidator_t type );
    void (*Cvar_SetDescription)( cvar_t *cv, const char *description );
    void (*Cvar_SetGroup)( cvar_t *var, cvarGroup_t group );
    int (*Cvar_CheckGroup)( cvarGroup_t group );
    void (*Cvar_ResetGroup)( cvarGroup_t group, qboolean resetModifiedFlags );
    void (*Cvar_VariableStringBuffer)( const char *name, char *buffer, int bufsize );
    const char *(*Cvar_VariableString)( const char *name );
    int (*Cvar_VariableIntegerValue)( const char *name );

    void (*Cmd_AddCommand)( const char *name, void (*cmd)( void ) );
    void (*Cmd_RemoveCommand)( const char *name );
    int (*Cmd_Argc)( void );
    const char *(*Cmd_Argv)( int i );

    int (*FS_ReadFile)( const char *name, void **buf );
    void (*FS_FreeFile)( void *buf );
    char **(*FS_ListFiles)( const char *name, const char *extension, int *numfilesfound );
    void (*FS_FreeFileList)( char **filelist );
    void (*FS_WriteFile)( const char *qpath, const void *buffer, int size );
    qboolean (*FS_FileExists)( const char *file );

    /* the collision map's visibility, shared with the renderer */
    byte *(*CM_ClusterPVS)( int cluster );

    int (*Com_RealTime)( qtime_t *qtime );

    /* --- the window, through SDL 3 (engine/sdl) --- */
    /* Creates the window or reuses it; fills the size fields of config. */
    qboolean (*Window_Init)( glconfig_t *config, rbKind_t kind );
    void (*Window_Shutdown)( qboolean destroyWindow );
    /* drawable size in pixels, which changes on a resize or display move */
    void (*Window_DrawableSize)( int *width, int *height );
    qboolean (*Window_IsMinimized)( void );

    /* Vulkan: instance extensions SDL needs, the loader entry point and the
     * window's surface (VkInstance and VkSurfaceKHR passed as handles, so
     * this header stays free of Vulkan types). */
    const char *const *(*VK_InstanceExtensions)( uint32_t *count );
    void *(*VK_GetInstanceProcAddr)( void *instance, const char *name );
    qboolean (*VK_CreateSurface)( void *instance, void *surface );

    /* Metal: the window's CAMetalLayer (a CAMetalLayer *, returned as void *). */
    void *(*MTL_GetLayer)( void );
} refimport_t;

/* The one entry point: fills in the export table for the chosen back end, or
 * returns NULL when that back end is not built. */
refexport_t *GetRefAPI( int apiVersion, refimport_t *rimp, rbKind_t kind );

#endif
