#!/usr/bin/env node
// Phase 5.2: census of the provinces that the 1444 scenario leaves without an owner.
//
//   node scripts/history/census_1444.js [ROOT] --check          compare with the files, write nothing
//   node scripts/history/census_1444.js [ROOT] --write          create the files (refuses to overwrite)
//   node scripts/history/census_1444.js [ROOT] --write --force  overwrite (destroys later edits: the CI
//                                                                history check then rejects the change)
//
// Inputs (all already in the repository): data/campaigns/world_1444/campaign.json (owners,
// attribution of phase 2.5), data/history/1444/{territory,peoples,regions}.json, the world map
// (data/world/provinces/{mondo,italia_pilota}/provinces.geojson) and the coasts of
// data/world/provinces/mari/navigation.json. Output: data/history/research/census_1444_<macroregion>.json,
// schema aeternum-research/1 with the "census" section (docs/history/HISTORICAL_PROVENANCE_SCHEMA.md §8).
//
// Nothing here assigns an owner. Every record starts from what phase 2.5 recorded, as draft
// claims; the only judgements made in phase 5.2 are the readings of the sources cited for the
// "uninhabited" provinces (REVIEWS below), made by assistant:claude and never approvals.
// Output is canonical (keys sorted, two-space indent): the same inputs give the same bytes.

'use strict';
const fs = require('fs');
const path = require('path');

const args = process.argv.slice(2);
const root = path.resolve(args.find((a) => !a.startsWith('--')) || '.');
const mode = args.includes('--write') ? 'write' : args.includes('--check') ? 'check' : null;
const force = args.includes('--force');
if (!mode) {
  console.error('usage: census_1444.js [ROOT] --check | --write [--force]');
  process.exit(2);
}

const DATE = '2026-12-16';
const SCRIPT = 'script:census_1444';
const ASSISTANT = 'assistant:claude';
const read = (rel) => JSON.parse(fs.readFileSync(path.join(root, rel), 'utf8'));

// --- geography -------------------------------------------------------------

const CONTINENT = {
  europe: 'europe', africa: 'africa', asia: 'asia', north_america: 'north_america', mesoamerica: 'north_america',
  south_america: 'south_america', oceania: 'oceania', remote: 'antarctica_and_remote_islands',
};
// Subregions of regions.json -> the 13 areas of the 5.1 inventory ('' = outside it).
const AREA = {
  'africa/maghreb': 'west_africa_sahel', 'africa/egitto_nubia': 'central_east_africa', 'africa/corno': 'central_east_africa',
  'africa/sahel': 'west_africa_sahel', 'africa/africa_occidentale': 'west_africa_sahel',
  'africa/africa_centrale': 'central_east_africa', 'africa/grandi_laghi': 'central_east_africa',
  'africa/africa_orientale': 'central_east_africa', 'africa/africa_meridionale': 'southern_africa_madagascar',
  'africa/oceano_indiano_africano': 'southern_africa_madagascar',
  'asia/iran_asia_centrale': 'central_asia_siberia', 'asia/siberia': 'central_asia_siberia',
  'asia/subcontinente': 'south_asia', 'asia/cina_tibet_mongolia': 'east_asia', 'asia/corea_giappone': 'east_asia',
  'asia/sudest_continentale': 'southeast_asia', 'asia/sudest_marittimo': 'southeast_asia',
  'north_america/nord_america': 'north_america', 'north_america/messico_settentrionale': 'north_america',
  'north_america/artico_nordamericano': 'arctic',
  'mesoamerica/messico_centrale_meridionale': 'mesoamerica_caribbean', 'mesoamerica/america_centrale': 'mesoamerica_caribbean',
  'mesoamerica/caraibi': 'mesoamerica_caribbean',
  'south_america/ande': 'andes', 'south_america/caraibi_continentali': 'rest_of_south_america',
  'south_america/amazzonia_plata': 'rest_of_south_america', 'south_america/cono_sud': 'rest_of_south_america',
  'oceania/australia': 'oceania', 'oceania/melanesia': 'oceania', 'oceania/micronesia': 'oceania', 'oceania/polinesia': 'oceania',
};
const AREA_BY_PROVINCE = { nor_svalbard: 'arctic' };  // a remote island inside an area of the inventory
const AREA_NAME = {
  mesoamerica_caribbean: 'Mesoamerica e Caraibi', andes: 'Ande', north_america: 'Nord America',
  rest_of_south_america: 'Resto del Sud America', west_africa_sahel: 'Africa occidentale e Sahel',
  central_east_africa: 'Africa centrale e orientale', southern_africa_madagascar: 'Africa australe e Madagascar',
  east_asia: 'Asia orientale', south_asia: 'Asia meridionale', southeast_asia: 'Sud-est asiatico',
  central_asia_siberia: 'Asia centrale e Siberia', oceania: 'Oceania', arctic: 'Regioni artiche',
};

