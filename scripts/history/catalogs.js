// Religions, culture groups, languages and the census regions.
'use strict';
const { C, MACRO, SUB } = require('./common');
const { RUS_EAST, RUS_WEST, MEX_NORTH } = require('./lists');

// --- religious traditions (court or community traditions, never a province's only faith)
const REL = [
  ['cattolicesimo', 'Cristianesimo latino (Chiesa cattolica)', 'Latin Church'],
  ['ortodossia', 'Cristianesimo ortodosso orientale', 'Eastern Orthodox Church'],
  ['utraquismo', 'Utraquismo (hussiti)', 'Utraquism'],
  ['chiesa_copta', 'Chiesa copta', 'Coptic Orthodox Church'],
  ['chiesa_etiope', "Chiesa ortodossa Tewahedo d'Etiopia", 'Ethiopian Orthodox Tewahedo Church'],
  ['chiesa_armena', 'Chiesa apostolica armena', 'Armenian Apostolic Church'],
  ['chiesa_d_oriente', "Chiesa d'Oriente", 'Church of the East'],
  ['islam_sunnita', 'Islam sunnita', 'Sunni Islam'],
  ['islam_sciita', 'Islam sciita duodecimano', 'Twelver Shi%27ism'.replace('%27', "'")],
  ['islam_zaydita', 'Islam zaydita', 'Zaidiyyah'],
  ['islam_ibadita', 'Islam ibadita', 'Ibadi Islam'],
  ['ebraismo', 'Ebraismo', 'Judaism'],
  ['induismo', 'Induismo', 'Hinduism'],
  ['giainismo', 'Giainismo', 'Jainism'],
  ['buddhismo_theravada', 'Buddhismo Theravada', 'Theravada'],
  ['buddhismo_mahayana', 'Buddhismo Mahayana', 'Mahayana'],
  ['buddhismo_tibetano', 'Buddhismo tibetano', 'Tibetan Buddhism'],
  ['confucianesimo', 'Confucianesimo e religione cinese', 'Confucianism'],
  ['shinto', 'Shintō (culto dei kami) e buddhismo giapponese', 'Shinto'],
  ['tengrismo', 'Tengrismo e sciamanesimo delle steppe', 'Tengrism'],
  ['religioni_africane', 'Religioni tradizionali africane (molte e distinte)', 'Traditional African religions'],
  ['religione_mesoamericana', 'Religione mesoamericana', 'Mesoamerican religion'],
  ['religione_andina', 'Religioni andine', 'Inca religion'],
  ['religioni_nordamericane', 'Religioni dei popoli nativi del Nord America', 'Native American religions'],
  ['religioni_austronesiane', 'Religioni austronesiane e polinesiane', 'Polynesian mythology'],
  ['spiritualita_aborigena', 'Spiritualità aborigena australiana', 'Australian Aboriginal religion and mythology'],
  ['religione_sami', 'Religione tradizionale sami', 'Sámi shamanism'],
  ['sciamanesimo_siberiano', 'Sciamanesimo siberiano', 'Shamanism in Siberia'],
  ['bon', 'Bön', 'Bon'],
  ['sikhismo', 'Sikhismo (non ancora formato nel 1444)', 'Sikhism'],
];
for (const [id, name, wiki] of REL) C('religions', id, name, wiki, id === 'sikhismo' ? 'Guru Nanak nasce nel 1469: registrato solo per evitare attribuzioni anacronistiche; nessuna entità del 1444 lo usa.' : '');

