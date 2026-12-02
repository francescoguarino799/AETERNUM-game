#!/usr/bin/env node
// Why the AI decided what it decided (docs/reports/simulation_lab/PHASE_1_6_REPORT.md). It reads telemetry.jsonl
// (aeternum-ai-telemetry/1, written by `aeternum_sim lab --telemetry`) with the other files of the run, and the causes of
// configs/root_cause_catalog.json. It never runs the engine and never writes into a run.
//   node tools/simulation_lab/telemetry.js run RUN_DIR [--out DIR]
//   node tools/simulation_lab/telemetry.js seeds RUN_DIR ... --name NAME [--out DIR]
// A run without telemetry is said to have none: nothing is rebuilt from other files and called a decision.
'use strict';
const fs = require('fs');
const path = require('path');

const SCHEMA = 'aeternum-decisions/1';
const TELEMETRY_SCHEMA = 'aeternum-ai-telemetry/1';
const CATALOG_FILE = path.join(__dirname, 'configs', 'root_cause_catalog.json');
const GREAT_POWERS = ['ASH', 'AYU', 'HAF', 'KHM', 'TIU', 'OTT', 'UNG', 'FRA'];
const SCENARIO_CONTROL = ['DEL', 'YUA', 'UNG', 'STA'];
const SUBORDINATE = ['vassal', 'tributary', 'appanage', 'imperial_estate', 'confederation_member', 'nominal_suzerainty', 'dominance'];
const MILITARY_ITEMS = ['military', 'reinforcement', 'campaign', 'war'];
const R = () => require('./report.js');

const { lines } = require('./jsonl.js');  // phase 1.9: in pieces, for files longer than a string can be
const whole = file => (fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : null);
const sum = v => v.reduce((a, b) => a + b, 0);
const decadeOf = y => Math.floor((y - 4) / 10) * 10 + 4;  // decades of the reports: 1444-1453, 1454-1463, ...
const field = (row, dotted) => { const [c, k] = dotted.split('.'); return (row && row[c] && row[c][k]) || 0; };
const share = (a, b) => (b ? a / b : null);

// --- reading ------------------------------------------------------------------------------------------------------------
function loadTelemetry(dir) {
  const file = path.join(dir, 'telemetry.jsonl');
  if (!fs.existsSync(file)) return null;
  const all = lines(file);
  const header = all[0] || {};
  if (header.schema !== TELEMETRY_SCHEMA) throw new Error(`${file}: schema ${header.schema}, expected ${TELEMETRY_SCHEMA}`);
  const t = { header, tallies: [], events: [], ledgers: [], alliances: [], bytes: fs.statSync(file).size };
  for (const r of all.slice(1)) {
    if (r.kind === 'tally') t.tallies.push(r);
    else if (r.kind === 'event') { r.year = Number(r.date.slice(0, 4)) - (r.date.slice(5) === '01-01' ? 1 : 0); t.events.push(r); }
    else if (r.kind === 'ledger') t.ledgers.push(r);
    else if (r.kind === 'alliance') t.alliances.push(r);
  }
  return t;
}
const match = (r, q) => Object.entries(q).every(([k, v]) => (typeof v === 'function' ? v(r[k]) : r[k] === v));
const count = (list, q) => sum(list.filter(r => match(r, q)).map(r => r.count || 1));

// The first stretch of at least 20 years without a year of 5 development points (ECO-DEV-W of phase 1.5).
function firstStop(years, minGain = 5, window = 20) {
  let open = null;
  for (const y of years.filter(y => !y.partial)) {
    if (field(y, 'economic.development_gained') < minGain) { open = open || { from: y.year, to: y.year }; open.to = y.year; if (open.to - open.from + 1 >= window) return open.from; }
    else open = null;
  }
  return null;
}

