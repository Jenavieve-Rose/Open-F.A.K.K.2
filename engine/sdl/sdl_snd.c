/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"
#include "sdl_dma.h"

/*
 * Ported to SDL 3 (chunk 2.12). SDL 2's callback filled the device buffer
 * directly; SDL 3 asks a stream for more data. The stream's callback copies
 * from the mixer's ring buffer exactly as the SDL 2 callback did, and the
 * stream lock stands in for the device lock around painting.
 */

qboolean snd_inited = qfalse;

cvar_t *s_sdlBits;
cvar_t *s_sdlSpeed;
cvar_t *s_sdlChannels;
cvar_t *s_sdlDevSamps;
cvar_t *s_sdlMixSamps;

/* The audio callback. All the magic happens here. */
static int dmapos = 0;
static int dmasize = 0;

static SDL_AudioStream *sdlPlaybackStream;

/*
===============
SNDDMA_Copy

Copies len bytes from the ring buffer at dmapos, wrapping.
===============
*/
static void SNDDMA_Copy(Uint8 *stream, int len)
{
	int pos = (dmapos * (dma.samplebits/8));
	if (pos >= dmasize)
		dmapos = pos = 0;

	if (!snd_inited)  /* shouldn't happen, but just in case... */
	{
		memset(stream, '\0', len);
		return;
	}
	else
	{
		int tobufend = dmasize - pos;  /* bytes to buffer's end. */
		int len1 = len;
		int len2 = 0;

		if (len1 > tobufend)
		{
			len1 = tobufend;
			len2 = len - len1;
		}
		memcpy(stream, dma.buffer + pos, len1);
		if (len2 <= 0)
			dmapos += (len1 / (dma.samplebits/8));
		else  /* wraparound? */
		{
			memcpy(stream+len1, dma.buffer, len2);
			dmapos = (len2 / (dma.samplebits/8));
		}
	}

	if (dmapos >= dmasize)
		dmapos = 0;
}

/*
===============
SNDDMA_AudioCallback

SDL 3 stream callback: the device wants `additional` more bytes.
===============
*/
static void SDLCALL SNDDMA_AudioCallback(void *userdata, SDL_AudioStream *stream, int additional, int total)
{
	Uint8 chunk[4096];
	(void)userdata;
	(void)total;
	while (additional > 0)
	{
		const int len = additional < (int)sizeof(chunk) ? additional : (int)sizeof(chunk);
		SNDDMA_Copy(chunk, len);
		SDL_PutAudioStreamData(stream, chunk, len);
		additional -= len;
	}
}

static const char *SNDDMA_FormatName(SDL_AudioFormat format)
{
	return SDL_GetAudioFormatName(format);
}

