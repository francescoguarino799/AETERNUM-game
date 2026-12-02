#!/usr/bin/env node
// Decennial reports of a run of the laboratory (docs/reports/simulation_lab/PHASE_1_3_REPORT.md). It reads the files of the run
// and of the scenario, never writes into the run, and makes reports/<experiment_id>/ again from the same inputs.
//   node tools/simulation_lab/report.js run RUN_DIR [--initial RUN_DIR] [--out DIR]
//   node tools/simulation_lab/report.js compare RUN_DIR RUN_DIR ... --name NAME [--out DIR]
// Schema of what it writes: "aeternum-report/1". No data is interpolated: what a run lacks is said, not made up.
'use strict';
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');

const SCHEMA = 'aeternum-report/3';  // 2: the measures of phase 1.4 under "deep"; 3: the episodes of phase 1.5 under "diagnostics". Older readers ignore both
const R14 = require('./report14.js');
const ROOT = path.resolve(__dirname, '..', '..');
const CATEGORIES = ['political', 'military', 'economic', 'territorial', 'diplomatic'];
const CATEGORY_NAMES = { political: 'Politica', military: 'Militare', economic: 'Economia', territorial: 'Territorio', diplomatic: 'Diplomazia' };
// Relations by which the first state depends on the second (world/campaign.hpp: "for dependencies a is the subject and b the overlord").
const SUBORDINATE = ['vassal', 'tributary', 'appanage', 'imperial_estate', 'confederation_member', 'nominal_suzerainty', 'dominance'];

// --- small pieces ------------------------------------------------------------------------------------------------------
const sha = data => crypto.createHash('sha256').update(data).digest('hex');
const { lines } = require('./jsonl.js');  // phase 1.9: in pieces, for files longer than a string can be
const whole = file => (fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : null);
const sum = v => v.reduce((a, b) => a + b, 0);
const mean = v => (v.length ? sum(v) / v.length : null);
function quantile(values, q) {
  if (!values.length) return null;
  const s = [...values].sort((a, b) => a - b);
  const at = (s.length - 1) * q, lo = Math.floor(at), hi = Math.ceil(at);
  return s[lo] + (s[hi] - s[lo]) * (at - lo);
}
const median = v => quantile(v, 0.5);
function deviation(v) {
  if (v.length < 2) return null;
  const m = mean(v);
  return Math.sqrt(sum(v.map(x => (x - m) ** 2)) / (v.length - 1));
}
function describe(values) {
  const v = values.filter(x => x !== null && x !== undefined && Number.isFinite(x));
  return { n: v.length, mean: mean(v), median: median(v), sd: deviation(v), min: v.length ? Math.min(...v) : null, max: v.length ? Math.max(...v) : null, p10: quantile(v, 0.1), p90: quantile(v, 0.9) };
}
const field = (row, dotted) => { const [c, k] = dotted.split('.'); return (row && row[c] && row[c][k]) || 0; };
const dc = millis => (millis === null || millis === undefined ? null : millis / 1000);  // Money is thousandths of a ducato di conto
const fmt = (v, digits = 0) => (v === null || v === undefined || Number.isNaN(v) ? 'n.d.' : Number(v).toLocaleString('it-IT', { minimumFractionDigits: digits, maximumFractionDigits: digits }));
const signed = (v, digits = 0) => (v === null || v === undefined ? 'n.d.' : (v > 0 ? '+' : '') + fmt(v, digits));

// The calendar of the engine (src/sim/date.cpp): proleptic Gregorian, days since 1970-01-01.
function toSerial(iso) {
  const [Y, M, D] = iso.split('-').map(Number);
  const y = Y - (M <= 2 ? 1 : 0);
  const era = Math.floor((y >= 0 ? y : y - 399) / 400);
  const yoe = y - era * 400;
  const mp = (M + 9) % 12;
  const doy = Math.floor((153 * mp + 2) / 5) + D - 1;
  const doe = yoe * 365 + Math.floor(yoe / 4) - Math.floor(yoe / 100) + doy;
  return era * 146097 + doe - 719468;
}
const daysBetween = (a, b) => toSerial(b) - toSerial(a);
const yearOf = iso => Number(iso.slice(0, 4));

// The dates of the reports: the start, every ten years on the first of January of a year ending in 4, and the end.
// Only up to the last day the run reached; a date past it is not a report but a gap, and so is said.
function reportCalendar(startIso, endIso, plannedEndIso = '1821-12-31') {
  const out = [{ date: startIso, kind: 'initial' }];
  for (let y = yearOf(startIso) + 10; ; y += 10) {
    const iso = `${y}-01-01`;
    if (iso > plannedEndIso) break;
    out.push({ date: iso, kind: 'decade' });
  }
  if (out[out.length - 1].date !== plannedEndIso) out.push({ date: plannedEndIso, kind: 'final' });
  return out.map(x => ({ ...x, reached: x.date <= endIso }));
}

// --- one run ------------------------------------------------------------------------------------------------------------
function loadRun(dir, initialDir, options = {}) {
  const meta = whole(path.join(dir, 'metadata.json'));
  const result = whole(path.join(dir, 'result.json'));
  if (!meta || !result) throw new Error(`${dir}: not a run of the laboratory (metadata.json, result.json)`);
  const activity = lines(path.join(dir, 'activity.jsonl'));
  const startLine = activity.find(r => r.start);
  const years = activity.filter(r => r.year !== undefined);
  const states = lines(path.join(dir, 'states.jsonl'));
  const sources = {};
  for (const f of ['metadata.json', 'result.json', 'activity.jsonl', 'events.jsonl', 'states.jsonl', 'ai.jsonl', 'anomalies.jsonl', 'checksum.json', 'performance.json', 'markets.jsonl', 'armies.jsonl', 'wars.jsonl', 'sieges.jsonl', 'reigns.jsonl']) {
    const p = path.join(dir, f);
    if (fs.existsSync(p)) sources[f] = sha(fs.readFileSync(p));
  }
  // The states before the first day: in the run since phase 1.3; for an older run, from a zero-day run of the same seed,
  // accepted only when its first line says the same world.
  let initial = states.filter(s => s.snapshot === 'initial');
  let initialSource = initial.length ? 'run' : null;
  if (!initial.length && initialDir) {
    const other = lines(path.join(initialDir, 'activity.jsonl')).find(r => r.start);
    const otherStates = lines(path.join(initialDir, 'states.jsonl')).filter(s => s.snapshot === 'initial');
    if (other && startLine && JSON.stringify(other.start) === JSON.stringify(startLine.start) && otherStates.length) {
      initial = otherStates;
      initialSource = `ricostruito da ${path.basename(initialDir)} (corsa a zero giorni, stesso seed; prima riga identica)`;
      sources[`initial:${path.basename(initialDir)}/states.jsonl`] = sha(fs.readFileSync(path.join(initialDir, 'states.jsonl')));
    } else {
      initialSource = 'rifiutato: la corsa indicata non parte dallo stesso mondo';
    }
  }
  const byDate = new Map();
  for (const s of states.filter(x => x.snapshot !== 'initial')) {
    if (!byDate.has(s.date)) byDate.set(s.date, []);
    byDate.get(s.date).push(s);
  }
  if (initial.length) byDate.set(initial[0].date, initial);
  const scenarioFile = options.scenarioFile || path.join(ROOT, 'data/campaigns', meta.scenario, 'campaign.json');
  const scenarioBytes = fs.readFileSync(scenarioFile);
  const scenarioShaNow = sha(scenarioBytes);
  const scenarioShaRun = meta.scenario_data && meta.scenario_data.files ? (meta.scenario_data.files[0] || {}).sha256 : null;
  const scenario = JSON.parse(scenarioBytes.toString('utf8'));
  return {
    dir, meta, result, years, start: startLine ? startLine.start : null, statesByDate: byDate, initialSource,
    // Since phase 1.3 (schema aeternum-activity/2) a run records the moves of capitals; before, it did not.
    recordsCapitals: Boolean(startLine && startLine.schema === 'aeternum-activity/2'),
    events: lines(path.join(dir, 'events.jsonl')), ai: lines(path.join(dir, 'ai.jsonl')), anomalies: lines(path.join(dir, 'anomalies.jsonl')),
    scenario, scenarioMatches: scenarioShaRun ? scenarioShaRun === scenarioShaNow : null, sources,
  };
}

