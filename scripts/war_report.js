// E4.5.1: the wars of several runs, from aeternum_sim run --war-report FILE.
//   node scripts/war_report.js DIR PREFIX[,PREFIX...] [--md OUT.md] [--title TITLE]
// DIR holds PREFIX_<seed>.json. Durations in years. A war still going on at the end of a run has no end to count:
// it enters the Kaplan-Meier estimate as censored, and is counted apart, never as if it had ended that day.
const fs = require('fs');
const path = require('path');

const args = process.argv.slice(2);
const flag = (name) => { const i = args.indexOf(name); return i >= 0 ? args[i + 1] : null; };
const dir = args[0], prefixes = args[1].split(',');
const YEAR = 365.2425;

const pct = (sorted, q) => {
  if (!sorted.length) return null;
  const at = (sorted.length - 1) * q, lo = Math.floor(at), hi = Math.ceil(at);
  return sorted[lo] + (sorted[hi] - sorted[lo]) * (at - lo);
};
const mean = (a) => (a.length ? a.reduce((x, y) => x + y, 0) / a.length : null);

// Median and mean under censoring; the mean is restricted to the run's length.
function kaplanMeier(items) {
  const sorted = [...items].sort((x, y) => x.days - y.days || (y.ended ? 1 : 0) - (x.ended ? 1 : 0));
  let atRisk = sorted.length, s = 1, last = 0, area = 0, median = null;
  for (const it of sorted) {
    area += s * (it.days - last);
    last = it.days;
    if (it.ended) {
      s *= 1 - 1 / atRisk;
      if (median === null && s <= 0.5) median = it.days;
    }
    atRisk--;
  }
  return { median, restrictedMean: area };
}

function summary(items) {
  const done = items.filter((x) => x.ended).map((x) => x.days).sort((x, y) => x - y);
  const share = (f) => (done.length ? (100 * done.filter(f).length) / done.length : null);
  const km = kaplanMeier(items);
  return {
    n: items.length,
    ended: done.length,
    ongoing: items.length - done.length,
    mean: mean(done) === null ? null : mean(done) / YEAR,
    median: pct(done, 0.5) === null ? null : pct(done, 0.5) / YEAR,
    p10: pct(done, 0.1) === null ? null : pct(done, 0.1) / YEAR,
    p25: pct(done, 0.25) === null ? null : pct(done, 0.25) / YEAR,
    p75: pct(done, 0.75) === null ? null : pct(done, 0.75) / YEAR,
    p90: pct(done, 0.9) === null ? null : pct(done, 0.9) / YEAR,
    within6: share((d) => d <= YEAR / 2),
    within12: share((d) => d <= YEAR),
    within24: share((d) => d <= 2 * YEAR),
    within36: share((d) => d <= 3 * YEAR),
    over60: share((d) => d > 5 * YEAR),
    kmMedian: km.median === null ? null : km.median / YEAR,
    kmMean: km.restrictedMean / YEAR,
  };
}

// Size of a state: by its place in the world by development when the war began.
const sizeOf = (rank) => (rank >= 1 && rank <= 10 ? 'great' : rank <= 40 && rank >= 1 ? 'middle' : 'small');
function pairClass(w) {
  const x = sizeOf(w.rank_a), y = sizeOf(w.rank_b);
  if (x === 'great' && y === 'great') return 'grandi potenze';
  if (x === 'small' && y === 'small') return 'Stati minori';
  if (x === 'great' || y === 'great') return 'grande contro altro';
  return 'regionale';
}

function load(prefix) {
  const wars = [];
  let runs = 0;
  for (const f of fs.readdirSync(dir)) {
    if (!f.startsWith(prefix + '_') || !f.endsWith('.json')) continue;
    const seed = f.slice(prefix.length + 1, -5);
    if (!/^\d+$/.test(seed)) continue;
    const j = JSON.parse(fs.readFileSync(path.join(dir, f), 'utf8'));
    runs++;
    for (const w of j.wars) wars.push({ ...w, seed, days: w.end - Math.max(w.start, j.first_day), lastDay: j.last_day });
  }
  return { runs, wars };
}

// A conflict is the wars begun together: it starts with the first and ends with the last.
function conflicts(wars) {
  const groups = new Map();
  for (const w of wars) {
    const k = w.seed + ':' + w.conflict;
    if (!groups.has(k)) groups.set(k, []);
    groups.get(k).push(w);
  }
  const out = [];
  for (const list of groups.values()) {
    const start = Math.min(...list.map((w) => w.days === undefined ? 0 : w.end - w.days));
    const allEnded = list.every((w) => w.ended);
    const end = Math.max(...list.map((w) => w.end));
    const states = new Set(list.flatMap((w) => [w.a, w.b]));
    const dynastic = list.some((w) => w.goal === 'dynastic');
    const ranks = list.flatMap((w) => [w.rank_a, w.rank_b]).filter((r) => r > 0);
    const greats = new Set(list.flatMap((w) => [[w.a, w.rank_a], [w.b, w.rank_b]]).filter(([, r]) => r >= 1 && r <= 10).map(([t]) => t));
    let kind;
    if (states.size >= 3) kind = 'coalizione';
    else if (dynastic) kind = 'dinastica';
    else if (greats.size >= 2) kind = 'grandi potenze';
    else if (ranks.every((r) => r > 40)) kind = 'limitata (Stati minori)';
    else kind = 'regionale';
    out.push({ days: end - start, ended: allEnded, kind, states: states.size });
  }
  return out;
}

