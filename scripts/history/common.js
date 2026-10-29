// Helpers to author the 1444 historical dataset (data/history/1444/*.json).
// Every entity, ruler, relation and territorial rule names the source that
// supports it; the consulted articles are checked against the Wikipedia API by
// scripts/check_history_sources.ps1. Nothing is "verified": all is draft.
'use strict';

const data = {
  entities: [], rulers: [], relations: [], territory: [], peoples: [], gaps: [], regions: [],
  cultures: [], religions: [], languages: [],
};

function wp(title, note) {
  const s = { source: 'wikipedia_en', citation: title };
  if (note) s.note = note;
  return s;
}

// E(id, name, type, 'macro/sub', start, end, options)
function E(id, name, type, where, start, end, o = {}) {
  const [macro, sub] = where.split('/');
  const e = {
    id, name,
    name_variants: o.names || [],
    start_date: start === null ? null : String(start),
    end_date: end === null || end === undefined ? null : String(end),
    entity_type: type,
    government_form: o.gov || null,
    macroregion: macro, subregion: sub,
    capital: o.capital ? { province_id: o.capital[0], name: o.capital[1], ...(o.capital[2] ? { note: o.capital[2] } : {}) } : null,
    ruler_id: o.ruler || null,
    culture_ids: o.cult || [], religion_ids: o.relig || [], language_ids: o.lang || [],
    overlord_id: o.overlord || null,
    status: o.status || 'draft',
    confidence: o.conf || 'medium',
    sources: (o.wiki ? [wp(o.wiki)] : []).concat(o.more || []),
    notes: o.note || '',
  };
  if (o.existence) e.existence_note = o.existence;
  data.entities.push(e);
  return e;
}

function R(id, name, entity, title, start, end, wiki, conf = 'medium', note = '') {
  data.rulers.push({ id, name, entity_id: entity, title, reign_start: start ? String(start) : null, reign_end: end ? String(end) : null,
    status: 'draft', confidence: conf, sources: wiki ? [wp(wiki)] : [], notes: note });
}

// L(type, subject_or_a, overlord_or_b, since, options)
function L(type, a, b, since, o = {}) {
  data.relations.push({ id: o.id || `${type}.${a}.${b}`, type, a, b, since: since ? String(since) : null, until: o.until ? String(o.until) : null,
    status: o.status || 'draft', confidence: o.conf || 'medium', sources: o.wiki ? [wp(o.wiki)] : [], notes: o.note || '' });
}

// T(match, owner, options): match is 'region:<code>' or an array of province ids.
// Later, more specific rules win (province lists over regions).
// Rule ids derive from the rule's content (owner or status + first match), so
// they stay stable when rules are added elsewhere in the file.
const ruleIds = new Set();
function T(match, owner, o = {}) {
  const head = typeof match === 'string' ? match.replace('region:', 'region.') : match[0];
  let id = o.id || `t.${owner || o.status_kind || 'none'}.${head}`;
  for (let n = 2; ruleIds.has(id); n++) id = `t.${owner || o.status_kind || 'none'}.${head}.${n}`;
  ruleIds.add(id);
  const rule = { id };
  if (typeof match === 'string') rule.match = { region: match.replace('region:', '') };
  else rule.provinces = match;
  rule.owner = owner;
  rule.owner_status = owner ? (o.uncertain ? 'uncertain' : 'attributed') : (o.status_kind || 'no_polity_identified');
  if (o.controller) rule.controller = o.controller;
  if (o.local) rule.local_authority = o.local;
  if (o.claims) rule.claims = o.claims;
  if (o.peoples) rule.peoples = o.peoples;
  if (o.gap) rule.gap = o.gap;
  rule.confidence = o.conf || 'low';
  rule.status = 'draft';
  rule.basis = o.basis || (owner ? 'dominant holder of most of this modern unit on 1444-01-01 (approximation at admin-1 granularity)' : '');
  rule.sources = o.wiki ? [wp(o.wiki)] : [];
  if (o.note) rule.notes = o.note;
  data.territory.push(rule);
  return rule;
}

function P(id, name, where, wiki, note = '', conf = 'medium') {
  const [macro, sub] = where.split('/');
  data.peoples.push({ id, name, macroregion: macro, subregion: sub, status: 'draft', confidence: conf, sources: wiki ? [wp(wiki)] : [], notes: note });
}

function G(id, where, description, review_sources = []) {
  const [macro, sub] = where.split('/');
  data.gaps.push({ id, macroregion: macro, subregion: sub, description, status: 'open', review_sources });
}

// Sub-regions of the census: modern country codes (the "region" of the world set) they cover.
function SUB(macro, id, name, countries, inventory, note = '', review_sources = []) {
  let m = data.regions.find(r => r.id === macro);
  if (!m) throw new Error('macro ' + macro);
  m.subregions.push({ id, name, countries, inventory, notes: note, review_sources });
}
function MACRO(id, name) { data.regions.push({ id, name, subregions: [] }); }

function C(kind, id, name, wiki, note = '') {
  data[kind].push({ id, name, sources: wiki ? [wp(wiki)] : [], notes: note });
}

module.exports = { data, wp, E, R, L, T, P, G, SUB, MACRO, C };
