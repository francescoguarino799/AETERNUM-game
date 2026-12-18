#!/usr/bin/env node
// Heraldry, phase 2.12.2 (docs/reports/gui/PHASE_2_12_2_HERALDRY_AUDIT.md): one record sheet per nation of the 1444
// campaign, from what the other tools measured and decided: the symbol the game shows (or the provisional mark), its
// type and role, its source, documentary class, visual quality, historical coherence, duplication, the decision and why.
// It decides nothing new: the classes come from review_inventory.js, the measures from image_quality.js, what looking
// at the images showed from data/heraldry/visual_audit.json.
//
//   node scripts/heraldry/heraldry_audit.js [root] [--out=dir]
//
// Writes data/heraldry/heraldry_audit.{json,md}; with --out, the gallery (gallery.html, by region) and a preview of the
// provisional mark of each nation without a symbol (the same pattern as game::provisional_mark).
'use strict';
const fs = require('fs');
const path = require('path');
const { png } = require('./design.js');

const argv = process.argv.slice(2);
const root = path.resolve(argv.find(a => !a.startsWith('--')) || path.resolve(__dirname, '..', '..'));
const outDir = (argv.find(a => a.startsWith('--out=')) || '').slice(6);
const read = rel => JSON.parse(fs.readFileSync(path.join(root, rel), 'utf8'));

const inventory = read('data/heraldry/review_inventory.json').nations;
const quality = new Map(read('data/heraldry/image_quality.json').images.map(q => [q.file, q]));
const visual = read('data/heraldry/visual_audit.json').images;
const registry = new Map(read('data/heraldry/heraldry.json').records.map(r => [r.entity, r]));
const campaign = read('data/campaigns/world_1444/campaign.json');
const colour = new Map(campaign.nations.map(n => [n.tag, n.color]));
for (const f of Object.keys(visual)) if (!fs.existsSync(path.join(root, f))) throw new Error('visual_audit.json names a file that does not exist: ' + f);

const INSIGNIA_IT = {
  arms: 'stemma', seal: 'sigillo', emblem: 'emblema', state_flag: 'bandiera dello Stato', communal_flag: 'insegna del Comune', royal_banner: 'stendardo del sovrano',
  dynastic_banner: 'insegna della casa regnante', battle_banner: 'insegna di battaglia', war_flag: 'bandiera di guerra', chart_flag: 'bandiera delle carte nautiche',
  ecclesiastical_banner: 'insegna ecclesiastica', pennant: 'pennone', trade_flag: 'bandiera commerciale', reconstructed_flag: 'bandiera ricostruita',
};
const ROLE_IT = { state: 'Stato', dynastic: 'dinastia', ruler: 'sovrano', military: 'esercito', city: 'città' };
const DESIGN_IT = { historical: 'documento d\'epoca', historical_reconstruction: 'disegno moderno da fonti', ai_original: 'disegno originale (non storico)', ai_reconstruction: 'immagine generata con AI da una blasonatura documentata', provisional: 'provvisorio' };
const COHERENCE = { A: 'alta', B: 'alta', C: 'media', D: 'bassa' };
const DECISION_IT = { keep: 'conservare', correct: 'correggere', redraw: 'ridisegnare', replace: 'sostituire', research: 'da ricercare' };

// Visual quality by the measures: low when the image is tiny or a thin strip, medium when a wide transparent margin or
// an extreme shape makes it small in its slot; what looking at it showed (visual_audit.json) prevails.
function measuredQuality(q) {
  if (!q) return ['bassa', 'immagine non misurata'];
  const minSide = Math.min(q.width, q.height);
  if (minSide < 100 || q.aspect > 4 || q.aspect < 0.25) return ['bassa', `${q.width}×${q.height} px, proporzione ${q.aspect}`];
  if (minSide < 200 || q.aspect > 2.3 || q.aspect < 0.55 || q.issues.some(i => i.startsWith('margine'))) return ['media', `${q.width}×${q.height} px, proporzione ${q.aspect}`];
  return ['alta', `${q.width}×${q.height} px`];
}

