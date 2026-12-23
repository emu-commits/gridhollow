# Credits and licenses

Gridhollow is free software under the GNU General Public License, version 2
(see `LICENSE`).

## Engine
- `engine/` is a copy of the portable core of **doomgeneric** by ozkl
  (https://github.com/ozkl/doomgeneric), upstream commit recorded in
  `engine/UPSTREAM_COMMIT`. doomgeneric is based on Chocolate Doom and the
  original Doom source code released by id Software under the GPL.
  Individual file headers keep their original copyright notices.
- `platform/web/gh_web.c` is new code derived from doomgeneric's Emscripten port.

## Game data
- `gridhollow.wad` holds graphics and sounds from **Freedoom: Phase 1** 0.13.0
  (https://freedoom.github.io/), BSD-3-Clause. Freedoom is downloaded at build
  time by `tools/fetch-freedoom.sh`, checked against a pinned SHA-256, and
  `tools/build_wad.py` copies out the parts the game uses together with
  Freedoom's license text (lump `COPYING`). Neither is stored in this repository.
- Levels, rules, screens and the 5x7 font are Gridhollow's own.
- Gridhollow does not use or distribute any of id Software's commercial game
  data, and is not affiliated with or endorsed by id Software or ZeniMax.
