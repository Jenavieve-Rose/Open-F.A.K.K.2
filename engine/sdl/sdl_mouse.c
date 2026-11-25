/*
===========================================================================
Copyright (C) 2025 the OpenMoHAA team

This file is part of OpenMoHAA source code.

OpenMoHAA source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

OpenMoHAA source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with OpenMoHAA source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

#include <SDL3/SDL.h>

#include "../qcommon/qcommon.h"
#include "sdl_window.h"

static SDL_Cursor *cursor = NULL;
static SDL_Surface *cursor_surface = NULL;

static qboolean scriptedPointer;
static int      scriptedX, scriptedY;

void IN_SetScriptedPointer(int x, int y) {
    scriptedPointer = qtrue;
    scriptedX       = x;
    scriptedY       = y;
}

void IN_ClearScriptedPointer(void) {
    scriptedPointer = qfalse;
}

void IN_GetMousePosition(int *x, int *y) {
    float fx = 0, fy = 0;

    // a scripted position holds until the real mouse moves: the system
    // cursor may be anywhere, outside the window too, while a test drives it
    if (scriptedPointer) {
        *x = scriptedX;
        *y = scriptedY;
        return;
    }
    SDL_GetMouseState(&fx, &fy);
    // SDL reports points; the interface works in pixels (chunk 6.6: on a
    // high-density display there are two or more pixels to a point)
    *x = (int)(fx * SDLW_GetPixelDensity());
    *y = (int)(fy * SDLW_GetPixelDensity());
}

qboolean IN_SetCursorFromImage(const byte *pic, int width, int height, pCursorFree cursorFreeFn) {
    SDL_Surface *src;

    IN_FreeCursor();

    // Open-F.A.K.K.2 (chunk 6.4): copy the pixels into a surface SDL owns and
    // free the image now (openmohaa kept a surface over the renderer's
    // memory, which a renderer restart frees, and never freed the image)
    src = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_ABGR8888, (void *)pic, 4 * width);
    if (src) {
        cursor_surface = SDL_DuplicateSurface(src);
        SDL_DestroySurface(src);
    }
    if (cursorFreeFn) {
        cursorFreeFn((byte *)pic);
    }
    if (!cursor_surface) {
        return qfalse;
    }

    cursor = SDL_CreateColorCursor(cursor_surface, 0, 0);
    SDL_SetCursor(cursor);

    return cursor ? qtrue : qfalse;
}

void IN_FreeCursor() {
    if (cursor) {
        SDL_DestroyCursor(cursor);
        cursor = NULL;
    }
    if (cursor_surface) {
        SDL_DestroySurface(cursor_surface);
        cursor_surface = NULL;
    }
}

qboolean IN_IsCursorActive()
{
    return SDLW_Window() && SDL_GetWindowRelativeMouseMode(SDLW_Window());
}
