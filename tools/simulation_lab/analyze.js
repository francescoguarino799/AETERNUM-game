#!/usr/bin/env node
// What the runs of a campaign say. It reads only the files of each run and adds nothing to them:
//   node tools/simulation_lab/analyze.js [--runs DIR] [--stasis FILE] [--out DIR]
// Writes summaries/world_activity_<run>.md, summaries/runs.json and summaries/runs.md, and comparisons/*.md.
'use strict';
const fs = require('fs');
const path = require('path');

function argument(name, fallback) {
  const i = process.argv.indexOf(name);
  return i >= 0 ? process.argv[i + 1] : fallback;
}
const here = __dirname;
const runsDir = path.resolve(argument('--runs', path.join(here, 'runs')));
const outDir = path.resolve(argument('--out', here));
const stasisRules = JSON.parse(fs.readFileSync(argument('--stasis', path.join(here, 'configs', 'stasis.json')), 'utf8'));
const CATEGORIES = Object.keys(stasisRules.measures);

const lines = file => (fs.existsSync(file) ? fs.readFileSync(file, 'utf8').split('\n').filter(Boolean).map(l => JSON.parse(l)) : []);
const whole = file => { try { return JSON.parse(fs.readFileSync(file, 'utf8')); } catch { return null; } };
const median = values => { const s = [...values].sort((a, b) => a - b); return s.length ? s[Math.floor(s.length / 2)] : 0; };
const sum = values => values.reduce((a, b) => a + b, 0);
const field = (row, dotted) => { const [c, k] = dotted.split('.'); return (row[c] && row[c][k]) || 0; };
const measure = (row, category, rules = stasisRules) => sum(rules.measures[category].fields.map(f => field(row, f)));

function directorySize(dir) {
  const out = {};
  for (const f of fs.readdirSync(dir)) {
    const p = path.join(dir, f);
    if (fs.statSync(p).isFile()) out[f] = fs.statSync(p).size;
  }
  return out;
}

// The years of quiet in each category, and the stretches in which enough categories are quiet together.
function stasisOf(years, rules = stasisRules) {
  const usable = years.filter(y => !y.partial).slice(rules.skip_first_years);
  const baselineYears = usable.slice(0, rules.baseline_years);
  const baseline = {}, limit = {};
  for (const c of CATEGORIES) {
    baseline[c] = median(baselineYears.map(y => measure(y, c, rules)));
    limit[c] = Math.max(rules.quiet_floor, baseline[c] * rules.quiet_share);
  }
  const flagged = usable.map(y => ({ year: y.year, quiet: CATEGORIES.filter(c => measure(y, c, rules) <= limit[c]) }));
  const stretches = [];
  let open = null;
  for (const f of flagged) {
    if (f.quiet.length >= rules.min_quiet_categories) {
      if (!open) open = { from: f.year, to: f.year, years: [] };
      open.to = f.year;
      open.years.push(f);
    } else {
      if (open) stretches.push(open);
      open = null;
    }
  }
  if (open) stretches.push(open);
  const long = stretches.filter(s => s.to - s.from + 1 >= rules.window_years).map(s => {
    const counts = {};
    for (const y of s.years) for (const c of y.quiet) counts[c] = (counts[c] || 0) + 1;
    return { from: s.from, to: s.to, length: s.to - s.from + 1, quiet_years_by_category: counts };
  });
  // Stretches of nothing at all, category by category: whatever the baseline.
  const silent = {};
  for (const c of CATEGORIES) {
    let best = { length: 0 }, run = null;
    for (const y of usable) {
      if (measure(y, c) === 0) {
        run = run ? { from: run.from, to: y.year, length: run.length + 1 } : { from: y.year, to: y.year, length: 1 };
        if (run.length > best.length) best = run;
      } else run = null;
    }
    silent[c] = best;
  }
  const peaks = {};
  for (const c of CATEGORIES) {
    let hi = usable[0], lo = usable[0];
    for (const y of usable) {
      if (measure(y, c) > measure(hi, c)) hi = y;
      if (measure(y, c) < measure(lo, c)) lo = y;
    }
    if (hi) peaks[c] = { max_year: hi.year, max: measure(hi, c), min_year: lo.year, min: measure(lo, c) };
  }
  return { baseline, limit, stretches: long, first: long.length ? long[0].from : null, silent, peaks };
}

