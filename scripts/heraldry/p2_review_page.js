#!/usr/bin/env node
// Priority 2 (docs/reports/heraldry/PHASE_P2_HUMAN_REVIEW.md): the offline page a PERSON uses to review every emblem of the
// game, in five blocks and in packets of at most 20 cards, each card with the image, the source, the dating, the relation
// to the nation, the documentary class, the licence, the problems found and the alternatives looked at.
//
// The page decides nothing and writes nothing into the repository. The reviewer's choices stay in the browser
// (localStorage) until exported: "Esporta" gives a JSON in the format of data/heraldry/human_review.json (approved,
// rejected, needs_research with reviewer, date and note), which the person copies into that file; build.js accepts only
// reviewers "person:..." or "github:...". "Mantieni provvisorio" writes no decision (the emblem stays pending_review) and
// is exported apart, with its note. The assistant's proposals are shown as proposals, never pre-selected.
//
//   node scripts/heraldry/p2_review_page.js [root] [--out=DIR]   (default DIR artifacts/phase-p2-national-identity/review)
'use strict';
const fs = require('fs');
const path = require('path');

const args = process.argv.slice(2);
const root = path.resolve(args.find(a => !a.startsWith('--')) || '.');
const out = path.resolve(root, (args.find(a => a.startsWith('--out=')) || '--out=artifacts/phase-p2-national-identity/review').slice(6));
const read = rel => JSON.parse(fs.readFileSync(path.join(root, rel), 'utf8'));

const inventory = read('artifacts/phase-p2-national-identity/inventory/inventory.json').nations;
const byId = new Map(inventory.map(n => [n.id, n]));
const registry = new Map(Object.values(read('data/heraldry/heraldry.json').records).flat().map(r => [r.entity, r]));
const reviewInv = new Map(read('data/heraldry/review_inventory.json').nations.map(n => [n.entity, n]));
const proposals = read('data/heraldry/review_proposals.json').proposals || [];
const anomalies = read('artifacts/phase-p2-national-identity/inventory/anomaly_candidates.json');

// The 16 states at war in 1444 without a historical symbol (docs/heraldry.md, «Limiti»), now shown by an original.
const PRIORITY16 = ['confederazione_svizzera', 'etiopia', 'adal', 'mali', 'timbuctu_tuareg', 'bornu', 'bulala', 'malwa', 'bahmanidi', 'mewar',
  'ming', 'oirati', 'dai_viet', 'champa', 'lan_na', 'tarasco'];
const PROJECT = new Set(['project_design', 'figma_ai', 'archive', 'direct']);  // the reconstructions and drawings of phases 2.12–2.15 (direct: Commons files named by a 2.12.2 decision)