// --- reviews of the sources cited for "uninhabited" (phase 5.2) ------------
//
// Each entry records what the cited revision says, read in full text by assistant:claude on
// 2026-12-16. "supports": provinces whose absence of settlement before European arrival the
// revision states; everything else in the rule stays undocumented.
const REVIEWS = {
  't.uninhabited.bermuda': {
    status: 'researching', confidence: 'medium', supports: ['bermuda'],
    quote: 'It had no Indigenous population when it was discovered. / When discovered, Bermuda was uninhabited by humans',
  },
  't.uninhabited.flk_falkland_islands': {
    status: 'researching', confidence: 'medium', supports: ['flk_falkland_islands'],
    quote: 'The islands are believed to have been uninhabited prior to European discovery in the 17th century',
  },
  't.uninhabited.fra_la_reunion': {
    status: 'researching', confidence: 'medium', supports: ['fra_la_reunion'],
    quote: 'Before the arrival of French colonial subjects and immigrants in the 17th century, Réunion was an uninhabited island',
  },
  't.uninhabited.gnq_annobon': {
    status: 'researching', confidence: 'medium', supports: ['gnq_annobon'],
    quote: 'It was apparently uninhabited until colonized under the Portuguese from 1474',
  },
  't.uninhabited.region.stp': {
    status: 'researching', confidence: 'medium', supports: ['sao_tome_and_principe'],
    quote: 'The islands were uninhabited until Portuguese explorers João de Santarém and Pedro Escobar discovered them on 21 December 1470',
  },
  't.uninhabited.cayman_islands': {
    status: 'researching', confidence: 'low', supports: [],
    quote: 'Evidence has not been found that the islands were occupied before the arrival of the Europeans',
    why: 'la revisione dice che non sono state trovate prove di occupazione: è un\'assenza di prove, non una prova di assenza',
  },
  't.uninhabited.ecu_galapagos': {
    status: 'disputed', confidence: 'low', supports: [],
    quote: 'There is no firm evidence that Polynesians or the Indigenous peoples of South America reached the islands before their accidental discovery / Whether Polynesians or the indigenous peoples of South America ever made it to the islands is disputed',
    controversy: 'La revisione citata dichiara discusso il raggiungimento delle isole da parte di polinesiani o di popoli sudamericani prima della scoperta europea.',
    unknowns: 'Esistenza e datazione di eventuali visite precolombiane.',
    alternative: 'Visite precolombiane di polinesiani o di popoli sudamericani prima della scoperta europea.',
  },
  't.uninhabited.aus_macquarie_island': {
    status: 'disputed', confidence: 'low', supports: [],
    quote: 'Norfolk Island was uninhabited when first settled by Europeans, but evidence of earlier habitation was obvious / in the 13th or 14th century the island was settled by East Polynesian seafarers',
    controversy: 'Per Norfolk la revisione citata riporta un insediamento polinesiano del XIII–XIV secolo senza data di abbandono; per le altre province della regola (Ashmore e Cartier, Macquarie, Lord Howe, isole del Mar dei Coralli, territori dell\'Oceano Indiano) non dice nulla.',
    unknowns: 'Data di abbandono dell\'insediamento polinesiano di Norfolk; condizione delle altre isole nel 1444.',
    alternative: 'Insediamento polinesiano di Norfolk ancora presente, o abbandonato da poco, nel 1444.',
  },
  't.uninhabited.nzl_auckland_islands': {
    status: 'disputed', confidence: 'low', supports: [],
    quote: 'These islands were uninhabited at the time of European discovery, nonetheless, there is evidence of Māori and/or Polynesian visits to some of the island groups / Traces of Polynesian settlement, possibly dating to the 13th century, have been found by archaeologists on Enderby Island',
    controversy: 'La revisione citata parla del gruppo delle isole subantartiche alla scoperta europea (XIX secolo), riporta visite polinesiane e tracce di insediamento del XIII secolo alle Auckland; la condizione del 1444 non è stabilita.',
    unknowns: 'Durata delle frequentazioni polinesiane; condizione di ogni gruppo di isole nel 1444.',
    alternative: 'Frequentazione o insediamento polinesiano di alcune isole subantartiche nel XV secolo.',
  },
  't.uninhabited.spratly_is': {
    status: 'disputed', confidence: 'low', supports: [],
    quote: 'Ancestors of Moro people were the owners of Spratly Islands prior to the arrival of the Spanish colonials in the 16th century, according to the Sultan of Sulu',
    controversy: 'La revisione citata descrive le isole come «largely uninhabited» al presente e riporta una rivendicazione di uso ancestrale da parte dei moro, attribuita al sultano di Sulu tramite un giornale locale.',
    unknowns: 'Frequentazione delle isole da parte di pescatori e marinai nel XV secolo.',
    alternative: 'Uso ancestrale delle isole da parte dei moro prima del XVI secolo.',
  },
  't.uninhabited.ata_antarctica': {
    status: 'needs_revision', confidence: 'insufficient', supports: [],
    why: 'la revisione citata (voce «Uninhabited island») definisce il concetto di isola disabitata e non tratta nessuna delle tredici province della regola',
  },
  't.uninhabited.mauritius': {
    status: 'needs_revision', confidence: 'insufficient', supports: [],
    why: 'la revisione citata racconta la scoperta portoghese e la conoscenza araba di Mauritius senza affermare l\'assenza di abitanti; non tratta le Seychelles',
  },
  't.uninhabited.nor_svalbard': {
    status: 'needs_revision', confidence: 'insufficient', supports: [],
    why: 'la revisione citata non tratta lo stato delle Svalbard prima della scoperta e non tratta l\'isola Bouvet',
  },
  't.uninhabited.chn_paracel_islands': {
    status: 'needs_revision', confidence: 'insufficient', supports: [],
    why: 'la revisione citata non tratta la presenza umana nelle Paracel prima dell\'età moderna',
  },
  't.uninhabited.col_san_andres_y_providencia': {
    status: 'needs_revision', confidence: 'insufficient', supports: [],
    why: 'la revisione citata non tratta il periodo precoloniale delle isole',
  },
  't.uninhabited.united_states_minor_outlying_islands': {
    status: 'needs_revision', confidence: 'insufficient', supports: [],
    why: 'la revisione citata parla solo dell\'assenza di una popolazione indigena in età moderna',
  },
  't.uninhabited.ven_venezuela_ven_99': {
    status: 'needs_revision', confidence: 'insufficient', supports: [],
    why: 'la revisione citata è la voce generale sul Venezuela e non tratta questa provincia',
  },
};

