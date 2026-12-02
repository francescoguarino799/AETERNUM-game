#!/usr/bin/env node
// Anomalies, collapses and stagnation (docs/reports/simulation_lab/PHASE_1_5_REPORT.md). It reads what a run or an archived
// report already holds, never runs the engine and never writes into a run: it diagnoses, it does not correct.
//   node tools/simulation_lab/anomaly.js run RUN_DIR [--out DIR] [--no-save]
//   node tools/simulation_lab/anomaly.js report REPORT_DIR [--out DIR]        an archived report (aeternum-report/1, /2 or /3)
//   node tools/simulation_lab/anomaly.js seeds RUN_DIR ... --name NAME [--allow-mixed] [--out DIR]
//   node tools/simulation_lab/anomaly.js archive [--runs DIR] [--out DIR]     checksums of every pair of runs of the same seed
// Every threshold is in configs/anomaly_catalog.json. A measure a run does not have is "insufficient data", never zero.
'use strict';
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');

const SCHEMA = 'aeternum-anomalies/1';
const ROOT = path.resolve(__dirname, '..', '..');
const CATALOG_FILE = path.join(__dirname, 'configs', 'anomaly_catalog.json');
const STASIS_FILE = path.join(__dirname, 'configs', 'stasis.json');
const CATEGORIES = ['political', 'military', 'economic', 'territorial', 'diplomatic'];
// report.js requires this file for its section 12: both are loaded on use, not at the top, so the cycle stays harmless.
const R = () => require('./report.js');
const R14 = () => require('./report14.js');

// --- small pieces ------------------------------------------------------------------------------------------------------
const sha = data => crypto.createHash('sha256').update(data).digest('hex');
const { lines } = require('./jsonl.js');  // phase 1.9: in pieces, for files longer than a string can be
const whole = file => (fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : null);
const sum = v => v.reduce((a, b) => a + b, 0);
const field = (row, dotted) => { const [c, k] = dotted.split('.'); return (row && row[c] && row[c][k]) || 0; };
const ratio = (a, b) => (b ? a / b : null);
const dc = m => (m === null || m === undefined ? null : m / 1000);
// Money in the evidence: thousandths of a ducato di conto, written as ducati.
const d$ = m => { if (m === null || m === undefined) return 'n.d.'; const v = m / 1000; return Math.abs(v) >= 100 ? Math.round(v).toLocaleString('it-IT') : v.toLocaleString('it-IT', { maximumFractionDigits: 1 }); };
const yearsBetween = (a, b) => (R().toSerial(b) - R().toSerial(a)) / 365.2425;
const median = v => R().median(v);
const by = (key, list) => list.reduce((m, x) => { const k = key(x); if (!m.has(k)) m.set(k, []); m.get(k).push(x); return m; }, new Map());
const CONFIDENCE_ORDER = ['insufficient', 'low', 'medium', 'high', 'confirmed'];
const DAYS_IN_MONTH = [31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31];
function validDate(iso) {
  if (typeof iso !== 'string' || !/^\d{4}-\d{2}-\d{2}$/.test(iso)) return false;
  const [y, m, d] = iso.split('-').map(Number);
  if (m < 1 || m > 12 || d < 1 || d > DAYS_IN_MONTH[m - 1]) return false;
  return !(m === 2 && d === 29 && !(y % 4 === 0 && (y % 100 !== 0 || y % 400 === 0)));
}

// --- the catalog ------------------------------------------------------------------------------------------------------
function loadCatalog(file = CATALOG_FILE, stasisFile = STASIS_FILE) {
  const c = JSON.parse(fs.readFileSync(file, 'utf8'));
  const seen = new Set();
  for (const r of c.rules) {
    if (seen.has(r.id)) throw new Error(`catalog: rule ${r.id} twice`);
    seen.add(r.id);
    if (!c.categories[r.category]) throw new Error(`catalog: ${r.id} has unknown category ${r.category}`);
    if (!c.outcomes[r.outcome]) throw new Error(`catalog: ${r.id} has unknown outcome ${r.outcome}`);
    for (const k of ['description', 'metrics', 'formula', 'trigger', 'window', 'severity', 'confidence', 'false_positives', 'resolution', 'reliability']) if (r[k] === undefined) throw new Error(`catalog: ${r.id} lacks ${k}`);
    if (!DETECTORS[r.id]) throw new Error(`catalog: ${r.id} has no detector`);
  }
  for (const id of Object.keys(DETECTORS)) if (!seen.has(id)) throw new Error(`detector ${id} is not in the catalog`);
  c.stasis = JSON.parse(fs.readFileSync(stasisFile, 'utf8'));
  // The absence of wars alone is never stasis (brief 1.5, §8.4): a definition with fewer than two quiet categories is refused.
  if (c.stasis.min_quiet_categories < 2) throw new Error('stasis.json: min_quiet_categories < 2 would let one quiet category make a stasis');
  c.byId = new Map(c.rules.map(r => [r.id, r]));
  return c;
}

// --- the context: what the analysis knows, from a run or from an archived report ---------------------------------------------
function makeContext(input) {
  const ctx = {
    mode: input.mode || 'run', dir: input.dir || null, meta: input.meta, result: input.result, scenario: input.scenario,
    years: input.years || [], events: input.events || null, engineAnomalies: input.engineAnomalies || null,
    snaps: (input.snaps || []).filter(s => s.reached !== false), extra: input.extra || null, save: input.save || null,
    start: input.start || null, notes: {}, checked: {},
  };
  const x = ctx.extra;
  const rows = ctx.snaps.flatMap(s => s.states || []);
  const has = k => rows.some(r => k in r);
  ctx.caps = {
    run_files: ctx.mode === 'run', years: ctx.years.length > 0, events: Array.isArray(ctx.events), snapshots: ctx.snaps.some(s => s.states),
    debt: has('debt_dc'), courts: has('ruler'), held: has('held_not_owned'),
    logistics: ctx.years.some(y => y.logistics), armies: Boolean(x && x.armies && x.armies.length), wars: Boolean(x && x.has && x.has.wars),
    sieges: Boolean(x && x.has && x.has.sieges), reigns: Boolean(x && x.has && x.has.reigns), markets: Boolean(x && x.markets && x.markets.length),
    area: Boolean(x && x.area), ai: ctx.snaps.some(s => s.ai), save: Boolean(ctx.save),
  };
  // States by tag over the snapshots that carry them, in date order.
  ctx.stateSnaps = ctx.snaps.filter(s => s.states);
  ctx.rowAt = new Map();
  ctx.stateSnaps.forEach((s, i) => { for (const r of s.states) { if (!ctx.rowAt.has(r.tag)) ctx.rowAt.set(r.tag, new Array(ctx.stateSnaps.length).fill(null)); ctx.rowAt.get(r.tag)[i] = r; } });
  ctx.endDate = ctx.result.game_date;
  ctx.startDate = ctx.meta.start_date;
  ctx.wars = ctx.caps.events ? R().warsOf(ctx) : null;
  ctx.warsByTag = new Map();
  for (const w of ctx.wars || []) for (const t of [w.a, w.b]) { if (!ctx.warsByTag.has(t)) ctx.warsByTag.set(t, []); ctx.warsByTag.get(t).push(w); }
  ctx.atWar = (tag, from, to) => (ctx.warsByTag.get(tag) || []).some(w => w.start <= to && (w.end === null || w.end >= from));
  return ctx;
}

// --- episodes ---------------------------------------------------------------------------------------------------------
function severityOf(rule, observations, value) {
  const s = rule.severity;
  let level = s.base;
  for (const [k, l] of s.by_observations || []) if (observations >= k) level = Math.max(level, l);
  for (const [t, l] of s.by_value || []) if (value !== null && value !== undefined && value >= t) level = Math.max(level, l);
  return Math.max(0, Math.min(4, level));
}
function confidenceOf(rule, observations, catalog) {
  if (rule.confidence !== 'computed') return rule.confidence;
  const hi = rule.high_from || catalog.defaults.confidence.high_from, me = rule.medium_from || catalog.defaults.confidence.medium_from;
  return observations >= hi ? 'high' : observations >= me ? 'medium' : 'low';
}
function statusOf(e) {
  if (e.outcome === 'data_limitation' || CONFIDENCE_ORDER.indexOf(e.confidence) < CONFIDENCE_ORDER.indexOf('medium')) return 'unconfirmed';
  if (e.kind === 'event') return e.ongoing ? 'open' : 'historical';
  return e.resolved_at ? 'resolved' : 'open';
}

// Observations of one entity, in order: consecutive hits make an episode; a hit of another "segment" (another regent, another
// claimant, another classification) starts a new one; the first observation without the hit resolves it.
function episodesFromSeries(rule, series, catalog) {
  const out = [];
  const minObs = rule.params.min_observations || rule.params.min_years || 1;
  for (const s of series) {
    const obs = [...s.observations].sort((a, b) => (a.date < b.date ? -1 : a.date > b.date ? 1 : 0));
    let cur = null;
    const close = resolvedAt => {
      if (cur.hits.length >= minObs) out.push(seriesEpisode(rule, s.entity, cur.hits, resolvedAt, catalog));
      cur = null;
    };
    for (const o of obs) {
      if (o.hit) {
        if (cur && o.segment !== cur.segment) close(null);
        if (!cur) cur = { segment: o.segment, hits: [] };
        cur.hits.push(o);
      } else if (cur) close(o.date);
    }
    if (cur) close(null);
  }
  return out;
}
function seriesEpisode(rule, entity, hits, resolvedAt, catalog) {
  const values = hits.map(h => h.value).filter(v => typeof v === 'number' && Number.isFinite(v));
  const peak = values.length ? Math.max(...values) : null;
  const last = hits[hits.length - 1];
  const fixed = hits.filter(h => h.severity !== undefined).map(h => h.severity);
  let severity = fixed.length ? Math.max(...fixed) : severityOf(rule, hits.length, peak);
  severity = Math.min(4, severity + Math.max(0, ...hits.map(h => h.bonus || 0)));
  const e = {
    rule: rule.id, kind: 'series', entity, first_date: hits[0].date, last_date: last.date, resolved_at: resolvedAt, observations: hits.length,
    severity, confidence: last.confidence || confidenceOf(rule, hits.length, catalog), outcome: last.outcome || rule.outcome,
    value_first: hits[0].value ?? null, value_last: last.value ?? null, value_peak: peak, reference: last.reference ?? null,
    classification: last.classification || null, description: last.description || rule.name, evidence: last.evidence || null,
  };
  return e;
}
function eventEpisode(rule, catalog, e) {
  const out = {
    rule: rule.id, kind: 'event', entity: e.entity, first_date: e.first, last_date: e.last || e.first, resolved_at: null, observations: e.observations || 1, ongoing: Boolean(e.ongoing),
    severity: e.severity !== undefined ? e.severity : severityOf(rule, e.observations || 1, e.value ?? null), confidence: e.confidence || confidenceOf(rule, e.observations || 1, catalog),
    outcome: e.outcome || rule.outcome, value_first: e.value ?? null, value_last: e.value ?? null, value_peak: e.value ?? null, reference: e.reference ?? null,
    classification: e.classification || null, description: e.description || rule.name, evidence: e.evidence || null,
  };
  out.severity = Math.max(0, Math.min(4, out.severity));
  return out;
}
const limitation = (rule, entity, text, date) => ({ rule: rule.id, kind: 'limitation', entity, first_date: date, last_date: date, resolved_at: null, observations: 0, severity: 0, confidence: 'insufficient', outcome: 'data_limitation', value_first: null, value_last: null, value_peak: null, reference: null, classification: null, description: text, evidence: null });
const note = (ctx, rule, key, n = 1) => { const o = (ctx.notes[rule] = ctx.notes[rule] || {}); o[key] = (o[key] || 0) + n; };

// One observation per snapshot for every state with land: fn(row, prev, snap, prevSnap, tag, i) gives {hit, ...} or null.
function perState(ctx, fn, { landedOnly = true } = {}) {
  const out = [];
  for (const [tag, rows] of ctx.rowAt) {
    const observations = [];
    rows.forEach((row, i) => {
      if (!row || (landedOnly && !(row.provinces > 0))) return;
      const o = fn(row, i > 0 ? rows[i - 1] : null, ctx.stateSnaps[i], i > 0 ? ctx.stateSnaps[i - 1] : null, tag, i);
      if (o) observations.push({ date: ctx.stateSnaps[i].date, ...o });
    });
    if (observations.some(o => o.hit)) out.push({ entity: tag, observations });
  }
  return out;
}
const fullYears = ctx => ctx.years.filter(y => !y.partial);

// --- the economic class of a state at a snapshot ------------------------------------------------------------------------------
function economicClass(row, prev, catalog, lostLand = false, prevClass = null) {
  const p = catalog.economic_classes.params;
  const order = catalog.economic_classes.order;
  const at = k => order.indexOf(k);
  if (lostLand) return { cls: prevClass && at(prevClass) >= at('distress') ? 'collapsed' : null, why: 'terre perdute' };
  if (!row || row.income_dc === undefined || row.expenses_dc === undefined) return { cls: 'insufficient', why: 'entrate e uscite non registrate' };
  const deficit = row.expenses_dc > row.income_dc;
  const annual = row.income_dc * 12;
  const debtYears = 'debt_dc' in row && annual > 0 ? row.debt_dc / annual : null;
  const interest = 'interest_dc_month' in row && row.income_dc > 0 ? row.interest_dc_month / row.income_dc : null;
  const bankrupt = prev && row.bankruptcies > prev.bankruptcies;
  const creditClosed = Boolean(row.credit_until);
  if (bankrupt || creditClosed) return { cls: 'insolvent', why: bankrupt ? 'bancarotta nel periodo' : `credito sospeso fino al ${row.credit_until}` };
  if ((row.treasury_dc < 0 && deficit) || (interest !== null && interest >= p.severe_interest_share) || (debtYears !== null && debtYears >= p.severe_debt_years)) return { cls: 'severe', why: row.treasury_dc < 0 && deficit ? 'tesoro negativo con disavanzo' : interest !== null && interest >= p.severe_interest_share ? 'interessi oltre la soglia grave' : 'debito oltre la soglia grave' };
  const falling = prev && row.treasury_dc < prev.treasury_dc;
  if ((deficit && prev && prev.expenses_dc > prev.income_dc && falling) || row.treasury_dc < 0 || (interest !== null && interest >= p.distress_interest_share) || (debtYears !== null && debtYears >= p.distress_debt_years)) return { cls: 'distress', why: row.treasury_dc < 0 ? 'tesoro negativo' : deficit ? 'disavanzo a due rilevazioni con tesoro in calo' : interest !== null && interest >= p.distress_interest_share ? 'interessi oltre la soglia' : 'debito oltre un anno di entrate' };
  if (deficit || (prev && prev.treasury_dc > 0 && row.treasury_dc <= prev.treasury_dc * (1 - p.pressure_treasury_fall)) || (prev && 'debt_dc' in row && row.debt_dc > (prev.debt_dc || 0))) return { cls: 'under_pressure', why: deficit ? 'disavanzo alla data' : row.debt_dc > (prev.debt_dc || 0) ? 'debito in crescita' : 'tesoro dimezzato' };
  return { cls: 'stable', why: '' };
}
function economicClasses(ctx, catalog) {
  const out = [];
  for (const [tag, rows] of ctx.rowAt) {
    let prevClass = null;
    rows.forEach((row, i) => {
      const prev = i > 0 ? rows[i - 1] : null;
      const lost = Boolean(prev && prev.provinces > 0 && (!row || !(row.provinces > 0)));
      if (!lost && (!row || !(row.provinces > 0))) return;
      const c = economicClass(row, prev, catalog, lost, prevClass);
      if (!c.cls) return;
      out.push({ date: ctx.stateSnaps[i].date, tag, cls: c.cls, why: c.why });
      prevClass = c.cls;
    });
  }
  return out;
}

