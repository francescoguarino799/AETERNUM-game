#!/usr/bin/env node
// Generator of the SYNTHETIC fixtures of the political-organisation model
// (phases 5.3 and 5.3B). Nothing here is history: entities, claims and the
// source 'test_src' are invented to exercise the validator.
//
//   node scripts/history/synthetic_organizations_fixtures.js --check
//       generates into a temporary directory and compares byte for byte with the
//       committed fixtures; exit 1 on any difference or missing file
//   node scripts/history/synthetic_organizations_fixtures.js --write [--force]
//       writes the fixtures; an existing file that differs is replaced only with
//       --force (temporary file + rename: the original survives any error)
//   node scripts/history/synthetic_organizations_fixtures.js --self-test
//       checks determinism, encoding and the two modes in a temporary directory
//   --root DIR   repository root (default: two levels above this script)
//
// Output is deterministic: no clock, no randomness, keys sorted, UTF-8 without
// BOM, LF line endings. Exit codes: 0 ok, 1 difference or refusal, 2 usage/error.
'use strict';
const fs = require('fs');
const os = require('os');
const path = require('path');

const FIXTURE_DIR = 'tests/fixtures/research';
const P53 = FIXTURE_DIR + '/organizations_synthetic_p53.json';
const P53B = FIXTURE_DIR + '/organizations_temporal_p53b.json';

const byId = (a, b) => (a.id < b.id ? -1 : a.id > b.id ? 1 : 0);
const sortKeys = (v) => (Array.isArray(v) ? v.map(sortKeys) : v && typeof v === 'object'
  ? Object.fromEntries(Object.keys(v).sort().map((k) => [k, sortKeys(v[k])])) : v);
const serialize = (doc) => JSON.stringify(sortKeys(doc), null, 2) + '\n';

// A small builder shared by both fixtures.
function builder() {
  const entities = [];
  const claims = [];
  const history = [
    { revision: 1, from: 'draft', to: 'draft', by: 'github:fixture-author', at: '2026-12-01', note: 'synthetic fixture created' },
    { revision: 2, from: 'draft', to: 'researching', by: 'github:fixture-author', at: '2026-12-02', note: 'synthetic fixture under research' },
  ];
  const ent = (id, kind, description) => entities.push({
    id, kind, description,
    names: [{ form: 'Synthetic ' + id.split('.').pop().replace(/_/g, ' '), type: 'game_convention', rationale: 'synthetic test fixture, not a historical name' }],
  });
  // period === null: a claim without a period; annotations: "$expect" (5.3B).
  const claim = (id, subject, information_type, extra = {}, period = { from: '1400', to: '1500', precision: 'year' }, annotations = {}) => {
    claims.push({
      id: 'synthetic.' + id, subject, information_type,
      summary: 'SYNTHETIC TEST CLAIM (' + id + '), not a historical statement',
      category: 'reconstruction', ...(period ? { period } : {}),
      sources: [{ source: 'test_src', locator: { page: String(claims.length + 1) } }],
      confidence: { overall: 'medium' }, status: 'researching', revision: 2, history,
      ...extra, ...annotations,
    });
  };
  const finish = (comment, region) => {
    claims.sort(byId);
    entities.sort(byId);
    return { $comment: comment, schema: 'aeternum-research/1', region, entities, claims };
  };
  return { ent, claim, finish };
}
const ch = (values, label) => (label ? { characteristic: { values, label } } : { characteristic: { values } });
const rel = (type, object, nature, more = {}) => ({ relation: { type, ...(object ? { object } : {}), ...(nature ? { nature } : {}), ...more } });
const terr = (relation, provinces, more = {}) => ({
  provinces: provinces.map(([province, fit]) => ({ province, fit })),
  territory: { relation, localization: 'approximate', boundary: 'fuzzy', ...more },
});
const years = (from, to, more = {}) => ({ from, to, precision: 'year', ...more });
const event = (date) => ({ event_date: date, from: date, to: date, precision: 'year' });
const disputed = {
  alternatives: [{ id: 'alt1', summary: 'SYNTHETIC: another dating', sources: [{ source: 'test_src', locator: { page: '99' } }] }],
  controversy: { status: 'open', reasons: 'SYNTHETIC: the sources disagree on the dates' },
};

