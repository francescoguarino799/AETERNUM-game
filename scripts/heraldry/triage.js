#!/usr/bin/env node
// Heraldry, phase 2.10: the first sorting of the Commons search results (build/heraldry/candidates.json "searched") for
// the entities with no symbol: only the files that may be an isolable symbol (by file name: flag, coat of arms,
// emblem, seal, banner, standard, tughra and their names in other languages), with what Commons says of them. This
// decides nothing: review.js does, by the rules of docs/heraldry.md.
//   node scripts/heraldry/triage.js [root] [entity ...] > list.txt
'use strict';
const fs = require('fs');
const path = require('path');

const root = process.argv[2] && !process.argv[2].startsWith('-') && fs.existsSync(process.argv[2]) ? process.argv[2] : path.resolve(__dirname, '..', '..');
const only = process.argv.slice(fs.existsSync(process.argv[2] || '') ? 3 : 2);
const cand = JSON.parse(fs.readFileSync(path.join(root, 'build/heraldry/candidates.json'), 'utf8'));
const registry = JSON.parse(fs.readFileSync(path.join(root, 'data/heraldry/heraldry.json'), 'utf8')).records;
const noSymbol = new Set(registry.filter(r => !(r.symbols || []).length).map(r => r.entity));
const symbolWords = /(flag|coat[ _]of[ _]arms|\bcoa\b|arms|emblem|seal|banner|standard|ensign|insignia|tughra|tugra|wappen|blason|armoiries|escudo|stemma|bandiera|bandera|drapeau|herb|zastava|grb|sceau|siegel|sigillo|vexill|gonfalon|catalan atlas)/i;
const notSymbol = /\.(pdf|djvu|tif|tiff|webm|ogv|ogg|mp3)$/i;
const strip = s => String(s || '').replace(/<[^>]+>/g, '').replace(/\s+/g, ' ').trim();

let shown = 0;
for (const [entity, results] of Object.entries(cand.searched || {})) {
  if (!noSymbol.has(entity) || (only.length && !only.includes(entity))) continue;
  const keep = results.filter(r => symbolWords.test(r.file) && !notSymbol.test(r.file) && r.commons && !r.commons.missing);
  if (!keep.length) continue;
  console.log(`=== ${entity} (${keep.length} of ${results.length})`);
  for (const r of keep) {
    const c = r.commons;
    console.log(`- ${r.file}\n    licence ${c.license || '?'} · author ${strip(c.artist) || '?'} · date ${strip(c.date) || '?'} · ${c.width}x${c.height}\n    ${strip(c.description).slice(0, 260)}\n    credit: ${strip(c.credit).slice(0, 160)}`);
    ++shown;
  }
}
console.error(`${shown} files listed`);
