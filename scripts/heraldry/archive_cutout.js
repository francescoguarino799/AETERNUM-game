#!/usr/bin/env node
// Heraldry, phase 2.12 (docs/reports/gui/PHASE_2_12_HERALDRY_RESEARCH.md): one shield cut out of a manuscript an archive
// publishes through IIIF, with nothing of its neighbours. Armorials draw shields close together (and, as the Zurich
// armorial, tilted): a rectangle would keep pieces of the next arms, the helmet or the crest. So:
//   1. the region (full-resolution pixels of the canvas) is asked of the IIIF image server at a given width (JPEG);
//   2. the game's own decoder turns it into RGBA (aeternum_heraldry decode, stb_image: no other program);
//   3. from a seed inside the shield, a flood fill takes every pixel that is not ink (luma below `ink`), stopping at the
//      shield's black outline; the fill must not reach the edge of the region (a broken outline): then it stops with an
//      error;
//      With `close`, the ink is first grown by that many pixels (a morphological closing), so that gaps of worn ink in
//      the outline do not let the fill out;
//   4. the mask is grown by `close` + `outline` pixels so that the outline itself is kept, cut to its bounding box; every pixel
//      outside the mask is transparent; the colours inside are the archive's, untouched;
//   5. written as PNG (RGBA, deflate).
// Every parameter is recorded in scripts/heraldry/review.js, so the image can be made again from the archive.
//   node scripts/heraldry/archive_cutout.js '{"image":"<IIIF base>","region":[x,y,w,h],"width":600,"seed":[x,y],"ink":80,"close":3,"outline":6}' out.png
'use strict';
const fs = require('fs');
const os = require('os');
const path = require('path');
const zlib = require('zlib');
const { execFileSync } = require('child_process');

const UA = { 'User-Agent': 'AeternumHeraldry/1.0 (open-source game; heraldic pipeline)' };
const sleep = ms => new Promise(r => setTimeout(r, ms));

async function download(url) {
  for (let attempt = 1; ; attempt++) {
    let r;
    try { r = await fetch(url, { headers: UA, signal: AbortSignal.timeout(60000) }); } catch (e) { r = { ok: false, status: e.name }; }
    if (r.ok) return Buffer.from(await r.arrayBuffer());
    if (attempt >= 4) throw new Error(`${r.status} ${url}`);
    await sleep(5000 * attempt);
  }
}

// The IIIF Image API 2 request for the region at the given width.
const regionUrl = c => `${c.image}/${c.region.join(',')}/${c.width},/0/default.jpg`;

function decode(tool, jpeg) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'aeternum-cutout-'));
  try {
    const inFile = path.join(dir, 'in.jpg'), outFile = path.join(dir, 'out.rgba');
    fs.writeFileSync(inFile, jpeg);
    execFileSync(tool, ['decode', inFile, outFile]);
    const raw = fs.readFileSync(outFile);
    if (raw.toString('latin1', 0, 4) !== 'RGBA') throw new Error('decoder output');
    return { width: raw.readUInt32LE(4), height: raw.readUInt32LE(8), rgba: raw.subarray(12) };
  } finally { fs.rmSync(dir, { recursive: true, force: true }); }
}

