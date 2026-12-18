// Snapshot of what Wikidata says about the rulers of the 1444 dataset (docs/rulers.md).
//
//   node scripts/history/wikidata_rulers.js [--root DIR]
//
// Needs the network; nothing else does. Reads the Q-ids named by the authoring
// modules (scripts/history/heads.js), the Wikidata items of the polities (from
// the English Wikipedia article each entity cites) and writes
// data/history/1444/wikidata.json:
//   - for each person: revision, labels, birth and death statements (time,
//     precision, calendar, rank), religion (P140), ethnic group (P172), sex,
//     positions held (P39) and noble titles (P97) with their qualifiers;
//   - for each referenced item: Italian and English labels, the jurisdiction of
//     an office (P1001) and its religion (P140);
//   - for each polity: its head-of-state office (P1906) and heads (P35).
// Wikidata's structured data is CC0 (data/sources/registry.json, id "wikidata").
// The comparison with the dataset is done offline by run.js (wikidata_merge.js).
'use strict';
const fs = require('fs');
const path = require('path');
const { api, sleep } = require('../heraldry/commons.js');

const root = (() => {
  const i = process.argv.indexOf('--root');
  return i > 0 ? process.argv[i + 1] : path.resolve(__dirname, '..', '..');
})();
const { data } = require('./common');
const DS = require('./datasets').dataset((() => { const i = process.argv.indexOf('--dataset'); return i > 0 ? process.argv[i + 1] : undefined; })());
for (const m of DS.modules) require('./' + m);

const WD = 'https://www.wikidata.org/w/api.php';
const time = c => {
  const v = c.mainsnak && c.mainsnak.datavalue && c.mainsnak.datavalue.value;
  if (!v || !v.time) return null;
  return { time: v.time, precision: v.precision, calendar: v.calendarmodel.endsWith('Q1985786') ? 'julian' : 'gregorian', rank: c.rank };
};
const qtime = (c, p) => {
  const x = c.qualifiers && c.qualifiers[p];
  const v = x && x[0].datavalue && x[0].datavalue.value;
  return v && v.time ? { time: v.time, precision: v.precision, calendar: v.calendarmodel.endsWith('Q1985786') ? 'julian' : 'gregorian' } : null;
};
const item = c => c.mainsnak && c.mainsnak.datavalue && c.mainsnak.datavalue.value && c.mainsnak.datavalue.value.id;
const qitems = (c, p) => ((c.qualifiers && c.qualifiers[p]) || []).map(x => x.datavalue && x.datavalue.value && x.datavalue.value.id).filter(Boolean);
const label = e => ({ it: e.labels && e.labels.it ? e.labels.it.value : null, en: e.labels && e.labels.en ? e.labels.en.value : null });

async function entities(ids, props) {
  const out = {};
  const list = [...new Set(ids)];
  for (let i = 0; i < list.length; i += 50) {
    const j = await api(WD, { action: 'wbgetentities', ids: list.slice(i, i + 50).join('|'), props, languages: 'it|en' });
    Object.assign(out, j.entities);
    await sleep(400);
  }
  return out;
}

