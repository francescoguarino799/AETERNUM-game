#!/usr/bin/env node
// Heraldry, phases 2.10–2.12 (docs/heraldry.md, docs/reports/gui/PHASE_2_11_HERALDRY_REVIEW.md): the review inventory
// of every nation of the 1444 campaign, built from the registry (data/heraldry/heraldry.json), the Commons search
// (build/heraldry/candidates.json) and the maintainer's decisions (data/heraldry/human_review.json). Nothing here
// decides that a symbol is historically right: it sorts what the sources say, and keeps apart what a person decided.
//
//   node scripts/heraldry/review_inventory.js [root] [--out=dir]
//
// Writes data/heraldry/review_inventory.{json,csv} (updatable: run again after any change) and, with --out, the review
// page (review.html) and contact_sheets.json, the list of images by group that scripts/heraldry/contact_sheets.ps1
// draws as PNG sheets.
//
// Documentary class of a symbol (from the registry's own fields, the same for everyone who runs this):
//   A  strong documentation: a documented reconstruction (RICOSTRUZIONE_DOCUMENTATA) whose record cites a primary
//      source (a document, an armorial, coins, a seal of the period) and whose period includes 1444, or a symbol a
//      person verified;
//   B  documented, to confirm: a documented reconstruction otherwise (a secondary source, or a period that does not
//      state 1444);
//   C  uncertain attribution: PERIODO_INCERTO with a source of the time (e.g. a generic depiction in the Catalan Atlas);
//   D  low certainty: PERIODO_INCERTO resting only on the description of the file.
// Human review (separate, never inferred; phase 2.11): pending_review, or what a person named in human_review.json
// decided: approved | rejected | needs_research.
//
// Phase 2.12.1: also data/heraldry/flag_inventory.{json,csv,md}, one row per nation of the campaign with its flag, its
// other insignia (banners of arms, battle standards, flags of the charts...), its arms and what the game shows, and the
// three measures of coverage kept apart: flags and insignia documented for 1444, nations the interface shows a symbol
// for (a documented one or the provisional mark), and nations that need the provisional mark.
'use strict';
const fs = require('fs');
const path = require('path');

const argv = process.argv.slice(2);
const root = argv.find(a => !a.startsWith('--')) || path.resolve(__dirname, '..', '..');
const outDir = (argv.find(a => a.startsWith('--out=')) || '').slice(6);
const read = rel => JSON.parse(fs.readFileSync(path.join(root, rel), 'utf8'));
const readOr = (rel, fallback) => (fs.existsSync(path.join(root, rel)) ? read(rel) : fallback);

const registry = read('data/heraldry/heraldry.json').records;
const campaign = read('data/campaigns/world_1444/campaign.json');
const candidates = readOr('build/heraldry/candidates.json', { candidates: {}, searched: {} });
const humanFile = readOr('data/heraldry/human_review.json', { decisions: [] });
// P2-R: the owner's acceptances for use in the game (scope in_game_use) are kept apart from the historical review.
const human = { decisions: (humanFile.decisions || []).filter(d => d.scope !== 'in_game_use') };
const usageDecisions = (humanFile.decisions || []).filter(d => d.scope === 'in_game_use');
const uploaders = readOr('data/heraldry/uploaders.json', { files: {} }).files || {};
// Phase 2.12: the assistant's proposals (never decisions, never counted as approvals).
const proposals = readOr('data/heraldry/review_proposals.json', { proposals: [] });
const proposalOf = (entity, file) => (proposals.proposals || []).find(q => q.entity === entity && q.file === file);

const STATUSES = ['pending_review', 'approved', 'rejected', 'needs_research'];
const byEntity = new Map(registry.map(r => [r.entity, r]));
// As build.js reads them: a person's decision, naming the file as the registry does or by its Commons title.
const title = t => String(t || '').replace(/^File:/, '').replace(/_/g, ' ');
const byPerson = d => /^(person|github):/.test(d.reviewer || '') && STATUSES.includes(d.decision);
const decision = (entity, file, commonsTitle) => human.decisions.find(d => d.entity === entity && byPerson(d) &&
  (d.file === file || title(d.file) === title(commonsTitle)));

// Years of an EDTF-like text ("1385", "14XX", "1507~", "13XX"): the earliest and latest it can mean.
const span = (from, to) => {
  const lo = s => (s ? Number(String(s).replace(/X/g, '0').replace(/[^0-9]/g, '')) || null : null);
  const hi = s => (s ? Number(String(s).replace(/X/g, '9').replace(/[^0-9]/g, '')) || null : null);
  return [lo(from), hi(to)];
};
const ok1444 = (a, b) => (a !== null || b !== null) && (a === null || a <= 1444) && (b === null || b >= 1444);
const usedCovers = s => ok1444(...span(s.used_from, s.used_to));
const covers1444 = s => usedCovers(s) || ok1444(...span(s.attested_from, s.attested_to));
const hasPrimary = s => (s.historical_sources || []).some(h => h.type === 'primary');
function classify(s) {
  // Phase 2.12.2: an original design is never a documented symbol, however it looks.
  // Priority 2: class O, outside the documentary scale A–D: an original emblem of the project is not documented at all, and
  // a high class would say what it is not; a low one would rank it with historical images that have at least a source.
  if (s.design_type === 'ai_original') return ['O', 'emblema originale AETERNUM: non è una classe documentaria (nessuna attestazione, non storico)'];
  if (s.historical_status === 'VERIFICATO_STORICAMENTE') return ['A', 'verificato storicamente da una persona nel registro'];
  if (s.historical_status === 'RICOSTRUZIONE_DOCUMENTATA') {
    if (hasPrimary(s) && covers1444(s)) return ['A', 'fonte primaria citata e periodo che comprende il 1444'];
    if (hasPrimary(s)) return ['B', 'fonte primaria citata, ma il periodo indicato non dice il 1444'];
    return ['B', 'ricostruzione documentata da una fonte secondaria (la descrizione del file e la sua bibliografia)'];
  }
  if (s.historical_status === 'PERIODO_INCERTO') {
    if (hasPrimary(s)) return ['C', 'raffigurazione d\'epoca generica o di un periodo vicino'];
    return ['D', 'solo la descrizione del file; nessuna fonte d\'epoca citata'];
  }
  return ['D', 'stato storico ' + (s.historical_status || 'mancante')];
}