// --- the detectors ----------------------------------------------------------------------------------------------------
// Each returns { series: [...] } (observations per entity) or { episodes: [...] }, or both. Thresholds come from rule.params.
const DETECTORS = {
  'TEC-INV': (ctx, rule, cat) => {
    const groups = by(a => a.text, ctx.engineAnomalies || []);
    ctx.checked['TEC-INV'] = `${ctx.result.months_checked ?? 'n.d.'} mesi controllati dal motore, ${ctx.result.invariant_violations ?? 'n.d.'} violazioni`;
    return { episodes: [...groups].map(([text, rows]) => eventEpisode(rule, cat, { entity: 'mondo', first: rows[0].date, last: rows[rows.length - 1].date, observations: rows.length, description: text, ongoing: rows[rows.length - 1].date >= ctx.endDate.slice(0, 8) + '01' })) };
  },
  'TEC-RUN': (ctx, rule, cat) => {
    const out = [];
    const r = ctx.result;
    if (r.status === 'failed') out.push(eventEpisode(rule, cat, { entity: 'corsa', first: r.game_date, description: `corsa fallita: ${r.reason || 'motivo non registrato'}` }));
    if (r.status === 'interrupted') out.push(limitation(rule, 'corsa', `corsa interrotta al ${r.game_date}: i dati finiscono lì (${r.reason || 'motivo non registrato'})`, r.game_date));
    for (const e of r.errors || []) out.push(eventEpisode(rule, cat, { entity: 'corsa', first: r.game_date, description: `errore: ${e}` }));
    for (const w of r.warnings || []) out.push(eventEpisode(rule, cat, { entity: 'corsa', first: r.game_date, severity: 1, outcome: 'informational_warning', description: `avviso: ${w}` }));
    if (ctx.meta.sources_newer_than_binary === true || (Array.isArray(ctx.meta.sources_newer_than_binary) && ctx.meta.sources_newer_than_binary.length)) out.push(eventEpisode(rule, cat, { entity: 'corsa', first: ctx.startDate, severity: 2, outcome: 'informational_warning', confidence: 'medium', description: 'sorgenti più recenti del binario: il binario potrebbe non corrispondere ai sorgenti registrati' }));
    ctx.checked['TEC-RUN'] = `stato ${r.status}, ${(r.errors || []).length} errori, ${(r.warnings || []).length} avvisi`;
    return { episodes: out };
  },
  'TEC-REC': (ctx, rule) => {
    ctx.checked['TEC-REC'] = `${ctx.snaps.length} date confrontate`;
    return { series: [{ entity: 'mondo', observations: ctx.snaps.filter(s => s.checks).map(s => ({ date: s.date, hit: s.checks.length > 0, value: s.checks.length, evidence: s.checks.slice(0, 3).join('; ') })) }] };
  },
  'TEC-CAL': (ctx, rule, cat) => {
    const issues = [];
    const add = (where, text) => issues.push({ where, text });
    const start = ctx.startDate, end = ctx.endDate;
    const inWindow = (d, where, what) => { if (!validDate(d)) add(where, `${what}: data impossibile ${d}`); else if (d < start) add(where, `${what}: ${d} prima dell'inizio ${start}`); else if (d > end) add(where, `${what}: ${d} dopo la fine ${end} (nel futuro della corsa)`); };
    const y0 = Number(start.slice(0, 4));
    ctx.years.forEach((y, i) => {
      if (y.year !== y0 + i) add('activity.jsonl', `anno ${y.year} alla riga ${i + 1}: atteso ${y0 + i} (anni mancanti o ripetuti)`);
      if (y.partial && i !== ctx.years.length - 1) add('activity.jsonl', `anno parziale ${y.year} non in fondo`);
      if (y.year > Number(end.slice(0, 4))) add('activity.jsonl', `anno ${y.year} dopo la fine della corsa`);
    });
    if (ctx.events) {
      let prev = '';
      for (const e of ctx.events) { inWindow(e.date, 'events.jsonl', e.kind); if (e.date < prev) add('events.jsonl', `${e.kind} del ${e.date} dopo un evento del ${prev}`); prev = e.date; }
    }
    for (const s of ctx.stateSnaps) inWindow(s.date, 'states.jsonl', 'rilevazione');
    const x = ctx.extra || {};
    for (const w of x.wars || []) { inWindow(w.start, 'wars.jsonl', `guerra ${w.id}`); if (w.end) inWindow(w.end, 'wars.jsonl', `fine della guerra ${w.id}`); }
    for (const s of x.sieges || []) { inWindow(s.start, 'sieges.jsonl', `assedio di ${s.province}`); if (s.end) inWindow(s.end, 'sieges.jsonl', `fine dell'assedio di ${s.province}`); }
    for (const r of x.reigns || []) { if (r.start_known) inWindow(r.start, 'reigns.jsonl', `regno ${r.ruler}`); if (r.end) inWindow(r.end, 'reigns.jsonl', `fine del regno ${r.ruler}`); }
    for (const a of x.armies || []) inWindow(a.date, 'armies.jsonl', `esercito ${a.army}`);
    ctx.checked['TEC-CAL'] = `${ctx.years.length} anni, ${(ctx.events || []).length} eventi, ${(x.wars || []).length} guerre, ${(x.sieges || []).length} assedi, ${(x.reigns || []).length} regni, ${(x.armies || []).length} righe di eserciti`;
    return { episodes: [...by(i => i.where, issues)].map(([where, list]) => eventEpisode(rule, cat, { entity: where, first: start, last: end, observations: list.length, value: list.length, description: `${list.length} violazioni temporali in ${where}`, evidence: list.slice(0, 5).map(i => i.text).join('; ') })) };
  },
  'TEC-RANGE': (ctx, rule, cat) => {
    const issues = [];
    const add = (where, text) => issues.push({ where, text });
    const finite = v => typeof v === 'number' && Number.isFinite(v);
    const nonNeg = ['provinces', 'controlled', 'development', 'men', 'armies', 'bankruptcies', 'loans', 'debt_dc', 'finance_owed_dc', 'finance_lent_dc', 'finance_loans_owed', 'army_provisions'];
    const numeric = [...nonNeg, 'treasury_dc', 'income_dc', 'expenses_dc', 'stability', 'interest_dc_month'];
    let rowsChecked = 0;
    for (const s of ctx.stateSnaps) for (const r of s.states) {
      rowsChecked++;
      for (const k of numeric) if (k in r && !finite(r[k])) add('states', `${s.date} ${r.tag}: ${k} non finito (${r[k]})`);
      for (const k of nonNeg) if (finite(r[k]) && r[k] < 0) add('states', `${s.date} ${r.tag}: ${k} negativo ${r[k]}`);
      for (const [g, q] of Object.entries(r.stocks || {})) if (!finite(q) || q < 0) add('states', `${s.date} ${r.tag}: scorta di ${g} non valida ${q}`);
    }
    for (const [tag, rows] of ctx.rowAt) for (let i = 1; i < rows.length; i++) if (rows[i] && rows[i - 1] && finite(rows[i].bankruptcies) && rows[i].bankruptcies < rows[i - 1].bankruptcies) add('states', `${tag}: bancarotte cumulate scese da ${rows[i - 1].bankruptcies} a ${rows[i].bankruptcies} il ${ctx.stateSnaps[i].date}`);
    const x = ctx.extra || {};
    for (const a of x.armies || []) {
      if (!finite(a.men) || a.men < 0) add('armies', `${a.date} esercito ${a.army}: uomini ${a.men}`);
      if (!finite(a.fatigue) || a.fatigue < 0 || a.fatigue > rule.params.fatigue_max) add('armies', `${a.date} esercito ${a.army}: fatica ${a.fatigue}`);
      if (!finite(a.supply) || a.supply < 0 || a.supply > rule.params.supply_max) add('armies', `${a.date} esercito ${a.army}: rifornimento ${a.supply}`);
      if (finite(a.provisions) && a.provisions < 0) add('armies', `${a.date} esercito ${a.army}: provviste negative`);
    }
    for (const m of x.markets || []) for (const [g, v] of Object.entries(m.goods || {})) {
      if (!(v.price_real_micro > 0) || !(v.price_nominal_micro > 0)) add('markets', `${m.date} ${m.market} ${g}: prezzo non positivo`);
      for (const k of ['supply', 'demand', 'traded', 'imported', 'exported']) if (k in v && !(finite(v[k]) && v[k] >= 0)) add('markets', `${m.date} ${m.market} ${g}: ${k} ${v[k]}`);
    }
    // World goods: the activity leaves out the keys worth zero, so a missing key is the recorder's zero, not a missing measure.
    const recordsDemand = ctx.years.some(y => Object.values(y.goods || {}).some(v => 'demand' in v));
    if (ctx.years.length && !recordsDemand) note(ctx, 'TEC-RANGE', 'merci senza domanda registrata (prima della fase 1.4): identità domanda-consumo non verificabile');
    for (const y of ctx.years) {
      // Before phase 1.4 the yearly goods have no demand at all: the identity cannot be checked, which is not a violation.
      for (const [g, v] of Object.entries(recordsDemand ? y.goods || {} : {})) {
        const d = v.demand || 0, c = v.consumed || 0, u = v.unmet || 0;
        if (c > d) add('activity', `${y.year} ${g}: consumato ${c} oltre la domanda ${d}`);
        if (u !== d - c) add('activity', `${y.year} ${g}: mancato ${u} diverso da domanda meno consumo ${d - c}`);
      }
      for (const k of ['lost_battle', 'lost_hunger', 'lost_climate']) if (field(y, `military.${k}`) < 0) add('activity', `${y.year}: ${k} negativo`);
      const l = y.logistics || {};
      if ((l.fatigue_max || 0) > rule.params.fatigue_max) add('activity', `${y.year}: fatica massima ${l.fatigue_max} fuori scala`);
      for (const k of ['income_dc', 'expenses_dc', 'military_spending_dc']) if (k in y && !finite(y[k])) add('activity', `${y.year}: ${k} non finito`);
    }
    ctx.checked['TEC-RANGE'] = `${rowsChecked} righe di Stati, ${(x.armies || []).length} di eserciti, ${(x.markets || []).length} di mercati, ${ctx.years.length} anni`;
    return { episodes: [...by(i => i.where, issues)].map(([where, list]) => eventEpisode(rule, cat, { entity: where, first: ctx.startDate, last: ctx.endDate, observations: list.length, value: list.length, description: `${list.length} valori fuori scala in ${where}`, evidence: list.slice(0, 5).map(i => i.text).join('; ') })) };
  },
  'TEC-REF': (ctx, rule, cat) => {
    const nations = new Set(ctx.scenario.nations.map(n => n.tag));
    for (const e of ctx.events || []) if (e.kind === 'state_new') nations.add(e.tag);
    const provinces = new Set(Object.keys(ctx.scenario.provinces));
    const issues = [];
    const tag = (t, where, what) => { if (t && !nations.has(t)) issues.push({ where, text: `${what}: Stato sconosciuto ${t}` }); };
    const prov = (p, where, what) => { if (p && !provinces.has(p)) issues.push({ where, text: `${what}: provincia sconosciuta ${p}` }); };
    for (const s of ctx.stateSnaps) for (const r of s.states) { tag(r.tag, 'states', s.date); for (const p of r.held_not_owned || []) prov(p, 'states', `${s.date} ${r.tag}`); }
    // capital_changed moves a capital between provinces: its from and to are provinces, not states.
    for (const e of ctx.events || []) {
      const places = e.kind === 'capital_changed' ? ['a', 'b', 'tag'] : ['a', 'b', 'tag', 'from', 'to'];
      for (const k of places) tag(e[k], 'events', `${e.date} ${e.kind}`);
      prov(e.province, 'events', `${e.date} ${e.kind}`);
      if (e.kind === 'capital_changed') for (const k of ['from', 'to']) prov(e[k], 'events', `${e.date} ${e.kind}`);
    }
    const x = ctx.extra || {};
    for (const w of x.wars || []) { tag(w.attacker, 'wars', w.id); tag(w.defender, 'wars', w.id); }
    for (const s of x.sieges || []) { for (const k of ['besieger', 'holder', 'owner']) tag(s[k], 'sieges', `${s.start} ${s.province}`); prov(s.province, 'sieges', s.start); }
    for (const r of x.reigns || []) tag(r.tag, 'reigns', `regno ${r.ruler}`);
    for (const a of x.armies || []) { tag(a.owner, 'armies', `${a.date} esercito ${a.army}`); prov(a.province, 'armies', `${a.date} esercito ${a.army}`); }
    ctx.checked['TEC-REF'] = `${nations.size} Stati e ${provinces.size} province noti`;
    return { episodes: [...by(i => i.where, issues)].map(([where, list]) => eventEpisode(rule, cat, { entity: where, first: ctx.startDate, last: ctx.endDate, observations: list.length, value: list.length, description: `${list.length} riferimenti inesistenti in ${where}`, evidence: list.slice(0, 5).map(i => i.text).join('; ') })) };
  },
  'TEC-INT': (ctx, rule, cat) => {
    const issues = [];
    const add = (where, text, doubtful = false) => issues.push({ where, text, doubtful });
    const days = (a, b) => R().daysBetween(a, b);
    const x = ctx.extra || {};
    for (const w of x.wars || []) if (w.end) { if (w.end < w.start) add('wars', `${w.id}: finisce prima di iniziare`); else if (w.duration_days !== undefined && w.duration_days !== days(w.start, w.end)) add('wars', `${w.id}: durata ${w.duration_days} giorni, le date dicono ${days(w.start, w.end)}`); }
    for (const s of x.sieges || []) if (s.end) { if (s.end < s.start) add('sieges', `${s.province} ${s.start}: finisce prima di iniziare`); else if (s.days !== undefined && s.days !== days(s.start, s.end)) add('sieges', `${s.province} ${s.start}: ${s.days} giorni, le date dicono ${days(s.start, s.end)}`); }
    for (const r of x.reigns || []) if (r.end && r.start_known && r.end < r.start) add('reigns', `${r.tag} ${r.ruler}: finisce prima di iniziare`);
    if (ctx.events) {
      const open = new Set(ctx.scenario.relations.map(r => `${r.type}|${r.a}|${r.b}`));
      for (const e of ctx.events) {
        if (e.kind !== 'bond_new' && e.kind !== 'bond_ended') continue;
        const k = `${e.type}|${e.a}|${e.b}`;
        if (e.kind === 'bond_new') { if (open.has(k)) add('events', `${e.date} ${k}: aperto mentre era già in vigore`, true); open.add(k); }
        else { if (!open.has(k)) add('events', `${e.date} ${k}: chiuso senza essere stato aperto`); open.delete(k); }
      }
    }
    ctx.checked['TEC-INT'] = `${(x.wars || []).length} guerre, ${(x.sieges || []).length} assedi, ${(x.reigns || []).length} regni, ${(ctx.events || []).filter(e => e.kind && e.kind.startsWith('bond')).length} legami`;
    return { episodes: [...by(i => `${i.where}|${i.doubtful}`, issues)].map(([, list]) => eventEpisode(rule, cat, { entity: list[0].where, first: ctx.startDate, last: ctx.endDate, observations: list.length, value: list.length, severity: list[0].doubtful ? 2 : undefined, outcome: list[0].doubtful ? 'informational_warning' : undefined, confidence: list[0].doubtful ? 'medium' : undefined, description: `${list.length} intervalli incoerenti in ${list[0].where}${list[0].doubtful ? ' (dubbi)' : ''}`, evidence: list.slice(0, 5).map(i => i.text).join('; ') })) };
  },
  'TEC-DUP': (ctx, rule, cat) => {
    const issues = [];
    const dup = (where, keys) => { const seen = new Set(); for (const k of keys) { if (seen.has(k)) issues.push({ where, text: k }); seen.add(k); } };
    dup('states', ctx.stateSnaps.flatMap(s => s.states.map(r => `${s.date}|${r.tag}`)));
    const x = ctx.extra || {};
    dup('armies', (x.armies || []).map(a => `${a.date}|${a.army}`));
    dup('wars', (x.wars || []).map(w => w.id));
    dup('reigns', (x.reigns || []).map(r => `${r.tag}|${r.ruler}|${r.start}`));
    dup('sieges', (x.sieges || []).map(s => `${s.province}|${s.besieger}|${s.start}`));
    dup('markets', (x.markets || []).map(m => `${m.date}|${m.market}`));
    ctx.checked['TEC-DUP'] = 'chiavi di Stati, eserciti, guerre, regni, assedi e mercati';
    return { episodes: [...by(i => i.where, issues)].map(([where, list]) => eventEpisode(rule, cat, { entity: where, first: ctx.startDate, last: ctx.endDate, observations: list.length, value: list.length, description: `${list.length} righe duplicate in ${where}`, evidence: list.slice(0, 5).map(i => i.text).join('; ') })) };
  },
  'TEC-LOSS': (ctx, rule, cat) => {
    const issues = [];
    for (const s of (ctx.extra || {}).sieges || []) {
      if (s.garrison_end !== undefined && s.garrison_end !== null && s.garrison_end > s.garrison_full) issues.push({ where: 'sieges', text: `${s.province} ${s.start}: guarnigione finale ${s.garrison_end} oltre l'organico ${s.garrison_full}` });
      if (s.garrison_losses > s.garrison_start + s.garrison_full) issues.push({ where: 'sieges', text: `${s.province} ${s.start}: perdite ${s.garrison_losses} oltre guarnigione iniziale e organico` });
    }
    let before = ctx.start ? ctx.start.men : null;
    for (const y of ctx.years) {
      const lost = field(y, 'military.lost_battle') + field(y, 'military.lost_hunger') + field(y, 'military.lost_climate');
      if (before !== null && lost > before + field(y, 'military.regiments_raised') * rule.params.men_per_regiment) issues.push({ where: 'activity', text: `${y.year}: perdite ${lost} oltre gli uomini di inizio anno ${before} più i reclutati` });
      before = y.world ? y.world.men : null;
    }
    return { episodes: [...by(i => i.where, issues)].map(([where, list]) => eventEpisode(rule, cat, { entity: where, first: ctx.startDate, last: ctx.endDate, observations: list.length, value: list.length, description: `${list.length} perdite superiori alle forze in ${where}`, evidence: list.slice(0, 5).map(i => i.text).join('; ') })) };
  },
  'TEC-CHK': (ctx, rule) => {
    // Needs two runs: see checksumPairs, used by the seeds and archive commands.
    ctx.checked['TEC-CHK'] = 'tra corse: comandi seeds e archive';
    return { episodes: [] };
  },
  'TEC-SAVE': (ctx, rule, cat) => {
    const r = saveIntegrity(ctx.save);
    ctx.checked['TEC-SAVE'] = r.checked;
    const list = [];
    for (const [level, items] of [['error', r.errors], ['warning', r.warnings]]) for (const [what, group] of by(i => i.what, items)) list.push(eventEpisode(rule, cat, { entity: 'final.save.json', first: ctx.endDate, observations: group.length, value: group.length, severity: level === 'error' ? 3 : 2, outcome: level === 'error' ? 'technical_error' : 'informational_warning', confidence: level === 'error' ? 'confirmed' : 'medium', description: `${group.length} × ${what}`, evidence: group.slice(0, 5).map(i => i.text).join('; ') }));
    return { episodes: list };
  },
  'TEC-FROZEN': (ctx, rule) => {
    const series = [];
    for (const f of rule.params.fields) {
      const ys = ctx.years.filter(y => y.world);
      series.push({ entity: `mondo.${f}`, observations: ys.map((y, i) => ({ date: `${y.year}-12-31`, hit: i > 0 && ys[i - 1].world[f] === y.world[f], value: y.world[f] })) });
    }
    return { series };
  },
  'ECO-DEF': ctx => ({ series: perState(ctx, row => (row.income_dc === undefined ? null : { hit: row.expenses_dc > row.income_dc, value: dc(row.expenses_dc - row.income_dc), reference: dc(row.income_dc), evidence: `entrate ${d$(row.income_dc)}, uscite ${d$(row.expenses_dc)} d.c. nell'ultimo mese; tesoro ${d$(row.treasury_dc)}` })) }),
  'ECO-NEG': ctx => ({ series: perState(ctx, row => (row.treasury_dc === undefined ? null : { hit: row.treasury_dc < 0, value: dc(-row.treasury_dc), reference: 0, evidence: `tesoro ${d$(row.treasury_dc)} d.c.` })) }),
  'ECO-DEBT': (ctx, rule) => ({ series: perState(ctx, (row, prev) => {
    if (!('debt_dc' in row) || !(row.income_dc > 0)) return null;
    const years = row.debt_dc / (row.income_dc * 12);
    return { hit: Boolean(prev && 'debt_dc' in prev && row.debt_dc > prev.debt_dc && years >= rule.params.min_debt_years), value: years, reference: rule.params.min_debt_years, evidence: `debito ${d$(row.debt_dc)} d.c., ${years.toFixed(2)} anni di entrate${prev ? `; prima ${d$(prev.debt_dc)}` : ''}` };
  }) }),
  'ECO-INT': (ctx, rule) => ({ series: perState(ctx, row => (!('interest_dc_month' in row) || !(row.income_dc > 0) ? null : { hit: row.interest_dc_month / row.income_dc >= rule.params.min_share, value: row.interest_dc_month / row.income_dc, reference: rule.params.min_share, evidence: `interessi ${d$(row.interest_dc_month)} su entrate ${d$(row.income_dc)} d.c. al mese` })) }),
  'ECO-BANK': ctx => ({ series: perState(ctx, (row, prev) => (prev ? { hit: row.bankruptcies > prev.bankruptcies, value: row.bankruptcies - prev.bankruptcies, evidence: `bancarotte cumulate ${prev.bankruptcies} → ${row.bankruptcies}${row.credit_until ? `, credito sospeso fino al ${row.credit_until}` : ''}` } : null)) }),
  'ECO-LIQ': (ctx, rule) => {
    const p = rule.params;
    // Peers: states of the same fifth by development at the same date.
    const peerMedian = new Map();
    ctx.stateSnaps.forEach((s, i) => {
      const landed = s.states.filter(r => r.provinces > 0 && r.income_dc > 0).sort((a, b) => a.development - b.development);
      const size = Math.max(1, Math.ceil(landed.length / p.peer_groups));
      for (let g = 0; g < landed.length; g += size) {
        const group = landed.slice(g, g + size);
        const m = median(group.map(r => r.treasury_dc / r.income_dc));
        for (const r of group) peerMedian.set(`${i}|${r.tag}`, m);
      }
    });
    return { series: perState(ctx, (row, prev, snap, prevSnap, tag, i) => {
      if (!(row.income_dc > 0)) { note(ctx, 'ECO-LIQ', snap.date === ctx.startDate ? 'istantanea iniziale: nessun mese ancora chiuso, entrate non misurabili' : 'dato insufficiente: entrate nulle'); return null; }
      const months = row.treasury_dc / row.income_dc;
      if (months < p.high_months) return { hit: false, value: months };
      const grew = prev && prev.treasury_dc > 0 && row.treasury_dc >= prev.treasury_dc * (1 + p.growth);
      const spend = row.expenses_dc / row.income_dc;
      const peer = peerMedian.get(`${i}|${tag}`);
      if (!grew && spend >= p.low_spend) { note(ctx, 'ECO-LIQ', 'ricchezza giustificabile: tesoro alto senza crescita e con spesa normale'); return { hit: false, value: months }; }
      const classification = grew ? 'accumulo anomalo' : 'mancanza strutturale di spesa';
      return { hit: true, value: months, reference: p.high_months, classification, segment: classification, evidence: `${months.toFixed(0)} mesi di entrate (mediana dei pari per sviluppo ${peer === null ? 'n.d.' : peer.toFixed(0)}); spesa ${(spend * 100).toFixed(0)}% delle entrate${prev ? `; tesoro ${d$(prev.treasury_dc)} → ${d$(row.treasury_dc)} d.c.` : ''}` };
    }) };
  },
  'ECO-LIQ-W': (ctx, rule) => ({ series: [{ entity: 'mondo', observations: ctx.snaps.filter(s => s.economy_stock && s.economy_stock.treasury_in_months_of_income_median !== null).map(s => ({ date: s.date, hit: s.economy_stock.treasury_in_months_of_income_median >= rule.params.high_months, value: s.economy_stock.treasury_in_months_of_income_median, reference: rule.params.high_months, evidence: `mediana ${s.economy_stock.treasury_in_months_of_income_median.toFixed(0)} mesi; 90° percentile ${(s.economy_stock.treasury_in_months_of_income_p90 || 0).toFixed(0)}; tesori sommati ${Math.round(s.economy_stock.treasury_total_dc)} d.c.` })) }] }),
  'ECO-DEV': (ctx, rule) => ({ series: perState(ctx, (row, prev) => {
    if (!prev || !(prev.provinces > 0)) return null;
    if (row.provinces < prev.provinces) { note(ctx, 'ECO-DEV', 'esclusi: sviluppo perso con province perse'); return { hit: false }; }
    const months = row.income_dc > 0 ? row.treasury_dc / row.income_dc : null;
    const still = row.development <= prev.development && row.provinces === prev.provinces;
    if (still && (months === null || months < rule.params.min_resources_months)) { note(ctx, 'ECO-DEV', 'esclusi: fermi ma senza mezzi'); return { hit: false }; }
    // At the level where the 240-month rule stops every investment: the known cause (structural problem A), kept apart and Low.
    const atCap = row.development / row.provinces >= rule.params.cap_level - rule.params.cap_tolerance;
    if (still && atCap) note(ctx, 'ECO-DEV', 'fermi al livello del tetto della regola dei 240 mesi (criticità A, causa verificata)');
    return { hit: still, value: row.development, reference: prev.development, segment: atCap ? 'tetto' : 'sotto', classification: atCap ? 'al tetto della regola dei 240 mesi (criticità A)' : 'fermo sotto il tetto', severity: still && atCap ? rule.severity.at_cap : undefined, evidence: `sviluppo ${prev.development} → ${row.development}, ${row.provinces} province (media ${(row.development / row.provinces).toFixed(1)}), tesoro ${months === null ? 'n.d.' : months.toFixed(0)} mesi di entrate` };
  }) }),
  'ECO-DEV-W': (ctx, rule, cat) => {
    const p = rule.params;
    const ys = fullYears(ctx);
    if (!ys.length) return { episodes: [] };
    let last = null;
    for (const y of ys) if (field(y, 'economic.development_gained') >= p.min_gain) last = y.year;
    const end = ys[ys.length - 1].year;
    const still = last === null ? ys.length : end - last;
    const evidence = [`sviluppo del mondo ${ctx.start ? ctx.start.development : 'n.d.'} → ${ys[ys.length - 1].world.development}`, `ultimo anno con almeno ${p.min_gain} punti: ${last ?? 'nessuno'}`];
    const dist = ctx.save ? developmentInSave(ctx.save, p.cap_level) : null;
    if (dist) {
      evidence.push(`province possedute ${dist.owned}: a ${p.cap_level} ${dist.at_cap} (${(dist.at_cap / dist.owned * 100).toFixed(1)}%), sotto ${dist.below}, sopra ${dist.above}; senza proprietario ${dist.unowned}`);
      evidence.push('regioni con meno province a ' + p.cap_level + ': ' + dist.regions.slice(0, 5).map(r => `${r.region} ${r.at_cap}/${r.owned}`).join(', '));
    }
    // Every stretch of at least window_years without a year of min_gain: the first is the stop, the later ones say it lasts.
    const stretches = [];
    let open = null;
    for (const y of ys) {
      if (field(y, 'economic.development_gained') < p.min_gain) { open = open || { from: y.year, to: y.year }; open.to = y.year; }
      else { if (open) stretches.push(open); open = null; }
    }
    if (open) stretches.push(open);
    const long = stretches.filter(s => s.to - s.from + 1 >= p.window_years);
    const resumed = long.length ? ys.filter(y => y.year > long[0].to && field(y, 'economic.development_gained') >= p.min_gain).length : 0;
    if (long.length) evidence.push(`primo arresto dal ${long[0].from}; dopo, ${resumed} anni con almeno ${p.min_gain} punti`);
    ctx.structural = ctx.structural || {};
    ctx.structural.A = { first_stop_year: long.length ? long[0].from : null, last_year_with_gain: last, years_still: still, distribution: dist };
    if (ys.length < p.window_years) return { episodes: [limitation(rule, 'mondo', `corsa di ${ys.length} anni: troppo breve per un arresto di ${p.window_years} anni`, ctx.endDate)] };
    return { episodes: long.map(s => { const n = s.to - s.from + 1, ongoing = s.to === end; return eventEpisode(rule, cat, { entity: 'mondo', first: `${s.from}-01-01`, last: ongoing ? ctx.endDate : `${s.to}-12-31`, ongoing, observations: n, value: n, reference: p.window_years, confidence: n >= 2 * p.window_years ? 'high' : 'medium', description: `sviluppo fermo ${s.from}–${s.to}: ${n} anni senza un anno con ${p.min_gain} punti`, evidence: evidence.join('; ') }); }) };
  },
  'ECO-MKT': ctx => {
    // The snapshot before the first day has no trade yet: no month has been run, so it is not an observation of inactivity.
    const series = [...by(m => m.market, ((ctx.extra || {}).markets || []).filter(m => m.date > ctx.startDate))].map(([market, rows]) => ({ entity: `mercato:${market}`, observations: rows.map(m => { const t = sum(Object.values(m.goods || {}).map(v => v.traded || 0)); return { date: m.date, hit: t === 0, value: t }; }) }));
    return { series: series.filter(s => s.observations.some(o => o.hit)) };
  },
  'ECO-UNMET': (ctx, rule) => {
    const goods = new Set(ctx.years.flatMap(y => Object.keys(y.goods || {})));
    return { series: [...goods].sort().map(g => ({ entity: `merce:${g}`, observations: fullYears(ctx).filter(y => y.goods && y.goods[g] && y.goods[g].demand > 0).map(y => ({ date: `${y.year}-12-31`, hit: (y.goods[g].unmet || 0) / y.goods[g].demand >= rule.params.min_share, value: (y.goods[g].unmet || 0) / y.goods[g].demand, reference: rule.params.min_share, evidence: `${y.year}: domanda ${Math.round(y.goods[g].demand / 1000)}, mancata ${Math.round((y.goods[g].unmet || 0) / 1000)} unità del motore (${((y.goods[g].unmet || 0) / y.goods[g].demand * 100).toFixed(0)}%)` })) })) };
  },
  'ECO-CONC': (ctx, rule) => {
    const obs = [];
    let gini0 = null;
    for (const s of ctx.stateSnaps) {
      const t = s.states.filter(r => r.provinces > 0 && r.treasury_dc > 0).map(r => r.treasury_dc).sort((a, b) => b - a);
      if (!t.length) continue;
      const total = sum(t), top10 = sum(t.slice(0, 10)) / total, g = gini(t);
      if (gini0 === null) gini0 = g;
      ctx.series = ctx.series || {};
      (ctx.series.concentration = ctx.series.concentration || []).push({ date: s.date, top10_treasury_share: top10, treasury_gini: g });
      obs.push({ date: s.date, hit: top10 >= rule.params.top10_share || g - gini0 >= rule.params.gini_rise, value: top10, reference: rule.params.top10_share, evidence: `primi 10: ${(top10 * 100).toFixed(1)}% dei tesori; Gini ${g.toFixed(3)} (alla prima rilevazione ${gini0.toFixed(3)})` });
    }
    return { series: [{ entity: 'mondo', observations: obs }] };
  },
  'MIL-SUP': (ctx, rule) => ({ series: [{ entity: 'mondo', observations: fullYears(ctx).filter(y => y.logistics && y.logistics.army_months > 0).map(y => { const l = y.logistics; const s = l.army_months_short / l.army_months; return { date: `${y.year}-12-31`, hit: s >= rule.params.min_share, value: s, reference: rule.params.min_share, evidence: `${l.army_months_short} mesi-esercito a corto su ${l.army_months}; rifornimento ponderato ${l.men_months ? (l.supply_x_men / l.men_months / 10).toFixed(1) : 'n.d.'}%` }; }) }] }),
  'MIL-SUPA': (ctx, rule) => {
    const series = [...by(a => a.army, ((ctx.extra || {}).armies || []).filter(a => a.men > 0))].map(([army, rows]) => ({ entity: `esercito:${army}`, observations: rows.map(a => ({ date: a.date, hit: a.supply < rule.params.max_supply, value: a.supply / 10, reference: rule.params.max_supply / 10, segment: a.owner, evidence: `${a.owner}, ${a.men} uomini in ${a.province}, rifornimento ${(a.supply / 10).toFixed(1)}%, fatica ${(a.fatigue / 1000).toFixed(1)}` })) }));
    return { series: series.filter(s => s.observations.some(o => o.hit)) };
  },
  'MIL-HUN': (ctx, rule) => lossShare(ctx, rule, 'lost_hunger'),
  'MIL-CLI': (ctx, rule) => lossShare(ctx, rule, 'lost_climate'),
  'MIL-FAT': (ctx, rule) => ({ series: [{ entity: 'mondo', observations: fullYears(ctx).filter(y => y.logistics && y.logistics.men_months > 0).map(y => { const l = y.logistics; const s = (l.men_months_fatigue_over_50 || 0) / l.men_months; return { date: `${y.year}-12-31`, hit: s >= rule.params.min_share, value: s, reference: rule.params.min_share, evidence: `uomini-mese oltre 50 punti: ${(s * 100).toFixed(1)}%; fatica massima ${((l.fatigue_max || 0) / 1000).toFixed(1)}` }; }) }] }),
  'MIL-STUCK': (ctx, rule) => {
    const series = [];
    for (const [army, rows] of by(a => a.army, ((ctx.extra || {}).armies || []).filter(a => a.men > 0))) {
      const sorted = rows.sort((a, b) => (a.date < b.date ? -1 : 1));
      const observations = sorted.map((a, i) => {
        const p = sorted[i - 1];
        const stuck = Boolean(p && p.province === a.province && !a.moving && !p.moving && a.supply < rule.params.max_supply && p.supply < rule.params.max_supply && ctx.atWar(a.owner, p.date, p.date) && ctx.atWar(a.owner, a.date, a.date));
        return { date: a.date, hit: stuck, value: a.supply / 10, evidence: `${a.owner} in ${a.province} dal ${p ? p.date : a.date}, rifornimento ${(a.supply / 10).toFixed(1)}%` };
      });
      if (observations.some(o => o.hit)) series.push({ entity: `esercito:${army}`, observations });
    }
    return { series };
  },
  'MIL-DEC': (ctx, rule) => ({ series: perState(ctx, (row, prev, snap, prevSnap, tag) => {
    if (!prev) return null;
    const fall = prev.men >= rule.params.min_men && row.men <= prev.men * (1 - rule.params.min_fall);
    if (prev.men < rule.params.min_men && !(row.men < prev.men)) return { hit: false };
    return { hit: fall, value: prev.men ? 1 - row.men / prev.men : null, evidence: `uomini ${prev.men} → ${row.men}${ctx.wars ? (ctx.atWar(tag, prevSnap.date, snap.date) ? ', in guerra nel periodo' : ', in pace nel periodo') : ''}; province ${prev.provinces} → ${row.provinces}` };
  }) }),
  'MIL-ZERO': (ctx, rule) => ({ series: perState(ctx, (row, prev, snap, prevSnap, tag) => {
    if (!prev) return null;
    if (row.men === 0 && prev.men >= rule.params.min_men) {
      const war = ctx.atWar(tag, prevSnap.date, snap.date);
      if (!war) { note(ctx, 'MIL-ZERO', 'esclusi: smobilitazione in pace'); return { hit: false }; }
      return { hit: true, value: prev.men, evidence: `uomini ${prev.men} → 0, in guerra nel periodo` };
    }
    return { hit: false };
  }) }),
  'MIL-OCC': (ctx, rule) => {
    // Who holds what at each date; a holder that is the controller written in the scenario is the engine's ScenarioControl
    // (military_report.cpp, classify_control): a de facto control by design, not an occupation of war.
    const holderAt = ctx.stateSnaps.map(s => { const m = new Map(); for (const r of s.states) for (const p of r.held_not_owned || []) m.set(p, r.tag); return m; });
    const ownerAt = ctx.stateSnaps.map(s => { const o = new Map(Object.entries(ctx.scenario.provinces).map(([id, p]) => [id, p.owner || ''])); for (const e of ctx.events || []) { if (e.date > s.date) break; if (e.kind === 'province_owner') o.set(e.province, e.to); } return o; });
    return { series: perState(ctx, (row, prev, snap, prevSnap, tag, i) => {
      if (!('held_not_owned' in row)) return null;
      let war = 0, scenario = 0;
      for (const [p, h] of holderAt[i]) if (ownerAt[i].get(p) === tag) { if ((ctx.scenario.provinces[p] || {}).controller === h) scenario++; else war++; }
      const own = row.controlled - (row.held_not_owned || []).length;
      const lost = row.provinces - own;
      const large = row.provinces >= rule.params.large_state_provinces;
      const byWar = war / row.provinces >= rule.params.min_share || (lost - scenario) / row.provinces >= rule.params.min_share;
      if (!byWar && lost / row.provinces >= rule.params.min_share && scenario > 0) {
        note(ctx, 'MIL-OCC', 'controllo di fatto dello scenario (ScenarioControl): non un\'occupazione di guerra');
        return { hit: true, value: lost / row.provinces, segment: 'scenario', classification: 'controllo di fatto dello scenario, mai risolto', outcome: 'informational_warning', severity: rule.severity.scenario_control, evidence: `${scenario} province su ${row.provinces} tenute dal controllore indicato nello scenario` };
      }
      return { hit: byWar, value: lost / row.provinces, reference: rule.params.min_share, segment: 'guerra', bonus: large ? rule.severity.large_state_bonus : 0, classification: large ? 'impero che non controlla i propri territori' : 'territorio occupato', evidence: `${lost} province su ${row.provinces} controllate da altri${scenario ? `, di cui ${scenario} dal controllore dello scenario` : ''}` };
    }) };
  },
  'MIL-SPEND': (ctx, rule) => ({ series: [{ entity: 'mondo', observations: fullYears(ctx).filter(y => y.income_dc > 0).map(y => ({ date: `${y.year}-12-31`, hit: y.military_spending_dc / y.income_dc >= rule.params.min_share, value: y.military_spending_dc / y.income_dc, reference: rule.params.min_share })) }] }),
  'MIL-WAR-IDLE': (ctx, rule, cat) => {
    const wars = ((ctx.extra || {}).wars || []).filter(w => !w.ongoing);
    const idle = wars.filter(w => w.reason === 'idle' || w.detail === 'unarmed' || (w.men_a === 0 && w.men_b === 0));
    const out = idle.map(w => eventEpisode(rule, cat, { entity: `guerra:${w.id}`, first: w.start, last: w.end, value: w.duration_days, description: `${w.attacker} contro ${w.defender}: ${w.reason}${w.detail ? ' (' + w.detail + ')' : ''}`, evidence: `uomini alla fine ${w.men_a ?? 'n.d.'} e ${w.men_b ?? 'n.d.'}; battaglie ${(w.battles_won_a || 0) + (w.battles_won_b || 0)}; ${w.from_scenario ? 'dallo scenario' : 'iniziata nella corsa'}` }));
    if (wars.length && idle.length / wars.length >= rule.params.world_share) out.push(eventEpisode(rule, cat, { entity: 'mondo', first: ctx.startDate, last: ctx.endDate, ongoing: true, severity: rule.severity.world, observations: idle.length, value: idle.length / wars.length, confidence: 'confirmed', description: `${idle.length} guerre su ${wars.length} concluse senza capacità di combattere` }));
    return { episodes: out };
  },
  'MIL-WAR-LONG': (ctx, rule, cat) => {
    const p = rule.params;
    const out = [];
    const registry = ctx.caps.wars ? ctx.extra.wars : null;
    for (const w of registry || ctx.wars || []) {
      const ended = registry ? !w.ongoing : w.ended;
      const daysLong = ended ? w.duration_days : w.accrued_days;
      const years = (daysLong || 0) / 365.2425;
      if (years < p.min_years) continue;
      const a = registry ? w.attacker : w.a, b = registry ? w.defender : w.b;
      if (!registry) { out.push(eventEpisode(rule, cat, { entity: `guerra:${w.id}`, first: w.start, last: w.end || ctx.endDate, ongoing: !ended, value: years, confidence: 'low', description: `${a} contro ${b}: ${years.toFixed(1)} anni; battaglie e cessioni non registrate in questa corsa` })); continue; }
      const battles = (w.battles_won_a || 0) + (w.battles_won_b || 0);
      if (battles > p.max_battles || (w.ceded || 0) > 0) { note(ctx, 'MIL-WAR-LONG', 'guerre lunghe con battaglie o cessioni: non anomale'); out.push(eventEpisode(rule, cat, { entity: `guerra:${w.id}`, first: w.start, last: w.end || ctx.endDate, ongoing: !ended, value: years, severity: 0, outcome: 'historical_outcome', confidence: 'confirmed', description: `${a} contro ${b}: guerra lunga, ${years.toFixed(1)} anni, ${battles} battaglie, ${w.ceded || 0} province cedute` })); continue; }
      out.push(eventEpisode(rule, cat, { entity: `guerra:${w.id}`, first: w.start, last: w.end || ctx.endDate, ongoing: !ended, value: years, confidence: 'high', description: `${a} contro ${b}: ${years.toFixed(1)} anni con ${battles} battaglie e nessuna cessione`, evidence: `esito ${w.reason || 'in corso'}; perdite ${w.losses_a ?? 'n.d.'} e ${w.losses_b ?? 'n.d.'}` }));
    }
    return { episodes: out };
  },
  'MIL-SIEGE-AB': (ctx, rule, cat) => {
    const sieges = (ctx.extra || {}).sieges || [];
    for (const s of sieges) if (!s.ongoing) note(ctx, 'MIL-SIEGE-AB', `esito ${s.outcome}`);
    return { episodes: [...by(s => `${s.besieger}|${s.province}`, sieges.filter(s => s.outcome === 'abandoned'))].filter(([, l]) => l.length >= rule.params.min_repeats).map(([k, l]) => eventEpisode(rule, cat, { entity: `assedio:${k}`, first: l[0].start, last: l[l.length - 1].end, observations: l.length, value: l.length, description: `${l[0].besieger} abbandona ${l.length} volte l'assedio di ${l[0].province}` })) };
  },
  'MIL-SIEGE-STALL': (ctx, rule, cat) => ({ episodes: ((ctx.extra || {}).sieges || []).filter(s => s.days >= rule.params.min_days && s.progress_max <= rule.params.max_progress).map(s => eventEpisode(rule, cat, { entity: `assedio:${s.besieger}|${s.province}`, first: s.start, last: s.end || ctx.endDate, ongoing: s.ongoing, value: s.days, description: `${s.besieger} assedia ${s.province} per ${s.days} giorni senza superare il ${(s.progress_max / 10).toFixed(0)}%`, evidence: `esito ${s.outcome || 'in corso'}; guarnigione ${s.garrison_start} → ${s.garrison_end ?? 'n.d.'} su ${s.garrison_full}` })) }),
  'MIL-NOTGT': (ctx, rule) => ({ series: [{ entity: 'mondo', observations: ctx.snaps.filter(s => s.ai).map(s => { const months = Object.entries(s.ai).filter(([k]) => k.startsWith('war_army_months:')); const total = sum(months.map(([, v]) => v)); const no = s.ai['war_army_months:no_target_within_reach'] || 0; return total ? { date: s.date, hit: no / total >= rule.params.min_share, value: no / total, reference: rule.params.min_share, evidence: `${no} mesi-esercito senza bersaglio raggiungibile su ${total}` } : null; }).filter(Boolean) }] }),
  'POL-VAC': (ctx, rule) => {
    let never = 0;
    const series = [];
    for (const [tag, rows] of ctx.rowAt) {
      let had = false;
      const observations = [];
      rows.forEach((row, i) => {
        if (!row || !(row.provinces > 0) || !('ruler' in row)) return;
        if (row.ruler) had = true;
        observations.push({ date: ctx.stateSnaps[i].date, hit: had && !row.ruler, evidence: `ultimo sovrano registrato prima della data; erede ${row.heir || 'nessuno'}` });
      });
      if (!had && observations.length) never++;
      if (observations.some(o => o.hit)) series.push({ entity: tag, observations });
    }
    const vacant = ((ctx.extra || {}).reigns || []).filter(r => r.how_ended === 'vacant').length;
    const out = { series, episodes: [] };
    if (never) { note(ctx, 'POL-VAC', 'Stati senza sovrano fin dallo scenario: non una crisi', never); out.episodes.push(limitation(rule, 'scenario', `${never} Stati con terre senza alcun sovrano registrato in tutta la corsa: lo scenario non ha i loro dati di corte`, ctx.endDate)); }
    if (vacant) note(ctx, 'POL-VAC', 'regni finiti con il trono vacante', vacant);
    return out;
  },
  'POL-REG': ctx => ({ series: perState(ctx, row => ('regency' in row || 'ruler' in row ? { hit: row.regency === true, segment: row.ruler, evidence: `sovrano ${row.ruler_name || row.ruler}` } : null)) }),
  'POL-CON': (ctx, rule) => ({ series: perState(ctx, row => ('ruler' in row ? { hit: Boolean(row.contest), segment: row.contest ? row.contest.claimant : null, bonus: row.contest && row.contest.civil_war ? rule.severity.civil_war_bonus : 0, value: row.contest ? row.contest.support : null, evidence: row.contest ? `pretendente ${row.contest.claimant}, sostenuto da ${row.contest.backer || 'nessuno'}, sostegno ${row.contest.support}${row.contest.civil_war ? ', in guerra civile' : ''}` : '' } : null)) }),
  'POL-CAP': ctx => ({ series: perState(ctx, row => ('ruler_captive' in row ? { hit: row.ruler_captive === true, segment: row.ruler, evidence: `sovrano ${row.ruler_name || row.ruler}` } : null)) }),
  'POL-TURN': (ctx, rule, cat) => {
    const out = [];
    const p = rule.params;
    for (const [tag, list] of by(r => r.tag, ((ctx.extra || {}).reigns || []).filter(r => !r.ongoing && r.end))) {
      const ends = list.map(r => r.end).sort();
      let streak = null;
      for (let i = 0; i < ends.length; i++) {
        const inWindow = ends.filter(e => e <= ends[i] && yearsBetween(e, ends[i]) <= p.window_years);
        if (inWindow.length >= p.min_reigns) { if (!streak) streak = { first: inWindow[0], last: ends[i], n: inWindow.length }; else { streak.last = ends[i]; streak.n = Math.max(streak.n, inWindow.length); } }
        else if (streak) { out.push(streak); streak = null; }
      }
      if (streak) out.push(streak);
      for (const s of out.filter(s => !s.tag)) s.tag = tag;
    }
    return { episodes: out.map(s => eventEpisode(rule, cat, { entity: s.tag, first: s.first, last: s.last, observations: s.n, value: s.n, description: `${s.n} regni finiti in ${p.window_years} anni` })) };
  },
  'POL-SUCC': (ctx, rule, cat) => {
    const issues = [];
    const reigns = (ctx.extra || {}).reigns || [];
    const byRuler = new Map(reigns.map(r => [`${r.tag}|${r.ruler}`, r]));
    for (const r of reigns) {
      if (r.successor && r.successor === r.ruler) issues.push({ certain: true, text: `${r.tag}: ${r.ruler} succede a se stesso` });
      if (r.how_ended === 'death' && !r.death) issues.push({ certain: false, text: `${r.tag}: regno di ${r.ruler} finito per morte senza data di morte` });
      if (typeof r.age_at_end === 'number' && (r.age_at_end < 0 || r.age_at_end > rule.params.max_age)) issues.push({ certain: false, text: `${r.tag}: ${r.name || r.ruler} a ${r.age_at_end.toFixed(1)} anni alla fine del regno (nascita ${r.birth_estimated ? 'stimata' : 'documentata'})` });
      if (r.successor && !r.ongoing) { const next = byRuler.get(`${r.tag}|${r.successor}`); if (next && next.start_known && next.start < r.end) issues.push({ certain: true, text: `${r.tag}: il regno di ${r.successor} inizia il ${next.start}, prima della fine del predecessore (${r.end})` }); }
    }
    for (const [, list] of by(r => r.tag, reigns.filter(r => r.start_known))) {
      const s = list.sort((a, b) => (a.start < b.start ? -1 : 1));
      for (let i = 1; i < s.length; i++) if (s[i - 1].end && s[i].start < s[i - 1].end) issues.push({ certain: true, text: `${s[i].tag}: regni ${s[i - 1].ruler} e ${s[i].ruler} sovrapposti` });
    }
    ctx.checked['POL-SUCC'] = `${reigns.length} regni`;
    return { episodes: [...by(i => i.certain, issues)].map(([certain, list]) => eventEpisode(rule, cat, { entity: 'reigns', first: ctx.startDate, last: ctx.endDate, observations: list.length, value: list.length, severity: certain ? rule.severity.base : rule.severity.doubtful, outcome: certain ? 'invariant_violation' : 'informational_warning', confidence: certain ? 'confirmed' : 'medium', description: `${list.length} successioni ${certain ? 'incoerenti' : 'dubbie'}`, evidence: list.slice(0, 5).map(i => i.text).join('; ') })) };
  },
  'POL-DYN': (ctx, rule, cat) => {
    const reigns = (ctx.extra || {}).reigns || [];
    const byRuler = new Map(reigns.map(r => [`${r.tag}|${r.ruler}`, r]));
    const out = [];
    for (const r of reigns) {
      if (r.ongoing || !r.successor) continue;
      const next = byRuler.get(`${r.tag}|${r.successor}`);
      if (next && r.dynasty && next.dynasty && next.dynasty !== r.dynasty) out.push(eventEpisode(rule, cat, { entity: r.tag, first: r.end, description: `${r.name || r.ruler} (${r.dynasty}) → ${next.name || next.ruler} (${next.dynasty})`, evidence: r.successor_was_claimant ? 'il successore era il pretendente' : r.successor_was_heir ? 'il successore era l\'erede' : '' }));
    }
    return { episodes: out };
  },
  'POL-CIV': ctx => {
    // Who: the civil wars in force at the end, rebuilt from the scenario and the events, when the run has the events.
    const who = ctx.events ? R().relationsAt(ctx, ctx.endDate).filter(r => r.type === 'civil_war').map(r => `${r.a} dal ${r.since === 'scenario' ? 'scenario' : r.since}`).join(', ') : 'non ricostruibile senza eventi';
    return { series: [{ entity: 'mondo', observations: fullYears(ctx).filter(y => y.world && y.world.relations).map(y => ({ date: `${y.year}-12-31`, hit: (y.world.relations.civil_war || 0) > 0, value: y.world.relations.civil_war || 0, evidence: `${y.year}: ${y.world.relations.civil_war || 0} guerre civili in corso a fine anno; contese aperte ${y.contests ?? 'n.d.'}; in vigore alla fine della corsa: ${who || 'nessuna'}` })) }] };
  },
  'POL-CAPLOST': (ctx, rule, cat) => {
    const capital = new Map(ctx.scenario.nations.map(n => [n.tag, n.capital || '']));
    const out = [];
    for (const e of ctx.events || []) {
      if (e.kind === 'capital_changed') capital.set(e.tag, e.to);
      if (e.kind === 'province_owner' && e.from && capital.get(e.from) === e.province) out.push(eventEpisode(rule, cat, { entity: e.from, first: e.date, description: `${e.from} perde la capitale ${e.province} a favore di ${e.to || 'nessuno'}` }));
    }
    return { episodes: out };
  },
  'POL-FRAG': (ctx, rule) => {
    const obs = [];
    const ys = fullYears(ctx);
    for (let i = 0; i < ys.length; i += 10) {
      const slice = ys.slice(i, i + 10);
      const k = { separated: sum(slice.map(y => field(y, 'political.subordinates_separated'))), states_new: sum(slice.map(y => field(y, 'territorial.states_new'))), revolutions: sum(slice.map(y => field(y, 'political.revolution'))), coups: sum(slice.map(y => field(y, 'political.coup'))) };
      const n = sum(Object.values(k));
      obs.push({ date: `${slice[slice.length - 1].year}-12-31`, hit: n >= rule.params.min_events, value: n, evidence: `sudditi separati ${k.separated}, Stati nuovi ${k.states_new}, rivoluzioni ${k.revolutions}, colpi di Stato ${k.coups} in ${slice[0].year}–${slice[slice.length - 1].year}` });
    }
    return { series: [{ entity: 'mondo', observations: obs }] };
  },
  'POL-ALL': (ctx, rule, cat) => {
    const alliances = R14().alliancesOf(ctx, R().toSerial);
    const reigns = ((ctx.extra || {}).reigns || []).filter(r => !r.ongoing && r.end);
    const out = [];
    for (const a of alliances) {
      const years = (a.end ? a.duration_days : a.accrued_days) / 365.2425;
      if (years < rule.params.min_years) continue;
      const until = a.end || ctx.endDate;
      const generations = ctx.caps.reigns ? reigns.filter(r => (r.tag === a.a || r.tag === a.b) && r.end >= a.start && r.end <= until).length : null;
      const e = eventEpisode(rule, cat, { entity: `alleanza:${a.a}|${a.b}`, first: a.start, last: until, ongoing: !a.end, value: years, description: `${a.a} e ${a.b} alleati da ${years.toFixed(0)} anni${a.from_scenario ? ' (dallo scenario: in realtà da prima)' : ''}`, evidence: generations === null ? 'regni non registrati in questa corsa' : `${generations} regni finiti dei due Stati durante l'alleanza` });
      if (generations !== null && generations >= rule.severity.generations_bonus_from) e.severity = Math.min(4, e.severity + 1);
      out.push(e);
    }
    return { episodes: out };
  },
  'POL-ALL-W': (ctx, rule, cat) => {
    const alliances = R14().alliancesOf(ctx, R().toSerial);
    const ended = alliances.filter(a => a.end).length;
    const span = yearsBetween(ctx.startDate, ctx.endDate);
    ctx.structural = ctx.structural || {};
    ctx.structural.D = Object.assign(ctx.structural.D || {}, { alliances: alliances.length, alliances_ended: ended, years: span });
    if (span < rule.params.min_years) return { episodes: [limitation(rule, 'mondo', `corsa di ${span.toFixed(0)} anni: troppo breve per dire che le alleanze non finiscono mai (${ended} finite su ${alliances.length})`, ctx.endDate)] };
    if (ended > 0 || alliances.length < rule.params.min_alliances) return { episodes: [] };
    return { episodes: [eventEpisode(rule, cat, { entity: 'mondo', first: ctx.startDate, last: ctx.endDate, ongoing: true, observations: Math.floor(span / 10), value: alliances.length, confidence: span >= 100 ? 'high' : 'medium', description: `nessuna delle ${alliances.length} alleanze finisce in ${span.toFixed(0)} anni` })] };
  },
  'POL-BLOCK': (ctx, rule, cat) => {
    const ai = ctx.snaps.filter(s => s.ai && s.period);
    const perYear = s => (s.ai["war_gate:refused:c'è"] || 0) / Math.max(1, s.period.years.length);
    if (ai.length < 2) return { episodes: [limitation(rule, 'mondo', 'meno di due decenni di contatori dell\'IA', ctx.endDate)] };
    const first = perYear(ai[0]), last = perYear(ai[ai.length - 1]);
    const r = ratio(last, first);
    ctx.structural = ctx.structural || {};
    ctx.structural.D = Object.assign(ctx.structural.D || {}, { refusals_first_per_year: first, refusals_last_per_year: last, refusals_ratio: r });
    if (r === null || r < rule.params.min_ratio) return { episodes: [] };
    return { episodes: [eventEpisode(rule, cat, { entity: 'mondo', first: ai[0].date, last: ai[ai.length - 1].date, ongoing: true, observations: ai.length, value: r, confidence: ai.length >= 5 ? 'high' : 'medium', description: `rifiuti di guerra per un legame ×${r.toFixed(1)} tra il primo e l'ultimo decennio`, evidence: `${first.toFixed(0)} → ${last.toFixed(0)} all'anno; bersagli trovati ${ai[0].ai['war_gate:had_a_target'] || 0} → ${ai[ai.length - 1].ai['war_gate:had_a_target'] || 0}; guerre dichiarate ${ai[0].ai['war_gate:declared'] || 0} → ${ai[ai.length - 1].ai['war_gate:declared'] || 0}` })] };
  },
  'POL-SUB': (ctx, rule, cat) => {
    const p = rule.params;
    const out = [];
    const rels = R().relationsAt(ctx, ctx.endDate).filter(r => p.types.includes(r.type));
    for (const r of rels) {
      const since = /^\d{4}-\d{2}-\d{2}$/.test(r.since) && r.since > ctx.startDate ? r.since : ctx.startDate;
      const years = yearsBetween(since, ctx.endDate);
      if (years >= p.min_years) out.push(eventEpisode(rule, cat, { entity: `legame:${r.type}|${r.a}|${r.b}`, first: since, last: ctx.endDate, ongoing: true, value: years, description: `${r.a} soggetto di ${r.b} (${r.type}) da ${years.toFixed(0)} anni nella corsa` }));
    }
    const looked = sum(ctx.snaps.filter(s => s.ai).map(s => s.ai['independence:looked'] || 0)), weak = sum(ctx.snaps.filter(s => s.ai).map(s => s.ai['independence:too_weak'] || 0));
    const separated = sum(ctx.years.map(y => field(y, 'political.subordinates_separated')));
    if (looked && weak / looked >= p.world_share) out.push(eventEpisode(rule, cat, { entity: 'mondo', first: ctx.startDate, last: ctx.endDate, ongoing: true, severity: rule.severity.world, observations: ctx.snaps.filter(s => s.ai).length, value: weak / looked, confidence: 'high', description: `${separated} sudditi separati in ${yearsBetween(ctx.startDate, ctx.endDate).toFixed(0)} anni; ${(weak / looked * 100).toFixed(1)}% delle valutazioni d'indipendenza «troppo deboli»`, evidence: `${weak} su ${looked}; ${rels.length} legami di dipendenza alla fine` }));
    return { episodes: out };
  },
  'GEO-TERR': (ctx, rule) => {
    const p = rule.params;
    const ys = fullYears(ctx);
    const obs = [];
    for (let i = 0; i + p.window_years <= ys.length; i += 10) {
      const w = ys.slice(i, i + p.window_years);
      const owners = sum(w.map(y => field(y, 'territorial.owner_changes'))), wars = sum(w.map(y => field(y, 'military.wars_started')));
      const quiet = owners <= p.max_changes;
      const anomaly = quiet && wars >= p.min_wars;
      if (quiet && !anomaly) note(ctx, 'GEO-TERR', 'finestre di equilibrio: pochi cambi e poche guerre');
      obs.push({ date: `${w[w.length - 1].year}-12-31`, hit: quiet, value: owners, reference: p.max_changes, segment: anomaly ? 'guerre senza effetto' : 'equilibrio', classification: anomaly ? 'guerre senza effetto territoriale' : 'equilibrio senza guerre', outcome: anomaly ? 'strategic_anomaly' : 'historical_outcome', severity: anomaly ? undefined : 0, evidence: `${w[0].year}–${w[w.length - 1].year}: ${owners} cambi di proprietario, ${wars} guerre iniziate` });
    }
    if (!obs.length) return { episodes: [limitation(rule, 'mondo', `corsa di ${ys.length} anni: serve una finestra di ${p.window_years}`, ctx.endDate)] };
    return { series: [{ entity: 'mondo', observations: obs }] };
  },
  'GEO-CLAUSE': (ctx, rule, cat) => {
    const wars = ((ctx.extra || {}).wars || []).filter(w => !w.ongoing);
    const counts = {};
    for (const w of wars) for (const c of (w.clauses || '').split(' ').filter(Boolean)) { const k = c.split(':')[0]; counts[k] = (counts[k] || 0) + 1; }
    const unused = rule.params.known_clauses.filter(k => !counts[k]);
    const withGoal = ((ctx.extra || {}).wars || []).filter(w => w.goal);
    const vass = withGoal.filter(w => w.goal === 'vassalize').length;
    const share = withGoal.length ? vass / withGoal.length : null;
    ctx.structural = ctx.structural || {};
    ctx.structural.C = Object.assign(ctx.structural.C || {}, { clauses: counts, annex: counts.annex || 0, vassalize_goal_share: share });
    const out = [eventEpisode(rule, cat, { entity: 'mondo', first: ctx.startDate, last: ctx.endDate, severity: 0, outcome: 'informational_warning', confidence: 'confirmed', description: `clausole usate: ${Object.entries(counts).sort((a, b) => b[1] - a[1]).map(([k, v]) => `${k} ${v}`).join(', ') || 'nessuna'}; mai usate: ${unused.join(', ') || 'nessuna'}` })];
    if (share !== null && share >= rule.params.vassalize_share) out.push(eventEpisode(rule, cat, { entity: 'mondo', first: ctx.startDate, last: ctx.endDate, ongoing: true, value: share, confidence: withGoal.length >= 30 ? 'high' : 'medium', description: `preferenza per i vassallaggi: ${vass} guerre su ${withGoal.length} con obiettivo vassalize (${(share * 100).toFixed(0)}%); annessioni ${counts.annex || 0}` }));
    return { episodes: out };
  },
  'GEO-SNOW': (ctx, rule) => {
    const p = rule.params;
    const obs = [];
    let first = null, firstIndependent = null;
    for (const s of ctx.stateSnaps) {
      const landed = s.states.filter(r => r.provinces > 0);
      const total = sum(landed.map(r => r.provinces));
      if (!total) continue;
      const top = [...landed].sort((a, b) => b.provinces - a.provinces || (a.tag < b.tag ? -1 : 1))[0];
      const share = top.provinces / total;
      const hhi = sum(landed.map(r => (r.provinces / total) ** 2));
      const menTotal = sum(landed.map(r => r.men)), incomeTotal = sum(landed.map(r => r.income_dc || 0));
      const menShare = menTotal ? Math.max(...landed.map(r => r.men)) / menTotal : null, incomeShare = incomeTotal ? Math.max(...landed.map(r => r.income_dc || 0)) / incomeTotal : null;
      const area = s.deep && s.deep.territory && s.deep.territory.top_area[0] ? s.deep.territory.top_area[0].km2 / s.deep.territory.world_owned_km2 : null;
      const devs = landed.map(r => r.development).sort((a, b) => b - a);
      const independent = s.world && s.world.independent !== undefined ? s.world.independent : null;
      if (first === null) { first = share; firstIndependent = independent; }
      const growth = share / first;
      ctx.series = ctx.series || {};
      (ctx.series.power = ctx.series.power || []).push({ date: s.date, top: top.tag, top_province_share: share, hhi_provinces: hhi, top_area_share: area, top_men_share: menShare, top_income_share: incomeShare, top1_to_top2_development: devs[1] ? devs[0] / devs[1] : null, independent, states_with_land: landed.length });
      const fallIndependent = independent !== null && firstIndependent ? 1 - independent / firstIndependent : null;
      let cls = null;
      if (share >= p.share && growth >= p.growth) cls = 'concentrazione potenzialmente patologica';
      else if (fallIndependent !== null && fallIndependent >= p.independent_fall) cls = 'Stati indipendenti in forte calo';
      else if (share >= p.share) cls = 'predominio sostenibile';
      else if (growth >= p.growth) cls = 'crescita legittima';
      const anomaly = cls === 'concentrazione potenzialmente patologica' || cls === 'Stati indipendenti in forte calo';
      obs.push({ date: s.date, hit: Boolean(cls), value: share, reference: p.share, segment: cls, classification: cls, outcome: anomaly ? 'strategic_anomaly' : 'historical_outcome', severity: anomaly ? undefined : 0, evidence: `primo Stato ${top.tag} con ${top.provinces} province su ${total} (${(share * 100).toFixed(1)}%, ×${growth.toFixed(2)} dalla prima rilevazione); HHI ${hhi.toFixed(4)}; Stati indipendenti ${independent ?? 'n.d.'}` });
    }
    return { series: [{ entity: 'mondo', observations: obs }] };
  },
  'GEO-GONE': (ctx, rule, cat) => {
    const obs = [];
    const episodes = [];
    const classes = new Map(ctx.economicClasses.map(c => [`${c.date}|${c.tag}`, c.cls]));
    for (let i = 1; i < ctx.stateSnaps.length; i++) {
      const before = ctx.stateSnaps[i - 1].states.filter(r => r.provinces > 0).map(r => r.tag);
      const now = new Set(ctx.stateSnaps[i].states.filter(r => r.provinces > 0).map(r => r.tag));
      const gone = before.filter(t => !now.has(t));
      for (const t of gone) {
        const collapsed = classes.get(`${ctx.stateSnaps[i].date}|${t}`) === 'collapsed';
        episodes.push(eventEpisode(rule, cat, { entity: t, first: ctx.stateSnaps[i - 1].date, last: ctx.stateSnaps[i].date, severity: collapsed ? 3 : 0, outcome: collapsed ? 'economic_distress' : 'historical_outcome', confidence: 'confirmed', classification: collapsed ? 'collasso' : 'scomparsa', description: `${t} perde tutte le terre${collapsed ? ' dopo una crisi economica (Collapsed)' : ': annessione o conquista, non un collasso economico'}` }));
      }
      obs.push({ date: ctx.stateSnaps[i].date, hit: before.length > 0 && gone.length / before.length >= rule.params.share, value: before.length ? gone.length / before.length : null, reference: rule.params.share, evidence: `${gone.length} Stati scomparsi su ${before.length}` });
    }
    return { series: [{ entity: 'mondo', observations: obs }], episodes };
  },
  'GEO-INACT': (ctx, rule) => inactivity(ctx, rule, null),
  'GEO-POWER': (ctx, rule) => inactivity(ctx, rule, rule.params.top_n),
  'GEO-STASIS': (ctx, rule, cat) => {
    const st = ctx.stasisRuns.configured;
    const out = st.stretches.map(s => {
      const support = ctx.stasisRuns.variants.filter(v => v.stretches.some(x => x.from <= s.to && x.to >= s.from)).length / ctx.stasisRuns.variants.length;
      return eventEpisode(rule, cat, { entity: 'mondo', first: `${s.from}-01-01`, last: `${s.to}-12-31`, ongoing: s.to >= fullYears(ctx).slice(-1)[0].year, observations: s.to - s.from + 1, value: s.to - s.from + 1, confidence: support >= 2 / 3 ? 'high' : support >= 1 / 3 ? 'medium' : 'low', description: `stasi ${s.from}–${s.to} secondo configs/stasis.json`, evidence: `presente in ${(support * 100).toFixed(0)}% delle ${ctx.stasisRuns.variants.length} varianti delle soglie` });
    });
    if (!out.length) {
      const hit = ctx.stasisRuns.variants.filter(v => v.stretches.length);
      if (hit.length) out.push(eventEpisode(rule, cat, { entity: 'mondo', first: `${Math.min(...hit.map(v => v.stretches[0].from))}-01-01`, last: ctx.endDate, severity: 1, outcome: 'informational_warning', confidence: 'low', description: `nessuna stasi con la definizione configurata; stasi in ${hit.length} varianti delle soglie su ${ctx.stasisRuns.variants.length}`, evidence: hit.slice(0, 4).map(v => `${v.label}: dal ${v.stretches[0].from}`).join('; ') }));
    }
    return { episodes: out };
  },
  'GEO-SECTOR': (ctx, rule, cat) => {
    const s = ctx.stasisRuns.sector;
    const world = ctx.stasisRuns.configured.stretches;
    return { episodes: s.stretches.filter(x => !world.some(w => w.from <= x.from && w.to >= x.to)).map(x => {
      const counts = {};
      for (const y of s.flagged.filter(f => f.year >= x.from && f.year <= x.to)) for (const c of y.quiet) counts[c] = (counts[c] || 0) + 1;
      const quiet = Object.entries(counts).filter(([, n]) => n >= (x.to - x.from + 1) / 2).map(([c]) => c);
      return eventEpisode(rule, cat, { entity: 'mondo', first: `${x.from}-01-01`, last: `${x.to}-12-31`, ongoing: x.to >= fullYears(ctx).slice(-1)[0].year, observations: x.to - x.from + 1, value: x.to - x.from + 1, confidence: x.to - x.from + 1 >= 2 * ctx.catalog.stasis.window_years ? 'high' : 'medium', classification: quiet.join('+'), description: `stasi settoriale ${x.from}–${x.to}: quiete ${quiet.join(', ')}`, evidence: Object.entries(counts).map(([c, n]) => `${c} ${n} anni`).join(', ') });
    }) };
  },
  'GEO-PEACE': (ctx, rule, cat) => {
    const f = ctx.stasisRuns.configured.flagged;
    const out = [];
    let run = null;
    const close = () => { if (run && run.to - run.from + 1 >= rule.params.window_years) out.push(eventEpisode(rule, cat, { entity: 'mondo', first: `${run.from}-01-01`, last: `${run.to}-12-31`, observations: run.to - run.from + 1, confidence: 'high', description: `${run.from}–${run.to}: la categoria militare è quieta, le altre no: un mondo in pace, non fermo` })); run = null; };
    for (const y of f) {
      const peace = y.quiet.includes('military') && CATEGORIES.filter(c => c !== 'military' && !y.quiet.includes(c)).length >= rule.params.min_active;
      if (peace) run = run ? { from: run.from, to: y.year } : { from: y.year, to: y.year }; else close();
    }
    close();
    return { episodes: out };
  },
  'GEO-TREND': (ctx, rule, cat) => {
    const p = rule.params;
    const ys = fullYears(ctx);
    if (ys.length < p.window_years + p.baseline_years) return { episodes: [limitation(rule, 'mondo', `corsa di ${ys.length} anni: servono ${p.window_years + p.baseline_years} anni`, ctx.endDate)] };
    const st = ctx.catalog.stasis;
    const m = (y, c) => sum(st.measures[c].fields.map(f => field(y, f)));
    const ratios = Object.fromEntries(CATEGORIES.map(c => { const b = median(ys.slice(0, p.baseline_years).map(y => m(y, c))); const l = median(ys.slice(-p.window_years).map(y => m(y, c))); return [c, b ? l / b : null]; }));
    const low = CATEGORIES.filter(c => ratios[c] !== null && ratios[c] < p.max_ratio);
    ctx.series = ctx.series || {};
    ctx.series.trend = ratios;
    if (low.length < p.min_categories) return { episodes: [] };
    return { episodes: [eventEpisode(rule, cat, { entity: 'mondo', first: `${ys[ys.length - p.window_years].year}-01-01`, last: ctx.endDate, ongoing: true, value: low.length, confidence: 'medium', description: `${low.length} categorie sotto il ${p.max_ratio * 100}% della propria mediana iniziale: ${low.join(', ')}`, evidence: CATEGORIES.map(c => `${c} ${ratios[c] === null ? 'n.d.' : (ratios[c] * 100).toFixed(0) + '%'}`).join(', ') })] };
  },
};

