#!/usr/bin/env node
// Tests of anomaly.js: one synthetic world per case, built by hand, so every detector is checked against a known answer,
// then the real runs of the archive when they are on the disk.
//   node tools/simulation_lab/test_anomaly.js
'use strict';
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const A = require('./anomaly.js');

const catalog = A.loadCatalog();
let passed = 0, failed = 0;
function test(name, fn) {
  try { fn(); passed++; console.log(`ok   ${name}`); }
  catch (e) { failed++; console.log(`FAIL ${name}\n     ${e.stack.split('\n').slice(0, 3).join('\n     ')}`); }
}

// --- a small world --------------------------------------------------------------------------------------------------------
const SCENARIO = {
  nations: [{ tag: 'AAA', capital: 'p1' }, { tag: 'BBB', capital: 'p3' }, { tag: 'CCC', capital: 'p5' }],
  provinces: { p1: { owner: 'AAA' }, p2: { owner: 'AAA' }, p3: { owner: 'BBB' }, p4: { owner: 'BBB' }, p5: { owner: 'CCC' }, p6: { owner: 'CCC' } },
  relations: [],
};
const row = (tag, o = {}) => ({ tag, provinces: 2, controlled: 2, development: 8, men: 10000, armies: 1, treasury_dc: 100000, income_dc: 10000, expenses_dc: 9000, stability: 0, bankruptcies: 0, loans: 0, subordinate_to: [], ...o });
const decade = i => `${1444 + 10 * i}-01-01`;
// States given per decade: fn(i) returns the rows of the snapshot i.
function snaps(n, fn, extra = () => ({})) {
  return Array.from({ length: n }, (_, i) => ({ date: decade(i), kind: i ? 'decade' : 'initial', reached: true, states: fn(i), checks: [], period: i ? { years: Array.from({ length: 10 }, (_, k) => 1434 + 10 * i + k) } : null, ...extra(i) }));
}
const year = (y, o = {}) => ({ year: y, world: { men: 100000, treasuries_dc: 1e6, development: 1000, relations: {}, ...(o.world || {}) }, military: { ...(o.military || {}) }, economic: { ...(o.economic || {}) }, territorial: { ...(o.territorial || {}) }, political: { ...(o.political || {}) }, diplomatic: { ...(o.diplomatic || {}) }, goods: o.goods || {}, logistics: o.logistics, income_dc: o.income_dc, expenses_dc: o.expenses_dc, military_spending_dc: o.military_spending_dc });
function world(o = {}) {
  const until = o.until || decade((o.snaps || []).length ? o.snaps.length - 1 : 5);
  return A.makeContext({
    mode: 'run', meta: { experiment_id: 'test', seed: '1', start_date: '1444-01-01', scenario: 'test', config_key: 'k' },
    result: { game_date: until, status: 'completed', months_checked: 12, invariant_violations: 0, errors: [], warnings: [], ...(o.result || {}) },
    scenario: o.scenario || SCENARIO, years: o.years || [], events: o.events === null ? null : o.events || [], engineAnomalies: o.engineAnomalies || [],
    snaps: o.snaps || [], extra: o.extra || { has: {}, armies: [], wars: [], sieges: [], reigns: [], markets: [] }, save: o.save || null, start: o.start || { men: 100000, development: 1000 },
  });
}
const analyze = ctx => A.analyzeContext(ctx, catalog);
const of = (a, rule, entity) => a.episodes.filter(e => e.rule === rule && e.outcome !== 'data_limitation' && (entity === undefined || e.entity === entity));
const limits = (a, rule) => a.episodes.filter(e => e.rule === rule && e.outcome === 'data_limitation');
const registry = has => ({ has: { wars: true, sieges: true, reigns: true, ...has }, armies: [], wars: [], sieges: [], reigns: [], markets: [] });

// --- the catalog -------------------------------------------------------------------------------------------------------------
test('catalog: every rule documented, every detector catalogued', () => {
  for (const r of catalog.rules) for (const k of ['id', 'name', 'category', 'outcome', 'description', 'metrics', 'formula', 'trigger', 'window', 'severity', 'confidence', 'false_positives', 'resolution', 'reliability', 'params']) assert.ok(r[k] !== undefined, `${r.id}: ${k}`);
  assert.strictEqual(Object.keys(A.DETECTORS).length, catalog.rules.length);
  assert.deepStrictEqual(Object.keys(catalog.categories).length, 5);
  assert.deepStrictEqual(Object.keys(catalog.outcomes).length, 10);
  assert.deepStrictEqual(catalog.severities.map(s => s.level), [0, 1, 2, 3, 4]);
  assert.deepStrictEqual(catalog.structural.map(s => s.id), ['A', 'B', 'C', 'D']);
});
test('catalog: a stasis made of one quiet category is refused', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'anom-'));
  const st = JSON.parse(fs.readFileSync(path.join(__dirname, 'configs', 'stasis.json'), 'utf8'));
  st.min_quiet_categories = 1;
  fs.writeFileSync(path.join(dir, 'stasis.json'), JSON.stringify(st));
  assert.throws(() => A.loadCatalog(path.join(__dirname, 'configs', 'anomaly_catalog.json'), path.join(dir, 'stasis.json')), /min_quiet_categories/);
});

