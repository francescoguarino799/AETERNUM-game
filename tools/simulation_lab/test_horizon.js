#!/usr/bin/env node
// Tests of horizon.js: the rule it reads, the identity it reads, and the real runs of phase 1.7 when they are on the disk.
//   node tools/simulation_lab/test_horizon.js
'use strict';
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const H = require('./horizon.js');

let passed = 0, failed = 0;
function test(name, fn) {
  try { fn(); passed++; console.log(`ok   ${name}`); }
  catch (e) { failed++; console.log(`FAIL ${name}\n     ${e.stack.split('\n').slice(0, 3).join('\n     ')}`); }
}

test('the level a horizon lets a province reach, at the nominal gain (economy.json: 144 months at 3, +50% a point)', () => {
  assert.strictEqual(H.capFor(240), 5);
  assert.strictEqual(H.capFor(300), 6);
  assert.strictEqual(H.capFor(360), 7);
  assert.strictEqual(H.capFor(143), 3);
});
test('the horizon of a run is read from its flags; none is the game, 240', () => {
  assert.strictEqual(H.horizonOf({ flags: [] }), 240);
  assert.strictEqual(H.horizonOf({}), 240);
  assert.strictEqual(H.horizonOf({ flags: ['investment_payback_months=360'] }), 360);
});
test('every metric of the main table has a label and a reader', () => {
  for (const [label, f] of H.METRICS) { assert.ok(label); assert.strictEqual(typeof f, 'function'); }
  for (const k of ['Investimenti totali', 'Punti di sviluppo aggiunti', 'Province investite', 'Province al livello 5', 'Sviluppo medio finale (province possedute)', 'Spesa totale per sviluppo, d.c.', 'Tesoreria mondiale finale, d.c.', 'Mesi di entrate, mediana finale', 'Quota delle entrate spesa (corsa)', 'Guerre dichiarate', 'Cambi di proprietario'])
    assert.ok(H.METRICS.some(m => m[0] === k), k);
});

test('phase 1.9: the decades follow the run, a century gives the dates of 1.7', () => {
  assert.deepStrictEqual(H.datesFor(1444, 1543), [1444, 1454, 1464, 1474, 1484, 1494, 1504, 1514, 1524, 1534, 1544]);
  const full = H.datesFor(1444, 1821);
  assert.strictEqual(full[full.length - 2], 1814);
  assert.strictEqual(full[full.length - 1], 1822, 'the end of 1821');
});
test('phase 1.9: stops of 20 years and the years that come back after the first', () => {
  const y = (year, g) => ({ year, economic: { development_gained: g } });
  const years = [...Array(30)].map((_, i) => y(1500 + i, i < 5 ? 9 : 1)).concat([y(1530, 7)], [...Array(25)].map((_, i) => y(1531 + i, 0)));
  const r = H.stopsOf(years);
  assert.deepStrictEqual(r.stops.map(x => [x.from, x.to]), [[1505, 1529], [1531, 1555]]);
  assert.ok(r.stops[1].open_at_end);
  assert.deepStrictEqual(r.revivals.map(x => x.year), [1530]);
});

const RUNS = path.join(__dirname, 'runs');
const done = name => { const f = path.join(RUNS, name, 'result.json'); return fs.existsSync(f) && JSON.parse(fs.readFileSync(f, 'utf8')).status === 'completed'; };
if (done('h17_240_1444') && done('h17_300_1444')) test('archive: 240 and 300 months on the seed 1444', () => {
  const a = H.analyzeRun(path.join(RUNS, 'h17_240_1444')), b = H.analyzeRun(path.join(RUNS, 'h17_300_1444'));
  assert.strictEqual(a.horizon, 240);
  assert.strictEqual(b.horizon, 300);
  assert.strictEqual(a.binary, b.binary, 'the same engine');
  assert.strictEqual(a.rules, b.rules);
  assert.notStrictEqual(a.config_key, b.config_key, 'another configuration');
  assert.strictEqual(a.investment.executed_over_240, 0, 'at 240 nothing beyond 240 is bought');
  assert.ok(b.investment.max_payback_executed <= 300);
});

console.log(`\n${passed} passed, ${failed} failed`);
process.exit(failed ? 1 : 0);
