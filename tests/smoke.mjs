// Headless smoke test of the web build: runs it in Node with a fake <canvas>,
// starts a run from the title screen by tapping, checks grid steps, turning, the
// paused world, monsters, the bag and saving, then starts the game a second time
// and continues the saved run. Writes frames as PNGs. The rules, levels and
// saves are checked in more depth by the native tests (tests/check.c).
// Usage: node tests/smoke.mjs build/test/index.js out.png
import { readFileSync, writeFileSync } from 'node:fs';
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
// Stand-in for the page's save store (IndexedDB in a browser).
const slots = {};
let saveWrites = 0;
const boot = async (extra = {}) => {
  const M = require(absJs);
  return M({
    print: () => {}, printErr: () => {}, ghSeed: 7,
    ghStore: {
      read: (n) => slots[n] || null,
      write: (n, d) => { slots[n] = d; saveWrites++; },
      remove: (n) => { slots[n] = null; },
    },
    // Stand-in for the browser's Web Audio player: record what the engine asks to play.
    ghAudio: {
      play: (ch, lump, pcm, rate, vol, sep) => {
        sfx.plays++; sfx.lumps.add(lump);
        if (!(pcm.length > 0 && rate >= 8000 && rate <= 48000 && vol >= 0 && vol <= 127 && sep >= 0 && sep <= 254)) sfx.bad++;
      },
      update: () => {}, stop: () => {}, playing: () => false,
    },
    ...extra,
  });
};
let mod = await boot();
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const tap = async (code) => { mod._gh_key(1, code); await sleep(80); mod._gh_key(0, code); };
const st = () => ({
  active: mod._gh_state(0), x: mod._gh_state(1), y: mod._gh_state(2), facing: mod._gh_state(3),
  leveltime: mod._gh_state(4), turns: mod._gh_state(5), bumps: mod._gh_state(7), asleep: mod._gh_state(100),
});
const fails = [];
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) fails.push(what); };
const waitFor = async (fn, ms) => { const end = Date.now() + ms; while (Date.now() < end) { if (fn()) return true; await sleep(50); } return fn(); };

// The title screen waits without drawing; taps pick rows.
const UI = { none: 0, title: 1, tests: 2, pause: 3, bag: 4, dead: 7, settings: 10, ship: 12, radio: 13, refit: 14, chart: 16, land: 17 };
// Rows of the title without a saved game: 82 new game, 100 how to play, 118 settings.
const toTests = async () => {
  mod._gh_tap(160, 118); await waitFor(() => ui() === UI.settings && st().asleep, 2000);
  mod._gh_tap(160, 94); return waitFor(() => ui() === UI.tests && st().asleep, 2000);
};
const ui = () => mod._gh_state(40);
const shot = (name) => writeFileSync(path.join(path.dirname(absPng), name), png(last));
check(await waitFor(() => ui() === UI.title && st().asleep, 8000), 'the title screen comes up and the loop sleeps');
shot('title.png');
{ const f = frames; await sleep(500); check(frames === f, 'nothing is drawn while the title waits'); }
check(await toTests(), 'taps on Settings and Test levels open them');
mod._gh_tap(160, 58);                 // the pace: from full speed to turns
await sleep(100);
mod._gh_tap(160, 76);
check(await waitFor(() => st().active, 10000), 'a tap on a level starts the run');

// Paused world: once the player is idle the loop stops, nothing moves or draws.
check(await waitFor(() => st().asleep, 4000), 'loop goes to sleep while the player is idle');
// The level opens with the camera at eye height (41), not on the floor, and the
// lower half of the first frame shows the level, not the menu picture it replaced.
check(mod._gh_state(16) === 41, `first view is at eye height (${mod._gh_state(16)})`);
{
  let floor = 0, menuRed = 0;
  for (let y = 120; y < 160; y++) for (let x = 0; x < 320; x++) {
    const i = (y * 320 + x) * 4, r = last.data[i], g = last.data[i + 1], b = last.data[i + 2];
    if (r > 120 && g < 40 && b < 40) menuRed++;
    floor++;
  }
  check(menuRed < floor / 4, `first frame's lower view is the level, not the menu picture (${menuRed} of ${floor} pixels bright red)`);
}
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

