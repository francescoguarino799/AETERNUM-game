#!/usr/bin/env node
// Phase 2.11 (docs/reports/gui/PHASE_2_11_FONT_COVERAGE.md): which Vietnamese letters and combining marks each font file
// maps in its cmap table (formats 4 and 12). Reads the files only.
//   node tools/ui_design/cmap_vietnamese.js assets/fonts/*.ttf
'use strict';
const fs = require('fs');
function cmap(file) {
  const b = fs.readFileSync(file);
  const n = b.readUInt16BE(4);
  let off = -1;
  for (let i = 0; i < n; i++) { const r = 12 + 16 * i; if (b.toString('latin1', r, r + 4) === 'cmap') off = b.readUInt32BE(r + 8); }
  const set = new Set();
  const nt = b.readUInt16BE(off + 2);
  for (let i = 0; i < nt; i++) {
    const so = off + b.readUInt32BE(off + 4 + 8 * i + 4);
    const fmt = b.readUInt16BE(so);
    if (fmt === 4) {
      const segX2 = b.readUInt16BE(so + 6), ends = so + 14, starts = ends + segX2 + 2, deltas = starts + segX2, ro = deltas + segX2;
      for (let s = 0; s < segX2 / 2; s++) {
        const e = b.readUInt16BE(ends + 2 * s), st = b.readUInt16BE(starts + 2 * s), d = b.readInt16BE(deltas + 2 * s), r = b.readUInt16BE(ro + 2 * s);
        for (let c = st; c <= e && c !== 0xffff; c++) {
          let g;
          if (r === 0) g = (c + d) & 0xffff; else { const gi = ro + 2 * s + r + 2 * (c - st); g = b.readUInt16BE(gi); if (g) g = (g + d) & 0xffff; }
          if (g) set.add(c);
        }
      }
    } else if (fmt === 12) {
      const ng = b.readUInt32BE(so + 12);
      for (let g = 0; g < ng; g++) { const p = so + 16 + 12 * g; for (let c = b.readUInt32BE(p); c <= b.readUInt32BE(p + 4); c++) if (b.readUInt32BE(p + 8) + (c - b.readUInt32BE(p))) set.add(c); }
    }
  }
  return set;
}
// Vietnamese: the base letters with their own forms, every tone on every vowel (precomposed), and the combining marks.
const viet = 'ĂăÂâĐđÊêÔôƠơƯư' +
  'ÀÁẢÃẠàáảãạẰẮẲẴẶằắẳẵặẦẤẨẪẬầấẩẫậÈÉẺẼẸèéẻẽẹỀẾỂỄỆềếểễệÌÍỈĨỊìíỉĩịÒÓỎÕỌòóỏõọỒỐỔỖỘồốổỗộỜỚỞỠỢờớởỡợÙÚỦŨỤùúủũụỪỨỬỮỰừứửữựỲÝỶỸỴỳýỷỹỵ';
const combining = [0x300, 0x301, 0x303, 0x309, 0x323];
for (const f of process.argv.slice(2)) {
  const s = cmap(f);
  const miss = [...viet].filter(ch => !s.has(ch.codePointAt(0)));
  const cm = combining.filter(c => !s.has(c)).map(c => 'U+' + c.toString(16).toUpperCase().padStart(4, '0'));
  console.log(`${f.split(/[\\/]/).pop()}: ${s.size} code points; Vietnamese precomposed missing ${miss.length}/${[...viet].length}: ${miss.join('')}; combining missing: ${cm.join(' ') || 'none'}`);
}
