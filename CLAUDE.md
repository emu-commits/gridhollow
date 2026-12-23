# Working on Gridhollow

This project is built entirely from Claude Duet and Claude Code cloud sessions.
There is no local PC in the loop: never assume one, and never ask the owner to
run commands on their own machine.

- Build/test in the cloud session: install emsdk (`git clone https://github.com/emscripten-core/emsdk && ./emsdk install 7.0.5 && ./emsdk activate 7.0.5 && source emsdk_env.sh`), then `make` and `make test NODE=/path/to/node`.
  `make test` runs the game headless in Node and writes `build/test/smoke.png`; look at it to check a change.
- CI (`.github/workflows/pages.yml`) builds, runs the same smoke test and deploys `dist/` to GitHub Pages on every push to `main`.
- Keep the engine core in `engine/` close to upstream doomgeneric; put Gridhollow code in `platform/` and `game/`. The only engine edits are small marked hooks: `p_tick.c` (paused world), `p_enemy.c` (A_Chase and P_CheckMeleeRange hand off to `game/gh_monster.c`) and `p_mobj.h` (a `gh` record in `mobj_t`). `grep -rn Gridhollow engine/` lists them.
- Hardware floor: CardputerZero-class (4x Cortex-A53 @ 1 GHz, 512 MB RAM, 320x170 display, keyboard). Render at 320x200 or less; no threads, no GPU.
- Hosting ceiling: GitHub Pages (static files only, no custom headers, so no SharedArrayBuffer/threads; files under 100 MB; site under 1 GB).
- Assets: Freedoom or original only. Never add id Software WADs or art, and keep "Doom" out of the game's name.
- License: GPL-2.0. New source files carry a GPL-2.0-or-later header.
