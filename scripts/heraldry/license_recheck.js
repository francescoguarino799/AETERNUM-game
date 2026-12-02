#!/usr/bin/env node
// Heraldry, phase 2.12.1: asks again, file by file, what the source of each shipped image says today, and compares it
// with what the registry recorded (data/heraldry/heraldry.json): for a Commons file its licence, author line, SHA-1 (a
// new version of the file) and the proportions of the original against the shipped thumbnail (a stretched image); for
// an archive image the licence its IIIF manifest declares. It changes nothing: a difference is for a person to decide.
//
//   node scripts/heraldry/license_recheck.js [root] [--out=dir]
//
// Writes data/heraldry/license_recheck.json (and a copy in --out). Needs the network.
'use strict';
const fs = require('fs');
const path = require('path');
const { commons_info, UA } = require('./commons');

const argv = process.argv.slice(2);
const root = path.resolve(argv.find(a => !a.startsWith('--')) || path.resolve(__dirname, '..', '..'));
const outDir = (argv.find(a => a.startsWith('--out=')) || '').slice(6);
const registry = JSON.parse(fs.readFileSync(path.join(root, 'data/heraldry/heraldry.json'), 'utf8')).records;

(async () => {
  const symbols = registry.flatMap(r => (r.symbols || []).map(s => ({ entity: r.entity, s })));
  const commons = symbols.filter(x => x.s.source.found_via !== 'archive');
  const info = await commons_info(commons.map(x => x.s.source.commons_title.replace(/^File:/, '')));
  const rows = [];
  for (const { entity, s } of commons) {
    const i = info[s.source.commons_title.replace(/^File:/, '')] || { missing: true };
    const diffs = [];
    if (i.missing) diffs.push('file non più su Commons');
    else {
      if (i.license !== s.source.license) diffs.push(`licenza oggi «${i.license}», nel registro «${s.source.license}»`);
      if (i.sha1 !== s.source.original_sha1) diffs.push('il file su Commons ha una versione nuova (SHA-1 diverso): l\'immagine distribuita resta quella esaminata');
      if (i.width && i.height) {
        const a = i.width / i.height, b = s.width / s.height;
        if (Math.abs(a - b) / a > 0.02) diffs.push(`proporzioni dell'originale ${a.toFixed(3)} contro ${b.toFixed(3)} della miniatura`);
      }
      if (/\b(NC|ND)\b|non-?commercial|no ?deriv/i.test(i.license || '')) diffs.push('licenza non commerciale o senza opere derivate');
    }
    rows.push({ entity, file: s.file, source: s.source.description_url, license_registry: s.source.license, license_today: i.license || '',
      original_size: i.width ? `${i.width}x${i.height}` : '', restrictions: i.restrictions || '', differences: diffs });
  }
  for (const { entity, s } of symbols.filter(x => x.s.source.found_via === 'archive')) {
    const diffs = [];
    let declared = '';
    try {
      const r = await fetch(s.source.iiif_manifest, { headers: UA, signal: AbortSignal.timeout(60000) });
      const m = await r.json();
      declared = String(m.license || m.rights || '');
      if (!/publicdomain|zero/i.test(declared)) diffs.push(`il manifesto oggi dichiara «${declared}»`);
    } catch (e) {
      diffs.push('manifesto non raggiungibile: ' + e.message);
    }
    rows.push({ entity, file: s.file, source: s.source.iiif_manifest, license_registry: s.source.license, license_today: declared, original_size: '', restrictions: '', differences: diffs });
  }
  const summary = {
    generated_by: 'scripts/heraldry/license_recheck.js (phase 2.12.1)', checked_on: new Date().toISOString().slice(0, 10), images: rows.length,
    with_differences: rows.filter(r => r.differences.length).length,
    license_changed: rows.filter(r => r.differences.some(d => d.startsWith('licenza oggi'))).map(r => r.file),
    new_version_on_commons: rows.filter(r => r.differences.some(d => d.includes('SHA-1'))).map(r => r.file),
    proportions_differ: rows.filter(r => r.differences.some(d => d.startsWith('proporzioni'))).map(r => r.file),
    gone: rows.filter(r => r.differences.some(d => d.startsWith('file non'))).map(r => r.file),
    restricted_terms: rows.filter(r => r.differences.some(d => d.includes('non commerciale'))).map(r => r.file),
  };
  const json = JSON.stringify({ summary, images: rows }, null, 1) + '\n';
  fs.writeFileSync(path.join(root, 'data/heraldry/license_recheck.json'), json);
  if (outDir) {
    fs.mkdirSync(path.resolve(root, outDir), { recursive: true });
    fs.writeFileSync(path.join(path.resolve(root, outDir), 'license_recheck.json'), json);
  }
  console.log(JSON.stringify(summary, null, 1));
})().catch(e => { console.error(e); process.exit(1); });