const f1 = (x) => (x === null || x === undefined ? '–' : x.toFixed(2));
const p0 = (x) => (x === null || x === undefined ? '–' : x.toFixed(0) + ' %');
const row = (label, s) => `| ${label} | ${s.n} | ${s.ongoing} | ${f1(s.mean)} | ${f1(s.median)} | ${f1(s.kmMedian)} | ${f1(s.kmMean)} | ${f1(s.p10)} | ${f1(s.p25)} | ${f1(s.p75)} | ${f1(s.p90)} | ${p0(s.within6)} | ${p0(s.within12)} | ${p0(s.within24)} | ${p0(s.within36)} | ${p0(s.over60)} |`;
const HEAD = '| | n | in corso | media | mediana | mediana KM | media KM | p10 | p25 | p75 | p90 | ≤6 m | ≤12 m | ≤24 m | ≤36 m | >5 a |\n|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|';

const lines = [];
const title = flag('--title');
if (title) lines.push('# ' + title, '');
lines.push('Durate in anni. Media e percentili valgono per le guerre concluse; «KM» è la stima Kaplan-Meier, che tiene conto delle guerre ancora in corso a fine corsa (la media KM è limitata alla lunghezza della corsa). `n` conta il totale di tutte le corse. Una guerra è una coppia di Stati; un conflitto riunisce le guerre iniziate insieme.', '');
const data = prefixes.map((p) => ({ p, ...load(p) }));
lines.push('## Conflitti', '', HEAD);
for (const d of data) lines.push(row(`${d.p} (${d.runs} corse)`, summary(conflicts(d.wars))));
lines.push('', '## Guerre (coppie di Stati)', '', HEAD);
for (const d of data) lines.push(row(`${d.p} (${d.runs} corse)`, summary(d.wars)));

lines.push('', '## Conflitti per tipologia', '', HEAD);
for (const kind of ['limitata (Stati minori)', 'regionale', 'grandi potenze', 'coalizione', 'dinastica'])
  for (const d of data) {
    const items = conflicts(d.wars).filter((c) => c.kind === kind);
    if (items.length) lines.push(row(`${kind}, ${d.p}`, summary(items)));
  }
lines.push('', '## Guerre per dimensione degli Stati', '', HEAD);
for (const kind of ['Stati minori', 'regionale', 'grande contro altro', 'grandi potenze'])
  for (const d of data) {
    const items = d.wars.filter((w) => pairClass(w) === kind);
    if (items.length) lines.push(row(`${kind}, ${d.p}`, summary(items)));
  }
lines.push('', '## Guerre per squilibrio di sviluppo (il più grande sul più piccolo)', '', HEAD);
for (const [label, lo, hi] of [['fino a 1,5:1', 0, 1.5], ['1,5–4:1', 1.5, 4], ['oltre 4:1', 4, Infinity]])
  for (const d of data) {
    const items = d.wars.filter((w) => { const r = Math.max(w.dev_a, w.dev_b) / Math.max(1, Math.min(w.dev_a, w.dev_b)); return r >= lo && r < hi; });
    if (items.length) lines.push(row(`${label}, ${d.p}`, summary(items)));
  }
lines.push('', '## Guerre per obiettivo', '', HEAD);
for (const d of data) {
  const goals = [...new Set(d.wars.map((w) => w.goal || 'non registrato'))].sort();
  for (const g of goals) lines.push(row(`${g}, ${d.p}`, summary(d.wars.filter((w) => (w.goal || 'non registrato') === g))));
}
lines.push('', '## Come finiscono le guerre', '', '| esito | ' + data.map((d) => d.p).join(' | ') + ' |', '|---|' + data.map(() => '---:').join('|') + '|');
const reasons = [...new Set(data.flatMap((d) => d.wars.filter((w) => w.ended).map((w) => w.reason)))].sort();
for (const r of reasons)
  lines.push(`| ${r} | ` + data.map((d) => {
    const ended = d.wars.filter((w) => w.ended);
    const these = ended.filter((w) => w.reason === r);
    return `${p0((100 * these.length) / Math.max(1, ended.length))} (${these.length}, mediana ${f1(pct(these.map((w) => w.days).sort((x, y) => x - y), 0.5) === null ? null : pct(these.map((w) => w.days).sort((x, y) => x - y), 0.5) / YEAR)} a)`;
  }).join(' | ') + ' |');
lines.push('', '## Per corsa', '', '| | conflitti | guerre | province cedute |', '|---|---:|---:|---:|');
for (const d of data) lines.push(`| ${d.p} | ${(conflicts(d.wars).length / Math.max(1, d.runs)).toFixed(1)} | ${(d.wars.length / Math.max(1, d.runs)).toFixed(1)} | ${(d.wars.reduce((x, w) => x + (w.ceded || 0), 0) / Math.max(1, d.runs)).toFixed(1)} |`);

const text = lines.join('\n') + '\n';
const md = flag('--md');
if (md) fs.writeFileSync(md, text);
else process.stdout.write(text);
