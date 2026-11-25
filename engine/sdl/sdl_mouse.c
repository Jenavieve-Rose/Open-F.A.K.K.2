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
static byte *cursor_image_data = NULL;
static pCursorFree cursor_free = NULL;

void IN_GetMousePosition(int *x, int *y) {
    float fx = 0, fy = 0;
    SDL_GetMouseState(&fx, &fy);
    // SDL reports points; the interface works in pixels (chunk 6.6: on a
    // high-density display there are two or more pixels to a point)
    *x = (int)(fx * SDLW_GetPixelDensity());
    *y = (int)(fy * SDLW_GetPixelDensity());
}

qboolean IN_SetCursorFromImage(const byte *pic, int width, int height, pCursorFree cursorFreeFn) {
    IN_FreeCursor();

    cursor_surface = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_ABGR8888, (void *)pic, 4 * width);
    if (!cursor_surface) {
        return qfalse;
    }

    cursor = SDL_CreateColorCursor(cursor_surface, 0, 0);
    SDL_SetCursor(cursor);

    return qtrue;
}

void IN_FreeCursor() {
    if (cursor) {
        SDL_DestroyCursor(cursor);
    }
    if (cursor_surface) {
        SDL_DestroySurface(cursor_surface);
    }
    if (cursor_image_data) {
        cursor_free(cursor_image_data);
        cursor_image_data = NULL;
    }
}

qboolean IN_IsCursorActive()
{
    return SDLW_Window() && SDL_GetWindowRelativeMouseMode(SDLW_Window());
}