// --- technical --------------------------------------------------------------------------------------------------------------
test('technical: an owner that does not exist', () => {
  const a = analyze(world({ snaps: snaps(2, () => [row('AAA'), row('BBB')]), events: [{ date: '1450-03-01', kind: 'province_owner', province: 'p1', from: 'AAA', to: 'ZZZ' }] }));
  const e = of(a, 'TEC-REF');
  assert.strictEqual(e.length, 1);
  assert.strictEqual(e[0].outcome, 'technical_error');
  assert.strictEqual(e[0].confidence, 'confirmed');
  assert.ok(e[0].severity >= 3);
  const save = { today: '1454-01-01', nations: { AAA: {}, BBB: {} }, provinces: { p1: { owner: 'ZZZ', controller: '' } }, relations: [], treaties: [], truces: [], courts: {}, characters: [], dynasties: [], armies: [], occupations: {}, economy: { countries: {} }, war: {} };
  const s = A.saveIntegrity(save);
  assert.ok(s.errors.some(x => x.what === 'provincia con proprietario inesistente'));
});
test('technical: an army without a state', () => {
  const x = registry({});
  x.armies = [{ date: '1454-01-01', army: 7, owner: 'ZZZ', province: 'p1', men: 1000, regiments: 1, fatigue: 0, supply: 1000, provisions: 0 }];
  const a = analyze(world({ snaps: snaps(2, () => [row('AAA')]), extra: x }));
  assert.ok(of(a, 'TEC-REF').some(e => e.entity === 'armies'));
  const s = A.saveIntegrity({ nations: { AAA: {} }, provinces: { p1: {} }, armies: [{ id: 7, owner: 'ZZZ', province: 'p1', regiments: [] }] });
  assert.ok(s.errors.some(e => e.what === 'esercito senza Stato'));
});
test('technical: values out of scale', () => {
  const x = registry({});
  x.armies = [{ date: '1454-01-01', army: 1, owner: 'AAA', province: 'p1', men: 1000, regiments: 1, fatigue: 0, supply: 1500, provisions: 0 }];
  const a = analyze(world({ snaps: snaps(2, i => [row('AAA', { men: i ? -5 : 100 })]), extra: x }));
  const ents = of(a, 'TEC-RANGE').map(e => e.entity).sort();
  assert.deepStrictEqual(ents, ['armies', 'states']);
  // A negative treasury is a valid economic state, not a technical error.
  const b = analyze(world({ snaps: snaps(2, () => [row('AAA', { treasury_dc: -500 })]) }));
  assert.strictEqual(of(b, 'TEC-RANGE').length, 0);
  assert.ok(of(b, 'ECO-NEG').length === 1);
});
test('technical: an invalid diplomatic reference', () => {
  const a = analyze(world({ snaps: snaps(2, () => [row('AAA')]), events: [{ date: '1445-01-01', kind: 'bond_new', type: 'alliance', a: 'AAA', b: 'ZZZ' }, { date: '1446-01-01', kind: 'bond_ended', type: 'vassal', a: 'AAA', b: 'BBB' }] }));
  assert.ok(of(a, 'TEC-REF').length === 1);
  assert.ok(of(a, 'TEC-INT').some(e => /chiuso senza essere stato aperto/.test(e.evidence)));
  const s = A.saveIntegrity({ nations: { AAA: {}, MOS: {} }, provinces: {}, relations: [{ type: 'alliance', a: 'AAA', b: 'ZZZ' }, { type: 'civil_war', a: 'MOS', b: 'MOS' }, { type: 'alliance', a: 'AAA', b: 'AAA' }] });
  assert.ok(s.errors.some(e => e.what === 'relazione con un partecipante inesistente'));
  // The civil war of a state with itself is the scenario's convention; any other relation with itself is an error.
  assert.strictEqual(s.errors.filter(e => e.what === 'relazione di uno Stato con se stesso').length, 1);
});
test('technical: incoherent dates', () => {
  const x = registry({});
  x.wars = [{ id: 'AAA|BBB|1450-01-01', attacker: 'AAA', defender: 'BBB', start: '1450-01-01', end: '1449-01-01', ongoing: false }];
  const a = analyze(world({ snaps: snaps(2, () => [row('AAA')]), years: [year(1444), year(1446)], events: [{ date: '1444-02-30', kind: 'capital_changed', tag: 'AAA', from: 'p1', to: 'p2' }, { date: '1460-01-01', kind: 'bond_new', type: 'alliance', a: 'AAA', b: 'BBB' }], extra: x }));
  const cal = of(a, 'TEC-CAL');
  assert.ok(cal.some(e => e.entity === 'activity.jsonl'), 'a missing year');
  assert.ok(cal.some(e => e.entity === 'events.jsonl' && /impossibile/.test(e.evidence) && /dopo la fine/.test(e.evidence)));
  assert.ok(of(a, 'TEC-INT').some(e => e.entity === 'wars'));
  // capital_changed moves between provinces: from and to are provinces, not unknown states.
  assert.strictEqual(of(a, 'TEC-REF').length, 0);
  assert.ok(A.validDate('1444-02-29') && !A.validDate('1445-02-29') && !A.validDate('1444-13-01'));
});
test('technical: the invariants of the engine are critical', () => {
  const a = analyze(world({ snaps: snaps(2, () => [row('AAA')]), engineAnomalies: [{ date: '1450-01-01', kind: 'invariant', text: 'x' }, { date: '1450-02-01', kind: 'invariant', text: 'x' }] }));
  const e = of(a, 'TEC-INV');
  assert.strictEqual(e.length, 1);
  assert.strictEqual(e[0].severity, 4);
  assert.strictEqual(e[0].observations, 2);
});
test('technical: checksums of two runs of the same seed', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'anom-'));
  const mk = (name, key, sums) => { const d = path.join(dir, name); fs.mkdirSync(d); fs.writeFileSync(path.join(d, 'metadata.json'), JSON.stringify({ seed: '5', scenario: 's', start_date: '1444-01-01', config_key: key })); fs.writeFileSync(path.join(d, 'activity.jsonl'), sums.map((c, i) => JSON.stringify({ year: 1444 + i, checksum: c })).join('\n')); return d; };
  const p = A.checksumPairs([mk('a', 'k1', ['x', 'y', 'z']), mk('b', 'k1', ['x', 'y', 'w']), mk('c', 'k2', ['x', 'y', 'z'])]);
  const ab = p.find(q => q.a === 'a' && q.b === 'b'), ac = p.find(q => q.a === 'a' && q.b === 'c');
  assert.strictEqual(ab.severity, 4);
  assert.strictEqual(ab.first_difference, 1446);
  assert.strictEqual(ac.first_difference, null);
  assert.strictEqual(ac.severity, 0);
  // Identical checksums under two identities prove the two engines equal on that seed: the groups may be joined.
  const g = A.groupRuns([{ run: 'a', config_key: 'k1' }, { run: 'c', config_key: 'k2' }], p, false);
  assert.strictEqual(g.groups.length, 1);
  assert.strictEqual(g.proof.length, 1);
});

