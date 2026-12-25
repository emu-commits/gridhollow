// The title picture and the carved lettering of titles and headings.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// Both are drawn by tools/title/title.py and kept in art/title/: GHTITLE is the
// picture, GHBIGA to GHBIGZ and GHCAPA to GHCAPZ the letters.

#include <ctype.h>
#include <stdio.h>

#include "gh_title.h"
#include "gh_ui.h"

#include "doomdef.h"
#include "i_swap.h"
#include "i_video.h"
#include "r_data.h"
#include "r_state.h"
#include "v_patch.h"
#include "w_wad.h"
#include "z_zone.h"

// The top rows a 170-row screen leaves out, so the moons stay under the name.
#define SMALL_SKIP 14

// Draws p with its left column at x and row 0 at y; map NULL draws a black shape.
static void Draw(patch_t *p, int x, int y, const lighttable_t *map)
{
    int w = SHORT(p->width), rows = GH_ScreenRows(), cx, i;
    for (cx = 0; cx < w; cx++)
    {
        column_t *col = (column_t *)((byte *)p + LONG(p->columnofs[cx]));
        if (x + cx < 0 || x + cx >= SCREENWIDTH)
            continue;
        for (; col->topdelta != 0xff; col = (column_t *)((byte *)col + col->length + 4))
            for (i = 0; i < col->length; i++)
            {
                int yy = y + col->topdelta + i;
                if (yy >= 0 && yy < rows)
                    I_VideoBuffer[yy * SCREENWIDTH + x + cx] = map ? map[((byte *)col + 3)[i]] : 0;
            }
    }
}

void GH_TitlePicture(int shade)
{
    Draw(W_CacheLumpName("GHTITLE", PU_CACHE), 0, gh_small ? -SMALL_SKIP : 0, colormaps + shade * 256);
}

static patch_t *Letter(int c, int size)
{
    char name[9];
    c = toupper(c);
    if (c < 'A' || c > 'Z')
        return NULL;
    snprintf(name, sizeof(name), "%s%c", size == LETTERS_BIG ? "GHBIG" : "GHCAP", c);
    return W_CacheLumpName(name, PU_CACHE);
}

static int Step(patch_t *p, int size)
{
    return p ? SHORT(p->width) + (size == LETTERS_BIG ? 3 : 1) : size == LETTERS_BIG ? 12 : 6;
}

int GH_LettersWidth(const char *s, int size)
{
    int w = 0;
    for (; *s; s++)
        w += Step(Letter((unsigned char)*s, size), size);
    return w;
}

void GH_Letters(int x, int y, const char *s, int size)
{
    for (; *s; s++)
    {
        patch_t *p = Letter((unsigned char)*s, size);
        if (p)
        {
            Draw(p, x + 1, y + 1 - SHORT(p->topoffset), NULL);
            Draw(p, x, y - SHORT(p->topoffset), colormaps);
        }
        x += Step(p, size);
    }
}

void GH_LettersCentred(int y, const char *s, int size)
{
    GH_Letters((SCREENWIDTH - GH_LettersWidth(s, size) + 1) / 2, y, s, size);
}