// Drag to look: the page's own code, with a stand-in for the finger. Frames are
// drawn, but no tic runs, nothing in the world changes, and it springs back.
{
  const html = readFileSync(new URL('../web/shell.html', import.meta.url), 'utf8');
  const src = html.slice(html.indexOf('function makeLook('), html.indexOf('// ---- end of drag to look'));
  const on = {}, at = (type, x, y, id = 1) => (on[type] || []).forEach((f) => f({ pointerId: id, clientX: x, clientY: y, button: 0, preventDefault() {} }));
  const view = {
    addEventListener: (t, f) => { (on[t] = on[t] || []).push(f); }, setPointerCapture() {},
    getBoundingClientRect: () => ({ width: 390, height: 292 }),
  };
  const sent = [];
  const raf = (f) => setTimeout(() => f(performance.now()), 16);
  const look = new Function('Module', 'requestAnimationFrame', src + '; return makeLook;')(mod, raf)(
    view, (yaw, rows) => { sent.push([yaw, rows]); return mod._gh_look(yaw, rows); }, () => ui() !== UI.none);
  const pic = () => Buffer.from(last.data).toString('latin1');
  const world = mod._gh_state(54), l0 = st(), fr = frames, still = pic();
  at('pointerdown', 200, 150);
  for (let i = 1; i <= 10; i++) { at('pointermove', 200 + i * 9, 150 + i * 5); await sleep(20); }
  await sleep(40);
  const held = sent[sent.length - 1], away = pic();
  shot('look.png');
  check(held[0] > 6000 && held[0] < 8000 && held[1] > 30 && held[1] < 40, `pulled right and down: camera left and up (${held})`);
  check(frames - fr >= 5 && away !== still && st().asleep === 1, `the view follows the finger (${frames - fr} frames) while the game sleeps`);
  at('pointermove', 5000, -5000); await sleep(40);
  at('pointermove', 100, 100, 2); await sleep(40);      // another finger does nothing
  check(sent[sent.length - 1][0] === 32768 && sent[sent.length - 1][1] === -84, 'and stops at the limits');
  at('pointerup', 5000, -5000);
  await sleep(400);
  const l1 = st();
  check(pic() === still, 'letting go springs back to the same picture');
  check(mod._gh_state(54) === world && JSON.stringify(l1) === JSON.stringify(l0),
    `looking changed nothing: turns ${l1.turns}, leveltime ${l1.leveltime}, same world`);
  const f1 = frames; await sleep(300);
  check(frames === f1, 'and nothing is drawn afterwards');
  // An action lets go by itself, so the step is seen from straight ahead.
  at('pointerdown', 200, 150); at('pointermove', 260, 150); await sleep(40);
  look.release(); await tap('z'.charCodeAt(0));
  at('pointermove', 100, 150); await sleep(500);
  check(st().turns === l1.turns + 1 && sent[sent.length - 1].join() === '0,0' && st().asleep === 1, 'pressing a button while looking lets go and takes one turn');
}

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

// Monster turns: spawn an awake demon a few cells away and wait turn by turn.
const ms = () => ({
  x: mod._gh_state(20), y: mod._gh_state(21), hp: mod._gh_state(22), moves: mod._gh_state(23),
  attacks: mod._gh_state(24), dist: mod._gh_state(25), centred: mod._gh_state(26), php: mod._gh_state(15),
});
const waitTurn = async () => {
  const t0 = st().turns;
  await tap('z'.charCodeAt(0));
  return waitFor(() => st().asleep && st().turns > t0, 4000);
};
mod._gh_test(3, 0);
const startDist = mod._gh_test(1, 1);
check(startDist >= 3, `demon spawned ${startDist} steps away`);
await waitFor(() => st().asleep, 2000);
let m0 = ms(), l0 = st().leveltime;
await sleep(800);
let m1 = ms();
check(m1.x === m0.x && m1.y === m0.y && st().leveltime === l0, 'demon holds still while the player does nothing');