// --- economic ---------------------------------------------------------------------------------------------------------------
test('economic: an isolated deficit stays Low and unconfirmed', () => {
  const a = analyze(world({ snaps: snaps(4, i => [row('AAA', i === 2 ? { expenses_dc: 12000 } : {})]) }));
  const e = of(a, 'ECO-DEF', 'AAA');
  assert.strictEqual(e.length, 1);
  assert.strictEqual(e[0].severity, 1);
  assert.strictEqual(e[0].confidence, 'low');
  assert.strictEqual(e[0].status, 'unconfirmed');
});
test('economic: a persistent deficit, resolved, then back', () => {
  const deficit = new Set([1, 2, 3, 5]);
  const a = analyze(world({ snaps: snaps(7, i => [row('AAA', deficit.has(i) ? { expenses_dc: 12000, treasury_dc: 100000 - 10000 * i } : {})]) }));
  const e = of(a, 'ECO-DEF', 'AAA');
  assert.strictEqual(e.length, 2);
  assert.strictEqual(e[0].observations, 3);
  assert.strictEqual(e[0].severity, 3);
  assert.strictEqual(e[0].confidence, 'high');
  assert.strictEqual(e[0].status, 'resolved');
  assert.strictEqual(e[0].resolved_at, decade(4));
  assert.strictEqual(e[1].appearance, 2);
  assert.ok(e[1].reappeared);
  assert.strictEqual(e[1].status, 'unconfirmed');
  assert.ok(Math.abs(e[0].duration_years - 20) < 0.1);
});
test('economic: insolvency', () => {
  const a = analyze(world({ snaps: snaps(3, i => [row('AAA', { bankruptcies: i >= 2 ? 1 : 0 })]) }));
  const e = of(a, 'ECO-BANK', 'AAA');
  assert.strictEqual(e.length, 1);
  assert.strictEqual(e[0].severity, 3);
  assert.strictEqual(e[0].outcome, 'economic_distress');
  assert.notStrictEqual(e[0].category, 'technical');
  assert.strictEqual(a.economic_classes.find(c => c.date === decade(2) && c.tag === 'AAA').cls, 'insolvent');
});
test('economic: a growing debt and its interest', () => {
  const a = analyze(world({ snaps: snaps(4, i => [row('AAA', { debt_dc: 50000 * i, interest_dc_month: i * 1000 })]) }));
  const e = of(a, 'ECO-DEBT', 'AAA');
  assert.strictEqual(e.length, 1);
  assert.strictEqual(e[0].observations, 3);
  assert.ok(e[0].severity >= 2);
  assert.ok(of(a, 'ECO-INT', 'AAA').length === 1);
});
test('economic: an excessive treasury, and a large one that is not', () => {
  const a = analyze(world({ snaps: snaps(4, i => [row('AAA', { treasury_dc: 3e6 * (1 + i) }), row('BBB', { treasury_dc: 3e6 })]) }));
  const e = of(a, 'ECO-LIQ', 'AAA');
  assert.strictEqual(e.length, 1);
  assert.strictEqual(e[0].classification, 'accumulo anomalo');
  assert.ok(e[0].severity >= 2);
  assert.strictEqual(of(a, 'ECO-LIQ', 'BBB').length, 0, 'a large treasury, not growing, with normal spending is justified');
  assert.ok(a.notes['ECO-LIQ'][Object.keys(a.notes['ECO-LIQ']).find(k => /giustificabile/.test(k))] > 0);
});
test('economic: investments stopped, below and at the cap of the 240 months', () => {
  const a = analyze(world({ snaps: snaps(4, () => [row('AAA', { development: 6, treasury_dc: 500000 }), row('BBB', { development: 10, treasury_dc: 500000 })]) }));
  const below = of(a, 'ECO-DEV', 'AAA'), cap = of(a, 'ECO-DEV', 'BBB');
  assert.strictEqual(below[0].classification, 'fermo sotto il tetto');
  assert.strictEqual(below[0].severity, 2);
  assert.strictEqual(cap[0].classification, 'al tetto della regola dei 240 mesi (criticità A)');
  assert.strictEqual(cap[0].severity, 1);
});
test('economic: missing data is insufficient, never zero', () => {
  const a = analyze(world({ snaps: snaps(3, () => [{ tag: 'AAA', provinces: 2, controlled: 2, development: 8, men: 0 }]) }));
  assert.strictEqual(of(a, 'ECO-DEF').length, 0);
  assert.ok(a.economic_classes.every(c => c.cls === 'insufficient'));
  assert.strictEqual(limits(a, 'ECO-DEBT').length, 1);
  assert.strictEqual(limits(a, 'ECO-DEBT')[0].confidence, 'insufficient');
  assert.strictEqual(of(a, 'ECO-DEBT').length, 0);
});

