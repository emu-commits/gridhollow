// The title picture and the carved lettering of titles and headings.
//
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
#ifndef GH_TITLE_H
#define GH_TITLE_H

enum { LETTERS_SMALL, LETTERS_BIG };        // capitals 13 and 31 dots tall

void GH_TitlePicture(int shade);            // fills the frame; shade 0 (as drawn) to 31 (black)
int GH_LettersWidth(const char *s, int size);
void GH_Letters(int x, int y, const char *s, int size);     // standing on row y; a-z come out as capitals
void GH_LettersCentred(int y, const char *s, int size);

#endif
