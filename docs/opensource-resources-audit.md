# Risorse open source: valutazione per le fondamenta (Fasi 1.1–1.4)

Data della valutazione: 26 ottobre 2026. Ambito: sola ricerca. Nessun codice,
dato o asset è stato importato nel gioco; nessuna integrazione è completata.

Metodo: ogni repository è stato clonato in una cartella temporanea (fuori dal
progetto) e sono stati letti i file di licenza, i README e i **dati reali**
(GeoJSON, YAML, sorgenti C++), misurando copertura e precisione con script.
Per OpenHistoricalMap è stato interrogato anche il database pubblico (Overpass)
alla data 1444-01-01. I dettagli dei comandi sono nella sezione 9.

Regole applicate, dal progetto (`docs/data-sources-and-licensing.md`):

- la licenza MIT del gioco non rende compatibile un dataset: un dato derivato
  resta soggetto alla licenza della sua fonte;
- una licenza ambigua equivale a «non approvata» finché una persona non la
  rivede (`license.status: pending_review`);
- i confini di uno Stato non sono le province di gioco; le unità amministrative
  moderne non sono proprietari storici; nessun dato viene attribuito al 1444
  senza fonte.

---

## 1. Riepilogo

| Repository | In una frase | Utile per le fondamenta? |
|---|---|---|
| aourednik/historical-basemaps | Poligoni mondiali per anno (1400 e 1492, non 1444), GPL-3.0, tutti a precisione «approssimata», senza fonti per elemento | Solo come confronto letto da una persona, mai importato |
| OpenHistoricalMap/data | Archivio fermo al 2021 con tracciati del 1850 e del 1884; nulla per il 1444 | No (il **database** OpenHistoricalMap invece sì, vedi sotto) |
| OpenVicProject/OpenVic-Simulation | Libreria C++20 MIT (~68 000 righe) che simula Victoria 2 e richiede i file del gioco commerciale; nessun dato | No per le Fasi 1.1–1.4; da studiare più avanti (percorsi, virgola fissa) |
| chronoatlas-org/chronoatlas | Atlante web MIT/CC0 con importazioni documentate di Cliopatria (CC BY 4.0), OpenHistoricalMap (CC0), CShapes (CC BY-NC-SA) | Sì, come **modello di provenienza** e come guida a Cliopatria; i dati vanno presi alla fonte |
| Pr1nted/Open-Doctrines | Gioco di strategia con licenza **non commerciale**, scenari 1914–1990 | No: codice e asset non riutilizzabili |

Due fonti emerse dall'analisi contano più dei cinque repository:

- **Cliopatria** (Seshat Global History Databank), CC BY 4.0: confini di tutto
  il mondo anno per anno; 129 entità hanno una riga valida nel 1444.
- **Database OpenHistoricalMap** (non il repository `data`): 122 confini di
  livello statale validi al 1º gennaio 1444, licenza da controllare **per ogni
  linea** (vedi §5).

---

## 2. Tabella comparativa

