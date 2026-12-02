// Heraldry, step 2 (docs/heraldry.md): the decision on every candidate found by
// collect.js. Each acceptance names the period the image documents and a
// certainty; each rejection names the reason (later or earlier than 1444, a
// modern flag, a reconstruction without source, not a symbol of the state).
// Reviewer: assistant:claude, from the Commons file description and caption.
// This is not historical verification: only a person can verify (docs/heraldry.md).
'use strict';

// opts (optional): via ('infobox' | 'search' | 'flags_repository'), flag_id (the
// Flags Repository entry that pointed to the file), reviewed_on (ISO date; the
// decisions of Phase 2.8 are of 26 October 2026), from / to (EDTF years of use,
// when the period text does not state them).
const decisions = {};
const A = (entity, file, kind, role, certainty, period, opts = {}) => {
  (decisions[entity] ||= { accepted: [], rejected: [] }).accepted.push({ file, kind, role, certainty, period, ...opts });
};
const X = (entity, file, reason, opts = {}) => {
  (decisions[entity] ||= { accepted: [], rejected: [] }).rejected.push({ file, reason, ...opts });
};
const LATER = 'documenta un periodo successivo al 1444';
const EARLIER = 'documenta un periodo anteriore al 1444, cambiato prima della data iniziale';
const MODERN = 'simbolo moderno (regione, città, stato o istituzione attuale)';
const NOSOURCE = 'ricostruzione o attribuzione senza fonte d\'epoca indicata';
const NOTSYMBOL = 'non è un simbolo dello Stato (fotografia, moneta o altro oggetto)';

