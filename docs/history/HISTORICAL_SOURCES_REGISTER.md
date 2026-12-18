# Registro delle fonti storiche

Fase 5.1, 16 dicembre 2026. Stato: **inventario preliminare, nessuna fonte di questo documento è stata approvata.**

Metodo e definizioni: [HISTORICAL_METHODOLOGY.md](HISTORICAL_METHODOLOGY.md). Licenze: [HISTORICAL_DATA_LICENSES.md](HISTORICAL_DATA_LICENSES.md).

---

## 1. Un solo registro macchina

Il registro autorevole resta `data/sources/registry.json` (schema `aeternum-sources/1`), introdotto prima della Fase 5.1 e controllato da `aeternum_validate`. Questo documento **non è un secondo registro**: è la guida al registro e l'inventario delle risorse ancora da valutare. Una risorsa entra nel registro macchina solo quando serve davvero a un'affermazione, con le verifiche di §3.

### 1.1 Campi aggiunti dalla Fase 5.1

Tutti facoltativi, per non toccare le 18 voci esistenti.

| Campo | Contenuto | Controllo |
|---|---|---|
| `source_class` | `primary`, `secondary`, `institutional`, `support` | enumerazione |
| `source_type` | tipo specifico (lista chiusa per classe, per esempio `chronicle`, `monograph`, `museum`, `encyclopedia`) | richiede `source_class` e deve appartenervi |
| `medium` | `digital` (predefinito), `print`, `archival`, `mixed` | l'URL è obbligatorio solo per `digital` |
| `languages[]` | codici BCP-47 (`it`, `ar`, `zh-Hant`, `qu`…) | forma BCP-47 |
| `edition` | edizione consultata | — |
| `isbn` | ISBN-10 o ISBN-13 | cifra di controllo |
| `doi` | DOI | forma `10.<registrante>/<suffisso>` |
| `content_updated_at` | ultimo aggiornamento del contenuto (per i siti) | data parziale valida |
| `archive` | `institution`, `fonds`, `series`, `unit`, `shelfmark` | `institution` obbligatoria per `medium: archival` |
| `limitations` | limiti noti della fonte | — |
| `supersedes` | id della fonte che questa sostituisce (nuova edizione) | deve esistere, non sé stessa |
| `depends_on[]` | id delle fonti da cui questa deriva | devono esistere, non sé stessa |

I campi preesistenti coprono il resto di quanto richiesto: autore (`creator`), titolo, editore (`publisher`), anno (`publication_date`), URL, data di consultazione (`accessed_at`), copertura cronologica (`historical_period`) e geografica (`geographic_coverage`), licenza e prove della licenza (`license`), note (`notes`), uso (`usage`), revisione (`review`). La tabella completa è in [../data-sources-and-licensing.md](../data-sources-and-licensing.md) §2.

### 1.2 Fonti già nel registro con valore storico

| id | Uso | Licenza (stato) |
|---|---|---|
| `wikipedia_en` | riferimento bibliografico del dataset 1444 (922 voci) | CC BY-SA 4.0 per il testo; fatti usati senza copiare testo (`verified_compatible`) |
| `wikidata` | in uso | CC0 (`verified_compatible`) |
| `openhistoricalmap` | candidata | CC0 salvo eccezioni per elemento (`pending_review`) |
| `historical_basemaps_ourednik` | candidata | GPL-3.0 nel repository, copertura dei dati incerta (`pending_review`) |
| `seshat_global_history_databank` | candidata | registrata come CC BY-SA 4.0 (`pending_review`); **la pagina di registrazione attuale indica CC BY-NC-SA**, vedi [HISTORICAL_DATA_LICENSES.md](HISTORICAL_DATA_LICENSES.md) §4 |
| `world_historical_gazetteer` | candidata | `unknown` |
| `euratlas_periodis` | esclusa | proprietaria (`verified_incompatible`) |

### 1.3 Opere di riferimento già citate dal dataset 1444

