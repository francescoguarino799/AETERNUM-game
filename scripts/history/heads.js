// Who governs each polity on the start date (docs/rulers.md).
//
// The region modules name the rulers they document; this module adds:
//   - the Wikidata item (Q-id) of each person, so that birth, death, religion and
//     ethnic group come from the import (scripts/history/wikidata_rulers.js), never
//     from a guess;
//   - the rulers identified for the polities the region modules left without one;
//   - what governs the polities that had no single head: a collegial government,
//     a vacancy, a contest, or "not identified" with the reason.
// Nothing is invented to fill a gap: a polity without an identified person has no
// ruler in the game.
'use strict';
const { data, wp } = require('./common');

const wd = q => ({ source: 'wikidata', citation: q });

// Identity of the rulers of the region modules: Q-id, and the short name the map
// shows when the dataset's name is long. `null`: no Wikidata item found.
const ID = {
  ludovico_savoia: ['Q451408'], gian_giacomo_paleologo: ['Q589230'], filippo_maria_visconti: ['Q289285'],
  gianfrancesco_gonzaga: ['Q430565'], francesco_foscari: ['Q503874'], leonello_este: ['Q1379797'], raffaele_adorno: ['Q3928996'],
  eugenio_iv: ['Q167561'], oddantonio_montefeltro: ['Q1347628'], alfonso_v: ['Q312304', 'Alfonso V'], giovanni_ii_castiglia: ['Q297278'],
  giovanni_ii_aragona: ['Q312328', 'Giovanni II'], alfonso_v_portogallo: ['Q299119'], muhammad_ix_granada: ['Q559406'],
  carlo_vii: ['Q133372'], enrico_vi: ['Q160337'], filippo_il_buono: ['Q239337'], francesco_i_bretagna: ['Q472719'],
  renato_angio: ['Q170353'], carlo_i_borbone: ['Q692291'], carlo_orleans: ['Q310146'], giovanni_iv_armagnac: ['Q1392926'],
  gastone_iv_foix: ['Q372977'], giacomo_ii_scozia: ['Q272864'], alessandro_isole: ['Q2833745'], federico_iii: ['Q150966'],
  ladislao_postumo: ['Q116382'], sigismondo_tirolo: ['Q438375'], alberto_iii_baviera: ['Q61796'], federico_ii_sassonia: ['Q702602'],
  federico_ii_brandeburgo: ['Q701736'], ludovico_i_assia: ['Q469397'], adolfo_viii_holstein: ['Q364431'], cristoforo_baviera: ['Q58056'],
  ladislao_iii: ['Q54053', 'Ladislao III'], konrad_erlichshausen: ['Q65425'], casimiro_iv: ['Q53459'], giovanni_viii: ['Q37062'],
  costantino_paleologo: ['Q37142'], murad_ii: ['Q131394'], durad_brankovic: ['Q342130'], stefano_tommaso: ['Q560010'],
  scanderbeg: ['Q160614', 'Scanderbeg'], vlad_ii: ['Q380330'], stefano_ii_moldavia: ['Q1040397'], nerio_ii: ['Q608409'],
  carlo_ii_tocco: ['Q888476'], jean_de_lastic: ['Q1379150'], giovanni_ii_cipro: ['Q878962'], vasilij_ii: ['Q210359'],
  boris_tver: ['Q4093742'], kuchuk_muhammad: ['Q4222578'], ulugh_muhammad: ['Q2039445'], haci_giray: ['Q379718'],
  abd_al_haqq_ii: ['Q307564'], abu_al_abbas_ahmad: [null], abu_umar_uthman: ['Q705556'], jaqmaq: ['Q647942'],
  zara_yaqob: ['Q147677'], badlay: ['Q4841010', 'Badlay'], abdullahi_burja: ['Q96338224'], ewuare: ['Q376898', 'Ewuare'],
  nyatsimba_mutota: ['Q17635890'], ibrahim_karaman: ['Q6011506'], ismail_candar: ['Q16200357'], giovanni_iv_trebisonda: ['Q536820'],
  jahan_shah: ['Q561219'], barakat_mecca: ['Q6728409'], khalilullah: ['Q2002222'], shah_rukh: ['Q553204'], abul_khayr: ['Q1149056'],
  esen_buqa: ['Q987896'], zain_ul_abidin: ['Q3029922'], muhammad_shah_sayyid: ['Q11947897'], mahmud_shah_sharqi: ['Q121362185'],
  nasiruddin_mahmud: ['Q6734507'], muhammad_shah_ii_gujarat: ['Q31040989'], mahmud_khalji: ['Q19893536'],
  ala_ud_din_ahmad_ii: ['Q121189946'], deva_raya_ii: ['Q2336381'], kapilendra_deva: ['Q6366651'], rana_kumbha: ['Q6443727'],
  yaksha_malla: ['Q6167707'], parakramabahu_vi: ['Q7134858'], zhengtong: ['Q9983', 'Zhengtong'], esen_taishi: ['Q9263'],
  taisun_khan: ['Q9250', 'Taisun Khan'], sejong: ['Q37682', 'Sejong'], ashikaga_yoshimasa: ['Q447034'], sho_shitatsu: ['Q1060278'],
  le_nhan_tong: ['Q2988059'], maha_vijaya: ['Q11078491'], borommarachathirat_ii: ['Q889067'], tilokaraj: ['Q586326'],
  narapati_i: ['Q3336022'], binnya_ran_i: ['Q2903966'], min_khayi: ['Q6862552'], muhammad_shah_malacca: ['Q4260752', 'Muhammad Shah'],
  suhita: ['Q4128812'], niskala_wastu_kancana: ['Q23907566'], moctezuma_i: ['Q13702'], kiqab: [null, 'Kʼiqʼab'],
  pachacuti: ['Q213758', 'Pachacuti'],
  alessandro_i_georgia: ['Q2180153'],  // abdicates in 1442: not the head on the start date (see vakhtang_iv)
};

