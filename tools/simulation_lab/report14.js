// The measures of phase 1.4 for report.js (docs/reports/simulation_lab/PHASE_1_4_REPORT.md): debt, prices, stocks, fatigue,
// supply, the registry of wars, sieges, reigns, alliances, surfaces, country sheets. Every measure says whether the run has it:
// a run written before the recorder knew a thing is "non registrato", never zero.
'use strict';
const fs = require('fs');
const path = require('path');

const AVAILABLE = 'disponibile', PARTIAL = 'parziale', NOT_RECORDED = 'non registrato nella corsa', NOT_SIMULATED = 'non simulato';
const { lines } = require('./jsonl.js');  // phase 1.9: in pieces, for files longer than a string can be
const sum = v => v.reduce((a, b) => a + b, 0);
function quantile(values, q) {
  if (!values.length) return null;
  const s = [...values].sort((a, b) => a - b);
  const at = (s.length - 1) * q, lo = Math.floor(at), hi = Math.ceil(at);
  return s[lo] + (s[hi] - s[lo]) * (at - lo);
}
const median = v => quantile(v, 0.5);
const mean = v => (v.length ? sum(v) / v.length : null);
const ratio = (a, b) => (b ? a / b : null);  // no division by zero: no value
const tally = items => items.reduce((o, k) => ((o[k] = (o[k] || 0) + 1), o), {});
const dc = m => (m === null || m === undefined ? null : m / 1000);
const daysOf = (a, b, toSerial) => toSerial(b) - toSerial(a);

const AREA_FILE = path.join(__dirname, 'derived', 'province_area.json');
let areaCache = null;
function areas() {
  if (!areaCache && fs.existsSync(AREA_FILE)) areaCache = JSON.parse(fs.readFileSync(AREA_FILE, 'utf8'));
  return areaCache;
}

// What the run carries, from its schema and its files.
function loadExtra(run) {
  const start = lines(path.join(run.dir, 'activity.jsonl')).find(r => r.start) || {};
  const schema = Number(String(start.schema || 'aeternum-activity/1').split('/')[1]);
  const anyState = [...run.statesByDate.values()].flat();
  const x = {
    schema, markets: lines(path.join(run.dir, 'markets.jsonl')), armies: lines(path.join(run.dir, 'armies.jsonl')),
    wars: lines(path.join(run.dir, 'wars.jsonl')), sieges: lines(path.join(run.dir, 'sieges.jsonl')), reigns: lines(path.join(run.dir, 'reigns.jsonl')),
    area: areas(),
  };
  x.has = {
    debt: anyState.some(s => 'debt_dc' in s), prices: x.markets.length > 0, stocks: anyState.some(s => 'stocks' in s), logistics: run.years.some(y => y.logistics),
    armies: x.armies.length > 0, wars: schema >= 3, sieges: schema >= 3, reigns: schema >= 3, held: anyState.some(s => 'held_not_owned' in s), area: Boolean(x.area),
  };
  return x;
}

function status(x, key) { return x.has[key] ? AVAILABLE : NOT_RECORDED; }

// Alliances as intervals, from the scenario and the events: every run has them.
function alliancesOf(run, toSerial) {
  const open = new Map(), out = [];
  for (const r of run.scenario.relations.filter(r => r.type === 'alliance')) open.set(`${r.a}|${r.b}`, { a: r.a, b: r.b, start: run.meta.start_date, from_scenario: true });
  for (const e of run.events) {
    if (e.type !== 'alliance') continue;
    const k = `${e.a}|${e.b}`;
    if (e.kind === 'bond_new') open.set(k, { a: e.a, b: e.b, start: e.date, from_scenario: false });
    if (e.kind === 'bond_ended' && open.has(k)) { const w = open.get(k); out.push({ ...w, end: e.date, duration_days: daysOf(w.start, e.date, toSerial) }); open.delete(k); }
  }
  for (const w of open.values()) out.push({ ...w, end: null, accrued_days: daysOf(w.start, run.result.game_date, toSerial) });
  return out;
}

// Surfaces at a date: owned from the owners rebuilt from the events; controlled only when the run lists what each state holds.
function territoryAt(run, x, states, owners) {
  if (!x.area) return null;
  const km2 = id => (x.area.provinces[id] ? x.area.provinces[id].km2 : 0);
  const owned = {}, ownedCount = {};
  for (const [id, o] of owners) if (o) { owned[o] = (owned[o] || 0) + km2(id); ownedCount[o] = (ownedCount[o] || 0) + 1; }
  let controlled = null;
  if (states && states.some(s => 'held_not_owned' in s)) {
    controlled = { ...owned };
    for (const s of states) for (const id of s.held_not_owned || []) {
      controlled[s.tag] = (controlled[s.tag] || 0) + km2(id);
      const o = owners.get(id);
      if (o) controlled[o] = (controlled[o] || 0) - km2(id);
    }
  }
  return { owned, ownedCount, controlled, world_owned_km2: sum(Object.values(owned)), world_km2: x.area.quality.total_km2 };
}

