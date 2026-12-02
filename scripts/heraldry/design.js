#!/usr/bin/env node
// Heraldry, phase 2.12.2 (docs/reports/gui/PHASE_2_12_2_DESIGN_RULES.md): the project's own drawings of a symbol, for
// an entity whose arms a source describes (a blazon) but of which no image with a free licence exists. Written by hand
// as geometry (no image model, no other program): the same shapes give the SVG (the source, kept beside the image) and
// the PNG the game loads (an anti-aliased rasteriser here, 4x4 samples per pixel). The drawing follows the blazon and
// the rules of the design document: one shield shape, the tinctures below, a dark outline, no shading, no text.
//
//   node scripts/heraldry/design.js <design id> <out.png> [out.svg]
//
// Every design is declared in DESIGNS with its blazon, its sources and the choices the source leaves open; build.js
// writes it to assets/heraldry/<entity>/ and records the provenance (found_via "project_design").
'use strict';
const fs = require('fs');
const zlib = require('zlib');

// Tinctures (restrained, readable small; the same in every design of the project).
const T = {
  or: [212, 169, 58], argent: [242, 238, 228], gules: [178, 39, 45], azure: [43, 90, 158], sable: [38, 35, 31],
  vert: [61, 122, 58], purpure: [110, 61, 116], outline: [42, 36, 29],
};
const W = 240, H = 280;  // the shield's box (a heater shield, 6:7)

// Flattening of curves into polylines.
const quad = (p0, c, p1, n = 16) => Array.from({ length: n }, (_, i) => {
  const t = (i + 1) / n, u = 1 - t;
  return [u * u * p0[0] + 2 * u * t * c[0] + t * t * p1[0], u * u * p0[1] + 2 * u * t * c[1] + t * t * p1[1]];
});
const ellipseArc = (cx, cy, rx, ry, a0, a1, n = 24) => Array.from({ length: n + 1 }, (_, i) => {
  const a = a0 + (a1 - a0) * i / n;
  return [cx + rx * Math.cos(a), cy + ry * Math.sin(a)];
});

// The heater shield, inset by `d` pixels (the outline is the full shield, the field the inset one).
function shield(d = 0) {
  const x0 = d, x1 = W - d, y0 = d, side = H * 0.52, tip = [W / 2, H - d * 1.25];
  return [[x0, y0], [x1, y0], [x1, side], ...quad([x1, side], [x1, H * 0.86], tip), ...quad(tip, [x0, H * 0.86], [x0, side])];
}
const rect = (x, y, w, h) => [[x, y], [x + w, y], [x + w, y + h], [x, y + h]];

// A tower (San Marino): body, three merlons, a door; windows and the plume added by the design.
function tower(cx, base, w, h) {
  const x = cx - w / 2, top = base - h, m = w / 5, mh = h * 0.16;
  return [[x, base], [x, top], [x + m, top], [x + m, top - mh], [x + 2 * m, top - mh], [x + 2 * m, top], [x + 3 * m, top], [x + 3 * m, top - mh],
    [x + 4 * m, top - mh], [x + 4 * m, top], [x + w, top], [x + w, base]];
}
// An ostrich plume as a weathervane: a staff and a curved feather.
function plume(cx, y, s) {
  return [[cx - 1.2, y], [cx + 1.2, y], [cx + 1.2, y - s * 0.55], ...quad([cx + 1.2, y - s * 0.55], [cx + s * 0.75, y - s * 0.9], [cx + s * 0.15, y - s * 1.25]),
    ...quad([cx + s * 0.15, y - s * 1.25], [cx + s * 0.35, y - s * 0.8], [cx - 1.2, y - s * 0.55])];
}

