// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - a level's walls for the sound back ends (chunk 7.14).
//
// Builds, from a map's draw surfaces, the simplified triangle mesh a back end
// with geometric acoustics (PHASE) hands its occluders. No PHASE here: the
// mesh is plain data (snd_backend.h's sndGeometry_t), so it is measured and
// tested on every platform.
//
// What goes in: the opaque, solid surfaces of the world (model 0) and of each
// inline model "*n" (doors, platforms; in the model's own space, placed by its
// entity). Planar faces and triangle soups as compiled; patches as their
// control grid. What stays out: sky, nodraw and non-solid surfaces, water,
// slime, lava and fog, and anything not solid (triggers, clips, foliage,
// windows). Detail stays in (see MaterialForShader); the clustering takes the
// small detail away.
//
// Simplification is vertex clustering: every corner snaps to a grid of
// `cell` game units, triangles that collapse are dropped, and so are
// triangles repeated with the same corners. Walls and floors keep their
// shape; trim, pipes and small props fold away.
#pragma once

#include "fakk/bsp.h"
#include "snd_backend.h"

#include <cstdint>
#include <vector>

namespace snd {

struct GeometryMesh {
    int                  submodel = 0;
    std::vector<float>   verts;     // xyz, game units, model space
    std::vector<int32_t> indexes;   // three per triangle
    std::vector<uint8_t> materials; // sndMaterial_t per triangle
};

struct GeometryStats {
    int surfacesKept    = 0;
    int surfacesSkipped = 0;
    int trianglesIn     = 0; // before simplification
    int trianglesOut    = 0;
    int vertsOut        = 0;
    int meshes          = 0;
};

struct Geometry {
    std::vector<GeometryMesh>      meshes;
    std::vector<sndGeometryMesh_t> views; // what a back end sees, into meshes
    sndGeometry_t                  c{};   // c.meshes points at views

    void link();
};

// The material a shader's surface flags name (surfaceflags.h SURF_TYPE_*),
// or -1 if the shader is left out of the sound geometry.
// keepDetail: keep detail surfaces that are solid and drawn. FAKK2's levels
// mark whole roofs, floors and walls detail (for the compiler's vis), so
// leaving detail out opens holes the sound would go through.
int MaterialForShader(int32_t surfaceFlags, int32_t contentFlags, bool keepDetail = true);

// Builds the sound geometry of `map`. cell: the clustering grid, game units
// (0: no clustering). Returns false if the map has no world model.
bool BuildGeometry(const fakk::BspMap &map, float cell, Geometry &out, GeometryStats *stats, bool keepDetail = true);

} // namespace snd