| | historical-basemaps | OHM/data | OpenVic-Simulation | chronoatlas | Open-Doctrines |
|---|---|---|---|---|---|
| Licenza del codice | GPL-3.0 (script ed esempi) | — | MIT | MIT | OpenDoctrines Non-Commercial 1.1 |
| Licenza dei dati | GPL-3.0 dichiarata sul repository; non dice se copre i GeoJSON; fonti a monte non documentate | «public domain … cc0, PDDL, etc.» | nessun dato incluso | CC0 per i dati propri; `data/imports/*` con la licenza di ogni fonte | stessa licenza non commerciale; dati di terzi elencati in `NOTICE.md` |
| Terze parti | librerie JS (d3, leaflet…) negli esempi | — | function2 (BSL-1.0), foonathan/memory (Zlib), plf_colony (Zlib), spdlog, type_safe, ordered-map, xoshiro, sigslot (MIT) | Cliopatria CC BY 4.0, CShapes 2.0 CC BY-NC-SA 4.0, OHM CC0, Natural Earth PD; MapLibre BSD-3 | Natural Earth, USGS, NGA (PD), World Bank CC BY 4.0, bandiere CC BY-SA |
| Formato | GeoJSON WGS84, un file per anno | GeoJSON + Shapefile + scansioni georiferite | C++20, CMake ≥ 3.28, Python per la generazione di codice | YAML + GeoJSON + JSON Schema; TypeScript | `.odmap`, JSON, C++ |
| Dati per il 1444 | no: 1400 e 1492 | no | no (Victoria 2 parte dal 1836) | sì, tramite Cliopatria (riga 1440–1449 per molte entità) | no |
| Precisione | 1400: 233 elementi, BORDERPRECISION = 1 (approssimata) per tutti, un vertice ogni ~28 km; 1492: 1946 elementi, ~16 km | da carte del 1850 | — | Cliopatria semplificata a 0,005°; Ducato di Milano 1440–49: 53 vertici, uno ogni ~24 km | — |
| Poligoni territoriali | sì | sì (1850) | no | sì | non separabili |
| Informazioni sulle nazioni | nome, potenza dominante, «parte di» | nomi | modelli di Paese, non dati storici | nomi nel tempo, Wikidata, Wikipedia, ID Seshat | scenari moderni |
| Compatibilità con AETERNUM | lettura come confronto | — | stesso standard C++20, ma dipendenze pesanti e dati Victoria 2 | dati GeoJSON leggibili con il nostro importatore; codice web non riutilizzabile | nessuna |
| Costo di integrazione | basso tecnico, alto legale | — | alto | medio (Cliopatria) | — |
| Documentazione | buona, dichiara limiti e «lavoro in corso» | minima | buona per il codice | ottima: manifest, decisioni, checksum | ottima, ma la licenza la rende irrilevante |
| Ultimo commit visto | 2026-09-15 | 2021-02-17 | 2026-10-15 | 2026-09-29 | 2026-10-24 |

---

## 3. Analisi per repository

### 3.1 aourednik/historical-basemaps

- **Licenza:** file `LICENSE` GPL-3.0. Il README non dice se copre i GeoJSON e
  dichiara che le mappe sono state «collected, adapted and converted from
  diverse sources, sometimes only available through the wayback machine»
  (fonti senza diritti documentati). Il registro di AETERNUM lo ha già come
  `historical_basemaps_ourednik`, `pending_review`.
- **Dati misurati:** `world_1400.geojson` 233 elementi, 28 872 vertici,
  BORDERPRECISION = 1 per tutti i 233; `world_1492.geojson` 1946 elementi,
  1945 su 1946 con precisione 1. Proprietà: `NAME`, `ABBREVN`, `SUBJECTO`,
  `PARTOF` (più `wikipedia` nel 1492). Nessuna fonte per elemento; alcuni
  elementi senza nome.
- **Italia nel 1400:** presenti Venezia, Stato della Chiesa, Sicilia, Sacro
  Romano Impero, Sardegna, Corsica; assenti Milano, Firenze, Napoli, Savoia,
  Genova.
- **Limiti dichiarati:** «work in progress: verify the maps by comparison to
  other sources»; spostamenti fino a 20 km in alcuni file (`CONTRIBUTING.md`).
- **Giudizio:** copyleft, nessun file del 1444, nessuna fonte per confine e
  precisione da scala mondiale. Anche chronoatlas l'ha scartato per lo stesso
  motivo («GPL applied to data is legally unclear»).

### 3.2 OpenHistoricalMap/data

- **Contenuto reale:** 160 file: serie Mitchell del 1850 (Impero austriaco,
  Francia, Stati italiani, Persia, Prussia, Spagna, Turchia) e cessioni Cherokee
  del 1884. Nessun dato prima del 1850. Ultimo commit 17 febbraio 2021.
- **Licenza:** `License.md` dice «Everything here is public domain»; il README
  della serie aggiunge «cc0, PDDL, etc.», cioè non sceglie uno strumento
  giuridico preciso.
- **Giudizio:** irrilevante per il 1444. Da non confondere con il database
  OpenHistoricalMap (§5), che è la parte utile.

### 3.3 OpenVicProject/OpenVic-Simulation