`data/history/1444/regions.json` cita queste opere come riferimenti di revisione, dichiarate **non consultate** ([../history.md](../history.md)). Restano la prima bibliografia generale per area; nessuna è nel registro macchina.

- *The New Cambridge Medieval History*, vol. VII, c.1415–c.1500, a cura di C. Allmand (Cambridge University Press, 1998)
- *The Cambridge History of Africa*, vol. 3, from c.1050 to c.1600, a cura di R. Oliver (Cambridge University Press, 1977)
- *The Cambridge History of Iran*, vol. 6, The Timurid and Safavid Periods, a cura di P. Jackson e L. Lockhart (Cambridge University Press, 1986)
- *The Cambridge History of China*, vol. 7, The Ming Dynasty 1368–1644, parte 1, a cura di F. W. Mote e D. Twitchett (Cambridge University Press, 1988)
- *The Cambridge History of Japan*, vol. 3, Medieval Japan, a cura di K. Yamamura (Cambridge University Press, 1990)
- *The Cambridge History of Southeast Asia*, vol. 1, a cura di N. Tarling (Cambridge University Press, 1992)
- *The Cambridge History of the Native Peoples of the Americas*, vol. II, Mesoamerica, a cura di R. E. W. Adams e M. J. MacLeod (Cambridge University Press, 2000)
- *The Cambridge History of the Native Peoples of the Americas*, vol. III, South America, a cura di F. Salomon e S. B. Schwartz (Cambridge University Press, 1999)

Sono sintesi in inglese di un solo editore: utili come porta d'ingresso, non sufficienti da sole (§2).

---

## 2. Criteri dell'inventario

Per ogni area servono, quando esistono: opere generali, studi specialistici, istituzioni, archivi, fonti archeologiche o linguistiche, dataset con licenza. L'inventario cerca di proposito risorse in più lingue e istituzioni dei Paesi delle aree studiate, non solo europee o statunitensi.

### 2.1 Legenda dello stato di verifica

| Sigla | Significato |
|---|---|
| **I** | individuata: esistenza e dati bibliografici di base da conoscenza generale o ricerca web; **non consultata** |
| **W** | licenza o condizioni d'uso lette negli estratti di una ricerca web del 15–16 dicembre 2026 (`assistant:claude`); **termini integrali non letti**, da confermare |
| **R** | nel registro macchina con le sue prove (vedi §1.2) |

Nessuna risorsa di questo inventario è stata scaricata o importata. Nessun ISBN o DOI è stato aggiunto se non era riportato da una fonte; le date di pubblicazione sono indicate solo quando note con sicurezza.

### 2.2 Colonne

- **Tipo**: classe e tipo della fonte (§3.1 della metodologia).
- **Copertura**: cronologica e geografica.
- **Pertinenza 1444**: quanto serve per lo stato del mondo verso la metà del XV secolo.
- **Limiti**: problemi noti (prospettiva, data, lingua, accesso).
- **Uso previsto**: consultazione, citazione di fatti, oppure candidato a incorporazione di dati.
- **Licenza**: stato e sigla di verifica.

---

## 3. Inventario per area

### 3.1 Mesoamerica e Caraibi