// Large states first: provinces held in 1444.
const provinces = {};
for (const p of Object.values(campaign.provinces || {})) if (p.owner) provinces[p.owner] = (provinces[p.owner] || 0) + 1;
const atWar = new Set();
for (const r of campaign.relations || []) if (r.type === 'war') atWar.add(r.a), atWar.add(r.b);

// Identical images of different entities, and Wikidata items shared.
const bySha = new Map();
for (const r of registry) for (const s of r.symbols || []) {
  if (!bySha.has(s.sha256)) bySha.set(s.sha256, []);
  bySha.get(s.sha256).push(r.entity);
}
const externalIds = readOr('data/heraldry/external_ids.json', { entities: {} }).entities || {};
const byWikidata = new Map();
for (const [entity, e] of Object.entries(externalIds)) {
  const q = e && (e.wikidata || (e.ids && e.ids.wikidata));
  if (!q) continue;
  if (!byWikidata.has(q)) byWikidata.set(q, []);
  byWikidata.get(q).push(entity);
}

const nations = [];
for (const n of campaign.nations) {
  const r = byEntity.get(n.entity);
  const symbols = (r && r.symbols) || [];
  const group = atWar.has(n.tag) ? 1 : (provinces[n.tag] || 0) >= 20 ? 2 : (provinces[n.tag] || 0) >= 8 ? 3 : 5;
  const row = {
    tag: n.tag, entity: n.entity, name: n.name, region: n.region || '', provinces_1444: provinces[n.tag] || 0, at_war_1444: atWar.has(n.tag), priority: group,
    symbols: symbols.map((s, i) => {
      const [cls, why] = classify(s);
      const d = decision(n.entity, s.file, s.source.commons_title);
      const prop = proposalOf(n.entity, s.file);
      const archive = s.source.found_via === 'archive';
      const twins = (bySha.get(s.sha256) || []).filter(e => e !== n.entity);
      const up = uploaders[s.source.commons_title];
      const authorIsUploader = !!up && (s.source.author || '').startsWith(up.uploader + ' (caricatore');
      const problems = [];
      if (authorIsUploader) problems.push('autore non indicato nella descrizione: accreditato il primo caricatore');
      if (/^unknown author/i.test((s.source.author || '').trim())) problems.push('autore dell\'immagine sconosciuto (opera antica o anonima)');
      if (twins.length) problems.push('stessa immagine di ' + twins.join(', '));
      if ((s.used_from || s.used_to) && !usedCovers(s)) problems.push('anni d\'uso che non comprendono il 1444');
      if (s.attested_from && !(s.used_from || s.used_to) && !ok1444(...span(s.attested_from, s.attested_to))) problems.push('fonte d\'epoca anteriore o successiva al 1444');
      if (!s.period) problems.push('periodo non indicato');
      if (s.role === 'dynastic') problems.push('armi della casa regnante, non dello Stato');
      return {
        kind: s.kind, design_type: s.design_type || '', from_project: s.source.found_via === 'project_design' || s.source.found_via === 'figma_ai', from_figma: s.source.found_via === 'figma_ai', figma: s.source.found_via === 'figma_ai' ? { file: s.source.figma_file_url, node: s.source.figma_node, frame: s.source.figma_frame } : null, insignia: s.insignia || '', insignia_note: s.insignia_note || '', role: s.role, primary: i === 0, file: s.file, class: cls, class_reason: why, historical_status: s.historical_status, certainty: s.certainty,
        period: s.period, used: [s.used_from, s.used_to].filter(Boolean).join('–'), attested: [s.attested_from, s.attested_to].filter(Boolean).join('–'),
        primary_sources: (s.historical_sources || []).filter(h => h.type === 'primary').map(h => h.citation),
        commons_title: archive ? `${s.source.institution}, ${s.source.shelfmark}` : s.source.commons_title, url: s.source.description_url, asset_url: s.source.asset_url,
        from_archive: archive, institution: s.source.institution || '', shelfmark: s.source.shelfmark || '', locator: s.source.locator || '',
        iiif_manifest: s.source.iiif_manifest || '', rights_note: s.source.rights_note || '',
        author: authorIsUploader ? '' : s.source.author || '', uploader: up ? up.uploader : '', credit: s.source.credit || '',
        license: s.source.license, license_url: s.source.license_url || '', share_alike: !!s.source.share_alike,
        transformation: s.source.conversion || 'miniatura di Commons (' + s.width + '×' + s.height + ' px); i file SVG rasterizzati da Wikimedia; forma invariata',
        same_image_as: twins, author_missing: !(s.source.author || '').trim(), problems,
        reviewed_by_assistant: s.reviewed_by, assistant_review_date: s.reviewed_on,
        // P2-R: accepted for use in the game (registry's usage_approval), apart from the historical review below.
        usage_approval: s.usage_approval ? { status: s.usage_approval.status, authority: s.usage_approval.authority, date: s.usage_approval.date } : { status: 'pending', authority: '', date: '' },
        human_review: d ? { status: d.decision, reviewer: d.reviewer, date: d.date || '', note: d.note || '' } : { status: 'pending_review', reviewer: '', date: '', note: '' },
        // Phase 2.12: the assistant's proposal, beside (never instead of) the human review.
        proposed_decision: prop ? prop.proposed_decision : '', review_notes: prop ? prop.review_notes : '', evidence: prop ? prop.evidence : [],
      };
    }),
  };
  if (!symbols.length) {
    const searched = candidates.searched && candidates.searched[n.entity];
    const infobox = candidates.candidates && candidates.candidates[n.entity];
    row.missing = {
      reason: (r && r.missing_reason) || 'nessuna voce nel registro',
      rejected: ((r && r.rejected) || []).length,
      infobox_read: !!infobox,
      commons_search: searched ? searched.length + ' risultati' : 'non eseguita',
      state: ((r && r.rejected) || []).length ? 'cercato: candidati scartati con motivo' : searched ? 'cercato: nessun simbolo isolabile nei risultati' : 'solo infobox letto',
      // Phase 2.11: rejected candidates a person could still use (a source of the time, but a crop or a format to fix).
      for_research: ((r && r.rejected) || []).filter(x => /Candidato per|da riprendere/i.test(x.reason)).map(x => ({ file: x.file, reason: x.reason })),
    };
  }
  nations.push(row);
}

