#!/usr/bin/env node
// node tools/simulation_lab/test_report.js: the reports of report.js on small synthetic runs, and, if given, on a real one.
//   node tools/simulation_lab/test_report.js [RUN_DIR_OF_A_FULL_CAMPAIGN]
'use strict';
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const crypto = require('crypto');
const R = require('./report.js');

let count = 0;
const test = (name, fn) => { fn(); ++count; console.log('ok  ' + name); };
const sha = t => crypto.createHash('sha256').update(t).digest('hex');
const tmp = () => fs.mkdtempSync(path.join(os.tmpdir(), 'lab-report-'));
const writeLines = (file, rows) => fs.writeFileSync(file, rows.map(r => JSON.stringify(r)).join('\n') + '\n');

// --- calendar ------------------------------------------------------------------------------------------------------------
test('a full campaign has 39 dates: 1444, every ten years to 1814, and the end of 1821', () => {
  const c = R.reportCalendar('1444-01-01', '1821-12-31');
  assert.strictEqual(c.length, 39);
  assert.deepStrictEqual(c[0], { date: '1444-01-01', kind: 'initial', reached: true });
  assert.strictEqual(c[1].date, '1454-01-01');
  assert.strictEqual(c[37].date, '1814-01-01');
  assert.deepStrictEqual(c[38], { date: '1821-12-31', kind: 'final', reached: true });
  assert.strictEqual(c.filter(x => x.kind === 'decade').length, 37);
  for (let i = 2; i < 38; ++i) assert.strictEqual(Number(c[i].date.slice(0, 4)) - Number(c[i - 1].date.slice(0, 4)), 10);
});
test('a run that stops in 1544 reaches 11 dates and not the end', () => {
  const c = R.reportCalendar('1444-01-01', '1544-01-01');
  assert.strictEqual(c.filter(x => x.reached).length, 11);
  assert.strictEqual(c.find(x => x.kind === 'final').reached, false);
});
test('the calendar is the engine\'s: leap years, centuries, the whole campaign', () => {
  assert.strictEqual(R.daysBetween('1700-02-28', '1700-03-01'), 1, '1700 is not a leap year');
  assert.strictEqual(R.daysBetween('1800-02-28', '1800-03-01'), 1, '1800 is not a leap year');
  assert.strictEqual(R.daysBetween('1600-02-28', '1600-03-01'), 2, '1600 is a leap year');
  assert.strictEqual(R.daysBetween('1448-02-28', '1448-03-01'), 2, '1448 is a leap year');
  assert.strictEqual(R.daysBetween('1799-12-31', '1800-01-01'), 1);
  assert.strictEqual(R.daysBetween('1444-01-01', '1821-12-31'), 138061, 'as days_run of the full campaign');
  assert.strictEqual(R.toSerial('1970-01-01'), 0);
});

// --- statistics -----------------------------------------------------------------------------------------------------------
test('median, percentiles and dispersion; what is missing is left out, not counted as zero', () => {
  assert.strictEqual(R.median([3, 1, 2]), 2);
  assert.strictEqual(R.median([4, 1, 3, 2]), 2.5);
  assert.strictEqual(R.quantile([1, 2, 3, 4, 5], 0.9), 4.6);
  const d = R.describe([2, 4, null, 4, 4, 5, 5, 7, 9, undefined]);
  assert.strictEqual(d.n, 8);
  assert.strictEqual(d.mean, 5);
  assert.ok(Math.abs(d.sd - 2.138) < 0.001);
  assert.strictEqual(d.min, 2);
  assert.strictEqual(d.max, 9);
  assert.deepStrictEqual(R.describe([]), { n: 0, mean: null, median: null, sd: null, min: null, max: null, p10: null, p90: null });
});
test('a CSV cell with a comma, a quote or a newline is quoted', () => {
  assert.strictEqual(R.csv(['a', 'b'], [['x,y', 'say "hi"']]), 'a,b\n"x,y","say ""hi"""\n');
});