let gridOk = true, closer = true, rounds = 0;
while (ms().dist > 1 && rounds < 10) {
  const a0 = ms();
  const ok = await waitTurn();
  const a1 = ms();
  const dx = Math.abs(a1.x - a0.x), dy = Math.abs(a1.y - a0.y);
  console.log(`  turn ${++rounds}: demon (${a0.x},${a0.y})->(${a1.x},${a1.y}) dist ${a0.dist}->${a1.dist} moves ${a1.moves}`);
  if (!ok || !a1.centred || !((dx === 64 && dy === 0) || (dx === 0 && dy === 64) || (dx === 0 && dy === 0))) gridOk = false;
  if (a1.dist > a0.dist) closer = false;
}
check(gridOk, 'demon moves at most one cell per turn and ends each turn on a cell centre');
check(closer && ms().dist === 1, `demon walked up next to the player in ${rounds} turns`);
check(ms().moves === startDist - 1, `demon took ${ms().moves} steps for a ${startDist}-step path`);

const b0 = ms();
await waitTurn();
const b1 = ms();
check(b1.attacks === b0.attacks + 1 && b1.php < b0.php && b1.dist === 1,
  `demon bites from the next cell (health ${b0.php}->${b1.php}) and stays out of the player's cell`);
check(st().asleep === 1, 'world paused again after the bite');

mod._gh_test(2, 0);
await waitTurn();
const k0 = ms();
await waitTurn();
const k1 = ms();
check(k1.hp <= 0 && k1.moves === k0.moves && k1.attacks === k0.attacks, 'dead demon stops taking turns');

mod._gh_test(3, 0);

// The bag: put a medkit in, get hurt, use it.
mod._gh_test(11, 1);
await tap('i'.charCodeAt(0));
check(await waitFor(() => ui() === UI.bag && st().asleep, 2000), 'the bag opens');
shot('bag.png');
const medkits = mod._gh_test(12, 1);
mod._gh_key(1, 27); mod._gh_key(0, 27);
check(medkits === 1 && await waitFor(() => ui() === UI.none && st().asleep, 2000), 'and closes again');

// Every turn was saved. Start the game afresh and continue the run.
const writes = saveWrites;
mod._gh_test(19, 0); // the test hooks above changed things without a turn
const world = mod._gh_state(54), at = st();
check(writes >= 10 && slots[0] && slots[0].length > 1000, `the run was saved ${writes} times (${slots[0].length} bytes)`);
const live = last;
mod = await boot();
check(await waitFor(() => ui() === UI.title && st().asleep, 8000), 'second start: title screen');
await tap(13);
check(await waitFor(() => st().active && st().asleep, 8000), 'Continue brings the run back');
const now = st();
check(now.x === at.x && now.y === at.y && now.facing === at.facing && mod._gh_state(54) === world,
  `the world is exactly as it was left (at ${now.x}, ${now.y})`);
last = last || live;

