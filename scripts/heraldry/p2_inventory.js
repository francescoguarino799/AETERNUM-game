#!/usr/bin/env node
// Priority 2 (docs/reports/heraldry/PHASE_P2_INVENTORY.md): the definitive inventory of the nations' visual identity.
// One row per nation of the 1444 campaign, keyed by its stable entity id (never by its name): who it is, where, what
// kind of polity, which symbol the game shows, where the symbol comes from, its documentary class (A–D) and the human
// review, kept apart. Then the candidate anomalies (A–G of the brief) found by mechanical rules: the rules only point
// at what to look at, the decision is written in PHASE_P2_ASSIGNMENT_FIXES.md and, when it changes data, in review.js.
// Counts are of their own unit: nations, symbols (registry entries) and image files are never added together.
//
//   node scripts/heraldry/p2_inventory.js [root] [--out=DIR]   (default DIR artifacts/phase-p2-national-identity/inventory)
'use strict';
const fs = require('fs');
const path = require('path');

const args = process.argv.slice(2);
const root = path.resolve(args.find(a => !a.startsWith('--')) || '.');
const out = path.resolve(root, (args.find(a => a.startsWith('--out=')) || '--out=artifacts/phase-p2-national-identity/inventory').slice(6));
const read = rel => JSON.parse(fs.readFileSync(path.join(root, rel), 'utf8'));

const campaign = read('data/campaigns/world_1444/campaign.json');
const registry = read('data/heraldry/heraldry.json');
const records = new Map(Object.values(registry.records).flat().map(r => [r.entity, r]));
const reviewInv = new Map(read('data/heraldry/review_inventory.json').nations.map(n => [n.entity, n]));
const humanFile = read('data/heraldry/human_review.json');
const human = (humanFile.decisions || humanFile.reviews || []).filter(d => /^(person|github):/.test(d.reviewer || ''));
const proposals = read('data/heraldry/review_proposals.json').proposals || [];
const quality = new Map(read('data/heraldry/image_quality.json').images.map(q => [q.file, q]));

// The macro-areas of the brief, from the campaign's own regions (every region falls in exactly one).
const AREA = {
  'europe/francia': 'Europa occidentale', 'europe/isole_britanniche': 'Europa occidentale', 'europe/iberia': 'Europa occidentale',
  'europe/paesi_bassi': 'Europa occidentale', 'europe/scandinavia': 'Europa settentrionale', 'europe/baltico': 'Europa settentrionale',
  'europe/impero': 'Europa centrale', 'europe/europa_centrale': 'Europa centrale', 'europe/europa_orientale': 'Europa orientale',
  'europe/balcani': 'Balcani', 'europe/italia': 'Mediterraneo (Italia)', 'asia/anatolia_levante': 'Medio Oriente', 'asia/caucaso': 'Medio Oriente',
  'africa/maghreb': 'Nord Africa', 'africa/egitto_nubia': 'Nord Africa', 'africa/sahel': 'Africa subsahariana',
  'africa/africa_occidentale': 'Africa subsahariana', 'africa/corno': 'Africa subsahariana', 'africa/africa_centrale': 'Africa subsahariana',
  'africa/grandi_laghi': 'Africa subsahariana', 'africa/africa_orientale': 'Africa subsahariana', 'africa/africa_meridionale': 'Africa subsahariana',
  'asia/iran_asia_centrale': 'Asia centrale e Iran', 'asia/siberia': 'Asia centrale e Iran', 'asia/cina_tibet_mongolia': 'Asia orientale',
  'asia/corea_giappone': 'Asia orientale', 'asia/subcontinente': 'Asia meridionale', 'asia/sudest_continentale': 'Sud-est asiatico',
  'asia/sudest_marittimo': 'Sud-est asiatico', 'oceania/micronesia': 'Oceania', 'oceania/polinesia': 'Oceania',
  'north_america/nord_america': 'Nord America', 'mesoamerica/messico_centrale_meridionale': 'America centrale',
  'mesoamerica/america_centrale': 'America centrale', 'south_america/ande': 'Sud America', 'south_america/caraibi_continentali': 'Sud America',
};
const AREAS = ['Europa occidentale', 'Europa settentrionale', 'Europa centrale', 'Europa orientale', 'Balcani', 'Mediterraneo (Italia)',
  'Medio Oriente', 'Nord Africa', 'Africa subsahariana', 'Asia centrale e Iran', 'Asia orientale', 'Asia meridionale', 'Sud-est asiatico',
  'Oceania', 'Nord America', 'America centrale', 'Sud America'];