| Risorsa | Tipo | Copertura | Pertinenza 1444 | Limiti | Uso previsto | Licenza |
|---|---|---|---|---|---|---|
| *Cambridge History of the Native Peoples of the Americas*, vol. II (2000) | secondaria, sintesi | preistoria–età coloniale; Mesoamerica | alta | sintesi; aggiornamenti archeologici successivi | consultazione, fatti | stampa, proprietaria · I |
| *Handbook of Middle American Indians*, a cura di R. Wauchope (University of Texas Press) | secondaria, opera di riferimento in più volumi | archeologia, etnostoria, lingue | alta per l'etnostoria | datato in parte (anni Sessanta–Settanta) | consultazione | stampa, proprietaria · I |
| M. E. Smith e F. F. Berdan (a cura di), *The Postclassic Mesoamerican World* (University of Utah Press, 2003) | secondaria, studi | Postclassico | alta: sistemi di città-stato e reti commerciali | prospettiva sistemica, poco sulle cronologie dinastiche | consultazione | stampa · I |
| P. Gerhard, *A Guide to the Historical Geography of New Spain* (Cambridge University Press, 1972) | secondaria, geografia storica | dal 1519 in poi; ricostruisce le unità preispaniche | media: utile per le unità politiche alla conquista | proiezione all'indietro da fonti coloniali | consultazione, inferenze territoriali dichiarate | stampa · I |
| Codex Mendoza (Bodleian Libraries, MS. Arch. Selden. A. 1), facsimile in Digital Bodleian | primaria, manoscritto pittografico con glosse | c. 1541–1542; impero mexica | alta per province tributarie (con cautela: redatto dopo la conquista) | fonte coloniale; liste tributarie interpretabili | consultazione, fatti con localizzazione | immagini CC BY-NC 4.0 secondo un record IIIF che rimanda ai termini Digital Bodleian · W; non incorporabili |
| Mediateca INAH (Instituto Nacional de Antropología e Historia, México) | istituzionale | collezioni, archeologia, fototeca | alta per l'archeologia | nessuna licenza generale trovata; permessi caso per caso con obbligo di crediti | consultazione | permessi caso per caso · W |
| Instituto de Investigaciones Históricas, UNAM; El Colegio de México | istituzionale, ricerca | storia di México | alta | pubblicazioni in spagnolo, licenze per titolo | consultazione, bibliografia | per pubblicazione · I |
| I. Rouse, *The Tainos* (Yale University Press, 1992) | secondaria | Antille fino al contatto | media | sintesi archeologica di un solo autore | consultazione | stampa · I |

Controversie note da documentare: cronologie dei sovrani mexica e la natura del «impero» (egemonia tributaria, non dominio territoriale continuo); estensione della Triplice Alleanza nel 1444 (prima delle grandi espansioni di Moctezuma I).

### 3.2 Ande

| Risorsa | Tipo | Copertura | Pertinenza 1444 | Limiti | Uso previsto | Licenza |
|---|---|---|---|---|---|---|
| *Cambridge History of the Native Peoples of the Americas*, vol. III (1999) | secondaria | Sud America | alta | sintesi | consultazione | stampa · I |
| *Handbook of South American Indians*, vol. 2, *The Andean Civilizations*, a cura di J. H. Steward (Bureau of American Ethnology, Bulletin 143) | secondaria, opera di riferimento | etnostoria andina | media: datato | interpretazioni superate su cronologia inca | consultazione | repository Smithsonian: «No Copyright – United States» (etichetta del repository, non parere legale) · W |
| T. N. D'Altroy, *The Incas* (Blackwell) | secondaria | impero inca | alta | prospettiva archeologica; edizione da indicare | consultazione | stampa · I |
| Open Khipu Repository (Zenodo, GitHub `khipulab/open-khipu-repository`) | dataset, primaria (descrizione di oggetti) | khipu inca e coloniali | bassa per la geografia politica; alta per l'amministrazione | dati strutturali, non letture | consultazione | licenza **non trovata** negli estratti · W; non incorporabile finché non confermata |
| Instituto de Estudios Peruanos; Pontificia Universidad Católica del Perú; Ministerio de Cultura del Perú | istituzionale | storia e archeologia andina | alta | pubblicazioni in spagnolo | consultazione | per pubblicazione · I |

Controversia nota da documentare: la datazione dell'espansione inca. La cronologia tradizionale (derivata da cronisti coloniali) colloca la grande espansione dopo c. 1438; datazioni radiocarboniche più recenti la anticipano in alcune regioni. Per il 1444 cambia l'estensione attribuibile.

### 3.3 Nord America

