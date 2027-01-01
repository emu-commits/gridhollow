# Ochre Wake

**Ochre Wake** is an open-source action RPG built on the original Doom engine, by way of
[doomgeneric](https://github.com/ozkl/doomgeneric). It began under the code name Gridhollow, which
the repository, the web address and the source files keep.
You run and gun in real time with two thumbs, the world freezes the moment
you lift them, and the whole thing runs in a phone browser from GitHub Pages.

**Play the prototype:** https://emu-commits.github.io/gridhollow/

![The title screen: a figure on an ochre moon, the next moon ahead with one vault lit](docs/screenshots/title.png)

![The gatehouse](docs/screenshots/gatehouse.png)

![Four fights on Ochre Reach: crossbow, crystal scepter, fire wand and bladed staff against an imp, a horned demon, a fiend and a serpent](docs/screenshots/blasphemer.png)

![Four more on Ochre Reach: the jagged blade against an orc, the burning blade against a ratman, the skull staff's orb, and the eye staff against the witch by the pond](docs/screenshots/lastermaul.png)

![The crater cave: the sump, the hall, the three relics, and the cinder lamp at work among the outpost's guards](docs/screenshots/crater-cave.png)

![The twelve relics: three each for when you strike, when you kill, when you are hit and as you move](docs/screenshots/relics.png)

![Six floors of the Descent](docs/screenshots/descent.png)

![Ochre Reach: the open ground, the outpost with its hauler and dish, the crater, a rover and a walking machine, the round hab and the pond](docs/screenshots/ochre-reach.png)

![The landing on Ochre Reach: a spark among the stars, the ship braking, dust on the pad, and the view as you step out](docs/screenshots/landing.png)

![Leaving Ochre Reach: engines, dust, the climb, and the moon falling away behind](docs/screenshots/leaving.png)

![Aboard the ship: a call from Marrow Station, the workbench, the relic shelf, and two moons on the chart](docs/screenshots/aboard.png)

![The other six moons: Palefield, Cinder Fall, Saltmere, Verdigris, Shipfall and Nightglass](docs/screenshots/moons.png)

![A deep vault: the light over its stairs, the keeper, its fire along the ground, and boot prints leading on from where you fell](docs/screenshots/deep-vault.png)

![Six keepers in their halls, one for each moon before the last](docs/screenshots/keepers.png)

## The game so far
- **Seven moons.** A game begins on Ochre Reach and goes on from moon to moon until seven beacons
  burn. A light stands over each moon's vault. The beacon is at the bottom, behind the vault's
  keeper: step on its red pad and it burns, and a stair opens that leads up to the ship. Seven surveyors
  went out here eleven years ago and fell silent; somebody has lit their beacons again, and
  there is a camp on the way to every vault. After the last one you can fly home, or go on:
  all seven moons once more, and harder.
- **The beginning** ([game/gh_dawn.c](game/gh_dawn.c)). A new game opens with a fight that can't
  be won. It takes a minute, costs you what you landed with and counts for nothing else.
- **Full speed** ([game/gh_live.c](game/gh_live.c)), the way a new game plays.
  Doom's own movement and monsters, on twin sticks, with the player at a pace a
  thumb can steer: a full push covers 233 units a second, about Skyrim's sprint for
  his height, against 583 in Doom. The world runs only while a
  thumb is on a stick or a key is held; otherwise everything hangs where it is and
  the page stops drawing. Shots bend a little toward a monster in sight, healing
  items use themselves when health runs low, and monsters hit less than half as
  hard as in turns, because they hit more often. The test levels can still be played in:
- **Turns on a grid** ([game/gh_turn.c](game/gh_turn.c)). You stand on the centre
  of a 64x64-unit cell (one floor flat), face one of four directions and move one
  cell per action. A step, shot, use, item or wait runs the world for one short
  turn; then everything stops, and the page stops drawing until the next input.
  Turning is free. A blocked step costs nothing.
- **Monsters take turns too** ([game/gh_monster.c](game/gh_monster.c)). Each one
  builds energy by its speed and spends it to bite, shoot, open a door or step
  along the shortest path to where it last saw or heard you. Lose it and it looks
  around, then goes back to sleep. One creature per cell, and nobody attacks
  diagonally. Fireballs only fly during turns, about a cell each, so they can be
  dodged.
- **RPG rules** ([game/gh_rpg.c](game/gh_rpg.c)). Four skills rise by what
  you do, with no menu: Might by cutting, Aim by shooting, Lore by wands, staffs and what
  you set alight, Toughness by being hit. Each point makes that kind of harm 4% greater, or
  health higher. Kills give XP, and a level makes you sturdier. Attacks roll damage dice.
  Healing, spheres and skulls go in a bag. A second copy of a weapon upgrades the first.
  (On the test levels every level raises one skill by itself, in turn.)
- **Two weapons at a time** ([game/gh_arms.c](game/gh_arms.c)). A third stays where it lies
  until you stop on it, and trades places with the one in your hand. What you kill now and then
  leaves ammunition that fits, and nearly always when you are down to your last shots.
- **Blades and wands beside the guns.** The bladed staff needs no ammo, reaches twice as far
  as a fist and hits everything in front of you. The fire wand sets what it hits alight.
  The crossbow looses a heavy bolt and two light ones, quietly. The crystal scepter's shot
  breaks into splinters that hurt every monster near it and never you. Wand and scepter
  share crystals; the crossbow takes bolts.
- **And four more.** The jagged blade needs no ammo and cuts deep, one cell away. The burning
  blade does the same, sets things alight and throws three flames for three crystals. The
  skull staff's orb finds its own way to the nearest creature, for three crystals. The eye
  staff gives back a third of the harm it does as health, for one.
- **New creatures**: a winged imp that flits and stings, a serpent that throws embers in
  pairs, an antlered fiend that has to reach you but is quick about it, and a slow, tough
  horned demon that throws burning skulls.
  An orc whose raised shield stops most of what comes from the front; ratmen in pairs that
  throw their cleavers; a wraith that drifts over rock and heals on what it takes from you;
  and a boss, the witch on her maw, who spits three flames at a time and calls wraiths when
  she is losing.
- **The Gatehouse** (a test level, under Settings), a hand-made level of five rooms with a key, a locked door and
  the way down. Win and death screens end the run.
- **The Descent** (a test level too, [game/gh_gen.c](game/gh_gen.c)): six floors, new every run.
  Hand-made room pieces are turned, mirrored and joined at random, with loops, a
  locked way down, treasure rooms behind a second key, and a boss on the last
  floor. Monsters and finds change with depth, and each floor has its own look.
  Death is final: the save goes with you. Add `?seed=123` to the page address to
  play the same floors again.
- **Ochre Reach** ([game/gh_outdoor.c](game/gh_outdoor.c)), the first moon and
  where a new game starts: a landing site on a desert moon, with an outpost to the north, a crater,
  a lookout, a canyon with a cave and a pond. Rovers, domes, rocks and dry plants
  stand about, and machines that walk on two legs. All the new weapons and creatures
  are here: the staff and the wand lie on the way out of the landing pad, the crossbow by
  the wreck in the crater, the scepter in the canyon's cave. The jagged blade is by the trail, the eye
  staff at the way into the canyon, and the witch sits by the
  pond in front of the burning blade. The outpost is locked: its key lies at the end of the
  crater cave. Open the outpost: the stairs down to the vault are in its hab. What worked and what didn't: [docs/outdoors.md](docs/outdoors.md).
  It opens with your ship coming down on the pad ([game/gh_scene.c](game/gh_scene.c)):
  five seconds, inside the game, skipped by a tap and not shown again when you
  continue a run.
- **The crater cave** ([game/gh_cave.c](game/gh_cave.c)): walk into the dark mouth in the
  crater's north wall. Two ways round, a flooded sump with a skull staff on its island or a
  tight squeeze, meet in a hall; behind it lies a vault with the outpost's key and three
  relics. Walk into one to take it: the other two crumble and the way out opens, up a hatch
  on the mesa above the outpost's guards. The surface stays as you left it, and the hatch
  stays open.
- **Relics** ([game/gh_relic.c](game/gh_relic.c)) change how a fight is fought. There are
  twelve, three for each of four moments: when you strike, when you kill, when you are hit and
  as you move. You wear one for each. What burns, freezes or bleeds from one feeds another: the
  furnace mask sets them alight, and with the black candle whatever dies burning explodes. A
  moon's cave offers three for a moment you have nothing for yet, and once you have all four,
  your own to find again beside a new one. Their harm grows with the weapon in your hand.
- **The ship** ([game/gh_ship.c](game/gh_ship.c)) is a quick stop, with nothing to walk back
  for: hear what Marrow Station has to say and answer it, have one new thing fitted to your kit
  (one of three, eight in all), choose relics from the shelf, then pick one of two moons on
  the chart. You are healed, and the run is saved after every choice.
- **Six more moons** ([game/gh_moon.c](game/gh_moon.c)): Palefield, Cinder Fall, Saltmere, Verdigris,
  Shipfall and Nightglass. Each has its own ground, sky, creatures and a weapon the survey lost
  there. Their surfaces are drawn anew for every game, and so is the cave under each, with three
  relics at its end and a hatch out by the way down. The cave is up to you. Finding a relic
  again makes it stronger. What lives there grows tougher with every beacon you light.
- **The deep vaults** ([game/gh_vault.c](game/gh_vault.c)): one under every moon, drawn anew
  each time. Two ways through its chambers, a relic in a side room, no keys, and at the end the
  keeper. Each moon has its own ([game/gh_boss.c](game/gh_boss.c)), in a hall made for it: one
  swings a club and sends the ground after you, one hangs in the air, one goes under the floor
  and comes up where you stood. All of them can be seen coming. Beside the beacon a stair goes on down. There is more to find there
  and no way back up: reach the end and you come up at the ship, die and you lose all that this
  moon gave you.
- **Marks** ([game/gh_fall.c](game/gh_fall.c)). Each relic you take on a moon, up to four of
  them, makes its creatures harder and what they leave better. The red squares at the top left
  count them. At three, something comes hunting. The marks are gone when you leave.
- **Dying** costs the relic you found last. You go on from the last way you had opened, with your
  skills and weapons, and what lies ahead has moved. Whatever killed you waits in the vault,
  wearing what it took: win it back, or light the beacon and leave without it.
- **Saving** ([game/gh_save.c](game/gh_save.c)). The run is saved after every turn,
  or at full speed whenever you lift your thumbs,
  in the browser, so closing the page loses nothing.
- **Installable and offline**: add the page to the home screen and it runs with no
  connection. The whole download is about 4 MB (7.8 MB unpacked).

## How levels work
Levels are grids of cells, not WAD maps ([game/gh_gen.c](game/gh_gen.c)). At load
[game/gh_level.c](game/gh_level.c) turns the grid into Doom's map lumps in memory:
sectors, lines, BSP nodes and blockmap. The engine then loads them as usual.
`tools/build_wad.py` makes `gridhollow.wad` from Freedoom with only the graphics
and sounds listed in `game/gh_assets.def`. Open-air levels use the same grid; the
builder adds slopes, rounded rock and shadows ([docs/outdoors.md](docs/outdoors.md)).

## Targets
- **Minimum hardware reference:** M5Stack CardputerZero class (4x Cortex-A53 @ 1 GHz,
  512 MB RAM, 320x170 screen). A performance floor only; no device needed yet.
  There is a Linux build for it: [docs/small-devices.md](docs/small-devices.md).
- **Host:** GitHub Pages (static files, single-threaded wasm, files under 100 MB).
- **Phones:** iPhone 16 and newer, common Android phones.

Details in [docs/targets.md](docs/targets.md).

## Cloud-only workflow
Everything is done from Claude Duet and Claude Code cloud sessions, with no
local PC. A push to `main` runs [the Pages workflow](.github/workflows/pages.yml):
it builds with Emscripten, runs the native checks and a headless smoke test of the
web build, and deploys `dist/` to GitHub Pages. A second job repeats the checks on an
ARM machine and builds the small-screen program. See
[CLAUDE.md](CLAUDE.md) for how a cloud session builds and checks changes.

## Controls
At full speed:
- Left stick walks to sprints, the further the faster, and sidesteps; right stick turns. Any touch on that half of the
  screen will do; the stick works from where the thumb lands.
- Tap the right stick to fire. Tap, then hold, to keep firing while turning.
- Lift both thumbs to pause. Use, Weapon (next one with ammo) and Fire sit above the
  sticks; Bag, Map and Menu above those.
- On the title and in menus the same sticks work: push up or down to move the choice,
  tap the right one to choose, or just tap the row. Back is where Menu was.
- Keyboard: the keys below, held down for as long as you want to keep moving.

In turns:

Each tap is one action; hold a button or key to repeat it.
- Drag the game view to look around, as if you had hold of the scene: pull right
  to look left, pull down to look up. It springs back when you let go. Looking
  moves only the camera: no step, no turn used, and your facing and aim stay as
  they were.
- Touch pad: ▲▼ step forward/back, ⇦⇨ step left/right, ↺↻ turn 90°, Wait,
  Fire, Use, Weapons (opens the weapon picker), Bag, Menu, Map.
  Menus use the sticks, as above.
  In landscape the pads sit beside the view, never over it.
- Keyboard: W/S or ↑/↓ step, A/D strafe, Q/E or ←/→ turn, F or Ctrl fire, Space
  use, Z or X wait, I or B bag, 1-7 (again for the next one on that key) or R (picker) weapons, M or Tab map, L
  messages, Esc or ` menu.
- Switching weapons takes one turn (the old weapon lowers, the new one rises).

## Layout
- `engine/` portable doomgeneric core (kept close to upstream)
- `game/` Gridhollow game code (turns, monsters, rules, levels, screens, saves)
- `platform/web/` browser platform layer (canvas, keys, loop, sound, saves)
- `platform/native/` Linux framebuffer layer, also used by the native tests
- `web/` page shell, manifest, service worker
- `art/` sprites and sounds that aren't Freedoom's: made from 3D models by `tools/spacekit/`,
  or taken from another free set by `tools/spriteset/`
- `tools/` asset and web build scripts
- `tests/` native checks, a test player, and the headless smoke test

## License
GPL-2.0, see [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md). Game data is
[Freedoom](https://freedoom.github.io/) (BSD-3-Clause), downloaded at build
time, plus sprites made from the [Ultimate Space Kit](https://quaternius.com/packs/ultimatespacekit.html)
by Quaternius (CC0) and weapons, creatures and sounds from
[Blasphemer](https://github.com/Blasphemer/blasphemer) and
[Lästermaul](https://github.com/GeorgePieVG/lastermaul) (both BSD-3-Clause). Ochre Wake uses no id Software game data and is not affiliated with id
Software.