// --- a synthetic run ----------------------------------------------------------------------------------------------------------
// Two states, one province each and one free; a war from the scenario, one begun and ended in play, a vassal made.
function scenario(dir) {
  const file = path.join(dir, 'campaign.json');
  fs.writeFileSync(file, JSON.stringify({
    start_date: '1444-01-01',
    nations: [{ tag: 'AAA', name: 'Regno A', capital: 'pa' }, { tag: 'BBB', name: 'Regno B', capital: 'pb' }],
    provinces: { pa: { owner: 'AAA' }, pb: { owner: 'BBB' }, pc: { owner: '' } },
    relations: [{ type: 'war', a: 'AAA', b: 'BBB' }],
  }));
  return file;
}
const world = (date, extra = {}) => ({ date, states_with_land: 2, wars: 0, alliances: 0, relations: {}, men: 1000, armies: 1, development: 6, treasuries_dc: 20000, occupied: 0, log: 0, characters: 0, contracts: 0, merchants: 0, largest_state_provinces: 1, ...extra });
const year = (y, extra = {}) => ({ year: y, partial: false, checksum: 'c' + y, political: { ruler_changes: 1 }, military: {}, economic: {}, territorial: {}, diplomatic: {}, other_log_kinds: {}, goods: { grain: { produced: 3000, consumed: 2000, unmet: 0 } }, income_dc: 12000, expenses_dc: 6000, military_spending_dc: 1200, peak_men: 1000, world: world(`${y + 1}-01-01`), ...extra });
const state = (date, tag, snapshot, extra = {}) => ({ date, snapshot, tag, provinces: 1, controlled: 1, development: 3, men: 500, armies: 1, treasury_dc: 10000, income_dc: 1000, expenses_dc: 500, stability: 0, bankruptcies: 0, loans: 0, regime: 'feudal_monarchy', capital: tag === 'AAA' ? 'pa' : 'pb', ...extra });
function synthetic(endIso, key = 'K', status = 'completed', options = {}) {
  const dir = tmp();
  fs.writeFileSync(path.join(dir, 'metadata.json'), JSON.stringify({ experiment_id: 'synthetic-' + path.basename(dir), seed: 7, scenario: 'synthetic', start_date: '1444-01-01', config_key: key, binary: { sha256: 'b'.repeat(64) }, sources: { sha256: 's'.repeat(64) }, rules: { sha256: 'r'.repeat(64) }, geography: { sha256: 'g'.repeat(64) }, ai: { sha256: 'a'.repeat(64) }, started_at_utc: '2026-11-06T09:00:00Z' }));
  fs.writeFileSync(path.join(dir, 'result.json'), JSON.stringify({ status, game_date: endIso, reached_until: status === 'completed', seed: '7', final_checksum: 'f' }));
  const years = [];
  for (let y = 1444; y < Number(endIso.slice(0, 4)); ++y) years.push(year(y));
  years[0].military = { wars_started: 0, wars_ended: 1, battles_begun: 4 };
  years[0].world = world('1445-01-01', { relations: {} });
  years[3].military = { wars_started: 1, battles_begun: 2 };
  years[3].world = world('1448-01-01', { wars: 1, relations: { war: 1 } });
  years[5].military = { wars_ended: 1 };
  years[5].diplomatic = { vassal_new: 1 };
  for (let i = 5; i < years.length; ++i) years[i].world = world(`${years[i].year + 1}-01-01`, { relations: { vassal: 1 } });
  if (!endIso.endsWith('-01-01')) years.push({ ...year(Number(endIso.slice(0, 4))), partial: true, world: world(endIso, { relations: { vassal: 1 } }) });
  writeLines(path.join(dir, 'activity.jsonl'), [{ schema: 'aeternum-activity/2', start: world('1444-01-01', { wars: 1, relations: { war: 1 } }) }, ...years]);
  const states = [state('1444-01-01', 'AAA', 'initial'), state('1444-01-01', 'BBB', 'initial')];
  for (let y = 1454; `${y}-01-01` <= endIso; y += 10) if (!(options.missing || []).includes(y)) states.push(state(`${y}-01-01`, 'AAA', 'decade', { development: 3 + (y - 1444) / 10 }), state(`${y}-01-01`, 'BBB', 'decade'));
  writeLines(path.join(dir, 'states.jsonl'), states);
  writeLines(path.join(dir, 'events.jsonl'), [
    { date: '1444-02-01', kind: 'bond_ended', type: 'war', a: 'AAA', b: 'BBB' },
    { date: '1447-06-01', kind: 'bond_new', type: 'war', a: 'BBB', b: 'AAA' },
    { date: '1449-06-01', kind: 'bond_ended', type: 'war', a: 'BBB', b: 'AAA' },
    { date: '1449-06-01', kind: 'bond_new', type: 'vassal', a: 'BBB', b: 'AAA' },
  ]);
  writeLines(path.join(dir, 'ai.jsonl'), [{ date: '1454-01-01', added: { 'war_gate:declared': 1, "war_gate:refused:c'è": 3 } }]);
  return dir;
}

