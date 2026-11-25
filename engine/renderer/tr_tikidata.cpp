// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - tr_tikidata.h: TIKI models for the renderer (chunk 5.6).
#include "tr_tikidata.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "fakk/skeletal.h"
#include "fakk/tan.h"
#include "fakk/tikimodel.h"

struct rtiki_s {
    fakk::LoadedTiki                      t;
    std::vector<std::vector<std::string>> shaders; // per surface, per skin
};

namespace {

struct PoseEntry {
    const rtiki_s                   *model = nullptr;
    std::vector<fakk::BoneTransform> bones;
};

std::unordered_map<long long, PoseEntry> g_poses;

bool SameName(const std::string &a, const std::string &b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); i++) {
        char x = a[i], y = b[i];
        x = (x >= 'A' && x <= 'Z') ? char(x - 'A' + 'a') : x;
        y = (y >= 'A' && y <= 'Z') ? char(y - 'A' + 'a') : y;
        if (x != y) {
            return false;
        }
    }
    return true;
}

int Clamp(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void QuatMultiply(const float a[4], const float b[4], float out[4])
{
    out[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    out[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    out[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    out[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}

// One channel (legs or torso) of a refEntity's animation state, as the
// server's tag code builds it (engine/fakkcompat/fc_tiki.cpp, Channel), with
// the frame lerp the server does not need.
bool Sample(const rtiki_s &m, int anim, int frame, int oldframe, float backlerp, fakk::AnimSample &out)
{
    if (anim < 0 || size_t(anim) >= m.t.anims.size() || !m.t.anims[size_t(anim)].ska) {
        return false;
    }
    const fakk::SkaAnim *ska = m.t.anims[size_t(anim)].ska.get();
    const int            n   = int(ska->frames.size());
    const float          f   = float(Clamp(frame, 0, n - 1));
    const float          o   = float(Clamp(oldframe, 0, n - 1));
    out.anim                 = ska;
    out.time                 = (f + (o - f) * backlerp) * ska->frameTime;
    out.loop                 = false;
    return true;
}

fakk::AnimChannel Channel(const rtiki_s &m, int anim, int oldanim, int frame, int oldframe, float backlerp, int cbAnim,
                          int cbFrame, int cbOldFrame, float cbBacklerp, float cbLerp)
{
    fakk::AnimChannel ch;
    if (!Sample(m, anim, frame, oldanim == anim ? oldframe : frame, backlerp, ch.to)) {
        return ch;
    }
    if (cbLerp >= 0.0f && cbLerp < 1.0f && Sample(m, cbAnim, cbFrame, cbOldFrame, cbBacklerp, ch.from)) {
        ch.blend = cbLerp;
    } else {
        ch.from  = fakk::AnimSample();
        ch.blend = 1;
    }
    return ch;
}

const std::vector<fakk::BoneTransform> *Pose(const rtiki_s &m, const rtikiPose_t &p, long long key)
{
    auto it = g_poses.find(key);
    if (it != g_poses.end() && it->second.model == &m) {
        return &it->second.bones;
    }
    fakk::PoseInput in;
    if (p.uselegs || !p.usetorso) {
        in.legs = Channel(m, p.anim, p.oldanim, p.frame, p.oldframe, p.backlerp, p.crossblendAnim, p.crossblendFrame,
                          p.crossblendOldFrame, p.crossblendBacklerp, p.crossblendLerp);
    }
    if (p.usetorso) {
        in.torso = Channel(m, p.torsoAnim, p.torsoOldAnim, p.torsoFrame, p.torsoOldFrame, p.torsoBacklerp,
                           p.torsoCrossblendAnim, p.torsoCrossblendFrame, p.torsoCrossblendOldFrame,
                           p.torsoCrossblendBacklerp, p.torsoCrossblendLerp);
        if (!in.legs.to.anim) {
            in.legs = in.torso; // a torso animation alone poses the whole body
        }
    }
    if (!in.legs.to.anim) {
        return nullptr;
    }
    std::vector<fakk::BonePose> local;
    std::string                 error;
    if (!fakk::EvaluateLocalPose(m.t.skb, in, local, &error)) {
        return nullptr;
    }
    // Bone controllers turn a bone in its own frame, after the animation.
    for (int c = 0; c < RT_NUM_BONE_CONTROLLERS; c++) {
        const int bone = p.boneTag[c];
        if (bone < 0 || size_t(bone) >= local.size()) {
            continue;
        }
        float q[4];
        QuatMultiply(local[size_t(bone)].quat, p.boneQuat[c], q);
        const float len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        if (len > 0) {
            for (int k = 0; k < 4; k++) {
                local[size_t(bone)].quat[k] = q[k] / len;
            }
        }
    }
    // poses are only reused within a scene; drop old ones rather than keep
    // one for every animated entity of every frame drawn
    if (g_poses.size() >= 4096) {
        g_poses.clear();
    }
    PoseEntry &e = g_poses[key];
    e.model      = &m;
    fakk::ComposePose(m.t.skb, local, e.bones);
    return &e.bones;
}

// Vertices kept at a level of detail, and where the others collapse to.
int Collapse(const std::vector<int32_t> &collapseMap, int numVerts, int minLod, float lodFraction,
             std::vector<int> &collapse)
{
    int keep = numVerts;
    if (lodFraction < 1.0f && collapseMap.size() == size_t(numVerts)) {
        keep = int(std::ceil(float(numVerts) * (lodFraction > 0 ? lodFraction : 0)));
        keep = Clamp(keep, minLod > 3 ? minLod : 3, numVerts);
    }
    collapse.resize(size_t(numVerts));
    for (int i = 0; i < numVerts; i++) {
        if (i < keep) {
            collapse[size_t(i)] = i;
        } else {
            const int to         = collapseMap[size_t(i)];
            collapse[size_t(i)] = (to >= 0 && to < i) ? collapse[size_t(to)] : i;
            if (collapse[size_t(i)] >= keep) {
                keep = collapse[size_t(i)] + 1; // a bad map: keep the vertex rather than draw past the end
            }
        }
    }
    return keep;
}

int WriteIndexes(const std::vector<int32_t> &tris, const std::vector<int> &collapse, int *indexes)
{
    int n = 0;
    for (size_t i = 0; i + 2 < tris.size(); i += 3) {
        const int a = collapse[size_t(tris[i])], b = collapse[size_t(tris[i + 1])], c = collapse[size_t(tris[i + 2])];
        if (a == b || b == c || c == a) {
            continue;
        }
        indexes[n++] = a;
        indexes[n++] = b;
        indexes[n++] = c;
    }
    return n;
}

} // namespace

extern "C" {

rtiki_t *RT_Load(const char *name, rtikiReadFile_t readFile, rtikiLog_t log)
{
    auto reader = [readFile](const std::string &path, std::string &text) {
        void     *buf = nullptr;
        const int len = readFile(path.c_str(), &buf);
        if (len < 0 || !buf) {
            return false;
        }
        text.assign(static_cast<const char *>(buf), size_t(len));
        std::free(buf);
        return true;
    };
    auto logger = [log](const std::string &message) {
        if (log) {
            log(message.c_str());
        }
    };
    auto *m = new rtiki_s();
    fakk::LoadTikiModel(name, reader, m->t, logger);
    if (!m->t.tiki || m->t.anims.empty()) {
        delete m;
        return nullptr;
    }
    // Shaders per surface and skin, from the .tik "surface" lines: a line
    // names one surface or "all"; a later line with shaders replaces them.
    m->shaders.assign(m->t.surfaces.size(), {});
    for (const fakk::TikiSurface &s : m->t.def.surfaces) {
        if (s.shaders.empty()) {
            continue;
        }
        for (size_t i = 0; i < m->t.surfaces.size(); i++) {
            if (SameName(s.name, "all") || SameName(s.name, m->t.surfaces[i])) {
                m->shaders[i] = s.shaders;
            }
        }
    }
    return m;
}

void RT_Free(rtiki_t *m)
{
    for (auto it = g_poses.begin(); it != g_poses.end();) {
        it = it->second.model == m ? g_poses.erase(it) : std::next(it);
    }
    delete m;
}

int RT_IsSkeletal(const rtiki_t *m) { return m->t.skeletal ? 1 : 0; }
int RT_NumSurfaces(const rtiki_t *m) { return int(m->t.surfaces.size()); }
int RT_NumAnims(const rtiki_t *m) { return int(m->t.anims.size()); }
int RT_NumTags(const rtiki_t *m) { return int(m->t.tags.size()); }
float RT_Scale(const rtiki_t *m) { return m->t.def.scale; }
float RT_Radius(const rtiki_t *m) { return m->t.def.radius; }

const char *RT_SurfaceName(const rtiki_t *m, int s)
{
    return (s >= 0 && size_t(s) < m->t.surfaces.size()) ? m->t.surfaces[size_t(s)].c_str() : "";
}

int RT_SurfaceFlags(const rtiki_t *m, int s)
{
    return (s >= 0 && size_t(s) < m->t.surfaceFlags.size()) ? m->t.surfaceFlags[size_t(s)] : 0;
}

int RT_SurfaceNumShaders(const rtiki_t *m, int s)
{
    return (s >= 0 && size_t(s) < m->shaders.size()) ? int(m->shaders[size_t(s)].size()) : 0;
}

const char *RT_SurfaceShader(const rtiki_t *m, int s, int skin)
{
    if (s < 0 || size_t(s) >= m->shaders.size() || skin < 0 || size_t(skin) >= m->shaders[size_t(s)].size()) {
        return "";
    }
    return m->shaders[size_t(s)][size_t(skin)].c_str();
}

const char *RT_TagName(const rtiki_t *m, int tag)
{
    return (tag >= 0 && size_t(tag) < m->t.tags.size()) ? m->t.tags[size_t(tag)].c_str() : "";
}

int RT_AnimNumForName(const rtiki_t *m, const char *name)
{
    for (size_t i = 0; i < m->t.def.anims.size(); ++i) {
        const std::string &alias = m->t.def.anims[i].alias;
        if (alias.size() == std::strlen(name) &&
            std::equal(alias.begin(), alias.end(), name, [](char a, char b) {
                return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
            })) {
            return int(i);
        }
    }
    return -1;
}

int RT_AnimNumFrames(const rtiki_t *m, int anim)
{
    return (anim >= 0 && size_t(anim) < m->t.anims.size()) ? m->t.anims[size_t(anim)].numFrames() : 0;
}

void RT_Bounds(const rtiki_t *m, float mins[3], float maxs[3])
{
    std::memcpy(mins, m->t.mins, sizeof(m->t.mins));
    std::memcpy(maxs, m->t.maxs, sizeof(m->t.maxs));
}

void RT_Origin(const rtiki_t *m, float origin[3])
{
    std::memcpy(origin, m->t.def.origin, sizeof(m->t.def.origin));
}

void RT_LodParms(const rtiki_t *m, float *lodScale, float *lodBias)
{
    *lodScale = m->t.def.lodScale;
    *lodBias  = m->t.def.lodBias;
}

int RT_SurfaceMaxVerts(const rtiki_t *m, int s)
{
    if (s < 0) {
        return 0;
    }
    if (m->t.skeletal) {
        return size_t(s) < m->t.skb.surfaces.size() ? int(m->t.skb.surfaces[size_t(s)].vertices.size()) : 0;
    }
    int most = 0;
    for (const fakk::TikiAnimData &a : m->t.anims) {
        if (a.tan && size_t(s) < a.tan->surfaces.size() && a.tan->surfaces[size_t(s)].numVerts > most) {
            most = a.tan->surfaces[size_t(s)].numVerts;
        }
    }
    return most;
}

int RT_SurfaceMaxIndexes(const rtiki_t *m, int s)
{
    if (s < 0) {
        return 0;
    }
    if (m->t.skeletal) {
        return size_t(s) < m->t.skb.surfaces.size() ? int(m->t.skb.surfaces[size_t(s)].indexes.size()) : 0;
    }
    int most = 0;
    for (const fakk::TikiAnimData &a : m->t.anims) {
        if (a.tan && size_t(s) < a.tan->surfaces.size() && int(a.tan->surfaces[size_t(s)].indexes.size()) > most) {
            most = int(a.tan->surfaces[size_t(s)].indexes.size());
        }
    }
    return most;
}

int RT_Surface(rtiki_t *m, const rtikiPose_t *p, long long poseKey, int s, float lodFraction, float *xyz,
               float *normal, float *st, int *indexes, int *numIndexes)
{
    *numIndexes = 0;
    if (s < 0 || size_t(s) >= m->t.surfaces.size()) {
        return 0;
    }
    const float scale = m->t.def.scale > 0 ? m->t.def.scale : 1.0f;
    const float *org  = m->t.def.origin;
    std::vector<int> collapse;

    if (m->t.skeletal) {
        if (size_t(s) >= m->t.skb.surfaces.size()) {
            return 0;
        }
        const fakk::SkelSurface                &surf  = m->t.skb.surfaces[size_t(s)];
        const std::vector<fakk::BoneTransform> *bones = Pose(*m, *p, poseKey);
        if (!bones) {
            return 0;
        }
        const int numVerts = int(surf.vertices.size());
        const int keep     = Collapse(surf.collapseMap, numVerts, surf.minLod, lodFraction, collapse);
        for (int v = 0; v < keep; v++) {
            const fakk::SkelVertex &vert = surf.vertices[size_t(v)];
            float                   pos[3] = {0, 0, 0}, nrm[3] = {0, 0, 1};
            for (const fakk::SkelWeight &w : vert.weights) {
                if (w.bone < 0 || size_t(w.bone) >= bones->size()) {
                    continue;
                }
                const fakk::BoneTransform &b = (*bones)[size_t(w.bone)];
                for (int c = 0; c < 3; c++) {
                    pos[c] += w.weight * (b.origin[c] + w.offset[0] * b.axis[0][c] + w.offset[1] * b.axis[1][c] +
                                          w.offset[2] * b.axis[2][c]);
                }
            }
            // The normal turns with the vertex's first bone (openmohaa's SkelVertGetNormal).
            if (!vert.weights.empty() && vert.weights[0].bone >= 0 && size_t(vert.weights[0].bone) < bones->size()) {
                const fakk::BoneTransform &b = (*bones)[size_t(vert.weights[0].bone)];
                for (int c = 0; c < 3; c++) {
                    nrm[c] = vert.normal[0] * b.axis[0][c] + vert.normal[1] * b.axis[1][c] +
                             vert.normal[2] * b.axis[2][c];
                }
            }
            for (int c = 0; c < 3; c++) {
                xyz[v * 4 + c]    = pos[c] * scale + org[c];
                normal[v * 4 + c] = nrm[c];
            }
            xyz[v * 4 + 3] = normal[v * 4 + 3] = 0;
            st[v * 2]                          = vert.texCoords[0];
            st[v * 2 + 1]                      = vert.texCoords[1];
        }
        *numIndexes = WriteIndexes(surf.indexes, collapse, indexes);
        return keep;
    }

    // Vertex-animated (.tan): each animation file holds the whole mesh.
    auto tanOf = [m](int anim) -> const fakk::TanModel * {
        return (anim >= 0 && size_t(anim) < m->t.anims.size()) ? m->t.anims[size_t(anim)].tan.get() : nullptr;
    };
    const fakk::TanModel *tan = tanOf(p->anim);
    if (!tan || size_t(s) >= tan->surfaces.size()) {
        return 0;
    }
    const fakk::TanSurface &surf = tan->surfaces[size_t(s)];
    const int               n    = int(tan->frames.size());
    const int               f    = Clamp(p->frame, 0, n - 1);
    const int               o    = p->oldanim == p->anim ? Clamp(p->oldframe, 0, n - 1) : f;
    std::vector<float>      pos;
    // backlerp 0 is frame, 1 is oldframe
    fakk::TanLerpPositions(*tan, surf, size_t(o), size_t(f), 1.0f - p->backlerp, pos);

    // a cross-blend from another animation of the same mesh
    const fakk::TanModel *cb = tanOf(p->crossblendAnim);
    if (p->crossblendLerp >= 0 && p->crossblendLerp < 1 && cb && size_t(s) < cb->surfaces.size() &&
        cb->surfaces[size_t(s)].numVerts == surf.numVerts) {
        const int          cn = int(cb->frames.size());
        std::vector<float> from;
        fakk::TanLerpPositions(*cb, cb->surfaces[size_t(s)], size_t(Clamp(p->crossblendOldFrame, 0, cn - 1)),
                               size_t(Clamp(p->crossblendFrame, 0, cn - 1)), 1.0f - p->crossblendBacklerp, from);
        for (size_t i = 0; i < pos.size(); i++) {
            pos[i] = from[i] + (pos[i] - from[i]) * p->crossblendLerp;
        }
    }

    const int keep    = Collapse(surf.collapseMap, surf.numVerts, surf.minLod, lodFraction, collapse);
    const int normalF = p->backlerp < 0.5f ? f : o;
    for (int v = 0; v < keep; v++) {
        float nrm[3];
        fakk::TanDecodeNormal(surf.normals[size_t(normalF) * size_t(surf.numVerts) + size_t(v)], nrm);
        for (int c = 0; c < 3; c++) {
            xyz[v * 4 + c]    = pos[size_t(v) * 3 + size_t(c)] * scale + org[c];
            normal[v * 4 + c] = nrm[c];
        }
        xyz[v * 4 + 3] = normal[v * 4 + 3] = 0;
        st[v * 2]                          = surf.st[size_t(v) * 2];
        st[v * 2 + 1]                      = surf.st[size_t(v) * 2 + 1];
    }
    *numIndexes = WriteIndexes(surf.indexes, collapse, indexes);
    return keep;
}

void RT_ClearPoseCache(void)
{
    g_poses.clear();
}

} // extern "C"