// --- Italy
A('savoia', 'Coat of arms of the Duchy of Savoy (XV-XVI century).svg', 'coat_of_arms', 'state', 'medium', 'stemma attestato sulle monete sabaude dal XV alla prima metà del XVI secolo');
X('savoia', 'Savoie flag.svg', MODERN);
A('saluzzo', 'Flag_of_the_Marquistate_of_Saluzzo_(14th_century-c._1507).svg', 'flag', 'state', 'medium', 'bandiera del marchesato, XIV secolo – 1507 circa', { from: '13XX', to: '1507~' });
A('saluzzo', 'Arms of the house of Del Vasto.svg', 'coat_of_arms', 'dynastic', 'low', 'armi della casa Del Vasto (Aleramici), senza data');
A('monferrato', 'Flag of Montferrat.svg', 'flag', 'state', 'low', 'bandiera del marchesato, senza data');
X('monferrato', 'Arms of the house of Palaiologos-Montferrat (2).svg', 'armi successive al 1494');
A('milano', 'Coat of arms of the Duchy of Milan (Sforza period).svg', 'coat_of_arms', 'state', 'medium', 'inquartato aquila imperiale e biscione, indicato per il 1395–1535');
A('milano', 'Flag of the Duchy of Milan (1450).svg', 'flag', 'state', 'low', 'bandiera del ducato intorno al 1450');
A('mantova', 'Flag of the Margraviate of Mantua (1328–1575).svg', 'flag', 'state', 'medium', 'bandiera dei Gonzaga signori e marchesi, 1328–1575');
A('mantova', 'Arms of Gianfrancesco I Gonzaga, Marquess of Mantua.svg', 'coat_of_arms', 'ruler', 'medium', 'armi personali del marchese regnante nel 1444');
A('venezia', 'Variant war flag of the Serene Republic of Venice.svg', 'flag', 'state', 'low', 'gonfalone di San Marco in variante di guerra, senza data: il leone marciano è medievale, questa resa no');
X('venezia', 'Flag of Republic of Venice (1659-1675).svg', LATER);
X('venezia', 'Coat of arms of Republic of Venice.svg', 'stemma dei secoli XVI–XVIII: ' + LATER);
X('ferrara', 'Arms of the house of Este (1).svg', 'armi estensi anteriori al 1431: ' + EARLIER);
A('genova', 'Flag of Genoa.svg', 'flag', 'state', 'medium', 'croce di San Giorgio, in uso a Genova dal medioevo');
X('genova', 'Coat of arms of Republic of Genoa.svg', 'stemma delle monete della fine del XVIII secolo: ' + LATER);
A('lucca', 'Arms of the Republic of Lucca.svg', 'coat_of_arms', 'state', 'low', 'stemma della repubblica, senza data');
A('lucca', 'Flag of Lucca.svg', 'flag', 'state', 'low', 'colori della città, senza data');
A('firenze', 'Stemma di Firenze dal 1251.svg', 'coat_of_arms', 'state', 'medium', 'giglio rosso in campo bianco, dal 1251');
A('firenze', 'Flag of Florence.svg', 'flag', 'state', 'medium', 'bandiera guelfa dal 1251');
A('siena', 'Flag of Siena.svg', 'flag', 'state', 'medium', 'balzana bianca e nera, attestata dal 1246');
A('siena', 'Stemma Repubblica di Siena.svg', 'coat_of_arms', 'state', 'low', 'stemma della repubblica, senza data');
A('stato_chiesa', 'Coat of arms of the Papal States (Renaissance shape).svg', 'coat_of_arms', 'state', 'medium', 'chiavi decussate e triregno, XV–XIX secolo');
X('stato_chiesa', 'Flag of the Papal States (pre 1808).svg', 'bandiera documentata per il periodo fino al 1808 senza data d\'inizio sicura');
X('stato_chiesa', 'Papal proto-national flag.svg', LATER);
A('urbino', 'Coat of arms of Federico and Guidobaldo da Montefeltro.svg', 'coat_of_arms', 'dynastic', 'medium', 'armi dei Montefeltro dal 1443');
X('urbino', 'Flag of Duchy of Urbino.svg', 'bandiera da un dipinto di Timoteo Viti (circa 1500): ' + LATER);
A('bologna', 'Arms of the house of Bentivoglio.svg', 'coat_of_arms', 'dynastic', 'low', 'armi della casa Bentivoglio, senza data');
A('napoli', 'Bandera de Nápoles - Trastámara.svg', 'flag', 'state', 'medium', 'bandiera sotto il regime aragonese, 1442–1516');
X('napoli', 'Coat of Arms of Ferdinand I of Naples.svg', 'armi personali di Ferrante (re dal 1458): ' + LATER);
X('monaco', 'Flag of Monaco.svg', MODERN);
X('monaco', 'Great coat of arms of the house of Grimaldi.svg', 'grande arme moderna dei Grimaldi');
A('trento', 'Wappen Bistum Trient.png', 'coat_of_arms', 'state', 'low', 'aquila di San Venceslao del principato vescovile, senza data nel file');
X('trento', 'Flag of the Prince-Bishopric of Trent (1801-1802).svg', LATER);
A('piombino', 'Bandiera Appiani.svg', 'flag', 'dynastic', 'low', 'bandiera della famiglia Appiani, fino al 1628');
A('piombino', 'Arms of the house of Appiano.svg', 'coat_of_arms', 'dynastic', 'low', 'armi degli Appiani, senza data');
// --- Iberia
A('castiglia', 'Royal Coat of Arms of the Crown of Castile (15th Century).svg', 'coat_of_arms', 'state', 'medium', 'arme reale di Castiglia e León, disegno del XV secolo');
X('castiglia', 'Banner of arms crown of Castille Habsbourg style.svg', 'ricostruzione in stile asburgico (XVI–XVII secolo): ' + LATER);
A('corona_aragona', 'Royal Banner of Aragón.svg', 'flag', 'state', 'medium', 'insegna reale a pali d\'oro e di rosso, medievale');
A('corona_aragona', 'Royal arms of Aragon (Crowned).svg', 'coat_of_arms', 'state', 'low', 'armi reali coronate, senza data');
A('navarra', 'Coat of Arms of the Kingdom of Navarre.svg', 'coat_of_arms', 'state', 'medium', 'catene di Navarra, 1234–1580');
A('navarra', 'Bandera de Reino de Navarra.svg', 'flag', 'state', 'low', 'versione antica, senza data');
X('portogallo', 'Flag of Portugal (1830–1910).svg', LATER);
X('portogallo', 'Coats of arms of the Kingdom of Portugal and Algarves (1834 to 1910) - Lesser.png', LATER);
A('granada', 'Royal Standard of Nasrid Dynasty Kingdom of Grenade.svg', 'flag', 'state', 'medium', 'stendardo rosso dei re nasridi con il motto dinastico');
A('granada', 'Coat of Arms of Nasrid Granada (modern emblazonment).svg', 'emblem', 'dynastic', 'low', 'scudo nasride con il motto, resa moderna');
X('andorra', 'Flag of Andorra.svg', MODERN);
X('andorra', 'Coat of arms of Andorra.svg', MODERN);
// --- France and the Low Countries
X('francia', 'Royal Standard of the King of France.svg', 'disegno del 1643: ' + LATER);
X('francia', 'Royal flag of France.svg', 'indicata per il periodo borbonico 1589–1792 nell\'infobox');
X('francia', 'Grand Royal Coat of Arms of France & Navarre.svg', 'arme di Francia e Navarra (1589–1792): ' + LATER);
A('inghilterra', 'Royal standard of England (1406–1603).svg', 'flag', 'state', 'medium', 'insegna reale inquartata Francia moderna e Inghilterra, 1406–1603');
X('inghilterra', 'Flag of England.svg', 'croce di San Giorgio come bandiera nazionale dal XVI secolo: ' + LATER);
X('inghilterra', 'Coat of Arms of England (1558-1603).svg', LATER);
A('borgogna', 'Bandera de Borgoña.svg', 'flag', 'state', 'medium', 'insegna ducale inquartata Borgogna nuova e antica');
A('borgogna', 'Coat of arms of the Burgundian State.svg', 'coat_of_arms', 'state', 'low', 'armi dello Stato borgognone, senza data');
X('borgogna', 'Military flag of the Burgundian state under Duke Charles the Bold.jpg', 'Carlo il Temerario regna dal 1467: ' + LATER);
A('bretagna', 'Arms of Jean III de Bretagne.svg', 'coat_of_arms', 'state', 'medium', 'ermellino pieno, adottato nel 1316 e in uso nel XV secolo', { from: '1316' });
A('bretagna', 'Banniel Breizh 1.0.svg', 'flag', 'state', 'low', 'Kroaz Du, bandiera del ducato nel medioevo secondo l\'infobox');
X('bretagna', 'Drapeau de la province de Bretagne (1532).svg', LATER);
X('provenza', "Blason d'Aragon.svg", 'armi della casa di Barcellona: non quelle di Renato d\'Angiò, conte nel 1444');
A('lorena', 'Flag of Lorraine.svg', 'flag', 'state', 'low', 'banda con alerioni, indicata 1300–1766; il file è anche bandiera della regione moderna');
X('lorena', 'Flag of Lorrainian Union.svg', 'Guerra dei Trent\'anni: ' + LATER);
X('lorena', 'Achievement (coat of arms) of the House of Lorraine.svg', 'grande arme con quarti posteriori');
A('foix_bearn', 'Blason du comté de Foix.svg', 'coat_of_arms', 'state', 'low', 'pali di Foix, senza data');
X('foix_bearn', 'Flag of the County of Foix.svg', 'bandiera moderna della contea storica');
A('avignone', 'BlasonComtatVenaissin.svg', 'coat_of_arms', 'state', 'low', 'armi del Contado Venassino, senza data');
X('avignone', 'Flag of Comtat Venaissin.svg', 'bandiera senza fonte d\'epoca');
A('liegi', 'Wappen Bistum Lüttich.png', 'coat_of_arms', 'state', 'low', 'armi del principato vescovile, senza data nel file');
X('liegi', 'LuikVlag.svg', MODERN);
A('utrecht', 'Wappen Bistum Utrecht.png', 'coat_of_arms', 'state', 'low', 'armi del principato vescovile, senza data nel file');
A('utrecht', 'Flag of the prince-bishopric of Utrecht.svg', 'flag', 'state', 'low', 'senza data');
X('gheldria', 'Guelders-Jülich Arms.svg', 'armi dell\'unione Gheldria-Jülich, terminata nel 1423: ' + EARLIER);
X('groninga', 'Flag of Groningen City.svg', MODERN);
// --- British Isles
A('scozia', 'Royal Banner of Scotland.svg', 'flag', 'state', 'low', 'leone rampante del re di Scozia; l\'infobox lo data 1565–1603, ma descrive le armi antiche', { no_years: true });
X('scozia', 'Flag of Scotland (traditional).svg', 'indicata per il 1542–1707');
X('scozia', 'Royal Coat of Arms of the Kingdom of Scotland.svg', LATER);
A('signoria_irlanda', 'Coat of arms of the Lordship of Ireland.svg', 'coat_of_arms', 'state', 'low', 'tre corone; riconosciute come armi della signoria da una commissione di Edoardo IV (dopo il 1461)');
A('signoria_irlanda', 'Banner of the Lordship of Ireland.svg', 'flag', 'state', 'low', 'insegna delle tre corone, senza data');
A('tir_eoghain', "O'Neill Tyrone.png", 'coat_of_arms', 'dynastic', 'low', 'armi degli O\'Neill (mano rossa), senza data');
A('tir_chonaill', "Arms of the house of O'Donnell (ancient).svg", 'coat_of_arms', 'dynastic', 'low', 'armi antiche degli O\'Donnell, senza data');
X('thomond', 'Sword of Nuada.png', 'armi attribuite ai Dalcassi senza fonte d\'epoca');
// --- Empire
A('sacro_romano_impero', 'Coat of Arms of the Holy Roman Emperor (c.1433-c.1450).svg', 'coat_of_arms', 'state', 'medium', 'aquila bicipite imperiale, circa 1433–1450');
A('sacro_romano_impero', 'Banner of the Holy Roman Emperor with haloes (1400-1806).svg', 'flag', 'state', 'medium', 'vessillo imperiale, 1400 (1430) – 1806');
A('austria', 'Flag of Austria (1230–1934, 1945–2000).svg', 'flag', 'state', 'medium', 'fascia d\'argento in campo rosso (Bindenschild), dal 1230');
X('austria', 'Bindenschild Privilegium maius 1512.svg', 'esemplare del 1512: ' + LATER);
A('austria_anteriore', 'Flag of Austria (1230–1934, 1945–2000).svg', 'flag', 'state', 'low', 'Bindenschild asburgico, lo stesso dell\'Austria (domini della stessa casa)');
X('austria_anteriore', 'Bindenschild Privilegium maius 1512.svg', LATER);
A('tirolo', 'Arms of the County of Tyrol.svg', 'coat_of_arms', 'state', 'medium', 'aquila rossa del Tirolo, senza data');
X('tirolo', 'Flag of Tirol.svg', MODERN);
A('salisburgo', 'Wappen Erzbistum Salzburg.png', 'coat_of_arms', 'state', 'low', 'armi del principato arcivescovile, senza data nel file');
A('gorizia', 'Arms of the house of Gorizia.svg', 'coat_of_arms', 'dynastic', 'low', 'armi dei conti di Gorizia, senza data');
X('gorizia', 'Flag of the County of Gorizia.svg', 'anche bandiera della provincia moderna, senza fonte d\'epoca');
A('baviera_monaco', 'Banner of Bavaria-München.svg', 'flag', 'state', 'medium', 'insegna di Baviera-Monaco prima del 1507');
X('baviera_monaco', 'Wappen Kurpfalz.svg', 'armi del Palatinato: attribuzione ambigua per Baviera-Monaco');
A('baviera_landshut', 'Banner_of_Bavaria-Landshut.svg', 'flag', 'state', 'medium', 'insegna di Baviera-Landshut');
A('sassonia', 'Arms of Elector of Saxony.svg', 'coat_of_arms', 'state', 'low', 'armi elettorali dei Wettin da depictions d\'epoca, senza data precisa');
A('sassonia', 'Flag of Electoral Saxony.svg', 'flag', 'state', 'low', 'senza data');
X('sassonia', 'State flag of Saxony before 1815.svg', 'senza data d\'inizio sicura');
A('brandeburgo', 'Arms of Brandenburg.svg', 'coat_of_arms', 'state', 'low', 'aquila rossa del Brandeburgo, senza data');
X('brandeburgo', 'Pabellon de Brandeburgo (c. 1684).svg', LATER);
X('brandeburgo', 'Flag of Brandenburg (1660–1750).svg', LATER);
A('palatinato', 'Arms of the Electoral Palatinate (Variant 1).svg', 'coat_of_arms', 'state', 'medium', 'armi elettorali, 1356–1803');
A('palatinato', 'Banner of the Palatinate.svg', 'flag', 'state', 'low', 'fino al 1776, senza data d\'inizio');
X('palatinato', 'Flag of The Electoral Palatinate (1604).svg', LATER);
A('treviri', 'Wappen Erzbistum Trier.png', 'coat_of_arms', 'state', 'low', 'croce rossa dell\'elettorato, senza data nel file');
A('treviri', "Red St George's Cross.svg", 'flag', 'state', 'low', 'croce rossa usata dall\'arcivescovato di Treviri (898–1794 secondo la descrizione)');
A('colonia', 'Wappen Erzbistum Köln.png', 'coat_of_arms', 'state', 'low', 'croce nera dell\'elettorato, senza data nel file');
X('colonia', "Black St George's Cross.svg", 'indicata dal 1475: ' + LATER);
A('magonza', 'Wappen Erzbistum Mainz.png', 'coat_of_arms', 'state', 'low', 'ruota di Magonza, senza data nel file');
A('magonza', 'Banner of the Electorate of Mainz.svg', 'flag', 'state', 'low', 'senza data');
A('assia', 'Arms of the house of Hesse.svg', 'coat_of_arms', 'dynastic', 'low', 'leone fasciato dei langravi, senza data');
X('assia', 'Old flag of Hesse.png', 'bandiera senza fonte d\'epoca');
A('wurttemberg', 'Armoiries Wurtemberg.svg', 'coat_of_arms', 'state', 'low', 'corna di cervo dei conti, senza data');
X('wurttemberg', 'Wuerttemberg Banner.svg', 'insegna del ducato, 1495–1803: ' + LATER);
A('brunswick', 'Coat of Arms of Brunswick-Lüneburg.svg', 'coat_of_arms', 'state', 'low', 'leoni di Brunswick e leone di Lüneburg, senza data');
X('pomerania', 'Coat of arms of the House of Pomerania (XVI century).svg', LATER);
A('magdeburgo', 'Coat of Arms of the Archbishopric of Magdeburg.svg', 'coat_of_arms', 'state', 'low', 'armi dell\'arcivescovato, senza data');
A('saarbruecken', 'Arms of the house of Nassau-Saarbrücken.svg', 'coat_of_arms', 'dynastic', 'low', 'armi della casa, senza data');
A('lega_anseatica', 'Hanseatenwimpel.svg', 'flag', 'state', 'low', 'pennone anseatico rosso e bianco, senza data');
X('confederazione_svizzera', 'Early Swiss cross.svg', 'segno di campo dal 1470 circa: ' + LATER);
X('confederazione_svizzera', '13 cantons 1577.png', LATER);
X('vallese', 'Wappen Bistum Sitten.png', 'file del 2010 senza fonte, stemma usato dal sito della diocesi dal 2002');
X('tre_leghe', 'Wappen Drei Bünde.svg', 'da una moneta del 1547: ' + LATER);
X('friburgo', 'CHE Fribourg Flag.svg', MODERN);
// --- Scandinavia and the Baltic
A('danimarca', 'Flag of Denmark.svg', 'flag', 'state', 'low', 'Dannebrog: ufficiale dal 1625 secondo l\'infobox, in uso già nel medioevo secondo la tradizione', { no_years: true });
X('danimarca', 'Royal Arms of Denmark & Norway (1699–1819).svg', LATER);
A('polonia', 'Herb_Polska_(Alex_K).svg', 'coat_of_arms', 'state', 'low', 'aquila bianca coronata, senza data');
A('masovia', 'Chorągiew księcia mazowieckiego Siemowita.svg', 'flag', 'state', 'medium', 'insegna del duca Siemowit a Grunwald, 1410');
X('masovia', 'POL województwo mazowieckie COA 2002 - 2006.svg', MODERN);
X('ungheria', 'Flag of Matthias I of Hungary (variant).svg', 'Mattia Corvino regna dal 1458: ' + LATER);
X('ungheria', 'Flag of Hungary (Battle of Baia 1467).svg', LATER);
X('ungheria', 'Coa Hungary Country History Mathias Corvinus 4(1458-1490).svg', LATER);
A('boemia', 'Royal banner of the Kingdom of Bohemia (colorful).svg', 'flag', 'state', 'medium', 'insegna reale medievale (1305)');
X('boemia', 'Flag of Bohemia.svg', 'fonte web moderna, senza data');
X('boemia', 'Coat of arms of the Kingdom of Bohemia.svg', 'dalla Wappenrolle austro-ungarica del 1890: ' + LATER);
A('moravia', 'Coat of arms of the Margraviate of Moravia.svg', 'coat_of_arms', 'state', 'low', 'aquila a scacchi della Moravia, senza data');
X('moravia', 'Historická moravská vlajka.jpg', 'bandiera storica non ufficiale, senza data');
X('slesia', 'Banner of the Duchy of Silesia.svg', 'XVI–XVII secolo: ' + LATER);
X('slesia', 'Coat of arms of the Duchy of Silesia.svg', 'dall\'atlante di Blaeu (1645): ' + LATER);
A('ordine_teutonico', 'Insignia Germany Order Teutonic.svg', 'emblem', 'state', 'medium', 'croce nera dell\'Ordine');
A('varmia', 'Grunwald Warmia.svg', 'flag', 'state', 'medium', 'insegna del vescovato di Varmia a Grunwald, 1410');
A('varmia', 'Wappen Bistum Ermland.png', 'coat_of_arms', 'state', 'low', 'senza data nel file');
A('lituania', 'Flag of the Grand Duchy of Lithuania (1403–1410).svg', 'flag', 'state', 'low', 'insegne lituane a Grunwald, 1403–1410');
X('lituania', 'Coat of arms of the Grand Duchy of Lithuania (A. Guagnini, 1581).svg', LATER);
A('riga_arcivescovato', 'Rigasiebmacher new.png', 'coat_of_arms', 'state', 'low', 'armi dell\'arcivescovato, 1201–1561 secondo la descrizione');
A('dorpat', 'Biskupstwo Dorpatu COA.svg', 'coat_of_arms', 'state', 'low', 'senza data');
A('osel_wiek', 'Herb diecezji Ozylii.svg', 'coat_of_arms', 'state', 'low', 'senza data');
// --- Balkans, Byzantium, the Black Sea
A('bizantino', 'Byzantine imperial flag, 14th century.svg', 'flag', 'state', 'medium', 'insegna imperiale del Libro de todos los reynos, XIV secolo');
A('bizantino', 'Byzantine Eagle.svg', 'emblem', 'dynastic', 'medium', 'aquila bicipite con il simplegma dei Paleologi');
A('morea', 'Byzantine imperial flag, 14th century.svg', 'flag', 'state', 'low', 'insegna imperiale bizantina (il despotato è un appannaggio dei Paleologi)');
X('morea', 'Σφραγίς Δημητρίου Παλαιολόγου.svg', 'Demetrio è despota dal 1449: ' + LATER);
X('ottomano', 'Coat of arms of the Ottoman Empire (1882–1922).svg', LATER);
X('ottomano', 'Flag of the Ottoman Empire (1844–1922).svg', LATER);
X('serbia', 'Coat of arms of the Serbian Despotate.svg', 'da un armoriale occidentale del 1576: fonte tarda');
A('bosnia', 'Banner of King Tvrtko I of Bosnia.svg', 'flag', 'state', 'medium', 'insegna di Tvrtko I dal suo sigillo (XIV secolo)');
A('bosnia', 'Coat of arms of Kingdom of Bosnia.svg', 'coat_of_arms', 'state', 'low', 'senza data');
A('ragusa', 'St. Blaise - State Flag of the Ragusan Republic.svg', 'flag', 'state', 'low', 'bandiera di San Biagio, variante senza data');
A('ragusa', 'Ragusan Republic Coat of Arms.svg', 'coat_of_arms', 'state', 'low', 'variante a fasce bianche, senza data');
A('kastrioti', 'Albania Flag.png', 'flag', 'state', 'low', 'insegna rossa con aquila nera descritta da Marin Barleti (biografo del XVI secolo)');
A('kastrioti', 'Coat of arms of the House of Kastrioti.svg', 'coat_of_arms', 'dynastic', 'low', 'ricostruzione digitale da un\'illustrazione a stampa');
A('dukagjini', 'Stema e Dukagjinëve.png', 'coat_of_arms', 'dynastic', 'low', 'più antica raffigurazione nota delle armi, senza data');
X('valacchia', 'Flag of Wallachia.svg', 'circa 1593–1611: ' + LATER);
X('valacchia', 'Flag of Wallachia 1858.svg', LATER);
X('valacchia', 'Seal of Radu IV the Great of Wallachia 1499 reconstructed & colored.png', LATER);
A('moldavia', 'Flag of Moldavia.svg', 'flag', 'state', 'medium', 'ricostruzione dal sigillo di Alessandro il Buono (1400–1432), XIV–XV secolo');
X('moldavia', 'Flag of Moldavia in 1831.svg', LATER);
X('moldavia', 'Coat of arms of Moldavia.svg', 'dai sigilli di Stefano il Grande (dal 1457): ' + LATER);
X('atene', 'Arms of the House of de la Roche.svg', 'prima dinastia, fino al 1308: ' + EARLIER);
A('epiro', 'Coat of arms of Carlo I Tocco in Arta.svg', 'coat_of_arms', 'dynastic', 'low', 'armi di Carlo I Tocco (morto nel 1429), casa regnante nel 1444');
A('maona_chio', 'Arms of the house of Giustiniani (2).svg', 'coat_of_arms', 'dynastic', 'medium', 'armi dei Giustiniani dopo il 1413');
X('maona_chio', 'Flag of Genoa.svg', 'bandiera di Genova, non della Maona');
A('cipro', 'Stemma reale di Giano di Cipro.svg', 'flag', 'state', 'medium', 'insegna reale di Giano di Lusignano, XV secolo');
X('cipro', 'Coat of Arms of the House of Lusignan (Kings of Armenia, Cyprus and Jerusalem).svg', 'inquartato senza data con pretese su Armenia e Gerusalemme');
X('moscovia', 'Seal of Ivan 3 (reverse).svg', 'Ivan III regna dal 1462: ' + LATER);
A('pskov', 'Печать Плесковская.svg', 'seal', 'state', 'low', 'sigillo di Pskov vettorizzato, senza data');
A('tver', 'Symbol of Principality of Tver.svg', 'seal', 'state', 'low', 'sigillo del principato, senza data');
A('ryazan', 'Symbol Duchy of Ryazan.svg', 'emblem', 'state', 'medium', 'tamga principesca dalle monete di Fëdor Ol\'govič (1402–1417)');
A('grande_perm', 'GreatPermEmblem.png', 'emblem', 'state', 'low', 'restauro di un ornamento di faretra');
A('kazan', 'Banner of Kazan.svg', 'flag', 'state', 'low', 'insegna di battaglia, colori variabili secondo la descrizione');
A('crimea_khanato', 'Flag of the Crimean Khanate (15th century).svg', 'flag', 'state', 'medium', 'tamga dei Giray su campo azzurro, XV secolo');
X('crimea_khanato', 'Coat of arms of Crimean Khanate.png', 'XVII–XVIII secolo: ' + LATER);
A('teodoro', 'Coat of arms of Gothia.svg', 'coat_of_arms', 'state', 'low', 'senza data');
X('circassi', 'Адыгэ ныпыр.svg', 'XIX secolo: ' + LATER);
X('circassi', 'Circassian_National_Banner_-_Longworth_Description.svg', 'XIX secolo: ' + LATER);
X('shamkhalato', 'Flag of the Shamkhalate of Tarki.jpg', 'bandiera riferita da una fonte web, senza fonte d\'epoca');
X('shamkhalato', 'Тарковські.png', 'stemma del 1853: ' + LATER);
X('shamkhalato', 'Shamkhalate.jpg', 'file senza descrizione né licenza');
// --- Africa
A('alodia', 'Possible Flag of the Kingdom of Alodia (c. 1350).svg', 'flag', 'state', 'low', 'possibile insegna secondo l\'Atlante catalano del 1375');
X('etiopia', 'Imperial coat of arms of Ethiopia (Haile Selassie).svg', LATER);
X('etiopia', 'Flag of Ethiopia (1897–1974).svg', LATER);
X('etiopia', 'Flag of Ethiopia (Blank).svg', MODERN);
X('adal', 'Flag of Adal Sultanate.svg', 'insegne delle forze di Ahmad al-Ghazi (anni 1530): ' + LATER);
X('ajuran', 'Muzzaffar (Mogadishu area) flag according to 1576 Portuguese map.svg', 'carta portoghese del 1576, interpretazione: ' + LATER);
X('mogadiscio', 'Flag of Mogadishu.png', 'carta del 1563: ' + LATER);
X('zazzau', 'Flag of the Zaria Emirate.svg', MODERN);
X('nupe', 'Flag of Nupe.svg', MODERN);
X('kongo', 'Flag of the Kingdom of Kongo according to Giovanni Cavazzi da Montecuccolo.svg', 'anni 1650: ' + LATER);
X('kongo', 'Portuguese Arms of the Kings of Kongo.svg', 'armi concesse ad Alfonso I (1512 circa): ' + LATER);
X('loango', 'Flag_of_the_Kingdom_of_Loango.svg', NOSOURCE);
X('loango', 'R.L_Armoiries.png', 'descrizione illeggibile, nessuna fonte');
X('buganda', 'Flag of Buganda.svg', MODERN);
X('buganda', 'Coat of Arms of the Kingdom of Buganda.svg', MODERN);
X('ruanda', 'Emblem of Rwanda (circa 1920-1962).svg', LATER);
X('kilwa', 'Flag used in the east coast of Tanzania according to a Portuguese 1576 map.svg', 'carta del 1576: ' + LATER);
// --- Asia
A('ramadanidi', 'Yuregir.svg', 'emblem', 'state', 'low', 'tamga della tribù Yüreğir, senza data');
A('trebisonda', 'Banner of the Empire of Trebizond.svg', 'flag', 'state', 'medium', 'insegna con aquila bicipite dei portolani occidentali');
A('aq_qoyunlu', 'Tamga of Bayandur (Aq Qoyunlu version).svg', 'emblem', 'state', 'low', 'tamga del clan Bayandur usata dagli Aq Qoyunlu');
X('kathiri', 'Kathiri flag.svg', MODERN);
X('kathiri', 'Emblem of the Kathiri State.svg', MODERN);
X('mahra', 'Flag of the Mahra Sultanate.svg', MODERN);
X('imamato_oman', 'Flag of the Imamate of Oman (1954–1959).svg', LATER);
X('imamato_oman', 'Omani Imamate Emblem.png', MODERN);
X('hormuz', 'Flag of Ormus.png', 'descrizione di un comandante portoghese del XVII secolo: ' + LATER);
A('georgia', 'Flag of Kingdom of Georgia.svg', 'flag', 'state', 'medium', 'insegna del regno nei portolani del XIV–XV secolo (Dulcert, Pizzigano)');
X('georgia', 'Coat of arms Kingdom of Georgia.svg', 'atlante di Vachušti (1745): ' + LATER);
X('samtskhe', 'Flag of the Principality of Samtskhe.svg', 'secondo Vachušti (1745): ' + LATER);
X('samtskhe', 'Coat of arms of Principality of Samtskhe.svg', 'atlante di Vachušti (1745): ' + LATER);
X('shirvan', 'Coat of arms of Shirvan.svg', 'da Vachušti (XVIII secolo): ' + LATER);
X('abkhazia_principato', 'Principality of Abkhazia coat of arms.svg', 'XVIII secolo: ' + LATER);
A('kashmir', 'Blood Flag.svg', 'flag', 'state', 'low', 'stendardi rosso sangue descritti dal cronista Jonaraja (XV secolo)');
X('jaunpur', 'Jaunpur Sultante, Shams al-Din Ibrahim Shah, dated 1438.jpg', NOTSYMBOL);
X('bengala', 'Alam (banner) of Ala-ud-din Husain Shah.svg', 'Husain Shah regna dal 1494: ' + LATER);
X('mewar', 'In mewar-state.png', 'bandiera dello Stato principesco, senza fonte d\'epoca');
X('mewar', 'Coat_of_arms_of_Udaipur_State.png', 'disegno del 1877: ' + LATER);
X('manipur', 'Manipur Coat of Arms.svg', MODERN);
X('tripura', 'Flag of Tripura State.png', MODERN);
X('tripura', 'Coat of Arms of Tripura Princely State.gif', MODERN);
X('kotte', 'Flag of Kotte.svg', NOSOURCE);
X('maldive', 'Flag of the Maldives until 1903.svg', 'inizio XX secolo: ' + LATER);
X('yuan_settentrionali', 'Imperial Seal of the Mongols 1246.svg', 'sigillo di Güyük (1246) dell\'Impero mongolo unito: ' + EARLIER);
X('guge', '古格阴霾.jpg', NOTSYMBOL);
X('joseon', 'Flag of Korea (1882–1910).svg', LATER);
X('joseon', 'Flag of the king of Joseon.svg', 'manoscritto del Kyujanggak senza data, probabilmente tardo');
X('joseon', 'Emblem of Joseon (1884–1897).svg', LATER);
A('ashikaga', 'Ashikaga_mon.svg', 'emblem', 'dynastic', 'medium', 'mon del clan Ashikaga (due tratti orizzontali)');
A('ryukyu', 'Hidari mitsudomoe.svg', 'emblem', 'dynastic', 'low', 'mon reale (tomoe a tre virgole), senza data');
X('ryukyu', 'Merchant flag of the Ryukyu Kingdom.svg', 'bandiera mercantile senza data d\'epoca');
X('dai_viet', 'Bình Hải Tướng Quân Chi Ấn.png', 'sigillo di un titolo militare, non dello Stato');
A('ayutthaya', 'Flag of Thailand (Ayutthaya period).svg', 'flag', 'state', 'low', 'bandiera commerciale rossa del periodo di Ayutthaya, 1351–1767');
X('ayutthaya', 'Seal of Ayutthaya (King Narai) goldStamp bgred.png', 'regno di Narai (1657–1688): ' + LATER);
X('lan_na', 'Seal of Lanna Kingdom.png', NOSOURCE);
A('hanthawaddy', 'Golden Hintar flag of Burma.svg', 'flag', 'state', 'low', 'bandiera della hintha d\'oro, 1300–1500 secondo la descrizione');
X('pattani', 'Flag of Patani Kingdom (until 1816).svg', 'senza data d\'inizio');
A('majapahit', 'Surya Majapahit Gold.svg', 'emblem', 'state', 'medium', 'Surya Majapahit, emblema frequente nelle rovine dell\'impero');
X('majapahit', 'Naval flag of Majapahit Kingdom.svg', 'bandiera ricostruita senza fonte d\'epoca');
X('brunei', 'Old Flag of Brunei.svg', 'prima del 1906, senza data d\'inizio');
X('brunei', 'OmarAliSaifuddinIBruneiPitisEmblem.png', 'emblema del 1852–1885: ' + LATER);
X('sulu', 'Late 19th Century Flag of Sulu.svg', LATER);
X('ternate', 'Flag of the Ternate Sultanate.png', NOSOURCE);
X('ternate', 'Flag carried during a Ternatean king ceremony, de Bry (1601).svg', LATER);
X('tidore', 'Flag of the Sultanate of Tidore.png', 'da una pubblicazione del 1890: ' + LATER);
X('pagaruyung', 'Flag of Minang.svg', 'marawa minangkabau, senza data d\'epoca');
X('pagaruyung', 'Minangkabau royal seal.svg', 'sigillo del XIX secolo: ' + LATER);
A('makassar_stati', 'Macangnge Flag of Luwu.jpg', 'flag', 'state', 'low', 'bandiera Macangnge di Luwu conservata in museo, senza data');
X('kedah', 'Flag of Kedah.svg', MODERN);
X('kedah', 'Coat of arms of Kedah.svg', MODERN);
// --- Americas and Oceania
X('haudenosaunee', 'Haudenosaunee seal.png', MODERN);
X('haudenosaunee', 'Flag of the Iroquois Confederacy.svg', 'bandiera moderna dalla cintura di Hiawatha');
A('triplice_alleanza', 'Glyphs for the member States of the Aztec Triple Alliance.svg', 'emblem', 'state', 'low', 'glifi di Texcoco, Tenochtitlan e Tlacopan nel Codice Mendoza (circa 1541), tradizione precoloniale');
A('tlaxcala', 'Vexilloids de Tlaxcala.png', 'emblem', 'state', 'low', 'vessilloide dei guerrieri tlaxcaltechi nel Lienzo de Tlaxcala (XVI secolo)');
A('tlaxcala', 'TlaxcalaGlyph.jpg', 'emblem', 'state', 'low', 'glifo toponimico di Tlaxcala');
X('cuzcatlan', 'Cuscatlan glifo.svg', 'interpretazione moderna del glifo');
X('inca', 'Banner of the Inca Empire.svg', 'ricostruzione ad hoc dichiarata nella descrizione');
X('muisca', 'Bandera de la confederacion muisca.png', 'bandiera senza fonte (citation needed)');
X('tui_tonga', 'Flag of Tonga (1862-1866).svg', LATER);