| Risorsa | Tipo | Copertura | Pertinenza 1444 | Limiti | Uso previsto | Licenza |
|---|---|---|---|---|---|---|
| *Handbook of North American Indians*, a cura di W. C. Sturtevant (Smithsonian Institution) | secondaria, opera di riferimento in più volumi per area | preistoria–XX secolo | alta per l'inquadramento regionale | volumi di decenni diversi; prospettiva accademica statunitense | consultazione | stampa · I |
| DINAA, Digital Index of North American Archaeology (Open Context, doi:10.6078/M7N877Q0) | dataset archeologico | siti, USA orientali e altro | media: presenza e cronologia dei siti | posizioni volutamente generalizzate; non dice nulla di autorità politiche | consultazione; candidato a inferenze territoriali | pagina del progetto: pubblico dominio con richiesta di citazione; campo licenza non confermato · W |
| tDAR, The Digital Archaeological Record | dataset, archivio archeologico | Americhe e oltre | media | contenuti eterogenei; accesso con registrazione | consultazione | predefinita CC BY 3.0 salvo diversa indicazione del depositante · W; voce per voce |
| Native Land Digital (native-land.ca) | supporto, mappa di territori indigeni attuali e storici | Americhe, Oceania, altro | bassa per il 1444: non è una mappa storica datata | dichiara di non essere fonte accademica o legale | solo orientamento | FAQ: uso educativo non commerciale con attribuzione; documentazione API: CC0; termini contraddittori · W; non incorporabile |
| Smithsonian National Museum of the American Indian; Tribal Historic Preservation Offices | istituzionale | — | alta per prospettive delle comunità | accesso e uso secondo le comunità | consultazione | — · I |

Nota: nel 1444 gran parte delle organizzazioni del Mississippiano era già in declino o trasformata; la documentazione è soprattutto archeologica. Molte entità saranno `community_organization`, `chiefdom` o `confederation` con localizzazione `regional`.

### 3.4 Resto del Sud America

| Risorsa | Tipo | Copertura | Pertinenza 1444 | Limiti | Uso previsto | Licenza |
|---|---|---|---|---|---|---|
| *Handbook of South American Indians*, voll. 1 e 3 (Marginal Tribes; Tropical Forest Tribes) | secondaria | etnografia, etnostoria | bassa–media | proiezioni da dati etnografici tardi | consultazione | «No Copyright – United States» (repository) · W |
| *Cambridge History of the Native Peoples of the Americas*, vol. III | secondaria | Sud America | media | Amazzonia meno coperta | consultazione | stampa · I |
| Museu Paraense Emílio Goeldi (Belém); Museu Nacional / UFRJ; CONICET (Argentina) | istituzionale, ricerca | archeologia e linguistica | media | pubblicazioni in portoghese e spagnolo | consultazione | per pubblicazione · I |
| Glottolog | supporto, dataset linguistico | lingue e famiglie, coordinate indicative | bassa per la politica; utile per i nomi e i popoli | coordinate moderne, non storiche | candidato per lingue e codici | CC BY 4.0 (Zenodo doi:10.5281/zenodo.596479) · W |

Nota: per buona parte dell'Amazzonia la documentazione del 1444 è archeologica e linguistica; la maggior parte delle affermazioni sarà `territorial_inference` o `unknown`.

### 3.5 Africa occidentale e Sahel