function lossShare(ctx, rule, key) {
  const obs = [];
  let before = ctx.start ? ctx.start.men : null;
  for (const y of ctx.years) {
    if (!y.partial && before) {
      const lost = field(y, `military.${key}`);
      obs.push({ date: `${y.year}-12-31`, hit: lost / before >= rule.params.min_share, value: lost / before, reference: rule.params.min_share, evidence: `${lost} uomini persi su ${before} a inizio anno; in battaglia ${field(y, 'military.lost_battle')}` });
    }
    before = y.world ? y.world.men : null;
  }
  return { series: [{ entity: 'mondo', observations: obs }] };
}

function gini(values) {
  const v = [...values].sort((a, b) => a - b), n = v.length, total = sum(v);
  if (!n || !total) return 0;
  let acc = 0;
  v.forEach((x, i) => { acc += (2 * (i + 1) - n - 1) * x; });
  return acc / (n * total);
}

// A state that did nothing for a whole period; "lack of opportunity" when it is subordinate or has no money.
function inactivity(ctx, rule, topN) {
  const p = rule.params;
  if (!ctx.events) return { episodes: [] };
  const active = ctx.stateSnaps.map(() => new Set());
  for (const e of ctx.events) {
    const i = ctx.stateSnaps.findIndex(s => s.date >= e.date);
    if (i < 0) continue;
    for (const k of ['a', 'b', 'tag', 'from', 'to']) if (e[k]) active[i].add(e[k]);
  }
  const ranks = ctx.stateSnaps.map(s => new Map([...s.states].filter(r => r.provinces > 0).sort((a, b) => b.development - a.development || (a.tag < b.tag ? -1 : 1)).map((r, i) => [r.tag, i + 1])));
  return { series: perState(ctx, (row, prev, snap, prevSnap, tag, i) => {
    if (!prev || !(prev.provinces > 0)) return null;
    if (topN && ranks[i].get(tag) > topN) return null;
    const menSame = prev.men === row.men || Math.abs(row.men - prev.men) <= p.men_tolerance * Math.max(prev.men, 1);
    const idle = row.development === prev.development && row.provinces === prev.provinces && menSame && !active[i].has(tag) && !ctx.atWar(tag, prevSnap.date, snap.date);
    if (!idle) return { hit: false };
    const months = row.income_dc > 0 ? row.treasury_dc / row.income_dc : 0;
    const subordinate = (row.subordinate_to || []).length > 0;
    const opportunity = subordinate || months < p.means_months;
    if (opportunity) note(ctx, rule.id, subordinate ? 'mancanza di opportunità: Stato subordinato' : 'mancanza di opportunità: senza mezzi');
    return { hit: true, segment: opportunity ? 'opportunità' : 'decisione', classification: opportunity ? 'mancanza di opportunità' : 'inattività decisionale', outcome: opportunity ? 'historical_outcome' : undefined, severity: opportunity ? 0 : undefined, value: months, evidence: `nel periodo ${prevSnap.date}–${snap.date}: sviluppo ${row.development}, uomini ${prev.men} → ${row.men}, nessuna guerra, nessun legame, nessun cambio di province; tesoro ${months.toFixed(0)} mesi${subordinate ? '; subordinato a ' + row.subordinate_to.join(', ') : ''}${topN ? `; ${ranks[i].get(tag)}° per sviluppo` : ''}` };
  }) };
}