function cutout(img, c) {
  const { width: W, height: H, rgba } = img;
  const ink = new Uint8Array(W * H);
  for (let i = 0; i < W * H; i++) {
    const luma = 0.299 * rgba[4 * i] + 0.587 * rgba[4 * i + 1] + 0.114 * rgba[4 * i + 2];
    ink[i] = luma < c.ink ? 1 : 0;
  }
  // A square neighbourhood of `r` pixels (two passes): used to close the outline and to keep it.
  const grow = (src, r) => {
    const tmp = new Uint8Array(W * H), out = new Uint8Array(W * H);
    for (let y = 0; y < H; y++) {
      let run = -1e9;
      for (let x = 0; x < W; x++) { if (src[y * W + x]) run = x; tmp[y * W + x] = x - run <= r ? 1 : 0; }
      run = 1e9;
      for (let x = W - 1; x >= 0; x--) { if (src[y * W + x]) run = x; if (run - x <= r) tmp[y * W + x] = 1; }
    }
    for (let x = 0; x < W; x++) {
      let run = -1e9;
      for (let y = 0; y < H; y++) { if (tmp[y * W + x]) run = y; out[y * W + x] = y - run <= r ? 1 : 0; }
      run = 1e9;
      for (let y = H - 1; y >= 0; y--) { if (tmp[y * W + x]) run = y; if (run - y <= r) out[y * W + x] = 1; }
    }
    return out;
  };
  // Worn ink leaves gaps in the outline: the ink grown by `close` pixels closes gaps up to twice that (closing).
  const wall = c.close ? grow(ink, c.close) : ink;
  const [sx, sy] = c.seed;
  if (wall[sy * W + sx]) throw new Error('the seed is on ink');
  // Flood fill (4-connected) over what is not ink.
  const fill = new Uint8Array(W * H);
  const stack = [sy * W + sx];
  fill[stack[0]] = 1;
  let area = 0, leak = false;
  while (stack.length) {
    const p = stack.pop();
    ++area;
    const x = p % W, y = (p - x) / W;
    if (x === 0 || y === 0 || x === W - 1 || y === H - 1) leak = true;
    for (const q of [x > 0 ? p - 1 : -1, x < W - 1 ? p + 1 : -1, y > 0 ? p - W : -1, y < H - 1 ? p + W : -1])
      if (q >= 0 && !fill[q] && !wall[q]) { fill[q] = 1; stack.push(q); }
  }
  if (leak) throw new Error('the fill reached the edge of the region: the outline is not closed there');
  // Grown back by what the closing took, and by `outline` more: the black outline is part of the shield.
  const grown = grow(fill, (c.close || 0) + c.outline);
  // Ink inside the shield (a stain, a dot of the drawing) is part of it: whatever the outside cannot reach is kept.
  const outside = new Uint8Array(W * H);
  const edge = [];
  for (let x = 0; x < W; x++) edge.push(x, (H - 1) * W + x);
  for (let y = 0; y < H; y++) edge.push(y * W, y * W + W - 1);
  for (const p of edge) if (!grown[p] && !outside[p]) { outside[p] = 1; stack.push(p); }
  while (stack.length) {
    const p = stack.pop();
    const x = p % W, y = (p - x) / W;
    for (const q of [x > 0 ? p - 1 : -1, x < W - 1 ? p + 1 : -1, y > 0 ? p - W : -1, y < H - 1 ? p + W : -1])
      if (q >= 0 && !outside[q] && !grown[q]) { outside[q] = 1; stack.push(q); }
  }
  const mask = outside.map(v => (v ? 0 : 1));
  let x0 = W, y0 = H, x1 = -1, y1 = -1;
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) if (mask[y * W + x]) { x0 = Math.min(x0, x); y0 = Math.min(y0, y); x1 = Math.max(x1, x); y1 = Math.max(y1, y); }
  if (x0 === 0 || y0 === 0 || x1 === W - 1 || y1 === H - 1) throw new Error('the shield touches the edge of the region: ask a larger region');
  const w = x1 - x0 + 1, h = y1 - y0 + 1;
  const rows = [];
  let kept = 0;
  for (let y = y0; y <= y1; y++) {
    const row = Buffer.alloc(1 + 4 * w);
    for (let x = x0; x <= x1; x++) {
      const i = y * W + x, o = 1 + 4 * (x - x0);
      if (!mask[i]) continue;
      rgba.copy(row, o, 4 * i, 4 * i + 3);
      row[o + 3] = 255;
      ++kept;
    }
    rows.push(row);
  }
  return { rows, width: w, height: h, fill_area: area, kept, box: [x0, y0, w, h] };
}

const crcTable = (() => { const t = new Uint32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; } return t; })();
const crc32 = b => { let c = 0xFFFFFFFF; for (const x of b) c = crcTable[(c ^ x) & 0xFF] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; };
function chunk(type, data) {
  const len = Buffer.alloc(4); len.writeUInt32BE(data.length);
  const td = Buffer.concat([Buffer.from(type, 'latin1'), data]);
  const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(td));
  return Buffer.concat([len, td, crc]);
}
function png(cut) {
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(cut.width, 0); ihdr.writeUInt32BE(cut.height, 4);
  ihdr[8] = 8; ihdr[9] = 6;
  return Buffer.concat([Buffer.from([0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A]), chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(Buffer.concat(cut.rows), { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
}

// The cutout as a PNG, from the archive (needs the network and the built tool).
async function archiveCutout(c, tool) {
  const jpeg = await download(regionUrl(c));
  const cut = cutout(decode(tool, jpeg), c);
  return { png: png(cut), url: regionUrl(c), width: cut.width, height: cut.height, fill_area: cut.fill_area, kept: cut.kept, box: cut.box };
}

function findTool(root) {
  for (const p of ['build/release/bin/aeternum_heraldry.exe', 'build/release/bin/aeternum_heraldry', 'build/ci/bin/aeternum_heraldry.exe', 'build/ci/bin/aeternum_heraldry'])
    if (fs.existsSync(path.join(root, p))) return path.join(root, p);
  throw new Error('aeternum_heraldry not built (it decodes the archive\'s JPEG)');
}

module.exports = { archiveCutout, regionUrl, findTool };

if (require.main === module) {
  (async () => {
    const c = JSON.parse(process.argv[2]);
    const r = await archiveCutout(c, findTool(path.resolve(__dirname, '..', '..')));
    fs.writeFileSync(process.argv[3], r.png);
    console.log(JSON.stringify({ ...r, png: r.png.length }));
  })().catch(e => { console.error(e.message); process.exit(1); });
}
