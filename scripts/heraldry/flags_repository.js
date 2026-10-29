// Heraldry, step 1b (docs/heraldry.md): candidates from the Flags Repository
// (https://github.com/niemela/flags), pinned to one commit. Entries are matched
// to entities by Wikidata item only (data/heraldry/external_ids.json), never by
// name; an item shared by several entities is not used. For each match the
// script keeps what the repository says (status, periods of use, history,
// sources) and asks Commons what the source file of the image documents: the
// repository is a finding aid, not an authority on what was in use in 1444
// (its periods are often those of the state, not of the drawing).
//   node scripts/heraldry/flags_repository.js [repo root]
// Writes data/heraldry/flags_repository.json (the repository's metadata are
// CC BY-SA 4.0: this file stays under that licence, with the credit) and
// build/heraldry/flags_candidates.json (Commons descriptions for the review).
'use strict';
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { commons_info, sleep, UA } = require('./commons.js');

const REPO = 'https://github.com/niemela/flags';
const COMMIT = '4fdac218c62f3b0b46611cfe09d85ad42c7476a0';  // master, 28 September 2026
const INDEX_SHA256 = 'eba09cd29583b6c146de54e8f5366002530028fc3d3e148456cb3e89342d7586';
const RAW = `https://raw.githubusercontent.com/niemela/flags/${COMMIT}/data/`;
const root = process.argv[2] || path.resolve(__dirname, '..', '..');
const cache = path.join(root, '.deps', 'flags-repository', COMMIT);

async function fetch_cached(name, sha256) {
  const file = path.join(cache, name);
  if (!fs.existsSync(file)) {
    for (let attempt = 1; ; attempt++) {
      let r;
      try { r = await fetch(RAW + name, { headers: UA, signal: AbortSignal.timeout(120000) }); } catch (e) { r = { ok: false, status: e.name }; }
      if (r.ok) { fs.mkdirSync(path.dirname(file), { recursive: true }); fs.writeFileSync(file, Buffer.from(await r.arrayBuffer())); break; }
      if (attempt >= 5) throw new Error(`${r.status} ${RAW + name}`);
      await sleep(5000 * attempt);
    }
    await sleep(200);
  }
  const buf = fs.readFileSync(file);
  if (sha256 && crypto.createHash('sha256').update(buf).digest('hex') !== sha256) throw new Error(`${name}: SHA-256 differs from the pinned one`);
  return JSON.parse(buf.toString('utf8'));
}

// EDTF bound -> [earliest, latest] year ("12XX" -> 1200..1299, "1441~" -> 1441, ".." -> unknown).
function bound(s) {
  if (s == null || s === '' || s === '..') return null;
  const m = String(s).match(/^(-?\d{1,2})(\d|X)(\d|X)(\d|X)?/);
  if (!m) return null;
  const digits = String(s).replace(/[~?%]/g, '').slice(0, 4);
  return [Number(digits.replace(/X/g, '0')), Number(digits.replace(/X/g, '9'))];
}

// Does a period of use include the start year? yes / possible (fuzzy bounds) / no / unknown.
function covers(periods, year) {
  if (!periods || !periods.length) return 'unknown';
  let best = 'no';
  for (const p of periods) {
    const s = bound(p.start), e = p.end === undefined ? [9999, 9999] : bound(p.end);
    const s_lo = s ? s[0] : -9999, s_hi = s ? s[1] : 9999, e_lo = e ? e[0] : -9999, e_hi = e ? e[1] : 9999;
    if (s_hi <= year && e_lo >= year && s && e) return 'yes';
    if (s_lo <= year && e_hi >= year) best = 'possible';
  }
  return best;
}

function commons_file(sources) {
  for (const s of sources || []) {
    const m = s.match(/commons\.wikimedia\.org\/wiki\/(?:Special:FilePath\/|File:)(.+)$/);
    if (m) return decodeURIComponent(m[1]).replace(/^File:/, '').replace(/_/g, ' ');
  }
  return null;
}

(async () => {
  const start = JSON.parse(fs.readFileSync(path.join(root, 'data/history/1444/entities.json'), 'utf8')).start_date || '1444-01-01';
  const year = Number(start.slice(0, 4));
  const ids = JSON.parse(fs.readFileSync(path.join(root, 'data/heraldry/external_ids.json'), 'utf8')).entities;
  const index = await fetch_cached('flags.json', INDEX_SHA256);
  const byItem = {};
  for (const f of index.flags) if (f.wd) (byItem[f.wd] ||= []).push(f.id);
  const holders = {};
  for (const [id, v] of Object.entries(ids)) if (v.wikidata) (holders[v.wikidata] ||= []).push(id);

  const entities = {};
  const shared = [];
  const files = [];
  for (const [entity, v] of Object.entries(ids)) {
    if (!v.wikidata || !byItem[v.wikidata]) continue;
    if (holders[v.wikidata].length > 1) { shared.push({ entity, wikidata: v.wikidata, with: holders[v.wikidata].filter(x => x !== entity) }); continue; }
    const list = [];
    for (const fid of byItem[v.wikidata].sort()) {
      const j = await fetch_cached(`${fid}.json`, null);
      const file = commons_file(j.sources);
      const entry = {
        id: fid, name: j.name, status: j.status || 'de-jure', variant: j.variant || [], periods: j.periods || [],
        covers_start: covers(j.periods, year), history: (j.history || '').slice(0, 600), sources: j.sources || [],
        url: `${REPO}/blob/${COMMIT}/data/${fid}.json`, svg: `${REPO}/blob/${COMMIT}/data/${fid}.svg`, commons_file: file,
      };
      if (file && entry.covers_start !== 'no') files.push(file);
      list.push(entry);
    }
    entities[entity] = { wikidata: v.wikidata, flags: list };
  }
  const info = await commons_info(files);
  const out = {
    $comment: 'Generated by scripts/heraldry/flags_repository.js. Metadata from the Flags Repository by Fredrik Niemelä (https://github.com/niemela/flags), CC BY-SA 4.0: this file is a derived database under the same licence. The flag images keep their own licences (see each Commons file); none is taken from the repository itself.',
    format: 'aeternum.heraldry.flags_repository/1', repository: REPO, commit: COMMIT, index_sha256: INDEX_SHA256,
    license: { metadata: 'CC BY-SA 4.0', code: 'MIT', images: 'third-party, each with its own licence', credit: 'Flags Repository, Copyright (c) 2026 Fredrik Niemelä' },
    start_year: year, entities, shared_items: shared,
  };
  fs.writeFileSync(path.join(root, 'data/heraldry/flags_repository.json'), JSON.stringify(out, null, 1) + '\n');
  fs.mkdirSync(path.join(root, 'build/heraldry'), { recursive: true });
  fs.writeFileSync(path.join(root, 'build/heraldry/flags_candidates.json'), JSON.stringify({ collected_at: new Date().toISOString(), commons: info }, null, 1));
  const n = Object.values(entities);
  const c = k => n.filter(e => e.flags.some(f => f.covers_start === k)).length;
  console.log(`entities with entries ${n.length} (shared items skipped: ${shared.length}); covering ${year}: yes ${c('yes')}, possible ${c('possible')}; Commons files to review ${new Set(files).size}`);
})().catch(e => { console.error(e); process.exit(1); });
