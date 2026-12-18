// The Italian peninsula and islands on 1 January 1492 (phase 4.6): a regional
// dataset, data/history/italia_1492. Only the census subregion europe/italia
// (the 46 provinces of the Italian set, San Marino, the Vatican, Malta, Monaco)
// is described; the rest of the world is outside the scenario.
//
// Every fact names the English Wikipedia article that states it; the article
// texts were read on 2026-12-14 (MediaWiki API, extracts) and the titles are
// checked by scripts/check_history_sources.ps1 -Dataset data\history\italia_1492.
// The rulers' Q-ids come from the same articles (pageprops wikibase_item); birth
// and death come from the Wikidata snapshot (wikidata_rulers.js --dataset italia_1492).
// Nothing is "verified": all is draft. Where the sources consulted do not name a
// person, the polity has no ruler (governance) rather than an invented one.
'use strict';
const { data, wp, E, L, T, G } = require('./common');

const CAT = ['cattolicesimo'];
const IT = ['italiana'];
const DAY = '1492-01-01';
const BASIS = `dominant holder of most of this unit on ${DAY} (approximation at the granularity of the Italian pilot provinces)`;
const wd = q => ({ source: 'wikidata', citation: q });

// --- polities (ids shared with the 1444 dataset when the polity is the same)
E('savoia', 'Ducato di Savoia', 'duchy', 'europe/italia', 1416, 1860, { gov: 'monarchia feudale (reggenza)', capital: ['savoia', 'Chambéry', 'capitale fino al 1562, quando passa a Torino'], cult: ['italiana', 'francese'], relig: CAT, lang: ['francese', 'italiano', 'latino'], wiki: 'Duchy of Savoy', conf: 'high', note: 'Duca bambino: governa come reggente la madre Bianca di Monferrato (1490–1496).' });
E('saluzzo', 'Marchesato di Saluzzo', 'marquisate', 'europe/italia', 1142, 1548, { gov: 'monarchia feudale', cult: IT, relig: CAT, wiki: 'Marquisate of Saluzzo', note: 'Nessuna provincia propria a questa granularità (dentro la provincia di Torino). Occupato dai Savoia nel 1487, il marchese torna nel 1490.' });
E('monferrato', 'Marchesato del Monferrato', 'marquisate', 'europe/italia', 967, 1574, { gov: 'monarchia feudale (Paleologi)', capital: ['monferrato', 'Casale'], cult: IT, relig: CAT, wiki: 'March of Montferrat', conf: 'high' });
E('milano', 'Ducato di Milano', 'duchy', 'europe/italia', 1395, 1797, { gov: 'signoria ducale (Sforza)', capital: ['milano', 'Milano'], cult: IT, relig: CAT, lang: ['italiano', 'latino'], wiki: 'Duchy of Milan', conf: 'high', note: 'Il duca Gian Galeazzo regna solo di nome: governa lo zio Ludovico Sforza, il Moro.' });
E('genova', 'Repubblica di Genova', 'republic', 'europe/italia', 1005, 1797, { gov: 'repubblica sotto la signoria degli Sforza', capital: ['genova', 'Genova'], overlord: 'milano', cult: IT, relig: CAT, wiki: 'Republic of Genoa', conf: 'high', note: 'Tenuta dagli Sforza di Milano dal 1488 al 1499.' });
E('mantova', 'Marchesato di Mantova', 'marquisate', 'europe/italia', 1433, 1530, { gov: 'signoria (Gonzaga)', capital: ['mantova', 'Mantova'], cult: IT, relig: CAT, wiki: 'Marquisate of Mantua', conf: 'high' });
E('venezia', 'Repubblica di Venezia', 'republic', 'europe/italia', 697, 1797, { gov: 'repubblica oligarchica (doge e Maggior Consiglio)', capital: ['venezia', 'Venezia'], cult: IT, relig: CAT, lang: ['italiano', 'latino'], wiki: 'Republic of Venice', conf: 'high', note: 'Domini di Terraferma, Ravenna (dal 1441), il Polesine di Rovigo (dal 1484); Stato da Mar fuori dall\'area dello scenario.' });
E('ferrara', 'Ducato di Ferrara (Este)', 'duchy', 'europe/italia', 1471, 1598, { gov: 'signoria ducale (Este)', capital: ['ferrara', 'Ferrara'], cult: IT, relig: CAT, wiki: 'Duchy of Ferrara', conf: 'high', note: 'Gli Este tengono Ferrara come vassalli del papa, Modena e Reggio come vassalli dell\'imperatore.' });
E('lucca', 'Repubblica di Lucca', 'republic', 'europe/italia', 1160, 1805, { gov: 'repubblica', capital: ['lucca', 'Lucca'], cult: IT, relig: CAT, wiki: 'Republic of Lucca', conf: 'high' });
E('firenze', 'Repubblica di Firenze', 'republic', 'europe/italia', 1115, 1532, { gov: 'repubblica (primato di fatto di Lorenzo de\' Medici)', capital: ['firenze', 'Firenze'], cult: IT, relig: CAT, wiki: 'Republic of Florence', conf: 'high' });
E('siena', 'Repubblica di Siena', 'republic', 'europe/italia', 1125, 1555, { gov: 'repubblica', capital: ['siena', 'Siena'], cult: IT, relig: CAT, wiki: 'Republic of Siena', conf: 'high', note: 'I Noveschi tornano in città con Pandolfo Petrucci nel 1487.' });
E('stato_chiesa', 'Stato della Chiesa', 'theocracy', 'europe/italia', 754, 1870, { gov: 'monarchia elettiva teocratica', capital: ['roma', 'Roma'], cult: IT, relig: CAT, lang: ['latino', 'italiano'], wiki: 'Papal States', conf: 'high', note: 'Molte città sono rette da vicari e signori locali (Bentivoglio a Bologna, Riario a Forlì e Imola, Manfredi a Faenza, Malatesta a Rimini).' });
E('urbino', 'Ducato di Urbino', 'duchy', 'europe/italia', 1443, 1631, { gov: 'signoria (Montefeltro)', capital: ['urbino', 'Urbino'], overlord: 'stato_chiesa', cult: IT, relig: CAT, wiki: 'Duchy of Urbino', conf: 'high', note: 'Feudo dello Stato della Chiesa.' });
E('bologna', 'Bologna (Bentivoglio)', 'city_state', 'europe/italia', 1443, 1506, { gov: 'comune sotto i Bentivoglio, sovranità papale', overlord: 'stato_chiesa', cult: IT, relig: CAT, wiki: 'Giovanni II Bentivoglio', conf: 'medium', note: 'Senza provincia propria: la provincia di Bologna resta allo Stato della Chiesa, con i Bentivoglio come autorità locale.' });
E('napoli', 'Regno di Napoli', 'kingdom', 'europe/italia', 1282, 1816, { gov: 'monarchia feudale', capital: ['napoli', 'Napoli'], cult: IT, relig: CAT, lang: ['latino', 'italiano'], wiki: 'Kingdom of Naples', conf: 'high', note: 'I papi rivendicano diritti feudali sul regno.' });
E('sicilia', 'Regno di Sicilia', 'kingdom', 'europe/italia', 1130, 1816, { gov: 'viceregno della Corona d\'Aragona', capital: ['val_di_mazara', 'Palermo'], cult: IT, relig: CAT, lang: ['latino', 'italiano', 'catalano'], wiki: 'Kingdom of Sicily', conf: 'high', note: 'Regno della Corona d\'Aragona governato da un viceré; Malta è un suo feudo. La Corona d\'Aragona è fuori dall\'area dello scenario.' });
E('sardegna', 'Regno di Sardegna', 'kingdom', 'europe/italia', 1324, 1861, { gov: 'viceregno della Corona d\'Aragona', capital: ['cagliari', 'Cagliari'], cult: IT, relig: CAT, lang: ['latino', 'catalano'], wiki: 'Kingdom of Sardinia', conf: 'high', note: 'Regno semi-indipendente della Corona d\'Aragona, con un proprio parlamento e un viceré.' });
E('san_marino', 'Repubblica di San Marino', 'republic', 'europe/italia', 301, null, { gov: 'repubblica', capital: ['san_marino', 'San Marino'], cult: IT, relig: CAT, wiki: 'History of San Marino', conf: 'medium', existence: 'Fondazione tradizionale nel 301; comune autonomo documentato nel medioevo.' });
E('monaco', 'Signoria di Monaco', 'lordship', 'europe/italia', 1419, null, { gov: 'signoria (Grimaldi)', capital: ['monaco', 'Monaco'], cult: IT, relig: CAT, wiki: 'Monaco', conf: 'medium' });