// --- integrity of a save -------------------------------------------------------------------------------------------------
function saveIntegrity(state) {
  const errors = [], warnings = [];
  const err = (what, text) => errors.push({ what, text }), warn = (what, text) => warnings.push({ what, text });
  const nations = new Set(Object.keys(state.nations || {}));
  const provinces = new Set(Object.keys(state.provinces || {}));
  const characters = new Map((state.characters || []).map(c => [c.id, c]));
  const dynasties = new Set((state.dynasties || []).map(d => d.id));
  const today = state.today;
  for (const [id, p] of Object.entries(state.provinces || {})) {
    if (p.owner && !nations.has(p.owner)) err('provincia con proprietario inesistente', `${id}: ${p.owner}`);
    if (p.controller && !nations.has(p.controller)) err('provincia con controllore inesistente', `${id}: ${p.controller}`);
  }
  const seen = new Set();
  for (const r of state.relations || []) {
    if (!nations.has(r.a) || !nations.has(r.b)) err('relazione con un partecipante inesistente', `${r.type} ${r.a}–${r.b}`);
    // A civil war is a relation of a state with itself by convention of the scenario (world_1444: civil_war.moscovia, MOS-MOS).
    if (r.a === r.b && r.type !== 'civil_war') err('relazione di uno Stato con se stesso', `${r.type} ${r.a}`);
    const k = `${r.type}|${r.a}|${r.b}`;
    if (seen.has(k)) err('relazione duplicata', k);
    seen.add(k);
  }
  for (const r of state.relations || []) if (['alliance', 'war', 'rivalry'].includes(r.type) && r.a < r.b && seen.has(`${r.type}|${r.b}|${r.a}`)) warn('relazione simmetrica registrata nei due sensi', `${r.type} ${r.a}–${r.b}`);
  for (const t of state.treaties || []) {
    if (!nations.has(t.a) || !nations.has(t.b)) err('trattato con un partecipante inesistente', `${t.type} ${t.a}–${t.b}`);
    if (t.until && t.since && t.until < t.since) err('trattato che scade prima di iniziare', `${t.type} ${t.a}–${t.b} ${t.since}–${t.until}`);
  }
  for (const t of state.truces || []) if (!nations.has(t.a) || !nations.has(t.b)) err('tregua con un partecipante inesistente', `${t.a}–${t.b}`);
  for (const [tag, c] of Object.entries(state.courts || {})) {
    if (!nations.has(tag)) err('corte di uno Stato inesistente', tag);
    if (c.ruler && !characters.has(c.ruler)) err('sovrano inesistente', `${tag}: ${c.ruler}`);
    if (c.heir && !characters.has(c.heir)) err('erede inesistente', `${tag}: ${c.heir}`);
    if (c.ruler && c.heir && c.ruler === c.heir) err('sovrano erede di se stesso', `${tag}: ${c.ruler}`);
    const ch = characters.get(c.ruler);
    if (ch && ch.death && today && ch.death < today) warn('sovrano con data di morte passata ancora sul trono', `${tag}: ${ch.name} morto il ${ch.death}`);
    // Phase 1.9: the heirs too, as the catalogue says (TEC-SAVE).
    const he = characters.get(c.heir);
    if (he && he.death && today && he.death < today) warn('erede con data di morte passata ancora erede', `${tag}: ${he.name} morto il ${he.death}`);
  }
  for (const c of state.characters || []) {
    if (c.nation && !nations.has(c.nation)) warn('personaggio di una nazione inesistente', `${c.id} ${c.name}: ${c.nation}`);
    if (c.dynasty && !dynasties.has(c.dynasty)) err('personaggio di una dinastia inesistente', `${c.id} ${c.name}: ${c.dynasty}`);
    if (c.birth && c.death && c.death < c.birth) err('morte prima della nascita', `${c.id} ${c.name}`);
  }
  for (const a of state.armies || []) {
    if (!nations.has(a.owner)) err('esercito senza Stato', `${a.id}: ${a.owner}`);
    if (!provinces.has(a.province)) err('esercito in una provincia inesistente', `${a.id}: ${a.province}`);
    for (const r of a.regiments || []) if (r.men < 0 || r.men > r.max_men) err('reggimento fuori organico', `${a.id}/${r.id}: ${r.men} su ${r.max_men}`);
  }
  for (const [p, o] of Object.entries(state.occupations || {})) { if (!provinces.has(p)) err('occupazione di una provincia inesistente', p); if (o && o.tag && !nations.has(o.tag)) err('occupazione di uno Stato inesistente', `${p}: ${o.tag}`); }
  for (const [tag, c] of Object.entries((state.economy || {}).countries || {})) { if (!nations.has(tag)) err('conto di uno Stato inesistente', tag); if (typeof c.treasury !== 'number' || !Number.isFinite(c.treasury)) err('tesoro non finito', tag); }
  for (const u of (state.war || {}).unions || []) if (!nations.has(u.junior) || !nations.has(u.senior)) err('unione con uno Stato inesistente', `${u.senior}–${u.junior}`);
  for (const p of Object.values((state.war || {}).prisoners || {})) if (p && p.nation && !nations.has(p.nation)) err('prigioniero di uno Stato inesistente', p.nation);
  // Phase 1.9: numbers that must be unique and below the counter that gives the next one, commanders, the consequences of wars.
  const ids = (what, list, next) => { const s = new Set(); for (const id of list) { if (s.has(id)) err(`${what}: identificativo ripetuto`, String(id)); s.add(id); if (typeof next === 'number' && id >= next) err(`${what}: identificativo oltre il contatore`, `${id} ≥ ${next}`); } };
  ids('personaggio', (state.characters || []).map(c => c.id), state.next_character_id);
  ids('esercito', (state.armies || []).map(a => a.id), state.next_army_id);
  ids('reggimento', (state.armies || []).flatMap(a => (a.regiments || []).map(r => r.id)), state.next_regiment_id);
  ids('comandante', (state.commanders || []).map(c => c.id), state.next_commander_id);
  ids('trattato', (state.treaties || []).map(t => t.id), state.next_treaty_id);
  const commanders = new Map((state.commanders || []).map(c => [c.id, c]));
  const armyIds = new Set((state.armies || []).map(a => a.id));
  for (const a of state.armies || []) if (a.commander && !commanders.has(a.commander)) err('esercito con un comandante inesistente', `${a.id}: ${a.commander}`);
  for (const c of state.commanders || []) { if (!nations.has(c.owner)) err('comandante senza Stato', `${c.id}: ${c.owner}`); if (c.army && !armyIds.has(c.army)) err('comandante di un esercito inesistente', `${c.id}: ${c.army}`); }
  for (const r of (state.war || {}).reparations || []) if (!nations.has(r.payer) || !nations.has(r.payee)) err('riparazione con uno Stato inesistente', `${r.payer}→${r.payee}`);
  for (const [p, t] of Object.entries((state.war || {}).ceded_from || {})) if (!provinces.has(p) || !nations.has(t)) err('cessione con provincia o Stato inesistente', `${p}: ${t}`);
  for (const p of Object.keys((state.war || {}).cities || {})) if (!provinces.has(p)) err('città di una provincia inesistente', p);
  for (const p of Object.keys(state.taken_from || {})) if (!provinces.has(p)) err('controllo preso su una provincia inesistente', p);
  for (const t of state.truces || []) if (t.until && today && t.until < today) warn('tregua scaduta ancora registrata', `${t.a}–${t.b} ${t.until}`);
  const checked = `${provinces.size} province, ${(state.relations || []).length} relazioni, ${(state.treaties || []).length} trattati, ${Object.keys(state.courts || {}).length} corti, ${characters.size} personaggi, ${(state.armies || []).length} eserciti`;
  return { errors, warnings, checked };
}

