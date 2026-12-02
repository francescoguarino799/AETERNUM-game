#!/usr/bin/env node
// Heraldry, phase 2.12.2 (Figma studio; docs/reports/gui/PHASE_2_12_2_FIGMA_STUDIO.md): the exports of a design drawn in
// the Figma file "AETERNUM — HERALDRY STUDIO" carry what surrounds the node on the canvas: the MCP export of a nested node
// paints the canvas (#F5F5F5), the section panel and the slot behind it, so the PNG is opaque and the SVG has three
// rectangles that are not the design. This removes them, and nothing else:
//   SVG: the <rect> elements whose fill is one of the context colours (canvas, panel, slot) are dropped;
//   both: trimmed to the drawing (the PNG's opaque box, 1 px of margin; the SVG's viewBox moved to the same box);
//   PNG: the slot colour is taken away from the outside: a flood fill from the border over pixels of that colour (within
//        `tol`), stopped by the shield's dark outline; the anti-aliased pixels at the edge get the alpha that undoes their
//        blend with the slot colour (their colour is the outline's). Inside the outline every pixel is untouched.
//
//   node scripts/heraldry/figma_export_clean.js <in.svg> <out.svg> <in.png> <out.png>
'use strict';
const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFileSync } = require('child_process');
const { png } = require('./design.js');

const CONTEXT_FILLS = ['#F5F5F5', '#18251F', '#ECE2C8'];  // canvas, section panel, slot (00 — Design System colours)
const SLOT = [236, 226, 200];

function cleanSvg(text) {
  let removed = 0;
  const out = text.replace(/<rect\b[^>]*\bfill="(#[0-9A-Fa-f]{6})"[^>]*\/>\s*/g, (m, fill) => {
    if (!CONTEXT_FILLS.includes(fill.toUpperCase())) return m;
    ++removed;
    return '';
  });
  if (removed !== 3) throw new Error(`expected the 3 context rectangles, found ${removed}`);
  return out;
}

function decode(file) {
  const root = path.resolve(__dirname, '..', '..');
  const tool = ['build/ci/bin/aeternum_heraldry.exe', 'build/release/bin/aeternum_heraldry.exe'].map(p => path.join(root, p)).find(p => fs.existsSync(p));
  const tmp = path.join(os.tmpdir(), `figma-clean-${process.pid}.rgba`);
  execFileSync(tool, ['decode', file, tmp]);
  const b = fs.readFileSync(tmp);
  fs.rmSync(tmp, { force: true });
  return { w: b.readUInt32LE(4), h: b.readUInt32LE(8), px: Buffer.from(b.subarray(12)) };
}

function cleanPng(file, tol = 6) {
  const { w, h, px } = decode(file);
  const dist = i => Math.max(Math.abs(px[i * 4] - SLOT[0]), Math.abs(px[i * 4 + 1] - SLOT[1]), Math.abs(px[i * 4 + 2] - SLOT[2]));
  // Outside: flood from the border over the slot colour.
  const outside = new Uint8Array(w * h), stack = [];
  for (let x = 0; x < w; x++) for (const y of [0, h - 1]) stack.push(y * w + x);
  for (let y = 0; y < h; y++) for (const x of [0, w - 1]) stack.push(y * w + x);
  while (stack.length) {
    const i = stack.pop();
    if (outside[i] || dist(i) > tol) continue;
    outside[i] = 1;
    const x = i % w, y = (i - x) / w;
    if (x > 0) stack.push(i - 1);
    if (x < w - 1) stack.push(i + 1);
    if (y > 0) stack.push(i - w);
    if (y < h - 1) stack.push(i + w);
  }
  // The outline's colour: the darkest pixels next to the outside.
  let ink = null, best = 1e9;
  const edge = [];
  for (let i = 0; i < w * h; i++) {
    if (outside[i]) continue;
    const x = i % w, y = (i - x) / w;
    const touches = (x > 0 && outside[i - 1]) || (x < w - 1 && outside[i + 1]) || (y > 0 && outside[i - w]) || (y < h - 1 && outside[i + w]);
    if (!touches) continue;
    edge.push(i);
    const l = px[i * 4] + px[i * 4 + 1] + px[i * 4 + 2];
    if (l < best) { best = l; ink = [px[i * 4], px[i * 4 + 1], px[i * 4 + 2]]; }
  }
  for (let i = 0; i < w * h; i++) if (outside[i]) px[i * 4 + 3] = 0;
  // Edge pixels: p = a·ink + (1−a)·slot → a, and the colour becomes the ink's.
  let blended = 0;
  for (const i of edge) {
    const span = [0, 1, 2].map(c => SLOT[c] - ink[c]).reduce((s, v) => s + Math.abs(v), 0);
    const a = Math.min(1, Math.max(0, [0, 1, 2].reduce((s, c) => s + Math.abs(SLOT[c] - px[i * 4 + c]), 0) / span));
    if (a >= 0.98) continue;
    px[i * 4] = ink[0]; px[i * 4 + 1] = ink[1]; px[i * 4 + 2] = ink[2];
    px[i * 4 + 3] = Math.round(a * 255);
    ++blended;
  }
  // Trimmed to the drawing: the frame cut in Figma can be larger than the shield (its render bounds), and a margin of
  // nothing would make the shield smaller in its slot in the game. 1 px of transparent margin is kept.
  let x0 = w, y0 = h, x1 = -1, y1 = -1;
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) if (px[(y * w + x) * 4 + 3] > 0) { x0 = Math.min(x0, x); y0 = Math.min(y0, y); x1 = Math.max(x1, x); y1 = Math.max(y1, y); }
  x0 = Math.max(0, x0 - 1); y0 = Math.max(0, y0 - 1); x1 = Math.min(w - 1, x1 + 1); y1 = Math.min(h - 1, y1 + 1);
  const tw = x1 - x0 + 1, th = y1 - y0 + 1, out = Buffer.alloc(tw * th * 4);
  for (let y = 0; y < th; y++) px.copy(out, y * tw * 4, ((y + y0) * w + x0) * 4, ((y + y0) * w + x1 + 1) * 4);
  let transparent = 0;
  for (let i = 0; i < tw * th; i++) transparent += out[i * 4 + 3] === 0 ? 1 : 0;
  return { buf: png(out, tw, th), w: tw, h: th, crop: [x0, y0, tw, th], transparent, blended, ink };
}

// The SVG framed on the same box as the PNG (its viewBox moved, nothing else).
function cropSvg(text, [x, y, w, h]) {
  const head = text.match(/<svg\b[^>]*>/)[0];
  const fixed = head.replace(/\bwidth="[^"]*"/, `width="${w}"`).replace(/\bheight="[^"]*"/, `height="${h}"`).replace(/\bviewBox="[^"]*"/, `viewBox="${x} ${y} ${w} ${h}"`);
  return text.replace(head, fixed);
}

module.exports = { cleanSvg, cleanPng, cropSvg };

if (require.main === module) {
  const [inSvg, outSvg, inPng, outPng] = process.argv.slice(2);
  const r = cleanPng(inPng);
  fs.writeFileSync(outPng, r.buf);
  fs.writeFileSync(outSvg, cropSvg(cleanSvg(fs.readFileSync(inSvg, 'utf8')), r.crop));
  console.log(JSON.stringify({ size: `${r.w}x${r.h}`, crop: r.crop, transparent_share: +(r.transparent / (r.w * r.h)).toFixed(3), edge_pixels_unblended: r.blended, outline: r.ink }));
}
