#!/usr/bin/env node
// Phase 2.2: which characters of the interface a TrueType font has. It reads the cmap table of each font (formats 4 and 12)
// and checks every character used by assets/localization/*.json plus a fixed test line, and says which characters the
// current game renderer would fold to ASCII (render/font.cpp packs only U+0020..U+017F).
//   node tools/ui_design/font_coverage.js FONT.ttf [FONT.ttf ...] [--json OUT]
// Exit 0: every font has every character; 1: some font misses some; 2: usage or unreadable file.
'use strict';
const fs = require('fs');
const path = require('path');

const ROOT = path.resolve(__dirname, '..', '..');
const RENDERER_LAST = 0x17f;  // kLast in src/render/font.cpp
const TEST = 'àèéìòù ÀÈÉÌÒÙ ç ñ ß æ œ € £ ’ ‘ “ ” « » — – … % ‰ · • × ÷ ° ± − 0123456789 ½';

function cmap(file) {
  const b = fs.readFileSync(file);
  const tables = b.readUInt16BE(4);
  let off = -1;
  for (let i = 0; i < tables; i++) { const r = 12 + i * 16; if (b.toString('latin1', r, r + 4) === 'cmap') off = b.readUInt32BE(r + 8); }
  if (off < 0) throw new Error(`${file}: no cmap table`);
  const n = b.readUInt16BE(off + 2);
  const subs = [];
  for (let i = 0; i < n; i++) { const r = off + 4 + i * 8; subs.push({ platform: b.readUInt16BE(r), encoding: b.readUInt16BE(r + 2), offset: off + b.readUInt32BE(r + 4) }); }
  const cps = new Set();
  for (const s of subs) {
    const fmt = b.readUInt16BE(s.offset);
    if (fmt === 4 && (s.platform === 3 || s.platform === 0)) {
      const seg = b.readUInt16BE(s.offset + 6) / 2, ends = s.offset + 14, starts = ends + seg * 2 + 2, deltas = starts + seg * 2, ranges = deltas + seg * 2;
      for (let i = 0; i < seg; i++) {
        const end = b.readUInt16BE(ends + i * 2), start = b.readUInt16BE(starts + i * 2), delta = b.readInt16BE(deltas + i * 2), ro = b.readUInt16BE(ranges + i * 2);
        for (let c = start; c <= end && c !== 0xffff; c++) {
          let g;
          if (ro === 0) g = (c + delta) & 0xffff;
          else { const gi = ranges + i * 2 + ro + (c - start) * 2; g = b.readUInt16BE(gi); if (g) g = (g + delta) & 0xffff; }
          if (g) cps.add(c);
        }
      }
    } else if (fmt === 12) {
      const groups = b.readUInt32BE(s.offset + 12);
      for (let i = 0; i < groups; i++) { const r = s.offset + 16 + i * 12; const a = b.readUInt32BE(r), z = b.readUInt32BE(r + 4); for (let c = a; c <= z; c++) cps.add(c); }
    }
  }
  return cps;
}

function needed() {
  const set = new Set();
  const add = s => { for (const ch of s) { const c = ch.codePointAt(0); if (c >= 0x20) set.add(c); } };
  add(TEST);
  const dir = path.join(ROOT, 'assets', 'localization');
  for (const f of fs.existsSync(dir) ? fs.readdirSync(dir).filter(f => f.endsWith('.json')) : []) {
    const j = JSON.parse(fs.readFileSync(path.join(dir, f), 'utf8'));
    for (const [k, v] of Object.entries(j)) if (!k.startsWith('$') && typeof v === 'string') add(v);
  }
  return [...set].sort((a, b) => a - b);
}

const show = c => `${String.fromCodePoint(c)} U+${c.toString(16).toUpperCase().padStart(4, '0')}`;
if (require.main === module) {
  const args = process.argv.slice(2);
  const j = args.indexOf('--json');
  const files = args.filter((a, i) => !a.startsWith('--') && args[i - 1] !== '--json');
  if (!files.length) { console.error('usage: font_coverage.js FONT.ttf ... [--json OUT]'); process.exit(2); }
  const want = needed();
  const beyond = want.filter(c => c > RENDERER_LAST);
  console.log(`${want.length} caratteri richiesti; ${beyond.length} oltre U+017F, che il renderer attuale riduce ad ASCII: ${beyond.map(show).join(', ')}`);
  const results = [];
  let missingAny = false;
  for (const f of files) {
    let cps;
    try { cps = cmap(f); } catch (e) { console.error(e.message); process.exit(2); }
    const missing = want.filter(c => !cps.has(c));
    missingAny = missingAny || missing.length > 0;
    results.push({ font: path.basename(f), glyphs: cps.size, missing: missing.map(show) });
    console.log(`${path.basename(f)}: ${cps.size} caratteri nel font; mancano ${missing.length}${missing.length ? ': ' + missing.map(show).join(', ') : ''}`);
  }
  if (j >= 0) fs.writeFileSync(args[j + 1], JSON.stringify({ required: want.map(show), beyond_renderer: beyond.map(show), results }, null, 1) + '\n');
  process.exit(missingAny ? 1 : 0);
}
module.exports = { cmap, needed };