| Risorsa | Tipo | Copertura | Pertinenza 1444 | Limiti | Uso previsto | Licenza |
|---|---|---|---|---|---|---|
| N. Levtzion e J. F. P. Hopkins (a cura di), *Corpus of Early Arabic Sources for West African History* (Cambridge University Press, 1981; ristampa Markus Wiener, 2000) | primaria in traduzione | fonti arabe VIII–XVII secolo | alta | prospettiva esterna nordafricana; traduzione | consultazione, fatti con pagina | stampa · I (edizioni confermate da ricerca web) |
| *Cambridge History of Africa*, vol. 3 (1977) | secondaria | c.1050–c.1600 | alta | datato | consultazione | stampa · I |
| UNESCO, *General History of Africa*, vol. IV, *Africa from the Twelfth to the Sixteenth Century*, a cura di D. T. Niane (1984) | secondaria, sintesi con autori africani | XII–XVI secolo | alta | datato; nessuna licenza aperta trovata | consultazione | proprietaria · W |
| al-Sa'di, *Ta'rikh al-Sudan*, trad. J. O. Hunwick in *Timbuktu and the Songhay Empire* (Brill, 1999) | primaria (XVII sec.) in traduzione | Songhay, Mali | media: redatta due secoli dopo | cronaca tarda, prospettiva di Timbuktu | consultazione | stampa · I |
| IFAN Cheikh Anta Diop (Dakar) | istituzionale | storia, archeologia, archivi dell'Africa occidentale | alta | pubblicazioni in francese, accesso locale | consultazione | — · I |
| Endangered Archives Programme (British Library), manoscritti dell'Africa occidentale | primaria digitalizzata | manoscritti in arabo e ajami | alta per singoli documenti | catalogazione eterogenea | consultazione | materiale protetto online in CC BY-NC, i diritti restano ai proprietari · W; non incorporabile |
| Biblioteche di manoscritti di Timbuktu (per esempio Mamma Haidara) | primaria, archivio | XIII–XX secolo | alta | accesso limitato, conservazione a rischio | consultazione | — · I |

Controversie note: datazione del declino del Mali e dell'ascesa di Songhay sotto Sonni Ali (dopo il 1464); il grado di controllo del Mali sul Sahel occidentale nel 1444.

### 3.6 Africa centrale e orientale

| Risorsa | Tipo | Copertura | Pertinenza 1444 | Limiti | Uso previsto | Licenza |
|---|---|---|---|---|---|---|
| Taddesse Tamrat, *Church and State in Ethiopia, 1270–1527* (Clarendon Press, 1972) | secondaria | Etiopia salomonide | alta (regno di Zara Yaqob, 1434–1468) | prospettiva centrata sul regno cristiano | consultazione | stampa · I |
| M. Horton e J. Middleton, *The Swahili* (Blackwell, 2000) | secondaria | costa swahili | alta | sintesi | consultazione | stampa · I |
| J. Vansina, *Oral Tradition as History* (University of Wisconsin Press, 1985) | secondaria, metodo | tradizioni orali africane | alta per il metodo | metodologico, non regionale | regole di uso delle tradizioni orali | stampa · I |
| UNESCO, *General History of Africa*, vol. IV | secondaria | come sopra | alta | come sopra | consultazione | proprietaria · W |
| Institute of Ethiopian Studies (Addis Ababa University); British Institute in Eastern Africa (Nairobi); Royal Museum for Central Africa (Tervuren); Institut des mondes africains (IMAF, Parigi) | istituzionale | — | alta | — | consultazione, bibliografia | — · I |

Nota: per il regno del Kongo prima del 1483 e per i Grandi Laghi la documentazione è tradizione orale registrata e archeologia; molte affermazioni saranno `reconstruction` con confidenza `low` sulla cronologia.

### 3.7 Africa australe e Madagascar

| Risorsa | Tipo | Copertura | Pertinenza 1444 | Limiti | Uso previsto | Licenza |
|---|---|---|---|---|---|---|
| I. Pikirayi, *The Zimbabwe Culture* (AltaMira Press, 2001) | secondaria, archeologia | Grande Zimbabwe e successori | alta (declino di Grande Zimbabwe, ascesa di Mutapa e Torwa) | datazioni discusse | consultazione | stampa · I |
| S. Randrianja e S. Ellis, *Madagascar: A Short History* | secondaria | Madagascar | media | sintesi | consultazione | stampa · I |
| National Museums and Monuments of Zimbabwe; University of the Witwatersrand; Université d'Antananarivo | istituzionale | — | alta | — | consultazione | — · I |