// Relations and owners at a date, from the scenario and the events up to that date included (the events of a first of the
// month are written before the snapshot of that day). Reconstructed, and checked against what the run counted itself.
function relationsAt(run, iso) {
  const set = new Map();
  for (const r of run.scenario.relations) set.set(`${r.type}|${r.a}|${r.b}`, { type: r.type, a: r.a, b: r.b, since: r.since || 'scenario' });
  for (const e of run.events) {
    if (e.date > iso) break;
    if (e.kind === 'bond_new') set.set(`${e.type}|${e.a}|${e.b}`, { type: e.type, a: e.a, b: e.b, since: e.date });
    if (e.kind === 'bond_ended') set.delete(`${e.type}|${e.a}|${e.b}`);
  }
  return [...set.values()];
}
function ownersAt(run, iso) {
  const owner = new Map();
  for (const [id, p] of Object.entries(run.scenario.provinces)) owner.set(id, p.owner || '');
  for (const e of run.events) {
    if (e.date > iso) break;
    if (e.kind === 'province_owner') owner.set(e.province, e.to);
  }
  return owner;
}
function capitalsAt(run, iso) {
  const capital = new Map(run.scenario.nations.map(n => [n.tag, n.capital || '']));
  for (const e of run.events) {
    if (e.date > iso) break;
    if (e.kind === 'capital_changed') capital.set(e.tag, e.to);
  }
  return capital;
}
// Each war as an interval: between two states, from the bond that opened it to the one that closed it.
function warsOf(run) {
  const open = new Map(), out = [];
  for (const r of run.scenario.relations.filter(x => x.type === 'war')) open.set(`${r.a}|${r.b}`, { a: r.a, b: r.b, start: run.meta.start_date, from_scenario: true });
  for (const e of run.events) {
    if (e.type !== 'war') continue;
    const key = `${e.a}|${e.b}`;
    if (e.kind === 'bond_new') open.set(key, { a: e.a, b: e.b, start: e.date, from_scenario: false });
    if (e.kind === 'bond_ended' && open.has(key)) {
      const w = open.get(key);
      out.push({ ...w, end: e.date, ended: true, duration_days: daysBetween(w.start, e.date) });
      open.delete(key);
    }
  }
  const last = run.result.game_date;
  for (const w of open.values()) out.push({ ...w, end: null, ended: false, accrued_days: daysBetween(w.start, last) });
  out.forEach(w => { w.id = `${w.a}|${w.b}|${w.start}`; });
  return out;
}

// The rows of the activity that make up the period ending at a snapshot: the years before its date (a decade: ten).
const periodRows = (run, fromIso, toIso) => run.years.filter(y => y.year >= yearOf(fromIso) && (toIso.endsWith('-01-01') ? y.year < yearOf(toIso) : y.year <= yearOf(toIso)));
const sumOf = (rows, key) => sum(rows.map(r => field(r, key)));
// The five measures of the World Activity: the same fields as configs/stasis.json, never added up into one number.
function activityMeasures(rows, stasis) {
  const out = {};
  for (const c of CATEGORIES) out[c] = sum(rows.map(r => sum(stasis.measures[c].fields.map(f => field(r, f)))));
  return out;
}