// The political forms, grouped for the choice of a symbol (a type of polity is not a description only: it decides which
// tradition of symbols fits).
const POLITY = {
  kingdom: 'regno', empire: 'impero', alliance_empire: 'impero', duchy: 'ducato', grand_duchy: 'ducato', county: 'contea', marquisate: 'contea',
  landgraviate: 'contea', march: 'contea', principality: 'principato', grand_principality: 'principato', co_principality: 'principato',
  despotate: 'principato', electorate: 'principato', lordship: 'signoria', military_lordship: 'signoria', prince_bishopric: 'principato ecclesiastico',
  theocracy: 'teocrazia', military_order: 'ordine militare', republic: 'repubblica', city_state: 'città-Stato', league: 'lega', confederation: 'confederazione',
  tribal_confederation: 'confederazione tribale', sultanate: 'sultanato', beylik: 'beilicato', emirate: 'emirato', khanate: 'khanato',
  shogunate: 'shogunato', chiefdom: 'potentato (chiefdom)', personal_union: 'unione personale', merchant_company: 'compagnia mercantile', colony: 'colonia',
};

const KIND_IT = { coat_of_arms: 'stemma', flag: 'bandiera o vessillo', seal: 'sigillo', emblem: 'insegna o emblema' };
// Year bounds of an EDTF value as stored ("1385", "14XX", "15XX"): [from, to].
const bounds = v => {
  if (!v) return null;
  const m = String(v).match(/^(\d{2})(\d|X)(\d|X)/);
  if (!m) return null;
  const lo = +(m[1] + (m[2] === 'X' ? '0' : m[2]) + (m[3] === 'X' ? '0' : m[3]));
  const hi = +(m[1] + (m[2] === 'X' ? '9' : m[2]) + (m[3] === 'X' ? '9' : m[3]));
  return [lo, hi];
};

// A person's decision on a symbol: by registry path, or by the Commons title (with or without "File:"), as review.js and
// review_inventory.js match it.
const bare = t => String(t || '').replace(/^File:/, '');
const humanOf = (entity, s) => {
  const d = human.filter(x => x.entity === entity && (x.file === s.file || (s.source?.commons_title && bare(x.file) === bare(s.source.commons_title))));
  return d.length ? d[d.length - 1] : null;
};

const rows = [], anomalies = [];
const flag = (entity, file, code, what, rule) => anomalies.push({ entity, file, code, what, rule });
const shaSeen = new Map();
for (const r of records.values()) for (const s of r.symbols || []) (shaSeen.get(s.sha256) || shaSeen.set(s.sha256, []).get(s.sha256)).push(r.entity);
const wikidataSeen = new Map();
for (const n of campaign.nations) {
  const q = records.get(n.entity)?.external_ids?.wikidata;
  if (q) (wikidataSeen.get(q) || wikidataSeen.set(q, []).get(q)).push(n.entity);
}