// --- Commons search (search.js) for states whose infobox gave nothing usable.
// Accepted only: depictions of the time (portolan charts, the Libro del
// conoscimiento, armorials) or reconstructions that name a scholarly source.
const PORTOLAN = 'raffigurazione su carta nautica o atlante medievale, anteriore al 1444: certezza bassa';
X('ottomano', 'Flag of Turkey.svg', MODERN);
X('ottomano', 'Flag of the Ottoman Empire (1844–1922).svg', LATER);
X('ottomano', 'Coat of arms of the Ottoman Empire (1882–1922).svg', LATER);
X('ottomano', 'Flag of the Ottoman Empire 1499-1517.png', LATER);
A('ottomano', '1375OttomanflagCatalanatlas.svg', 'flag', 'state', 'low', 'bandiera attribuita agli Ottomani nell\'Atlante catalano (1375); ' + PORTOLAN);
A('timuridi', 'Timurid.svg', 'emblem', 'state', 'medium', 'tre anelli, simbolo di Timur sulle monete e sui sigilli timuridi (XIV–XV secolo)');
X('timuridi', 'Flag of Timurid Empire (16 Great Turkic Empires).svg', 'bandiera inventata negli anni 1960 (lo dice la descrizione)');
X('timuridi', 'Timurid flag in Mazandaran (1599 Safavid manuscript).jpg', LATER);
X('timuridi', 'Flag of Timurid Empire.png', NOSOURCE);
X('timuridi', 'Timurid Empire flag.svg', NOSOURCE);
A('mamelucchi', 'Mameluke Flag.svg', 'flag', 'state', 'low', 'stendardo giallo sul Cairo nell\'Atlante catalano (1375); ' + PORTOLAN);
X('mamelucchi', 'Coat of arms of the Mamluk Sultan of Egypt.svg', 'insegna personale di un sultano del 1413, non del sovrano del 1444');
X('mamelucchi', 'Flag of Mamluk Sultanate.png', NOSOURCE);
X('mamelucchi', 'Mamluk Sultanate in the Catalan Atlas (1375).jpg', NOTSYMBOL);
X('ungheria', 'Kingdom of Hungary against Moldavians flag in battle.jpg', 'scena di battaglia del 1467 in un codice del 1488, non un simbolo isolabile');
X('ungheria', 'Coat of arms of Hungary (1896-1915).svg', LATER);
A('hafsidi', 'Flag of Tunis during 14th century (variant).svg', 'flag', 'state', 'low', 'bandiera di Tunisi nelle carte nautiche del XIV secolo (Flags of the World); ' + PORTOLAN);
X('hafsidi', 'Flag of Hafsid Dynasty (1229 - 1574).svg', 'ricostruzione dichiarata senza riferimenti');
X('hafsidi', 'Flag of Hafsid Dynasty (15th century).svg', 'ricostruzione dichiarata senza riferimenti');
X('hafsidi', 'Flag of Hafsid Tunisia (1550).svg', LATER);
A('qara_qoyunlu', 'KarakoyunluFlag.png', 'flag', 'state', 'low', 'bandiera secondo İ. H. Uzunçarşılı, Anadolu Beylikleri ve Akkoyunlu, Karakoyunlu Devletleri (1937): ricostruzione di uno storico');
X('qara_qoyunlu', 'Flag of Kara Koyunlu dynasty.png', 'copia dello stesso disegno');
X('qara_qoyunlu', 'Qara Yusuf\'s war flag.png', 'ricostruzione da una fonte letteraria, bandiera personale di un sovrano morto nel 1420');
X('francia', 'Coat of Arms of Kingdom of France.svg', 'grande arme dei Borbone: ' + LATER);
X('francia', 'Battle of crecy froissart.jpg', NOTSYMBOL);
X('svezia', 'Skibsflaget fra Mariakirken i Lübeck.png', 'insegna di Erik di Pomerania (1427), sovrano precedente');
X('svezia', 'Flag of the Kalmar Union.svg', 'ricostruzione: la descrizione dice che non esistono prove');
X('norvegia', 'Skibsflaget fra Mariakirken i Lübeck.png', 'insegna di Erik di Pomerania (1427), sovrano precedente');
X('dai_viet', 'Lê dynasty flag.png', 'bandiera «usata dai media», senza fonte');
X('dai_viet', 'Vlag van Tunquin in China (alleged flag of the Revival Lê Dynasty) from a Dutch flag chart (1757).png', LATER);
X('ming', 'Flag of Ming Dynasty (fictitious).svg', 'bandiera dichiaratamente immaginaria');
X('ming', 'The flag 快资讯 claimed to have been used in the Ming Dynasty.jpg', 'nessuna prova documentaria (lo dice la descrizione)');
X('lan_xang', 'Drapeau du État fantoche contrôlé chine du Laos 1934.png', LATER);
X('portogallo', 'Flag of Portugal (1830–1910).svg', LATER);
X('portogallo', 'Flag of the Kingdom of the Algarve.svg', 'bandiera «putativa», senza fonte');
X('joseon', 'Coat of Arms of Early Joseon Dynasty.svg', NOSOURCE);
X('joseon', 'Flag of the king of Joseon.svg', LATER);
A('zayyanidi', 'Flag of the Kingdom of Tlemcen 1338-1488.png', 'flag', 'state', 'low', 'bandiera del regno di Tlemcen 1338–1488 secondo hubert-herald.nl, da carte nautiche');
A('zayyanidi', 'Flag of the Kingdom of Tlemcen (Book of All Kingdoms).svg', 'flag', 'state', 'low', 'bandiera attribuita a Tlemcen nel Libro del conoscimiento (seconda metà del XIV secolo)');
X('zayyanidi', 'Banner of Kingdom of Tlemcen according to Albino de Canepa (1489).svg', LATER);
A('valacchia', 'Coat of Arms of Wallachia - 1483.png', 'coat_of_arms', 'state', 'low', 'stemma della Valacchia nello stemmario di Conrad Grünenberg (1483), 39 anni dopo la data iniziale');
X('valacchia', 'Flag of Wallachia.svg', LATER);
X('valacchia', 'Coat of Arms of Wallachia.svg', NOSOURCE);
X('valacchia', 'Coa Romania Country Wallachia History (14th century).svg', 'possibile stemma della dinastia fino al 1330: ' + EARLIER);
X('mali', 'Mansa Musa.jpg', NOTSYMBOL);
X('mali', 'Flag of the Mali Empire.svg', 'possibile bandiera del XVII secolo: ' + LATER);
X('mali', 'Mali empire flag.png', NOSOURCE);
X('mali', 'Flag Of The Mali Empire.png', NOSOURCE);
A('marinidi', 'Banner of the Merinids.svg', 'flag', 'state', 'low', 'stendardo merinide secondo N. Mouline, Drapeaux du Maroc, p. 46: ricostruzione di uno storico');
X('marinidi', 'Emblem of Marinid Sultanate.svg', NOSOURCE);
X('marinidi', 'Flag of Marinid and Saadi Dynasty (1258-1420) (1554-1659).svg', 'periodo indicato 1258–1420: ' + EARLIER);
X('marinidi', 'Flag of Morocco.svg', MODERN);
X('champa', 'Flag of the Republic of Central Highlands and Champa.svg', MODERN);
X('champa', 'Flag of Champa.jpg', NOSOURCE);
X('ordine_livoniano', 'Map Flag of the Livonian Confederation (1410-1561).png', NOSOURCE);
X('ordine_livoniano', 'Brüggenei.jpg', NOTSYMBOL);
X('kaabu', 'Flag map of Kaabu.png', NOSOURCE);
X('hormuz', 'Flag of Kingdom of Hormuz.svg', NOSOURCE);
X('moscovia', 'Coat of arms of Moscow principality.png', NOSOURCE);
X('ajuran', 'Muzzaffar (Mogadishu area) flag according to 1576 Portuguese map.svg', 'interpretazione dichiarata molto speculativa, carta del 1576');
A('karaman', 'Flag of Konya Under Karamanid Rule.png', 'flag', 'state', 'low', 'bandiera di Konya, capitale karamanide, nel Libro del conoscimiento (seconda metà del XIV secolo)');
X('karaman', 'Karaman.png', 'bandiera falsa (lo dice la descrizione)');
X('karaman', 'Karamanid Dynasty flag.svg', NOSOURCE);
X('imamato_zaydita', 'Yemen İmamate Coat.png', 'sigillo dell\'imam Yahya (XX secolo): ' + LATER);
X('imamato_zaydita', 'Purported flag of the Imam of the Kingdom of Yemen.png', LATER);
X('austria_interna', 'Arms of Windic March.svg', 'stemma di una regione, non dello Stato');
X('nogai', 'Nogai flag.svg', MODERN);
X('nogai', 'Flag of Nogai Horde.svg', NOSOURCE);
X('adal', 'Flag of Adal.png', 'dalla descrizione di Castanhoso (1541): ' + LATER);
X('adal', 'Flag of Adal Sultanate.svg', NOSOURCE);
A('bengala', 'Bengal Sultanate flag.svg', 'flag', 'state', 'low', 'bandiera presso il Bengala nell\'Atlante catalano (1375), quando il sultanato esisteva già; ' + PORTOLAN);
X('bengala', 'Flag of the Bengal Sultanate (Armalec) in the Book of all kingdoms c. 1350.svg', 'l\'identificazione di «Armalec» con il Bengala è dubbia (di solito è Almalik, nel khanato Chagatai)');
X('bengala', 'Bengal sultanate flag reconstruction.svg', 'ricostruzione da una fonte portoghese del XVI secolo: ' + LATER);
X('bengala', 'Symbol of the Sultan of Bengal.svg', NOSOURCE);
X('kotte', 'Flag of Kotte.svg', NOSOURCE);
X('lan_na', 'Mangrai Monument.jpg', NOTSYMBOL);
X('malacca', 'The Flag of the Malacca Sultanate in 1502.jpg', 'attribuzione dichiarata errata nella descrizione (planisfero Cantino, 1502)');
X('emirati_curdi', 'Flag of the Emirate of Soran.svg', 'emirato di Soran 1816–1835: ' + LATER);
X('emirati_curdi', 'Flag of the Bahdinan Emirate (Mahfoudh Beg reconstruction).png', 'ricostruzione della metà del XX secolo');
A('rasulidi', 'رنك الدولة الرسولية.svg', 'emblem', 'state', 'medium', 'rosa rossa a cinque petali, rank (insegna) dei Rasulidi su madrase, iscrizioni e oggetti; la dinastia regna fino al 1454');
X('rasulidi', 'Flag of the Rasulid State The Red Rose.png', 'bandiera composta oggi dall\'insegna, senza fonte d\'epoca');
X('rasulidi', 'Flag of the Rasulid Dynasty.png', NOSOURCE);
X('confederazione_svizzera', 'Schwyz Banner.svg', 'insegna del cantone di Svitto, non della Confederazione (che nel 1444 non ha un simbolo comune)');
X('confederazione_svizzera', 'Cantonal flags Nancy 1477 1513.jpg', 'insegne dei cantoni in una cronaca del 1513: ' + NOTSYMBOL);
X('confederazione_svizzera', 'Chronicle of Switzerland by Petermann Etterlin (6793638).jpg', LATER);
A('novgorod', 'Banner of the Novgorod Republic (c. 1385).svg', 'flag', 'state', 'low', 'stendardo di Novgorod nel Libro del conoscimiento (circa 1385)');
X('novgorod', 'Coat of arms of the Novgorod Republic (c. 1385).svg', 'lo stesso stendardo ridisegnato come scudo: forma non attestata');
X('novgorod', 'Flag of Novgorod Oblast.svg', MODERN);
X('orda_grande', 'Flag of Golden Horde (16 Great Turkic Empires).svg', 'bandiera del progetto nazionalista dei «16 grandi imperi turchi» (XX secolo)');
X('orda_grande', 'Sildorian horde.png', NOSOURCE);
X('kongo', 'Flag of the Kingdom of Kongo according to Giovanni Cavazzi da Montecuccolo.svg', 'XVII secolo: ' + LATER);
X('kongo', 'Royal banner of Kongo (Afonso I).svg', 'insegna di Afonso I (re dal 1509): ' + LATER);
X('dulkadir', 'Flag of Dulkadir Beylik.png', NOSOURCE);
// Targeted searches (search.js id=query): armorials and seals of the time.
A('francia', 'Arms of the Kingdom of France (Moderne).svg', 'coat_of_arms', 'state', 'medium', 'France moderne, d\'azzurro a tre gigli d\'oro: arme dei re di Francia dal 1376 circa (Carlo V) al 1589');
X('francia', 'Wappenbuch Gelre--Frankreich.svg', 'France ancien dello stemmario di Gelre, sostituita da France moderne prima del 1444');
X('ungheria', 'Coa Hungary Country History (15th century).svg', 'senza fonte; la descrizione («primi re») contraddice il titolo');
X('ungheria', 'Coat of Arms of Louis the Great (Gelre Armorial).svg', 'armi personali di Luigi il Grande (morto nel 1382): sovrano precedente');
A('svezia', 'Armoiries de Suède (Gelre 1370-1395).svg', 'coat_of_arms', 'state', 'low', 'armi di Svezia disegnate dallo stemmario di Gelre, folio 65v (1370–1395)');
X('norvegia', 'GelreNorge.jpg', 'stemmario di Gelre, folio 66v: scudo inquartato Norvegia/Folkunga, armi personali di Haakon VI (morto nel 1380), sovrano precedente');
X('norvegia', 'Le roi de Norvegaie (King of Norway coat of arms 15th-c heraldic knight tabard caparison) Ancien Armorial Equestre de la Toison d Or et de l Europe au 15e siecle (L Larchey 1891).png', 'figura equestre intera, non un simbolo isolabile');
A('portogallo', 'Armoires portugal 1385.svg', 'coat_of_arms', 'state', 'medium', 'armi dei re di Portogallo della casa d\'Aviz, 1385–1481');
A('portogallo', 'Flag of the Kingdom of Portugal (1385–1485).svg', 'flag', 'state', 'medium', 'bandiera del regno, 1385–1485');
X('portogallo', 'CoA of Portugal (1248-1385) almond.svg', 'casa di Borgogna, 1248–1385: ' + EARLIER);
A('moscovia', 'Печать Василия II Васильевича Темного.svg', 'seal', 'state', 'medium', 'sigillo del gran principe Vasilij II (1425–1462), sovrano nel 1444; disegno da A. B. Lakier');
X('moscovia', 'Монета Василия Темного.jpg', NOTSYMBOL);
A('delhi', 'Delhi Sultanate Flag.svg', 'flag', 'state', 'low', 'bandiera grigia a banda nera presso Delhi nell\'Atlante catalano (1375), sotto i Tughlaq; nel 1444 regnano i Sayyid. ' + PORTOLAN);
X('vijayanagara', 'Flag of Vijayanagara Empire.png', NOSOURCE);