// --- culture groups (classification for gameplay, with a source; never a ranking)
const CUL = [
  // Europe
  ['italiana', 'Gruppo culturale italiano (volgari italo-romanzi)', 'Italians'],
  ['iberica', 'Gruppo culturale iberico (castigliani, portoghesi, catalani, aragonesi)', 'Iberian Peninsula'],
  ['francese', 'Gruppo culturale francese e occitano', 'French people'],
  ['inglese', 'Inglesi', 'English people'],
  ['scozzese', 'Scozzesi', 'Scottish people'],
  ['gaelica', 'Gaelici (Irlanda e Highlands)', 'Gaels'],
  ['gallese', 'Gallesi', 'Welsh people'],
  ['bretone', 'Bretoni', 'Bretons'],
  ['basca', 'Baschi', 'Basques'],
  ['tedesca', 'Gruppo culturale tedesco (alto e basso tedesco)', 'Germans'],
  ['olandese', 'Popoli dei Paesi Bassi (fiamminghi, olandesi, frisoni)', 'Low Countries'],
  ['scandinava', 'Scandinavi (danesi, svedesi, norvegesi, islandesi)', 'Scandinavians'],
  ['finnica', 'Finni, estoni e careliani', 'Finnic peoples'],
  ['sami', 'Sami', 'Sámi'],
  ['baltica', 'Popoli baltici (lituani, lettoni, prussiani)', 'Balts'],
  ['polacca', 'Polacchi', 'Poles'],
  ['ceca', 'Cechi e moravi', 'Czechs'],
  ['ungherese', 'Ungheresi', 'Hungarians'],
  ['slava_meridionale', 'Slavi meridionali (serbi, croati, bosniaci, bulgari, sloveni)', 'South Slavs'],
  ['romena', 'Romeni e valacchi', 'Romanians'],
  ['albanese', 'Albanesi', 'Albanians'],
  ['greca', 'Greci (romei)', 'Byzantine Greeks'],
  ['rutena', 'Ruteni e russi', 'Ruthenians'],
  ['tatara', 'Tatari e popoli turchi delle steppe occidentali', 'Tatars'],
  ['circassa', 'Circassi e popoli del Caucaso settentrionale', 'Circassians'],
  ['georgiana', 'Georgiani', 'Georgians'],
  ['armena', 'Armeni', 'Armenians'],
  // Middle East, Central and South Asia
  ['turca', 'Turchi di Anatolia e turcomanni', 'Turkmens'],
  ['araba', 'Arabi', 'Arabs'],
  ['curda', 'Curdi', 'Kurds'],
  ['persiana', 'Persiani e popoli iranici', 'Persians'],
  ['turco_centrasiatica', "Popoli turchi dell'Asia centrale", 'Turkic peoples'],
  ['tagika', 'Tagichi', 'Tajiks'],
  ['pashtun', 'Pashtun (afghani)', 'Pashtuns'],
  ['beluci', 'Beluci', 'Baloch people'],
  ['mongola', 'Mongoli e oirati', 'Mongols'],
  ['indoaria', "Popoli indoari dell'India settentrionale", 'Indo-Aryan peoples'],
  ['dravidica', "Popoli dravidici dell'India meridionale", 'Dravidian peoples'],
  ['bengalese', 'Bengalesi', 'Bengalis'],
  ['singalese', 'Singalesi', 'Sinhalese people'],
  ['tamil', 'Tamil', 'Tamils'],
  ['tibetana', 'Tibetani', 'Tibetan people'],
  ['tibeto_birmana_nordorientale', "Popoli tibeto-birmani dell'India nordorientale", 'Tibeto-Burman languages'],
  ['nepalese', 'Popoli del Nepal (newar, khas)', 'Newar people'],
  // East and Southeast Asia
  ['han', 'Cinesi han', 'Han Chinese'],
  ['coreana', 'Coreani', 'Koreans'],
  ['giapponese', 'Giapponesi', 'Japanese people'],
  ['ryukyuana', 'Ryukyuani', 'Ryukyuan people'],
  ['ainu', 'Ainu', 'Ainu people'],
  ['jurchen', 'Jurchen', 'Jurchen people'],
  ['vietnamita', 'Vietnamiti (kinh)', 'Vietnamese people'],
  ['cham', 'Cham', 'Cham people'],
  ['khmer', 'Khmer', 'Khmer people'],
  ['thai', 'Popoli tai (siamesi, lao, shan, tai yuan)', 'Tai peoples'],
  ['birmana', 'Bamar (birmani)', 'Bamar people'],
  ['mon', 'Mon', 'Mon people'],
  ['arakanese', 'Arakanesi (rakhine)', 'Rakhine people'],
  ['malese', 'Malesi', 'Malays (ethnic group)'],
  ['giavanese', 'Giavanesi', 'Javanese people'],
  ['sundanese', 'Sundanesi', 'Sundanese people'],
  ['balinese', 'Balinesi', 'Balinese people'],
  ['bugis', 'Bugis e makassaresi', 'Bugis'],
  ['dayak', 'Dayak', 'Dayak people'],
  ['filippina', 'Popoli delle Filippine', 'Filipinos'],
  ['moluccana', 'Popoli delle Molucche', 'Moluccans'],
  ['papuana', 'Popoli papuani', 'Papuan people'],
  ['siberiana', 'Popoli della Siberia (molti e distinti)', 'Indigenous peoples of Siberia'],
  // Africa
  ['berbera', 'Berberi (amazigh)', 'Berbers'],
  ['tuareg', 'Tuareg', 'Tuareg people'],
  ['egiziana', 'Egiziani (arabofoni e copti)', 'Egyptians'],
  ['nubiana', 'Nubiani', 'Nubians'],
  ['beja', 'Beja', 'Beja people'],
  ['abissina', 'Popoli abissini (amhara, tigrini)', 'Habesha peoples'],
  ['somala', 'Somali', 'Somalis'],
  ['afar', 'Afar', 'Afar people'],
  ['oromo', 'Oromo', 'Oromo people'],
  ['mande', 'Popoli mande (malinke, soninke, bambara)', 'Mandé peoples'],
  ['songhai', 'Songhai', 'Songhai people'],
  ['wolof', 'Wolof e serer', 'Wolof people'],
  ['fula', 'Fulani (peul)', 'Fula people'],
  ['hausa', 'Hausa', 'Hausa people'],
  ['kanuri', 'Kanuri', 'Kanuri people'],
  ['mossi', 'Mossi', 'Mossi people'],
  ['akan', 'Akan', 'Akan people'],
  ['yoruba', 'Yoruba', 'Yoruba people'],
  ['edo', 'Edo', 'Edo people'],
  ['igbo', 'Igbo', 'Igbo people'],
  ['bantu_occidentale', 'Popoli bantu occidentali (kongo, mbundu)', 'Kongo people'],
  ['bantu_grandi_laghi', 'Popoli bantu dei Grandi Laghi', 'Great Lakes Bantu'],
  ['swahili', 'Swahili', 'Swahili people'],
  ['shona', 'Shona', 'Shona people'],
  ['nguni', 'Nguni e sotho-tswana', 'Nguni people'],
  ['khoisan', 'Khoikhoi e san', 'Khoisan'],
  ['malgascia', 'Malgasci', 'Malagasy people'],
  ['nilotica', 'Popoli nilotici', 'Nilotic peoples'],
  // Americas and Oceania
  ['nahua', 'Nahua', 'Nahuas'],
  ['purepecha', 'Purépecha', 'Purépecha'],
  ['mixteca_zapoteca', 'Mixtechi e zapotechi', 'Mixtec'],
  ['maya', 'Maya', 'Maya peoples'],
  ['totonaca', 'Totonachi', 'Totonac'],
  ['huasteca', 'Huastechi', 'Huastec people'],
  ['chichimeca', 'Popoli chichimechi del Messico settentrionale', 'Chichimeca'],
  ['popoli_centroamericani', "Popoli dell'America centrale (lenca, pipil, chorotega, cueva)", 'Indigenous peoples of the Americas'],
  ['taino', 'Taíno', 'Taíno'],
  ['kalinago', 'Kalinago (caribi insulari)', 'Kalinago'],
  ['quechua', 'Popoli quechua', 'Quechua people'],
  ['aymara', 'Aymara', 'Aymara people'],
  ['mochica_chimu', 'Popoli della costa settentrionale peruviana (muchik)', 'Chimú culture'],
  ['muisca', 'Muisca', 'Muisca'],
  ['chibcha', 'Altri popoli chibcha (tairona, zenú)', 'Chibchan languages'],
  ['tupi_guarani', 'Tupí-guaraní', 'Tupi people'],
  ['amazzonica', 'Popoli amazzonici (molti e distinti)', 'Indigenous peoples in Brazil'],
  ['mapuche', 'Mapuche', 'Mapuche'],
  ['patagonica', 'Popoli della Patagonia e della Terra del Fuoco', 'Tehuelche people'],
  ['diaguita', 'Diaguita', 'Diaguita'],
  ['irochese', 'Popoli irochesi', 'Iroquoian peoples'],
  ['algonchina', 'Popoli algonchini', 'Algonquian peoples'],
  ['mississippiana', 'Società mississippiane', 'Mississippian culture'],
  ['pueblo', 'Popoli pueblo', 'Puebloans'],
  ['nativi_nordamericani', 'Altri popoli nativi del Nord America (molti e distinti)', 'Indigenous peoples of the Americas'],
  ['inuit', 'Inuit', 'Inuit'],
  ['polinesiana', 'Polinesiani', 'Polynesians'],
  ['micronesiana', 'Micronesiani', 'Micronesians'],
  ['melanesiana', 'Melanesiani', 'Melanesians'],
  ['maori', 'Māori', 'Māori people'],
  ['aborigena_australiana', 'Aborigeni australiani (centinaia di nazioni)', 'Aboriginal Australians'],
];
for (const [id, name, wiki] of CUL) C('cultures', id, name, wiki);