// Corrections to the region modules (each with its reason).
function fix(id, change, reason) {
  const r = data.rulers.find(x => x.id === id);
  if (!r) throw new Error('heads.js: no ruler ' + id);
  Object.assign(r, change);
  r.notes = (r.notes ? r.notes + ' ' : '') + reason;
}
// The name was the title of the cited article, not the ruler's.
fix('kiqab', { name: 'Kʼiqʼab' }, 'Nome corretto: la voce citata è quella del regno.');

// Rulers identified for the polities the region modules left without one, and
// replacements. N(id, name, entity, title, start, end, qid, options)
function N(id, name, entity, title, start, end, qid, o = {}) {
  const e = data.entities.find(x => x.id === entity);
  if (!e) throw new Error('heads.js: no entity ' + entity);
  data.rulers.push({
    id, name, entity_id: entity, title, reign_start: start ? String(start) : null, reign_end: end ? String(end) : null,
    status: 'draft', confidence: o.conf || 'medium', sources: (o.wiki ? [wp(o.wiki)] : []).concat(qid ? [wd(qid)] : []), notes: o.note || '',
  });
  ID[id] = [qid, o.short || null, o];
  e.ruler_id = id;
}

// Italy
N('ludovico_i_saluzzo', 'Ludovico I di Saluzzo', 'saluzzo', 'marchese', 1416, 1475, 'Q3839126', { wiki: 'Ludovico I of Saluzzo', conf: 'high' });
N('cosimo_medici', "Cosimo de' Medici", 'firenze', 'capo di fatto della Repubblica (nessuna carica sovrana)', 1434, 1464, 'Q48544', {
  wiki: "Cosimo de' Medici", conf: 'high', full: "Cosimo di Giovanni de' Medici", de_facto: true,
  note: 'Firenze resta una repubblica: la Signoria, presieduta dal gonfaloniere di giustizia, si rinnova ogni due mesi. Dal ritorno dall\'esilio (1434) Cosimo controlla l\'elezione delle magistrature senza ricoprire una carica sovrana.' });
N('francesco_sforza', 'Francesco Sforza', 'sforza_marca', 'signore della Marca (vicario e gonfaloniere della Chiesa)', 1434, 1447, 'Q310536', {
  wiki: 'Francesco I Sforza', note: 'Condottiero; nel 1443–1444 papa Eugenio IV e Alfonso V gli contendono la Marca.' });