// Development of every province in a save: economy.provinces[id] = [development, ...] (src/sim/save.cpp).
function developmentInSave(state, cap) {
  const econ = (state.economy || {}).provinces || {};
  const out = { owned: 0, at_cap: 0, below: 0, above: 0, unowned: 0, levels: {}, regions: [] };
  const regions = new Map();
  for (const [id, p] of Object.entries(state.provinces || {})) {
    const dev = Array.isArray(econ[id]) ? econ[id][0] : null;
    if (dev === null) continue;
    if (!p.owner) { out.unowned++; continue; }
    out.owned++;
    out.levels[dev] = (out.levels[dev] || 0) + 1;
    if (dev === cap) out.at_cap++; else if (dev < cap) out.below++; else out.above++;
    const region = id.split('_')[0];
    const r = regions.get(region) || { region, owned: 0, at_cap: 0 };
    r.owned++;
    if (dev >= cap) r.at_cap++;
    regions.set(region, r);
  }
  out.regions = [...regions.values()].filter(r => r.owned >= 5).sort((a, b) => a.at_cap / a.owned - b.at_cap / b.owned || (a.region < b.region ? -1 : 1));
  return out;
}

// --- correlations ---------------------------------------------------------------------------------------------------------
function correlate(episodes, catalog) {
  const c = catalog.correlation;
  const ruleCat = id => catalog.byId.get(id).category;
  const clusters = [];
  const span = e => [e.first_date, e.resolved_at || e.last_date];
  const grow = (d, years) => `${String(Number(d.slice(0, 4)) + years).padStart(4, '0')}${d.slice(4)}`;
  const excluded = new Set(c.exclude_rules || []);
  for (const [entity, list] of by(e => e.entity, episodes.filter(e => e.severity >= c.min_severity && e.outcome !== 'data_limitation' && e.outcome !== 'historical_outcome' && !excluded.has(e.rule)))) {
    if (entity === 'mondo' || entity.includes(':') || entity.includes('.')) continue;
    const sorted = list.sort((a, b) => (a.first_date < b.first_date ? -1 : 1));
    let cur = null;
    const close = () => { if (cur && new Set(cur.members.map(m => ruleCat(m.rule))).size >= c.min_categories) clusters.push(cur); cur = null; };
    for (const e of sorted) {
      const [from, to] = span(e);
      if (cur && from <= grow(cur.to, c.window_years)) { cur.members.push(e); if (to > cur.to) cur.to = to; }
      else { close(); cur = { entity, from, to, members: [e] }; }
    }
    close();
  }
  return clusters.map(k => {
    const categories = [...new Set(k.members.map(m => ruleCat(m.rule)))];
    const rules = new Set(k.members.map(m => m.rule));
    const links = catalog.relations.filter(r => r.rules.every(x => rules.has(x))).map(r => ({ rules: r.rules, level: r.level, text: r.text }));
    const id = 'COR-' + sha(`${k.entity}|${k.from}|${k.members.map(m => m.id).join(',')}`).slice(0, 10);
    for (const m of k.members) m.related = [...new Set([...(m.related || []), ...k.members.filter(x => x !== m).map(x => x.id)])];
    return { id, entity: k.entity, from: k.from, to: k.to, categories, multidimensional_crisis: categories.length >= c.crisis_categories, severity: Math.max(...k.members.map(m => m.severity)), members: k.members.map(m => m.id), rules: [...rules], links, reading: 'correlazione osservata: nessuna causa è dichiarata se non nel campo links con livello verified' };
  });
}