// --- heads on the start date. N(id, name, entity, title, start, end, wiki, qid, options)
const ID = {};
function N(id, name, entity, title, start, end, wiki, qid, o = {}) {
  const e = data.entities.find(x => x.id === entity);
  if (!e) throw new Error('italia_1492.js: no entity ' + entity);
  data.rulers.push({ id, name, entity_id: entity, title, reign_start: String(start), reign_end: end ? String(end) : null,
    status: 'draft', confidence: o.conf || 'high', sources: [wp(wiki), wd(qid)], notes: o.note || '' });
  ID[id] = { qid, short: o.short, de_facto: o.de_facto, female: o.female };
  e.ruler_id = id;
  for (const other of o.also || []) data.entities.find(x => x.id === other).ruler_id = id;
}
N('carlo_ii_savoia', 'Carlo II di Savoia', 'savoia', 'duca', 1490, 1496, 'Charles II of Savoy', 'Q520508', { short: 'Carlo II', note: 'Carlo Giovanni Amedeo, nato nel 1489: reggente la madre Bianca di Monferrato.' });
N('ludovico_ii_saluzzo', 'Ludovico II di Saluzzo', 'saluzzo', 'marchese', 1475, 1504, 'Ludovico II of Saluzzo', 'Q1063295', { conf: 'medium', note: 'In esilio in Provenza dal 1487 al 1490, mentre i Savoia occupano Saluzzo.' });
N('bonifacio_iii_monferrato', 'Bonifacio III del Monferrato', 'monferrato', 'marchese', 1483, 1494, 'Boniface III of Montferrat', 'Q1072294', { short: 'Bonifacio III', note: 'Nascita: 10 agosto 1426 secondo la voce di Wikipedia, 1424 secondo Wikidata (usata dal gioco).' });
N('gian_galeazzo_sforza', 'Gian Galeazzo Maria Sforza', 'milano', 'duca', 1476, 1494, 'Gian Galeazzo Sforza', 'Q314514', { short: 'Gian Galeazzo Sforza', note: 'Duca di nome: il potere è dello zio Ludovico il Moro, che gli succede nel 1494.' });
N('francesco_ii_gonzaga', 'Francesco II Gonzaga', 'mantova', 'marchese', 1484, 1519, 'Francesco II Gonzaga of Mantua', 'Q715191');
N('agostino_barbarigo', 'Agostino Barbarigo', 'venezia', 'doge', 1486, 1501, 'Agostino Barbarigo', 'Q395582');
N('ercole_i_este', "Ercole I d'Este", 'ferrara', 'duca', 1471, 1505, "Ercole I d'Este", 'Q1348708');
N('lorenzo_medici', "Lorenzo de' Medici", 'firenze', 'capo di fatto della Repubblica (nessuna carica sovrana)', 1469, 1492, "Lorenzo de' Medici", 'Q177854', { de_facto: true, note: 'Firenze resta una repubblica; Lorenzo la guida senza una carica sovrana. Muore l\'8 aprile 1492.' });
N('innocenzo_viii', 'Innocenzo VIII', 'stato_chiesa', 'papa', '1484-08-29', '1492-07-25', 'Pope Innocent VIII', 'Q161351', { note: 'Giovanni Battista Cybo; muore il 25 luglio 1492.' });
N('guidobaldo_montefeltro', 'Guidobaldo da Montefeltro', 'urbino', 'duca', 1482, 1508, 'Guidobaldo da Montefeltro', 'Q969797');
N('giovanni_ii_bentivoglio', 'Giovanni II Bentivoglio', 'bologna', 'capo di fatto del comune', 1463, 1506, 'Giovanni II Bentivoglio', 'Q194996', { de_facto: true, note: 'Nessuna carica formale: «primo cittadino» sotto la sovranità papale.' });
N('ferdinando_i_napoli', "Ferdinando I d'Aragona (Ferrante)", 'napoli', 're', 1458, 1494, 'Ferdinand I of Naples', 'Q437838', { short: 'Ferrante' });
N('ferdinando_ii_aragona', "Ferdinando II d'Aragona", 'sicilia', 're', 1479, 1516, 'Ferdinand II of Aragon', 'Q12860', { short: 'Ferdinando il Cattolico', also: ['sardegna'], note: 'Re d\'Aragona dal 1479: eredita con la Corona i regni di Sicilia e di Sardegna, governati da viceré.' });
N('lamberto_grimaldi', 'Lamberto Grimaldi', 'monaco', 'signore di Monaco', '1458-03-16', 1494, 'Lamberto, Lord of Monaco', 'Q1801360', { conf: 'medium', note: 'Signore insieme alla moglie Claudina, che regna mentre lui governa.' });