// The groups of the gallery (a nation of 20 provinces or more is also among the great powers).
const provinces = {};
for (const p of Object.values(campaign.provinces || {})) if (p.owner) provinces[p.owner] = (provinces[p.owner] || 0) + 1;
const AREA = r => {
  const [c, s] = r.split('/');
  if (s === 'italia') return 'Italia';
  if (['iberia', 'francia', 'isole_britanniche', 'impero', 'paesi_bassi', 'scandinavia'].includes(s)) return 'Europa occidentale e centrale';
  if (['europa_centrale', 'baltico', 'europa_orientale'].includes(s)) return 'Europa orientale';
  if (s === 'balcani') return 'Balcani';
  if (['anatolia_levante', 'iran_asia_centrale', 'caucaso'].includes(s)) return 'Medio Oriente, Anatolia e Caucaso';
  if (['maghreb', 'egitto_nubia'].includes(s)) return 'Nord Africa';
  if (c === 'africa') return 'Africa subsahariana';
  if (c === 'asia') return 'Asia';
  if (['north_america', 'mesoamerica', 'south_america'].includes(c)) return 'Americhe';
  return 'Oceania';
};
const AREAS = ['Grandi potenze', 'Europa occidentale e centrale', 'Italia', 'Europa orientale', 'Balcani', 'Medio Oriente, Anatolia e Caucaso', 'Nord Africa', 'Africa subsahariana', 'Asia', 'Americhe', 'Oceania'];
// Why a nation without a symbol keeps the provisional mark instead of an original design (PHASE_2_12_2_DESIGN_RULES.md).
const WHY_PROVISIONAL = r => r.startsWith('europe')
  ? 'nessuna arma documentata trovata (o non in un solo scudo): un disegno originale darebbe allo Stato un\'identità araldica che le fonti non attestano'
  : 'la tradizione politica non usava l\'araldica europea e non è documentato un emblema dello Stato: un disegno originale sarebbe un\'invenzione o uno stereotipo';

const sheets = [], images = [];
for (const n of inventory) {
  const rec = registry.get(n.entity);
  const s = n.symbols[0];
  const sym = s ? rec.symbols.find(x => x.file === s.file) : null;
  const area = AREA(n.region);
  if (!s) {
    sheets.push({ id: n.entity, tag: n.tag, nome: n.name, regione: n.region, area, grande_potenza: (provinces[n.tag] || 0) >= 20,
      stemma_attuale: 'nessuno: insegna provvisoria (colore della mappa in cornice tratteggiata)', tipologia: 'provvisoria', fonte: n.missing.reason,
      classe_storica: '—', qualita_visiva: 'non applicabile', coerenza_storica: 'non verificabile', duplicazione: 'assente', design: 'provvisorio (non è un asset)',
      decisione: 'insegna provvisoria', motivazione: WHY_PROVISIONAL(n.region), revisione_umana: '—' });
    continue;
  }
  for (const x of n.symbols) {
    const q = quality.get(x.file);
    const v = visual[x.file];
    const [mq, mwhy] = measuredQuality(q);
    images.push({ id: n.entity, file: x.file, quality: v ? { high: 'alta', medium: 'media', low: 'bassa' }[v.quality] : mq, why: v ? v.note : mwhy,
      decision: v ? DECISION_IT[v.decision] : 'conservare', decision_why: v ? v.why : 'fonte e licenza documentate; nessun difetto visivo', design: DESIGN_IT[x.design_type] || x.design_type });
  }
  const img = images.filter(i => i.file === s.file)[0];
  const src = s.from_figma ? `Figma AI, «AETERNUM — HERALDRY STUDIO», ${s.figma.frame} (${s.figma.file}?node-id=${s.figma.node.replace(':', '-')}); blasonatura da: ${(sym.historical_sources.find(h => h.type === 'secondary') || sym.historical_sources[0] || {}).citation || '—'}` : s.from_archive ? `${s.institution}, ${s.shelfmark}` : s.from_project ? `disegno del progetto (${sym.source.design_file}); blasonatura da: ${(sym.historical_sources[0] || {}).citation || '—'}` : s.commons_title;
  const correct = n.symbols.some(x => visual[x.file] && visual[x.file].decision !== 'keep');
  sheets.push({ id: n.entity, tag: n.tag, nome: n.name, regione: n.region, area, grande_potenza: (provinces[n.tag] || 0) >= 20,
    stemma_attuale: s.file, tipologia: `${INSIGNIA_IT[s.insignia] || s.kind} — ${ROLE_IT[s.role] || s.role}`, fonte: src,
    classe_storica: s.class, qualita_visiva: img.quality, coerenza_storica: COHERENCE[s.class] || 'non verificabile',
    duplicazione: s.same_image_as.length ? 'presente, motivata: stessa immagine di ' + s.same_image_as.join(', ') : 'assente', design: DESIGN_IT[s.design_type] || s.design_type,
    decisione: img.decision, motivazione: img.decision_why + (correct && img.decision === 'conservare' ? '; un altro simbolo della nazione ha una correzione' : ''),
    revisione_umana: s.human_review.status, altri_simboli: n.symbols.length - 1 });
}