// A new game: the open-air level loads, draws and runs.
const indoor = last;
slots[0] = null;
mod = await boot();
check(await waitFor(() => ui() === UI.title && st().asleep, 8000), 'third start: title screen');
mod._gh_tap(160, 82);
// It opens with the ship landing: five seconds that need no touch.
check(await waitFor(() => mod._gh_state(63) > 0, 5000), 'Ochre Reach opens with the landing scene');
{
  const t0 = performance.now(), f0 = frames, s0 = st().leveltime, w0 = writes;
  check(slots[0] && slots[0].length > 1000 && w0 > 0, 'the run is saved before the scene plays');
  await waitFor(() => mod._gh_state(63) > 65, 5000); shot('scene1.png');
  await waitFor(() => mod._gh_state(63) > 112, 5000); shot('scene2.png');
  await waitFor(() => mod._gh_state(63) === 0, 9000);
  const s = (performance.now() - t0) / 1000;
  check(s > 4 && s < 7 && frames - f0 > 60 && st().leveltime - s0 <= 1, `it plays by itself for ${s.toFixed(1)} s, ${frames - f0} frames, and the world waits`);
}
check(await waitFor(() => st().active && st().asleep, 10000) && mod._gh_state(52) === 5656, 'Ochre Reach starts');
shot('open.png');
const o0 = st();
await tap('w'.charCodeAt(0));
await waitFor(() => st().y !== o0.y && st().asleep, 3000);
check(st().y > o0.y && mod._gh_state(60) === 1, `a push north works out in the open, at full speed (${st().y - o0.y} units)`);
// A second run: a key skips it.
await tap(27); await waitFor(() => ui() === UI.pause && st().asleep, 2000);
for (let i = 0; i < 5; i++) await tap(0xaf);
await tap(13); await waitFor(() => ui() === UI.title && st().asleep, 2000);
// Rows with a saved game: 82 continue, 98 new game. It asks before the old one goes.
mod._gh_tap(160, 98);
check(await waitFor(() => ui() === 9 && st().asleep, 2000), 'a new game over a saved one asks first');
shot('startover.png');
mod._gh_tap(160, 87);
{
  const seen = await waitFor(() => mod._gh_state(63) > 10, 5000);
  await tap(13); await sleep(200);
  check(seen && mod._gh_state(63) === 0 && ui() === UI.none, 'a key skips the scene');
}
last = indoor;