// --- helpers ----------------------------------------------------------------

function canonical(value) {
  if (Array.isArray(value)) return value.map(canonical);
  if (value && typeof value === 'object') {
    const out = {};
    for (const key of Object.keys(value).sort()) {
      if (value[key] !== undefined) out[key] = canonical(value[key]);
    }
    return out;
  }
  return value;
}
const serialize = (value) => JSON.stringify(canonical(value), null, 2) + '\n';
const byId = (a, b) => (a.id < b.id ? -1 : a.id > b.id ? 1 : 0);
const capConfidence = (c) => (c === 'high' ? 'medium' : c);  // one encyclopaedic source: never more than medium
const rank = { insufficient: 0, low: 1, medium: 2, high: 3 };
const lower = (a, b) => (rank[a] <= rank[b] ? a : b);

function parseSource(text) {
  const m = /^Wikipedia \(en\): (.+) \(rev\. (\d+)\)$/.exec(text || '');
  if (!m) throw new Error('unexpected source format: ' + text);
  return { title: m[1], rev: m[2] };
}

function citation(src, note) {
  return {
    locator: { document: src.title, resource_id: 'rev. ' + src.rev, url: 'https://en.wikipedia.org/w/index.php?oldid=' + src.rev },
    note,
    source: 'wikipedia_en',
  };
}

