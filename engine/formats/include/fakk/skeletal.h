// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - skeletal models (.skb), skeletal animations (.ska) and the
// CPU pose evaluator (chunk 2.4).
//
// Layouts are Ritual's qfiles.h (skelHeader_t, skelSurface_t, skelVertex_t,
// skelBoneName_t, skelAnimHeader_t, skelFrame_t, skelBone_t). Version 3
// animations pack each bone as four shorts of quaternion (scale 1/32767) and
// three shorts of offset (scale 1/63, TIKI_BONE_OFFSET_MULTIPLIER). 132
// retail animations are versions 1 and 2, which store the same seven values
// as floats and have no `type` field. Six retail models are versions 1 and 2,
// with the version 3 layout (version 1 bones lack the flags field).
//
// Conventions, measured on the retail data (docs/formats/skeletal.md): a
// bone's quaternion is (x, y, z, w) and rotates from the bone's frame to its
// parent's as the conjugate of the usual matrix; its offset is in the
// parent's frame. Skinning every retail mesh with these conventions lands
// inside the bounds Ritual's exporter stored in each frame.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fakk {

constexpr uint32_t kSkbIdent   = 0x204C4B53u; // "SKL "
constexpr uint32_t kSkaIdent   = 0x4E414B53u; // "SKAN"
constexpr int32_t  kSkbVersion = 3;
constexpr int32_t  kSkaVersion = 3;
constexpr int32_t  kSkaVersionFloat = 2;

// Limits (qfiles.h TIKI_* and TIKI_SKEL_*).
constexpr size_t kSkelMaxBones     = 100;  // TIKI_SKEL_MAXBONES
constexpr size_t kSkelMaxSurfaces  = 32;   // TIKI_MAX_SURFACES
constexpr size_t kSkelMaxVerts     = 1200; // TIKI_MAX_VERTS
constexpr size_t kSkelMaxTriangles = 4096; // TIKI_MAX_TRIANGLES
constexpr size_t kSkelMaxFrames    = 2048; // TIKI_MAX_FRAMES
constexpr size_t kSkelMaxWeights   = kSkelMaxBones;

constexpr int32_t kSkelBoneFlagLeg = 1; // TIKI_BONEFLAG_LEG
constexpr int32_t kSkaTypeNormal    = 0; // TIKI_ANIM_NORMAL
constexpr int32_t kSkaTypeNoOffsets = 1; // TIKI_ANIM_NO_OFFSETS

struct SkelBone {
    std::string name;
    int32_t     parent = -1; // -1: root
    int32_t     flags  = 0;
};

struct SkelWeight {
    int32_t bone   = 0;
    float   weight = 0;
    float   offset[3] = {0, 0, 0}; // in the bone's frame
};

struct SkelVertex {
    float                   normal[3]    = {0, 0, 0};
    float                   texCoords[2] = {0, 0};
    std::vector<SkelWeight> weights;
};

struct SkelSurface {
    std::string             name;
    int32_t                 minLod = 0;
    std::vector<int32_t>    indexes;     // 3 per triangle
    std::vector<SkelVertex> vertices;
    std::vector<int32_t>    collapseMap; // one per vertex, LOD collapse target
};

struct SkbModel {
    std::string              name;
    std::vector<SkelBone>    bones;
    std::vector<SkelSurface> surfaces;

    int32_t findBone(std::string_view name) const; // case-insensitive, -1 if absent
};

struct BonePose {
    float quat[4]   = {0, 0, 0, 1}; // x, y, z, w
    float offset[3] = {0, 0, 0};
};

struct SkaFrame {
    float                 bounds[2][3] = {};
    float                 radius       = 0;
    float                 delta[3]     = {0, 0, 0};
    std::vector<BonePose> bones;
};

