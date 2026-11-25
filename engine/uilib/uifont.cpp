/*
===========================================================================
Copyright (C) 2015-2024 the OpenMoHAA team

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

#include "ui_local.h"

int      UI_FontStringMaxWidth(fontheader_t *pFont, const char *pszString, int iMaxLen);

// Open-F.A.K.K.2 (chunk 6.4): FAKK2's fonts are Ritual's single-byte
// .RitualFont (game/cgame/tr_types.h fontheader_t: 256 glyphs on one page),
// not MOHAA's paged double-byte fonts, so the code-page and DBCS paths are
// gone and a glyph's width is its size on the page times 256, as the
// renderer draws it (engine/renderer/tr_fakk.c RE_DrawString).

int UIFont::CodeSearch(unsigned short uch)
{
    return uch < 256 ? uch : -1;
}

bool UIFont::DBCSIsLeadByte(unsigned short uch)
{
    return false;
}

bool UIFont::DBCSIsMaekin(unsigned short uch)
{
    return false;
}

bool UIFont::DBCSIsAtokin(unsigned short uch)
{
    return false;
}

int UIFont::DBCSGetWordBlockCount(const char *text, int maxlen)
{
    return (maxlen != 0 && text && *text) ? 1 : 0;
}

static float UI_FontGlyphWidth(const fontheader_t *font, unsigned short uch)
{
    float widthMul = 1.0f;
    int   glyph;

    if (!font || uch > 255) {
        return 0.f;
    }
    if (uch == '\t') {
        uch      = ' ';
        widthMul = 3.0f;
    }
    glyph = font->indirection[uch];
    if (glyph < 0 || glyph > 255) {
        glyph = font->indirection['?'];
        if (glyph < 0 || glyph > 255) {
            return 0.f;
        }
    }
    return font->locations[glyph].size[0] * 256.0f * widthMul;
}

UIFont::UIFont()
{
    m_font = uii.Rend_LoadFont("verdana-14");
    if (!m_font) {
        uii.Sys_Error(ERR_DROP, "Couldn't load font Verdana\n");
    }

    color = UBlack;
    setColor(color);

    refHandle = uii.GetRefSequence();
    name      = "verdana-14";
}

UIFont::UIFont(const char *fn)
{
    setFont(fn);
}

void UIFont::setColor(UColor col)
{
    color = col;
}

void UIFont::setAlpha(float alpha)
{
    color.a = alpha;
}

void UIFont::setFont(const char *fontname)
{
    m_font = uii.Rend_LoadFont(fontname);
    if (!m_font) {
        uii.Sys_Error(ERR_DROP, "Couldn't load font %s\n", fontname);
    }

    refHandle = uii.GetRefSequence();
    name      = fontname;
}

void UIFont::Print(float x, float y, const char *text, size_t maxlen, const float *virtualScreen)
{
    CheckRefreshFont();

    if (!m_font) {
        return;
    }

    uii.Rend_SetColor(color);
    // Round to integer to avoid blurry text
    uii.Rend_DrawString(m_font, text, (int)x, (int)y, (int)maxlen, virtualScreen);
}

void UIFont::PrintJustified(
    const UIRect2D& rect, fonthorzjustify_t horz, fontvertjustify_t vert, const char *text, const float *vVirtualScale
)
{
    float       newx, newy;
    int         textwidth, textheight;
    UIRect2D    sizedRect;
    const char *source;
    char       *dest;
    char        string[2048];

    if (vVirtualScale) {
        sizedRect.pos.x       = rect.pos.x / vVirtualScale[0];
        sizedRect.pos.y       = rect.pos.y / vVirtualScale[1];
        sizedRect.size.width  = rect.size.width / vVirtualScale[0];
        sizedRect.size.height = rect.size.height / vVirtualScale[1];
    } else {
        sizedRect = rect;
    }

    if (horz == FONT_JUSTHORZ_LEFT && vert == FONT_JUSTVERT_TOP) {
        // no need to justify
        Print(sizedRect.pos.x, sizedRect.pos.y, text, -1, vVirtualScale);
        return;
    }

    textheight = getHeight(text, -1);

    switch (vert) {
    case FONT_JUSTVERT_TOP:
        newy = sizedRect.pos.y;
        break;
    case FONT_JUSTVERT_CENTER:
        newy = sizedRect.pos.y + (sizedRect.size.height - textheight) * 0.5;
        break;
    case FONT_JUSTVERT_BOTTOM:
        newy = sizedRect.pos.y + sizedRect.size.height - textheight;
        break;
    default:
        newy = 0;
        break;
    }

    source = text;
    while (*source) {
        // skip new lines
        while (*source == '\n') {
            source++;
        }

        if (!*source) {
            // don't print an empty string
            return;
        }

        dest = string;

        do {
            *dest++ = *source++;
        } while (*source && *source != '\n');

        *dest = 0;

        switch (horz) {
        case FONT_JUSTHORZ_CENTER:
            textwidth = getWidth(string, -1);
            newx      = sizedRect.pos.x + (sizedRect.size.width - textwidth) * 0.5;
            break;
        case FONT_JUSTHORZ_LEFT:
            newx = sizedRect.pos.x;
            break;
        case FONT_JUSTHORZ_RIGHT:
            textwidth = getWidth(string, -1);
            newx      = sizedRect.pos.x + sizedRect.size.width - textwidth;
            break;
        default:
            newx = 0.0;
            break;
        }

        Print(newx, newy, string, -1, vVirtualScale);

        // expand for newline
        newy += getHeight(" ", -1);
    }
}

void UIFont::PrintOutlinedJustified(
    const UIRect2D&   rect,
    fonthorzjustify_t horz,
    fontvertjustify_t vert,
    const char       *text,
    const UColor&     outlineColor,
    const float      *vVirtualScale
)
{
    float       newx, newy;
    int         textwidth, textheight;
    UIRect2D    sizedRect;
    const char *source;
    char       *dest;
    char        string[2048];
    UColor      originalColor;
    bool        bVirtual;

    textwidth = 0;

    if (vVirtualScale) {
        sizedRect.pos.x       = rect.pos.x / vVirtualScale[0];
        sizedRect.pos.y       = rect.pos.y / vVirtualScale[1];
        sizedRect.size.width  = rect.size.width / vVirtualScale[0];
        sizedRect.size.height = rect.size.height / vVirtualScale[1];
    } else {
        sizedRect = rect;
    }

    if (horz == FONT_JUSTHORZ_LEFT && vert == FONT_JUSTVERT_TOP) {
        // no need to justify
        Print(sizedRect.pos.x, sizedRect.pos.y, text, -1, vVirtualScale);
        return;
    }

    textheight = getHeight(text, -1);

    switch (vert) {
    case FONT_JUSTVERT_TOP:
        newy = sizedRect.pos.y + 2.0;
        break;
    case FONT_JUSTVERT_CENTER:
        newy = sizedRect.pos.y + (sizedRect.size.height - textheight) * 0.5;
        break;
    case FONT_JUSTVERT_BOTTOM:
        newy = sizedRect.pos.y + sizedRect.size.height - textheight - 2.0;
        break;
    default:
        newy = 0;
        break;
    }

    originalColor = color;
    bVirtual      = vVirtualScale != NULL;
    source        = text;
    while (*source) {
        // skip new lines
        while (*source == '\n') {
            source++;
        }

        if (!*source) {
            // don't print an empty string
            return;
        }

        dest = string;

        do {
            *dest++ = *source++;
        } while (*source && *source != '\n');

        *dest = 0;

        if (textwidth != FONT_JUSTHORZ_LEFT) {
            textwidth = getWidth(string, -1);
        }

        switch (horz) {
        case FONT_JUSTHORZ_CENTER:
            newx = sizedRect.pos.x + (sizedRect.size.width - textwidth) * 0.5;
            break;
        case FONT_JUSTHORZ_LEFT:
            newx = sizedRect.pos.x + 2.0;
            break;
        case FONT_JUSTHORZ_RIGHT:
            newx = sizedRect.pos.x + sizedRect.size.width - textwidth - 2.0;
            break;
        default:
            newx = 0;
            break;
        }

        //
        // draw the outline
        //
        setColor(outlineColor);
        Print(newx + 1, newy + 2, string, -1, vVirtualScale);
        Print(newx + 2, newy + 1, string, -1, vVirtualScale);
        Print(newx - 1, newy + 2, string, -1, vVirtualScale);
        Print(newx - 2, newy + 1, string, -1, vVirtualScale);
        Print(newx - 1, newy - 2, string, -1, vVirtualScale);
        Print(newx - 2, newy - 1, string, -1, vVirtualScale);
        Print(newx + 1, newy - 2, string, -1, vVirtualScale);
        Print(newx + 2, newy - 1, string, -1, vVirtualScale);
        Print(newx + 2, newy, string, -1, vVirtualScale);
        Print(newx - 2, newy, string, -1, vVirtualScale);
        Print(newx, newy + 2, string, -1, vVirtualScale);
        Print(newx, newy - 2, string, -1, vVirtualScale);
        //
        // draw the text
        //
        setColor(originalColor);
        Print(newx, newy, string, -1, vVirtualScale);

        // expand for newline
        newy += getHeight(" ", -1);
    }
}

int UIFont::getMaxWidthIndex(const char *text, int maxlen)
{
    CheckRefreshFont();

    if (!m_font) {
        return 0;
    }

    return UI_FontStringMaxWidth(m_font, text, maxlen);
}

int UIFont::getWidth(const char *text, int maxlen)
{
    CheckRefreshFont();

    if (!m_font) {
        return 0;
    }

    return UI_FontStringWidth(m_font, text, maxlen);
}

int UIFont::getCharWidth(unsigned short ch)
{
    CheckRefreshFont();

    if (!m_font) {
        return 4;
    }

    return (int)UI_FontGlyphWidth(m_font, ch);
}

int UIFont::getHeight(const char *text, int maxlen, const float *virtualScale)
{
    float height;
    int   i;

    CheckRefreshFont();

    if (!m_font) {
        return 0;
    }

    height = getHeight(virtualScale);

    for (i = 0; text[i]; i++) {
        if (maxlen != -1 && i > maxlen) {
            break;
        }

        if (text[i] == '\n') {
            height += getHeight(virtualScale);
        }
    }

    return height;
}

int UIFont::getHeight(const float *virtualScale)
{
    CheckRefreshFont();

    const float height = m_font ? m_font->height : 16.0f;
    return virtualScale ? (int)(height * virtualScale[1]) : (int)height;
}

// The widest line of the string, in the font's pixels.
int UI_FontStringMaxWidth(fontheader_t *pFont, const char *pszString, int iMaxLen)
{
    float widths    = 0;
    float maxwidths = 0;
    int   i;

    if (!pFont || !pszString) {
        return 0;
    }
    for (i = 0; pszString[i] && (iMaxLen < 0 || i < iMaxLen); i++) {
        if (pszString[i] == '\n') {
            maxwidths = widths > maxwidths ? widths : maxwidths;
            widths    = 0;
            continue;
        }
        widths += UI_FontGlyphWidth(pFont, (unsigned char)pszString[i]);
    }
    return (int)(widths > maxwidths ? widths : maxwidths);
}

int UI_FontStringWidth(fontheader_t *pFont, const char *pszString, int iMaxLen)
{
    return UI_FontStringMaxWidth(pFont, pszString, iMaxLen);
}

void UIFont::CheckRefreshFont()
{
    if (refHandle != uii.GetRefSequence()) {
        setFont(name);
    } else if (!uii.IsRendererLoaded()) {
        m_font = NULL;
    }
}