// Full speed, with the page's own twin sticks: the world runs while a thumb is
// down, a tap on the right stick fires, and lifting stops everything.
slots[0] = null;
let shownControls = -1;
mod = await boot({ ghControls: (m) => { shownControls = m; } });
await waitFor(() => ui() === UI.title && st().asleep, 8000);
check(shownControls === 3, 'the title screen shows the sticks for menus, with no way back');
await toTests();
check(shownControls === 2, 'the test levels have a way back');
shot('tests.png');
mod._gh_tap(160, 76);
check(await waitFor(() => st().active && st().asleep, 10000) && mod._gh_state(60) === 1 && shownControls === 1, 'a new run is at full speed and shows the sticks');
{
  const html = readFileSync(new URL('../web/shell.html', import.meta.url), 'utf8');
  const src = html.slice(html.indexOf('function makeSticks('), html.indexOf('// ---- end of twin sticks'));
  const on = {}, at = (type, x, y, id) => (on[type] || []).forEach((f) => f({ pointerId: id, clientX: x, clientY: y, button: 0, target: null, preventDefault() {} }));
  const area = {
    addEventListener: (t, f) => { (on[t] = on[t] || []).push(f); }, setPointerCapture() {},
    getBoundingClientRect: () => ({ left: 0, width: 390 }),
  };
  let held = 0, chosen = 0;
  const steps = [], press = (k) => { mod._gh_key(1, k); mod._gh_key(0, k); };
  new Function(src + '; return makeSticks;')()(area, {
    active: () => shownControls > 0, menu: () => shownControls > 1,
    step: (way) => { steps.push(way); press(way < 0 ? 0xad : 0xaf); }, choose: () => { chosen++; press(13); }, now: () => performance.now(), reach: () => 75,
    stick: (f, s, t, o) => mod._gh_stick(f, s, t, o), tap: () => mod._gh_shoot(),
    fire: (o) => { held += o ? 1 : 0; mod._gh_key(o ? 1 : 0, 0xa3); },
  });
  const ammo = () => mod._gh_state(11), angle = () => mod._gh_state(62) & 0xffff;
  const s0 = st(), f0 = frames;
  await sleep(500);
  check(st().leveltime === s0.leveltime && frames === f0, 'nothing moves or is drawn before the first touch');
  // Left thumb up the stick, right thumb to the left.
  at('pointerdown', 90, 700, 1); at('pointermove', 90, 640, 1);
  await sleep(400);
  const s1 = st(), a1 = angle();
  check(s1.leveltime > s0.leveltime + 8 && (s1.x !== s0.x || s1.y !== s0.y) && a1 === 0x4000 * s0.facing, `left stick runs ahead (${s1.x - s0.x}, ${s1.y - s0.y})`);
  at('pointerdown', 300, 700, 2); at('pointermove', 250, 700, 2);
  await sleep(300);
  check(((angle() - a1) & 0xffff) > 2000 && ((angle() - a1) & 0xffff) < 0x8000, 'both at once: the right stick turns left while running');
  at('pointerup', 90, 640, 1);
  const s2 = st();
  await sleep(200);
  check(st().leveltime > s2.leveltime, 'one thumb still down keeps the world going');
  const n0 = ammo();
  at('pointerup', 250, 700, 2);
  check(await waitFor(() => st().asleep, 1500), 'both up: all stops');
  const s3 = st(), f3 = frames;
  await sleep(400);
  check(st().leveltime === s3.leveltime && frames === f3 && ammo() === n0, 'and stays stopped; the long turn was no tap');
  shot('live.png');
  // A tap, from a standstill.
  at('pointerdown', 300, 700, 3); await sleep(60); at('pointerup', 302, 701, 3);
  await sleep(50); await waitFor(() => st().asleep, 3000);
  check(ammo() === n0 - 1 && held === 0, `a tap on the right stick fires one shot (${n0} -> ${ammo()})`);
  await sleep(400);
  at('pointerdown', 90, 700, 4); await sleep(60); at('pointerup', 90, 700, 4); await sleep(500);
  check(ammo() === n0 - 1, 'a tap on the left stick does not');
  // Tap, then hold: keeps firing, and steers meanwhile.
  at('pointerdown', 300, 700, 5); await sleep(60); at('pointerup', 300, 700, 5); await sleep(80);
  at('pointerdown', 300, 700, 6); at('pointermove', 340, 700, 6);
  const a5 = angle(); await sleep(1500);
  check(held === 1 && ammo() <= n0 - 4 && angle() !== a5, `tap and hold keeps firing while turning (${n0 - 1 - ammo()} shots)`);
  at('pointerup', 340, 700, 6);
  await waitFor(() => st().asleep, 3000);
  await tap('i'.charCodeAt(0));
  await waitFor(() => ui() === UI.bag && st().asleep, 2000);
  const s6 = st(), ammo6 = ammo();
  at('pointerdown', 90, 700, 7); at('pointermove', 90, 640, 7); await sleep(300); at('pointerup', 90, 640, 7);
  check(shownControls === 2 && st().leveltime === s6.leveltime && steps.length === 1 && steps[0] === -1, 'with the bag open the world stands still, and a push up is one step up');
  await tap(27); await sleep(300);
  // The pause menu, on the sticks alone.
  await tap(27);
  await waitFor(() => ui() === UI.pause && st().asleep, 2000);
  steps.length = 0;
  at('pointerdown', 90, 700, 8); at('pointermove', 90, 750, 8); await sleep(120);
  check(steps.length === 1 && steps[0] === 1, 'in a menu, the left stick down moves the choice down once');
  await sleep(800);
  at('pointerup', 90, 750, 8);
  const n8 = steps.length;
  check(n8 >= 4 && n8 <= 6, `held, it goes on (${n8})`);
  await sleep(300);
  check(steps.length === n8, 'and stops when let go');
  at('pointerdown', 300, 700, 9); at('pointermove', 300, 640, 9); await sleep(100 + 380 + 140 * (n8 - 2));
  at('pointerup', 300, 640, 9);
  const left = steps.reduce((a, b) => a + b, 0);
  for (let i = 0; i < Math.abs(left); i++) press(left > 0 ? 0xad : 0xaf);
  check(steps[n8] === -1 && chosen === 0, 'the right stick moves the choice too, and that is no tap');
  await sleep(200);
  at('pointerdown', 300, 700, 10); await sleep(60); at('pointerup', 300, 700, 10);
  check(await waitFor(() => ui() === UI.none && st().asleep, 2000) && chosen === 1 && held === 1 && ammo() === ammo6, 'a tap on the right stick chooses: Resume, without a shot');
  // A level gained raises a trait by itself, and says so over the view.
  const t9 = mod._gh_state(49);
  mod._gh_test(10, 100);
  await sleep(300); await waitFor(() => st().asleep, 2000);
  check(ui() === UI.none && mod._gh_state(49) === t9 + 100, `a level up needs no answer (${t9} -> ${mod._gh_state(49)})`);
  shot('levelup.png');
  mod._gh_test(19, 0);                // given while paused, so not saved yet
  // The run comes back where it was left.
  const w6 = mod._gh_state(54);
  mod = await boot();
  await waitFor(() => ui() === UI.title && st().asleep, 8000);
  await tap(13);
  await waitFor(() => st().active && st().asleep, 8000);
  check(mod._gh_state(60) === 1 && mod._gh_state(54) === w6, 'Continue brings the full-speed run back exactly');
}
last = indoor;