// --- the structural problems of phase 1.2 ------------------------------------------------------------------------------------
function structuralOf(ctx, catalog, episodes) {
  const S = ctx.structural || {};
  const fired = id => episodes.some(e => e.rule === id && e.outcome !== 'data_limitation' && e.severity >= 1);
  const ys = fullYears(ctx);
  const last = ctx.stateSnaps[ctx.stateSnaps.length - 1];
  const at1544 = ctx.snaps.find(s => s.date === '1544-01-01' && s.economy_stock);
  const lastStock = [...ctx.snaps].reverse().find(s => s.economy_stock);
  const maxTreasuries = ys.length ? Math.max(...ys.map(y => y.world.treasuries_dc)) / 1000 : null;
  const after1544 = ys.filter(y => y.year >= 1544);
  const out = [];
  for (const s of catalog.structural) {
    const o = { id: s.id, name: s.name, baseline: s.baseline, source: s.source, cause: s.cause, observed: {}, rules_fired: s.rules.filter(fired) };
    if (s.id === 'A') {
      const stop = S.A ? S.A.first_stop_year : null, [lo, hi] = s.baseline.stop_year_range;
      o.observed = { first_stop_year: stop, last_year_with_gain: S.A ? S.A.last_year_with_gain : null, years_still_at_end: S.A ? S.A.years_still : null, provinces_at_cap: S.A && S.A.distribution ? `${S.A.distribution.at_cap}/${S.A.distribution.owned}` : 'senza salvataggio finale' };
      o.status = !ys.length ? 'non osservabile' : fired('ECO-DEV-W') ? 'confermata' : stop !== null && stop >= lo && stop <= hi ? `coerente (arresto nel ${stop}, nell'intervallo ${lo}–${hi}), ma la corsa finisce troppo presto per confermarlo` : ys[ys.length - 1].year < hi ? 'non osservabile in questa corsa (finisce prima del ' + hi + ')' : 'diversa dalla baseline';
    }
    if (s.id === 'B') { o.observed = { treasury_months_median_1544: at1544 ? at1544.economy_stock.treasury_in_months_of_income_median : null, treasury_months_median_last: lastStock ? lastStock.economy_stock.treasury_in_months_of_income_median : null, last_date: lastStock ? lastStock.date : null, treasuries_max_dc: maxTreasuries }; o.status = !lastStock ? 'non osservabile' : fired('ECO-LIQ-W') ? 'confermata' : 'diversa dalla baseline'; }
    if (s.id === 'C') { o.observed = { states_with_land_end: last ? last.states.filter(r => r.provinces > 0).length : null, owner_changes_from_1544: after1544.length ? sum(after1544.map(y => field(y, 'territorial.owner_changes'))) : null, annexations: S.C ? S.C.annex : 'non registrato nella corsa', vassalize_goal_share: S.C ? S.C.vassalize_goal_share : 'non registrato nella corsa' }; o.status = fired('GEO-TERR') || fired('GEO-SECTOR') ? 'confermata' : ys.length < 100 ? 'non osservabile in questa corsa (la baseline riguarda il blocco dopo il primo secolo)' : 'diversa dalla baseline'; }
    if (s.id === 'D') { o.observed = { alliances_ended: S.D ? S.D.alliances_ended : null, alliances: S.D ? S.D.alliances : null, refusals_ratio: S.D ? S.D.refusals_ratio ?? null : null }; o.status = !S.D ? 'non osservabile' : S.D.alliances_ended > 0 ? 'diversa dalla baseline' : S.D.years < 50 ? 'coerente, ma la corsa è troppo breve per confermarla' : 'confermata'; }
    o.reading = 'Criticità nota della fase 1.2, monitorata: il suo ripetersi non è una regressione della fase 1.5.';
    out.push(o);
  }
  return out;
}

// --- the analysis -----------------------------------------------------------------------------------------------------------
function analyzeContext(ctx, catalog = loadCatalog()) {
  ctx.catalog = catalog;
  ctx.economicClasses = economicClasses(ctx, catalog);
  const st = catalog.stasis;
  const usableYears = { years: ctx.years };
  const variantRules = [];
  const v = catalog.byId.get('GEO-STASIS').params.variants;
  for (const q of v.quiet_share) for (const m of v.min_quiet_categories) for (const w of v.window_years) if (m >= 2) variantRules.push({ ...JSON.parse(JSON.stringify(st)), quiet_share: q, min_quiet_categories: m, window_years: w, label: `${q * 100}%, ${m} categorie, ${w} anni` });
  const sectorRule = catalog.byId.get('GEO-SECTOR').params;
  const sectorStasis = JSON.parse(JSON.stringify(st));
  sectorStasis.min_quiet_categories = sectorRule.min_categories;
  sectorStasis.measures.territorial.fields = sectorRule.territorial_fields;
  ctx.stasisRuns = ctx.years.length ? { configured: R().stasisOver(usableYears, st), variants: variantRules.map(r => ({ label: r.label, ...R().stasisOver(usableYears, r) })), sector: R().stasisOver(usableYears, sectorStasis) } : null;
  const episodes = [];
  for (const rule of catalog.rules) {
    const missing = (rule.requires || []).filter(k => !ctx.caps[k] && !(k === 'years' && false));
    if (missing.length) { episodes.push(limitation(rule, 'corsa', `${rule.name}: dati non registrati in questa ${ctx.mode === 'run' ? 'corsa' : 'fonte'} (${missing.join(', ')})`, ctx.endDate)); continue; }
    if (rule.id.startsWith('GEO-') && ['world_stasis', 'world_sector', 'world_peace'].includes(rule.kind) && !ctx.stasisRuns) continue;
    const r = DETECTORS[rule.id](ctx, rule, catalog);
    if (r.series) episodes.push(...episodesFromSeries(rule, r.series, catalog));
    if (r.episodes) episodes.push(...r.episodes);
  }
  const exp = ctx.meta.experiment_id;
  const appearance = new Map();
  episodes.sort((a, b) => (a.first_date < b.first_date ? -1 : a.first_date > b.first_date ? 1 : a.rule < b.rule ? -1 : a.rule > b.rule ? 1 : a.entity < b.entity ? -1 : a.entity > b.entity ? 1 : 0));
  for (const e of episodes) {
    const k = `${e.rule}|${e.entity}`;
    appearance.set(k, (appearance.get(k) || 0) + 1);
    e.appearance = appearance.get(k);
    e.key = `${e.rule}/${e.entity}/${e.first_date}`;
    e.id = 'EP-' + sha(`${exp}|${e.key}|${e.appearance}`).slice(0, 12);
    const rule = catalog.byId.get(e.rule);
    e.category = rule.category;
    e.experiment = exp;
    e.seed = ctx.meta.seed;
    e.duration_years = e.first_date && e.last_date ? Math.max(0, yearsBetween(e.first_date, e.last_date)) : 0;
    e.status = statusOf(e);
  }
  for (const e of episodes) e.reappeared = (appearance.get(`${e.rule}|${e.entity}`) || 0) > 1;
  const clusters = correlate(episodes, catalog);
  return { schema: SCHEMA, experiment_id: exp, seed: ctx.meta.seed, config_key: ctx.meta.config_key, scenario: ctx.meta.scenario, mode: ctx.mode, run_end: ctx.endDate, start: ctx.startDate, caps: ctx.caps, checked: ctx.checked, notes: ctx.notes, episodes, correlations: clusters, structural: structuralOf(ctx, catalog, episodes), economic_classes: ctx.economicClasses, series: ctx.series || {}, catalog_sha256: sha(fs.readFileSync(CATALOG_FILE)), snapshot_dates: ctx.snaps.map(s => s.date) };
}

