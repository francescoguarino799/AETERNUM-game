#!/usr/bin/env node
// Heraldry, phase 2.12.1 (docs/reports/gui/PHASE_2_12_1_FLAGS.md): the quality of every image of the registry as the game
// decodes it (aeternum_heraldry decode, the same stb decoder): size against the registry, proportions, transparency,
// transparent margins, and how the outer edge reads on a light and on a dark background. It measures; it changes nothing.
//
//   node scripts/heraldry/image_quality.js [root] [--tool=build/ci/bin/aeternum_heraldry.exe] [--out=dir]
//
// Writes data/heraldry/image_quality.{json,md}; with --out, also a copy there.
'use strict';
const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFileSync } = require('child_process');

const argv = process.argv.slice(2);
const root = path.resolve(argv.find(a => !a.startsWith('--')) || path.resolve(__dirname, '..', '..'));
const opt = k => (argv.find(a => a.startsWith(`--${k}=`)) || '').slice(k.length + 3);
const tool = opt('tool') || ['build/ci/bin/aeternum_heraldry.exe', 'build/release/bin/aeternum_heraldry.exe', 'build/ci/bin/aeternum_heraldry']
  .map(p => path.join(root, p)).find(p => fs.existsSync(p));
if (!tool) { console.error('aeternum_heraldry not found: build it or pass --tool='); process.exit(2); }
const outDir = opt('out');

