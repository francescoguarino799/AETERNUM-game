// Heraldry, step 3 (docs/heraldry.md): from the candidates (collect.js,
// search.js, flags_repository.js) and the review (review.js), download the
// accepted images and write what the game reads:
//   assets/heraldry/<entity>/<kind>[-<role>].png|jpg   Commons rendering (SVG rasterised by Wikimedia)
//   data/heraldry/heraldry.json                        one record per entity of the dataset (format 2)
//   data/heraldry/commons_snapshot.json                what Commons said about every accepted file
//   assets/heraldry/ATTRIBUTION.md                     author, source and licence of every file
//
//   node scripts/heraldry/build.js [root] [--offline] [--check] [--only=id,id] [--out=dir]
//
// --offline  no network: the Commons metadata come from commons_snapshot.json and
//            every image must already be in assets/ (the pipeline is reproducible
//            from the files under version control)
// --check    write nothing: rebuild in memory and compare with the files on disk
//            (exit code 1 if anything differs)
// --only     a sample of entities (written to --out, default build/heraldry/sample)
'use strict';
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { decisions } = require('./review.js');

const argv = process.argv.slice(2);
const flag = name => argv.includes(name);
const option = name => (argv.find(a => a.startsWith(name + '=')) || '').slice(name.length + 1);
const root = argv.find(a => !a.startsWith('--')) || path.resolve(__dirname, '..', '..');
const offline = flag('--offline'), check = flag('--check');
const only = option('--only') ? new Set(option('--only').split(',')) : null;
const outRoot = only ? path.resolve(root, option('--out') || 'build/heraldry/sample') : root;

const UA = { 'User-Agent': 'AeternumHeraldry/1.0 (open-source game; data validation script)' };
const sleep = ms => new Promise(r => setTimeout(r, ms));
const REVIEWER = 'assistant:claude';
const REVIEWED_ON = '2026-10-26';  // the review of Phase 2.8; later decisions carry their own date
const FREE = /^(Public domain|PD|CC0|CC BY |CC BY-SA |Attribution)/;
const norm = f => f.replace(/_/g, ' ').trim();
const read = rel => JSON.parse(fs.readFileSync(path.join(root, rel), 'utf8'));

// Width and height from the PNG header or the JPEG frame header.
function image_size(buf) {
  if (buf.length > 24 && buf.readUInt32BE(0) === 0x89504e47) return [buf.readUInt32BE(16), buf.readUInt32BE(20)];
  if (buf[0] === 0xff && buf[1] === 0xd8) {
    let i = 2;
    while (i + 9 < buf.length) {
      if (buf[i] !== 0xff) { i++; continue; }
      const m = buf[i + 1];
      const len = buf.readUInt16BE(i + 2);
      if (m >= 0xc0 && m <= 0xcf && m !== 0xc4 && m !== 0xc8 && m !== 0xcc) return [buf.readUInt16BE(i + 7), buf.readUInt16BE(i + 5)];
      i += 2 + len;
    }
  }
  return null;
}

async function download(url) {
  for (let attempt = 1; ; attempt++) {
    let r;
    try { r = await fetch(url, { headers: UA, signal: AbortSignal.timeout(60000) }); } catch (e) { r = { ok: false, status: e.name }; }
    if (r.ok) return Buffer.from(await r.arrayBuffer());
    if (attempt >= 5) throw new Error(`${r.status} ${url}`);
    await sleep(8000 * attempt);
  }
}

// --- what the image documents, in structured form ---------------------------------

// Historical status (docs/heraldry.md): only a person verifies a symbol for 1444.
// Every image is a modern drawing: "documented reconstruction" when the Commons
// description ties it to the period with a source (certainty medium), "uncertain
// period" for generic or undated depictions (certainty low).
function historical_status(a) {
  if (a.verified_by) return 'VERIFICATO_STORICAMENTE';
  if (a.certainty === 'high' || a.certainty === 'medium') return 'RICOSTRUZIONE_DOCUMENTATA';
  if (a.certainty === 'low') return 'PERIODO_INCERTO';
  return 'NON_VERIFICATO';
}