N('sigismondo_malatesta', 'Sigismondo Pandolfo Malatesta', 'rimini', 'signore di Rimini (vicario papale)', 1432, 1468, 'Q506640', { wiki: 'Sigismondo Pandolfo Malatesta', conf: 'high', short: 'Sigismondo Malatesta' });
N('annibale_bentivoglio', 'Annibale I Bentivoglio', 'bologna', 'capo di fatto del comune', 1443, 1445, 'Q2298669', {
  wiki: 'Annibale I Bentivoglio', de_facto: true, note: 'Bologna resta sotto la sovranità papale con le sue magistrature comunali; Annibale vi domina dal 1443 ed è ucciso il 24 giugno 1445.' });
N('giovanni_i_monaco', 'Giovanni I Grimaldi', 'monaco', 'signore di Monaco', 1419, 1454, 'Q343273');
N('alessandro_masovia', 'Alessandro di Masovia', 'trento', 'principe vescovo di Trento', 1423, 1444, 'Q708141', { wiki: 'Alexander of Masovia', conf: 'high' });
N('paola_colonna', 'Paola Colonna', 'piombino', 'signora di Piombino', 1441, 1445, 'Q3893550', { wiki: 'Paola Colonna', female: true, note: 'Le succede nel 1445 la figlia Caterina Appiani.' });
N('pierre_de_foix', 'Pierre de Foix il Vecchio', 'avignone', 'cardinale legato di Avignone', 1433, 1464, 'Q2453490', { short: 'Pierre de Foix', note: 'Avignone e il Contado Venassino sono governati per il papa da un legato.' });
// France, the British Isles, the Low Countries
N('carlo_i_nevers', 'Carlo I di Nevers', 'nevers', 'conte di Nevers', 1415, 1464, 'Q659967', { wiki: 'Charles I, Count of Nevers', conf: 'high' });
N('james_fitzgerald_desmond', 'James FitzGerald', 'desmond', 'conte di Desmond', 1420, 1463, 'Q6133926', { wiki: 'James FitzGerald, 6th Earl of Desmond', note: 'La numerazione dei conti varia tra le fonti (VI o VII conte).' });
N('james_butler_ormond', 'James Butler', 'ormond', 'conte di Ormond', 1405, 1452, 'Q6130592', { wiki: 'James Butler, 4th Earl of Ormond', conf: 'high', full: 'James Butler, IV conte di Ormond' });
N('eoghan_o_neill', 'Eoghan Ó Néill', 'tir_eoghain', 're di Tír Eoghain', 1432, 1455, 'Q18756691');
N('ulick_ruadh_burke', 'Ulick Ruadh Burke', 'clanricarde', 'signore di Clanricarde', 1430, 1485, 'Q16206080', { wiki: 'Ulick Ruadh Burke' });
N('thomas_stanley', 'Thomas Stanley', 'mann', 're di Mann', 1432, 1459, 'Q456361', { wiki: 'Thomas Stanley, 1st Baron Stanley', note: 'Signore di Mann sotto la corona inglese; barone Stanley dal 1456.' });
N('jean_heinsberg', 'Giovanni di Heinsberg', 'liegi', 'principe vescovo di Liegi', 1419, 1455, 'Q318070', { wiki: 'John of Heinsberg', conf: 'high' });
N('rudolf_diepholt', 'Rodolfo di Diepholt', 'utrecht', 'principe vescovo di Utrecht', 1432, 1455, 'Q86391', { wiki: 'Rudolf van Diepholt', conf: 'high' });
N('arnoldo_egmond', "Arnoldo d'Egmond", 'gheldria', 'duca di Gheldria', 1423, 1465, 'Q464362', { wiki: 'Arnold, Duke of Guelders', conf: 'high' });
// The Empire
N('federico_emmerberg', 'Federico IV di Emmerberg', 'salisburgo', 'principe arcivescovo di Salisburgo', 1441, 1452, 'Q1229540');
N('federico_ii_cilli', 'Federico II di Celje', 'cilli', 'principe conte di Celje', 1435, 1454, 'Q372579', { wiki: 'Frederick II, Count of Celje', conf: 'high', note: 'Governa con il figlio Ulrico II.' });
N('enrico_vi_gorizia', 'Enrico VI di Gorizia', 'gorizia', 'conte di Gorizia', 1385, 1454, 'Q1599115', { wiki: 'Henry VI, Count of Gorizia' });
N('enrico_xvi_baviera', 'Enrico XVI di Baviera-Landshut', 'baviera_landshut', 'duca', 1393, 1450, 'Q62216', { wiki: 'Henry XVI, Duke of Bavaria', conf: 'high', full: 'Enrico XVI il Ricco, duca di Baviera-Landshut', short: 'Enrico XVI' });
N('ludovico_iv_palatinato', 'Ludovico IV del Palatinato', 'palatinato', 'principe elettore palatino', 1436, 1449, 'Q66918', { wiki: 'Louis IV, Elector Palatine', conf: 'high' });
N('jakob_sierck', 'Giacomo di Sierck', 'treviri', 'principe arcivescovo elettore di Treviri', 1439, 1456, 'Q101682', { conf: 'high' });
N('dietrich_moers', 'Teodorico II di Moers', 'colonia', 'principe arcivescovo elettore di Colonia', 1414, 1463, 'Q658788', { conf: 'high' });
N('dietrich_erbach', 'Teodorico Schenk di Erbach', 'magonza', 'principe arcivescovo elettore di Magonza', 1434, 1459, 'Q114689', { wiki: 'Dietrich Schenk von Erbach', conf: 'high' });
N('ulrico_v_wurttemberg', 'Ulrico V di Württemberg', 'wurttemberg', 'conte di Württemberg (Stoccarda)', 1433, 1480, 'Q247209', {
  wiki: 'Ulrich V, Count of Württemberg', note: 'Dal 1442 la contea è divisa: Ludovico I regna a Urach, Ulrico V a Stoccarda.' });