// Each layer: { fill, polys: [polygon...], clip: true (inside the field) }.
const DESIGNS = {
  vallese: {
    entity: 'vallese',
    blazon: 'partito d\'argento e di rosso (Per pale argent and gules), senza le stelle',
    choices: 'la fonte dice «vessillo di guerra partito rosso e bianco» dei vescovi di Sion dal 1220 circa senza dire quale colore stia a destra: è seguito l\'ordine dello stemma moderno (argento a destra, rosso a sinistra); le stelle sono del XVI secolo e mancano',
    layers: () => [
      { fill: T.argent, polys: [rect(0, 0, W / 2, H)], clip: true },
      { fill: T.gules, polys: [rect(W / 2, 0, W / 2, H)], clip: true },
    ],
  },
  san_marino: {
    entity: 'san_marino',
    blazon: 'd\'azzurro, a tre monti di verde, ciascuno sormontato da una torre d\'argento finestrata di nero, con una piuma di struzzo d\'argento per banderuola',
    choices: 'i sigilli del XIV e XV secolo mostrano le tre torri con le piume sui monti, ma non hanno colori: gli smalti sono quelli dello stemma moderno; corona, rami e motto sono successivi e mancano',
    layers: () => {
      const mounts = [[W * 0.2, H * 0.80, W * 0.25, H * 0.20], [W * 0.5, H * 0.74, W * 0.25, H * 0.26], [W * 0.8, H * 0.80, W * 0.25, H * 0.20]];
      // A trimount (the three summits of Monte Titano): one outline, the middle summit higher, down to the base.
      const trimount = [[0, H], [0, H * 0.86], ...ellipseArc(W * 0.2, H * 0.90, W * 0.2, H * 0.10, Math.PI, 1.62 * Math.PI, 12),
        ...ellipseArc(W * 0.5, H * 0.92, W * 0.2, H * 0.18, 1.18 * Math.PI, 1.82 * Math.PI, 16),
        ...ellipseArc(W * 0.8, H * 0.90, W * 0.2, H * 0.10, 1.38 * Math.PI, 2 * Math.PI, 12), [W, H * 0.86], [W, H]];
      const hills = [trimount];
      const towers = mounts.map(([cx, top], i) => tower(cx, top + 8, i === 1 ? 36 : 30, i === 1 ? 92 : 76));
      const windows = mounts.flatMap(([cx, top], i) => {
        const h = i === 1 ? 92 : 76, w = i === 1 ? 36 : 30;
        return [rect(cx - w * 0.12, top + 6 - h * 0.62, w * 0.24, h * 0.18), rect(cx - w * 0.16, top + 6 - h * 0.24, w * 0.32, h * 0.24)];
      });
      const plumes = mounts.map(([cx, top], i) => plume(cx, top + 6 - (i === 1 ? 92 : 76) - (i === 1 ? 92 : 76) * 0.16, i === 1 ? 34 : 30));
      return [
        { fill: T.azure, polys: [rect(0, 0, W, H)], clip: true },
        { fill: T.argent, polys: plumes, clip: true },
        { fill: T.argent, polys: towers, clip: true },
        { fill: T.sable, polys: windows, clip: true },
        { fill: T.vert, polys: hills, clip: true },
      ];
    },
  },
};

// Even-odd scanline rasteriser with 4x4 samples per pixel; returns coverage 0..16 per pixel.
function coverage(polys, w, h) {
  const S = 4, out = new Uint8Array(w * h);
  const edges = [];
  for (const p of polys) for (let i = 0; i < p.length; i++) edges.push([p[i], p[(i + 1) % p.length]]);
  for (let sy = 0; sy < h * S; sy++) {
    const y = (sy + 0.5) / S, xs = [];
    for (const [a, b] of edges) if ((a[1] <= y) !== (b[1] <= y)) xs.push(a[0] + (y - a[1]) * (b[0] - a[0]) / (b[1] - a[1]));
    xs.sort((p, q) => p - q);
    const row = Math.floor(sy / S) * w;
    for (let k = 0; k + 1 < xs.length; k += 2) {
      const from = Math.max(0, Math.ceil(xs[k] * S - 0.5)), to = Math.min(w * S - 1, Math.floor(xs[k + 1] * S - 0.5));
      for (let sx = from; sx <= to; sx++) out[row + (sx >> 2)]++;
    }
  }
  return out;
}

