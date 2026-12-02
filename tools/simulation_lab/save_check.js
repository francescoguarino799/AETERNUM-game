#!/usr/bin/env node
// Phase 1.9: the integrity test of TEC-SAVE (anomaly.js saveIntegrity) on any save, the checkpoints included, from the
// command line. anomaly.js applies it only to final.save.json; the rules are the same and live there, not here. This file
// adds only what concerns the file rather than the state: the format, the date of the header and its checksum.
// The engine, for its part, checks on loading that the state gives the checksum it was saved with (sim/save.cpp).
//   node tools/simulation_lab/save_check.js SAVE.json [SAVE.json ...] [--json OUT]
// Exit 0: no error (warnings are listed); 1: some error; 2: usage or unreadable file. It never writes into a run.
'use strict';
const fs = require('fs');
const path = require('path');
const { saveIntegrity } = require('./anomaly.js');

const FORMAT = 26;

function checkSave(save, file = '') {
  const r = saveIntegrity(save.state || {});
  const meta = save.meta || {};
  if (meta.format !== FORMAT) r.errors.push({ what: 'formato del salvataggio', text: `${meta.format}, atteso ${FORMAT}` });
  if (meta.game_date !== (save.state || {}).today) r.errors.push({ what: 'data dell\'intestazione', text: `${meta.game_date} contro ${(save.state || {}).today}` });
  if (!/^[0-9a-f]{16}$/.test(meta.checksum || '')) r.errors.push({ what: 'checksum mancante', text: String(meta.checksum) });
  const group = list => Object.values(list.reduce((a, i) => { const g = a[i.what] = a[i.what] || { what: i.what, count: 0, examples: [] }; g.count++; if (g.examples.length < 5) g.examples.push(i.text); return a; }, {}));
  return { file, format: meta.format, date: (save.state || {}).today, checksum: meta.checksum, checked: r.checked, errors: group(r.errors), warnings: group(r.warnings), error_count: r.errors.length, warning_count: r.warnings.length };
}
const check = file => checkSave(JSON.parse(fs.readFileSync(file, 'utf8')), file);

module.exports = { check, checkSave };

if (require.main === module) {
  const args = process.argv.slice(2);
  const j = args.indexOf('--json');
  const out = j >= 0 ? args[j + 1] : null;
  const files = args.filter((a, i) => !a.startsWith('--') && args[i - 1] !== '--json');
  if (!files.length) { console.error('usage: save_check.js SAVE.json ... [--json OUT]'); process.exit(2); }
  const results = [];
  for (const f of files) {
    try { results.push(check(path.resolve(f))); } catch (e) { console.error(`${f}: ${e.message}`); process.exit(2); }
    const r = results[results.length - 1];
    const list = g => g.map(x => `${x.count} × ${x.what} (${x.examples.slice(0, 2).join('; ')})`).join('; ');
    console.log(`${f}: format ${r.format}, ${r.date}, ${r.checked}: ${r.error_count ? `${r.error_count} ERRORS: ${list(r.errors)}` : 'no error'}${r.warning_count ? `; ${r.warning_count} warnings: ${list(r.warnings)}` : ''}`);
  }
  if (out) fs.writeFileSync(out, JSON.stringify(results, null, 1) + '\n');
  process.exit(results.some(r => r.error_count) ? 1 : 0);
}