// --- Flags Repository (flags_repository.js, 27 October 2026): entries matched by
// Wikidata item. The repository's period is often that of the state, not of the
// drawing: each source file on Commons is judged by its own description, with the
// rules above. Files already decided above keep that decision.
const FR = flag_id => ({ via: 'flags_repository', flag_id, reviewed_on: '2026-10-27' });
const NOLICENCE = 'immagine propria del Flags Repository senza un file d\'origine né una licenza documentata per il singolo file';
A('castiglia', 'Royal Banner of the Crown of Castille (15th Century Style).svg', 'flag', 'state', 'low', 'pendone reale di Castiglia e León disegnato «in stile XV secolo», senza una fonte puntuale', FR('crown-of-castile'));
A('pomerania', 'Grunwald Słupsk i Szczecin.svg', 'flag', 'state', 'low', 'insegna del duca Casimiro di Pomerania-Stettino a Grunwald, 1410 (Banderia Prutenorum): un ramo del ducato, non il ducato intero', FR('duchy-of-pomerania'));
X('trento', 'Flag of the Prince-Bishopric of Trent.svg', 'bandiera senza data né fonte d\'epoca nella descrizione (disegno del 2022)', FR('prince-bishopric-of-trent'));
X('brandeburgo', 'Flag of Brandenburg (1657-1701).svg', 'Brandeburgo-Prussia 1657–1701: ' + LATER, FR('margraviate-of-brandenburg'));
X('polonia', 'Banner of Sigismund III Vasa.svg', 'stendardo di Sigismondo III Vasa, 1601–1621: ' + LATER, FR('crown-of-the-kingdom-of-poland'));
X('masovia', 'Chorągiew Mazowsza.svg', 'bandiera senza data né fonte d\'epoca nella descrizione', FR('duchy-of-masovia'));
X('serbia', 'Flag of the Serbian Despotate.svg', 'il repository la dichiara «reconstructed»; disegno del 2021 senza fonte: ' + NOSOURCE, FR('serbian-despotate'));
X('aq_qoyunlu', 'Flag of Ak Koyunlu.svg', 'il repository la dichiara «reconstructed»: ' + NOSOURCE, FR('aq-qoyunlu'));
X('gujarat', 'Flag of the Gujarat Sultanate.svg', 'il repository la dichiara «reconstructed»: ' + NOSOURCE, FR('gujarat-sultanate'));
X('ternate', 'Bendera Ternate - Almulk Buldan Ternate.svg', 'primo uso indicato sotto Zainal Abidin (sultano dal 1486): ' + LATER, FR('ternate-sultanate'));
for (const [entity, flag_id] of [['genova', 'genoa'], ['sacro_romano_impero', 'holy-roman-empire'], ['lega_anseatica', 'hanseatic-league'], ['boemia', 'kingdom-of-bohemia'],
                                 ['ordine_teutonico', 'teutonic-order'], ['lituania', 'grand-duchy-of-lithuania'], ['ragusa', 'republic-of-ragusa'], ['moldavia', 'moldavia']])
  X(entity, `flags-repository:${flag_id}.svg`, NOLICENCE, FR(flag_id));

