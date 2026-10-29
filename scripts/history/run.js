// Writes data/history/1444/*.json from the authoring modules.
// usage: node run.js <aeternum repo root>
'use strict';
const fs = require('fs');
const path = require('path');

const root = process.argv[2];
if (!root) throw new Error('usage: node run.js <repo root>');
const { data } = require('./common');
require('./catalogs');
require('./europe');
require('./africa');
require('./asia');
require('./americas');
require('./oceania');
require('./heads');  // who governs each polity on the start date (docs/rulers.md)

// --- provinces of the world (land sets only)
const provinces = new Map();
for (const set of ['mondo', 'italia_pilota']) {
  const g = JSON.parse(fs.readFileSync(path.join(root, 'data/world/provinces', set, 'provinces.geojson'), 'utf8'));
  for (const f of g.features) provinces.set(f.properties.id, { set, region: f.properties.region_id });
}
const regionCodes = new Set([...provinces.values()].map(p => p.region));

// --- census regions: split tokens into modern region codes, province ids and province sets
for (const m of data.regions) {
  for (const s of m.subregions) {
    const countries = [], ids = [], sets = [];
    for (const t of s.countries) {
      if (t === 'ita') sets.push('italia_pilota');
      else if (provinces.has(t) && !regionCodes.has(t)) ids.push(t);
      else if (regionCodes.has(t)) countries.push(t);
      else throw new Error(`census token ${t} in ${s.id} is neither a region nor a province`);
    }
    s.countries = countries;
    s.provinces = ids;
    s.province_sets = sets;
  }
}

// --- cross-reference checks (the C++ validator repeats these; this is quick feedback while authoring)
const errors = [];
const ids = kind => new Set(data[kind].map(x => x.id));
const E = ids('entities'), P = ids('peoples'), G = ids('gaps'), CU = ids('cultures'), RE = ids('religions'), LA = ids('languages'), RU = ids('rulers');
for (const kind of ['entities', 'rulers', 'relations', 'territory', 'peoples', 'gaps', 'cultures', 'religions', 'languages']) {
  const seen = new Set();
  for (const x of data[kind]) { if (seen.has(x.id)) errors.push(`${kind}: duplicate id ${x.id}`); seen.add(x.id); }
}
for (const e of data.entities) {
  for (const c of e.culture_ids) if (!CU.has(c)) errors.push(`${e.id}: culture ${c}`);
  for (const r of e.religion_ids) if (!RE.has(r)) errors.push(`${e.id}: religion ${r}`);
  for (const l of e.language_ids) if (!LA.has(l)) errors.push(`${e.id}: language ${l}`);
  if (e.ruler_id && !RU.has(e.ruler_id)) errors.push(`${e.id}: ruler ${e.ruler_id}`);
  if (e.overlord_id && !E.has(e.overlord_id)) errors.push(`${e.id}: overlord ${e.overlord_id}`);
  if (e.capital && !provinces.has(e.capital.province_id)) errors.push(`${e.id}: capital province ${e.capital.province_id}`);
  if (!data.regions.find(m => m.id === e.macroregion)?.subregions.find(s => s.id === e.subregion)) errors.push(`${e.id}: region ${e.macroregion}/${e.subregion}`);
}
for (const r of data.rulers) if (!E.has(r.entity_id)) errors.push(`ruler ${r.id}: entity ${r.entity_id}`);
for (const r of data.relations) for (const x of [r.a, r.b]) if (!E.has(x)) errors.push(`relation ${r.id}: entity ${x}`);
for (const p of data.peoples) if (!data.regions.find(m => m.id === p.macroregion)?.subregions.find(s => s.id === p.subregion)) errors.push(`people ${p.id}: region`);
for (const t of data.territory) {
  for (const x of [t.owner, t.controller, t.local_authority, ...(t.claims || [])]) if (x && !E.has(x)) errors.push(`rule ${t.id}: entity ${x}`);
  for (const x of t.peoples || []) if (!P.has(x)) errors.push(`rule ${t.id}: people ${x}`);
  if (t.gap && !G.has(t.gap)) errors.push(`rule ${t.id}: gap ${t.gap}`);
  if (t.match && !regionCodes.has(t.match.region)) errors.push(`rule ${t.id}: region ${t.match.region}`);
  for (const p of t.provinces || []) if (!provinces.has(p)) errors.push(`rule ${t.id}: province ${p}`);
}
// coverage: every province must be matched by a rule and belong to one subregion
const covered = new Set();
for (const t of data.territory) {
  if (t.match) for (const [id, p] of provinces) { if (p.region === t.match.region) covered.add(id); }
  for (const p of t.provinces || []) covered.add(p);
}
const missing = [...provinces.keys()].filter(id => !covered.has(id));
const census = new Map();
for (const m of data.regions) for (const s of m.subregions) {
  for (const [id, p] of provinces) {
    const hit = s.provinces.includes(id) || s.province_sets.includes(p.set) || (s.countries.includes(p.region));
    if (hit) (census.get(id) || census.set(id, []).get(id)).push(`${m.id}/${s.id}`);
  }
}
// a province listed explicitly wins over its country's subregion
const noCensus = [], multiCensus = [];
for (const id of provinces.keys()) {
  const hits = census.get(id) || [];
  if (hits.length === 0) noCensus.push(id);
  else if (hits.length > 1) {
    const explicit = data.regions.flatMap(m => m.subregions.filter(s => s.provinces.includes(id)).map(s => `${m.id}/${s.id}`));
    if (explicit.length !== 1) multiCensus.push(`${id}: ${hits.join(', ')}`);
  }
}
if (missing.length) errors.push(`${missing.length} provinces without a territory rule: ${missing.slice(0, 40).join(', ')}`);
if (noCensus.length) errors.push(`${noCensus.length} provinces outside the census: ${noCensus.slice(0, 40).join(', ')}`);
if (multiCensus.length) errors.push(`${multiCensus.length} provinces in more than one subregion: ${multiCensus.slice(0, 20).join('; ')}`);
if (errors.length) { console.error(errors.join('\n')); process.exit(1); }