// --- military -------------------------------------------------------------------------------------------------------------------
test('military: insufficient supply of an army', () => {
  const x = registry({});
  x.armies = [0, 1, 2].map(i => ({ date: decade(i), army: 3, owner: 'AAA', province: 'p1', men: 1000, regiments: 1, fatigue: 0, supply: i ? 300 : 900, provisions: 0, moving: true }));
  const a = analyze(world({ snaps: snaps(3, () => [row('AAA')]), extra: x }));
  const e = of(a, 'MIL-SUPA');
  assert.strictEqual(e.length, 1);
  assert.strictEqual(e[0].observations, 2);
  assert.strictEqual(e[0].severity, 2);
});
test('military: persistent hunger', () => {
  const ys = [0, 1, 2, 3, 4].map(k => year(1444 + k, { military: { lost_hunger: k >= 1 && k <= 3 ? 10000 : 100 } }));
  const a = analyze(world({ snaps: snaps(1, () => [row('AAA')]), years: ys }));
  const e = of(a, 'MIL-HUN');
  assert.strictEqual(e.length, 1);
  assert.strictEqual(e[0].observations, 3);
  assert.strictEqual(e[0].severity, 2);
  assert.strictEqual(e[0].confidence, 'medium');
});
test('military: high fatigue', () => {
  const ys = [0, 1, 2].map(k => year(1444 + k, { logistics: { army_months: 100, men_months: 1000, men_months_fatigue_over_50: 600, army_months_short: 10, supply_x_men: 900000, fatigue_max: 80000 } }));
  const a = analyze(world({ snaps: snaps(1, () => [row('AAA')]), years: ys }));
  assert.strictEqual(of(a, 'MIL-FAT')[0].severity, 2);
  assert.strictEqual(of(a, 'MIL-SUP').length, 0);
});
test('military: losses beyond the forces, and a decline', () => {
  const x = registry({});
  x.sieges = [{ province: 'p3', besieger: 'AAA', holder: 'BBB', owner: 'BBB', start: '1445-01-01', end: '1445-03-01', days: 59, outcome: 'won', progress_max: 1000, garrison_start: 1000, garrison_full: 1000, garrison_end: 1500, garrison_losses: 2500 }];
  const a = analyze(world({ snaps: snaps(4, i => [row('AAA', { men: [40000, 20000, 10000, 9000][i] })]), extra: x, years: [year(1444)] }));
  assert.strictEqual(of(a, 'TEC-LOSS').length, 1);
  assert.strictEqual(of(a, 'TEC-LOSS')[0].outcome, 'invariant_violation');
  const d = of(a, 'MIL-DEC', 'AAA');
  assert.strictEqual(d.length, 1);
  assert.strictEqual(d[0].observations, 2);
});
test('military: an army stuck without supply at war, and the same at peace', () => {
  const stuck = owner => [0, 1].map(i => ({ date: decade(i + 1), army: 9, owner, province: 'p4', men: 2000, regiments: 2, fatigue: 0, supply: 200, provisions: 0, moving: false }));
  const x = registry({});
  x.armies = [...stuck('AAA'), ...stuck('CCC').map(a => ({ ...a, army: 10 }))];
  const scenario = { ...SCENARIO, relations: [{ type: 'war', a: 'AAA', b: 'BBB' }] };
  const a = analyze(world({ snaps: snaps(3, () => [row('AAA'), row('BBB'), row('CCC')]), extra: x, scenario }));
  assert.strictEqual(of(a, 'MIL-STUCK', 'esercito:9').length, 1);
  assert.strictEqual(of(a, 'MIL-STUCK', 'esercito:10').length, 0, 'a garrison standing still in peace is normal');
});
test('military: a long war without change, and a long war with battles', () => {
  const x = registry({});
  x.wars = [
    { id: 'AAA|BBB|1444-01-01', attacker: 'AAA', defender: 'BBB', start: '1444-01-01', end: '1458-01-01', ongoing: false, duration_days: 5114, battles_won_a: 0, battles_won_b: 1, ceded: 0, reason: 'exhaustion' },
    { id: 'AAA|CCC|1444-01-01', attacker: 'AAA', defender: 'CCC', start: '1444-01-01', end: '1458-01-01', ongoing: false, duration_days: 5114, battles_won_a: 6, battles_won_b: 4, ceded: 2, reason: 'capitulation' },
  ];
  const a = analyze(world({ snaps: snaps(3, () => [row('AAA'), row('BBB'), row('CCC')]), extra: x }));
  const long = of(a, 'MIL-WAR-LONG');
  assert.strictEqual(long.find(e => e.entity === 'guerra:AAA|BBB|1444-01-01').severity, 2);
  const fine = long.find(e => e.entity === 'guerra:AAA|CCC|1444-01-01');
  assert.strictEqual(fine.severity, 0);
  assert.strictEqual(fine.outcome, 'historical_outcome');
});