test('flows are sums of the years of the period, stocks are values on the day, and they are labelled so', () => {
  const where = tmp();
  const scen = scenario(where);
  const { snaps } = R.buildRun(synthetic('1474-01-01'), null, { scenarioFile: scen });
  const s1454 = snaps.find(s => s.date === '1454-01-01');
  assert.strictEqual(s1454.flows.income_dc, 120, 'ten years of 12 d.c.');
  assert.strictEqual(s1454.flows.months_closed, 120);
  assert.strictEqual(s1454.flows.goods.grain.produced, 30000);
  assert.strictEqual(s1454.economy_stock.treasury_total_dc, 20, 'two treasuries of 10 d.c. on that day');
  assert.strictEqual(s1454.economy_stock.treasury_in_months_of_income_median, 10);
  assert.strictEqual(s1454.cumulative.lost_battle, 0);
  const out = R.writeRun(synthetic('1474-01-01'), where, null, { scenarioFile: scen }).out;
  const md = fs.readFileSync(path.join(out, 'decennial', '1454-01-01.md'), 'utf8');
  assert.ok(md.includes('stock alla data; somma di conti nazionali, non ricchezza del mondo'));
  assert.ok(md.includes('| Entrate | 120 | 1 | d.c. |'), 'total and monthly mean of the period');
  assert.ok(md.includes('Demografia: non simulata'));
});
test('wars: a finished war has its length, one still open only the time it has run', () => {
  const where = tmp();
  const { run, snaps } = R.buildRun(synthetic('1474-01-01'), null, { scenarioFile: scenario(where) });
  const wars = R.warsOf(run);
  const played = wars.find(w => !w.from_scenario);
  assert.strictEqual(played.duration_days, R.daysBetween('1447-06-01', '1449-06-01'));
  const fromScenario = wars.find(w => w.from_scenario);
  assert.strictEqual(fromScenario.duration_days, 31, 'ended on 1444-02-01: its length is counted from the start of the game, the war began before it');
  assert.strictEqual(new Set(wars.map(w => w.id)).size, wars.length, 'stable and unique ids');
  const s = snaps.find(x => x.date === '1454-01-01');
  assert.strictEqual(s.wars.started, 1);
  assert.strictEqual(s.wars.ended, 2);
});
test('relations and owners are rebuilt from scenario and events, and checked against the run', () => {
  const where = tmp();
  const { run, snaps } = R.buildRun(synthetic('1474-01-01'), null, { scenarioFile: scenario(where) });
  assert.deepStrictEqual(R.relationsAt(run, '1448-01-01').map(r => r.type), ['war']);
  assert.deepStrictEqual(R.relationsAt(run, '1454-01-01').map(r => r.type), ['vassal']);
  const s = snaps.find(x => x.date === '1454-01-01');
  assert.deepStrictEqual(s.checks, [], 'the synthetic run counts what the events say');
  assert.strictEqual(s.world.subordinate, 1);
  assert.strictEqual(s.world.provinces_unowned, 1);
});
test('a reconstruction that does not match the run is reported, not hidden', () => {
  const where = tmp();
  const dir = synthetic('1464-01-01');
  fs.appendFileSync(path.join(dir, 'events.jsonl'), JSON.stringify({ date: '1450-01-01', kind: 'bond_new', type: 'alliance', a: 'AAA', b: 'BBB' }) + '\n');
  const { snaps } = R.buildRun(dir, null, { scenarioFile: scenario(where) });
  assert.ok(snaps.find(x => x.date === '1454-01-01').checks.some(c => c.includes('alliance')));
});
test('a date without data is said to be without data, never filled in', () => {
  const where = tmp();
  const out = R.writeRun(synthetic('1474-01-01', 'K', 'completed', { missing: [1464] }), where, null, { scenarioFile: scenario(where) }).out;
  const cal = JSON.parse(fs.readFileSync(path.join(out, 'calendar.json'), 'utf8'));
  assert.strictEqual(cal.dates.find(d => d.date === '1464-01-01').available, false);
  const md = fs.readFileSync(path.join(out, 'decennial', '1464-01-01.md'), 'utf8');
  assert.ok(md.includes('Dati per Stato non disponibili per questa data'));
  const j = JSON.parse(fs.readFileSync(path.join(out, 'json', '1464-01-01.json'), 'utf8'));
  assert.strictEqual(j.rankings, undefined);
  assert.strictEqual(j.economy_stock, undefined);
});
test('a run that ends before 1821 never has a concluding report', () => {
  const where = tmp();
  const out = R.writeRun(synthetic('1470-06-01'), where, null, { scenarioFile: scenario(where) }).out;
  const finals = fs.readdirSync(path.join(out, 'final'));
  assert.deepStrictEqual(finals, ['1470-06-01.md']);
  const md = fs.readFileSync(path.join(out, 'final', finals[0]), 'utf8');
  assert.ok(md.startsWith('# Ultimo stato disponibile, 1470-06-01 (la partita non arriva al 1821)'));
  assert.ok(!md.includes('Report conclusivo'));
  assert.ok(md.includes("## Stasi nell'intera partita"), 'the last report says whether the run stalled');
  const cal = JSON.parse(fs.readFileSync(path.join(out, 'calendar.json'), 'utf8'));
  assert.strictEqual(cal.completed_to_1821, false);
  assert.ok(cal.dates.filter(d => !d.reached).length > 0);
});
test('JSON, CSV and Markdown say the same numbers', () => {
  const where = tmp();
  const out = R.writeRun(synthetic('1474-01-01'), where, null, { scenarioFile: scenario(where) }).out;
  const j = JSON.parse(fs.readFileSync(path.join(out, 'json', '1464-01-01.json'), 'utf8'));
  const rows = fs.readFileSync(path.join(out, 'tables', 'states.csv'), 'utf8').trim().split('\n').map(l => l.split(','));
  const head = rows[0];
  const csvA = rows.find(r => r[0] === '1464-01-01' && r[1] === 'AAA');
  const jA = j.states.find(x => x.tag === 'AAA');
  assert.strictEqual(Number(csvA[head.indexOf('development')]), jA.development);
  assert.strictEqual(Number(csvA[head.indexOf('treasury_dc')]), jA.treasury_dc / 1000);
  const md = fs.readFileSync(path.join(out, 'decennial', '1464-01-01.md'), 'utf8');
  assert.ok(md.includes(`| Sviluppo totale | ${j.world.development} |`));
  const activity = fs.readFileSync(path.join(out, 'tables', 'activity.csv'), 'utf8').trim().split('\n').slice(1).map(l => l.split(','));
  const political = activity.filter(r => Number(r[0]) >= 1454 && Number(r[0]) < 1464).reduce((a, r) => a + Number(r[3]), 0);
  assert.strictEqual(political, j.flows.activity.political);
});
test('the same inputs make the same reports, and a regeneration is traced', () => {
  const where = tmp();
  const scen = scenario(where);
  const dir = synthetic('1474-01-01');
  const first = R.writeRun(dir, where, null, { scenarioFile: scen }).manifest;
  const second = R.writeRun(dir, where, null, { scenarioFile: scen }).manifest;
  assert.deepStrictEqual(second.outputs, first.outputs);
  assert.strictEqual(second.history.length, 1);
  assert.strictEqual(second.history[0].outputs_same, true);
  assert.strictEqual(second.history[0].inputs_same, true);
  for (const [rel, digest] of Object.entries(second.outputs)) assert.strictEqual(sha(fs.readFileSync(path.join(where, second.experiment_id, rel))), digest, rel);
  assert.ok(Object.keys(second.inputs).includes('activity.jsonl'), 'it says what it was made from');
});
test('the run itself is never written to', () => {
  const where = tmp();
  const dir = synthetic('1474-01-01');
  const before = fs.readdirSync(dir).map(f => f + sha(fs.readFileSync(path.join(dir, f)))).join();
  R.writeRun(dir, where, null, { scenarioFile: scenario(where) });
  assert.strictEqual(fs.readdirSync(dir).map(f => f + sha(fs.readFileSync(path.join(dir, f)))).join(), before);
});
test('a comparison covers only the common period, leaves out failed runs and says when engines differ', () => {
  const where = tmp();
  const scen = scenario(where);
  const runs = [synthetic('1474-01-01', 'K'), synthetic('1494-01-01', 'K'), synthetic('1494-01-01', 'OTHER'), synthetic('1494-01-01', 'K', 'failed')];
  const r = R.compareRuns(runs, 'test', where, () => null, { scenarioFile: scen });
  assert.strictEqual(r.common_period.to, '1474-01-01', 'the shortest run decides');
  assert.strictEqual(r.runs.length, 3);
  assert.strictEqual(r.excluded.length, 1);
  assert.strictEqual(r.configurations, 2);
  assert.ok(!r.rows.some(x => x.date > '1474-01-01'));
  const md = fs.readFileSync(path.join(where, 'comparisons', 'test', 'comparison.md'), 'utf8');
  assert.ok(md.includes('2 configurazioni diverse del motore'));
});
test('a decade without wars is not called a stasis, and nothing plausible is called a bug', () => {
  const where = tmp();
  const out = R.writeRun(synthetic('1474-01-01'), where, null, { scenarioFile: scenario(where) }).out;
  for (const f of fs.readdirSync(path.join(out, 'decennial'))) {
    const md = fs.readFileSync(path.join(out, 'decennial', f), 'utf8');
    assert.ok(!/\bbug\b/i.test(md), f);
    assert.ok(md.includes('la sola assenza di guerre non è stasi') || f.startsWith('1444'), f);
  }
});

