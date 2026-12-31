// Gridhollow: the ship between two moons.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - Between two moons the player is aboard: a place like any other (PLACE_SHIP), built
//   from gh_map, but nobody walks in it. The world stands still, the camera glides from
//   one corner of the cabin to the next, and the screens in gh_ui.c do the rest.
// - There is nothing to go back for. Every stop is the same short round: a call comes
//   in, one thing is fitted at the workbench, and the chart shows two moons.
// - His own weapons lie on the bench and his relics stand on the shelf: put there when
//   he comes aboard (Furnish), so they are saved like everything else.
// - The two moons hang in the sky ahead (GH_SkySpace), one to either side of the bow.
// - The run is saved after every choice. gh_run.stop says what was done at this stop.
//
// The radio
// - s_stops holds what is heard at each stop: a call from Marrow Station with two
//   answers, then two recordings. Short: five lines on the screen at most.
// - Everything odd in them has a dull reason that somebody gives for it. Keep it so.

#include <stdio.h>
#include <string.h>

#include "gh_ship.h"
#include "gh_ahead.h"
#include "gh_fall.h"
#include "gh_gen.h"
#include "gh_level.h"
#include "gh_look.h"
#include "gh_moon.h"
#include "gh_place.h"
#include "gh_relic.h"
#include "gh_rpg.h"
#include "gh_save.h"
#include "gh_scene.h"
#include "gh_sky.h"
#include "gh_turn.h"
#include "gh_ui.h"

#include "doomstat.h"
#include "gh_engine.h"
#include "p_local.h"
#include "s_sound.h"
#include "sounds.h"
#include "tables.h"

int GH_Aboard(void) { return gh_run.active && GH_MODE() == MODE_REACH && gh_run.place == PLACE_SHIP; }

// ---------------------------------------------------------------------------
// The cabin: five cells wide, six long, a window over the console ahead (north), the
// workbench to the left, the shelf to the right.

enum { X0 = 4, X1 = 8, Y0 = 3, Y1 = 8, BENCH = X0 - 1, SHELF = X1 + 1, SIDE0 = 4, SIDE1 = 6 };

static gh_cell_t *Cell(int x, int y, int floor, int ceil, int ff, int cf, int wall, int light)
{
    gh_cell_t *c = &gh_map.c[y][x];
    c->solid = 0;
    c->floor = floor;
    c->ceil = ceil;
    c->ff = ff;
    c->cf = cf;
    c->wall = wall;
    c->side = c->riser = wall;
    c->light = light;
    return c;
}

void GH_ShipLevel(void)
{
    int x, y;
    GH_MapClear(14, 14);
    gh_map.sky = SKY_SPACE;
    gh_map.door_tex = TX_DOOR3;
    gh_map.frame_tex = TX_METAL2;
    gh_map.step_tex = TX_AQPANL05;

    for (y = Y0; y <= Y1; y++)
        for (x = X0; x <= X1; x++)
        {
            int edge = x == X0 || x == X1;
            Cell(x, y, 0, edge ? 112 : 128, edge ? FL_AQF026 : FL_AQF068, FL_CEIL5_1, TX_AQPANL04, 176 - (y < 5 ? 16 : 0));
        }
    for (y = Y0 + 1; y < Y1; y += 2)
        Cell(6, y, 0, 128, FL_AQF068, FL_TLITE6_5, TX_AQPANL04, 208);
    // The console under the window, the window, and what is outside.
    for (x = X0 + 1; x < X1; x++)
    {
        Cell(x, Y1, 34, 128, FL_FLAT4, FL_CEIL5_1, TX_COMPWERC, 208);
        Cell(x, Y1 + 1, 44, 116, FL_FLAT23, FL_FLAT23, TX_AQPANL05, 176);
        Cell(x, Y1 + 2, -200, 400, FL_F_SKY1, FL_F_SKY1, TX_AQPANL05, 255);
    }
    // To either side of it: the radio set, and a rack of machines.
    gh_map.c[Y1][X0].solid = gh_map.c[Y1][X1].solid = 1;
    gh_map.c[Y1][X0].wall = TX_AQCOMP01;
    gh_map.c[Y1][X1].wall = TX_COMPWERC;
    gh_map.c[Y1 - 1][X0].light = 216;
    gh_map.c[Y1 - 1][X1].light = 208;
    gh_map.c[Y0 - 1][6].wall = TX_SPCDOOR3;
    // The bench on the left, the shelf on the right.
    for (y = SIDE0; y <= SIDE1; y++)
    {
        Cell(BENCH, y, 30, 92, FL_FLAT23, FL_TLITE6_4, TX_COMPWERF, 208);
        Cell(SHELF, y, 38, 92, FL_FLAT4, FL_CEIL5_1, TX_STONE2, 176);
        gh_map.c[y][BENCH].side = gh_map.c[y][SHELF].side = TX_AQPANL05;
    }
    gh_map.c[SIDE0 - 1][X1].wall = gh_map.c[SIDE0 - 1][X0].wall = TX_COMPWERF;

    // He himself is out of the picture: the scenes' camera looks for him.
    Cell(11, 1, 0, 96, FL_AQF026, FL_CEIL5_1, TX_AQPANL05, 128);
    gh_map.startx = gh_map.exitx = 11;
    gh_map.starty = gh_map.exity = 1;
    GH_MapAddThing(11, 1, 1, 90);
}