function deepOf(run, x, snap, previous, rows, toSerial, owners) {
  const date = snap.date;
  const states = run.statesByDate.get(date) || null;
  const landed = states ? states.filter(s => s.provinces > 0) : [];
  const from = previous ? previous.date : '0';
  const d = { availability: {} };
  for (const k of ['debt', 'prices', 'stocks', 'logistics', 'armies', 'wars', 'sieges', 'reigns', 'area']) d.availability[k] = status(x, k);
  d.availability.controlled_area = x.has.held ? AVAILABLE : NOT_RECORDED;
  d.availability.demography = NOT_SIMULATED;
  // Debt and derived indicators.
  if (states && x.has.debt) {
    const withDebt = landed.filter(s => s.debt_dc > 0);
    d.debt = {
      total_dc: dc(sum(landed.map(s => s.debt_dc || 0))), states_with_debt: withDebt.length,
      debt_to_annual_income_median: median(withDebt.filter(s => s.income_dc > 0).map(s => s.debt_dc / (s.income_dc * 12))),
      interest_to_income: ratio(sum(landed.map(s => s.interest_dc_month || 0)), sum(landed.map(s => s.income_dc || 0))),
      finance_owed_dc: dc(sum(landed.map(s => s.finance_owed_dc || 0))), finance_lent_dc: dc(sum(landed.map(s => s.finance_lent_dc || 0))),
      states_with_finance_loans: landed.filter(s => s.finance_loans_owed > 0).length,
    };
  }
  if (states) {
    d.difficulty = { deficit_last_month: landed.filter(s => s.income_dc < s.expenses_dc).length, with_debt: x.has.debt ? landed.filter(s => s.debt_dc > 0).length : null, ever_bankrupt: landed.filter(s => s.bankruptcies > 0).length, of: landed.length };
  }
  if (snap.flows) {
    const prevFlows = previous && previous.flows;
    d.indicators = {
      military_spending_to_income: ratio(snap.flows.military_spending_dc, snap.flows.income_dc),
      net_income_dc: snap.flows.income_dc - snap.flows.expenses_dc,
      income_monthly_change: prevFlows ? ratio(snap.flows.income_dc / snap.flows.months_closed - prevFlows.income_dc / prevFlows.months_closed, prevFlows.income_dc / prevFlows.months_closed) : null,
      expenses_monthly_change: prevFlows ? ratio(snap.flows.expenses_dc / snap.flows.months_closed - prevFlows.expenses_dc / prevFlows.months_closed, prevFlows.expenses_dc / prevFlows.months_closed) : null,
      treasury_change: previous && previous.economy_stock && snap.economy_stock ? ratio(snap.economy_stock.treasury_total_dc - previous.economy_stock.treasury_total_dc, previous.economy_stock.treasury_total_dc) : null,
    };
  }
  // Prices: the real price, comparable between markets; the nominal one is in each market's currency and is not averaged.
  const markets = x.markets.filter(m => m.date === date);
  if (markets.length) {
    const goods = {};
    for (const m of markets) for (const [g, v] of Object.entries(m.goods)) (goods[g] = goods[g] || []).push(v.price_real_micro / 1e6);
    d.prices = Object.fromEntries(Object.entries(goods).sort().map(([g, v]) => {
      const mu = mean(v), sd = v.length > 1 ? Math.sqrt(sum(v.map(p => (p - mu) ** 2)) / (v.length - 1)) : null;
      return [g, { markets: v.length, mean: mu, median: median(v), min: Math.min(...v), max: Math.max(...v), cv: sd !== null && mu ? sd / mu : null }];
    }));
  }
  if (states && x.has.stocks) {
    const goods = {};
    for (const s of landed) for (const [g, q] of Object.entries(s.stocks || {})) goods[g] = (goods[g] || 0) + q / 1000;
    d.stocks = { provinces_of_states: goods, army_provisions: sum(landed.map(s => s.army_provisions || 0)) / 1000, state_stores: NOT_SIMULATED, market_stores: 'nessuna: i mercati non tengono merci, le scorte sono delle province' };
  }
  // Fatigue and supply over the period, weighted by men.
  if (snap.flows && x.has.logistics) {
    const L = key => sum(rows.map(r => (r.logistics || {})[key] || 0));
    const menMonths = L('men_months');
    d.logistics = {
      army_months: L('army_months'), men_months: menMonths,
      fatigue_mean_weighted_points: menMonths ? L('fatigue_x_men') / menMonths / 1000 : null,
      fatigue_max_points: Math.max(0, ...rows.map(r => (r.logistics || {}).fatigue_max || 0)) / 1000,
      men_share_fatigue_over_50: ratio(L('men_months_fatigue_over_50'), menMonths), men_share_fatigue_over_75: ratio(L('men_months_fatigue_over_75'), menMonths),
      supply_mean_weighted_percent: menMonths ? L('supply_x_men') / menMonths / 10 : null,
      army_months_short_share: ratio(L('army_months_short'), L('army_months')), army_months_without_supply: L('army_months_without_supply'), army_months_forced_march: L('army_months_forced_march'), army_months_in_quarters: L('army_months_in_quarters'),
      grain: { asked: L('supply:asked:grain') / 1000, local: L('supply:local:grain') / 1000, regional: L('supply:regional:grain') / 1000, carried: L('supply:carried:grain') / 1000, unmet: L('supply:unmet:grain') / 1000 },
    };
  }
  const armies = x.armies.filter(a => a.date === date && a.men > 0);
  if (armies.length) {
    const men = sum(armies.map(a => a.men));
    d.armies = { count: armies.length, tired_50: armies.filter(a => a.fatigue >= 50000).length, fatigue_mean_weighted_points: sum(armies.map(a => a.men * a.fatigue)) / men / 1000, fatigue_mean_simple_points: mean(armies.map(a => a.fatigue)) / 1000, supply_mean_weighted_percent: sum(armies.map(a => a.men * a.supply)) / men / 10 };
  }
  // Wars that ended in the period, as the war statistics tell them.
  if (x.has.wars && previous) {
    const ended = x.wars.filter(w => !w.ongoing && w.end > from && w.end <= date);
    d.wars = {
      ended: ended.length, by_reason: tally(ended.map(w => w.reason)), by_goal: tally(ended.map(w => w.goal || 'non dichiarato')),
      goal_met: ended.filter(w => w.goal_met).length, attacker_won: ended.filter(w => w.winner && w.winner === w.attacker).length, defender_won: ended.filter(w => w.winner && w.winner === w.defender).length,
      provinces_ceded: sum(ended.map(w => w.ceded || 0)), clauses: tally(ended.flatMap(w => (w.clauses || '').split(' ').filter(Boolean).map(c => c.split(':')[0]))),
      duration_days_median: median(ended.map(w => w.duration_days)),
    };
  }
  if (x.has.sieges && previous) {
    const ended = x.sieges.filter(s => !s.ongoing && s.end > from && s.end <= date);
    d.sieges = { ended: ended.length, by_outcome: tally(ended.map(s => s.outcome)), days_median: median(ended.map(s => s.days)), garrison_losses: sum(ended.map(s => s.garrison_losses || 0)), with_relief_battle: ended.filter(s => s.relief_battle_days > 0).length };
  }
  if (x.has.reigns && previous) {
    const ended = x.reigns.filter(r => !r.ongoing && r.end > from && r.end <= date);
    const known = ended.filter(r => r.start_known);
    d.reigns = {
      ended: ended.length, by_how: tally(ended.map(r => r.how_ended)), successor_was_heir: ended.filter(r => r.successor_was_heir).length, successor_was_claimant: ended.filter(r => r.successor_was_claimant).length,
      reign_years_median_known_start: median(known.map(r => daysOf(r.start, r.end, toSerial) / 365.2425)), reigns_begun_before_the_run: ended.length - known.length,
      age_at_end_median: median(ended.filter(r => typeof r.age_at_end === 'number').map(r => r.age_at_end)),
    };
  }
  if (states && x.schema >= 3) {
    d.courts = { regencies: landed.filter(s => s.regency).length, rulers_captive: landed.filter(s => s.ruler_captive).length, contests: landed.filter(s => s.contest).length, civil_wars_for_a_throne: landed.filter(s => s.contest && s.contest.civil_war).length, without_heir: landed.filter(s => 'heir' in s && !s.heir).length, without_ruler: landed.filter(s => 'ruler' in s && !s.ruler).length };
  }
  const alliances = alliancesOf(run, toSerial);
  d.alliances = {
    created: alliances.filter(a => !a.from_scenario && a.start > from && a.start <= date).length, ended: alliances.filter(a => a.end && a.end > from && a.end <= date).length,
    active: alliances.filter(a => a.start <= date && (!a.end || a.end > date)).length,
    active_age_years_median: median(alliances.filter(a => a.start <= date && (!a.end || a.end > date)).map(a => daysOf(a.start, date, toSerial) / 365.2425)),
    ended_ever: alliances.filter(a => a.end && a.end <= date).length, reason_of_end: NOT_RECORDED,
  };
  const t = territoryAt(run, x, states, owners);
  if (t) {
    d.territory = {
      world_owned_km2: t.world_owned_km2, world_km2: t.world_km2,
      top_area: Object.entries(t.owned).sort((a, b) => b[1] - a[1] || (a[0] < b[0] ? -1 : 1)).slice(0, 10).map(([tag, km2]) => ({ tag, km2, controlled_km2: t.controlled ? t.controlled[tag] : null, provinces: t.ownedCount[tag] })),
      by_state: t,
    };
  }
  return d;
}