function snapshotOf(run, cal, previous, stasis) {
  const rows = periodRows(run, previous ? previous.date : run.meta.start_date, cal.date);
  const states = run.statesByDate.get(cal.date) || null;
  const relations = relationsAt(run, cal.date);
  const owners = ownersAt(run, cal.date);
  const capitals = capitalsAt(run, cal.date);
  const world = cal.kind === 'initial' ? run.start : (rows.length ? rows[rows.length - 1].world : null);
  const names = new Map(run.scenario.nations.map(n => [n.tag, n.name]));
  const landed = states ? states.filter(s => s.provinces > 0) : [];
  const subordinateOf = new Map();
  for (const r of relations) if (SUBORDINATE.includes(r.type)) { if (!subordinateOf.has(r.a)) subordinateOf.set(r.a, []); subordinateOf.get(r.a).push(`${r.type}:${r.b}`); }
  const juniorUnion = new Set(relations.filter(r => r.type === 'personal_union').map(r => r.a));
  const relationCounts = {};
  for (const r of relations) relationCounts[r.type] = (relationCounts[r.type] || 0) + 1;
  // Checks of the reconstruction against what the run counted on that day.
  const checks = [];
  if (world && world.relations) for (const t of new Set([...Object.keys(world.relations), ...Object.keys(relationCounts)])) if ((world.relations[t] || 0) !== (relationCounts[t] || 0)) checks.push(`relazioni ${t}: ricostruite ${relationCounts[t] || 0}, contate dalla corsa ${world.relations[t] || 0}`);
  if (states) {
    const byTag = {};
    for (const [, o] of owners) if (o) byTag[o] = (byTag[o] || 0) + 1;
    for (const s of states) if ((byTag[s.tag] || 0) !== s.provinces) checks.push(`province di ${s.tag}: ricostruite ${byTag[s.tag] || 0}, nella corsa ${s.provinces}`);
  }
  const wars = warsOf(run);
  const startedHere = wars.filter(w => !w.from_scenario && w.start > (previous ? previous.date : '0') && w.start <= cal.date);
  const endedHere = wars.filter(w => w.ended && w.end > (previous ? previous.date : '0') && w.end <= cal.date);
  const ongoing = wars.filter(w => w.start <= cal.date && (!w.ended || w.end > cal.date)).map(w => ({ ...w, accrued_days: daysBetween(w.start, cal.date) }));
  const ev = run.events.filter(e => e.date > (previous ? previous.date : '0') && e.date <= cal.date);
  const s = {
    date: cal.date, kind: cal.kind, reached: cal.reached, available: { states: Boolean(states), period_rows: rows.length, world: Boolean(world) },
    period: previous ? { from: previous.date, to: cal.date, years: rows.map(r => r.year), partial_last_year: rows.some(r => r.partial) } : null,
    world: world ? {
      states_with_land: world.states_with_land, provinces_total: owners.size, provinces_owned: [...owners.values()].filter(Boolean).length, provinces_unowned: [...owners.values()].filter(o => !o).length,
      independent: landed.filter(x => !subordinateOf.has(x.tag) && !juniorUnion.has(x.tag)).length, subordinate: landed.filter(x => subordinateOf.has(x.tag)).length, junior_in_personal_union: landed.filter(x => juniorUnion.has(x.tag)).length,
      relations: relationCounts, wars_active: world.wars, alliances: world.alliances, men: world.men, armies: world.armies, development: world.development, treasuries_dc: dc(world.treasuries_dc), occupied: world.occupied,
    } : null,
    checks,
  };
  if (states) {
    const treasury = landed.map(x => dc(x.treasury_dc)).filter(v => v !== null);
    const months = landed.filter(x => x.income_dc > 0).map(x => x.treasury_dc / x.income_dc);
    const rank = (key, n = 10, value = x => x[key]) => [...landed].sort((p, q) => value(q) - value(p) || (p.tag < q.tag ? -1 : 1)).slice(0, n).map(x => ({ tag: x.tag, name: names.get(x.tag) || x.tag, value: value(x) }));
    s.rankings = {
      provinces: rank('provinces'), development: rank('development'), men: rank('men'),
      treasury_dc: rank('treasury_dc', 10, x => dc(x.treasury_dc)), income_dc_month: rank('income_dc', 10, x => dc(x.income_dc)),
    };
    s.economy_stock = {
      treasury_total_dc: sum(treasury), treasury_mean_dc: mean(treasury), treasury_median_dc: median(treasury), treasury_p10_dc: quantile(treasury, 0.1), treasury_p90_dc: quantile(treasury, 0.9),
      treasury_in_months_of_income_median: median(months), treasury_in_months_of_income_p90: quantile(months, 0.9),
      states_with_loans: landed.filter(x => x.loans > 0).length, states_ever_bankrupt: landed.filter(x => x.bankruptcies > 0).length,
      income_month_total_dc: dc(sum(landed.map(x => x.income_dc || 0))), expenses_month_total_dc: dc(sum(landed.map(x => x.expenses_dc || 0))),
    };
    s.military_stock = { men_by_states: sum(landed.map(x => x.men)), states_with_men: landed.filter(x => x.men > 0).length, armies_by_states: landed.some(x => x.armies !== undefined) ? sum(landed.map(x => x.armies || 0)) : null };
    s.states = states.map(x => ({ ...x, name: names.get(x.tag) || x.tag, subordinate_to: subordinateOf.get(x.tag) || [], capital: x.capital !== undefined ? x.capital : capitals.get(x.tag) || '', capital_source: x.capital !== undefined ? 'corsa' : run.recordsCapitals ? 'scenario ed eventi' : 'scenario: la corsa non registra i cambi di capitale' }));
    if (previous && previous.states) {
      const before = new Map(previous.states.map(x => [x.tag, x]));
      const delta = landed.map(x => ({ tag: x.tag, name: names.get(x.tag) || x.tag, development: x.development - ((before.get(x.tag) || {}).development || 0), provinces: x.provinces - ((before.get(x.tag) || {}).provinces || 0) }));
      s.rising = [...delta].sort((p, q) => q.provinces - p.provinces || q.development - p.development || (p.tag < q.tag ? -1 : 1)).filter(d => d.provinces > 0 || d.development > 0).slice(0, 5);
      s.declining = [...delta].sort((p, q) => p.provinces - q.provinces || p.development - q.development || (p.tag < q.tag ? -1 : 1)).filter(d => d.provinces < 0 || d.development < 0).slice(0, 5);
    }
  }
  if (previous) {
    s.flows = {
      income_dc: dc(sum(rows.map(r => r.income_dc || 0))), expenses_dc: dc(sum(rows.map(r => r.expenses_dc || 0))), military_spending_dc: dc(sum(rows.map(r => r.military_spending_dc || 0))),
      months_closed: rows.length * 12 - (rows.some(r => r.partial) ? 1 : 0),
      development_gained: sumOf(rows, 'economic.development_gained'), development_lost: sumOf(rows, 'economic.development_lost'), bankruptcies: sumOf(rows, 'economic.bankruptcies'), crises_opened: sumOf(rows, 'economic.crises_opened'), contracts_signed: sumOf(rows, 'economic.contracts_signed'),
      goods: (() => { const g = {}; for (const r of rows) for (const [good, v] of Object.entries(r.goods || {})) { g[good] = g[good] || { produced: 0, consumed: 0, unmet: 0 }; for (const k of ['produced', 'consumed', 'unmet']) g[good][k] += v[k] || 0; } return g; })(),
      wars_started: sumOf(rows, 'military.wars_started'), wars_ended: sumOf(rows, 'military.wars_ended'), battles: sumOf(rows, 'military.battles_begun'), sieges_started: sumOf(rows, 'military.siege_started'), sieges_won: sumOf(rows, 'military.siege_won'), sieges_lifted: sumOf(rows, 'military.siege_lifted'),
      regiments_raised: sumOf(rows, 'military.regiments_raised'), lost_battle: sumOf(rows, 'military.lost_battle'), lost_hunger: sumOf(rows, 'military.lost_hunger'), lost_climate: sumOf(rows, 'military.lost_climate'), peak_men: Math.max(0, ...rows.map(r => r.peak_men || 0)),
      political: (() => { const p = {}; for (const r of rows) for (const [k, v] of Object.entries(r.political || {})) p[k] = (p[k] || 0) + v; return p; })(),
      diplomatic: (() => { const p = {}; for (const r of rows) for (const [k, v] of Object.entries(r.diplomatic || {})) p[k] = (p[k] || 0) + v; return p; })(),
      territorial: (() => { const p = {}; for (const r of rows) for (const [k, v] of Object.entries(r.territorial || {})) p[k] = (p[k] || 0) + v; return p; })(),
      other_log_kinds: (() => { const p = {}; for (const r of rows) for (const [k, v] of Object.entries(r.other_log_kinds || {})) p[k] = (p[k] || 0) + v; return p; })(),
      activity: activityMeasures(rows, stasis),
    };
    const cumulative = periodRows(run, run.meta.start_date, cal.date);
    s.cumulative = { lost_battle: sumOf(cumulative, 'military.lost_battle'), lost_hunger: sumOf(cumulative, 'military.lost_hunger'), lost_climate: sumOf(cumulative, 'military.lost_climate'), owner_changes: sumOf(cumulative, 'territorial.owner_changes'), alliances_ended: sumOf(cumulative, 'diplomatic.alliance_ended'), states_gone: sumOf(cumulative, 'territorial.states_gone') };
    s.wars = {
      started: startedHere.length, ended: endedHere.length,
      ended_duration_days: describe(endedHere.map(w => w.duration_days)),
      ongoing: ongoing.map(w => ({ id: w.id, a: w.a, b: w.b, start: w.start, accrued_days: w.accrued_days, from_scenario: w.from_scenario })),
    };
    s.territorial_events = ev.filter(e => ['province_owner', 'state_gone', 'state_new', 'capital_changed'].includes(e.kind));
    s.diplomatic_events = ev.filter(e => e.kind === 'bond_new' || e.kind === 'bond_ended');
    const ai = run.ai.find(a => a.date === cal.date);
    s.ai = ai ? ai.added : null;
    s.invariant_violations = run.anomalies.filter(a => a.date > previous.date && a.date <= cal.date).length;
  }
  if (run.extra) s.deep = R14.deepOf(run, run.extra, s, previous, rows, toSerial, owners);
  return s;
}

// What the report says each time about the problems found in phase 1.2, with this run's numbers: never a correction, only a measure.
function watchlist(snap, previous) {
  const out = [];
  if (snap.flows) {
    out.push({ id: 'development', label: 'Sviluppo guadagnato nel periodo (si ferma tra il 1475 e il 1515 nei 10 seed della 1.2; tetto di 240 mesi dell\'IA)', value: snap.flows.development_gained });
    out.push({ id: 'owner_changes', label: 'Cambi di proprietario nel periodo (5 tra il 1544 e il 1821 nella campagna completa della 1.2)', value: (snap.flows.territorial || {}).owner_changes || 0 });
    out.push({ id: 'alliances_ended', label: 'Alleanze finite dall\'inizio (0 nei 10 seed della 1.2)', value: snap.cumulative.alliances_ended });
    if (snap.ai) out.push({ id: 'war_refused_bond', label: 'Guerre non dichiarate per un legame, nel decennio (×3,7 in un secolo nella 1.2)', value: snap.ai["war_gate:refused:c'è"] || 0 });
  }
  if (snap.economy_stock) out.push({ id: 'treasury_months', label: 'Tesoro mediano in mesi di entrate (470 nel seed 1444 al 1544 nella 1.2)', value: snap.economy_stock.treasury_in_months_of_income_median });
  if (snap.world) out.push({ id: 'states_with_land', label: 'Stati con terre (259 per 377 anni nella 1.2)', value: snap.world.states_with_land });
  return out;
}

// --- writing -----------------------------------------------------------------------------------------------------------
function identityLines(run) {
  const m = run.meta;
  return [
    `| Esperimento | \`${m.experiment_id}\` |`, `| Seed | ${m.seed} |`, `| Scenario | ${m.scenario} |`,
    `| Binario | \`${(m.binary.sha256 || '').slice(0, 16)}\` |`, `| Sorgenti | \`${(m.sources.sha256 || '').slice(0, 16)}\` |`, `| Regole | \`${(m.rules.sha256 || '').slice(0, 16)}\` |`,
    `| Geografia | \`${(m.geography.sha256 || '').slice(0, 16)}\` |`, `| IA | \`${(m.ai.sha256 || '').slice(0, 16)}\`, nessun numero di versione |`, `| Chiave di configurazione | \`${(m.config_key || '').slice(0, 16)}\` |`,
  ];
}
// Numbers to the right, words to the left: a column is numeric when every cell of it is a number, a range or n.d.
const numeric = cell => /^[+\-]?[\d.,]+( – [+\-]?[\d.,]+)?$|^n\.d\.$|^$/.test(String(cell).trim());
const table = (head, rows) => [`| ${head.join(' | ')} |`, `|${head.map((_, i) => (i > 0 && rows.length && rows.every(r => numeric(r[i])) ? '---:' : '---')).join('|')}|`, ...rows.map(r => `| ${r.join(' | ')} |`)].join('\n');

