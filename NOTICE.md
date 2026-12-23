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
- The prototype boots **Freedoom: Phase 1** 0.13.0 (https://freedoom.github.io/),
  BSD-3-Clause. It is downloaded at build time by `tools/fetch-freedoom.sh` and
  checked against a pinned SHA-256; it is not stored in this repository.
- Gridhollow does not use or distribute any of id Software's commercial game
  data, and is not affiliated with or endorsed by id Software or ZeniMax.
