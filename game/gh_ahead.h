// Gridhollow: what was left behind before he came, and the beacons. See gh_ahead.c.
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.

#ifndef GH_AHEAD_H
#define GH_AHEAD_H

void GH_AheadLand(void);                    // a level has begun
int GH_AheadLeft(void);                     // the weapon that stands at the fifth camp (wp_*), or -1
void GH_BeaconLight(void);                  // he steps onto the beacon: it burns
void GH_ShipSign(int home);                 // on the last moon he stands before one of the two ships

#endif
