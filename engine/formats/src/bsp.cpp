// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - FAKK2 map (.bsp) header.

#include "fakk/bsp.h"

#include "fakk/bytes.h"

namespace fakk {

namespace {

struct LumpInfo {
    const char *name;
    size_t      recordSize;
};

// Record sizes follow the on-disk structures in Ritual's qfiles.h:
//   dshader_t    char[64] + 3 * int                     = 76
//   dplane_t     4 * float                              = 16
//   dsurface_t   12 * int + 12 * float + 2 * int + float = 108
//   drawVert_t   10 * float + 4 * byte                  = 44
//   dleaf_t      12 * int                               = 48
//   dnode_t      9 * int                                = 36
//   dbrushside_t 2 * int                                = 8
//   dbrush_t     3 * int                                = 12
//   dfog_t       char[64] + 2 * int                     = 72
//   dmodel_t     6 * float + 4 * int                    = 40
//   dlightdef_t  13 * 4-byte fields                     = 52
const LumpInfo kLumps[kBspLumpCount] = {
    {"shaders",       76 },
    {"planes",        16 },
    {"lightmaps",     1  },
    {"surfaces",      108},
    {"drawverts",     44 },
    {"drawindexes",   4  },
    {"leafbrushes",   4  },
    {"leafsurfaces",  4  },
    {"leafs",         48 },
    {"nodes",         36 },
    {"brushsides",    8  },
    {"brushes",       12 },
    {"fogs",          72 },
    {"models",        40 },
    {"entities",      1  },
    {"visibility",    1  },
    {"lightgrid",     1  },
    {"entlights",     1  },
    {"entlightsvis",  1  },
    {"lightdefs",     52 },
};

void SetError(std::string *error, const std::string &message)
{
    if (error) {
        *error = message;
    }
}

} // namespace

const char *BspLumpName(int lump)
{
    return (lump >= 0 && lump < kBspLumpCount) ? kLumps[lump].name : "invalid";
}

size_t BspLumpRecordSize(int lump)
{
    return (lump >= 0 && lump < kBspLumpCount) ? kLumps[lump].recordSize : 0;
}

bool ParseBspHeader(const uint8_t *data, size_t size, BspHeader &out, std::string *error)
{
    if (data == nullptr || size < kBspHeaderSize) {
        SetError(error, "bsp: file is shorter than the header");
        return false;
    }

    ByteReader r(data, size);
    out.ident    = r.u32();
    out.version  = r.i32();
    out.checksum = r.u32();
    for (BspLump &lump : out.lumps) {
        lump.offset = r.u32();
        lump.length = r.u32();
    }

    if (out.ident != kBspIdent) {
        SetError(error, "bsp: wrong ident (expected FAKK)");
        return false;
    }
    if (out.version != kBspVersion) {
        SetError(error, "bsp: wrong version " + std::to_string(out.version) + " (expected "
                            + std::to_string(kBspVersion) + ")");
        return false;
    }
    return true;
}

bool ValidateBspLumps(const BspHeader &header, uint64_t fileSize, std::string *error)
{
    for (int i = 0; i < kBspLumpCount; ++i) {
        const BspLump &lump = header.lumps[i];
        if (lump.length == 0) {
            continue;
        }
        const uint64_t end = static_cast<uint64_t>(lump.offset) + lump.length;
        if (lump.offset < kBspHeaderSize || end > fileSize) {
            SetError(error, std::string("bsp: lump '") + kLumps[i].name + "' is out of range");
            return false;
        }
        if (lump.length % kLumps[i].recordSize != 0) {
            SetError(error, std::string("bsp: lump '") + kLumps[i].name + "' has length "
                                + std::to_string(lump.length) + ", not a multiple of "
                                + std::to_string(kLumps[i].recordSize));
            return false;
        }
    }
    return true;
}

} // namespace fakk
