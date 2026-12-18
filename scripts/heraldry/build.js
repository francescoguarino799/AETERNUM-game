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
// --human-review=FILE  the decisions of a person (default data/heraldry/human_review.json; phase 2.10)
'use strict';
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { decisions } = require('./review.js');
const { gifToPng } = require('./gif_to_png.js');
const { archiveCutout, regionUrl, findTool } = require('./archive_cutout.js');
const { commons_info } = require('./commons.js');
const { DESIGNS, draw } = require('./design.js');
const originals = require('./originals.js');  // Priority 2: the original emblems of the nations without a historical symbol
const ORIGINAL_DATE = '2026-12-02';
const isOriginalFile = f => /^assets\/heraldry\/[^/]+\/original\.png$/.test(String(f || ''));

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
  // Phase 2.11: the other armorials of the time that the review texts name.
  [/Wernigeroder/, 'primary', 'Wernigeroder (Schaffhausensches) Wappenbuch, 1486–1492', 'https://de.wikipedia.org/wiki/Wernigeroder_Wappenbuch'],
  [/Grünenberg|Grunenberg/, 'primary', 'Stemmario di Conrad Grünenberg (1483)', 'https://en.wikipedia.org/wiki/Conrad_Gr%C3%BCnenberg'],
  [/Wijnbergen/, 'primary', 'Stemmario di Wijnbergen (fine XIII secolo)', 'https://en.wikipedia.org/wiki/Wijnbergen_Armorial'],
  [/Zürcher Wappenrolle|stemmario di Zurigo/, 'primary', 'Stemmario di Zurigo (Zürcher Wappenrolle, circa 1340)', 'https://en.wikipedia.org/wiki/Z%C3%BCrich_armorial'],
  [/Lakier/, 'secondary', 'A. B. Lakier, Russkaja geral\'dika (1855)', 'https://en.wikipedia.org/wiki/Aleksandr_Lakier'],
  [/İnalcık|Inalcik/, 'secondary', 'Halil İnalcık, Kırım Hanlığı Tarihi Üzerine Araştırmalar', ''],
];
function historical_sources(a, info) {
  const text = `${a.period} ${info.description || ''} ${info.credit || ''}`;
  const out = [...(a.sources || [])];  // phase 2.12.2: the sources the decision itself names (a page and its revision)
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
  // Phase 2.11: a GIF is converted from its original file (Commons' thumbnail of a GIF is a GIF too).
  ...(i.mime === 'image/gif' ? { mime: i.mime, url: (i.url || '').split('?')[0] } : {}),
});