// --- writing -----------------------------------------------------------------------------------------------------------------
function sectionsOf(snap, fmt, table, names) {
  const d = snap.deep;
  if (!d) return [];
  const n = (v, digits = 0) => fmt(v, digits);
  const pct = v => (v === null || v === undefined ? 'n.d.' : fmt(v * 100, 1) + '%');
  const out = ['## 11. Statistiche approfondite (fase 1.4)', '', 'Disponibilità in questa corsa: ' + Object.entries(d.availability).map(([k, v]) => `${k}: ${v}`).join('; ') + '.', ''];
  out.push('### Debito e indicatori economici', '');
  if (d.debt) out.push(table(['Misura', 'Valore', 'Tipo'], [['Debito bancario residuo, tutti gli Stati', n(d.debt.total_dc) + ' d.c.', 'stock: capitale dei prestiti non ancora rimborsato'], ['Stati con debito', n(d.debt.states_with_debt), 'stato'], ['Debito / entrate annue, mediana degli Stati indebitati', n(d.debt.debt_to_annual_income_median, 2), 'derivato'], ['Interessi / entrate dell\'ultimo mese', pct(d.debt.interest_to_income), 'derivato'], ['Prestiti tra le parti dovuti da Stati', n(d.debt.finance_owed_dc) + ' d.c.', 'stock'], ['Prestiti tra le parti concessi da Stati', n(d.debt.finance_lent_dc) + ' d.c.', 'stock']]), '');
  else out.push(`Debito: ${d.availability.debt}.`, '');
  if (d.difficulty) out.push(`**Stati in difficoltà**, criteri separati, mai sommati: disavanzo nell'ultimo mese ${d.difficulty.deficit_last_month}, con debito ${d.difficulty.with_debt ?? 'n.d.'}, falliti almeno una volta ${d.difficulty.ever_bankrupt}, su ${d.difficulty.of}.`, '');
  if (d.indicators) out.push(table(['Indicatore del periodo', 'Valore', 'Formula'], [['Spesa militare / entrate', pct(d.indicators.military_spending_to_income), 'spese militari del periodo / entrate del periodo'], ['Variazione delle entrate mensili', pct(d.indicators.income_monthly_change), 'media mensile del periodo / quella del precedente − 1'], ['Variazione delle uscite mensili', pct(d.indicators.expenses_monthly_change), 'come sopra'], ['Variazione dei tesori', pct(d.indicators.treasury_change), 'tesori alla data / tesori alla data precedente − 1']]), '');
  out.push('### Prezzi e scorte', '');
  if (d.prices) out.push('Prezzo reale in d.c. per unità del motore, cioè al potere d\'acquisto della moneta di conto: è comparabile tra mercati. Il prezzo applicato è quello nominale, in ogni valuta: è in `tables/prices.csv` e non viene mediato tra valute.', '', table(['Merce', 'Mercati', 'Media', 'Mediana', 'Min', 'Max', 'Coeff. di variazione'], Object.entries(d.prices).map(([g, p]) => [g, n(p.markets), n(p.mean, 4), n(p.median, 4), n(p.min, 4), n(p.max, 4), n(p.cv, 3)])), '');
  else out.push(`Prezzi: ${d.availability.prices}.`, '');
  if (d.stocks) out.push('Scorte alla data, in unità del motore: solo province degli Stati (le province senza Stato sono escluse). Non esistono magazzini di Stato né dei mercati.', '', table(['Merce', 'Nelle province degli Stati'], Object.entries(d.stocks.provinces_of_states).sort().map(([g, q]) => [g, n(q)])), '', `Provviste al seguito degli eserciti: ${n(d.stocks.army_provisions, 1)} unità di cereali.`, '');
  else out.push(`Scorte: ${d.availability.stocks}.`, '');
  out.push('### Fatica e rifornimento', '');
  if (d.logistics) {
    const l = d.logistics;
    out.push(table(['Nel periodo, alla chiusura di ogni mese', 'Valore'], [['Mesi-esercito', n(l.army_months)], ['Fatica media, ponderata per uomini', n(l.fatigue_mean_weighted_points, 1) + ' punti su 100'], ['Fatica massima', n(l.fatigue_max_points, 1) + ' punti'], ['Uomini oltre 50 punti', pct(l.men_share_fatigue_over_50)], ['Uomini oltre 75 punti', pct(l.men_share_fatigue_over_75)], ['Rifornimento medio, ponderato per uomini', n(l.supply_mean_weighted_percent, 1) + '%'], ['Mesi-esercito a corto', pct(l.army_months_short_share)], ['Mesi-esercito senza alcun rifornimento', n(l.army_months_without_supply)], ['Mesi-esercito in marcia forzata', n(l.army_months_forced_march)], ['Mesi-esercito nei quartieri', n(l.army_months_in_quarters)]]), '', `Cereali chiesti ${n(l.grain.asked)}, trovati sul posto ${n(l.grain.local)}, dal mercato ${n(l.grain.regional)}, dalle provviste ${n(l.grain.carried)}, mancati ${n(l.grain.unmet)}, in unità del motore. Giorni di autonomia: non calcolati, perché il consumo dipende dal luogo e non è registrato per esercito.`, '');
  } else out.push(`Fatica e rifornimento: ${d.availability.logistics}.`, '');
  if (d.armies) out.push(`Alla data: ${d.armies.count} eserciti, ${d.armies.tired_50} oltre 50 punti di fatica; fatica media ponderata ${n(d.armies.fatigue_mean_weighted_points, 1)}, semplice ${n(d.armies.fatigue_mean_simple_points, 1)}; rifornimento medio ponderato ${n(d.armies.supply_mean_weighted_percent, 1)}%.`, '');
  out.push('### Registro delle guerre e degli assedi', '');
  if (d.wars) out.push(`Guerre concluse nel periodo: ${d.wars.ended}. Esiti: ${Object.entries(d.wars.by_reason).map(([k, v]) => `${k} ${v}`).join(', ') || 'nessuno'}. Obiettivi: ${Object.entries(d.wars.by_goal).map(([k, v]) => `${k} ${v}`).join(', ') || 'nessuno'}. Obiettivo raggiunto: ${d.wars.goal_met}. Vinte dall'attaccante ${d.wars.attacker_won}, dal difensore ${d.wars.defender_won}. Province cedute ${d.wars.provinces_ceded}. Clausole: ${Object.entries(d.wars.clauses).map(([k, v]) => `${k} ${v}`).join(', ') || 'nessuna'}.`, '', 'L\'esito militare (chi vince) e il successo diplomatico (obiettivo raggiunto) sono due colonne diverse in `tables/war_history.csv`.', '');
  else if (snap.flows) out.push(`Registro delle guerre: ${d.availability.wars}.`, '');
  if (d.sieges) out.push(`Assedi conclusi nel periodo: ${d.sieges.ended}; esiti: ${Object.entries(d.sieges.by_outcome).map(([k, v]) => `${k} ${v}`).join(', ') || 'nessuno'}; durata mediana ${n(d.sieges.days_median)} giorni; perdite delle guarnigioni ${n(d.sieges.garrison_losses)}; con battaglie di soccorso ${d.sieges.with_relief_battle}. Un assedio lasciato mentre la guerra continua è «abandoned», non perso. Le perdite degli assedianti non sono registrate.`, '');
  else if (snap.flows) out.push(`Assedi: ${d.availability.sieges}.`, '');
  out.push('### Sovrani, dinastie e alleanze', '');
  if (d.reigns) out.push(`Regni conclusi nel periodo: ${d.reigns.ended}; come: ${Object.entries(d.reigns.by_how).map(([k, v]) => `${k} ${v}`).join(', ') || 'nessuno'}. Successori che erano l'erede ${d.reigns.successor_was_heir}, che erano il pretendente ${d.reigns.successor_was_claimant}. Durata mediana dei regni con inizio noto ${n(d.reigns.reign_years_median_known_start, 1)} anni; regni iniziati prima della corsa ${d.reigns.reigns_begun_before_the_run}; età mediana alla fine ${n(d.reigns.age_at_end_median, 1)} anni, su date di nascita in parte stimate dal motore.`, '');
  else if (snap.flows) out.push(`Regni: ${d.availability.reigns}.`, '');
  if (d.courts) out.push(`Alla data: reggenze ${d.courts.regencies}, sovrani prigionieri ${d.courts.rulers_captive}, troni contesi ${d.courts.contests} (in guerra civile ${d.courts.civil_wars_for_a_throne}), Stati senza erede ${d.courts.without_heir}, senza sovrano ${d.courts.without_ruler}.`, '');
  out.push(`**Alleanze:** in vigore ${d.alliances.active}, età mediana ${n(d.alliances.active_age_years_median, 1)} anni; create nel periodo ${d.alliances.created}, finite ${d.alliances.ended}; finite dall'inizio ${d.alliances.ended_ever}. Motivo della fine: ${d.alliances.reason_of_end}.`, '');
  out.push('### Superficie', '');
  if (d.territory) {
    out.push(`Superficie delle province con proprietario: ${n(d.territory.world_owned_km2)} km² su ${n(d.territory.world_km2)} km² di terre emerse delle province.`, '', table(['#', 'Stato', 'Province', 'Superficie posseduta, km²', 'Superficie controllata, km²'], d.territory.top_area.map((r, i) => [String(i + 1), `${names.get(r.tag) || r.tag} (${r.tag})`, n(r.provinces), n(r.km2), r.controlled_km2 === null ? 'non registrata' : n(r.controlled_km2)])), '');
  }
  out.push(`**Demografia:** ${d.availability.demography}.`, '');
  return out;
}

