// Oceania and the remote islands on 1 January 1444.
'use strict';
const { E, R, L, T, P, G } = require('./common');

const AUS = ['religioni_austronesiane'];

E('tui_tonga', 'Impero del Tu’i Tonga', 'chiefdom', 'oceania/polinesia', 950, 1865, { gov: 'monarchia sacra (Tu’i Tonga, con il Tu’i Ha’atakalaua esecutivo)', capital: ['tonga', 'Mu’a (Lapaha)'], cult: ['polinesiana'], relig: AUS, lang: ['tongano'], wiki: "Tu'i Tonga Empire", conf: 'medium', note: 'Il Tu’i Tonga regnante nel 1444 non è identificato con certezza.' });
E('saudeleur', 'Dinastia Saudeleur (Pohnpei)', 'chiefdom', 'oceania/micronesia', 1100, 1628, { gov: 'monarchia centralizzata di Nan Madol', cult: ['micronesiana'], relig: AUS, wiki: 'Saudeleur dynasty', conf: 'low', status: 'disputed', existence: 'Fine della dinastia datata tra il 1500 e il 1628: presenza nel 1444 probabile ma non accertata.' });
E('leluh', 'Regno di Leluh (Kosrae)', 'chiefdom', 'oceania/micronesia', 1250, 1800, { gov: 'monarchia (tokosra)', cult: ['micronesiana'], relig: AUS, wiki: 'Lelu Island', conf: 'low', note: 'Senza provincia propria (dentro gli Stati Federati di Micronesia).' });
T(['tonga'], 'tui_tonga', { conf: 'medium', wiki: "Tu'i Tonga Empire" });
T(['wallis_and_futuna'], 'tui_tonga', { conf: 'low', uncertain: true, peoples: ['polinesiani_occidentali'], wiki: 'Uvea (Wallis and Futuna)', note: 'Uvea sotto influenza tongana; Futuna indipendente.' });
T(['samoa', 'american_samoa'], null, { peoples: ['samoani'], wiki: 'History of Samoa', conf: 'medium', note: 'Titoli samoani (tafa’ifa) senza Stato unico; dominio tongano terminato nel XIII secolo.' });
T(['niue', 'tuvalu', 'nzl_tokelau'], null, { peoples: ['polinesiani_occidentali'], wiki: 'Polynesians', conf: 'medium' });
T(['cook_islands'], null, { peoples: ['polinesiani_orientali'], wiki: 'Cook Islands Māori', conf: 'medium' });
T(['pyf_windward_islands', 'pyf_marquesas_islands'], null, { peoples: ['polinesiani_orientali'], wiki: 'Tahitians', conf: 'medium' });
T(['pitcairn_islands'], null, { status_kind: 'uncertain', wiki: 'Pitcairn Islands', conf: 'low', gap: 'gap_pitcairn', note: 'Abbandono polinesiano datato tra il XV e il XVI secolo.' });
T(['usa_hawaii'], null, { peoples: ['hawaiani'], wiki: 'Ancient Hawaii', conf: 'medium', note: 'Chiefdom (moku) indipendenti; la successione dei capi del 1444 è tradizionale.' });
T('region:nzl', null, { peoples: ['maori'], wiki: 'Māori people', conf: 'medium', note: 'Iwi e hapū: nessuno Stato unico.' });
T(['nzl_chatham_islands_territory'], null, { peoples: ['moriori'], wiki: 'Moriori', conf: 'medium' });
T(['nzl_auckland_islands', 'nzl_campbell_islands', 'nzl_antipodes_islands', 'nzl_kermadec_islands'], null, { status_kind: 'uninhabited', wiki: 'New Zealand Subantarctic Islands', conf: 'high', note: 'Tracce di visite polinesiane alle Auckland: disabitate stabilmente.' });
T('region:fji', null, { peoples: ['figiani'], wiki: 'History of Fiji', conf: 'medium' });
T(['fji_rotuma'], null, { peoples: ['polinesiani_occidentali'], wiki: 'Rotuma', conf: 'medium' });
T('region:png', null, { peoples: ['papuani'], wiki: 'Papuan people', conf: 'medium' });
T(['png_north_solomons', 'png_new_ireland', 'png_east_new_britain', 'png_west_new_britain', 'png_manus', 'png_milne_bay'], null, { peoples: ['melanesiani_insulari'], wiki: 'Melanesians', conf: 'medium' });
T(['idn_papua', 'idn_papua_barat'], null, { peoples: ['papuani'], claims: ['ternate'], wiki: 'Papuan people', conf: 'medium', note: 'Rapporti tributari con Tidore nella costa occidentale, cronologia incerta.' });
T('region:slb', null, { peoples: ['melanesiani_insulari'], wiki: 'Solomon Islands', conf: 'medium' });
T('region:vut', null, { peoples: ['melanesiani_insulari'], wiki: 'Ni-Vanuatu', conf: 'medium' });
T('region:ncl', null, { peoples: ['kanak'], wiki: 'Kanak people', conf: 'medium' });
T(['federated_states_of_micronesia'], 'saudeleur', { conf: 'low', uncertain: true, peoples: ['micronesiani'], wiki: 'Saudeleur dynasty', note: 'Pohnpei; Kosrae ha il proprio regno di Leluh, Chuuk e Yap comunità distinte.' });
T(['palau', 'marshall_islands', 'kiribati', 'nauru'], null, { peoples: ['micronesiani'], wiki: 'Micronesians', conf: 'medium' });
T(['guam', 'northern_mariana_islands'], null, { peoples: ['chamorro'], wiki: 'Chamorro people', conf: 'medium' });
T(['united_states_minor_outlying_islands'], null, { status_kind: 'uninhabited', wiki: 'United States Minor Outlying Islands', conf: 'medium' });
T('region:aus', null, { peoples: ['aborigeni'], wiki: 'Aboriginal Australians', conf: 'high', note: 'Centinaia di nazioni aborigene; nessuna rappresentata come Stato.' });
T(['aus_queensland'], null, { peoples: ['aborigeni', 'isolani_torres'], wiki: 'Torres Strait Islanders', conf: 'high' });
T(['aus_tasmania'], null, { peoples: ['palawa'], wiki: 'Aboriginal Tasmanians', conf: 'high' });
T(['aus_macquarie_island', 'aus_lord_howe_island', 'norfolk_island', 'ashmore_and_cartier_islands', 'coral_sea_islands', 'indian_ocean_territories'], null, { status_kind: 'uninhabited', wiki: 'Norfolk Island', conf: 'medium', note: 'Norfolk ha tracce di un insediamento polinesiano anteriore, abbandonato.' });
P('polinesiani_occidentali', 'Polinesiani occidentali', 'oceania/polinesia', 'Polynesians');
P('samoani', 'Samoani', 'oceania/polinesia', 'Samoans');
P('polinesiani_orientali', 'Polinesiani orientali (tahitiani, marchesiani, maori delle Cook)', 'oceania/polinesia', 'Tahitians');
P('hawaiani', 'Hawaiani', 'oceania/polinesia', 'Native Hawaiians');
P('maori', 'Māori (iwi)', 'oceania/polinesia', 'Māori people');
P('moriori', 'Moriori', 'oceania/polinesia', 'Moriori');
P('figiani', 'Figiani', 'oceania/melanesia', 'Fijians');
P('papuani', 'Popoli papuani', 'oceania/melanesia', 'Papuan people');
P('melanesiani_insulari', 'Melanesiani delle isole', 'oceania/melanesia', 'Melanesians');
P('kanak', 'Kanak', 'oceania/melanesia', 'Kanak people');
P('micronesiani', 'Micronesiani', 'oceania/micronesia', 'Micronesians');
P('chamorro', 'Chamorro', 'oceania/micronesia', 'Chamorro people');
P('aborigeni', 'Nazioni aborigene australiane', 'oceania/australia', 'Aboriginal Australians');
P('isolani_torres', 'Isolani dello Stretto di Torres', 'oceania/australia', 'Torres Strait Islanders');
P('palawa', 'Palawa (aborigeni della Tasmania)', 'oceania/australia', 'Aboriginal Tasmanians');
G('gap_pitcairn', 'oceania/polinesia', 'Data dell\'abbandono polinesiano di Pitcairn e Henderson.', []);
G('gap_tui_tonga', 'oceania/polinesia', 'Identità del Tu’i Tonga nel 1444 e rapporto con la nuova linea Tu’i Ha’atakalaua.', []);

// ---------------------------------------------------------------- remote islands and Antarctica
T(['ata_antarctica', 'ata_antarctica_ata_99', 'atf_iles_eparses_de_l_ocean_indien', 'atf_archipel_des_kerguelen', 'atf_archipel_des_crozet', 'atf_iles_saint_paul_et_nouvelle_amsterdam', 'heard_island_and_mcdonald_islands', 'sgs_south_georgia_and_the_south_sandwich_islands', 'saint_helena', 'clipperton_island', 'british_indian_ocean_territory', 'cpv_ilhas_de_barlavento', 'cpv_ilhas_de_sotavento'], null, { status_kind: 'uninhabited', wiki: 'Uninhabited island', conf: 'high', note: 'Nessuna popolazione stabile documentata nel 1444 (Capo Verde scoperto nel 1456).' });
