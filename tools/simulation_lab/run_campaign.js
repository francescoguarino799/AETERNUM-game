#!/usr/bin/env node
// Runs the groups of a protocol, one process per run. Nothing here decides anything about the world: it starts
// `aeternum_sim lab`, keeps going when a seed fails, and says at the end what was run, completed, failed or interrupted.
//   node tools/simulation_lab/run_campaign.js CONFIG --bin EXE [--runs DIR] [--only GROUP[,GROUP]]
// A run with a completed result is left as it is. One that stopped is reported: to continue it use --resume with the same binary.
'use strict';
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');
const { identity, findReusable } = require('./validation.js');

function argument(name, fallback) {
  const i = process.argv.indexOf(name);
  return i >= 0 ? process.argv[i + 1] : fallback;
}
const configFile = process.argv[2];
const bin = argument('--bin');
if (!configFile || !bin) {
  console.error('usage: run_campaign.js CONFIG --bin EXE [--runs DIR] [--only GROUP,..] [--resume]');
  process.exit(2);
}
const root = path.resolve(__dirname, '..', '..');
const runsDir = path.resolve(argument('--runs', path.join(__dirname, 'runs')));
const resume = process.argv.includes('--resume');
const config = JSON.parse(fs.readFileSync(configFile, 'utf8'));
// A group outside default_groups runs only when named.
const only = argument('--only') ? argument('--only').split(',') : config.default_groups || null;
fs.mkdirSync(runsDir, { recursive: true });
const fresh = process.argv.includes('--no-reuse');
let cachedKey = null;
const reuseKey = () => cachedKey || (cachedKey = identity(root, path.resolve(root, bin), config.scenario, []).config_key);
const ledgerFile = path.join(runsDir, 'campaign.jsonl');
const ledger = line => fs.appendFileSync(ledgerFile, JSON.stringify({ at: new Date().toISOString(), ...line }) + '\n');

function resultOf(dir) {
  try { return JSON.parse(fs.readFileSync(path.join(dir, 'result.json'), 'utf8')); } catch { return null; }
}

function runOne(group, run) {
  return new Promise(done => {
    const dir = path.join(runsDir, run.dir);
    const before = resultOf(dir);
    if (before && before.status === 'completed') {
      ledger({ run: run.dir, event: 'already_completed' });
      return done({ run, status: 'completed', skipped: true });
    }
    // The same binary, data, rules, seed and a date at least as late: nothing new could come out of it.
    // Phase 1.9: a group with options of its own (group.args) is another configuration: the reuse key does not know them.
    if (!before && !fresh && !(group.args || []).length) {
      const reusable = findReusable(runsDir, reuseKey(), run.seed, group.until);
      if (reusable.length) {
        ledger({ run: run.dir, event: 'reused', from: reusable[0].run, checksum: reusable[0].final_checksum });
        console.log(`${run.dir}: reused from ${reusable[0].run}`);
        return done({ run, status: 'completed', skipped: true, reused: reusable[0].run });
      }
    }
    const args = ['lab', '--root', root, '--out', dir, '--seed', String(run.seed), '--until', group.until, '--label', run.dir, '--scenario', config.scenario, '--checkpoint-years', String(group.checkpoint_years ?? config.checkpoint_years), ...(group.args || [])];
    if (before && resume) args.push('--resume');
    ledger({ run: run.dir, event: 'started', group: group.name, seed: run.seed, until: group.until, args: group.args || [], resume: Boolean(before && resume) });
    const t0 = Date.now();
    const child = spawn(bin, args, { stdio: ['ignore', 'pipe', 'pipe'], cwd: root });
    let out = '';
    child.stdout.on('data', d => { out += d; });
    child.stderr.on('data', d => { out += d; });
    child.on('close', (code, signal) => {
      fs.mkdirSync(dir, { recursive: true });
      fs.writeFileSync(path.join(dir, 'console.txt'), out);
      // A process that died without its last word left "running": what happened is not a completed run.
      const after = resultOf(dir);
      let status = after ? after.status : 'failed';
      if (status === 'running' || status === 'pending') {
        status = signal ? 'interrupted' : 'failed';
        const patched = { ...(after || {}), status, reason: 'the process ended without writing its result (code ' + code + ', signal ' + signal + ')' };
        fs.writeFileSync(path.join(dir, 'result.json'), JSON.stringify(patched, null, 1));
      }
      ledger({ run: run.dir, event: 'ended', status, code, signal, seconds: (Date.now() - t0) / 1000 });
      console.log(`${run.dir}: ${status} (exit ${code}) in ${((Date.now() - t0) / 1000).toFixed(0)} s`);
      done({ run, status, code });
    });
    child.on('error', e => {
      ledger({ run: run.dir, event: 'not_started', error: String(e) });
      done({ run, status: 'failed', code: -1 });
    });
  });
}

(async () => {
  const outcomes = [];
  for (const group of config.groups) {
    if (only && !only.includes(group.name)) continue;
    const queue = group.runs.slice();
    const workers = Array.from({ length: Math.max(1, group.parallel || 1) }, async () => {
      for (let run = queue.shift(); run; run = queue.shift()) outcomes.push(await runOne(group, run));
    });
    await Promise.all(workers);
  }
  const count = s => outcomes.filter(o => o.status === s).length;
  console.log(`runs: ${outcomes.length}; completed ${count('completed')}, failed ${count('failed')}, interrupted ${count('interrupted')}`);
  process.exit(count('failed') + count('interrupted') > 0 ? 1 : 0);
})();