// --- stable three-letter tags: tags already written to entities.json are kept,
// new entities get the first free tag built from the letters of their id.
const out = path.join(root, 'data/history/1444');
const previous = new Map();
try {
  for (const e of JSON.parse(fs.readFileSync(path.join(out, 'entities.json'), 'utf8')).entities) if (e.tag) previous.set(e.id, e.tag);
} catch (_) { /* first run */ }
const used = new Set();
for (const e of data.entities) {
  const kept = previous.get(e.id);
  if (kept && !used.has(kept)) { e.tag = kept; used.add(kept); }
}
for (const e of data.entities) {
  if (e.tag) continue;
  const letters = e.id.toUpperCase().replace(/[^A-Z]/g, '');
  const candidates = [letters.slice(0, 3)];
  for (let i = 1; i < letters.length; i++) for (let j = i + 1; j < letters.length; j++) candidates.push(letters[0] + letters[i] + letters[j]);
  for (const a of 'ABCDEFGHIJKLMNOPQRSTUVWXYZ') for (const b of 'ABCDEFGHIJKLMNOPQRSTUVWXYZ') candidates.push(letters[0] + a + b);
  e.tag = candidates.find(t => t.length === 3 && !used.has(t));
  used.add(e.tag);
}
// tag first, for readability of the JSON
data.entities = data.entities.map(({ id, tag, ...rest }) => ({ id, tag, ...rest }));

// --- rulers: identity from the Wikidata snapshot (offline; docs/rulers.md)
const { merge } = require('./wikidata_merge');
const snapshotFile = path.join(out, 'wikidata.json');
const snapshot = JSON.parse(fs.readFileSync(snapshotFile, 'utf8'));
merge(data.rulers, data.entities, snapshot);
fs.mkdirSync(path.join(out, 'reports'), { recursive: true });
writeRulerReport(path.join(out, 'reports'), snapshot);

