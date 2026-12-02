#!/usr/bin/env node
// GUI phase 2.14 (docs/reports/gui/PHASE_2_14_AUDIO.md): the game's first sounds, written by this script and nothing
// else. They are not recordings and not taken from anywhere: each is the sum of a few decaying modes of a physical
// object (wood, membrane, bronze) or of filtered noise from a fixed seed (paper), with short envelopes and no
// reverberation tail longer than a room's. The same script gives the same files byte for byte (a fixed seed, no clock).
// They are a sober first set, to be replaced by recordings if the art direction decides so. Phase 2.15: every sound
// long enough to fall 40 dB under its peak before it ends (the tails were cut, the wood clicks too), the two bells damped sooner.
//
//   node scripts/audio/make_sounds.js [--check]     (writes assets/audio/{ui,game}/*.wav; --check compares instead)
'use strict';
const fs = require('fs');
const path = require('path');

const RATE = 48000;
const root = path.resolve(__dirname, '..', '..');

// A fixed pseudo-random sequence (mulberry32): the "noise" is the same every time.
function rng(seed) {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296 * 2 - 1;
  };
}

// Modes of a struck object: [frequency ratio, amplitude, decay time in s]; f0 in Hz.
function struck(f0, modes, seconds, attack = 0.0015) {
  const n = Math.round(seconds * RATE), out = new Float32Array(n);
  for (const [ratio, amp, decay] of modes) {
    const f = f0 * ratio;
    for (let i = 0; i < n; i++) {
      const t = i / RATE;
      const env = Math.min(1, t / attack) * Math.exp(-t / decay);
      out[i] += amp * env * Math.sin(2 * Math.PI * f * t);
    }
  }
  return out;
}

// Noise through a two-pole band-pass (centre, Q), shaped by an envelope function of t.
function noise(seed, seconds, centre, q, envelope) {
  const n = Math.round(seconds * RATE), out = new Float32Array(n), r = rng(seed);
  const w = 2 * Math.PI * centre / RATE, alpha = Math.sin(w) / (2 * q);
  const b0 = alpha, a0 = 1 + alpha, a1 = -2 * Math.cos(w), a2 = 1 - alpha;
  let x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  for (let i = 0; i < n; i++) {
    const x = r();
    const y = (b0 * x - b0 * x2 - a1 * y1 - a2 * y2) / a0;
    x2 = x1, x1 = x, y2 = y1, y1 = y;
    out[i] = y * envelope(i / RATE);
  }
  return out;
}

function mix(...parts) {  // [signal, gain, offset s]
  const n = Math.max(...parts.map(([s, , o = 0]) => s.length + Math.round(o * RATE)));
  const out = new Float32Array(n);
  for (const [s, g, o = 0] of parts) {
    const at = Math.round(o * RATE);
    for (let i = 0; i < s.length; i++) out[at + i] += s[i] * g;
  }
  return out;
}

function normalise(s, peak) {
  let m = 0;
  for (const v of s) m = Math.max(m, Math.abs(v));
  const k = m > 0 ? peak / m : 0;
  // A 3 ms fade at the end: no click.
  const fade = Math.round(0.003 * RATE);
  return s.map((v, i) => v * k * Math.min(1, (s.length - 1 - i) / fade));
}

function wav(samples) {  // 16-bit PCM mono
  const data = Buffer.alloc(samples.length * 2);
  samples.forEach((v, i) => data.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(v * 32767))), i * 2));
  const h = Buffer.alloc(44);
  h.write('RIFF', 0); h.writeUInt32LE(36 + data.length, 4); h.write('WAVE', 8);
  h.write('fmt ', 12); h.writeUInt32LE(16, 16); h.writeUInt16LE(1, 20); h.writeUInt16LE(1, 22);
  h.writeUInt32LE(RATE, 24); h.writeUInt32LE(RATE * 2, 28); h.writeUInt16LE(2, 32); h.writeUInt16LE(16, 34);
  h.write('data', 36); h.writeUInt32LE(data.length, 40);
  return Buffer.concat([h, data]);
}

