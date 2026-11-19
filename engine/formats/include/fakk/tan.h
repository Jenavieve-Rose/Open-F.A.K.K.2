// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - TIKI vertex-animated models (.tan, version 2) (chunk 2.5).
//
// Layout is Ritual's qfiles.h: tikiHeader_t ("TAN ", version 2), tikiFrame_t,
// tikiSurface_t, tikiTag_t and tikiTagData_t. Vertex positions are packed as
// three unsigned shorts per frame, decoded as value * frame.scale +
// frame.offset; normals are one short of latitude and longitude bytes, as in
// MD3.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace fakk {

constexpr uint32_t kTanIdent   = 0x204E4154u; // "TAN "
constexpr int32_t  kTanVersion = 2;

// Limits (qfiles.h TIKI_*).
constexpr size_t kTanMaxFrames    = 2048; // TIKI_MAX_FRAMES
constexpr size_t kTanMaxSurfaces  = 32;   // TIKI_MAX_SURFACES
constexpr size_t kTanMaxTags      = 16;   // TIKI_MAX_TAGS
constexpr size_t kTanMaxVerts     = 1200; // TIKI_MAX_VERTS
constexpr size_t kTanMaxTriangles = 4096; // TIKI_MAX_TRIANGLES

struct TanFrame {
    float bounds[2][3] = {};
    float scale[3]     = {0, 0, 0};
    float offset[3]    = {0, 0, 0};
    float delta[3]     = {0, 0, 0};
    float radius       = 0;
    float frameTime    = 0;
};

struct TanSurface {
    std::string           name;
    int32_t               numVerts = 0;
    int32_t               minLod   = 0;
    std::vector<int32_t>  indexes;      // 3 per triangle
    std::vector<int32_t>  collapseMap;  // one per vertex
    std::vector<float>    st;           // 2 per vertex
    std::vector<uint16_t> xyz;          // 3 per vertex per frame
    std::vector<int16_t>  normals;      // 1 per vertex per frame
};

struct TanTagFrame {
    float origin[3]  = {0, 0, 0};
    float axis[3][3] = {};
};

struct TanTag {
    std::string              name;
    std::vector<TanTagFrame> frames;
};

struct TanModel {
    std::string             name;
    float                   totalTime     = 0;
    float                   totalDelta[3] = {0, 0, 0};
    std::vector<TanFrame>   frames;
    std::vector<TanSurface> surfaces;
    std::vector<TanTag>     tags;
};

bool LoadTan(const uint8_t *data, size_t size, TanModel &out, std::string *error);

// Model-space positions of a surface at a frame (3 floats per vertex).
void TanFramePositions(const TanModel &model, const TanSurface &surface, size_t frame, std::vector<float> &xyz);

// Positions interpolated between two frames: a weighted (1 - t), b weighted t.
void TanLerpPositions(const TanModel &model, const TanSurface &surface, size_t a, size_t b, float t,
                      std::vector<float> &xyz);

// The unit normal a packed latitude/longitude short encodes.
void TanDecodeNormal(int16_t packed, float out[3]);

} // namespace fakk
