# Targets and limits

## Minimum hardware reference: M5Stack CardputerZero
Used only as a performance floor for now; no device is needed to develop.
- Raspberry Pi CM0 class: 4x Cortex-A53 @ 1 GHz, 512 MB RAM
- 320x170 ST7789 LCD over SPI, 46-key keyboard
- Plan: the 3D view fits the top ~136 rows and the status bar the rest (see the prototype plan).
  The current web build renders the classic 320x200 frame.

## Hosting ceiling: GitHub Pages
- Static files only; no server code.
- No custom response headers, so no COOP/COEP, so no SharedArrayBuffer or wasm threads.
  The build is single-threaded and driven by the browser's animation frame.
- Files must stay under 100 MB and the site under 1 GB.
- Current payload: about 450 KB of wasm, 70 KB of JS and 3.6 MB of game data (`gridhollow.wad`,
  cut from Freedoom Phase 1's 28.8 MB). The service worker keeps all of it on the device.

## Phones
- Target: iPhone 16 and newer (Safari), common Android phones (Chrome).
- Portrait: game view on top, touch pad below. Landscape: touch pads beside the view.
