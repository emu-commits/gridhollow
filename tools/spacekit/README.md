# From 3D models to sprites

Turns models of the **Ultimate Space Kit** into the sprites in `art/spacekit/`. The
game's build never runs this: it only reads the finished pictures. Run it to change a
piece, its colours or its size, or to add another.

## Where the models come from
- The kit is by **Quaternius** and is in the public domain (CC0):
  https://quaternius.com/packs/ultimatespacekit.html
- The files used here were taken from a fan-made showcase,
  https://github.com/trebeljahr/quaternius-showcase, folder `ultimate_space_pack` at
  commit `e47a86cdc6a7c57ea8c8e515602953da2e24c50e`, whose `LICENSES.md` lists the kit as
  CC0-1.0. Each model used was compared by eye with the author's own picture of the kit
  or its page on https://poly.pizza (December 2026), and they match.
- The models themselves are not in this repository. The originals from the author's page
  work too, and need no unpacking.

## Running it
```
npm install draco3dgltf                                   # only for packed files
node tools/spacekit/undraco.js PACKED_DIR KIT_DIR         # only for packed files
bash tools/fetch-freedoom.sh                              # for build/freedoom1.wad
python3 tools/spacekit/render.py KIT_DIR build/freedoom1.wad art/spacekit [PIECE ...]
make
```
It needs Python with numpy and Pillow. Install `draco3dgltf` outside the repository.

## Keeping it grown-up
The kit is clean, bright and toy-like, and Gridhollow is not. `pieces.py` lists each
piece with the paint, dirt and size it gets; `render.py` does the rest:
- every colour is swapped for a muted one,
- the shapes are wrapped in Freedoom's own rock and metal pictures, so they share the
  grain of what they stand among,
- rust, scratches, rain streaks, chipped edges, and dust climbing from the ground,
- one hard light with real shadows, dark creases, and the game's own colours only.

It can't rescue a shape. Left out for looking like toys: the animal crew and their
ships, the round-eyed creatures, the curly, blob and ball-topped trees and plants, the
glossy planets and most pickups. The mech is used without its animal pilot (a sensor
sits there instead), and a dead surveyor wears a closed helmet. Standing, the suits are
too squat to pass for people.

## Adding a piece
1. Describe it in `pieces.py` under a four-letter sprite name, and render it.
2. Give it a line in `game/gh_things.def` (a prop is one line; numbers 9100 up).
3. Stand it somewhere, for instance `Leavings()` in `game/gh_outdoor.c`.
4. Look at it in the game from several sides. `make check` refuses one that stands on
   rock too steep to walk.

Each view of a piece costs 1 to 7 KB of download. Turn a piece only if its sides
differ: a rock needs one view, a rover five (the engine mirrors the other three).