// --- languages of administration or court (not of the whole population)
const LAN = [
  ['latino', 'Latino', 'Medieval Latin'], ['italiano', 'Volgari italiani', 'Italian language'], ['castigliano', 'Castigliano', 'Old Spanish'],
  ['portoghese', 'Portoghese', 'Galician-Portuguese'], ['catalano', 'Catalano', 'Catalan language'], ['francese', 'Francese', 'Middle French'],
  ['inglese', 'Inglese medio', 'Middle English'], ['scots', 'Scots', 'Scots language'], ['gaelico', 'Gaelico', 'Middle Irish'],
  ['tedesco', 'Tedesco (alto e basso)', 'Middle High German'], ['olandese', 'Medio nederlandese', 'Middle Dutch'],
  ['danese', 'Danese', 'Danish language'], ['svedese', 'Svedese', 'Swedish language'], ['norvegese', 'Norvegese', 'Norwegian language'],
  ['polacco', 'Polacco', 'Polish language'], ['ceco', 'Ceco', 'Czech language'], ['ungherese', 'Ungherese', 'Hungarian language'],
  ['ruteno', 'Ruteno', 'Ruthenian language'], ['russo', 'Russo antico', 'Old East Slavic'], ['slavo_ecclesiastico', 'Slavo ecclesiastico', 'Church Slavonic'],
  ['serbo_croato', 'Serbo-croato', 'Serbo-Croatian'], ['greco', 'Greco medievale', 'Medieval Greek'], ['albanese', 'Albanese', 'Albanian language'],
  ['romeno', 'Romeno', 'Romanian language'], ['georgiano', 'Georgiano', 'Georgian language'], ['armeno', 'Armeno', 'Armenian language'],
  ['turco_ottomano', 'Turco ottomano', 'Ottoman Turkish'], ['arabo', 'Arabo', 'Arabic'], ['persiano', 'Persiano', 'Persian language'],
  ['chagatai', 'Chagatai', 'Chagatai language'], ['tataro', 'Kipčako (tataro)', 'Kipchak languages'], ['mongolo', 'Mongolo', 'Mongolian language'],
  ['tibetano', 'Tibetano', 'Classical Tibetan'], ['sanscrito', 'Sanscrito', 'Sanskrit'], ['kannada', 'Kannada', 'Kannada'], ['telugu', 'Telugu', 'Telugu language'],
  ['tamil', 'Tamil', 'Tamil language'], ['malayalam', 'Malayalam', 'Malayalam'], ['odia', 'Odia', 'Odia language'], ['bengali', 'Bengali', 'Bengali language'],
  ['marathi', 'Marathi', 'Marathi language'], ['gujarati', 'Gujarati', 'Gujarati language'], ['kashmiri', 'Kashmiri', 'Kashmiri language'], ['singalese', 'Singalese', 'Sinhala language'],
  ['cinese', 'Cinese classico', 'Classical Chinese'], ['coreano', 'Coreano', 'Korean language'], ['giapponese', 'Giapponese', 'Late Middle Japanese'],
  ['vietnamita', 'Vietnamita', 'Vietnamese language'], ['khmer', 'Khmer', 'Khmer language'], ['thai', 'Siamese e lingue tai', 'Thai language'],
  ['birmano', 'Birmano', 'Burmese language'], ['mon', 'Mon', 'Mon language'], ['malese', 'Malese', 'Classical Malay'], ['giavanese', 'Giavanese antico', 'Old Javanese'],
  ['geez', "Ge'ez", "Ge'ez"], ['amarico', 'Amarico', 'Amharic'], ['somalo', 'Somalo', 'Somali language'], ['swahili', 'Swahili', 'Swahili language'],
  ['mandinka', 'Mandinka', 'Mandinka language'], ['songhai', 'Songhai', 'Songhay languages'], ['hausa', 'Hausa', 'Hausa language'], ['kanuri', 'Kanuri', 'Kanuri language'],
  ['yoruba', 'Yoruba', 'Yoruba language'], ['edo', 'Edo', 'Edo language'], ['kikongo', 'Kikongo', 'Kongo language'], ['berbero', 'Lingue berbere', 'Berber languages'],
  ['nahuatl', 'Nahuatl classico', 'Classical Nahuatl'], ['purepecha', 'Purépecha', 'Purépecha language'], ['maya_yucateco', 'Maya yucateco', 'Yucatec Maya language'],
  ['kiche', "K'iche'", "K'iche' language"], ['quechua', 'Quechua', 'Quechuan languages'], ['aymara', 'Aymara', 'Aymara language'], ['muisca', 'Muisca language', 'Muisca language'],
  ['tongano', 'Tongano', 'Tongan language'], ['hawaiano', 'Hawaiano', 'Hawaiian language'],
];
for (const [id, name, wiki] of LAN) C('languages', id, name, wiki);

