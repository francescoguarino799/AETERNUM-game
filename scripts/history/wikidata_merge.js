// Offline comparison of the rulers with the Wikidata snapshot (docs/rulers.md).
//
// For each ruler with a Q-id, from data/history/<dataset>/wikidata.json:
//   - birth and death: the statement of best rank, then of finest precision
//     (day, month or year; anything vaguer is not used). Statements that
//     disagree are listed; when the best ones disagree among themselves the date
//     is left unknown. The calendar is kept: a Gregorian-labelled day before 1582
//     may be a Julian date mislabelled, and the game takes that into account.
//   - religion: P140 statements in force on the start date; without any, the
//     religion of an office the person holds then (said so).
//   - culture: the ethnic group (P172), when stated. Nothing is derived from the
//     polity: the culture of a territory is not the person's.
//   - association with the polity: a position, title or head-of-state statement
//     tying the person to the polity's item and in force on the start date
//     ("confirmed"), uncertain at the precision of the dates ("compatible"),
//     contradicted ("conflict") or absent ("not_in_wikidata").
// Nothing here reads the network.
'use strict';

let START = { y: 1444, m: 1, d: 1 };  // set by merge() from the dataset's start date
const GENERIC_CHRISTIANITY = 'Q5043';

function parse(t) {
  if (!t) return null;
  const m = /^([+-])(\d+)-(\d\d)-(\d\d)/.exec(t.time);
  if (!m) return null;
  const y = (m[1] === '-' ? -1 : 1) * Number(m[2]);
  return { y, m: Number(m[3]), d: Number(m[4]), precision: t.precision, calendar: t.calendar, rank: t.rank || 'normal' };
}
const pad = (n, w = 2) => String(n).padStart(w, '0');
function iso(p) {
  if (p.precision >= 11) return `${pad(p.y, 4)}-${pad(p.m)}-${pad(p.d)}`;
  if (p.precision === 10) return `${pad(p.y, 4)}-${pad(p.m)}`;
  return pad(p.y, 4);
}
// [first, last] day of a partial date as y*10000+m*100+d, for comparisons.
function span(p) {
  if (!p) return null;
  if (p.precision >= 11) { const v = p.y * 10000 + p.m * 100 + p.d; return [v, v]; }
  if (p.precision === 10) return [p.y * 10000 + p.m * 100 + 1, p.y * 10000 + p.m * 100 + 31];
  return [p.y * 10000 + 101, p.y * 10000 + 1231];
}
let startKey = START.y * 10000 + START.m * 100 + START.d;
let startLabel = '';
const { dayLabel } = require('./datasets');

// Best date among statements; `issues` gets the disagreements.
function best(list, what, issues) {
  const rankOrder = { preferred: 2, normal: 1, deprecated: 0 };
  const xs = list.map(parse).filter(x => x && x.precision >= 9 && x.rank !== 'deprecated');
  if (!xs.length) return null;
  xs.sort((a, b) => (rankOrder[b.rank] - rankOrder[a.rank]) || (b.precision - a.precision));
  const top = xs[0];
  const agree = (a, b) => { const sa = span(a), sb = span(b); return sa[0] <= sb[1] && sb[0] <= sa[1]; };
  const rivals = xs.slice(1).filter(x => !agree(x, top));
  if (rivals.length) {
    const same = rivals.filter(x => x.rank === top.rank && x.precision === top.precision);
    issues.push(`${what}: Wikidata ha valori discordanti (${xs.map(iso).join(', ')})` + (same.length ? '; data lasciata sconosciuta' : `; usato ${iso(top)}, il più preciso`));
    if (same.length) return null;
  }
  return top;
}

// Is a statement with start/end qualifiers in force on the start date?
// true, false, or null when the precision of its dates cannot tell.
function inForce(s) {
  const a = span(parse(s.start)), b = span(parse(s.end));
  if (a && a[0] > startKey) return false;
  if (b && b[1] < startKey) return false;
  if ((a && a[1] > startKey) || (b && b[0] < startKey)) return null;
  return true;
}

function label(items, q) {
  const i = items[q];
  return i ? (i.label.it || i.label.en || q) : q;
}