// --- political -------------------------------------------------------------------------------------------------------------------
test('political: a prolonged regency, and two regencies of different kings', () => {
  const a = analyze(world({ snaps: snaps(5, i => [row('AAA', { ruler: 1, regency: i >= 1 && i <= 3 }), row('BBB', { ruler: i, regency: i >= 1 && i <= 2 })]) }));
  const e = of(a, 'POL-REG', 'AAA');
  assert.strictEqual(e.length, 1);
  assert.strictEqual(e[0].severity, 3);
  assert.strictEqual(of(a, 'POL-REG', 'BBB').length, 2, 'another king, another regency');
});
test('political: a contested succession in civil war', () => {
  const a = analyze(world({ snaps: snaps(4, i => [row('AAA', { ruler: 1, contest: i >= 1 && i <= 2 ? { claimant: 77, backer: 'BBB', support: 400, civil_war: true } : undefined })]) }));
  const e = of(a, 'POL-CON', 'AAA');
  assert.strictEqual(e.length, 1);
  assert.strictEqual(e[0].severity, 3);
  assert.strictEqual(e[0].status, 'resolved');
});
test('political: a very old alliance, and alliances that never end', () => {
  const scenario = { ...SCENARIO, relations: [{ type: 'alliance', a: 'AAA', b: 'BBB' }, ...Array.from({ length: 10 }, (_, i) => ({ type: 'alliance', a: 'CCC', b: `X${i}` }))] };
  const x = registry({});
  x.reigns = [{ tag: 'AAA', ruler: 1, start: '', start_known: false, end: '1470-01-01', how_ended: 'death', successor: 2 }, { tag: 'BBB', ruler: 3, start: '', start_known: false, end: '1500-01-01', how_ended: 'death', successor: 4 }];
  const a = analyze(world({ snaps: snaps(13, () => [row('AAA'), row('BBB')]), scenario, extra: x }));
  const e = of(a, 'POL-ALL', 'alleanza:AAA|BBB');
  assert.strictEqual(e.length, 1);
  assert.strictEqual(e[0].severity, 2, '120 years and two generations');
  assert.strictEqual(of(a, 'POL-ALL-W')[0].severity, 3);
  const short = analyze(world({ snaps: snaps(3, () => [row('AAA')]), scenario }));
  assert.strictEqual(of(short, 'POL-ALL-W').length, 0);
  assert.strictEqual(limits(short, 'POL-ALL-W').length, 1, 'a short run cannot say alliances never end');
});
test('political: an inactive subordinate lacks opportunity, not decision', () => {
  const a = analyze(world({ snaps: snaps(4, () => [row('AAA', { subordinate_to: ['vassal:BBB'], treasury_dc: 500000 }), row('BBB', { treasury_dc: 500000 })]) }));
  const sub = of(a, 'GEO-INACT', 'AAA'), free = of(a, 'GEO-INACT', 'BBB');
  assert.strictEqual(sub[0].classification, 'mancanza di opportunità');
  assert.strictEqual(sub[0].severity, 0);
  assert.strictEqual(free[0].classification, 'inattività decisionale');
  assert.strictEqual(free[0].severity, 2);
});
test('political: a dynastic crisis', () => {
  const x = registry({});
  x.reigns = [
    { tag: 'AAA', ruler: 1, dynasty: 'd1', start: '', start_known: false, end: '1450-01-01', how_ended: 'death', successor: 2, death: '1450-01-01' },
    { tag: 'AAA', ruler: 2, dynasty: 'd1', start: '1450-01-01', start_known: true, end: '1453-01-01', how_ended: 'death', successor: 3, death: '1453-01-01' },
    { tag: 'AAA', ruler: 3, dynasty: 'd2', start: '1453-01-01', start_known: true, end: '1457-01-01', how_ended: 'death', successor: 4, death: '1457-01-01', age_at_end: 131 },
    { tag: 'AAA', ruler: 4, dynasty: 'd2', start: '1457-01-01', start_known: true, ongoing: true },
  ];
  const a = analyze(world({ snaps: snaps(3, () => [row('AAA')]), extra: x }));
  assert.strictEqual(of(a, 'POL-TURN', 'AAA').length, 1);
  assert.strictEqual(of(a, 'POL-DYN', 'AAA').length, 1);
  assert.strictEqual(of(a, 'POL-DYN', 'AAA')[0].outcome, 'historical_outcome');
  const s = of(a, 'POL-SUCC');
  assert.strictEqual(s.length, 1);
  assert.strictEqual(s[0].outcome, 'informational_warning', 'an impossible age on an estimated birth is a doubt, not an error');
});