// --- Phase 2.9 (10 November 2026): the states at war in 1444 that had never been searched (search.js). One accepted.
const S29 = { via: 'search', reviewed_on: '2026-11-10' };
A('sforza_marca', 'CoA Sforza.svg', 'coat_of_arms', 'dynastic', 'medium',
  'armi degli Attendolo Sforza (leone d\'oro con la mela cotogna), concesse da Roberto di Baviera nel 1401 e portate come conti di Cotignola; la descrizione cita Maspoli, «Arme e imprese viscontee sforzesche», Archivum heraldicum 111 (1997)',
  { ...S29, from: '1401' });
X('sforza_marca', 'Coat of Arms of Francesco Sforza, Duke of Milan, KG.png', 'armi di Francesco Sforza duca di Milano (dal 1450): ' + LATER, S29);
X('sforza_marca', 'Coat of Arms house of Sforza in color.JPG', NOTSYMBOL + ': fotografia di un rilievo', S29);
X('sforza_marca', 'Coat of arms of House of Sforza - Castelo Sforzesco - Milan 2014 (2).jpg', NOTSYMBOL + ': fotografia', S29);
X('sforza_marca', 'Coat of Arms of Cardinal Francesco Maria Sforza Pallavicino.svg', 'armi di un cardinale del XVII secolo: ' + LATER, S29);
X('sforza_marca', 'Coat of arms of Ludovico Maria Sforza, Duke of Bari.png', 'armi di Ludovico il Moro, duca di Bari dal 1479: ' + LATER, S29);
X('bornu', 'Kanem flag from dulcerta 1339-pt.svg', 'bandiera di «Organa» nell\'atlante di Dulcert (1339): attribuzione al Kanem discussa e anteriore al trasferimento dei Sayfawa nel Bornu; ' + EARLIER, S29);
X('bornu', 'Flag of the Kanem-Bornu Empire.svg', 'disegno del 2013 senza fonte: ' + NOSOURCE, S29);
X('bornu', 'The Kanem-Bornu Empire flag.jpg', NOSOURCE, S29);
X('bornu', 'The Kanem-Bornu Empire old flag.jpg', NOSOURCE, S29);
X('malwa', 'Sultanate of Malwa.png', 'carta o immagine senza data né fonte d\'epoca: ' + NOSOURCE, S29);
X('mewar', 'Mewar.svg', 'bandiera dello Stato principesco di Udaipur dal FOTW: ' + LATER, S29);
X('mewar', 'Flag of the Udaipur State.svg', 'bandiera dello Stato principesco di Udaipur: ' + LATER, S29);
X('mewar', 'Coat of arms of Udaipur State.png', 'stemma coloniale: ' + LATER, S29);
// zurigo, timbuctu_tuareg, bahmanidi: only books, photographs and maps (no isolable symbol); bulala, tarasco: no result.

// --- Phase 2.10 (10 November 2026): Commons search (search.js) for the 142 states without a symbol that had never been
// searched, by priority (great powers and dynasties first). Same rules: an isolable symbol whose file names a period
// that includes 1444 or a source of the time; an armorial of the time or arms of a known house without a date in the
// file are accepted with low certainty, as before (lucca, bologna, trento). Files that are not about the state (other
// people, places or modern organisations with the same name) are not listed.
const S210 = { via: 'search', reviewed_on: '2026-11-10' };
A('ferrara', 'Coat of arms of the House of Este (1431).svg', 'coat_of_arms', 'dynastic', 'medium',
  'armi della casa d\'Este dal 1431 (gigli di Francia concessi da Carlo VII) fino al 1452, quando Borso diventa duca di Modena; fonte indicata: heraldique-europeenne.org',
  { ...S210, from: '1431', to: '1452' });
X('ferrara', 'Coat of arms of the House of Este (1239).svg', 'armi estensi in uso fino al 1431: ' + EARLIER, S210);
X('ferrara', 'Coat of arms of the House of Este (1452).svg', 'armi del duca Borso dal 1452: ' + LATER, S210);
X('ferrara', 'Coat of arms of the House of Este (1471).svg', LATER, S210);
X('ferrara', 'Coat of arms of the House of Este in 1471.svg', LATER, S210);
X('ferrara', 'Coat of arms of the House of Este (1535).svg', LATER, S210);
X('ferrara', 'Coat of arms of the House of Este (1741).svg', LATER, S210);
X('ferrara', 'Lesser coat of arms of the House of Austria-Este.svg', 'Asburgo-Este (XVIII–XIX secolo): ' + LATER, S210);
A('rimini', 'Stemma della famiglia Malatesta di Rimini.svg', 'coat_of_arms', 'dynastic', 'medium',
  '«antico stemma dei Malatesta» (bandato scaccato d\'oro e di rosso, bordura indentata); la descrizione cita G. Rimondini, L\'araldica malatestiana (1994), p. 20, e P. Litta, Famiglie celebri d\'Italia (1835)', S210);
X('rimini', 'Blasone Malatesta.svg', 'stesso stemma (dallo Stemmario Trivulziano), senza autore indicato: si tiene la versione con autore e fonti', S210);
X('rimini', 'Arms of Sigismondo Pandolfo Malatesta, lord of Rimini.svg', 'disegno proprio senza fonte: ' + NOSOURCE, S210);
X('rimini', 'Arms of the house of Malatesta.svg', 'disegno proprio senza fonte: ' + NOSOURCE, S210);
X('rimini', 'Arms of the house of Malatesta (alternative version).svg', 'disegno proprio senza fonte: ' + NOSOURCE, S210);
X('rimini', 'Malatesta-1.jpg', 'tavola di G. Fontana, Insegne di varii prencipi (1605): ' + LATER, S210);
X('rimini', 'Coat of arms of the House of Malatesta Ripanti.svg', 'ramo Malatesta Ripanti, non i signori di Rimini', S210);
X('monaco', 'Coat of arms of Monaco.svg', MODERN, S210);
X('monaco', 'Crowned coat of arms of Monaco.svg', MODERN, S210);
X('monaco', 'Flag of Monaco (state).svg', MODERN, S210);
X('monaco', 'Coat of Arms of Louis I of Grimaldi, Prince of Monaco (Order of the Holy Spirit).svg', 'armi di Luigi I (XVII secolo): ' + LATER, S210);
X('andorra', 'Coat of arms of Andorra (Before 16th Century).svg', 'ricostruzione dalla versione del 1580 (lo dice la descrizione): ' + NOSOURCE, S210);
X('andorra', 'Coat of arms of Andorra (1580).svg', LATER, S210);
X('andorra', 'Flag of Andorra (1806–1866).svg', LATER, S210);
X('andorra', 'Coat of arms of Andorra.svg', MODERN, S210);
X('andorra', 'Flag of Andorra.svg', MODERN, S210);
X('menceyatos_tenerife', 'Bandera de Tenerife-Achinet en la Republica Federal Guanche.png', 'bandiera proposta oggi: ' + MODERN, S210);
X('provenza', 'Coat of arms of René of Anjou (1453-1470).svg', 'armi di Renato d\'Angiò dal 1453: ' + LATER, S210);
X('provenza', 'Coat of arms of René of Anjou (1470-1480).svg', LATER, S210);
X('angio', 'CoA Louis II and Louis III of Anjou.svg', 'armi di Luigi II e Luigi III d\'Angiò (fino al 1434): ' + EARLIER, S210);
A('armagnac', 'Blason comte fr Armagnac.svg', 'coat_of_arms', 'state', 'low', 'armi dei conti d\'Armagnac (leone di rosso in campo d\'argento), senza data nel file', S210);
X('armagnac', 'Coat of Arms of the House of Gascony.png', 'casa di Guascogna (768–1032): ' + EARLIER, S210);
X('armagnac', 'Flag of County of Gascony.jpg', EARLIER, S210);
A('signoria_isole', 'Arms of the Lord of the Isles.svg', 'coat_of_arms', 'state', 'low', 'armi del Signore delle Isole (galea e aquila), senza data nel file', S210);
X('signoria_isole', 'Arms of Donald of Islay, Lord of the Isles.svg', 'armi personali di Donald di Islay (morto intorno al 1423): sovrano precedente', S210);
A('desmond', 'Blason famille ie Fitzgerald de Desmond.svg', 'coat_of_arms', 'dynastic', 'low', 'armi dei FitzGerald di Desmond (decusse di rosso), senza data nel file', S210);
X('desmond', 'Coat of arms of Richard Preston, 1st Earl of Desmond.svg', 'conte del XVII secolo di un\'altra famiglia: ' + LATER, S210);
X('ormond', 'St Canice\'s Cathedral Ormond coat-of-arms.jpg', NOTSYMBOL + ': fotografia di un frammento architettonico', S210);
X('ormond', 'Walter (Butler ancient) coat-of-arms on James Butler\'s tomb.jpg', NOTSYMBOL + ': fotografia di una tomba', S210);
X('ormond', 'Arms of Hugh Douglas, Earl of Ormond.svg', 'conte di Ormond scozzese (titolo creato nel 1445), non l\'Ormond irlandese', S210);
X('ormond', 'Quartered arms of Sir Thomas Butler, 10th Earl of Ormond, KG.png', LATER, S210);
X('thomond', 'Theoretical arms of O\'Brien Earl of Thomond with arms of Guy de Bryan, 1st Baron Bryan (d.1390) in 2nd Quarter.svg', 'armi «teoriche» (lo dice il titolo): ' + NOSOURCE, S210);
X('thomond', 'Blason Charles O\'Brien de Thomond.svg', 'armi di un O\'Brien del XVIII secolo: ' + LATER, S210);
A('clanricarde', 'Blason famille ie Burke de Clanricard.svg', 'coat_of_arms', 'dynastic', 'low', 'armi dei Burke di Clanricarde, senza data nel file', S210);
A('mann', 'King of Mann (coat of arms, Armorial Wijnbergen).jpg', 'coat_of_arms', 'state', 'low',
  'triscele del re di Mann nello stemmario di Wijnbergen (fine XIII secolo), anteriore al 1444: certezza bassa', S210);
X('mann', 'Coat of arms of Thomas Stanley, 1st Baron Stanley, king of Mann.svg', 'disegno proprio senza fonte: ' + NOSOURCE, S210);
X('mann', 'Coat of arms of John Stanley, king of Mann.svg', 'disegno proprio senza fonte; sovrano precedente', S210);
X('mann', 'Coat of arms of William le Scrope, king of Mann.svg', EARLIER, S210);
X('mann', 'Coat of arms of William de Montacute, king of Mann.svg', EARLIER, S210);
X('mann', 'Coat of arms of Thomas Stanley, 2nd Baron Stanley, king of Mann.svg', LATER, S210);
A('gheldria', 'Armoiries Gueldre.svg', 'coat_of_arms', 'state', 'low', 'leone di Gheldria, senza data nel file', S210);
X('gheldria', 'Armoiries Gueldre ancien.png', 'versione antica dello stemma: ' + EARLIER, S210);
X('gheldria', 'Armoiries Gueldre-Juliers.png', 'Gheldria inquartato Jülich, senza periodo d\'uso indicato', S210);
X('groninga', 'Flag of Groningen City.svg', MODERN, S210);
X('groninga', 'Flag of Groningen.svg', MODERN, S210);
A('cilli', 'Counts of Celje coat of arms (1-4).svg', 'coat_of_arms', 'dynastic', 'medium',
  'uno degli stemmi dei conti di Celje, in uso da Federico II (conte dal 1435, principe dal 1436); la descrizione cita il Celjski zbornik (1990) e F. Tancik, «Grbi v kapeli sv. Jurija na Ljubljanskem gradu», Kronika (1970)',
  { ...S210, from: '1435' });