static player_t *Pl(void) { return &players[consoleplayer]; }

static void Stand(float x, float y, int type)
{
    mobj_t *mo = P_SpawnMobj((int)(x * GH_CELL * FRACUNIT), (int)(y * GH_CELL * FRACUNIT), ONFLOORZ, type);
    mo->angle = 0;
}

// What he owns, laid out.
static void Furnish(void)
{
    static const struct { signed char wp; short type; } arms[] = {
        { wp_eye, MT_WEYE }, { wp_skull, MT_WSKS }, { wp_scepter, MT_WBLS }, { wp_crossbow, MT_WBOW }, { wp_missile, MT_MISC27 },
        { wp_plasma, MT_MISC28 }, { wp_brand, MT_WBRN }, { wp_blade, MT_WBLD }, { wp_wand, MT_WGWN }, { wp_chaingun, MT_CHAINGUN },
        { wp_shotgun, MT_SHOTGUN }, { wp_staff, MT_WSTF }, { wp_chainsaw, MT_MISC26 }, { wp_pistol, MT_GUN },
    };
    static const short relics[12] = {
        MT_RELICSF, MT_RELICSI, MT_RELICSB, MT_RELICKF, MT_RELICKI, MT_RELICKB, MT_RELICHF, MT_RELICHI, MT_RELICHB, MT_RELICF, MT_RELICI, MT_RELICB,
    };
    int i, k, n = 0;
    for (i = 0; i < (int)(sizeof(arms) / sizeof(arms[0])) && n < 3; i++)
        if (Pl()->weaponowned[arms[i].wp])
            Stand(BENCH + 0.55f, SIDE0 + 0.45f + 1.05f * n++, arms[i].type);
    // On the shelf the four he came with, or what he has.
    for (i = n = 0; i < NUM_RL; i++)
        n += gh_run.relic[i] != 0;
    for (i = 0, k = 0; i < NUM_RL; i++)
        if (gh_run.relic[i])
            Stand(SHELF + 0.5f, SIDE1 + 0.62f - (n > 1 ? 2.25f * k++ / (n - 1) : 1.1f), relics[i * 3 + gh_run.relic[i] - 1]);
}

// ---------------------------------------------------------------------------
// The radio

typedef struct { const char *from, *text; } word_t;
typedef struct
{
    const char *call, *say[2], *back[2];
    word_t tape[2];
} stop_t;

#define MARROW "Marrow Station"
#define SURVEY "Survey log"
#define BEACON "Beacon log"