N('enrico_iv_meclemburgo', 'Enrico IV di Meclemburgo', 'meclemburgo', 'duca di Meclemburgo-Schwerin', 1422, 1477, 'Q65051', { wiki: 'Henry IV, Duke of Mecklenburg', note: 'Il Meclemburgo-Stargard ha un proprio duca.' });
N('wartislaw_ix', 'Vartislao IX di Pomerania', 'pomerania', 'duca di Pomerania-Wolgast', 1415, 1457, 'Q326198', { wiki: 'Wartislaw IX, Duke of Pomerania', note: 'La Pomerania-Stolp ha un proprio duca.' });
N('gunther_schwarzburg', 'Gunther di Schwarzburg', 'magdeburgo', 'principe arcivescovo di Magdeburgo', 1403, 1445, 'Q1561546', { conf: 'high' });
N('giovanni_ii_nassau', 'Giovanni II di Nassau-Saarbrücken', 'saarbruecken', 'conte', 1429, 1472, 'Q819814', { wiki: 'John II, Count of Nassau-Saarbrücken', short: 'Giovanni II di Nassau' });
N('wilhelm_raron', 'Guglielmo di Raron', 'vallese', 'principe vescovo di Sion', 1437, 1451, 'Q15854434');
N('kaspar_breitenlandenberg', 'Kaspar von Breitenlandenberg', 'san_gallo', 'principe abate di San Gallo', 1442, 1463, 'Q1686341', { wiki: 'Kaspar von Breitenlandenberg', conf: 'high' });
// Poland, Bohemia, Hungary, the Baltic
N('boleslao_iv_varsavia', 'Boleslao IV di Varsavia', 'masovia', 'duca di Masovia (Varsavia)', 1429, 1454, 'Q2349138', { wiki: 'Bolesław IV of Warsaw', note: 'Altri rami dei Piast di Masovia governano Płock e Rawa.' });
N('jan_jiskra', 'Giovanni Jiskra di Brandýs', 'jiskra', "capitano dell'Alta Ungheria (per Ladislao il Postumo)", 1440, 1462, 'Q1073614', { wiki: 'John Jiskra of Brandýs', conf: 'high', short: 'Giovanni Jiskra' });
N('ladislao_postumo_moravia', 'Ladislao il Postumo', 'moravia', 'margravio di Moravia (bambino)', 1440, 1457, 'Q116382', { wiki: 'Ladislaus the Posthumous', note: 'La stessa persona è duca d\'Austria; il margraviato è amministrato in suo nome.' });
N('franz_kuhschmalz', 'Francesco Kuhschmalz', 'varmia', 'principe vescovo di Varmia', 1424, 1457, 'Q110828', { conf: 'high' });
N('heidenreich_vincke', 'Heidenreich Vincke von Overberg', 'ordine_livoniano', "maestro dell'Ordine livoniano", 1438, 1450, 'Q2350500', { conf: 'high', short: 'Heidenreich Vincke' });
N('henning_scharpenberg', 'Henning Scharpenberg', 'riga_arcivescovato', 'arcivescovo di Riga', 1424, 1448, 'Q826191', { conf: 'high' });
N('bartholomaus_savijerwe', 'Bartolomeo Savijerwe', 'dorpat', 'principe vescovo di Dorpat', 1441, 1459, 'Q55088899');
// The Balkans and the Aegean
N('stefano_vukcic', 'Stefano Vukčić Kosača', 'kosaca', 'gran voivoda di Bosnia, signore di Hum', 1435, 1466, 'Q1312266', { wiki: 'Stjepan Vukčić Kosača', conf: 'high' });
N('giacomo_ii_crispo', 'Giacomo II Crispo', 'nasso', "duca dell'Arcipelago", 1437, 1447, 'Q2759331', { wiki: 'Giacomo II Crispo', conf: 'high' });
N('dorino_gattilusio', 'Dorino I Gattilusio', 'gattilusi', 'signore di Lesbo', 1428, 1455, 'Q1152695', { wiki: 'Dorino I Gattilusio', conf: 'high' });
// Russia, the steppe, the Caucasus
N('ivan_iii_ryazan', 'Ivan Fëdorovič', 'ryazan', "gran principe di Rjazan'", 1427, 1456, 'Q4195651');
N('alessio_i_teodoro', 'Alessio I di Teodoro', 'teodoro', 'principe di Teodoro', null, null, 'Q20028150', { conf: 'low', note: 'Date del regno discordanti nelle fonti (la morte è posta nel 1444 o nel 1447).' });
N('vakhtang_iv', 'Vakhtang IV di Georgia', 'georgia', 're', 1442, 1446, 'Q1944912', { wiki: 'Vakhtang IV of Georgia', note: 'Il padre Alessandro I abdica nel 1442 (o nel 1443 secondo altre fonti).' });
N('ivane_ii_jaqeli', 'Ivane II Jaqeli', 'samtskhe', 'atabeg di Samtskhe', null, 1444, 'Q12840659', { conf: 'low', note: 'Muore nel 1444; gli succede Aghbugha II. Le fonti divergono sulle date.' });
// The Islamic world
N('suleyman_dulkadir', 'Süleyman Bey', 'dulkadir', 'bey di Dulkadir', 1442, 1454, 'Q12846061');
N('muhammad_ibn_falah', 'Muhammad ibn Falah', 'mushasha', "capo del movimento musha'sha'", null, 1461, 'Q6932870', { conf: 'low', de_facto: true });
N('bahlul_lodi', 'Bahlul Lodi', 'lodi_punjab', 'governatore di Sirhind (di fatto autonomo)', null, 1451, 'Q2747189', { wiki: 'Bahlul Lodi', de_facto: true, note: 'Sultano di Delhi dal 1451.' });
N('mubarak_khan_khandesh', 'Miran Mubarak Khan I', 'khandesh', 'sultano', 1441, 1457, 'Q11937018', { short: 'Mubarak Khan' });
// South, East and Southeast Asia
N('susenphaa', 'Susenphaa', 'ahom', 're', 1439, 1488, 'Q7648863', { wiki: 'Susenphaa' });
N('dharma_manikya', 'Dharma Manikya I', 'tripura', 're', 1431, 1462, 'Q85756713', { wiki: 'Dharma Manikya I', conf: 'low' });
N('kanakasooriya', 'Kanakasooriya Cinkaiariyan', 'jaffna', 're di Jaffna', 1440, 1450, 'Q12982381', { wiki: 'Kanakasooriya Cinkaiariyan' });
N('drakpa_jungne', 'Drakpa Jungne', 'phagmodrupa', 'sovrano (desi)', 1432, 1445, 'Q2180323', { wiki: 'Drakpa Jungne' });
N('ponhea_yat', 'Ponhea Yat', 'khmer', 're', 1421, null, 'Q1385871', { wiki: 'Ponhea Yat', conf: 'low', note: 'Date del regno discusse.' });
N('chakkaphat', 'Chakkaphat Phaen Phaeo', 'lan_xang', 're', 1442, 1480, 'Q460302', { wiki: 'Chakkaphat Phaen Phaeo' });
N('sulaiman_brunei', 'Sulaiman', 'brunei', 'sultano', 1432, 1485, 'Q31888', { wiki: 'Sulaiman of Brunei', conf: 'low', note: 'Date del regno e della vita discordanti nelle fonti.' });

