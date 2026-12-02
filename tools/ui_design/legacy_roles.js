#!/usr/bin/env node
// Phase 2.2b: the colours of the native interface (src/app, src/game) classified by the ROLE they have where they are
// used, not by the nearest token. Phase 2.2 matched each colour to the nearest token (PHASE_2_2_TOKEN_MAPPING.md); a
// nearest colour can have another role (a light text colour is nearest to the parchment surface), so the migration
// needs the role first.
//   node tools/ui_design/legacy_roles.js [--md OUT.md] [--json OUT.json]
// Classes:
//   dati       colours of the map's data and markers (labels, capitals, armies, routes, review and sea colours): never
//              turned into interface tokens;
//   sviluppo   developer tools (province editor, F3 panel, review, diagnostics and sea legends): unchanged;
//   interfaccia  chrome of the interface, with the token of its role:
//       migrato         the role's token is also the nearest, under ΔE 10: the definition now refers to the token;
//       stesso ruolo    the role's token is the nearest but at ΔE 10 or more: a visible change, made with its screen;
//       ruolo diverso   the nearest token has another role: the colour moves to the role's token with its screen;
//       da decidere     no token has the role yet (the wine of what is active, the bronze hover).
// It never changes a source file.
'use strict';
const fs = require('fs');
const path = require('path');
const { hex, deltaE } = require('./check_tokens.js');

const ROOT = path.resolve(__dirname, '..', '..');
const tokens = JSON.parse(fs.readFileSync(path.join(ROOT, 'assets', 'ui', 'theme', 'tokens.json'), 'utf8')).color;
const ident = (k) => k.replace(/[.\-]/g, '_');
const tokenOfIdent = Object.fromEntries(Object.keys(tokens).map((k) => [ident(k), k]));

// Files whose colours are all data of the map or developer tools.
const DATA_FILES = ['src/app/atlas_ui.cpp', 'src/app/miniature_ui.cpp', 'src/game/map_query.cpp', 'src/game/seas.cpp'];
const DEV_FILES = ['src/app/editor_mode.cpp'];

// Interface roles by file and constant name: the token of the role, or null when no token has it yet.
const NAMED = {
  'src/app/style.hpp': {
    kGround: 'surface.primary', kGroundSoft: 'surface.raised', kBronze: null, kGold: 'accent.gold', kGoldBright: 'text.gold',
    kGoldDim: 'accent.gold', kParchment: 'surface.document', kParchmentDeep: null, kInk: 'ink.document',
    kInkSoft: 'document.ink.secondary', kRuleInk: 'document.rule', kWine: null, kText: 'text.primary', kTextDim: 'text.secondary',
    kGood: 'status.success', kBad: 'status.danger', kGoodInk: 'document.success', kBadInk: 'document.danger',
  },
  'src/app/army_ui.cpp': {
    kGold: 'accent.gold', kInkDark: 'dati', kPanel: 'surface.primary', kText: 'text.primary', kSoft: 'text.secondary', kWarn: 'status.danger',
    kRoute: 'dati', kPreview: 'dati', kBattle: 'dati', kButton: null, kButtonOff: 'button.disabled',
  },
  'src/app/menu_ui.cpp': {
    kWall: 'surface.primary', kGold: 'accent.gold', kGoldBright: 'text.gold', kGoldDim: 'accent.gold', kNavy: 'surface.secondary',
    kButton: 'surface.raised', kPanel: 'surface.primary', kText: 'text.primary', kTextDim: 'text.secondary', kWarn: 'status.danger',
  },
  'src/app/politics_ui.cpp': {
    kPanel: 'surface.primary', kText: 'text.primary', kTextDim: 'text.secondary', kCapital: 'dati', kCapitalRim: 'dati', kCapitalLost: 'dati',
  },
  'src/app/sea_ui.cpp': {
    kLinkOpen: 'dati', kLinkNarrow: 'dati', kLinkStrait: 'dati', kLinkSelected: 'dati', kStraitMark: 'dati', kStraitRim: 'dati',
    kStraitText: 'dati', kCoastLink: 'dati', kPanel: 'sviluppo', kText: 'sviluppo', kTextDim: 'sviluppo',
  },
  'src/app/application.cpp': { kPanel: 'sviluppo', kText: 'sviluppo', kTextDim: 'sviluppo' },
  'src/app/start_ui.cpp': {
    kPanel: 'surface.primary', kPanelSoft: 'surface.raised', kRule: 'line.subtle', kGoldS: 'accent.gold', kGoldBright: 'text.gold',
    kInk: 'text.primary', kInkDim: 'text.secondary', kInkFaint: 'text.disabled', kWarnS: 'status.danger', kSelected: 'surface.secondary',
    kButtonS: 'surface.raised', kPlay: 'button.gold',
  },
  'src/app/thematic_ui.cpp': { kLegendPanel: 'surface.primary' },
  'src/app/war_ui.cpp': { kInkDark: 'dati', kMuted: 'text.secondary' },
};

