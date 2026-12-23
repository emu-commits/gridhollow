// Headless smoke test: runs the engine in Node with a fake <canvas>, presses
// Enter a few times to start a new game, and writes the last frame as a PNG.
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
const press = (code, at) => { setTimeout(() => mod._gh_key(1, code), at); setTimeout(() => mod._gh_key(0, code), at + 120); };
// Title -> menu -> New Game -> episode -> skill, then walk forward.
[1500, 2200, 2900, 3600, 4300].forEach((t) => press(13, t));
setTimeout(() => mod._gh_key(1, 0xad), 6000);
setTimeout(() => {
  if (!last) { console.error('FAIL: no frame drawn'); process.exit(1); }
  let lit = 0; for (let i = 0; i < last.data.length; i += 4) if (last.data[i] | last.data[i + 1] | last.data[i + 2]) lit++;
  writeFileSync(absPng, png(last));
  console.log(`frames=${frames} size=${last.width}x${last.height} litPixels=${lit} sfxPlays=${sfx.plays} sfxKinds=${sfx.lumps.size} badSfx=${sfx.bad} -> ${outPng}`);
  process.exit(lit > 1000 && sfx.plays > 0 && sfx.bad === 0 ? 0 : 1);
}, 8000);