static const stop_t s_stops[GH_GAME_MOONS - 1] = {
    {
        "Salvage nine, this is Marrow Station. Your beacon is lit. That's one of seven, and nobody here had money on it. "
        "The odd part: the next one came on an hour before yours.",
        { "Who lit it?", "Who are you?" },
        { "I don't know. You're the only ship I have out there. Your landing call did come in twice today, nine hours apart. "
          "Old relay. It does that.",
          "Oda. I run the night desk. There's no day desk. Light all seven and the lanes open again, and I get to go home." },
        { { SURVEY ", day 212", "Seven of us came out, one to a moon. Under each one we found the same stone room, cut by the same hand. "
            "Three things on three plinths. Take one and the others turn to dust." },
          { BEACON ", the last moon", "One landing on record. Second entry removed as a fault. Lit by hand. "
            "Heart rate at the switch: 118." } },
    }, {
        "That's two. And again there's one burning ahead of you. Somebody is one moon in front, nine, and they aren't talking to me. "
        "Did you see anyone down there?",
        { "A camp. Still warm.", "Nobody." },
        { "Then they're close. I've called every hour on every channel. Either their set is broken or they don't care for my voice.",
          "Keep an eye out. I don't like a person who won't pick up." },
        { { SURVEY ", day 230", "The rooms under the moons aren't where we left them. We draw a map at night, and in the morning "
            "the map is wrong. We've stopped drawing maps." },
          { BEACON ", the last moon", "Lit by hand. Heart rate at the switch: 118. Same as the last. Sensor due for service." } },
    }, {
        "Three. I went back through the old recordings for you. There's one nobody signed, a day old, on the salvage channel. "
        "I put it in your tray.",
        { "What does it say?", "Is it them?" },
        { "Not much. A tired voice and a bad line. Play it yourself.",
          "Could be. Could be anyone. There are twelve channels for a thousand ships." },
        { { "Unsigned, one day old", "Down on %s. Cold camp, warm ship. I'll light it and go on. If somebody comes after me: "
            "the cave is worth the walk. No trouble so far." },
          { SURVEY ", day 251", "Only four of us still answer. The other three are down on their moons. We can see their lamps "
            "from up here. They go round and round." } },
    }, {
        "Four. Your suit camera caught a body by that camp. I ran the name. It's the seventh. That's the whole survey, "
        "nine, and they've been dead for eleven years. So it isn't one of them ahead of you.",
        { "Then who is it?", "Did you know them?" },
        { "I asked the registry. The registry says there's nobody out there. It also says I retired in spring.",
          "One of them. She owed me a coat. Go on, nine. Finish it, and we can all stop looking up there." },
        { { SURVEY ", last entry", "Don't come for us. If you light one, light them all. Half of it is worse than none. "
            "We lit three." },
          { BEACON ", the last moon", "Lit by hand, at night. Whoever it was stood at the switch for eleven minutes first." } },
    }, {
        "Five. Your landing camera caught boot prints by the pad, going away from it. I had them compared. "
        "Your make. Your size.",
        { "And?", "How old were they?" },
        { "And it's a common boot. I'm wearing a pair.",
          "Nine hours, says the camera. The camera also says it's 1970." },
        { { "Unsigned, today", "Lit it. I keep thinking I hear a ship come down behind me. I looked back twice. "
            "If it's you: keep up." },
          { BEACON ", the last moon", "Lit by hand. Heart rate at the switch: 96. Getting used to it, it seems." } },
    }, {
        "Six. And the last one is dark. First time since you started. They're down there, and they haven't lit it. "
        "Hurt, maybe. Or waiting.",
        { "Waiting for what?", "I'm going down." },
        { "Company, I'd say. It's been a long way to go alone. Be kind when you get there.",
          "I know you are. I'll leave the channel open. I'll be here." },
        { { "Unsigned, now", "A fire. Wind. Somebody breathing. It goes on for forty seconds, and then they put out the fire." },
          { SURVEY ", day 1", "Seven moons, seven beacons. Oda says we'll be home before the coffee runs out." } },
    },
};

// After he fell under a beacon: he comes to in his bunk.
// For whoever never fell: there is less to hear about the last one.
static const stop_t s_alone = {
    "Six. And the last one is dark. First time since you started. No landing call, no lamp, nothing on the camera. "
    "I don't think there's anybody down there, nine.",
    { "Then who lit the others?", "I'm going down." },
    { "They were lit when I looked. Old relays, maybe. I'd stopped asking. It'll have to be you, this time.",
      "I know you are. I'll leave the channel open. I'll be here." },
    { { BEACON ", the last moon", "No landing on record. Lamp in order, never used. Somebody has stacked wood by the door." },
      { SURVEY ", day 1", "Seven moons, seven beacons. Oda says we'll be home before the coffee runs out." } },
};
// And the first call, when he has heard it before.
static const char s_again[] = "Salvage nine, this is Marrow Station. Your beacon is lit. That's one of seven. Have we done this before? "
    "It's the night desk. After a while it all sounds the same. The next one came on an hour before yours.";

