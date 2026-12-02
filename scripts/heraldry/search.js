// Heraldry, step 1b (docs/heraldry.md): for the states whose infobox gave no
// usable symbol, search Wikimedia Commons for period depictions (portolan
// charts, the Catalan Atlas, armorials, seals) and record what Commons says of
// each result. The review (review.js) decides; this only gathers.
//   node scripts/heraldry/search.js <repo root> <entity id>...            four standard queries per entity
//   node scripts/heraldry/search.js <repo root> <entity id>=<query>...    targeted queries, added to the results
'use strict';
const fs = require('fs');
const path = require('path');

const root = process.argv[2];
const args = process.argv.slice(3);
const ids = args.filter(a => !a.includes('='));
const targeted = args.filter(a => a.includes('=')).map(a => [a.slice(0, a.indexOf('=')), a.slice(a.indexOf('=') + 1)]);
const UA = { 'User-Agent': 'AeternumHeraldry/1.0 (open-source game; data validation script)' };
const sleep = ms => new Promise(r => setTimeout(r, ms));
async function api(params) {
  const url = 'https://commons.wikimedia.org/w/api.php?' + new URLSearchParams({ format: 'json', formatversion: '2', ...params }).toString();
  for (let attempt = 1; ; attempt++) {
    let r;
    try { r = await fetch(url, { headers: UA, signal: AbortSignal.timeout(30000) }); } catch (e) { r = { ok: false, status: String(e.name) }; }
    let j = null;
    if (r.ok) {
      try { j = await r.json(); } catch (e) { j = null; }
      if (j && !j.error) return j;  // an answer with "error" (maxlag, rate limits) is retried like a failed request
      r = { ok: false, status: j && j.error ? `${j.error.code}: ${j.error.info}` : 'invalid JSON' };
    }
    if (attempt >= 6) throw new Error(`${r.status} ${url}`);
    await sleep(10000 * attempt);
  }
}

// Search results for the queries, with what Commons says of each file.
async function search(queries, skip) {
  const found = new Map();
  for (const q of queries) {
    const j = await api({ action: 'query', list: 'search', srnamespace: '6', srlimit: '8', srsearch: q });
    for (const s of j.query.search) if (!found.has(s.title) && !skip.has(s.title.replace(/^File:/, ''))) found.set(s.title, q);
    await sleep(800);
  }
  const titles = [...found.keys()];
  const results = [];
  for (let i = 0; i < titles.length; i += 50) {
    const j = await api({ action: 'query', prop: 'imageinfo', iiprop: 'url|size|mime|sha1|extmetadata', iiurlheight: '256', titles: titles.slice(i, i + 50).join('|') });
    for (const p of j.query.pages) {
      const ii = p.imageinfo && p.imageinfo[0];
      if (!ii) continue;
      const m = ii.extmetadata || {};
      const v = k => (m[k] && typeof m[k].value === 'string' ? m[k].value.replace(/<[^>]+>/g, ' ').replace(/\s+/g, ' ').trim() : '');
      results.push({
        file: p.title.replace(/^File:/, ''), query: found.get(p.title),
        commons: {
          commons_title: p.title, description_url: ii.descriptionurl, url: ii.url, thumb_url: ii.thumburl, mime: ii.mime,
          width: ii.width, height: ii.height, sha1: ii.sha1, description: v('ImageDescription').slice(0, 1200),
          object_name: v('ObjectName'), date: v('DateTimeOriginal'), artist: v('Artist'), credit: v('Credit').slice(0, 600),
          license: v('LicenseShortName'), license_url: v('LicenseUrl'), usage_terms: v('UsageTerms'),
          attribution_required: v('AttributionRequired'), restrictions: v('Restrictions'), non_free: v('NonFree'),
        },
      });
    }
    await sleep(800);
  }
  return results;
}

(async () => {
  const file = path.join(root, 'build/heraldry/candidates.json');
  const candidates = JSON.parse(fs.readFileSync(file, 'utf8'));
  const out = candidates.searched || {};
  const save = () => {
    candidates.searched = out;
    fs.writeFileSync(file, JSON.stringify(candidates, null, 1));
  };
  for (const id of ids) {
    if (out[id]) continue;  // already searched (the file is saved after every entity)
    const c = candidates.candidates[id];
    const name = (c.article || c.name).replace(/ \(.*\)$/, '');
    out[id] = await search([`${name} flag`, `${name} coat of arms`, `${name} Catalan Atlas`, `${name} banner medieval`], new Set());
    console.log(`${id}: ${out[id].length} results`);
    save();
  }
  for (const [id, query] of targeted) {
    const known = new Set((out[id] || []).map(r => r.file));
    const results = await search([query], known);
    out[id] = [...(out[id] || []), ...results];
    console.log(`${id} "${query}": ${results.length} new results`);
    save();
  }
})().catch(e => { console.error(e); process.exit(1); });