// --- one run ---------------------------------------------------------------------------------------------------------------
function analyzeBuilt(built, options = {}) {
  const { run, snaps } = built;
  const t = loadTelemetry(run.dir);
  const out = { schema: SCHEMA, experiment_id: run.meta.experiment_id, seed: String(run.meta.seed), run: path.basename(run.dir), start: run.meta.start_date, end: run.result.game_date, has_telemetry: Boolean(t) };
  if (!t) { out.missing = 'telemetria non registrata in questa corsa: le decisioni non si ricostruiscono da altri file'; return out; }
  const T = t.tallies;
  out.telemetry_bytes = t.bytes;
  out.years = [...new Set(T.map(r => r.year))].sort((a, b) => a - b);
  out.first_stop = firstStop(run.years);
  const after = r => out.first_stop !== null && r.year >= out.first_stop;
  // Totals by (subsystem, decision, outcome, reason), overall and by decade.
  const totals = new Map();
  for (const r of T) {
    const k = [r.subsystem, r.decision, r.outcome, r.reason].join('|');
    const x = totals.get(k) || { subsystem: r.subsystem, decision: r.decision, outcome: r.outcome, reason: r.reason, count: 0, by_decade: {} };
    x.count += r.count;
    x.by_decade[decadeOf(r.year)] = (x.by_decade[decadeOf(r.year)] || 0) + r.count;
    totals.set(k, x);
  }
  out.totals = [...totals.values()].sort((a, b) => (a.subsystem + a.decision + a.outcome + a.reason < b.subsystem + b.decision + b.outcome + b.reason ? -1 : 1));
  // A. Investment.
  const inv = T.filter(r => r.subsystem === 'investment');
  const census = T.filter(r => r.subsystem === 'investment_census');
  const decades = [...new Set(out.years.map(decadeOf))];
  out.investment = {
    by_decade: decades.map(d => {
      const q = r => decadeOf(r.year) === d;
      const x = inv.filter(q);
      return { decade: d, executed: count(x, { outcome: 'executed' }), payback_exceeds_horizon: count(x, { reason: 'payback_exceeds_horizon' }), insufficient_treasury: count(x, { reason: 'insufficient_treasury' }), monthly_limit_reached: count(x, { reason: 'monthly_limit_reached' }), occupied: count(x, { reason: 'occupied' }), no_gain: count(x, { reason: 'no_gain' }), debt_outstanding: count(x, { reason: 'debt_outstanding' }) };
    }),
    after_stop: out.first_stop === null ? null : { executed: count(inv.filter(after), { outcome: 'executed' }), payback_exceeds_horizon: count(inv.filter(after), { reason: 'payback_exceeds_horizon' }), insufficient_treasury: count(inv.filter(after), { reason: 'insufficient_treasury' }), monthly_limit_reached: count(inv.filter(after), { reason: 'monthly_limit_reached' }), decisions: count(inv.filter(after), { decision: 'invest', outcome: o => o !== 'not_considered' }) },
    census: [...new Set(census.map(r => r.year))].sort((a, b) => a - b).map(y => {
      const c = census.filter(r => r.year === y);
      const p = c.filter(r => r.decision === 'province_payback');
      const sumv = (list, k) => sum(list.map(r => (r.sum || {})[k] || 0));
      const bands = {};
      for (const b of ['within_horizon', 'within_300', 'within_360', 'within_480', 'within_720', 'beyond_720', 'no_gain', 'occupied', 'at_development_max']) bands[b] = count(p, { reason: b });
      const within = p.filter(r => r.reason === 'within_horizon'), beyond = p.filter(r => r.reason.startsWith('within_') && r.reason !== 'within_horizon' || r.reason === 'beyond_720');
      const verdicts = {};
      for (const v of ['first_within_horizon', 'other_province_within_horizon', 'none_within_horizon', 'no_investable_province']) verdicts[v] = count(c.filter(r => r.decision === 'state_summary'), { reason: v });
      return {
        year: y, bands, affordable_within_horizon: sumv(within, 'affordable'), verdicts,
        max_development_within_horizon: within.length ? Math.max(...within.map(r => r.max.development)) : null,
        min_development_beyond_horizon: beyond.length ? Math.min(...beyond.map(r => r.min.development)) : null,
        min_payback_beyond: beyond.length ? Math.min(...beyond.map(r => r.min.payback_months)) : null,
        cumulative: { 240: bands.within_horizon, 300: bands.within_horizon + bands.within_300, 360: bands.within_horizon + bands.within_300 + bands.within_360, 480: bands.within_horizon + bands.within_300 + bands.within_360 + bands.within_480, 720: bands.within_horizon + bands.within_300 + bands.within_360 + bands.within_480 + bands.within_720 },
        ignored_cases: c.filter(r => r.decision === 'state_summary' && r.reason === 'other_province_within_horizon').map(r => ({ tag: r.tag, best: r.first.subject, first_payback: r.first.values.first_payback_months, best_payback: r.first.values.best_payback_months })),
      };
    }),
  };
  // Every rejection for the horizon passed the reserve first (ai.cpp tests the reserve before the return): the money was there.
  out.investment.capital_available_at_payback_rejection = 'sempre: il controllo della riserva precede quello del rientro (src/sim/ai.cpp decide)';
  // B. Treasury.
  const invested = new Map();
  for (const e of t.events.filter(e => e.subsystem === 'investment' && e.outcome === 'executed')) invested.set(`${e.year}|${e.tag}`, (invested.get(`${e.year}|${e.tag}`) || 0) + e.values.cost);
  const flows = t.ledgers.map(l => {
    const inv$ = invested.get(`${l.year}|${l.tag}`) || 0;
    const military = sum(MILITARY_ITEMS.map(k => l.items[k] || 0));
    const monthly = l.months ? l.income / l.months : 0;
    return { year: l.year, tag: l.tag, months: l.months, income: l.income, expenses: l.expenses, military, investments: inv$, balance: l.balance, treasury_start: l.treasury_start, treasury_end: l.treasury_end, other_movements: l.treasury_end - l.treasury_start - l.balance + inv$, spent_share: share(l.expenses + inv$, l.income), treasury_months: monthly > 0 ? l.treasury_end / monthly : null, items: l.items };
  });
  out.flows_rows = flows;
  const byYear = new Map();
  for (const f of flows) { const y = byYear.get(f.year) || { year: f.year, states: 0, income: 0, expenses: 0, investments: 0, military: 0, positive_balance: 0, treasury_start: 0, treasury_end: 0, items: {} }; y.states++; y.income += f.income; y.expenses += f.expenses; y.investments += f.investments; y.military += f.military; if (f.balance > 0) y.positive_balance++; y.treasury_start += f.treasury_start; y.treasury_end += f.treasury_end; for (const [k, v] of Object.entries(f.items)) y.items[k] = (y.items[k] || 0) + v; byYear.set(f.year, y); }
  out.treasury = { by_year: [...byYear.values()].sort((a, b) => a.year - b.year).map(y => ({ ...y, spent_share: share(y.expenses + y.investments, y.income), positive_share: share(y.positive_balance, y.states) })) };
  // High against normal treasuries, in the last full year.
  const lastYear = Math.max(...flows.filter(f => f.months === 12).map(f => f.year));
  const last = flows.filter(f => f.year === lastYear && f.treasury_months !== null && f.income > 0).sort((a, b) => b.treasury_months - a.treasury_months);
  const q = Math.max(1, Math.floor(last.length / 4));
  const group = list => ({ states: list.length, military_share_total: share(sum(list.map(f => f.military)), sum(list.map(f => f.income))), spent_share_total: share(sum(list.map(f => f.expenses + f.investments)), sum(list.map(f => f.income))), treasury_months_median: R().median(list.map(f => f.treasury_months)), spent_share_median: R().median(list.map(f => f.spent_share)), military_share_median: R().median(list.map(f => f.military / f.income)), investments: sum(list.map(f => f.investments)) });
  out.treasury.high_vs_normal = { year: lastYear, high: group(last.slice(0, q)), normal: group(last.slice(q)) };
  out.treasury.after_stop = out.first_stop === null ? null : (() => { const ys = out.treasury.by_year.filter(y => y.year >= out.first_stop); return { years: ys.length, positive_share_median: R().median(ys.map(y => y.positive_share)), treasury_start: ys.length ? ys[0].treasury_start : null, treasury_end: ys.length ? ys[ys.length - 1].treasury_end : null, investments: sum(ys.map(y => y.investments)) }; })();
  // C. War and peace.
  const war = T.filter(r => r.subsystem === 'war');
  out.war = {
    declare: Object.fromEntries([...new Set(war.filter(r => r.decision === 'declare').map(r => `${r.outcome}:${r.reason}`))].sort().map(k => [k, count(war.filter(r => r.decision === 'declare'), { outcome: k.split(':')[0], reason: k.split(':').slice(1).join(':') })])),
    targets: Object.fromEntries([...new Set(war.filter(r => r.decision === 'target').map(r => `${r.outcome}:${r.reason}`))].sort().map(k => [k, count(war.filter(r => r.decision === 'target'), { outcome: k.split(':')[0], reason: k.split(':').slice(1).join(':') })])),
    targets_by_decade: decades.map(d => { const x = war.filter(r => r.decision === 'target' && decadeOf(r.year) === d); return { decade: d, opinion_too_high: count(x, { reason: 'opinion_too_high' }), risk_too_high: count(x, { reason: 'risk_too_high' }), alliance: count(x, { reason: r => r.startsWith('bond:') && r.includes('alliance') }), other_bonds: count(x, { reason: r => r.startsWith('bond:') && !r.includes('alliance') }), pact: count(x, { reason: 'non_aggression_pact' }), truce: count(x, { reason: 'truce' }), cannot_prosecute: count(x, { reason: 'cannot_prosecute' }), eligible: count(x, { outcome: 'selected' }) }; }),
    goals: (() => { const g = {}; for (const e of t.events.filter(e => e.subsystem === 'war' && e.decision === 'goal')) { const x = g[e.reason] = g[e.reason] || { count: 0, computed: 0, min_ratio: null }; x.count++; if (!e.values.given) { x.computed++; const ratio = e.values.development / Math.max(1, e.values.target_development); x.min_ratio = x.min_ratio === null ? ratio : Math.min(x.min_ratio, ratio); } } return g; })(),
    declared: t.events.filter(e => e.subsystem === 'war' && e.decision === 'declare' && e.outcome === 'executed').length,
  };
  const peace = T.filter(r => r.subsystem === 'peace');
  out.peace = {
    builds: count(peace, { decision: 'demands' }),
    annex_not_considered: count(peace, { decision: 'annex', reason: 'no_rule_proposes_annex' }),
    clauses: Object.fromEntries([...new Set(peace.filter(r => r.decision !== 'demands' && r.decision !== 'annex').map(r => `${r.decision}:${r.outcome}:${r.reason}`))].sort().map(k => { const [d, o, ...rs] = k.split(':'); return [k, count(peace, { decision: d, outcome: o, reason: rs.join(':') })]; })),
    goals: Object.fromEntries([...new Set(peace.filter(r => r.decision === 'demands').map(r => r.reason))].sort().map(g => [g, count(peace, { decision: 'demands', reason: g })])),
    annex_in_treaties: (run.extra && run.extra.wars ? run.extra.wars : []).filter(w => (w.clauses || '').split(' ').some(c => c.startsWith('annex:'))).length,
    treaties: (run.extra && run.extra.wars ? run.extra.wars : []).filter(w => !w.ongoing).length,
  };
  // D. Alliances.
  const alliance = T.filter(r => r.subsystem === 'alliance');
  out.alliances = {
    created: t.events.filter(e => e.subsystem === 'alliance' && e.outcome === 'executed').length,
    created_by_decade: decades.map(d => ({ decade: d, created: t.events.filter(e => e.subsystem === 'alliance' && e.outcome === 'executed' && decadeOf(e.year) === d).length, limit_reached: count(alliance.filter(r => decadeOf(r.year) === d), { reason: 'alliance_limit' }), no_candidate: count(alliance.filter(r => decadeOf(r.year) === d), { reason: 'no_candidate_with_opinion' }) })),
    pairs: new Set(t.alliances.map(a => `${a.a}|${a.b}`)).size,
    months_in_force: sum(t.alliances.map(a => a.months_in_force)),
    months_never_evaluated: sum(t.alliances.filter(a => a.dissolution.outcome === 'not_considered').map(a => a.dissolution.months)),
    ended_in_run: run.events.filter(e => e.kind === 'bond_ended' && e.type === 'alliance').length,
  };
  // E. Great powers, decade by decade.
  const relationsAt = date => R().relationsAt(run, date);
  const statesAt = new Map(snaps.filter(s => s.states).map(s => [s.date, new Map(s.states.map(r => [r.tag, r]))]));
  const cls = catalog().great_power_classes;
  out.great_powers = [];
  for (const tag of options.great_powers || GREAT_POWERS) {
    for (const d of decades) {
      const x = T.filter(r => r.tag === tag && decadeOf(r.year) === d);
      const dEnd = `${d + 10}-01-01`, dStart = `${d}-01-01`;
      const before = (statesAt.get(dStart) || new Map()).get(tag), after = (statesAt.get(dEnd) || new Map()).get(tag);
      const subordinate = relationsAt(dEnd > run.result.game_date ? run.result.game_date : dEnd).some(r => r.a === tag && SUBORDINATE.includes(r.type));
      const declares = x.filter(r => r.subsystem === 'war' && r.decision === 'declare');
      const evaluated = count(declares, { outcome: o => o !== 'not_considered' });
      const executed = t.events.filter(e => e.tag === tag && e.subsystem === 'war' && e.decision === 'declare' && e.outcome === 'executed' && decadeOf(e.year) === d).length;
      const eligible = count(x, { subsystem: 'war', decision: 'target', outcome: 'selected' });
      const poor = count(declares, { reason: r => r === 'insufficient_treasury' || r === 'unstable' });
      const gained = before && after ? after.provinces - before.provinces : null;
      const invested = t.events.filter(e => e.tag === tag && e.subsystem === 'investment' && decadeOf(e.year) === d).length;
      let k = null;
      if (subordinate) k = 'subordinate';
      else if (evaluated === 0) k = 'no_decision_cycle';
      else if (executed > 0 && (gained === null || gained <= 0)) k = 'active_without_territory';
      else if (eligible > 0 && executed === 0) k = 'evaluates_and_rejects';
      else if (poor * 2 >= evaluated) k = 'opportunity_without_resources';
      else if (invested > 0) k = 'investing';
      else if (eligible === 0) k = 'no_opportunity';
      else k = 'resources_without_decisions';
      const reasons = {};
      for (const r of x.filter(r => r.subsystem === 'war' && r.decision === 'target')) reasons[r.reason] = (reasons[r.reason] || 0) + r.count;
      const ledger = flows.filter(f => f.tag === tag && decadeOf(f.year) === d);
      const dominant = Object.entries(reasons).sort((p, q) => q[1] - p[1])[0];
      out.great_powers.push({ tag, decade: d, class: k, class_name: cls.names[k], dominant_target_reason: dominant ? dominant[0] : null, evaluated, not_considered: count(declares, { outcome: 'not_considered' }), executed, eligible_targets: eligible, target_reasons: reasons, poor, invested, investment_rejected_payback: count(x, { subsystem: 'investment', reason: 'payback_exceeds_horizon' }), provinces_gained: gained, treasury_months_end: ledger.length ? ledger[ledger.length - 1].treasury_months : null, spent_share: ledger.length ? share(sum(ledger.map(f => f.expenses + f.investments)), sum(ledger.map(f => f.income))) : null, alliances: count(x, { subsystem: 'alliance', outcome: 'executed' }) });
    }
  }
  // Moscow and the controls of the scenario.
  const mos = T.filter(r => r.tag === 'MOS');
  out.moscow = { subsystems: Object.fromEntries([...new Set(mos.map(r => `${r.subsystem}:${r.decision}:${r.outcome}`))].sort().map(k => { const [s, d, o] = k.split(':'); return [k, count(mos, { subsystem: s, decision: d, outcome: o })]; })), wars_declared: t.events.filter(e => e.tag === 'MOS' && e.subsystem === 'war' && e.decision === 'declare' && e.outcome === 'executed').length, invested: t.events.filter(e => e.tag === 'MOS' && e.subsystem === 'investment').length, civil_war_reasons: mos.filter(r => /civil/.test(r.reason)).length };
  const ctl = Object.entries(run.scenario.provinces).filter(([, p]) => p.controller && p.controller !== p.owner).map(([id, p]) => ({ province: id, owner: p.owner, controller: p.controller }));
  out.scenario_control = { provinces: ctl, by_state: SCENARIO_CONTROL.map(tag => ({ tag, provinces_controlled_by_others_in_scenario: ctl.filter(c => c.owner === tag).length, investment_failed_occupied: count(T, { tag, subsystem: 'investment', reason: 'occupied' }), census_occupied: count(T, { tag, subsystem: 'investment_census', reason: 'occupied' }) })) };
  out.causes = evaluateCauses(out);
  Object.defineProperty(out, 'tallies', { value: T, enumerable: false });  // for the CSV of every tally, not repeated in the summary
  return out;
}

