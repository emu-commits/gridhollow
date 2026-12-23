# Gridhollow

**Gridhollow** (code name) is an open-source, turn-based roguelike RPG built on
the original Doom engine, by way of [doomgeneric](https://github.com/ozkl/doomgeneric).
You move one grid step at a time, the world pauses between your moves, and the
whole thing runs in a phone browser from GitHub Pages.

**Play the prototype:** https://emu-commits.github.io/gridhollow/

![First boot of the web build](docs/screenshots/first-boot.png)

## Status
Milestone 0: the stock engine runs in the browser with Freedoom: Phase 1 data,
keyboard and on-screen touch controls, sound effects through Web Audio, and a
35 Hz loop that only runs the engine when a tic is due. Music is not in yet.

Grid movement (plan milestone 3, [game/gh_turn.c](game/gh_turn.c)): in a level
the player stands on the centre of a 64x64-unit cell (one floor flat), faces one
of four directions and moves one cell per action. Each action (step, back,
strafe, wait, use, fire) runs the world for one turn of 8 tics (about 0.23 s)
while the view glides to the next cell; then monsters, projectiles, doors and
the level clock stop, and the page stops drawing until the next input. Turning
90 degrees glides the view and costs no time. A blocked step costs no time
either. Menus, the title screen and the death screen stay real-time.

Monster turns (plan milestone 4, [game/gh_monster.c](game/gh_monster.c)): monsters
only act while a player action plays out. Each turn an awake monster gains energy
equal to its Doom speed and spends 8 per action, so most monsters act once a turn
and faster ones (demons, bosses) now and then twice. An action is a bite or claw
when the player is in the next cell over (four directions), a ranged attack when
it can see the player along its row or column (likelier up close), or one step along a shortest-path map
to where the player will stand. One monster per cell. No diagonal attacks: like the player, monsters
only attack along rows and columns, and a monster the map placed off a cell
centre first steps onto it. The turn runs on until
every step and attack animation finishes (attack frames are shortened to keep it
quick), then the world pauses again. Fireballs keep Doom's speed and only fly
during turns, about a cell per turn, so they can be dodged. Monsters still wake
the Doom way (sight or a gunshot) and act from the turn after; they can't open
doors yet.

## Targets
- **Minimum hardware reference:** M5Stack CardputerZero class (4x Cortex-A53 @ 1 GHz,
  512 MB RAM, 320x170 screen). A performance floor only; no device needed yet.
- **Host:** GitHub Pages (static files, single-threaded wasm, files under 100 MB).
- **Phones:** iPhone 16 and newer, common Android phones.

Details in [docs/targets.md](docs/targets.md).

## Cloud-only workflow
Everything is done from Claude Duet and Claude Code cloud sessions, with no
local PC. A push to `main` runs [the Pages workflow](.github/workflows/pages.yml):
it builds with Emscripten, runs a headless smoke test that boots the game,
starts the first map and checks grid steps, turning and the paused world, and deploys `dist/` to GitHub Pages. See
[CLAUDE.md](CLAUDE.md) for how a cloud session builds and checks changes.

## Controls
Each tap is one action; hold a button or key to repeat it.
- Tap the game view: the wide middle column steps forward (top half) or back
  (bottom half). On the left and right sides, the top quarter steps sideways and
  the rest turns 90°. The zones are invisible; a faint arrow
  shows while you press.
- Touch pad: ▲▼ step forward/back, ⇦⇨ step left/right, ↺↻ turn 90°, Wait,
  Fire, Use, Weapons (opens the weapon picker), OK (Enter), Menu (Esc), Map.
  In landscape the pads sit beside the view, never over it.
- Keyboard: W/S or ↑/↓ step, A/D (or , and .) strafe, Q/E or ←/→ turn, Z wait,
  Space use, Ctrl fire, 1-7 or R (picker) weapons, Enter, Esc, Tab map.
- Switching weapons takes one turn (the old weapon lowers, the new one rises).

## Layout
- `engine/` portable doomgeneric core (kept close to upstream)
- `game/` Gridhollow game code (turn engine, grid movement, monster turns)
- `platform/web/` browser platform layer (canvas, keys, loop)
- `web/` page shell, manifest, icon
- `tools/` asset fetch scripts
- `tests/` headless smoke test

## License
GPL-2.0, see [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md). Game data is
[Freedoom](https://freedoom.github.io/) (BSD-3-Clause), downloaded at build
time. Gridhollow uses no id Software game data and is not affiliated with id
Software.