function markdownOf(run, snap, previous, all, final) {
  const title = snap.kind === 'initial' ? `Situazione iniziale, ${snap.date}` : final ? (run.result.reached_until && run.result.game_date === '1821-12-31' ? `Report conclusivo, ${run.result.game_date}` : `Ultimo stato disponibile, ${snap.date} (la partita non arriva al 1821)`) : `Report decennale, ${snap.date}`;
  const out = [`# ${title}`, '', 'Generato da `tools/simulation_lab/report.js` dai file della corsa; nessun valore è interpolato.', '', '| Provenienza | |', '|---|---|', ...identityLines(run), `| Stato della corsa | ${run.result.status}, fino al ${run.result.game_date} |`, ''];
  if (snap.period) out.push(`Periodo: dal ${snap.period.from} al ${snap.date} (anni ${snap.period.years[0]}–${snap.period.years[snap.period.years.length - 1]}${snap.period.partial_last_year ? ', l\'ultimo senza i conti di dicembre' : ''}).`, '');
  // 1. General.
  out.push('## 1. Sintesi generale', '');
  if (snap.world) {
    const w = snap.world;
    out.push(table(['Misura', 'Valore', 'Tipo'], [
      ['Stati con terre', fmt(w.states_with_land), 'stato alla data'], ['Province', fmt(w.provinces_total), 'stato alla data'], ['Con proprietario', fmt(w.provinces_owned), 'ricostruito dagli eventi'], ['Senza proprietario', fmt(w.provinces_unowned), 'ricostruito dagli eventi'],
      ['Stati indipendenti', snap.states ? fmt(w.independent) : 'n.d.', 'derivato: con terre, non soggetti ad alcun legame di dipendenza'], ['Stati subordinati', snap.states ? fmt(w.subordinate) : 'n.d.', 'derivato: soggetti di vassallaggio, tributo, appannaggio, Impero, confederazione, sovranità nominale, dominio'],
      ['Stati minori in unione personale', snap.states ? fmt(w.junior_in_personal_union) : 'n.d.', 'derivato: restano Stati separati'], ['Guerre in corso', fmt(w.wars_active), 'stato alla data'], ['Alleanze', fmt(w.alliances), 'stato alla data'],
      ['Uomini in armi', fmt(w.men), 'stato alla data'], ['Sviluppo totale', fmt(w.development), 'stato alla data'], ['Province occupate', fmt(w.occupied), 'stato alla data'],
    ]), '');
  } else out.push('Dati del mondo non disponibili per questa data.', '');
  if (snap.checks.length) out.push(`**Ricostruzione non coerente con la corsa in ${snap.checks.length} punti:** ${snap.checks.slice(0, 5).join('; ')}.`, '');
  else if (snap.world) out.push('Relazioni e proprietari ricostruiti coincidono con i conteggi della corsa.', '');
  // 2. Geopolitics.
  out.push('## 2. Situazione geopolitica', '');
  if (snap.rankings) {
    out.push('Classifiche separate; nessun indice di potenza composito.', '');
    const rk = (title2, list, digits = 0) => out.push(`**${title2}**`, '', table(['#', 'Stato', 'Valore'], list.map((x, i) => [String(i + 1), `${x.name} (${x.tag})`, fmt(x.value, digits)])), '');
    rk('Province possedute', snap.rankings.provinces); rk('Sviluppo', snap.rankings.development); rk('Uomini in armi', snap.rankings.men); rk('Tesoro, d.c.', snap.rankings.treasury_dc); rk('Entrate dell\'ultimo mese, d.c.', snap.rankings.income_dc_month, 1);
    if (snap.rising) out.push('**In crescita rispetto alla rilevazione precedente** (province, poi sviluppo): ' + (snap.rising.length ? snap.rising.map(d => `${d.name} (${signed(d.provinces)} province, ${signed(d.development)} sviluppo)`).join('; ') : 'nessuno') + '.', '');
    if (snap.declining) out.push('**In calo:** ' + (snap.declining.length ? snap.declining.map(d => `${d.name} (${signed(d.provinces)} province, ${signed(d.development)} sviluppo)`).join('; ') : 'nessuno') + '.', '');
  } else out.push('Dati per Stato non disponibili per questa data: nessuna classifica.', '');
  // 3. Economy.
  out.push('## 3. Economia', '');
  if (snap.economy_stock) {
    const e = snap.economy_stock;
    out.push(table(['Misura', 'Valore', 'Unità', 'Tipo'], [
      ['Tesori sommati', fmt(e.treasury_total_dc), 'd.c.', 'stock alla data; somma di conti nazionali, non ricchezza del mondo'], ['Tesoro medio', fmt(e.treasury_mean_dc), 'd.c.', 'stock'], ['Tesoro mediano', fmt(e.treasury_median_dc), 'd.c.', 'stock'], ['Tesoro, 10° e 90° percentile', `${fmt(e.treasury_p10_dc)} – ${fmt(e.treasury_p90_dc)}`, 'd.c.', 'stock'],
      ['Tesoro mediano in mesi di entrate', fmt(e.treasury_in_months_of_income_median, 1), 'mesi', 'derivato: tesoro / entrate dell\'ultimo mese'], ['Entrate dell\'ultimo mese', fmt(e.income_month_total_dc), 'd.c./mese', 'flusso di un mese'], ['Uscite dell\'ultimo mese', fmt(e.expenses_month_total_dc), 'd.c./mese', 'flusso di un mese'],
      ['Stati con prestiti', fmt(e.states_with_loans), 'Stati', 'stato alla data'], ['Stati falliti almeno una volta', fmt(e.states_ever_bankrupt), 'Stati', 'cumulato dall\'inizio'],
    ]), '');
  }
  if (snap.flows) {
    const f = snap.flows;
    out.push(table(['Flusso del periodo', 'Totale', 'Media mensile', 'Unità'], [
      ['Entrate', fmt(f.income_dc), fmt(f.income_dc / f.months_closed), 'd.c.'], ['Uscite', fmt(f.expenses_dc), fmt(f.expenses_dc / f.months_closed), 'd.c.'], ['Reddito netto', fmt(f.income_dc - f.expenses_dc), fmt((f.income_dc - f.expenses_dc) / f.months_closed), 'd.c.'], ['Spese militari', fmt(f.military_spending_dc), fmt(f.military_spending_dc / f.months_closed), 'd.c.'],
      ['Sviluppo guadagnato', fmt(f.development_gained), '', 'punti'], ['Sviluppo perso', fmt(f.development_lost), '', 'punti'], ['Bancarotte', fmt(f.bankruptcies), '', 'eventi'], ['Crisi economiche aperte', fmt(f.crises_opened), '', 'eventi'], ['Contratti di fornitura firmati', fmt(f.contracts_signed), '', 'eventi'],
    ]), '', `Mesi chiusi nel periodo: ${f.months_closed}.`, '');
    const goods = Object.entries(f.goods).sort();
    if (goods.length) out.push('**Merci nel periodo**, in unità del motore (millesimi divisi per mille). Le tonnellate di cereali non sono tonnellate reali: vedi E4.5.2.', '', table(['Merce', 'Prodotto', 'Consumato', 'Mancato'], goods.map(([g, v]) => [g, fmt(v.produced / 1000), fmt(v.consumed / 1000), fmt(v.unmet / 1000)])), '');
  }
  // 4. Military.
  out.push('## 4. Militare', '');
  if (snap.world) out.push(table(['Alla data', 'Valore'], [['Uomini in armi', fmt(snap.world.men)], ['Eserciti', fmt(snap.world.armies)], ['Dimensione media di un esercito', snap.world.armies ? fmt(snap.world.men / snap.world.armies) : 'n.d.'], ['Guerre in corso', fmt(snap.world.wars_active)], ['Province occupate', fmt(snap.world.occupied)]]), '');
  if (snap.flows) {
    const f = snap.flows;
    out.push(table(['Nel periodo', 'Valore', 'Dall\'inizio'], [
      ['Guerre iniziate', fmt(f.wars_started), ''], ['Guerre concluse', fmt(f.wars_ended), ''], ['Battaglie', fmt(f.battles), ''], ['Assedi iniziati', fmt(f.sieges_started), ''], ['Assedi vinti', fmt(f.sieges_won), ''], ['Assedi tolti', fmt(f.sieges_lifted), ''], ['Reggimenti reclutati', fmt(f.regiments_raised), ''],
      ['Perdite in battaglia', fmt(f.lost_battle), fmt(snap.cumulative.lost_battle)], ['Perdite per fame', fmt(f.lost_hunger), fmt(snap.cumulative.lost_hunger)], ['Perdite per freddo e caldo', fmt(f.lost_climate), fmt(snap.cumulative.lost_climate)], ['Massimo di uomini in un mese', fmt(f.peak_men), ''],
    ]), '');
    const d = snap.wars.ended_duration_days;
    out.push(`**Guerre concluse nel periodo:** ${snap.wars.ended}; durata media ${fmt(d.mean !== null ? d.mean / 365.2425 : null, 2)} anni, mediana ${fmt(d.median !== null ? d.median / 365.2425 : null, 2)} anni, dalla data dell'evento mensile che le apre a quella che le chiude.`, '');
    if (snap.wars.ongoing.length) out.push(`**Guerre in corso alla data** (durata maturata, non finale): ` + snap.wars.ongoing.slice(0, 12).map(w => `${w.a}–${w.b} da ${w.start}${w.from_scenario ? ' (dallo scenario: iniziata prima del 1444)' : ''}, ${fmt(w.accrued_days / 365.2425, 1)} anni`).join('; ') + (snap.wars.ongoing.length > 12 ? `; e altre ${snap.wars.ongoing.length - 12}` : '') + '.', '');
  }
  // 5. Politics and diplomacy.
  out.push('## 5. Politica e diplomazia', '');
  if (snap.world) out.push('**Relazioni alla data**, ricostruite dallo scenario e dagli eventi: ' + Object.entries(snap.world.relations).sort().map(([k, v]) => `${k} ${v}`).join(', ') + '.', '');
  if (snap.flows) {
    const p = snap.flows.political, dd = snap.flows.diplomatic, o = snap.flows.other_log_kinds;
    out.push(table(['Nel periodo', 'Valore', 'Fonte'], [
      ['Cambi di sovrano', fmt(p.ruler_changes || 0), 'stato'], ['Successioni', fmt(p.succession || 0), 'registro'], ['Crisi di successione', fmt(p.succession_crisis || 0), 'registro'], ['Reggenze', fmt(p.regency || 0), 'registro'], ['Abdicazioni', fmt(p.abdication || 0), 'registro'], ['Troni contesi', fmt(p.throne_contested || 0), 'registro'],
      ['Guerre civili per un trono', fmt(o.contest_civil_war || 0), 'registro'], ['Unioni di corona nuove', fmt(dd.crown_unions_new || 0), 'stato'], ['Unioni personali finite', fmt(o.union_ended || 0), 'registro'], ['Incorporazioni', fmt(o.incorporation || 0), 'registro'],
      ['Sudditi che si separano', fmt(p.subordinates_separated || 0), 'stato'], ['Cambi di regime', fmt(p.regime_changes || 0), 'stato'], ['Rivoluzioni', fmt(p.revolution || 0), 'registro'], ['Colpi di Stato', fmt(p.coup || 0), 'registro'],
      ['Dichiarazioni di guerra', fmt(dd.war_declared || 0), 'registro'], ['Alleanze nuove', fmt(dd.alliance_new || 0), 'stato'], ['Alleanze finite', fmt(dd.alliance_ended || 0), 'stato'], ['Vassallaggi nuovi', fmt(dd.vassal_new || 0), 'stato'], ['Vassallaggi finiti', fmt(dd.vassal_ended || 0), 'stato'],
      ['Patti di non aggressione', fmt(dd.treaty_non_aggression || 0), 'stato'], ['Matrimoni reali', fmt(dd.treaty_royal_marriage || 0), 'stato'], ['Trattati di pace', fmt(dd.treaty || 0), 'registro'],
    ]), '');
    if (snap.ai) {
      const a = snap.ai;
      out.push('**Perché non nasce una guerra**, contatori dell\'IA del decennio:', '', table(['Passo', 'Volte'], [['Stati che valutano', a['war_gate:states_looking'] || 0], ['Vicini esaminati', a['war_gate:neighbours_seen'] || 0], ['Esclusi per opinione troppo alta', a['war_gate:opinion_too_high'] || 0], ['Esclusi per un legame', a["war_gate:refused:c'è"] || 0], ['Esclusi per un patto', a['war_gate:refused:patto'] || 0], ['Esclusi per una tregua', a['war_gate:refused:tregua'] || 0], ['Esclusi perché più forti', a['war_gate:too_strong'] || 0], ['Bersagli trovati', a['war_gate:had_a_target'] || 0], ['Guerre dichiarate', a['war_gate:declared'] || 0], ['Indipendenza valutata', a['independence:looked'] || 0], ['Troppo deboli per l\'indipendenza', a['independence:too_weak'] || 0], ['Guerre dinastiche dichiarate', a['dynastic:war_declared'] || 0]].map(r => [r[0], fmt(r[1])])), '');
    } else out.push('Contatori dell\'IA non disponibili per questo periodo.', '');
  }
  // 6. Territory.
  out.push('## 6. Cambiamenti territoriali', '');
  if (snap.flows) {
    const t = snap.flows.territorial;
    out.push(table(['Nel periodo', 'Valore'], [['Cambi di proprietario', fmt(t.owner_changes || 0)], ['Cambi di controllore', fmt(t.controller_changes || 0)], ['Cessioni registrate', fmt(t.cessions_recorded || 0)], ['Liberazioni di province occupate', fmt(t.liberated || 0)], ['Stati scomparsi', fmt(t.states_gone || 0)], ['Stati nuovi', fmt(t.states_new || 0)], ['Cambi di capitale', run.recordsCapitals ? fmt(t.capital_changes || 0) : 'non registrati in questa corsa (prima della fase 1.3)']]), '');
    const moves = snap.territorial_events.filter(e => e.kind === 'province_owner');
    if (moves.length) out.push('**Province passate di mano:** ' + moves.slice(0, 40).map(e => `${e.date} ${e.province}: ${e.from || 'nessuno'} → ${e.to || 'nessuno'}`).join('; ') + (moves.length > 40 ? `; e altre ${moves.length - 40}` : '') + '.', '');
    const gone = snap.territorial_events.filter(e => e.kind !== 'province_owner');
    if (gone.length) out.push('**Altri fatti:** ' + gone.map(e => `${e.date} ${e.kind} ${e.tag}${e.to ? ' → ' + e.to : ''}`).join('; ') + '.', '');
  } else out.push('Situazione iniziale: nessun cambiamento ancora.', '');
  // 7. World Activity.
  out.push('## 7. World Activity', '');
  if (snap.flows) {
    const prevAct = previous && previous.flows ? previous.flows.activity : null;
    const years = snap.period.years.length, before = previous && previous.period ? previous.period.years.length : null;
    out.push('Cinque conteggi grezzi, senza pesi né somma (campi in `configs/stasis.json`).' + (before !== null && years !== before ? ` **Questo periodo dura ${years} anni, il precedente ${before}:** la differenza non è tutta attività.` : ''), '', table(['Categoria', 'Nel periodo', 'Rispetto al precedente'], CATEGORIES.map(c => [CATEGORY_NAMES[c], fmt(snap.flows.activity[c]), prevAct ? signed(snap.flows.activity[c] - prevAct[c]) : 'n.d.'])), '');
  } else out.push('Situazione iniziale: nessuna attività ancora.', '');
  // 8. Anomalies.
  out.push('## 8. Anomalie e criticità', '');
  const anomalies = [];
  if (snap.invariant_violations) anomalies.push(`${snap.invariant_violations} violazioni degli invarianti nel periodo`);
  if (snap.checks.length) anomalies.push(`${snap.checks.length} incoerenze tra ricostruzione e corsa`);
  if (snap.flows && Object.keys(snap.flows.other_log_kinds).length) anomalies.push('voci del registro non classificate: ' + Object.entries(snap.flows.other_log_kinds).map(([k, v]) => `${k} ${v}`).join(', '));
  out.push(anomalies.length ? anomalies.map(a => '- ' + a).join('\n') : '- Nessun errore tecnico, nessuna violazione degli invarianti.', '');
  out.push('', '**Criticità strutturali note dalla fase 1.2**, misurate qui senza correggerle:', '', table(['Criticità', 'Valore'], watchlist(snap, previous).map(w => [w.label, fmt(w.value, w.id === 'treasury_months' ? 1 : 0)])), '');
  out.push('Una categoria quieta non è un errore; la sola assenza di guerre non è stasi. La stasi della corsa intera è nell\'ultimo report.', '');
  // 9. Against the previous one.
  out.push('## 9. Confronto con la rilevazione precedente', '');
  if (previous && previous.world && snap.world) {
    const keys = [['Stati con terre', 'states_with_land'], ['Guerre in corso', 'wars_active'], ['Alleanze', 'alliances'], ['Uomini in armi', 'men'], ['Sviluppo totale', 'development'], ['Tesori sommati, d.c.', 'treasuries_dc'], ['Province occupate', 'occupied'], ['Stati subordinati', 'subordinate']];
    out.push(table(['Misura', previous.date, snap.date, 'Differenza'], keys.map(([label, k]) => [label, fmt(previous.world[k]), fmt(snap.world[k]), signed(snap.world[k] - previous.world[k])])), '');
  } else out.push('Nessuna rilevazione precedente.', '');
  // 10. Limits.
  out.push('## 10. Limiti dei dati', '', ...dataLimits(run, snap).map(l => '- ' + l), '');
  out.push(...R14.sectionsOf(snap, fmt, table, new Map(run.scenario.nations.map(n => [n.tag, n.name]))));
  if (run.diagnostics) out.push(...require('./anomaly.js').sectionOf(run.diagnostics, snap, previous, final));
  if (run.decisions) out.push(...require('./telemetry.js').sectionOf(run.decisions, snap, previous, final));
  if (final) out.push(...trajectory(run, all), ...stasisSection(run));
  return out.join('\n') + '\n';
}