// Phase 5.3 fixture (tests/test_political_organizations_p53.cpp): cases 1-18.
function p53() {
  const { ent, claim, finish } = builder();
  const S = 'synthetic.';
  ent(S + 'central', 'centralized_state', 'Case 1: a centralised organisation with one main authority.');
  ent(S + 'dynastic_religious', 'kingdom', 'Case 2: dynastic and religious authority combined.');
  ent(S + 'confederation', 'confederation', 'Case 3: a confederation of autonomous units.');
  ent(S + 'confederate_a', 'community_organization', 'Case 3: a member unit.');
  ent(S + 'confederate_b', 'community_organization', 'Case 3: a member unit.');
  ent(S + 'federation', 'political_organization', 'Case 4: a federation with distributed competences.');
  ent(S + 'federal_unit', 'regional_authority', 'Case 4: a unit of the federation.');
  ent(S + 'city', 'city_state', 'Case 5: an autonomous city without an extended territory.');
  ent(S + 'community', 'decentralized_polity', 'Cases 6 and 16: a decentralised community, no capital, no exclusive territory.');
  ent(S + 'religious', 'religious_authority', 'Case 7: a religious authority over politically different territories.');
  ent(S + 'trade_network', 'political_organization', 'Case 8: a trade network with documented political functions.');
  ent(S + 'people', 'people', 'Case 9: a community (not an organisation) under two authorities.');
  ent(S + 'subordinate', 'chiefdom', 'Case 11: subordinate, keeps internal autonomy.');
  ent(S + 'before_split', 'kingdom', 'Case 12: divides into two successors.');
  ent(S + 'successor_a', 'political_organization', 'Case 12: successor.');
  ent(S + 'successor_b', 'political_organization', 'Case 12: successor.');
  ent(S + 'merging_a', 'chiefdom', 'Case 13: merges.');
  ent(S + 'merging_b', 'chiefdom', 'Case 13: merges.');
  ent(S + 'merged', 'confederation', 'Case 13: result of the merger.');
  ent(S + 'unknown_structure', 'political_organization', 'Case 14: existence documented, structure unknown.');
  ent(S + 'uncertain_dates', 'political_organization', 'Case 15: uncertain dates of existence.');
  ent(S + 'court', 'regional_authority', 'Case 17: authority limited to one function.');
  ent(S + 'transforming', 'political_organization', 'Case 18: institutional transformation over time.');

  claim('central.type', S + 'central', 'organization_type', ch(['state']));
  claim('central.distribution', S + 'central', 'power_distribution', ch(['centralized']));
  claim('central.form', S + 'central', 'authority_form', ch(['centralized_state']));
  claim('dynastic_religious.legitimacy', S + 'dynastic_religious', 'legitimacy', ch(['dynastic', 'religious']));
  claim('dynastic_religious.type', S + 'dynastic_religious', 'organization_type', ch(['dynastic_realm', 'religious']));
  claim('confederation.distribution', S + 'confederation', 'power_distribution', ch(['confederal']));
  claim('confederation.competence', S + 'confederation', 'competence', ch(['defense', 'external_relations']));
  claim('confederate_a.member', S + 'confederate_a', 'political_relation', rel('confederation_member', S + 'confederation', 'formal', { competences: ['defense'] }));
  claim('confederate_b.member', S + 'confederate_b', 'political_relation', rel('confederation_member', S + 'confederation', 'formal', { competences: ['defense'] }));
  claim('federation.type', S + 'federation', 'organization_type', ch(['federation_or_union']));
  claim('federation.competence', S + 'federation', 'competence', ch(['external_relations', 'taxation']));
  claim('federal_unit.member', S + 'federal_unit', 'political_relation', rel('federation_member', S + 'federation', 'formal', { competences: ['external_relations', 'taxation'] }));
  claim('federal_unit.competence', S + 'federal_unit', 'competence', ch(['administration', 'justice']));
  claim('city.type', S + 'city', 'organization_type', ch(['autonomous_city']));
  claim('city.control', S + 'city', 'territorial_relation', terr('control', [['p_a', 'partial']], { localization: 'precise', boundary: 'defined' }));
  claim('community.distribution', S + 'community', 'power_distribution', ch(['decentralized']));
  claim('community.decisions', S + 'community', 'decision_making', ch(['community_consensus']));
  claim('community.shared', S + 'community', 'territorial_relation', terr('shared', [['p_b', 'approximate'], ['p_c', 'approximate']], { overlaps: [S + 'religious'] }));
  claim('religious.jurisdiction', S + 'religious', 'territorial_relation', terr('jurisdiction', [['p_a', 'approximate'], ['p_b', 'approximate']], { competences: ['religion', 'justice'], overlaps: [S + 'city', S + 'community'] }));
  claim('trade_network.type', S + 'trade_network', 'organization_type', ch(['commercial']));
  claim('trade_network.competence', S + 'trade_network', 'competence', ch(['trade', 'justice']));
  claim('trade_network.mobilization', S + 'trade_network', 'mobilization', ch(['trade_networks', 'economic_resources']));
  claim('central.over_people', S + 'central', 'political_relation', rel('authority_over', S + 'people', 'effective', { competences: ['taxation', 'defense'] }));
  claim('religious.over_people', S + 'religious', 'political_relation', rel('authority_over', S + 'people', 'effective', { competences: ['religion'] }));
  claim('people.presence', S + 'people', 'territorial_relation', terr('inhabited', [['p_a', 'approximate'], ['p_b', 'approximate']]));
  claim('dynastic_religious.claimed', S + 'dynastic_religious', 'territorial_relation', terr('claimed', [['p_a', 'approximate'], ['p_b', 'approximate'], ['p_c', 'approximate']]));
  claim('dynastic_religious.control', S + 'dynastic_religious', 'territorial_relation', terr('control', [['p_c', 'partial']], { discontinuous: true }));
  claim('subordinate.subordination', S + 'subordinate', 'political_relation', rel('subordination', S + 'central', 'formal', { degree: 'partial', competences: ['taxation'] }));
  claim('subordinate.autonomy', S + 'subordinate', 'political_relation', rel('autonomy', S + 'central', 'effective', { competences: ['administration', 'justice'] }));
  claim('before_split.split_a', S + 'before_split', 'continuity', rel('split_into', S + 'successor_a'), { event_date: '1450', precision: 'year', from: '1450', to: '1450' });
  claim('before_split.split_b', S + 'before_split', 'continuity', rel('split_into', S + 'successor_b'), { event_date: '1450', precision: 'year', from: '1450', to: '1450' });
  claim('before_split.existence', S + 'before_split', 'existence', {}, { from: '1400', to: '1450', precision: 'year' });
  claim('merging_a.merger', S + 'merging_a', 'continuity', rel('merged_into', S + 'merged'), { from: '1460', to: '1460', precision: 'year' });
  claim('merging_b.merger', S + 'merging_b', 'continuity', rel('merged_into', S + 'merged'), { from: '1460', to: '1460', precision: 'year' });
  claim('unknown_structure.existence', S + 'unknown_structure', 'existence', { confidence: { overall: 'medium', existence: 'high', authority_form: 'insufficient' } });
  claim('uncertain_dates.existence', S + 'uncertain_dates', 'existence', {
    confidence: { overall: 'low', existence: 'medium', chronology: 'low' },
    alternatives: [{ id: 'alt1', summary: 'SYNTHETIC: a later foundation', sources: [{ source: 'test_src', locator: { page: '99' } }] }],
    controversy: { status: 'open', reasons: 'SYNTHETIC: the sources disagree on the date of foundation' },
  }, { earliest: '1380', from: '1400', to: '1480', latest: '1500', precision: 'approximate', note: 'synthetic: bounds only' });
  claim('court.jurisdiction', S + 'court', 'territorial_relation', terr('jurisdiction', [['p_c', 'approximate']], { competences: ['justice'] }));
  claim('court.competence', S + 'court', 'competence', ch(['justice']));
  claim('transforming.council', S + 'transforming', 'decision_making', ch(['council']), { from: '1400', to: '1430', precision: 'year' });
  claim('transforming.assembly', S + 'transforming', 'decision_making', ch(['assembly']), { from: '1431', to: '1500', precision: 'year' });
  claim('transforming.institution', S + 'transforming', 'institution', ch(['justice', 'administration'], 'Synthetic assembly of delegates'), { from: '1431', to: '1500', precision: 'year' });
  claim('transforming.succession', S + 'transforming', 'succession', ch(['elective']), { from: '1431', to: '1500', precision: 'year' });
  return finish('SYNTHETIC TEST FIXTURE of phase 5.3 (tests/test_political_organizations_p53.cpp). Not history: entities, claims and sources are invented to exercise the model.', 'synthetic fixture');
}

