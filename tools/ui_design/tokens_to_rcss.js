#!/usr/bin/env node
// Phase 2.2: RmlUi style sheets from the design tokens. RCSS has no variables, so a template with ${token} placeholders
// becomes a style sheet: colours as #rrggbb (or rgba when the token has an alpha), sizes as dp (logical units, scaled by
// the context's density-independent pixel ratio, the one interface scale).
//   node tools/ui_design/tokens_to_rcss.js TEMPLATE.rcss.in OUT.rcss
'use strict';
const fs = require('fs');
const path = require('path');

const ROOT = path.resolve(__dirname, '..', '..');
const [tpl, out] = process.argv.slice(2);
if (!tpl || !out) { console.error('usage: tokens_to_rcss.js TEMPLATE.rcss.in OUT.rcss'); process.exit(2); }
const t = JSON.parse(fs.readFileSync(path.join(ROOT, 'assets/ui/theme/tokens.json'), 'utf8'));
const value = name => {
  if (t.color[name]) {
    const c = t.color[name];
    if (c.alpha === undefined) return c.hex;
    const n = parseInt(c.hex.slice(1), 16);
    return `rgba(${n >> 16 & 255}, ${n >> 8 & 255}, ${n & 255}, ${Math.round(c.alpha * 255)})`;
  }
  for (const group of [t.space, t.size, t.typography.size]) if (group[name] !== undefined) return `${group[name]}dp`;
  throw new Error(`unknown token ${name}`);
};
let missing = 0;
const css = fs.readFileSync(tpl, 'utf8').replace(/\$\{([\w.]+)\}/g, (_, name) => { try { return value(name); } catch (e) { console.error(e.message); missing++; return 'magenta'; } });
fs.writeFileSync(out, `/* Generated from ${path.basename(tpl)} and assets/ui/theme/tokens.json by tools/ui_design/tokens_to_rcss.js: do not edit. */\n` + css);
console.log(`${out}: ${missing ? missing + ' unknown tokens' : 'ok'}`);
process.exit(missing ? 1 : 0);