function contextFromBuilt(built, options = {}) {
  const { run, snaps } = built;
  let save = null;
  const saveFile = path.join(run.dir, 'final.save.json');
  if (options.save !== false && fs.existsSync(saveFile)) { try { save = JSON.parse(fs.readFileSync(saveFile, 'utf8')).state; } catch { save = null; } }
  return makeContext({ mode: 'run', dir: run.dir, meta: run.meta, result: run.result, scenario: run.scenario, years: run.years, events: run.events, engineAnomalies: run.anomalies, snaps, extra: run.extra, save, start: run.start });
}
function analyzeBuilt(built, options = {}) { return analyzeContext(contextFromBuilt(built, options), options.catalog || loadCatalog()); }
function initialFor(dir) {
  const meta = whole(path.join(dir, 'metadata.json'));
  const guess = meta ? path.join(__dirname, 'runs', `initial_${meta.seed}`) : null;
  return guess && fs.existsSync(guess) ? guess : null;
}
function analyzeRun(dir, options = {}) { return analyzeBuilt(R().buildRun(dir, initialFor(dir), { diagnostics: false }), options); }

// An archived report: its json/ snapshots, without the files of the run. What only the run had is "insufficient data".
function analyzeReport(reportDir, options = {}) {
  const jsonDir = path.join(reportDir, 'json');
  const snaps = fs.readdirSync(jsonDir).filter(f => f.endsWith('.json')).sort().map(f => JSON.parse(fs.readFileSync(path.join(jsonDir, f), 'utf8')));
  if (!snaps.length) throw new Error(`${reportDir}: no snapshots in json/`);
  const schemas = [...new Set(snaps.map(s => s.schema))];
  const manifest = whole(path.join(reportDir, 'manifest.json')) || {};
  const calendar = whole(path.join(reportDir, 'calendar.json')) || {};
  const scenarioName = manifest.scenario || 'world_1444';
  const scenario = JSON.parse(fs.readFileSync(path.join(ROOT, 'data/campaigns', scenarioName, 'campaign.json'), 'utf8'));
  const meta = { experiment_id: snaps[0].experiment_id, seed: snaps[0].seed, scenario: scenarioName, start_date: snaps[0].date, config_key: manifest.engine ? manifest.engine.config_key : null };
  const result = { game_date: calendar.run_end || snaps[snaps.length - 1].date, status: 'da report', months_checked: null, invariant_violations: null };
  const ctx = makeContext({ mode: 'report', dir: reportDir, meta, result, scenario, snaps });
  const a = analyzeContext(ctx, options.catalog || loadCatalog());
  a.report_schemas = schemas;
  return a;
}

// --- checksums between runs -----------------------------------------------------------------------------------------------
function checksumsOf(dir) { return new Map(lines(path.join(dir, 'activity.jsonl')).filter(r => r.year !== undefined && !r.partial).map(r => [r.year, r.checksum])); }
function checksumPairs(dirs) {
  const runs = dirs.map(d => ({ dir: d, name: path.basename(d), meta: whole(path.join(d, 'metadata.json')), sums: checksumsOf(d) })).filter(r => r.meta);
  const out = [];
  for (let i = 0; i < runs.length; i++) for (let j = i + 1; j < runs.length; j++) {
    const a = runs[i], b = runs[j];
    if (String(a.meta.seed) !== String(b.meta.seed) || a.meta.scenario !== b.meta.scenario || a.meta.start_date !== b.meta.start_date) continue;
    const common = [...a.sums.keys()].filter(y => b.sums.has(y)).sort((x, y) => x - y);
    if (!common.length) continue;
    const first = common.find(y => a.sums.get(y) !== b.sums.get(y));
    const sameKey = a.meta.config_key === b.meta.config_key;
    out.push({ a: a.name, b: b.name, key_a: a.meta.config_key, key_b: b.meta.config_key, seed: a.meta.seed, same_key: sameKey, common_years: common.length, from: common[0], to: common[common.length - 1], first_difference: first ?? null, verdict: first === undefined ? 'identici' : sameKey ? 'ERRORE: stessa identità, checksum diversi' : 'diversi: il motore è cambiato', severity: first !== undefined && sameKey ? 4 : 0 });
  }
  return out;
}

// --- many seeds -------------------------------------------------------------------------------------------------------------
function recurrenceClass(n, of, catalog) {
  if (!n) return null;
  if (n === of && of >= catalog.recurrence.systematic_min_seeds) return 'systematic';
  if (n * 2 >= of) return 'majority';
  if (n >= 2) return 'recurrent';
  return 'isolated';
}
// Runs with different identities are kept apart unless their checksums prove them equal on the same seed, or the caller says so.
function groupRuns(analyses, pairs, allowMixed) {
  // The proof may come from a run that is itself left out (a failed run with the same history): it is about the engine, not the run.
  const parent = new Map([...analyses.map(a => [a.config_key, a.config_key]), ...pairs.flatMap(p => [[p.key_a, p.key_a], [p.key_b, p.key_b]])]);
  const find = k => (parent.get(k) === k ? k : find(parent.get(k)));
  const proof = [];
  for (const p of pairs) {
    if (p.same_key || p.first_difference !== null) continue;
    if (find(p.key_a) !== find(p.key_b)) { parent.set(find(p.key_a), find(p.key_b)); proof.push(`${p.a} e ${p.b}: seed ${p.seed}, checksum identici in ${p.common_years} anni (${p.from}–${p.to})`); }
  }
  const groups = allowMixed ? [analyses] : [...by(a => find(a.config_key), analyses).values()];
  return { groups, proof };
}
function compareSeeds(dirs, name, options = {}) {
  const catalog = options.catalog || loadCatalog();
  const analyses = [], excluded = [];
  for (const d of dirs) {
    const result = whole(path.join(d, 'result.json'));
    if (!result || result.status !== 'completed') { excluded.push({ run: path.basename(d), why: result ? `stato ${result.status}` : 'non è una corsa' }); continue; }
    const a = analyzeRun(d, { catalog, save: options.save });
    a.run = path.basename(d);
    analyses.push(a);
  }
  const pairs = checksumPairs(dirs);
  const { groups, proof } = groupRuns(analyses, pairs, options.allowMixed);
  const out = { schema: SCHEMA, name, excluded, checksum_pairs: pairs, equivalence: proof, allow_mixed: Boolean(options.allowMixed), groups: [] };
  for (const g of groups) {
    const n = g.length;
    const real = e => e.outcome !== 'data_limitation';
    // A seed counts when it has a confirmed episode (not "unconfirmed") of at least Low: a single doubtful reading is not a recurrence.
    const counted = e => real(e) && e.severity >= 1 && e.status !== 'unconfirmed';
    const rules = catalog.rules.map(rule => {
      const seeds = g.filter(a => a.episodes.some(e => e.rule === rule.id && counted(e)));
      const onlyDoubtful = g.filter(a => !a.episodes.some(e => e.rule === rule.id && counted(e)) && a.episodes.some(e => e.rule === rule.id && real(e) && e.severity >= 1)).length;
      const limited = g.filter(a => a.episodes.some(e => e.rule === rule.id && !real(e))).length;
      return { rule: rule.id, name: rule.name, category: rule.category, seeds: seeds.length, seeds_only_unconfirmed: onlyDoubtful, of: n, limited, recurrence: recurrenceClass(seeds.length, n, catalog), episodes_per_seed: g.map(a => a.episodes.filter(e => e.rule === rule.id && counted(e)).length), max_severity: Math.max(0, ...g.flatMap(a => a.episodes.filter(e => e.rule === rule.id && counted(e)).map(e => e.severity))) };
    });
    const entities = [...by(e => `${e.rule}|${e.entity}`, g.flatMap(a => a.episodes.filter(e => counted(e) && e.severity >= 2 && e.entity !== 'mondo').map(e => ({ ...e, run: a.run }))))].map(([k, list]) => ({ rule: list[0].rule, entity: list[0].entity, seeds: new Set(list.map(e => e.run)).size, of: n, recurrence: recurrenceClass(new Set(list.map(e => e.run)).size, n, catalog) })).filter(x => x.seeds >= 2).sort((a, b) => b.seeds - a.seeds || (a.rule < b.rule ? -1 : 1));
    const structural = catalog.structural.map(s => ({ id: s.id, name: s.name, per_run: g.map(a => { const x = a.structural.find(q => q.id === s.id); return { run: a.run, seed: a.seed, status: x.status, observed: x.observed }; }) }));
    out.groups.push({ config_keys: [...new Set(g.map(a => a.config_key))], runs: g.map(a => ({ run: a.run, seed: a.seed, end: a.run_end, config_key: a.config_key, episodes: a.episodes.length })), rules, entities, structural });
  }
  return out;
}

// --- writing -----------------------------------------------------------------------------------------------------------------
const SEVERITY_NAMES = ['Information', 'Low', 'Medium', 'High', 'Critical'];
const CONFIDENCE_NAMES = { confirmed: 'Confirmed', high: 'High', medium: 'Medium', low: 'Low', insufficient: 'Insufficient data' };
const STATUS_NAMES = { open: 'Open', resolved: 'Resolved', historical: 'Historical', unconfirmed: 'Unconfirmed' };
const cell = v => String(v === null || v === undefined ? '' : v).replace(/\|/g, '/').replace(/\n/g, ' ');
const mdTable = (head, rows) => [`| ${head.join(' | ')} |`, `|${head.map(() => '---').join('|')}|`, ...rows.map(r => `| ${r.map(cell).join(' | ')} |`)].join('\n');
const rank = e => [e.severity, CONFIDENCE_ORDER.indexOf(e.confidence), e.duration_years];
const worse = (a, b) => { const x = rank(a), y = rank(b); for (let i = 0; i < x.length; i++) if (x[i] !== y[i]) return y[i] - x[i]; return a.first_date < b.first_date ? -1 : 1; };
const num = v => (v === null || v === undefined ? 'n.d.' : typeof v === 'number' ? (Math.abs(v) >= 100 ? v.toFixed(0) : Math.abs(v) >= 1 ? v.toFixed(2) : v.toFixed(3)) : v);
function episodeRow(e, catalog) {
  return [e.id, e.rule, catalog.byId.get(e.rule).name, catalog.outcomes[e.outcome].name, e.entity, e.first_date, e.resolved_at ? `${e.last_date} (risolto ${e.resolved_at})` : e.last_date, e.observations, SEVERITY_NAMES[e.severity], CONFIDENCE_NAMES[e.confidence], STATUS_NAMES[e.status], e.description + (e.classification ? ` [${e.classification}]` : '')];
}
const EPISODE_HEAD = ['ID', 'Regola', 'Nome', 'Tipo', 'Entità', 'Prima', 'Ultima', 'Rilevazioni', 'Gravità', 'Confidenza', 'Stato', 'Descrizione'];
const real = e => e.outcome !== 'data_limitation';

