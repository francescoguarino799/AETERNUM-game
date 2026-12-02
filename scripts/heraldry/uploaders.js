#!/usr/bin/env node
// Heraldry, phase 2.10 (docs/heraldry.md): the first uploader of each accepted Commons file whose description names no
// author. Commons gives no "Artist" for some "Own work" files; by Commons' rules the uploader of an own work is its
// author, and the attribution the licence asks for (CC BY, CC BY-SA) needs a name. Written to
// data/heraldry/uploaders.json (kept in the repository, so build.js --offline stays reproducible); build.js uses it only
// when the author field is empty, and says it is the uploader.
//   node scripts/heraldry/uploaders.js [root]
'use strict';
const fs = require('fs');
const path = require('path');

const root = process.argv[2] || path.resolve(__dirname, '..', '..');
const UA = { 'User-Agent': 'AeternumHeraldry/1.0 (open-source game; data validation script)' };
const sleep = ms => new Promise(r => setTimeout(r, ms));
async function api(params) {
  const url = 'https://commons.wikimedia.org/w/api.php?' + new URLSearchParams({ format: 'json', formatversion: '2', ...params }).toString();
  for (let attempt = 1; ; attempt++) {
    let r;
    try { r = await fetch(url, { headers: UA, signal: AbortSignal.timeout(30000) }); } catch (e) { r = { ok: false, status: String(e.name) }; }
    if (r.ok) return r.json();
    if (attempt >= 6) throw new Error(`${r.status} ${url}`);
    await sleep(10000 * attempt);
  }
}

(async () => {
  const registry = JSON.parse(fs.readFileSync(path.join(root, 'data/heraldry/heraldry.json'), 'utf8')).records;
  const file = path.join(root, 'data/heraldry/uploaders.json');
  const out = fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : { $comment: '', files: {} };
  out.$comment = 'First uploader of accepted Commons files whose description names no author (scripts/heraldry/uploaders.js). By Commons convention the uploader of an "own work" is its author.';
  for (const r of registry)
    for (const s of r.symbols || []) {
      if ((s.source.author || '').trim() || out.files[s.source.commons_title]) continue;
      const j = await api({ action: 'query', prop: 'imageinfo', iiprop: 'user|timestamp', iilimit: '50', titles: s.source.commons_title });
      const page = j.query.pages[0];
      const revisions = (page && page.imageinfo) || [];
      const first = revisions[revisions.length - 1];  // the oldest version: the original upload
      if (first) out.files[s.source.commons_title] = { uploader: first.user, uploaded: first.timestamp, versions: revisions.length };
      console.log(`${r.entity}: ${s.source.commons_title} -> ${first ? first.user : 'not found'}`);
      await sleep(800);
    }
  fs.writeFileSync(file, JSON.stringify(out, null, 1) + '\n');
})();
