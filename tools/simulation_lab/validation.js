#!/usr/bin/env node
// Which validation a change needs, and whether a result can be reused. It runs nothing and changes nothing.
//   node tools/simulation_lab/validation.js select --baseline RUN_DIR   the level from what changed since that run
//   node tools/simulation_lab/validation.js key --bin EXE [--flags "A B"] the identity of an experiment, before running it
//   node tools/simulation_lab/validation.js reuse --bin EXE --seed N --until DATE [--runs DIR]   a completed run with that identity
// The same hashes as src/sim/experiment.cpp: a test in test_validation.js holds them equal to a real metadata.json.
'use strict';
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');

const root = path.resolve(__dirname, '..', '..');
const sha = data => crypto.createHash('sha256').update(data).digest('hex');
const shaFile = file => sha(fs.readFileSync(file));

function walk(dir, out = []) {
  if (!fs.existsSync(dir)) return out;
  for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
    const p = path.join(dir, e.name);
    if (e.isDirectory()) walk(p, out);
    else if (e.isFile()) out.push(p);
  }
  return out;
}
const relative = (base, file) => path.relative(base, file).split(path.sep).join('/');

// hash_files of experiment.cpp: sorted by path as bytes, one line each.
function combined(base, files) {
  const sorted = [...files].sort((a, b) => (Buffer.compare(Buffer.from(a), Buffer.from(b))));
  let lines = '';
  const entries = [];
  for (const f of sorted) {
    const full = path.join(base, f);
    if (!fs.existsSync(full)) {
      lines += `missing  ${f}\n`;
      continue;
    }
    const digest = shaFile(full);
    entries.push({ path: f, sha256: digest });
    lines += `${digest}  ${f}\n`;
  }
  return { sha256: sha(lines), files: entries };
}

function identity(base, bin, scenario, flags) {
  const sourceFiles = [...walk(path.join(base, 'src')), ...walk(path.join(base, 'cmake')), ...walk(path.join(base, 'third_party'))].map(f => relative(base, f));
  sourceFiles.push('CMakeLists.txt', 'CMakePresets.json');
  const ruleFiles = [...walk(path.join(base, 'data/rules')), ...walk(path.join(base, 'data/scripts'))].map(f => relative(base, f));
  const sources = combined(base, sourceFiles);
  const rules = combined(base, ruleFiles);
  const scenarioData = combined(base, [`data/campaigns/${scenario}/campaign.json`]);
  const geography = combined(base, ['data/geo/build/world.aegeo', 'data/geo/build/environment.aeenv', 'data/geo/build/climate.aeclim', 'data/geo/build/climate_history.aehist', 'data/geo/climate_model.json']);
  const flagText = flags.map(f => f + ' ').join('');
  const binary = shaFile(bin);
  return { binary, sources, rules, scenarioData, geography, config_key: sha(`${binary}|${sources.sha256}|${rules.sha256}|${scenarioData.sha256}|${geography.sha256}|${flagText}`) };
}

// The strongest rule among the changed files. Which rule a file falls under is the first that matches it.
function levelFor(changed, config) {
  const order = Object.keys(config.levels);
  let best = null;
  const why = [];
  for (const file of changed) {
    const rule = config.rules.find(r => r.paths.some(p => file === p || file.startsWith(p)));
    const level = rule ? rule.level : config.unknown_file_level;
    why.push({ file, rule: rule ? rule.name : 'non riconosciuto', level, tests: rule ? rule.tests : '*', compare: Boolean(rule && rule.compare) });
    if (best === null || order.indexOf(level) > order.indexOf(best)) best = level;
  }
  return { level: best, why };
}

function changedSince(base, manifest) {
  const known = new Map();
  for (const group of ['sources', 'rules', 'scenario_data', 'geography']) for (const f of manifest[group] || []) known.set(f.path, f.sha256);
  const current = identity(base, process.execPath, manifest.scenario || 'world_1444', []);
  const seen = new Map();
  for (const set of [current.sources, current.rules, current.scenarioData, current.geography]) for (const f of set.files) seen.set(f.path, f.sha256);
  const changed = [];
  for (const [p, digest] of seen) if (known.get(p) !== digest) changed.push(p);
  for (const p of known.keys()) if (!seen.has(p)) changed.push(p);
  return changed.sort();
}

// A completed, reached run with exactly this identity and a date at least as late.
function findReusable(runsDir, key, seed, until) {
  if (!fs.existsSync(runsDir)) return [];
  const out = [];
  for (const name of fs.readdirSync(runsDir)) {
    const dir = path.join(runsDir, name);
    try {
      const meta = JSON.parse(fs.readFileSync(path.join(dir, 'metadata.json'), 'utf8'));
      const result = JSON.parse(fs.readFileSync(path.join(dir, 'result.json'), 'utf8'));
      if (meta.config_key === key && String(result.seed) === String(seed) && result.status === 'completed' && result.reached_until && result.invariant_violations === 0 && result.game_date >= until) out.push({ run: name, game_date: result.game_date, final_checksum: result.final_checksum });
    } catch { /* not a run */ }
  }
  return out;
}

module.exports = { identity, levelFor, findReusable, changedSince };

if (require.main === module) {
  const argument = (name, fallback) => { const i = process.argv.indexOf(name); return i >= 0 ? process.argv[i + 1] : fallback; };
  const command = process.argv[2];
  const config = JSON.parse(fs.readFileSync(path.join(__dirname, 'configs', 'validation_levels.json'), 'utf8'));
  const flags = (argument('--flags', '') || '').split(' ').filter(Boolean);
  if (command === 'select') {
    const baseline = argument('--baseline');
    if (!baseline) { console.error('--baseline RUN_DIR'); process.exit(2); }
    const manifest = JSON.parse(fs.readFileSync(path.join(baseline, 'manifest.json'), 'utf8'));
    const extra = (argument('--also', '') || '').split(',').filter(Boolean);
    const changed = [...changedSince(root, manifest), ...extra];
    const { level, why } = levelFor(changed, config);
    if (!level) { console.log('Nessun file del motore o dei dati cambiato rispetto alla baseline: i risultati restano validi con lo stesso binario.'); process.exit(0); }
    console.log(`Livello richiesto: ${level} (${config.levels[level].what}); ${changed.length} file cambiati.`);
    for (const w of why) console.log(`  ${w.level}  ${w.file}  [${w.rule}]`);
    const tests = [...new Set(why.map(w => w.tests))].join(':');
    console.log(`Test mirati: --gtest_filter=${tests}`);
    if (why.some(w => w.compare)) console.log('Confronto richiesto con la baseline su seed appaiati.');
  } else if (command === 'key') {
    console.log(identity(root, argument('--bin'), argument('--scenario', 'world_1444'), flags).config_key);
  } else if (command === 'reuse') {
    const key = identity(root, argument('--bin'), argument('--scenario', 'world_1444'), flags).config_key;
    const found = findReusable(path.resolve(argument('--runs', path.join(__dirname, 'runs'))), key, argument('--seed'), argument('--until'));
    console.log(JSON.stringify({ config_key: key, reusable: found }, null, 1));
    process.exit(found.length ? 0 : 1);
  } else {
    console.error('usage: validation.js select --baseline DIR | key --bin EXE | reuse --bin EXE --seed N --until DATE');
    process.exit(2);
  }
}