// Wood: the modes of a small hardwood bar (ratios of a free bar, 1 : 2.76 : 5.40), quickly damped.
const wood = (f0, s = 0.11) => struck(f0, [[1, 1, 0.022], [2.76, 0.45, 0.012], [5.4, 0.18, 0.006]], s);
// Paper: noise in the band of a sheet moved by hand.
const paper = (seed, s, centre) => noise(seed, s, centre, 0.8, t => Math.sin(Math.PI * Math.min(1, t / s)) ** 1.5);
// Bronze: a small bell (the partials of a church bell's hum, prime, tierce, quint, nominal: 0.5, 1, 1.2, 1.5, 2).
const bronze = (f0, s, decay) => struck(f0, [[0.5, 0.35, decay * 1.4], [1, 1, decay], [1.2, 0.5, decay * 0.7], [1.5, 0.3, decay * 0.5], [2, 0.4, decay * 0.45]], s, 0.002);
// Membrane: the modes of a struck drum head (Bessel ratios 1 : 1.59 : 2.14 : 2.30).
const membrane = (f0, s) => struck(f0, [[1, 1, 0.18], [1.59, 0.5, 0.09], [2.14, 0.3, 0.06], [2.3, 0.25, 0.05]], s, 0.003);

const sounds = {
  'ui/press.wav': { make: () => normalise(mix([wood(620), 1], [noise(1, 0.012, 3000, 1.2, t => Math.exp(-t / 0.002)), 0.25]), 0.35),
                    what: 'pressione di un pulsante: un colpetto su legno duro' },
  'ui/select.wav': { make: () => normalise(wood(940, 0.11), 0.28), what: 'scelta di una voce, di uno Stato, di una scheda: un tocco più leggero e più acuto' },
  'ui/open.wav': { make: () => normalise(paper(2, 0.16, 1800), 0.3), what: 'apertura di una finestra: un foglio che si sposta' },
  'ui/confirm.wav': { make: () => normalise(mix([wood(520), 1], [wood(390), 0.9, 0.07]), 0.4), what: 'conferma: due colpi su legno, il secondo più grave' },
  'ui/error.wav': { make: () => normalise(struck(150, [[1, 1, 0.07], [2.3, 0.3, 0.03]], 0.34), 0.42), what: 'errore o azione non permessa: un colpo sordo e basso' },
  'ui/notify.wav': { make: () => normalise(bronze(1320, 0.78, 0.12), 0.22), what: 'notifica importante: un campanello di bronzo, breve e piano' },
  'ui/saved.wav': { make: () => normalise(mix([paper(3, 0.12, 2400), 0.6], [struck(220, [[1, 1, 0.05], [2.76, 0.3, 0.02]], 0.14), 1, 0.09]), 0.38),
                    what: 'salvataggio completato: un foglio, poi un sigillo premuto' },
  'ui/loaded.wav': { make: () => normalise(bronze(880, 0.8, 0.12), 0.25), what: 'caricamento completato: un campanello più grave' },
  'game/battle.wav': { make: () => normalise(mix([membrane(92, 0.86), 1], [membrane(92, 0.86), 0.8, 0.32]), 0.5), what: 'battaglia: due colpi di un tamburo lontano' },
  'game/siege.wav': { make: () => normalise(mix([struck(68, [[1, 1, 0.22], [1.7, 0.4, 0.1]], 1.02), 1], [noise(4, 0.56, 400, 0.7, t => Math.exp(-t / 0.12)), 0.5]), 0.5),
                      what: 'assedio e occupazione: un colpo di pietra e il suo rumore' },
  'game/diplomacy.wav': { make: () => normalise(mix([bronze(990, 0.78, 0.12), 1], [bronze(1320, 0.78, 0.12), 0.8, 0.18]), 0.22), what: 'atto diplomatico: due note di campanello' },
  'game/event.wav': { make: () => normalise(paper(5, 0.42, 1400), 0.3), what: 'evento di corte o di successione: una pergamena che si svolge' },
};

const check = process.argv.includes('--check');
let changed = 0;
const lines = [];
for (const [file, s] of Object.entries(sounds)) {
  const out = path.join(root, 'assets/audio', file);
  const bytes = wav(s.make());
  if (check) {
    const same = fs.existsSync(out) && Buffer.compare(fs.readFileSync(out), bytes) === 0;
    if (!same) { console.log('different: ' + file); changed++; }
  } else {
    fs.mkdirSync(path.dirname(out), { recursive: true });
    fs.writeFileSync(out, bytes);
  }
  lines.push(`${file}\t${(bytes.length / 1024).toFixed(1)} KB\t${((bytes.length - 44) / 2 / RATE).toFixed(2)} s\t${s.what}`);
}
console.log(lines.join('\n'));
if (check) { console.log(changed ? `${changed} different` : 'all identical'); process.exit(changed ? 1 : 0); }