function dataLimits(run, snap) {
  const out = [
    '**Demografia: non simulata.** Popolazione, natalità, mortalità, urbanizzazione e migrazioni non esistono nel motore; lo sviluppo non è una popolazione.',
    run.extra && run.extra.has.logistics ? 'Fatica e approvvigionamento: registrati alla chiusura di ogni mese (sezione 11).' : 'Fatica e approvvigionamento: non registrati in questa corsa (il laboratorio li registra dalla fase 1.4).',
    run.extra && run.extra.has.wars ? 'Esito e obiettivo delle guerre: dal registro delle guerre (sezione 11); le durate della sezione 4 vengono dagli eventi mensili.' : 'Esito e obiettivo di ogni guerra: non registrati in questa corsa; le durate vengono dagli eventi mensili di inizio e fine.',
    'Le relazioni alla data e i proprietari sono ricostruiti dallo scenario e dagli eventi; il report dice quando non coincidono con i conteggi della corsa.',
  ];
  if (run.scenarioMatches === false) out.push('**Lo scenario sul disco non è quello della corsa**: le ricostruzioni da scenario non sono affidabili.');
  if (snap.kind === 'initial') out.push(`Stati alla data: ${run.initialSource || 'non disponibili'}.`);
  if (snap.period && snap.period.partial_last_year) out.push('L\'ultimo anno non contiene i conti di dicembre: si chiudono il primo gennaio successivo, fuori dalla partita.');
  return out;
}

