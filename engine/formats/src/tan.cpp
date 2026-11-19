// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - TIKI vertex-animated models (.tan, version 2).

#include "fakk/tan.h"

#include "util.h"

#include <cmath>

namespace fakk {

using detail::IndexOk;
using detail::RangeOk;
using detail::SetError;

namespace {

constexpr size_t kTanHeaderSize  = 4 + 4 + 64 + 3 * 4 + 4 + 12 + 4 + 4 + 16 * 4 + 4; // 176
constexpr size_t kTanFrameSize   = 17 * 4;                                         // 68
constexpr size_t kTanSurfaceSize = 4 + 64 + 9 * 4;                                 // 104
constexpr size_t kTanTagFrame    = 12 * 4;                                         // 48

bool Fail(std::string *error, const std::string &message)
{
    SetError(error, message);
    return false;
}

void Vec3(ByteReader &r, float (&v)[3])
{
    v[0] = r.f32();
    v[1] = r.f32();
    v[2] = r.f32();
}

} // namespace

bool LoadTan(const uint8_t *data, size_t size, TanModel &out, std::string *error)
{
    out = TanModel();
    if (data == nullptr || size < kTanHeaderSize) {
        return Fail(error, "tan: file is shorter than the header");
    }
    ByteReader r(data, size);
    if (r.u32() != kTanIdent) {
        return Fail(error, "tan: wrong ident (expected TAN)");
    }
    const int32_t version = r.i32();
    if (version != kTanVersion) {
        return Fail(error, "tan: wrong version " + std::to_string(version));
    }
    if (!detail::ReadFixedString(r, 64, out.name)) {
        return Fail(error, "tan: name is not terminated");
    }
    const int32_t numFrames   = r.i32();
    const int32_t numTags     = r.i32();
    const int32_t numSurfaces = r.i32();
    out.totalTime             = r.f32();
    Vec3(r, out.totalDelta);
    const int32_t ofsFrames   = r.i32();
    const int32_t ofsSurfaces = r.i32();
    int32_t       ofsTags[kTanMaxTags];
    for (int32_t &o : ofsTags) {
        o = r.i32();
    }
    const int32_t ofsEnd = r.i32();

    if (numFrames < 1 || static_cast<size_t>(numFrames) > kTanMaxFrames) {
        return Fail(error, "tan: frame count " + std::to_string(numFrames) + " outside 1.." + std::to_string(kTanMaxFrames));
    }
    if (numTags < 0 || static_cast<size_t>(numTags) > kTanMaxTags) {
        return Fail(error, "tan: tag count exceeds the limit");
    }
    if (numSurfaces < 0 || static_cast<size_t>(numSurfaces) > kTanMaxSurfaces) {
        return Fail(error, "tan: surface count exceeds the limit");
    }
    if (ofsEnd < static_cast<int32_t>(kTanHeaderSize) || static_cast<size_t>(ofsEnd) > size) {
        return Fail(error, "tan: end offset out of range");
    }
    const int64_t end = ofsEnd;
    if (!RangeOk(ofsFrames, static_cast<int64_t>(numFrames) * kTanFrameSize, end)) {
        return Fail(error, "tan: frames out of range");
    }

    r.seek(static_cast<size_t>(ofsFrames));
    out.frames.resize(static_cast<size_t>(numFrames));
    for (TanFrame &f : out.frames) {
        Vec3(r, f.bounds[0]);
        Vec3(r, f.bounds[1]);
        Vec3(r, f.scale);
        Vec3(r, f.offset);
        Vec3(r, f.delta);
        f.radius    = r.f32();
        f.frameTime = r.f32();
    }

    out.tags.resize(static_cast<size_t>(numTags));
    for (size_t t = 0; t < out.tags.size(); ++t) {
        if (!RangeOk(ofsTags[t], 64 + static_cast<int64_t>(numFrames) * kTanTagFrame, end)) {
            return Fail(error, "tan: tag " + std::to_string(t) + " out of range");
        }
        r.seek(static_cast<size_t>(ofsTags[t]));
        TanTag &tag = out.tags[t];
        if (!detail::ReadFixedString(r, 64, tag.name)) {
            return Fail(error, "tan: tag name is not terminated");
        }
        tag.frames.resize(static_cast<size_t>(numFrames));
        for (TanTagFrame &tf : tag.frames) {
            Vec3(r, tf.origin);
            for (auto &a : tf.axis) {
                Vec3(r, a);
            }
        }
    }

    int64_t offset = ofsSurfaces;
    out.surfaces.resize(static_cast<size_t>(numSurfaces));
    for (size_t s = 0; s < out.surfaces.size(); ++s) {
        const std::string where = "tan: surface " + std::to_string(s);
        if (!RangeOk(offset, kTanSurfaceSize, end)) {
            return Fail(error, where + " header out of range");
        }
        ByteReader  sr(data + offset, static_cast<size_t>(end - offset));
        TanSurface &surf = out.surfaces[s];
        sr.u32(); // ident
        if (!detail::ReadFixedString(sr, 64, surf.name)) {
            return Fail(error, where + " name is not terminated");
        }
        const int32_t surfFrames   = sr.i32();
        surf.numVerts              = sr.i32();
        surf.minLod                = sr.i32();
        const int32_t numTriangles = sr.i32();
        const int32_t ofsTris      = sr.i32();
        const int32_t ofsCollapse  = sr.i32();
        const int32_t ofsSt        = sr.i32();
        const int32_t ofsXyz       = sr.i32();
        const int32_t ofsSurfEnd   = sr.i32();
        const int64_t nv           = surf.numVerts;
        if (surfFrames != numFrames) {
            return Fail(error, where + " has " + std::to_string(surfFrames) + " frames, the model "
                                   + std::to_string(numFrames));
        }
        if (nv < 0 || static_cast<size_t>(nv) > kTanMaxVerts || numTriangles < 0
            || static_cast<size_t>(numTriangles) > kTanMaxTriangles) {
            return Fail(error, where + " vertex or triangle count exceeds the limit");
        }
        if (surf.minLod < 0 || surf.minLod > nv) {
            return Fail(error, where + " minimum LOD out of range");
        }
        if (ofsSurfEnd < static_cast<int32_t>(kTanSurfaceSize) || ofsSurfEnd > end - offset
            || !RangeOk(ofsTris, static_cast<int64_t>(numTriangles) * 12, ofsSurfEnd)
            || !RangeOk(ofsCollapse, nv * 4, ofsSurfEnd) || !RangeOk(ofsSt, nv * 8, ofsSurfEnd)
            || !RangeOk(ofsXyz, nv * numFrames * 8, ofsSurfEnd)) {
            return Fail(error, where + " offsets out of range");
        }

        sr.seek(static_cast<size_t>(ofsTris));
        surf.indexes.resize(static_cast<size_t>(numTriangles) * 3);
        for (int32_t &i : surf.indexes) {
            i = sr.i32();
            if (!IndexOk(i, nv)) {
                return Fail(error, where + " triangle index out of range");
            }
        }
        sr.seek(static_cast<size_t>(ofsCollapse));
        surf.collapseMap.resize(static_cast<size_t>(nv));
        for (size_t v = 0; v < surf.collapseMap.size(); ++v) {
            const int32_t target = sr.i32();
            if (!IndexOk(target, static_cast<int64_t>(v) + 1)) {
                return Fail(error, where + " collapse map out of range");
            }
            surf.collapseMap[v] = target;
        }
        sr.seek(static_cast<size_t>(ofsSt));
        surf.st.resize(static_cast<size_t>(nv) * 2);
        for (float &st : surf.st) {
            st = sr.f32();
        }
        sr.seek(static_cast<size_t>(ofsXyz));
        const size_t packed = static_cast<size_t>(nv) * static_cast<size_t>(numFrames);
        surf.xyz.resize(packed * 3);
        surf.normals.resize(packed);
        for (size_t i = 0; i < packed; ++i) {
            surf.xyz[i * 3 + 0] = sr.u16();
            surf.xyz[i * 3 + 1] = sr.u16();
            surf.xyz[i * 3 + 2] = sr.u16();
            surf.normals[i]     = static_cast<int16_t>(sr.u16());
        }
        if (!sr.ok()) {
            return Fail(error, where + " is truncated");
        }
        offset += ofsSurfEnd;
    }
    if (!r.ok()) {
        return Fail(error, "tan: truncated");
    }
    return true;
}

void TanFramePositions(const TanModel &model, const TanSurface &surface, size_t frame, std::vector<float> &xyz)
{
    TanLerpPositions(model, surface, frame, frame, 0, xyz);
}

void TanLerpPositions(const TanModel &model, const TanSurface &surface, size_t a, size_t b, float t,
                      std::vector<float> &xyz)
{
    const size_t nv = static_cast<size_t>(surface.numVerts);
    xyz.resize(nv * 3);
    const TanFrame &fa = model.frames[a];
    const TanFrame &fb = model.frames[b];
    for (size_t v = 0; v < nv; ++v) {
        for (int c = 0; c < 3; ++c) {
            const float pa = static_cast<float>(surface.xyz[(a * nv + v) * 3 + static_cast<size_t>(c)]) * fa.scale[c]
                           + fa.offset[c];
            const float pb = static_cast<float>(surface.xyz[(b * nv + v) * 3 + static_cast<size_t>(c)]) * fb.scale[c]
                           + fb.offset[c];
            xyz[v * 3 + static_cast<size_t>(c)] = pa + (pb - pa) * t;
        }
    }
}

void TanDecodeNormal(int16_t packed, float out[3])
{
    const auto  bits = static_cast<uint16_t>(packed);
    const float lat  = static_cast<float>((bits >> 8) & 0xff) * (6.28318530718f / 255.0f);
    const float lng  = static_cast<float>(bits & 0xff) * (6.28318530718f / 255.0f);
    out[0]           = std::cos(lat) * std::sin(lng);
    out[1]           = std::sin(lat) * std::sin(lng);
    out[2]           = std::cos(lng);
}

} // namespace fakk