// The eight groups of the contact sheets (a symbol can be in more than one).
const GROUPS = [
  // Priority 2: the historical groups show historical symbols only; the originals have a group of their own.
  ['01_grandi_potenze', 'Gruppo A — grandi potenze (20 province o più nel 1444)', (n, s) => s.class !== 'O' && n.provinces_1444 >= 20],
  ['02_stati_in_guerra_1444', 'Gruppo B — Stati in guerra nel 1444, non già nel gruppo A', (n, s) => s.class !== 'O' && n.at_war_1444 && n.provinces_1444 < 20],
  ['3_dinastie', 'Armi di case regnanti', (n, s) => s.class !== 'O' && s.role === 'dynastic'],
  ['4_italia', 'Stati italiani', (n, s) => s.class !== 'O' && n.region.startsWith('europe/italia')],
  ['5_europa', 'Stati europei', (n, s) => s.class !== 'O' && n.region.startsWith('europe') && !n.region.startsWith('europe/italia')],
  ['6_extraeuropei', 'Stati extraeuropei', (n, s) => s.class !== 'O' && !n.region.startsWith('europe')],
  ['7_classe_D', 'Simboli di classe D (certezza bassa)', (n, s) => s.class === 'D'],
  ['8_attribuzioni_incomplete', 'Attribuzioni incomplete (autore non indicato o sconosciuto, nessuna fonte indicata)', (n, s) => s.class !== 'O' && (s.author_missing || s.problems.some(p => /autore/.test(p)) || !s.credit)],
  ['10_originali_aeternum', 'Emblemi originali AETERNUM (non storici, in attesa di revisione)', (n, s) => s.class === 'O'],
];
const shown = nations.filter(n => n.symbols.length);
const count = status => shown.reduce((k, n) => k + n.symbols.filter(s => s.human_review.status === status).length, 0);
const summary = {
  generated_by: 'scripts/heraldry/review_inventory.js',
  nations: nations.length,
  with_symbol: shown.length,
  without_symbol: nations.length - shown.length,
  symbols: shown.reduce((k, n) => k + n.symbols.length, 0),
  with_historical_symbol: shown.filter(n => n.symbols.some(s => s.class !== 'O')).length,
  original_emblems: shown.filter(n => n.symbols[0].class === 'O').length,
  class: ['A', 'B', 'C', 'D', 'O'].reduce((o, c) => ({ ...o, [c]: shown.reduce((k, n) => k + n.symbols.filter(s => s.class === c).length, 0) }), {}),
  primary_class: ['A', 'B', 'C', 'D', 'O'].reduce((o, c) => ({ ...o, [c]: shown.filter(n => n.symbols[0].class === c).length }), {}),
  proposals: {
    approve: shown.reduce((k, n) => k + n.symbols.filter(x => x.proposed_decision === 'approve').length, 0),
    reject: shown.reduce((k, n) => k + n.symbols.filter(x => x.proposed_decision === 'reject').length, 0),
    needs_research: shown.reduce((k, n) => k + n.symbols.filter(x => x.proposed_decision === 'needs_research').length, 0),
    note: 'proposte dell\'assistente: non sono decisioni e non contano come approvazioni',
  },
  human_review: {
    pending_review: count('pending_review'), approved: count('approved'), needs_research: count('needs_research'),
    // A rejected symbol leaves the registry (build.js): the decisions are counted from the file.
    rejected: human.decisions.filter(d => byPerson(d) && d.decision === 'rejected').length,
    decisions_in_file: human.decisions.length, ignored_not_by_a_person: human.decisions.filter(d => !byPerson(d)).length,
    note: "revisione storica; le accettazioni per l'uso nel gioco sono in usage_approval",
  },
  usage_approval: {
    approved: shown.reduce((k, n) => k + n.symbols.filter(s => s.usage_approval.status === 'approved').length, 0),
    by_owner: shown.reduce((k, n) => k + n.symbols.filter(s => s.usage_approval.authority === 'project_owner').length, 0),
    decisions_in_file: usageDecisions.length,
    note: "accettazione per l'uso nel gioco: non è una verifica storica",
  },
  groups: Object.fromEntries(GROUPS.map(([key, , test]) => [key, shown.reduce((k, n) => k + n.symbols.filter(s => test(n, s)).length, 0)])),
  same_image_pairs: [...bySha.values()].filter(v => v.length > 1),
  shared_wikidata: [...byWikidata.entries()].filter(([, v]) => v.length > 1).map(([q, v]) => ({ wikidata: q, entities: v })),
  author_missing: shown.flatMap(n => n.symbols.filter(s => s.author_missing).map(s => n.entity + ' ' + s.file)),
  author_is_uploader: shown.flatMap(n => n.symbols.filter(s => s.uploader && !s.author).map(s => n.entity + ' ' + s.uploader)),
  missing_by_state: nations.filter(n => !n.symbols.length).reduce((o, n) => ({ ...o, [n.missing.state]: (o[n.missing.state] || 0) + 1 }), {}),
  missing_at_war: nations.filter(n => !n.symbols.length && n.at_war_1444).map(n => n.tag),
  candidates_for_research: nations.filter(n => !n.symbols.length && n.missing.for_research.length).map(n => n.entity),
};
fs.writeFileSync(path.join(root, 'data/heraldry/review_inventory.json'), JSON.stringify({ summary, nations }, null, 1) + '\n');

