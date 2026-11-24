// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - image files for the renderer (chunk 5.2): FAKK2's .ftx
// pages and .tga files, decoded by engine/formats, which checks every size
// against the file (audit A5.3). The only image types in the retail data.
#include "tr_imagefile.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "fakk/image.h"

extern "C" int R_DecodeImage(const void *data, int size, int ftx, unsigned char **rgba, int *width, int *height,
                             void *(*alloc)(int bytes), char *error, int errorSize)
{
    fakk::Image image;
    std::string why;
    const auto *bytes = static_cast<const uint8_t *>(data);
    const bool  ok    = ftx ? fakk::DecodeFtx(bytes, size_t(size), image, &why)
                            : fakk::DecodeTga(bytes, size_t(size), image, &why);
    *rgba   = nullptr;
    *width  = 0;
    *height = 0;
    if (!ok || image.rgba.empty()) {
        if (error && errorSize > 0) {
            std::snprintf(error, size_t(errorSize), "%s", why.c_str());
        }
        return 0;
    }
    unsigned char *out = static_cast<unsigned char *>(alloc(int(image.rgba.size())));
    if (!out) {
        return 0;
    }
    std::memcpy(out, image.rgba.data(), image.rgba.size());
    *rgba   = out;
    *width  = int(image.width);  // at most kImageMaxDimension
    *height = int(image.height);
    return 1;
}
