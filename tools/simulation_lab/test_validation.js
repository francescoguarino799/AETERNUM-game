#!/usr/bin/env node
// node tools/simulation_lab/test_validation.js [RUN_DIR]: the choice of the level, the reuse of a run, and, with a real run, that the identity here is the engine's.
'use strict';
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { identity, levelFor, findReusable } = require('./validation.js');
const config = JSON.parse(fs.readFileSync(path.join(__dirname, 'configs', 'validation_levels.json'), 'utf8'));

let count = 0;
const test = (name, fn) => { fn(); ++count; console.log('ok  ' + name); };
const level = files => levelFor(files, config).level;

test('a change to the interface asks for no simulation of history', () => assert.strictEqual(level(['src/app/hud_ui.cpp', 'src/render/map_renderer.cpp']), 'L1'));
test('documents and tools ask for no simulation', () => assert.strictEqual(level(['docs/x.md', 'tools/simulation_lab/analyze.js', 'tests/test_goods.cpp']), 'L1'));
test('the instruments of the lab ask for a smoke test', () => assert.strictEqual(level(['src/sim/world_activity.cpp']), 'L2'));
test('the economy asks for three seeds, with a comparison', () => {
  assert.strictEqual(level(['src/sim/goods.cpp']), 'L3');
  assert.ok(levelFor(['data/rules/economy.json'], config).why[0].compare);
});
test('diplomacy asks for three seeds', () => assert.strictEqual(level(['src/sim/diplomacy.cpp']), 'L3'));
test('the strategic AI asks for ten seeds', () => assert.strictEqual(level(['src/sim/ai.cpp']), 'L4'));
test('the calendar and the engine ask for a full campaign', () => {
  for (const f of ['src/sim/date.cpp', 'src/sim/simulation.cpp', 'src/sim/save.cpp', 'src/sim/engine.cpp', 'data/geo/climate_model.json']) assert.strictEqual(level([f]), 'L5', f);
});
test('the strongest rule wins', () => assert.strictEqual(level(['src/app/hud_ui.cpp', 'src/sim/ai.cpp', 'src/sim/goods.cpp']), 'L4'));
test('an unknown file gets the prudent level', () => assert.strictEqual(level(['src/sim/never_seen.cpp']), 'L5'));
test('nothing changed: no level', () => assert.strictEqual(level([]), null));
test('every level in the rules exists', () => { for (const r of config.rules) assert.ok(config.levels[r.level], r.name); });

test('a run is reused only when identity, seed, date and result all fit', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'lab-reuse-'));
  const put = (name, meta, result) => {
    fs.mkdirSync(path.join(dir, name));
    fs.writeFileSync(path.join(dir, name, 'metadata.json'), JSON.stringify(meta));
    fs.writeFileSync(path.join(dir, name, 'result.json'), JSON.stringify(result));
  };
  const good = { seed: '7', status: 'completed', reached_until: true, invariant_violations: 0, game_date: '1544-01-01', final_checksum: 'abc' };
  put('fits', { config_key: 'K' }, good);
  put('other_key', { config_key: 'Z' }, good);
  put('other_seed', { config_key: 'K' }, { ...good, seed: '8' });
  put('failed', { config_key: 'K' }, { ...good, status: 'failed' });
  put('broken', { config_key: 'K' }, { ...good, invariant_violations: 3 });
  put('too_short', { config_key: 'K' }, { ...good, game_date: '1494-01-01' });
  assert.deepStrictEqual(findReusable(dir, 'K', 7, '1544-01-01').map(r => r.run), ['fits']);
  assert.deepStrictEqual(findReusable(dir, 'K', 7, '1500-01-01').map(r => r.run), ['fits']);
  assert.deepStrictEqual(findReusable(dir, 'K', 7, '1600-01-01'), []);
  fs.rmSync(dir, { recursive: true });
});

const run = process.argv[2];
if (run) {
  test('the identity computed here is the one the engine wrote', () => {
    const meta = JSON.parse(fs.readFileSync(path.join(run, 'metadata.json'), 'utf8'));
    const mine = identity(path.resolve(__dirname, '..', '..'), meta.binary.path, meta.scenario, meta.flags);
    assert.strictEqual(mine.binary, meta.binary.sha256);
    assert.strictEqual(mine.rules.sha256, meta.rules.sha256);
    assert.strictEqual(mine.scenarioData.sha256, meta.scenario_data.sha256);
    assert.strictEqual(mine.geography.sha256, meta.geography.sha256);
    assert.strictEqual(mine.sources.sha256, meta.sources.sha256);
    assert.strictEqual(mine.config_key, meta.config_key);
  });
}
console.log(`${count} tests passed`);