// What governs the polities without a single identified head.
const GOV = {
  genova: { kind: 'unidentified', office: 'governatore per gli Sforza', note: 'Dal 1488 Genova è tenuta dagli Sforza; il governatore in carica il 1° gennaio 1492 non è stato verificato nelle fonti consultate.' },
  lucca: { kind: 'collective', office: 'Consiglio degli Anziani e gonfaloniere di giustizia', note: 'Magistrature elette a rotazione.' },
  siena: { kind: 'collective', office: 'Balìa e magistrature cittadine', note: 'Pandolfo Petrucci è tornato nel 1487 ma non è ancora signore della città.' },
  san_marino: { kind: 'collective', office: 'Capitani reggenti', note: 'Due capitani eletti ogni sei mesi.' },
};
for (const e of data.entities) {
  if (e.ruler_id && GOV[e.id]) throw new Error('italia_1492.js: ' + e.id + ' has both a ruler and a government entry');
  if (!e.ruler_id) e.governance = GOV[e.id] || { kind: 'unidentified', office: '', note: `Nessuna persona identificata con fonti verificabili per il ${DAY}.` };
}
for (const r of data.rulers) {
  const id = ID[r.id];
  r.wikidata = id.qid;
  r.short_name = id.short || r.name;
  if (id.de_facto) r.de_facto = true;
  if (id.female) r.sex = 'f';
}

