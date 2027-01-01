// Gridhollow screens: HUD, message log, menus, bag, level-up, win and death.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// Everything is drawn into Doom's own 320x200 frame, so it looks and works the
// same in a phone browser and on a bare 320x170 screen with a keyboard. Each
// screen is a title, some text and a list of rows; keys move the highlight and
// a tap picks a row directly.

#include <stdio.h>
#include <string.h>

#include "gh_ui.h"
#include "gh_arms.h"
#include "gh_dawn.h"
#include "gh_fall.h"
#include "gh_keeper.h"
#include "gh_boss.h"
#include "gh_level.h"
#include "gh_live.h"
#include "gh_moon.h"
#include "gh_name.h"
#include "gh_place.h"
#include "gh_relic.h"
#include "gh_rpg.h"
#include "gh_save.h"
#include "gh_scene.h"
#include "gh_ship.h"
#include "gh_title.h"
#include "gh_turn.h"

#include "doomdef.h"
#include "doomkeys.h"
#include "doomstat.h"
#include "gh_engine.h"
#include "d_items.h"
#include "d_player.h"
#include "i_swap.h"
#include "i_video.h"
#include "r_data.h"
#include "r_main.h"
#include "r_state.h"
#include "s_sound.h"
#include "sounds.h"
#include "v_patch.h"
#include "v_video.h"
#include "w_wad.h"
#include "z_zone.h"
#include "gh_font.h"

int gh_small = 0;
static int s_ui = UI_NONE;
static int s_sel, s_back;       // highlighted row; screen that Back returns to
static int s_scroll;            // message log
static int s_was[UI_COUNT];     // the row each screen was left on, for coming back to it
static int s_live = 1;          // test levels start at full speed, not in turns
static int s_ship = UI_SHIP;    // where the pause returns to aboard
static int s_land;             // the moon he is about to land on: 0 or 1
static int s_start;             // the level that waits for "Start over"
extern int sfxVolume, usegamma;
extern boolean automapactive;

int GH_ScreenRows(void) { return gh_small ? 170 : 200; }
int GH_ViewRows(void) { return gh_small ? 136 : 160; }

void GH_SetSmall(int on)
{
    gh_small = on != 0;
    R_SetViewSize(10, 0);
}

int GH_UiScreen(void) { return s_ui; }
int GH_UiSelection(void) { return s_sel; }

// ---------------------------------------------------------------------------
// Drawing

enum { C_WHITE, C_GREY, C_DARK, C_GOLD, C_GREEN, C_BLUE, C_RED, C_BONE };

static void Fill(int x, int y, int w, int h, int color)
{
    if (x < 0) { w += x; x = 0; }
    if (x + w > SCREENWIDTH) w = SCREENWIDTH - x;
    if (y + h > SCREENHEIGHT) h = SCREENHEIGHT - y;
    for (; h > 0 && w > 0; h--, y++)
        memset(I_VideoBuffer + y * SCREENWIDTH + x, color, w);
}

// Palette index of each text color, and how many steps darker the bottom row of
// large text gets.
static const struct { byte c, fade; } s_colors[] = {
    { 82, 12 }, { 94, 8 }, { 103, 4 }, { 161, 5 }, { 114, 7 }, { 197, 5 }, { 176, 7 }, { 129, 5 }
};

// First and last used column of a glyph; the font is spaced by shape.
static void Span(int c, int *from, int *to)
{
    const unsigned char *g = s_font5x7[c - 32];
    int a = 0, b = 4;
    if (c == ' ') { *from = 0; *to = 1; return; }
    if (c >= '0' && c <= '9') { *from = 0; *to = 4; return; } // digits line up
    while (a < 4 && !g[a]) a++;
    while (b > a && !g[b]) b--;
    *from = a;
    *to = b;
}

static int Printable(int c) { return c >= 32 && c <= 126 ? c : '?'; }

static int TextWidth(const char *s, int scale)
{
    int w = 0, a, b;
    for (; *s; s++)
    {
        Span(Printable((unsigned char)*s), &a, &b);
        w += (b - a + 2) * scale;
    }
    return w > 0 ? w - scale : 0;
}

static void Dot(int x, int y, int scale, int c)
{
    int i, j;
    for (j = 0; j < scale; j++)
        for (i = 0; i < scale; i++)
            if (x + i >= 0 && x + i < SCREENWIDTH && y + j >= 0 && y + j < SCREENHEIGHT)
                I_VideoBuffer[(y + j) * SCREENWIDTH + x + i] = c;
}

static int Text(int x, int y, const char *s, int color, int scale)
{
    for (; *s; s++)
    {
        int c = Printable((unsigned char)*s), a, b, cx, r;
        const unsigned char *g = s_font5x7[c - 32];
        Span(c, &a, &b);
        // Shadow first, so letters stand out on walls and bars.
        for (cx = a; cx <= b; cx++)
            for (r = 0; r < 8; r++)
                if (g[cx] >> r & 1)
                    Dot(x + (cx - a) * scale + (scale + 1) / 2, y + r * scale + (scale + 1) / 2, scale, 0);
        for (cx = a; cx <= b; cx++)
            for (r = 0; r < 8; r++)
                if (g[cx] >> r & 1)
                    Dot(x + (cx - a) * scale, y + r * scale, scale,
                        s_colors[color].c + (scale > 1 ? r * s_colors[color].fade / 8 : 0));
        x += (b - a + 2) * scale;
    }
    return x;
}

static void Centre(int y, const char *s, int color, int scale)
{
    Text((SCREENWIDTH - TextWidth(s, scale)) / 2, y, s, color, scale);
}

// Text cut to fit w pixels, so nothing ever runs off the frame.
static void TextFit(int x, int y, int w, const char *s, int color)
{
    char buf[96];
    int n;
    snprintf(buf, sizeof(buf), "%s", s);
    n = strlen(buf);
    while (n > 0 && TextWidth(buf, 1) > w)
        buf[--n] = 0;
    Text(x, y, buf, color, 1);
}

static void Bar(int x, int y, int w, int h, int val, int max, int color, int back)
{
    int f = max > 0 ? val * (w - 2) / max : 0;
    if (f > w - 2) f = w - 2;
    if (val > 0 && f < 1) f = 1;
    Fill(x, y, w, h, 0);
    Fill(x + 1, y + 1, w - 2, h - 2, back);
    if (f > 0)
        Fill(x + 1, y + 1, f, h - 2, color);
}

static void Dim(int level)
{
    int i, n = SCREENWIDTH * GH_ScreenRows();
    const lighttable_t *map = colormaps + level * 256;
    for (i = 0; i < n; i++)
        I_VideoBuffer[i] = map[I_VideoBuffer[i]];
}

// ---------------------------------------------------------------------------
// HUD: one line of gauges and three lines of messages