- **Licenza:** MIT per il codice (`LICENSE.md`); `COPYRIGHT` in formato Debian
  elenca le dipendenze, tutte permissive (MIT, Zlib, BSL-1.0).
- **Contenuto:** ~68 000 righe C++20 (`.clang-format`: `Standard: c++20`):
  mappa, popolazione, economia, politica, militare, diplomazia, ricerca,
  percorsi A*, numeri a virgola fissa 48.16, orologio della simulazione,
  architettura ECS.
- **Dati:** nessuno. `Dataloader.hpp` cerca un'installazione di **Victoria 2**
  (Steam, registro di Windows): le regole e la mappa vengono dai file del gioco
  commerciale di Paradox. Nessun dato storico del 1444.
- **Costi:** CMake ≥ 3.28 (noi 3.24), Python per generare codice, sottomoduli
  (openvic-dataloader, lexy-vdf), fmt, foonathan/memory; un modello di dati
  diverso dal nostro.
- **Giudizio:** non serve alle fondamenta. Per le Fasi 4 e 5 (movimento,
  guerra) è una lettura utile: si può studiare l'A* sul grafo delle province;
  copiare codice MIT è lecito con l'avviso di copyright, ma conviene scrivere il
  nostro sul grafo di adiacenze esistente.

### 3.4 chronoatlas-org/chronoatlas

- **Licenze:** codice MIT; dati propri CC0 (`data/LICENSE`); ogni cartella
  `data/imports/<fonte>/` ha la licenza della propria fonte e un manifest con
  URL, commit, SHA-256 e ogni decisione di interpretazione.
- **Importazioni presenti:** Cliopatria (13 588 file, CC BY 4.0), CShapes 2.0
  (899 file, **CC BY-NC-SA 4.0**), OpenHistoricalMap (172 file, CC0), Natural
  Earth.
- **Modello dei dati:** fonti, entità, forme, *assertions* (chi controllava,
  chi era sovrano, chi rivendicava, quando, secondo quale fonte), copertura
  («nessuno Stato» distinto da «nessun dato»). È molto vicino al modello di
  AETERNUM (sovranità, controllo, pretese, confidenza) e alle sue regole.