// --- relations documented on the start date (vassalage is on the entities: overlord)
L('personal_union', 'sicilia', 'sardegna', 1479, { conf: 'high', wiki: 'Crown of Aragon', note: 'Entrambi i regni appartengono alla Corona d\'Aragona di Ferdinando II.' });

// --- territory: T(provinces, owner, options)
const t = (provinces, owner, o) => T(provinces, owner, { basis: owner ? BASIS : '', ...o });
t(['savoia', 'aosta', 'torino', 'nizza'], 'savoia', { conf: 'high', wiki: 'Duchy of Savoy', note: 'Torino comprende il marchesato di Saluzzo.' });
t(['monferrato'], 'monferrato', { conf: 'high', wiki: 'March of Montferrat' });
t(['como', 'milano', 'cremona', 'parma'], 'milano', { conf: 'high', wiki: 'Duchy of Milan' });
t(['genova', 'ponente'], 'genova', { conf: 'high', wiki: 'Republic of Genoa' });
t(['corsica'], 'genova', { conf: 'medium', wiki: 'History of Corsica', note: 'Dal 1453 governata dal Banco di San Giorgio, istituzione genovese.' });
t(['mantova'], 'mantova', { conf: 'high', wiki: 'Marquisate of Mantua' });
t(['bergamo', 'verona', 'padova', 'venezia', 'friuli'], 'venezia', { conf: 'high', wiki: 'Republic of Venice' });
t(['ferrara', 'modena'], 'ferrara', { conf: 'high', wiki: 'Duchy of Ferrara', note: 'Il Polesine di Rovigo è veneziano dal 1484 (pace di Bagnolo): a questa granularità resta nella provincia di Ferrara.' });
t(['lucca'], 'lucca', { conf: 'high', wiki: 'Republic of Lucca' });
t(['firenze', 'pisa', 'arezzo'], 'firenze', { conf: 'high', wiki: 'Republic of Florence' });
t(['siena'], 'siena', { conf: 'high', wiki: 'Republic of Siena', note: 'Comprende la signoria di Piombino (Appiani), non distinta a questa granularità.' });
t(['bologna'], 'stato_chiesa', { conf: 'medium', local: 'bologna', wiki: 'Giovanni II Bentivoglio' });
t(['romagna'], 'stato_chiesa', { conf: 'low', wiki: 'Papal States', note: 'Sovranità papale, ma le città sono di vicari e signori (Riario a Forlì e Imola, Manfredi a Faenza, Malatesta a Rimini); Ravenna è veneziana dal 1441 al 1509.' });
t(['urbino'], 'urbino', { conf: 'high', wiki: 'Duchy of Urbino' });
t(['marche', 'perugia', 'patrimonio', 'roma', 'vatican'], 'stato_chiesa', { conf: 'high', wiki: 'Papal States' });
t(['abruzzo', 'terra_di_lavoro', 'napoli', 'capitanata', 'bari', 'otranto', 'basilicata', 'calabria_citra', 'calabria_ultra'], 'napoli', { conf: 'high', wiki: 'Kingdom of Naples' });
t(['val_di_mazara', 'val_demone', 'val_di_noto', 'malta'], 'sicilia', { conf: 'high', wiki: 'Kingdom of Sicily', note: 'Malta è un feudo del regno di Sicilia.' });
t(['logudoro', 'cagliari'], 'sardegna', { conf: 'high', wiki: 'Kingdom of Sardinia' });
t(['san_marino'], 'san_marino', { conf: 'high', wiki: 'History of San Marino' });
t(['monaco'], 'monaco', { conf: 'medium', wiki: 'Monaco' });

G('signorie_minori_1492', 'europe/italia', 'Le signorie minori (Piombino, Carpi, Mirandola, i vicariati di Romagna, i feudi imperiali della Lunigiana) non sono distinte a questa granularità né registrate come entità.');

module.exports = { ID, GOV };