const summaries = [];
for (const name of fs.readdirSync(runsDir).sort()) {
  const dir = path.join(runsDir, name);
  if (!fs.statSync(dir).isDirectory() || !fs.existsSync(path.join(dir, 'result.json'))) continue;
  const result = whole(path.join(dir, 'result.json'));
  const meta = whole(path.join(dir, 'metadata.json')) || {};
  const perf = whole(path.join(dir, 'performance.json')) || {};
  const all = lines(path.join(dir, 'activity.jsonl'));
  const start = (all.find(r => r.start) || {}).start || null;
  const years = all.filter(r => r.year !== undefined);
  const events = lines(path.join(dir, 'events.jsonl'));
  const anomalies = lines(path.join(dir, 'anomalies.jsonl'));
  const end = years.length ? years[years.length - 1].world : null;
  const total = c => sum(years.map(y => measure(y, c)));
  const totals = {
    wars_started: sum(years.map(y => field(y, 'military.wars_started'))),
    wars_ended: sum(years.map(y => field(y, 'military.wars_ended'))),
    battles: sum(years.map(y => field(y, 'military.battles_begun'))),
    owner_changes: sum(years.map(y => field(y, 'territorial.owner_changes'))),
    controller_changes: sum(years.map(y => field(y, 'territorial.controller_changes'))),
    states_gone: sum(years.map(y => field(y, 'territorial.states_gone'))),
    states_new: sum(years.map(y => field(y, 'territorial.states_new'))),
    bankruptcies: sum(years.map(y => field(y, 'economic.bankruptcies'))),
    development_gained: sum(years.map(y => field(y, 'economic.development_gained'))),
    development_lost: sum(years.map(y => field(y, 'economic.development_lost'))),
    lost_battle: sum(years.map(y => field(y, 'military.lost_battle'))),
    lost_hunger: sum(years.map(y => field(y, 'military.lost_hunger'))),
    lost_climate: sum(years.map(y => field(y, 'military.lost_climate'))),
    regiments_raised: sum(years.map(y => field(y, 'military.regiments_raised'))),
    ruler_changes: sum(years.map(y => field(y, 'political.ruler_changes'))),
    regime_changes: sum(years.map(y => field(y, 'political.regime_changes'))),
    subordinates_separated: sum(years.map(y => field(y, 'political.subordinates_separated'))),
  };
  const byCategory = Object.fromEntries(CATEGORIES.map(c => [c, total(c)]));
  const stasis = stasisOf(years);
  const other = {};
  for (const y of years) for (const [k, v] of Object.entries(y.other_log_kinds || {})) other[k] = (other[k] || 0) + v;
  summaries.push({
    run: name, seed: result.seed, status: result.status, reason: result.reason || '', game_date: result.game_date, days: result.days_run, reached_until: result.reached_until,
    final_checksum: result.final_checksum, final_save_verified: result.final_save_verified, invariant_violations: result.invariant_violations, months_checked: result.months_checked,
    config_key: meta.config_key, binary_sha256: meta.binary && meta.binary.sha256, experiment_id: result.experiment_id,
    wall_seconds: perf.wall_seconds_simulation, seconds_per_year: perf.seconds_per_year, ms_per_day: perf.ms_per_day, memory_start: perf.memory_start, memory_end: perf.memory_end,
    bytes: directorySize(dir), start, end, totals, byCategory, stasis, anomalies: anomalies.length, events: events.length, other_log_kinds: other,
  });
  // One table a run, every ten years: raw values, no score.
  if (years.length) {
    const rows = ['| Anni | Politica | Militare | Economia | Territorio | Diplomazia | Guerre a fine periodo | Stati con terre | Uomini | Sviluppo | Tesori (d.c.) |', '|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|'];
    for (let i = 0; i < years.length; i += 10) {
      const slice = years.slice(i, i + 10);
      const last = slice[slice.length - 1];
      rows.push(`| ${slice[0].year}–${last.year}${last.partial ? ' (parziale)' : ''} | ${CATEGORIES.map(c => sum(slice.map(y => measure(y, c)))).join(' | ')} | ${last.world.wars} | ${last.world.states_with_land} | ${last.world.men} | ${last.world.development} | ${Math.round(last.world.treasuries_dc / 1000)} |`);
    }
    fs.mkdirSync(path.join(outDir, 'summaries'), { recursive: true });
    fs.writeFileSync(path.join(outDir, 'summaries', `world_activity_${name}.md`), `# World Activity: ${name}\n\nConteggi grezzi per decennio, senza pesi; ogni colonna somma i campi in \`configs/stasis.json\`.\n\n${rows.join('\n')}\n`);
  }
}