X('cilli', 'Counts of Celje coat of arms (2-3).png', 'variante dello stesso stemma senza periodo d\'uso indicato', S210);
X('cilli', 'Count of Cilly with COA.jpg', 'figura del conte nella Cronaca di Norimberga (1493), non un simbolo isolabile', S210);
X('cilli', 'Coat of arms of Slovenia.svg', MODERN, S210);
A('meclemburgo', 'Mecklenburg Arms.svg', 'coat_of_arms', 'dynastic', 'low', 'testa di bue della casa di Meclemburgo, senza data nel file (derivato dallo stemma di un Land moderno)', S210);
X('meclemburgo', 'Herzogtum Liegnitz-Brieg und Mecklenburg Wappenbuch Grünenberg Berliner Exemplar.png', 'tavola dello stemmario di Grünenberg (1483) con più stemmi: non isolabile', S210);
X('meclemburgo', 'Wappen Mecklenburg 2.svg', 'stemma del ducato senza data, con le armi dei secoli successivi', S210);
X('meclemburgo', 'Coat of Arms of the Grand Duchy of Mecklenburg - Schwerin.svg', LATER, S210);
X('meclemburgo', 'Flagge Großherzogtümer Mecklenburg.svg', LATER, S210);
A('strasburgo', 'FRA Strasbourg (lesser arms) COA.svg', 'coat_of_arms', 'state', 'low',
  'armi della città (banda di rosso in campo d\'argento) secondo P. Reiber, Insignia Civitatis Argentoratensis (1878), senza data d\'uso nel file', S210);
X('strasburgo', 'Ancienne bannière de la Ville de Strasbourg.png', 'copia del XVII secolo di un vessillo medievale, dipinto: ' + NOTSYMBOL, S210);
X('vallese', 'Flag of the Bishop of Sion.svg', 'bandiera senza riferimenti («allegedly», lo dice la descrizione): ' + NOSOURCE, S210);
X('vallese', 'Bishop of sion coa old.svg', 'armi dei Riedmatten (età moderna): ' + LATER, S210);
X('vallese', 'Flag of the Bishop of Sion (former).svg', 'circa 1550: ' + LATER, S210);
X('vallese', 'Coat of arms of Diocese of Sion.svg', MODERN, S210);
A('san_gallo', 'Coa Abbey Saint Gall.svg', 'coat_of_arms', 'state', 'low', 'orso dell\'abbazia principesca di San Gallo, senza data nel file', S210);
X('friburgo', 'City of Fribourg-coat of arms.svg', MODERN, S210);
X('friburgo', 'CHE Fribourg COA.svg', 'stemma del cantone dal 1803: ' + LATER, S210);
X('unione_kalmar', 'Skibsflaget fra Mariakirken i Lübeck.png', 'insegna di Erik di Pomerania (1427), sovrano precedente', S210);
X('unione_kalmar', 'Flag of the Kalmar Union.svg', 'ricostruzione: la descrizione dice che non esistono prove', S210);
X('unione_kalmar', 'Christian I of Denmark Coat of Arms 1457-1460.svg', LATER, S210);
X('unione_kalmar', 'Recreation of The Royal Arms of Margaret I of Denmark (Kalmar Union).png', 'ricreazione moderna; Margherita I morì nel 1412: ' + EARLIER, S210);
X('confederazione_livonia', 'Terra Mariana flag.png', NOSOURCE, S210);
// Phase 2.11: the GIF is converted to PNG by build.js (scripts/heraldry/gif_to_png.js, one frame, every pixel kept).
A('serbia', 'Serbia, Wernigeroder Schaffhausensches Wappenbuch.gif', 'coat_of_arms', 'state', 'low',
  'stemma del Despotato di Serbia («Hertzog despot zu Ratzn») nello stemmario Wernigeroder (Schaffhausensches Wappenbuch), 1486–1492: riproduzione della pagina, oltre quarant\'anni dopo la data iniziale',
  { via: 'search', reviewed_on: '2026-11-27' });
X('serbia', 'SLazarevic Coat of Arms.png', 'armi personali di Stefan Lazarević (morto nel 1427): sovrano precedente', S210);
X('serbia', 'Coat of arms of the Serbian Despotate.svg', 'dallo stemmario di Silberysen (1576): ' + LATER, S210);
X('serbia', 'Serbian Despotate, Wappenbüchlein.gif', 'Virgil Solis (1555): ' + LATER, S210);
X('serbia', 'BANNER 1402 DESPOTATE.jpg', NOSOURCE, S210);
X('serbia', 'Flag-map of the Serbian Despotate.svg', NOTSYMBOL, S210);
X('kosaca', 'Stjepan Vukčić CoA element.png', 'elemento tratto da una bandiera ricostruita oggi: ' + NOSOURCE, S210);
X('kosaca', 'Kosačegrb.png', 'disegno proprio senza fonte né autore: ' + NOSOURCE, S210);
X('zeta', 'Coat of Arms of Crnojević dynasty.svg', 'dall\'Octoechos di Cetinje (1494), armi di Đurađ Crnojević: ' + LATER, S210);
X('zeta', 'Flag of Zeta.svg', 'bandiera composta oggi dallo stemma: ' + NOSOURCE, S210);
X('zeta', 'Zeta Grb.svg', NOSOURCE, S210);
A('atene', 'Armoiries Famille Acciaiuoli.svg', 'coat_of_arms', 'dynastic', 'low', 'armi degli Acciaiuoli, duchi d\'Atene nel 1444, senza data nel file', S210);
X('atene', 'Coat of Arms of the Duchy of Athens (de la Roche family).svg', 'de la Roche (XIII secolo): ' + EARLIER, S210);
X('atene', 'Blason maison fr de Brienne.svg', 'Brienne (XIV secolo): ' + EARLIER, S210);
X('atene', 'Duchy Of Athens Flag.png', NOSOURCE, S210);
A('nasso', 'Francesco I Crispo Coat of Arms.svg', 'coat_of_arms', 'state', 'medium', 'armi dei duchi dell\'Arcipelago sotto i Crispo, 1383–1564', { ...S210, from: '1383', to: '1564' });
X('nasso', 'Crispi Coat of Arms.svg', 'stesso stemma in un altro disegno', S210);
X('nasso', 'Crispi Coat of Arms.jpg', NOTSYMBOL + ': fotografia', S210);
X('nasso', 'Sanudo family coa.svg', 'Sanudo, duchi fino al 1383: ' + EARLIER, S210);
A('cavalieri_rodi', 'Flag of the Order of St. John (various).svg', 'flag', 'state', 'low',
  'croce bianca in campo rosso, insegna dell\'Ordine dal medioevo; il file riproduce la bandiera attuale dell\'Ordine di Malta, con lo stesso disegno', S210);
X('cavalieri_rodi', 'Coat of arms of the Knights Hospitaller.svg', 'disegno proprio senza fonte: si tiene la bandiera', S210);
X('cavalieri_rodi', 'Coat of Arms of the Knights Hospitaller of Rhodes - Coronelli Vincenzo Maria (padri) & Parissoti Antonio - 1695.jpg', 'Coronelli (1688): ' + LATER, S210);
X('cavalieri_rodi', 'Flag of the Grand Master of the Sovereign Military Order of Malta.svg', MODERN, S210);
X('circassi', 'Coat of Arms of Kabardia, 1672.jpg', LATER, S210);
X('circassi', 'Flag of Circassia (1840).svg', LATER, S210);
X('circassi', 'Circassia COA digitalized.svg', NOSOURCE, S210);
X('shamkhalato', 'Flag of the Shamkhalate of Tarki.jpg', NOSOURCE, S210);
X('mogadiscio', 'Muzzaffar (Mogadishu area) flag according to 1576 Portuguese map.svg', 'interpretazione dichiarata molto speculativa, carta del 1576', S210);
X('songhai', 'Flag of the Songhai Empire.jpg', NOSOURCE, S210);
X('zazzau', 'Flag of the Zaria Emirate.svg', 'emirato di Zaria (dopo il 1804): ' + LATER, S210);
X('hadiya', 'Flag of the Southern Nations, Nationalities, and Peoples\' Region.svg', MODERN, S210);
X('benin', 'Unidentified West African flag.svg', 'bandiera dell\'Africa occidentale non identificata (prima del 1897): non attribuita al Benin', S210);
X('benin', 'Dahomey kingdom flag.png', 'regno del Dahomey (XVII–XIX secolo), un altro Stato: ' + LATER, S210);
X('benin', 'Flag map of Kingdom of Benin.png', NOTSYMBOL, S210);
X('ife', 'Oghene(Organa) the Ooni of Ife - Catalan Atlas.jpg', 'figura di un re nell\'Atlante catalano, identificazione discussa (la descrizione dice Kanem-Bornu): ' + NOTSYMBOL, S210);
X('loango', 'Flag of Kingdom of Loango.svg', 'da un esemplare museale senza data: nessuna prova d\'uso nel 1444', S210);
X('loango', 'Flag of the Kingdom of Loango.svg', NOSOURCE, S210);
X('loango', 'Kingdom of Loango Flag.jpg', NOSOURCE, S210);
X('buganda', 'Flag of Buganda (1860).svg', 'bandiera intorno al 1860: ' + LATER, S210);
X('buganda', 'Flag of Buganda (1876-1881).svg', LATER, S210);
X('buganda', 'Flag of Buganda.svg', MODERN, S210);
X('ruanda', 'Coat of Arms of the Kingdom of Rwanda (1959-1962).svg', LATER, S210);
X('mombasa', 'Flag of Mombasa.svg', MODERN, S210);
X('mombasa', 'Mombasa County Coat of Arms.png', MODERN, S210);
// kwararafa, bono, dagbon, oyo, igala, nri, tio, kitara: no symbol of the state among the results.
X('lega_alessio', 'Albania Flag.png', 'è già il simbolo dei Castriota (kastrioti), la casa che guida la Lega; la Lega non è una nazione della campagna: un doppione non serve', S210);
X('lega_alessio', 'Kastrioti and League of Lezhe coat of arms.png', 'disegno proprio senza fonte: ' + NOSOURCE, S210);
X('mutapa', 'Coat of Arms of Kingdom of Monomatapa (Mutapa).png', 'stemma europeo disegnato oggi: ' + NOSOURCE, S210);
X('sharifato_mecca', 'Hashemite banner.svg', 'adottata nel 1555 (lo dice la descrizione): ' + LATER, S210);
X('kathiri', 'Kathiri flag.svg', 'Stato di Seiyun fino al 1967: ' + LATER, S210);
X('kathiri', 'Emblem of the Kathiri State.svg', LATER, S210);
X('mahra', 'Flag of the Mahra Sultanate (18th century).svg', 'XVIII secolo: ' + LATER, S210);
X('mahra', 'Flag of the Mahra Sultanate.svg', 'fino al 1967: ' + LATER, S210);
X('imamato_oman', 'Flag of The Imamate of Oman.svg', 'imamato del XX secolo: ' + LATER, S210);
X('imamato_oman', 'Flag of the Imamate of Oman (1954–1959).svg', LATER, S210);
X('samtskhe', 'Samtskhe-saatabago flag.jpg', 'dall\'atlante di Vachušti (circa 1745), tre secoli dopo: ' + LATER, S210);
X('samtskhe', 'Principality Of Samtskhe Vakhushti COA.jpg', 'Vachušti, circa 1745: ' + LATER, S210);
X('samtskhe', 'Jaqeli coat of arms.png', 'Vachušti, 1745: ' + LATER, S210);
X('samtskhe', 'Flag of the Principality of Samtskhe.svg', 'disegno del 2016 dalla tavola di Vachušti (1745): ' + LATER, S210);
X('samtskhe', 'Coat of arms of Principality of Samtskhe.svg', 'Vachušti, 1745: ' + LATER, S210);
X('samtskhe', 'Relief COA of Samtskhe-Saatabago.jpg', NOTSYMBOL + ': fotografia di un rilievo senza data', S210);
X('abkhazia_principato', 'Abkhazia princedom coa.jpg', 'dall\'atlante di Vachušti (inizio XVIII secolo): ' + LATER, S210);
X('abkhazia_principato', 'Principality Of Abkhazia Vakhushti COA.jpg', 'Vachušti, XVIII secolo: ' + LATER, S210);
X('abkhazia_principato', 'Flag of the Principality of Abkhazia.svg', 'circa 1810: ' + LATER, S210);
X('abkhazia_principato', 'Flag of Abasgeti.svg', NOSOURCE, S210);
X('badakhshan_signoria', 'Flag of Badakhshan (1657–1873).svg', LATER, S210);
X('badakhshan_signoria', 'Flag of Gorno-Badakhshan.svg', MODERN, S210);
X('gujarat', 'Gujarat Sultanate Flag.gif', NOSOURCE, S210);
X('gajapati', 'Gajapati empire flag.png', NOSOURCE, S210);
X('gajapati', 'Flag of Gajapati Empire.jpg', NOSOURCE, S210);
X('kamata', 'Flag of the Kingdom of Scim (Bengal, Burma or Siam).svg', 'bandiera di «Scim» nel Libro del conoscimiento, identificata con Bengala, Birmania o Siam: non con Kamata', S210);
X('ahom', 'Ahom insignia plain.svg', 'disegno proprio senza fonte: ' + NOSOURCE, S210);
X('manipur', 'Flag of Manipur.svg', 'Stato principesco dell\'India: ' + LATER, S210);
X('manipur', 'Emblem of Manipur.svg', MODERN, S210);
X('tripura', 'Coat of Arms of Tripura Princely State.gif', 'Stato principesco: ' + LATER, S210);
X('tripura', 'Flag of the Maharaja of Tripura.svg', LATER, S210);
X('tripura', 'Seal of Tripura.svg', MODERN, S210);
X('jaffna', 'Nandi flag.png', '«immaginazione moderna, senza fondamento storico» (lo dice la descrizione)', S210);
X('jurchen_tribu', 'Jin (Jurchen) flags (51168762566).jpg', 'bandiere della dinastia Jin (1115–1234) da dipinti: ' + EARLIER, S210);
X('ezo_ainu', 'Flag of Ainu.svg', 'disegnata nel 1973: ' + MODERN, S210);
X('ava', 'Royal flag of Ava.jpg', NOSOURCE, S210);
X('mrauk_u', 'Flag of Kingdom of Mrauk-U.png', NOSOURCE, S210);
X('pattani', 'Flag of Patani Kingdom (until 1816).svg', 'bandiera senza data d\'inizio, in uso fino al 1816: nessuna prova per il 1444', S210);
X('sunda', 'Sunda flag.png', NOSOURCE, S210);
X('brunei', 'Alleged Royal Brunei Navy Flag in 1601.png', 'bandiera «presunta» del 1601: ' + LATER, S210);
X('brunei', 'Alleged war flag of the Bruneian Sultanate.jpg', 'da una relazione del 1846: ' + LATER, S210);
X('brunei', 'Alleged Bruneian Sultanate Emblem.png', NOSOURCE, S210);
X('sulu', '18th Century Flag of Sulu.svg', LATER, S210);
X('sulu', 'Late 19th Century Flag of Sulu.svg', LATER, S210);
X('sulu', 'Sultanate of Sulu Coat of Arms (Lesser).svg', NOSOURCE, S210);
X('ternate', 'Flag carried during a Ternatean king ceremony, de Bry (1601).svg', 'illustrazione dei de Bry (1601): ' + LATER, S210);
X('ternate', 'Flags of Ternate.jpg', 'da F. S. A. de Clercq (1890): ' + LATER, S210);
X('ternate', 'Flag of the Ternate Sultanate.png', NOSOURCE, S210);
X('tidore', 'Flags of Tidore.jpg', 'da F. S. A. de Clercq (1890): ' + LATER, S210);
X('tidore', 'Flag of the Sultanate of Tidore.png', 'da F. S. A. de Clercq (1890): ' + LATER, S210);
X('pagaruyung', 'Flag of Pagaruyung Kingdom.svg', 'schizzo moderno senza data né fonte d\'epoca: ' + NOSOURCE, S210);
X('pagaruyung', 'Flag of Minang.svg', MODERN, S210);
X('tondo', 'Flag of the Kingdom of Tondo (900–1589).png', 'bandiera ricostruita senza fonte: ' + NOSOURCE, S210);
X('tondo', 'Flag of Philippines (900-1565).png', NOSOURCE, S210);
X('kedah', 'Flag of Kedah (18th century - 1821).svg', LATER, S210);
X('tjumen', 'Flag of the Khanate of Sibir.svg', NOSOURCE, S210);
X('tjumen', 'Flag of Siberian Khanate.svg', NOSOURCE, S210);
X('haudenosaunee', 'Flag of the Iroquois Confederacy.svg', 'bandiera moderna dalla cintura di Hiawatha: ' + MODERN, S210);
X('haudenosaunee', 'Coat of arms of the Iroquois Confederacy.svg', 'stemma europeo «probabilmente attribuito»: ' + NOSOURCE, S210);
X('huexotzinco', 'Huejotzingo escudo.jpg', 'stemma concesso nel 1553: ' + LATER, S210);
X('huexotzinco', 'Escudo Huejotzingo.svg', 'stemma municipale (concessione del 1553): ' + LATER, S210);
X('cuzcatlan', 'El escudo del Señorío de Kuscatan con símbolo de altepetl.png', 'composizione moderna dal Lienzo de Tlaxcala: ' + NOSOURCE, S210);
X('inca', 'The Coat of Arms of the Kingdom of Peru (Inca Empire), Guamán Poma, 1616.jpg', 'stemma composto da Guamán Poma (1616) in forma europea: ' + LATER, S210);
X('inca', 'First Coat of Arms of the Kingdom of the Incas (1615).jpg', LATER, S210);
X('inca', 'Banner of the Inca Empire (center).svg', NOSOURCE, S210);
X('canari', 'Escudo de Lanzarote.svg', 'stemma di un\'isola delle Canarie, non dei Cañari andini: ' + MODERN, S210);// --- Phase 2.11 (27 November 2026): targeted searches (search.js id=query) for the 19 states at war in 1444 still
// without a symbol: armorials, seals, coins, chronicles and emblems of the time. Results that are not about the state
// (people, places and things with the same words) are not listed.
const S211 = { via: 'search', reviewed_on: '2026-11-27' };
X('ungheria', 'Zürichi címertekercs (Zürcher Wappenrolle) - Magyarország Árpádsávos címere 1340 körülről.jpg',
  'fasce d\'Árpád del regno («VNGERN») nello stemmario di Zurigo (circa 1340, Museo nazionale svizzero AG 2760), fonte d\'epoca; ma il ritaglio contiene parti degli stemmi vicini (un leone, la scritta di Carinzia): non isolabile così. Candidato per un ritaglio fatto e documentato da una persona', S211);