const ROMAN = { XI: 10, XII: 11, XIII: 12, XIV: 13, XV: 14, XVI: 15, XVII: 16, XVIII: 17, XIX: 18 };
// Words that make the years in a period text the date of the source showing the
// symbol (an armorial, a chart, coins, a seal, a chronicler), not years of use.
const ATTESTATION = /stemmario|Gelre|Grunwald|Libro de|carte nautiche|carta nautica|portolan|monete|sigill|Lienzo|descritt|biografo|cronista|disegn|raffigur/i;
// Years stated by the period text (EDTF): "1385–1485", "dal 1376 … al 1589",
// "dal 1251", "XV–XIX secolo". They are years of use, or the date of the source
// that attests the symbol when the text names such a source. opts.from / opts.to
// state them explicitly; opts.no_years when the text cannot be read either way.
function years(a) {
  const none = { used_from: '', used_to: '', attested_from: '', attested_to: '' };
  if (a.no_years) return none;
  if (a.from || a.to) return { ...none, used_from: a.from || '', used_to: a.to || '' };
  const t = a.period;
  let from = '', to = '';
  const r = t.match(/(\d{3,4})\s*[–-]\s*(\d{3,4})/);
  const d = t.match(/\bdal(?:l[ao]|l')?\s*(\d{3,4})\b/);
  if (r) [from, to] = [r[1], r[2]];
  else if (d) {
    const until = t.slice(d.index + d[0].length).match(/\bal\s*(\d{3,4})\b/);
    [from, to] = [d[1], until ? until[1] : ''];
  } else if (/secol/.test(t)) {
    const c = [...t.matchAll(/\b(XVIII|XVII|XVI|XIV|XIX|XV|XIII|XII|XI)\b/g)].map(m => ROMAN[m[1]]);
    if (c.length) [from, to] = [`${Math.min(...c)}XX`, `${Math.max(...c)}XX`];
  }
  if (!from && !to) return none;
  return ATTESTATION.test(t) ? { ...none, attested_from: from, attested_to: to } : { ...none, used_from: from, used_to: to };
}

// Period sources the review names, with a reference (not checked claim by claim).
const KNOWN_SOURCES = [
  [/Gelre/, 'primary', 'Stemmario di Gelre (Wapenboek Gelre), 1370–1395', 'https://en.wikipedia.org/wiki/Gelre_Armorial'],
  [/Banderia Prutenorum|Grunwald/, 'primary', 'Jan Długosz, Banderia Prutenorum (1448): insegne della battaglia di Grunwald (1410)', 'https://en.wikipedia.org/wiki/Banderia_Prutenorum'],
  [/Atlante catalano/, 'primary', 'Atlante catalano (1375)', 'https://en.wikipedia.org/wiki/Catalan_Atlas'],
  [/Libro del conoscimiento/, 'primary', 'Libro del conoscimiento de todos los reinos (circa 1350–1385)', 'https://en.wikipedia.org/wiki/Book_of_Knowledge_of_All_Kingdoms'],
  [/monet/, 'primary', 'monete del periodo, indicate nella descrizione del file', ''],
  [/Lakier/, 'secondary', 'A. B. Lakier, Russkaja geral\'dika (1855)', 'https://en.wikipedia.org/wiki/Aleksandr_Lakier'],
  [/İnalcık|Inalcik/, 'secondary', 'Halil İnalcık, Kırım Hanlığı Tarihi Üzerine Araştırmalar', ''],
];
function historical_sources(a, info) {
  const text = `${a.period} ${info.description || ''} ${info.credit || ''}`;
  const out = [];
  for (const [re, type, citation, url] of KNOWN_SOURCES) if (re.test(text)) out.push({ type, citation, url });
  out.push({ type: 'secondary', citation: `descrizione del file su Wikimedia Commons (${info.commons_title})`, url: info.description_url });
  return out;
}

// The Commons fields the registry keeps (the snapshot makes --offline possible).
const keep = i => ({
  commons_title: i.commons_title, description_url: i.description_url, thumb_url: (i.thumb_url || '').split('?')[0], sha1: i.sha1,
  artist: i.artist || '', credit: i.credit || '', license: i.license || '', license_url: i.license_url || '',
  attribution_required: i.attribution_required || '', restrictions: i.restrictions || '', non_free: i.non_free || '',
  date: i.date || '', description: (i.description || '').slice(0, 300),
});

(async () => {
  const entities = read('data/history/1444/entities.json');
  const external = read('data/heraldry/external_ids.json').entities;
  const flagsRepo = read('data/heraldry/flags_repository.json');
  const snapFile = path.join(root, 'data/heraldry/commons_snapshot.json');
  const snapshot = fs.existsSync(snapFile) ? JSON.parse(fs.readFileSync(snapFile, 'utf8')).files : {};
  let cand = { candidates: {}, searched: {} }, flagInfo = {};
  if (!offline) {
    cand = read('build/heraldry/candidates.json');
    const f = path.join(root, 'build/heraldry/flags_candidates.json');
    if (fs.existsSync(f)) flagInfo = JSON.parse(fs.readFileSync(f, 'utf8')).commons;
  }
  const cacheFile = path.join(root, 'build/heraldry/downloads.json');
  const cache = fs.existsSync(cacheFile) ? JSON.parse(fs.readFileSync(cacheFile, 'utf8')) : {};
  const newSnapshot = {};
  const records = [];
  const attribution = [];
  const problems = [];

  // Where an accepted file was found and what Commons says about it.
  function lookup(e, a) {
    const key = `${e.id}|${norm(a.file)}`;
    if (offline) return snapshot[key] || null;
    const c = cand.candidates[e.id] || { symbols: [] };
    const inInfobox = c.symbols.find(s => norm(s.file) === norm(a.file));
    const inSearch = (cand.searched?.[e.id] || []).find(s => norm(s.file) === norm(a.file));
    const inFlags = a.via === 'flags_repository' ? (Object.entries(flagInfo).find(([k]) => norm(k) === norm(a.file)) || [])[1] : null;
    const info = inInfobox ? inInfobox.commons : inSearch ? inSearch.commons : inFlags;
    if (!info || info.missing || !info.thumb_url) return null;
    return {
      via: inInfobox ? 'infobox' : inSearch ? 'search' : 'flags_repository',
      article: inInfobox ? c.article : '', article_revid: inInfobox ? c.article_revid : null,
      infobox_field: inInfobox ? inInfobox.field : '', caption: inInfobox ? inInfobox.caption : '',
      search_query: inSearch && !inInfobox ? inSearch.query : '', flag_id: a.flag_id || '',
      commons: keep(info),
    };
  }

  for (const e of entities.entities) {
    if (only && !only.has(e.id)) continue;
    const d = decisions[e.id] || { accepted: [], rejected: [] };
    const ext = external[e.id] || {};
    const flagEntries = (flagsRepo.entities[e.id] || { flags: [] }).flags;
    const rec = {
      entity: e.id, name: e.name,
      external_ids: {
        wikidata: ext.wikidata || '', wikipedia_en: ext.article || '', wikipedia_revid: ext.revid || null,
        flags_repository: flagEntries.map(f => ({ id: f.id, covers_start: f.covers_start, status: f.status })),
      },
      symbols: [], rejected: d.rejected.map(r => ({ file: r.file, reason: r.reason, reviewed_on: r.reviewed_on || REVIEWED_ON })),
    };
    const used = new Set();
    for (const a of d.accepted) {
      const found = lookup(e, a);
      if (!found) { problems.push(`${e.id}: ${a.file} has no Commons metadata${offline ? ' in the snapshot' : ''}`); continue; }
      const info = found.commons;
      if (!FREE.test(info.license) || /NC|ND/.test(info.license) || info.non_free === 'true') {
        rec.rejected.push({ file: a.file, reason: `licenza non libera o assente (${info.license || 'nessuna'})`, reviewed_on: a.reviewed_on || REVIEWED_ON });
        continue;
      }
      const ext2 = /\.jpe?g$/i.test(info.thumb_url) ? 'jpg' : /\.png$/i.test(info.thumb_url) ? 'png' : null;
      if (!ext2) { rec.rejected.push({ file: a.file, reason: 'formato non supportato dal gioco (solo PNG e JPEG)', reviewed_on: a.reviewed_on || REVIEWED_ON }); continue; }
      let base = a.role === 'state' ? a.kind : `${a.kind}-${a.role}`;
      for (let n = 2; used.has(base); n++) base = `${a.role === 'state' ? a.kind : `${a.kind}-${a.role}`}-${n}`;
      used.add(base);
      const rel = `assets/heraldry/${e.id}/${base}.${ext2}`;
      const abs = path.join(root, rel);
      let buf;
      if (fs.existsSync(abs) && (offline || (cache[rel] && cache[rel].sha1 === info.sha1 && cache[rel].url === info.thumb_url))) {
        buf = fs.readFileSync(abs);
      } else if (offline) {
        problems.push(`${rel}: missing (offline: nothing is downloaded)`);
        continue;
      } else {
        buf = await download(info.thumb_url);
        if (!check) {
          fs.mkdirSync(path.dirname(abs), { recursive: true });
          fs.writeFileSync(abs, buf);
          cache[rel] = { sha1: info.sha1, url: info.thumb_url };
        }
        await sleep(400);
      }
      const size = image_size(buf);
      if (!size) { problems.push(`${rel}: cannot read the image size`); continue; }
      newSnapshot[`${e.id}|${norm(a.file)}`] = found;
      const sha256 = crypto.createHash('sha256').update(buf).digest('hex');
      const share_alike = /SA/.test(info.license);
      const source = {
        repository: found.via === 'flags_repository' ? 'Wikimedia Commons (trovato tramite il Flags Repository)' : 'Wikimedia Commons',
        found_via: found.via, flags_repository_id: found.flag_id,
        article: found.article, article_revid: found.article_revid, infobox_field: found.infobox_field, caption: found.caption,
        search_query: found.search_query,
        commons_title: info.commons_title, description_url: info.description_url, asset_url: info.thumb_url,
        author: info.artist, credit: info.credit, license: info.license, license_url: info.license_url,
        attribution_required: info.attribution_required === 'true', share_alike, restrictions: info.restrictions,
        attribution: `${info.artist || 'autore non indicato su Commons'}, «${info.commons_title.replace(/^File:/, '')}», ${info.license}${info.license_url ? ` (${info.license_url})` : ''}, via Wikimedia Commons`,
        original_sha1: info.sha1,
      };
      rec.symbols.push({
        kind: a.kind, role: a.role, status: 'candidate', historical_status: historical_status(a), certainty: a.certainty,
        file: rel, width: size[0], height: size[1], sha256, period: a.period, ...years(a),
        historical_sources: historical_sources(a, info), reviewed_by: REVIEWER, reviewed_on: a.reviewed_on || REVIEWED_ON, source,
      });
      attribution.push({ rel, entity: e.name, ...source });
    }
    if (!rec.symbols.length) {
      const usable = flagEntries.filter(f => f.covers_start !== 'no');
      const parts = [];
      if (rec.rejected.length) parts.push(`${rec.rejected.length} ${rec.rejected.length === 1 ? 'immagine esaminata e scartata' : 'immagini esaminate e scartate'} (vedi «rejected»)`);
      if (flagEntries.length && !usable.length) parts.push('le voci del Flags Repository documentano altri periodi');
      if (!parts.length) parts.push('nessuna immagine d\'epoca trovata nelle fonti consultate (infobox della voce citata, ricerca su Wikimedia Commons, Flags Repository)');
      rec.missing_reason = parts.join('; ');
    }
    records.push(rec);
  }

  const files = new Map();  // output path -> content
  const out = {
    $comment: 'Generated by scripts/heraldry/build.js from the review in scripts/heraldry/review.js. Symbols are candidates: reviewed by an assistant from the Commons description, not verified by a person (docs/heraldry.md). historical_status: VERIFICATO_STORICAMENTE only after a person\'s review.',
    format: 'aeternum.heraldry/2', start_date: entities.start_date, records,
  };
  files.set('data/heraldry/heraldry.json', JSON.stringify(out, null, 1) + '\n');
  const sortedSnapshot = Object.fromEntries(Object.keys(newSnapshot).sort().map(k => [k, newSnapshot[k]]));
  files.set('data/heraldry/commons_snapshot.json', JSON.stringify({
    $comment: 'Generated by scripts/heraldry/build.js: what Wikimedia Commons said about every accepted file when it was downloaded (author, licence, description). build.js --offline rebuilds the registry from this file and the images in assets/, without network.',
    format: 'aeternum.heraldry.commons_snapshot/1', files: sortedSnapshot,
  }, null, 1) + '\n');
  const md = ['# Attribuzioni delle immagini araldiche', '',
    'Generato da `scripts/heraldry/build.js`. Ogni immagine è una miniatura (250–500 px di lato) prodotta da Wikimedia Commons a partire dal file indicato; i file SVG sono rasterizzati in PNG da Wikimedia. Nessun\'altra modifica.', '',
    'Licenze: solo contenuti liberi (pubblico dominio, CC0, CC BY, CC BY-SA, Attribution). Per le licenze CC BY-SA («condividi allo stesso modo») la miniatura resta sotto la stessa licenza.', '',
    'Alcuni file sono stati trovati tramite il [Flags Repository](https://github.com/niemela/flags) di Fredrik Niemelä (metadati CC BY-SA 4.0): l\'immagine usata è sempre quella del file di Commons indicato, con la sua licenza.', ''];
  for (const a of attribution) {
    md.push(`## ${a.rel}`, '', `- Entità: ${a.entity}`, `- File: [${a.commons_title}](${a.description_url})`,
      `- Autore: ${a.author || '(non indicato su Commons)'}`, `- Fonte indicata su Commons: ${a.credit || '(non indicata)'}`,
      `- Licenza: ${a.license}${a.license_url ? ` (${a.license_url})` : ''}${a.share_alike ? ' — condividi allo stesso modo' : ''}`);
    if (a.restrictions) md.push(`- Restrizioni indicate su Commons: ${a.restrictions}`);
    if (a.found_via === 'flags_repository') md.push(`- Trovato tramite il Flags Repository: voce \`${a.flags_repository_id}\``);
    md.push('');
  }
  files.set('assets/heraldry/ATTRIBUTION.md', md.join('\n'));

  if (check) {
    const differ = [];
    for (const [rel, text] of files) {
      const p = path.join(outRoot, rel);
      if (!fs.existsSync(p) || fs.readFileSync(p, 'utf8') !== text) differ.push(rel);
    }
    for (const p of problems) console.log('problem: ' + p);
    if (differ.length || problems.length) {
      for (const r of differ) console.log(`differs: ${r}`);
      process.exit(1);
    }
    console.log(`heraldry pipeline reproducible: ${files.size} files identical (${records.length} records)`);
    return;
  }
  for (const [rel, text] of files) {
    const p = path.join(outRoot, rel);
    fs.mkdirSync(path.dirname(p), { recursive: true });
    fs.writeFileSync(p, text);
  }
  if (!offline) fs.writeFileSync(cacheFile, JSON.stringify(cache, null, 1));
  const withSym = records.filter(r => r.symbols.length).length;
  console.log(`records ${records.length}, with symbols ${withSym}, images ${attribution.length}${only ? ` (sample in ${outRoot})` : ''}`);
  for (const p of problems) console.log('problem: ' + p);
  if (problems.length) process.exit(1);
})().catch(e => { console.error(e); process.exit(1); });
