// Headless smoke test: runs the engine in Node with a fake <canvas>, presses
// Enter a few times to start a new game, checks grid steps, turning and the
// paused world, and writes the last frame as a PNG.
// Usage: node tests/smoke.mjs build/test/index.js out.png
import { writeFileSync } from 'node:fs';
import { deflateSync } from 'node:zlib';
import { createRequire } from 'node:module';
import path from 'node:path';

const [jsPath, outPng = 'smoke.png'] = process.argv.slice(2);
let last = null, frames = 0, w = 0, h = 0;
const sfx = { plays: 0, lumps: new Set(), bad: 0 };
const canvas = {
  set width(v) { w = v; }, get width() { return w; },
  set height(v) { h = v; }, get height() { return h; },
  getContext() {
    return {
      createImageData: (W, H) => ({ width: W, height: H, data: new Uint8ClampedArray(W * H * 4) }),
      putImageData: (img) => { last = img; frames++; },
    };
  },
};
globalThis.document = { getElementById: () => canvas };

function png(img) {
  const crcT = new Uint32Array(256).map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; });
  const crc = (b) => { let c = 0xffffffff; for (const x of b) c = crcT[(c ^ x) & 0xff] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; };
  const chunk = (t, d) => { const l = Buffer.alloc(4); l.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(t), d]); const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([l, td, c]); };
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(img.width, 0); ihdr.writeUInt32BE(img.height, 4); ihdr[8] = 8; ihdr[9] = 6;
  const raw = Buffer.alloc((img.width * 4 + 1) * img.height);
  for (let y = 0; y < img.height; y++) { raw[y * (img.width * 4 + 1)] = 0; Buffer.from(img.data.buffer, y * img.width * 4, img.width * 4).copy(raw, y * (img.width * 4 + 1) + 1); }
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]);
}

const require = createRequire(import.meta.url);
const absJs = path.resolve(jsPath);
const absPng = path.resolve(outPng);
process.chdir(path.dirname(absJs)); // the .data loader reads relative to cwd
globalThis.Module = {
  print: () => {}, printErr: () => {},
  // Stand-in for the browser's Web Audio player: record what the engine asks to play.
  ghAudio: {
    play: (ch, lump, pcm, rate, vol, sep) => {
      sfx.plays++; sfx.lumps.add(lump);
      if (!(pcm.length > 0 && rate >= 8000 && rate <= 48000 && vol >= 0 && vol <= 127 && sep >= 0 && sep <= 254)) sfx.bad++;
    },
    update: () => {}, stop: () => {}, playing: () => false,
  },
};
const M = require(absJs);
const mod = typeof M === 'function' ? await M(globalThis.Module) : globalThis.Module;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const tap = async (code) => { mod._gh_key(1, code); await sleep(80); mod._gh_key(0, code); };
const st = () => ({
  active: mod._gh_state(0), x: mod._gh_state(1), y: mod._gh_state(2), facing: mod._gh_state(3),
  leveltime: mod._gh_state(4), turns: mod._gh_state(5), bumps: mod._gh_state(7), asleep: mod._gh_state(100),
});
const fails = [];
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) fails.push(what); };
const waitFor = async (fn, ms) => { const end = Date.now() + ms; while (Date.now() < end) { if (fn()) return true; await sleep(50); } return fn(); };

// Title -> menu -> New Game -> episode -> skill.
await sleep(1500);
for (let i = 0; i < 5; i++) { await tap(13); await sleep(620); }
check(await waitFor(() => st().active, 10000), 'grid mode is on once E1M1 starts');

// Paused world: once the player is idle the loop stops, nothing moves or draws.
check(await waitFor(() => st().asleep, 4000), 'loop goes to sleep while the player is idle');
let a = st(), f0 = frames;
await sleep(1000);
let b = st();
check(b.leveltime === a.leveltime && frames === f0, `idle 1 s: world paused (leveltime ${a.leveltime}->${b.leveltime}) and no frames drawn (${frames - f0})`);

// Turning glides the view 90 degrees and costs no world time.
await tap('q'.charCodeAt(0));
await sleep(600);
let c = st();
check(c.facing === (b.facing + 1) % 4 && c.leveltime === b.leveltime, `turn left: facing ${b.facing}->${c.facing}, leveltime unchanged`);
check(mod._gh_state(8) === c.facing * 64, `view angle snapped to facing (${mod._gh_state(8)})`);