// --- phase 1.4 ---------------------------------------------------------------------------------------------------------------
const A = require('./province_area.js');
const R14 = require('./report14.js');

test('surfaces: a square degree at the equator, an island, a hole, a multipolygon, and no geometry', () => {
  const square = [[[0, 0], [1, 0], [1, 1], [0, 1], [0, 0]]];
  const one = A.measure({ type: 'Polygon', coordinates: square });
  // The exact value on the sphere: R² × Δλ × (sin 1° − sin 0°).
  const exact = A.R * A.R * (Math.PI / 180) * Math.sin(Math.PI / 180);
  assert.ok(Math.abs(one.sphere - exact) < 1e-6, `${one.sphere} vs ${exact}`);
  assert.ok(Math.abs(one.lambert - exact) / exact < 1e-9, 'the equal-area projection agrees');
  assert.ok(one.sphere > 12300 && one.sphere < 12400, 'about 12 364 km², not 1 "square degree"');
  const north = A.measure({ type: 'Polygon', coordinates: [[[0, 60], [1, 60], [1, 61], [0, 61], [0, 60]]] });
  assert.ok(north.sphere < one.sphere * 0.51, 'at 60° a square degree is about half as large');
  const holed = A.measure({ type: 'Polygon', coordinates: [square[0], [[0.25, 0.25], [0.75, 0.25], [0.75, 0.75], [0.25, 0.75], [0.25, 0.25]]] });
  assert.ok(Math.abs(holed.sphere - one.sphere * 0.75) / one.sphere < 0.001);
  assert.strictEqual(holed.holes, 1);
  const two = A.measure({ type: 'MultiPolygon', coordinates: [square, [[[10, 0], [11, 0], [11, 1], [10, 1], [10, 0]]]] });
  assert.strictEqual(two.parts, 2);
  assert.ok(Math.abs(two.sphere - 2 * one.sphere) < 1e-6, 'an island adds its own surface');
  assert.deepStrictEqual(A.measure(null).problems, ['no_geometry']);
  assert.ok(A.measure({ type: 'Polygon', coordinates: [[[0, 0], [1, 0], [1, 1]]] }).problems.includes('ring_too_short'));
  assert.ok(A.measure({ type: 'Polygon', coordinates: [[[0, 0], [1, 0], [1, 1], [0, 1]]] }).problems.includes('ring_not_closed'));
  assert.ok(A.measure({ type: 'Polygon', coordinates: [[[179, 0], [-179, 0], [-179, 1], [179, 1], [179, 0]]] }).problems.includes('crosses_antimeridian'));
});