### 3.8 Asia orientale

| Risorsa | Tipo | Copertura | Pertinenza 1444 | Limiti | Uso previsto | Licenza |
|---|---|---|---|---|---|---|
| *Cambridge History of China*, vol. 7 (1988); *Cambridge History of Japan*, vol. 3 (1990) | secondaria | Ming; Giappone medievale | alta | sintesi in inglese | consultazione | stampa · I |
| *Ming shilu* (明實錄), annali veritieri dei Ming | primaria | 1368–1644 | alta | prospettiva della corte; relazioni tributarie descritte come sottomissione | consultazione, fatti con datazione | edizioni varie · I |
| CHGIS, China Historical GIS (Harvard / Fudan) | dataset | unità amministrative cinesi 222 a.C.–1911 | alta per la Cina amministrativa | solo amministrazione cinese | consultazione | uso accademico, niente uso commerciale né redistribuzione (EULA V6) · W; **incompatibile** con l'incorporazione |
| CBDB, China Biographical Database | dataset | biografie cinesi | media | — | consultazione | ramo accademico CC BY-NC-SA 4.0 con limiti; licenza commerciale esclusiva a terzi · W; **incompatibile** |
| 朝鮮王朝實錄 / Annali della dinastia Joseon (National Institute of Korean History, sillok.history.go.kr) | primaria | 1392–1863 | alta | prospettiva della corte | consultazione, fatti con datazione | termini del sito non trovati; un dataset derivato su data.go.kr è in licenza KOGL tipo 1 (attribuzione) · W |
| Historiographical Institute, Università di Tokyo (東京大学史料編纂所); *Dai Nihon shiryō* | istituzionale, raccolta di fonti | Giappone | alta | in giapponese | consultazione | — · I |
| Academia Sinica, Institute of History and Philology (banche dati di testi) | istituzionale | Cina | alta | accesso parziale | consultazione | — · I |
| Tan Qixiang (a cura di), *Atlante storico della Cina* (中国历史地图集) | secondaria, atlante | Cina e periferie | alta | confini lineari per periferie fluide; prospettiva statale | consultazione, inferenze dichiarate | stampa, proprietaria · I |

Nota: le relazioni tributarie con la corte Ming (Ryukyu, Corea, Sud-est asiatico, Asia interna) sono `tributary`, non `sovereignty`.

### 3.9 Asia meridionale

| Risorsa | Tipo | Copertura | Pertinenza 1444 | Limiti | Uso previsto | Licenza |
|---|---|---|---|---|---|---|
| J. E. Schwartzberg (a cura di), *A Historical Atlas of South Asia* (University of Chicago Press, 1978), consultabile su DSAL | secondaria, atlante | preistoria–XX secolo | alta | carte datate a punti nel tempo | consultazione | uso didattico; riproduzione solo con permesso scritto · W; **non incorporabile** |
| P. Jackson, *The Delhi Sultanate* (Cambridge University Press, 1999) | secondaria | 1206–c.1400 | media (fino al 1400) | — | consultazione | stampa · I |
| B. Stein, *Vijayanagara* (New Cambridge History of India) | secondaria | Vijayanagara | alta | — | consultazione | stampa · I |
| R. M. Eaton, *A Social History of the Deccan, 1300–1761* (Cambridge University Press, 2005) | secondaria | Deccan | alta (Bahmanidi) | approccio biografico | consultazione | stampa · I |
| Indian Council of Historical Research; Archaeological Survey of India; National Archives of India; Asiatic Society (Kolkata) | istituzionale | — | alta | — | consultazione | — · I |

### 3.10 Sud-est asiatico

