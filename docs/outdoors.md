# Open-air levels: what works and what doesn't

Ochre Reach, where a new game starts, was built to find out how far Freedoom's art and
this engine go outdoors. December 2026.

## What the art does well
- **Rock and ground.** Dozens of tan, brown and grey rock walls and dirt floors that
  sit well together. Ground made from floor art and rock made from wall art match.
- **Machines and buildings.** Hull plates, white panels, crates, lights, hazard
  stripes, railings and wire mesh: enough for landers, habs, tanks and yards.
- **Sky, after some work.** Freedoom has a star field and a mountain ridge, but Doom's
  skies repeat every 90 degrees, which makes all four directions look alike.
  `tools/build_wad.py` builds one 1024 wide from those two pictures and a cloud floor
  (now a ringed planet), so the view tells you which way you face. Another 64 rows of
  plain stars sit on top for looking up; other skies are mirrored there.

## What it lacked, and now has
- **Things to stand on the ground.** Freedoom has two dead trees, a green one, a lamp
  and a pillar. Seventeen pieces of the Ultimate Space Kit now fill the gap: rovers, a
  dish, a mast, solar panels, a dome, a round hab, crates, five rocks, stone columns,
  dry plants and a dead surveyor (`tools/spacekit/README.md`).
- **Something that isn't a demon.** One walking machine, from the same kit.

## What it still lacks
- **People and wildlife.** The kit's are cartoon animals, so they were left out. Blasphemer's
  imp, serpent, fiend and horned demon stand out better on open sand than Freedoom's do, but
  they are demons all the same. Laestermaul's ratmen come closest to people who live here.
- **Water.** One deep blue floor, no shore or foam.
- **Far-off detail.** Rough textures shimmer and flicker at a distance, because the
  engine always draws them at full detail.

## What the engine needed
- **Slopes.** Only flat floors exist. A rise is spread over steps of 8 units, with the
  ground's own picture on the step fronts, which reads as a slope.
- **Rounded corners.** The builder now cuts corners at 45 degrees, so rock and
  shorelines stop looking like stacked boxes. Long straight cliffs still do.
- **Sun and shadow.** Shadows are worked out once, when the level is built. They do
  more for the look than any texture.
- **Room for big views.** The busiest view has 5,500 wall pieces, where Doom had room
  for 256. Limits on walls, floors, sprites and view spans were raised, two that were
  written past unchecked now have checks or enough room, and floors are looked up faster.
- **Roofs.** The engine can't show a roof from above, or anything under anything else:
  no overhangs, bridges, or ship on legs. An enterable building hides hills behind it,
  so it has to stand where nothing taller is behind it.

## How the props work
- A prop is a flat picture with one to five drawn views. It turns in steps of 45 degrees
  as you walk round it, and it stops you but not a bullet, as Doom's own lamps do.
- It takes up one cell. The dome and the hab are wider than that, so each stands on a
  raised slab of three by three cells that nobody can climb.
- `gh_cell_t.stands` gives a prop's height, so it throws a shadow when the level is built.
- Rocks and plants are scattered from the level's own numbers, the same on every visit,
  and never where they would shut a path (`make check` walks them all).
- The engine draws at most 256 sprites in a view. The busiest view here has about 195.
  Each sprite is checked against every wall piece that may hide it, so
  `engine/r_things.c` keeps a short list of those.

## Moons the game draws itself
- Ochre Reach is made by hand. The other six come from `game/gh_moon.c`: fourteen clearings
  and the ways between them, then rock, pools or open ground in what is left.
- **A sky of their own.** `game/gh_sky.c` paints one 1024 wide when the level is built: haze,
  stars, two ridges cut from the moon's own rock, and another moon with real craters and
  seas. It costs no download and the same code draws the globes seen from the ship.
- **Colour comes from the ground.** Freedoom has bone, ash, salt, moss, rust and slate among
  its floors. Rock walls that match them were harder to find than ground.
- **The rim has to be high.** Where the ground comes near the edge of the map, low rock shows
  that there is nothing behind it.
- **Brown rocks** from the Space Kit look wrong on grey ground, so Palefield has only rock
  built from the ground up.

## What would improve it most
1. Softer far textures (smaller copies of each picture for distance).
2. People and wildlife in place of demons.
3. Weather or drifting dust, drawn over the view.