fs.mkdirSync(path.join(outDir, 'summaries'), { recursive: true });
fs.mkdirSync(path.join(outDir, 'comparisons'), { recursive: true });
fs.writeFileSync(path.join(outDir, 'summaries', 'runs.json'), JSON.stringify(summaries, null, 1));
const table = ['| Corsa | Seed | Stato | Fine | Durata (s) | Violazioni | Guerre iniziate | Concluse | Battaglie | Cambi di proprietà | Stati persi/nuovi | Bancarotte | Stasi dal |', '|---|---:|---|---|---:|---:|---:|---:|---:|---:|---|---:|---|'];
for (const s of summaries) table.push(`| ${s.run} | ${s.seed} | ${s.status} | ${s.game_date} | ${s.wall_seconds === undefined ? 'n.d.' : s.wall_seconds.toFixed(0)} | ${s.invariant_violations} | ${s.totals.wars_started} | ${s.totals.wars_ended} | ${s.totals.battles} | ${s.totals.owner_changes} | ${s.totals.states_gone}/${s.totals.states_new} | ${s.totals.bankruptcies} | ${s.stasis.first === null ? 'nessuna' : s.stasis.first} |`);
fs.writeFileSync(path.join(outDir, 'summaries', 'runs.md'), table.join('\n') + '\n');
// The first hundred years of a full run against the exploratory run of the same seed: same conditions, same result?
const compare = ['| Seed | Checksum 1543/44 uguali | Prima differenza |', '|---:|---|---|'];
for (const s of summaries.filter(x => x.run.startsWith('full_'))) {
  const a = lines(path.join(runsDir, s.run, 'activity.jsonl')).filter(r => r.year !== undefined);
  const b = lines(path.join(runsDir, s.run.replace('full_', 'exploratory_'), 'activity.jsonl')).filter(r => r.year !== undefined);
  let first = 'nessuna';
  for (let i = 0; i < Math.min(a.length, b.length); ++i) if (a[i].checksum !== b[i].checksum) { first = a[i].year; break; }
  compare.push(`| ${s.seed} | ${first === 'nessuna' && b.length > 0 ? 'sì' : 'no'} (${b.length} anni confrontati) | ${first} |`);
}
fs.writeFileSync(path.join(outDir, 'comparisons', 'full_vs_exploratory.md'), compare.join('\n') + '\n');
// --- across the seeds of the exploratory group -------------------------------------------------------------------------
const chosen = summaries.filter(s => /^exploratory_\d+(_rerun)?$/.test(s.run)).filter(s => s.status === 'completed');
const seedRuns = chosen.map(s => ({ seed: s.seed, run: s.run, years: lines(path.join(runsDir, s.run, 'activity.jsonl')).filter(r => r.year !== undefined) }));
const mean = v => sum(v) / Math.max(1, v.length);
const deviation = v => { const m = mean(v); return Math.sqrt(sum(v.map(x => (x - m) ** 2)) / Math.max(1, v.length - 1)); };
const decadesOf = () => { const d = []; for (let y = 1444; y < 1544; y += 10) d.push(y); return d; };
const inDecade = (r, d) => r.years.filter(y => y.year >= d && y.year < d + 10);
const rowsOf = [
  ['Guerre iniziate', ys => sum(ys.map(y => field(y, 'military.wars_started')))],
  ['Guerre concluse', ys => sum(ys.map(y => field(y, 'military.wars_ended')))],
  ['Guerre attive a fine decennio', ys => ys[ys.length - 1].world.wars],
  ['Battaglie', ys => sum(ys.map(y => field(y, 'military.battles_begun')))],
  ['Assedi', ys => sum(ys.map(y => field(y, 'military.siege_started')))],
  ['Reggimenti reclutati', ys => sum(ys.map(y => field(y, 'military.regiments_raised')))],
  ['Uomini a fine decennio', ys => ys[ys.length - 1].world.men],
  ['Cambi di controllore', ys => sum(ys.map(y => field(y, 'territorial.controller_changes')))],
  ['Cambi di proprietario', ys => sum(ys.map(y => field(y, 'territorial.owner_changes')))],
  ['Stati scomparsi', ys => sum(ys.map(y => field(y, 'territorial.states_gone')))],
  ['Sviluppo guadagnato', ys => sum(ys.map(y => field(y, 'economic.development_gained')))],
  ['Sviluppo a fine decennio', ys => ys[ys.length - 1].world.development],
  ['Tesori a fine decennio, migliaia di d.c.', ys => ys[ys.length - 1].world.treasuries_dc / 1e6],
  ['Bancarotte', ys => sum(ys.map(y => field(y, 'economic.bankruptcies')))],
  ['Crisi economiche aperte', ys => sum(ys.map(y => field(y, 'economic.crises_opened')))],
  ['Cambi di sovrano', ys => sum(ys.map(y => field(y, 'political.ruler_changes')))],
  ['Cambi di regime', ys => sum(ys.map(y => field(y, 'political.regime_changes')))],
  ['Alleanze nuove', ys => sum(ys.map(y => field(y, 'diplomatic.alliance_new')))],
  ['Alleanze finite', ys => sum(ys.map(y => field(y, 'diplomatic.alliance_ended')))],
  ['Alleanze a fine decennio', ys => ys[ys.length - 1].world.alliances],
  ['Vassalli a fine decennio', ys => ys[ys.length - 1].world.relations.vassal || 0],
  ['Patti e matrimoni', ys => sum(ys.map(y => field(y, 'diplomatic.treaty_non_aggression') + field(y, 'diplomatic.treaty_royal_marriage')))],
];
const header = '| Misura |' + decadesOf().map(d => ' ' + d + ' |').join('') + ' dev. std. ultimo |';
const tableSeeds = [header, '|---|' + decadesOf().map(() => '---:|').join('') + '---:|'];
const one = v => (Math.abs(v) >= 100 ? v.toFixed(0) : v.toFixed(1));
for (const [label, fn] of rowsOf) {
  const per = decadesOf().map(d => seedRuns.map(r => fn(inDecade(r, d))));
  tableSeeds.push('| ' + label + ' | ' + per.map(v => one(mean(v))).join(' | ') + ' | ' + one(deviation(per[per.length - 1])) + ' |');
}
fs.writeFileSync(path.join(outDir, 'comparisons', 'ten_seeds_by_decade.md'), '# Dieci seed per decennio\n\nMedia tra ' + seedRuns.length + ' corse completate.\n\n' + tableSeeds.join('\n') + '\n');
// Sector by sector: when each thing stops, seed by seed.
const sector = ['| Seed | Ultimo anno con almeno 5 punti di sviluppo | Sviluppo dal 1484 | Cambi di proprietario 1444–83 | Dal 1484 | Guerre iniziate 1444–83 | Dal 1484 | Alleanze finite | Stati scomparsi | Anni 1494–1543 senza guerre |', '|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|'];
for (const r of seedRuns) {
  const part = (a, b, key) => sum(r.years.filter(y => y.year >= a && y.year < b).map(y => field(y, key)));
  let last = 0;
  for (const y of r.years) if (field(y, 'economic.development_gained') >= 5) last = y.year;
  const peace = r.years.filter(y => y.year >= 1494 && y.world.wars === 0 && field(y, 'military.wars_started') === 0).length;
  sector.push('| ' + r.seed + ' | ' + last + ' | ' + part(1484, 2000, 'economic.development_gained') + ' | ' + part(1444, 1484, 'territorial.owner_changes') + ' | ' + part(1484, 2000, 'territorial.owner_changes') + ' | ' + part(1444, 1484, 'military.wars_started') + ' | ' + part(1484, 2000, 'military.wars_started') + ' | ' + part(1444, 2000, 'diplomatic.alliance_ended') + ' | ' + part(1444, 2000, 'territorial.states_gone') + ' | ' + peace + ' |');
}
fs.writeFileSync(path.join(outDir, 'comparisons', 'sectors_by_seed.md'), sector.join('\n') + '\n');
// The same question with other thresholds: a verdict that depends on one number is not a verdict.
const variants = [];
for (const quiet_share of [0.1, 0.25, 0.5]) for (const min_quiet_categories of [2, 3]) for (const window_years of [10, 20]) for (const ownersOnly of [false, true]) {
  const rules = JSON.parse(JSON.stringify(stasisRules));
  Object.assign(rules, { quiet_share, min_quiet_categories, window_years });
  if (ownersOnly) rules.measures.territorial.fields = ['territorial.owner_changes', 'territorial.states_new', 'territorial.states_gone'];
  const firsts = seedRuns.map(r => stasisOf(r.years, rules).first).filter(y => y !== null);
  variants.push({ quiet_share, min_quiet_categories, window_years, territorial: ownersOnly ? 'solo proprietari' : 'proprietari e controllori', seeds: firsts.length, of: seedRuns.length, earliest: firsts.length ? Math.min(...firsts) : null, median: firsts.length ? median(firsts) : null });
}
const sens = ['| Quota quieta | Categorie quiete | Finestra (anni) | Territorio | Seed con stasi | Prima | Mediana |', '|---:|---:|---:|---|---:|---:|---:|'];
for (const v of variants) sens.push('| ' + v.quiet_share + ' | ' + v.min_quiet_categories + ' | ' + v.window_years + ' | ' + v.territorial + ' | ' + v.seeds + '/' + v.of + ' | ' + (v.earliest ?? 'nessuna') + ' | ' + (v.median ?? 'nessuna') + ' |');
fs.writeFileSync(path.join(outDir, 'comparisons', 'stasis_sensitivity.md'), sens.join('\n') + '\n');
fs.writeFileSync(path.join(outDir, 'comparisons', 'stasis_sensitivity.json'), JSON.stringify(variants, null, 1));
// What holds the wars back, over all the seeds and decades.
const funnelKeys = ['states_looking', 'state_unstable', 'state_too_poor', 'state_in_crisis', 'neighbours_seen', "refused:c'è", 'refused:patto', 'refused:tregua', 'opinion_too_high', 'too_strong', 'had_a_target', 'declared'];
const dates = lines(path.join(runsDir, seedRuns[0].run, 'ai.jsonl')).map(a => a.date);
const funnel = ['| Passo |' + dates.map(d => ' ' + d.slice(0, 4) + ' |').join(''), '|---|' + dates.map(() => '---:|').join('')];
const aiOf = seedRuns.map(r => lines(path.join(runsDir, r.run, 'ai.jsonl')));
for (const k of funnelKeys) funnel.push('| ' + k + ' | ' + dates.map(d => mean(aiOf.map(a => { const x = a.find(q => q.date === d); return (x && x.added['war_gate:' + k]) || 0; })).toFixed(0)).join(' | ') + ' |');
fs.writeFileSync(path.join(outDir, 'comparisons', 'war_gate_by_decade.md'), '# Perché non nasce una guerra\n\nMedia per seed e per decennio che finisce nell\'anno indicato.\n\n' + funnel.join('\n') + '\n');
console.log(`${summaries.length} runs read`);
for (const s of summaries) console.log(`${s.run.padEnd(22)} ${s.status.padEnd(11)} ${s.game_date} stasis ${s.stasis.first} wars ${s.totals.wars_started}/${s.totals.wars_ended} owner ${s.totals.owner_changes} gone ${s.totals.states_gone}`);
