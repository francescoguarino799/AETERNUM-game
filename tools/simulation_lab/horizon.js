#!/usr/bin/env node
// Phase 1.7: the same seeds under three payback horizons (docs/reports/simulation_lab/PHASE_1_7_REPORT.md). It reads the runs
// (files, telemetry, final save) through report.js, anomaly.js and telemetry.js, compares each horizon with the 240 months
// of the same seed, and never runs the engine.
//   node tools/simulation_lab/horizon.js compare RUN_DIR ... --name NAME [--by horizon|policy] [--out DIR]
// The horizon of a run is read from its metadata (flags "investment_payback_months=N"; none: 240, the game).
'use strict';
const fs = require('fs');
const path = require('path');

const R = () => require('./report.js');
const A = () => require('./anomaly.js');
const T = () => require('./telemetry.js');
const GREAT_POWERS = ['ASH', 'AYU', 'HAF', 'KHM', 'TIU', 'OTT', 'UNG', 'FRA'];
const SCENARIO_CONTROL = ['DEL', 'UNG', 'YUA'];
// The dates of the decade tables: every ten years from the start and, when the run ends inside a decade, the start of the
// year after its last full year (phase 1.9: 1822 stands for the end of 1821). A run of a century gives 1444 ... 1544.
function datesFor(startYear, lastFullYear) {
  const d = [];
  for (let y = startYear; y - 1 <= lastFullYear; y += 10) d.push(y);
  if (d[d.length - 1] !== lastFullYear + 1) d.push(lastFullYear + 1);
  return d;
}
// Stretches of at least 20 years without a year of 5 development points (the rule of ECO-DEV-W), and the years after the
// first stop with 5 points or more: whether development stops once, stops again, or comes back.
function stopsOf(years, minGain = 5, window = 20) {
  const stops = [];
  let open = null;
  for (const y of years) {
    if (field(y, 'economic.development_gained') < minGain) { open = open || { from: y.year, to: y.year }; open.to = y.year; }
    else { if (open && open.to - open.from + 1 >= window) stops.push(open); open = null; }
  }
  if (open && open.to - open.from + 1 >= window) stops.push({ ...open, open_at_end: true });
  const first = stops.length ? stops[0].from : null;
  const revivals = first === null ? [] : years.filter(y => y.year > first && field(y, 'economic.development_gained') >= minGain).map(y => ({ year: y.year, gained: field(y, 'economic.development_gained') }));
  return { stops, revivals };
}
const MILITARY_ITEMS = ['military', 'reinforcement', 'campaign', 'war'];
const SUBORDINATE = ['vassal', 'tributary', 'appanage', 'imperial_estate', 'confederation_member', 'nominal_suzerainty', 'dominance'];

const sum = v => v.reduce((a, b) => a + b, 0);
const share = (a, b) => (b ? a / b : null);
const whole = f => (fs.existsSync(f) ? JSON.parse(fs.readFileSync(f, 'utf8')) : null);
const field = (row, dotted) => { const [c, k] = dotted.split('.'); return (row && row[c] && row[c][k]) || 0; };
const horizonOf = meta => { const f = (meta.flags || []).find(x => x.startsWith('investment_payback_months=')); return f ? Number(f.split('=')[1]) : 240; };
// Phase 1.8: the economic policy of a run, from its flags; none: baseline, the game.
const policyOf = meta => { const f = (meta.flags || []).find(x => x.startsWith('economic_policy=')); return f ? f.split('=')[1] : 'baseline'; };
// Thousandths of a ducato di conto to ducati.
const dc = m => (m === null || m === undefined ? null : m / 1000);

// The highest level a province can be bought up to under a horizon, when its gain is the nominal one (economy.json).
function capFor(horizon, rules = { base: 3, at_base: 144, growth: 0.5 }) {
  let d = rules.base;
  while (rules.at_base * (1 + rules.growth * (d - rules.base)) <= horizon) d++;
  return d;  // the level reached by buying the last point allowed
}