// Coverage of the heads of the polities on the start date (docs/rulers.md).
function writeRulerReport(dir, snap) {
  const year = s => (s ? Number(String(s).slice(0, 4)) : null);
  // As the campaign builder (active_on): a start known only as "1444" or "1444-03" may
  // fall after 1 January, so the polity is not there yet unless the day says otherwise.
  const startsBy = s => { if (!s) return true; const p = String(s).split('-'); const y = Number(p[0]); return y < 1444 || (y === 1444 && p.length === 3 && p[1] === '01' && p[2] === '01'); };
  const exists = e => startsBy(e.start_date) && (year(e.end_date) === null || year(e.end_date) >= 1444);
  const byId = new Map(data.rulers.map(r => [r.id, r]));
  const rows = [], c = { polities: 0, ruler: 0, confirmed: 0, compatible: 0, conflict: 0, not_in_wikidata: 0, no_item: 0, birth_day: 0, birth_partial: 0,
    religion: 0, religion_office: 0, culture: 0, collective: 0, vacant: 0, disputed: 0, unidentified: 0, doubts: 0 };
  for (const e of data.entities.filter(exists).sort((a, b) => a.id.localeCompare(b.id))) {
    c.polities++;
    const r = e.ruler_id ? byId.get(e.ruler_id) : null;
    if (r) {
      c.ruler++;
      const a = r.association ? r.association.status : 'no_item';
      c[a]++;
      if (r.birth && r.birth.length === 10) c.birth_day++;
      else if (r.birth) c.birth_partial++;
      if (r.religion) { c.religion++; if (r.religion_source === 'office') c.religion_office++; }
      if (r.culture) c.culture++;
      if (a === 'conflict' || (r.checks && r.checks.length) || r.confidence === 'low') c.doubts++;
      rows.push(`| ${e.tag} | ${e.name} | ${r.name} | ${r.title || ''} | ${r.wikidata || '—'} | ${r.birth || '—'} | ${r.religion || '—'} | ${r.culture || '—'} | ${a} | ${(r.checks || []).join('; ').replace(/\|/g, '/')} |`);
    } else {
      const g = e.governance || { kind: 'unidentified', office: '', note: '' };
      c[g.kind]++;
      if (g.kind === 'disputed') c.doubts++;
      rows.push(`| ${e.tag} | ${e.name} | — | ${g.office} | — | — | — | — | ${g.kind} | ${g.note.replace(/\|/g, '/')} |`);
    }
  }
  const pct = n => (c.polities ? (100 * n / c.polities).toFixed(1) : '0') + '%';
  const md = [
    '# Capi delle entità politiche al 1° gennaio 1444',
    '',
    `Generato da \`scripts/history/run.js\` confrontando i dati con l'istantanea Wikidata del ${snap.retrieved_at} (\`data/history/1444/wikidata.json\`, CC0).`,
    'Nessuna voce è verificata da una persona: tutte restano in bozza (draft). «confirmed» vuol dire che una dichiarazione di Wikidata (carica, titolo o capo di Stato con le sue date) lega la persona all\'entità il 1° gennaio 1444, non che uno storico l\'abbia controllata.',
    '',
    '| Misura | Numero |',
    '|---|---|',
    `| Entità politiche nello scenario iniziale | ${c.polities} |`,
    `| con un governante storico identificato | ${c.ruler} (${pct(c.ruler)}) |`,
    `| associazione confermata da Wikidata | ${c.confirmed} |`,
    `| associazione compatibile (date di Wikidata troppo imprecise) | ${c.compatible} |`,
    `| associazione in conflitto con Wikidata | ${c.conflict} |`,
    `| persona su Wikidata ma senza cariche che la leghino all'entità | ${c.not_in_wikidata} |`,
    `| persona senza elemento Wikidata | ${c.no_item} |`,
    `| data di nascita completa (giorno) | ${c.birth_day} |`,
    `| data di nascita parziale (anno o mese) | ${c.birth_partial} |`,
    `| religione documentata | ${c.religion} (di cui ${c.religion_office} dalla carica) |`,
    `| cultura (gruppo etnico) documentata | ${c.culture} |`,
    `| governo collegiale, senza un capo individuale | ${c.collective} |`,
    `| carica vacante | ${c.vacant} |`,
    `| capo conteso | ${c.disputed} |`,
    `| capo non identificato | ${c.unidentified} |`,
    `| casi da verificare a mano (conflitti, discordanze, bassa affidabilità, contese) | ${c.doubts} |`,
    '',
    '| Sigla | Entità | Governante | Titolo o governo | Wikidata | Nascita | Religione | Cultura | Associazione | Note e discordanze |',
    '|---|---|---|---|---|---|---|---|---|---|',
    ...rows,
    '',
  ].join('\n');
  fs.writeFileSync(path.join(dir, 'rulers.md'), md);
  fs.writeFileSync(path.join(dir, 'rulers.json'), JSON.stringify({ snapshot: snap.retrieved_at, counts: c }, null, 1) + '\n');
  console.log('rulers on the start date:', JSON.stringify(c));
}

// --- write
fs.mkdirSync(out, { recursive: true });
const header = kind => ({ schema: `aeternum-history-${kind}/1`, start_date: '1444-01-01',
  note: 'Generato da scripts/history: dati in bozza (draft), nessun elemento verificato. Le correzioni manuali vanno in overrides.json.' });
const write = (file, kind, key, list) => fs.writeFileSync(path.join(out, file), JSON.stringify({ ...header(kind), [key]: list }, null, 1) + '\n');
write('entities.json', 'entities', 'entities', data.entities);
write('rulers.json', 'rulers', 'rulers', data.rulers);
write('relations.json', 'relations', 'relations', data.relations);
write('territory.json', 'territory', 'rules', data.territory);
write('peoples.json', 'peoples', 'peoples', data.peoples);
write('cultures.json', 'cultures', 'cultures', data.cultures);
write('religions.json', 'religions', 'religions', data.religions);
write('languages.json', 'languages', 'languages', data.languages);
write('regions.json', 'regions', 'macroregions', data.regions);
write('gaps.json', 'gaps', 'gaps', data.gaps);
const titles = new Set();
const walk = x => { if (Array.isArray(x)) x.forEach(walk); else if (x && typeof x === 'object') { if (x.source === 'wikipedia_en') titles.add(x.citation); Object.values(x).forEach(walk); } };
walk(data);
fs.writeFileSync(path.join(out, '..', '..', '..', 'build', 'history_titles.txt'), [...titles].sort().join('\n') + '\n');
console.log(`entities ${data.entities.length}, rulers ${data.rulers.length}, relations ${data.relations.length}, rules ${data.territory.length}, peoples ${data.peoples.length}, gaps ${data.gaps.length}, cultures ${data.cultures.length}, religions ${data.religions.length}, languages ${data.languages.length}, titles ${titles.size}`);