(async () => {
  // Polities: the Q-id of the English article each entity cites.
  const titles = {};
  for (const e of data.entities) {
    const s = (e.sources || []).find(x => x.source === 'wikipedia_en');
    if (s) titles[e.id] = s.citation;
  }
  const byTitle = {};
  const tl = [...new Set(Object.values(titles))];
  for (let i = 0; i < tl.length; i += 50) {
    const b = tl.slice(i, i + 50);
    const j = await api('https://en.wikipedia.org/w/api.php', { action: 'query', redirects: '1', prop: 'pageprops', ppprop: 'wikibase_item', titles: b.join('|') });
    const norm = {};
    for (const n of [...(j.query.normalized || []), ...(j.query.redirects || [])]) norm[n.from] = n.to;
    const pages = {};
    for (const p of j.query.pages) pages[p.title] = p;
    for (const t of b) {
      let x = t;
      for (let k = 0; norm[x] && k < 5; k++) x = norm[x];
      byTitle[t] = pages[x] && pages[x].pageprops ? pages[x].pageprops.wikibase_item : null;
    }
    await sleep(400);
  }
  const polityQ = {};
  for (const [id, t] of Object.entries(titles)) if (byTitle[t]) polityQ[id] = byTitle[t];

  const peopleQ = [...new Set(data.rulers.map(r => r.wikidata).filter(Boolean))];
  const people = await entities(peopleQ, 'labels|claims|info');
  const polities = await entities(Object.values(polityQ), 'labels|claims|info');

  const snapshot = { schema: 'aeternum-wikidata-rulers/1', retrieved_at: new Date().toISOString().slice(0, 10), source: 'wikidata',
    license: 'CC0-1.0', api: WD, polities: {}, people: {}, items: {} };
  const refs = new Set();
  for (const [id, q] of Object.entries(polityQ)) {
    const e = polities[q];
    if (!e || e.missing !== undefined) continue;
    const c = e.claims || {};
    const p = { item: q, lastrevid: e.lastrevid, office: (c.P1906 || []).map(item).filter(Boolean),
      heads: (c.P35 || []).map(x => ({ item: item(x), start: qtime(x, 'P580'), end: qtime(x, 'P582') })).filter(x => x.item) };
    p.office.forEach(x => refs.add(x));
    snapshot.polities[id] = p;
  }
  for (const q of peopleQ) {
    const e = people[q];
    if (!e || e.missing !== undefined) { snapshot.people[q] = { missing: true }; continue; }
    const c = e.claims || {};
    const held = p => (c[p] || []).map(x => ({ item: item(x), start: qtime(x, 'P580'), end: qtime(x, 'P582'), of: qitems(x, 'P642').concat(qitems(x, 'P1001')), rank: x.rank })).filter(x => x.item);
    const valued = p => (c[p] || []).map(x => ({ item: item(x), start: qtime(x, 'P580'), end: qtime(x, 'P582'), rank: x.rank })).filter(x => x.item);
    const person = {
      lastrevid: e.lastrevid, label: label(e), human: (c.P31 || []).some(x => item(x) === 'Q5'),
      sex: (c.P21 || []).map(item).filter(Boolean),
      birth: (c.P569 || []).map(time).filter(Boolean), death: (c.P570 || []).map(time).filter(Boolean),
      religion: valued('P140'), ethnic: valued('P172'), positions: held('P39'), titles: held('P97'),
    };
    for (const k of ['religion', 'ethnic', 'positions', 'titles']) for (const x of person[k]) { refs.add(x.item); (x.of || []).forEach(o => refs.add(o)); }
    person.sex.forEach(x => refs.add(x));
    snapshot.people[q] = person;
  }
  const items = await entities([...refs], 'labels|claims');
  for (const [q, e] of Object.entries(items)) {
    if (!e || e.missing !== undefined) continue;
    const c = e.claims || {};
    snapshot.items[q] = { label: label(e), jurisdiction: (c.P1001 || []).map(item).filter(Boolean), religion: (c.P140 || []).map(item).filter(Boolean) };
  }
  // Labels of the religions of offices, too.
  const more = new Set();
  for (const i of Object.values(snapshot.items)) i.religion.forEach(r => { if (!snapshot.items[r]) more.add(r); });
  const extra = await entities([...more], 'labels');
  for (const [q, e] of Object.entries(extra)) if (e && e.missing === undefined) snapshot.items[q] = { label: label(e), jurisdiction: [], religion: [] };

  const sorted = o => Object.fromEntries(Object.keys(o).sort().map(k => [k, o[k]]));
  snapshot.polities = sorted(snapshot.polities);
  snapshot.people = sorted(snapshot.people);
  snapshot.items = sorted(snapshot.items);
  const file = path.join(root, DS.dir, 'wikidata.json');
  fs.writeFileSync(file, JSON.stringify(snapshot, null, 1) + '\n');
  console.log(`${Object.keys(snapshot.people).length} people, ${Object.keys(snapshot.polities).length} polities, ${Object.keys(snapshot.items).length} items -> ${file}`);
})().catch(e => { console.error(e); process.exit(1); });