// --- census regions (macroregion / subregion -> modern country codes or province ids)
MACRO('europe', 'Europa');
MACRO('africa', 'Africa');
MACRO('asia', 'Asia');
MACRO('north_america', 'Nord America');
MACRO('mesoamerica', 'Mesoamerica, America centrale e Caraibi');
MACRO('south_america', 'Sud America');
MACRO('oceania', 'Oceania e isole del Pacifico');
MACRO('remote', 'Isole e territori remoti, Antartide');

const NCMH = 'The New Cambridge Medieval History, vol. VII, c.1415–c.1500, a cura di C. Allmand (Cambridge University Press, 1998)';
const CHA3 = 'The Cambridge History of Africa, vol. 3, from c.1050 to c.1600, a cura di R. Oliver (Cambridge University Press, 1977)';
const CHC7 = 'The Cambridge History of China, vol. 7, The Ming Dynasty 1368–1644, parte 1, a cura di F. W. Mote e D. Twitchett (Cambridge University Press, 1988)';
const CHJ3 = 'The Cambridge History of Japan, vol. 3, Medieval Japan, a cura di K. Yamamura (Cambridge University Press, 1990)';
const CHSEA = 'The Cambridge History of Southeast Asia, vol. 1, a cura di N. Tarling (Cambridge University Press, 1992)';
const CHI6 = 'The Cambridge History of Iran, vol. 6, The Timurid and Safavid Periods, a cura di P. Jackson e L. Lockhart (Cambridge University Press, 1986)';
const CHNPA2 = 'The Cambridge History of the Native Peoples of the Americas, vol. II, Mesoamerica, a cura di R. E. W. Adams e M. J. MacLeod (Cambridge University Press, 2000)';
const CHNPA3 = 'The Cambridge History of the Native Peoples of the Americas, vol. III, South America, a cura di F. Salomon e S. B. Schwartz (Cambridge University Press, 1999)';

