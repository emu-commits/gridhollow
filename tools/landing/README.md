# The ship of the landing scene

Draws the ship that lands when a run on Ochre Reach begins, and writes down its flight.
The game's build never runs this: it only reads the results. Run it again when the
lander or its pad in `game/gh_outdoor.c` changes, or to change the flight.

```
bash tools/fetch-freedoom.sh                              # for build/freedoom1.wad
python3 tools/landing/landing.py build/freedoom1.wad      # numpy and Pillow; a few seconds
make
```

- **The ship** is the lander that stands in the level. Its shape and textures are read
  from `game/gh_outdoor.c`; the script adds the belly and the engines, which the pad
  hides. So when the picture is swapped for the real thing at touchdown, they match.
- **The flight** is `moment()`: where the camera and the ship are at every tic. It goes
  into `game/gh_landing.def`, which `game/gh_scene.c` plays back.
- **The pictures** (`art/landing/`) are drawn through the engine's own camera at chosen
  moments, one dot for one on the screen. `choose()` takes a new one when the ship
  would look different by about 7 dots; a smaller number is smoother and bigger.
- Fire, glow, dust and shadow are not here. The game makes them (`game/gh_scene.c`).