// Stasis over the whole run, by the definition of configs/stasis.json, and the longest silence of each category: for the last report.
function stasisOver(run, stasis) {
  const usable = run.years.filter(y => !y.partial).slice(stasis.skip_first_years);
  const measure = (y, c) => sum(stasis.measures[c].fields.map(f => field(y, f)));
  const limit = {};
  for (const c of CATEGORIES) limit[c] = Math.max(stasis.quiet_floor, median(usable.slice(0, stasis.baseline_years).map(y => measure(y, c))) * stasis.quiet_share);
  const stretches = [], flagged = [];
  let open = null;
  for (const y of usable) {
    const quiet = CATEGORIES.filter(c => measure(y, c) <= limit[c]);
    flagged.push({ year: y.year, quiet });
    if (quiet.length >= stasis.min_quiet_categories) { open = open || { from: y.year, to: y.year }; open.to = y.year; }
    else { if (open) stretches.push(open); open = null; }
  }
  if (open) stretches.push(open);
  const silent = {};
  for (const c of CATEGORIES) {
    let best = null, cur = null;
    for (const y of usable) {
      if (measure(y, c) === 0) { cur = cur ? { from: cur.from, to: y.year } : { from: y.year, to: y.year }; if (!best || cur.to - cur.from > best.to - best.from) best = { ...cur }; } else cur = null;
    }
    silent[c] = best;
  }
  return { limit, stretches: stretches.filter(s => s.to - s.from + 1 >= stasis.window_years), silent, flagged };
}

function stasisSection(run) {
  const s = stasisOver(run, STASIS);
  const out = ['## Stasi nell\'intera partita', '', `Definizione di \`configs/stasis.json\`: almeno ${STASIS.min_quiet_categories} categorie su 5 sotto il ${STASIS.quiet_share * 100}% della propria mediana dei primi ${STASIS.baseline_years} anni, per almeno ${STASIS.window_years} anni di fila. È una scelta configurabile, non una soglia storica.`, ''];
  out.push(s.stretches.length ? '**Periodi di stasi:** ' + s.stretches.map(x => `${x.from}–${x.to}`).join(', ') + '.' : '**Nessun periodo di stasi** secondo questa definizione.', '');
  out.push(table(['Categoria', 'Soglia annua di quiete', 'Silenzio più lungo (anni a zero)'], CATEGORIES.map(c => [CATEGORY_NAMES[c], fmt(s.limit[c], 1), s.silent[c] ? `${s.silent[c].from}–${s.silent[c].to}, ${s.silent[c].to - s.silent[c].from + 1} anni` : 'nessun anno a zero'])), '');
  out.push('Una categoria può fermarsi mentre le altre continuano: il verdetto per settore è nella fase 1.2 (§13) e qui nella traiettoria.', '');
  return out;
}

// The whole run, every report date: for the last report.
function trajectory(run, all) {
  const out = ['## Traiettoria della partita', '', table(['Data', 'Stati con terre', 'Guerre in corso', 'Alleanze', 'Subordinati', 'Uomini', 'Sviluppo', 'Tesori, migliaia di d.c.', 'Politica', 'Militare', 'Economia', 'Territorio', 'Diplomazia'], all.map(s => [
    s.date + (s.reached ? '' : ' (non raggiunta)'), s.world ? fmt(s.world.states_with_land) : 'n.d.', s.world ? fmt(s.world.wars_active) : 'n.d.', s.world ? fmt(s.world.alliances) : 'n.d.', s.world && s.states ? fmt(s.world.subordinate) : 'n.d.', s.world ? fmt(s.world.men) : 'n.d.', s.world ? fmt(s.world.development) : 'n.d.', s.world ? fmt(s.world.treasuries_dc / 1000) : 'n.d.',
    ...CATEGORIES.map(c => (s.flows ? fmt(s.flows.activity[c]) : '')),
  ])), ''];
  return out;
}

