#!/usr/bin/env node
// Tests of the save integrity test (anomaly.js saveIntegrity, from the command line in save_check.js): a small save that is
// consistent, the same save broken one reference at a time, and the final saves of the laboratory when they are on the disk.
//   node tools/simulation_lab/test_save_check.js
'use strict';
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const { checkSave, check } = require('./save_check.js');

let passed = 0, failed = 0;
function test(name, fn) {
  try { fn(); passed++; console.log(`ok   ${name}`); }
  catch (e) { failed++; console.log(`FAIL ${name}\n     ${e.stack.split('\n').slice(0, 3).join('\n     ')}`); }
}

function small() {
  return {
    meta: { format: 26, game_date: '1500-01-01', checksum: '0123456789abcdef' },
    state: {
      today: '1500-01-01', nations: { AAA: {}, BBB: {} }, provinces: { p1: { owner: 'AAA', controller: '' }, p2: { owner: 'BBB', controller: 'AAA' }, p3: { owner: '', controller: '' } },
      relations: [{ a: 'AAA', b: 'BBB', type: 'alliance' }, { a: 'BBB', b: 'BBB', type: 'civil_war' }], treaties: [{ id: 1, a: 'AAA', b: 'BBB', type: 'non_aggression', since: '1499-01-01', until: '' }], next_treaty_id: 2, truces: [{ a: 'AAA', b: 'BBB', until: '1501-01-01' }],
      dynasties: [{ id: 'dyn_A', nation: 'AAA' }], characters: [{ id: 1, name: 'R', dynasty: 'dyn_A', nation: 'AAA', father: 0, birth: '1460-01-01', death: '' }, { id: 2, name: 'H', dynasty: 'dyn_A', nation: 'AAA', father: 1, birth: '1480-01-01', death: '' }], next_character_id: 3,
      courts: { AAA: { ruler: 1, heir: 2 }, BBB: { ruler: 0, heir: 0 } },
      armies: [{ id: 1, owner: 'AAA', province: 'p1', commander: 1, regiments: [{ id: 1, men: 900, max_men: 1000 }] }], next_army_id: 2, next_regiment_id: 2,
      commanders: [{ id: 1, owner: 'AAA', army: 1 }], next_commander_id: 2,
      economy: { countries: { AAA: { treasury: 100 }, BBB: { treasury: -5 } } },
      war: { unions: [], prisoners: [], reparations: [{ payer: 'BBB', payee: 'AAA' }], ceded_from: { p2: 'AAA' }, cities: { p1: {} } }, occupations: {}, taken_from: {},
    },
  };
}
const after = mutate => { const s = small(); mutate(s.state, s); return checkSave(s); };
const has = (list, what) => list.some(x => x.what === what);

test('a consistent save has no error and no warning (the civil war of the scenario is its convention)', () => {
  const r = checkSave(small());
  assert.strictEqual(r.error_count, 0, JSON.stringify(r.errors));
  assert.strictEqual(r.warning_count, 0, JSON.stringify(r.warnings));
});
test('every broken reference of phase 1.9 is an error', () => {
  const cases = {
    'personaggio: identificativo ripetuto': s => { s.characters.push({ ...s.characters[1] }); },
    'personaggio: identificativo oltre il contatore': s => { s.next_character_id = 2; },
    'reggimento: identificativo ripetuto': s => { s.armies.push({ id: 5, owner: 'BBB', province: 'p2', commander: 0, regiments: [{ id: 1, men: 1, max_men: 1 }] }); s.next_army_id = 6; },
    'trattato: identificativo oltre il contatore': s => { s.next_treaty_id = 1; },
    'esercito con un comandante inesistente': s => { s.armies[0].commander = 7; },
    'comandante di un esercito inesistente': s => { s.commanders[0].army = 9; },
    'comandante senza Stato': s => { s.commanders[0].owner = 'ZZZ'; },
    'riparazione con uno Stato inesistente': s => { s.war.reparations[0].payer = 'ZZZ'; },
    'cessione con provincia o Stato inesistente': s => { s.war.ceded_from.nowhere = 'AAA'; },
    'città di una provincia inesistente': s => { s.war.cities.nowhere = {}; },
    'provincia con proprietario inesistente': s => { s.provinces.p1.owner = 'ZZZ'; },
    'formato del salvataggio': (s, save) => { save.meta.format = 25; },
    "data dell'intestazione": (s, save) => { save.meta.game_date = '1499-12-31'; },
  };
  for (const [what, f] of Object.entries(cases)) { const r = after(f); assert.ok(has(r.errors, what), `${what}: ${JSON.stringify(r.errors)}`); }
});
test('a dead ruler or heir still in place, and an expired truce, are warnings: the file is consistent, the world is not', () => {
  assert.ok(has(after(s => { s.characters[0].death = '1490-01-01'; }).warnings, 'sovrano con data di morte passata ancora sul trono'));
  const heir = after(s => { s.characters[1].death = '1499-01-01'; });
  assert.ok(has(heir.warnings, 'erede con data di morte passata ancora erede'));
  assert.strictEqual(heir.error_count, 0);
  assert.ok(has(after(s => { s.truces[0].until = '1499-01-01'; }).warnings, 'tregua scaduta ancora registrata'));
});

const RUNS = path.join(__dirname, 'runs');
for (const run of ['e18_baseline_1444', 'continuation_1444_to_1821']) {
  const f = path.join(RUNS, run, 'final.save.json');
  if (fs.existsSync(f)) test(`archive: the final save of ${run} has no error`, () => { const r = check(f); assert.strictEqual(r.error_count, 0, JSON.stringify(r.errors)); assert.strictEqual(r.format, 26); });
}

console.log(`\n${passed} passed, ${failed} failed`);
process.exit(failed ? 1 : 0);