function analyzeRun(dir) {
  const built = R().buildRun(dir, null, {});  // with the anomalies and the decisions
  const { run, snaps } = built;
  const meta = run.meta, horizon = horizonOf(meta);
  const tele = T().loadTelemetry(dir);
  if (!tele) throw new Error(`${dir}: no telemetry (phase 1.7 runs are made with --telemetry)`);
  const save = whole(path.join(dir, 'final.save.json'));
  const state = save ? save.state : null;
  const startYear = Number(meta.start_date.slice(0, 4));
  const years = run.years.filter(y => !y.partial);
  const DATES = datesFor(startYear, years.length ? years[years.length - 1].year : startYear - 1);
  // Investments, one by one, from the telemetry events.
  const inv = tele.events.filter(e => e.subsystem === 'investment' && e.outcome === 'executed').map(e => ({ ...e, y: Number(e.date.slice(0, 4)) }));
  const invested = new Set(inv.map(e => e.subject));
  const endSerial = R().toSerial(run.result.game_date);
  const recovered = inv.filter(e => e.values.gain > 0 && e.values.gain * ((endSerial - R().toSerial(e.date)) / 30.436875) >= e.values.cost).length;
  // Allowed by the rule: passed the horizon test (executed, or failed only because the province could not be bought).
  const passed = inv.length + sum(tele.tallies.filter(t => t.subsystem === 'investment' && t.outcome === 'failed').map(t => t.count));
  // The world at the end, province by province, from the final save.
  let levels = null, regions = null, owned = 0, atCap = 0, aboveFive = 0, atFive = 0, devs = [], neverInvested = 0;
  const cap = capFor(horizon);
  if (state) {
    levels = {};
    regions = {};
    for (const [id, p] of Object.entries(state.provinces)) {
      if (!p.owner) continue;
      const dev = (state.economy.provinces[id] || [null])[0];
      if (dev === null) continue;
      owned++;
      devs.push(dev);
      levels[dev] = (levels[dev] || 0) + 1;
      if (dev === 5) atFive++;
      if (dev > 5) aboveFive++;
      if (dev >= cap) atCap++;
      if (!invested.has(id)) neverInvested++;
      const r = id.split('_')[0];
      const x = regions[r] = regions[r] || { region: r, provinces: 0, development: 0, invested: 0 };
      x.provinces++;
      x.development += dev;
      if (invested.has(id)) x.invested++;
    }
  }
  devs.sort((a, b) => a - b);
  // By decade: development, investments, spending, provinces invested, provinces still.
  const devAt = y => (y === startYear ? run.start.development : (years.find(r => r.year === y - 1) || {}).world?.development ?? null);
  const statesAt = new Map(snaps.filter(s => s.states).map(s => [Number(s.date.slice(0, 4)), s]));
  const census = new Map();
  for (const t of tele.tallies.filter(t => t.subsystem === 'investment_census' && t.decision === 'province_payback')) { const c = census.get(t.year) || { within: 0, beyond: 0, occupied: 0 }; if (t.reason === 'within_horizon') c.within += t.count; else if (t.reason === 'occupied') c.occupied += t.count; else if (t.reason.startsWith('within_') || t.reason === 'beyond_720') c.beyond += t.count; census.set(t.year, c); }
  const decades = DATES.map((y, i) => {
    const upTo = inv.filter(e => e.y < y || (e.y === y && e.date.slice(5) === '01-01'));
    const inDecade = inv.filter(e => e.y >= (DATES[i - 1] ?? startYear) && e.y < y);
    const snap = statesAt.get(y);
    const ownedThen = snap ? sum(snap.states.filter(r => r.provinces > 0).map(r => r.provinces)) : null;
    const c = census.get(y - 1) || census.get(y) || null;
    const inYears = years.filter(r => r.year >= (DATES[i - 1] ?? startYear) && r.year < y);
    const lastYearRow = years.find(r => r.year === y - 1) || null;
    const items = {};
    for (const l of tele.ledgers.filter(l => l.year >= (DATES[i - 1] ?? startYear) && l.year < y)) for (const [k, v] of Object.entries(l.items)) items[k] = (items[k] || 0) + v;
    const econ = i === 0 ? null : {
      income_dc: dc(sum(inYears.map(r => r.income_dc || 0))), expenses_dc: dc(sum(inYears.map(r => r.expenses_dc || 0))), military_dc: dc(sum(inYears.map(r => r.military_spending_dc || 0))),
      investments_dc: dc(sum(inDecade.map(e => e.values.cost))), items_dc: Object.fromEntries(Object.entries(items).map(([k, v]) => [k, dc(v)])),
      treasury_world_dc: lastYearRow ? dc(lastYearRow.world.treasuries_dc) : null, treasury_months_median: snap ? (() => { const l = snap.states.filter(r => r.provinces > 0 && r.income_dc > 0); return l.length ? R().median(l.map(r => r.treasury_dc / r.income_dc)) : null; })() : null,
      men: lastYearRow ? lastYearRow.world.men : null, lost_hunger: sum(inYears.map(r => field(r, 'military.lost_hunger'))), lost_climate: sum(inYears.map(r => field(r, 'military.lost_climate'))),
      deficit_state_months: sum(inYears.map(r => r.deficit_state_months || 0)), states_in_crisis_max: inYears.length ? Math.max(...inYears.map(r => r.states_in_crisis || 0)) : null,
      mean_stability_last: lastYearRow ? lastYearRow.mean_stability : null, development_gained: sum(inYears.map(r => field(r, 'economic.development_gained'))), owner_changes: sum(inYears.map(r => field(r, 'territorial.owner_changes'))),
      wars_world_last: lastYearRow ? lastYearRow.world.wars : null, alliances_world_last: lastYearRow ? lastYearRow.world.alliances : null,
    };
    return { year: y, econ, development: devAt(y), investments_cumulative: upTo.length, spending_cumulative_dc: dc(sum(upTo.map(e => e.values.cost))), provinces_invested_cumulative: new Set(upTo.map(e => e.subject)).size, provinces_invested_in_decade: new Set(inDecade.map(e => e.subject)).size, provinces_still_in_decade: ownedThen === null || i === 0 ? null : ownedThen - new Set(inDecade.map(e => e.subject)).size, census_within_horizon: c ? c.within : null, census_beyond_horizon: c ? c.beyond : null };
  });
  // Treasuries and accounts.
  const last = [...snaps].reverse().find(s => s.states);
  const landed = last.states.filter(r => r.provinces > 0);
  const months = landed.filter(r => r.income_dc > 0).map(r => r.treasury_dc / r.income_dc);
  const ledgers = tele.ledgers;
  const yearSum = (y, f) => sum(ledgers.filter(l => l.year === y).map(f));
  const lastYear = Math.max(...ledgers.filter(l => l.months === 12).map(l => l.year));
  const invByYear = y => sum(inv.filter(e => e.y === y || (e.y === y + 1 && e.date.slice(5) === '01-01')).map(e => e.values.cost));
  const allYears = [...new Set(ledgers.map(l => l.year))].sort((a, b) => a - b);
  const income = sum(ledgers.map(l => l.income)), expenses = sum(ledgers.map(l => l.expenses)), military = sum(ledgers.map(l => sum(MILITARY_ITEMS.map(k => l.items[k] || 0))));
  const spending = sum(inv.map(e => e.values.cost));
  const firstSnap = snaps.find(s => s.states);
  const firstTreasury = new Map(firstSnap.states.map(r => [r.tag, r.treasury_dc]));
  const invByTag = new Map();
  for (const e of inv) invByTag.set(e.tag, (invByTag.get(e.tag) || 0) + e.values.cost);
  const incomeByTag = new Map();
  for (const l of ledgers) incomeByTag.set(l.tag, (incomeByTag.get(l.tag) || 0) + l.income);
  // States that ever stood under the reserve of 24 months after the first decade.
  const lowReserve = new Set();
  for (const s of snaps.filter(x => x.states && Number(x.date.slice(0, 4)) > startYear + 10)) for (const r of s.states) if (r.provinces > 0 && r.income_dc > 0 && r.treasury_dc / r.income_dc < 24) lowReserve.add(r.tag);
  const diag = run.diagnostics;
  const classes = {};
  for (const c of diag.economic_classes.filter(c => c.date === last.date)) classes[c.cls] = (classes[c.cls] || 0) + 1;
  const ep = rule => diag.episodes.filter(e => e.rule === rule && e.outcome !== 'data_limitation');
  // Geopolitics.
  const wars = run.extra.wars || [];
  const ended = wars.filter(w => !w.ongoing);
  const goals = {};
  for (const w of wars.filter(w => !w.from_scenario)) goals[w.goal || 'non dichiarato'] = (goals[w.goal || 'non dichiarato'] || 0) + 1;
  const clauses = {};
  for (const w of ended) for (const c of (w.clauses || '').split(' ').filter(Boolean)) { const k = c.split(':')[0]; clauses[k] = (clauses[k] || 0) + 1; }
  const power = (diag.series.power || []).slice(-1)[0] || {};
  const relationsEnd = R().relationsAt(run, run.result.game_date);
  // Great powers and the states of the scenario control.
  const rowAt = (s, tag) => (s && s.states ? s.states.find(r => r.tag === tag) : null);
  const states = new Map();
  for (const tag of new Set([...GREAT_POWERS, ...SCENARIO_CONTROL, ...landed.map(r => r.tag)])) {
    const a = rowAt(firstSnap, tag), b = rowAt(last, tag);
    if (!a && !b) continue;
    const led = ledgers.filter(l => l.tag === tag);
    states.set(tag, {
      tag, development_start: a ? a.development : null, development_end: b ? b.development : null, provinces_start: a ? a.provinces : null, provinces_end: b ? b.provinces : null,
      investments: inv.filter(e => e.tag === tag).length, investment_spending_dc: dc(invByTag.get(tag) || 0), treasury_end_dc: b ? dc(b.treasury_dc) : null, treasury_months_end: b && b.income_dc > 0 ? b.treasury_dc / b.income_dc : null,
      spent_share: share(sum(led.map(l => l.expenses)) + (invByTag.get(tag) || 0), sum(led.map(l => l.income))), military_share: share(sum(led.map(l => sum(MILITARY_ITEMS.map(k => l.items[k] || 0)))), sum(led.map(l => l.income))),
      wars_declared: tele.events.filter(e => e.tag === tag && e.subsystem === 'war' && e.decision === 'declare' && e.outcome === 'executed').length, men_end: b ? b.men : null,
      great_power_inactive_decades: sum(ep('GEO-POWER').filter(e => e.entity === tag).map(e => e.observations)),
      investment_failed_occupied: sum(tele.tallies.filter(t => t.tag === tag && t.subsystem === 'investment' && t.reason === 'occupied').map(t => t.count)),
      subordinate_end: relationsEnd.some(r => r.a === tag && SUBORDINATE.includes(r.type)),
    });
  }
  // Phase 1.8: fiscal relief, stability, the items of the accounts, the money of the states at war.
  const reliefs = tele.events.filter(e => e.subsystem === 'treasury' && e.decision === 'fiscal_relief' && e.outcome === 'executed');
  const reliefEnds = tele.events.filter(e => e.subsystem === 'treasury' && e.decision === 'fiscal_relief_end' && e.outcome === 'executed');
  const reliefTallies = tele.tallies.filter(t => t.subsystem === 'treasury');
  const forgone = sum(reliefTallies.filter(t => t.outcome === 'selected' || t.outcome === 'executed').map(t => (t.sum || {}).tax_forgone_month || 0));
  const lowTaxEnd = state ? Object.entries(state.economy.countries).filter(([tag, c]) => landed.some(r => r.tag === tag) && c.tax_level === 0).length : null;
  const items = {};
  for (const l of ledgers) for (const [k, v] of Object.entries(l.items)) items[k] = (items[k] || 0) + v;
  const deficitYears = ledgers.filter(l => l.months === 12 && l.balance < 0).length;
  const atWarMonths = [], atPeaceMonths = [];
  const allWars = R().warsOf(run);
  for (const sn of snaps.filter(x => x.states && x.date > meta.start_date)) for (const r of sn.states) {
    if (!(r.provinces > 0) || !(r.income_dc > 0)) continue;
    const atWar = allWars.some(w => (w.a === r.tag || w.b === r.tag) && w.start <= sn.date && (!w.ended || w.end > sn.date));
    (atWar ? atWarMonths : atPeaceMonths).push(r.treasury_dc / r.income_dc);
  }
  // Phase 1.9: snapshots at 1544 and at the end, the military year by year, the bonds, the states that disappeared.
  const meanDevOf = sn => { const l = sn && sn.states ? sn.states.filter(r => r.provinces > 0) : []; const p = sum(l.map(r => r.provinces)); return p ? sum(l.map(r => r.development)) / p : null; };
  const snapAt = y => snaps.find(x => x.states && x.date === `${y}-01-01`) || null;
  const monthsOf = sn => { const l = sn && sn.states ? sn.states.filter(r => r.provinces > 0 && r.income_dc > 0) : []; return l.length ? R().median(l.map(r => r.treasury_dc / r.income_dc)) : null; };
  const treasuryOf = sn => (sn && sn.states ? dc(sum(sn.states.filter(r => r.provinces > 0).map(r => r.treasury_dc))) : null);
  const mil = k => sum(years.map(y => field(y, 'military.' + k)));
  const decisions = run.decisions && run.decisions.has_telemetry ? run.decisions : null;
  const landedStart = new Set(firstSnap.states.filter(r => r.provinces > 0).map(r => r.tag));
  const landedEnd = new Set(landed.map(r => r.tag));
  const kinds = (kind, type) => run.events.filter(e => e.kind === kind && e.type === type).length;
  const longrun = {
    development_mean_1544: meanDevOf(snapAt(1544)), development_mean_end: meanDevOf(last), development_max_end: devs.length ? devs[devs.length - 1] : null,
    treasury_world_1544_dc: treasuryOf(snapAt(1544)), months_median_1544: monthsOf(snapAt(1544)), men_1544: (years.find(y => y.year === 1543) || {}).world?.men ?? null,
    stops: stopsOf(years), investments_after_1544: inv.filter(e => e.y >= 1544).length, investments_after_1700: inv.filter(e => e.y >= 1700).length,
    wars_ongoing_end: wars.filter(w => w.ongoing).length, alliances_concluded: kinds('bond_new', 'alliance'), alliances_ended: kinds('bond_ended', 'alliance'),
    personal_unions_new: kinds('bond_new', 'personal_union'), personal_unions_ended: kinds('bond_ended', 'personal_union'), vassal_ended: kinds('bond_ended', 'vassal'),
    states_disappeared: [...landedStart].filter(t => !landedEnd.has(t)).length, states_new: [...landedEnd].filter(t => !landedStart.has(t)).length,
    subordinate_end: new Set(relationsEnd.filter(r => SUBORDINATE.includes(r.type)).map(r => r.a)).size, personal_unions_end: relationsEnd.filter(r => r.type === 'personal_union').length,
    alliances_end: relationsEnd.filter(r => r.type === 'alliance').length, alliance_months: decisions ? decisions.alliances.months_in_force : null,
    targets_refused_for_alliance: decisions ? sum(decisions.war.targets_by_decade.map(d => d.alliance)) : null, targets_eligible: decisions ? sum(decisions.war.targets_by_decade.map(d => d.eligible)) : null,
    targets_refused_for_opinion: decisions ? sum(decisions.war.targets_by_decade.map(d => d.opinion_too_high)) : null,
    great_power_classes: decisions ? decisions.great_powers.reduce((a, g) => { a[g.tag] = a[g.tag] || {}; a[g.tag][g.class] = (a[g.tag][g.class] || 0) + 1; return a; }, {}) : null,
    military: { lost_climate: mil('lost_climate'), lost_hunger: mil('lost_hunger'), regiments_raised: mil('regiments_raised'), recruit_done: mil('recruit_done'), battles: mil('battles_begun'), peak_men: years.length ? Math.max(...years.map(y => y.peak_men || 0)) : null },
    reigns: (run.extra.reigns || []).length, contests: sum(years.map(y => y.contests || 0)), revolutions_years: years.filter(y => (y.revolutions_active || 0) > 0).length,
    capital_changes: run.events.filter(e => e.kind === 'capital_changed').length,
  };
  const stabilityEnd = years.length ? years[years.length - 1].mean_stability : null;
  const stabilityMean = years.length ? sum(years.map(y => y.mean_stability || 0)) / years.length : null;
  return {
    run: path.basename(dir), seed: String(meta.seed), horizon, policy: policyOf(meta), cap_level_nominal: cap,
    fiscal: { relief_started: reliefs.length, relief_ended: reliefEnds.length, states_low_tax_end: lowTaxEnd, tax_forgone_dc: dc(forgone), relief_rejected: Object.fromEntries([...new Set(reliefTallies.filter(t => t.outcome === 'rejected' || t.outcome === 'blocked').map(t => t.reason))].map(k => [k, sum(reliefTallies.filter(t => t.reason === k && (t.outcome === 'rejected' || t.outcome === 'blocked')).map(t => t.count))])), stability_mean_end: stabilityEnd, stability_mean_century: stabilityMean, items_dc: Object.fromEntries(Object.entries(items).map(([k, v]) => [k, dc(v)])), deficit_state_years: deficitYears, treasury_months_at_war_median: atWarMonths.length ? R().median(atWarMonths) : null, treasury_months_at_peace_median: atPeaceMonths.length ? R().median(atPeaceMonths) : null, states_at_war_observed: atWarMonths.length }, config_key: meta.config_key, binary: meta.binary.sha256, sources: meta.sources.sha256, rules: meta.rules.sha256, scenario: meta.scenario_data.sha256, flags: meta.flags || [],
    status: run.result.status, end: run.result.game_date, final_checksum: run.result.final_checksum, wall_seconds: (whole(path.join(dir, 'performance.json')) || {}).wall_seconds_simulation, decade_seconds: ((whole(path.join(dir, 'performance.json')) || {}).decades || []).map(d => d.seconds), telemetry_bytes: tele.bytes,
    investment: { executed: inv.length, points_added: inv.length, spending_dc: dc(spending), provinces_invested: invested.size, provinces_never_invested: state ? neverInvested : null, passed_horizon_test: passed, recovered_by_end: recovered, not_yet_recovered: inv.length - recovered, max_payback_executed: inv.length ? Math.max(...inv.map(e => e.values.payback_months)) : null, executed_over_240: inv.filter(e => e.values.payback_months > 240).length, last_year: inv.length ? Math.max(...inv.map(e => e.y)) : null, after_1488: inv.filter(e => e.y >= 1488).length, first_stop: T().firstStop(run.years) },
    distribution: { owned_provinces: state ? owned : null, at_five: state ? atFive : null, above_five: state ? aboveFive : null, at_nominal_cap: state ? atCap : null, mean: devs.length ? sum(devs) / devs.length : null, median: devs.length ? devs[Math.floor(devs.length / 2)] : null, levels, world_development_start: run.start.development, world_development_end: years.length ? years[years.length - 1].world.development : null },
    regions: regions ? Object.values(regions).map(r => ({ ...r, mean: r.development / r.provinces })).sort((a, b) => (a.region < b.region ? -1 : 1)) : null,
    decades,
    longrun,
    great_power_decades: decisions ? decisions.great_powers.map(g => ({ tag: g.tag, decade: g.decade, class: g.class, executed: g.executed, eligible: g.eligible_targets, dominant: g.dominant_target_reason, invested: g.invested, provinces_gained: g.provinces_gained })) : [],
    causes: decisions ? decisions.causes.map(c => ({ id: c.id, pass: c.pass })) : [],
    economy: {
      treasury_world_start_dc: dc(sum(firstSnap.states.filter(r => r.provinces > 0).map(r => r.treasury_dc))), treasury_world_end_dc: dc(sum(landed.map(r => r.treasury_dc))), treasury_mean_dc: dc(sum(landed.map(r => r.treasury_dc)) / landed.length), treasury_median_dc: dc(R().median(landed.map(r => r.treasury_dc))), treasury_max_dc: dc(Math.max(...landed.map(r => r.treasury_dc))),
      months_mean: sum(months) / months.length, months_median: R().median(months), income_dc: dc(income), expenses_dc: dc(expenses), investments_dc: dc(spending), military_dc: dc(military), balance_dc: dc(income - expenses - spending),
      spent_share: share(expenses + spending, income), investment_share_of_income: share(spending, income), military_share: share(military, income),
      last_year: { year: lastYear, spent_share: share(yearSum(lastYear, l => l.expenses) + invByYear(lastYear), yearSum(lastYear, l => l.income)), positive_states_share: share(ledgers.filter(l => l.year === lastYear && l.balance > 0).length, ledgers.filter(l => l.year === lastYear).length) },
      positive_states_share_median: R().median(allYears.map(y => share(ledgers.filter(l => l.year === y && l.balance > 0).length, ledgers.filter(l => l.year === y).length))),
      states_negative_treasury_end: landed.filter(r => r.treasury_dc < 0).length, debt_end_dc: dc(sum(landed.map(r => r.debt_dc || 0))), bankruptcies: sum(landed.map(r => r.bankruptcies || 0)),
      states_under_reserve_after_first_decade: lowReserve.size, investment_share_of_initial_treasury_median: R().median([...invByTag].map(([tag, v]) => share(v, firstTreasury.get(tag))).filter(v => v !== null)), development_spending_to_income_median: R().median([...invByTag].map(([tag, v]) => share(v, incomeByTag.get(tag))).filter(v => v !== null)),
      treasury_gini_end: (diag.series.concentration || []).slice(-1)[0]?.treasury_gini ?? null, top10_treasury_share_end: (diag.series.concentration || []).slice(-1)[0]?.top10_treasury_share ?? null,
      economic_classes_end: classes, eco_episodes: { ECO_DEF: ep('ECO-DEF').length, ECO_NEG: ep('ECO-NEG').length, ECO_BANK: ep('ECO-BANK').length, ECO_DEBT: ep('ECO-DEBT').length, ECO_LIQ: ep('ECO-LIQ').length },
    },
    geopolitics: {
      wars_declared: run.events.filter(e => e.kind === 'bond_new' && e.type === 'war').length, wars_ended: run.events.filter(e => e.kind === 'bond_ended' && e.type === 'war').length,
      war_duration_median_days: R().median(ended.filter(w => typeof w.duration_days === 'number').map(w => w.duration_days)), goals, clauses, provinces_ceded: sum(ended.map(w => w.ceded || 0)),
      vassalized: run.events.filter(e => e.kind === 'bond_new' && e.type === 'vassal').length, owner_changes: sum(years.map(y => field(y, 'territorial.owner_changes'))),
      independent_end: last.world ? last.world.independent : null, states_with_land_end: landed.length, top_province_share_end: power.top_province_share ?? null, hhi_end: power.hhi_provinces ?? null,
      men_end: years.length ? years[years.length - 1].world.men : null, men_start: run.start.men, military_spending_dc: dc(military),
    },
    anomalies: { first_stop: T().firstStop(run.years), structural: diag.structural.map(s => ({ id: s.id, status: s.status })), great_power_inactive_episodes: ep('GEO-POWER').length, geo_terr: ep('GEO-TERR').length, high_or_critical: diag.episodes.filter(e => e.outcome !== 'data_limitation' && e.severity >= 3).length },
    states: [...states.values()],
  };
}

