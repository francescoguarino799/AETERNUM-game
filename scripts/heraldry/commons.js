// Heraldry: what Wikimedia Commons says about a file (docs/heraldry.md), shared
// by the collection steps. The same fields as collect.js: description, dates,
// author, source, licence and its terms, the SHA-1 of the file and the URL of a
// 256 px rendering (Commons rasterises SVG files).
'use strict';

const UA = { 'User-Agent': 'AeternumHeraldry/1.0 (open-source game; data validation script)' };
const sleep = ms => new Promise(r => setTimeout(r, ms));

async function api(base, params) {
  const url = base + '?' + new URLSearchParams({ format: 'json', formatversion: '2', ...params }).toString();
  for (let attempt = 1; ; attempt++) {
    let r;
    try { r = await fetch(url, { headers: UA, signal: AbortSignal.timeout(60000) }); } catch (e) { r = { ok: false, status: e.name }; }
    if (r.ok) return r.json();
    if (attempt >= 6) throw new Error(`${r.status} ${url}`);
    await sleep(10000 * attempt);  // rate limited: back off
  }
}

// files: names without "File:"; returns name -> info ({ missing: true } when absent).
// opts.width (phase 2.12.2): a rendering that wide (as the files of the review) instead of 256 px high.
async function commons_info(files, opts = {}) {
  const info = {};
  const list = [...new Set(files)];
  for (let i = 0; i < list.length; i += 50) {
    const batch = list.slice(i, i + 50).map(f => 'File:' + f);
    const j = await api('https://commons.wikimedia.org/w/api.php', {
      action: 'query', redirects: '1', prop: 'imageinfo', iiprop: 'url|size|mime|sha1|extmetadata', ...(opts.width ? { iiurlwidth: String(opts.width) } : { iiurlheight: '256' }), titles: batch.join('|'),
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
  return info;
}

module.exports = { api, commons_info, sleep, UA };