const csvCell = v => { if (v === null || v === undefined) return ''; const t = typeof v === 'object' ? JSON.stringify(v) : String(v); return /[",\n;]/.test(t) ? `"${t.replace(/"/g, '""')}"` : t; };
const csv = (head, rows) => [head.join(','), ...rows.map(r => r.map(csvCell).join(','))].join('\n') + '\n';

function tablesOf(run, x, snaps, toSerial) {
  const t = {};
  const withStates = snaps.filter(s => s.states);
  t['debt.csv'] = csv(['snapshot_date', 'tag', 'debt_dc', 'loans', 'interest_dc_month', 'debt_to_annual_income', 'finance_loans_owed', 'finance_owed_dc', 'finance_interest_paid_dc', 'finance_lent_dc', 'source'],
    x.has.debt ? withStates.flatMap(s => s.states.filter(r => r.provinces > 0).map(r => [s.date, r.tag, dc(r.debt_dc), r.loans, dc(r.interest_dc_month), r.income_dc > 0 ? r.debt_dc / (r.income_dc * 12) : '', r.finance_loans_owed, dc(r.finance_owed_dc), dc(r.finance_interest_paid_dc), dc(r.finance_lent_dc), AVAILABLE])) : []);
  t['prices.csv'] = csv(['snapshot_date', 'market', 'currency', 'good', 'price_real_dc', 'price_nominal_in_currency', 'supply', 'demand', 'traded', 'imported', 'exported'],
    x.markets.flatMap(m => Object.entries(m.goods).map(([g, v]) => [m.date, m.market, m.currency || 'd.c.', g, v.price_real_micro / 1e6, v.price_nominal_micro / 1e6, v.supply / 1000, v.demand / 1000, v.traded / 1000, v.imported / 1000, v.exported / 1000])));
  t['stocks.csv'] = csv(['snapshot_date', 'tag', 'good', 'stock_in_provinces', 'army_provisions_grain'], x.has.stocks ? withStates.flatMap(s => s.states.filter(r => r.provinces > 0).flatMap(r => Object.entries(r.stocks || {}).map(([g, q]) => [s.date, r.tag, g, q / 1000, g === 'grain' ? (r.army_provisions || 0) / 1000 : '']))) : []);
  t['fatigue.csv'] = csv(['snapshot_date', 'army', 'owner', 'province', 'men', 'regiments', 'fatigue_points', 'march_days', 'rest_days', 'forced_pace', 'moving', 'supply_percent', 'provisions', 'quarters'], x.armies.map(a => [a.date, a.army, a.owner, a.province, a.men, a.regiments, a.fatigue / 1000, a.march_days, a.rest_days, a.pace === 1, a.moving, a.supply / 10, a.provisions / 1000, a.quarters]));
  t['supply.csv'] = csv(['year', 'partial', 'army_months', 'men_months', 'supply_mean_weighted_percent', 'army_months_short', 'army_months_without_supply', 'fatigue_mean_weighted_points', 'fatigue_max_points', 'grain_asked', 'grain_local', 'grain_regional', 'grain_carried', 'grain_unmet', 'armies_foraging'],
    x.has.logistics ? run.years.map(y => { const l = y.logistics || {}; return [y.year, y.partial, l.army_months || 0, l.men_months || 0, l.men_months ? l.supply_x_men / l.men_months / 10 : '', l.army_months_short || 0, l.army_months_without_supply || 0, l.men_months ? l.fatigue_x_men / l.men_months / 1000 : '', (l.fatigue_max || 0) / 1000, (l['supply:asked:grain'] || 0) / 1000, (l['supply:local:grain'] || 0) / 1000, (l['supply:regional:grain'] || 0) / 1000, (l['supply:carried:grain'] || 0) / 1000, (l['supply:unmet:grain'] || 0) / 1000, l['supply:armies_foraging'] || 0]; }) : []);
  t['war_history.csv'] = csv(['war_id', 'conflict', 'attacker', 'defender', 'start', 'end', 'ongoing', 'duration_days', 'accrued_days', 'from_scenario', 'goal', 'goal_provinces', 'for_state', 'military_winner', 'goal_met', 'reason', 'score', 'provinces_ceded', 'clauses', 'battles_won_attacker', 'battles_won_defender', 'losses_attacker', 'losses_defender', 'detail'],
    x.wars.map(w => [w.id, w.conflict, w.attacker, w.defender, w.start, w.end ?? '', w.ongoing, w.duration_days ?? '', w.accrued_days ?? '', w.from_scenario, w.goal, (w.goal_provinces || []).join(' '), w.for_state ?? '', w.winner ?? '', w.ongoing ? '' : w.goal_met, w.reason ?? '', w.score ?? '', w.ceded ?? '', w.clauses ?? '', w.battles_won_a ?? '', w.battles_won_b ?? '', w.losses_a ?? '', w.losses_b ?? '', w.detail ?? '']));
  t['sieges.csv'] = csv(['province', 'besieger', 'holder', 'owner', 'start', 'end', 'ongoing', 'days', 'outcome', 'progress_max_permille', 'garrison_start', 'garrison_full', 'garrison_end', 'garrison_losses', 'blockade_days', 'relief_battle_days'],
    x.sieges.map(s => [s.province, s.besieger, s.holder, s.owner, s.start, s.end ?? '', s.ongoing, s.days, s.outcome ?? '', s.progress_max, s.garrison_start, s.garrison_full, s.garrison_end ?? '', s.garrison_losses, s.blockade_days, s.relief_battle_days]));
  t['rulers.csv'] = csv(['tag', 'ruler', 'name', 'dynasty', 'dynasty_name', 'historical', 'birth', 'birth_estimated', 'start', 'start_known', 'end', 'ongoing', 'how_ended', 'death', 'age_at_end', 'successor', 'successor_name', 'successor_was_heir', 'successor_was_claimant'],
    x.reigns.map(r => [r.tag, r.ruler, r.name ?? '', r.dynasty ?? '', r.dynasty_name ?? '', r.historical ?? '', r.birth ?? '', r.birth_estimated ?? '', r.start, r.start_known, r.end ?? '', r.ongoing, r.how_ended ?? '', r.death ?? '', r.age_at_end ?? '', r.successor ?? '', r.successor_name ?? '', r.successor_was_heir ?? '', r.successor_was_claimant ?? '']));
  t['dynasties.csv'] = csv(['snapshot_date', 'tag', 'ruler', 'ruler_name', 'dynasty', 'heir', 'regency', 'ruler_captive', 'claimant', 'claimant_backer', 'claim_support', 'civil_war'],
    x.schema >= 3 ? withStates.flatMap(s => s.states.filter(r => r.provinces > 0).map(r => [s.date, r.tag, r.ruler ?? '', r.ruler_name ?? '', r.dynasty ?? '', r.heir ?? '', r.regency ?? '', r.ruler_captive ?? '', r.contest ? r.contest.claimant : '', r.contest ? r.contest.backer : '', r.contest ? r.contest.support : '', r.contest ? r.contest.civil_war : ''])) : []);
  t['alliances.csv'] = csv(['a', 'b', 'start', 'end', 'ongoing_at_end_of_run', 'duration_days', 'accrued_days', 'from_scenario', 'reason_of_end'], alliancesOf(run, toSerial).map(a => [a.a, a.b, a.start, a.end ?? '', !a.end, a.duration_days ?? '', a.accrued_days ?? '', a.from_scenario, a.end ? NOT_RECORDED : '']));
  t['treaties.csv'] = csv(['date', 'kind', 'a', 'b', 'reason', 'winner', 'clauses', 'source'], [
    ...x.wars.filter(w => !w.ongoing).map(w => [w.end, 'peace', w.attacker, w.defender, w.reason, w.winner, w.clauses, 'wars.jsonl']),
    ...run.years.flatMap(y => Object.entries(y.diplomatic || {}).filter(([k]) => k.startsWith('treaty_')).map(([k, v]) => [String(y.year), k.slice(7), '', '', '', '', `${v} nell'anno`, 'activity.jsonl: solo il numero, non le parti'])),
  ]);
  const terr = snaps.filter(s => s.deep && s.deep.territory);
  t['territorial_area.csv'] = csv(['snapshot_date', 'tag', 'provinces_owned', 'area_owned_km2', 'area_controlled_km2'], terr.flatMap(s => Object.entries(s.deep.territory.by_state.owned).sort().map(([tag, km2]) => [s.date, tag, s.deep.territory.by_state.ownedCount[tag], Math.round(km2), s.deep.territory.by_state.controlled ? Math.round(s.deep.territory.by_state.controlled[tag]) : ''])));
  return t;
}

// One sheet for every state that ever appears: its line in every report, its reigns, its wars, its alliances.
function countrySheets(run, x, snaps, toSerial, fmt, table) {
  const names = new Map(run.scenario.nations.map(n => [n.tag, n.name]));
  const tags = new Set();
  for (const s of snaps) for (const r of s.states || []) tags.add(r.tag);
  const alliances = alliancesOf(run, toSerial);
  const history = [];
  const sheets = {};
  for (const tag of [...tags].sort()) {
    const rows = [];
    for (const s of snaps.filter(q => q.states)) {
      const r = s.states.find(q => q.tag === tag);
      const area = s.deep && s.deep.territory ? s.deep.territory.by_state.owned[tag] || 0 : null;
      if (!r) { rows.push([s.date, 'assente', '', '', '', '', '', '', '', '', '']); continue; }
      rows.push([s.date, fmt(r.provinces), area === null ? 'n.d.' : fmt(area), fmt(r.development), fmt(r.men), fmt(dc(r.treasury_dc)), fmt(dc(r.income_dc), 1), fmt(dc(r.expenses_dc), 1), 'debt_dc' in r ? fmt(dc(r.debt_dc)) : 'non registrato', r.regime ?? '', r.ruler_name ?? (x.schema >= 3 ? '' : 'non registrato')]);
      history.push([s.date, tag, r.provinces, area === null ? '' : Math.round(area), r.development, r.men, r.armies ?? '', dc(r.treasury_dc), dc(r.income_dc), dc(r.expenses_dc), 'debt_dc' in r ? dc(r.debt_dc) : '', r.regime ?? '', r.ruler_name ?? '', r.dynasty ?? '', (r.subordinate_to || []).join(' ')]);
    }
    const reigns = x.reigns.filter(q => q.tag === tag);
    const wars = x.wars.filter(w => w.attacker === tag || w.defender === tag);
    const allies = alliances.filter(a => a.a === tag || a.b === tag);
    const md = [`# ${names.get(tag) || tag} (${tag})`, '', `Scheda storica dalla corsa \`${run.meta.experiment_id}\`. Valori alla data di ogni rilevazione.`, '',
      table(['Data', 'Province', 'Superficie, km²', 'Sviluppo', 'Uomini', 'Tesoro, d.c.', 'Entrate/mese', 'Uscite/mese', 'Debito, d.c.', 'Regime', 'Sovrano'], rows), ''];
    md.push('## Regni', '', reigns.length ? table(['Sovrano', 'Dinastia', 'Dal', 'Al', 'Come finisce', 'Successore'], reigns.map(q => [q.name || String(q.ruler), q.dynasty_name || q.dynasty || '', q.start_known ? q.start : 'prima della corsa', q.ongoing ? 'in corso' : q.end, q.how_ended || '', q.successor_name || ''])) : (x.has.reigns ? 'Nessun regno registrato.' : NOT_RECORDED), '');
    md.push('## Guerre', '', wars.length ? table(['Contro', 'Ruolo', 'Dal', 'Al', 'Obiettivo', 'Esito', 'Vincitore'], wars.map(w => [w.attacker === tag ? w.defender : w.attacker, w.attacker === tag ? 'attaccante' : 'difensore', w.start, w.ongoing ? 'in corso' : w.end, w.goal || '', w.reason || '', w.winner || ''])) : (x.has.wars ? 'Nessuna guerra registrata.' : NOT_RECORDED), '');
    md.push('## Alleanze', '', allies.length ? table(['Con', 'Dal', 'Al'], allies.map(a => [a.a === tag ? a.b : a.a, a.start, a.end || 'in vigore'])) : 'Nessuna.', '');
    sheets[`countries/${tag}.md`] = md.join('\n') + '\n';
  }
  sheets['tables/country_history.csv'] = csv(['snapshot_date', 'tag', 'provinces', 'area_owned_km2', 'development', 'men', 'armies', 'treasury_dc', 'income_dc_month', 'expenses_dc_month', 'debt_dc', 'regime', 'ruler', 'dynasty', 'subordinate_to'], history);
  return sheets;
}

// Measures for the comparison between seeds; null when a run does not have them.
const COMPARED14 = [
  ['Debito bancario residuo, d.c.', s => (s.deep && s.deep.debt ? s.deep.debt.total_dc : null)],
  ['Stati con debito', s => (s.deep && s.deep.debt ? s.deep.debt.states_with_debt : null)],
  ['Spesa militare / entrate del periodo, %', s => (s.deep && s.deep.indicators && s.deep.indicators.military_spending_to_income !== null ? s.deep.indicators.military_spending_to_income * 100 : null)],
  ['Prezzo reale dei cereali, mediana tra mercati, millesimi di d.c. per unità', s => (s.deep && s.deep.prices && s.deep.prices.grain ? s.deep.prices.grain.median * 1000 : null)],
  ['Fatica media ponderata nel periodo, punti', s => (s.deep && s.deep.logistics ? s.deep.logistics.fatigue_mean_weighted_points : null)],
  ['Rifornimento medio ponderato nel periodo, %', s => (s.deep && s.deep.logistics ? s.deep.logistics.supply_mean_weighted_percent : null)],
  ['Guerre concluse con obiettivo raggiunto', s => (s.deep && s.deep.wars ? s.deep.wars.goal_met : null)],
  ['Assedi vinti', s => (s.deep && s.deep.sieges ? s.deep.sieges.by_outcome.won || 0 : null)],
  ['Assedi abbandonati', s => (s.deep && s.deep.sieges ? s.deep.sieges.by_outcome.abandoned || 0 : null)],
  ['Regni finiti per morte', s => (s.deep && s.deep.reigns ? s.deep.reigns.by_how.death || 0 : null)],
  ['Alleanze in vigore', s => (s.deep ? s.deep.alliances.active : null)],
  ['Alleanze finite dall\'inizio', s => (s.deep ? s.deep.alliances.ended_ever : null)],
  ['Superficie del primo Stato, km²', s => (s.deep && s.deep.territory && s.deep.territory.top_area[0] ? s.deep.territory.top_area[0].km2 : null)],
];

// For the tests: surfaces given instead of read from derived/province_area.json.
function useArea(data) { areaCache = data; }

module.exports = { useArea, loadExtra, deepOf, sectionsOf, tablesOf, countrySheets, COMPARED14, alliancesOf, AVAILABLE, NOT_RECORDED, NOT_SIMULATED };