const cards = [];
for (const n of inventory) {
  const rec = registry.get(n.id), inv = reviewInv.get(n.id) || { symbols: [] };
  for (const s of rec?.symbols || []) {
    const cls = (inv.symbols.find(x => x.file === s.file) || {}).class || '';
    const src = s.source || {};
    const original = src.found_via === 'aeternum_original';
    const big = (n.provinces_1444 || 0) >= 20;
    const block = big || PRIORITY16.includes(n.id) ? 1 : n.at_war_1444 ? 2 : original ? 5 : PROJECT.has(src.found_via) ? 4 : 3;
    const proposal = proposals.find(p => p.entity === n.id && p.file === s.file);
    const rejected = (rec.rejected || []);
    cards.push({
      key: `${n.id}|${s.file}`, block, entity: n.id, tag: n.tag, name: n.name, area: n.area, polity: n.polity, type: n.type,
      file: s.file, kind: s.kind, role: s.role, insignia: s.insignia || '', primary: n.asset === s.file, original,
      design_type: s.design_type, historical_status: s.historical_status, class: cls,
      period: s.period, used: s.used_from || s.used_to ? `${s.used_from}–${s.used_to}` : '', attested: s.attested_from || s.attested_to ? `${s.attested_from}–${s.attested_to}` : '',
      source_title: original ? 'Emblema originale AETERNUM (non storico)' : src.found_via === 'archive' ? `${src.institution}, ${src.shelfmark} — ${src.locator}` :
        src.found_via === 'project_design' ? 'Disegno del progetto da una blasonatura' : src.found_via === 'figma_ai' ? 'Figma AI, studio araldico (2.12.2)' : (src.commons_title || ''),
      source_url: src.description_url || '', author: src.author || '', license: src.license || '', license_status: src.license_status || '',
      historical_sources: (s.historical_sources || []).map(h => `${h.type === 'primary' ? 'fonte d\'epoca' : 'secondaria'}: ${h.citation}${h.url ? ' — ' + h.url : ''}`),
      concept: original ? src.design_rationale : (src.design_rationale || ''),
      missing_reason: rec.missing_reason || '',
      problems: anomalies.filter(a => a.entity === n.id && (!a.file || a.file === s.file)).map(a => `${a.code}: ${a.what}`),
      alternatives: rejected.slice(0, 4).map(r => `${r.file}: ${r.reason}`), alternatives_total: rejected.length,
      proposal: proposal ? `${proposal.proposed_decision} — ${proposal.review_notes || ''}` : '',
      // P2-R: the owner's acceptance for use in the game, from the registry (never a historical verification).
      usage: s.usage_approval ? { authority: s.usage_approval.authority, reviewer: s.usage_approval.reviewer, date: s.usage_approval.date, note: s.usage_approval.note } : null,
    });
  }
}
const BLOCKS = {
  1: 'Blocco 1 — grandi potenze (20 province o più) e i 16 Stati in guerra nel 1444 senza simbolo storico',
  2: 'Blocco 2 — gli altri Stati in guerra nel 1444',
  3: 'Blocco 3 — gli altri simboli storici esistenti',
  4: 'Blocco 4 — ricostruzioni e disegni del progetto (fasi 2.12–2.15: archivio, blasonature, Figma)',
  5: 'Blocco 5 — emblemi originali AETERNUM delle nazioni senza simbolo storico',
};
cards.sort((a, b) => a.block - b.block || a.area.localeCompare(b.area) || a.name.localeCompare(b.name) || (b.primary - a.primary));
const PER = 20;
const packets = [];
for (const b of [1, 2, 3, 4, 5]) {
  const list = cards.filter(c => c.block === b);
  for (let i = 0; i < list.length; i += PER) packets.push({ id: `B${b}-${String(i / PER + 1).padStart(2, '0')}`, block: b, title: BLOCKS[b], cards: list.slice(i, i + PER).map(c => c.key) });
}

fs.mkdirSync(out, { recursive: true });
fs.writeFileSync(path.join(out, 'review_items.json'), JSON.stringify({ generated_by: 'scripts/heraldry/p2_review_page.js', blocks: BLOCKS, packets, cards }, null, 1) + '\n');
const md = ['# Pacchetti di revisione (Priorità 2)', '', 'Generato da `scripts/heraldry/p2_review_page.js`. La pagina è `index.html` (aprirla dalla cartella del repository: le immagini sono in `assets/heraldry/`).', '',
  '| Pacchetto | Blocco | Schede | Nazioni |', '|---|---|---:|---|',
  ...packets.map(p => `| ${p.id} | ${p.block} | ${p.cards.length} | ${[...new Set(p.cards.map(k => k.split('|')[0]))].join(', ')} |`)];
fs.writeFileSync(path.join(out, 'packets.md'), md.join('\n') + '\n');

