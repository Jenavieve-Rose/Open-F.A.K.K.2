// SPDX-License-Identifier: GPL-2.0-or-later
/*
===========================================================================
Open-F.A.K.K.2 - the sound device interface the SDL 3 platform layer
implements (chunk 2.12).

The mixer (engine/client/snd_*.c, phase 7) paints into a ring buffer; the
device copies from it. dma_t is the donor's (openmohaa client/snd_local.h),
which includes this header in phase 7 instead of declaring it again.

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later.
===========================================================================
*/
#pragma once

#include "../qcommon/q_shared.h"

typedef struct {
	int			channels;
	int			samples;				// mono samples in buffer
	int			fullsamples;			// samples with all channels in buffer (samples divided by channels)
	int			submission_chunk;		// don't mix less than this #
	int			samplebits;
	int			isfloat;
	int			speed;
	byte		*buffer;
} dma_t;

// The ring buffer, defined by the mixer.
extern dma_t dma;

qboolean SNDDMA_Init( void );
int      SNDDMA_GetDMAPos( void );
void     SNDDMA_Shutdown( void );
void     SNDDMA_BeginPainting( void );
void     SNDDMA_Submit( void );
