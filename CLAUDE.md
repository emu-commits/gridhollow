# Working on Gridhollow

This project is built entirely from Claude Duet and Claude Code cloud sessions.
There is no local PC in the loop: never assume one, and never ask the owner to
run commands on their own machine.

- Build/test in the cloud session: install emsdk (`git clone https://github.com/emscripten-core/emsdk && ./emsdk install 7.0.5 && ./emsdk activate 7.0.5 && source emsdk_env.sh`), then `make` and `make test NODE=/path/to/node`.
  `make test` runs the web build headless in Node and writes frames to `build/test/*.png`.
- Most work needs only gcc: `make check` builds the game natively and runs the rules, level, monster and save checks in seconds. `make build/native/play` lets a test player (`tests/bot.c.inc`) play whole runs: `build/native/play build/gridhollow.wad MODE SEED RUNS [verbose]`. `make build/native/drive` presses keys from the command line and writes frames (`shot=file.ppm`); look at them to check a change.
- CI (`.github/workflows/pages.yml`) builds, runs `make check` and the smoke test, and deploys `dist/` to GitHub Pages on every push to `main`.
- Keep the engine core in `engine/` close to upstream doomgeneric; put Gridhollow code in `platform/` and `game/`. Engine edits are small and marked: `grep -rn Gridhollow engine/` lists them. Doom's weapon and monster attack functions are replaced through the state table (`GH_InitRules` in `game/gh_rpg.c`), not edited.
- Levels are built in memory from a cell grid (`game/gh_gen.c` -> `game/gh_level.c`). A new wall texture or flat goes in `game/gh_assets.def`; a new Freedoom sprite or sound in `tools/build_wad.py`; our own sprites and sounds in `art/` (a folder a source), and the props, monsters, weapons and shots that use them in `game/gh_things.def`. `tools/spriteset/README.md` lists every place a new creature or weapon has to be added. All are needed before the game can use it.
- Open-air ground (`game/gh_outdoor.c`, `gh_map.outdoor`): read `docs/outdoors.md` first. Look at every view you change; `make check` groups `open` and `opensmall` catch holes, cut-off items and climbable rock.
- Anything that affects play uses `GH_Rand` and ordinary turns, so a saved run replays the same (`make check` tests it). A change to `gh_run_t`, `gh_mobj_t` or the save order needs a new `SAVE_VERSION`, and `Old()` in `game/gh_save.c` to read the one before.
- Looking around (`game/gh_look.c`) moves only the camera. Nothing that affects play may read it, and it must not run a tic (`make check` group `look`). The drag itself is `makeLook` in `web/shell.html`, which `make test` runs against the game.
- Two paces share every level: turns (`game/gh_turn.c`) and full speed (`game/gh_live.c`, `MODE_LIVE` in `gh_run.mode`; compare levels with `GH_MODE()`). At full speed nothing may move while `GH_LiveRunning()` is 0. The sticks are `makeSticks` in `web/shell.html`. `make check` groups `live` and `livewalk` cover it, and `build/native/play WAD 16|17|18 SEED RUNS` lets the test player run a level at full speed.
- Scenes (`game/gh_scene.c`) are short films with a camera of their own, played when a run starts from the menu. The world stands still, what they change in the level they put back, and a tap or key skips them (`make check` group `scene`). The landing on Ochre Reach is the only one; its ship and flight path come from `tools/landing/` and must be drawn again if the lander in `game/gh_outdoor.c` or its pad changes. To see one: `drive WAD enter down down .enter +60 shot=x.ppm`.
- All text on screen is drawn by `game/gh_ui.c` inside the 320x200 (or 320x170) frame, so phone and small-screen builds share it.
- Hardware floor: CardputerZero-class (4x Cortex-A53 @ 1 GHz, 512 MB RAM, 320x170 display, keyboard). Render at 320x200 or less; no threads, no GPU.
- Hosting ceiling: GitHub Pages (static files only, no custom headers, so no SharedArrayBuffer/threads; files under 100 MB; site under 1 GB).
- Assets: Freedoom, original work, or one of the owner's approved sources below. Record every source and its license in `NOTICE.md`. Never add id Software WADs or art, and keep "Doom" out of the game's name.
- Approved sources: **Ultimate Space Kit** by Quaternius (CC0), turned into sprites by `tools/spacekit/` (its README says how, and what was left out); **Blasphemer** (BSD-3-Clause, https://libregamewiki.org/Blasphemer), a free dark-fantasy set already in Doom's own format. Its staff, wand, crossbow, scepter, horned demon, serpent, fiend and imp are in the game, brought over by `tools/spriteset/`; use more of it freely. Skip pieces its `wadinfo.txt` marks PLACE HOLDER.
- The look is grown-up, never cartoony: muted, worn, grainy, like Freedoom's art. Judge new art in the game, beside what is already there.
- Keep the download small (about 5 MB in all). Say what a change adds, and drop art that nothing uses.
- License: GPL-2.0. New source files carry a GPL-2.0-or-later header.
