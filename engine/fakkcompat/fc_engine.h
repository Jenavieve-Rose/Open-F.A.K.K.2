/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - the engine headers, as engine/fakkcompat includes them
 * (C and C++). */
#pragma once

/* The engine's headers are forked code, built under the engine's narrower
 * warning set; this layer's own code keeps the strict one. */
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmacro-redefined"
#pragma clang diagnostic ignored "-Wconversion"
#pragma clang diagnostic ignored "-Wimplicit-float-conversion"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wfloat-conversion"
#elif defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4244 4267)
#endif
#include "../qcommon/q_shared.h"
#include "../../game/cgame/tr_types.h"
#include "../qcommon/qcommon.h"
#ifdef __cplusplus
extern "C" {
#endif
#include "../qcommon/crc.h"
#ifdef __cplusplus
}
#endif
#include "../server/server.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif
