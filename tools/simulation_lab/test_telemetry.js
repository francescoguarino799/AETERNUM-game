#!/usr/bin/env node
// Tests of telemetry.js on telemetry written by hand: every reading and every cause against a known answer.
//   node tools/simulation_lab/test_telemetry.js
'use strict';
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const T = require('./telemetry.js');

let passed = 0, failed = 0;
function test(name, fn) {
  try { fn(); passed++; console.log(`ok   ${name}`); }
  catch (e) { failed++; console.log(`FAIL ${name}\n     ${e.stack.split('\n').slice(0, 3).join('\n     ')}`); }
}

const HEADER = { schema: 'aeternum-ai-telemetry/1', experiment_id: 'x', seed: '1' };
const tally = (year, tag, subsystem, decision, outcome, reason, count, values = {}, extra = {}) => ({ kind: 'tally', year, partial: false, tag, subsystem, decision, outcome, reason, count, first: { date: `${year}-03-01`, subject: extra.subject || '', values }, min: extra.min || values, max: extra.max || values, sum: extra.sum || values });
const event = (date, tag, subsystem, decision, outcome, reason, subject, values = {}) => ({ kind: 'event', date, tag, subsystem, decision, outcome, reason, subject, values });
const ledger = (year, tag, income, expenses, start, end, items = {}) => ({ kind: 'ledger', year, partial: false, tag, months: 12, items: { tax: income, production: 0, uncollected: 0, court: expenses, military: 0, reinforcement: 0, campaign: 0, war: 0, ...items }, income, expenses, balance: income - expenses, treasury_start: start, treasury_end: end });
const devYears = gains => gains.map((g, i) => ({ year: 1444 + i, economic: { development_gained: g } }));
const SCENARIO = { nations: [{ tag: 'AAA' }, { tag: 'BBB' }, { tag: 'MOS' }], provinces: { p1: { owner: 'AAA' }, p2: { owner: 'BBB', controller: 'AAA' } }, relations: [] };

function runWith(rows, o = {}) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'tele-'));
  if (rows) fs.writeFileSync(path.join(dir, 'telemetry.jsonl'), [JSON.stringify(o.header || HEADER), ...rows.map(r => JSON.stringify(r))].join('\n') + '\n');
  const run = { dir, meta: { experiment_id: 'x', seed: o.seed || '1', start_date: '1444-01-01' }, result: { game_date: o.end || '1544-01-01' }, years: o.years || devYears(Array(100).fill(0)), events: o.events || [], scenario: o.scenario || SCENARIO, extra: { wars: o.wars || [] } };
  return { run, snaps: o.snaps || [] };
}
const analyze = (rows, o) => T.analyzeBuilt(runWith(rows, o));
const cause = (a, id) => a.causes.find(c => c.id === id);

