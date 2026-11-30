// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - skeletal models, animations and the CPU pose evaluator.

#include "fakk/skeletal.h"

#include "util.h"

#include <cmath>

namespace fakk {

using detail::IndexOk;
using detail::RangeOk;
using detail::SetError;

namespace {

constexpr size_t kSkbHeaderSize     = 4 + 4 + 64 + 5 * 4;      // 92
constexpr size_t kSkbBoneSize       = 4 + 4 + 64;              // 72
constexpr size_t kSkbSurfaceSize    = 4 + 64 + 7 * 4;          // 96
constexpr size_t kSkbWeightSize     = 4 + 4 + 12;              // 20
constexpr size_t kSkbVertexBase     = 12 + 8 + 4;              // 24
constexpr size_t kSkaHeaderSize     = 4 + 4 + 64 + 9 * 4;      // 108
constexpr size_t kSkaFrameBase      = 24 + 4 + 12;             // 40
constexpr size_t kSkaBoneSize       = 16;                      // 4 + 3 + 1 shorts
constexpr size_t kSkaBoneSizeFloat  = 28;                      // 7 floats
constexpr float  kQuatScale   = 1.0f / 32767.0f; // 1 / TIKI_BONE_QUAT_MULTIPLIER
constexpr float  kOffsetScale = 1.0f / 63.0f;    // 1 / TIKI_BONE_OFFSET_MULTIPLIER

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

int32_t SkbModel::findBone(std::string_view wanted) const
{
    const std::string key = detail::Lower(wanted);
    for (size_t i = 0; i < bones.size(); ++i) {
        if (detail::Lower(bones[i].name) == key) {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

bool LoadSkb(const uint8_t *data, size_t size, SkbModel &out, std::string *error)
{
    out = SkbModel();
    if (data == nullptr || size < kSkbHeaderSize) {
        return Fail(error, "skb: file is shorter than the header");
    }
    ByteReader r(data, size);
    if (r.u32() != kSkbIdent) {
        return Fail(error, "skb: wrong ident (expected SKL)");
    }
    const int32_t version = r.i32();
    // Versions 1 and 2 (six retail models from earlier exporters) share the
    // version 3 layout, except that version 1 bones have no flags field.
    if (version < 1 || version > kSkbVersion) {
        return Fail(error, "skb: wrong version " + std::to_string(version));
    }
    if (!detail::ReadFixedString(r, 64, out.name)) {
        return Fail(error, "skb: name is not terminated");
    }
    const int32_t numSurfaces = r.i32();
    const int32_t numBones    = r.i32();
    const int32_t ofsBones    = r.i32();
    const int32_t ofsSurfaces = r.i32();
    const int32_t ofsEnd      = r.i32();
    if (numBones < 1 || static_cast<size_t>(numBones) > kSkelMaxBones) {
        return Fail(error, "skb: bone count " + std::to_string(numBones) + " outside 1.." + std::to_string(kSkelMaxBones));
    }
    if (numSurfaces < 0 || static_cast<size_t>(numSurfaces) > kSkelMaxSurfaces) {
        return Fail(error, "skb: surface count " + std::to_string(numSurfaces) + " exceeds the limit");
    }
    if (ofsEnd < 0 || static_cast<size_t>(ofsEnd) > size) {
        return Fail(error, "skb: end offset is past the file");
    }
    const int64_t end = ofsEnd;
    const size_t boneSize = version == 1 ? kSkbBoneSize - 4 : kSkbBoneSize;
    if (!RangeOk(ofsBones, static_cast<int64_t>(numBones) * static_cast<int64_t>(boneSize), end)) {
        return Fail(error, "skb: bones out of range");
    }

    r.seek(static_cast<size_t>(ofsBones));
    out.bones.resize(static_cast<size_t>(numBones));
    for (size_t i = 0; i < out.bones.size(); ++i) {
        SkelBone &b = out.bones[i];
        b.parent    = r.i32();
        b.flags     = version == 1 ? 0 : r.i32();
        if (!detail::ReadFixedString(r, 64, b.name)) {
            return Fail(error, "skb: bone " + std::to_string(i) + " name is not terminated");
        }
        // Parents precede children, so a pose composes in one pass.
        if (b.parent != -1 && !IndexOk(b.parent, static_cast<int64_t>(i))) {
            return Fail(error, "skb: bone " + std::to_string(i) + " parent out of range");
        }
    }

    int64_t surfaceOffset = ofsSurfaces;
    out.surfaces.resize(static_cast<size_t>(numSurfaces));
    for (size_t s = 0; s < out.surfaces.size(); ++s) {
        SkelSurface      &surf  = out.surfaces[s];
        const std::string where = "skb: surface " + std::to_string(s);
        if (!RangeOk(surfaceOffset, kSkbSurfaceSize, end)) {
            return Fail(error, where + " header out of range");
        }
        ByteReader sr(data + surfaceOffset, static_cast<size_t>(end - surfaceOffset));
        sr.u32(); // ident, "SKL " as written by the exporter
        if (!detail::ReadFixedString(sr, 64, surf.name)) {
            return Fail(error, where + " name is not terminated");
        }
        const int32_t numTriangles = sr.i32();
        const int32_t numVerts     = sr.i32();
        surf.minLod                = sr.i32();
        const int32_t ofsTriangles = sr.i32();
        const int32_t ofsVerts     = sr.i32();
        const int32_t ofsCollapse  = sr.i32();
        const int32_t ofsSurfEnd   = sr.i32();
        const int64_t span         = end - surfaceOffset;
        if (numTriangles < 0 || static_cast<size_t>(numTriangles) > kSkelMaxTriangles || numVerts < 0
            || static_cast<size_t>(numVerts) > kSkelMaxVerts) {
            return Fail(error, where + " triangle or vertex count exceeds the limit");
        }
        if (ofsSurfEnd < static_cast<int32_t>(kSkbSurfaceSize) || ofsSurfEnd > span
            || !RangeOk(ofsTriangles, static_cast<int64_t>(numTriangles) * 12, ofsSurfEnd)
            || !RangeOk(ofsCollapse, static_cast<int64_t>(numVerts) * 4, ofsSurfEnd)
            || !RangeOk(ofsVerts, 0, ofsSurfEnd)) {
            return Fail(error, where + " offsets out of range");
        }
        if (surf.minLod < 0 || surf.minLod > numVerts) {
            return Fail(error, where + " minimum LOD out of range");
        }

        sr.seek(static_cast<size_t>(ofsTriangles));
        surf.indexes.resize(static_cast<size_t>(numTriangles) * 3);
        for (int32_t &index : surf.indexes) {
            index = sr.i32();
            if (!IndexOk(index, numVerts)) {
                return Fail(error, where + " triangle index out of range");
            }
        }
        sr.seek(static_cast<size_t>(ofsCollapse));
        surf.collapseMap.resize(static_cast<size_t>(numVerts));
        for (size_t v = 0; v < surf.collapseMap.size(); ++v) {
            const int32_t target = sr.i32();
            // A vertex collapses onto itself or onto a lower-numbered one.
            if (!IndexOk(target, static_cast<int64_t>(v) + 1)) {
                return Fail(error, where + " collapse map out of range");
            }
            surf.collapseMap[v] = target;
        }

        ByteReader vr(data + surfaceOffset + ofsVerts, static_cast<size_t>(ofsSurfEnd - ofsVerts));
        surf.vertices.resize(static_cast<size_t>(numVerts));
        for (size_t v = 0; v < surf.vertices.size(); ++v) {
            SkelVertex &vert = surf.vertices[v];
            Vec3(vr, vert.normal);
            vert.texCoords[0]      = vr.f32();
            vert.texCoords[1]      = vr.f32();
            const int32_t numWeights = vr.i32();
            if (!vr.ok() || numWeights < 1 || static_cast<size_t>(numWeights) > kSkelMaxWeights
                || static_cast<size_t>(numWeights) * kSkbWeightSize > vr.remaining()) {
                return Fail(error, where + " vertex " + std::to_string(v) + " weights out of range");
            }
            vert.weights.resize(static_cast<size_t>(numWeights));
            for (SkelWeight &w : vert.weights) {
                w.bone   = vr.i32();
                w.weight = vr.f32();
                Vec3(vr, w.offset);
                if (!IndexOk(w.bone, numBones)) {
                    return Fail(error, where + " vertex weight bone out of range");
                }
            }
        }
        if (!vr.ok() || !sr.ok()) {
            return Fail(error, where + " is truncated");
        }
        surfaceOffset += ofsSurfEnd;
    }
    (void)kSkbVertexBase;
    return true;
}

bool LoadSka(const uint8_t *data, size_t size, SkaAnim &out, std::string *error)
{
    out = SkaAnim();
    if (data == nullptr || size < kSkaHeaderSize) {
        return Fail(error, "ska: file is shorter than the header");
    }
    ByteReader r(data, size);
    if (r.u32() != kSkaIdent) {
        return Fail(error, "ska: wrong ident (expected SKAN)");
    }
    out.version = r.i32();
    // Version 1 (one retail file) has the version 2 float layout.
    if (out.version < 1 || out.version > kSkaVersion) {
        return Fail(error, "ska: wrong version " + std::to_string(out.version));
    }
    if (!detail::ReadFixedString(r, 64, out.name)) {
        return Fail(error, "ska: name is not terminated");
    }
    int32_t ofsFrames = 0;
    if (out.version == kSkaVersion) {
        out.type = r.i32();
    }
    const int32_t numFrames = r.i32();
    out.numBones            = r.i32();
    out.totalTime           = r.f32();
    out.frameTime           = r.f32();
    Vec3(r, out.totalDelta);
    if (out.version != kSkaVersion) {
        r.i32(); // unused by the version 1 and 2 readers
    }
    ofsFrames = r.i32();

    // Three retail animations carry 0xCCCCCCCC (uninitialised memory in the
    // exporter) here. Only TIKI_ANIM_NO_OFFSETS has a meaning; anything else
    // plays as a normal animation.
    if (out.type != kSkaTypeNoOffsets) {
        out.type = kSkaTypeNormal;
    }
    if (numFrames < 1 || static_cast<size_t>(numFrames) > kSkelMaxFrames) {
        return Fail(error, "ska: frame count " + std::to_string(numFrames) + " outside 1.." + std::to_string(kSkelMaxFrames));
    }
    if (out.numBones < 1 || static_cast<size_t>(out.numBones) > kSkelMaxBones) {
        return Fail(error, "ska: bone count " + std::to_string(out.numBones) + " exceeds the limit");
    }
    if (!(out.frameTime > 0) || !std::isfinite(out.totalTime)) {
        return Fail(error, "ska: frame time is not positive");
    }
    const size_t  boneSize  = out.version == kSkaVersion ? kSkaBoneSize : kSkaBoneSizeFloat;
    const int64_t frameSize = static_cast<int64_t>(kSkaFrameBase + boneSize * static_cast<size_t>(out.numBones));
    if (!RangeOk(ofsFrames, frameSize * numFrames, static_cast<int64_t>(size))
        || ofsFrames < static_cast<int32_t>(kSkaHeaderSize)) {
        return Fail(error, "ska: frames out of range");
    }

    r.seek(static_cast<size_t>(ofsFrames));
    out.frames.resize(static_cast<size_t>(numFrames));
    for (SkaFrame &f : out.frames) {
        Vec3(r, f.bounds[0]);
        Vec3(r, f.bounds[1]);
        f.radius = r.f32();
        Vec3(r, f.delta);
        f.bones.resize(static_cast<size_t>(out.numBones));
        for (BonePose &b : f.bones) {
            if (out.version == kSkaVersion) {
                for (float &q : b.quat) {
                    q = static_cast<float>(static_cast<int16_t>(r.u16())) * kQuatScale;
                }
                for (float &o : b.offset) {
                    o = static_cast<float>(static_cast<int16_t>(r.u16())) * kOffsetScale;
                }
                r.u16(); // padding
            } else {
                for (float &q : b.quat) {
                    q = r.f32();
                }
                for (float &o : b.offset) {
                    o = r.f32();
                }
            }
        }
    }
    if (!r.ok()) {
        return Fail(error, "ska: truncated");
    }
    return true;
}

// ---------------------------------------------------------------------------
// Evaluator

namespace {

void NormalizeQuat(float (&q)[4])
{
    const float len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (len > 0) {
        for (float &c : q) {
            c /= len;
        }
    } else {
        q[0] = q[1] = q[2] = 0;
        q[3]               = 1;
    }
}

void LerpPose(const BonePose &a, const BonePose &b, float t, BonePose &out)
{
    const float dot  = a.quat[0] * b.quat[0] + a.quat[1] * b.quat[1] + a.quat[2] * b.quat[2] + a.quat[3] * b.quat[3];
    const float sign = dot < 0 ? -1.0f : 1.0f; // shorter arc
    float       q[4];
    for (int k = 0; k < 4; ++k) {
        q[k] = a.quat[k] * (1 - t) + b.quat[k] * sign * t;
    }
    NormalizeQuat(q);
    for (int k = 0; k < 4; ++k) {
        out.quat[k] = q[k];
    }
    for (int k = 0; k < 3; ++k) {
        out.offset[k] = a.offset[k] * (1 - t) + b.offset[k] * t;
    }
}

} // namespace

void QuatToAxis(const float q[4], float axis[3][3])
{
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    // Rows are the bone's axes in its parent's frame. With rows as axes this is
    // the usual matrix of (x, y, z, w); as a column-vector rotation it is the
    // conjugate, which is how Ritual's exporter wrote the quaternions.
    axis[0][0] = 1 - 2 * (y * y + z * z);
    axis[0][1] = 2 * (x * y - z * w);
    axis[0][2] = 2 * (x * z + y * w);
    axis[1][0] = 2 * (x * y + z * w);
    axis[1][1] = 1 - 2 * (x * x + z * z);
    axis[1][2] = 2 * (y * z - x * w);
    axis[2][0] = 2 * (x * z - y * w);
    axis[2][1] = 2 * (y * z + x * w);
    axis[2][2] = 1 - 2 * (x * x + y * y);
}

AnimSample SampleBetweenFrames(const SkaAnim *anim, int frame, int oldframe, float backlerp)
{
    AnimSample out;
    out.anim = anim;
    out.loop = false;
    if (anim == nullptr || anim->frames.empty()) {
        return out;
    }
    const int n = static_cast<int>(anim->frames.size());
    const int f = frame < 0 ? 0 : (frame >= n ? n - 1 : frame);
    const int o = oldframe < 0 ? 0 : (oldframe >= n ? n - 1 : oldframe);
    const float t = 1.0f - (backlerp < 0 ? 0 : (backlerp > 1 ? 1 : backlerp)); // 0 at oldframe
    float pos = static_cast<float>(f);
    if (f == o + 1 || f == o - 1) {
        pos = static_cast<float>(o) + static_cast<float>(f - o) * t;
    } else if (n > 1 && o == n - 1 && f == 0) {
        pos      = static_cast<float>(o) + t; // past the last frame, wrapping to the first
        out.loop = true;
    } else if (n > 1 && o == 0 && f == n - 1) {
        pos      = static_cast<float>(n) - t; // before the first frame, wrapping to the last
        out.loop = true;
    }
    out.time = pos * anim->frameTime;
    return out;
}

bool SampleAnim(const AnimSample &sample, std::vector<BonePose> &out)
{
    const SkaAnim *anim = sample.anim;
    if (anim == nullptr || anim->frames.empty()) {
        return false;
    }
    const size_t frames = anim->frames.size();
    float        pos    = sample.time / anim->frameTime;
    if (!std::isfinite(pos) || pos < 0) {
        pos = 0;
    }
    size_t f0 = 0, f1 = 0;
    float  t  = 0;
    if (sample.loop) {
        pos = std::fmod(pos, static_cast<float>(frames));
        f0  = static_cast<size_t>(pos);
        f0  = f0 < frames ? f0 : frames - 1;
        f1  = (f0 + 1) % frames;
        t   = pos - static_cast<float>(f0);
    } else if (pos >= static_cast<float>(frames - 1)) {
        f0 = f1 = frames - 1;
    } else {
        f0 = static_cast<size_t>(pos);
        f1 = f0 + 1;
        t  = pos - static_cast<float>(f0);
    }
    const auto &a = anim->frames[f0].bones;
    const auto &b = anim->frames[f1].bones;
    out.resize(a.size());
    for (size_t i = 0; i < a.size(); ++i) {
        LerpPose(a[i], b[i], t, out[i]);
    }
    return true;
}

void BlendPoses(const std::vector<BonePose> &a, const std::vector<BonePose> &b, float t, std::vector<BonePose> &out)
{
    const size_t n = a.size() < b.size() ? a.size() : b.size();
    out.resize(n);
    for (size_t i = 0; i < n; ++i) {
        LerpPose(a[i], b[i], t, out[i]);
    }
}

void ComposePose(const SkbModel &model, const std::vector<BonePose> &local, std::vector<BoneTransform> &out)
{
    ComposePose(model, local, {}, out);
}

void ComposePose(const SkbModel &model, const std::vector<BonePose> &local,
                 const std::vector<BoneController> &controllers, std::vector<BoneTransform> &out)
{
    out.assign(model.bones.size(), BoneTransform());
    auto applyControllers = [&](size_t i) {
        for (const BoneController &c : controllers) {
            if (c.bone != static_cast<int32_t>(i)) {
                continue;
            }
            float m[3][3];
            QuatToAxis(c.quat, m);
            float a[3][3];
            for (int r = 0; r < 3; ++r) {
                for (int k = 0; k < 3; ++k) {
                    a[r][k] = out[i].axis[r][k];
                }
            }
            // each axis (a row) times the controller's matrix
            for (int r = 0; r < 3; ++r) {
                for (int k = 0; k < 3; ++k) {
                    out[i].axis[r][k] = a[r][0] * m[0][k] + a[r][1] * m[1][k] + a[r][2] * m[2][k];
                }
            }
        }
    };
    for (size_t i = 0; i < model.bones.size() && i < local.size(); ++i) {
        float axis[3][3];
        QuatToAxis(local[i].quat, axis);
        const int32_t parent = model.bones[i].parent;
        if (parent < 0) {
            for (int r = 0; r < 3; ++r) {
                for (int c = 0; c < 3; ++c) {
                    out[i].axis[r][c] = axis[r][c];
                }
                out[i].origin[r] = local[i].offset[r];
            }
            applyControllers(i);
            continue;
        }
        const BoneTransform &p = out[static_cast<size_t>(parent)];
        // child axis row r = sum_k axis[r][k] * parent axis row k
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                out[i].axis[r][c] = axis[r][0] * p.axis[0][c] + axis[r][1] * p.axis[1][c] + axis[r][2] * p.axis[2][c];
            }
        }
        for (int c = 0; c < 3; ++c) {
            out[i].origin[c] = p.origin[c] + local[i].offset[0] * p.axis[0][c] + local[i].offset[1] * p.axis[1][c]
                             + local[i].offset[2] * p.axis[2][c];
        }
        applyControllers(i);
    }
}

namespace {

bool EvaluateChannel(const AnimChannel &channel, size_t numBones, std::vector<BonePose> &out, std::string *error)
{
    for (const AnimSample *s : {&channel.to, &channel.from}) {
        if (s->anim && static_cast<size_t>(s->anim->numBones) != numBones) {
            return Fail(error, "pose: animation " + s->anim->name + " has " + std::to_string(s->anim->numBones)
                                   + " bones, the model " + std::to_string(numBones));
        }
    }
    if (!SampleAnim(channel.to, out)) {
        return Fail(error, "pose: channel has no animation");
    }
    if (channel.from.anim && channel.blend < 1) {
        std::vector<BonePose> from;
        SampleAnim(channel.from, from);
        const float t = channel.blend < 0 ? 0 : channel.blend;
        BlendPoses(from, out, t, out);
    }
    return true;
}

} // namespace

bool EvaluateLocalPose(const SkbModel &model, const PoseInput &input, std::vector<BonePose> &local, std::string *error)
{
    const size_t          n = model.bones.size();
    std::vector<BonePose> legs, torso;
    if (!EvaluateChannel(input.legs, n, legs, error)) {
        return false;
    }
    local = legs;
    if (input.torso.to.anim) {
        if (!EvaluateChannel(input.torso, n, torso, error)) {
            return false;
        }
        for (size_t i = 0; i < n; ++i) {
            if (!(model.bones[i].flags & kSkelBoneFlagLeg)) {
                local[i] = torso[i];
            }
        }
    }
    return true;
}

bool EvaluatePose(const SkbModel &model, const PoseInput &input, std::vector<BoneTransform> &out, std::string *error)
{
    std::vector<BonePose> local;
    if (!EvaluateLocalPose(model, input, local, error)) {
        return false;
    }
    ComposePose(model, local, out);
    return true;
}

void SkinSurface(const SkelSurface &surface, const std::vector<BoneTransform> &pose, std::vector<float> &xyz)
{
    xyz.assign(surface.vertices.size() * 3, 0.0f);
    for (size_t v = 0; v < surface.vertices.size(); ++v) {
        float *dst = &xyz[v * 3];
        for (const SkelWeight &w : surface.vertices[v].weights) {
            const BoneTransform &b = pose[static_cast<size_t>(w.bone)];
            for (int c = 0; c < 3; ++c) {
                const float p = b.origin[c] + w.offset[0] * b.axis[0][c] + w.offset[1] * b.axis[1][c]
                              + w.offset[2] * b.axis[2][c];
                dst[c] += w.weight * p;
            }
        }
    }
}

} // namespace fakk
