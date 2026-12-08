// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - LoadTikiModel (tikimodel.h). Moved here from
// engine/fakkcompat/fc_tiki.cpp (phase 4) so the renderer loads models the
// same way the server does.
#include "fakk/tikimodel.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace fakk {

namespace {

bool EndsWith(const std::string &s, const char *suffix)
{
    const size_t n = std::strlen(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

std::string Lower(std::string s)
{
    for (char &c : s) {
        if (c >= 'A' && c <= 'Z') {
            c = char(c - 'A' + 'a');
        } else if (c == '\\') {
            c = '/';
        }
    }
    return s;
}

// The engine's Q_stricmp: letters compared in upper case, so '_' sorts after
// them. The order matters: it is the animations' numbering, which saves and
// the .cik caches carry.
int CompareNoCase(const std::string &a, const std::string &b)
{
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        int ca = static_cast<unsigned char>(a[i]);
        int cb = static_cast<unsigned char>(b[i]);
        if (ca != cb) {
            ca = (ca >= 'a' && ca <= 'z') ? ca - ('a' - 'A') : ca;
            cb = (cb >= 'a' && cb <= 'z') ? cb - ('a' - 'A') : cb;
            if (ca != cb) {
                return ca < cb ? -1 : 1;
            }
        }
    }
    return a.size() == b.size() ? 0 : (a.size() < b.size() ? -1 : 1);
}

void AddBounds(LoadedTiki &m, const float b[2][3], bool &first)
{
    for (int i = 0; i < 3; i++) {
        if (first || b[0][i] < m.mins[i]) {
            m.mins[i] = b[0][i];
        }
        if (first || b[1][i] > m.maxs[i]) {
            m.maxs[i] = b[1][i];
        }
    }
    first = false;
}

std::vector<TikiCommand> ResolveCommands(const std::vector<TikiCommand> &list, int numFrames,
                                         const std::string &model, const std::string &alias, const TikiLog &log)
{
    std::vector<TikiCommand> out;
    for (TikiCommand cmd : list) {
        if (cmd.frame == kTikiFrameLast || cmd.frame == kTikiFrameEnd) {
            cmd.frame = numFrames > 0 ? numFrames - 1 : 0;
        } else if (cmd.frame >= numFrames && numFrames > 0) {
            log("TIKI: frame " + std::to_string(cmd.frame) + " of " + alias + " in " + model + " is past its " +
                std::to_string(numFrames) + " frames");
            cmd.frame = 0;
        }
        out.push_back(cmd);
    }
    return out;
}

} // namespace

int TikiAnimData::numFrames() const
{
    if (ska) {
        return int(ska->frames.size());
    }
    if (tan) {
        return int(tan->frames.size());
    }
    return 0;
}

void LoadTikiModel(const std::string &asked, const TikiFileReader &reader, LoadedTiki &m, const TikiLog &log)
{
    m        = LoadedTiki();
    m.name   = asked;
    const std::string name = Lower(asked);
    if (!EndsWith(name, ".tik")) {
        return; // a brush model ("*3"), sprite or other non-TIKI model
    }

    std::string error;
    if (!ParseTiki(name, reader, m.def, &error)) {
        log("TIKI: " + name + ": " + error);
        return;
    }
    m.tiki = true;

    std::string bytes;
    if (!m.def.skelModel.empty()) {
        if (reader(m.def.skelModel, bytes) &&
            LoadSkb(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size(), m.skb, &error)) {
            m.skeletal = true;
            for (const SkelSurface &s : m.skb.surfaces) {
                m.surfaces.push_back(s.name);
            }
            for (const SkelBone &b : m.skb.bones) {
                m.tags.push_back(b.name);
            }
        } else {
            log("TIKI: " + name + ": skeleton " + m.def.skelModel + ": " + error);
        }
    }

    // Retail numbers animations in alias order, not file order: the .cik
    // caches Ritual's tools compiled list them sorted, and saves and
    // entityState_t carry those numbers (a holstered weapon_flashbang saved
    // in anim 1, "idle", would otherwise replay "fire" and its shoot command).
    std::stable_sort(m.def.anims.begin(), m.def.anims.end(), [](const TikiAnim &a, const TikiAnim &b) {
        return CompareNoCase(a.alias, b.alias) < 0;
    });

    bool firstBounds = true;
    m.anims.resize(m.def.anims.size());
    for (size_t i = 0; i < m.def.anims.size(); i++) {
        const TikiAnim &def       = m.def.anims[i];
        TikiAnimData   &anim      = m.anims[i];
        int             numFrames = 0;
        if (reader(def.file, bytes)) {
            const auto *data = reinterpret_cast<const uint8_t *>(bytes.data());
            if (m.skeletal) {
                auto ska = std::make_unique<SkaAnim>();
                if (LoadSka(data, bytes.size(), *ska, &error) && !ska->frames.empty()) {
                    for (const SkaFrame &f : ska->frames) {
                        AddBounds(m, f.bounds, firstBounds);
                    }
                    numFrames = int(ska->frames.size());
                    anim.ska  = std::move(ska);
                }
            } else {
                auto tan = std::make_unique<TanModel>();
                if (LoadTan(data, bytes.size(), *tan, &error) && !tan->frames.empty()) {
                    for (const TanFrame &f : tan->frames) {
                        AddBounds(m, f.bounds, firstBounds);
                    }
                    if (m.surfaces.empty() && m.tags.empty()) {
                        for (const TanSurface &s : tan->surfaces) {
                            m.surfaces.push_back(s.name);
                        }
                        for (const TanTag &t : tan->tags) {
                            m.tags.push_back(t.name);
                        }
                    }
                    numFrames = int(tan->frames.size());
                    anim.tan  = std::move(tan);
                }
            }
        }
        if (!numFrames) {
            log("TIKI: " + name + ": animation " + def.alias + " (" + def.file + ") did not load");
        }
        anim.commands       = ResolveCommands(def.server, numFrames ? numFrames : 1, name, def.alias, log);
        anim.clientCommands = ResolveCommands(def.client, numFrames ? numFrames : 1, name, def.alias, log);
    }

    // Retail leaves out an animation whose file does not load, so the ones
    // after it move down a number: gruff.tik's cache has no sit_gesture1,
    // whose .ska is missing from the retail data.
    for (size_t i = m.anims.size(); i-- > 0;) {
        if (!m.anims[i].ska && !m.anims[i].tan) {
            m.anims.erase(m.anims.begin() + std::ptrdiff_t(i));
            m.def.anims.erase(m.def.anims.begin() + std::ptrdiff_t(i));
        }
    }

    // openmohaa's sanity limit on absurd bounds
    const float size = std::sqrt((m.maxs[0] - m.mins[0]) * (m.maxs[0] - m.mins[0]) +
                                 (m.maxs[1] - m.mins[1]) * (m.maxs[1] - m.mins[1]) +
                                 (m.maxs[2] - m.mins[2]) * (m.maxs[2] - m.mins[2]));
    if (firstBounds || size > 100000.0f) {
        for (int i = 0; i < 3; i++) {
            m.mins[i] = -4;
            m.maxs[i] = 4;
        }
    } else {
        // The .tik "origin" moves the model, so its box: the .cik caches
        // hold the frames' union plus the origin, unscaled (obj_bowl.tik's
        // "origin 0 0 .5" lifts its box half a unit).
        for (int i = 0; i < 3; i++) {
            m.mins[i] += m.def.origin[i];
            m.maxs[i] += m.def.origin[i];
        }
    }

    // Surface flags and skin counts from the .tik "surface" lines: a line
    // names one surface, "all" or a prefix ending in '*' (TikiSurfaceMatches);
    // later lines change earlier ones.
    m.surfaceFlags.assign(m.surfaces.size(), 0);
    m.surfaceSkins.assign(m.surfaces.size(), 0);
    for (const TikiSurface &s : m.def.surfaces) {
        for (size_t i = 0; i < m.surfaces.size(); i++) {
            if (!TikiSurfaceMatches(s.name, m.surfaces[i])) {
                continue;
            }
            m.surfaceFlags[i] = (m.surfaceFlags[i] | s.setFlags) & ~s.clearFlags;
            if (!s.shaders.empty()) {
                m.surfaceSkins[i] = int32_t(s.shaders.size());
            }
        }
    }
}

} // namespace fakk