const rel = path.relative(out, root).split(path.sep).join('/');
const html = `<!doctype html>
<html lang="it">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Revisione araldica</title>
<style>
:root { --bg: #f4efe4; --ink: #262420; --soft: #6a6357; --rule: #cfc5b0; --accent: #7a2a22; --card: #fbf8f1; --ok: #2f5d34; --no: #8a2a20; --hold: #6a5a2a; }
@media (prefers-color-scheme: dark) { :root { --bg: #1b1d1a; --ink: #ece6d8; --soft: #a59d8c; --rule: #3a3c36; --accent: #d9a35f; --card: #22251f; --ok: #8fc48f; --no: #e08a7a; --hold: #d6c27a; } }
* { box-sizing: border-box; }
body { margin: 0; background: var(--bg); color: var(--ink); font: 15px/1.5 Georgia, "Times New Roman", serif; }
header { padding: 20px 24px 12px; border-bottom: 1px solid var(--rule); display: grid; gap: 10px; }
h1 { font-size: 22px; margin: 0; font-weight: normal; letter-spacing: .02em; }
.lead { margin: 0; color: var(--soft); max-width: 70ch; }
.bar { display: flex; flex-wrap: wrap; gap: 10px 16px; align-items: end; }
label.f { display: grid; gap: 2px; font-size: 13px; color: var(--soft); }
input, select, textarea, button { font: inherit; color: var(--ink); background: var(--card); border: 1px solid var(--rule); border-radius: 3px; padding: 5px 8px; }
button { cursor: pointer; }
button:focus-visible, input:focus-visible, select:focus-visible, textarea:focus-visible, .card:focus-visible { outline: 2px solid var(--accent); outline-offset: 2px; }
main { padding: 16px 24px 48px; display: grid; gap: 16px; }
.packet-title { font-size: 14px; color: var(--soft); margin: 4px 0 0; }
.card { background: var(--card); border: 1px solid var(--rule); border-radius: 4px; display: grid; grid-template-columns: 220px 1fr; gap: 18px; padding: 16px; }
.card.done-approved { border-left: 4px solid var(--ok); } .card.done-rejected { border-left: 4px solid var(--no); }
.card.done-needs_research, .card.done-keep { border-left: 4px solid var(--hold); }
.img { display: grid; place-items: center; background: #ece2c8; border-radius: 3px; height: 200px; }
.img img { max-width: 190px; max-height: 180px; image-rendering: auto; }
.small { display: flex; gap: 10px; align-items: center; margin-top: 8px; font-size: 12px; color: var(--soft); }
.small img { max-height: 24px; max-width: 36px; background: #ece2c8; } .small img.m { max-height: 48px; max-width: 72px; }
h2 { font-size: 18px; margin: 0; font-weight: normal; } h2 small { color: var(--soft); font-size: 13px; }
dl { display: grid; grid-template-columns: 150px 1fr; gap: 3px 12px; margin: 10px 0; font-size: 14px; }
dt { color: var(--soft); } dd { margin: 0; overflow-wrap: anywhere; }
.flag-ok { display: inline-block; font-size: 12px; padding: 1px 6px; border: 1px solid var(--ok); color: var(--ok); border-radius: 2px; }
.flag-orig { display: inline-block; font-size: 12px; padding: 1px 6px; border: 1px solid var(--accent); color: var(--accent); border-radius: 2px; }
fieldset { border: 0; padding: 0; margin: 8px 0 0; display: flex; flex-wrap: wrap; gap: 8px; }
fieldset label { border: 1px solid var(--rule); border-radius: 3px; padding: 4px 10px; cursor: pointer; }
fieldset input { margin-right: 6px; }
textarea { width: 100%; min-height: 44px; margin-top: 8px; }
ul { margin: 0; padding-left: 18px; }
.status { font-size: 13px; color: var(--soft); }
@media (max-width: 720px) { .card { grid-template-columns: 1fr; } dl { grid-template-columns: 1fr; } }
</style>
</head>
<body>
<header>
  <h1>Revisione araldica di AETERNUM</h1>
  <p class="lead"><b>Il proprietario del progetto ha accettato tutti i ${cards.filter(c => c.usage).length} simboli per l'utilizzo nel gioco</b> (decisione del ${[...new Set(cards.filter(c => c.usage).map(c => c.usage.date))].join(', ')}). È un'accettazione d'uso, <b>non una verifica storica</b>: nessun simbolo è storicamente autenticato, e i dubbi segnalati sotto restano aperti. Gli emblemi originali AETERNUM non sono simboli storici. Le scelte qui sotto sono la <b>revisione storica</b>, separata: restano in questo browser finché non le esporti, e la pagina non decide nulla da sola. Tasti: <b>J</b>/<b>K</b> scheda seguente/precedente, <b>1</b> approva, <b>2</b> rifiuta, <b>3</b> richiedi ricerca, <b>4</b> mantieni provvisorio, <b>N</b> nota.</p>
  <div class="bar">
    <label class="f">Revisore (person:Nome Cognome o github:utente)<input id="reviewer" size="30" autocomplete="name"></label>
    <label class="f">Pacchetto<select id="packet"></select></label>
    <button id="prev" type="button">Pacchetto precedente</button>
    <button id="next" type="button">Pacchetto seguente</button>
    <button id="export" type="button">Esporta le decisioni (JSON)</button>
    <span class="status" id="count" aria-live="polite"></span>
  </div>
</header>
<main id="main" tabindex="-1"></main>
<script>
const DATA = ${JSON.stringify({ blocks: BLOCKS, packets, cards })};
const ROOT = ${JSON.stringify(rel)};
const KEY = 'aeternum-heraldry-review-p2';
const byKey = new Map(DATA.cards.map(c => [c.key, c]));
let state = {};
try { state = JSON.parse(localStorage.getItem(KEY) || '{}'); } catch (e) { state = {}; }
const save = () => { try { localStorage.setItem(KEY, JSON.stringify(state)); } catch (e) {} };
const $ = id => document.getElementById(id);
const esc = s => String(s == null ? '' : s).replace(/[&<>"]/g, ch => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[ch]));
try { $('reviewer').value = localStorage.getItem(KEY + '-reviewer') || ''; } catch (e) {}
$('reviewer').addEventListener('change', e => { try { localStorage.setItem(KEY + '-reviewer', e.target.value.trim()); } catch (x) {} });
DATA.packets.forEach((p, i) => { const o = document.createElement('option'); o.value = i; o.textContent = p.id + ' (' + p.cards.length + ')'; $('packet').appendChild(o); });
const DEC = [['approved', 'Approva'], ['rejected', 'Rifiuta'], ['needs_research', 'Richiedi ricerca'], ['keep', 'Mantieni provvisorio']];
function row(t, v) { return v ? '<dt>' + esc(t) + '</dt><dd>' + v + '</dd>' : ''; }
function list(a) { return a && a.length ? '<ul>' + a.map(x => '<li>' + esc(x) + '</li>').join('') + '</ul>' : ''; }
function render() {
  const p = DATA.packets[+$('packet').value];
  const html = ['<p class="packet-title">' + esc(p.id + ' · ' + p.title) + '</p>'];
  p.cards.forEach((k, i) => {
    const c = byKey.get(k), d = state[k] || {};
    const img = ROOT + '/' + c.file;
    html.push('<article class="card' + (d.decision ? ' done-' + d.decision : '') + '" tabindex="0" data-key="' + esc(k) + '" aria-labelledby="t' + i + '">' +
      '<div><div class="img"><img src="' + esc(img) + '" alt="' + esc(c.name + ': ' + c.kind) + '"></div>' +
      '<div class="small"><img src="' + esc(img) + '" alt=""><img class="m" src="' + esc(img) + '" alt=""><span>dimensioni dell\\'interfaccia</span></div></div>' +
      '<div><h2 id="t' + i + '">' + esc(c.name) + ' <small>' + esc(c.tag + ' · ' + c.entity + ' · ' + c.area + ' · ' + c.polity) + '</small></h2>' +
      (c.original ? '<span class="flag-orig">emblema originale AETERNUM, non storico</span> ' : '') +
      (c.usage ? '<span class="flag-ok">accettato dal proprietario per l\\'uso nel gioco · ' + esc(c.usage.date) + (c.original ? '' : ' · verifica storica da fare') + '</span>' : '') +
      '<dl>' + row('Simbolo', esc(c.kind + ' · ' + c.role + (c.insignia ? ' · ' + c.insignia : '') + (c.primary ? ' · principale' : ' · non principale'))) +
      row('Fonte', c.source_url ? '<a href="' + esc(c.source_url) + '">' + esc(c.source_title) + '</a>' : esc(c.source_title)) +
      row('Fonti storiche', list(c.historical_sources)) + row('Datazione', esc([c.period, c.used && 'uso ' + c.used, c.attested && 'attestato ' + c.attested].filter(Boolean).join(' · '))) +
      row('Concetto', esc(c.concept)) + row('Simbolo storico mancante', c.original ? esc(c.missing_reason) : '') +
      row('Attendibilità', esc((c.class ? 'classe ' + c.class + ' · ' : '') + c.historical_status + ' · ' + c.design_type)) +
      row('Licenza', esc(c.license + (c.license_status ? ' — ' + c.license_status : ''))) + row('Autore', esc(c.author)) +
      row('Problemi', list(c.problems)) + row('Alternative esaminate', c.alternatives_total ? list(c.alternatives) + (c.alternatives_total > c.alternatives.length ? esc('… e altre ' + (c.alternatives_total - c.alternatives.length)) : '') : '') +
      row('Proposta dell\\'assistente', c.proposal ? esc(c.proposal + ' (proposta, non decisione)') : '') + '</dl>' +
      '<fieldset><legend class="status">Revisione storica (separata dall\\'accettazione d\\'uso)</legend>' + DEC.map(([v, t], j) => '<label><input type="radio" name="d' + i + '" value="' + v + '"' + (d.decision === v ? ' checked' : '') + '>' + (j + 1) + ' · ' + t + '</label>').join('') + '</fieldset>' +
      '<textarea aria-label="Nota sulla decisione" placeholder="Nota (obbligatoria per un rifiuto)">' + esc(d.note || '') + '</textarea></div></article>');
  });
  $('main').innerHTML = html.join('');
  $('main').querySelectorAll('.card').forEach(card => {
    const k = card.dataset.key;
    card.querySelectorAll('input[type=radio]').forEach(r => r.addEventListener('change', () => decide(card, k, r.value)));
    card.querySelector('textarea').addEventListener('input', e => { (state[k] = state[k] || {}).note = e.target.value; save(); });
  });
  count();
}
function decide(card, k, v) {
  const s = state[k] = state[k] || {};
  s.decision = v; s.date = new Date().toISOString().slice(0, 10); s.reviewer = $('reviewer').value.trim();
  card.className = 'card done-' + v; save(); count();
}
function count() {
  const n = Object.values(state).filter(s => s.decision).length;
  $('count').textContent = DATA.cards.filter(c => c.usage).length + ' su ' + DATA.cards.length + ' accettati per l\\'uso nel gioco · revisione storica: ' + n + ' decisioni (nel browser, non ancora esportate)';
}
$('packet').addEventListener('change', render);
$('prev').addEventListener('click', () => { $('packet').value = Math.max(0, +$('packet').value - 1); render(); });
$('next').addEventListener('click', () => { $('packet').value = Math.min(DATA.packets.length - 1, +$('packet').value + 1); render(); });
$('export').addEventListener('click', () => {
  const reviewer = $('reviewer').value.trim();
  const historical = Object.values(state).some(s => s.decision && s.decision !== 'keep');
  if (historical && !/^(person|github):\\S/.test(reviewer)) { alert('Indica il revisore come person:Nome Cognome o github:utente: build.js ignora le altre decisioni.'); $('reviewer').focus(); return; }
  // P2-R: the owner's in-game-use decisions are exported as they are in human_review.json, beside the historical ones.
  const decisions = DATA.cards.filter(c => c.usage).map(c => ({ entity: c.entity, file: c.file, decision: 'approved', scope: 'in_game_use',
    authority: c.usage.authority, reviewer: c.usage.reviewer, date: c.usage.date, note: c.usage.note })), kept = [], problems = [];
  for (const [k, s] of Object.entries(state)) {
    if (!s.decision) continue;
    const c = byKey.get(k); if (!c) continue;
    if (s.decision === 'keep') { kept.push({ entity: c.entity, file: c.file, reviewer: s.reviewer || reviewer, date: s.date, note: s.note || '' }); continue; }
    if (s.decision === 'rejected' && !(s.note || '').trim()) { problems.push(c.entity + ': rifiuto senza motivo'); continue; }
    decisions.push({ entity: c.entity, file: c.file, decision: s.decision, reviewer: s.reviewer || reviewer, date: s.date, note: s.note || '' });
  }
  if (problems.length) { alert('Manca il motivo di questi rifiuti:\\n' + problems.join('\\n')); return; }
  const blob = new Blob([JSON.stringify({ decisions, kept_provisional: kept, exported_on: new Date().toISOString(), note: 'copiare «decisions» in data/heraldry/human_review.json; kept_provisional non è una decisione' }, null, 1)], { type: 'application/json' });
  const a = document.createElement('a'); a.href = URL.createObjectURL(blob); a.download = 'human_review_export.json'; a.click(); URL.revokeObjectURL(a.href);
});
document.addEventListener('keydown', e => {
  if (e.target.matches('input[type=text], input:not([type]), textarea, select')) return;
  const cards = [...document.querySelectorAll('.card')];
  const at = cards.indexOf(document.activeElement.closest ? document.activeElement.closest('.card') : null);
  if (e.key === 'j' || e.key === 'k') { const n = Math.max(0, Math.min(cards.length - 1, at + (e.key === 'j' ? 1 : -1))); if (cards[n]) cards[n].focus(); e.preventDefault(); }
  if (at >= 0 && '1234'.includes(e.key)) { const r = cards[at].querySelectorAll('input[type=radio]')[+e.key - 1]; r.checked = true; decide(cards[at], cards[at].dataset.key, r.value); e.preventDefault(); }
  if (at >= 0 && e.key === 'n') { cards[at].querySelector('textarea').focus(); e.preventDefault(); }
});
render();
</script>
</body>
</html>
`;
fs.writeFileSync(path.join(out, 'index.html'), html);
console.log(`${cards.length} cards in ${packets.length} packets -> ${path.relative(root, out)}/index.html; by block: ${[1, 2, 3, 4, 5].map(b => b + ':' + cards.filter(c => c.block === b).length).join(' ')}`);
