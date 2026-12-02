// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - time-boxed mutation fuzzer for the engine/formats loaders
// (standard audit item S5). Apple's clang ships no libFuzzer runtime, so this
// is a small stand-alone driver built with AddressSanitizer and
// UndefinedBehaviorSanitizer by scripts/fuzz.sh. Any sanitizer report aborts
// the run with a non-zero exit, and the crashing input is kept.
//
// Every seed is built here from the format's layout: no retail data (audit
// A2.5). Before fuzzing, each target checks that its seeds load, so a seed
// that drifts from its loader fails loudly instead of fuzzing only the
// header checks.
//
//   fuzz_formats <target> <seconds> <work-dir> [seed]
//   fuzz_formats list

#include "fakk/audio.h"
#include "fakk/bsp.h"
#include "fakk/ftx.h"
#include "fakk/image.h"
#include "fakk/pak.h"
#include "fakk/save.h"
#include "fakk/script.h"
#include "fakk/shader.h"
#include "fakk/skeletal.h"
#include "fakk/tan.h"
#include "fakk/tiki.h"
#include "fakk/ui.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>
#include <zlib.h>

namespace {

using Bytes = std::vector<uint8_t>;

void PutU16(Bytes &out, uint32_t v)
{
    out.push_back(static_cast<uint8_t>(v & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

void PutU32(Bytes &out, uint32_t v)
{
    PutU16(out, v & 0xFFFF);
    PutU16(out, v >> 16);
}

Bytes Deflate(const Bytes &in)
{
    z_stream zs = {};
    deflateInit2(&zs, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    Bytes out(deflateBound(&zs, static_cast<uLong>(in.size())));
    zs.next_in   = const_cast<Bytef *>(in.data());
    zs.avail_in  = static_cast<uInt>(in.size());
    zs.next_out  = out.data();
    zs.avail_out = static_cast<uInt>(out.size());
    deflate(&zs, Z_FINISH);
    out.resize(zs.total_out);
    deflateEnd(&zs);
    return out;
}

// A small archive: one stored file, one deflated file, one directory.
Bytes SeedPk3()
{
    struct Item {
        std::string name;
        Bytes       data;
        bool        deflate;
    };
    const std::string text(300, 'a');
    const Item        items[] = {
        {"scripts/a.shader", Bytes(text.begin(), text.end()), false},
        {"maps/b.scr", Bytes(text.begin(), text.end()), true},
        {"textures/", Bytes(), false},
    };
    Bytes                 zip;
    std::vector<uint32_t> offsets, crcs, packed;
    for (const Item &item : items) {
        const Bytes payload = item.deflate ? Deflate(item.data) : item.data;
        offsets.push_back(static_cast<uint32_t>(zip.size()));
        crcs.push_back(static_cast<uint32_t>(crc32(0, item.data.data(), static_cast<uInt>(item.data.size()))));
        packed.push_back(static_cast<uint32_t>(payload.size()));
        PutU32(zip, 0x04034b50);
        PutU16(zip, 20);
        PutU16(zip, 0);
        PutU16(zip, item.deflate ? 8 : 0);
        PutU32(zip, 0);
        PutU32(zip, crcs.back());
        PutU32(zip, packed.back());
        PutU32(zip, static_cast<uint32_t>(item.data.size()));
        PutU16(zip, static_cast<uint32_t>(item.name.size()));
        PutU16(zip, 0);
        zip.insert(zip.end(), item.name.begin(), item.name.end());
        zip.insert(zip.end(), payload.begin(), payload.end());
    }
    const uint32_t central = static_cast<uint32_t>(zip.size());
    for (size_t i = 0; i < 3; ++i) {
        PutU32(zip, 0x02014b50);
        PutU16(zip, 20);
        PutU16(zip, 20);
        PutU16(zip, 0);
        PutU16(zip, items[i].deflate ? 8 : 0);
        PutU32(zip, 0);
        PutU32(zip, crcs[i]);
        PutU32(zip, packed[i]);
        PutU32(zip, static_cast<uint32_t>(items[i].data.size()));
        PutU16(zip, static_cast<uint32_t>(items[i].name.size()));
        PutU16(zip, 0);
        PutU16(zip, 0);
        PutU16(zip, 0);
        PutU16(zip, 0);
        PutU32(zip, 0);
        PutU32(zip, offsets[i]);
        zip.insert(zip.end(), items[i].name.begin(), items[i].name.end());
    }
    const uint32_t size = static_cast<uint32_t>(zip.size()) - central;
    PutU32(zip, 0x06054b50);
    PutU16(zip, 0);
    PutU16(zip, 0);
    PutU16(zip, 3);
    PutU16(zip, 3);
    PutU32(zip, size);
    PutU32(zip, central);
    PutU16(zip, 0);
    return zip;
}

void PutU32At(Bytes &out, size_t at, uint32_t v)
{
    for (size_t i = 0; i < 4; ++i) {
        out[at + i] = static_cast<uint8_t>(v >> (8 * i));
    }
}

void PutF32(Bytes &out, float f)
{
    uint32_t v;
    std::memcpy(&v, &f, 4);
    PutU32(out, v);
}

void PutName(Bytes &out, const std::string &s, size_t width)
{
    const size_t at = out.size();
    out.resize(at + width, 0);
    std::memcpy(&out[at], s.data(), std::min(s.size(), width - 1));
}

// One zeroed record in every lump but lightmaps, fogs and the visibility,
// light grid and entity-light visibility blobs; the surface is planar with
// no fog or lightmap and the leaf is outside every cluster. LoadBsp accepts it.
Bytes SeedBsp()
{
    Bytes out;
    PutU32(out, fakk::kBspIdent);
    PutU32(out, static_cast<uint32_t>(fakk::kBspVersion));
    PutU32(out, 0);
    uint32_t offset = static_cast<uint32_t>(fakk::kBspHeaderSize);
    uint32_t at[fakk::kBspLumpCount];
    for (int i = 0; i < fakk::kBspLumpCount; ++i) {
        uint32_t length = static_cast<uint32_t>(fakk::BspLumpRecordSize(i));
        if (i == fakk::kLumpLightmaps || i == fakk::kLumpFogs || i == fakk::kLumpVisibility
            || i == fakk::kLumpLightGrid || i == fakk::kLumpEntLightsVis) {
            length = 0;
        } else if (i == fakk::kLumpEntities) {
            length = 4;
        }
        at[i] = offset;
        PutU32(out, offset);
        PutU32(out, length);
        offset += length;
    }
    out.resize(offset, 0);
    PutU32At(out, at[fakk::kLumpSurfaces] + 4, 0xFFFFFFFFu);  // fogNum
    PutU32At(out, at[fakk::kLumpSurfaces] + 8, 1);            // MST_PLANAR
    PutU32At(out, at[fakk::kLumpSurfaces] + 28, 0xFFFFFFFFu); // lightmapNum
    PutU32At(out, at[fakk::kLumpLeafs], 0xFFFFFFFFu);         // cluster
    return out;
}

Bytes SeedFtx()
{
    Bytes out;
    PutU32(out, 8);
    PutU32(out, 4);
    PutU32(out, 1);
    out.resize(fakk::kFtxHeaderSize + 8 * 4 * 4, 0x7F);
    return out;
}

void PutString(Bytes &out, const std::string &s)
{
    PutU32(out, static_cast<uint32_t>(s.size()));
    out.insert(out.end(), s.begin(), s.end());
}

void PutObject(Bytes &out, const std::string &cls, uint32_t index, uint32_t size, int32_t entnum)
{
    PutU32(out, entnum >= 0 ? fakk::kArchiveTypeEntity : fakk::kArchiveTypeObject);
    PutU32(out, size);
    PutString(out, cls);
    if (entnum >= 0) {
        PutU32(out, static_cast<uint32_t>(entnum));
        PutU32(out, 0);
    }
    PutU32(out, index);
    out.insert(out.end(), size, 0x33);
}

void PutArchiveHeader(Bytes &out)
{
    PutU32(out, fakk::kArchiveIdent);
    PutU32(out, fakk::kArchiveVersion);
    PutString(out, "FAKK Archive Version 4");
    PutU32(out, 32);
}

Bytes SeedSav()
{
    Bytes out;
    PutArchiveHeader(out);
    PutU32(out, 4);
    PutU32(out, static_cast<uint32_t>(fakk::kSavegameVersion));
    PutU32(out, 1);
    out.insert(out.end(), 9, 0x01);
    uint32_t index = 1;
    for (const char *cls : fakk::kLevelGlobalClasses) {
        PutObject(out, cls, index++, 6, -1);
    }
    PutU32(out, 8);
    PutU32(out, 2);
    PutObject(out, "World", index++, 10, 1022);
    PutObject(out, "Player", index++, 10, 0);
    PutObject(out, "Entity", index++, 10, 3);
    out.insert(out.end(), 4, 0x02);
    return out;
}

Bytes SeedSpv()
{
    Bytes out;
    PutArchiveHeader(out);
    PutU32(out, static_cast<uint32_t>(fakk::kPersistentVersion));
    PutObject(out, "ScriptVariableList", 1, 12, -1);
    out.insert(out.end(), 6, 0x04);
    return out;
}

Bytes SeedSsv()
{
    Bytes out(240, 0);
    const char *map = "training", *slot = "training0000";
    std::memcpy(&out[72], map, std::strlen(map));
    std::memcpy(&out[136], slot, std::strlen(slot));
    out[200] = 3;
    return out;
}

Bytes SeedTga()
{
    // 3x2, 24-bit run-length (type 10), top-left origin: a run packet then a raw packet.
    Bytes out = {0, 0, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 2, 0, 24, 0x20};
    const uint8_t packets[] = {0x82, 1, 2, 3, 0x02, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    out.insert(out.end(), packets, packets + sizeof packets);
    return out;
}

// One frame, one tag, one surface of three vertices and one triangle.
Bytes SeedTan()
{
    const uint32_t header = 176, frames = 68, tag = 64 + 48, surfHeader = 104;
    const uint32_t tris = 12, collapse = 3 * 4, st = 3 * 8, xyz = 3 * 8;
    const uint32_t surfEnd = surfHeader + tris + collapse + st + xyz;
    const uint32_t ofsFrames = header, ofsTag = ofsFrames + frames, ofsSurf = ofsTag + tag;
    Bytes out;
    PutU32(out, fakk::kTanIdent);
    PutU32(out, static_cast<uint32_t>(fakk::kTanVersion));
    PutName(out, "seed", 64);
    PutU32(out, 1); // frames
    PutU32(out, 1); // tags
    PutU32(out, 1); // surfaces
    PutF32(out, 0.1f);
    for (int i = 0; i < 3; ++i) {
        PutF32(out, 0);
    }
    PutU32(out, ofsFrames);
    PutU32(out, ofsSurf);
    PutU32(out, ofsTag);
    for (int i = 1; i < 16; ++i) {
        PutU32(out, 0);
    }
    PutU32(out, ofsSurf + surfEnd);
    for (int i = 0; i < 17; ++i) {
        PutF32(out, i < 6 ? (i < 3 ? -1.0f : 1.0f) : 1.0f / 64);
    }
    PutName(out, "tag_seed", 64);
    for (int i = 0; i < 12; ++i) {
        PutF32(out, (i == 3 || i == 7 || i == 11) ? 1.0f : 0.0f);
    }
    PutU32(out, fakk::kTanIdent);
    PutName(out, "body", 64);
    PutU32(out, 1);                                  // frames
    PutU32(out, 3);                                  // vertices
    PutU32(out, 0);                                  // minimum LOD
    PutU32(out, 1);                                  // triangles
    PutU32(out, surfHeader);                         // triangles
    PutU32(out, surfHeader + tris);                  // collapse map
    PutU32(out, surfHeader + tris + collapse);       // texture coordinates
    PutU32(out, surfHeader + tris + collapse + st);  // positions
    PutU32(out, surfEnd);
    for (uint32_t i : {0u, 1u, 2u, 0u, 0u, 1u}) {    // triangle, then collapse map 0 0 1
        PutU32(out, i);
    }
    for (int i = 0; i < 6; ++i) {
        PutF32(out, 0.5f);
    }
    for (int v = 0; v < 3; ++v) {
        PutU16(out, static_cast<uint32_t>(v * 100));
        PutU16(out, 200);
        PutU16(out, 300);
        PutU16(out, 0x4020);
    }
    return out;
}

// Two bones (a root and its child); one surface of three vertices, one weight each.
Bytes SeedSkb()
{
    const uint32_t header = 92, bones = 2 * 72, surfHeader = 96, tris = 12, collapse = 12;
    const uint32_t verts = 3 * (24 + 20), surfEnd = surfHeader + tris + collapse + verts;
    Bytes out;
    PutU32(out, fakk::kSkbIdent);
    PutU32(out, static_cast<uint32_t>(fakk::kSkbVersion));
    PutName(out, "seed", 64);
    PutU32(out, 1);                 // surfaces
    PutU32(out, 2);                 // bones
    PutU32(out, header);            // bones
    PutU32(out, header + bones);    // surfaces
    PutU32(out, header + bones + surfEnd);
    PutU32(out, 0xFFFFFFFFu);
    PutU32(out, 0);
    PutName(out, "Bip01", 64);
    PutU32(out, 0);
    PutU32(out, static_cast<uint32_t>(fakk::kSkelBoneFlagLeg));
    PutName(out, "Bip01 Pelvis", 64);
    PutU32(out, fakk::kSkbIdent);
    PutName(out, "body", 64);
    PutU32(out, 1);                         // triangles
    PutU32(out, 3);                         // vertices
    PutU32(out, 0);                         // minimum LOD
    PutU32(out, surfHeader);                // triangles
    PutU32(out, surfHeader + tris + collapse); // vertices
    PutU32(out, surfHeader + tris);         // collapse map
    PutU32(out, surfEnd);
    for (uint32_t i : {0u, 1u, 2u, 0u, 0u, 1u}) {
        PutU32(out, i);
    }
    for (uint32_t v = 0; v < 3; ++v) {
        for (float f : {0.0f, 0.0f, 1.0f, 0.25f, 0.75f}) {
            PutF32(out, f);
        }
        PutU32(out, 1);  // weights
        PutU32(out, v % 2);
        PutF32(out, 1.0f);
        for (int i = 0; i < 3; ++i) {
            PutF32(out, static_cast<float>(v + i));
        }
    }
    return out;
}

// Two frames of two bones, packed (version 3).
Bytes SeedSka()
{
    Bytes out;
    PutU32(out, fakk::kSkaIdent);
    PutU32(out, static_cast<uint32_t>(fakk::kSkaVersion));
    PutName(out, "seed", 64);
    PutU32(out, static_cast<uint32_t>(fakk::kSkaTypeNormal));
    PutU32(out, 2);      // frames
    PutU32(out, 2);      // bones
    PutF32(out, 0.1f);   // total time
    PutF32(out, 0.05f);  // frame time
    for (int i = 0; i < 3; ++i) {
        PutF32(out, 1.0f);
    }
    PutU32(out, 108);    // frames
    for (int f = 0; f < 2; ++f) {
        for (float v : {-8.0f, -8.0f, 0.0f, 8.0f, 8.0f, 64.0f, 40.0f, 0.5f, 0.0f, 0.0f}) {
            PutF32(out, v);
        }
        for (int b = 0; b < 2; ++b) {
            for (uint32_t q : {0u, 0u, 0u, 32767u}) {
                PutU16(out, q);
            }
            for (uint32_t o : {63u, 0u, static_cast<uint32_t>(63 * (b + f))}) {
                PutU16(out, o);
            }
            PutU16(out, 0);
        }
    }
    return out;
}

// A compiled TIKI: one surface, one animation with a server command, one client init command.
Bytes SeedCik()
{
    const uint32_t base = 4, headerEnd = 364 + 4; // header plus one animation offset
    const uint32_t surfaces = headerEnd - base, anim = surfaces + 348, commands = anim + 208;
    const uint32_t init = commands + 136, strings = init + 136;
    Bytes out;
    PutU32(out, 1);
    PutName(out, "models/seed.tik", 128);
    PutU32(out, 1);       // surfaces
    PutU32(out, 0);       // tags
    PutU32(out, 1);       // animations
    PutU32(out, 0);       // alias list
    PutU32(out, 1);       // client init commands
    PutU32(out, init);
    PutU32(out, 0);       // server init commands
    PutU32(out, 0);
    PutU32(out, surfaces);
    for (int i = 0; i < 3 + 12 + 1; ++i) {
        PutF32(out, i < 2 ? 1.0f : 0.0f);
    }
    PutU32(out, 0);       // skelIndex
    PutName(out, "models/seed.skb", 128);
    PutU32(out, anim);
    PutName(out, "body", 64);
    PutName(out, "body.tga", 64);
    for (int i = 0; i < 3; ++i) {
        PutName(out, "", 64);
    }
    for (int i = 0; i < 4; ++i) {
        PutU32(out, 0);
    }
    PutU32(out, 1);       // skins
    PutU32(out, 0);       // flags
    PutF32(out, 1.0f);    // damage
    PutName(out, "idle", 48);
    PutName(out, "models/idle.ska", 128);
    PutF32(out, 1.0f);
    PutU32(out, 200);     // blend time
    PutU32(out, 0);
    PutU32(out, 0);       // flags
    PutU32(out, 0);       // client commands
    PutU32(out, 0);
    PutU32(out, 1);       // server commands
    PutU32(out, commands + base - (anim + base));
    const std::string args[] = {"sound", "sound/a.wav", "cache", "sound/b.wav"};
    uint32_t          at     = strings;
    for (int cmd = 0; cmd < 2; ++cmd) {
        PutU32(out, cmd == 0 ? 5u : static_cast<uint32_t>(fakk::kTikiFrameFirst));
        PutU32(out, 2);
        for (int a = 0; a < 32; ++a) {
            if (a < 2) {
                // Argument offsets count from the command's own record, as LoadCik reads them
                // (and as the retail .cik files store them). They used to count from the
                // animation / the file base, so the cik target stopped at "seed 0 does not
                // load" and fuzzed nothing (found by Open-Alice's Phase 0 audit).
                PutU32(out, cmd == 0 ? at - commands : at - init);
                at += static_cast<uint32_t>(args[cmd * 2 + a].size() + 1);
            } else {
                PutU32(out, 0);
            }
        }
    }
    for (const std::string &arg : args) {
        out.insert(out.end(), arg.begin(), arg.end());
        out.push_back(0);
    }
    return out;
}

Bytes Riff(const std::vector<std::pair<std::string, Bytes>> &chunks)
{
    Bytes body = {'W', 'A', 'V', 'E'};
    for (const auto &c : chunks) {
        body.insert(body.end(), c.first.begin(), c.first.end());
        PutU32(body, static_cast<uint32_t>(c.second.size()));
        body.insert(body.end(), c.second.begin(), c.second.end());
        if (c.second.size() & 1) {
            body.push_back(0);
        }
    }
    Bytes out = {'R', 'I', 'F', 'F'};
    PutU32(out, static_cast<uint32_t>(body.size()));
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

Bytes WaveFormat(uint32_t format, uint32_t channels, uint32_t rate, uint32_t bits)
{
    Bytes f;
    PutU16(f, format);
    PutU16(f, channels);
    PutU32(f, rate);
    PutU32(f, rate * channels * bits / 8);
    PutU16(f, channels * bits / 8);
    PutU16(f, bits);
    return f;
}

// Twelve silent MPEG-1 layer III frames: 128 kbit/s, 44.1 kHz, mono, zero side information.
Bytes SilentMp3()
{
    Bytes out;
    for (int f = 0; f < 12; ++f) {
        const size_t at = out.size();
        out.resize(at + 417, 0);
        out[at]     = 0xFF;
        out[at + 1] = 0xFB;
        out[at + 2] = 0x90;
        out[at + 3] = 0xC4;
    }
    return out;
}

std::vector<Bytes> SeedSounds()
{
    Bytes cue;
    PutU32(cue, 1);
    for (uint32_t v : {0u, 0u, 0u, 0u, 0u, 2u}) {
        PutU32(cue, v);
    }
    Bytes pcm;
    for (int i = 0; i < 16; ++i) {
        PutU16(pcm, static_cast<uint32_t>(i * 1000));
    }
    Bytes fact;
    PutU32(fact, 13824);
    return {
        Riff({{"fmt ", WaveFormat(1, 1, 22050, 16)}, {"LIST", {1, 2, 3}}, {"data", pcm}, {"cue ", cue}}),
        Riff({{"fmt ", WaveFormat(1, 2, 11025, 8)}, {"data", Bytes(pcm.begin(), pcm.begin() + 10)}}),
        Riff({{"fmt ", WaveFormat(0x55, 1, 44100, 0)}, {"fact", fact}, {"data", SilentMp3()}}),
        SilentMp3(),
    };
}

Bytes Text(const std::string &s) { return Bytes(s.begin(), s.end()); }

const char kTikiText[] =
    "TIKI\n$define dir sound/test\n$include models/base.tik\nsetup\n{\n  scale 0.5\n  path models/test\n"
    "  skelmodel base.skb\n  surface body shader body.tga\n  surface all flags nomipmaps\n"
    "  surface cape +nodraw damage 0.5\n  origin 1 2 3\n  lod_scale 2\n}\ninit\n{\n  server\n  {\n"
    "    classname Test\n  }\n  client\n  {\n    cache $dir$/a.wav\n    aliascache snd_a $dir$/a.wav weight .5\n"
    "  }\n}\nanimations\n{\n  idle idle.ska default_angles crossblend 200\n  run \"run fast.ska\" weight 2\n"
    "  {\n    server\n    {\n      first anim idle\n      5 sound $dir$/step.wav\n      exit stop\n    }\n"
    "    client\n    {\n      every tagspawn tag_a\n      (\n      count 1\n      life 0.5\n      )\n"
    "      last emitteroff\n    }\n  }\n}\n";

const char kShaderText[] =
    "// comment\ntextures/test/a\n{\n  qer_editorimage textures/test/a.tga\n  surfaceparm nolightmap\n"
    "  cull twosided\n  deformVertexes wave 100 sin 0 2 0 1\n  if mtex\n  {\n    map textures/test/a.tga\n"
    "    nextbundle\n    map $lightmap\n  }\n  endif\n  {\n    clampmap textures/test/b.tga\n"
    "    blendFunc filter\n    rgbGen colorwave 1 0.5 0 sin 0 1 0 1\n    tcMod scroll 1 0\n  }\n"
    "  {\n    animMap 10 t/1.tga t/2.tga\n    blendFunc GL_ONE GL_ONE\n    alphaGen fromentity\n  }\n}\n";

const char kUrcText[] =
    "menu \"main\" 640 480 from_top 0.5\nbgfill 0 0 0 1\ninclude \"ui/b.inc\"\npostinclude ui/b.inc\n"
    "resource\nButton\n{\nname \"Go\"\nrect 1 2 3 4\nstuffcommand \"map test\"\nhoversound snd\n}\n"
    "resource\nCheckBox\n{\nchecked_shader a\n}\nend.\n";

std::string FontText()
{
    std::string text = "RitFont\nheight 16\naspect 2\nindirections {\n";
    for (int i = 0; i < 256; ++i) {
        text += (i >= 48 && i < 58) ? std::to_string(i - 48) + " " : "-1 ";
    }
    text += "}\nlocations {\n";
    for (int i = 0; i < 256; ++i) {
        text += "{ " + std::to_string(i % 16 * 16) + " 0 12 14 }\n";
    }
    return text + "}\n";
}

const char kAudioText[] = "path sound/music/test\nnormal normal.mp3\naction act.mp3\n!normal loop\n"
                          "!normal volume .5\n!action interrupt\n!action fadetime 4\n";

void Mutate(Bytes &data, std::mt19937_64 &rng)
{
    static const uint32_t kInteresting[] = {0u, 1u, 0x7Fu, 0x80u, 0xFFu, 0x7FFFu, 0xFFFFu, 0x7FFFFFFFu,
                                            0x80000000u, 0xFFFFFFFFu, 0xFFFFFFFEu, 12u, 4096u, 4097u};
    const int rounds = 1 + static_cast<int>(rng() % 8);
    for (int r = 0; r < rounds; ++r) {
        if (data.empty()) {
            data.push_back(static_cast<uint8_t>(rng()));
            continue;
        }
        const size_t at = rng() % data.size();
        switch (rng() % 7) {
        case 0: data[at] ^= static_cast<uint8_t>(1u << (rng() % 8)); break;
        case 1: data[at] = static_cast<uint8_t>(rng()); break;
        case 2: { // overwrite a little-endian u32 with an interesting value
            const uint32_t v = kInteresting[rng() % (sizeof kInteresting / sizeof kInteresting[0])];
            for (size_t i = 0; i < 4 && at + i < data.size(); ++i) {
                data[at + i] = static_cast<uint8_t>(v >> (8 * i));
            }
            break;
        }
        case 3: data.resize(at); break; // truncate
        case 4: { // duplicate a chunk
            const size_t len = 1 + rng() % 64;
            const size_t end = at + len < data.size() ? at + len : data.size();
            const Bytes  chunk(data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(end));
            data.insert(data.begin() + static_cast<std::ptrdiff_t>(rng() % data.size()), chunk.begin(), chunk.end());
            break;
        }
        case 5: { // erase a chunk
            const size_t len = 1 + rng() % 64;
            const size_t end = at + len < data.size() ? at + len : data.size();
            data.erase(data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(end));
            break;
        }
        default: data.push_back(static_cast<uint8_t>(rng())); break;
        }
    }
}

bool WriteFile(const std::string &path, const Bytes &data)
{
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) {
        return false;
    }
    const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    return std::fclose(f) == 0 && ok;
}

bool RunPk3(const std::string &path)
{
    std::string error;
    auto        pak = fakk::PakFile::Open(path, &error);
    if (!pak) {
        return false;
    }
    for (const fakk::PakEntry &entry : pak->entries()) {
        Bytes out;
        pak->read(entry, out, &error);
        pak->readPrefix(entry, 16, out, &error);
        (void)entry.extension();
        (void)pak->find(entry.name);
    }
    return true;
}

using Runner = std::function<bool(const Bytes &data)>;

struct Target {
    std::function<std::vector<Bytes>()> seeds;
    Runner                              run;
    bool                                viaFile = false; // the loader reads a path (pk3)
};

std::string AsText(const Bytes &data) { return std::string(data.begin(), data.end()); }

const std::map<std::string, Target> &Targets()
{
    static const std::map<std::string, Target> targets = {
        {"pk3", {[] { return std::vector<Bytes>{SeedPk3()}; }, nullptr, true}},
        {"sav", {[] { return std::vector<Bytes>{SeedSav()}; },
                 [](const Bytes &d) {
                     fakk::LevelSave s;
                     return fakk::ParseLevelSave(d.data(), d.size(), s, nullptr);
                 }}},
        {"spv", {[] { return std::vector<Bytes>{SeedSpv()}; },
                 [](const Bytes &d) {
                     fakk::PersistentSave s;
                     return fakk::ParsePersistentSave(d.data(), d.size(), s, nullptr);
                 }}},
        {"ssv", {[] { return std::vector<Bytes>{SeedSsv()}; },
                 [](const Bytes &d) {
                     fakk::ServerSaveInfo s;
                     return fakk::ParseServerSaveInfo(d.data(), d.size(), s, nullptr);
                 }}},
        {"bsp", {[] { return std::vector<Bytes>{SeedBsp()}; },
                 [](const Bytes &d) {
                     fakk::BspHeader header;
                     if (fakk::ParseBspHeader(d.data(), d.size(), header, nullptr)) {
                         fakk::ValidateBspLumps(header, d.size(), nullptr);
                     }
                     fakk::BspMap map;
                     return fakk::LoadBsp(d.data(), d.size(), map, nullptr);
                 }}},
        {"ftx", {[] { return std::vector<Bytes>{SeedFtx()}; },
                 [](const Bytes &d) {
                     fakk::Image image;
                     return fakk::DecodeFtx(d.data(), d.size(), image, nullptr);
                 }}},
        {"tga", {[] { return std::vector<Bytes>{SeedTga()}; },
                 [](const Bytes &d) {
                     fakk::Image image;
                     const bool  ok = fakk::DecodeTga(d.data(), d.size(), image, nullptr);
                     if (ok) {
                         (void)fakk::ImageIsOpaque(image);
                     }
                     return ok;
                 }}},
        {"tan", {[] { return std::vector<Bytes>{SeedTan()}; },
                 [](const Bytes &d) {
                     fakk::TanModel model;
                     if (!fakk::LoadTan(d.data(), d.size(), model, nullptr)) {
                         return false;
                     }
                     std::vector<float> xyz;
                     for (const fakk::TanSurface &s : model.surfaces) {
                         fakk::TanFramePositions(model, s, model.frames.size() - 1, xyz);
                         fakk::TanLerpPositions(model, s, 0, model.frames.size() - 1, 0.5f, xyz);
                     }
                     return true;
                 }}},
        {"skb", {[] { return std::vector<Bytes>{SeedSkb()}; },
                 [](const Bytes &d) {
                     fakk::SkbModel model;
                     if (!fakk::LoadSkb(d.data(), d.size(), model, nullptr)) {
                         return false;
                     }
                     // Skin the rest pose.
                     std::vector<fakk::BonePose>      local(model.bones.size());
                     std::vector<fakk::BoneTransform> pose;
                     fakk::ComposePose(model, local, pose);
                     std::vector<float>               xyz;
                     for (const fakk::SkelSurface &s : model.surfaces) {
                         fakk::SkinSurface(s, pose, xyz);
                     }
                     return true;
                 }}},
        {"ska", {[] { return std::vector<Bytes>{SeedSka()}; },
                 [](const Bytes &d) {
                     fakk::SkaAnim anim;
                     if (!fakk::LoadSka(d.data(), d.size(), anim, nullptr)) {
                         return false;
                     }
                     std::vector<fakk::BonePose> pose;
                     fakk::AnimSample            sample;
                     sample.anim = &anim;
                     sample.time = anim.totalTime * 0.7f;
                     fakk::SampleAnim(sample, pose);
                     return true;
                 }}},
        {"cik", {[] { return std::vector<Bytes>{SeedCik()}; },
                 [](const Bytes &d) {
                     fakk::CikModel model;
                     return fakk::LoadCik(d.data(), d.size(), model, nullptr);
                 }}},
        {"sound", {SeedSounds,
                   [](const Bytes &d) {
                       fakk::Sound sound;
                       return fakk::DecodeSound(d.data(), d.size(), sound, nullptr);
                   }}},
        // the streaming decoder (chunk 7.2): open, read in odd pieces, seek
        // about, read to the end (audit A7.2)
        {"soundstream", {SeedSounds,
                         [](const Bytes &d) {
                             fakk::SoundStream stream;
                             if (!stream.open(d, nullptr)) {
                                 return false;
                             }
                             int16_t pcm[2 * 1500];
                             size_t  total = 0;
                             for (size_t n; (n = stream.read(pcm, 1 + total % 1499)) > 0;) {
                                 total += n;
                             }
                             stream.seek(stream.frames() / 2);
                             stream.read(pcm, 1500);
                             stream.seek(stream.frames() + 10);
                             stream.read(pcm, 1500);
                             stream.seek(0);
                             return stream.read(pcm, 1500) > 0 || stream.frames() == 0;
                         }}},
        {"tiki", {[] { return std::vector<Bytes>{Text(kTikiText)}; },
                  [](const Bytes &d) {
                      const std::string text = AsText(d);
                      auto reader = [&text](const std::string &path, std::string &out) {
                          if (path == "models/seed.tik") {
                              out = text;
                          } else if (path == "models/base.tik") {
                              out = "TIKI\nsetup\n{\n  scale 2\n}\n";
                          } else {
                              return false;
                          }
                          return true;
                      };
                      fakk::TikiModel model;
                      return fakk::ParseTiki("models/seed.tik", reader, model, nullptr);
                  }}},
        {"shader", {[] { return std::vector<Bytes>{Text(kShaderText)}; },
                    [](const Bytes &d) {
                        fakk::ShaderFile file;
                        return fakk::ParseShaderFile("seed.shader", AsText(d), file, nullptr);
                    }}},
        {"urc", {[] { return std::vector<Bytes>{Text(kUrcText)}; },
                 [](const Bytes &d) {
                     const std::string text = AsText(d);
                     auto reader = [&text](const std::string &path, std::string &out) {
                         if (path == "ui/seed.urc") {
                             out = text;
                         } else if (path == "ui/b.inc") {
                             out = "resource\nLabel\n{\nshader a\n}\n";
                         } else {
                             return false;
                         }
                         return true;
                     };
                     fakk::UrcMenu menu;
                     return fakk::ParseUrc("ui/seed.urc", reader, menu, nullptr);
                 }}},
        {"font", {[] { return std::vector<Bytes>{Text(FontText())}; },
                  [](const Bytes &d) {
                      fakk::RitualFont font;
                      return fakk::LoadRitualFont(AsText(d), font, nullptr);
                  }}},
        // Soundtracks, lip-sync, sound manager files and aliases share one tokenizer;
        // every input goes through all four.
        {"audiotext", {[] {
                           return std::vector<Bytes>{
                               Text(kAudioText), Text("1.5\n3\n4\n0\n"),
                               Text("spawn TriggerSpeaker origin \"1 2 3\" sound \"a.wav\"\nend\n"),
                               Text("aliascache snd_a a.wav weight .5 maxuse 2 timeout 1 stop global\n")};
                       },
                       [](const Bytes &d) {
                           const std::string      text = AsText(d);
                           fakk::Soundtrack       track;
                           fakk::LipSync          sync;
                           fakk::SoundManagerFile manager;
                           bool                   ok = fakk::ParseSoundtrack("seed.mus", text, track, nullptr);
                           ok = fakk::ParseLipSync(text, sync, nullptr) || ok;
                           ok = fakk::ParseSoundManagerFile("seed.snd", text, manager, nullptr) || ok;
                           std::vector<fakk::ScriptToken> tokens;
                           if (fakk::Tokenize(text, tokens, nullptr)) {
                               std::vector<std::string> args;
                               for (size_t i = 0; i < tokens.size() && i < fakk::kUrcMaxArgs; ++i) {
                                   args.push_back(tokens[i].text);
                               }
                               fakk::SoundAlias alias;
                               if (fakk::ParseAlias(args, alias, nullptr)) {
                                   fakk::AliasList list;
                                   list.add(alias);
                                   (void)list.pick(alias.name.substr(0, alias.name.size() / 2), 0.5f);
                                   return true;
                               }
                           }
                           return ok;
                       }}},
    };
    return targets;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc == 2 && std::string(argv[1]) == "list") {
        for (const auto &t : Targets()) {
            std::printf("%s\n", t.first.c_str());
        }
        return 0;
    }
    if (argc < 4) {
        std::fprintf(stderr, "usage: %s <target> <seconds> <work-dir> [seed]\n       %s list\n", argv[0], argv[0]);
        return 2;
    }
    const std::string target  = argv[1];
    const long        seconds = std::strtol(argv[2], nullptr, 10);
    const std::string work    = argv[3];
    const uint64_t    seed    = argc > 4 ? std::strtoull(argv[4], nullptr, 10) : std::random_device{}();

    const auto found = Targets().find(target);
    if (found == Targets().end()) {
        std::fprintf(stderr, "unknown target %s\n", target.c_str());
        return 2;
    }
    const Target     &t     = found->second;
    const std::string input = work + "/current." + target; // left behind if a sanitizer aborts
    auto              run   = [&](const Bytes &data) {
        if (!WriteFile(input, data)) {
            std::perror(input.c_str());
            std::exit(2);
        }
        return t.viaFile ? RunPk3(input) : t.run(data);
    };

    const std::vector<Bytes> seeds = t.seeds();
    for (size_t i = 0; i < seeds.size(); ++i) {
        if (!run(seeds[i])) {
            std::fprintf(stderr, "%s: seed %zu does not load\n", target.c_str(), i);
            return 2;
        }
    }

    std::mt19937_64 rng(seed);
    const auto      deadline = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    uint64_t        runs     = 0;
    while (std::chrono::steady_clock::now() < deadline) {
        for (int batch = 0; batch < 256; ++batch, ++runs) {
            Bytes data = seeds[rng() % seeds.size()];
            Mutate(data, rng);
            run(data);
        }
    }
    std::remove(input.c_str());
    std::printf("%s: %llu inputs in %ld s, seed %llu, no sanitizer reports\n", target.c_str(),
                static_cast<unsigned long long>(runs), seconds, static_cast<unsigned long long>(seed));
    return 0;
}