// Phase 5.3B fixture (tests/test_stabilization_p53b.cpp): temporal cases T01-T24.
// "$expect" on a claim lists the diagnostics it must receive ("severity:code");
// a claim without "$expect" must receive none. The reader ignores "$" keys.
function p53b() {
  const { ent, claim, finish } = builder();
  const S = 'synthetic.t';
  const expect = (...list) => ({ $expect: list });
  const org = (n, label, kind = 'political_organization') => ent(S + n, kind, 'Temporal case ' + n + ': ' + label + '.');
  const exists = (n, period, extra = {}) => claim('t' + n + '.existence', S + n, 'existence', extra, period);

  org('01', 'a characteristic inside the existence (success)');
  exists('01', years('1400', '1500'));
  claim('t01.form', S + '01', 'power_distribution', ch(['centralized']), years('1420', '1480'));

  org('02', 'a period that ends before it starts');
  claim('t02.form', S + '02', 'power_distribution', ch(['centralized']), years('1480', '1420'), expect('error:research.bad_period'));

  org('03', 'a characteristic outside a firm existence');
  exists('03', years('1400', '1450'));
  claim('t03.form', S + '03', 'power_distribution', ch(['centralized']), years('1460', '1490'), expect('error:temporal.outside_existence'));

  org('04', 'outside the existence, but the claim declares a controversy');
  exists('04', years('1400', '1450'));
  claim('t04.form', S + '04', 'power_distribution', { ...ch(['centralized']), ...disputed, ...expect('warning:temporal.outside_existence') }, years('1460', '1490'));

  org('05', 'outside from/to, inside earliest/latest');
  exists('05', years('1400', '1450', { latest: '1470' }));
  claim('t05.form', S + '05', 'power_distribution', ch(['centralized']), years('1460', '1490'), expect('info:temporal.outside_existence'));

  org('06', 'a characteristic that extends beyond the existence');
  exists('06', years('1400', '1450'));
  claim('t06.form', S + '06', 'power_distribution', ch(['centralized']), years('1440', '1470'), expect('warning:temporal.outside_existence'));

  org('07', 'beyond from/to, within latest');
  exists('07', years('1400', '1450', { latest: '1480' }));
  claim('t07.form', S + '07', 'power_distribution', ch(['centralized']), years('1440', '1470'), expect('info:temporal.outside_existence'));

  org('08', 'a characteristic after the dissolution, unexplained');
  exists('08', { from: '1400', precision: 'year' });
  claim('t08.dissolution', S + '08', 'continuity', rel('dissolved'), event('1450'));
  claim('t08.form', S + '08', 'power_distribution', ch(['centralized']), years('1460', '1470'), expect('error:temporal.after_dissolution'));

  org('09', 'a characteristic after the dissolution, explained');
  exists('09', { from: '1400', precision: 'year' });
  claim('t09.dissolution', S + '09', 'continuity', rel('dissolved'), event('1450'));
  claim('t09.form', S + '09', 'power_distribution', { ...ch(['centralized']), notes: 'SYNTHETIC: the title survives as a claim of exiles', ...expect('info:temporal.after_dissolution') }, years('1460', '1470'));

  org('10', 'an undated continuity event');
  exists('10', years('1400', '1450'));
  claim('t10.dissolution', S + '10', 'continuity', { ...rel('dissolved'), ...expect('warning:temporal.continuity_undated') },
    { earliest: '1400', latest: '1500', precision: 'unknown', note: 'synthetic: the event is known, its date is not' });

  org('11', 'a dissolution after the end of the existence');
  exists('11', years('1400', '1450'));
  claim('t11.dissolution', S + '11', 'continuity', { ...rel('dissolved'), ...expect('error:temporal.continuity_outside_existence') }, event('1470'));

  org('12', 'an existence that goes on after the dissolution');
  exists('12', years('1400', '1480'));
  claim('t12.dissolution', S + '12', 'continuity', { ...rel('dissolved'), ...expect('error:temporal.continues_after_end') }, event('1450'));

  org('13', 'succeeded by an organisation that had already ended');
  org('13s', 'the successor of case 13');
  exists('13', years('1400', '1450'));
  exists('13s', years('1380', '1420'));
  claim('t13.succession', S + '13', 'continuity', { ...rel('succeeded_by', S + '13s'), ...expect('error:temporal.continuity_object_gone') }, event('1450'));

  org('14', 'a succession at the boundary (success)');
  org('14s', 'the successor of case 14');
  exists('14', years('1400', '1450'));
  exists('14s', years('1450', '1500'));
  claim('t14.succession', S + '14', 'continuity', rel('succeeded_by', S + '14s'), event('1450'));

  org('15', 'a successor that appears only after a gap');
  org('15s', 'the successor of case 15');
  exists('15', years('1400', '1450'));
  exists('15s', years('1460', '1500'));
  claim('t15.succession', S + '15', 'continuity', { ...rel('succeeded_by', S + '15s'), ...expect('warning:temporal.continuity_gap') }, event('1450'));

  org('16', 'merged into an organisation that does not exist yet');
  org('16m', 'the result of the merger of case 16');
  exists('16', years('1400', '1460'));
  exists('16m', years('1470', '1500'));
  claim('t16.merger', S + '16', 'continuity', { ...rel('merged_into', S + '16m'), ...expect('error:temporal.continuity_object_gone') }, event('1460'));

  org('17', 'a split at the boundary into two successors (success)');
  org('17a', 'successor of case 17');
  org('17b', 'successor of case 17');
  exists('17', years('1400', '1450'));
  exists('17a', years('1450', '1500'));
  exists('17b', years('1450', '1500'));
  claim('t17.split_a', S + '17', 'continuity', rel('split_into', S + '17a'), event('1450'));
  claim('t17.split_b', S + '17', 'continuity', rel('split_into', S + '17b'), event('1450'));

  org('18', 'separated from a parent that no longer existed');
  org('18p', 'the parent of case 18');
  exists('18', years('1450', '1500'));
  exists('18p', years('1300', '1400'));
  claim('t18.separation', S + '18', 'continuity', { ...rel('separated_from', S + '18p'), ...expect('error:temporal.continuity_object_gone') }, event('1450'));

  org('19', 'an alliance with an organisation that had ended');
  org('19o', 'the ally of case 19');
  exists('19', years('1400', '1500'));
  exists('19o', years('1400', '1450'));
  claim('t19.alliance', S + '19', 'political_relation', { ...rel('alliance', S + '19o', 'formal'), ...expect('error:temporal.relation_outside_existence') }, years('1460', '1480'));

  org('20', 'an alliance that ends with the ally (success)');
  org('20o', 'the ally of case 20');
  exists('20', years('1400', '1500'));
  exists('20o', years('1400', '1450'));
  claim('t20.alliance', S + '20', 'political_relation', rel('alliance', S + '20o', 'formal'), years('1440', '1450'));

  org('21', 'two firm, contradictory distributions of power');
  claim('t21.a', S + '21', 'power_distribution', ch(['highly_centralized']), years('1400', '1460'));
  claim('t21.b', S + '21', 'power_distribution', ch(['decentralized']), years('1440', '1500'), expect('error:temporal.conflicting_characteristic'));

  org('22', 'contradictory distributions, one disputed');
  claim('t22.a', S + '22', 'power_distribution', ch(['highly_centralized']), years('1400', '1460'));
  claim('t22.b', S + '22', 'power_distribution', { ...ch(['decentralized']), ...disputed, ...expect('info:temporal.conflicting_characteristic') }, years('1440', '1500'));

  org('23', 'a change of succession rule over time (success)');
  claim('t23.a', S + '23', 'succession', ch(['hereditary']), years('1400', '1430'));
  claim('t23.b', S + '23', 'succession', ch(['elective']), years('1431', '1500'));

  org('24', 'two existence datings kept side by side');
  exists('24', years('1400', '1450'));
  claim('t24.existence_alt', S + '24', 'existence', expect('info:temporal.multiple_existence'), years('1410', '1460'));

  return finish('SYNTHETIC TEST FIXTURE of phase 5.3B (tests/test_stabilization_p53b.cpp): temporal cases T01-T24. Not history. "$expect" lists the diagnostics each claim must receive.', 'synthetic temporal fixture');
}