function event(revision, from, to, by, note) {
  return { at: DATE, by, from, note, revision, to };
}

// --- load -------------------------------------------------------------------

const campaign = read('data/campaigns/world_1444/campaign.json');
const territory = read('data/history/1444/territory.json');
const peoples = read('data/history/1444/peoples.json');
const regions = read('data/history/1444/regions.json');
const navigation = read('data/world/provinces/mari/navigation.json');
const features = {};
for (const set of ['mondo', 'italia_pilota']) {
  for (const f of read(`data/world/provinces/${set}/provinces.geojson`).features) features[f.properties.id] = f.properties;
}
const coastal = new Set(navigation.coasts.map((c) => c.province));
const rules = Object.fromEntries(territory.rules.map((r) => [r.id, r]));
const people = Object.fromEntries(peoples.peoples.map((p) => [p.id, p]));

const byCountry = {}, byProvince = {};
for (const m of regions.macroregions) {
  for (const s of m.subregions) {
    for (const c of s.countries) byCountry[c] = [m.id, s.id];
    for (const p of s.provinces || []) byProvince[p] = [m.id, s.id];
  }
}

const targets = Object.keys(campaign.provinces).filter((id) => !campaign.provinces[id].owner).sort();
const place = {};
for (const id of targets) {
  const f = features[id];
  if (!f) throw new Error('province without geometry: ' + id);
  const where = byProvince[id] || byCountry[f.region_id];  // explicit lists win over country lists
  if (!where) throw new Error('province without subregion: ' + id);
  place[id] = { macro: where[0], sub: where[1], feature: f };
}

// --- claims and entities, one claim per rule and people ----------------------

const files = {};  // macroregion -> {entities, claims, census}
const file = (macro) => (files[macro] = files[macro] || { census: [], claims: [], entities: new Map() });
const ruleProvinces = {};
for (const id of targets) (ruleProvinces[campaign.provinces[id].rule] = ruleProvinces[campaign.provinces[id].rule] || []).push(id);
const claimsOf = {};  // province -> claim ids
const claimInfo = {};  // claim id -> {confidence, localization, status}