(async () => {
  const entities = read('data/history/1444/entities.json');
  const external = read('data/heraldry/external_ids.json').entities;
  const flagsRepo = read('data/heraldry/flags_repository.json');
  const snapFile = path.join(root, 'data/heraldry/commons_snapshot.json');
  const upFile = path.join(root, 'data/heraldry/uploaders.json');
  const hrFile = path.resolve(root, option('--human-review') || 'data/heraldry/human_review.json');
  // Phase 2.12.1: what kind of insignia each flag is (data/heraldry/insignia.json); the other kinds are named by their kind.
  const insigniaFile = path.join(root, 'data/heraldry/insignia.json');
  const insignia = fs.existsSync(insigniaFile) ? JSON.parse(fs.readFileSync(insigniaFile, 'utf8')).flags || {} : {};
  const INSIGNIA = ['state_flag', 'communal_flag', 'royal_banner', 'dynastic_banner', 'battle_banner', 'war_flag', 'chart_flag', 'ecclesiastical_banner', 'pennant', 'trade_flag', 'reconstructed_flag'];
  const allDecisions = fs.existsSync(hrFile) ? (JSON.parse(fs.readFileSync(hrFile, 'utf8')).decisions || []) : [];
  // P2-R: two kinds of decision in the same file. Without a scope: a person's historical review (approved = verified
  // historically). With scope "in_game_use": the project owner accepts the symbol for use in the game, which says
  // nothing of its authenticity; it is recorded in symbol.usage_approval and leaves status, historical status, class,
  // sources and doubts as they are.
  const USAGE = 'in_game_use';
  const humanReview = allDecisions.filter(d => d.scope !== USAGE);
  const usageDecisions = allDecisions.filter(d => d.scope === USAGE);
  const uploaders = fs.existsSync(upFile) ? JSON.parse(fs.readFileSync(upFile, 'utf8')).files : {};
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
  // Phase 2.12.2: files named directly by a decision (via 'direct': found in the page the decision cites, not by
  // collect.js or search.js). What Commons says of them is asked here, at the width of the other files.
  let direct = {};
  if (!offline) {
    const files = Object.values(decisions).flatMap(d => d.accepted.filter(a => a.via === 'direct').map(a => a.file));
    if (files.length) direct = await commons_info(files, { width: 250 });
  }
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
    const inDirect = a.via === 'direct' ? direct[a.file] || direct[norm(a.file)] : null;
    const info = inInfobox ? inInfobox.commons : inSearch ? inSearch.commons : inFlags || inDirect;
    if (!info || info.missing || !info.thumb_url) return null;
    return {
      via: inInfobox ? 'infobox' : inSearch ? 'search' : inDirect ? 'direct' : 'flags_repository',
      article: inInfobox ? c.article : inDirect ? a.article || '' : '', article_revid: inInfobox ? c.article_revid : inDirect ? a.article_revid || null : null,
      infobox_field: inInfobox ? inInfobox.field : '', caption: inInfobox ? inInfobox.caption : inDirect ? a.caption || '' : '',
      search_query: inSearch && !inInfobox ? inSearch.query : inDirect ? a.search_query || '' : '', flag_id: a.flag_id || '',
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
      // Phase 2.12.2 (Figma studio): a design generated and refined in the Figma file "AETERNUM — HERALDRY STUDIO"
      // (Figma AI, generate_vector_illustration) and exported to assets/heraldry/<entity>/<kind>.{svg,png}, cleaned of
      // the canvas context by scripts/heraldry/figma_export_clean.js. The files are kept in the repository (nothing is
      // fetched here); the decision records the Figma file, page and node, the prompt, the date and the alternatives.
      if (a.figma) {
        const fg = a.figma;
        const rel = fg.png, relSvg = fg.svg;
        if (!fs.existsSync(path.join(root, rel)) || !fs.existsSync(path.join(root, relSvg))) { problems.push(`${e.id}: Figma export ${rel} or ${relSvg} missing`); continue; }
        const buf = fs.readFileSync(path.join(root, rel));
        const size = image_size(buf);
        if (!size) { problems.push(`${rel}: cannot read the image size`); continue; }
        used.add(path.basename(rel).replace(/\.png$/, ''));
        const source = {
          repository: 'Figma (file «AETERNUM — HERALDRY STUDIO»)', found_via: 'figma_ai', flags_repository_id: '', article: '', article_revid: null,
          infobox_field: '', caption: '', search_query: '', commons_title: '', description_url: fg.file_url + '?node-id=' + fg.node.replace(':', '-'),
          asset_url: '', author: 'Figma AI (generate_vector_illustration), su brief e scelta di assistant:claude',
          credit: 'disegno generato con l\'AI di Figma dalla blasonatura della fonte; scelto fra ' + (fg.alternatives.length + 1) + ' direzioni',
          license: 'Output di Figma AI', license_url: 'https://www.figma.com/legal/ai-terms/', attribution_required: false, share_alike: false, restrictions: '',
          attribution: `AETERNUM, disegno generato con Figma AI nel file «AETERNUM — HERALDRY STUDIO» (${fg.frame}), dalla blasonatura: ${fg.blazon}`,
          conversion: 'esportato da Figma (SVG e PNG, scala 1) e ripulito del contesto della tela da scripts/heraldry/figma_export_clean.js: tolti dallo SVG i tre rettangoli di sfondo, reso trasparente nel PNG il colore del riquadro fuori dal contorno dello scudo; il disegno è invariato',
          original_sha1: '',
          design_file: relSvg, design_rationale: fg.rationale, generation_tool: 'Figma AI — generate_vector_illustration (server MCP di Figma), kind «icon», 480×560',
          generation_model: 'non dichiarato da Figma: la strategia di generazione è scelta dal server', generation_prompt: fg.prompt, generation_date: fg.date,
          license_status: 'Figma AI Terms (versione del 30 ottobre 2026), sezione 2: l\'output appartiene al cliente; nessuna licenza commerciale esplicita né divieto; sezione 6: nessuna garanzia di unicità né di non violazione, verifica dei diritti a carico del cliente. Da rivedere legalmente prima della distribuzione commerciale',
          figma_file_url: fg.file_url, figma_page: fg.page, figma_frame: fg.frame, figma_node: fg.node,
          figma_alternatives: fg.alternatives.map(x => `${x.node} ${x.name}: ${x.verdict}`).join(' | '),
        };
        rec.symbols.push({
          kind: a.kind, role: a.role, status: 'candidate', historical_status: historical_status(a), certainty: a.certainty, design_type: 'ai_reconstruction',  // ED-3.9: generated by Figma AI
          file: rel, width: size[0], height: size[1], sha256: crypto.createHash('sha256').update(buf).digest('hex'), period: a.period, ...years(a),
          historical_sources: a.sources || [], reviewed_by: REVIEWER, reviewed_on: a.reviewed_on || REVIEWED_ON, source,
        });
        attribution.push({ rel, entity: e.name, ...source });
        continue;
      }
      // Phase 2.12.2: a drawing of the project (scripts/heraldry/design.js), from a blazon a source gives: written as
      // geometry, no image model. The PNG is what the game loads, the SVG beside it the source of the drawing.
      if (a.design) {
        const ds = DESIGNS[a.design];
        if (!ds) { problems.push(`${e.id}: no design ${a.design} in design.js`); continue; }
        let base = a.role === 'state' ? a.kind : `${a.kind}-${a.role}`;
        for (let n = 2; used.has(base); n++) base = `${a.role === 'state' ? a.kind : `${a.kind}-${a.role}`}-${n}`;
        used.add(base);
        const rel = `assets/heraldry/${e.id}/${base}.png`, relSvg = `assets/heraldry/${e.id}/${base}.svg`;
        const out = draw(a.design);
        if (check) {
          const now = fs.existsSync(path.join(root, rel)) ? fs.readFileSync(path.join(root, rel)) : null;
          if (!now || !now.equals(out.png)) problems.push(`${rel}: differs from design.js`);
        } else {
          fs.mkdirSync(path.dirname(path.join(root, rel)), { recursive: true });
          fs.writeFileSync(path.join(root, rel), out.png);
          fs.writeFileSync(path.join(root, relSvg), out.svg);
        }
        const source = {
          repository: 'AETERNUM (disegno del progetto)', found_via: 'project_design', flags_repository_id: '', article: '', article_revid: null,
          infobox_field: '', caption: '', search_query: '', commons_title: '', description_url: (a.sources || [])[0] ? a.sources[0].url : '',
          asset_url: '', author: 'assistant:claude (geometria scritta a mano in scripts/heraldry/design.js)', credit: 'disegno del progetto dalla blasonatura: ' + ds.blazon,
          license: 'Opera del progetto', license_url: '', attribution_required: false, share_alike: false, restrictions: '',
          attribution: `AETERNUM, disegno del progetto (${relSvg}), dalla blasonatura: ${ds.blazon}`,
          conversion: 'SVG e PNG dalla stessa geometria (scripts/heraldry/design.js, rasterizzatore del progetto, 4×4 campioni per pixel); nessun generatore di immagini', original_sha1: '',
          design_file: relSvg, design_rationale: ds.choices, generation_tool: 'scripts/heraldry/design.js (geometria scritta dall\'assistente)',
          generation_model: 'nessuno: nessun modello di immagini', generation_prompt: 'non applicabile (nessun prompt): specifica di disegno = ' + ds.blazon,
          generation_date: a.reviewed_on || REVIEWED_ON,
          license_status: 'opera originale del progetto, nessun materiale di terzi; l\'autore materiale è un assistente AI, e la tutela d\'autore di un\'opera così prodotta non è certa in ogni ordinamento',
        };
        rec.symbols.push({
          kind: a.kind, role: a.role, status: 'candidate', historical_status: historical_status(a), certainty: a.certainty, design_type: a.design_type || 'historical_reconstruction',
          file: rel, width: out.width, height: out.height, sha256: crypto.createHash('sha256').update(out.png).digest('hex'), period: a.period, ...years(a),
          historical_sources: a.sources || [], reviewed_by: REVIEWER, reviewed_on: a.reviewed_on || REVIEWED_ON, source,
        });
        attribution.push({ rel, entity: e.name, ...source });
        continue;
      }
      // Phase 2.12: an image taken from an archive's own digitisation (IIIF), cut out along the shield's outline
      // (scripts/heraldry/archive_cutout.js). Everything about it is in the decision (review.js): institution,
      // shelfmark, place in the document, rights, cutout parameters; nothing comes from Commons.
      if (a.archive) {
        const ar = a.archive;
        if (!/^(Public domain|CC0)/.test(ar.license)) {
          rec.rejected.push({ file: a.file, reason: `condizioni d'uso non libere per il gioco (${ar.license})`, reviewed_on: a.reviewed_on || REVIEWED_ON });
          continue;
        }
        let base = a.role === 'state' ? a.kind : `${a.kind}-${a.role}`;
        for (let n = 2; used.has(base); n++) base = `${a.role === 'state' ? a.kind : `${a.kind}-${a.role}`}-${n}`;
        used.add(base);
        const rel = `assets/heraldry/${e.id}/${base}.png`;
        const abs = path.join(root, rel);
        const key = JSON.stringify(ar.cutout);
        const source_url = regionUrl(ar.cutout);
        let buf;
        if (fs.existsSync(abs) && (offline || (cache[rel] && cache[rel].cutout === key))) {
          buf = fs.readFileSync(abs);
        } else if (offline) {
          problems.push(`${rel}: missing (offline: nothing is downloaded)`);
          continue;
        } else {
          buf = (await archiveCutout(ar.cutout, findTool(root))).png;
          if (!check) {
            fs.mkdirSync(path.dirname(abs), { recursive: true });
            fs.writeFileSync(abs, buf);
            cache[rel] = { cutout: key, url: source_url };
          }
        }
        const size = image_size(buf);
        if (!size) { problems.push(`${rel}: cannot read the image size`); continue; }
        const c = ar.cutout;
        const source = {
          repository: ar.repository, found_via: 'archive', institution: ar.institution, shelfmark: ar.shelfmark, locator: ar.locator,
          iiif_manifest: ar.iiif_manifest, commons_title: '', description_url: ar.page_url, asset_url: source_url,
          author: ar.author, credit: ar.reproduction, license: ar.license, license_url: ar.license_url,
          attribution_required: false, share_alike: false, restrictions: '', rights_note: ar.rights_note,
          attribution: `${ar.author}, «${ar.title}» (${ar.institution}, ${ar.shelfmark}, ${ar.locator}), ${ar.license}; riproduzione digitale: ${ar.reproduction}`,
          conversion: `ritaglio lungo il contorno dello scudo (scripts/heraldry/archive_cutout.js): regione ${c.region.join(',')} della pagina, larghezza ${c.width} px, ` +
            `inchiostro sotto luminanza ${c.ink}, chiusura ${c.close || 0} px, contorno ${c.outline} px; fuori dallo scudo trasparente, colori dell'archivio invariati`,
          original_sha1: '',
        };
        rec.symbols.push({
          kind: a.kind, role: a.role, status: 'candidate', historical_status: historical_status(a), certainty: a.certainty, design_type: 'historical',
          file: rel, width: size[0], height: size[1], sha256: crypto.createHash('sha256').update(buf).digest('hex'), period: a.period, ...years(a),
          historical_sources: [{ type: 'primary', citation: `${ar.title}, ${ar.institution}, ${ar.shelfmark} (${ar.date}): ${ar.locator}`, url: ar.page_url }],
          reviewed_by: REVIEWER, reviewed_on: a.reviewed_on || REVIEWED_ON, source,
        });
        attribution.push({ rel, entity: e.name, ...source });
        continue;
      }
      const found = lookup(e, a);
      if (!found) { problems.push(`${e.id}: ${a.file} has no Commons metadata${offline ? ' in the snapshot' : ''}`); continue; }
      const info = found.commons;
      if (!FREE.test(info.license) || /NC|ND/.test(info.license) || info.non_free === 'true') {
        rec.rejected.push({ file: a.file, reason: `licenza non libera o assente (${info.license || 'nessuna'})`, reviewed_on: a.reviewed_on || REVIEWED_ON });
        continue;
      }
      // Phase 2.11: a still GIF is converted to PNG from the original file (scripts/heraldry/gif_to_png.js: every pixel
      // kept, an animated GIF refused); the conversion is said in the attribution.
      const gif = /\.gif$/i.test(info.thumb_url) || info.mime === 'image/gif';
      const ext2 = gif ? 'png' : /\.jpe?g$/i.test(info.thumb_url) ? 'jpg' : /\.png$/i.test(info.thumb_url) ? 'png' : null;
      if (!ext2) { rec.rejected.push({ file: a.file, reason: 'formato non supportato dal gioco (solo PNG e JPEG)', reviewed_on: a.reviewed_on || REVIEWED_ON }); continue; }
      const source_url = gif ? info.url : info.thumb_url;
      let base = a.role === 'state' ? a.kind : `${a.kind}-${a.role}`;
      for (let n = 2; used.has(base); n++) base = `${a.role === 'state' ? a.kind : `${a.kind}-${a.role}`}-${n}`;
      used.add(base);
      const rel = `assets/heraldry/${e.id}/${base}.${ext2}`;
      const abs = path.join(root, rel);
      let buf;
      if (fs.existsSync(abs) && (offline || (cache[rel] && cache[rel].sha1 === info.sha1 && cache[rel].url === source_url))) {
        buf = fs.readFileSync(abs);
      } else if (offline) {
        problems.push(`${rel}: missing (offline: nothing is downloaded)`);
        continue;
      } else {
        buf = await download(source_url);
        if (gif) {
          try { buf = gifToPng(buf).png; } catch (err) {
            rec.rejected.push({ file: a.file, reason: `GIF non convertibile: ${err.message}`, reviewed_on: a.reviewed_on || REVIEWED_ON });
            continue;
          }
        }
        if (!check) {
          fs.mkdirSync(path.dirname(abs), { recursive: true });
          fs.writeFileSync(abs, buf);
          cache[rel] = { sha1: info.sha1, url: source_url };
        }
        await sleep(400);
      }
      const size = image_size(buf);
      if (!size) { problems.push(`${rel}: cannot read the image size`); continue; }
      newSnapshot[`${e.id}|${norm(a.file)}`] = found;
      const sha256 = crypto.createHash('sha256').update(buf).digest('hex');
      const share_alike = /SA/.test(info.license);
      // Phase 2.10: no author on Commons: the first uploader (data/heraldry/uploaders.json), said to be the uploader.
      const up = uploaders[info.commons_title];
      const artist = info.artist || (up ? up.uploader + " (caricatore su Commons; nessun autore indicato nella descrizione)" : "");
      const source = {
        repository: found.via === 'flags_repository' ? 'Wikimedia Commons (trovato tramite il Flags Repository)' : 'Wikimedia Commons',
        found_via: found.via, flags_repository_id: found.flag_id,
        article: found.article, article_revid: found.article_revid, infobox_field: found.infobox_field, caption: found.caption,
        search_query: found.search_query,
        commons_title: info.commons_title, description_url: info.description_url, asset_url: source_url,
        ...(gif ? { conversion: 'GIF originale (un solo fotogramma) convertito in PNG RGBA senza perdite da scripts/heraldry/gif_to_png.js: colori della palette invariati, indice trasparente come alfa 0' } : {}),
        author: artist, credit: info.credit, license: info.license, license_url: info.license_url,
        attribution_required: info.attribution_required === 'true', share_alike, restrictions: info.restrictions,
        attribution: `${artist || 'autore non indicato su Commons'}, «${info.commons_title.replace(/^File:/, '')}», ${info.license}${info.license_url ? ` (${info.license_url})` : ''}, via Wikimedia Commons`,
        original_sha1: info.sha1,
      };
      rec.symbols.push({
        kind: a.kind, role: a.role, status: 'candidate', historical_status: historical_status(a), certainty: a.certainty,
        design_type: a.design_type || 'historical_reconstruction',  // phase 2.12.2: a modern drawing, unless the file is a document of the time
        file: rel, width: size[0], height: size[1], sha256, period: a.period, ...years(a),
        historical_sources: historical_sources(a, info), reviewed_by: REVIEWER, reviewed_on: a.reviewed_on || REVIEWED_ON, source,
      });
      attribution.push({ rel, entity: e.name, ...source });
    }
    // Phase 2.10: a person's decisions (data/heraldry/human_review.json). Approved: the symbol is verified by that
    // person; rejected: it goes, with the reviewer's reason. An assistant never writes a decision.
    for (const d of humanReview.filter(x => x.entity === e.id && !isOriginalFile(x.file))) {  // originals: after they are drawn, below
      if (!/^(person|github):/.test(d.reviewer || '')) { problems.push(`${e.id}: a decision without a person (${d.reviewer || 'none'}) is ignored`); continue; }
      // The file is named as the registry does (assets/heraldry/<id>/...) or by its Commons title, with or without "File:".
      const named = String(d.file || '').replace(/^File:/, '').replace(/_/g, ' ');
      const i = rec.symbols.findIndex(sy => sy.file === d.file || sy.source.commons_title.replace(/^File:/, '').replace(/_/g, ' ') === named);
      if (i < 0) { problems.push(`${e.id}: decision on ${d.file}, not a symbol of the registry`); continue; }
      if (d.decision === 'approved') {
        Object.assign(rec.symbols[i], { status: 'verified', historical_status: 'VERIFICATO_STORICAMENTE', reviewed_by: d.reviewer, reviewed_on: d.date || REVIEWED_ON });
      } else if (d.decision === 'rejected') {
        const [gone] = rec.symbols.splice(i, 1);
        rec.rejected.push({ file: gone.source.commons_title.replace(/^File:/, ''), reason: `rifiutato da ${d.reviewer}: ${d.note || 'senza motivo indicato'}`, reviewed_on: d.date || REVIEWED_ON });
      } else if (d.decision !== 'needs_research') {  // phase 2.11: needs_research keeps the symbol as it is (review_inventory.js shows it)
        problems.push(`${e.id}: decision "${d.decision}" is not approved, rejected or needs_research`);
      }
    }
    // Phase 2.12.1: the type of insignia. A flag must have one, from insignia.json; arms, seals and emblems are what their
    // kind says.
    for (const sy of rec.symbols) {
      if (sy.kind !== 'flag') { sy.insignia = { coat_of_arms: 'arms', seal: 'seal', emblem: 'emblem' }[sy.kind] || sy.kind; continue; }
      const it = insignia[sy.file];
      if (!it || !INSIGNIA.includes(it.type)) { problems.push(`${e.id}: flag ${sy.file} without a known insignia type in data/heraldry/insignia.json`); continue; }
      sy.insignia = it.type;
      sy.insignia_note = it.why || '';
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

  // Priority 2 (docs/reports/heraldry/PHASE_P2_MISSING_EMBLEMS.md): every nation of the campaign left without a historical
  // symbol gets an ORIGINAL emblem of the project (scripts/heraldry/originals.js), declared as such everywhere: design_type
  // ai_original, found_via aeternum_original, historical status NON_VERIFICATO, no historical source, a period that says it
  // is no period. The record keeps its missing_reason (why there is no historical symbol). A person may approve it as the
  // game's emblem (verified, never VERIFICATO_STORICAMENTE), reject it (the provisional mark comes back) or ask for research.
  const campaignIds = new Set(read('data/campaigns/world_1444/campaign.json').nations.map(n => n.entity));
  const bare = records.filter(r => campaignIds.has(r.entity) && !r.symbols.length);
  const bareIds = bare.map(r => r.entity);
  for (const rec of bare) {
    const o = originals.draw(rec.entity, bareIds), s = o.spec;
    const rel = `assets/heraldry/${rec.entity}/original.png`, relSvg = `assets/heraldry/${rec.entity}/original.svg`;
    if (check) {
      const now = fs.existsSync(path.join(root, rel)) ? fs.readFileSync(path.join(root, rel)) : null;
      if (!now || !now.equals(o.png)) problems.push(`${rel}: differs from originals.js`);
    } else if (!only || only.has(rec.entity)) {
      fs.mkdirSync(path.dirname(path.join(outRoot, rel)), { recursive: true });
      fs.writeFileSync(path.join(outRoot, rel), o.png);
      fs.writeFileSync(path.join(outRoot, relSvg), o.svg);
    }
    const source = {
      repository: 'AETERNUM (emblema originale del progetto)', found_via: 'aeternum_original', flags_repository_id: '', article: '', article_revid: null,
      infobox_field: '', caption: '', search_query: '', commons_title: '', description_url: '', asset_url: '',
      author: 'AETERNUM: regole scritte da assistant:claude in scripts/heraldry/originals.js', credit: 'emblema originale del progetto, non storico',
      license: 'Opera del progetto', license_url: '', attribution_required: false, share_alike: false, restrictions: '',
      attribution: `AETERNUM, emblema originale (${relSvg}): ${s.tradition_name}, ${s.what}. Non è un simbolo storico.`,
      conversion: 'SVG e PNG dalla stessa geometria (scripts/heraldry/originals.js con il rasterizzatore di scripts/heraldry/design.js, 4×4 campioni per pixel); nessun generatore di immagini',
      original_sha1: '', design_file: relSvg, design_rationale: s.concept, generation_tool: 'scripts/heraldry/originals.js (regole scritte dall\'assistente, le stesse per ogni nazione)',
      generation_model: 'nessuno: nessun modello di immagini', generation_prompt: 'non applicabile (nessun prompt): ' + s.cultural_references,
      generation_date: ORIGINAL_DATE,
      license_status: 'pending_owner_decision: licenza propria non ancora decisa dal proprietario del progetto (nessuna CC0 né pubblico dominio assegnati); opera originale del progetto, nessun materiale di terzi; l\'autore materiale è un assistente AI, e la tutela d\'autore di un\'opera così prodotta non è certa in ogni ordinamento',
    };
    const sym = {
      kind: s.kind, role: 'state', status: 'candidate', historical_status: 'NON_VERIFICATO', certainty: 'low', design_type: 'ai_original',
      file: rel, width: o.width, height: o.height, sha256: crypto.createHash('sha256').update(o.png).digest('hex'),
      period: 'emblema originale AETERNUM: nessun periodo storico, non è un simbolo d\'epoca', used_from: '', used_to: '', attested_from: '', attested_to: '',
      historical_sources: [], reviewed_by: REVIEWER, reviewed_on: ORIGINAL_DATE, source,
      insignia: s.insignia, insignia_note: s.insignia === 'original_banner' ? 'vessillo originale del progetto, non un\'insegna storica' : '',
    };
    rec.symbols.push(sym);
    attribution.push({ rel, entity: rec.name, ...source });
    for (const d of humanReview.filter(x => x.entity === rec.entity && isOriginalFile(x.file))) {
      if (!/^(person|github):/.test(d.reviewer || '')) { problems.push(`${rec.entity}: a decision without a person (${d.reviewer || 'none'}) is ignored`); continue; }
      if (d.decision === 'approved') Object.assign(sym, { status: 'verified', reviewed_by: d.reviewer, reviewed_on: d.date || ORIGINAL_DATE });
      else if (d.decision === 'rejected') {
        rec.symbols.splice(rec.symbols.indexOf(sym), 1);
        rec.rejected.push({ file: rel, reason: `emblema originale rifiutato da ${d.reviewer}: ${d.note || 'senza motivo indicato'}`, reviewed_on: d.date || ORIGINAL_DATE });
      } else if (d.decision !== 'needs_research') problems.push(`${rec.entity}: decision "${d.decision}" is not approved, rejected or needs_research`);
    }
  }

  // P2-R: the project owner's acceptance for use in the game, one decision per symbol (entity + registry path). Only the
  // authority "project_owner" (with the reviewer "project_owner", never a made-up name) or a person may give it.
  {
    const seen = new Set();
    for (const d of usageDecisions) {
      const key = `${d.entity}|${d.file}`;
      if (seen.has(key)) { problems.push(`${key}: more than one in-game-use decision`); continue; }
      seen.add(key);
      const byOwner = d.authority === 'project_owner' && d.reviewer === 'project_owner';
      if (!byOwner && !/^(person|github):/.test(d.reviewer || '')) { problems.push(`${key}: an in-game-use decision without the owner or a person is ignored`); continue; }
      if (d.decision !== 'approved') { problems.push(`${key}: in-game-use decision "${d.decision}" is not approved`); continue; }
      if (!d.date) { problems.push(`${key}: in-game-use decision without a date`); continue; }
      const rec = records.find(r => r.entity === d.entity);
      const sym = rec && rec.symbols.find(s => s.file === d.file);
      if (!sym) { problems.push(`${key}: in-game-use decision on a symbol that is not in the registry`); continue; }
      sym.usage_approval = { status: 'approved', authority: d.authority || 'person', scope: USAGE, reviewer: d.reviewer, date: d.date, note: d.note || '' };
    }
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
    'Alcuni file sono stati trovati tramite il [Flags Repository](https://github.com/niemela/flags) di Fredrik Niemelä (metadati CC BY-SA 4.0): l\'immagine usata è sempre quella del file di Commons indicato, con la sua licenza.', '',
    'Dalla fase 2.12 alcune immagini vengono direttamente dalla digitalizzazione dell\'istituzione che conserva il documento (IIIF), non da Commons: per queste sono indicati istituzione, segnatura, posizione nel documento, condizioni d\'uso della riproduzione e il ritaglio fatto dal progetto.', '',
    'Dalla fase 2.12.2 alcune immagini sono disegni del progetto (`scripts/heraldry/design.js`), fatti da una blasonatura che una fonte riporta, quando non esiste un\'immagine con licenza libera: geometria scritta a mano dall\'assistente, nessun generatore di immagini, nessun materiale di terzi. Accanto al PNG c\'è l\'SVG da cui viene.', ''];
  md.push('Dalla Priorità 2 (2 dicembre 2026) le nazioni senza un simbolo storico documentabile hanno un **emblema originale AETERNUM** (`scripts/heraldry/originals.js`): forma scelta dalla tradizione dei simboli del tipo di Stato, colore dello Stato sulla mappa, figura geometrica astratta; nessun generatore di immagini, nessun simbolo storico ripreso. **Non sono simboli storici** e il gioco li chiama così.', '');
  for (const a of attribution) {
    if (a.found_via === 'aeternum_original') {  // Priority 2
      md.push(`## ${a.rel}`, '', `- Entità: ${a.entity}`, `- Origine: ${a.attribution}`, `- Sorgente del disegno: ${a.design_file}`,
        `- Concetto: ${a.design_rationale}`, `- Strumento: ${a.generation_tool}; modello di immagini: ${a.generation_model}; data: ${a.generation_date}`,
        `- Condizioni: ${a.license_status}`, '');
      continue;
    }
    if (a.found_via === 'figma_ai') {  // phase 2.12.2, Figma studio
      md.push(`## ${a.rel}`, '', `- Entità: ${a.entity}`, `- Origine: ${a.attribution}`, `- File Figma: ${a.description_url} (pagina «${a.figma_page}», nodo ${a.figma_node})`,
        `- Sorgente vettoriale: ${a.design_file}`, `- Strumento: ${a.generation_tool}; modello: ${a.generation_model}; data: ${a.generation_date}`,
        `- Prompt: ${a.generation_prompt}`, `- Scelte del disegno: ${a.design_rationale}`, `- Alternative: ${a.figma_alternatives}`,
        `- Modifica: ${a.conversion}`, `- Condizioni: ${a.license_status}`, '');
      continue;
    }
    if (a.found_via === 'project_design') {  // phase 2.12.2
      md.push(`## ${a.rel}`, '', `- Entità: ${a.entity}`, `- Origine: ${a.attribution}`, `- Sorgente del disegno: ${a.design_file}`,
        `- Fonte della blasonatura: ${a.description_url || '(vedi il registro)'}`, `- Scelte del disegno: ${a.design_rationale}`,
        `- Strumento: ${a.generation_tool}; modello di immagini: ${a.generation_model}`, `- Licenza: ${a.license_status}`, '');
      continue;
    }
    if (a.found_via === 'archive') {  // phase 2.12
      md.push(`## ${a.rel}`, '', `- Entità: ${a.entity}`, `- Documento: ${a.institution}, ${a.shelfmark} — [scheda](${a.description_url})${a.iiif_manifest ? `, [manifesto IIIF](${a.iiif_manifest})` : ''}`,
        `- Posizione: ${a.locator}`, `- Autore dell'opera: ${a.author}`, `- Riproduzione digitale: ${a.credit}`,
        `- Licenza: ${a.license}${a.license_url ? ` (${a.license_url})` : ''}`, `- Condizioni d'uso verificate: ${a.rights_note}`,
        `- Immagine richiesta: ${a.asset_url}`, `- Modifica: ${a.conversion}`, '');
      continue;
    }
    md.push(`## ${a.rel}`, '', `- Entità: ${a.entity}`, `- File: [${a.commons_title}](${a.description_url})`,
      `- Autore: ${a.author || '(non indicato su Commons)'}`, `- Fonte indicata su Commons: ${a.credit || '(non indicata)'}`,
      `- Licenza: ${a.license}${a.license_url ? ` (${a.license_url})` : ''}${a.share_alike ? ' — condividi allo stesso modo' : ''}`);
    if (a.restrictions) md.push(`- Restrizioni indicate su Commons: ${a.restrictions}`);
    if (a.found_via === 'flags_repository') md.push(`- Trovato tramite il Flags Repository: voce \`${a.flags_repository_id}\``);
    if (a.conversion) md.push(`- Modifica: ${a.conversion}`);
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