function merge(rulers, entities, snapshot, start = '1444-01-01') {
  const [sy, sm, sd] = start.split('-').map(Number);
  START = { y: sy, m: sm, d: sd };
  startKey = START.y * 10000 + START.m * 100 + START.d;
  startLabel = dayLabel(start);
  const report = [];
  const polityOf = id => snapshot.polities[id] || null;
  for (const r of rulers) {
    const issues = [];
    const p = r.wikidata ? snapshot.people[r.wikidata] : null;
    if (r.wikidata && (!p || p.missing)) issues.push(`elemento ${r.wikidata} assente dall'istantanea`);
    if (p && !p.missing) {
      if (!p.human) issues.push(`${r.wikidata} non è un essere umano (P31) su Wikidata`);
      r.wikidata_rev = p.lastrevid;
      if (!r.full_name && p.label.it && p.label.it !== r.name) r.label_it = p.label.it;
      if (p.sex.includes('Q6581072')) r.sex = 'f';
      const b = best(p.birth, 'nascita', issues), d = best(p.death, 'morte', issues);
      if (b) {
        if (span(b)[0] > startKey) issues.push(`nascita ${iso(b)} dopo l'inizio della campagna: non usata`);
        else { r.birth = iso(b); r.birth_calendar = b.calendar; }
      }
      if (d) {
        if (span(d)[1] < startKey) issues.push(`morte ${iso(d)} prima dell'inizio della campagna`);
        r.death = iso(d);
        r.death_calendar = d.calendar;
      }
      if (b && d && span(b)[0] > span(d)[1]) issues.push('nascita dopo la morte su Wikidata');
      // Religion in force on the start date.
      let rel = p.religion.filter(x => x.rank !== 'deprecated' && inForce(x) !== false).map(x => x.item);
      if (rel.length > 1) rel = rel.filter(q => q !== GENERIC_CHRISTIANITY);
      if (rel.length) { r.religion = [...new Set(rel)].map(q => label(snapshot.items, q)).join(' / '); r.religion_source = 'wikidata'; }
      else {
        const offices = p.positions.concat(p.titles).filter(x => inForce(x) === true);
        const fromOffice = [...new Set(offices.flatMap(x => (snapshot.items[x.item] || { religion: [] }).religion))];
        if (fromOffice.length === 1) { r.religion = label(snapshot.items, fromOffice[0]); r.religion_source = 'office'; }
      }
      const eth = p.ethnic.filter(x => x.rank !== 'deprecated').map(x => label(snapshot.items, x.item));
      if (eth.length) { r.culture = [...new Set(eth)].join(' / '); r.culture_source = 'wikidata'; }
      // Association with the polity.
      const pol = polityOf(r.entity_id);
      let status = 'not_in_wikidata', detail = 'nessuna carica su Wikidata lega la persona a questa entità';
      if (!pol) detail = "l'entità non ha un elemento Wikidata nell'istantanea";
      else {
        const ties = p.positions.concat(p.titles).filter(x => {
          const it = snapshot.items[x.item] || { jurisdiction: [] };
          return it.jurisdiction.includes(pol.item) || pol.office.includes(x.item) || (x.of || []).includes(pol.item);
        });
        for (const h of pol.heads) if (h.item === r.wikidata) ties.push({ item: 'P35', start: h.start, end: h.end });
        if (ties.length) {
          const f = ties.map(inForce);
          const what = ties.map(x => (x.item === 'P35' ? 'capo di Stato' : label(snapshot.items, x.item)) + (x.start || x.end ? ` (${x.start ? iso(parse(x.start)) : '…'}–${x.end ? iso(parse(x.end)) : '…'})` : '')).join('; ');
          if (f.includes(true)) { status = 'confirmed'; detail = what; }
          else if (f.includes(null)) { status = 'compatible'; detail = what + ': date troppo imprecise per confermare il ' + startLabel; }
          else { status = 'conflict'; detail = what + ': non in carica il ' + startLabel + ' secondo Wikidata'; }
        }
      }
      r.association = { status, detail };
    } else if (!r.wikidata) {
      r.association = { status: 'no_item', detail: 'nessun elemento Wikidata identificato per la persona' };
    }
    if (issues.length) r.checks = issues;
    report.push(r);
  }
  return report;
}

module.exports = { merge, START };