let catalogCache = null;
function catalog() { if (!catalogCache) catalogCache = JSON.parse(fs.readFileSync(CATALOG_FILE, 'utf8')); return catalogCache; }

// Each test returns { pass: true | false | null, measured }. null: the run has not the data.
const TESTS = {
  // The horizon is the reason when, after the stop, nine rejections in ten are for it and almost no province is left within it.
  A1: a => { const s = a.investment.after_stop; const c = a.investment.census.filter(x => s && x.year >= a.first_stop); if (!c.length || !s) return { pass: null, measured: { census: c.length, first_stop: a.first_stop } }; const last = c[c.length - 1]; const investable = sum(['within_horizon', 'within_300', 'within_360', 'within_480', 'within_720', 'beyond_720'].map(b => last.bands[b])); const payShare = share(s.payback_exceeds_horizon, s.payback_exceeds_horizon + s.insufficient_treasury); const within = share(last.bands.within_horizon, investable); return { pass: payShare >= 0.9 && within <= 0.02, measured: { census_year: last.year, payback_share_of_rejections_after_stop: payShare, within_horizon_share_last_census: within, within_horizon_last_census: last.bands.within_horizon, investable_last_census: investable, valid_with_horizon: last.cumulative, max_development_within_horizon: Math.max(...c.map(x => x.max_development_within_horizon ?? 0)), min_payback_beyond: Math.min(...c.map(x => x.min_payback_beyond ?? 1e9)) } }; },
  A2: a => { const v = a.investment.census.map(x => x.verdicts); if (!v.length) return { pass: null, measured: {} }; const other = sum(v.map(x => x.other_province_within_horizon)), all = sum(v.map(x => sum(Object.values(x)))); return { pass: other > 0, measured: { other_province_within_horizon: other, state_censuses: all, share: share(other, all) } }; },
  A3: a => { const s = a.investment.after_stop; if (!s) return { pass: null, measured: {} }; return { pass: s.insufficient_treasury > s.payback_exceeds_horizon, measured: { insufficient_treasury: s.insufficient_treasury, payback_exceeds_horizon: s.payback_exceeds_horizon, before_stop_treasury: sum(a.investment.by_decade.filter(d => d.decade < a.first_stop).map(d => d.insufficient_treasury)) } }; },
  A4: a => { const s = a.investment.after_stop; if (!s) return { pass: null, measured: {} }; return { pass: share(s.monthly_limit_reached, s.decisions) >= 0.1, measured: { monthly_limit_reached: s.monthly_limit_reached, decisions: s.decisions, share: share(s.monthly_limit_reached, s.decisions) } }; },
  A5: a => { const n = sum(a.investment.by_decade.map(d => d.occupied)); return { pass: n > 0, measured: { investment_failed_occupied: n } }; },
  B1: a => { const s = a.treasury.after_stop; if (!s || !s.years) return { pass: null, measured: {} }; return { pass: s.positive_share_median >= 0.5 && s.treasury_end > s.treasury_start, measured: s }; },
  B2: a => { const h = a.treasury.high_vs_normal; if (!h.high.states || !h.normal.states) return { pass: null, measured: h }; return { pass: h.high.military_share_total <= h.normal.military_share_total, measured: h }; },
  C1: a => { if (!a.peace.builds) return { pass: null, measured: a.peace }; return { pass: a.peace.annex_not_considered === a.peace.builds && a.peace.annex_in_treaties === 0, measured: { builds: a.peace.builds, annex_not_considered: a.peace.annex_not_considered, annex_in_treaties: a.peace.annex_in_treaties, treaties: a.peace.treaties } }; },
  C2: a => { const g = a.war.goals; const v = g.vassalize; if (!Object.keys(g).length) return { pass: null, measured: g }; const computed = Object.fromEntries(Object.entries(g).map(([k, x]) => [k, x.computed])); const top = Object.entries(computed).sort((x, y) => y[1] - x[1])[0][0]; return { pass: Boolean(v) && (v.min_ratio === null || v.min_ratio >= 4) && top === 'vassalize', measured: { goals_computed: computed, vassalize_min_ratio: v ? v.min_ratio : null, most_frequent: top } }; },
  C3: a => { const c = a.peace.clauses; const key = k => Object.entries(c).filter(([x]) => x.startsWith(k)).reduce((s, [, n]) => s + n, 0); const notAsked = key('cede_province:not_considered') + key('cede_province:unavailable'); const budget = key('cede_province:rejected'); const chosen = key('cede_province:selected'); if (!a.peace.builds) return { pass: null, measured: {} }; return { pass: notAsked + budget > chosen, measured: { cede_not_asked: notAsked, cede_over_budget_or_invalid: budget, cede_selected: chosen, builds: a.peace.builds } }; },
  C4: a => { const t = a.war.targets; const g = k => Object.entries(t).filter(([x]) => x.includes(k)).reduce((s, [, n]) => s + n, 0); const soft = g('opinion_too_high') + g('risk_too_high'), hard = g('bond:') + g('non_aggression_pact') + g('truce'); if (!soft && !hard) return { pass: null, measured: t }; return { pass: soft > hard, measured: { opinion_and_risk: soft, bonds_pacts_truces: hard, eligible: g('selected:eligible') } }; },
  C5: a => ({ pass: null, measured: { seed: a.seed, territorial_goals: (a.war.goals.territory || { computed: 0 }).computed + (a.war.goals.claim || { count: 0 }).count, cede_selected: Object.entries(a.peace.clauses).filter(([k]) => k.startsWith('cede_province:selected')).reduce((s, [, n]) => s + n, 0) } }),
  D1: a => { if (!a.alliances.pairs) return { pass: null, measured: a.alliances }; return { pass: a.alliances.months_never_evaluated === a.alliances.months_in_force && a.alliances.ended_in_run === 0, measured: { pairs: a.alliances.pairs, months_in_force: a.alliances.months_in_force, months_never_evaluated: a.alliances.months_never_evaluated, ended: a.alliances.ended_in_run } }; },
  D2: a => { const d = a.war.targets_by_decade.filter(x => x.decade + 9 <= Number(a.end.slice(0, 4))); if (d.length < 2) return { pass: null, measured: {} }; return { pass: d[d.length - 1].alliance > d[0].alliance, measured: { first_decade: d[0].alliance, last_decade: d[d.length - 1].alliance, ratio: share(d[d.length - 1].alliance, d[0].alliance) } }; },
  D3: a => ({ pass: a.alliances.created > 0 && sum(a.alliances.created_by_decade.map(d => d.limit_reached)) > 0, measured: { created: a.alliances.created, limit_reached: sum(a.alliances.created_by_decade.map(d => d.limit_reached)) } }),
  M1: a => { const m = a.moscow.subsystems; const evaluated = Object.entries(m).filter(([k]) => k.startsWith('war:declare:') && !k.endsWith(':not_considered')).reduce((s, [, n]) => s + n, 0); if (!Object.keys(m).length) return { pass: null, measured: m }; return { pass: evaluated > 0 && a.moscow.civil_war_reasons === 0, measured: { war_evaluations: evaluated, wars_declared: a.moscow.wars_declared, investments: a.moscow.invested, reasons_naming_a_civil_war: a.moscow.civil_war_reasons } }; },
  E1: a => { const g = a.great_powers.filter(x => x.evaluated || x.class === 'subordinate'); if (!g.length) return { pass: null, measured: {} }; const none = g.filter(x => x.class === 'no_opportunity'); const bonds = none.filter(x => (x.dominant_target_reason || '').startsWith('bond:')); const dominant = {}; for (const x of none) { const k = `${x.tag}:${x.dominant_target_reason || 'no_neighbour_evaluated'}`; dominant[k] = (dominant[k] || 0) + 1; } const byClass = {}; for (const x of g) byClass[x.class] = (byClass[x.class] || 0) + 1; return { pass: none.length * 2 > g.length, measured: { decades: g.length, by_class: byClass, no_opportunity: none.length, of_which_dominant_bond: bonds.length, dominant_by_state: dominant } }; },
  S1: a => { const n = sum(a.scenario_control.by_state.map(x => x.investment_failed_occupied + x.census_occupied)); return { pass: n > 0, measured: a.scenario_control.by_state } ; },
};
function evaluateCauses(a) { return catalog().causes.map(c => ({ id: c.id, ...(TESTS[c.test] ? TESTS[c.test](a) : { pass: null, measured: {} }) })); }