X('ungheria', 'Coa Hungary Country History Vladislaus I (1440–1444).svg', 'armi personali del re Vladislao I (non rappresentano lo Stato), disegno moderno da magyarcimerek.hu', S211);
X('ungheria', 'Coat of Arms of Vladislav Warnenczyk.svg', '«ricostruzione contemporanea» (lo dice la descrizione), armi personali del re', S211);
X('ungheria', 'POL COA under the rule of Wladislaus III of Poland and Hungary.svg', 'composto oggi dal sigillo, armi personali del re: ' + NOSOURCE, S211);
X('ungheria', 'Small Seal of the Realm of Wladislaus III of Poland and Hungary (drawing).jpg', 'litografia del 1896 del sigillo del re: armi personali, non lo Stato', S211);
X('ungheria', 'Coat of Arms of Louis the Great.svg', 'armi personali di Luigi il Grande (morto nel 1382): sovrano precedente', S211);
X('ungheria', 'Gelre Folio 52v.jpg', 'pagina intera dello stemmario di Gelre con più stemmi: non isolabile', S211);
X('ungheria', 'Coa Hungary Family Hunyadi v2.svg', 'armi della famiglia Hunyadi (reggente dal 1446): non lo Stato', S211);
X('ungheria', 'Hunyadi János címerlevele.jpg', 'lettera d\'armi di Giovanni Hunyadi (1453): famiglia, non lo Stato', S211);
X('ungheria', 'Hungary Vladislaus II ducat gold coin 1491, mintmaster Bartolomeu Drágfi de Beltiug.png', NOTSYMBOL + ': moneta del 1491', S211);
X('ungheria', 'Gouldgulden Wladyslawa III Warnenczyka (cropped).jpg', NOTSYMBOL + ': moneta', S211);
A('vijayanagara', 'Varaha emblem of Vijayanagar.jpg', 'emblem', 'state', 'low',
  'varaha (il cinghiale, avatar di Vishnu) con sole, luna e pugnale, insegna dei re di Vijayanagara su monete e concessioni; disegno dal Vijayanagara Sexcentenary Commemoration Volume (1936), senza la data dell\'oggetto raffigurato', S211);
X('vijayanagara', '15th-16th century Vijayanagara state varaha dagger sun moon emblem at the entrance to market in front of Achyutaraya temple, Hampi Hindu monuments Karnataka.jpg',
  NOTSYMBOL + ': fotografia di un rilievo del XVI secolo', S211);
X('etiopia', 'Imperial coat of arms of Ethiopia (Haile Selassie).svg', LATER, S211);
X('oirati', 'Banner of the Dzungar Khanate.png', 'khanato degli Zungari (dal 1634): ' + LATER, S211);
X('oirati', 'Standard of Gushri khan.png', 'Güshi Khan (XVII secolo): ' + LATER, S211);
X('dai_viet', 'Sun emblem of the Nguyễn Dynasty.png', 'dinastia Nguyễn (dal 1802): ' + LATER, S211);
X('ming', 'Jade Seal of Ming-Qing Dynasties 02.jpg', NOTSYMBOL + ': fotografia di sigilli in un museo', S211);
X('bahmanidi', 'Bahmanis of the Deccan. Ala al-Din Ahmad Shah II. 1435-1457.jpg', NOTSYMBOL + ': moneta del sultano regnante nel 1444', S211);
X('confederazione_svizzera', 'Schilling, Spiezer Chronik, Bern im Laupenkrieg.jpg', 'scena di una cronaca con le insegne di Berna: ' + NOTSYMBOL, S211);
X('zurigo', 'Edlibach Wappen.jpg', 'stemmi dei comuni e dei baliaggi zurighesi nella cronaca di Edlibach (circa 1490), non della città: non isolabile', S211);
// --- Phase 2.12.1 (30 November 2026): the states at war in 1444 without a symbol, in the archive. Diebold Schilling's
// Amtliche Berner Chronik (Bern, Burgerbibliothek, Mss.h.h.I.2, 1478–1483; e-codices, CC0 1.0 in the IIIF manifest)
// paints the battle of St. Jakob an der Birs (26 August 1444): the Confederates in the infirmary under a red banner with
// a white cross and a long tail. Not taken: its ink outline is as light as the red cloth (luma about 150 against 125–145:
// measured), so archive_cutout.js cannot isolate it from the paper and the sky, and redrawing it would make a new image,
// not the document's; and the chronicle is of the 1480s, when the white cross had become the Confederates' field sign
// (from about 1470, as the decisions above say), so it may give 1444 the sign of its own time.
const S2121 = { via: 'archive', reviewed_on: '2026-11-30' };
X('confederazione_svizzera', 'Bern, Burgerbibliothek, Mss.h.h.I.2, p. 231 (e-codices bbb-Mss-hh-I0002, canvas 236; regione 2980,700,700,560)',
  'Candidato per una persona: vessillo rosso con croce bianca e coda dei Confederati alla battaglia di St. Jakob an der Birs (1444) nella cronaca di Diebold Schilling (1478–1483), CC0 1.0; non integrato: il contorno è chiaro quanto il drappo e non si isola senza ridisegnarlo, e la cronaca può attribuire al 1444 il segno di campo del suo tempo', S2121);
X('zurigo', 'Bern, Burgerbibliothek, Mss.h.h.I.2 (e-codices bbb-Mss-hh-I0002)',
  'Candidato per una persona: la cronaca di Diebold Schilling (1478–1483, CC0 1.0) dipinge la guerra di Zurigo del 1440–1450; il vessillo della città, partito in banda d\'argento e d\'azzurro, va cercato pagina per pagina: non fatto in questa fase', S2121);
// --- Phase 2.12 (27 November 2026): images taken from the archive's own digitisation (IIIF), not from Commons,
// cut out along the shield's outline (scripts/heraldry/archive_cutout.js). Rights checked on the record of the object.
const ZURICH = {
  repository: 'e-codices – Virtual Manuscript Library of Switzerland', institution: 'Schweizerisches Nationalmuseum, Zürich', shelfmark: 'AG 2760',
  title: 'Zürcher Wappenrolle (stemmario di Zurigo)', date: 'circa 1330–1345', author: 'anonimo (area del lago di Costanza, circa 1330–1345)',
  reproduction: 'e-codices, DOI 10.5076/e-codices-snm-AG002760',
  page_url: 'https://www.e-codices.unifr.ch/en/list/one/snm/AG002760', iiif_manifest: 'https://www.e-codices.unifr.ch/metadata/iiif/snm-AG002760/manifest.json',
  license: 'Public domain (CC0 1.0)', license_url: 'https://creativecommons.org/publicdomain/zero/1.0/',
  rights_note: 'scheda e-codices del 27 novembre 2026: immagini con il contrassegno «Public Domain» (per le condizioni d\'uso di e-codices utilizzabili senza restrizioni, anche a scopo commerciale, senza altri permessi); manifesto IIIF: licenza CC0 1.0',
};
A('ungheria', 'archive:snm-AG002760/2r/VNGERN', 'coat_of_arms', 'state', 'low',
  'fasce d\'Árpád del regno d\'Ungheria («VNGERN») nello stemmario di Zurigo, circa 1330–1345: fonte d\'epoca, oltre un secolo prima del 1444; nel 1444 le armi del regno uniscono le fasce alla doppia croce, qui assente',
  { via: 'archive', reviewed_on: '2026-11-27', archive: { ...ZURICH,
    locator: 'parte 2, recto (canvas «2r» del manifesto), riga superiore, scudo con la scritta «VNGERN» fra «BEHAN» (Boemia) e «KÄRNDE» (Carinzia); regione 5000,2200,1600,1300 della pagina (59724×6389 px)',
    cutout: { image: 'https://media.e-codices.ch/iip/snm/snm-AG002760/snm-AG002760_002r.jp2', region: [5000, 2200, 1600, 1300], width: 600, seed: [300, 270], ink: 80, close: 4, outline: 5 } } });
// adal, mali, timbuctu_tuareg, bornu, bulala, malwa, mewar, champa, lan_na, tarasco: no symbol of the state among the
// results; most of these states used no heraldic symbol in the European sense, and none is invented.
// san_marino, canari_gran_canaria, orleans, nevers, signorie_gaeliche_midlands, frisia, holstein, tre_leghe, jiskra,
// gattilusi, vjatka, gazaria, dotawo, tunjur, medri_bahri, air, kano, katsina, gobir, nupe: no symbol of the state among
// the results (other places, people or modern organisations).

// --- Phase 2.12.2 (30 November 2026): the European states without a symbol whose arms a source describes. First the
// Commons files a page names (via 'direct': the page and its revision are the decision's source); then, where no free
// image exists, a drawing of the project from the blazon (scripts/heraldry/design.js). Pages read on 30 November 2026.
const D2122 = { via: 'direct', reviewed_on: '2026-11-30' };
const WP = (title, rev, what) => ({ type: 'secondary', citation: `Wikipedia (en), «${title}», revisione ${rev}: ${what}`, url: `https://en.wikipedia.org/w/index.php?oldid=${rev}` });
A('borbone', 'Blason duche fr Bourbon (moderne).svg', 'coat_of_arms', 'state', 'medium',
  'armi dei duchi di Borbone dal 1410 al 1488: d\'azzurro a tre gigli d\'oro, alla banda di rosso',
  { ...D2122, article: 'Duke of Bourbon', article_revid: 1386883427, caption: 'Arms of the dukes from 1410 to 1488', from: '1410', to: '1488', sources: [WP('Duke of Bourbon', 1386883427, 'didascalia «Arms of the dukes from 1410 to 1488» per questo file')] });
