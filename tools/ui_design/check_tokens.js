#!/usr/bin/env node
// Phase 2.2 (docs/reports/gui/PHASE_2_2_DESIGN_SYSTEM.md): checks the design tokens of assets/ui/theme/tokens.json.
//   node tools/ui_design/check_tokens.js [--map-legacy OUT.md] [--json OUT.json] [--cpp]
// 1. Every contrast pair declared in the tokens meets its minimum (WCAG 2.x relative luminance), alpha blending included.
// 2. With --map-legacy: every named colour constant of src/app and src/game (constexpr render::Rgba kName{r,g,b,a}) and
//    the inline Rgba{...} literals are listed with the nearest token (CIE76 distance in Lab), as the migration table of 2.2b.
// 3. With --cpp (phase 2.2C): the C++ side agrees with the tokens. src/ui/palette.hpp is what tools/ui_design/
//    tokens_to_cpp.js writes today; every token the components require (ui::Theme::required in src/ui/theme.cpp) and
//    every size and tone of the icon registry (src/ui/icons.cpp) exists.
// Exit 0: all pass; 1: some pair or C++ check fails; 2: usage or unreadable file. It never changes a source file.
'use strict';
const fs = require('fs');
const path = require('path');

const ROOT = path.resolve(__dirname, '..', '..');
const TOKENS = path.join(ROOT, 'assets', 'ui', 'theme', 'tokens.json');

const hex = h => { const m = /^#?([0-9a-f]{6})$/i.exec(h); if (!m) throw new Error('bad colour ' + h); const n = parseInt(m[1], 16); return [n >> 16 & 255, n >> 8 & 255, n & 255]; };
const toHex = c => '#' + c.map(v => Math.round(v).toString(16).padStart(2, '0')).join('').toUpperCase();
const lin = v => { const s = v / 255; return s <= 0.04045 ? s / 12.92 : Math.pow((s + 0.055) / 1.055, 2.4); };
const luminance = c => 0.2126 * lin(c[0]) + 0.7152 * lin(c[1]) + 0.0722 * lin(c[2]);
const contrast = (a, b) => { const la = luminance(a), lb = luminance(b); return (Math.max(la, lb) + 0.05) / (Math.min(la, lb) + 0.05); };
const blend = (top, alpha, under) => top.map((v, i) => v * alpha + under[i] * (1 - alpha));
function lab(c) {
  const [r, g, b] = c.map(lin);
  const x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047, y = 0.2126 * r + 0.7152 * g + 0.0722 * b, z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883;
  const f = t => (t > 0.008856 ? Math.cbrt(t) : 7.787 * t + 16 / 116);
  return [116 * f(y) - 16, 500 * (f(x) - f(y)), 200 * (f(y) - f(z))];
}
const deltaE = (a, b) => { const p = lab(a), q = lab(b); return Math.hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]); };

function load() {
  const t = JSON.parse(fs.readFileSync(TOKENS, 'utf8'));
  const colors = {};
  for (const [k, v] of Object.entries(t.color)) colors[k] = { rgb: hex(v.hex), alpha: v.alpha ?? 1, ...v };
  return { t, colors };
}

function checkPairs(t, colors) {
  const rows = [];
  for (const p of t.contrast_pairs) {
    const fg = colors[p.fg], bg = colors[p.bg];
    if (!fg || !bg) throw new Error(`pair ${p.fg} on ${p.bg}: unknown token`);
    const under = p.over ? hex(p.over) : null;
    const bgRgb = p.bg_alpha !== undefined ? blend(bg.rgb, p.bg_alpha, under || [0, 0, 0]) : bg.rgb;
    const ratio = contrast(fg.rgb, bgRgb);
    rows.push({ ...p, ratio, pass: ratio >= p.min, bg_rendered: toHex(bgRgb) });
  }
  return rows;
}

function legacy(colors) {
  const out = [];
  const tokenList = Object.entries(colors).filter(([, v]) => v.alpha === 1);
  const nearest = rgb => tokenList.map(([k, v]) => [k, deltaE(rgb, v.rgb)]).sort((a, b) => a[1] - b[1])[0];
  for (const dir of ['src/app', 'src/game']) {
    for (const f of fs.readdirSync(path.join(ROOT, dir)).filter(f => f.endsWith('.cpp') || f.endsWith('.hpp'))) {
      const lines = fs.readFileSync(path.join(ROOT, dir, f), 'utf8').split('\n');
      lines.forEach((line, i) => {
        const named = /constexpr\s+render::Rgba\s+(k\w+)\s*\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*(?:,\s*(\d+))?\s*\}/.exec(line);
        const literals = named ? [] : [...line.matchAll(/Rgba\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*(?:,\s*(\d+))?\s*\}/g)];
        const emit = (name, m, kind) => { const rgb = [Number(m[0]), Number(m[1]), Number(m[2])]; const [tok, d] = nearest(rgb); out.push({ file: `${dir}/${f}`, line: i + 1, kind, name, hex: toHex(rgb), alpha: m[3] === undefined ? 255 : Number(m[3]), token: tok, delta_e: d }); };
        if (named) emit(named[1], named.slice(2), f === 'style.hpp' ? 'style.hpp' : 'costante locale');
        for (const l of literals) emit('—', l.slice(1), 'letterale');
      });
    }
  }
  return out;
}