// --- tables ---------------------------------------------------------------------------------------------------------------
const csvCell = v => { if (v === null || v === undefined) return ''; const t = String(v); return /[",\n;]/.test(t) ? `"${t.replace(/"/g, '""')}"` : t; };
const csv = (head, rows) => [head.join(','), ...rows.map(r => r.map(csvCell).join(','))].join('\n') + '\n';

function tablesOf(run, snaps) {
  const t = {};
  t['states.csv'] = csv(['snapshot_date', 'tag', 'name', 'provinces', 'controlled', 'development', 'men', 'armies', 'treasury_dc', 'income_dc_month', 'expenses_dc_month', 'stability', 'bankruptcies', 'loans', 'regime', 'capital', 'capital_source', 'subordinate_to'],
    snaps.filter(s => s.states).flatMap(s => s.states.map(x => [s.date, x.tag, x.name, x.provinces, x.controlled, x.development, x.men, x.armies ?? '', dc(x.treasury_dc), dc(x.income_dc), dc(x.expenses_dc), x.stability, x.bankruptcies, x.loans, x.regime ?? '', x.capital, x.capital_source, x.subordinate_to.join(' ')])));
  t['wars.csv'] = csv(['war_id', 'a', 'b', 'start', 'end', 'status', 'duration_days', 'accrued_days', 'from_scenario'], warsOf(run).map(w => [w.id, w.a, w.b, w.start, w.end ?? '', w.ended ? 'ended' : 'ongoing_at_end_of_run', w.duration_days ?? '', w.accrued_days ?? '', w.from_scenario]));
  t['economy.csv'] = csv(['year', 'partial', 'income_dc', 'expenses_dc', 'military_spending_dc', 'treasuries_dc_at_end', 'development_at_end', 'development_gained', 'development_lost', 'bankruptcies', 'crises_opened', 'grain_produced', 'grain_consumed', 'grain_unmet'],
    run.years.map(y => [y.year, y.partial, dc(y.income_dc), dc(y.expenses_dc), dc(y.military_spending_dc), dc(y.world.treasuries_dc), y.world.development, field(y, 'economic.development_gained'), field(y, 'economic.development_lost'), field(y, 'economic.bankruptcies'), field(y, 'economic.crises_opened'), ((y.goods || {}).grain || {}).produced / 1000 || 0, ((y.goods || {}).grain || {}).consumed / 1000 || 0, ((y.goods || {}).grain || {}).unmet / 1000 || 0]));
  t['armies.csv'] = csv(['snapshot_date', 'tag', 'men', 'armies'], snaps.filter(s => s.states).flatMap(s => s.states.filter(x => x.men > 0 || x.armies > 0).map(x => [s.date, x.tag, x.men, x.armies ?? ''])));
  t['military.csv'] = csv(['year', 'partial', 'wars_started', 'wars_ended', 'battles_begun', 'sieges_started', 'sieges_won', 'regiments_raised', 'lost_battle', 'lost_hunger', 'lost_climate', 'men_at_end', 'wars_at_end'],
    run.years.map(y => [y.year, y.partial, field(y, 'military.wars_started'), field(y, 'military.wars_ended'), field(y, 'military.battles_begun'), field(y, 'military.siege_started'), field(y, 'military.siege_won'), field(y, 'military.regiments_raised'), field(y, 'military.lost_battle'), field(y, 'military.lost_hunger'), field(y, 'military.lost_climate'), y.world.men, y.world.wars]));
  t['territory.csv'] = csv(['date', 'kind', 'province', 'tag', 'from', 'to'], run.events.filter(e => ['province_owner', 'state_gone', 'state_new', 'capital_changed'].includes(e.kind)).map(e => [e.date, e.kind, e.province ?? '', e.tag ?? '', e.from ?? '', e.to ?? '']));
  t['diplomacy.csv'] = csv(['date', 'kind', 'type', 'a', 'b'], run.events.filter(e => e.kind === 'bond_new' || e.kind === 'bond_ended').map(e => [e.date, e.kind, e.type, e.a, e.b]));
  t['activity.csv'] = csv(['year', 'partial', 'checksum', ...CATEGORIES], run.years.map(y => [y.year, y.partial, y.checksum, ...CATEGORIES.map(c => activityMeasures([y], STASIS)[c])]));
  t['anomalies.csv'] = csv(['date', 'kind', 'text'], [...run.anomalies.map(a => [a.date, a.kind, a.text]), ...snaps.flatMap(s => s.checks.map(c => [s.date, 'reconstruction', c]))]);
  if (run.extra) Object.assign(t, R14.tablesOf(run, run.extra, snaps, toSerial));
  return t;
}

const STASIS = JSON.parse(fs.readFileSync(path.join(__dirname, 'configs', 'stasis.json'), 'utf8'));

function buildRun(dir, initialDir, options = {}) {
  const run = loadRun(dir, initialDir, options);
  run.extra = R14.loadExtra(run);
  if (run.extra.area) run.sources['derived/province_area.json'] = sha(fs.readFileSync(path.join(__dirname, 'derived', 'province_area.json')));
  const calendar = reportCalendar(run.meta.start_date, run.result.game_date);
  const snaps = [];
  for (const cal of calendar) {
    if (!cal.reached) { snaps.push({ date: cal.date, kind: cal.kind, reached: false, checks: [] }); continue; }
    snaps.push(snapshotOf(run, cal, snaps.filter(s => s.reached).slice(-1)[0] || null, STASIS));
  }
  // A run that stopped between two dates: its last day is the last report, said as such, never called 1821.
  const lastReached = snaps.filter(s => s.reached).slice(-1)[0];
  if (run.result.game_date > lastReached.date) snaps.splice(snaps.indexOf(lastReached) + 1, 0, snapshotOf(run, { date: run.result.game_date, kind: 'last_available', reached: true }, lastReached, STASIS));
  // Phase 1.5: the anomalies, from the same snapshots (anomaly.js asks for a build without them, to read it).
  if (options.diagnostics !== false) run.diagnostics = require('./anomaly.js').analyzeBuilt({ run, calendar, snaps }, { save: options.save });
  // Phase 1.6: the decisions of the AI, only for a run that recorded them (telemetry.jsonl).
  if (options.diagnostics !== false && fs.existsSync(path.join(dir, 'telemetry.jsonl'))) run.decisions = require('./telemetry.js').analyzeBuilt({ run, calendar, snaps });
  return { run, calendar, snaps };
}

function writeRun(dir, outRoot, initialDir, options = {}) {
  const { run, calendar, snaps } = buildRun(dir, initialDir, options);
  const out = path.join(outRoot, run.meta.experiment_id);
  for (const d of ['decennial', 'final', 'json', 'tables', 'countries', 'anomalies']) fs.mkdirSync(path.join(out, d), { recursive: true });
  const reached = snaps.filter(s => s.reached);
  const files = {};
  const put = (rel, text) => { fs.writeFileSync(path.join(out, rel), text); files[rel] = sha(text); };
  reached.forEach((s, i) => {
    const final = i === reached.length - 1 && s.kind !== 'initial';
    const md = markdownOf(run, s, i > 0 ? reached[i - 1] : null, snaps, final);
    put(path.join(final ? 'final' : 'decennial', `${s.date}.md`), md);
    const diagnostics = run.diagnostics ? require('./anomaly.js').periodOf(run.diagnostics, s, i > 0 ? reached[i - 1] : null) : undefined;
    put(path.join('json', `${s.date}.json`), JSON.stringify({ schema: SCHEMA, experiment_id: run.meta.experiment_id, seed: run.meta.seed, ...s, diagnostics }, null, 1) + '\n');
  });
  for (const [name, text] of Object.entries(tablesOf(run, reached))) put(path.join('tables', name), text);
  for (const [rel, text] of Object.entries(R14.countrySheets(run, run.extra, reached, toSerial, fmt, table))) put(rel, text);
  if (run.diagnostics) for (const [name, text] of Object.entries(require('./anomaly.js').filesOf(run.diagnostics))) put(path.join('anomalies', name), text);
  if (run.decisions) {
    fs.mkdirSync(path.join(out, 'decisions'), { recursive: true });
    for (const [name, text] of Object.entries(require('./telemetry.js').filesOf(run.decisions, run.decisions.tallies))) put(path.join('decisions', name), text);
  }
  const calendarOut = calendar.map(c => ({ date: c.date, kind: c.kind, available: c.reached && Boolean(run.statesByDate.get(c.date)), reached: c.reached }));
  put('calendar.json', JSON.stringify({ schema: SCHEMA, run_end: run.result.game_date, completed_to_1821: run.result.reached_until && run.result.game_date === '1821-12-31', dates: calendarOut, initial_states: run.initialSource }, null, 1) + '\n');
  // The manifest: what it was made from and with what; a regeneration keeps the history of the previous ones.
  const manifestFile = path.join(out, 'manifest.json');
  const before = whole(manifestFile);
  const generator = [__filename, path.join(__dirname, 'configs', 'stasis.json'), path.join(__dirname, 'anomaly.js'), path.join(__dirname, 'configs', 'anomaly_catalog.json'), path.join(__dirname, 'telemetry.js'), path.join(__dirname, 'configs', 'root_cause_catalog.json')].map(f => sha(fs.readFileSync(f))).join(':');
  const manifest = {
    schema: SCHEMA, experiment_id: run.meta.experiment_id, seed: run.meta.seed, scenario: run.meta.scenario, source_run: path.relative(ROOT, dir).split(path.sep).join('/'),
    engine: { binary_sha256: run.meta.binary.sha256, sources_sha256: run.meta.sources.sha256, rules_sha256: run.meta.rules.sha256, geography_sha256: run.meta.geography.sha256, ai_sha256: run.meta.ai.sha256, config_key: run.meta.config_key },
    scenario_on_disk_matches_run: run.scenarioMatches, inputs: run.sources, generator, outputs: files,
    generated_at_utc: new Date().toISOString(),
    history: before ? [...(before.history || []), { generated_at_utc: before.generated_at_utc, generator: before.generator, inputs_same: JSON.stringify(before.inputs) === JSON.stringify(run.sources), outputs_same: JSON.stringify(before.outputs) === JSON.stringify(files) }] : [],
  };
  fs.writeFileSync(manifestFile, JSON.stringify(manifest, null, 1) + '\n');
  return { out, manifest, snaps };
}

// --- comparison ------------------------------------------------------------------------------------------------------------
const COMPARED = [
  ['Stati con terre', s => s.world && s.world.states_with_land], ['Guerre in corso', s => s.world && s.world.wars_active], ['Alleanze', s => s.world && s.world.alliances], ['Stati subordinati', s => s.world && s.states ? s.world.subordinate : null],
  ['Uomini in armi', s => s.world && s.world.men], ['Sviluppo totale', s => s.world && s.world.development], ['Tesori sommati, migliaia di d.c.', s => s.world && s.world.treasuries_dc / 1000], ['Tesoro mediano in mesi di entrate', s => s.economy_stock && s.economy_stock.treasury_in_months_of_income_median],
  ['Guerre iniziate nel decennio', s => s.flows && s.flows.wars_started], ['Battaglie nel decennio', s => s.flows && s.flows.battles], ['Cambi di proprietario nel decennio', s => s.flows && (s.flows.territorial.owner_changes || 0)], ['Sviluppo guadagnato nel decennio', s => s.flows && s.flows.development_gained],
  ['Bancarotte nel decennio', s => s.flows && s.flows.bankruptcies],
  ...R14.COMPARED14, ['Attività politica', s => s.flows && s.flows.activity.political], ['Attività militare', s => s.flows && s.flows.activity.military], ['Attività economica', s => s.flows && s.flows.activity.economic], ['Attività territoriale', s => s.flows && s.flows.activity.territorial], ['Attività diplomatica', s => s.flows && s.flows.activity.diplomatic],
];

function compareRuns(dirs, name, outRoot, initialFor, options = {}) {
  const included = [], excluded = [];
  for (const d of dirs) {
    let built;
    try { built = buildRun(d, initialFor(d), { ...options, diagnostics: false }); } catch (e) { excluded.push({ run: path.basename(d), why: String(e.message || e) }); continue; }
    if (built.run.result.status !== 'completed') { excluded.push({ run: path.basename(d), why: `stato ${built.run.result.status}` }); continue; }
    included.push(built);
  }
  if (!included.length) throw new Error('nothing to compare');
  // Only what every run covers: up to the earliest end among them.
  const commonEnd = included.map(b => b.run.result.game_date).sort()[0];
  const dates = included[0].snaps.filter(s => s.reached && s.date <= commonEnd && included.every(b => b.snaps.some(x => x.reached && x.date === s.date))).map(s => s.date);
  const keys = [...new Set(included.map(b => b.run.meta.config_key))];
  const rows = [];
  for (const date of dates) for (const [label, fn] of COMPARED) {
    const values = included.map(b => fn(b.snaps.find(x => x.date === date))).filter(v => v !== null && v !== undefined);
    rows.push({ date, metric: label, ...describe(values) });
  }
  const powers = dates.map(date => {
    const tally = {};
    for (const b of included) { const s = b.snaps.find(x => x.date === date); for (const r of (s.rankings ? s.rankings.development.slice(0, 5) : [])) tally[r.tag] = (tally[r.tag] || 0) + 1; }
    return { date, top5_by_development_in_runs: Object.entries(tally).sort((a, b) => b[1] - a[1] || (a[0] < b[0] ? -1 : 1)) };
  });
  const out = path.join(outRoot, 'comparisons', name);
  fs.mkdirSync(out, { recursive: true });
  const result = { schema: SCHEMA, name, common_period: { from: dates[0], to: dates[dates.length - 1] }, runs: included.map(b => ({ run: path.basename(b.run.dir), experiment_id: b.run.meta.experiment_id, seed: b.run.meta.seed, end: b.run.result.game_date, config_key: b.run.meta.config_key })), excluded, configurations: keys.length, rows, powers };
  fs.writeFileSync(path.join(out, 'comparison.json'), JSON.stringify(result, null, 1) + '\n');
  fs.writeFileSync(path.join(out, 'comparison.csv'), csv(['date', 'metric', 'n', 'mean', 'median', 'sd', 'min', 'max', 'p10', 'p90'], rows.map(r => [r.date, r.metric, r.n, r.mean, r.median, r.sd, r.min, r.max, r.p10, r.p90])));
  const md = [`# Confronto tra seed: ${name}`, '', `Periodo comune: dal ${dates[0]} al ${dates[dates.length - 1]}. ${included.length} corse incluse; ${excluded.length} escluse.`, ''];
  md.push(table(['Corsa', 'Seed', 'Fine', 'Chiave di configurazione'], included.map(b => [path.basename(b.run.dir), String(b.run.meta.seed), b.run.result.game_date, '`' + b.run.meta.config_key.slice(0, 12) + '`'])), '');
  if (excluded.length) md.push('**Escluse:** ' + excluded.map(e => `${e.run} (${e.why})`).join('; ') + '.', '');
  if (keys.length > 1) md.push(`**Attenzione: ${keys.length} configurazioni diverse del motore.** Il confronto le mette insieme; l'equivalenza va dimostrata a parte (vedi PHASE_1_2_REPORT.md, §4).`, '');
  for (const date of dates) {
    // n: the runs that have the measure; a run without it is left out, never counted as zero.
    md.push(`## ${date}`, '', table(['Misura', 'Corse con il dato', 'Media', 'Mediana', 'Dev. std.', 'Min', 'Max', '10°', '90°'], rows.filter(r => r.date === date).map(r => [r.metric, `${r.n}/${included.length}`, fmt(r.mean, 1), fmt(r.median, 1), fmt(r.sd, 1), fmt(r.min, 1), fmt(r.max, 1), fmt(r.p10, 1), fmt(r.p90, 1)])), '');
    const p = powers.find(x => x.date === date);
    if (p && p.top5_by_development_in_runs.length) md.push('Tra le prime cinque per sviluppo, in quante corse: ' + p.top5_by_development_in_runs.map(([t, n]) => `${t} ${n}`).join(', ') + '.', '');
  }
  fs.writeFileSync(path.join(out, 'comparison.md'), md.join('\n') + '\n');
  return result;
}

module.exports = { reportCalendar, toSerial, daysBetween, quantile, median, describe, buildRun, writeRun, compareRuns, relationsAt, warsOf, csv, stasisOver, STASIS, SCHEMA };

if (require.main === module) {
  const args = process.argv.slice(2);
  const option = (name, fallback) => { const i = args.indexOf(name); return i >= 0 ? args[i + 1] : fallback; };
  const outRoot = path.resolve(option('--out', path.join(__dirname, 'reports')));
  const runsDir = path.join(__dirname, 'runs');
  // A zero-day run of the same seed, when the run has no initial snapshot of its own.
  const initialFor = dir => { const meta = whole(path.join(dir, 'metadata.json')); const guess = meta ? path.join(runsDir, `initial_${meta.seed}`) : null; return option('--initial', guess && fs.existsSync(guess) ? guess : null); };
  if (args[0] === 'run') {
    const dir = path.resolve(args[1]);
    const { out, snaps } = writeRun(dir, outRoot, initialFor(dir));
    console.log(`${out}: ${snaps.filter(s => s.reached).length} reports, ${snaps.filter(s => !s.reached).length} dates not reached`);
  } else if (args[0] === 'compare') {
    const dirs = args.slice(1).filter((a, i, all) => !a.startsWith('--') && !(all[i - 1] || '').startsWith('--')).map(d => path.resolve(d));
    const r = compareRuns(dirs, option('--name', 'comparison'), outRoot, initialFor);
    console.log(`comparison ${r.name}: ${r.runs.length} runs, ${r.excluded.length} excluded, common period ${r.common_period.from} – ${r.common_period.to}, ${r.configurations} configurations`);
  } else {
    console.error('usage: report.js run RUN_DIR [--initial DIR] [--out DIR] | compare RUN_DIR... --name NAME [--out DIR]');
    process.exit(2);
  }
}