for (const n of campaign.nations) {
  const rec = records.get(n.entity);
  const inv = reviewInv.get(n.entity) || {};
  // The historical symbols are what the anomaly rules look at; an original emblem of the project (Priority 2) is apart.
  const allSymbols = rec?.symbols || [];
  const symbols = allSymbols.filter(s => s.source?.found_via !== 'aeternum_original');
  const originalSym = allSymbols.find(s => s.source?.found_via === 'aeternum_original') || null;
  const invPrimary = (inv.symbols || []).find(s => s.primary) || null;
  const primary = invPrimary ? allSymbols.find(s => s.file === invPrimary.file) : null;
  const byOriginal = !!primary && primary === originalSym;
  const area = AREA[n.region] || '(regione sconosciuta: ' + n.region + ')';
  const src = primary?.source || {};
  const sourceText = !primary ? '' : byOriginal ? `AETERNUM, emblema originale (${src.design_file})` : src.found_via === 'archive' ? `${src.institution}, ${src.shelfmark}` :
    src.found_via === 'project_design' ? 'disegno del progetto da blasonatura' : src.found_via === 'figma_ai' ? 'Figma AI (studio araldico)' :
    src.commons_title ? `Wikimedia Commons: ${src.commons_title}` : (src.repository || '');
  const hr = primary ? humanOf(n.entity, primary) : null;
  const proposal = primary ? proposals.find(p => p.entity === n.entity && p.file === primary.file) : null;
  const problems = [];
  if (!rec) { problems.push('E: nessun record nel registro'); flag(n.entity, '', 'E', 'nessun record nel registro', 'record'); }
  if (!symbols.length) problems.push(originalSym ? 'F: nessun simbolo storico (mostrato l\'emblema originale AETERNUM)' : 'F: nessun simbolo (insegna provvisoria)');
  for (const s of symbols) {
    const where = s.file.split('/').pop();
    const used = [bounds(s.used_from), bounds(s.used_to)], att = [bounds(s.attested_from), bounds(s.attested_to)];
    if ((used[0] && used[0][0] > 1444) || (used[1] && used[1][1] < 1444)) {
      problems.push(`B: ${where} in uso ${s.used_from}–${s.used_to}`);
      flag(n.entity, s.file, 'B', `periodo d'uso ${s.used_from}–${s.used_to} che non comprende il 1444`, 'used');
    } else if (!s.used_from && att[0] && att[0][0] >= 1500) {
      problems.push(`B: ${where} attestato solo dal ${s.attested_from}`);
      flag(n.entity, s.file, 'B', `attestato solo dal ${s.attested_from}`, 'attested');
    }
    if (/\b(XVI|XVII|XVIII|XIX|XX)\b|\b1[5-9]\d\d\b/.test(s.period || '') && !s.used_from && !s.attested_from)
      flag(n.entity, s.file, 'B', `il periodo cita un secolo o un anno successivo: «${(s.period || '').slice(0, 140)}»`, 'period_text');
    if ((shaSeen.get(s.sha256) || []).length > 1) {
      problems.push(`D: ${where} uguale a ${shaSeen.get(s.sha256).filter(e => e !== n.entity).join(', ')}`);
      flag(n.entity, s.file, 'D', `stessa immagine di ${shaSeen.get(s.sha256).filter(e => e !== n.entity).join(', ')}`, 'same_image');
    }
    const q = quality.get(s.file);
    if (q && q.issues && q.issues.length) {
      problems.push(`G: ${where} ${q.issues.join(', ')}`);
      flag(n.entity, s.file, 'G', `qualità: ${q.issues.join(', ')} (${q.width}×${q.height})`, 'quality');
    }
    if (s.role === 'ruler' && primary === s) flag(n.entity, s.file, 'A', 'le armi personali del sovrano sono il simbolo principale', 'ruler_primary');
  }
  if (primary && primary.role === 'dynastic') problems.push('A?: il simbolo principale è della casa regnante, non dello Stato (dichiarato)');
  if (invPrimary && invPrimary.class === 'D') {
    problems.push('C: classe D, solo la descrizione del file');
    flag(n.entity, invPrimary.file, 'C', 'simbolo principale di classe D (solo la descrizione del file)', 'class_D');
  }
  const q = rec?.external_ids?.wikidata;
  if (q && (wikidataSeen.get(q) || []).length > 1) {
    problems.push(`A?: Wikidata ${q} condiviso con ${wikidataSeen.get(q).filter(e => e !== n.entity).join(', ')}`);
    flag(n.entity, '', 'A', `stesso elemento Wikidata ${q} di ${wikidataSeen.get(q).filter(e => e !== n.entity).join(', ')}`, 'shared_wikidata');
  }
  rows.push({
    id: n.entity, tag: n.tag, name: n.name, historical_name: rec?.name && rec.name !== n.name ? rec.name : '', area, region: n.region, polity: POLITY[n.type] || n.type, type: n.type,
    government: n.government || '', provinces_1444: inv.provinces_1444 ?? null, at_war_1444: !!inv.at_war_1444, priority: inv.priority ?? null,
    emblem: byOriginal ? 'originale AETERNUM' : primary ? 'storico' : 'insegna provvisoria',
    symbols: symbols.length, symbol_kinds: [...new Set(symbols.map(s => s.kind))].join('+'),
    original_asset: originalSym?.file || '', original_form: originalSym ? (originalSym.source.attribution.match(/: ([^,]+),/) || [])[1] || '' : '',
    primary_kind: primary ? KIND_IT[primary.kind] : '', primary_role: primary?.role || '', insignia: primary?.insignia || '',
    period: primary?.period || '', used: primary && (primary.used_from || primary.used_to) ? `${primary.used_from}–${primary.used_to}` : '',
    attested: primary && (primary.attested_from || primary.attested_to) ? `${primary.attested_from}–${primary.attested_to}` : '',
    asset: primary?.file || '', design_type: primary?.design_type || '', source: sourceText, license: src.license || '',
    historical_status: byOriginal ? 'ORIGINALE_AETERNUM' : primary?.historical_status || 'MANCANTE', class: invPrimary?.class || '', class_reason: invPrimary?.class_reason || '',
    // P2-R: the owner's acceptance for use in the game, apart from the historical review.
    usage_approval: primary?.usage_approval ? `approved (${primary.usage_approval.authority}, ${primary.usage_approval.date})` : '',
    human_review: primary ? (hr ? hr.decision : 'pending_review') : '', human_reviewer: hr?.reviewer || '',
    assistant_proposal: proposal ? proposal.proposed_decision : '',
    missing_reason: !symbols.length ? (rec?.missing_reason || '') : '',
    problems: problems.join(' | '),
    proposed_solution: !symbols.length ? (originalSym ? 'emblema originale AETERNUM creato e dichiarato (in attesa di revisione umana); ricercare un simbolo storico che lo sostituisca'
      : 'emblema originale AETERNUM dichiarato (nessuna fonte isolabile), revisione umana in attesa') :
      problems.some(p => p.startsWith('B') || p.startsWith('C')) ? 'mantenere e ricercare una fonte migliore (pending_review)' : 'mantenere (pending_review)',
  });
}