const fmt = v => v.toFixed(2).replace('.', ',');
function main() {
  const args = process.argv.slice(2);
  const opt = k => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : null; };
  let data;
  try { data = load(); } catch (e) { console.error(e.message); process.exit(2); }
  const { t, colors } = data;
  const pairs = checkPairs(t, colors);
  for (const p of pairs) console.log(`${p.pass ? 'ok  ' : 'FAIL'} ${p.fg} su ${p.bg}${p.bg_alpha !== undefined ? ` (${p.bg_alpha * 100}% su ${p.over})` : ''}: ${fmt(p.ratio)}:1 (minimo ${p.min}) — ${p.use}`);
  const failed = pairs.filter(p => !p.pass).length;
  console.log(`\n${pairs.length} coppie, ${failed} sotto il minimo`);
  let mapping = null;
  if (opt('--map-legacy')) {
    mapping = legacy(colors);
    const by = k => mapping.filter(m => m.kind === k).length;
    const md = [`# Mappatura dei colori esistenti sui token (generato da tools/ui_design/check_tokens.js)`, '',
      `Costanti in style.hpp: ${by('style.hpp')}; costanti locali: ${by('costante locale')}; letterali in linea: ${by('letterale')}. ΔE: distanza CIE76 dal token più vicino (sotto 10: stesso ruolo visivo; oltre 25: colore senza equivalente, da decidere nella migrazione: token nuovo o colore dei dati della mappa).`, '',
      '| File | Riga | Tipo | Nome | Colore | Alfa | Token più vicino | ΔE |', '|---|---:|---|---|---|---:|---|---:|',
      ...mapping.map(m => `| \`${m.file}\` | ${m.line} | ${m.kind} | ${m.name} | ${m.hex} | ${m.alpha} | \`${m.token}\` | ${fmt(m.delta_e)} |`)];
    fs.writeFileSync(opt('--map-legacy'), md.join('\n') + '\n');
    console.log(`${mapping.length} colori esistenti mappati in ${opt('--map-legacy')}`);
  }
  if (opt('--json')) fs.writeFileSync(opt('--json'), JSON.stringify({ pairs, mapping }, null, 1) + '\n');
  let cppFailed = 0;
  if (args.includes('--cpp')) {
    const problems = checkCpp(t);
    for (const p of problems) console.log('FAIL ' + p);
    console.log(problems.length ? `C++: ${problems.length} problemi` : 'C++: tavolozza generata aggiornata, token richiesti e del registro delle icone presenti');
    cppFailed = problems.length;
  }
  process.exit(failed || cppFailed ? 1 : 0);
}

function checkCpp(t) {
  const problems = [];
  const os = require('os');
  const tmp = path.join(os.tmpdir(), 'aeternum_palette_check.hpp');
  require('child_process').execFileSync(process.execPath, [path.join(__dirname, 'tokens_to_cpp.js'), tmp], { stdio: 'ignore' });
  const want = fs.readFileSync(tmp, 'utf8'), have = fs.readFileSync(path.join(ROOT, 'src', 'ui', 'palette.hpp'), 'utf8');
  fs.unlinkSync(tmp);
  if (want !== have) problems.push('src/ui/palette.hpp non è aggiornato: node tools/ui_design/tokens_to_cpp.js');
  const known = new Set([...Object.keys(t.color), ...Object.keys(t.space), ...Object.keys(t.size), ...Object.keys(t.typography.size)]);
  const theme = fs.readFileSync(path.join(ROOT, 'src', 'ui', 'theme.cpp'), 'utf8');
  const required = theme.slice(theme.indexOf('Theme::required()'), theme.indexOf('return tokens;'));
  for (const m of required.matchAll(/"([a-z0-9.]+)"/g)) if (!known.has(m[1])) problems.push('token richiesto dal C++ assente: ' + m[1]);
  const icons = fs.readFileSync(path.join(ROOT, 'src', 'ui', 'icons.cpp'), 'utf8');
  for (const m of icons.matchAll(/\{"[a-z.\-]+", \{"[a-z\-]+", "([a-z0-9.]+)", "([a-z0-9.]+)"/g)) {
    for (const k of [m[1], m[2]]) if (!known.has(k)) problems.push('token del registro delle icone assente: ' + k);
  }
  return problems;
}

module.exports = { hex, contrast, blend, deltaE, luminance };
if (require.main === module) main();
