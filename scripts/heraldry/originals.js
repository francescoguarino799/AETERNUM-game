#!/usr/bin/env node
// Priority 2 (docs/reports/heraldry/PHASE_P2_MISSING_EMBLEMS.md): the ORIGINAL emblems of AETERNUM, for the nations of the
// 1444 campaign for which no historical symbol with a source and a free licence could be found. They are not historical
// symbols and are never presented as such: the registry records them as design_type "ai_original", found_via
// "aeternum_original", historical status NON_VERIFICATO, no historical source; the game calls them «emblema originale».
//
// How they are made: rules written here, the same for every nation (no image model, no prompt, no material of others).
//   1. The FORM follows the documented tradition of symbols of the polity's kind (its political form, area, and, where
//      that is what decides, the first religion the campaign records): a heraldic shield for the European polities, a
//      banner for Muslim sovereigns, a pennant for the Indic kingdoms, a square seal in the Chinese sphere, a mon for a
//      Japanese house, a tamga for the steppe, a standard on a pole in Mesoamerica; where no tradition is documented, a
//      neutral round insignia (the game does not invent a «typical» style). The table is TRADITIONS below.
//   2. The COLOUR is the nation's own colour on the political map (its identity in the game), made stronger, with one
//      metal (argent or or) or, for the single-ink forms (seal, mon, tamga), that colour as ink on the parchment plate.
//   3. The FIGURE is abstract geometry only (partitions, bands, lozenges, roundels, rings, chevrons, a five-pointed
//      mullet on shields): no cross, crescent, script, glyph or animal, nothing that could be taken for a real symbol or
//      for a religious statement. It is chosen from the nation's id (a fixed hash), then changed if it looks too much like
//      an emblem already made (distance between 32×32 thumbnails), so two nations never share one.
//
//   node scripts/heraldry/originals.js --list                 (the spec of every original, as JSON)
//   node scripts/heraldry/originals.js --sheet OUT.png        (a contact sheet of all of them on the parchment plate)
//   node scripts/heraldry/originals.js --check                (determinism and distinctness; exit 1 on a problem)
//   node scripts/heraldry/originals.js <entity> OUT.png [OUT.svg]
'use strict';
const fs = require('fs');
const path = require('path');
const { coverage, png } = require('./design.js');

const root = path.resolve(__dirname, '..', '..');
const METAL = { argent: [242, 238, 228], or: [212, 169, 58] };
const OUTLINE = [42, 36, 29];
const PLATE = [236, 226, 200];  // the game's parchment plate (game::kSymbolPlate)