| Risorsa | Tipo | Copertura | Pertinenza 1444 | Limiti | Uso previsto | Licenza |
|---|---|---|---|---|---|---|
| *Cambridge History of Southeast Asia*, vol. 1 (1992) | secondaria | fino al c.1800 | alta | sintesi | consultazione | stampa · I |
| G. Wade, *Southeast Asia in the Ming Shi-lu* (NUS Press, accesso aperto online) | primaria in traduzione | 1368–1644 | alta | solo voci che riguardano il Sud-est asiatico; prospettiva Ming | consultazione, fatti datati | accesso libero, **nessuna licenza esplicita** trovata · W; non incorporabile |
| V. Lieberman, *Strange Parallels*, vol. 1 (Cambridge University Press, 2003) | secondaria | Sud-est asiatico continentale c.800–1830 | alta | tesi comparativa | consultazione | stampa · I |
| Ma Huan, *Yingya shenglan*, trad. J. V. G. Mills (Hakluyt Society) | primaria in traduzione | spedizioni Ming, 1413–1433 | alta per i porti | resoconto esterno | consultazione | stampa · I |
| École française d'Extrême-Orient; ISEAS–Yusof Ishak Institute; Siam Society; Perpustakaan Nasional Republik Indonesia | istituzionale | — | alta | — | consultazione | — · I |

Nota: i sistemi a mandala (sovranità graduata e sovrapposta) sono il caso tipico di relazioni `influence`, `tributary` e `shared` su aree con confini `fuzzy`.

### 3.11 Asia centrale e Siberia

| Risorsa | Tipo | Copertura | Pertinenza 1444 | Limiti | Uso previsto | Licenza |
|---|---|---|---|---|---|---|
| UNESCO, *History of Civilizations of Central Asia*, vol. IV, a cura di M. S. Asimov e C. E. Bosworth (1998, due parti) | secondaria | 750–fine XV secolo | alta | non disponibile integralmente online | consultazione | proprietaria · W |
| *Cambridge History of Iran*, vol. 6 (1986) | secondaria | Timuridi, Safavidi | alta | — | consultazione | stampa · I |
| N. Di Cosmo, A. J. Frank e P. B. Golden (a cura di), *The Cambridge History of Inner Asia: The Chinggisid Age* (Cambridge University Press, 2009) | secondaria | XIII–XVIII secolo | alta | — | consultazione | stampa · I |
| J. Forsyth, *A History of the Peoples of Siberia* (Cambridge University Press, 1992) | secondaria | Siberia, dal XVI secolo soprattutto | bassa–media per il 1444 | centrato sull'età russa | consultazione | stampa · I |
| Institute of Oriental Manuscripts, Accademia russa delle scienze (San Pietroburgo); Istituto di studi orientali al-Biruni (Tashkent); Accademia mongola delle scienze | istituzionale | — | alta | in russo, uzbeko, mongolo | consultazione | — · I |

Nota: per la Siberia nel 1444 la maggior parte delle affermazioni riguarderà popoli e comunità con relazioni `inhabited`, `frequented` o `seasonal_use`, non entità sovrane.

### 3.12 Oceania

| Risorsa | Tipo | Copertura | Pertinenza 1444 | Limiti | Uso previsto | Licenza |
|---|---|---|---|---|---|---|
| Te Ara, The Encyclopedia of New Zealand | supporto, enciclopedia istituzionale | Aotearoa Nuova Zelanda | media | sintesi divulgativa | consultazione | testo CC BY-NC 3.0 NZ; immagini varie · W; non incorporabile |
| P. V. Kirch, *On the Road of the Winds* (University of California Press) | secondaria, archeologia | isole del Pacifico | alta | sintesi di un autore; edizione da indicare | consultazione | stampa · I |
| P. V. Kirch, *How Chiefs Became Kings* (University of California Press, 2010) | secondaria | Hawaiʻi | alta | tesi interpretativa | consultazione | stampa · I |
| AIATSIS, *Map of Indigenous Australia* (D. R. Horton, 1996) | supporto, mappa | Australia | bassa come prova storica | rappresenta gruppi linguistici e sociali, confini indicativi; nessun dato GIS | solo orientamento | © AIATSIS, nessuna riproduzione senza permesso · W; **non incorporabile** |
| Pacific Manuscripts Bureau (Australian National University) | primaria, archivio in microfilm | Pacifico, soprattutto XIX–XX secolo | bassa per il 1444 | condizioni di accesso per titolo, decise dai proprietari | consultazione | condizioni per titolo · W |
| AIATSIS; Museum of New Zealand Te Papa Tongarewa; Bishop Museum; University of the South Pacific | istituzionale | — | alta per le prospettive delle comunità | protocolli culturali | consultazione | — · I |