function filesOf(a, catalog = loadCatalog()) {
  const f = {};
  const episodes = a.episodes;
  const meaningful = episodes.filter(real);
  const lastSnap = a.snapshot_dates.length > 1 ? a.snapshot_dates[a.snapshot_dates.length - 2] : a.start;
  const count = (key, list = meaningful) => { const o = {}; for (const e of list) o[key(e)] = (o[key(e)] || 0) + 1; return o; };
  f['anomalies.json'] = JSON.stringify({ ...a, generated_from: { catalog: 'tools/simulation_lab/configs/anomaly_catalog.json', catalog_sha256: a.catalog_sha256 } }, null, 1) + '\n';
  f['anomalies.csv'] = R().csv(['id', 'key', 'experiment', 'seed', 'rule', 'category', 'outcome', 'entity', 'first_date', 'last_date', 'resolved_at', 'duration_years', 'observations', 'appearance', 'severity', 'severity_name', 'confidence', 'status', 'value_first', 'value_last', 'value_peak', 'reference', 'classification', 'description', 'evidence', 'related'],
    episodes.map(e => [e.id, e.key, e.experiment, e.seed, e.rule, e.category, e.outcome, e.entity, e.first_date, e.last_date, e.resolved_at ?? '', e.duration_years.toFixed(2), e.observations, e.appearance, e.severity, SEVERITY_NAMES[e.severity], e.confidence, e.status, e.value_first, e.value_last, e.value_peak, e.reference, e.classification ?? '', e.description, e.evidence ?? '', (e.related || []).join(' ')]));
  f['correlations.csv'] = R().csv(['id', 'entity', 'from', 'to', 'categories', 'multidimensional_crisis', 'severity', 'rules', 'members', 'links'], a.correlations.map(c => [c.id, c.entity, c.from, c.to, c.categories.join(' '), c.multidimensional_crisis, c.severity, c.rules.join(' '), c.members.join(' '), c.links.map(l => `${l.rules.join('+')}:${l.level}`).join(' ')]));
  f['economic_classes.csv'] = R().csv(['date', 'tag', 'class', 'why'], a.economic_classes.map(c => [c.date, c.tag, c.cls, c.why]));
  // The summary and the notifications.
  const md = [`# Anomalie: ${a.experiment_id}`, '', `Seed ${a.seed}, dal ${a.start} al ${a.run_end}. Fonte: ${a.mode === 'run' ? 'i file della corsa' : 'un report archiviato'}. Generato da \`tools/simulation_lab/anomaly.js\` con \`configs/anomaly_catalog.json\` (\`${a.catalog_sha256.slice(0, 12)}\`). Il sistema diagnostica e non corregge.`, ''];
  md.push('## Sintesi', '', mdTable(['Gravità', 'Episodi', 'Aperti', 'Risolti', 'Storici', 'Non confermati'], SEVERITY_NAMES.map((n, l) => { const s = meaningful.filter(e => e.severity === l); return [`${l} ${n}`, s.length, s.filter(e => e.status === 'open').length, s.filter(e => e.status === 'resolved').length, s.filter(e => e.status === 'historical').length, s.filter(e => e.status === 'unconfirmed').length]; })), '');
  md.push(mdTable(['Categoria', 'Episodi', 'Gravità ≥ 2'], Object.entries(catalog.categories).map(([k, c]) => [`${c.letter}. ${c.name}`, meaningful.filter(e => e.category === k).length, meaningful.filter(e => e.category === k && e.severity >= 2).length])), '');
  md.push('**Per tipo di esito:** ' + Object.entries(count(e => e.outcome)).sort((x, y) => y[1] - x[1]).map(([k, v]) => `${catalog.outcomes[k].name} ${v}`).join(', ') + '.', '');
  const technical = meaningful.filter(e => e.category === 'technical' && e.severity >= 3);
  md.push(technical.length ? `**Errori tecnici: ${technical.length}.** Vedi sotto.` : '**Nessun errore tecnico** tra i controlli eseguiti.', '', '**Controlli tecnici eseguiti:**', '', ...Object.entries(a.checked).map(([k, v]) => `- ${k}: ${v}`), '');
  md.push('## Notifiche', '');
  const top = meaningful.filter(e => e.severity >= 2).sort(worse);
  md.push(`**Episodi più gravi** (${top.length} con gravità almeno Medium; i primi 25):`, '', top.length ? mdTable(EPISODE_HEAD, top.slice(0, 25).map(e => episodeRow(e, catalog))) : 'Nessuno.', '');
  const fresh = meaningful.filter(e => e.first_date > lastSnap && e.severity >= 1).sort(worse);
  md.push(`**Nuovi dopo il ${lastSnap}:** ${fresh.length}.`, '', fresh.length ? mdTable(EPISODE_HEAD, fresh.slice(0, 15).map(e => episodeRow(e, catalog))) : '', '');
  const open = meaningful.filter(e => e.status === 'open' && e.severity >= 1).sort(worse);
  md.push(`**Ancora aperti alla fine:** ${open.length}. Per regola: ${Object.entries(count(e => e.rule, open)).sort((x, y) => y[1] - x[1]).map(([k, v]) => `${k} ${v}`).join(', ') || 'nessuno'}.`, '');
  const resolved = meaningful.filter(e => e.status === 'resolved');
  md.push(`**Risolti:** ${resolved.length}. Per regola: ${Object.entries(count(e => e.rule, resolved)).sort((x, y) => y[1] - x[1]).map(([k, v]) => `${k} ${v}`).join(', ') || 'nessuno'}.`, '');
  const again = meaningful.filter(e => e.appearance > 1);
  md.push(`**Ricomparsi** (stessa regola, stessa entità, dopo una risoluzione): ${again.length}.`, '');
  md.push('## Per regola', '', mdTable(['Regola', 'Nome', 'Categoria', 'Episodi', 'Gravità massima', 'Aperti', 'Non confermati'], catalog.rules.map(r => { const s = meaningful.filter(e => e.rule === r.id); return [r.id, r.name, catalog.categories[r.category].letter, s.length, s.length ? SEVERITY_NAMES[Math.max(...s.map(e => e.severity))] : '', s.filter(e => e.status === 'open').length, s.filter(e => e.status === 'unconfirmed').length]; })), '');
  md.push('## Criticità strutturali della fase 1.2', '', mdTable(['Criticità', 'Baseline', 'Osservato in questa corsa', 'Stato', 'Causa'], a.structural.map(s => [`${s.id}. ${s.name}`, Object.entries(s.baseline).map(([k, v]) => `${k} ${v}`).join('; '), Object.entries(s.observed).map(([k, v]) => `${k} ${num(v)}`).join('; '), s.status, `${{ verified: 'verificata', probable: 'probabile', possible: 'possibile' }[s.cause.level]}: ${s.cause.text}`])), '', 'Il ripetersi di queste criticità non è una regressione: sono problemi noti, monitorati in attesa delle correzioni autorizzate.', '');
  md.push('## Correlazioni', '', `${a.correlations.length} gruppi di episodi dello stesso Stato sovrapposti nel tempo in almeno ${catalog.correlation.min_categories} categorie; ${a.correlations.filter(c => c.multidimensional_crisis).length} con almeno ${catalog.correlation.crisis_categories} categorie (possibili crisi nazionali multidimensionali). **Una correlazione osservata non è una causa.**`, '');
  if (a.correlations.length) md.push(mdTable(['ID', 'Stato', 'Dal', 'Al', 'Categorie', 'Gravità', 'Regole', 'Relazioni note'], [...a.correlations].sort((x, y) => y.categories.length - x.categories.length || y.severity - x.severity).slice(0, 20).map(c => [c.id, c.entity, c.from, c.to, c.categories.join(', '), SEVERITY_NAMES[c.severity], c.rules.join(', '), c.links.map(l => `${l.rules.join('→')} (${l.level === 'verified' ? 'causa verificata' : l.level === 'probable' ? 'causa probabile' : 'possibile relazione'})`).join('; ')])), '');
  md.push('## Falsi positivi esclusi e classificazioni', '', ...Object.entries(a.notes).flatMap(([rule, o]) => Object.entries(o).map(([k, v]) => `- ${rule}: ${k}: ${v}`)), '');
  md.push('## Limiti dei dati', '', ...episodes.filter(e => !real(e)).map(e => `- ${e.rule}: ${e.description}`), '- **Demografia: non simulata.** Nessun rilevatore usa popolazione o disuguaglianza sociale.', '');
  f['anomalies.md'] = md.join('\n') + '\n';
  f['episodes.md'] = [`# Registro degli episodi: ${a.experiment_id}`, '', `${episodes.length} episodi, in ordine di prima data. I limiti dei dati sono in fondo.`, '', mdTable([...EPISODE_HEAD, 'Evidenze', 'Correlati'], meaningful.map(e => [...episodeRow(e, catalog), e.evidence || '', (e.related || []).join(' ')])), '', '## Limiti dei dati', '', mdTable(['Regola', 'Descrizione'], episodes.filter(e => !real(e)).map(e => [e.rule, e.description])), ''].join('\n') + '\n';
  // By state.
  const tags = [...by(e => e.entity, meaningful.filter(e => !e.entity.includes(':') && !e.entity.includes('.') && !['mondo', 'corsa', 'scenario'].includes(e.entity) && !/\.jsonl?$|^(states|events|wars|sieges|reigns|armies|markets|activity)$/.test(e.entity)))];
  const lastClass = new Map();
  for (const c of a.economic_classes) lastClass.set(c.tag, c);
  const classDates = [...new Set(a.economic_classes.map(c => c.date))].sort();
  const order = catalog.economic_classes.order.concat('insufficient');
  const st = [`# Anomalie per Stato: ${a.experiment_id}`, '', '## Classi economiche per data', '', 'Regole in `configs/anomaly_catalog.json` (`economic_classes`). Una crisi economica non è un collasso: Collapsed richiede la perdita di tutte le terre dopo una crisi.', '', mdTable(['Data', ...order.map(k => catalog.economic_classes.names[k])], classDates.map(d => [d, ...order.map(k => a.economic_classes.filter(c => c.date === d && c.cls === k).length)])), '', '## Stati con episodi di gravità almeno Medium', ''];
  const rowsState = tags.map(([tag, list]) => ({ tag, list, worst: Math.max(...list.map(e => e.severity)) })).filter(x => x.worst >= 2).sort((x, y) => y.worst - x.worst || y.list.length - x.list.length || (x.tag < y.tag ? -1 : 1));
  st.push(mdTable(['Stato', 'Episodi', 'Gravità massima', 'Categorie', 'Regole', 'Classe economica all\'ultima data', 'Correlazioni'], rowsState.map(x => [x.tag, x.list.length, SEVERITY_NAMES[x.worst], [...new Set(x.list.map(e => catalog.categories[e.category].letter))].join(''), Object.entries(count(e => e.rule, x.list)).map(([k, v]) => `${k}×${v}`).join(' '), lastClass.has(x.tag) ? `${catalog.economic_classes.names[lastClass.get(x.tag).cls]} (${lastClass.get(x.tag).date})` : 'n.d.', a.correlations.filter(c => c.entity === x.tag).length])), '');
  st.push(`Stati con almeno un episodio: ${tags.length}; con gravità almeno Medium: ${rowsState.length}.`, '');
  f['states.md'] = st.join('\n') + '\n';
  // The world.
  const w = [`# Anomalie del mondo: ${a.experiment_id}`, '', mdTable(EPISODE_HEAD, meaningful.filter(e => e.entity === 'mondo' || e.entity.startsWith('mondo.') || e.entity.startsWith('merce:')).sort((x, y) => (x.first_date < y.first_date ? -1 : 1)).map(e => episodeRow(e, catalog))), ''];
  if (a.series.power) w.push('## Concentrazione del potere', '', mdTable(['Data', 'Primo Stato', 'Quota province', 'HHI province', 'Quota superficie', 'Quota uomini', 'Quota entrate', 'Primo/secondo per sviluppo', 'Indipendenti', 'Stati con terre'], a.series.power.map(p => [p.date, p.top, num(p.top_province_share), num(p.hhi_provinces), num(p.top_area_share), num(p.top_men_share), num(p.top_income_share), num(p.top1_to_top2_development), num(p.independent), p.states_with_land])), '');
  if (a.series.concentration) w.push('## Concentrazione della liquidità', '', mdTable(['Data', 'Quota dei primi 10', 'Gini dei tesori'], a.series.concentration.map(c => [c.date, num(c.top10_treasury_share), num(c.treasury_gini)])), '', 'Il Gini qui misura i tesori degli Stati, non la ricchezza delle persone: senza demografia una disuguaglianza sociale non si misura.', '');
  if (a.series.trend) w.push('## Tendenza delle cinque categorie', '', mdTable(['Categoria', 'Mediana degli ultimi anni / dei primi'], Object.entries(a.series.trend).map(([c, v]) => [c, v === null ? 'n.d.' : `${(v * 100).toFixed(0)}%`])), '');
  f['world.md'] = w.join('\n') + '\n';
  return f;
}

function writeAnalysis(a, outDir, catalog) {
  fs.mkdirSync(outDir, { recursive: true });
  const files = filesOf(a, catalog);
  for (const [name, text] of Object.entries(files)) fs.writeFileSync(path.join(outDir, name), text);
  return files;
}

function writeSeeds(cmp, outDir, catalog = loadCatalog()) {
  fs.mkdirSync(outDir, { recursive: true });
  const md = [`# Anomalie tra seed: ${cmp.name}`, '', `Classi di ricorrenza: ${catalog.recurrence.classes.map(c => `${c.name} (${c.rule})`).join('; ')}.`, ''];
  if (cmp.excluded.length) md.push('**Escluse:** ' + cmp.excluded.map(e => `${e.run} (${e.why})`).join('; ') + '.', '');
  if (cmp.equivalence.length) md.push('**Identità diverse riunite perché i checksum lo dimostrano:**', '', ...cmp.equivalence.map(p => `- ${p}`), '');
  if (cmp.allow_mixed) md.push('**Corse con identità diverse messe insieme per scelta (--allow-mixed).**', '');
  const bad = cmp.checksum_pairs.filter(p => p.severity >= 4);
  md.push(`**Checksum tra corse dello stesso seed:** ${cmp.checksum_pairs.length} coppie confrontate; ${cmp.checksum_pairs.filter(p => p.first_difference === null).length} identiche; ${bad.length} errori (stessa identità, checksum diversi).`, '');
  cmp.groups.forEach((g, i) => {
    md.push(`## Gruppo ${i + 1}: ${g.runs.length} corse`, '', mdTable(['Corsa', 'Seed', 'Fine', 'Chiave', 'Episodi'], g.runs.map(r => [r.run, r.seed, r.end, r.config_key.slice(0, 12), r.episodes])), '');
    if (new Set(g.runs.map(r => r.end)).size > 1) md.push('**Attenzione: le corse finiscono in date diverse.** Un fenomeno tardo non può comparire in una corsa più corta: la sua ricorrenza è sottostimata.', '');
    md.push('### Ricorrenza delle regole', '', 'Un seed conta se ha almeno un episodio confermato (non «Unconfirmed») di gravità almeno Low. I limiti dei dati non contano: un seed senza i dati è nella colonna apposita, mai come zero.', '', mdTable(['Regola', 'Nome', 'Seed', 'Ricorrenza', 'Gravità massima', 'Episodi per seed', 'Seed con soli episodi non confermati', 'Seed senza dati'], g.rules.map(r => [r.rule, r.name, `${r.seeds}/${r.of}`, r.recurrence ? catalog.recurrence.classes.find(c => c.id === r.recurrence).name : '', r.seeds ? SEVERITY_NAMES[r.max_severity] : '', r.episodes_per_seed.join(' '), r.seeds_only_unconfirmed, r.limited])), '');
    md.push('### Stessa anomalia, stessa entità, in più seed', '', g.entities.length ? mdTable(['Regola', 'Entità', 'Seed', 'Ricorrenza'], g.entities.slice(0, 40).map(x => [x.rule, x.entity, `${x.seeds}/${x.of}`, catalog.recurrence.classes.find(c => c.id === x.recurrence).name])) : 'Nessuna.', '');
    md.push('### Criticità strutturali', '', mdTable(['Criticità', ...g.runs.map(r => `seed ${r.seed}`)], g.structural.map(s => [`${s.id}. ${s.name}`, ...s.per_run.map(p => `${p.status}: ${Object.entries(p.observed).map(([k, v]) => `${k} ${num(v)}`).join(', ')}`)])), '');
  });
  fs.writeFileSync(path.join(outDir, 'seeds.md'), md.join('\n') + '\n');
  fs.writeFileSync(path.join(outDir, 'seeds.json'), JSON.stringify(cmp, null, 1) + '\n');
  fs.writeFileSync(path.join(outDir, 'seeds.csv'), R().csv(['group', 'rule', 'name', 'category', 'seeds', 'of', 'recurrence', 'max_severity', 'episodes_per_seed', 'seeds_without_data'], cmp.groups.flatMap((g, i) => g.rules.map(r => [i + 1, r.rule, r.name, r.category, r.seeds, r.of, r.recurrence ?? '', r.max_severity, r.episodes_per_seed.join(' '), r.limited]))));
  fs.writeFileSync(path.join(outDir, 'checksums.csv'), R().csv(['a', 'b', 'seed', 'same_key', 'common_years', 'from', 'to', 'first_difference', 'verdict'], cmp.checksum_pairs.map(p => [p.a, p.b, p.seed, p.same_key, p.common_years, p.from, p.to, p.first_difference ?? '', p.verdict])));
}

// For report.js: what a decennial report says about the period that ends at its date.
function periodOf(a, snap, previous) {
  if (!a) return null;
  const from = previous ? previous.date : '0000';
  const to = snap.date;
  const list = a.episodes.filter(real);
  const active = list.filter(e => e.first_date <= to && (e.resolved_at ? e.resolved_at > from : e.last_date >= from || e.status === 'open'));
  return { new: list.filter(e => e.first_date > from && e.first_date <= to).map(e => e.id), open_at_date: active.filter(e => !(e.resolved_at && e.resolved_at <= to) && !(e.kind === 'event' && !e.ongoing && e.last_date <= to && e.last_date < to)).map(e => e.id), resolved: list.filter(e => e.resolved_at && e.resolved_at > from && e.resolved_at <= to).map(e => e.id) };
}
function sectionOf(a, snap, previous, final) {
  if (!a) return [];
  const catalog = loadCatalog();
  const p = periodOf(a, snap, previous);
  const byIdEp = new Map(a.episodes.map(e => [e.id, e]));
  const fresh = p.new.map(id => byIdEp.get(id)), open = p.open_at_date.map(id => byIdEp.get(id));
  const out = ['## 12. Diagnostica delle anomalie (fase 1.5)', '', `Episodi nuovi nel periodo ${fresh.length}, attivi alla data ${open.length}, risolti nel periodo ${p.resolved.length}. Registro completo in \`anomalies/\`.`, ''];
  const shown = [...new Set([...fresh, ...open])].filter(e => e.severity >= 2).sort(worse);
  out.push(shown.length ? mdTable(['ID', 'Regola', 'Entità', 'Dal', 'Gravità', 'Confidenza', 'Stato', 'Descrizione'], shown.slice(0, 12).map(e => [e.id, e.rule, e.entity, e.first_date, SEVERITY_NAMES[e.severity], CONFIDENCE_NAMES[e.confidence], STATUS_NAMES[e.status], e.description])) + (shown.length > 12 ? `\n\nE altri ${shown.length - 12} di gravità almeno Medium.` : '') : 'Nessun episodio di gravità almeno Medium nel periodo.', '');
  if (final) out.push('**Criticità strutturali:** ' + a.structural.map(s => `${s.id} ${s.name}: ${s.status}`).join('; ') + '.', '', `**Correlazioni:** ${a.correlations.length} gruppi, ${a.correlations.filter(c => c.multidimensional_crisis).length} possibili crisi multidimensionali. Una correlazione non è una causa.`, '');
  return out;
}

module.exports = { SCHEMA, loadCatalog, makeContext, analyzeContext, analyzeBuilt, analyzeRun, analyzeReport, compareSeeds, checksumPairs, groupRuns, recurrenceClass, saveIntegrity, developmentInSave, economicClass, episodesFromSeries, severityOf, confidenceOf, correlate, filesOf, writeAnalysis, writeSeeds, periodOf, sectionOf, DETECTORS, validDate, gini };

if (require.main === module) {
  const args = process.argv.slice(2);
  const option = (name, fallback) => { const i = args.indexOf(name); return i >= 0 ? args[i + 1] : fallback; };
  const outRoot = path.resolve(option('--out', path.join(__dirname, 'reports')));
  const positional = args.slice(1).filter((a, i, all) => !a.startsWith('--') && !['--out', '--name', '--runs'].includes(all[i - 1]));
  const t0 = process.hrtime.bigint();
  const seconds = () => (Number(process.hrtime.bigint() - t0) / 1e9).toFixed(2);
  if (args[0] === 'run') {
    const dir = path.resolve(positional[0]);
    const a = analyzeRun(dir, { save: !args.includes('--no-save') });
    const out = path.join(outRoot, a.experiment_id, 'anomalies');
    writeAnalysis(a, out);
    const m = a.episodes.filter(real);
    console.log(`${out}: ${m.length} episodes (${m.filter(e => e.severity >= 3).length} high or critical, ${m.filter(e => e.category === 'technical' && e.severity >= 3).length} technical errors), ${a.correlations.length} correlations, ${a.episodes.length - m.length} data limitations, ${seconds()} s`);
    process.exit(m.some(e => e.severity >= 4 && e.category === 'technical') ? 1 : 0);
  } else if (args[0] === 'report') {
    const dir = path.resolve(positional[0]);
    const a = analyzeReport(dir);
    const out = path.join(dir, 'anomalies_from_report');
    writeAnalysis(a, out);
    console.log(`${out}: report schemas ${a.report_schemas.join(', ')}; ${a.episodes.filter(real).length} episodes, ${a.episodes.length - a.episodes.filter(real).length} data limitations, ${seconds()} s`);
  } else if (args[0] === 'seeds') {
    const cmp = compareSeeds(positional.map(d => path.resolve(d)), option('--name', 'seeds'), { allowMixed: args.includes('--allow-mixed'), save: !args.includes('--no-save') });
    const out = path.join(outRoot, 'comparisons', `anomalies_${cmp.name}`);
    writeSeeds(cmp, out);
    console.log(`${out}: ${cmp.groups.length} groups, ${cmp.excluded.length} excluded, ${cmp.checksum_pairs.length} checksum pairs, ${seconds()} s`);
  } else if (args[0] === 'archive') {
    const runsDir = path.resolve(option('--runs', path.join(__dirname, 'runs')));
    const dirs = fs.readdirSync(runsDir).map(n => path.join(runsDir, n)).filter(d => fs.existsSync(path.join(d, 'metadata.json')));
    const pairs = checksumPairs(dirs);
    fs.mkdirSync(path.join(outRoot, 'comparisons'), { recursive: true });
    const file = path.join(outRoot, 'comparisons', 'archive_checksums.md');
    fs.writeFileSync(file, ['# Checksum delle corse archiviate, a coppie dello stesso seed', '', 'Stessa identità (chiave di configurazione) e checksum diversi: errore critico (TEC-CHK). Identità diverse: una differenza dice solo da quando il motore si comporta diversamente.', '', mdTable(['Corsa A', 'Corsa B', 'Seed', 'Stessa identità', 'Anni comuni', 'Prima differenza', 'Verdetto'], pairs.map(p => [p.a, p.b, p.seed, p.same_key ? 'sì' : 'no', `${p.common_years} (${p.from}–${p.to})`, p.first_difference ?? 'nessuna', p.verdict])), ''].join('\n'));
    console.log(`${file}: ${pairs.length} pairs, ${pairs.filter(p => p.severity >= 4).length} errors, ${seconds()} s`);
    process.exit(pairs.some(p => p.severity >= 4) ? 1 : 0);
  } else {
    console.error('usage: anomaly.js run RUN_DIR [--no-save] | report REPORT_DIR | seeds RUN_DIR... --name NAME [--allow-mixed] | archive [--runs DIR]');
    process.exit(2);
  }
}