const q = v => '"' + String(v ?? '').replace(/"/g, '""') + '"';
const head = 'tag,entity,name,region,priority,at_war_1444,provinces_1444,file,kind,role,primary,class,class_reason,human_review_status,human_reviewer,human_review_date,human_note,' +
  'proposed_decision,review_notes,historical_status,certainty,period,used,attested,primary_sources,source,url,institution,shelfmark,locator,iiif_manifest,author,uploader,credit,license,rights_note,' +
  'share_alike,transformation,problems,same_image_as,missing_state,missing_reason';
const lines = [head];
for (const n of nations) {
  const base = [n.tag, n.entity, q(n.name), n.region, n.priority, n.at_war_1444, n.provinces_1444];
  if (!n.symbols.length) {
    lines.push([...base, ...Array(33).fill(''), q(n.missing.state), q(n.missing.reason)].join(','));
    continue;
  }
  for (const s of n.symbols)
    lines.push([...base, s.file, s.kind, s.role, s.primary, s.class, q(s.class_reason), s.human_review.status, q(s.human_review.reviewer), s.human_review.date, q(s.human_review.note),
      s.proposed_decision, q(s.review_notes), s.historical_status, s.certainty, q(s.period), s.used, s.attested, q(s.primary_sources.join(' | ')), q(s.commons_title), s.url,
      q(s.institution), q(s.shelfmark), q(s.locator), s.iiif_manifest, q(s.author), q(s.uploader), q(s.credit), q(s.license), q(s.rights_note), s.share_alike, q(s.transformation),
      q(s.problems.join(' | ')), q(s.same_image_as.join(' ')), '', ''].join(','));
}
fs.writeFileSync(path.join(root, 'data/heraldry/review_inventory.csv'), lines.join('\n') + '\n');

// Phase 2.12.1: which sources of the time were looked at in the original (the archive's own reproduction), and which only
// through the description of a file. Phase 2.12 read AG 2760 (e-codices) and Cgm 145 (BSB) for these three.
const CONSULTED = {
  'assets/heraldry/ungheria/coat_of_arms.png': "consultata sull'originale: Zürcher Wappenrolle, SNM AG 2760, 2r (e-codices, IIIF); confronto con BSB Cgm 145, immagine 43",
  'assets/heraldry/castiglia/coat_of_arms.png': "confronto con l'originale: BSB Cgm 145, immagine 44 (stemmario di Grünenberg, circa 1480); la fonte citata dal file non è stata consultata",
  'assets/heraldry/inghilterra/flag.png': "confronto con l'originale: BSB Cgm 145, immagine 47 (stemmario di Grünenberg, circa 1480); la fonte citata dal file non è stata consultata",
};
const consulted = (n, s) => CONSULTED[s.file] || 'non consultata direttamente: solo la descrizione del file e la sua bibliografia';
const INSIGNIA_IT = {
  arms: 'stemma', seal: 'sigillo', emblem: 'insegna', state_flag: 'bandiera dello Stato', communal_flag: 'insegna del Comune', royal_banner: 'stendardo del sovrano',
  dynastic_banner: 'insegna della casa regnante', battle_banner: 'insegna di battaglia', war_flag: 'bandiera di guerra', chart_flag: 'bandiera attribuita dalle carte nautiche',
  ecclesiastical_banner: 'insegna ecclesiastica o di un Ordine', pennant: 'pennone', trade_flag: 'bandiera commerciale', reconstructed_flag: 'bandiera ricostruita', original_banner: 'vessillo originale AETERNUM (non storico)',
};
// Flags in the proper sense (a cloth of the state or the city) against the other insignia on cloth.
const FLAG_TYPES = ['state_flag', 'communal_flag', 'war_flag', 'trade_flag', 'pennant'];
const BANNER_TYPES = ['royal_banner', 'dynastic_banner', 'battle_banner', 'ecclesiastical_banner', 'chart_flag', 'reconstructed_flag'];

// Phase 2.12: the record sheet of the brief for one symbol (fields the registry does not know say so).
const sheetOf = (n, s) => {
  const none = 'non applicabile: disegno moderno su Wikimedia Commons';
  return {
    nazione: n.name, identificativo: n.entity, sigla: n.tag, simbolo: `${s.kind} (${s.primary ? 'principale' : 'secondario'})`,
    tipo_insegna: INSIGNIA_IT[s.insignia] || s.insignia || 'non indicato', perche_questo_tipo: s.insignia_note || '—',
    consultazione_fonte: consulted(n, s),
    ruolo: { state: 'Stato', dynastic: 'casa regnante', ruler: 'sovrano', military: 'militare', city: 'città' }[s.role] || s.role,
    fonte_primaria: s.primary_sources.join('; ') || 'nessuna fonte d\'epoca citata dal file',
    istituzione: s.from_archive ? s.institution : none, segnatura: s.from_archive ? s.shelfmark : none, posizione: s.from_archive ? s.locator : none,
    url: s.url, manifest_iiif: s.iiif_manifest || 'nessuno', datazione_fonte: s.attested || (s.from_archive ? s.attested : 'vedi fonte primaria'),
    datazione_stemma: s.period, periodo_uso: s.used || 'non dichiarato', autore_originale: s.author || 'non indicato',
    caricatore_o_digitalizzatore: s.from_archive ? s.credit : (s.uploader || 'vedi pagina del file'), licenza: s.license,
    condizioni_riuso: s.from_archive ? s.rights_note : `licenza del file su Commons (${s.license})${s.share_alike ? ', condividi allo stesso modo' : ''}`,
    modifiche: s.transformation, classe_documentaria: `${s.class}: ${s.class_reason}`,
    proposta: s.proposed_decision || 'nessuna proposta in questa fase', motivazione: s.review_notes || '—', prove: s.evidence || [],
    limiti_e_dubbi: s.problems, decisione_umana: s.human_review.status,
  };
};

// Phase 2.12.1: the flags and insignia of every nation (data/heraldry/flag_inventory.*). A nation is counted once for each
// measure, whatever the number of its images: five arms and no flag is no flag.
const ROLE_IT = { state: 'Stato', dynastic: 'casa regnante', ruler: 'sovrano', military: 'militare', city: 'città' };
const documented = s => s.class === 'A' || s.class === 'B';
const flagRows = nations.map(n => {
  // Priority 2: flags, insignia and arms are counted among the historical symbols only; an original emblem is said apart.
  const hist = n.symbols.filter(s => s.class !== 'O');
  const flags = hist.filter(s => FLAG_TYPES.includes(s.insignia));
  const banners = hist.filter(s => BANNER_TYPES.includes(s.insignia));
  const arms = hist.filter(s => s.kind === 'coat_of_arms');
  const others = hist.filter(s => s.kind === 'seal' || s.kind === 'emblem');
  const primary = n.symbols[0];
  const original = primary && primary.class === 'O';
  const statusOf = list => !list.length ? (n.symbols.length ? 'mancante' : 'provvisoria (insegna provvisoria nel gioco)')
    : list.some(s => s.human_review.status === 'approved') ? 'verificata da una persona' : 'candidata';
  return {
    id: n.entity, tag: n.tag, nazione: n.name, regione: n.region, priorita: n.priority, in_guerra_1444: n.at_war_1444,
    bandiera: flags.length ? flags.map(s => s.file).join(' ') : 'assente', bandiera_tipo: flags.map(s => INSIGNIA_IT[s.insignia]).join('; '),
    bandiera_stato: statusOf(flags), bandiera_classe: flags.map(s => s.class).join(' '),
    insegna: banners.length ? banners.map(s => s.file).join(' ') : 'assente', insegna_tipo: banners.map(s => INSIGNIA_IT[s.insignia]).join('; '),
    insegna_stato: statusOf(banners), insegna_classe: banners.map(s => s.class).join(' '),
    stemma: arms.length ? arms.map(s => s.file).join(' ') : 'assente', stemma_ruolo: arms.map(s => ROLE_IT[s.role] || s.role).join('; '),
    altri_simboli: others.map(s => (INSIGNIA_IT[s.insignia] || s.kind) + ' ' + s.file).join(' ') || 'nessuno',
    tipo_simbolo: primary ? (INSIGNIA_IT[primary.insignia] || primary.kind) + ' — ' + (ROLE_IT[primary.role] || primary.role) : 'nessuno (insegna provvisoria)',
    fonte: primary ? primary.commons_title + ' ' + primary.url : n.missing.reason,
    datazione: primary ? [primary.period, primary.used && 'uso ' + primary.used, primary.attested && 'attestato ' + primary.attested].filter(Boolean).join(' · ') : 'nessuna',
    licenza: primary ? primary.license + (primary.share_alike ? ' (condividi allo stesso modo)' : '') : 'non applicabile',
    classe_documentaria: primary ? primary.class : 'nessuna',
    revisione_umana: primary ? primary.human_review.status : 'nessun simbolo da rivedere',
    nel_gioco: !primary ? 'insegna provvisoria: colore della mappa in cornice tratteggiata'
      : original ? 'emblema originale AETERNUM (non storico): ' + primary.kind + ' (' + primary.file + ')'
      : 'simbolo storico: ' + (INSIGNIA_IT[primary.insignia] || primary.kind) + ' (' + primary.file + ')',
    bandiera_o_insegna_documentata: [...flags, ...banners].some(documented),
  };
});
const flagSummary = {
  generated_by: 'scripts/heraldry/review_inventory.js (phase 2.12.1)',
  nazioni: flagRows.length,
  // A. Historical coverage: a flag or insignia on cloth, documented (class A or B: a documented reconstruction).
  A_copertura_storica: {
    nazioni_con_bandiera_o_insegna_documentata: flagRows.filter(r => r.bandiera_o_insegna_documentata).length,
    nazioni_con_bandiera_documentata: nations.filter(n => n.symbols.some(s => FLAG_TYPES.includes(s.insignia) && documented(s))).length,
    nazioni_con_insegna_documentata: nations.filter(n => n.symbols.some(s => BANNER_TYPES.includes(s.insignia) && documented(s))).length,
    nazioni_con_bandiera_qualsiasi_classe: flagRows.filter(r => r.bandiera !== 'assente').length,
    nazioni_con_insegna_qualsiasi_classe: flagRows.filter(r => r.insegna !== 'assente').length,
    bandiere_per_tipo: Object.fromEntries([...FLAG_TYPES, ...BANNER_TYPES].map(k => [k, nations.reduce((c, n) => c + n.symbols.filter(s => s.insignia === k).length, 0)])),
  },
  // B. Visual coverage: what the interface shows (the game's own count: script "heraldry inventory").
  B_copertura_visiva: {
    nazioni_con_simbolo_storico: shown.filter(n => n.symbols[0].class !== 'O').length,
    nazioni_con_emblema_originale: shown.filter(n => n.symbols[0].class === 'O').length,
    nazioni_con_insegna_provvisoria: nations.length - shown.length,
    nota: 'ogni nazione senza simbolo mostra l\'insegna provvisoria (game::provisional_mark); lo script "heraldry inventory" del gioco conta le nazioni che non mostrano nulla e fallisce se ce n\'è una',
  },
  // C. Provisional insignia needed: no documented symbol at all.
  C_insegne_provvisorie: nations.length - shown.length,
  nazioni_con_stemma: flagRows.filter(r => r.stemma !== 'assente').length,
  nazioni_con_solo_simboli_dinastici: nations.filter(n => n.symbols.length && n.symbols.every(s => s.role !== 'state' && s.class !== 'O')).length,
  nazioni_con_piu_simboli: nations.filter(n => n.symbols.length > 1).length,
  nazioni_con_stemma_e_senza_bandiera_ne_insegna: flagRows.filter(r => r.stemma !== 'assente' && r.bandiera === 'assente' && r.insegna === 'assente').length,
};
fs.writeFileSync(path.join(root, 'data/heraldry/flag_inventory.json'), JSON.stringify({ summary: flagSummary, nations: flagRows }, null, 1) + '\n');
{
  const cols = Object.keys(flagRows[0]);
  const qq = v => '"' + String(v ?? '').replace(/"/g, '""') + '"';
  fs.writeFileSync(path.join(root, 'data/heraldry/flag_inventory.csv'), [cols.join(','), ...flagRows.map(r => cols.map(k => qq(r[k])).join(','))].join('\n') + '\n');
  const A = flagSummary.A_copertura_storica;
  const md = ['# Bandiere, insegne e stemmi delle nazioni del 1444', '', 'Generato da \x60scripts/heraldry/review_inventory.js\x60 (fase 2.12.1): non modificare a mano.', '',
    '| Misura | Nazioni |', '|---|---:|',
    '| Totale | ' + flagSummary.nazioni + ' |',
    '| A. Bandiera o insegna su drappo documentata (classe A o B) | ' + A.nazioni_con_bandiera_o_insegna_documentata + ' |',
    '| — bandiera (dello Stato, del Comune, di guerra, commerciale, pennone) documentata | ' + A.nazioni_con_bandiera_documentata + ' |',
    '| — altra insegna (stendardo del sovrano, di battaglia, dinastica, ecclesiastica, delle carte nautiche, ricostruita) documentata | ' + A.nazioni_con_insegna_documentata + ' |',
    '| Bandiera, qualsiasi classe | ' + A.nazioni_con_bandiera_qualsiasi_classe + ' |',
    '| Altra insegna su drappo, qualsiasi classe | ' + A.nazioni_con_insegna_qualsiasi_classe + ' |',
    '| Stemma | ' + flagSummary.nazioni_con_stemma + ' |',
    '| Stemma, ma nessuna bandiera né insegna su drappo | ' + flagSummary.nazioni_con_stemma_e_senza_bandiera_ne_insegna + ' |',
    '| Solo simboli della casa regnante | ' + flagSummary.nazioni_con_solo_simboli_dinastici + ' |',
    '| B. Simbolo storico mostrato nel gioco | ' + flagSummary.B_copertura_visiva.nazioni_con_simbolo_storico + ' |',
    '| B. Emblema originale AETERNUM (non storico) mostrato nel gioco | ' + flagSummary.B_copertura_visiva.nazioni_con_emblema_originale + ' |',
    '| B. Insegna provvisoria mostrata nel gioco | ' + flagSummary.B_copertura_visiva.nazioni_con_insegna_provvisoria + ' |',
    '| C. Nazioni che richiedono l\'insegna provvisoria | ' + flagSummary.C_insegne_provvisorie + ' |', '',
    '| Sigla | Nazione | Regione | Bandiera | Altra insegna su drappo | Stemma | Simbolo principale | Classe | Revisione umana | Nel gioco |', '|---|---|---|---|---|---|---|---|---|---|',
    ...flagRows.map(r => '| ' + [r.tag, r.nazione, r.regione,
      r.bandiera === 'assente' ? r.bandiera_stato : r.bandiera_tipo + ' (' + r.bandiera_classe + ')',
      r.insegna === 'assente' ? r.insegna_stato : r.insegna_tipo + ' (' + r.insegna_classe + ')',
      r.stemma === 'assente' ? 'assente' : r.stemma_ruolo, r.tipo_simbolo, r.classe_documentaria, r.revisione_umana, r.nel_gioco.split(':')[0]].join(' | ') + ' |')];
  fs.writeFileSync(path.join(root, 'data/heraldry/flag_inventory.md'), md.join('\n') + '\n');
}
summary.flags = flagSummary;

if (outDir) {
  const out = path.resolve(root, outDir);
  fs.mkdirSync(out, { recursive: true });
  const esc = s => String(s ?? '').replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
  const rel = f => path.relative(out, path.join(root, f)).split(path.sep).join('/');
  const proposalWord = { approve: 'proposta: approvare', reject: 'proposta: respingere', needs_research: 'proposta: da ricercare', '': 'nessuna proposta' };
  // The sheets for contact_sheets.ps1: absolute image paths and the label lines under each.
  const sheets = GROUPS.map(([key, label, test]) => ({
    key, label,
    items: shown.flatMap(n => n.symbols.filter(s => test(n, s)).map(s => ({
      image: path.join(root, s.file),
      lines: [n.name, `${n.tag} · ${n.entity}`, `${s.kind} · ${s.role}${s.primary ? '' : ' (non principale)'}`, `classe ${s.class} · ${s.human_review.status}`,
        key.startsWith('0') ? proposalWord[s.proposed_decision || ''] : (s.primary_sources[0] || s.period || '').slice(0, 80)],
    }))).sort((a, b) => a.lines[0].localeCompare(b.lines[0])),
  }));
  // Comparison: the states with more than one symbol, and the pairs sharing an image.
  const multi = shown.filter(n => n.symbols.length > 1);
  sheets.push({
    key: '9_confronto_piu_simboli', label: 'Confronto: Stati con più simboli e immagini condivise',
    items: [...multi, ...shown.filter(n => n.symbols.some(s => s.same_image_as.length) && !multi.includes(n))].flatMap(n => n.symbols.map(s => ({
      image: path.join(root, s.file),
      lines: [n.name, `${n.tag} · ${s.kind} · ${s.role}`, `classe ${s.class} · ${s.primary ? 'principale' : 'altro simbolo'}`,
        s.same_image_as.length ? 'stessa immagine di ' + s.same_image_as.join(', ') : '', (s.period || '').slice(0, 80)],
    }))),
  });
  fs.writeFileSync(path.join(out, 'contact_sheets.json'), JSON.stringify(sheets, null, 1) + '\n');

  // The record sheets and the decisions file to fill in, for the two priority groups.
  const priority = GROUPS.filter(([k]) => k.startsWith('0'));
  const inPriority = (n, s) => priority.some(([, , test]) => test(n, s));
  const records = shown.flatMap(n => n.symbols.filter(s => inPriority(n, s)).map(s => sheetOf(n, s)));
  fs.writeFileSync(path.join(out, 'schede_gruppi_A_B.json'), JSON.stringify(records, null, 1) + '\n');
  const decisionOf = (n, s) => ({ entity: n.entity, file: s.file, decision: '', reviewer: 'person:', date: '', note: '',
    proposta_assistente: s.proposed_decision || '', motivazione_assistente: s.review_notes || '' });
  fs.writeFileSync(path.join(out, 'decisioni_da_compilare.json'), JSON.stringify({
    $comment: 'Da compilare da una persona: per ogni simbolo decision = approved | rejected | needs_research, reviewer = person:Nome Cognome (o github:login), date = AAAA-MM-GG, note. Poi copiare le righe compilate (senza i campi *_assistente) in data/heraldry/human_review.json, elenco decisions. Le proposte dell\'assistente non sono decisioni.',
    decisions: shown.flatMap(n => n.symbols.filter(s => inPriority(n, s)).map(s => decisionOf(n, s))),
  }, null, 1) + '\n');

  const snippet = (n, s, status) => JSON.stringify({ entity: n.entity, file: s.from_archive ? s.file : title(s.commons_title), decision: status, reviewer: 'person:NOME', date: 'AAAA-MM-GG', note: '' });
  const field = (k, v) => `<tr><th>${esc(k)}</th><td>${esc(Array.isArray(v) ? v.join('; ') : v)}</td></tr>`;
  const card = (n, s, full) => `<figure class="c${s.class}${full ? ' wide' : ''}">` +
    (s.from_archive ? `<div class="pair"><img src="${esc(s.asset_url)}" alt="originale (regione della pagina, dall'archivio)" title="originale: regione della pagina"><img src="${rel(s.file)}" alt="ritaglio nel gioco"></div><span class="cap">a sinistra l'originale (regione richiesta all'archivio), a destra il ritaglio nel gioco</span>`
      : `<img src="${rel(s.file)}" alt="">`) +
    `<figcaption><b>${esc(n.name)}</b> <span>${n.tag} · ${esc(n.entity)} · ${esc(s.kind)} · ${esc(s.role)}${s.primary ? '' : ' · non principale'}</span>` +
    `<em>classe ${s.class}: ${esc(s.class_reason)}</em><span>periodo: ${esc(s.period || '—')}${s.used ? ' · uso ' + esc(s.used) : ''}${s.attested ? ' · attestato ' + esc(s.attested) : ''}</span>` +
    `<span>fonti d'epoca: ${esc(s.primary_sources.join('; ') || 'nessuna citata')}</span>` +
    `<span>${esc(s.license)} · autore: ${esc(s.author || '—')}${s.uploader ? ' · caricatore: ' + esc(s.uploader) : ''}</span><span>${esc(s.transformation)}</span>` +
    (s.problems.length ? `<span class="p">${esc(s.problems.join(' · '))}</span>` : '') +
    (s.proposed_decision ? `<span class="prop">${esc(proposalWord[s.proposed_decision])} (assistente, non è una decisione): ${esc(s.review_notes)}</span>` : '') +
    `<a href="${esc(s.url)}">${esc(s.from_archive ? s.commons_title : title(s.commons_title))}</a><strong>decisione umana: ${esc(s.human_review.status)}${s.human_review.reviewer ? ' — ' + esc(s.human_review.reviewer) + ' ' + esc(s.human_review.date) : ''}</strong>` +
    (full ? `<details><summary>scheda completa</summary><table>${Object.entries(sheetOf(n, s)).map(([k, v]) => field(k, v)).join('')}</table></details>` : '') +
    `<details><summary>decidere</summary>${['approved', 'rejected', 'needs_research'].map(st => `<code>${esc(snippet(n, s, st))}</code>`).join('')}</details></figcaption></figure>\n`;
  let body = '';
  for (const [key, label, test] of GROUPS) {
    const items = shown.flatMap(n => n.symbols.filter(s => test(n, s)).map(s => [n, s])).sort((a, b) => a[0].name.localeCompare(b[0].name));
    body += `<h2 id="${key}">${esc(label)} (${items.length})</h2><img class="sheet" src="sheets/${key}.png" alt="foglio di contatto ${esc(label)}" loading="lazy"><div>${items.map(([n, s]) => card(n, s, key.startsWith('0'))).join('')}</div>`;
  }
  // Phase 2.12.1: flag, arms and other insignia of the same nation side by side, for the two priority groups and every
  // nation with more than one symbol: what each image is (its kind of insignia), whose (state or house) and its class.
  const compareSet = shown.filter(n => n.symbols.some(s => inPriority(n, s)) || n.symbols.length > 1)
    .sort((a, b) => a.priority - b.priority || a.name.localeCompare(b.name));
  const slot = (label, list) => '<td><b>' + label + '</b>' + (list.length ? list.map(s => '<figure class="mini c' + s.class + '"><img src="' + rel(s.file) + '" alt=""><figcaption>' +
    esc(INSIGNIA_IT[s.insignia] || s.kind) + ' · ' + esc(ROLE_IT[s.role] || s.role) + ' · classe ' + s.class + (s.primary ? ' · <i>mostrato nel gioco</i>' : '') +
    '<span>' + esc(s.insignia_note || s.period || '') + '</span><span>' + esc(s.human_review.status) + (s.proposed_decision ? ' · proposta: ' + esc(s.proposed_decision) : '') + '</span></figcaption></figure>').join('')
    : '<p class="none">assente</p>') + '</td>';
  let compare = '';
  for (const n of compareSet)
    compare += '<tr><th>' + esc(n.name) + '<br><small>' + n.tag + ' · ' + esc(n.entity) + '</small></th>' +
      slot('Bandiera', n.symbols.filter(s => FLAG_TYPES.includes(s.insignia))) +
      slot('Altre insegne su drappo', n.symbols.filter(s => BANNER_TYPES.includes(s.insignia))) +
      slot('Stemma', n.symbols.filter(s => s.kind === 'coat_of_arms')) +
      slot('Sigillo o emblema', n.symbols.filter(s => s.kind === 'seal' || s.kind === 'emblem')) + '</tr>\n';
  let missing = '';
  for (const n of nations.filter(x => !x.symbols.length).sort((a, b) => a.priority - b.priority || a.name.localeCompare(b.name)))
    missing += `<tr><td>${n.tag}</td><td>${esc(n.name)}</td><td>${n.priority}</td><td>${n.at_war_1444 ? 'sì' : ''}</td><td>${esc(n.missing.state)}</td><td>${esc(n.missing.reason)}</td>` +
      `<td>${n.missing.for_research.map(x => esc(x.file) + ': ' + esc(x.reason)).join('<br>')}</td></tr>\n`;
  const html = `<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Revisione araldica</title>
<style>body{font:14px/1.45 system-ui;background:#18251F;color:#D8C9A8;margin:24px;max-width:1400px}figure{display:inline-block;width:300px;margin:8px;vertical-align:top;background:#292725;padding:10px}
figure.wide{width:620px}figure.mini{width:150px;margin:4px;padding:4px}figure.mini img{max-width:140px;max-height:90px}.none{opacity:.5}table.cmp td{min-width:160px}img{max-width:280px;max-height:200px;display:block;margin:auto;background:#fff}.pair{display:flex;gap:8px}.pair img{max-width:300px}.cap{display:block;font-size:11px;opacity:.8}
img.sheet{max-width:100%;max-height:none;background:none;margin:8px 0}figcaption span,figcaption em,figcaption a,figcaption strong{display:block;font-size:12px;margin-top:2px}
a{color:#C9A869}.p{color:#e3a07a}.prop{color:#9fc3e6}.cA{border-left:5px solid #6c9}.cB{border-left:5px solid #A58A58}.cC{border-left:5px solid #c96}.cD{border-left:5px solid #c55}
code{display:block;font-size:11px;white-space:pre-wrap;word-break:break-all;background:#18251F;padding:4px;margin:4px 0}table{border-collapse:collapse}td,th{border-bottom:1px solid #444;padding:3px 8px;vertical-align:top;text-align:left;font-size:12px}
ol li{margin:4px 0}</style>
<h1>Revisione araldica</h1>
<p>${summary.symbols} simboli di ${summary.with_symbol} nazioni su ${summary.nations}. Classi documentarie ${esc(JSON.stringify(summary.class))} (calcolate dai campi del registro: dicono che cosa documenta il file, non se il simbolo è giusto).
Revisione umana: <b>${summary.human_review.approved} approvati, ${summary.human_review.rejected} respinti, ${summary.human_review.needs_research} da ricercare, ${summary.human_review.pending_review} in attesa</b>.
Proposte dell'assistente (non decisioni): ${summary.proposals.approve} da approvare, ${summary.proposals.reject} da respingere, ${summary.proposals.needs_research} da ricercare.</p>
<h2>Come decidere</h2><ol>
<li>Aprire la fonte (il link sotto l'immagine: il file su Commons o la scheda dell'archivio) e leggere descrizione, fonte e licenza.</li>
<li>Confrontare il periodo con il 1444: anni d'uso, oppure la data della fonte che lo attesta.</li>
<li>Controllare che il simbolo sia dello Stato (o della sua casa regnante, se così indicato) e non di un omonimo, di un sovrano precedente o di un ramo diverso.</li>
<li>Copiare una delle righe «decidere» in <code>data/heraldry/human_review.json</code> (elenco <code>decisions</code>), oppure compilare <code>decisioni_da_compilare.json</code> per i gruppi A e B, con il proprio nome dopo <code>person:</code> (o <code>github:</code>), la data e una nota: <b>approved</b>, <b>rejected</b> (la nota è il motivo) o <b>needs_research</b>.</li>
<li>Eseguire <code>node scripts/heraldry/build.js .</code>, <code>node scripts/heraldry/build.js . --offline --check</code>, <code>aeternum_heraldry check --report</code> e questo inventario.</li></ol>
<p>Gruppi: ${GROUPS.map(([k, l]) => `<a href="#${k}">${esc(l)}</a>`).join(' · ')} · <a href="#per_nazione">bandiera, stemma e insegne per nazione</a> · <a href="#confronto">confronto</a> · <a href="#mancanti">senza simbolo</a></p>
<h2 id="per_nazione">Bandiera, stemma e insegne della stessa nazione (${compareSet.length})</h2><p>Gruppi prioritari e nazioni con più di un simbolo. Il tipo d'insegna viene da <code>data/heraldry/insignia.json</code>: una bandiera vera e propria (dello Stato, del Comune, di guerra, commerciale) è separata dagli stendardi del sovrano, dalle insegne di battaglia o dinastiche e dalle bandiere che le carte nautiche attribuiscono a Stati lontani. Le nazioni senza simbolo mostrano nel gioco l'insegna provvisoria (colore della mappa in cornice tratteggiata), che non è un asset.</p><table class="cmp">${compare}</table>
${body}<h2 id="confronto">Confronto: Stati con più simboli e immagini condivise</h2><img class="sheet" src="sheets/9_confronto_piu_simboli.png" alt="foglio di confronto" loading="lazy">
<h2 id="mancanti">Nazioni senza simbolo (${summary.without_symbol})</h2><table><tr><th>Sigla</th><th>Nome</th><th>Priorità</th><th>In guerra 1444</th><th>Stato</th><th>Motivo</th><th>Candidati da riprendere</th></tr>${missing}</table>`;
  fs.writeFileSync(path.join(out, 'review.html'), html);
}
console.log(JSON.stringify(summary, null, 1));