// What governs a polity without a single identified head.
//   collective: a council, an assembly or rotating magistrates;
//   vacant: the office exists and is empty;
//   disputed: claimants contest it and no one is the head;
//   unidentified: there is a head, but no person is identified reliably.
const GOV = {};
function G(entity, kind, office, note) {
  if (!data.entities.find(x => x.id === entity)) throw new Error('heads.js: no entity ' + entity);
  GOV[entity] = { kind, office, note: note || '' };
}
G('lucca', 'collective', 'Consiglio degli Anziani e gonfaloniere di giustizia', 'Magistrature elette a rotazione dopo la caduta di Paolo Guinigi (1430).');
G('siena', 'collective', 'Concistoro e capitano del popolo', 'Magistrature a rotazione.');
G('san_marino', 'collective', 'Capitani reggenti', 'Due capitani eletti ogni sei mesi.');
G('canari_gran_canaria', 'unidentified', 'due guanartemi (Gáldar e Telde)', 'I nomi dei guanartemi del 1444 non sono documentati con certezza.');
G('menceyatos_tenerife', 'unidentified', 'nove mencey', 'I nomi dei mencey del 1444 non sono documentati.');
G('signorie_gaeliche_midlands', 'collective', 'signori gaelici (O\'Connor Faly, MacGeoghegan, O\'Molloy)', 'Più signorie, nessun capo comune.');
G('tir_chonaill', 'unidentified', 're di Tír Chonaill (Ó Domhnaill)', 'Successione contesa negli anni 1430–1440; nessun elemento Wikidata identificato.');
G('thomond', 'unidentified', 're di Thomond (Ó Briain)', 'Successione del 1444 incerta nelle fonti consultate.');
G('frisia', 'collective', 'capi locali (hoofdelingen) e comunità', 'Libertà frisone: nessun signore territoriale.');
G('groninga', 'collective', 'consiglio cittadino', '');
G('austria_anteriore', 'unidentified', 'signore asburgico', 'Amministrazione divisa tra Federico III e Alberto VI negli anni 1440: nessun titolare identificato con certezza al 1° gennaio 1444.');
G('brunswick', 'collective', 'duchi dei rami guelfi', 'Più ducati e più duchi.');
G('strasburgo', 'collective', 'consiglio, Ammeister e Stettmeister', 'Città libera imperiale.');
G('lega_anseatica', 'collective', 'Dieta anseatica (Hansetag)', 'Lega di città senza un capo.');
G('confederazione_svizzera', 'collective', 'Dieta federale (Tagsatzung)', 'Confederazione di cantoni senza un capo.');
G('zurigo', 'collective', 'consiglio e borgomastri', '');
G('tre_leghe', 'collective', 'leghe di comuni', '');
G('friburgo', 'collective', 'consiglio e scoltetto (Schultheiss)', 'Città asburgica autonoma.');
G('boemia', 'vacant', 'interregno: diete e leghe regionali (Landfrieden)', 'Ladislao il Postumo è re designato, non incoronato.');
G('slesia', 'collective', 'duchi Piast di Slesia', 'Più ducati sotto la corona boema.');
G('confederazione_livonia', 'collective', 'Dieta livoniana (Landtag)', 'Ordine livoniano, vescovati e città.');
G('osel_wiek', 'unidentified', 'principe vescovo di Ösel-Wiek', 'Nessun elemento Wikidata identificato per il vescovo del 1444.');
G('ragusa', 'collective', 'rettore (mensile) e Minor Consiglio', 'Repubblica aristocratica.');
G('zeta', 'disputed', 'signoria contesa', 'Serbia, Venezia e signori locali se la contendono.');
G('dukagjini', 'disputed', 'principi Dukagjini', 'Due persone di nome Pal Dukagjini hanno elementi Wikidata con date diverse: associazione da verificare.');
G('maona_chio', 'collective', 'Maona dei Giustiniani (podestà eletto)', 'Compagnia genovese.');
G('novgorod', 'collective', 'veče, arcivescovo e posadnik', '');
G('pskov', 'collective', 'veče', '');
G('vjatka', 'collective', 'veče', '');
G('gazaria', 'collective', 'console genovese di Caffa (mandato annuale)', '');
G('nogai', 'unidentified', 'beg mangit', 'Nessun elemento Wikidata identificato per il capo del 1444.');
G('circassi', 'collective', 'principi e confederazioni tribali', '');
G('shamkhalato', 'unidentified', 'shamkhal', '');
G('emirati_curdi', 'collective', 'emiri curdi (Bitlis, Hakkari, Bohtan, Soran)', '');
G('aq_qoyunlu', 'disputed', 'beg della confederazione', 'Guerra di successione dopo il 1435; Hamza Bey vi prevale fino al 1444 secondo Wikipedia, ma nessun elemento Wikidata lo identifica.');
G('imamato_zaydita', 'disputed', 'imam', 'Pretendenti concorrenti.');
G('mazandaran_signorie', 'collective', 'dinastie locali (Bavandidi, Mar\'ashi, Kar-Kiya)', '');
G('gondwana', 'collective', 're gond (Garha, Kherla, Deogarh)', '');
G('jurchen_tribu', 'collective', 'capi tribali sotto le commende Ming', '');
G('kamakura_kubo', 'vacant', 'Kamakura kubō', 'Carica vacante dal 1439 al 1449; il potere è degli Uesugi.');
G('ezo_ainu', 'collective', 'comunità ainu', '');
G('stati_shan', 'collective', 'saopha dei principati shan', '');
G('makassar_stati', 'collective', 're di Luwu, Gowa e Bone', '');
G('haudenosaunee', 'collective', 'Gran Consiglio delle Cinque Nazioni', '');
G('tlaxcala', 'collective', 'quattro tlatoque', '');
G('regni_aymara', 'collective', 'signori di Colla, Lupaca e Pacajes', '');
G('chachapoya', 'collective', 'signorie confederate', '');
G('canari', 'collective', 'signorie confederate', '');
G('quitu_cara', 'collective', 'signorie confederate', '');
G('muisca', 'collective', 'zipa (Bacatá) e zaque (Hunza)', '');
G('tairona', 'collective', 'cacicazgos', '');
G('zenu', 'collective', 'cacicazgos', '');
// Every other polity without a ruler: there is a head, but no person is
// identified reliably for 1444 in the sources consulted.
for (const e of data.entities) {
  if (!e.ruler_id && !GOV[e.id]) GOV[e.id] = { kind: 'unidentified', office: '', note: 'Nessuna persona identificata con fonti verificabili per il 1444.' };
}
for (const e of data.entities) {
  if (e.ruler_id && GOV[e.id]) throw new Error('heads.js: ' + e.id + ' has both a ruler and a government entry');
  if (GOV[e.id]) e.governance = GOV[e.id];
}
// The name the map shows: without the parenthesis, and a numbered sovereign
// without his territory ("Carlo VII di Francia" -> "Carlo VII").
function shortName(name) {
  const plain = name.replace(/\s*\([^)]*\)\s*/g, ' ').trim();
  const m = /^(.+? [IVXL]+)\s+(?:di|d'|del|della|dell')\s*.+$/.exec(plain);
  return m ? m[1] : plain;
}
// Identity fields on the rulers (filled from the Wikidata snapshot by run.js).
for (const r of data.rulers) {
  const id = ID[r.id];
  if (!id) throw new Error('heads.js: ruler ' + r.id + ' has no identity entry (Q-id or null)');
  const [qid, short, o = {}] = id;
  r.wikidata = qid || null;
  r.short_name = short || shortName(r.name);
  if (o.full) r.full_name = o.full;
  if (o.de_facto) r.de_facto = true;
  if (o.female) r.sex = 'f';
  if (qid && !r.sources.some(s => s.source === 'wikidata')) r.sources.push(wd(qid));
}

module.exports = { ID, GOV };