// Step forward one cell; turn and retry if a wall is in the way.
const DX = [1, 0, -1, 0], DY = [0, 1, 0, -1];
let stepped = false;
for (let tries = 0; tries < 4 && !stepped; tries++) {
  const s0 = st();
  await tap('w'.charCodeAt(0));
  await sleep(700);
  const s1 = st();
  if (s1.x !== s0.x || s1.y !== s0.y) {
    stepped = true;
    check(s1.x - s0.x === 64 * DX[s0.facing] && s1.y - s0.y === 64 * DY[s0.facing],
      `step: moved (${s1.x - s0.x}, ${s1.y - s0.y}) facing ${s0.facing}`);
    check(s1.leveltime - s0.leveltime === 8 && s1.turns === s0.turns + 1, `step took one turn of 8 tics (${s1.leveltime - s0.leveltime})`);
    check(s1.asleep === 1, 'world paused again after the step');
  } else {
    check(s1.bumps > s0.bumps && s1.leveltime === s0.leveltime, `blocked step costs no time (facing ${s0.facing})`);
    await tap('q'.charCodeAt(0));
    await sleep(500);
  }
}
check(stepped, 'made at least one grid step');

// Wait passes one turn without moving.
const w0 = st();
await tap('z'.charCodeAt(0));
await sleep(600);
const w1 = st();
check(w1.leveltime - w0.leveltime === 8 && w1.x === w0.x && w1.y === w0.y, `wait: one turn, no move (${w1.leveltime - w0.leveltime} tics)`);

// Fire and Use each take a turn, then the world pauses again.
for (const [name, code] of [['fire', 0xa3], ['use', 0xa2]]) {
  const u0 = st();
  await tap(code);
  await waitFor(() => st().asleep && st().turns > u0.turns, 4000);
  const u1 = st();
  check(u1.turns === u0.turns + 1 && u1.leveltime > u0.leveltime && u1.asleep === 1,
    `${name}: one turn (${u1.leveltime - u0.leveltime} tics), then paused`);
}

// Weapon picker: switch to the fist and back to the pistol, one turn each.
for (const [name, wp] of [['fist', 0], ['pistol', 1]]) {
  const v0 = st();
  const queued = mod._gh_select_weapon(wp);
  await waitFor(() => st().asleep && st().turns > v0.turns, 4000);
  const v1 = st();
  check(queued === 1 && mod._gh_state(10) === wp && v1.turns === v0.turns + 1 && v1.asleep === 1,
    `weapon picker: ${name} up after one turn (${v1.leveltime - v0.leveltime} tics)`);
}
check(mod._gh_select_weapon(1) === 0 && mod._gh_select_weapon(6) === 0, 'picker refuses the current weapon and weapons not owned');

// Holding forward keeps stepping until something blocks the way.
const h0 = st();
mod._gh_key(1, 'w'.charCodeAt(0)); await sleep(900); mod._gh_key(0, 'w'.charCodeAt(0)); await sleep(500);
const h1 = st();
console.log(`hold forward 0.9 s: ${h1.turns - h0.turns} turns, moved (${h1.x - h0.x}, ${h1.y - h0.y}), bumps ${h1.bumps - h0.bumps}, at (${h1.x}, ${h1.y})`);

// Turn right twice (180 degrees) so the saved frame looks back down the way we came.
const r0 = st();
await tap('e'.charCodeAt(0)); await sleep(350); await tap('e'.charCodeAt(0)); await sleep(500);
const r1 = st();
check(r1.facing === (r0.facing + 2) % 4 && r1.leveltime === r0.leveltime, `turn right twice: facing ${r0.facing}->${r1.facing}`);

if (!last) { console.error('FAIL: no frame drawn'); process.exit(1); }
let lit = 0; for (let i = 0; i < last.data.length; i += 4) if (last.data[i] | last.data[i + 1] | last.data[i + 2]) lit++;
writeFileSync(absPng, png(last));
console.log(`frames=${frames} size=${last.width}x${last.height} litPixels=${lit} sfxPlays=${sfx.plays} sfxKinds=${sfx.lumps.size} badSfx=${sfx.bad} -> ${outPng}`);
check(lit > 1000, 'frame has a picture');
check(sfx.plays > 0 && sfx.bad === 0, 'sound effects play');
process.exit(fails.length ? 1 : 0);