static const char *const s_fall[2] = {
    "There you are. I lost you for nine hours. Its beacon is lit, but not by you, as far as I can hear. Then your ship "
    "came up by itself, with you in the bunk and the hatch still sealed. I've given up arguing with ships.",
    "Nine hours again, to the minute. It fetched you, and there's a light burning down there. Sit down for a moment, nine. "
    "Count what you still have.",
};
static const char *const s_fallsay[2] = { "I was down there.", "Everything is gone." };
static const char *const s_fallback[2] = {
    "I know. I heard some of it. Eat something.",
    "You're not. I've put it down as a fair trade. Go on to the next one.",
};

enum { P_FALL, P_CALL, P_NOTE, P_TAPE1, P_TAPE2, P_NONE };
#define SAID_NOTE (1 << 30)     // gh_run.said: the word about relics
#define FELL(stop) ((stop) >> 8 & 255)
#define REFIT_AT 16             // gh_run.stop: what was fitted, plus one

static int s_part = P_NONE, s_answer = -1, s_shown;
static char s_text[320], s_from[48];
static int s_all;               // all of them again, from the start

static int StopNo(void)
{
    int n = gh_run.moon - 1;
    return n < 0 ? 0 : n > GH_GAME_MOONS - 2 ? GH_GAME_MOONS - 2 : n;
}

static const stop_t *Stop(void)
{
    return StopNo() == GH_GAME_MOONS - 2 && !GH_Ahead() ? &s_alone : &s_stops[StopNo()];
}

static int Owns(void)
{
    int i, n = 0;
    for (i = 0; i < 12; i++)
        n += gh_run.rack[i] > 0;
    return n;
}

static int Waits(int part)
{
    if (part == P_FALL)
        return gh_run.falls != FELL(gh_run.stop);
    if (part == P_NOTE && ((gh_run.said & SAID_NOTE) || (StopNo() > 0 && !Owns())))
        return 0;
    return !(gh_run.stop >> part & 1);
}

int GH_RadioUnheard(void)
{
    int i, n = 0;
    for (i = 0; i < P_NONE; i++)
        n += Waits(i);
    return n;
}

static void Load(int part)
{
    const stop_t *s = Stop();
    const char *text = "", *from = MARROW;
    s_part = part;
    s_answer = -1;
    s_shown = 0;
    switch (part)
    {
        case P_FALL: text = s_fall[gh_run.falls > 1]; break;
        case P_CALL: text = gh_run.cycle && StopNo() == 0 ? s_again : s->call; break;
        case P_NOTE:
            text = Owns() ? "One more thing. I looked at the scan of what you brought up. It's older than the moon it was under. "
                            "Wear it if it helps. Your suit will carry four, if no two do the same work."
                          : "One more thing. There was a cave down there, and you went past it. Fair enough. But there's one under "
                            "every moon, and what's in them helps.";
            break;
        case P_TAPE1: case P_TAPE2:
            from = s->tape[part - P_TAPE1].from;
            text = s->tape[part - P_TAPE1].text;
            break;
    }
    snprintf(s_from, sizeof(s_from), "%s", from);
    snprintf(s_text, sizeof(s_text), text, gh_moons[gh_run.look].name);
    S_StartSound(NULL, sfx_ghcall);
}

void GH_RadioOpen(void)
{
    int i;
    for (i = 0; i < P_NONE; i++)
        if (Waits(i))
        {
            s_all = 0;
            Load(i);
            return;
        }
    s_all = 1;
    Load(P_CALL);
}

const char *GH_RadioFrom(void) { return s_from; }
const char *GH_RadioText(void) { return s_text; }
int GH_RadioShown(void) { return s_shown; }

const char *GH_RadioReply(int n)
{
    if (s_answer >= 0 || (s_part != P_CALL && s_part != P_FALL))
        return NULL;
    return s_part == P_FALL ? s_fallsay[n] : Stop()->say[n];
}