test('a run without telemetry has none: nothing is rebuilt and called a decision', () => {
  const a = analyze(null);
  assert.strictEqual(a.has_telemetry, false);
  assert.ok(/non registrata/.test(a.missing));
  const files = T.filesOf(a, []);
  assert.ok(files['decisions.md'].includes('non registrata'));
  assert.ok(T.sectionOf(a, { date: '1454-01-01' }, null, false).join('\n').includes('non registrata'));
});
test('a telemetry of another schema is refused', () => {
  assert.throws(() => analyze([], { header: { schema: 'aeternum-ai-telemetry/9' } }), /schema/);
});
test('tallies add up by reason and by decade; a decision of the first of January belongs to the year that closes', () => {
  const a = analyze([tally(1444, 'AAA', 'investment', 'invest', 'rejected', 'insufficient_treasury', 3), tally(1453, 'BBB', 'investment', 'invest', 'rejected', 'insufficient_treasury', 2), tally(1454, 'AAA', 'investment', 'invest', 'rejected', 'insufficient_treasury', 5), event('1455-01-01', 'AAA', 'investment', 'invest', 'executed', 'payback_within_horizon', 'p1', { cost: 7 })]);
  const t = a.totals.find(x => x.reason === 'insufficient_treasury');
  assert.strictEqual(t.count, 10);
  assert.deepStrictEqual(t.by_decade, { 1444: 5, 1454: 5 });
  const l = T.loadTelemetry(runWith([event('1455-01-01', 'AAA', 'investment', 'invest', 'executed', 'x', 'p1')]).run.dir);
  assert.strictEqual(l.events[0].year, 1454);
});
test('the first stop of development: the first 20 years without a year of 5 points', () => {
  assert.strictEqual(T.firstStop(devYears([9, 9, 9, ...Array(25).fill(0)])), 1447);
  assert.strictEqual(T.firstStop(devYears([...Array(15).fill(0), 9, ...Array(10).fill(0)])), null);
});
test('the census: horizons cumulate, a valid investment elsewhere is counted, the levels are kept', () => {
  const rows = [
    tally(1453, 'AAA', 'investment_census', 'province_payback', 'census', 'within_horizon', 10, { development: 3, payback_months: 144, affordable: 1 }, { max: { development: 4, payback_months: 216 }, sum: { affordable: 6 } }),
    tally(1453, 'AAA', 'investment_census', 'province_payback', 'census', 'within_300', 4, { development: 5, payback_months: 288 }, { min: { development: 5, payback_months: 288 } }),
    tally(1453, 'AAA', 'investment_census', 'province_payback', 'census', 'beyond_720', 1, { development: 9, payback_months: 900 }, { min: { development: 9, payback_months: 900 } }),
    tally(1453, 'AAA', 'investment_census', 'state_summary', 'census', 'other_province_within_horizon', 2, { first_payback_months: 288, best_payback_months: 144 }, { subject: 'p1' }),
    tally(1453, 'BBB', 'investment_census', 'state_summary', 'census', 'none_within_horizon', 1),
  ];
  const c = analyze(rows).investment.census[0];
  assert.strictEqual(c.cumulative[240], 10);
  assert.strictEqual(c.cumulative[300], 14);
  assert.strictEqual(c.bands.beyond_720, 1);
  assert.strictEqual(c.affordable_within_horizon, 6);
  assert.strictEqual(c.max_development_within_horizon, 4);
  assert.strictEqual(c.min_development_beyond_horizon, 5);
  assert.strictEqual(c.verdicts.other_province_within_horizon, 2);
  assert.strictEqual(c.ignored_cases[0].best_payback, 144);
});
const stopped = devYears([9, 9, ...Array(98).fill(0)]);  // stop from 1446
test('A1 and A3: after the stop the horizon, not the reserve, turns the investments down', () => {
  const rows = [tally(1453, 'AAA', 'investment_census', 'province_payback', 'census', 'within_horizon', 1, { development: 3 }, { max: { development: 4 } }), tally(1453, 'AAA', 'investment_census', 'province_payback', 'census', 'within_300', 90, { development: 5, payback_months: 288 }), tally(1460, 'AAA', 'investment', 'invest', 'rejected', 'payback_exceeds_horizon', 50), tally(1460, 'AAA', 'investment', 'invest', 'rejected', 'insufficient_treasury', 5)];
  const a = analyze(rows, { years: stopped });
  assert.strictEqual(cause(a, 'A1').pass, true);
  assert.strictEqual(cause(a, 'A3').pass, false, 'the reserve is not the main reason after the stop');
  const b = analyze([...rows.slice(0, 2), tally(1460, 'AAA', 'investment', 'invest', 'rejected', 'insufficient_treasury', 500), tally(1460, 'AAA', 'investment', 'invest', 'rejected', 'payback_exceeds_horizon', 5)], { years: stopped });
  assert.strictEqual(cause(b, 'A1').pass, false);
  assert.strictEqual(cause(b, 'A3').pass, true);
  const short = analyze(rows, { years: devYears(Array(10).fill(9)) });
  assert.strictEqual(cause(short, 'A1').pass, null, 'without a stop: unresolved, not false');
});
test('B1 and B2: the money stays with no use, and the rich do not spend more on war', () => {
  const rows = [];
  for (let y = 1446; y < 1450; y++) for (const [tag, k] of [['AAA', 10], ['BBB', 1], ['MOS', 1], ['CCC', 1]]) rows.push(ledger(y, tag, 1200, 600, 1000 * k * (y - 1445), 1000 * k * (y - 1444), { military: tag === 'AAA' ? 10 : 100 }));
  const a = analyze(rows, { years: stopped });
  assert.strictEqual(cause(a, 'B1').pass, true);
  assert.strictEqual(cause(a, 'B2').pass, true);
  assert.strictEqual(analyze([], { years: stopped }).causes.find(c => c.id === 'B1').pass, null, 'no ledger: unresolved');
});
test('C1: annexation never asked, and a treaty with an annexation contradicts it', () => {
  const rows = [tally(1450, 'AAA', 'peace', 'demands', 'selected', 'goal_vassalize', 4), tally(1450, 'AAA', 'peace', 'annex', 'not_considered', 'no_rule_proposes_annex', 4)];
  assert.strictEqual(cause(analyze(rows, { wars: [{ ongoing: false, clauses: 'vassalize::BBB' }] }), 'C1').pass, true);
  assert.strictEqual(cause(analyze(rows, { wars: [{ ongoing: false, clauses: 'annex::BBB' }] }), 'C1').pass, false);
});
test('C2: vassalize comes from the rule of four times the development', () => {
  const goal = (ratio, reason = 'vassalize') => event('1450-02-01', 'AAA', 'war', 'goal', 'selected', reason, 'BBB', { development: 4 * ratio, target_development: 4, given: 0 });
  assert.strictEqual(cause(analyze([goal(5), goal(6), goal(1, 'territory')]), 'C2').pass, true);
  assert.strictEqual(cause(analyze([goal(3), goal(6)]), 'C2').pass, false, 'a vassalize under four times would contradict the reading of the code');
});
test('C4 and D2: what turns the targets down, and the alliances blocking more and more', () => {
  const rows = [tally(1445, 'AAA', 'war', 'target', 'rejected', 'opinion_too_high', 100), tally(1445, 'AAA', 'war', 'target', 'blocked', 'bond:alliance', 2), tally(1535, 'AAA', 'war', 'target', 'blocked', 'bond:alliance+vassal', 9)];
  const a = analyze(rows);
  assert.strictEqual(cause(a, 'C4').pass, true);
  assert.strictEqual(cause(a, 'D2').pass, true);
  assert.strictEqual(a.war.targets_by_decade.find(d => d.decade === 1534).alliance, 9);
});
test('D1: every month of an alliance never looked at, and none ended', () => {
  const al = { kind: 'alliance', year: 1450, a: 'AAA', b: 'BBB', months_in_force: 12, dissolution: { outcome: 'not_considered', reason: 'no_ai_procedure', months: 12 } };
  assert.strictEqual(cause(analyze([al]), 'D1').pass, true);
  assert.strictEqual(cause(analyze([al], { events: [{ kind: 'bond_ended', type: 'alliance', a: 'AAA', b: 'BBB', date: '1460-01-01' }] }), 'D1').pass, false);
});
test('M1 and S1: Moscow decides like the others; the controls of the scenario stop investments', () => {
  const a = analyze([tally(1450, 'MOS', 'war', 'declare', 'rejected', 'no_eligible_target', 6), tally(1450, 'BBB', 'investment', 'invest', 'failed', 'occupied', 3)], { scenario: { ...SCENARIO, nations: [...SCENARIO.nations, { tag: 'DEL' }] } });
  assert.strictEqual(cause(a, 'M1').pass, true);
  assert.strictEqual(cause(a, 'A5').pass, true);
  assert.strictEqual(a.scenario_control.provinces.length, 1);
  const s = analyze([tally(1450, 'DEL', 'investment', 'invest', 'failed', 'occupied', 3)]);
  assert.strictEqual(cause(s, 'S1').pass, true);
});
test('great powers: subordinate, no decision cycle, evaluates and rejects', () => {
  const events = [{ kind: 'bond_new', type: 'vassal', a: 'FRA', b: 'ING', date: '1445-01-01' }];
  const rows = [tally(1450, 'OTT', 'war', 'target', 'selected', 'eligible', 3), tally(1450, 'OTT', 'war', 'declare', 'deferred', 'chance_not_drawn', 3), tally(1450, 'UNG', 'war', 'declare', 'not_considered', 'already_at_war', 6)];
  const a = analyze(rows, { events, end: '1454-01-01' });
  const at = tag => a.great_powers.find(g => g.tag === tag && g.decade === 1444);
  assert.strictEqual(at('FRA').class, 'subordinate');
  assert.strictEqual(at('UNG').class, 'no_decision_cycle');
  assert.strictEqual(at('OTT').class, 'evaluates_and_rejects');
});
test('the status of a cause: verified, strong, probable, hypothesis, unresolved', () => {
  const coded = { code: { proved: true } }, uncoded = { code: { proved: false } };
  assert.strictEqual(T.statusOf(coded, [{ pass: true }, { pass: true }]), 'Verified');
  assert.strictEqual(T.statusOf(uncoded, [{ pass: true }, { pass: true }]), 'Strong Evidence');
  assert.strictEqual(T.statusOf(coded, [{ pass: true }, { pass: true }, { pass: false }]), 'Strong Evidence');
  assert.strictEqual(T.statusOf(uncoded, [{ pass: true }, { pass: false }]), 'Probable');
  assert.strictEqual(T.statusOf(coded, [{ pass: false }]), 'Hypothesis');
  assert.strictEqual(T.statusOf(coded, [{ pass: null }]), 'Unresolved');
});
test('C5 needs the seed 7 and another seed: a single run leaves it unresolved', () => {
  const goal = (seed, n) => analyze(Array.from({ length: n }, () => tally(1450, 'AAA', 'peace', 'cede_province', 'selected', 'within_budget', 1)).concat(Array.from({ length: n }, () => event('1450-02-01', 'AAA', 'war', 'goal', 'selected', 'territory', 'BBB', { development: 1, target_development: 1, given: 0 }))), { seed });
  assert.strictEqual(T.combine([goal('7', 3)]).find(c => c.id === 'C5').status, 'Unresolved');
  assert.strictEqual(T.combine([goal('7', 3), goal('1444', 1)]).find(c => c.id === 'C5').status, 'Probable');
  assert.strictEqual(T.combine([goal('7', 1), goal('1444', 3)]).find(c => c.id === 'C5').status, 'Hypothesis');
});
test('the catalog: every cause has a test, a criterion, alternatives and its code evidence', () => {
  for (const c of T.catalog().causes) {
    assert.ok(T.TESTS[c.test], c.id);
    for (const k of ['description', 'criticality', 'subsystem', 'data', 'criterion', 'alternatives', 'excluded_when', 'code']) assert.ok(c[k] !== undefined, `${c.id} ${k}`);
  }
  assert.deepStrictEqual(T.catalog().statuses, ['Verified', 'Strong Evidence', 'Probable', 'Hypothesis', 'Unresolved']);
});
test('files: the summary, the reasons, the flows, the census, the powers and the causes', () => {
  const a = analyze([tally(1450, 'AAA', 'investment', 'invest', 'rejected', 'insufficient_treasury', 1), ledger(1450, 'AAA', 10, 5, 0, 5)]);
  const f = T.filesOf(a, a.tallies);
  for (const k of ['decision_summary.json', 'decision_summary.csv', 'decision_reasons.csv', 'treasury_flows.csv', 'investment_census.csv', 'great_powers.csv', 'root_causes.json', 'decisions.md']) assert.ok(f[k], k);
  assert.ok(!('tallies' in JSON.parse(f['decision_summary.json'])), 'the tallies are in the CSV, not repeated');
});

// The real runs of phase 1.6, when they are on the disk.
const RUN = path.join(__dirname, 'runs', 'tele16_1444');
const done = fs.existsSync(path.join(RUN, 'result.json')) && JSON.parse(fs.readFileSync(path.join(RUN, 'result.json'), 'utf8')).status === 'completed';
if (done && fs.existsSync(path.join(RUN, 'telemetry.jsonl'))) test('archive: the seed 1444 with telemetry', () => {
  const R = require('./report.js');
  const a = T.analyzeBuilt(R.buildRun(RUN, null, { diagnostics: false }));
  assert.ok(a.has_telemetry);
  assert.ok(a.first_stop >= 1475 && a.first_stop <= 1516);
  assert.strictEqual(cause(a, 'C1').pass, true);
  assert.strictEqual(cause(a, 'D1').pass, true);
});

console.log(`\n${passed} passed, ${failed} failed`);
process.exit(failed ? 1 : 0);
