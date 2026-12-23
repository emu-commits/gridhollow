# Open-air levels: what works and what doesn't

Ochre Reach (New run, third row) was built to find out how far Freedoom's art and
this engine go outdoors. December 2026.

## What the art does well
- **Rock and ground.** Dozens of tan, brown and grey rock walls and dirt floors that
  sit well together. Ground made from floor art and rock made from wall art match.
- **Machines and buildings.** Hull plates, white panels, crates, lights, hazard
  stripes, railings and wire mesh: enough for landers, habs, tanks and yards.
- **Sky, after some work.** Freedoom has a star field and a mountain ridge, but Doom's
  skies repeat every 90 degrees, which makes all four directions look alike.
  `tools/build_wad.py` builds one 1024 wide from those two pictures and a cloud floor
  (now a ringed planet), so the view tells you which way you face.

## What it lacks
- **Things to stand on the ground.** Two dead trees, one green tree, a lamp and a
  pillar. No rocks, plants, vehicles or antennas, so boulders here are little hills.
- **Creatures and people.** All of them are from a horror game. A survey crew or
  wildlife needs new sprites.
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
- **Room for big views.** The busiest view has 4,900 wall pieces, where Doom had room
  for 256. Limits on walls, floors, sprites and view spans were raised, two that were
  written past unchecked now have checks or enough room, and floors are looked up faster.
- **Roofs.** The engine can't show a roof from above, or anything under anything else:
  no overhangs, bridges, or ship on legs. An enterable building hides hills behind it,
  so it has to stand where nothing taller is behind it.

## What would improve it most
1. A small set of outdoor sprites: three rocks, two plants, an antenna, a rover.
2. Softer far textures (smaller copies of each picture for distance).
3. People and wildlife in place of demons.
4. Weather or drifting dust, drawn over the view.