// A run written by the recorder of phase 1.4: everything new in it, with known values.
function synthetic14(dir) {
  const d = synthetic('1464-01-01');
  const states = fs.readFileSync(path.join(d, 'states.jsonl'), 'utf8').trim().split('\n').map(l => JSON.parse(l)).map(s => ({
    ...s, debt_dc: s.tag === 'AAA' ? 6000 : 0, interest_dc_month: s.tag === 'AAA' ? 50 : 0, finance_owed_dc: 0, finance_lent_dc: 0, finance_loans_owed: 0, finance_interest_paid_dc: 0,
    stocks: { grain: 5000 }, army_provisions: 1000, held_not_owned: s.tag === 'AAA' && s.date === '1454-01-01' ? ['pb'] : [], ruler: 1, heir: 0, ruler_name: 'Primo', dynasty: 'd1', regency: false, ruler_captive: false,
  }));
  writeLines(path.join(d, 'states.jsonl'), states);
  const activity = fs.readFileSync(path.join(d, 'activity.jsonl'), 'utf8').trim().split('\n').map(l => JSON.parse(l));
  activity[0].schema = 'aeternum-activity/3';
  for (const y of activity.slice(1)) y.logistics = { army_months: 12, men_months: 12000, fatigue_x_men: 12000 * 30000, fatigue_max: 70000, men_months_fatigue_over_50: 3000, supply_x_men: 12000 * 800, army_months_short: 6, 'supply:asked:grain': 120000, 'supply:unmet:grain': 30000 };
  writeLines(path.join(d, 'activity.jsonl'), activity);
  const market = (date, price) => ({ date, snapshot: 'decade', market: 'm1', currency: '', provinces: 2, goods: { grain: { price_real_micro: price, price_nominal_micro: price, supply: 1, demand: 1, traded: 0, imported: 0, exported: 0 } } });
  writeLines(path.join(d, 'markets.jsonl'), [market('1454-01-01', 40000), { ...market('1454-01-01', 60000), market: 'm2' }]);
  writeLines(path.join(d, 'armies.jsonl'), [{ date: '1454-01-01', army: 1, owner: 'AAA', men: 1000, fatigue: 10000, supply: 1000, march_days: 0, rest_days: 3, pace: 0, moving: false, provisions: 0, quarters: false }, { date: '1454-01-01', army: 2, owner: 'BBB', men: 3000, fatigue: 60000, supply: 500, march_days: 4, rest_days: 0, pace: 1, moving: true, provisions: 0, quarters: false }]);
  writeLines(path.join(d, 'wars.jsonl'), [{ id: 'BBB|AAA|1447-06-01', attacker: 'BBB', defender: 'AAA', a: 'BBB', b: 'AAA', start: '1447-06-01', end: '1449-06-01', ongoing: false, duration_days: 731, goal: 'vassalize', reason: 'capitulation', winner: 'BBB', goal_met: true, ceded: 0, clauses: 'vassalize::AAA' }]);
  writeLines(path.join(d, 'sieges.jsonl'), [{ province: 'pa', besieger: 'BBB', start: '1448-01-01', end: '1448-09-01', ongoing: false, days: 244, outcome: 'abandoned', garrison_losses: 40, relief_battle_days: 0 }]);
  writeLines(path.join(d, 'reigns.jsonl'), [{ tag: 'AAA', ruler: 9, name: 'Nono', start: '', start_known: false, end: '1450-03-01', ongoing: false, how_ended: 'abdication', successor: 1, successor_was_heir: false }]);
  R14.useArea({ quality: { total_km2: 300 }, provinces: { pa: { km2: 100 }, pb: { km2: 120 }, pc: { km2: 80 } } });
  return d;
}