// --- geopolitical ------------------------------------------------------------------------------------------------------------------
const quietYears = (n, f) => Array.from({ length: n }, (_, k) => year(1444 + k, f(k)));
test('geopolitical: no territorial change while wars go on, and a peaceful equilibrium', () => {
  const warring = analyze(world({ snaps: snaps(1, () => [row('AAA')]), years: quietYears(60, () => ({ military: { wars_started: 1 } })) }));
  const w = of(warring, 'GEO-TERR');
  assert.strictEqual(w[0].outcome, 'strategic_anomaly');
  assert.strictEqual(w[0].classification, 'guerre senza effetto territoriale');
  const calm = analyze(world({ snaps: snaps(1, () => [row('AAA')]), years: quietYears(60, () => ({})) }));
  const c = of(calm, 'GEO-TERR');
  assert.strictEqual(c[0].outcome, 'historical_outcome');
  assert.strictEqual(c[0].severity, 0);
});
test('geopolitical: snowballing, and a large stable power', () => {
  const grow = analyze(world({ snaps: snaps(4, i => [row('AAA', { provinces: 10 + 30 * i }), ...Array.from({ length: 9 }, (_, k) => row(`S${k}`, { provinces: 10 }))]) }));
  const g = of(grow, 'GEO-SNOW');
  assert.ok(g.some(e => e.classification === 'concentrazione potenzialmente patologica' && e.severity >= 2));
  const stable = analyze(world({ snaps: snaps(4, () => [row('AAA', { provinces: 60 }), ...Array.from({ length: 9 }, (_, k) => row(`S${k}`, { provinces: 20 }))]) }));
  const s = of(stable, 'GEO-SNOW');
  assert.strictEqual(s.length, 1);
  assert.strictEqual(s[0].classification, 'predominio sostenibile');
  assert.strictEqual(s[0].severity, 0);
});
const active = { political: { ruler_changes: 5 }, military: { wars_started: 3, battles_begun: 5 }, economic: { development_gained: 20 }, territorial: { owner_changes: 6 }, diplomatic: { alliance_new: 2 } };
test('geopolitical: a stagnation of several categories', () => {
  const ys = quietYears(60, k => (k < 31 ? active : { political: { ruler_changes: 5 }, diplomatic: { alliance_new: 2 } }));
  const a = analyze(world({ snaps: snaps(1, () => [row('AAA')]), years: ys }));
  const s = of(a, 'GEO-STASIS');
  assert.strictEqual(s.length, 1);
  assert.strictEqual(s[0].outcome, 'world_stagnation');
  assert.strictEqual(s[0].first_date, '1475-01-01');
});
test('geopolitical: no wars and nothing else is not a stagnation', () => {
  const ys = quietYears(60, k => (k < 31 ? active : { ...active, military: {} }));
  const a = analyze(world({ snaps: snaps(1, () => [row('AAA')]), years: ys }));
  assert.strictEqual(of(a, 'GEO-STASIS').filter(e => e.outcome === 'world_stagnation').length, 0);
  assert.strictEqual(of(a, 'GEO-SECTOR').length, 0);
  const p = of(a, 'GEO-PEACE');
  assert.strictEqual(p.length, 1);
  assert.strictEqual(p[0].severity, 0);
});
test('geopolitical: an inactive great power', () => {
  const a = analyze(world({ snaps: snaps(4, () => [row('AAA', { development: 500, treasury_dc: 900000 }), row('BBB', { development: 5 })]) }));
  const e = of(a, 'GEO-POWER', 'AAA');
  assert.strictEqual(e.length, 1);
  assert.strictEqual(e[0].observations, 3);
  assert.strictEqual(e[0].severity, 3);
});