const registry = JSON.parse(fs.readFileSync(path.join(root, 'data/heraldry/heraldry.json'), 'utf8')).records;
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'aeternum-quality-'));
const lum = (r, g, b) => (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255;

function measure(file) {
  const raw = path.join(tmp, 'img.rgba');
  execFileSync(tool, ['decode', path.join(root, file), raw], { stdio: 'ignore' });
  const buf = fs.readFileSync(raw);
  if (buf.toString('latin1', 0, 4) !== 'RGBA') throw new Error(file + ': not decoded');
  const w = buf.readUInt32LE(4), h = buf.readUInt32LE(8), px = buf.subarray(12);
  const a = (x, y) => px[(y * w + x) * 4 + 3];
  let translucent = 0, transparent = 0;
  for (let i = 0; i < w * h; ++i) {
    const al = px[i * 4 + 3];
    if (al === 0) ++transparent;
    else if (al < 255) ++translucent;
  }
  // Transparent margins: whole rows or columns of nothing at each side.
  const emptyRow = y => { for (let x = 0; x < w; ++x) if (a(x, y) > 8) return false; return true; };
  const emptyCol = x => { for (let y = 0; y < h; ++y) if (a(x, y) > 8) return false; return true; };
  let top = 0, bottom = 0, left = 0, right = 0;
  while (top < h && emptyRow(top)) ++top;
  while (bottom < h - top && emptyRow(h - 1 - bottom)) ++bottom;
  while (left < w && emptyCol(left)) ++left;
  while (right < w - left && emptyCol(w - 1 - right)) ++right;
  // The outer edge as it meets the background: for each row and column, the first opaque pixel from each side.
  let sum = 0, n = 0, light = 0, dark = 0;
  const edge = (x, y) => {
    const i = (y * w + x) * 4, l = lum(px[i], px[i + 1], px[i + 2]);
    sum += l; ++n;
    if (l > 0.85) ++light;
    if (l < 0.15) ++dark;
  };
  for (let y = 0; y < h; y += Math.max(1, Math.floor(h / 64))) {
    let x = 0; while (x < w && a(x, y) < 128) ++x; if (x < w) edge(x, y);
    x = w - 1; while (x >= 0 && a(x, y) < 128) --x; if (x >= 0) edge(x, y);
  }
  for (let x = 0; x < w; x += Math.max(1, Math.floor(w / 64))) {
    let y = 0; while (y < h && a(x, y) < 128) ++y; if (y < h) edge(x, y);
    y = h - 1; while (y >= 0 && a(x, y) < 128) --y; if (y >= 0) edge(x, y);
  }
  return {
    width: w, height: h, aspect: +(w / h).toFixed(3), transparent_share: +(transparent / (w * h)).toFixed(3), translucent_share: +(translucent / (w * h)).toFixed(3),
    margins: { top, bottom, left, right }, edge_luminance: n ? +(sum / n).toFixed(3) : null,
    edge_light_share: n ? +(light / n).toFixed(3) : null, edge_dark_share: n ? +(dark / n).toFixed(3) : null,
  };
}

const rows = [];
for (const r of registry)
  for (const s of r.symbols || []) {
    const m = measure(s.file);
    const issues = [];
    if (m.width !== s.width || m.height !== s.height) issues.push(`dimensioni ${m.width}×${m.height} diverse dal registro ${s.width}×${s.height}`);
    if (s.kind === 'flag' && m.aspect < 1) issues.push('bandiera più alta che larga: verificare l\'orientamento (uno stendardo verticale può esserlo davvero)');
    if (s.kind === 'flag' && m.transparent_share > 0.05) issues.push('bandiera con aree trasparenti (forma non rettangolare o margini)');
    const margin = Math.max(m.margins.top, m.margins.bottom, m.margins.left, m.margins.right);
    if (margin > Math.max(m.width, m.height) * 0.05) issues.push(`margine trasparente fino a ${margin} px: l'immagine occupa meno del suo riquadro`);
    if (m.edge_light_share > 0.6) issues.push('bordo quasi bianco: su fondo chiaro serve la cornice' + (s.kind === 'flag' ? ' (il gioco la disegna per le bandiere)' : ''));
    if (m.edge_dark_share > 0.6) issues.push('bordo quasi nero: su fondo scuro serve la cornice' + (s.kind === 'flag' ? ' (il gioco la disegna per le bandiere)' : ''));
    rows.push({ entity: r.entity, file: s.file, kind: s.kind, insignia: s.insignia || '', ...m, issues });
  }
fs.rmSync(tmp, { recursive: true, force: true });

const flags = rows.filter(x => x.kind === 'flag');
const summary = {
  generated_by: 'scripts/heraldry/image_quality.js (phase 2.12.1)', images: rows.length, flags: flags.length,
  size_mismatch: rows.filter(x => x.issues.some(i => i.startsWith('dimensioni'))).length,
  flags_taller_than_wide: flags.filter(x => x.aspect < 1).map(x => x.file),
  flags_with_transparency: flags.filter(x => x.transparent_share > 0.05).map(x => x.file),
  wide_transparent_margins: rows.filter(x => x.issues.some(i => i.startsWith('margine'))).map(x => x.file),
  light_edge: rows.filter(x => x.edge_light_share > 0.6).map(x => x.file),
  dark_edge: rows.filter(x => x.edge_dark_share > 0.6).map(x => x.file),
  flag_aspects: [...new Set(flags.map(x => x.aspect))].sort((p, q) => p - q),
};
const json = JSON.stringify({ summary, images: rows }, null, 1) + '\n';
fs.writeFileSync(path.join(root, 'data/heraldry/image_quality.json'), json);
const md = ['# Qualità delle immagini araldiche', '', 'Generato da \x60scripts/heraldry/image_quality.js\x60 (fase 2.12.1), con il decodificatore del gioco.', '',
  `Immagini ${summary.images}, di cui bandiere e insegne su drappo ${summary.flags}. Dimensioni diverse dal registro: ${summary.size_mismatch}.`, '',
  '| Entità | File | Tipo | Dimensioni | Proporzione | Trasparente | Margini (a, b, s, d) | Bordo: luminanza, chiaro, scuro | Note |', '|---|---|---|---|---|---|---|---|---|',
  ...rows.map(x => `| ${x.entity} | ${x.file.replace('assets/heraldry/', '')} | ${x.insignia || x.kind} | ${x.width}×${x.height} | ${x.aspect} | ${x.transparent_share} | ${x.margins.top}, ${x.margins.bottom}, ${x.margins.left}, ${x.margins.right} | ${x.edge_luminance}, ${x.edge_light_share}, ${x.edge_dark_share} | ${x.issues.join('; ')} |`)];
fs.writeFileSync(path.join(root, 'data/heraldry/image_quality.md'), md.join('\n') + '\n');
if (outDir) {
  fs.mkdirSync(path.resolve(root, outDir), { recursive: true });
  fs.writeFileSync(path.join(path.resolve(root, outDir), 'image_quality.json'), json);
}
console.log(JSON.stringify(summary, null, 1));