const count = (k, v) => sheets.filter(x => x[k] === v).length;
const summary = {
  generated_by: 'scripts/heraldry/heraldry_audit.js (phase 2.12.2)', nazioni: sheets.length,
  con_simbolo: sheets.filter(x => x.tipologia !== 'provvisoria').length, con_insegna_provvisoria: count('tipologia', 'provvisoria'),
  immagini: images.length,
  design: Object.fromEntries(Object.values(DESIGN_IT).map(d => [d, images.filter(i => i.design === d).length])),
  qualita: { alta: images.filter(i => i.quality === 'alta').length, media: images.filter(i => i.quality === 'media').length, bassa: images.filter(i => i.quality === 'bassa').length },
  decisioni: Object.fromEntries(Object.values(DECISION_IT).map(d => [d, images.filter(i => i.decision === d).length])),
  // Images of the campaign's nations that repeat another one's (the same bytes), each pair motivated in visual_audit.json.
  duplicati: (() => { const sha = images.map(i => registry.get(i.id).symbols.find(x => x.file === i.file).sha256); return sha.length - new Set(sha).size; })(),
};
fs.writeFileSync(path.join(root, 'data/heraldry/heraldry_audit.json'), JSON.stringify({ summary, nations: sheets, images }, null, 1) + '\n');
const md = ['# Audit araldico per nazione', '', 'Generato da \x60scripts/heraldry/heraldry_audit.js\x60 (fase 2.12.2): non modificare a mano.', '',
  `Nazioni ${summary.nazioni}: con simbolo ${summary.con_simbolo}, con l'insegna provvisoria ${summary.con_insegna_provvisoria}. Immagini ${summary.immagini}.`, '',
  '| Sigla | Nome | Stemma attuale | Tipologia | Fonte | Classe | Qualità | Coerenza | Duplicazione | Origine | Decisione | Motivazione |', '|---|---|---|---|---|---|---|---|---|---|---|---|',
  ...sheets.map(x => '| ' + [x.tag, x.nome, x.stemma_attuale.replace('assets/heraldry/', ''), x.tipologia, x.fonte, x.classe_storica, x.qualita_visiva, x.coerenza_storica, x.duplicazione, x.design, x.decisione, x.motivazione]
    .map(v => String(v).replace(/\|/g, '/')).join(' | ') + ' |')];
fs.writeFileSync(path.join(root, 'data/heraldry/heraldry_audit.md'), md.join('\n') + '\n');