static void DrawHud(void)
{
    player_t *p = &players[consoleplayer];
    int y = GH_ViewRows(), rows = GH_ScreenRows() - y, x, i;
    char buf[64];
    ammotype_t ammo = weaponinfo[p->readyweapon].ammo;
    int low = p->health * 4 <= gh_run.maxhp;

    Fill(0, y, SCREENWIDTH, rows, 0);
    Fill(0, y, SCREENWIDTH, 1, 104);

    Bar(2, y + 1, 78, 9, p->health, gh_run.maxhp, low ? 176 : 184, 191);
    snprintf(buf, sizeof(buf), "HP %d/%d", p->health > 0 ? p->health : 0, gh_run.maxhp);
    Text(6, y + 2, buf, C_WHITE, 1);
    snprintf(buf, sizeof(buf), "AR %d", p->armorpoints);
    Text(85, y + 2, buf, p->armorpoints ? C_GREEN : C_DARK, 1);

    Bar(126, y + 1, 58, 9, gh_run.xp, GH_XpFor(gh_run.level), 203, 207);
    snprintf(buf, sizeof(buf), "LV %d", gh_run.level);
    Text(130, y + 2, buf, C_WHITE, 1);

    if (ammo == am_noammo)
        snprintf(buf, sizeof(buf), "%s", p->readyweapon == wp_chainsaw ? "GRINDER" : p->readyweapon == wp_staff ? "STAFF"
                 : p->readyweapon == wp_blade ? "BLADE" : "FISTS");
    else
    {
        static const char *const names[] = { "BUL", "SHL", "CEL", "MIS", "BLT", "CRY" };
        snprintf(buf, sizeof(buf), "%s %d", names[ammo], p->ammo[ammo]);
    }
    Text(190, y + 2, buf, ammo != am_noammo && p->ammo[ammo] < 5 ? C_RED : C_GOLD, 1);

    // Running effects, one letter each.
    x = 244;
    for (i = 0; i < NUM_FX; i++)
    {
        static const char letters[] = "RBWSV*";
        if (gh_run.fx[i] > 0 && x < 280)
        {
            char l[2] = { letters[i], 0 };
            x = Text(x, y + 2, l, gh_run.fx[i] <= 3 ? C_GREY : C_BLUE, 1);
        }
    }
    // Keys, to the left of the relics.
    for (i = 0, x = SCREENWIDTH - 2; i < NUM_RL; i++)
        x -= gh_run.relic[i] ? 9 : 0;
    x = x > 304 ? 286 : x - 18;
    for (i = 0; i < 3; i++)
        if (p->cards[i])
        {
            // it_bluecard, it_yellowcard, it_redcard
            static const byte col[3] = { 200, 162, 176 };
            Fill(x, y + 3, 4, 5, col[i]);
            x += 6;
        }
    if (GH_MODE() != MODE_REACH)
    {
        snprintf(buf, sizeof(buf), "F%d", gh_run.depth);
        Text(SCREENWIDTH - 2 - TextWidth(buf, 1), y + 2, buf, C_GREY, 1);
    }
    // What is worn: a stone of its element's colour for each relic, right to left.
    for (i = 0, x = SCREENWIDTH - 9; i < NUM_RL; i++)
        if (gh_run.relic[i])
        {
            static const byte dark[4] = { 0, 217, 199, 184 }, light[4] = { 0, 161, 193, 174 };
            int k, half, r = gh_run.rank[i];
            for (k = 0; k < 7; k++)
            {
                half = k < 4 ? k : 6 - k;
                Fill(x + 3 - half, y + 2 + k, 2 * half + 1, 1, dark[gh_run.relic[i]]);
                if (half > 0 && k > 0 && k < 4 + r)
                    Fill(x + 3 - half + 1, y + 2 + k, half, 1, light[gh_run.relic[i]]);
            }
            x -= 9;
        }

    // Full speed, standing still: two bars, and at the very start what to do.
    if (GH_Live() && !automapactive && p->health > 0 && !GH_LiveRunning())
    {
        for (i = 0; i < 2; i++)
        {
            Fill(SCREENWIDTH - 21 + i * 8, 7, 5, 14, 0);
            Fill(SCREENWIDTH - 22 + i * 8, 6, 5, 14, 82);
        }
        if (gh_run.turns < 3)
            Centre(y - 14, "Touch a stick to move. Lift to pause.", C_WHITE, 1);
    }

    // The marks of this moon, a red square each.
    for (i = 0; i < gh_run.marks && GH_MODE() == MODE_REACH && !automapactive; i++)
    {
        Fill(7 + i * 9, 7, 6, 6, 0);
        Fill(6 + i * 9, 6, 6, 6, gh_run.marks >= MARKS_HUNTED ? 176 : 184);
        Fill(8 + i * 9, 8, 2, 2, 191);
    }

    // The keeper, or whoever wears a relic of his.
    if (!automapactive && GH_Rival())
    {
        mobj_t *mo = GH_Rival();
        snprintf(buf, sizeof(buf), GH_IsKeeper(mo->type) ? "The keeper of %s" : "Wearing your %s",
                 GH_IsKeeper(mo->type) ? gh_moons[gh_run.look].name : GH_RelicName((mo->gh.wears - 1) / 3, (mo->gh.wears - 1) % 3 + 1));
        Centre(y - 24, buf, C_BONE, 1);
        Bar(SCREENWIDTH / 2 - 70, y - 15, 140, 5, mo->health, GH_FullOf(mo), 176, 191);
    }

    // The heavy shot of the still eye getting ready.
    if (GH_RelicCharge() > 0 && !automapactive)
    {
        int full = GH_RelicCharge() >= 100, w = GH_RelicCharge() * 44 / 100;
        Fill(SCREENWIDTH / 2 - 23, y - 8, 46, 5, 0);
        Fill(SCREENWIDTH / 2 - 22, y - 7, w, 3, full ? 192 : 197);
    }

    if (!automapactive)
    {
        int row, el, wp;
        if (GH_ArmsAhead(&wp))
        {
            char name[40];
            snprintf(name, sizeof(name), "%s", GH_WeaponName(wp));
            if (name[0] >= 'a')
                name[0] -= 32;
            Centre(16, name, C_GOLD, 2);
            Centre(36, GH_WeaponHelp(wp), C_WHITE, 1);
            snprintf(buf, sizeof(buf), GH_Live() ? "Stop on it to trade your %s." : "Wait on it to trade your %s.", GH_WeaponName(GH_ArmsOut()));
            Centre(48, buf, C_GREY, 1);
            if (GH_ArmsHold() > 0)
            {
                Fill(SCREENWIDTH / 2 - 23, 60, 46, 5, 0);
                Fill(SCREENWIDTH / 2 - 22, 61, GH_ArmsHold() * 44 / 100, 3, 162);
            }
        }
        else if (GH_LevelUpTitle())
        {
            Centre(16, GH_LevelUpTitle(), C_GOLD, 2);
            Centre(36, GH_LevelUpLine(), C_WHITE, 1);
        }
        else if (GH_RelicAhead(&row, &el))
        {
            Centre(16, GH_RelicName(row, el), C_GOLD, 2);
            Centre(36, GH_RelicHelp(row, el), C_WHITE, 1);
            Centre(48, GH_RelicPrice(), C_RED, 1);
        }
        else if (GH_NoticeTitle())
        {
            Centre(16, GH_NoticeTitle(), C_GOLD, 2);
            Centre(36, GH_NoticeLine(), C_WHITE, 1);
        }
    }

    for (i = 0; i < 3 && s_ui == UI_NONE; i++)
    {
        int turn = 0;
        const char *line = GH_LogLine(2 - i, &turn);
        if (line)
            TextFit(3, y + 10 + i * (gh_small ? 8 : 10) + !gh_small, SCREENWIDTH - 6, line,
                    turn >= gh_run.turns - 1 ? C_WHITE : C_GREY);
    }
}