// What the runs together say of each cause.
function statusOf(cause, results, extra = null) {
  const known = results.filter(r => r.pass !== null);
  if (extra) return extra;
  if (!known.length) return 'Unresolved';
  const passed = known.filter(r => r.pass).length;
  if (passed === known.length && cause.code.proved) return 'Verified';
  if (passed === known.length || (cause.code.proved && passed * 2 > known.length)) return 'Strong Evidence';
  if (passed > 0) return 'Probable';
  return 'Hypothesis';
}
function combine(analyses) {
  const cat = catalog();
  return cat.causes.map(c => {
    const per = analyses.filter(a => a.has_telemetry).map(a => ({ seed: a.seed, ...a.causes.find(x => x.id === c.id) }));
    let extra = null;
    if (c.id === 'C5') {
      const seven = per.find(p => p.seed === '7'), others = per.filter(p => p.seed !== '7');
      if (!seven || !others.length) extra = 'Unresolved';
      else {
        const more = others.every(o => seven.measured.territorial_goals > o.measured.territorial_goals && seven.measured.cede_selected > o.measured.cede_selected);
        per.forEach(p => { p.pass = p.seed === '7' ? more : null; });
        extra = more ? 'Probable' : 'Hypothesis';
      }
    }
    const status = statusOf(c, per, extra);
    return { id: c.id, criticality: c.criticality, subsystem: c.subsystem, description: c.description, code: c.code, criterion: c.criterion, alternatives: c.alternatives, excluded_when: c.excluded_when, status, contradicted: per.some(p => p.pass === false) && status === 'Hypothesis', per_seed: per };
  });
}