if (outDir) {
  const out = path.resolve(root, outDir);
  fs.mkdirSync(path.join(out, 'provisional'), { recursive: true });
  // The provisional mark, as game::provisional_mark draws it (48×32, border max(2, h/10), dashes max(3, h/8)).
  const LIGHT = [236, 226, 200], DARK = [38, 34, 28];
  const mark = hex => {
    const c = [1, 3, 5].map(i => parseInt(hex.slice(i, i + 2), 16)), w = 48, h = 32, border = 3, dash = 4, px = Buffer.alloc(w * h * 4);
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const edge = x < border || y < border || x >= w - border || y >= h - border;
      const along = (y < border || y >= h - border) ? x : y;
      const k = edge ? (Math.floor(along / dash) % 2 === 0 ? LIGHT : DARK) : c;
      px.set([...k, 255], (y * w + x) * 4);
    }
    return png(px, w, h);
  };
  const esc = v => String(v ?? '').replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
  const rel = f => path.relative(out, path.join(root, f)).split(path.sep).join('/');
  const card = x => {
    let img;
    if (x.tipologia === 'provvisoria') {
      fs.writeFileSync(path.join(out, 'provisional', x.tag + '.png'), mark(colour.get(x.tag) || '#808080'));
      img = `<img class="mark" src="provisional/${x.tag}.png" alt="insegna provvisoria">`;
    } else img = `<img src="${rel(x.stemma_attuale)}" alt="">`;
    const ai = x.design === DESIGN_IT.ai_original ? '<span class="ai">disegno originale, non storico</span>' : x.fonte.startsWith('Figma AI') ? '<span class="ai">disegnato con l\'AI di Figma da una blasonatura documentata</span>' : '';
    return `<figure class="q-${x.qualita_visiva} ${x.tipologia === 'provvisoria' ? 'prov' : 'c' + x.classe_storica}"><div class="pic">${img}</div><figcaption><b>${esc(x.nome)}</b>` +
      `<span>${x.tag} · ${esc(x.tipologia)}</span><span>${esc(x.design)}${ai}</span><span>classe ${esc(x.classe_storica)} · coerenza ${esc(x.coerenza_storica)} · qualità ${esc(x.qualita_visiva)}</span>` +
      `<span class="src">${esc(x.fonte)}</span><span>decisione: ${esc(x.decisione)} — ${esc(x.motivazione)}</span><span>revisione umana: ${esc(x.revisione_umana)}</span></figcaption></figure>`;
  };
  let body = '';
  for (const a of AREAS) {
    const list = sheets.filter(x => (a === 'Grandi potenze' ? x.grande_potenza : x.area === a)).sort((p, q) => (p.tipologia === 'provvisoria') - (q.tipologia === 'provvisoria') || p.nome.localeCompare(q.nome));
    if (!list.length) continue;
    body += `<h2 id="${esc(a)}">${esc(a)} (${list.length}; con simbolo ${list.filter(x => x.tipologia !== 'provvisoria').length})</h2><div class="grid">${list.map(card).join('')}</div>`;
  }
  fs.writeFileSync(path.join(out, 'gallery.html'), `<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Galleria araldica</title>
<style>body{font:13px/1.4 system-ui;background:#18251F;color:#D8C9A8;margin:24px;max-width:1500px}.grid{display:flex;flex-wrap:wrap;gap:8px}
figure{width:220px;margin:0;background:#292725;padding:8px;border-top:4px solid #555}.pic{height:110px;display:flex;align-items:center;justify-content:center;background:#ECE2C8}
.pic img{max-width:200px;max-height:100px}.pic img.mark{width:72px;height:48px;image-rendering:pixelated}figcaption span{display:block;font-size:11px;margin-top:2px}.src{opacity:.75;word-break:break-word}
.cA{border-color:#6c9}.cB{border-color:#A58A58}.cC{border-color:#c96}.cD{border-color:#c55}.prov{border-color:#888}.q-bassa .pic{outline:2px dashed #c55}.ai{color:#9fc3e6;display:block}
a{color:#C9A869}</style><h1>Galleria araldica — fase 2.12.2</h1>
<p>${summary.nazioni} nazioni: ${summary.con_simbolo} con un simbolo, ${summary.con_insegna_provvisoria} con l'insegna provvisoria (colore della mappa in cornice tratteggiata, disegnata dal gioco; qui un'anteprima). Origine delle immagini: ${esc(JSON.stringify(summary.design))}. Bordo superiore: classe documentaria (verde A, bruno B, arancio C, rosso D, grigio provvisoria); tratteggio rosso: qualità visiva bassa. Fondo chiaro come la piastrina del gioco.</p>
<p>${AREAS.map(a => `<a href="#${esc(a)}">${esc(a)}</a>`).join(' · ')}</p>${body}`);
}
console.log(JSON.stringify(summary, null, 1));
