# Targets and limits

## Minimum hardware reference: M5Stack CardputerZero
Used only as a performance floor for now; no device is needed to develop.
- Raspberry Pi CM0 class: 4x Cortex-A53 @ 1 GHz, 512 MB RAM
- 320x170 ST7789 LCD over SPI, 46-key keyboard
- The small layout draws the 3D view on rows 0 to 135 and the gauges and messages on
  the 34 rows under it, with square pixels. See it in a browser with `?screen=small`.
- `docs/small-devices.md` has the Linux build and its keys.

### What a turn costs there
An hour on battery can only be measured on the device. This stands in for it, from
`make cost` and valgrind, with a test player on the small layout (Dec 2026):

| | |
|---|---|
| One frame, everything included | 1.4 million instructions |
| One turn (about 18 frames, half a second) | 25 million instructions |
| Estimate for one Cortex-A53 core at 1 GHz | 2 to 3 ms a frame, 40 to 50 ms a turn |
| Between turns | nothing runs: 0 ms in 10 seconds, no frames drawn |
| Memory | about 6 MB |

Open ground costs more. In Ochre Reach the same test (`build/native/cost
build/gridhollow.wad 1 open`) takes 5.1 million instructions a frame and 99 million a
turn (4.5 and 86 before the props came): about 9 ms a frame on that core, inside the 28 ms a frame allows. The busiest views
need several times the average, so expect a few slow frames there. Memory is about 13 MB.

So with a move every two seconds, one of the four cores is busy 2 to 3% of the time.
The screen's backlight, not the game, should decide how long the battery lasts. The
estimate assumes 0.6 instructions per clock, and leaves out sending the picture over SPI.

## Hosting ceiling: GitHub Pages
- Static files only; no server code.
- No custom response headers, so no COOP/COEP, so no SharedArrayBuffer or wasm threads.
  The build is single-threaded and driven by the browser's animation frame.
- Files must stay under 100 MB and the site under 1 GB.
- Current payload: about 510 KB of wasm, 70 KB of JS and 5.0 MB of game data (`gridhollow.wad`,
  cut from Freedoom Phase 1's 28.8 MB, plus 0.8 MB of sprites and 0.1 MB of sounds from `art/`, and 0.15 MB for the landing scene); 3.0 MB compressed, as it is sent. The service worker keeps all of it on the device.

## Phones
- Target: iPhone 16 and newer (Safari), common Android phones (Chrome).
- Portrait: game view on top, touch pad below. Landscape: touch pads beside the view.