for (const ruleId of Object.keys(ruleProvinces).sort()) {
  const rule = rules[ruleId];
  if (!rule) throw new Error('rule not in territory.json: ' + ruleId);
  const provinces = ruleProvinces[ruleId];
  const sources = new Set(provinces.map((p) => campaign.provinces[p].sources.join('|')));
  if (sources.size !== 1) throw new Error('rule with different sources per province: ' + ruleId);
  const src = parseSource(campaign.provinces[provinces[0]].sources[0]);
  const status25 = rule.owner_status;
  const regional = !!(rule.match && rule.match.region);
  const review = REVIEWS[ruleId];
  const host = file(place[provinces[0]].macro);
  const base = ruleId.replace(/^t\./, 'c1444.');
  const notes25 = rule.notes ? ' Nota della Fase 2.5: ' + rule.notes : '';
  const capped = rule.confidence === 'high' ? ' Confidenza della Fase 2.5 «high» ridotta a «medium»: una sola fonte enciclopedica.' : '';
  const imported = `Importata dalla regola ${ruleId} (owner_status ${status25}) del dataset della Fase 2.5: la fonte è citata per titolo e revisione, ma la Fase 2.5 non ne ha confrontato il contenuto con questa affermazione.`;
  const history = [event(1, 'draft', 'draft', SCRIPT, `creata dal censimento della Fase 5.2 a partire dalla regola ${ruleId}`)];

  const subjects = (rule.peoples || []).length ? rule.peoples : [null];
  for (const pid of subjects) {
    let claim;
    if (pid) {
      const p = people[pid];
      if (!p) throw new Error('unknown people ' + pid + ' in ' + ruleId);
      const entityId = 'people.' + pid;
      const home = file(p.macroregion);
      if (!home.entities.has(entityId)) {
        home.entities.set(entityId, {
          id: entityId,
          kind: 'people',
          names: [{ form: p.name, rationale: 'Nome italiano adottato dal dataset della Fase 2.5; endonimi e forme attestate da documentare.', type: 'game_convention' }],
          notes: (p.notes ? p.notes + ' ' : '') + `Dataset della Fase 2.5: fonte Wikipedia (en) «${p.sources.map((s) => s.citation).join('», «')}», stato ${p.status}.`,
        });
      }
      claim = {
        category: 'reconstruction',
        id: base + '.' + pid,
        information_type: 'territorial_relation',
        subject: entityId,
        summary: `Presenza di «${p.name}» nelle province della regola ${ruleId} al 1444, secondo il dataset della Fase 2.5`,
        territory: { boundary: 'unknown', localization: regional ? 'regional' : 'approximate', relation: status25 === 'contested_frontier' ? 'frequented' : 'inhabited' },
      };
    } else {
      const entityId = 'territory.' + ruleId.replace(/^t\./, '');
      host.entities.set(entityId, {
        id: entityId,
        kind: 'territory',
        names: [{ form: provinces.map((x) => place[x].feature.name).join(', '), rationale: 'Nomi tecnici delle province del gioco: non sono toponimi storici.', type: 'game_convention' }],
        notes: 'Area geografica, non un\'organizzazione: soggetto delle affermazioni sulla presenza umana.',
      });
      claim = {
        category: 'reconstruction',
        id: base,
        information_type: 'human_presence',
        subject: entityId,
        summary: status25 === 'uninhabited'
          ? `Nessun insediamento umano stabile al 1444 nelle province della regola ${ruleId}, secondo il dataset della Fase 2.5`
          : `Presenza umana incerta al 1444 nelle province della regola ${ruleId}, secondo il dataset della Fase 2.5`,
        territory: { boundary: 'unknown', localization: regional ? 'regional' : 'approximate', relation: 'undocumented' },
      };
    }
    claim.period = { from: '1444', note: 'Stato al 1° gennaio 1444 secondo il dataset della Fase 2.5.', precision: 'year', to: '1444' };
    claim.provinces = provinces.map((x) => ({ fit: regional ? 'uncertain' : 'approximate', province: x }));
    claim.confidence = { overall: capConfidence(rule.confidence) };
    claim.notes = imported + notes25 + capped;
    claim.status = 'draft';
    claim.history = history.slice();
    claim.sources = [citation(src, '')];

    if (review) {
      claim.sources = [citation(src, review.quote ? 'Testo della revisione: «' + review.quote + '»' : '')];
      claim.confidence = { overall: review.confidence };
      claim.history.push(event(2, 'draft', 'researching', ASSISTANT, 'Lettura integrale della revisione citata (Fase 5.2).'));
      if (review.supports.length) {
        // The source speaks of exactly these islands: located precisely, in full.
        claim.territory = { boundary: 'defined', localization: 'precise', relation: 'undocumented' };
        claim.provinces = provinces.map((x) => ({ fit: review.supports.includes(x) ? 'exact' : 'uncertain', province: x }));
        claim.notes += ' Fase 5.2: la revisione citata afferma l\'assenza di abitanti all\'arrivo europeo; lo stato del 1444 ne è dedotto (ricostruzione), da confermare con una fonte specialistica.';
      } else if (review.status === 'disputed') {
        claim.history.push(event(3, 'researching', 'disputed', ASSISTANT, 'La revisione citata non sostiene l\'assenza nel 1444: controversia aperta.'));
        claim.controversy = { reasons: review.controversy, status: 'open', unknowns: review.unknowns };
        claim.alternatives = [{ id: 'alt1', sources: claim.sources, summary: review.alternative }];
      } else if (review.status === 'needs_revision') {
        claim.history.push(event(3, 'researching', 'needs_revision', ASSISTANT, 'Fonte inadeguata: ' + review.why + '.'));
        claim.notes += ' Fase 5.2: ' + review.why + '; serve una fonte specifica.';
      } else if (review.why) {
        claim.notes += ' Fase 5.2: ' + review.why + '.';
      }
      claim.status = review.status;
    }
    claim.revision = claim.history.length;
    host.claims.push(claim);
    claimInfo[claim.id] = { confidence: claim.confidence.overall, localization: claim.territory.localization, status: claim.status, provinces: claim.provinces };
    for (const x of provinces) (claimsOf[x] = claimsOf[x] || []).push(claim.id);
  }
}