SUB('europe', 'italia', 'Penisola italiana e isole', ['ita', 'smr', 'vat', 'mlt', 'mco'], 'examined', 'Pilota a 46 province storiche; la granularità non distingue le signorie minori.', [NCMH]);
SUB('europe', 'iberia', 'Penisola iberica e isole atlantiche iberiche', ['esp', 'prt', 'and', 'gib'], 'examined', '', [NCMH]);
SUB('europe', 'francia', 'Francia e territori politicamente distinti', ['fra', 'jey', 'ggy'], 'examined', 'Guerra dei cent\'anni in corso (tregua di Tours solo nel maggio 1444).', [NCMH]);
SUB('europe', 'isole_britanniche', 'Isole britanniche e Irlanda', ['gbr', 'irl', 'imn'], 'examined', '', [NCMH]);
SUB('europe', 'paesi_bassi', 'Paesi Bassi borgognoni e vicini', ['bel', 'nld', 'lux'], 'examined', '', [NCMH]);
SUB('europe', 'impero', 'Sacro Romano Impero (Germania, Svizzera, Austria, Liechtenstein)', ['deu', 'che', 'aut', 'lie'], 'partial', 'Le 13 unità moderne della Germania non bastano a rappresentare i principati: ogni unità va al titolare prevalente e gli altri principati sono censiti senza provincia propria.', [NCMH]);
SUB('europe', 'scandinavia', 'Scandinavia, Finlandia e Atlantico settentrionale', ['dnk', 'nor', 'swe', 'fin', 'ald', 'isl', 'fro'], 'examined', '', [NCMH]);
SUB('europe', 'europa_centrale', 'Polonia, Boemia, Ungheria e terre dell\'Ordine teutonico', ['pol', 'cze', 'svk', 'hun', 'svn'], 'examined', '', [NCMH]);
SUB('europe', 'baltico', 'Lituania e Livonia', ['ltu', 'lva', 'est', 'blr'], 'examined', '', [NCMH]);
SUB('europe', 'balcani', 'Balcani', ['hrv', 'bih', 'srb', 'kos', 'mne', 'alb', 'mkd', 'bgr', 'grc', 'rou', 'mda', 'cyp', 'cyn', 'esb', 'wsb'], 'examined', '', [NCMH]);
SUB('europe', 'europa_orientale', 'Rus\', steppe pontico-caspiche e Caucaso settentrionale', ['ukr', ...RUS_WEST], 'partial', 'Russia europea e Caucaso settentrionale per provincia; la Siberia è nella macroregione Asia.', [NCMH]);
SUB('africa', 'maghreb', 'Maghreb', ['mar', 'dza', 'tun', 'lby', 'sah', 'esp_melilla'], 'examined', '', [CHA3]);
SUB('africa', 'egitto_nubia', 'Egitto, valle del Nilo e Nubia', ['egy', 'sdn', 'sds'], 'partial', 'La fine dei regni nubiani (Makuria/Dotawo, Alodia) è datata in modo incerto.', [CHA3]);
SUB('africa', 'corno', "Corno d'Africa", ['eth', 'eri', 'dji', 'som', 'sol'], 'examined', '', [CHA3]);
SUB('africa', 'sahel', 'Sahel occidentale e centrale, bacino del Niger e del Ciad', ['mli', 'ner', 'tcd', 'bfa', 'mrt'], 'partial', 'Molti governanti di Mali e Songhai negli anni 1440 non sono noti con certezza.', [CHA3]);
SUB('africa', 'africa_occidentale', 'Africa occidentale costiera e foreste', ['sen', 'gmb', 'gnb', 'gin', 'sle', 'lbr', 'civ', 'gha', 'tgo', 'ben', 'nga'], 'partial', 'Cronologie tradizionali (Benin, Oyo, Akan) con date incerte.', [CHA3]);
SUB('africa', 'africa_centrale', 'Africa centrale', ['cmr', 'caf', 'gnq', 'gab', 'cog', 'cod', 'ago', 'stp'], 'partial', 'Al di fuori del Kongo le entità politiche del 1444 sono poco documentate.', [CHA3]);
SUB('africa', 'grandi_laghi', 'Regione dei Grandi Laghi', ['uga', 'rwa', 'bdi'], 'partial', 'Regni noti da tradizioni orali; date di fondazione incerte.', [CHA3]);
SUB('africa', 'africa_orientale', 'Africa orientale e costa swahili', ['ken', 'tza', 'mwi', 'moz', 'zmb'], 'partial', '', [CHA3]);
SUB('africa', 'africa_meridionale', 'Africa meridionale', ['zwe', 'zaf', 'nam', 'bwa', 'lso', 'swz'], 'partial', '', [CHA3]);
SUB('africa', 'oceano_indiano_africano', 'Madagascar e isole', ['mdg', 'com', 'mus', 'syc', 'fra_la_reunion', 'fra_mayotte'], 'partial', '', [CHA3]);
SUB('asia', 'anatolia_levante', 'Anatolia, Levante e Arabia', ['tur', 'syr', 'lbn', 'isr', 'psx', 'jor', 'irq', 'sau', 'yem', 'omn', 'are', 'qat', 'bhr', 'kwt'], 'examined', '', [NCMH]);
SUB('asia', 'caucaso', 'Caucaso meridionale', ['geo', 'arm', 'aze'], 'examined', '', [CHI6]);
SUB('asia', 'iran_asia_centrale', 'Persia e Asia centrale', ['irn', 'afg', 'tkm', 'uzb', 'tjk', 'kgz', 'kaz', 'kab'], 'examined', '', [CHI6]);
SUB('asia', 'subcontinente', 'Subcontinente indiano', ['ind', 'pak', 'bgd', 'npl', 'btn', 'lka', 'mdv', 'kas'], 'partial', 'Molti Stati minori (raja rajput, regni delle colline) non hanno una provincia propria.', []);
SUB('asia', 'cina_tibet_mongolia', 'Cina, Tibet e Mongolia', ['chn', 'mng', 'hkg', 'mac', 'twn'], 'examined', '', [CHC7]);
SUB('asia', 'corea_giappone', 'Corea, Giappone e Ryukyu', ['kor', 'prk', 'jpn'], 'examined', '', [CHJ3]);
SUB('asia', 'sudest_continentale', 'Sud-est asiatico continentale', ['mmr', 'tha', 'lao', 'khm', 'vnm'], 'examined', '', [CHSEA]);
SUB('asia', 'sudest_marittimo', 'Asia marittima (Malesia, Indonesia, Filippine, Timor, Brunei)', ['mys', 'sgp', 'brn', 'idn', 'phl', 'tls', 'pga', 'chn_paracel_islands'], 'partial', 'Molte entità insulari note solo da fonti successive o cinesi.', [CHSEA]);
SUB('asia', 'siberia', 'Siberia e Asia settentrionale', [...RUS_EAST], 'partial', 'Popoli documentati, entità politiche rare (khanato di Tjumen\').', []);
SUB('north_america', 'artico_nordamericano', 'Artico e subartico nordamericano', ['grl', 'can_nunavut', 'can_northwest_territories', 'can_yukon', 'usa_alaska'], 'partial', '', []);
SUB('north_america', 'nord_america', 'Canada e Stati Uniti', ['can', 'usa', 'spm', 'bmu'], 'partial', 'Nessuna entità con estensione documentabile al 1444: popoli e culture registrati, territori senza titolare.', []);
SUB('north_america', 'messico_settentrionale', 'Messico settentrionale', [...MEX_NORTH], 'partial', '', [CHNPA2]);
SUB('mesoamerica', 'messico_centrale_meridionale', 'Messico centrale e meridionale', ['mex'], 'examined', '', [CHNPA2]);
SUB('mesoamerica', 'america_centrale', 'America centrale', ['gtm', 'blz', 'slv', 'hnd', 'nic', 'cri', 'pan'], 'partial', '', [CHNPA2]);
SUB('mesoamerica', 'caraibi', 'Caraibi', ['cub', 'hti', 'dom', 'jam', 'pri', 'bhs', 'tca', 'cym', 'atg', 'kna', 'dma', 'lca', 'vct', 'grd', 'brb', 'tto', 'aia', 'msr', 'vgb', 'vir', 'blm', 'maf', 'sxm', 'abw', 'cuw', 'nld_bonaire', 'nld_saba', 'nld_st_eustatius', 'fra_martinique', 'fra_guadeloupe', 'usg'], 'partial', 'I cacicazgos taíno sono documentati solo dal 1492.', []);
SUB('south_america', 'ande', 'Ande centrali', ['per', 'bol', 'ecu'], 'examined', '', [CHNPA3]);
SUB('south_america', 'caraibi_continentali', 'Colombia, Venezuela e Guiane', ['col', 'ven', 'guy', 'sur', 'fra_guyane_francaise'], 'partial', '', [CHNPA3]);
SUB('south_america', 'amazzonia_plata', 'Brasile, Paraguay e Río de la Plata', ['bra', 'pry', 'ury'], 'partial', '', [CHNPA3]);
SUB('south_america', 'cono_sud', 'Cono sud', ['arg', 'chl', 'flk'], 'partial', '', [CHNPA3]);
SUB('oceania', 'australia', 'Australia', ['aus', 'nfk', 'atc', 'csi', 'ioa'], 'partial', 'Centinaia di nazioni aborigene: nessuna è rappresentata come Stato.', []);
SUB('oceania', 'melanesia', 'Nuova Guinea e Melanesia', ['png', 'slb', 'vut', 'ncl', 'fji', 'idn_papua', 'idn_papua_barat'], 'partial', '', []);
SUB('oceania', 'micronesia', 'Micronesia', ['fsm', 'plw', 'mhl', 'kir', 'nru', 'gum', 'mnp', 'umi'], 'partial', '', []);
SUB('oceania', 'polinesia', 'Polinesia e Nuova Zelanda', ['nzl', 'ton', 'wsm', 'asm', 'cok', 'niu', 'pyf', 'pcn', 'wlf', 'tuv', 'usa_hawaii'], 'partial', '', []);
SUB('remote', 'remote', 'Isole remote e Antartide', ['ata', 'atf', 'hmd', 'sgs', 'shn', 'clp', 'iot', 'nor_svalbard', 'nor_bouvet_island', 'cpv'], 'examined', 'Per la maggior parte disabitate nel 1444.', []);

module.exports = { NCMH, CHA3, CHC7, CHJ3, CHSEA, CHI6, CHNPA2, CHNPA3 };