// While a scene plays: black above and below, its name, and how to skip it.
static void DrawScene(void)
{
    int y = GH_ViewRows(), rows = GH_ScreenRows() - y, i, n;
    char name[32];

    GH_ScenePaint();
    if (GH_SceneDark())
        Dim(GH_SceneDark());
    Fill(0, 0, SCREENWIDTH, 10, 0);
    Fill(0, y - 6, SCREENWIDTH, rows + 6, 0);
    // The name comes up letter by letter.
    snprintf(name, sizeof(name), "%s", GH_SceneCaption());
    n = (GH_SceneAt() - 18) / 2;
    i = (SCREENWIDTH - GH_LettersWidth(name, LETTERS_SMALL)) / 2;
    if (n < (int)strlen(name))
        name[n > 0 ? n : 0] = 0;
    GH_Letters(i, y + (gh_small ? 14 : 18), name, LETTERS_SMALL);
    if (!GH_SceneHushed())
        Centre(GH_ScreenRows() - (gh_small ? 10 : 12), gh_small ? "Any key skips" : "Tap to skip", C_DARK, 1);
}

// ---------------------------------------------------------------------------
// Screens

#define MAX_ROWS 16
// gauge: 0 for none, else one more than the lit marks out of five.
typedef struct { char text[56], note[72]; int id, gauge; } row_t;
static row_t s_rows[MAX_ROWS];
static int s_nrows, s_rowy, s_rowh;     // where the rows were last drawn

int GH_UiRows(void) { return s_nrows; }

static row_t *Row(int id, const char *text, const char *note)
{
    row_t *r = &s_rows[s_nrows < MAX_ROWS ? s_nrows++ : MAX_ROWS - 1];
    memset(r, 0, sizeof(*r));
    snprintf(r->text, sizeof(r->text), "%s", text);
    snprintf(r->note, sizeof(r->note), "%s", note ? note : "");
    r->id = id;
    return r;
}

enum
{
    ROW_BACK = 1, ROW_CONTINUE, ROW_NEW, ROW_GATEHOUSE, ROW_DESCENT, ROW_HELP, ROW_SETTINGS, ROW_CREDITS,
    ROW_SOUND, ROW_GAMMA, ROW_TESTS, ROW_PACE, ROW_BAG, ROW_LOG, ROW_QUIT, ROW_YES, ROW_AWAY, ROW_TITLE, ROW_AGAIN, ROW_SHIP, ROW_WAKE,
    ROW_RADIO, ROW_REFIT, ROW_RACK, ROW_CHART, ROW_SAY0, ROW_SAY1, ROW_GOON, ROW_MOON0, ROW_MOON1, ROW_LAND,
    ROW_VAULT, ROW_LAST, ROW_LASTOFF,
    ROW_ITEM = 100, ROW_PERK = 140, ROW_RELIC = 160
};