struct SkaAnim {
    std::string           name;
    int32_t               version   = 0;
    int32_t               type      = kSkaTypeNormal;
    int32_t               numBones  = 0;
    float                 totalTime = 0;
    float                 frameTime = 0;
    float                 totalDelta[3] = {0, 0, 0};
    std::vector<SkaFrame> frames;
};

bool LoadSkb(const uint8_t *data, size_t size, SkbModel &out, std::string *error);
bool LoadSka(const uint8_t *data, size_t size, SkaAnim &out, std::string *error);

// ---------------------------------------------------------------------------
// Pose evaluator. CPU only; drawing arrives in phase 5.

// A bone's placement in model space.
struct BoneTransform {
    float axis[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; // rows: the bone's x, y and z axes
    float origin[3]  = {0, 0, 0};
};

// One animation sampled at a time. `loop` wraps the time over the total; a
// non-looping animation holds its last frame.
struct AnimSample {
    const SkaAnim *anim = nullptr;
    float          time = 0;
    bool           loop = true;
};

// A channel plays one animation, optionally cross-blending out of another:
// the result is `from` weighted (1 - blend) and `to` weighted blend.
struct AnimChannel {
    AnimSample to;
    AnimSample from;      // from.anim == nullptr: no cross-blend
    float      blend = 1; // 0..1
};

// Legs drive the bones flagged kSkelBoneFlagLeg; torso drives the rest. With
// no torso animation the legs channel drives every bone.
struct PoseInput {
    AnimChannel legs;
    AnimChannel torso;
};

// The sample a refEntity's frame pair shows: backlerp 1 is oldframe, 0 is
// frame. Only neighbouring frames lerp (the cgame steps one frame at a time,
// forwards or, for delta-driven animations, backwards), including the wrap
// between the last frame and the first; any other jump shows frame.
AnimSample SampleBetweenFrames(const SkaAnim *anim, int frame, int oldframe, float backlerp);

// Samples an animation's local bone poses at a time, interpolating between
// frames (normalised quaternion lerp along the shorter arc, linear offset).
bool SampleAnim(const AnimSample &sample, std::vector<BonePose> &out);

// Blends two local poses: a weighted (1 - t), b weighted t.
void BlendPoses(const std::vector<BonePose> &a, const std::vector<BonePose> &b, float t, std::vector<BonePose> &out);

// Local poses to model-space transforms, root first (parents precede children
// in every retail skeleton; the loader enforces it).
void ComposePose(const SkbModel &model, const std::vector<BonePose> &local, std::vector<BoneTransform> &out);

// A bone controller (entityState_t bone_tag/bone_quat): the game turns a bone
// by a rotation given as a quaternion of its Euler angles (EulerToQuat).
struct BoneController {
    int32_t bone    = -1;
    float   quat[4] = {0, 0, 0, 1}; // x, y, z, w
};

// ComposePose with controllers. A controller turns the bone's model-space
// axes about its pivot (axes times the controller's matrix, the way Ritual's
// skeletor applies m_controller), after its parent is composed; the bone's
// children follow it. Several controllers on one bone apply in order.
void ComposePose(const SkbModel &model, const std::vector<BonePose> &local,
                 const std::vector<BoneController> &controllers, std::vector<BoneTransform> &out);

// Legs, torso and cross-blend as local (parent-relative) bone poses, before
// ComposePose: the engine applies bone controllers in between (phase 4).
bool EvaluateLocalPose(const SkbModel &model, const PoseInput &input, std::vector<BonePose> &local, std::string *error);

// The full evaluator: legs, torso and cross-blend. Fails if an animation's
// bone count differs from the model's.
bool EvaluatePose(const SkbModel &model, const PoseInput &input, std::vector<BoneTransform> &out, std::string *error);

// Model-space vertex positions of one surface in a pose.
void SkinSurface(const SkelSurface &surface, const std::vector<BoneTransform> &pose, std::vector<float> &xyz);

void QuatToAxis(const float quat[4], float axis[3][3]);

} // namespace fakk
