/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - a FAKK2 map (BSP version 12) as the renderer reads it
 * (chunk 5.4).
 *
 * tr_bspfile.cpp parses the file with engine/formats (fakk::LoadBsp), which
 * checks every lump's size and every index into another lump, and copies the
 * result into these plain arrays. The world loader (tr_bsp.c) reads only
 * these: every count it allocates or uploads by comes from the checked file
 * (audit A5.3). */
#ifndef TR_BSPFILE_H
#define TR_BSPFILE_H

#ifdef __cplusplus
extern "C" {
#endif

#define RBSP_LIGHTMAP_SIZE 128 /* FAKK2 lightmap pages are 128 x 128, RGB */

typedef struct {
    char name[64];
    int  surfaceFlags;
    int  contentFlags;
    int  subdivisions;
} rbspShader_t;

typedef struct {
    float normal[3];
    float dist;
} rbspPlane_t;

typedef enum {
    RBSP_BAD,
    RBSP_PLANAR,
    RBSP_PATCH,
    RBSP_TRIANGLE_SOUP,
    RBSP_FLARE
} rbspSurfaceType_t;

typedef struct {
    int   shaderNum;
    int   fogNum;
    int   surfaceType; /* rbspSurfaceType_t */
    int   firstVert, numVerts;
    int   firstIndex, numIndexes;
    int   lightmapNum;
    int   lightmapX, lightmapY, lightmapWidth, lightmapHeight;
    float lightmapOrigin[3];
    float lightmapVecs[3][3]; /* for patches, [0] and [1] are the bounds; [2] is the normal */
    int   patchWidth, patchHeight;
    float subdivisions; /* FAKK2: the patch subdivision this surface asks for */
} rbspSurface_t;

typedef struct {
    float         xyz[3];
    float         st[2];
    float         lightmap[2];
    float         normal[3];
    unsigned char color[4];
} rbspVert_t;

typedef struct {
    int cluster, area;
    int mins[3], maxs[3];
    int firstLeafSurface, numLeafSurfaces;
    int firstLeafBrush, numLeafBrushes;
} rbspLeaf_t;

typedef struct {
    int planeNum;
    int children[2]; /* negative: -(leaf + 1) */
    int mins[3], maxs[3];
} rbspNode_t;

typedef struct {
    int planeNum;
    int shaderNum;
} rbspBrushSide_t;

typedef struct {
    int firstSide, numSides;
    int shaderNum;
} rbspBrush_t;

typedef struct {
    char shader[64];
    int  brushNum;
    int  visibleSide;
} rbspFog_t;

typedef struct {
    float mins[3], maxs[3];
    int   firstSurface, numSurfaces;
    int   firstBrush, numBrushes;
} rbspModel_t;

/* FAKK2's static sphere lights (LUMP_ENTLIGHTS), which light entities */
typedef struct {
    float origin[3];
    float color[3];
    float intensity;
    int   leaf;
    int   needsTrace;
    int   spotLight;
    float spotDir[3];
    float spotRadiusByDistance;
} rbspSphereLight_t;

typedef struct rbspFile_s {
    int numShaders;            const rbspShader_t      *shaders;
    int numPlanes;             const rbspPlane_t       *planes;
    int numLightmaps;          const unsigned char     *lightmaps; /* numLightmaps pages, 128*128*3 each */
    int numSurfaces;           const rbspSurface_t     *surfaces;
    int numVerts;              const rbspVert_t        *verts;
    int numIndexes;            const int               *indexes;
    int numLeafSurfaces;       const int               *leafSurfaces;
    int numLeafs;              const rbspLeaf_t        *leafs;
    int numNodes;              const rbspNode_t        *nodes;
    int numBrushSides;         const rbspBrushSide_t   *brushSides;
    int numBrushes;            const rbspBrush_t       *brushes;
    int numFogs;               const rbspFog_t         *fogs;
    int numModels;             const rbspModel_t       *models;
    int entityStringLength;    const char              *entityString; /* NUL-terminated */
    int numClusters;
    int clusterBytes;          const unsigned char     *vis; /* numClusters * clusterBytes, or NULL */
    int lightGridBytes;        const unsigned char     *lightGrid;
    int numSphereLights;       const rbspSphereLight_t *sphereLights;
    int entLightsVisBytes;     const unsigned char     *entLightsVis;
    unsigned checksum;
} rbspFile_t;

/* Parses a whole map file. On failure returns NULL and writes the reason. */
rbspFile_t *R_BspFileLoad( const void *data, int size, char *error, int errorSize );
void        R_BspFileFree( rbspFile_t *file );

#ifdef __cplusplus
}
#endif

#endif
