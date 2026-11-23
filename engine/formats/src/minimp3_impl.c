// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - minimp3's implementation (vendor/minimp3, CC0), compiled
// once. Layer III only and without SIMD: the scalar path gives the same
// samples on every architecture (with -ffp-contract=off). The build compiles
// this file with third-party warnings (CMakeLists.txt).
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "minimp3.h"