function outputs() {
  return { [P53]: serialize(p53()), [P53B]: serialize(p53b()) };
}

function check(root) {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'aeternum-fixtures-'));
  let failures = 0;
  try {
    for (const [rel, text] of Object.entries(outputs())) {
      const generated = path.join(tmp, path.basename(rel));
      fs.writeFileSync(generated, text);
      const target = path.join(root, rel);
      if (!fs.existsSync(target)) {
        console.log('MISSING  ' + rel);
        failures++;
      } else if (!fs.readFileSync(target).equals(fs.readFileSync(generated))) {
        console.log('DIFFERS  ' + rel + ' (regenerate with --write --force after review)');
        failures++;
      } else {
        console.log('same     ' + rel);
      }
    }
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
  return failures === 0 ? 0 : 1;
}

function write(root, force) {
  let refused = 0;
  for (const [rel, text] of Object.entries(outputs())) {
    const target = path.join(root, rel);
    const bytes = Buffer.from(text, 'utf8');
    if (fs.existsSync(target)) {
      if (fs.readFileSync(target).equals(bytes)) {
        console.log('unchanged ' + rel);
        continue;
      }
      if (!force) {
        console.log('REFUSED  ' + rel + ' exists and differs: pass --force to replace it');
        refused++;
        continue;
      }
    }
    fs.mkdirSync(path.dirname(target), { recursive: true });
    const tmp = target + '.tmp-' + process.pid;
    try {
      fs.writeFileSync(tmp, bytes);
      fs.renameSync(tmp, target);
    } catch (e) {
      fs.rmSync(tmp, { force: true });
      throw e;
    }
    console.log('written  ' + rel);
  }
  return refused === 0 ? 0 : 1;
}