static void BuildRows(void)
{
    char buf[64], note[72];
    int i, k, n;

    s_nrows = 0;
    switch (s_ui)
    {
        case UI_TITLE:
            if (GH_SaveExists())
                Row(ROW_CONTINUE, "Continue", GH_SaveSummary());
            Row(ROW_NEW, "New game", "Land on the first moon.");
            Row(ROW_HELP, "How to play", "");
            Row(ROW_SETTINGS, "Settings", "");
            Row(ROW_CREDITS, "Credits", "");
            break;
        case UI_SETTINGS:
            Row(ROW_SOUND, "Sound", "")->gauge = 1 + sfxVolume / 3;     // Doom volumes run 0..15
            Row(ROW_GAMMA, "Brightness", "")->gauge = 2 + usegamma;
            if (gamestate == GS_DEMOSCREEN)
                Row(ROW_TESTS, "Test levels", "Early levels, kept for trying things out.");
            Row(ROW_BACK, "Back", "");
            break;
        case UI_TESTS:
            Row(ROW_PACE, s_live ? "Pace: full speed" : "Pace: in turns",
                s_live ? "Real time. Lift your thumbs and it all stops." : "Nothing moves until you do.");
            Row(ROW_GATEHOUSE, "The Gatehouse", "One short hand-made level.");
            Row(ROW_DESCENT, "The Descent", "Six floors, new every time.");
            Row(ROW_SHIP, "After Ochre Reach", "Begin as the ship leaves, with the gear for it.");
            Row(ROW_VAULT, "The deep vault", "Begin at its door on a second moon, with the gear.");
            Row(ROW_LAST, "The last moon", "Land there with the gear for it.");
            Row(ROW_LASTOFF, "The last moon, done", "Up the stair behind its beacon.");
            Row(ROW_BACK, "Back", "");
            break;
        case UI_SHIP:
            i = GH_RadioUnheard();
            snprintf(note, sizeof(note), i > 1 ? "%d messages wait." : i ? "One message waits." : "You have heard it all.", i);
            Row(ROW_RADIO, "Radio", note)->gauge = i ? 1 + i : 0;
            if (GH_RefitDone())
                snprintf(note, sizeof(note), "Fitted: %s.", GH_PerkName(GH_RefitDone() - 1));
            Row(ROW_REFIT, "Refit", GH_RefitDone() ? note : "One new thing at every stop.")->gauge = GH_RefitDone() ? 0 : 2;
            for (i = n = 0; i < NUM_RL; i++)
                n += gh_run.relic[i] != 0;
            for (i = 0; i < NUM_RL && !gh_run.relic[i]; i++) {}
            if (n == 1)
                snprintf(note, sizeof(note), "You wear the %s.", GH_RelicName(i, gh_run.relic[i]));
            else
                snprintf(note, sizeof(note), "You wear %d of four.", n);
            Row(ROW_RACK, "Relics", n ? note : "You wear none.");
            Row(ROW_CHART, "Chart", GH_MoonOffer(1) >= 0 ? "Two moons are in reach." : gh_run.moon < GH_GAME_MOONS - 1 ? "Two are left. One is in reach." : "One moon is left. It is dark.");
            break;
        case UI_RADIO:
            for (i = 0; i < 2; i++)
                if (GH_RadioReply(i))
                    Row(ROW_SAY0 + i, GH_RadioReply(i), "");
            if (!s_nrows)
                Row(ROW_GOON, "Go on", "");
            break;
        case UI_REFIT:
            for (i = 0; i < 3; i++)
                if (GH_RefitOffer(i) >= 0 && (!GH_RefitDone() || GH_RefitDone() - 1 == GH_RefitOffer(i)))
                    Row(ROW_PERK + GH_RefitOffer(i), GH_PerkName(GH_RefitOffer(i)), GH_PerkHelp(GH_RefitOffer(i)));
            Row(ROW_BACK, GH_RefitDone() ? "Close" : "Later", GH_RefitDone() ? "" : "You can come back to it until you land.");
            break;
        case UI_RACK:
            for (i = 0; i < 12; i++)
                if (gh_run.rack[i])
                {
                    snprintf(buf, sizeof(buf), "%s: %s%s", GH_RelicWhen(i / 3), GH_RelicName(i / 3, i % 3 + 1), gh_run.relic[i / 3] == i % 3 + 1 ? ", worn" : "");
                    Row(ROW_RELIC + i, buf, GH_RelicHelp(i / 3, i % 3 + 1));
                }
            Row(ROW_BACK, "Close", s_nrows ? "" : "The shelf is empty. There is one under every moon.");
            break;
        case UI_CHART:
            for (i = 0; i < 2; i++)
                if (GH_MoonOffer(i) >= 0)
                    Row(ROW_MOON0 + i, gh_moons[GH_MoonOffer(i)].name, gh_moons[GH_MoonOffer(i)].land)->gauge = 1 + GH_MoonDanger(GH_MoonOffer(i), gh_run.moon);
            Row(ROW_BACK, "Back", "");
            break;
        case UI_LAND:
            Row(ROW_LAND, "Set down", "There is no way back up until its beacon is lit.");
            Row(ROW_BACK, "Look again", "");
            break;
        case UI_PAUSE:
            Row(ROW_BACK, "Resume", "");
            if (!GH_Aboard())
                Row(ROW_BAG, "Bag", "");
            Row(ROW_LOG, "Messages", "");
            Row(ROW_HELP, "How to play", "");
            Row(ROW_SETTINGS, "Settings", "");
            Row(ROW_QUIT, "Save and leave", GH_Live() ? "The game is saved whenever you pause." : "The game is saved after every turn.");
            break;
        case UI_BAG:
            for (i = 0; i < NUM_IT; i++)
                if (gh_run.bag[i] > 0)
                {
                    snprintf(buf, sizeof(buf), "%s%s", GH_ItemName(i), "");
                    if (gh_run.bag[i] > 1)
                        snprintf(buf, sizeof(buf), "%s x%d", GH_ItemName(i), gh_run.bag[i]);
                    snprintf(note, sizeof(note), "%s", GH_ItemHelp(i));
                    Row(ROW_ITEM + i, buf, note);
                }
            k = s_nrows;
            for (i = 0; i < NUM_RL; i++)        // to read what they do; the shelf aboard changes them
                if (gh_run.relic[i])
                    Row(ROW_RELIC + i * 3 + gh_run.relic[i] - 1, GH_RelicName(i, gh_run.relic[i]), GH_RelicHelp(i, gh_run.relic[i]));
            Row(ROW_BACK, "Close", !k ? "Your bag is empty." : GH_Live() ? "" : "Using an item takes one turn.");
            break;
        case UI_CONFIRM:
            Row(ROW_BACK, "Keep my saved game", GH_SaveSummary());
            Row(ROW_YES, "Start over", "Your saved game is lost.");
            break;
        case UI_AGAIN:
            Row(ROW_AWAY, "Continue onward", "");
            Row(ROW_BACK, "Not yet", "");
            break;
        case UI_DEAD:
        case UI_WON:
            if (s_ui == UI_DEAD && gh_run.active && !gh_run.over)
                Row(ROW_WAKE, "Continue", "");
            else if (s_ui == UI_DEAD && gh_run.over == 2)
                Row(ROW_WAKE, "Go on", "");
            else
                Row(ROW_AGAIN, s_ui == UI_DEAD ? "Try again" : "Play again", "");
            Row(ROW_TITLE, "Title screen", "");
            break;
        case UI_LOG:
        case UI_HELP:
        case UI_CREDITS:
            Row(ROW_BACK, "Close", "");
            break;
        default:
            break;
    }
    if (s_sel >= s_nrows)
        s_sel = s_nrows ? s_nrows - 1 : 0;
}

void GH_UiOpen(int screen)
{
    // The test levels open from the settings only: Back() knows that way.
    if (screen == UI_BAG || screen == UI_LOG || screen == UI_HELP || screen == UI_CONFIRM
     || screen == UI_SETTINGS || screen == UI_CREDITS)
        s_back = s_ui;
    s_was[s_ui] = s_sel;
    s_ui = screen;
    s_sel = screen == UI_TESTS; // on the first level, not on the pace
    s_scroll = 0;
    if (screen == UI_RADIO)
        GH_RadioOpen();
    else if (screen == UI_CHART)
        GH_ShipLook(0);
    else if (screen == UI_SHIP)
        s_sel = GH_RadioUnheard() ? 0 : !GH_RefitDone() ? 1 : 3;
    BuildRows();
}

// A small square, like the mouth of a vault from far off: dark, or lit.
static void Mouth(int x, int y, int lit)
{
    Fill(x, y, 5, 5, lit ? 163 : 103);
    Fill(x + 1, y + 1, 3, 3, lit ? 160 : 108);
}