// --- comparing -------------------------------------------------------------------------------------------------------------
const csvCell = v => { if (v === null || v === undefined) return ''; const s = typeof v === 'object' ? JSON.stringify(v) : String(v); return /[",\n;]/.test(s) ? `"${s.replace(/"/g, '""')}"` : s; };
const csv = (head, rows) => [head.join(','), ...rows.map(r => r.map(csvCell).join(','))].join('\n') + '\n';
const cell = v => String(v === null || v === undefined ? 'n.d.' : v).replace(/\|/g, '/');
const md = (head, rows) => [`| ${head.join(' | ')} |`, `|${head.map((_, i) => (i ? '---:' : '---')).join('|')}|`, ...rows.map(r => `| ${r.map(cell).join(' | ')} |`)].join('\n');
const n = (v, d = 0) => (v === null || v === undefined || Number.isNaN(v) ? 'n.d.' : Number(v).toLocaleString('it-IT', { minimumFractionDigits: d, maximumFractionDigits: d }));
const pct = v => (v === null || v === undefined ? 'n.d.' : `${(v * 100).toLocaleString('it-IT', { maximumFractionDigits: 1 })}%`);

const METRICS = [
  ['Investimenti totali', r => r.investment.executed, 0],
  ['Punti di sviluppo aggiunti', r => r.investment.points_added, 0],
  ['Province investite', r => r.investment.provinces_invested, 0],
  ['Province mai investite', r => r.investment.provinces_never_invested, 0],
  ['Province ferme nell\'ultimo decennio', r => r.decades[r.decades.length - 1].provinces_still_in_decade, 0],
  ['Province al livello 5', r => r.distribution.at_five, 0],
  ['Province sopra il livello 5', r => r.distribution.above_five, 0],
  ['Sviluppo medio finale (province possedute)', r => r.distribution.mean, 2],
  ['Sviluppo mediano finale', r => r.distribution.median, 0],
  ['Sviluppo del mondo a fine corsa', r => r.distribution.world_development_end, 0],
  ['Spesa totale per sviluppo, d.c.', r => r.investment.spending_dc, 0],
  ['Investimenti dopo il 1488', r => r.investment.after_1488, 0],
  ['Ultimo anno con un investimento', r => r.investment.last_year, 0],
  ['Primo arresto (20 anni senza 5 punti)', r => r.investment.first_stop, 0],
  ['Investimenti con rientro oltre 240 mesi', r => r.investment.executed_over_240, 0],
  ['Rientro massimo tra gli eseguiti, mesi', r => r.investment.max_payback_executed, 0],
  ['Investimenti già ripagati a fine corsa', r => r.investment.recovered_by_end, 0],
  ['Tesoreria mondiale finale, d.c.', r => r.economy.treasury_world_end_dc, 0],
  ['Tesoreria mediana finale, d.c.', r => r.economy.treasury_median_dc, 0],
  ['Mesi di entrate, mediana finale', r => r.economy.months_median, 0],
  ['Mesi di entrate, media finale', r => r.economy.months_mean, 0],
  ['Quota delle entrate spesa (corsa)', r => r.economy.spent_share, 'pct'],
  ['Investimenti / entrate (corsa)', r => r.economy.investment_share_of_income, 'pct'],
  ['Stati in attivo, mediana degli anni', r => r.economy.positive_states_share_median, 'pct'],
  ['Stati sotto la riserva di 24 mesi dopo il 1454', r => r.economy.states_under_reserve_after_first_decade, 0],
  ['Stati con tesoro negativo alla fine', r => r.economy.states_negative_treasury_end, 0],
  ['Stati in crisi economica alla fine (Distress o peggio)', r => sum(['distress', 'severe', 'insolvent', 'collapsed'].map(k => r.economy.economic_classes_end[k] || 0)), 0],
  ['Bancarotte', r => r.economy.bankruptcies, 0],
  ['Debito finale, d.c.', r => r.economy.debt_end_dc, 0],
  ['Gini dei tesori alla fine', r => r.economy.treasury_gini_end, 3],
  ['Guerre dichiarate', r => r.geopolitics.wars_declared, 0],
  ['Guerre concluse', r => r.geopolitics.wars_ended, 0],
  ['Durata mediana delle guerre, giorni', r => r.geopolitics.war_duration_median_days, 0],
  ['Province cedute', r => r.geopolitics.provinces_ceded, 0],
  ['Vassallaggi nuovi', r => r.geopolitics.vassalized, 0],
  ['Cambi di proprietario', r => r.geopolitics.owner_changes, 0],
  ['Stati indipendenti alla fine', r => r.geopolitics.independent_end, 0],
  ['Quota di province del primo Stato', r => r.geopolitics.top_province_share_end, 'pct'],
  ['Uomini in armi alla fine', r => r.geopolitics.men_end, 0],
  ['Spesa militare, d.c.', r => r.geopolitics.military_spending_dc, 0],
  ['Spesa militare / entrate', r => r.economy.military_share, 'pct'],
  ['Entrate della corsa, d.c.', r => r.economy.income_dc, 0],
  ['Uscite della corsa, d.c.', r => r.economy.expenses_dc, 0],
  ['Saldo della corsa dopo gli investimenti, d.c.', r => r.economy.balance_dc, 0],
  ['Imposte della corsa, d.c.', r => r.fiscal.items_dc.tax, 0],
  ['Produzione della corsa, d.c.', r => r.fiscal.items_dc.production, 0],
  ['Imposte non riscosse, d.c.', r => r.fiscal.items_dc.uncollected, 0],
  ['Imposte rinunciate per il sollievo (stima), d.c.', r => r.fiscal.tax_forgone_dc, 0],
  ['Sollievi fiscali avviati', r => r.fiscal.relief_started, 0],
  ['Sollievi fiscali revocati', r => r.fiscal.relief_ended, 0],
  ['Stati con imposte basse alla fine', r => r.fiscal.states_low_tax_end, 0],
  ['Stabilità media, ultimo anno (millesimi)', r => r.fiscal.stability_mean_end, 0],
  ['Stabilità media della corsa (millesimi)', r => r.fiscal.stability_mean_century, 0],
  ['Anni-Stato in disavanzo', r => r.fiscal.deficit_state_years, 0],
  ['Mesi di entrate degli Stati in guerra, mediana', r => r.fiscal.treasury_months_at_war_median, 0],
  ['Mesi di entrate degli Stati in pace, mediana', r => r.fiscal.treasury_months_at_peace_median, 0],
  ['Tesoreria massima di uno Stato alla fine, d.c.', r => r.economy.treasury_max_dc, 0],
  ['Episodi di grande potenza inattiva (1.5)', r => r.anomalies.great_power_inactive_episodes, 0],
  ['Sviluppo medio per provincia nel 1544 (istantanea)', r => r.longrun.development_mean_1544, 2],
  ['Sviluppo medio per provincia alla fine (istantanea)', r => r.longrun.development_mean_end, 2],
  ['Livello massimo raggiunto da una provincia', r => r.longrun.development_max_end, 0],
  ['Periodi di arresto (20 anni senza 5 punti)', r => r.longrun.stops.stops.length, 0],
  ['Anni con 5 punti o più dopo il primo arresto', r => r.longrun.stops.revivals.length, 0],
  ['Investimenti dal 1544', r => r.longrun.investments_after_1544, 0],
  ['Investimenti dal 1700', r => r.longrun.investments_after_1700, 0],
  ['Tesoreria mondiale nel 1544, d.c.', r => r.longrun.treasury_world_1544_dc, 0],
  ['Mesi di entrate nel 1544, mediana', r => r.longrun.months_median_1544, 0],
  ['Uomini in armi nel 1544', r => r.longrun.men_1544, 0],
  ['Picco di uomini in armi', r => r.longrun.military.peak_men, 0],
  ['Uomini persi per il clima', r => r.longrun.military.lost_climate, 0],
  ['Uomini persi per la fame', r => r.longrun.military.lost_hunger, 0],
  ['Reggimenti levati', r => r.longrun.military.regiments_raised, 0],
  ['Battaglie iniziate', r => r.longrun.military.battles, 0],
  ['Guerre in corso alla fine', r => r.longrun.wars_ongoing_end, 0],
  ['Alleanze concluse', r => r.longrun.alliances_concluded, 0],
  ['Alleanze sciolte', r => r.longrun.alliances_ended, 0],
  ['Alleanze in vigore alla fine', r => r.longrun.alliances_end, 0],
  ['Mesi di alleanza (telemetria)', r => r.longrun.alliance_months, 0],
  ['Bersagli esclusi per alleanza (telemetria)', r => r.longrun.targets_refused_for_alliance, 0],
  ['Bersagli esclusi per opinione (telemetria)', r => r.longrun.targets_refused_for_opinion, 0],
  ['Bersagli ammessi (telemetria)', r => r.longrun.targets_eligible, 0],
  ['Unioni personali nuove', r => r.longrun.personal_unions_new, 0],
  ['Unioni personali finite', r => r.longrun.personal_unions_ended, 0],
  ['Stati subordinati alla fine', r => r.longrun.subordinate_end, 0],
  ['Stati con terre scomparsi', r => r.longrun.states_disappeared, 0],
  ['Stati con terre nuovi', r => r.longrun.states_new, 0],
  ['Regni conclusi', r => r.longrun.reigns, 0],
  ['Cambi di capitale', r => r.longrun.capital_changes, 0],
  ['Episodi gravità High o Critical (1.5)', r => r.anomalies.high_or_critical, 0],
];
const show = (v, d) => (d === 'pct' ? pct(v) : n(v, d));

function compare(dirs, name, outRoot, by = 'horizon') {
  const runs = dirs.map(analyzeRun);
  for (const r of runs) r.config = by === 'policy' ? r.policy : r.horizon;
  const label = h => (by === 'policy' ? h : `${h} mesi`);
  const reference = by === 'policy' ? 'baseline' : 240;
  const horizons = [...new Set(runs.map(r => r.config))].sort((a, b) => (a < b ? -1 : a > b ? 1 : 0));
  const seeds = [...new Set(runs.map(r => r.seed))];
  const main = runs.filter(r => !r.run.endsWith('_repeat'));
  const at = (seed, h) => main.find(r => r.seed === seed && r.config === h);
  // The engine must be one: same binary, sources, rules and scenario for every run; only the horizon differs.
  const engines = [...new Set(runs.map(r => `${r.binary}|${r.sources}|${r.rules}|${r.scenario}`))];
  const out = path.join(outRoot, 'comparisons', `${by === 'policy' ? 'policy' : 'horizon'}_${name}`);
  fs.mkdirSync(out, { recursive: true });
  const repeats = runs.filter(r => r.run.endsWith('_repeat')).map(r => { const twin = at(r.seed, r.config); return { run: r.run, twin: twin && twin.run, same_checksum: Boolean(twin) && twin.final_checksum === r.final_checksum, checksum: r.final_checksum }; });
  const result = { schema: 'aeternum-horizon-comparison/1', name, by, horizons, seeds, engines: engines.length, repeats, runs: runs.map(r => { const { regions, states, ...rest } = r; return rest; }) };
  fs.writeFileSync(path.join(out, 'comparison.json'), JSON.stringify(result, null, 1) + '\n');
  fs.writeFileSync(path.join(out, 'per_run.csv'), csv(['run', 'seed', 'horizon', 'config_key', 'final_checksum', ...METRICS.map(m => m[0])], main.map(r => [r.run, r.seed, r.config, r.config_key, r.final_checksum, ...METRICS.map(m => m[1](r))])));
  fs.writeFileSync(path.join(out, 'decades.csv'), csv(['seed', 'horizon', 'year', 'development', 'investments_cumulative', 'spending_cumulative_dc', 'provinces_invested_cumulative', 'provinces_invested_in_decade', 'provinces_still_in_decade', 'census_within_horizon', 'census_beyond_horizon'], main.flatMap(r => r.decades.map(d => [r.seed, r.config, d.year, d.development, d.investments_cumulative, d.spending_cumulative_dc, d.provinces_invested_cumulative, d.provinces_invested_in_decade, d.provinces_still_in_decade, d.census_within_horizon, d.census_beyond_horizon]))));
  const E = ['income_dc', 'expenses_dc', 'military_dc', 'investments_dc', 'treasury_world_dc', 'treasury_months_median', 'men', 'lost_hunger', 'lost_climate', 'deficit_state_months', 'states_in_crisis_max', 'mean_stability_last', 'development_gained', 'owner_changes', 'wars_world_last', 'alliances_world_last'];
  const ITEMS = ['tax', 'production', 'uncollected', 'court', 'administration', 'collection', 'upkeep', 'military', 'reinforcement', 'campaign', 'war', 'interest'];
  fs.writeFileSync(path.join(out, 'decades_economy.csv'), csv(['seed', 'horizon', 'year', ...E, ...ITEMS.map(k => 'item_' + k)], main.flatMap(r => r.decades.filter(d => d.econ).map(d => [r.seed, r.config, d.year, ...E.map(k => d.econ[k]), ...ITEMS.map(k => d.econ.items_dc[k] ?? null)]))));
  fs.writeFileSync(path.join(out, 'great_powers.csv'), csv(['seed', 'horizon', 'tag', 'decade', 'class', 'wars_declared', 'eligible_targets', 'dominant_target_reason', 'investments', 'provinces_gained'], main.flatMap(r => r.great_power_decades.map(g => [r.seed, r.config, g.tag, g.decade, g.class, g.executed, g.eligible, g.dominant, g.invested, g.provinces_gained]))));
  fs.writeFileSync(path.join(out, 'causes.csv'), csv(['run', 'seed', 'horizon', ...[...new Set(main.flatMap(r => r.causes.map(c => c.id)))]], main.map(r => [r.run, r.seed, r.config, ...[...new Set(main.flatMap(q => q.causes.map(c => c.id)))].map(id => { const c = r.causes.find(x => x.id === id); return c ? (c.pass === null ? 'n.d.' : c.pass ? 'confermata' : 'non confermata') : ''; })])));
  fs.writeFileSync(path.join(out, 'states.csv'), csv(['seed', 'horizon', 'tag', 'development_start', 'development_end', 'provinces_start', 'provinces_end', 'investments', 'investment_spending_dc', 'treasury_end_dc', 'treasury_months_end', 'spent_share', 'military_share', 'wars_declared', 'men_end', 'great_power_inactive_decades', 'investment_failed_occupied', 'subordinate_end'], main.flatMap(r => r.states.map(s => [r.seed, r.config, s.tag, s.development_start, s.development_end, s.provinces_start, s.provinces_end, s.investments, s.investment_spending_dc, s.treasury_end_dc, s.treasury_months_end, s.spent_share, s.military_share, s.wars_declared, s.men_end, s.great_power_inactive_decades, s.investment_failed_occupied, s.subordinate_end]))));
  fs.writeFileSync(path.join(out, 'regions.csv'), csv(['seed', 'horizon', 'region', 'provinces', 'development', 'mean', 'invested'], main.flatMap(r => (r.regions || []).map(x => [r.seed, r.config, x.region, x.provinces, x.development, x.mean, x.invested]))));
  fs.writeFileSync(path.join(out, 'levels.csv'), csv(['seed', 'horizon', 'level', 'provinces'], main.flatMap(r => Object.entries(r.distribution.levels || {}).map(([l, c]) => [r.seed, r.config, Number(l), c]))));
  // Markdown: per seed first, then the range over the seeds; never a single mean that hides them.
  const m = [`# ${by === 'policy' ? 'Politica economica' : 'Orizzonte di rientro'}: ${name}`, '', `${by === 'policy' ? 'Politiche' : 'Orizzonti'} ${horizons.map(label).join(', ')}; seed ${seeds.join(', ')}. ${engines.length === 1 ? `Un solo motore (binario, sorgenti, regole, scenario identici): cambia solo ${by === 'policy' ? 'la politica' : 'l\'orizzonte'}.` : `**Attenzione: ${engines.length} motori diversi.**`}`, ''];
  m.push(md(['Corsa', 'Seed', by === 'policy' ? 'Politica' : 'Orizzonte', 'Chiave di configurazione', 'Checksum finale', 'Secondi'], runs.map(r => [r.run, r.seed, r.config, r.config_key.slice(0, 12), r.final_checksum, n(r.wall_seconds)])), '');
  if (repeats.length) m.push('**Ripetizioni:** ' + repeats.map(x => `${x.run} contro ${x.twin}: ${x.same_checksum ? 'checksum identico' : 'CHECKSUM DIVERSO'} (${x.checksum})`).join('; ') + '.', '');
  for (const seed of seeds) m.push(`## Seed ${seed}`, '', md(['Metrica', ...horizons.map(label)], METRICS.map(([label, f, d]) => [label, ...horizons.map(h => (at(seed, h) ? show(f(at(seed, h)), d) : 'n.d.'))])), '');
  m.push('## Tre seed insieme: minimo – massimo', '', md(['Metrica', ...horizons.map(label)], METRICS.map(([label, f, d]) => [label, ...horizons.map(h => { const v = seeds.map(s => at(s, h)).filter(Boolean).map(f).filter(x => x !== null && x !== undefined); return v.length ? `${show(Math.min(...v), d)} – ${show(Math.max(...v), d)}` : 'n.d.'; })])), '');
  const DATES = [...new Set(main.flatMap(r => r.decades.map(d => d.year)))].sort((a, b) => a - b);
  const dAt = (s, h, y) => (at(s, h) ? at(s, h).decades.find(d => d.year === y) : null);
  m.push('## Sviluppo del mondo per decennio', '', md(['Anno', ...seeds.flatMap(s => horizons.map(h => `${s}/${h}`))], DATES.map(y => [y, ...seeds.flatMap(s => horizons.map(h => (dAt(s, h, y) ? n(dAt(s, h, y).development) : 'n.d.')))])), '');
  m.push('## Investimenti cumulati per decennio', '', md(['Anno', ...seeds.flatMap(s => horizons.map(h => `${s}/${h}`))], DATES.map(y => [y, ...seeds.flatMap(s => horizons.map(h => (dAt(s, h, y) ? n(dAt(s, h, y).investments_cumulative) : 'n.d.')))])), '');
  m.push('## Arresti e riprese dello sviluppo', '', md(['Corsa', 'Periodi di arresto (20 anni senza 5 punti)', 'Anni di ripresa dopo il primo arresto'], main.map(r => [r.run, r.longrun.stops.stops.map(x => `${x.from}–${x.to}${x.open_at_end ? ' (aperto)' : ''}`).join(', ') || 'nessuno', r.longrun.stops.revivals.length ? r.longrun.stops.revivals.slice(0, 12).map(x => `${x.year} (${x.gained})`).join(', ') + (r.longrun.stops.revivals.length > 12 ? ` … (${r.longrun.stops.revivals.length})` : '') : 'nessuno'])), '');
  m.push('## Province per livello di sviluppo alla fine', '', md(['Livello', ...seeds.flatMap(s => horizons.map(h => `${s}/${h}`))], [...new Set(main.flatMap(r => Object.keys(r.distribution.levels || {}).map(Number)))].sort((a, b) => a - b).map(l => [l, ...seeds.flatMap(s => horizons.map(h => n((at(s, h) && at(s, h).distribution.levels || {})[l] || 0)))])), '');
  m.push('## Grandi potenze e controllo di scenario', '');
  for (const tag of [...GREAT_POWERS, 'DEL', 'YUA']) m.push(`**${tag}:** ` + seeds.map(s => `seed ${s} ` + horizons.map(h => { const x = at(s, h) && at(s, h).states.find(q => q.tag === tag); return x ? `${h}: sviluppo ${x.development_start}→${x.development_end}, ${x.investments} inv., ${n(x.treasury_months_end)} mesi, ${x.wars_declared} guerre, province ${x.provinces_start}→${x.provinces_end}, decenni inattivi ${x.great_power_inactive_decades}${x.investment_failed_occupied ? `, falliti per occupazione ${x.investment_failed_occupied}` : ''}` : `${h}: n.d.`; }).join('; ')).join(' — '), '');
  // Who gains most, by development against 240 on the same seed.
  if (horizons.includes(reference)) for (const h of horizons.filter(x => x !== reference)) {
    const gains = [];
    for (const s of seeds) { const a = at(s, reference), b = at(s, h); if (!a || !b) continue; for (const x of b.states) { const y = a.states.find(q => q.tag === x.tag); if (y && x.development_end !== null && y.development_end !== null) gains.push({ seed: s, tag: x.tag, gain: x.development_end - y.development_end, inv: x.investments - y.investments }); } }
    const byTag = {};
    for (const g of gains) { byTag[g.tag] = byTag[g.tag] || { tag: g.tag, gain: 0, seeds: 0 }; byTag[g.tag].gain += g.gain; byTag[g.tag].seeds++; }
    const top = Object.values(byTag).sort((a, b) => b.gain - a.gain);
    const totalGain = sum(top.map(t => t.gain));
    m.push(`**Chi guadagna sviluppo con ${label(h)} rispetto a ${label(reference)}, somma dei tre seed:** ` + top.slice(0, 12).map(t => `${t.tag} ${t.gain > 0 ? '+' : ''}${t.gain}`).join(', ') + `. I primi 10 Stati fanno il ${pct(share(sum(top.slice(0, 10).map(t => t.gain)), totalGain))} del guadagno totale (+${totalGain}); Stati con guadagno: ${top.filter(t => t.gain > 0).length}.`, '');
  }
  fs.writeFileSync(path.join(out, 'comparison.md'), m.join('\n') + '\n');
  return { out, result };
}

module.exports = { analyzeRun, compare, capFor, horizonOf, policyOf, datesFor, stopsOf, METRICS };

if (require.main === module) {
  const args = process.argv.slice(2);
  const option = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
  const positional = args.slice(1).filter((x, i, all) => !x.startsWith('--') && !['--out', '--name', '--by'].includes(all[i - 1]));
  if (args[0] !== 'compare') { console.error('usage: horizon.js compare RUN_DIR... --name NAME [--by horizon|policy] [--out DIR]'); process.exit(2); }
  const t0 = Date.now();
  const by = option('--by', 'horizon');
  if (!['horizon', 'policy'].includes(by)) { console.error('--by horizon|policy'); process.exit(2); }
  const { out, result } = compare(positional.map(d => path.resolve(d)), option('--name', by === 'policy' ? 'policy' : 'horizon'), path.resolve(option('--out', path.join(__dirname, 'reports'))), by);
  console.log(`${out}: ${result.runs.length} runs, ${result.by}: ${result.horizons.join('/')}, ${result.engines} engine(s), repeats ${result.repeats.map(r => r.same_checksum).join(',')}, ${((Date.now() - t0) / 1000).toFixed(1)} s`);
}