function selfTest() {
  const assert = require('assert');
  const a = outputs();
  const b = outputs();
  assert.deepStrictEqual(a, b, 'two runs give the same bytes');
  for (const [rel, text] of Object.entries(a)) {
    const bytes = Buffer.from(text, 'utf8');
    assert.ok(!(bytes[0] === 0xef && bytes[1] === 0xbb && bytes[2] === 0xbf), rel + ': no BOM');
    assert.ok(!text.includes('\r'), rel + ': LF only');
    assert.ok(text.endsWith('}\n'), rel + ': one final newline');
    const doc = JSON.parse(text);
    assert.ok(/SYNTHETIC/.test(doc.$comment), rel + ': marked synthetic');
    for (const e of doc.entities) assert.ok(e.id.startsWith('synthetic.'), rel + ': synthetic entity ' + e.id);
    for (const c of doc.claims) {
      assert.ok(c.id.startsWith('synthetic.') && /SYNTHETIC/.test(c.summary), rel + ': synthetic claim ' + c.id);
      for (const s of c.sources) assert.strictEqual(s.source, 'test_src', rel + ': only the synthetic source');
    }
  }
  const t = JSON.parse(a[P53B]);
  const cases = new Set(t.entities.map((e) => e.id.slice('synthetic.t'.length, 'synthetic.t'.length + 2)));
  assert.strictEqual(cases.size, 24, 'temporal cases T01-T24');

  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'aeternum-fixtures-selftest-'));
  const quiet = console.log;
  console.log = () => {};
  try {
    assert.strictEqual(check(root), 1, 'check fails when the fixtures are missing');
    assert.strictEqual(write(root, false), 0, 'first write');
    assert.strictEqual(check(root), 0, 'check passes after write');
    const target = path.join(root, P53B);
    fs.appendFileSync(target, ' ');
    const edited = fs.readFileSync(target);
    assert.strictEqual(check(root), 1, 'check fails on a one-byte difference');
    assert.strictEqual(write(root, false), 1, 'write refuses to overwrite without --force');
    assert.ok(fs.readFileSync(target).equals(edited), 'refused write leaves the file untouched');
    fs.rmSync(target);
    fs.mkdirSync(target);  // a directory in the way: the rename fails
    assert.throws(() => write(root, true), 'write error is reported');
    assert.ok(fs.statSync(target).isDirectory(), 'the obstacle is preserved after the error');
    assert.ok(!fs.readdirSync(path.dirname(target)).some((n) => n.includes('.tmp-')), 'no temporary file left');
    fs.rmSync(target, { recursive: true });
    assert.strictEqual(write(root, true), 0, 'forced write');
    assert.strictEqual(check(root), 0, 'check passes after forced write');
  } finally {
    console.log = quiet;
    fs.rmSync(root, { recursive: true, force: true });
  }
  console.log('self-test: ok');
  return 0;
}

function main(argv) {
  let mode = null;
  let force = false;
  let root = path.resolve(__dirname, '..', '..');
  for (let i = 0; i < argv.length; i++) {
    const arg = argv[i];
    if (arg === '--check' || arg === '--write' || arg === '--self-test') {
      if (mode) return usage();
      mode = arg;
    } else if (arg === '--force') force = true;
    else if (arg === '--root' && i + 1 < argv.length) root = path.resolve(argv[++i]);
    else return usage();
  }
  if (!mode || (force && mode !== '--write')) return usage();
  if (mode === '--check') return check(root);
  if (mode === '--write') return write(root, force);
  return selfTest();
}

function usage() {
  console.error('usage: synthetic_organizations_fixtures.js --check | --write [--force] | --self-test [--root DIR]');
  return 2;
}

if (require.main === module) {
  try {
    process.exitCode = main(process.argv.slice(2));
  } catch (e) {
    console.error('error: ' + e.message);
    process.exitCode = 2;
  }
}
