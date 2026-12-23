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
35 Hz loop that only runs the engine when a tic is due. Music is not in yet. The turn-based grid layer comes next.

## Targets
- **Minimum hardware reference:** M5Stack CardputerZero class (4x Cortex-A53 @ 1 GHz,
  512 MB RAM, 320x170 screen). A performance floor only; no device needed yet.
- **Host:** GitHub Pages (static files, single-threaded wasm, files under 100 MB).
- **Phones:** iPhone 16 and newer, common Android phones.

Details in [docs/targets.md](docs/targets.md).

## Cloud-only workflow
Everything is done from Claude Duet and Claude Code cloud sessions, with no
local PC. A push to `main` runs [the Pages workflow](.github/workflows/pages.yml):
it builds with Emscripten, runs a headless smoke test that boots the game and
starts the first map, and deploys `dist/` to GitHub Pages. See
[CLAUDE.md](CLAUDE.md) for how a cloud session builds and checks changes.

## Controls
- Touch: ▲▼ move, ◀▶ turn, Fire, Use, OK (Enter), Menu (Esc).
- Keyboard: arrow keys, Ctrl fire, Space use, Enter, Esc.

## Layout
- `engine/` portable doomgeneric core (kept close to upstream)
- `platform/web/` browser platform layer (canvas, keys, loop)
- `web/` page shell, manifest, icon
- `tools/` asset fetch scripts
- `tests/` headless smoke test

## License
GPL-2.0, see [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md). Game data is
[Freedoom](https://freedoom.github.io/) (BSD-3-Clause), downloaded at build
time. Gridhollow uses no id Software game data and is not affiliated with id
Software.
