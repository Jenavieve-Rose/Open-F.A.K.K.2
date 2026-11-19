// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - helpers shared by the engine/formats loaders (internal).
#pragma once

#include "fakk/bytes.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace fakk::detail {

inline void SetError(std::string *error, const std::string &message)
{
    if (error) {
        *error = message;
    }
}

// Reads a fixed-size, NUL-padded name field. Returns false (and leaves the
// reader failed) when the field holds no terminating NUL.
inline bool ReadFixedString(ByteReader &r, size_t width, std::string &out)
{
    out.clear();
    if (width > r.remaining()) {
        r.skip(width); // latches the failure
        return false;
    }
    std::string field(width, '\0');
    r.bytes(field.data(), width);
    const size_t nul = field.find('\0');
    if (nul == std::string::npos) {
        return false;
    }
    out.assign(field, 0, nul);
    return true;
}

// first + count lies inside [0, total), with no overflow.
inline bool RangeOk(int64_t first, int64_t count, int64_t total)
{
    return first >= 0 && count >= 0 && first <= total && count <= total - first;
}

inline bool IndexOk(int64_t index, int64_t total) { return index >= 0 && index < total; }

inline std::string Lower(std::string_view s)
{
    std::string out(s);
    for (char &c : out) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return out;
}

} // namespace fakk::detail