// Inline literals of the interface files, by file and colour: the role of the drawing they are used for.
const LITERALS = {
  'src/app/application.cpp': {
    '#14100B': 'surface.primary', '#D6BA78': 'text.gold', '#AA9E80': 'text.secondary', '#E08468': 'status.danger', '#ECE0C4': 'text.primary',
    '#120E0A': 'surface.primary', '#C4A058': 'accent.gold', '#E2DDCC': 'dati', '#181410': 'surface.primary', '#C8BC9C': 'text.secondary',
    '#14120E': 'sviluppo',
  },
  'src/app/army_ui.cpp': { '#787878': 'dati', '#3C3226': 'dati', '#14100C': 'dati', '#463422': 'dati', '#14100B': 'surface.primary' },
  'src/app/hud_ui.cpp': {
    '#0A0806': null, '#1E170F': 'surface.primary', '#100C08': 'surface.primary', '#46341E': 'accent.gold', '#46321C': null,
    '#18283C': 'surface.secondary', '#16110C': 'surface.primary',
  },
  'src/app/menu_ui.cpp': { '#4E3A20': 'accent.gold', '#000000': 'surface.overlay', '#BA8E46': 'text.gold', '#281A0C': 'surface.sunken' },
  'src/app/panel_ui.cpp': { '#C4B898': null, '#F4E8CC': 'text.primary', '#6E604C': 'document.ink.secondary' },
  'src/app/politics_ui.cpp': { '#3C345A': 'dati', '#3C3226': 'dati', '#78688C': 'dati', '#EEE2C2': 'dati' },
  'src/app/sea_ui.cpp': { '#AA9678': 'dati', '#DCE6E2': 'dati', '#141E22': 'sviluppo' },
  'src/app/start_ui.cpp': { '#0C0A08': 'surface.primary' },
  'src/app/thematic_ui.cpp': { '#000000': 'dati', '#968A6E': 'text.secondary', '#1A150F': 'surface.primary' },
  'src/app/war_ui.cpp': { '#787878': 'dati', '#463E32': 'dati', '#3C3226': 'dati', '#14100B': 'surface.primary' },
};

const toHex = (c) => '#' + c.map((v) => v.toString(16).padStart(2, '0')).join('').toUpperCase();
const opaque = Object.entries(tokens).filter(([, v]) => (v.alpha ?? 1) === 1);
const nearest = (rgb) => opaque.map(([k, v]) => [k, deltaE(rgb, hex(v.hex))]).sort((a, b) => a[1] - b[1])[0];

function scan() {
  const out = [];
  for (const dir of ['src/app', 'src/game']) {
    for (const f of fs.readdirSync(path.join(ROOT, dir)).filter((f) => /\.(cpp|hpp)$/.test(f)).sort()) {
      const file = `${dir}/${f}`;
      const lines = fs.readFileSync(path.join(ROOT, file), 'utf8').split('\n');
      lines.forEach((line, i) => {
        const named = /constexpr\s+render::Rgba\s+(k\w+)\s*\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*(?:,\s*(\d+))?\s*\}/.exec(line);
        // A definition already migrated to a token (by this tool's table): `kName = ui::palette::token...`.
        const migrated = /constexpr\s+render::Rgba\s+(k\w+)\s*=\s*(?:ui::palette::with_alpha\()?ui::palette::(\w+)/.exec(line);
        const add = (name, rgb, alpha, kind) => { const e = { file, line: i + 1, name, kind, rgb, alpha }; out.push(e); return e; };
        if (named) add(named[1], named.slice(2, 5).map(Number), named[5] === undefined ? 255 : Number(named[5]), file.endsWith('style.hpp') ? 'style.hpp' : 'costante locale');
        else if (migrated) add(migrated[1], null, null, file.endsWith('style.hpp') ? 'style.hpp' : 'costante locale').token_ident = migrated[2];
        // An inline literal already migrated: the token used in place of Rgba{...}.
        if (!named && !migrated) {
          for (const m of line.matchAll(/ui::palette::(?!with_alpha|kAll)(\w+)/g)) add('—', null, null, 'letterale').token_ident = m[1];
        }
        if (!named && !migrated) {
          for (const m of line.matchAll(/Rgba\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*(?:,\s*(\d+))?\s*\}/g)) {
            add('—', [m[1], m[2], m[3]].map(Number), m[4] === undefined ? 255 : Number(m[4]), 'letterale');
          }
        }
      });
    }
  }
  return out;
}