// The crater cave, at full speed: walk in with one held thumb, take a relic at its
// end, come out above the outpost, and continue a run saved down there.
slots[0] = null;
mod = await boot();
await waitFor(() => ui() === UI.title && st().asleep, 8000);
mod._gh_tap(160, 82);
await waitFor(() => mod._gh_state(63) > 10, 5000);
await tap(13);
await waitFor(() => mod._gh_state(63) === 0 && st().asleep, 3000);
{
  // A game's first minute: something comes that he can't beat, and he wakes where it began.
  const from = st();
  mod._gh_stick(0, 0, 0, 1);
  await waitFor(() => mod._gh_state(63) === 0 && st().leveltime > 35 * 6, 12000); shot('begin.png');
  check(await waitFor(() => ui() === UI.dead, 60000), 'and he falls soon after');
  mod._gh_stick(0, 0, 0, 0);
  await waitFor(() => st().asleep, 3000); shot('fallen.png');
  mod = await boot();
  await waitFor(() => ui() === UI.title && st().asleep, 8000);
  await tap(13);
  check(await waitFor(() => st().active && st().asleep && ui() === UI.none, 8000) && mod._gh_state(15) === 80 && st().x === from.x && st().y === from.y, 'Continue wakes him where the game began');
  shot('woken.png');
}
{
  const place = () => mod._gh_state(66), relic = () => mod._gh_state(64);
  const walk = async (cell, facing, until, ms) => {
    mod._gh_test(14, cell); mod._gh_test(15, facing);
    mod._gh_stick(50, 0, 0, 1);
    const done = await waitFor(until, ms);
    return done;
  };
  const stop = async () => { mod._gh_stick(0, 0, 0, 0); return waitFor(() => st().asleep, 3000); };
  mod._gh_test(6, 132); mod._gh_test(2, 0);     // nothing about to disturb it
  check(place() === 0 && mod._gh_state(60) === 1, 'Ochre Reach at full speed starts on the surface');
  check(await walk(1134, 1, () => place() === 1, 4000), 'walking into the crater\'s wall leads into the cave');
  // (the place changes a moment before its level is there)
  check(await waitFor(() => st().y > 4 * 64 && st().y < 20 * 64, 4000), 'and the same held thumb walks on inside');
  check(await stop() && st().active, 'lifting it stops the cave as well');
  shot('cave.png');
  const w = mod._gh_state(54), x0 = st().x;
  mod = await boot();
  await waitFor(() => ui() === UI.title && st().asleep, 8000);
  await tap(13);
  check(await waitFor(() => st().active && st().asleep, 8000) && place() === 1 && mod._gh_state(54) === w && st().x === x0, 'Continue brings a run in the cave back exactly');
  mod._gh_test(6, 132); mod._gh_test(2, 0);
  check(await walk(2443, 1, () => relic() !== 0, 4000), `walking into a relic takes it (${relic()})`);
  await stop(); await sleep(100); shot('relic.png');
  check(await walk(2942, 0, () => place() === 0, 4000), 'the far end leads out');
  await waitFor(() => st().y >> 6 === 43, 4000);
  await stop();
  check(st().y >> 6 === 43 && st().x >> 6 >= 11 && st().x >> 6 < 16, 'above the outpost');
  shot('hatch.png');

  // Off the moon: the ship leaves, he is aboard; the page is closed there and opened
  // again; then through the stop and down to the next moon.
  let controls = -1;
  mod.ghControls = (m) => { controls = m; };
  mod._gh_test(30, 0);
  check(await waitFor(() => place() === 6, 6000), 'up the stair behind the beacon stands a ship');
  await sleep(300); shot('wayoff.png');
  mod._gh_test(24, 0);
  check(await waitFor(() => mod._gh_state(63) > 60, 6000), 'it starts');
  shot('leaving.png');
  check(await waitFor(() => mod._gh_state(63) > 160, 8000), 'and it goes up into space');
  shot('space.png');
  check(await waitFor(() => place() === 3 && ui() === UI.radio && st().asleep, 12000), 'then he is aboard, and somebody calls');
  shot('radio.png');
  check(controls === 4, `aboard there are sticks for menus and a way to the menu (${controls})`);
  mod = await boot();
  await waitFor(() => ui() === UI.title && st().asleep, 8000);
  await tap(13);
  check(await waitFor(() => place() === 3 && ui() === UI.radio && st().asleep, 12000), 'closed there, Continue leads back aboard');
  let round = new Set();
  for (let i = 0; i < 40 && ui() !== UI.land; i++) {
    round.add(ui());
    if (ui() === UI.refit) shot('refit.png');
    if (ui() === UI.chart) shot('chart.png');
    await tap(13); await sleep(120); await waitFor(() => st().asleep, 3000);
  }
  check(round.has(UI.ship) && round.has(UI.refit) && round.has(UI.chart) && ui() === UI.land, `the stop goes from the radio over the workbench to the chart (${[...round]})`);
  shot('land.png');
  await tap(13);
  check(await waitFor(() => mod._gh_state(63) > 60 && place() === 0, 8000), 'and from there down to another moon');
  shot('landing2.png');
  await tap(13);
  check(await waitFor(() => mod._gh_state(63) === 0 && st().asleep && ui() === UI.none, 6000), 'where he can walk');
  shot('moon2.png');

  // Down under its light, dead there, awake above by the stairs, and a page closed and
  // opened again in between.
  const cell = mod._gh_test(26, 3);
  mod._gh_stick(50, 0, 0, 1);
  check(await waitFor(() => place() === 4, 6000), 'the stairs under the light lead into the vault');
  await stop(); await sleep(100); shot('vault.png');
  mod._gh_test(13, 0);
  mod._gh_stick(0, 0, 0, 1);
  check(await waitFor(() => ui() === UI.dead && place() === 0, 8000), 'dead down there he comes to above');
  mod._gh_stick(0, 0, 0, 0);
  await waitFor(() => st().asleep, 3000); shot('dead.png');
  mod = await boot();
  await waitFor(() => ui() === UI.title && st().asleep, 8000);
  await tap(13);
  check(await waitFor(() => st().active && st().asleep, 8000) && place() === 0 && ui() === UI.none
    && Math.abs((st().x >> 6) - Math.floor(cell / 100)) + Math.abs((st().y >> 6) - cell % 100) < 4 && mod._gh_state(15) > 0, 'by the stairs, and Continue brings that back');
  shot('awake.png');
}
last = indoor;

if (!last) { console.error('FAIL: no frame drawn'); process.exit(1); }
let lit = 0; for (let i = 0; i < last.data.length; i += 4) if (last.data[i] | last.data[i + 1] | last.data[i + 2]) lit++;
writeFileSync(absPng, png(last));
console.log(`frames=${frames} size=${last.width}x${last.height} litPixels=${lit} sfxPlays=${sfx.plays} sfxKinds=${sfx.lumps.size} badSfx=${sfx.bad} -> ${outPng}`);
check(lit > 1000, 'frame has a picture');
check(sfx.plays > 0 && sfx.bad === 0, 'sound effects play');
process.exit(fails.length ? 1 : 0);
