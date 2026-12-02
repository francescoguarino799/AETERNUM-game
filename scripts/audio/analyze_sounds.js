#!/usr/bin/env node
// Phase 2.15: what can be measured of the game's sounds without ears: length, peak, RMS, clipping, the time the sound
// takes to fall 40 dB under its peak (its tail), and the strongest frequency (a plain DFT on the first 4096 samples).
//   node scripts/audio/analyze_sounds.js [report.md]
'use strict';
const fs = require('fs');
const path = require('path');
const root = path.resolve(__dirname, '..', '..');
const cues = JSON.parse(fs.readFileSync(path.join(root, 'data/audio/sounds.json'), 'utf8')).cues;
const rows = [];
for (const c of cues) {
  const b = fs.readFileSync(path.join(root, c.file));
  const rate = b.readUInt32LE(24), n = (b.length - 44) / 2;
  const s = new Float32Array(n);
  for (let i = 0; i < n; i++) s[i] = b.readInt16LE(44 + i * 2) / 32768;
  let peak = 0, sum = 0, clipped = 0, at = 0;
  for (let i = 0; i < n; i++) {
    const a = Math.abs(s[i]);
    if (a > peak) peak = a, at = i;
    sum += s[i] * s[i];
    if (a >= 0.999) clipped++;
  }
  const floor = peak * 0.01;  // -40 dB under the peak
  let last = at;
  for (let i = n - 1; i > at; i--) if (Math.abs(s[i]) > floor) { last = i; break; }
  const N = Math.min(4096, n);
  let best = 0, bestF = 0;
  for (let k = 2; k < N / 2; k++) {
    let re = 0, im = 0;
    for (let i = 0; i < N; i++) { const ph = 2 * Math.PI * k * i / N; re += s[i] * Math.cos(ph); im -= s[i] * Math.sin(ph); }
    const m = re * re + im * im;
    if (m > best) best = m, bestF = k * rate / N;
  }
  rows.push({ id: c.id, file: c.file, gain: c.gain, seconds: n / rate, peakDb: 20 * Math.log10(peak), rmsDb: 10 * Math.log10(sum / n), clipped,
              tail: (last - at) / rate, freq: bestF });
}
const out = ['| Id | File | Durata (s) | Picco (dBFS) | RMS (dBFS) | Campioni saturati | Coda a -40 dB (s) | Frequenza dominante (Hz) | Guadagno nel gioco |',
             '|---|---|---:|---:|---:|---:|---:|---:|---:|',
             ...rows.map(r => `| ${r.id} | ${r.file} | ${r.seconds.toFixed(2)} | ${r.peakDb.toFixed(1)} | ${r.rmsDb.toFixed(1)} | ${r.clipped} | ${r.tail.toFixed(2)} | ${Math.round(r.freq)} | ${r.gain} |`)];
if (process.argv[2]) fs.writeFileSync(process.argv[2], out.join('\n') + '\n');
console.log(out.join('\n'));
