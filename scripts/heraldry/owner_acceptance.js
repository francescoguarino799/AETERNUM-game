#!/usr/bin/env node
// P2-R (docs/reports/heraldry/PHASE_P2R_OWNER_ACCEPTANCE.md): records in data/heraldry/human_review.json the project owner's
// decision of 2 December 2026 to accept every symbol of the registry FOR USE IN THE GAME. One decision per symbol of the
// campaign's nations (entity + registry path), with scope "in_game_use", authority and reviewer "project_owner" (no
// person's name is invented). It does not certify anything historical: build.js records it in symbol.usage_approval and
// keeps status, historical status, class, sources and doubts as they were. Run again, it changes nothing (idempotent);
// other decisions in the file are kept.
//
//   node scripts/heraldry/owner_acceptance.js [root] [--check]   (--check: exit 1 unless every symbol has exactly one)
'use strict';
const fs = require('fs');
const path = require('path');

const args = process.argv.slice(2);
const root = path.resolve(args.find(a => !a.startsWith('--')) || '.');
const check = args.includes('--check');
const DATE = '2026-12-02';
const NOTE = 'Accettato dal proprietario per l\'utilizzo in AETERNUM nell\'ambito della revisione complessiva della Priorità 2';

const hrPath = path.join(root, 'data/heraldry/human_review.json');
const hr = JSON.parse(fs.readFileSync(hrPath, 'utf8'));
const registry = JSON.parse(fs.readFileSync(path.join(root, 'data/heraldry/heraldry.json'), 'utf8'));
const campaign = new Set(JSON.parse(fs.readFileSync(path.join(root, 'data/campaigns/world_1444/campaign.json'), 'utf8')).nations.map(n => n.entity));
const symbols = Object.values(registry.records).flat().filter(r => campaign.has(r.entity)).flatMap(r => (r.symbols || []).map(s => ({ entity: r.entity, file: s.file })));

const usage = (hr.decisions || []).filter(d => d.scope === 'in_game_use');
const key = d => `${d.entity}|${d.file}`;
const have = new Map();
for (const d of usage) have.set(key(d), (have.get(key(d)) || 0) + 1);
const known = new Set(symbols.map(key));

if (check) {
  const missing = symbols.filter(s => !have.has(key(s)));
  const dup = [...have].filter(([, n]) => n > 1).map(([k]) => k);
  const stray = [...have.keys()].filter(k => !known.has(k));
  console.log(`symbols ${symbols.length}, in-game-use decisions ${usage.length}, missing ${missing.length}, duplicated ${dup.length}, on unknown symbols ${stray.length}`);
  for (const x of [...missing.map(key), ...dup, ...stray]) console.log('problem: ' + x);
  process.exit(missing.length || dup.length || stray.length || usage.length !== symbols.length ? 1 : 0);
}

let added = 0;
for (const s of symbols) {
  if (have.has(key(s))) continue;
  hr.decisions.push({ entity: s.entity, file: s.file, decision: 'approved', scope: 'in_game_use', authority: 'project_owner',
    reviewer: 'project_owner', date: DATE, note: NOTE });
  added++;
}
hr.$comment = 'Decisions on the heraldic symbols (docs/heraldry.md). Two kinds. Historical review, without "scope": {entity, file (Commons title or registry path), decision: approved|rejected|needs_research, reviewer: person:<name> or github:<login>, date, note}; only a person, and approved means verified historically. Acceptance for use in the game, scope "in_game_use": {entity, file (registry path), decision: approved, scope, authority: project_owner, reviewer: project_owner, date, note}; it says nothing of authenticity (build.js records it in symbol.usage_approval). An assistant never writes a decision of its own: the in-game-use ones were written on the owner\'s explicit instruction (P2-R, scripts/heraldry/owner_acceptance.js).';
fs.writeFileSync(hrPath, JSON.stringify(hr, null, 1) + '\n');
console.log(`${added} in-game-use decisions added; ${usage.length + added} in all for ${symbols.length} symbols`);