/*
===============
SNDDMA_Init
===============
*/
qboolean SNDDMA_Init(void)
{
	SDL_AudioSpec desired;
	SDL_AudioSpec obtained;
	int deviceFrames = 0;
	int tmp;

	if (snd_inited)
		return qtrue;

	if (!s_sdlBits) {
		s_sdlBits = Cvar_Get("s_sdlBits", "16", CVAR_ARCHIVE);
		s_sdlSpeed = Cvar_Get("s_sdlSpeed", "0", CVAR_ARCHIVE);
		s_sdlChannels = Cvar_Get("s_sdlChannels", "2", CVAR_ARCHIVE);
		s_sdlDevSamps = Cvar_Get("s_sdlDevSamps", "0", CVAR_ARCHIVE);
		s_sdlMixSamps = Cvar_Get("s_sdlMixSamps", "0", CVAR_ARCHIVE);
	}

	Com_Printf( "SDL_Init( SDL_INIT_AUDIO )... " );

	if (!SDL_Init(SDL_INIT_AUDIO))
	{
		Com_Printf( "FAILED (%s)\n", SDL_GetError( ) );
		return qfalse;
	}

	Com_Printf( "OK\n" );

	Com_Printf( "SDL audio driver is \"%s\".\n", SDL_GetCurrentAudioDriver( ) );

	memset(&desired, '\0', sizeof (desired));

	tmp = ((int) s_sdlBits->value);
	if ((tmp != 16) && (tmp != 8))
		tmp = 16;

	desired.freq = (int) s_sdlSpeed->value;
	if(!desired.freq) desired.freq = 22050;
	desired.format = ((tmp == 16) ? SDL_AUDIO_S16 : SDL_AUDIO_U8);
	desired.channels = (int) s_sdlChannels->value;
	if (desired.channels < 1 || desired.channels > 8)
		desired.channels = 2;

	// The device buffer size is a hint in SDL 3.
	if (s_sdlDevSamps->value)
		SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, s_sdlDevSamps->string);

	// The stream converts from what the mixer paints to whatever the device plays.
	sdlPlaybackStream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &desired, SNDDMA_AudioCallback, NULL);
	if (!sdlPlaybackStream)
	{
		Com_Printf("SDL_OpenAudioDeviceStream() failed: %s\n", SDL_GetError());
		SDL_QuitSubSystem(SDL_INIT_AUDIO);
		return qfalse;
	}
	obtained = desired;
	if (!SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(sdlPlaybackStream), NULL, &deviceFrames) || deviceFrames <= 0)
		deviceFrames = desired.freq <= 22050 ? 512 : 1024;

	Com_Printf("SDL audio stream: %s, %d channels, %d Hz, device buffer %d frames\n",
		SNDDMA_FormatName(obtained.format), obtained.channels, obtained.freq, deviceFrames);

	// dma.samples needs to be big, or id's mixer will just refuse to
	//  work at all; we need to keep it significantly bigger than the
	//  amount of SDL callback samples, and just copy a little each time
	//  the callback runs.
	tmp = s_sdlMixSamps->value;
	if (!tmp)
		tmp = (deviceFrames * obtained.channels) * 10;

	// samples must be divisible by number of channels
	tmp -= tmp % obtained.channels;

	dmapos = 0;
	dma.samplebits = SDL_AUDIO_BITSIZE(obtained.format);
	dma.isfloat = SDL_AUDIO_ISFLOAT(obtained.format);
	dma.channels = obtained.channels;
	dma.samples = tmp;
	dma.fullsamples = dma.samples / dma.channels;
	dma.submission_chunk = 1;
	dma.speed = obtained.freq;
	dmasize = (dma.samples * (dma.samplebits/8));
	dma.buffer = calloc(1, dmasize);

	snd_inited = qtrue;

	Com_Printf("Starting SDL audio callback...\n");
	SDL_ResumeAudioStreamDevice(sdlPlaybackStream);  // start callback.

	Com_Printf("SDL audio initialized.\n");
	return qtrue;
}

/*
===============
SNDDMA_GetDMAPos
===============
*/
int SNDDMA_GetDMAPos(void)
{
	return dmapos;
}

/*
===============
SNDDMA_Shutdown
===============
*/
void SNDDMA_Shutdown(void)
{
	if (sdlPlaybackStream)
	{
		Com_Printf("Closing SDL audio playback device...\n");
		SDL_DestroyAudioStream(sdlPlaybackStream);
		Com_Printf("SDL audio playback device closed.\n");
		sdlPlaybackStream = NULL;
	}

	SDL_QuitSubSystem(SDL_INIT_AUDIO);
	free(dma.buffer);
	dma.buffer = NULL;
	dmapos = dmasize = 0;
	snd_inited = qfalse;
	Com_Printf("SDL audio shut down.\n");
}

/*
===============
SNDDMA_Submit

Send sound to device if buffer isn't really the dma buffer
===============
*/
void SNDDMA_Submit(void)
{
	if (sdlPlaybackStream)
		SDL_UnlockAudioStream(sdlPlaybackStream);
}

/*
===============
SNDDMA_BeginPainting
===============
*/
void SNDDMA_BeginPainting (void)
{
	if (sdlPlaybackStream)
		SDL_LockAudioStream(sdlPlaybackStream);
}