// --- the traditions of symbols (step 1) -------------------------------------------------------------------------------
const TRADITIONS = {
  shield: { kind: 'coat_of_arms', insignia: 'arms', name: 'scudo araldico',
    why: 'l\'araldica (scudi con partizioni, pezze e figure) è la tradizione documentata dei signori, delle città e delle comunità dell\'Europa latina e del Mediterraneo cristiano nel Quattrocento' },
  banner: { kind: 'flag', insignia: 'original_banner', name: 'vessillo',
    why: 'nel mondo islamico del Quattrocento i sovrani erano rappresentati da stendardi e vessilli, non da stemmi' },
  banner_cn: { kind: 'flag', insignia: 'original_banner', name: 'vessillo', form: 'banner',
    why: 'le carte nautiche e i libri di viaggio del XIV–XV secolo danno vessilli, non stemmi, ai regni cristiani del Caucaso e della Nubia' },
  pennant: { kind: 'flag', insignia: 'original_banner', name: 'pennone',
    why: 'lo stendardo a punta richiama gli stendardi (dhvaja) delle tradizioni indiane e dei regni indù e buddhisti del Sud-est asiatico, senza riprenderne alcuno' },
  seal_square: { kind: 'seal', insignia: 'seal', name: 'sigillo quadrato',
    why: 'nella Cina Ming, in Corea, in Vietnam e nel Tibet lo Stato si rappresentava con sigilli d\'ufficio, non con stemmi né con bandiere nazionali; il disegno è un motivo geometrico, non una scrittura' },
  seal_round: { kind: 'seal', insignia: 'seal', name: 'sigillo rotondo',
    why: 'le repubbliche e i principati della Rus\' si rappresentavano con sigilli (bolle) rotondi' },
  mon: { kind: 'emblem', insignia: 'emblem', name: 'mon',
    why: 'il mon, emblema di casata a un solo colore entro un cerchio, è la forma propria dell\'araldica giapponese' },
  tamga: { kind: 'emblem', insignia: 'emblem', name: 'tamga',
    why: 'la tamga, segno lineare di clan e di sovranità, è la tradizione delle popolazioni turco-mongole delle steppe, attestata su monete e sigilli' },
  standard: { kind: 'emblem', insignia: 'emblem', name: 'insegna su asta',
    why: 'i popoli mesoamericani portavano in battaglia insegne su aste; qui un pannello geometrico, senza glifi né motivi ripresi' },
  roundel: { kind: 'emblem', insignia: 'emblem', name: 'insegna rotonda',
    why: 'per questo Stato nel 1444 le fonti consultate dal progetto non documentano un simbolo né una tradizione di stemmi o di bandiere: il gioco usa una forma neutra e non inventa uno stile «tipico» della regione' },
};
const ISLAM = /^Islam/;
const INDIC = /^(Induismo|Buddhismo Theravada|Buddhismo Mahayana)/;
function traditionOf(n) {
  const r = n.region, t = n.type, rel = (n.religions || [])[0] || '';
  if (['khanate', 'tribal_confederation'].includes(t) && /europa_orientale|iran_asia_centrale|cina_tibet_mongolia|siberia/.test(r)) return 'tamga';
  if (['turfan', 'hami'].includes(n.entity)) return 'tamga';  // Inner Asian khanates of the Chagatayid line
  if (/corea_giappone/.test(r) && /Shint/.test(rel)) return 'mon';
  // The seal of office is the form of states with a chancery (the Ming, Joseon, the Tibetan kingdoms, Dai Viet), not of
  // chiefdoms or tribal confederations of the same regions (the Ainu: no seals of state).
  if ((/cina_tibet_mongolia|corea_giappone/.test(r) && !['chiefdom', 'tribal_confederation'].includes(t)) || n.entity === 'dai_viet') return 'seal_square';
  if (n.entity === 'vjatka') return 'seal_round';
  if (/mesoamerica/.test(r)) return 'standard';
  if (ISLAM.test(rel)) return 'banner';
  if (/^europe\//.test(r) && !['chiefdom'].includes(t)) return 'shield';
  if (['samtskhe', 'abkhazia_principato', 'dotawo'].includes(n.entity)) return 'banner_cn';
  if (/subcontinente|sudest_continentale|sudest_marittimo/.test(r) && INDIC.test(rel)) return 'pennant';
  return 'roundel';
}

// --- colour (step 2) --------------------------------------------------------------------------------------------------
function hsl(hex) {
  const v = [1, 3, 5].map(i => parseInt(hex.slice(i, i + 2), 16) / 255);
  const mx = Math.max(...v), mn = Math.min(...v), l = (mx + mn) / 2, d = mx - mn;
  let h = 0;
  if (d) h = mx === v[0] ? ((v[1] - v[2]) / d) % 6 : mx === v[1] ? (v[2] - v[0]) / d + 2 : (v[0] - v[1]) / d + 4;
  return [(h * 60 + 360) % 360, d ? d / (1 - Math.abs(2 * l - 1)) : 0, l];
}
function rgb([h, s, l]) {
  const c = (1 - Math.abs(2 * l - 1)) * s, x = c * (1 - Math.abs(((h / 60) % 2) - 1)), m = l - c / 2;
  const [r, g, b] = h < 60 ? [c, x, 0] : h < 120 ? [x, c, 0] : h < 180 ? [0, c, x] : h < 240 ? [0, x, c] : h < 300 ? [x, 0, c] : [c, 0, x];
  return [r, g, b].map(v => Math.round((v + m) * 255));
}
// The map colour, stronger: same hue, more saturated, a mid-dark lightness that a metal reads on.
const strong = hex => { const [h, s] = hsl(hex); return rgb([h, Math.min(0.72, Math.max(0.38, s * 1.7 + 0.08)), h > 40 && h < 75 ? 0.40 : 0.36]); };
const ink = hex => { const [h, s] = hsl(hex); return rgb([h, Math.min(0.65, Math.max(0.3, s * 1.5)), 0.27]); };
const hueName = hex => {
  const [h, s] = hsl(hex);
  if (s < 0.18) return 'grigio-bruno';
  return h < 15 || h >= 345 ? 'rosso' : h < 40 ? 'arancio' : h < 70 ? 'ocra' : h < 160 ? 'verde' : h < 195 ? 'verde acqua' : h < 250 ? 'azzurro' : h < 290 ? 'viola' : 'porpora';
};

// --- geometry ---------------------------------------------------------------------------------------------------------
const quad = (p0, c, p1, n = 16) => Array.from({ length: n }, (_, i) => { const t = (i + 1) / n, u = 1 - t; return [u * u * p0[0] + 2 * u * t * c[0] + t * t * p1[0], u * u * p0[1] + 2 * u * t * c[1] + t * t * p1[1]]; });
const rect = (x, y, w, h) => [[x, y], [x + w, y], [x + w, y + h], [x, y + h]];
const circle = (cx, cy, r, n = 48) => Array.from({ length: n }, (_, i) => [cx + r * Math.cos(2 * Math.PI * i / n), cy + r * Math.sin(2 * Math.PI * i / n)]);
const ring = (cx, cy, r0, r1) => [circle(cx, cy, r1), circle(cx, cy, r0).reverse()];  // even-odd: the hole
const lozenge = (cx, cy, w, h) => [[cx, cy - h / 2], [cx + w / 2, cy], [cx, cy + h / 2], [cx - w / 2, cy]];
const mullet = (cx, cy, r) => Array.from({ length: 10 }, (_, i) => { const a = -Math.PI / 2 + i * Math.PI / 5, q = i % 2 ? r * 0.42 : r; return [cx + q * Math.cos(a), cy + q * Math.sin(a)]; });
const triangle = (cx, cy, s) => [[cx, cy - s * 0.58], [cx + s / 2, cy + s * 0.29], [cx - s / 2, cy + s * 0.29]];
const stroke = (a, b, w) => {  // a thick segment as a quadrilateral
  const dx = b[0] - a[0], dy = b[1] - a[1], L = Math.hypot(dx, dy) || 1, nx = -dy / L * w / 2, ny = dx / L * w / 2;
  return [[a[0] + nx, a[1] + ny], [b[0] + nx, b[1] + ny], [b[0] - nx, b[1] - ny], [a[0] - nx, a[1] - ny]];
};
const chevron = (cx, cy, w, h, t) => [[cx - w / 2, cy + h / 2], [cx, cy - h / 2], [cx + w / 2, cy + h / 2], [cx + w / 2 - t, cy + h / 2], [cx, cy - h / 2 + t * 1.3], [cx - w / 2 + t, cy + h / 2]];
function heater(W, H, d = 0) {
  const x0 = d, x1 = W - d, y0 = d, side = H * 0.52, tip = [W / 2, H - d * 1.25];
  return [[x0, y0], [x1, y0], [x1, side], ...quad([x1, side], [x1, H * 0.86], tip), ...quad(tip, [x0, H * 0.86], [x0, side])];
}

// Figures that sit on a field (centre cx, cy, size s): the same vocabulary for every form.
const FIGURES = {
  roundel: (cx, cy, s) => [circle(cx, cy, s * 0.32)],
  annulet: (cx, cy, s) => ring(cx, cy, s * 0.2, s * 0.34),
  lozenge: (cx, cy, s) => [lozenge(cx, cy, s * 0.52, s * 0.78)],
  mullet: (cx, cy, s) => [mullet(cx, cy, s * 0.4)],
  triangle: (cx, cy, s) => [triangle(cx, cy, s * 0.68)],
  three_roundels: (cx, cy, s) => [circle(cx - s * 0.24, cy - s * 0.16, s * 0.14), circle(cx + s * 0.24, cy - s * 0.16, s * 0.14), circle(cx, cy + s * 0.22, s * 0.14)],
  chevron: (cx, cy, s) => [chevron(cx, cy, s * 0.84, s * 0.5, s * 0.16)],
  two_chevrons: (cx, cy, s) => [chevron(cx, cy - s * 0.17, s * 0.8, s * 0.4, s * 0.12), chevron(cx, cy + s * 0.17, s * 0.8, s * 0.4, s * 0.12)],
  bars: (cx, cy, s) => [0, 1, 2].map(i => rect(cx - s * 0.36, cy - s * 0.3 + i * s * 0.24, s * 0.72, s * 0.12)),
  ring_dot: (cx, cy, s) => [...ring(cx, cy, s * 0.22, s * 0.34), circle(cx, cy, s * 0.1)],
  lozenge_pair: (cx, cy, s) => [lozenge(cx - s * 0.2, cy, s * 0.34, s * 0.56), lozenge(cx + s * 0.2, cy, s * 0.34, s * 0.56)],
  square: (cx, cy, s) => [rect(cx - s * 0.26, cy - s * 0.26, s * 0.52, s * 0.52)],
  four_lozenges: (cx, cy, s) => [[0, -1], [1, 0], [0, 1], [-1, 0]].map(([dx, dy]) => lozenge(cx + dx * s * 0.22, cy + dy * s * 0.22, s * 0.2, s * 0.3)),
};
// Figures never used outside shields: on a round or rectangular field they read as icons of a modern interface (a menu, an
// "up" arrow, a target), which an emblem of 1444 must not look like. Kept here only for the descriptions of older specs.
const FIGURE_IT = { roundel: 'un tondo', annulet: 'un anello', lozenge: 'una losanga', mullet: 'una stella a cinque punte', triangle: 'un triangolo',
  three_roundels: 'tre tondi', chevron: 'uno scaglione', two_chevrons: 'due scaglioni', bars: 'tre burelle', ring_dot: 'un anello con un tondo',
  lozenge_pair: 'due losanghe', square: 'un quadrato', four_lozenges: 'quattro losanghe in rombo' };

// --- the forms: each returns { W, H, layers: [{ fill, polys, clip }], clip: polygon|null, outline: polygon|null, figure: text } ---
const pick = (list, k) => list[k % list.length];
const FORMS = {
  shield(v, c) {
    const W = 240, H = 280, f = c.field, m = c.metal;
    const divisions = ['plain', 'per_pale', 'per_fess', 'per_bend', 'per_bend_sinister', 'per_chevron', 'quarterly', 'chief', 'bordure', 'paly', 'barry', 'bendy', 'fess', 'pale', 'bend'];
    const d = pick(divisions, v.a);
    const L = [{ fill: f, polys: [rect(0, 0, W, H)], clip: true }];
    const M = polys => L.push({ fill: m, polys, clip: true });
    const D_IT = { plain: 'campo pieno', per_pale: 'partito', per_fess: 'troncato', per_bend: 'trinciato', per_bend_sinister: 'tagliato', per_chevron: 'interzato in scaglione',
      quarterly: 'inquartato', chief: 'al capo', bordure: 'alla bordura', paly: 'palato', barry: 'fasciato', bendy: 'bandato', fess: 'alla fascia', pale: 'al palo', bend: 'alla banda' };
    switch (d) {
      case 'per_pale': M([rect(W / 2, 0, W / 2, H)]); break;
      case 'per_fess': M([rect(0, H * 0.45, W, H)]); break;
      case 'per_bend': M([[[W, 0], [W, H], [0, H]]]); break;
      case 'per_bend_sinister': M([[[0, 0], [W, H], [0, H]]]); break;
      case 'per_chevron': M([[[0, H], [0, H * 0.78], [W / 2, H * 0.32], [W, H * 0.78], [W, H]]]); break;
      case 'quarterly': M([rect(W / 2, 0, W / 2, H * 0.45), rect(0, H * 0.45, W / 2, H)]); break;
      case 'chief': M([rect(0, 0, W, H * 0.3)]); break;
      case 'bordure': L.push({ fill: m, polys: [heater(W, H, 5), heater(W, H, 28).reverse()], clip: true }); break;
      case 'paly': M([1, 3, 5].map(i => rect(i * W / 6, 0, W / 6, H))); break;
      case 'barry': M([1, 3, 5].map(i => rect(0, i * H / 7, W, H / 7))); break;
      case 'bendy': M([-2, 0, 2].map(i => stroke([i * 60 - 40, -20], [i * 60 + W + 20, H + 40], 46))); break;
      case 'fess': M([rect(0, H * 0.36, W, H * 0.2)]); break;
      case 'pale': M([rect(W * 0.38, 0, W * 0.24, H)]); break;
      case 'bend': M([stroke([-10, -10], [W + 10, H * 0.95], 52)]); break;
      default: break;
    }
    let figure = '';
    if (['plain', 'chief', 'bordure'].includes(d)) {
      const fig = pick(['roundel', 'annulet', 'lozenge', 'mullet', 'three_roundels', 'chevron', 'triangle', 'ring_dot', 'lozenge_pair'], v.b);
      const cy = d === 'chief' ? H * 0.58 : H * 0.46;
      M(FIGURES[fig](W / 2, cy, d === 'plain' ? 170 : 140));
      figure = FIGURE_IT[fig];
    }
    return { W, H, layers: L, clip: heater(W, H, 5), outline: heater(W, H, 0), what: D_IT[d] + (figure ? ', con ' + figure : '') };
  },
  banner(v, c) {
    const W = 300, H = 200, f = c.field, m = c.metal, L = [{ fill: f, polys: [rect(0, 0, W, H)], clip: true }];
    const layouts = ['charge', 'hoist', 'bands2', 'bands3', 'border', 'diagonal', 'canton', 'fly', 'hoist_charge', 'bands3_charge'];
    const lay = pick(layouts, v.a);
    const fig = pick(['roundel', 'annulet', 'lozenge', 'lozenge_pair', 'square', 'four_lozenges', 'three_roundels'], v.b);
    const M = polys => L.push({ fill: m, polys, clip: true });
    const LAY_IT = { charge: 'campo pieno', hoist: 'banda all\'asta', bands2: 'due fasce', bands3: 'tre fasce', border: 'bordo', diagonal: 'banda diagonale',
      canton: 'cantone', fly: 'palo al battente', hoist_charge: 'banda all\'asta', bands3_charge: 'tre fasce' };
    let figure = '';
    switch (lay) {
      case 'hoist': case 'hoist_charge': M([rect(0, 0, W * 0.26, H)]); break;
      case 'bands2': M([rect(0, H / 2, W, H / 2)]); break;
      case 'bands3': case 'bands3_charge': M([rect(0, H / 3, W, H / 3)]); break;
      case 'border': L.push({ fill: m, polys: [rect(0, 0, W, H), rect(18, 18, W - 36, H - 36).reverse()], clip: true }); break;
      case 'diagonal': M([stroke([-10, H + 10], [W + 10, -10], 44)]); break;
      case 'canton': M([rect(0, 0, W * 0.4, H * 0.5)]); break;
      case 'fly': M([rect(W * 0.7, 0, W * 0.12, H)]); break;
      default: break;
    }
    if (['charge', 'hoist_charge', 'border', 'bands3_charge'].includes(lay)) {
      const cx = lay === 'hoist_charge' ? W * 0.63 : W / 2;
      L.push({ fill: lay === 'bands3_charge' ? f : m, polys: FIGURES[fig](cx, H / 2, lay === 'bands3_charge' ? 110 : 130), clip: true });
      figure = FIGURE_IT[fig];
    }
    return { W, H, layers: L, clip: rect(4, 4, W - 8, H - 8), outline: rect(0, 0, W, H), what: LAY_IT[lay] + (figure ? ', con ' + figure : '') };
  },
  pennant(v, c) {
    const W = 300, H = 200, f = c.field, m = c.metal;
    const shape = v.a % 2 ? [[0, 0], [W, H * 0.24], [W * 0.78, H / 2], [W, H * 0.76], [0, H]] : [[0, 0], [W, H / 2], [0, H]];
    const inner = v.a % 2 ? [[5, 6], [W - 14, H * 0.255], [W * 0.78 - 6, H / 2], [W - 14, H * 0.745], [5, H - 6]] : [[5, 8], [W - 18, H / 2], [5, H - 8]];
    const L = [{ fill: f, polys: [rect(0, 0, W, H)], clip: true }];
    const style = (v.b >> 2) % 3;
    if (style === 0) L.push({ fill: m, polys: [rect(0, 0, W * 0.2, H)], clip: true });
    // Style 1: an edge of the metal along the whole outline (the field is the shape drawn smaller towards the hoist).
    // (A band along the pennant with the figure on a disc at the hoist was dropped: it read as a key.)
    if (style === 1) {
      const ox = W * 0.3, oy = H / 2, k = 0.8;
      L.push({ fill: m, polys: [rect(0, 0, W, H)], clip: true });
      L.push({ fill: f, polys: [shape.map(([x, y]) => [ox + (x - ox) * k + 6, oy + (y - oy) * k])], clip: true });
    }
    const fig = pick(['roundel', 'annulet', 'lozenge', 'square', 'lozenge_pair'], v.b);
    L.push({ fill: m, polys: FIGURES[fig](W * (style === 0 ? 0.38 : 0.3), H / 2, style === 1 ? 80 : 92), clip: true });
    return { W, H, layers: L, clip: inner, outline: shape,
      what: (v.a % 2 ? 'pennone a coda di rondine' : 'pennone triangolare') + (style === 0 ? ', banda all\'asta' : style === 1 ? ', orlo' : '') + ', con ' + FIGURE_IT[fig] };
  },
  seal_square(v, c) {
    const W = 240, H = 240, k = c.ink, L = [];
    L.push({ fill: k, polys: [rect(0, 0, W, H), rect(16, 16, W - 32, H - 32).reverse()] });
    L.push({ fill: k, polys: [rect(26, 26, W - 52, H - 52), rect(31, 31, W - 62, H - 62).reverse()] });
    // An ordered geometric pattern inside the double frame (never random blocks, which read as pixel art, and never a
    // script): nested squares, a lattice of lozenges, squares in a quincunx, a lozenge in a square, or bands.
    const c0 = W / 2, pattern = v.a % 5;
    const P_IT = ['tre quadrati concentrici', 'un reticolo di losanghe', 'cinque quadrati a quinconce', 'una losanga entro un quadrato', 'due losanghe concentriche'];
    if (pattern === 0) L.push({ fill: k, polys: [rect(52, 52, 136, 136), rect(66, 66, 108, 108).reverse(), rect(84, 84, 72, 72), rect(98, 98, 44, 44).reverse(), rect(110, 110, 20, 20)] });
    if (pattern === 1) {
      const cells = [];
      for (let r = 0; r < 4; r++) for (let q = 0; q < 4; q++) if ((r + q) % 2 === 0) cells.push(lozenge(60 + q * 40, 60 + r * 40, 30, 30));
      L.push({ fill: k, polys: cells });
    }
    if (pattern === 2) L.push({ fill: k, polys: [[60, 60], [144, 60], [60, 144], [144, 144], [102, 102]].map(([x, y]) => rect(x, y, 36, 36)) });
    if (pattern === 3) L.push({ fill: k, polys: [rect(56, 56, 128, 128), rect(68, 68, 104, 104).reverse(), lozenge(c0, c0, 84, 84)] });
    // (Four bands were dropped: inside the frame they read as the "menu" icon of an interface.)
    if (pattern === 4) L.push({ fill: k, polys: [lozenge(c0, c0, 150, 150), lozenge(c0, c0, 122, 122).reverse(), lozenge(c0, c0, 84, 84), lozenge(c0, c0, 56, 56).reverse()] });
    return { W, H, layers: L, clip: null, outline: null, what: `${P_IT[pattern]} entro una doppia cornice` };
  },
  seal_round(v, c) {
    const W = 240, H = 240, k = c.ink, cx = 120, cy = 120;
    const fig = pick(['lozenge', 'roundel', 'square', 'four_lozenges', 'mullet'], v.b);
    const dots = 8 + (v.a % 4) * 2;
    return { W, H, layers: [{ fill: k, polys: ring(cx, cy, 104, 118) }, { fill: k, polys: ring(cx, cy, 70, 76) },
      { fill: k, polys: Array.from({ length: dots }, (_, i) => circle(cx + 90 * Math.cos(2 * Math.PI * i / dots), cy + 90 * Math.sin(2 * Math.PI * i / dots), 6, 16)) },
      { fill: k, polys: FIGURES[fig](cx, cy, 110) }], clip: null, outline: null, what: `${FIGURE_IT[fig]} entro un anello di ${dots} punti` };
  },
  mon(v, c) {
    const W = 240, H = 240, k = c.ink, cx = 120, cy = 120, n = 3 + (v.a % 6);
    const petal = pick(['lozenge', 'roundel'], v.b);
    const polys = Array.from({ length: n }, (_, i) => {
      const a = -Math.PI / 2 + 2 * Math.PI * i / n, px = cx + 52 * Math.cos(a), py = cy + 52 * Math.sin(a);
      if (petal === 'roundel') return circle(px, py, 30 - n, 32);
      const w = 30, h = 60;
      return lozenge(0, 0, w, h).map(([x, y]) => [px + x * Math.cos(a + Math.PI / 2) - y * Math.sin(a + Math.PI / 2), py + x * Math.sin(a + Math.PI / 2) + y * Math.cos(a + Math.PI / 2)]);
    });
    return { W, H, layers: [{ fill: k, polys: ring(cx, cy, 100, 116) }, { fill: k, polys }, { fill: k, polys: [circle(cx, cy, 12)] }], clip: null, outline: null,
      what: `${n} ${petal === 'roundel' ? 'tondi' : 'losanghe'} disposti in cerchio, entro un anello` };
  },
  tamga(v, c) {
    const W = 240, H = 240, k = c.ink, t = 24, polys = [], parts = [];
    const base = (v.a % 5);
    polys.push(stroke([120, 40], [120, 200], t)); parts.push('un tratto verticale');
    if (base === 0) { polys.push(stroke([120, 70], [70, 30], t), stroke([120, 70], [170, 30], t)); parts.push('una forca in alto'); }
    if (base === 1) { polys.push(ring(120, 46, 14, 32)); parts.push('un anello in alto'); }
    if (base === 2) { polys.push(stroke([70, 52], [170, 52], t)); parts.push('una traversa in alto'); }
    // (A point at the top was dropped: on the stem it read as an "up" arrow.)
    if (base === 3) {
      const arc = Array.from({ length: 9 }, (_, i) => [120 + 44 * Math.cos(Math.PI + i * Math.PI / 8), 84 + 44 * Math.sin(Math.PI + i * Math.PI / 8)]);
      for (let i = 0; i + 1 < arc.length; i++) polys.push(stroke(arc[i], arc[i + 1], t));
      parts.push('un ferro di cavallo in alto');
    }
    if (base === 4) { polys.push(stroke([120, 52], [176, 52], t), stroke([176, 52], [176, 30], t)); parts.push('un braccio piegato in alto'); }
    // The horseshoe with a ring at the foot would be an anchor turned over, itself a symbol: that pair takes a foot instead.
    const lower = base === 3 && v.b % 6 === 3 ? 4 : v.b % 6;
    if (lower === 0) { polys.push(stroke([80, 150], [160, 150], t)); parts.push('una traversa'); }
    if (lower === 1) { polys.push(stroke([120, 196], [74, 168], t), stroke([120, 196], [166, 168], t)); parts.push('una forca rovesciata in basso'); }
    if (lower === 2) { polys.push(stroke([120, 130], [178, 130], t), stroke([178, 130], [178, 176], t)); parts.push('un uncino'); }
    if (lower === 3) { polys.push(ring(120, 200, 10, 26)); parts.push('un anello in basso'); }
    if (lower === 4) { polys.push(stroke([120, 200], [176, 200], t)); parts.push('un piede'); }
    if (lower === 5) { polys.push(stroke([120, 130], [70, 170], t)); parts.push('un ramo obliquo'); }
    const side = (v.b >> 3) % 3;
    if (side === 1) { polys.push(stroke([62, 96], [62, 156], t)); parts.push('un tratto a sinistra'); }
    if (side === 2) { polys.push(stroke([186, 96], [186, 156], t)); parts.push('un tratto a destra'); }
    // Round ends and joints, as a mark cut or stamped (square ends made the strokes look broken at small size). Each
    // stroke's ends get a disc; the rings are left as they are.
    const isShape = p => Array.isArray(p[0][0]);  // a ring: [outer, hole], filled even-odd as one
    const caps = polys.filter(p => !isShape(p)).flatMap(p => [circle((p[0][0] + p[3][0]) / 2, (p[0][1] + p[3][1]) / 2, t / 2, 20),
      circle((p[1][0] + p[2][0]) / 2, (p[1][1] + p[2][1]) / 2, t / 2, 20)]);
    // Union, not even-odd: every piece is painted on its own layer, so overlaps stay filled.
    return { W, H, layers: [...polys.map(p => ({ fill: k, polys: isShape(p) ? p : [p] })), ...caps.map(p => ({ fill: k, polys: [p] }))], clip: null, outline: null, what: parts.join(', ') };
  },
  standard(v, c) {
    const W = 200, H = 280, f = c.field, m = c.metal;
    const fig = pick(['lozenge', 'roundel', 'annulet', 'square', 'four_lozenges', 'lozenge_pair', 'three_roundels'], v.b);
    const border = v.a % 2;
    const L = [{ fill: OUTLINE, polys: [rect(94, 150, 12, 130)] }, { fill: OUTLINE, polys: [rect(12, 6, 176, 176)] }, { fill: f, polys: [rect(18, 12, 164, 164)] }];
    if (border) L.push({ fill: m, polys: [rect(18, 12, 164, 164), rect(36, 30, 128, 128).reverse()] });
    L.push({ fill: m, polys: FIGURES[fig](100, 94, border ? 96 : 120) });
    return { W, H, layers: L, clip: null, outline: null, what: `pannello quadrato su asta${border ? ' con bordo' : ''}, con ${FIGURE_IT[fig]}` };
  },
  roundel(v, c) {
    const W = 240, H = 240, f = c.field, m = c.metal, cx = 120, cy = 120;
    const fig = pick(['lozenge', 'roundel', 'annulet', 'square', 'lozenge_pair', 'three_roundels', 'four_lozenges', 'mullet'], v.b);
    // Plain disc in the state's colour with the figure in the metal, or the same counterchanged (a metal disc, the figure
    // and the rim in the colour); with or without an inner ring. (A disc split in half was dropped: with a dot in the middle
    // it looked like a toy ball.)
    const inner = v.a % 2, counter = (v.a >> 1) % 2;
    const ground = counter ? m : f, figure = counter ? f : m;
    const L = [{ fill: OUTLINE, polys: [circle(cx, cy, 118)] }, { fill: counter ? f : m, polys: [circle(cx, cy, 113)] }, { fill: ground, polys: [circle(cx, cy, 99)] }];
    if (inner) L.push({ fill: figure, polys: ring(cx, cy, 80, 86) });
    L.push({ fill: figure, polys: FIGURES[fig](cx, cy, inner ? 110 : 130), clip: true });
    return { W, H, layers: L, clip: circle(cx, cy, 99), outline: null,
      what: `disco ${counter ? 'di metallo' : 'del colore dello Stato'}${inner ? ' con anello interno' : ''} entro un orlo, con ${FIGURE_IT[fig]}` };
  },
};

// --- rendering ---------------------------------------------------------------------------------------------------------
function renderSpec(form) {
  const { W, H } = form, acc = new Float32Array(W * H * 4);
  const paint = (cov, fill, alphaOf) => {
    for (let i = 0; i < W * H; i++) {
      const a = alphaOf(i);
      if (a <= 0) continue;
      for (let c = 0; c < 3; c++) acc[i * 4 + c] = acc[i * 4 + c] * (1 - a) + fill[c] * a;
      acc[i * 4 + 3] = acc[i * 4 + 3] * (1 - a) + a;
    }
  };
  const clip = form.clip ? coverage([form.clip], W, H) : null;
  if (form.outline) { const o = coverage([form.outline], W, H); paint(o, OUTLINE, i => o[i] / 16); }
  for (const l of form.layers) {
    const cov = coverage(l.polys, W, H);
    paint(cov, l.fill, i => (cov[i] / 16) * (l.clip && clip ? clip[i] / 16 : 1));
  }
  const px = Buffer.alloc(W * H * 4);
  for (let i = 0; i < W * H; i++) {
    const a = acc[i * 4 + 3];
    px[i * 4 + 3] = Math.round(a * 255);
    for (let c = 0; c < 3; c++) px[i * 4 + c] = a > 0 ? Math.round(acc[i * 4 + c] / a) : 0;
  }
  return px;
}
const hex = c => '#' + c.map(x => x.toString(16).padStart(2, '0')).join('');
const pathOf = polys => polys.map(p => 'M' + p.map(([x, y]) => `${+x.toFixed(2)},${+y.toFixed(2)}`).join('L') + 'Z').join('');
function svgOf(form, spec) {
  const defs = form.clip ? `<defs><clipPath id="field"><path d="${pathOf([form.clip])}"/></clipPath></defs>\n  ` : '';
  const outline = form.outline ? `<path fill="${hex(OUTLINE)}" d="${pathOf([form.outline])}"/>\n  ` : '';
  const layers = form.layers.map(l => `<path fill="${hex(l.fill)}" fill-rule="evenodd"${l.clip && form.clip ? ' clip-path="url(#field)"' : ''} d="${pathOf(l.polys)}"/>`).join('\n  ');
  return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${form.W} ${form.H}" width="${form.W}" height="${form.H}">
  <!-- AETERNUM, EMBLEMA ORIGINALE (non storico) per ${spec.entity}: ${spec.tradition_name}, ${spec.what}. Regole in scripts/heraldry/originals.js; nessun generatore di immagini, nessun simbolo storico ripreso. -->
  ${defs}${outline}${layers}
</svg>
`;
}
// A 32×32 thumbnail on the parchment plate, for the distinctness check (what a player sees small).
function thumb(px, W, H) {
  const T = 32, out = new Float32Array(T * T * 3);
  for (let ty = 0; ty < T; ty++) for (let tx = 0; tx < T; tx++) {
    let r = 0, g = 0, b = 0, n = 0;
    for (let y = Math.floor(ty * H / T); y < Math.floor((ty + 1) * H / T); y++) for (let x = Math.floor(tx * W / T); x < Math.floor((tx + 1) * W / T); x++) {
      const i = (y * W + x) * 4, a = px[i + 3] / 255;
      r += px[i] * a + PLATE[0] * (1 - a); g += px[i + 1] * a + PLATE[1] * (1 - a); b += px[i + 2] * a + PLATE[2] * (1 - a); n++;
    }
    out.set([r / n, g / n, b / n], (ty * T + tx) * 3);
  }
  return out;
}
const distance = (a, b) => { let s = 0; for (let i = 0; i < a.length; i++) s += Math.abs(a[i] - b[i]); return s / a.length; };
const MIN_DISTANCE = 5;   // mean difference per channel (0..255) under which two thumbnails are almost the same image
const MIN_HUE = 40;       // degrees: the same design in two hues closer than this is one emblem for the eye
const hueDistance = (a, b) => Math.min(Math.abs(a - b), 360 - Math.abs(a - b));

// --- the specs ---------------------------------------------------------------------------------------------------------
const fnv = s => { let h = 0x811c9dc5; for (const ch of Buffer.from(s, 'utf8')) h = Math.imul(h ^ ch, 0x01000193) >>> 0; return h; };
// The nations of the campaign without a historical symbol. build.js passes them (it knows which accepted images survived
// its checks); alone, this script reads the registry and ignores the originals already in it.
function nationsWithoutSymbol(ids) {
  const campaign = JSON.parse(fs.readFileSync(path.join(root, 'data/campaigns/world_1444/campaign.json'), 'utf8')).nations;
  if (!ids) {
    const registry = JSON.parse(fs.readFileSync(path.join(root, 'data/heraldry/heraldry.json'), 'utf8'));
    const historical = new Set(Object.values(registry.records).flat()
      .filter(r => (r.symbols || []).some(s => s.source?.found_via !== 'aeternum_original')).map(r => r.entity));
    ids = campaign.map(n => n.entity).filter(e => !historical.has(e));
  }
  const want = new Set(ids);
  return campaign.filter(n => want.has(n.entity)).sort((a, b) => a.entity.localeCompare(b.entity));
}

let cache = null, cacheKey = '';
function allSpecs(ids) {
  const key = ids ? [...ids].sort().join(',') : '(registry)';
  if (cache && cacheKey === key) return cache;
  cacheKey = key;
  const made = [], specs = new Map();
  for (const n of nationsWithoutSymbol(ids)) {
    const trad = traditionOf(n), T = TRADITIONS[trad];
    const field = strong(n.color);
    // Two emblems are too alike when they have the same design (form, layout, figure, metal) in hues closer than
    // MIN_HUE degrees, or when their thumbnails are almost the same. The first variant that is neither is kept.
    const hue = hsl(n.color)[0];
    let seed = fnv(n.entity), chosen = null;
    for (let attempt = 0; attempt < 64; attempt++) {
      const v = { a: seed % 97, b: (seed >>> 8) % 89, seed };
      const metal = ((seed >>> 16) & 1) ? 'or' : 'argent';
      const form = FORMS[T.form || trad](v, { field, metal: METAL[metal], ink: ink(n.color) });
      const single = ['seal_square', 'seal_round', 'mon', 'tamga'].includes(trad);
      const sig = `${trad}|${form.what}|${single ? '' : metal}`;
      const px = renderSpec(form), th = thumb(px, form.W, form.H);
      const near = made.reduce((best, o) => { const d = distance(th, o.th); return d < best.d ? { d, id: o.id } : best; }, { d: Infinity, id: '' });
      const twin = made.find(o => o.sig === sig && hueDistance(o.hue, hue) < MIN_HUE);
      chosen = { form, px, th, metal, attempt, near, sig, twin: twin ? twin.id : '' };
      if (!twin && near.d >= MIN_DISTANCE) break;
      seed = (Math.imul(seed, 2654435761) + 0x9e3779b9) >>> 0;
    }
    made.push({ id: n.entity, th: chosen.th, sig: chosen.sig, hue });
    const single = ['seal_square', 'seal_round', 'mon', 'tamga'].includes(trad);
    const colour = `il colore dello Stato sulla mappa (${hueName(n.color)}, ${n.color}), rafforzato in ${hex(single ? ink(n.color) : field)}`;
    specs.set(n.entity, {
      entity: n.entity, tag: n.tag, name: n.name, tradition: trad, tradition_name: T.name, kind: T.kind, insignia: T.insignia,
      what: chosen.form.what, metal: single ? '' : chosen.metal, colours: single ? [hex(ink(n.color))] : [hex(field), hex(METAL[chosen.metal])],
      width: chosen.form.W, height: chosen.form.H, attempt: chosen.attempt, nearest: chosen.near.id, nearest_distance: +chosen.near.d.toFixed(1), design_twin: chosen.twin,
      concept: `Emblema originale AETERNUM, non storico. Forma: ${T.name}, perché ${T.why}. Colori: ${colour}` +
        (single ? ', come inchiostro sulla piastrina di pergamena' : ` e ${chosen.metal === 'or' ? 'oro' : 'argento'}`) +
        `. Figura: ${chosen.form.what}, scelta solo per riconoscere lo Stato e distinguerlo dagli altri. Nessun elemento è ripreso da un simbolo storico.`,
      cultural_references: `tradizione dei simboli: ${T.why}; tipo politico «${n.type}», area «${n.region}», religione registrata «${(n.religions || [])[0] || 'non indicata'}»`,
      _form: chosen.form, _px: chosen.px,
    });
  }
  cache = specs;
  return specs;
}

function draw(entity, ids) {
  const s = allSpecs(ids).get(entity);
  if (!s) throw new Error('no original emblem for ' + entity + ' (it has a historical symbol, or is not a nation of the campaign)');
  return { png: png(s._px, s.width, s.height), svg: svgOf(s._form, s), width: s.width, height: s.height, spec: s };
}
const publicSpec = s => Object.fromEntries(Object.entries(s).filter(([k]) => !k.startsWith('_')));

module.exports = { draw, allSpecs, publicSpec, TRADITIONS, traditionOf, MIN_DISTANCE };

if (require.main === module) {
  const args = process.argv.slice(2);
  if (args[0] === '--list') { console.log(JSON.stringify([...allSpecs().values()].map(publicSpec), null, 1)); process.exit(0); }
  if (args[0] === '--check') {
    const specs = [...allSpecs().values()];
    const problems = [];
    for (const s of specs) {
      if (s.nearest_distance < MIN_DISTANCE && s.nearest) problems.push(`${s.entity}: almost the same image as ${s.nearest} (${s.nearest_distance})`);
      if (s.design_twin) problems.push(`${s.entity}: the same design as ${s.design_twin} in a close hue`);
    }
    // Determinism: a second, fresh computation gives byte-identical images.
    cache = null;
    const second = allSpecs();
    for (const s of specs) if (!png(second.get(s.entity)._px, s.width, s.height).equals(png(s._px, s.width, s.height))) problems.push(`${s.entity}: not deterministic`);
    const by = specs.reduce((m, s) => (m[s.tradition] = (m[s.tradition] || 0) + 1, m), {});
    console.log(`${specs.length} original emblems; forms: ${JSON.stringify(by)}; nearest pair ${Math.min(...specs.map(s => s.nearest_distance)).toFixed(1)} (minimum ${MIN_DISTANCE})`);
    for (const p of problems) console.log('problem: ' + p);
    process.exit(problems.length ? 1 : 0);
  }
  if (args[0] === '--sheet') {
    // All the originals on the parchment plate, 8 per row, 150×150 cells, with no text (the HTML review page names them).
    const specs = [...allSpecs().values()], per = 10, cell = 150, rows = Math.ceil(specs.length / per);
    const W = per * cell, H = rows * cell, px = Buffer.alloc(W * H * 4);
    for (let i = 0; i < W * H; i++) px.set([28, 32, 28, 255], i * 4);
    specs.forEach((s, k) => {
      const ox = (k % per) * cell, oy = Math.floor(k / per) * cell, scale = Math.min(130 / s.width, 130 / s.height);
      for (let y = 0; y < cell - 6; y++) for (let x = 0; x < cell - 6; x++) px.set([...PLATE, 255], ((oy + 3 + y) * W + ox + 3 + x) * 4);
      const dw = Math.round(s.width * scale), dh = Math.round(s.height * scale), dx = ox + (cell - dw) / 2 | 0, dy = oy + (cell - dh) / 2 | 0;
      for (let y = 0; y < dh; y++) for (let x = 0; x < dw; x++) {
        const sx = Math.min(s.width - 1, Math.floor(x / scale)), sy = Math.min(s.height - 1, Math.floor(y / scale)), si = (sy * s.width + sx) * 4, a = s._px[si + 3] / 255;
        const di = ((dy + y) * W + dx + x) * 4;
        for (let c = 0; c < 3; c++) px[di + c] = Math.round(s._px[si + c] * a + px[di + c] * (1 - a));
      }
    });
    fs.writeFileSync(args[1], png(px, W, H));
    console.log(`${specs.length} emblems -> ${args[1]} (${W}×${H}); order: ${specs.map(s => s.entity).join(' ')}`);
    process.exit(0);
  }
  const [entity, out, outSvg] = args;
  const r = draw(entity);
  fs.writeFileSync(out, r.png);
  if (outSvg) fs.writeFileSync(outSvg, r.svg);
  console.log(`${entity}: ${r.spec.tradition_name}, ${r.spec.what} -> ${out}`);
}
