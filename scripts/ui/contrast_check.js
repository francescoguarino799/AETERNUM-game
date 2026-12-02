#!/usr/bin/env node
// GUI phase 2.14 (docs/reports/gui/PHASE_2_14_ACCESSIBILITY.md): the contrast of the interface's colour pairs, WCAG 2.2
// (relative luminance, ratio (L1 + 0.05) / (L2 + 0.05)). The pairs are the theme's own (assets/ui/theme/tokens.json,
// "contrast_pairs", checked by tests/test_ui.cpp) and those that phases 2.13-2.14 use and the list did not have; a
// translucent colour is blended over its background first, as the screen shows it.
//
//   node scripts/ui/contrast_check.js [report.md]     (exit 1 if a pair is under its minimum)
'use strict';
const fs = require('fs');
const path = require('path');
const root = path.resolve(__dirname, '..', '..');
const tokens = JSON.parse(fs.readFileSync(path.join(root, 'assets/ui/theme/tokens.json'), 'utf8'));
const colour = id => {
  const c = tokens.color[id];
  if (!c) throw new Error('no colour ' + id);
  const h = c.hex.replace('#', '');
  return [0, 2, 4].map(i => parseInt(h.slice(i, i + 2), 16));
};
const over = (fg, alpha, bg) => fg.map((v, i) => Math.round(v * alpha + bg[i] * (1 - alpha)));
const lum = rgb => {
  const [r, g, b] = rgb.map(v => { v /= 255; return v <= 0.03928 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; });
  return 0.2126 * r + 0.7152 * g + 0.0722 * b;
};
const ratio = (a, b) => { const [x, y] = [lum(a), lum(b)].sort((p, q) => q - p); return (x + 0.05) / (y + 0.05); };

// The pairs of phases 2.13-2.14: [fg, bg, minimum, use, fg alpha (over bg), bg alpha over surface.primary].
const added = [
  ['text.secondary', 'surface.sunken', 4.5, 'segnaposto dei campi, righe secondarie delle liste (2.13)'],
  ['text.primary', 'surface.sunken', 4.5, 'testo dei campi e delle liste'],
  ['status.danger', 'surface.sunken', 4.5, 'file non caricabili, nomi rifiutati (2.13)'],
  ['status.danger', 'surface.primary', 4.5, 'cause d\'errore nelle pagine'],
  ['status.warning', 'surface.sunken', 4.5, 'nazioni non avviabili nell\'elenco (2.14)'],
  ['text.secondary', 'button.secondary.hover', 4.5, 'riga in hover, testo secondario (2.13-2.14)'],
  ['text.primary', 'button.secondary.hover', 4.5, 'riga in hover'],
  ['text.gold', 'surface.raised', 4.5, 'titoli oro nei riquadri'],
  ['text.gold', 'button.secondary.hover', 4.5, 'riga scelta in hover'],
  ['text.secondary', 'surface.secondary', 4.5, 'riga scelta, testo secondario'],
  ['status.danger', 'surface.secondary', 4.5, 'causa d\'errore su riga scelta'],
  ['text.primary', 'surface.secondary', 4.5, 'testo selezionato nel campo (fascia di selezione) (2.14)'],
  ['focus.ring', 'surface.primary', 3, 'anello di focus (indicatore grafico)'],
  ['focus.ring', 'surface.sunken', 3, 'anello di focus su campi e liste'],
  ['focus.ring', 'surface.secondary', 3, 'anello di focus su riga scelta'],
  ['accent.gold', 'surface.sunken', 3, 'cornice del campo con il focus, cursore (2.13-2.14)'],
  ['status.danger', 'surface.sunken', 3, 'cornice del campo con un valore rifiutato'],
  ['text.secondary', 'surface.overlay', 4.5, 'testo secondario delle finestre modali (velo, poi superficie)', 1, 'surface.primary'],
];

const rows = [];
let failures = 0;
const check = (fg, bg, min, use, source) => {
  const a = colour(fg), b = colour(bg);
  const r = ratio(a, b);
  const ok = r >= min;
  if (!ok) failures++;
  rows.push(`| ${fg} | ${bg} | ${r.toFixed(2)} | ${min} | ${ok ? 'sì' : '**no**'} | ${use} | ${source} |`);
};
for (const p of tokens.contrast_pairs) check(p.fg, p.bg, p.min, p.use, 'tema');
for (const [fg, bg, min, use] of added) check(fg, bg, min, use, '2.14');
// Muted entries of the column (an entry that cannot act now: alpha 0.55 over the column): not a requirement of WCAG
// (inactive components), measured to say what it is.
const muted = over(colour('text.primary'), 0.55, colour('surface.primary'));
const mutedRatio = ratio(muted, colour('surface.primary'));
const out = [
  '# Contrasto dei colori dell\'interfaccia (fase 2.14)',
  '',
  `Generato da \`scripts/ui/contrast_check.js\` dai token di \`assets/ui/theme/tokens.json\`. WCAG 2.2: 4,5:1 per il testo, 3:1 per il testo grande e per gli indicatori grafici.`,
  '',
  '| Primo piano | Fondo | Rapporto | Minimo | Supera | Uso | Elenco |',
  '|---|---|---:|---:|---|---|---|',
  ...rows,
  '',
  `Voce spenta della colonna del menu (testo principale al 55% sulla colonna): ${mutedRatio.toFixed(2)}:1. WCAG non lo richiede per i componenti inattivi; la voce dice comunque perché è spenta (suggerimento, anche con il focus da tastiera).`,
  '',
  failures ? `**${failures} coppie sotto il minimo.**` : 'Tutte le coppie superano il minimo.',
  '',
];
const file = process.argv[2];
if (file) fs.writeFileSync(file, out.join('\n'));
console.log(out.join('\n'));
process.exit(failures ? 1 : 0);