### 3.13 Regioni artiche

| Risorsa | Tipo | Copertura | Pertinenza 1444 | Limiti | Uso previsto | Licenza |
|---|---|---|---|---|---|---|
| *Handbook of North American Indians*, vol. 5, *Arctic*, a cura di D. Damas (Smithsonian Institution, 1984) | secondaria | Artico nordamericano e Groenlandia | media | datato | consultazione | stampa · I |
| Greenland National Museum and Archives (Nunatta Katersugaasivia Allagaateqarfialu) | istituzionale | Groenlandia | alta per gli insediamenti norreni e thule | — | consultazione | — · I |
| Istituzioni sámi: Sámi allaskuvla (Guovdageaidnu), Ájtte (Jokkmokk), Siida (Inari) | istituzionale | Sápmi | alta per le prospettive sámi | — | consultazione | — · I |
| Inuit Circumpolar Council | istituzionale, organizzazione | Artico inuit | bassa per la storia, alta per i nomi e i protocolli | — | consultazione | — · I |

Nota: la fine dell'insediamento norreno orientale in Groenlandia è collocata nel XV secolo, con datazione discussa; per il 1444 è un `reconstruction` con confidenza cronologica `low`.

### 3.14 Risorse trasversali

| Risorsa | Tipo | Pertinenza | Limiti | Licenza |
|---|---|---|---|---|
| Seshat Global History Databank | dataset | variabili di organizzazioni politiche per periodo | codifica orientata a confronti quantitativi; copertura irregolare | registro: CC BY-SA 4.0 (`pending_review`); pagina attuale: **CC BY-NC-SA**, commerciale vietato · R/W |
| Glottolog | dataset linguistico | lingue e famiglie, codici | coordinate moderne | CC BY 4.0 · W |
| WALS, World Atlas of Language Structures | dataset linguistico | strutture linguistiche | non storico | CC BY 4.0 (conferme secondarie) · W |
| D-PLACE | dataset etnografico | società e ambienti | dati etnografici di epoche diverse | CC BY-NC 4.0 (repository CLDF) · W; incompatibile con l'incorporazione |
| World Historical Gazetteer | gazetteer | luoghi storici | licenze per dataset; pagina delle licenze contraddittoria («CC BY 4.0 Non-Commercial») | `unknown` · R/W |
| OpenHistoricalMap | dataset cartografico | confini storici collaborativi | copertura irregolare, qualità variabile | CC0 con eccezioni · R |

---

## 4. Lacune dichiarate

- Nessuna opera di questo inventario è stata consultata nella Fase 5.1; l'inventario serve a pianificare la ricerca, non la sostituisce.
- Le risorse in lingue diverse dall'inglese, dal francese e dallo spagnolo sono individuate soprattutto come istituzioni; mancano titoli specifici in arabo, cinese, giapponese, coreano, persiano, russo, amarico, nahuatl, quechua, e vanno aggiunte da revisori con quelle competenze.
- Le tradizioni orali sono citate solo tramite metodo (Vansina) e istituzioni: le raccolte specifiche vanno individuate area per area.
- Le licenze marcate **W** derivano da estratti di ricerca: prima di ogni uso nel registro macchina vanno lette integralmente e riportate con citazione esatta (`license.evidence`).