function render(design) {
  const rgba = new Float32Array(W * H * 4);
  const paint = (cov, fill, alphaOf = i => cov[i] / 16) => {
    for (let i = 0; i < W * H; i++) {
      const a = alphaOf(i);
      if (a <= 0) continue;
      for (let c = 0; c < 3; c++) rgba[i * 4 + c] = rgba[i * 4 + c] * (1 - a) + fill[c] * a;
      rgba[i * 4 + 3] = rgba[i * 4 + 3] * (1 - a) + a;
    }
  };
  const outer = coverage([shield(0)], W, H), field = coverage([shield(5)], W, H);
  paint(outer, T.outline);
  for (const layer of design.layers()) {
    const cov = coverage(layer.polys, W, H);
    paint(cov, layer.fill, i => (cov[i] / 16) * (layer.clip ? field[i] / 16 : 1));
  }
  const px = Buffer.alloc(W * H * 4);
  for (let i = 0; i < W * H; i++) {
    const a = rgba[i * 4 + 3];
    px[i * 4 + 3] = Math.round(a * 255);
    for (let c = 0; c < 3; c++) px[i * 4 + c] = a > 0 ? Math.round(rgba[i * 4 + c] / a) : 0;
  }
  return px;
}

const crcTable = (() => { const t = new Uint32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; } return t; })();
const crc32 = b => { let c = 0xFFFFFFFF; for (const x of b) c = crcTable[(c ^ x) & 0xFF] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; };
const chunk = (type, data) => {
  const len = Buffer.alloc(4); len.writeUInt32BE(data.length);
  const td = Buffer.concat([Buffer.from(type, 'latin1'), data]);
  const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(td));
  return Buffer.concat([len, td, crc]);
};
function png(px, w = W, h = H) {
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = 6;
  const rows = [];
  for (let y = 0; y < h; y++) rows.push(Buffer.from([0]), px.subarray(y * w * 4, (y + 1) * w * 4));
  return Buffer.concat([Buffer.from([0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A]), chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(Buffer.concat(rows), { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
}

const hex = c => '#' + c.map(v => v.toString(16).padStart(2, '0')).join('');
const pathOf = polys => polys.map(p => 'M' + p.map(([x, y]) => `${+x.toFixed(2)},${+y.toFixed(2)}`).join('L') + 'Z').join('');
function svg(design, id) {
  const layers = design.layers().map(l => `<path fill="${hex(l.fill)}" fill-rule="evenodd"${l.clip ? ' clip-path="url(#field)"' : ''} d="${pathOf(l.polys)}"/>`).join('\n  ');
  return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${W} ${H}" width="${W}" height="${H}">
  <!-- AETERNUM, disegno del progetto (${id}): ${design.blazon}. Scritto a mano da scripts/heraldry/design.js, nessun generatore di immagini. -->
  <defs><clipPath id="field"><path d="${pathOf([shield(5)])}"/></clipPath></defs>
  <path fill="${hex(T.outline)}" d="${pathOf([shield(0)])}"/>
  ${layers}
</svg>
`;
}

function draw(id) {
  const d = DESIGNS[id];
  if (!d) throw new Error('no design ' + id);
  return { png: png(render(d)), svg: svg(d, id), width: W, height: H };
}

module.exports = { DESIGNS, draw, TINCTURES: T, png, coverage };  // coverage: also for originals.js (Priority 2)

if (require.main === module) {
  const [id, out, outSvg] = process.argv.slice(2);
  const r = draw(id);
  fs.writeFileSync(out, r.png);
  if (outSvg) fs.writeFileSync(outSvg, r.svg);
  console.log(`${id}: ${r.width}x${r.height} -> ${out}`);
}