// --- census records ----------------------------------------------------------

const precisionOf = { precise: 'province', approximate: 'approximate_area', regional: 'macroregion', unknown: 'uncertain' };
let reviewedRecords = 0;
for (const id of targets) {
  const p = campaign.provinces[id];
  const { macro, sub, feature } = place[id];
  const rule = rules[p.rule];
  const review = REVIEWS[p.rule];
  const claims = (claimsOf[id] || []).slice().sort();
  const area = AREA_BY_PROVINCE[id] || AREA[macro + '/' + sub] || '';
  const areaText = area ? `«${AREA_NAME[area]}»` : 'non coperta dall\'inventario della Fase 5.1';
  const record = {
    dataset_1444: {
      attribution: p.attribution, claimed_by: (p.claims || []).slice().sort(), confidence: p.confidence,
      gap: p.gap || undefined, rule: p.rule,
    },
    geography: {
      area_km2: Math.round(feature.area_km2 * 10) / 10, coastal: coastal.has(id), continent: CONTINENT[macro], macroregion: macro,
      modern_reference: feature.region_id, research_area: area || undefined, subregion: sub,
    },
    name: feature.name,
    province: id,
  };
  if (!record.dataset_1444.claimed_by.length) delete record.dataset_1444.claimed_by;
  const history = [event(1, 'draft', 'draft', SCRIPT, 'Record creato dal censimento della Fase 5.2 a partire dal dataset della Fase 2.5.')];
  const status25 = rule.owner_status;

  if (status25 === 'uninhabited' || !(rule.peoples || []).length) {
    const supported = review && review.supports.includes(id);
    if (supported) {
      record.classifications = [{ category: 'documented_uninhabited', claims }];
      record.presence = { claims, status: 'absence_documented' };
      record.precision = 'province';
      record.confidence = review.confidence;
      record.research_needs = 'Conferma di una persona; fonte specialistica (archeologia insulare, resoconti della scoperta) al posto della fonte enciclopedica.';
    } else {
      const disputed = review && review.status === 'disputed';
      record.classifications = [{ category: 'undocumented', claims: [] }];
      record.alternatives = [{
        category: status25 === 'uninhabited' ? 'documented_uninhabited' : 'inhabited_no_identified_polity',
        claims,
        note: status25 === 'uninhabited' ? 'Proposta della Fase 2.5 («uninhabited»), non sostenuta dalla fonte citata.' : 'Proposta della Fase 2.5 («' + status25 + '»).',
      }];
      record.presence = { claims: disputed ? claims : [], status: review ? 'insufficient' : 'not_verified' };
      record.precision = 'uncertain';
      record.confidence = 'insufficient';
      if (disputed) record.controversy = { reasons: review.controversy, status: 'open', unknowns: review.unknowns };
      record.gaps = review
        ? (review.why ? 'Fonte citata dalla Fase 2.5 inadeguata: ' + review.why + '.' : 'La fonte citata dalla Fase 2.5 non stabilisce l\'assenza di abitanti nel 1444 per questa provincia.') + ' L\'assenza di fonti non è prova di disabitazione.'
        : 'Dataset della Fase 2.5: ' + (rule.notes || 'presenza umana incerta') + '; fonte non ancora letta.';
      record.research_needs = 'Trovare una fonte specifica (archeologia, resoconti di navigazione, tradizioni delle comunità vicine) sulla presenza umana nel 1444.';
    }
  } else {
    const loc = claims.map((c) => claimInfo[c].localization);
    const best = loc.includes('approximate') ? 'approximate' : 'regional';
    const conf = claims.map((c) => claimInfo[c].confidence).reduce((a, b) => (rank[a] >= rank[b] ? a : b));
    record.classifications = [{ category: 'inhabited_no_identified_polity', claims }];
    record.presence = { claims, status: 'probable' };
    record.precision = precisionOf[best];
    record.confidence = best === 'regional' ? lower(conf, 'low') : conf;
    if (status25 === 'contested_frontier') {
      record.controversy = {
        reasons: 'Il dataset della Fase 2.5 descrive una steppa di frontiera senza controllo stabile' + (p.claims ? ', rivendicata da ' + p.claims.join(', ') : '') + '.',
        status: 'open',
        unknowns: 'Quale autorità, se una, esercitasse un controllo o riscuotesse tributi nel 1444.',
      };
    }
    const extra = {
      tributary_peoples: ' Il dataset della Fase 2.5 indica un rapporto tributario da documentare (relazione «tributary», autorità esterna da identificare).',
      fragmented: ' Il dataset della Fase 2.5 indica organizzazioni politiche locali (kuchkabal) dopo la caduta di Mayapán: candidate alle categorie «distinct_authority» o «indigenous_kingdom_or_empire» dopo verifica.',
      uncertain: ' Il dataset della Fase 2.5 classifica l\'attribuzione come incerta.',
      contested_frontier: ' Frontiera contesa secondo il dataset della Fase 2.5.',
    }[status25] || '';
    record.research_needs = `Verificare la presenza a scala di provincia; identificare organizzazioni politiche, comunità e relazioni territoriali; sostituire la fonte enciclopedica con fonti primarie o secondarie dell'area ${areaText}.` + extra;
    record.gaps = 'Una sola fonte di supporto (Wikipedia in inglese), non confrontata affermazione per affermazione; nessuna fonte nelle lingue dell\'area.' +
      (best === 'regional' ? ' L\'attribuzione della Fase 2.5 vale per l\'intero Paese moderno di riferimento, non per questa provincia.' : '');
  }
  if (review) {
    history.push(event(2, 'draft', 'researching', ASSISTANT, 'Fonte citata letta per intero; classificazione decisa secondo PROVINCE_CLASSIFICATION_RULES.md.'));
    reviewedRecords++;
  }
  record.history = history;
  record.revision = history.length;
  record.status = review ? 'researching' : 'draft';
  file(macro).census.push(record);
}