int GH_RadioHurry(void)
{
    int n = strlen(s_text);
    if (s_shown >= n)
        return 0;
    s_shown = n;
    return 1;
}

static void Keep(void) { GH_SaveNow(); }

void GH_RadioAnswer(int n)
{
    if (s_part == P_FALL)
        gh_run.stop = (gh_run.stop & ~(255 << 8)) | (gh_run.falls & 255) << 8;
    else if (s_part != P_NONE)
        gh_run.stop |= 1 << s_part;
    if (s_part == P_NOTE)
        gh_run.said |= SAID_NOTE;
    if (n >= 0)
    {
        if (s_part == P_CALL)
            gh_run.said |= 1 << (StopNo() * 2 + n);
        s_answer = n;
        snprintf(s_text, sizeof(s_text), "%s", s_part == P_FALL ? s_fallback[n] : Stop()->back[n]);
        s_shown = 0;
    }
    Keep();
}

int GH_RadioMore(void)
{
    if (!s_all)
        return GH_RadioUnheard() > 0;
    // Once more through all of them; the last one ends it.
    if (s_part == P_CALL || s_part == P_TAPE1)
    {
        Load(s_part == P_CALL ? P_TAPE1 : P_TAPE2);
        return 1;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// The workbench

int GH_RefitDone(void) { return gh_run.stop >> REFIT_AT & 255; }

int GH_RefitOffer(int n)
{
    // Two of the three suit what he is best at, while there are any left that do.
    static const signed char suits[NUM_PK] = {
        [PK_FUSE] = SK_LORE, [PK_POCKETS] = SK_AIM, [PK_HEART] = SK_TOUGH, [PK_MAGNET] = SK_AIM, [PK_HEAVY] = SK_MIGHT,
        [PK_FIRST] = SK_AIM, [PK_PLATE] = SK_TOUGH, [PK_KIT] = SK_MIGHT,
    };
    int left[NUM_PK], c = 0, k = 0, best = GH_BestSkill(), i, before = GH_RefitDone() ? 1 << (GH_RefitDone() - 1) : 0;
    unsigned int r = gh_run.seed * 1597334677u ^ (unsigned)gh_run.moon * 3812015801u;
    for (i = 0; i < NUM_PK; i++)
        if (!((gh_run.perks & ~before) >> i & 1))
            left[c++] = i;
    for (i = c - 1; i > 0; i--)
    {
        int j, t = left[i];
        r = r * 1664525u + 1013904223u;
        j = (r >> 12) % (unsigned)(i + 1);
        left[i] = left[j];
        left[j] = t;
    }
    for (i = 0; i < c && k < 2; i++)
        if (before ? before == 1 << left[i] : suits[left[i]] == best)
        {
            int t = left[i];
            left[i] = left[k];
            left[k++] = t;
        }
    return n < c && n < 3 ? left[n] : -1;
}

void GH_RefitTake(int pk)
{
    if (GH_RefitDone())
        return;
    GH_TakePerk(pk);
    gh_run.stop |= (pk + 1) << REFIT_AT;
    S_StartSound(NULL, sfx_wpnup);
    Keep();
}

// ---------------------------------------------------------------------------
// The camera

typedef struct { float x, y, z, angle, rows; } pose_t;
enum { AT_HOME, AT_RADIO, AT_BENCH, AT_SHELF, AT_CHART, AT_LEFT, AT_RIGHT, AT_LEFTIN, AT_RIGHTIN };
#define GH_CHART_ANGLE (GH_CHART_COL * 360 / 1024.0f)

static const pose_t s_poses[] = {
    [AT_HOME]    = { 6.5f, 4.3f, 68, 90, -26 },
    [AT_RADIO]   = { 5.35f, 6.55f, 62, 124, -20 },
    [AT_BENCH]   = { 6.9f, 5.5f, 66, 180, -34 },
    [AT_SHELF]   = { 6.1f, 5.5f, 68, 0, -34 },
    [AT_CHART]   = { 6.5f, 7.9f, 76, 90, -30 },
    [AT_LEFT]    = { 6.5f, 7.9f, 76, 90 + 0.62f * GH_CHART_ANGLE, -30 },
    [AT_RIGHT]   = { 6.5f, 7.9f, 76, 90 - 0.62f * GH_CHART_ANGLE, -30 },
    [AT_LEFTIN]  = { 6.4f, 8.6f, 78, 90 + GH_CHART_ANGLE, -30 },
    [AT_RIGHTIN] = { 6.6f, 8.6f, 78, 90 - GH_CHART_ANGLE, -30 },
};
#define GLIDE 22

static int s_at = -1, s_t = GLIDE, s_side = -1, s_in, s_lent;
static pose_t s_from_pose, s_now;

void GH_ShipLook(int side)
{
    s_in = side == 2;
    if (!s_in)
        s_side = side;
}

static int Wanted(void)
{
    switch (GH_UiScreen())
    {
        case UI_RADIO: return AT_RADIO;
        case UI_REFIT: return AT_BENCH;
        case UI_RACK: return AT_SHELF;
        case UI_CHART: return s_side < 0 ? AT_CHART : s_side ? AT_RIGHT : AT_LEFT;
        case UI_LAND: return s_side > 0 ? AT_RIGHTIN : AT_LEFTIN;
        case UI_SHIP: return AT_HOME;
        default: return s_at < 0 ? AT_HOME : s_at;      // a menu on top of it all
    }
}

static float Between(float a, float b, float t) { return a + (b - a) * t; }

static void Glide(void)
{
    int want = Wanted();
    const pose_t *to = &s_poses[want];
    float t;
    if (want != s_at)
    {
        s_from_pose = s_now;
        s_t = s_at < 0 ? GLIDE : 0;     // the first look is simply there
        s_at = want;
    }
    if (s_t < GLIDE)
        s_t++;
    t = s_t / (float)GLIDE;
    t = t * t * (3 - 2 * t);
    s_now.x = Between(s_from_pose.x, to->x, t);
    s_now.y = Between(s_from_pose.y, to->y, t);
    s_now.z = Between(s_from_pose.z, to->z, t);
    s_now.angle = Between(s_from_pose.angle, to->angle, t);
    s_now.rows = Between(s_from_pose.rows, to->rows, t);
    gh_cam.on = 1;
    gh_cam.gun = 0;
    gh_cam.x = (int)(s_now.x * GH_CELL * FRACUNIT);
    gh_cam.y = (int)(s_now.y * GH_CELL * FRACUNIT);
    gh_cam.z = (int)(s_now.z * FRACUNIT);
    gh_cam.angle = (unsigned int)(int)(s_now.angle * 65536 / 360) << 16;
    gh_look_yaw = 0;
    gh_look_rows = (int)s_now.rows * (gh_small ? 17 : 20) / 20;
}

// ---------------------------------------------------------------------------

// About what six moons leave a man with.
static void LendMore(int fell)
{
    static const signed char arms[] = { wp_crossbow, wp_scepter }, worn[] = { RL_STRIKE * 3 + EL_FROST - 1, RL_KILL * 3 + EL_FIRE - 1, RL_HURT * 3 + EL_BLOOD - 1 };
    int i;
    s_lent = 0;
    gh_run.level = 18;
    gh_run.aim = gh_run.lore = 10;
    gh_run.might = 4;
    gh_run.tough = 9;
    gh_run.maxhp = 230;
    Pl()->weaponowned[wp_pistol] = false;
    for (i = 0; i < 2; i++)
        Pl()->weaponowned[(int)arms[i]] = true;
    for (i = 0; i < NUMAMMO; i++)
        Pl()->ammo[i] = Pl()->maxammo[i] * 3 / 4;
    Pl()->armorpoints = Pl()->armortype = 0;
    gh_run.bag[IT_MEDKIT] = 2;
    for (i = 0; i < 3; i++)
    {
        gh_run.rack[(int)worn[i]] = 1;
        GH_RelicWear(worn[i] / 3, worn[i] % 3 + 1);
    }
    if (fell)
    {
        gh_run.deaths = 2;
        gh_run.lost[RL_MOVE * 3 + EL_FIRE - 1] = gh_run.lost[RL_STRIKE * 3 + EL_BLOOD - 1] = 1;
    }
    Pl()->health = Pl()->mo->health = gh_run.maxhp;
    Pl()->pendingweapon = wp_nochange;
    Pl()->readyweapon = wp_crossbow;
    P_SetupPsprites(Pl());
}

static void Lend(void)
{
    static const signed char arms[] = { wp_crossbow, wp_blade };
    int i;
    if (s_lent > 1)
    {
        LendMore(s_lent == 2);
        return;
    }
    s_lent = 0;
    while (gh_run.level < 8)
        GH_GiveXp(GH_XpFor(gh_run.level) - gh_run.xp);
    GH_SpendPoints();
    Pl()->weaponowned[wp_pistol] = false;
    for (i = 0; i < (int)sizeof(arms); i++)
        Pl()->weaponowned[(int)arms[i]] = true;
    gh_run.aim = 5;                             // about what the first moon teaches
    gh_run.lore = gh_run.might = gh_run.tough = 4;
    gh_run.maxhp += 8;
    for (i = 0; i < NUMAMMO; i++)
        Pl()->ammo[i] = Pl()->maxammo[i] / 3;
    Pl()->armorpoints = 60;
    Pl()->armortype = 1;
    gh_run.bag[IT_MEDKIT] = 2;
    gh_run.rack[RL_MOVE * 3 + EL_FIRE - 1] = 1;
    GH_RelicWear(RL_MOVE, EL_FIRE);
    Pl()->health = Pl()->mo->health = gh_run.maxhp;
    Pl()->pendingweapon = wp_nochange;
    Pl()->readyweapon = wp_crossbow;
    P_SetupPsprites(Pl());
}

void GH_ShipLend(void)
{
    if (s_lent)
        Lend();
}

void GH_VaultSkip(void)
{
    gh_run.moon = 1;
    gh_run.look = GH_MoonOffer(gh_run.seed >> 3 & 1);
    gh_run.been |= 1 << gh_run.look;
    gh_run.offer = GH_RelicOffer(gh_run.seed >> 3 & 1);
    GH_FallLand();
    gh_run.place = PLACE_VAULT;
    s_lent = 1;
}

void GH_LastSkip(int alone)
{
    gh_run.moon = GH_GAME_MOONS - 1;
    gh_run.look = MOON_NIGHT;
    gh_run.been = (1 << NUM_MOONS) - 1;
    gh_run.camp = (1 << (GH_GAME_MOONS - 1)) - 1;
    gh_run.offer = GH_RelicOffer(0);
    gh_run.deaths = alone ? 0 : 2;          // before the ground is made: who is at the end of it hangs on that
    GH_FallLand();
    s_lent = alone ? 3 : 2;
    GH_SceneArm();
}

void GH_ShipSkip(void)
{
    gh_run.turns = 1;
    s_lent = 1;                 // the gear is handed over aboard
    GH_SceneArmLeave();
}

void GH_ShipTic(void)
{
    if (s_at < 0)
    {
        // Aboard, or back from a saved game. The first of it: put his things out.
        if (s_lent)
            Lend();
        if (!(gh_run.stop & 1 << 7))
        {
            gh_run.stop |= 1 << 7;
            Furnish();
        }
        s_part = P_NONE;
        s_side = -1;
        s_in = 0;
        Keep();
        if (GH_UiScreen() == UI_NONE)
            GH_UiOpen(Waits(P_FALL) || Waits(P_CALL) ? UI_RADIO : UI_SHIP);
    }
    else if (GH_UiScreen() == UI_NONE)
        GH_UiOpen(UI_SHIP);
    if (GH_UiScreen() == UI_RADIO && s_t >= GLIDE && s_text[s_shown])
        s_shown += s_text[s_shown + 1] ? 2 : 1;
    Glide();
}

int GH_ShipBusy(void)
{
    return s_at < 0 || Wanted() != s_at || s_t < GLIDE || (GH_UiScreen() == UI_RADIO && s_text[s_shown]);
}

void GH_ShipForget(void)
{
    s_at = -1;
    s_t = GLIDE;
    if (GH_Aboard() || gh_cam.on)
        gh_cam.on = 0;
}

void GH_ShipLand(int which)
{
    int look = GH_MoonOffer(which);
    if (look < 0)
        return;
    gh_run.offer = GH_RelicOffer(which);
    Keep();
    GH_LandOn(look);
}