// --- writing -------------------------------------------------------------------------------------------------------------------
const csvCell = v => { if (v === null || v === undefined) return ''; const s = typeof v === 'object' ? JSON.stringify(v) : String(v); return /[",\n;]/.test(s) ? `"${s.replace(/"/g, '""')}"` : s; };
const csv = (head, rows) => [head.join(','), ...rows.map(r => r.map(csvCell).join(','))].join('\n') + '\n';
const cell = v => String(v === null || v === undefined ? 'n.d.' : v).replace(/\|/g, '/');
const md = (head, rows) => [`| ${head.join(' | ')} |`, `|${head.map(() => '---').join('|')}|`, ...rows.map(r => `| ${r.map(cell).join(' | ')} |`)].join('\n');
const n = v => (v === null || v === undefined ? 'n.d.' : typeof v === 'number' ? (Number.isInteger(v) ? v.toLocaleString('it-IT') : v.toLocaleString('it-IT', { maximumFractionDigits: 2 })) : v);
const pct = v => (v === null || v === undefined ? 'n.d.' : `${(v * 100).toLocaleString('it-IT', { maximumFractionDigits: 1 })}%`);

function filesOf(a, tallies) {
  const f = {};
  if (!a.has_telemetry) { f['decisions.md'] = `# Decisioni dell'IA: ${a.experiment_id}\n\n${a.missing}.\n`; f['decision_summary.json'] = JSON.stringify(a, null, 1) + '\n'; return f; }
  const { flows_rows, ...summary } = a;
  f['decision_summary.json'] = JSON.stringify({ ...summary, causes_status: combine([a]).map(c => ({ id: c.id, status: c.status })) }, null, 1) + '\n';
  f['decision_summary.csv'] = csv(['subsystem', 'decision', 'outcome', 'reason', 'count', 'by_decade'], a.totals.map(x => [x.subsystem, x.decision, x.outcome, x.reason, x.count, x.by_decade]));
  f['decision_reasons.csv'] = csv(['year', 'tag', 'subsystem', 'decision', 'outcome', 'reason', 'count', 'first_date', 'first_subject', 'first_values', 'min', 'max', 'sum'], tallies.map(r => [r.year, r.tag, r.subsystem, r.decision, r.outcome, r.reason, r.count, r.first.date, r.first.subject, r.first.values, r.min, r.max, r.sum]));
  f['treasury_flows.csv'] = csv(['year', 'tag', 'months', 'income', 'expenses', 'military', 'investments', 'balance', 'treasury_start', 'treasury_end', 'other_movements_derived', 'spent_share', 'treasury_months', 'items'], flows_rows.map(r => [r.year, r.tag, r.months, r.income, r.expenses, r.military, r.investments, r.balance, r.treasury_start, r.treasury_end, r.other_movements, r.spent_share, r.treasury_months, r.items]));
  f['investment_census.csv'] = csv(['year', 'within_240', 'within_300', 'within_360', 'within_480', 'within_720', 'beyond_720', 'no_gain', 'occupied', 'at_development_max', 'affordable_within_240', 'first_within_horizon', 'other_province_within_horizon', 'none_within_horizon', 'no_investable_province', 'max_development_within_240', 'min_development_beyond_240'],
    a.investment.census.map(c => [c.year, c.bands.within_horizon, c.bands.within_300, c.bands.within_360, c.bands.within_480, c.bands.within_720, c.bands.beyond_720, c.bands.no_gain, c.bands.occupied, c.bands.at_development_max, c.affordable_within_horizon, c.verdicts.first_within_horizon, c.verdicts.other_province_within_horizon, c.verdicts.none_within_horizon, c.verdicts.no_investable_province, c.max_development_within_horizon, c.min_development_beyond_horizon]));
  f['great_powers.csv'] = csv(['tag', 'decade', 'class', 'dominant_target_reason', 'evaluated', 'not_considered', 'executed', 'eligible_targets', 'poor', 'invested', 'investment_rejected_payback', 'provinces_gained', 'treasury_months_end', 'spent_share', 'alliances', 'target_reasons'], a.great_powers.map(g => [g.tag, g.decade, g.class, g.dominant_target_reason, g.evaluated, g.not_considered, g.executed, g.eligible_targets, g.poor, g.invested, g.investment_rejected_payback, g.provinces_gained, g.treasury_months_end, g.spent_share, g.alliances, g.target_reasons]));
  const causes = combine([a]);
  f['root_causes.json'] = JSON.stringify({ schema: 'aeternum-root-causes/1', experiment_id: a.experiment_id, seeds: [a.seed], causes }, null, 1) + '\n';
  const m = [`# Decisioni dell'IA: ${a.experiment_id}`, '', `Seed ${a.seed}, dal ${a.start} al ${a.end}. Fonte: \`telemetry.jsonl\` (${TELEMETRY_SCHEMA}, ${n(Math.round(a.telemetry_bytes / 1048576))} MB). Primo arresto dello sviluppo: ${a.first_stop ?? 'non osservato'}.`, ''];
  m.push('## Investimenti', '', md(['Decennio', 'Eseguiti', 'Rientro oltre 240 mesi', 'Tesoro sotto la riserva', 'Limite mensile', 'Provincia occupata'], a.investment.by_decade.map(d => [d.decade, n(d.executed), n(d.payback_exceeds_horizon), n(d.insufficient_treasury), n(d.monthly_limit_reached), n(d.occupied)])), '');
  m.push('**Censimento delle province** (dicembre prima di ogni rilevazione decennale): quante rientrerebbero con orizzonti diversi.', '', md(['Anno', '≤ 240', '≤ 300', '≤ 360', '≤ 480', '≤ 720', 'Oltre', 'Occupate', 'Al massimo', 'Entro 240 e pagabili', 'Stati: la prima esaminata rientra', 'Stati: rientra un\'altra', 'Stati: nessuna rientra'], a.investment.census.map(c => [c.year, n(c.cumulative[240]), n(c.cumulative[300]), n(c.cumulative[360]), n(c.cumulative[480]), n(c.cumulative[720]), n(c.bands.beyond_720), n(c.bands.occupied), n(c.bands.at_development_max), n(c.affordable_within_horizon), n(c.verdicts.first_within_horizon), n(c.verdicts.other_province_within_horizon), n(c.verdicts.none_within_horizon)])), '');
  m.push('## Tesorerie', '', md(['Anno', 'Stati', 'Entrate', 'Uscite', 'Militare', 'Investimenti', 'Quota spesa', 'Stati in attivo'], a.treasury.by_year.filter((y, i) => i % 10 === 0 || i === a.treasury.by_year.length - 1).map(y => [y.year, y.states, n(Math.round(y.income / 1000)), n(Math.round(y.expenses / 1000)), n(Math.round(y.military / 1000)), n(Math.round(y.investments / 1000)), pct(y.spent_share), pct(y.positive_share)])), '', 'Importi in d.c. (millesimi divisi per mille).', '');
  const hv = a.treasury.high_vs_normal;
  m.push(`**Tesori alti contro normali, ${hv.year}:** quartile più ricco ${hv.high.states} Stati, mediana ${n(Math.round(hv.high.treasury_months_median))} mesi, spesa ${pct(hv.high.spent_share_median)}, militare ${pct(hv.high.military_share_median)}; gli altri ${hv.normal.states}, ${n(Math.round(hv.normal.treasury_months_median))} mesi, spesa ${pct(hv.normal.spent_share_median)}, militare ${pct(hv.normal.military_share_median)}.`, '');
  m.push('## Guerre', '', md(['Esito della valutazione', 'Volte'], Object.entries(a.war.declare).map(([k, v]) => [k, n(v)])), '', md(['Bersaglio', 'Volte'], Object.entries(a.war.targets).sort((x, y) => y[1] - x[1]).map(([k, v]) => [k, n(v)])), '', md(['Obiettivo', 'Guerre', 'Calcolati dall\'IA', 'Rapporto minimo di sviluppo'], Object.entries(a.war.goals).map(([k, v]) => [k, v.count, v.computed, v.min_ratio === null ? 'n.d.' : v.min_ratio.toFixed(2)])), '');
  m.push('## Paci', '', `Richieste costruite ${n(a.peace.builds)}; annessione non considerata ${n(a.peace.annex_not_considered)} volte; annessioni nei trattati ${a.peace.annex_in_treaties} su ${a.peace.treaties}.`, '', md(['Clausola:esito:motivo', 'Volte'], Object.entries(a.peace.clauses).map(([k, v]) => [k, n(v)])), '');
  m.push('## Alleanze', '', `Coppie in vigore ${a.alliances.pairs}; mesi di alleanza ${n(a.alliances.months_in_force)}, mai valutati per lo scioglimento ${n(a.alliances.months_never_evaluated)}; create nella corsa ${a.alliances.created}; finite ${a.alliances.ended_in_run}.`, '');
  m.push('## Grandi potenze', '', md(['Stato', 'Decennio', 'Classe', 'Motivo dominante dei bersagli scartati', 'Valutazioni', 'Bersagli idonei', 'Guerre', 'Investimenti', 'Province', 'Mesi di tesoro'], a.great_powers.map(g => [g.tag, g.decade, g.class_name, g.dominant_target_reason, g.evaluated, g.eligible_targets, g.executed, g.invested, g.provinces_gained, g.treasury_months_end === null ? 'n.d.' : Math.round(g.treasury_months_end)])), '');
  m.push('## Cause', '', md(['ID', 'Criticità', 'Stato', 'Misurato'], causes.map(c => [c.id, c.criticality, c.status, JSON.stringify(c.per_seed[0] ? c.per_seed[0].measured : {})])), '');
  f['decisions.md'] = m.join('\n') + '\n';
  return f;
}

function writeSeeds(analyses, name, outRoot) {
  const out = path.join(outRoot, 'comparisons', `decisions_${name}`);
  fs.mkdirSync(out, { recursive: true });
  const causes = combine(analyses);
  const keys = [...new Set(analyses.map(a => a.config_key))];
  fs.writeFileSync(path.join(out, 'root_causes.json'), JSON.stringify({ schema: 'aeternum-root-causes/1', name, runs: analyses.map(a => ({ run: a.run, seed: a.seed, end: a.end, has_telemetry: a.has_telemetry })), configurations: keys.length, causes }, null, 1) + '\n');
  const rows = [];
  for (const a of analyses.filter(x => x.has_telemetry)) for (const x of a.totals) rows.push([a.seed, x.subsystem, x.decision, x.outcome, x.reason, x.count]);
  fs.writeFileSync(path.join(out, 'decision_summary.csv'), csv(['seed', 'subsystem', 'decision', 'outcome', 'reason', 'count'], rows));
  const m = [`# Decisioni dell'IA tra seed: ${name}`, '', md(['Corsa', 'Seed', 'Fine', 'Telemetria'], analyses.map(a => [a.run, a.seed, a.end, a.has_telemetry ? 'sì' : 'no'])), ''];
  if (keys.length > 1) m.push(`**Attenzione: ${keys.length} identità diverse del motore.**`, '');
  m.push('## Stato delle cause', '', md(['ID', 'Criticità', 'Stato', ...analyses.filter(a => a.has_telemetry).map(a => `seed ${a.seed}`)], causes.map(c => [c.id, c.criticality, c.status + (c.contradicted ? ' (smentita dai dati)' : ''), ...c.per_seed.map(p => (p.pass === null ? 'n.d.' : p.pass ? 'sì' : 'no'))])), '');
  for (const c of causes) m.push(`### ${c.id}: ${c.status}`, '', c.description, '', `Criterio: ${c.criterion}`, '', ...c.per_seed.map(p => `- seed ${p.seed}: ${p.pass === null ? 'n.d.' : p.pass ? 'sostenuta' : 'non sostenuta'}; ${JSON.stringify(p.measured)}`), '');
  fs.writeFileSync(path.join(out, 'seeds.md'), m.join('\n') + '\n');
  return { out, causes };
}

// For report.js: a short section in each decennial report, the causes in the final one.
function sectionOf(a, snap, previous, final) {
  if (!a) return [];
  if (!a.has_telemetry) return ['## 13. Decisioni dell\'IA (fase 1.6)', '', `${a.missing}.`, ''];
  const y0 = previous ? Number(previous.date.slice(0, 4)) : Number(a.start.slice(0, 4)), y1 = Number(snap.date.slice(0, 4)) - (snap.date.endsWith('-01-01') ? 1 : 0);
  const inPeriod = x => x.year >= y0 && x.year <= y1;
  const tot = (sub, dec, q) => sum(a.totals.filter(x => x.subsystem === sub && x.decision === dec && match(x, q)).map(x => sum(Object.entries(x.by_decade).filter(([d]) => Number(d) >= decadeOf(y0) && Number(d) <= decadeOf(y1)).map(([, v]) => v))));
  const out = ['## 13. Decisioni dell\'IA (fase 1.6)', '', `Dalla telemetria, anni ${y0}–${y1} (per decennio). Investimenti eseguiti ${n(tot('investment', 'invest', { outcome: 'executed' }))}, respinti per il rientro ${n(tot('investment', 'invest', { reason: 'payback_exceeds_horizon' }))}, per la riserva ${n(tot('investment', 'invest', { reason: 'insufficient_treasury' }))}. Guerre dichiarate ${n(tot('war', 'declare', { outcome: 'executed' }))}, valutazioni senza bersaglio ${n(tot('war', 'declare', { reason: 'no_eligible_target' }))}; bersagli bloccati da un'alleanza ${n(tot('war', 'target', { reason: r => r.startsWith('bond:') && r.includes('alliance') }))}. Alleanze create ${n(tot('alliance', 'seek', { outcome: 'executed' }))}. Registro completo in \`decisions/\`.`, ''];
  if (final) out.push(md(['Causa', 'Stato'], combine([a]).map(c => [`${c.id} (${c.criticality})`, c.status])), '');
  void inPeriod;
  return out;
}

module.exports = { SCHEMA, loadTelemetry, analyzeBuilt, combine, filesOf, writeSeeds, sectionOf, firstStop, TESTS, statusOf, catalog };

if (require.main === module) {
  const args = process.argv.slice(2);
  const option = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
  const outRoot = path.resolve(option('--out', path.join(__dirname, 'reports')));
  const positional = args.slice(1).filter((x, i, all) => !x.startsWith('--') && !['--out', '--name'].includes(all[i - 1]));
  const initialFor = dir => { const meta = whole(path.join(dir, 'metadata.json')); const g = meta ? path.join(__dirname, 'runs', `initial_${meta.seed}`) : null; return g && fs.existsSync(g) ? g : null; };
  const analyze = dir => { const built = R().buildRun(dir, initialFor(dir), { diagnostics: false }); const a = analyzeBuilt(built); a.config_key = built.run.meta.config_key; return { a, tallies: a.has_telemetry ? loadTelemetry(dir).tallies : [] }; };
  const t0 = Date.now();
  if (args[0] === 'run') {
    const { a, tallies } = analyze(path.resolve(positional[0]));
    const out = path.join(outRoot, a.experiment_id, 'decisions');
    fs.mkdirSync(out, { recursive: true });
    for (const [k, v] of Object.entries(filesOf(a, tallies))) fs.writeFileSync(path.join(out, k), v);
    console.log(`${out}: ${a.has_telemetry ? `${a.totals.length} decision kinds, first stop ${a.first_stop}` : 'no telemetry'}, ${((Date.now() - t0) / 1000).toFixed(1)} s`);
  } else if (args[0] === 'seeds') {
    const analyses = positional.map(d => analyze(path.resolve(d)).a);
    const { out, causes } = writeSeeds(analyses, option('--name', 'seeds'), outRoot);
    console.log(`${out}: ${causes.map(c => `${c.id} ${c.status}`).join(', ')}; ${((Date.now() - t0) / 1000).toFixed(1)} s`);
  } else {
    console.error('usage: telemetry.js run RUN_DIR | seeds RUN_DIR... --name NAME');
    process.exit(2);
  }
}