// --- output ------------------------------------------------------------------

const MACRO_NAME = Object.fromEntries(regions.macroregions.map((m) => [m.id, m.name]));
let differences = 0, written = 0;
for (const macro of Object.keys(files).sort()) {
  const f = files[macro];
  const doc = {
    census: f.census,
    claims: f.claims.sort(byId),
    entities: [...f.entities.values()].sort(byId),
    region: `Censimento 1444 delle province senza proprietario: ${MACRO_NAME[macro]}`,
    schema: 'aeternum-research/1',
  };
  const rel = `data/history/research/census_1444_${macro}.json`;
  const target = path.join(root, rel);
  const text = serialize(doc);
  if (mode === 'check') {
    const same = fs.existsSync(target) && fs.readFileSync(target, 'utf8') === text;
    if (!same) differences++;
    console.log(`${same ? 'same     ' : 'DIFFERENT'} ${rel}`);
  } else {
    if (fs.existsSync(target) && !force) {
      console.error(`${rel} exists: census records are edited by hand after creation; use --force only to start again`);
      process.exit(1);
    }
    fs.mkdirSync(path.dirname(target), { recursive: true });
    fs.writeFileSync(target, text);
    written++;
  }
}
const total = Object.values(files).reduce((n, f) => n + f.census.length, 0);
const claims = Object.values(files).reduce((n, f) => n + f.claims.length, 0);
console.log(`census 1444: ${total} records (${targets.length} provinces without an owner), ${claims} claims, ${reviewedRecords} records with a source read in phase 5.2`);
if (mode === 'write') console.log(`written ${written} files`);
process.exit(differences ? 1 : 0);