function classify(e) {
  if (e.rgb === null) return { ...e, hex: '—', role: tokenOfIdent[e.token_ident] || e.token_ident, cls: 'interfaccia', decision: 'migrato', nearest: '—', de: null };
  e.hex = toHex(e.rgb);
  const [near, de] = nearest(e.rgb);
  const base = { ...e, nearest: near, de };
  if (DATA_FILES.includes(e.file)) return { ...base, cls: 'dati', role: 'dati', decision: 'resta: colore dei dati' };
  if (DEV_FILES.includes(e.file)) return { ...base, cls: 'sviluppo', role: 'sviluppo', decision: 'resta: strumento di sviluppo' };
  const table = e.name === '—' ? LITERALS[e.file] || {} : NAMED[e.file] || {};
  const key = e.name === '—' ? e.hex : e.name;
  if (!(key in table)) return { ...base, cls: 'non classificato', role: '?', decision: 'da classificare' };
  const role = table[key];
  if (role === 'dati') return { ...base, cls: 'dati', role, decision: 'resta: colore dei dati' };
  if (role === 'sviluppo') return { ...base, cls: 'sviluppo', role, decision: 'resta: strumento di sviluppo' };
  if (role === null) return { ...base, cls: 'interfaccia', role: '—', decision: 'da decidere: nessun token ha questo ruolo' };
  if (role !== near) return { ...base, cls: 'interfaccia', role, decision: 'ruolo diverso dal più vicino: con la sua schermata' };
  if (de < 10) return { ...base, cls: 'interfaccia', role, decision: 'equivalente confermato: da migrare' };
  return { ...base, cls: 'interfaccia', role, decision: 'stesso ruolo, ΔE ≥ 10: con la sua schermata' };
}

function main() {
  const args = process.argv.slice(2);
  const opt = (k) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : null; };
  const rows = scan().map(classify);
  const count = {};
  for (const r of rows) count[r.decision] = (count[r.decision] || 0) + 1;
  for (const [k, v] of Object.entries(count).sort()) console.log(`${String(v).padStart(4)}  ${k}`);
  console.log(`${String(rows.length).padStart(4)}  totale`);
  const fmt = (v) => (v === null ? '—' : v.toFixed(2).replace('.', ','));
  if (opt('--md')) {
    const md = ['# Migrazione dei colori per ruolo (generato da tools/ui_design/legacy_roles.js)', '',
      'Ogni colore dell\'interfaccia nativa (`src/app`, `src/game`) con il **ruolo** che ha dove è usato. Il «token più vicino» della 2.2 è riportato per confronto: quando ha un ruolo diverso, decide il ruolo.', '',
      '| Decisione | Colori |', '|---|---:|', ...Object.entries(count).sort().map(([k, v]) => `| ${k} | ${v} |`), `| **totale** | **${rows.length}** |`, '',
      '| File | Riga | Tipo | Nome | Colore | Alfa | Ruolo (token) | Più vicino | ΔE | Decisione |', '|---|---:|---|---|---|---:|---|---|---:|---|',
      ...rows.map((r) => `| \`${r.file}\` | ${r.line} | ${r.kind} | ${r.name} | ${r.hex} | ${r.alpha ?? '—'} | ${r.role === '—' || r.role === '?' || r.role === 'dati' || r.role === 'sviluppo' ? r.role : '`' + r.role + '`'} | ${r.nearest === '—' ? '—' : '`' + r.nearest + '`'} | ${fmt(r.de)} | ${r.decision} |`)];
    fs.writeFileSync(opt('--md'), md.join('\n') + '\n');
  }
  if (opt('--json')) fs.writeFileSync(opt('--json'), JSON.stringify(rows, null, 1) + '\n');
}

main();
