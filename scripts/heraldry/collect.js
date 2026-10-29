// Heraldry, step 1 (docs/heraldry.md): for every entity of data/history/1444,
// read the symbols named in the infobox of the Wikipedia article already cited
// for it, and ask Wikimedia Commons what each file is: description, dates,
// author, source and licence. Nothing is decided here: the result goes to
// build/heraldry/candidates.json for the review step.
//   node scripts/heraldry/collect.js [repo root]
'use strict';
const fs = require('fs');
const path = require('path');

const root = process.argv[2] || path.resolve(__dirname, '..', '..');
const UA = { 'User-Agent': 'AeternumHeraldry/1.0 (open-source game; data validation script)' };
const sleep = ms => new Promise(r => setTimeout(r, ms));

async function api(base, params) {
  const url = base + '?' + new URLSearchParams({ format: 'json', formatversion: '2', ...params }).toString();
  for (let attempt = 1; ; attempt++) {
    const r = await fetch(url, { headers: UA });
    if (r.ok) return r.json();
    if (attempt >= 6) throw new Error(`${r.status} ${url}`);
    await sleep(10000 * attempt);  // rate limited: back off
  }
}

// Symbol fields of the country / former-country infoboxes. Predecessor and
// successor flags (flag_p*, flag_s*) belong to other states and are ignored.
const FIELDS = {
  image_coat: 'coat_of_arms', coat: 'coat_of_arms', image_coa: 'coat_of_arms', coat_of_arms: 'coat_of_arms',
  image_flag: 'flag', image_flag2: 'flag', flag: 'flag',
  image_symbol: 'emblem', symbol: 'emblem', image_seal: 'seal', seal: 'seal', emblem: 'emblem', national_emblem: 'emblem',
};
const CAPTIONS = ['flag_type', 'flag_caption', 'symbol_type', 'coat_type', 'seal_type'];

function clean(value) {
  return value.replace(/<!--[\s\S]*?-->/g, '').replace(/\[\[(?:[^|\]]*\|)?([^\]]*)\]\]/g, '$1').replace(/<br\s*\/?>/gi, ' ')
    .replace(/\{\{(?:nowrap|circa|c\.)\|([^}]*)\}\}/gi, '$1').replace(/'{2,}/g, '').trim();
}

function infobox_symbols(text) {
  const out = [];
  const captions = {};
  for (const line of text.split('\n')) {
    const m = line.match(/^\s*\|\s*([a-z_0-9]+)\s*=\s*(.*)$/);
    if (!m) continue;
    const [, key, raw] = m;
    if (CAPTIONS.includes(key)) captions[key] = clean(raw);
    if (!FIELDS[key]) continue;
    let file = clean(raw).replace(/^(File|Image):/i, '').split('|')[0].trim();
    if (!file || !/\.(svg|png|jpe?g|gif|tiff?)$/i.test(file)) continue;
    out.push({ field: key, kind: FIELDS[key], file });
  }
  for (const s of out) {
    s.caption = s.kind === 'flag' ? (captions.flag_type || captions.flag_caption || '') : (captions.symbol_type || captions.coat_type || captions.seal_type || '');
  }
  return out;
}

(async () => {
  const entities = JSON.parse(fs.readFileSync(path.join(root, 'data/history/1444/entities.json'), 'utf8')).entities;
  const checked = JSON.parse(fs.readFileSync(path.join(root, 'data/history/1444/citations.json'), 'utf8')).articles;
  const article = e => {
    const c = (e.sources || []).find(s => s.source === 'wikipedia_en');
    return c ? (checked[c.citation]?.resolved_title || c.citation) : null;
  };
  const titles = [...new Set(entities.map(article).filter(Boolean))];
  // 1. wikitext of every cited article, 50 per request
  const wikitext = {};
  for (let i = 0; i < titles.length; i += 50) {
    const batch = titles.slice(i, i + 50);
    const j = await api('https://en.wikipedia.org/w/api.php', { action: 'query', redirects: '1', prop: 'revisions', rvprop: 'content|ids', rvslots: 'main', titles: batch.join('|') });
    const map = {};
    for (const n of [...(j.query.normalized || []), ...(j.query.redirects || [])]) map[n.from] = n.to;
    for (const p of j.query.pages) {
      if (p.missing) continue;
      wikitext[p.title] = { text: p.revisions[0].slots.main.content, revid: p.revisions[0].revid };
    }
    for (const t of batch) {
      let r = t;
      while (map[r]) r = map[r];
      if (wikitext[r] && r !== t) wikitext[t] = wikitext[r];
    }
    await sleep(1500);
  }
  // 2. candidate files per entity
  const candidates = {};
  const files = new Set();
  for (const e of entities) {
    const t = article(e);
    const w = t ? wikitext[t] : null;
    const symbols = w ? infobox_symbols(w.text) : [];
    candidates[e.id] = { entity: e.id, tag: e.tag, name: e.name, article: t, article_revid: w ? w.revid : null, symbols };
    for (const s of symbols) files.add(s.file);
  }
  // 3. what Commons (or the local wiki) says about each file
  const info = {};
  const list = [...files];
  for (let i = 0; i < list.length; i += 50) {
    const batch = list.slice(i, i + 50).map(f => 'File:' + f);
    const j = await api('https://commons.wikimedia.org/w/api.php', {
      action: 'query', redirects: '1', prop: 'imageinfo', iiprop: 'url|size|mime|sha1|extmetadata', iiurlheight: '256', titles: batch.join('|'),
    });
    const map = {};
    for (const n of [...(j.query.normalized || []), ...(j.query.redirects || [])]) map[n.from] = n.to;
    const pages = {};
    for (const p of j.query.pages) pages[p.title] = p;
    for (const f of batch) {
      let t = f;
      while (map[t]) t = map[t];
      const p = pages[t];
      const ii = p && p.imageinfo && p.imageinfo[0];
      if (!ii || p.missing) {
        info[f.slice(5)] = { missing: true };
        continue;
      }
      const m = ii.extmetadata || {};
      const v = k => (m[k] && typeof m[k].value === 'string' ? m[k].value.replace(/<[^>]+>/g, ' ').replace(/\s+/g, ' ').trim() : '');
      info[f.slice(5)] = {
        commons_title: t, description_url: ii.descriptionurl, url: ii.url, thumb_url: ii.thumburl, mime: ii.mime,
        width: ii.width, height: ii.height, sha1: ii.sha1,
        description: v('ImageDescription').slice(0, 1200), object_name: v('ObjectName'), date: v('DateTimeOriginal'),
        artist: v('Artist'), credit: v('Credit').slice(0, 600), license: v('LicenseShortName'), license_url: v('LicenseUrl'),
        usage_terms: v('UsageTerms'), attribution_required: v('AttributionRequired'), restrictions: v('Restrictions'),
        non_free: v('NonFree'), categories: v('Categories'),
      };
    }
    await sleep(1500);
  }
  for (const c of Object.values(candidates)) for (const s of c.symbols) s.commons = info[s.file] || { missing: true };
  fs.mkdirSync(path.join(root, 'build/heraldry'), { recursive: true });
  fs.writeFileSync(path.join(root, 'build/heraldry/candidates.json'), JSON.stringify({ collected_at: new Date().toISOString(), candidates }, null, 1));
  const withSymbols = Object.values(candidates).filter(c => c.symbols.length).length;
  console.log(`entities ${entities.length}, articles ${titles.length}, with infobox symbols ${withSymbols}, files ${list.length}`);
})().catch(e => { console.error(e); process.exit(1); });