static void DrawRows(int x, int w, int top, int bottom)
{
    // The order in which the dots of a 4x4 patch go out, for light that fades to the right.
    static const byte order[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    int h = s_nrows ? (bottom - top) / s_nrows : 0, i, k, xx, yy;
    if (h > 18) h = 18;
    s_rowy = top;
    s_rowh = h;
    for (i = 0; i < s_nrows; i++)
    {
        int y = top + i * h, mid = y + (h - 8) / 2;
        for (yy = y; i == s_sel && yy < y + h - 1; yy++)
            for (xx = 0; xx < w; xx++)
                if (xx * 17 / w <= 16 - order[yy & 3][xx & 3])
                    I_VideoBuffer[yy * SCREENWIDTH + x + xx] = xx < w / 3 ? 237 : 239;
        Mouth(x + 4, mid + 1, i == s_sel);
        k = Text(x + 15, mid, s_rows[i].text, i == s_sel ? C_GOLD : C_BONE, 1);
        for (xx = 0; s_rows[i].gauge && xx < 5; xx++)
            Mouth((k > x + 80 ? k : x + 80) + 6 + xx * 8, mid + 1, xx < s_rows[i].gauge - 1);
    }
}

static void Panel(const char *title)
{
    int rows = GH_ScreenRows(), x, y = gh_small ? 25 : 30;
    if (gamestate != GS_DEMOSCREEN)
        Dim(20);
    GH_LettersCentred(y - 6, title, LETTERS_SMALL);
    for (x = 24; x < SCREENWIDTH - 24; x++)     // a line that fades at both ends
    {
        int in = x < 160 ? x - 24 : SCREENWIDTH - 25 - x;
        I_VideoBuffer[y * SCREENWIDTH + x] = in > 90 ? 146 : in > 50 ? 148 : in > 20 ? 150 : 239;
    }
    if (s_nrows && s_rows[s_sel].note[0])
        Centre(rows - 13, s_rows[s_sel].note, C_GREY, 1);
}

// Aboard, the picture stays: only its lower part goes dark, for the words.
static void ShipPanel(const char *title, int top)
{
    int y, x, rows = GH_ScreenRows(), view = GH_ViewRows();
    for (y = top - 14; y < view; y++)
    {
        int in = (y - top + 14) * 3 / 2;
        const lighttable_t *map = colormaps + (in > 27 ? 27 : in) * 256;
        for (x = 0; x < SCREENWIDTH; x++)
            I_VideoBuffer[y * SCREENWIDTH + x] = map[I_VideoBuffer[y * SCREENWIDTH + x]];
    }
    Fill(0, view, SCREENWIDTH, rows - view, 0);
    Text(18, top, title, C_GOLD, 1);
    if (s_nrows && s_rows[s_sel].note[0])
        Text(18, rows - 12, s_rows[s_sel].note, C_GREY, 1);
}

// Words that wrap: the first `shown` letters of s. Returns the lines used.
static int Paragraph(int x, int y, int w, const char *s, int shown, int color)
{
    char line[80];
    int from = 0, lines = 0, step = gh_small ? 9 : 10;
    while (s[from])
    {
        int n = 0, cut = 0;
        for (;;)
        {
            int c = s[from + n];
            if (c == 0 || c == ' ')
            {
                memcpy(line, s + from, n);
                line[n] = 0;
                if (cut && TextWidth(line, 1) > w)
                    break;
                cut = n;
            }
            if (c == 0 || n >= (int)sizeof(line) - 2)
                break;
            n++;
        }
        memcpy(line, s + from, cut);
        line[cut] = 0;
        if (from + cut > shown)
            line[shown > from ? shown - from : 0] = 0;
        Text(x, y + lines * step, line, color, 1);
        lines++;
        from += cut;
        while (s[from] == ' ')
            from++;
    }
    return lines;
}

static void Marks(int x, int y, int n)
{
    int i;
    for (i = 0; i < 5; i++)
        Mouth(x + i * 8, y, i < n);
}

static void DrawShip(void)
{
    int rows = GH_ScreenRows(), top = gh_small ? 82 : 102, foot = rows - 14, look;
    char buf[80];
    switch (s_ui)
    {
        case UI_SHIP:
            ShipPanel("Aboard", top);
            snprintf(buf, sizeof(buf), "%d of %d beacons lit", gh_run.moon, GH_GAME_MOONS);
            Text(SCREENWIDTH - 18 - TextWidth(buf, 1), top, buf, C_GREY, 1);
            DrawRows(14, 150, top + 13, foot);
            break;
        case UI_RADIO:
            top -= gh_small ? 4 : 8;
            ShipPanel(GH_RadioFrom(), top);
            Paragraph(18, top + 12, SCREENWIDTH - 36, GH_RadioText(), GH_RadioShown(), C_BONE);
            DrawRows(14, 210, rows - 4 - 17 * s_nrows, rows - 4);
            break;
        case UI_REFIT:
            ShipPanel(GH_RefitDone() ? "Refit: done for this stop" : "Refit: one of these, and only one", top);
            DrawRows(14, 150, top + 13, foot);
            break;
        case UI_RACK:
            ShipPanel("Relics: one for each moment", top);
            DrawRows(14, 250, top + 13, foot);
            break;
        case UI_CHART:
            GH_ShipLook(s_rows[s_sel].id == ROW_MOON0 ? 0 : s_rows[s_sel].id == ROW_MOON1 ? 1 : -1);
            ShipPanel("Chart", top);
            DrawRows(14, 170, top + 13, foot);
            Text(100, top, "Danger", C_GREY, 1);
            break;
        case UI_LAND:
            look = GH_MoonOffer(s_land);
            if (look < 0)
                break;
            top -= gh_small ? 6 : 10;
            ShipPanel(gh_moons[look].name, top);
            Text(18, top + 12, gh_moons[look].land, C_BONE, 1);
            snprintf(buf, sizeof(buf), "Seen there: %c%s.", gh_moons[look].lives[0] | 32, gh_moons[look].lives + 1);
            Text(18, top + 22, buf, C_BONE, 1);
            snprintf(buf, sizeof(buf), "The survey lost %s there.", gh_moons[look].known);
            Text(18, top + 32, buf, C_BONE, 1);
            Text(18, top + 42, GH_RelicOfferLine(GH_RelicOffer(s_land)), C_BONE, 1);
            Marks(SCREENWIDTH - 58, top + 1, GH_MoonDanger(look, gh_run.moon));
            Text(SCREENWIDTH - 96, top, "Danger", C_GREY, 1);
            DrawRows(14, 150, top + 54, foot);
            break;
        default: break;
    }
}

static void DrawTitle(void)
{
    int rows = GH_ScreenRows();
    GH_TitlePicture(0);
    GH_LettersCentred(gh_small ? 37 : 50, GH_NAME, LETTERS_BIG);
    DrawRows(18, 136, gh_small ? 56 : 74, gh_small ? 136 : 154);
    if (s_nrows && s_rows[s_sel].note[0])
        Text(22, rows - 14, s_rows[s_sel].note, C_BONE, 1);
}

// Lines of text; one that starts with * is a heading.
static void DrawText(int x, int y, const char *const *text, int n)
{
    int i;
    for (i = 0; i < n; i++)
        Text(x, y + i * (gh_small ? 9 : 10), text[i] + (text[i][0] == '*'), text[i][0] == '*' ? C_GOLD : C_BONE, 1);
}

static void DrawHelp(void)
{
    static const char *const text[] = {
        "*Sticks",
        "Left moves you, right turns you.",
        "Tap the right one to attack. Tap, then hold,",
        "to keep on. Lift both thumbs: the world stops.",
        "Drag the picture to look around.",
        "*Keys",
        "W A S D move   Q E turn   F attack   Space use",
        "1-7 weapon   I bag   Tab map   Esc menu",
        "*The way on",
        "You carry two weapons. Stop on a third to trade.",
        "Go down under the light, and past the keeper.",
        "A relic makes its moon harder. Dying costs you one.",
    };
    Panel("How to play");
    DrawText(18, gh_small ? 31 : 38, text, sizeof(text) / sizeof(text[0]));
    DrawRows(110, 100, GH_ScreenRows() - (gh_small ? 32 : 38), GH_ScreenRows() - 14);
}

static void DrawCredits(void)
{
    static const char *const text[] = {
        "*Engine",
        "doomgeneric, from id Software's Doom source",
        "*Art and sounds",
        "Freedoom, Blasphemer, Lastermaul,",
        "Ultimate Space Kit by Quaternius",
        "*Free software",
        "GNU GPL version 2, with no warranty.",
        "Not affiliated with id Software. The code, and",
        "all the names: github.com/emu-commits/gridhollow",
    };
    Panel("Credits");
    DrawText(18, gh_small ? 34 : 42, text, sizeof(text) / sizeof(text[0]));
    DrawRows(110, 100, GH_ScreenRows() - (gh_small ? 32 : 38), GH_ScreenRows() - 14);
}

static void DrawLog(void)
{
    int i, n = gh_small ? 11 : 13, y = gh_small ? 28 : 34;
    Panel("Messages");
    for (i = 0; i < n; i++)
    {
        int turn = 0;
        const char *l = GH_LogLine(s_scroll + n - 1 - i, &turn);
        char num[12];
        if (!l)
            continue;
        snprintf(num, sizeof(num), "%d", turn);
        Text(6, y + i * 10, num, C_DARK, 1);
        TextFit(34, y + i * 10, SCREENWIDTH - 40, l, C_WHITE);
    }
    DrawRows(110, 100, GH_ScreenRows() - 30, GH_ScreenRows() - 12);
}

static const char *Article(const char *who)
{
    return !strncmp(who, "the ", 4) || !strncmp(who, "an ", 3) ? "" : strchr("aeiou", who[0]) ? "an " : "a ";
}

static void DrawEnd(int won)
{
    char buf[80];
    int y = gh_small ? 34 : 44, i;
    if (won && GH_MODE() == MODE_REACH)
    {
        // The last of the flight home stays (gh_scene.c), and says all there is to say.
        y = GH_ViewRows() - 6;
        Fill(0, 0, SCREENWIDTH, 10, 0);
        Fill(0, y, SCREENWIDTH, GH_ScreenRows() - y, 0);
        DrawRows(100, 120, y + 4, GH_ScreenRows() - 2);
        return;
    }
    GH_TitlePicture(won ? 14 : 22);
    GH_LettersCentred(gh_small ? 24 : 32, !won ? "You died" : "You made it out", LETTERS_SMALL);
    if (won)
        snprintf(buf, sizeof(buf), GH_MODE() == MODE_GATEHOUSE
                 ? "The gatehouse is behind you."
                 : "The hollow is quiet at last.");
    else if (GH_MODE() == MODE_REACH)
        snprintf(buf, sizeof(buf), "Killed%s%s%s %s %s.", gh_run.killer[0] ? " by " : "", gh_run.killer[0] ? Article(gh_run.killer) : "", gh_run.killer,
                 gh_run.fell > FELL_OPEN ? "under" : "on", gh_moons[gh_run.look].name);
    else
        snprintf(buf, sizeof(buf), "Killed by %s%s on floor %d.",
                 Article(gh_run.killer), gh_run.killer, gh_run.depth);
    Centre(y, buf, C_WHITE, 1);
    if (!won && GH_FellLine(0))
    {
        // It isn't the end: what it cost, and where that is now.
        for (i = 0; GH_FellLine(i); i++)
            Centre(y + 18 + i * 12, GH_FellLine(i), C_BONE, 1);
        DrawRows(100, 120, y + 60, GH_ScreenRows() - 20);
        return;
    }
    if (GH_Live())
        snprintf(buf, sizeof(buf), "Level %d   %d kills   %d:%02d", gh_run.level, gh_run.kills, gh_run.turns / 60, gh_run.turns % 60);
    else
        snprintf(buf, sizeof(buf), "Level %d   %d kills   %d turns", gh_run.level, gh_run.kills, gh_run.turns);
    Centre(y + 14, buf, C_WHITE, 1);
    snprintf(buf, sizeof(buf), "Might %d   Aim %d   Lore %d   Toughness %d", gh_run.might, gh_run.aim, gh_run.lore, gh_run.tough);
    Centre(y + 28, buf, C_GREY, 1);
    if (GH_MODE() == MODE_DESCENT)
    {
        snprintf(buf, sizeof(buf), "Run number %u", gh_run.seed);
        Centre(y + 42, buf, C_DARK, 1);
    }
    DrawRows(100, 120, y + 60, GH_ScreenRows() - 20);
}

int GH_ReplacesPage(void) { return gamestate == GS_DEMOSCREEN; }

static int s_newpal = 1;        // the brightness changed

// Red flash when hurt, gold when picking something up.
static void Palette(void)
{
    static int now = -1;
    player_t *p = &players[consoleplayer];
    int pal = 0;
    if (gamestate == GS_LEVEL && s_ui == UI_NONE)
    {
        if (p->damagecount > 0)
            pal = 1 + (p->damagecount + 7) / 8;
        else if (p->bonuscount > 0)
            pal = 9 + (p->bonuscount + 7) / 8;
        if (p->damagecount > 0 && pal > 6) pal = 6;        // never so red that he can't see what hit him
        if (pal > 12) pal = 12;
    }
    if (pal != now || s_newpal)
    {
        s_newpal = 0;
        now = pal;
        I_SetPalette((byte *)W_CacheLumpName("PLAYPAL", PU_CACHE) + pal * 768);
    }
}

void GH_Drawer(void)
{
    char buf[80];

    Palette();
    if (gamestate == GS_LEVEL && GH_Aboard() && s_ui == UI_NONE)
        Fill(0, GH_ViewRows(), SCREENWIDTH, GH_ScreenRows() - GH_ViewRows(), 0);
    else if (gamestate == GS_LEVEL && s_ui == UI_NONE && GH_SceneActive())
        DrawScene();
    else if (gamestate == GS_LEVEL && s_ui == UI_NONE)
        DrawHud();
    else if (gamestate == GS_LEVEL)
        Fill(0, GH_ViewRows(), SCREENWIDTH, GH_ScreenRows() - GH_ViewRows(), 0);
    // A chosen level loads on the next tic; until then this is not the title.
    if (gamestate == GS_DEMOSCREEN && s_ui == UI_NONE && gameaction == ga_nothing)
        GH_UiOpen(UI_TITLE);
    if (s_ui == UI_NONE)
        return;
    BuildRows();
    if (gamestate == GS_DEMOSCREEN && s_ui != UI_TITLE)
        GH_TitlePicture(s_ui == UI_HELP || s_ui == UI_CREDITS ? 25 : 20);

    switch (s_ui)
    {
        case UI_TITLE: DrawTitle(); break;
        case UI_SETTINGS:
            Panel("Settings");
            DrawRows(80, 160, 50, GH_ScreenRows() - 24);
            break;
        case UI_TESTS:
            Panel("Test levels");
            DrawRows(80, 160, 50, GH_ScreenRows() - 24);
            break;
        case UI_PAUSE:
            Panel("Paused");
            DrawRows(80, 160, gh_small ? 30 : 40, GH_ScreenRows() - 16);
            break;
        case UI_BAG:
            Panel("Bag");
            snprintf(buf, sizeof(buf), "HP %d/%d  Level %d  Might %d  Aim %d  Lore %d  Tough %d",
                     players[consoleplayer].health, gh_run.maxhp, gh_run.level, gh_run.might, gh_run.aim, gh_run.lore, gh_run.tough);
            Centre(gh_small ? 28 : 33, buf, C_GREY, 1);
            DrawRows(60, 200, gh_small ? 40 : 46, GH_ScreenRows() - 14);
            break;
        case UI_CONFIRM:
            Panel("Start over");
            DrawRows(80, 160, 60, GH_ScreenRows() - 24);
            break;
        case UI_AGAIN:
            Panel("Continue onward");
            Centre(gh_small ? 44 : 52, "You keep your skills and lose your gear,", C_BONE, 1);
            Centre(gh_small ? 55 : 64, "and every moon will be harder.", C_BONE, 1);
            DrawRows(90, 140, gh_small ? 80 : 94, GH_ScreenRows() - 24);
            break;
        case UI_HELP: DrawHelp(); break;
        case UI_CREDITS: DrawCredits(); break;
        case UI_LOG: DrawLog(); break;
        case UI_DEAD: DrawEnd(0); break;
        case UI_WON: DrawEnd(1); break;
        case UI_SHIP: case UI_RADIO: case UI_REFIT: case UI_RACK: case UI_CHART: case UI_LAND: DrawShip(); break;
        default: break;
    }
}

// ---------------------------------------------------------------------------
// Input

static void ToTitle(void)
{
    gamestate = GS_DEMOSCREEN;
    usergame = false;
    gameaction = ga_nothing;
    if (automapactive)
        AM_Stop();
    S_Start();
    GH_UiOpen(UI_TITLE);
}

int GH_UiCanGoBack(void)
{
    // Aboard there is always a menu: from the round of the ship and the radio, the button opens the pause.
    return s_ui != UI_NONE && s_ui != UI_TITLE && s_ui != UI_DEAD && s_ui != UI_WON && s_ui != UI_SHIP && s_ui != UI_RADIO;
}

int GH_UiHasMenu(void) { return s_ui == UI_SHIP || s_ui == UI_RADIO; }

static void Back(void)
{
    int to = s_ui == UI_AGAIN ? UI_NONE : s_ui == UI_PAUSE ? GH_Aboard() ? s_ship : UI_NONE : s_ui == UI_TESTS ? UI_SETTINGS
           : s_ui == UI_LAND ? UI_CHART : s_ui >= UI_SHIP ? UI_SHIP : s_back;
    if (gamestate == GS_DEMOSCREEN && to == UI_NONE)
        to = UI_TITLE;
    if (to == UI_SETTINGS)
        s_back = UI_TITLE;
    s_ui = to;
    s_sel = s_was[to];
    if (to == UI_SHIP)
        s_sel = GH_RadioUnheard() ? 0 : !GH_RefitDone() ? 1 : 3;
    BuildRows();
}

#define START_ABOARD 0x100      // begin as the ship leaves the first moon, for trying things out
#define START_VAULT 0x200       // or at the bottom of a vault's stairs
#define START_LAST 0x400        // or on the last moon, having lost things on the way
#define START_LASTOFF 0x800     // or up where its ships are

// A new game replaces the saved one, so ask first when there is one.
static void Begin(int mode)
{
    if (s_ui != UI_CONFIRM && GH_SaveExists())
    {
        s_start = mode;
        GH_UiOpen(UI_CONFIRM);
        return;
    }
    GH_SaveDelete();
    s_ui = UI_NONE;
    if (!(mode & (START_ABOARD | START_VAULT | START_LAST | START_LASTOFF)))
    {
        GH_BeginGame(mode, GH_PlatSeed());
        return;
    }
    GH_NewRun(mode & ~(START_ABOARD | START_VAULT | START_LAST | START_LASTOFF), GH_PlatSeed());
    if (mode & START_ABOARD)
        GH_ShipSkip();
    else if (mode & START_VAULT)
        GH_VaultSkip();
    else
        GH_LastSkip((mode & START_LASTOFF) != 0);
}

static void Choose(int id)
{
    if (s_ui == UI_RADIO && GH_RadioHurry())
        return;                     // the first tap brings the rest of the words
    S_StartSound(NULL, sfx_pistol);
    switch (id)
    {
        case ROW_BACK: Back(); break;
        case ROW_CONTINUE:
            if (GH_SaveLoad())
                s_ui = UI_NONE;
            break;
        case ROW_NEW: Begin(MODE_REACH | MODE_LIVE); break;
        case ROW_GATEHOUSE: Begin(MODE_GATEHOUSE | (s_live ? MODE_LIVE : 0)); break;
        case ROW_DESCENT: Begin(MODE_DESCENT | (s_live ? MODE_LIVE : 0)); break;
        case ROW_YES: Begin(s_start); break;
        case ROW_AWAY: s_ui = UI_NONE; GH_StartAgain(); break;
        case ROW_SHIP: Begin(MODE_REACH | MODE_LIVE | START_ABOARD); break;
        case ROW_VAULT: Begin(MODE_REACH | MODE_LIVE | START_VAULT); break;
        case ROW_LAST: Begin(MODE_REACH | MODE_LIVE | START_LAST); break;
        case ROW_LASTOFF: Begin(MODE_REACH | MODE_LIVE | START_LASTOFF); break;
        case ROW_WAKE:
            if (gh_run.over)
                GH_UiOpen(UI_WON);
            else if (GH_Aboard())
                GH_UiOpen(UI_RADIO);
            else
            {
                s_ui = UI_NONE;
                GH_DawnAgain();
            }
            break;
        case ROW_RADIO: GH_UiOpen(UI_RADIO); break;
        case ROW_REFIT: GH_UiOpen(UI_REFIT); break;
        case ROW_RACK: GH_UiOpen(UI_RACK); break;
        case ROW_CHART: GH_UiOpen(UI_CHART); break;
        case ROW_SAY0: case ROW_SAY1: GH_RadioAnswer(id - ROW_SAY0); s_sel = 0; break;
        case ROW_GOON:
            GH_RadioAnswer(-1);
            if (!GH_RadioMore())
                GH_UiOpen(UI_SHIP);
            else if (GH_RadioUnheard())
                GH_UiOpen(UI_RADIO);
            break;
        case ROW_MOON0: case ROW_MOON1:
            s_land = id - ROW_MOON0;
            GH_UiOpen(UI_LAND);
            GH_ShipLook(s_land);
            break;
        case ROW_LAND:
            s_ui = UI_NONE;
            GH_ShipLand(s_land);
            break;
        case ROW_PACE: s_live = !s_live; break;
        case ROW_SETTINGS: GH_UiOpen(UI_SETTINGS); break;
        case ROW_TESTS: GH_UiOpen(UI_TESTS); break;
        case ROW_CREDITS: GH_UiOpen(UI_CREDITS); break;
        case ROW_HELP: GH_UiOpen(UI_HELP); break;
        case ROW_LOG: GH_UiOpen(UI_LOG); break;
        case ROW_BAG: GH_UiOpen(UI_BAG); break;
        case ROW_SOUND:
            sfxVolume = sfxVolume >= 15 ? 0 : sfxVolume + 3;
            S_SetSfxVolume(sfxVolume * 8);
            GH_SaveSettings();
            break;
        case ROW_GAMMA:
            usegamma = (usegamma + 1) % 5;
            s_newpal = 1;
            GH_SaveSettings();
            break;
        case ROW_QUIT:
            GH_SaveNow();
            ToTitle();
            break;
        case ROW_TITLE:
            if (gh_run.active && !gh_run.over)
                GH_SaveNow();
            gh_run.active = 0;
            ToTitle();
            break;
        case ROW_AGAIN:
            s_ui = UI_NONE;
            GH_BeginGame(gh_run.mode, GH_PlatSeed());
            break;
        default:
            if (id >= ROW_PERK && id < ROW_PERK + NUM_PK)
            {
                if (!GH_RefitDone())
                    GH_RefitTake(id - ROW_PERK);
                s_sel = s_nrows;
            }
            else if (id >= ROW_RELIC && id < ROW_RELIC + 12)
            {
                int row = (id - ROW_RELIC) / 3, el = (id - ROW_RELIC) % 3 + 1;
                if (s_ui != UI_RACK)
                    break;
                GH_RelicWear(row, gh_run.relic[row] == el ? EL_NONE : el);
                GH_SaveNow();
            }
            else if (id >= ROW_ITEM && id < ROW_ITEM + NUM_IT)
            {
                s_ui = UI_NONE;
                GH_QueueItem(id - ROW_ITEM);
            }
            break;
    }
    BuildRows();
}

int GH_UiKey(int pressed, int key)
{
    if (s_ui == UI_NONE)
    {
        if (gamestate != GS_LEVEL || !pressed)
            return 0;
        switch (key)
        {
            case KEY_ESCAPE: case '`':
                if (automapactive)
                    return 0; // Doom closes the map with Tab; Esc below opens the menu
                GH_UiOpen(UI_PAUSE);
                return 1;
            case 'i': case 'b':
                GH_UiOpen(UI_BAG);
                s_back = UI_NONE;
                return 1;
            case 'l':
                GH_UiOpen(UI_LOG);
                s_back = UI_NONE;
                return 1;
            default:
                return 0;
        }
    }
    if (!pressed)
        return 1;
    BuildRows();
    switch (key)
    {
        case KEY_UPARROW: case 'w':
            if (s_ui == UI_LOG)
            {
                if (s_scroll < GH_LogCount() - 5)
                    s_scroll++;
            }
            else
                s_sel = (s_sel + s_nrows - 1) % s_nrows;
            break;
        case KEY_DOWNARROW: case 's':
            if (s_ui == UI_LOG)
            {
                if (s_scroll > 0)
                    s_scroll--;
            }
            else
                s_sel = (s_sel + 1) % s_nrows;
            break;
        case KEY_ENTER: case KEY_USE: case KEY_FIRE: case ' ': case 'f':
            Choose(s_rows[s_sel].id);
            break;
        case KEY_ESCAPE: case '`': case KEY_BACKSPACE:
            if (GH_UiHasMenu())
            {
                s_ship = s_ui;
                s_was[s_ui] = s_sel;
                s_ui = UI_PAUSE;
                s_sel = 0;
                BuildRows();
            }
            else if (GH_UiCanGoBack())
                Back();
            break;
        case 'i': case 'b':
            if (s_ui == UI_BAG)
                Back();
            break;
        case 'l':
            if (s_ui == UI_LOG)
                Back();
            break;
        default:
            break;
    }
    return 1;
}

void GH_UiTap(int x, int y)
{
    int i;
    if (s_ui == UI_NONE)
        return;
    BuildRows();
    if (s_ui == UI_LOG && y < s_rowy - 4)
    {
        // Top half of the log scrolls to older messages, bottom half to newer.
        s_scroll += y < GH_ScreenRows() / 2 ? 5 : -5;
        if (s_scroll > GH_LogCount() - 5) s_scroll = GH_LogCount() - 5;
        if (s_scroll < 0) s_scroll = 0;
        return;
    }
    // The radio: a tap on the words brings the rest of them, or the next message.
    if (s_ui == UI_RADIO && y < s_rowy - 3)
    {
        if (!GH_RadioHurry() && s_rows[0].id == ROW_GOON)
            Choose(ROW_GOON);
        return;
    }
    if (s_rowh <= 0 || y < s_rowy - 3 || y >= s_rowy + s_nrows * s_rowh + 3)
        return;
    i = (y - s_rowy) / s_rowh;
    if (i < 0) i = 0;
    if (i >= s_nrows) i = s_nrows - 1;
    (void)x;
    // What is fitted stays fitted: the first tap shows what it does, the second takes it.
    if (s_ui == UI_REFIT && !GH_RefitDone() && i != s_sel && s_rows[i].id != ROW_BACK)
    {
        s_sel = i;
        S_StartSound(NULL, sfx_pstop);
        BuildRows();
        return;
    }
    s_sel = i;
    Choose(s_rows[i].id);
}

void GH_UiInit(void)
{
    GH_InitRules();
    gamestate = GS_DEMOSCREEN;
    GH_LoadSettings();
    GH_UiOpen(UI_TITLE);
}