// --- severity, confidence, duration, correlation ----------------------------------------------------------------------------------
test('severity and confidence are separate', () => {
  const rule = catalog.byId.get('ECO-DEF');
  assert.strictEqual(A.severityOf(rule, 1, null), 1);
  assert.strictEqual(A.severityOf(rule, 3, null), 3);
  assert.strictEqual(A.confidenceOf(rule, 1, catalog), 'low');
  assert.strictEqual(A.confidenceOf(rule, 2, catalog), 'medium');
  assert.strictEqual(A.confidenceOf(catalog.byId.get('ECO-BANK'), 1, catalog), 'confirmed');
  assert.strictEqual(A.severityOf(catalog.byId.get('ECO-LIQ'), 1, 500), 3);
});
test('correlation: one state, three categories, no cause declared', () => {
  const events = [{ date: '1458-01-01', kind: 'province_owner', province: 'p1', from: 'AAA', to: 'BBB' }];
  const a = analyze(world({ snaps: snaps(4, i => [row('AAA', { treasury_dc: i >= 1 ? -1000 : 1000, provinces: i >= 2 ? 1 : 2, controlled: i >= 1 ? 1 : 2, held_not_owned: [], men: i >= 2 ? 0 : 10000 }), row('BBB')]), events, scenario: { ...SCENARIO, relations: [{ type: 'war', a: 'AAA', b: 'BBB' }] } }));
  const c = a.correlations.find(x => x.entity === 'AAA');
  assert.ok(c, 'a cluster');
  assert.ok(c.categories.length >= 3);
  assert.ok(c.multidimensional_crisis);
  assert.ok(c.links.every(l => l.level !== 'verified'), 'none of these links is verified in the code');
  assert.ok(/nessuna causa/.test(c.reading));
  const ep = a.episodes.find(e => e.id === c.members[0]);
  assert.ok(ep.related.length >= 2);
});
test('correlation: structural rules and data limits stay out', () => {
  const a = analyze(world({ snaps: snaps(4, i => [row('AAA', { development: 10, treasury_dc: 5e6 * (1 + i) })]), events: [] }));
  assert.ok(of(a, 'ECO-DEV').length && of(a, 'ECO-LIQ').length && of(a, 'GEO-INACT').length);
  assert.strictEqual(a.correlations.length, 0);
});
test('recurrence between seeds', () => {
  assert.strictEqual(A.recurrenceClass(1, 10, catalog), 'isolated');
  assert.strictEqual(A.recurrenceClass(3, 10, catalog), 'recurrent');
  assert.strictEqual(A.recurrenceClass(5, 10, catalog), 'majority');
  assert.strictEqual(A.recurrenceClass(10, 10, catalog), 'systematic');
  assert.strictEqual(A.recurrenceClass(3, 3, catalog), 'majority', 'three seeds are not enough for systematic');
  assert.strictEqual(A.recurrenceClass(0, 3, catalog), null);
});
test('determinism: the same input gives the same episodes and ids', () => {
  const mk = () => analyze(world({ snaps: snaps(4, i => [row('AAA', { expenses_dc: 12000 + i }), row('BBB')]) }));
  const x = mk(), y = mk();
  assert.deepStrictEqual(x.episodes, y.episodes);
  assert.strictEqual(new Set(x.episodes.map(e => e.id)).size, x.episodes.length);
});
test('periods for the decennial reports', () => {
  const ctx = world({ snaps: snaps(4, i => [row('AAA', i >= 2 ? { expenses_dc: 12000 } : {})]) });
  const a = analyze(ctx);
  const p = A.periodOf(a, ctx.snaps[2], ctx.snaps[1]);
  const e = of(a, 'ECO-DEF', 'AAA')[0];
  assert.ok(p.new.includes(e.id));
  assert.ok(p.open_at_date.includes(e.id));
  assert.ok(A.sectionOf(a, ctx.snaps[3], ctx.snaps[2], true).join('\n').includes('## 12.'));
  const files = A.filesOf(a, catalog);
  for (const f of ['anomalies.json', 'anomalies.csv', 'anomalies.md', 'episodes.md', 'states.md', 'world.md', 'correlations.csv', 'economic_classes.csv']) assert.ok(files[f], f);
});

