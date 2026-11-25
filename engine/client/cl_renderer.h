// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the engine side of the renderer interface (cl_renderer.c).
#pragma once

#include "../renderer/tr_public.h"

#ifdef __cplusplus
extern "C" {
#endif

// The renderer's export table while one is running, else NULL.
extern refexport_t *re;

// Opens the window and starts the renderer on the given back end.
qboolean CLR_Start( rbKind_t kind );
// Stops the renderer; REF_DESTROY_WINDOW also closes the window.
void     CLR_Shutdown( refShutdownCode_t code );
rbKind_t CLR_BackEnd( void );
// the back end r_renderer names: "metal" on macOS, Vulkan otherwise
rbKind_t CLR_KindForName( const char *name );

#ifdef __cplusplus
}
#endif