- **Cliopatria al 1444 (dall'importazione di chronoatlas):** 129 entità con una
  riga valida. Esempi italiani: Ducato di Milano, Repubblica di Firenze,
  Repubblica di Venezia, Genova, Stato della Chiesa, Regno di Napoli, Contea di
  Savoia, Patriarcato di Aquileia. Precisione misurata: 18–173 vertici per
  Stato, un vertice ogni 15–31 km.
- **Righe da far verificare a una persona** (non giudicate qui, solo segnalate):
  «Serbian Empire» 1429–1449 (nome abituale nel 1444: Despotato di Serbia);
  «Principality of Vladimir-Suzdal» 1422–1462; «Holy Roman Empire Minor States»
  (insieme di Stati minori, non un'entità); case dinastiche trattate come Stati
  («House of Habsburg», «House of Valois-Anjou», «House of Bourbon», «House of
  Ascania»).
- **Giudizio:** il codice (TypeScript, web) non serve; il modello di provenienza
  e la documentazione delle importazioni sono un ottimo riferimento. I dati
  Cliopatria vanno presi **alla fonte** (Seshat), non dalla copia già
  semplificata e ritagliata di chronoatlas. I file CShapes **non vanno mai
  copiati**.

### 3.5 Pr1nted/Open-Doctrines

- **Licenza:** «OpenDoctrines Non-Commercial License 1.1». Vieta
  «incorporating the Software, or any part of it, into a product or service
  that is offered commercially»; «Software» include sorgenti e asset. È
  *source-available*, non open source.
- **Contenuto:** scenari 1914, 1918, 1936, 1939, 1945, 1962, 1984, 1990 e
  Marte; nessun 1444.
- **Giudizio:** da evitare per codice e asset. Il suo `NOTICE.md` generato da
  uno script con un controllo delle licenze nei test è un'idea che AETERNUM
  applica già (`aeternum_validate --credits`).

---

## 4. Cliopatria (fonte a monte)

- **Repository:** `Seshat-Global-History-Databank/cliopatria`, commit
  `5f43337` (3 ottobre 2026); un solo file `cliopatria.geojson.zip` (~44 MB),
  ~14 000 righe, campi `Name`, `FromYear`, `ToYear`, `Area`, `Type`,
  `Wikipedia`, `Wikidata`, `SeshatID`; più 508 immagini delle mappe originali.
- **Licenza:** `LICENSE.md`: CC BY 4.0, attribuzione e indicazione delle
  modifiche; nessun share-alike, nessun divieto commerciale.
- **Origine dei confini** (articolo *Scientific Data* 2025, PMC11822181):
  ridisegnati a mano nel 2014 da A. Tollefson su una base digitale comune,
  consultando atlanti generali (Penguin/Kinder & Hilgemann, Shepherd,
  Haywood/Cassell, Times Atlas) e fonti regionali; poi convertiti in poligoni.
  Risoluzione delle immagini ~40 km² all'equatore; poligoni levigati a 0,07°.
- **Limiti dichiarati:** solo entità di almeno 5000 km² e 50 anni; confini
  «necessarily approximate»; nessuna codifica dell'incertezza né delle
  dispute; poligoni non allineati alle coste; nessuna fonte per singolo
  confine; non distingue controllo e sovranità.
- **Rischio legale residuo:** i confini sono un'interpretazione di atlanti
  protetti da copyright. L'articolo non tratta la licenza del materiale di
  partenza né delle 508 immagini. La licenza CC BY 4.0 del dataset è chiara;
  il rischio che un atlante di partenza rivendichi diritti sulla forma dei
  confini è basso ma non nullo e va annotato nel registro.
- **Relazione col registro:** AETERNUM ha già `seshat_global_history_databank`
  (CC BY-SA 4.0, variabili codificate). **Cliopatria ha una licenza diversa
  (CC BY 4.0) e va registrata come fonte separata.**

## 5. Database OpenHistoricalMap al 1444

Interrogazione Overpass (`overpass-api.openhistoricalmap.org`), relazioni
`boundary=administrative`, `admin_level=2`, valide il 1444-01-01:

- **122 relazioni.** Presenti, tra le altre: Regno di Portogallo, Corona di
  Castiglia, Corona d'Aragona, Emirato di Granada, Regno di Francia, Regno
  d'Inghilterra, Scozia, Sacro Romano Impero, Stato della Chiesa, Repubblica di
  Venezia, Regno di Sicilia, San Marino, Ungheria, Stato dell'Ordine Teutonico,
  Novgorod, Mosca, Tver, Impero romano d'Oriente, Impero ottomano, Mamelucchi,
  Ming, Joseon, Vijayanagara, Impero inca e i suoi *suyu*, Triplice Alleanza e
  città del Messico centrale, molte entità maya.
- **Assenti** al 1444, tra le altre: Ducato di Milano, Repubblica di Firenze,
  Regno di Polonia, Granducato di Lituania, Stati borgognoni, Timuridi.
- **Fonti:** 23 relazioni su 122 hanno un tag di fonte; molte riportano
  `start_event`, `end_event` e `wikidata`.
- **Licenze, controllate linea per linea:** nessuna relazione ha un tag
  `license`, ma delle 3575 linee che le compongono:
  - **613 hanno una licenza propria:** 467 CC BY 4.0 dal Centro de Descargas
    del CNIG spagnolo, 60 CC BY 4.0 da carte Ordnance Survey dell'Irlanda
    (anni 1840), 23 CC BY 4.0 da Kartverket («Administrative units
    municipalities», Norvegia), 21 CC BY «Reproduced with the permission of the
    National Library of Scotland», 5 CC BY 4.0 dal portale geodetico sloveno,
    37 CC0 (36 «Natural Earth Data & personal tracing», 1 con fonte ISTAT,
    che pubblica i confini con CC BY 4.0: il tag CC0 di quella linea è da
    verificare);
  - **44 sono coste** (`natural=coastline`), che secondo la pagina del
    copyright di OHM sono «© OpenStreetMap contributors, CC BY-SA 2.0».
- **Conseguenze:**
  1. Le linee di fonte Kartverket (comuni norvegesi) e, con ogni
     probabilità, CNIG e portale sloveno (non aperti: da confermare) sono
     confini **amministrativi moderni** riusati come confini storici: per le
     regole di AETERNUM vanno marcate come tali e non accettate come confini
     del 1444.
  2. Un'estrazione deve filtrare le licenze **per linea**, non solo per
     relazione: chronoatlas controlla il tag sugli elementi importati, ma una
     relazione senza tag può contenere linee CC BY o CC BY-SA.
  3. Le coste CC BY-SA vanno escluse: le coste di AETERNUM vengono già da
     Natural Earth.

---

## 6. Componenti raccomandati e sconsigliati

### Raccomandati

| Componente | Uso | Condizioni |
|---|---|---|
| **Cliopatria** (alla fonte, versione e commit fissati) | Riferimento dei confini politici del 1444 per le entità sopra 5000 km²; confronto con l'attribuzione delle province in `data/history/1444`; Wikidata e Wikipedia per entità | CC BY 4.0: attribuzione, link alla licenza, elenco delle modifiche; nuova voce nel registro; ogni attribuzione di una provincia resta una decisione registrata con fonte e confidenza, Cliopatria è una fonte, non la verità |
| **Database OpenHistoricalMap**, estratto datato | Secondo parere sui confini del 1444 dove esiste; date di inizio e fine con eventi | solo linee CC0, linea per linea; escluse le coste OSM; linee di fonte amministrativa moderna marcate e non usate come confini storici; voce `openhistoricalmap` già nel registro |
| **Modello di provenienza di chronoatlas** (idee, non file) | Manifest di importazione con URL, commit, SHA-256 e decisioni; copertura che distingue «nessuno Stato» da «nessun dato»; tabelle di corrispondenza tra entità scritte a mano e riviste | nessuna copia di codice necessaria; se si copiano schemi, MIT con avviso |
| **Wikidata** (già nel registro, CC0) | Identificatori stabili delle entità per collegare Cliopatria, OHM e il nostro dataset | mai la corrispondenza automatica per ID: Cliopatria ha ID sbagliati in alcuni periodi (documentato da chronoatlas) |

### Sconsigliati

| Componente | Motivo |
|---|---|
| historical-basemaps (dati) | GPL-3.0 su dati, fonti a monte non documentate, niente 1444, precisione «approssimata» ovunque. Al massimo un confronto visivo fatto da una persona, mai un file nel repository |
| CShapes 2.0 (dentro chronoatlas) | **CC BY-NC-SA 4.0**: non commerciale e share-alike; inoltre copre il 1886–2019 |
| Open-Doctrines (codice, mappe, bandiere, audio) | licenza non commerciale su tutto il «Software», asset compresi |
| OpenHistoricalMap/data (repository) | nessun dato prima del 1850 |
| OpenVic-Simulation come dipendenza | richiede i dati di Victoria 2, dipendenze e modello diversi dai nostri; nessun beneficio per le fondamenta |
| Copia di Cliopatria fatta da chronoatlas | già semplificata (0,005°) e ritagliata; meglio la fonte con commit e hash propri |
| Linee OHM con licenza CC BY / CC BY-SA o di origine amministrativa moderna | condizioni diverse dal CC0 e, per le seconde, non sono confini storici |

---

## 7. Rischi

### Legali

1. **Copyleft sui dati** (historical-basemaps): integrare anche una parte
   obbligherebbe a distribuire con GPL; applicata ai dati la GPL è di
   interpretazione incerta. Esclusa.
2. **Non commerciale** (CShapes, Open-Doctrines): incompatibile con qualsiasi
   distribuzione commerciale futura di AETERNUM. Escluse.
3. **Licenze miste in OHM:** CC0 per relazione ma CC BY / CC BY-SA per alcune
   linee. Serve un filtro per linea e un registro di ciò che è stato escluso.
4. **Cliopatria da atlanti protetti:** la licenza del dataset è CC BY 4.0, ma
   i confini interpretano atlanti commerciali. Rischio basso; va scritto nelle
   `conditions` della voce di registro e rivisto da una persona.
5. **Attribuzione CC BY 4.0:** ogni distribuzione che contiene dati derivati da
   Cliopatria deve mostrare l'attribuzione e le modifiche. AETERNUM ha già il
   meccanismo (`aeternum_validate --credits`).

### Tecnici e storici

1. **Precisione:** un vertice ogni 15–31 km (Cliopatria) o ~28 km
   (historical-basemaps 1400) contro province AETERNUM di qualche migliaio di
   km². Servono come riferimento politico, non per ritagliare province.
2. **Soglia di 5000 km² di Cliopatria:** le 41 nazioni AETERNUM senza
   territorio (Saluzzo, Rimini, Bologna, Trento, Piombino, Liegi…) sono quasi
   tutte sotto la soglia: Cliopatria non risolverà quel problema.
3. **Stati e province:** un confine di Stato non definisce le province. La
   procedura corretta è assegnare le province esistenti (o dividerle) e
   registrare da quale fonte viene ogni attribuzione.
4. **Righe dubbie in Cliopatria** (§3.4) e **confini moderni in OHM** (§5):
   tutto ciò che arriva da queste fonti entra come `draft` con confidenza
   dichiarata.
5. **Coste non allineate:** i poligoni Cliopatria non coincidono con Natural
   Earth; il confronto va fatto per provincia (per esempio quota d'area), non
   sostituendo geometrie.

---

## 8. Piano d'integrazione per priorità (Fase 1.2A)

Ogni passo richiede la conferma del responsabile; nulla di questo è stato fatto.

1. **Registro delle fonti:** aggiungere `cliopatria` (CC BY 4.0, versione,
   commit, SHA-256 dello zip, testo di attribuzione, rischio degli atlanti di
   partenza nelle `conditions`), `pending_review`. Aggiornare la voce
   `openhistoricalmap` con la regola «licenza per linea, coste escluse» e le
   cifre di §5.
2. **Scaricamento verificato fuori dal repository** (come Natural Earth:
   `data/reference/raw/`, ignorato da git), con manifest e hash.
3. **Strumento di confronto in sola lettura** (nuovo comando, per esempio
   `aeternum_history compare-reference`): per ogni provincia, quale entità
   Cliopatria e quale relazione OHM ne coprono la maggior parte al 1444, e se
   coincide con l'attribuzione attuale. Uscita: rapporto Markdown/JSON in
   `data/history/1444/reports/`. Nessun dato di gioco cambia.
4. **Tabella di corrispondenza scritta a mano e rivista** tra entità AETERNUM,
   Cliopatria e OHM (con Wikidata come aiuto, mai come regola automatica).
5. **Revisione umana delle differenze**, a partire dall'Italia pilota: ogni
   correzione dell'attribuzione è una modifica del dataset storico con fonte,
   confidenza e autore `person:`/`github:`.
6. **Livello di riferimento nell'editor** (tasto già esistente per i
   riferimenti): mostrare i contorni Cliopatria/OHM sopra le province durante
   il ridisegno dei confini, senza copiarli.
7. **Più avanti (Fasi 4–5):** studiare l'A* e la virgola fissa di OpenVic come
   riferimento di progettazione.

---

## 9. Fonti e prove

Repository clonati (`git clone --depth 1 --filter=blob:none`), commit esaminati:

| Repository | Commit | File letti |
|---|---|---|
| aourednik/historical-basemaps | `da7a4b7` (2026-09-15) | `LICENSE`, `README.md`, `CONTRIBUTING.md`, `geojson/world_1400.geojson`, `geojson/world_1492.geojson` |
| OpenHistoricalMap/data | `7e6f23d` (2021-02-17) | `README.md`, `1850 Mitchell series/License.md`, `1850 Mitchell series/README.md`, elenco dei file |
| OpenVicProject/OpenVic-Simulation | `8d7ac71` (2026-10-15) | `LICENSE.md`, `COPYRIGHT`, `README.md`, `CMakeLists.txt`, `.gitmodules`, `.clang-format`, `dataloader/Dataloader.hpp`, `misc/SimulationClock.hpp`, `core/object/FixedPoint.hpp`, `pathfinding/*` |
| chronoatlas-org/chronoatlas | `4df9d52` (2026-09-29) | `LICENSE`, `README.md`, `CREDITS.md`, `data/LICENSE`, `data/README.md`, `data/imports/*/LICENSE.md` e `README.md`, `data/imports/cliopatria/manifest.json`, `assertions.yaml`, otto forme italiane del 1440–1449 |
| Pr1nted/Open-Doctrines | `58c7400` (2026-10-24) | `LICENSE`, `NOTICE.md`, `README.md`, `CLA.md`, `data/licenses/FLAGS.md`, elenco degli scenari |
| Seshat-Global-History-Databank/cliopatria | `5f43337` (2026-10-03) | `LICENSE.md`, `README.md`, elenco dei file |

Pagine web:

- Bennett J. S. et al., «Cliopatria: A geospatial database of world-wide
  political entities from 3400BCE to 2024CE», *Scientific Data* (2025),
  <https://pmc.ncbi.nlm.nih.gov/articles/PMC11822181/> (consultato il 2026-10-26).
- OpenHistoricalMap, Copyright and License,
  <https://www.openhistoricalmap.org/copyright> (consultato il 2026-10-26).

Interrogazioni Overpass (2026-10-26) su
`https://overpass-api.openhistoricalmap.org/api/interpreter`:

```
rel["boundary"="administrative"]["admin_level"="2"]["start_date"]
  (if: t["start_date"] <= "1444-01-01" && (!is_tag("end_date") || t["end_date"] > "1444-01-01"));
```

seguita dal conteggio delle linee membro, di quelle con `natural=coastline` e
di quelle con `license=*`. Il confronto delle date è testuale (formato ISO), con
il limite che una data di solo anno («1444») viene trattata come precedente al
1444-01-01.

Limiti di questa valutazione:

- lo zip completo di Cliopatria non è stato scaricato: le misure di precisione
  vengono dalla copia di chronoatlas (già semplificata a 0,005°), quindi la
  fonte a monte non è più dettagliata di 0,07°, come dichiarato dagli autori;
- le 508 immagini originali di Cliopatria non sono state aperte;
- nessuna verifica storica delle singole righe: le segnalazioni del §3.4 sono
  da sottoporre a una persona;
- questa non è una consulenza legale: le licenze sono state lette e citate, la
  decisione finale spetta al responsabile del progetto.

---

## 10. Raccomandazione per la Fase 1.2A

**Usare:**

1. **Cliopatria** come riferimento principale dei confini politici del 1444,
   presa dalla fonte con versione e hash fissati e attribuzione CC BY 4.0,
   solo per **confrontare** l'attribuzione delle province, mai per
   sostituirla o per ritagliare geometrie.
2. **Database OpenHistoricalMap** come secondo parere, solo linee CC0, coste
   escluse, linee di origine amministrativa moderna marcate e non usate.
3. **chronoatlas** come modello per manifest d'importazione, tabelle di
   corrispondenza riviste e distinzione tra «nessuno Stato» e «nessun dato».

**Evitare:**

1. historical-basemaps nei dati del gioco (GPL-3.0, fonti non documentate).
2. CShapes 2.0 e qualsiasi file sotto `data/imports/cshapes-2-0/` di chronoatlas
   (non commerciale, share-alike).
3. Open-Doctrines per codice e asset (non commerciale).
4. OpenHistoricalMap/data (nessun dato prima del 1850) e OpenVic-Simulation
   come dipendenza (richiede Victoria 2, non serve alle fondamenta).

Nessuna di queste risorse risolve da sola i problemi principali delle
fondamenta: i confini delle province restano moderni, le 41 nazioni piccole
restano senza territorio e nessun dato è verificato da una persona. Danno però
un riferimento con licenza chiara per individuare in modo sistematico le
attribuzioni da rivedere.