A('orleans', 'Blason duché fr Orléans (moderne).svg', 'coat_of_arms', 'state', 'medium',
  'armi dei duchi d\'Orléans della casa di Valois (Luigi I dal 1392, Carlo duca nel 1444): di Francia al lambello d\'argento',
  { ...D2122, search_query: 'Arms dukes of Orléans', from: '1392', sources: [WP('Duke of Orléans', 1386881095, 'armi di Luigi I d\'Orléans nella tabella dei duchi; lo stesso blasone per la casa')] });
A('monaco', 'Blason Monaco.svg', 'coat_of_arms', 'state', 'medium',
  'fusato d\'argento e di rosso, armi dei Grimaldi dal XII secolo (Grimaldo Canella), signori di Monaco dal 1297; resa moderna senza ornamenti',
  { ...D2122, search_query: 'Grimaldi blason fuselé', from: '1297', sources: [WP('Coat of arms of Monaco', 1386582706, 'scudo «Fusily argent and gules»; le armi di Grimaldo Canella erano solo il fusato')] });
A('zurigo', 'Wappen Zürich matt.svg', 'coat_of_arms', 'state', 'medium',
  'partito in banda d\'argento e d\'azzurro: lo stemma della città dal 1384 (sigillo); resa moderna del regolamento dell\'esercito svizzero',
  { ...D2122, search_query: 'Wappen Zürich', from: '1384', sources: [
    { type: 'primary', citation: 'sigillo della corte imperiale di giustizia (1384), moneta (1417–1418), vessillo dipinto (1437), citati dalla voce', url: 'https://en.wikipedia.org/w/index.php?oldid=1387073398' },
    WP('Zürich', 1387073398, 'stemma «divided field featuring white (argent) and blue (azure)», documentato dal 1384')] });
A('holstein', 'Schaumburg Holstein Nesselblatt Wappen coat of arms.svg', 'coat_of_arms', 'dynastic', 'low',
  'foglia d\'ortica d\'argento in campo rosso, armi avite degli Schauenburg, conti di Holstein; secondo la descrizione del file', { ...D2122, search_query: 'Wappen Holstein Nesselblatt' });
A('ormond', 'WalterArms.png', 'coat_of_arms', 'dynastic', 'medium',
  'armi avite dei Butler: d\'oro al capo indentato d\'azzurro (Theobald Walter, morto nel 1206), che i conti di Ormond inquartano',
  { ...D2122, search_query: 'Butler arms chief indented', no_years: true, sources: [WP('Earl of Ormond (Ireland)', 1380223153, '«Or, a chief indented azure» di Theobald Walter, inquartato al primo quarto dai conti')] });
A('kosaca', 'Coat of arms Kosaca XV c AD p2.png', 'coat_of_arms', 'dynastic', 'low',
  'armi dei Kosača nel XV secolo secondo la descrizione del file: arma completa con elmo e cimiero', { ...D2122, search_query: 'Kosača coat of arms' });
// Drawings of the project (scripts/heraldry/design.js): the blazon from the page, the choices it leaves open said in the
// design. Documented reconstructions, not originals: the arms are those of the source.
A('vallese', 'design:vallese', 'coat_of_arms', 'state', 'low',
  'partito d\'argento e di rosso: i colori del vessillo di guerra dei vescovi di Sion dal 1220 circa; le stelle sono del XVI secolo',
  { design: 'vallese', reviewed_on: '2026-11-30', from: '1220', sources: [
    { type: 'primary', citation: 'vessillo di guerra partito rosso e bianco dei vescovi di Sion (circa 1220), citato dalla voce', url: 'https://en.wikipedia.org/w/index.php?oldid=1367093651' },
    WP('Coat of arms of Valais', 1367093651, 'colori dal 1220 circa, stelle aggiunte all\'inizio del XVI secolo')] });
A('san_marino', 'design:san_marino', 'coat_of_arms', 'state', 'low',
  'tre torri con le piume sui tre monti del Titano, come nei sigilli del XIV e XV secolo; smalti dello stemma moderno',
  { design: 'san_marino', reviewed_on: '2026-11-30', no_years: true, sources: [
    { type: 'primary', citation: 'sigilli del XIV e XV secolo dell\'Archivio di Stato di San Marino, con le tre torri piumate sul monte, citati dalla voce', url: 'https://en.wikipedia.org/w/index.php?oldid=1342761310' },
    WP('Coat of arms of San Marino', 1342761310, 'i sigilli più antichi (XIV–XV secolo) mostrano già le tre torri con le piume; la corona dal 1560')] });

// Phase 2.12.2: the images that are reproductions of a document of the time (an armorial, an object), not modern
// drawings (design_type "historical"; the archive cutouts are so by themselves).
for (const [entity, file] of [['mann', 'King of Mann (coat of arms, Armorial Wijnbergen).jpg'], ['serbia', 'Serbia, Wernigeroder Schaffhausensches Wappenbuch.gif'],
  ['valacchia', 'Coat of Arms of Wallachia - 1483.png'], ['riga_arcivescovato', 'Rigasiebmacher new.png'], ['makassar_stati', 'Macangnge Flag of Luwu.jpg']]) {
  const n = s => String(s).replace(/_/g, ' ').trim();
  const a = ((decisions[entity] || {}).accepted || []).find(x => n(x.file) === n(file));
  if (!a) throw new Error(`review.js: no accepted ${file} for ${entity}`);
  a.design_type = 'historical';
}

// --- Phase 2.12.2, Figma studio (30 November 2026): European states whose arms a page documents but of which no free
// image exists, drawn with Figma AI (generate_vector_illustration) in the file «AETERNUM — HERALDRY STUDIO», page
// «B — Heraldic Studio», section «03 — Europe · Gruppo 1». Two or three directions each; the chosen one cut to the
// shield in Figma, exported, and cleaned by scripts/heraldry/figma_export_clean.js. Reconstructions of documented arms,
// not originals; certainty low (classe C at most) until a person has looked at the drawing: an AI drawing is not a
// verified reproduction of the blazon.
const FIGMA = { file_url: 'https://www.figma.com/design/EM4CqJQNYx7jVZNrntKOFE', page: 'B — Heraldic Studio (concepts by region)', date: '2026-11-30' };
A('norvegia', 'figma:norvegia', 'coat_of_arms', 'state', 'low',
  'leone d\'oro coronato con l\'ascia di sant\'Olav in campo rosso: armi del regno dal XIII secolo, che alla fine del XV rappresentano la monarchia norvegese',
  { reviewed_on: '2026-11-30', from: '1280', sources: [
    { type: 'primary', citation: 'sigillo di Haakon il Giovane (1250) con il leone; ascia aggiunta alla fine del XIII secolo, citati dalla voce', url: 'https://en.wikipedia.org/w/index.php?oldid=1373645359' },
    WP('Coat of arms of Norway', 1373645359, '«Gules, a lion rampant Or, crowned and bearing an axe Or with blade Argent», adottato nel 1280 o prima')],
    figma: { ...FIGMA, node: '5:132', frame: 'norvegia · C', png: 'assets/heraldry/norvegia/coat_of_arms.png', svg: 'assets/heraldry/norvegia/coat_of_arms.svg',
      blazon: 'di rosso al leone d\'oro coronato, che tiene un\'ascia d\'oro dalla lama d\'argento',
      rationale: 'composizione e smalti della blasonatura; corona aperta medievale e ascia diritta (l\'alabarda curva è del 1500); scelta la direzione C, rampante di profilo come negli armoriali, dopo due direzioni con il leone seduto',
      prompt: "Heraldic lion rampant exactly as in a 14th–15th century armorial such as the Gelre Armorial, for the arms of Norway. Heater shield, red field. A golden lion rampant shown in pure side profile facing dexter (viewer's left), its body a slim diagonal rising from lower right to upper left, leaning forward: the left hind leg planted near the base of the shield, the right hind leg raised forward, both forepaws raised high with claws open. No round haunches, no sitting pose: lean muscular heraldic silhouette. Tail rises from the rump and curves up in an S over the back, ending in a tuft. Small open golden medieval crown on the head. In its forepaws it holds upright a golden axe on a long golden staff, the blade silver-white, the staff running parallel to the lion's body. Lion fills the shield. Flat tinctures only: red, gold, silver-white, firm dark brown outline. Clean editable vector paths, legible at small sizes. Transparent background. No text, no supporters, no helmet, no modern crown, no cartoon features, no gradients, no shadows, no 3D.",
      alternatives: [{ node: '2:2', name: 'norvegia · A', verdict: 'scartata: leone seduto, posteriore tondo, anatomia non araldica' },
        { node: '5:2', name: 'norvegia · B', verdict: 'scartata: stesso difetto della A, appena attenuato' }] } });
A('slesia', 'figma:slesia', 'coat_of_arms', 'state', 'low',
  'aquila nera con la mezzaluna trilobata e la croce d\'argento in campo d\'oro: armi dei duchi piasti di Slesia dal sigillo di Enrico II (1224–1240), per tradizione simbolo della Slesia intera',
  { reviewed_on: '2026-11-30', from: '1224', sources: [
    { type: 'primary', citation: 'sigillo di Enrico II il Pio (1224–1240) e dei duchi successivi della Bassa Slesia, citati dalla voce', url: 'https://en.wikipedia.org/w/index.php?oldid=1349904069' },
    WP('Coat of arms of Silesia', 1349904069, '«Or, an eagle displayed Sable armed with a crescent treflée, issuing from the middle thereof a cross pattée Argent»')],
    figma: { ...FIGMA, node: '5:25', frame: 'slesia · A', png: 'assets/heraldry/slesia/coat_of_arms.png', svg: 'assets/heraldry/slesia/coat_of_arms.svg',
      blazon: 'd\'oro all\'aquila di nero caricata di una mezzaluna trilobata sormontata da una croce patente d\'argento',
      rationale: 'composizione e smalti della blasonatura; scelta la direzione A, la più leggibile in piccolo; nel 1444 i ducati sono molti e l\'aquila è il loro simbolo comune per tradizione',
      prompt: 'Medieval coat of arms of the duchies of Silesia, 15th century, heraldic vector illustration. Heater shield with a gold (or) field. One black eagle displayed (single head, facing dexter, wings spread wide and symmetrical, legs spread, red tongue). Across the eagle\'s breast and wings a thin silver-white crescent with trefoil (three-leaf) ends, and rising from the middle of the crescent a small silver-white cross pattée. Flat tinctures only: gold, black, silver-white, with a firm dark brown outline. The eagle fills the shield. Clean editable vector paths, readable at small sizes. Transparent background. No crown, no text, no letters, no double-headed eagle, no white Polish eagle, no supporters, no helmet, no gradients, no shadows, no 3D.',
      alternatives: [{ node: '5:49', name: 'slesia · B', verdict: 'scartata: artigli rossi non nella fonte, piume più affollate' }] } });
A('austria_interna', 'figma:austria_interna', 'coat_of_arms', 'state', 'low',
  'pantera d\'argento con corna e artigli rossi che sputa fuoco, in campo verde: armi della Stiria, ducato principale dell\'Austria interna (residenza a Graz); armi ducali in uno stemmario del 1445',
  { reviewed_on: '2026-11-30', from: '1160', sources: [
    { type: 'primary', citation: 'sigillo di Ottocaro III (1160); armi ducali in uno stemmario del 1445, citati dalla voce', url: 'https://en.wikipedia.org/w/index.php?oldid=1346599940' },
    WP('Coat of arms of Styria', 1346599940, 'pantera bianca con corna e artigli rossi che sputa fuoco, in campo verde; colori dal XIII secolo'),
    WP('Inner Austria', 1354494607, 'Stiria, Carinzia e Carniola, residenza a Graz')],
    figma: { ...FIGMA, node: '5:88', frame: 'austria_interna · A', png: 'assets/heraldry/austria_interna/coat_of_arms.png', svg: 'assets/heraldry/austria_interna/coat_of_arms.svg',
      blazon: 'di verde alla pantera d\'argento cornata e armata di rosso, che getta fuoco',
      rationale: 'le armi della Stiria, ducato principale e sede di Graz, per l\'insieme dell\'Austria interna (scelta dichiarata); scelta la direzione A, silhouette più piena e leggibile; la B, gotica, resta come alternativa',
      prompt: 'Medieval coat of arms of the Duchy of Styria, 15th century, heraldic vector illustration. Heater shield with a green (vert) field. One heraldic panther rampant in silver-white, facing dexter: the medieval heraldic panther is a fantastic beast with a horse-like head bearing small red horns, red claws, and red flames issuing from its mouth and ears; long curving tail. Flat tinctures only: green, silver-white, red, with a firm dark brown outline. The panther fills the shield. Clean editable vector paths, readable at small sizes. Transparent background. No crown, no ducal hat, no text, no letters, no realistic leopard or big cat spots, no supporters, no gradients, no shadows, no 3D.',
      alternatives: [{ node: '5:109', name: 'austria_interna · B', verdict: 'alternativa conservata: resa gotica più angolosa, meno leggibile in piccolo' }] } });

module.exports = { decisions };