// Baseline: each count in its own unit.
const campaignIds = new Set(campaign.nations.map(n => n.entity));
const campaignAll = [...records.values()].filter(r => campaignIds.has(r.entity)).flatMap(r => r.symbols || []);
const campaignSymbols = campaignAll.filter(s => s.source?.found_via !== 'aeternum_original');  // historical symbols
const campaignOriginals = campaignAll.filter(s => s.source?.found_via === 'aeternum_original');
const by = (list, f) => list.reduce((m, x) => (m[f(x)] = (m[f(x)] || 0) + 1, m), {});
const baseline = {
  date: new Date().toISOString().slice(0, 10),
  registry: { records: records.size, symbols: [...records.values()].reduce((a, r) => a + (r.symbols || []).length, 0),
    records_outside_campaign: [...records.keys()].filter(e => !campaignIds.has(e)) },
  emblems: { historical: rows.filter(r => r.emblem === 'storico').length, original_aeternum: rows.filter(r => r.emblem === 'originale AETERNUM').length,
    provisional_mark: rows.filter(r => r.emblem === 'insegna provvisoria').length,
    original_symbols: campaignOriginals.length, original_by_kind: by(campaignOriginals, s => s.kind) },
  nations: { total: campaign.nations.length, with_symbol: rows.filter(r => r.symbols).length, without_symbol: rows.filter(r => !r.symbols).length,
    primary_state: rows.filter(r => r.primary_role === 'state').length, primary_dynastic_only: rows.filter(r => r.primary_role === 'dynastic').length },
  symbols_of_campaign_nations: { total: campaignSymbols.length, distinct_files: new Set(campaignSymbols.map(s => s.file)).size,
    distinct_images: new Set(campaignSymbols.map(s => s.sha256)).size, by_kind: by(campaignSymbols, s => s.kind), by_role: by(campaignSymbols, s => s.role),
    by_design_type: by(campaignSymbols, s => s.design_type || 'unstated'), by_historical_status: by(campaignSymbols, s => s.historical_status),
    by_source: by(campaignSymbols, s => s.source?.found_via || '?'),
    human_review: { pending_review: campaignSymbols.length - human.length, decisions_by_a_person: human.length } },
  primary_class: by(rows.filter(r => r.class), r => r.class),
  anomalies: by(anomalies, a => a.code),
  by_area: Object.fromEntries(AREAS.map(a => [a, { nations: rows.filter(r => r.area === a).length, with_symbol: rows.filter(r => r.area === a && r.symbols).length }])),
  by_polity: Object.fromEntries(Object.entries(by(rows, r => r.polity)).sort((a, b) => b[1] - a[1])),
};

fs.mkdirSync(out, { recursive: true });
fs.writeFileSync(path.join(out, 'inventory.json'), JSON.stringify({ generated_by: 'scripts/heraldry/p2_inventory.js', baseline, nations: rows }, null, 1) + '\n');
const cols = Object.keys(rows[0]);
const csv = v => /[",\n;]/.test(String(v ?? '')) ? '"' + String(v ?? '').replace(/"/g, '""') + '"' : String(v ?? '');
fs.writeFileSync(path.join(out, 'inventory.csv'), [cols.join(','), ...rows.map(r => cols.map(c => csv(r[c])).join(','))].join('\n') + '\n');
fs.writeFileSync(path.join(out, 'anomaly_candidates.json'), JSON.stringify(anomalies, null, 1) + '\n');
console.log(JSON.stringify(baseline, null, 1));