// --- compatibility ------------------------------------------------------------------------------------------------------------------
test('compatibility: a report of schema 1 without the measures of 1.4', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'anom-rep-'));
  fs.mkdirSync(path.join(dir, 'json'));
  for (let i = 0; i < 3; i++) fs.writeFileSync(path.join(dir, 'json', `${decade(i)}.json`), JSON.stringify({ schema: 'aeternum-report/1', experiment_id: 'old', seed: '9', date: decade(i), kind: i ? 'decade' : 'initial', reached: true, states: [row('AAA', i === 2 ? { treasury_dc: -10 } : {})], checks: [], world: { independent: 1 } }));
  fs.writeFileSync(path.join(dir, 'manifest.json'), JSON.stringify({ scenario: 'world_1444' }));
  const a = A.analyzeReport(dir);
  assert.deepStrictEqual(a.report_schemas, ['aeternum-report/1']);
  assert.ok(of(a, 'ECO-NEG', 'AAA').length === 1);
  for (const r of ['ECO-DEBT', 'MIL-HUN', 'GEO-STASIS', 'POL-ALL-W', 'MIL-WAR-IDLE']) assert.strictEqual(limits(a, r).length, 1, r);
});

// --- the archive, when it is on the disk ------------------------------------------------------------------------------------------
const RUNS = path.join(__dirname, 'runs');
const runDir = name => (fs.existsSync(path.join(RUNS, name, 'result.json')) ? path.join(RUNS, name) : null);
const real14 = runDir('stats14b_1444'), real12 = runDir('exploratory_1444'), full = runDir('continuation_1444_to_1821');
if (real14) test('archive: the 50 years of phase 1.4, seed 1444', () => {
  const a = A.analyzeRun(real14);
  assert.strictEqual(a.episodes.filter(e => e.category === 'technical' && e.severity >= 3).length, 0, 'no technical error');
  assert.strictEqual(a.structural.find(s => s.id === 'D').observed.alliances_ended, 0);
  assert.ok(of(a, 'POL-ALL-W').length === 1);
  assert.strictEqual(limits(a, 'TEC-SAVE').length, 1, 'a run without a final save says so');
});
if (real14) test('archive: the decennial reports carry section 12 and the anomalies/ folder', () => {
  const R = require('./report.js');
  const out = fs.mkdtempSync(path.join(os.tmpdir(), 'anom-report-'));
  const { out: dir } = R.writeRun(real14, out, null);
  for (const f of ['anomalies.json', 'anomalies.csv', 'anomalies.md', 'episodes.md', 'states.md', 'world.md']) assert.ok(fs.existsSync(path.join(dir, 'anomalies', f)), f);
  const finalMd = fs.readdirSync(path.join(dir, 'final')).map(f => fs.readFileSync(path.join(dir, 'final', f), 'utf8'))[0];
  assert.ok(finalMd.includes('## 12. Diagnostica delle anomalie (fase 1.5)'));
  assert.ok(finalMd.includes('## 11. Statistiche approfondite (fase 1.4)'), 'the sections of 1.4 are still there');
  const json = JSON.parse(fs.readFileSync(path.join(dir, 'json', '1494-01-01.json'), 'utf8'));
  assert.strictEqual(json.schema, 'aeternum-report/3');
  assert.ok(Array.isArray(json.diagnostics.new));
  assert.ok(json.deep, 'the measures of 1.4 are still there');
});
if (real12) test('archive: the 100 years of phase 1.2, schema 1', () => {
  const a = A.analyzeRun(real12);
  assert.strictEqual(a.episodes.filter(e => e.category === 'technical' && e.severity >= 3).length, 0);
  for (const r of ['ECO-DEBT', 'MIL-SUP', 'POL-REG', 'GEO-CLAUSE']) assert.strictEqual(limits(a, r).length, 1, r);
  const A1 = a.structural.find(s => s.id === 'A');
  assert.strictEqual(A1.status, 'confermata');
  assert.ok(A1.observed.first_stop_year >= 1475 && A1.observed.first_stop_year <= 1515);
});
if (full) test('archive: the full campaign to 1821', () => {
  const a = A.analyzeRun(full);
  assert.strictEqual(a.structural.find(s => s.id === 'C').observed.owner_changes_from_1544, 5);
  assert.ok(of(a, 'POL-CIV')[0].severity >= 3, 'the civil war of the scenario lasts the whole run');
  assert.ok(a.structural.every(s => s.status === 'confermata'));
});

console.log(`\n${passed} passed, ${failed} failed`);
process.exit(failed ? 1 : 0);