test('phase 1.4 measures come out with their units, weights and formulas', () => {
  const where = tmp();
  const { snaps } = R.buildRun(synthetic14(where), null, { scenarioFile: scenario(where) });
  const s = snaps.find(x => x.date === '1454-01-01');
  assert.strictEqual(s.deep.debt.total_dc, 6, 'debt in d.c., not a count of loans');
  assert.strictEqual(s.deep.debt.states_with_debt, 1);
  assert.strictEqual(s.deep.debt.debt_to_annual_income_median, 0.5, '6 d.c. on 12 d.c. a year');
  assert.strictEqual(s.deep.prices.grain.median, 0.05);
  assert.strictEqual(s.deep.prices.grain.markets, 2);
  assert.strictEqual(s.deep.stocks.provinces_of_states.grain, 10);
  assert.strictEqual(s.deep.logistics.fatigue_mean_weighted_points, 30);
  assert.strictEqual(s.deep.logistics.supply_mean_weighted_percent, 80);
  assert.strictEqual(s.deep.armies.fatigue_mean_weighted_points, 47.5, 'by men: (1000 x 10 + 3000 x 60) / 4000');
  assert.strictEqual(s.deep.armies.fatigue_mean_simple_points, 35, 'the simple mean of two armies is another number');
  assert.strictEqual(s.deep.wars.goal_met, 1);
  assert.strictEqual(s.deep.wars.attacker_won, 1);
  assert.deepStrictEqual(s.deep.wars.by_reason, { capitulation: 1 });
  assert.deepStrictEqual(s.deep.sieges.by_outcome, { abandoned: 1 }, 'abandoned, not lost');
  assert.deepStrictEqual(s.deep.reigns.by_how, { abdication: 1 }, 'a change of ruler is not a death');
  assert.strictEqual(s.deep.reigns.reigns_begun_before_the_run, 1);
  const owned = s.deep.territory.by_state.owned, controlled = s.deep.territory.by_state.controlled;
  assert.strictEqual(owned.AAA, 100);
  assert.strictEqual(controlled.AAA, 220, 'it holds pb as well');
  assert.strictEqual(controlled.BBB, 0, 'owner of pb, which it does not hold');
  assert.strictEqual(owned.BBB, 120, 'owning is not holding');
});
test('a run of an earlier phase says "non registrato", never zero, and still makes its reports', () => {
  const where = tmp();
  R14.useArea(null);
  const { snaps } = R.buildRun(synthetic('1464-01-01'), null, { scenarioFile: scenario(where) });
  const s = snaps.find(x => x.date === '1454-01-01');
  assert.strictEqual(s.deep.availability.debt, 'non registrato nella corsa');
  assert.strictEqual(s.deep.availability.wars, 'non registrato nella corsa');
  assert.strictEqual(s.deep.availability.demography, 'non simulato');
  assert.strictEqual(s.deep.debt, undefined);
  assert.strictEqual(s.deep.prices, undefined);
  const out = R.writeRun(synthetic('1464-01-01'), where, null, { scenarioFile: scenario(where) }).out;
  const md = fs.readFileSync(path.join(out, 'decennial', '1454-01-01.md'), 'utf8');
  assert.ok(md.includes('Debito: non registrato nella corsa.'));
  assert.strictEqual(fs.readFileSync(path.join(out, 'tables', 'debt.csv'), 'utf8').trim().split('\n').length, 1, 'only the header: no made-up rows');
});
test('every state that ever appears has its sheet, a vanished one included', () => {
  const where = tmp();
  const dir = synthetic14(where);
  const states = fs.readFileSync(path.join(dir, 'states.jsonl'), 'utf8').trim().split('\n').map(l => JSON.parse(l)).filter(s => !(s.tag === 'BBB' && s.date !== '1444-01-01'));
  writeLines(path.join(dir, 'states.jsonl'), states);
  const out = R.writeRun(dir, where, null, { scenarioFile: scenario(where) }).out;
  const sheet = fs.readFileSync(path.join(out, 'countries', 'BBB.md'), 'utf8');
  assert.ok(sheet.includes('| 1454-01-01 | assente |'), 'gone, and said so');
  assert.ok(fs.readFileSync(path.join(out, 'tables', 'country_history.csv'), 'utf8').includes('1444-01-01,BBB'));
  R14.useArea(null);
});
test('the catalogue gives every metric an id, a unit, a type and a source', () => {
  const catalog = JSON.parse(fs.readFileSync(path.join(__dirname, 'configs', 'metrics_catalog.json'), 'utf8'));
  const ids = new Set();
  for (const m of catalog.metrics) {
    for (const k of ['id', 'name', 'category', 'type', 'unit', 'source', 'availability', 'aggregation']) assert.ok(m[k] !== undefined && m[k] !== '', `${m.id}: ${k}`);
    assert.ok(['stock', 'flow', 'event', 'state', 'derived'].includes(m.type), m.id);
    assert.ok(['verified', 'partial', 'absent'].includes(m.availability), m.id);
    assert.ok(!ids.has(m.id), 'one name, one quantity: ' + m.id);
    ids.add(m.id);
  }
  assert.strictEqual(catalog.metrics.find(m => m.id === 'dem.population').availability, 'absent');
});

// --- a real campaign, when given ---------------------------------------------------------------------------------------------
const real = process.argv[2];
if (real) {
  test('the full campaign of phase 1.2: 39 reports, reconstruction equal to the run on every date', () => {
    const { snaps } = R.buildRun(real, path.join(path.dirname(real), 'initial_1444'));
    const reached = snaps.filter(s => s.reached);
    assert.strictEqual(reached.length, 39);
    for (const s of reached) assert.deepStrictEqual(s.checks, [], s.date);
    assert.strictEqual(reached[0].states.length > 250, true);
    assert.strictEqual(reached[reached.length - 1].date, '1821-12-31');
  });
}
console.log(`${count} tests passed`);
