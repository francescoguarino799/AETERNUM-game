# AETERNUM — Fase 4.6: date iniziali e catalogo degli scenari storici

Priorità 4, sesta microfase. Data: 14 dicembre 2026. Formato dei salvataggi: **36, invariato**. Schema dei manifesti:
**1** (solo campi facoltativi aggiunti).

## A. Verdetto

**Completata con riserve.**

Cosa funziona:
- un catalogo unico (`world::ScenarioCatalog`) costruito sui manifesti della 4.5: id stabili, ricerca per id, nome e
  data, ordinamento per data reale e per nome, filtri per periodo e tipo, ricerca per testo. Per elencare legge solo i
  manifesti (circa 1 ms per tre scenari) e apre i dati di uno scenario solo quando se ne apre la scheda;
- tre stati separati e mai confusi: tecnico (caricabile, non caricabile, incompleto, non supportato), storico
  (verificato … non verificato), giocabilità (disponibile … non disponibile);
- `demo_1444` resta riconoscibile come dimostrativo: tipo `demo`, «sperimentale», escluso dal filtro «storici»;
- una nuova data storica giocabile: **Italia, 1º gennaio 1492** (`italia_1492`), 19 Stati e 50 province, costruita
  dalla pipeline storica esistente con fonti citate fatto per fatto; passa il lettore e il validatore della 4.5 con
  0 errori e 0 avvisi, parte, gira, si salva e si ricarica con lo stesso risultato;
- la pagina «Scenari» del gioco (renderer nativo) con elenco, ricerca, ordinamento, filtri e scheda di dettaglio; la
  scelta conserva id, data d'inizio, versione dei dati e impronta del contenuto come contesto per la 4.7;
- `world_1444` e `demo_1444` danno le stesse checksum della 4.5;
- CI e Release passano per intero (sezione K).

Le riserve, in dettaglio nella sezione L:
1. Lo scenario nuovo è **regionale**: copre la penisola italiana e le isole, non il mondo. Un mondo intero al 1492 o al
   1815 con dati affidabili non era realizzabile in questa fase senza inventare (sezione B).
2. Nulla è stato rivisto da una persona: lo stato storico di tutti gli scenari è «bozza» o «non verificato».
3. Il 1º gennaio è una data convenzionale: nessun evento la segna.
4. Il governatore sforzesco di Genova non è identificato; le signorie minori non sono distinte.
5. Eserciti, tesori ed eredi vengono dalle regole del motore (dati AETERNUM), non dalla storia.

## B. Audit dei dati storici e delle date candidate

### B.1 Che cosa c'era

- Un solo dataset storico (`data/history/1444`), mondiale, con entità, governanti (istantanea Wikidata), relazioni,
  regole territoriali e citazioni; la pipeline Node (`scripts/history/`) e il costruttore C++ (`aeternum_history
  build`) erano legati al 1444 (cartella, data, etichette, nome del file dei titoli).
- Il censimento delle province (`data/world/provinces`) è unico per tutte le date: i confini storici si esprimono con
  le regole territoriali del dataset, non con una nuova mappa.
- Il validatore storico richiedeva una regola territoriale per ogni provincia del mondo: un dataset parziale non poteva
  esistere.
- Testi del gioco con «1444» scritto nel codice (dinastie, corte, economia, stemmi, identità del sovrano, scheda dello
  Stato, suggerimento della schermata iniziale).

### B.2 Valutazione delle date candidate

Nessun punteggio numerico. Valutazione qualitativa: solo la riga «1492 (Italia)» è stata verificata leggendo le fonti;
le altre righe stimano il lavoro necessario rispetto ai dati di questo progetto, senza una ricerca completa delle fonti.

| Data | Fonti disponibili | Cosa servirebbe di nuovo | Rischio di inventare | Decisione |
|---|---|---|---|---|
| 1492 (Italia) | Voci di Wikipedia inglese per ognuno dei 19 Stati e dei loro capi, lette il 14/12/2026; Wikidata per i governanti | catalogo di 19 entità, 14 governanti, regole territoriali per 50 province | basso per capi e confini principali; alto per signorie minori (dichiarate come lacuna) | **realizzata** |
| 1492 (mondo) | come sopra per l'Europa; molto meno per Africa, Asia interna, Americhe | un catalogo mondiale nuovo (centinaia di entità) | alto fuori dall'Europa | rinviata |
| 1618 | buone per l'Europa (inizio della guerra dei Trent'anni) | catalogo nuovo; i confini dell'Impero richiedono centinaia di entità minori | alto nell'Impero | rinviata |
| 1648 | buone (paci di Vestfalia) | come 1618; i trattati andrebbero letti clausola per clausola | medio-alto | rinviata |
| 1700 | buone per l'Europa, meno per gli imperi extraeuropei | catalogo nuovo; colonie e compagnie commerciali | alto | rinviata |
| 1815 | molto buone (Congresso di Vienna) | catalogo nuovo mondiale; colonie e Stati extraeuropei; sistema di relazioni del Concerto europeo | medio in Europa, alto altrove | rinviata |

Scelta: una data sola, regionale e documentata, invece di una data mondiale con dati riempiti. La pipeline è ora
parametrizzata per dataset (sezione C), quindi le date rinviate richiedono dati, non codice.

## C. Architettura

Nessun secondo sistema di manifesti, nessun secondo lettore, nessun secondo validatore.

- **Catalogo** (`src/world/scenario.hpp/.cpp`): `ScenarioCatalog::scan(root)` legge i `scenario.json` di
  `data/campaigns/*`; `technical_from_manifest` controlla schema, errori del manifesto, moduli obbligatori e presenza
  dei file dei moduli, senza aprirli. `validate_entry` (all'apertura della scheda) chiama `load_scenario` e
  `validate_scenario` della 4.5. `select_scenario` consegna la scelta (`ScenarioSelection`).
- **Interfaccia** (`src/app/save_ui.cpp`, pagina «Scenari»): elenco a sinistra, scheda a destra, barra con ricerca,
  ordinamento, periodo e filtro; pulsante «Scegli la nazione» attivo solo se `select_scenario` riesce. La scelta apre
  la schermata d'inizio esistente sullo scenario scelto; la selezione della nazione resta quella attuale (4.7).
- **Contesto per la 4.7**: `Application::scenario_selection_` (id, data, versione dei dati, impronta). Se il contenuto
  cambia dopo la scelta, `load_campaign_data` rifiuta di avviarlo e chiede di riaprire il catalogo.
- **Pipeline storica**: `scripts/history/datasets.js` descrive i dataset (`1444`, `italia_1492`); `run.js`,
  `wikidata_rulers.js`, `wikidata_merge.js` e `check_history_sources.ps1` prendono il dataset come parametro. Un
  dataset `"coverage": "regional"` richiede regole territoriali solo per le sue sottoregioni del censimento
  (`hist::dataset_provinces`). Rigenerare il 1444 dà file identici byte per byte; `aeternum_history build --check` sul
  1444 dà «same» per tutti i 12 file.
- **Testi «1444»**: sostituiti con l'anno d'inizio della campagna in 12 punti. Resta «clima di oggi, non del 1444» in
  `province_view.cpp`, da correggere quando il clima dipenderà dalla data.

## D. Metadati

Campi facoltativi aggiunti al manifesto (schema 1 invariato): `kind`, `subtitle`, `summary`, `region`, `coverage`,
`date_precision`, `historical_status`, `sources`, `counts`. Tabella completa in `docs/campaigns.md`. Valori
sconosciuti sono errori; numeri dichiarati diversi dai dati sono avvisi, mai correzioni; «verified» senza revisione
registrata è segnalato e trattato come non verificato.

| Scenario | Tipo | Stato storico | Data | Regione | Stati | Province |
|---|---|---|---|---|---|---|
| `world_1444` | storico | bozza | 1º gennaio 1444 | Mondo intero | 300 | 2934 |
| `demo_1444` | dimostrativo | non verificato | 1º gennaio 1444 | Penisola italiana (regione pilota) | 13 | 46 |
| `italia_1492` | storico | bozza | 1º gennaio 1492 | Penisola italiana e isole | 19 | 50 |

## E. Lo scenario `italia_1492`

Fonti: 34 voci di Wikipedia inglese (estratti letti il 14/12/2026, elencati in
`data/history/italia_1492/citations.json`; controllo `check_history_sources.ps1 -Dataset italia_1492`: 264 titoli, 264
trovati, 0 mancanti) e l'istantanea Wikidata del 14/12/2026 (14 persone, 19 entità).

- **Stati (19)**: Savoia, Saluzzo (senza province proprie nel censimento), Monferrato, Milano, Genova, Mantova,
  Venezia, Ferrara (ducato dal 1471), Lucca, Firenze, Siena, Stato della Chiesa, Urbino, Bologna (senza province
  proprie), Napoli, Sicilia, Sardegna, San Marino, Monaco.
- **Governanti (14 persone, 15 Stati)**: tra gli altri Innocenzo VIII, Lorenzo de' Medici (di fatto), Gian Galeazzo
  Maria Sforza, Agostino Barbarigo, Ercole I d'Este, Ferdinando I di Napoli, Ferdinando II d'Aragona (Sicilia e
  Sardegna). Wikidata: 7 confermati, 8 senza carica che li leghi all'entità, 0 conflitti. Bonifacio III di Monferrato:
  nascita 1426 secondo Wikipedia, 1424 secondo Wikidata (annotato).
- **Senza capo individuale**: Lucca, Siena, San Marino (governi collegiali); Genova (governatore ducale per gli Sforza,
  non identificato). Nessun nome inventato.
- **Relazioni**: solo l'unione personale Sicilia–Sardegna (dal 1479). Signorie: Genova sotto Milano, Urbino e Bologna
  sotto lo Stato della Chiesa. Nessuna alleanza copiata dal 1444.
- **Territorio**: 20 regole; Corsica a Genova (affidabilità media, Banco di San Giorgio), Romagna allo Stato della
  Chiesa (bassa, vicariati), Malta alla Sicilia.
- **Lacuna dichiarata**: `signorie_minori_1492`.
- **Provenienza**: 155 attribuzioni esplicite su 196 valori (`aeternum_validate`), 0 riviste da una persona.
- **Dati non storici**: eserciti, tesori, eredi e caratteristiche dei personaggi vengono dalle regole del motore come
  nel 1444; il manifesto lo dichiara.
- **Eventi datati**: 15 programmati (morti e fine dei regni documentati: Lorenzo l'8 aprile 1492, Innocenzo VIII il
  25 luglio 1492, …).

## F. Interfaccia

Pagina «Scenari» del menu principale, renderer nativo, Source Sans 3 e IM FELL English, palette #18251F, #26364A,
#A58A58, #D8C9A8, #292725. Provata nel gioco reale con `artifacts/phase-4.6/scripts/s46_catalog.txt` (1920×1080,
uscita 0, 0 errori), comando di script `catalog` per ricerca, ordinamento, periodo, filtro, selezione e verifiche.
Schermate in `artifacts/phase-4.6/screens`: catalogo, ricerca vuota, scheda demo, scheda Italia 1492, schermata
d'inizio su Italia 1492.

Tempi misurati nel gioco: scansione 0,7–1,7 ms; apertura della scheda world 89 ms, demo 1,9 ms, Italia 6,0 ms.

Sessione reale: scelta di Italia 1492, inizio con Venezia, 30 giorni, salvataggio `s46_italia_d30` (cartella
temporanea), altri 30 giorni, caricamento, 30 giorni.

## G. Campagne reali (CLI)

| Esecuzione | Build | Risultato |
|---|---|---|
| `italia_1492`, seme 1492, 60 giorni, invarianti, andata e ritorno al giorno 30 | CI | checksum al salvataggio 9ca5397ac95e1246 prima e dopo; 0 violazioni; finale 034e64b2c053c676 = esecuzione senza salvataggio |
| stessa | Release | checksum al salvataggio 9ca5397ac95e1246 prima e dopo; 2 mesi di invarianti, 0 violazioni; finale 034e64b2c053c676, uguale all'esecuzione senza salvataggio e alla CI |
| `italia_1492`, seme 7, 60 giorni | CI | 9158236740449d26 (seme diverso, risultato diverso) |

## H. Validazione

| Scenario | Errori | Avvisi | Informazioni |
|---|---|---|---|
| `world_1444` | 0 | 4 (le quattro capitali della 4.5) | 11 |
| `demo_1444` | 0 | 0 | 9 |
| `italia_1492` | 0 | 0 | 14 |

`aeternum_validate`: 0 errori, 1 avviso (licenza share-alike di `flags_repository`, già presente).

## I. Determinismo e compatibilità delle checksum

| Scenario | Giorno 0 | Giorno 1 | Giorno 30 | Giorno 365 |
|---|---|---|---|---|
| `world_1444` (baseline 4.5) | d5b24f7e4a9fe56a | 9a530d9265590f75 | efdfc5e8af20cb39 | d78e97f8dc4c033c |
| `world_1444` (4.6, Release) | d5b24f7e4a9fe56a | 9a530d9265590f75 | efdfc5e8af20cb39 | d78e97f8dc4c033c |
| `demo_1444` (baseline 4.5) | 4b31d1f10b5b4d7d | 699544a1ba8590e3 | 4a4d79aeb7a23a9d | eef664286291dbe4 |
| `demo_1444` (4.6, Release) | 4b31d1f10b5b4d7d | 699544a1ba8590e3 | 4a4d79aeb7a23a9d | eef664286291dbe4 |

## J. Prestazioni

Release, 5 esecuzioni ciascuna (mediana, minimo, massimo), `artifacts/phase-4.6/bench_p46.json`; confronto con la
4.5 rieseguito nella stessa sessione (`bench_p45_rerun.json`).

Mediana (minimo–massimo), millisecondi:

| Misura | world_1444 | demo_1444 | italia_1492 |
|---|---|---|---|
| scansione del catalogo (tutti e tre) | 0,58 (0,47–2,22) | | |
| apertura della scheda (`validate_entry`) | 90,0 (87,1–155,7) | 1,52 (1,39–3,89) | 4,83 (4,72–8,69) |
| lettura del manifesto | 0,29 (0,22–0,30) | 0,16 (0,15–0,27) | 0,23 (0,20–0,23) |
| lettura dei moduli | 78,9 (76,3–144,9) | 1,30 (1,28–1,82) | 4,50 (4,43–7,07) |
| validazione | 7,96 (7,78–13,40) | 0,12 (0,12–0,17) | 0,20 (0,19–0,22) |
| costruzione dello stato | 0,83 (0,68–1,09) | 0,01 | 0,03 |
| `start_scenario` completo | 501 (464–714) | 7,48 (7,26–7,79) | 10,6 (10,5–11,6) |
| memoria aggiunta all'avvio (MB) | 20,9 (20,7–24,2) | 0,16 (0,00–0,70) | 0,00 (0,00–0,02) |

Confronto con la 4.5 (benchmark della 4.5 rieseguito ora, mediane): world `start_scenario` 679 ms (4.5 originale:
645 ms), lettura moduli 84,6 ms (86,4), validazione 8,48 ms (8,75); demo 8,00 ms (7,66). Nessun peggioramento oltre la
variazione tra esecuzioni. Il catalogo legge solo i manifesti: elencare costa meno di un millisecondo, indipendentemente
dalla grandezza dei mondi. Lo `start_scenario` del benchmark 4.6 misura la sola chiamata, quello della 4.5 include
anche la costruzione separata: i due totali non vanno sommati né confrontati tra loro.

## K. Test

`tests/test_scenario_catalog.cpp`: 37 test (`Catalog46.P46_01` … `P46_37`, uno per caso del capitolato) più il
benchmark. Gli scenari sintetici sono fixture (id `fixture_*`, cartelle temporanee), mai dati storici.

| Gruppo | Test |
|---|---|
| Catalogo | 01 elenco, 02 id unici e stabili, 03 ordine per data reale (titoli fuorvianti, data illeggibile in fondo), 04 ordine alfabetico, 05 ricerca, 06 filtri e periodi, 07 manifesto mancante, 08 non disponibile, 09 demo, 10 schema non supportato |
| Metadati | 11 data e precisione (anche un inizio il 9 aprile), 12 descrizioni, 13 geografia, 14 metadati mancanti e valori invalidi, 15 provenienza e «verified» senza revisione, 16 stato di validazione, 17 stato tecnico e storico separati |
| Nuovo scenario | 18 carica, 19 valida, 20 parte e gira 30 giorni, 21 territorio, 22 politica, 23 diplomazia, 24 sistemi ricostruiti, 25 determinismo, 26 date d'inizio a confronto |
| Compatibilità | 27 world invariato, 28 demo invariato, 29 salvataggio, 30 caricamento e 30 giorni, 31 scenario e campagna separati |
| Interfaccia | 32 l'elenco legge solo i manifesti, 33 scelta, 34 dati della scheda, 35 ricerca e ordinamento insieme, 36 scenario non disponibile spiegato, 37 contesto per la 4.7 |

Verifiche finali, in sequenza dopo l'ultima modifica al codice (`artifacts/phase-4.6/scripts/final46.sh`, log in
`artifacts/phase-4.6/logs`):

| Passo | Esito |
|---|---|
| build CI pulita (`--clean-first`) | riuscita, 0 avvisi (`-Werror`), 16:10–16:17 |
| suite CI | 1854 eseguiti, 1838 superati, 0 falliti, 16 saltati, 0 disattivati (24 min 45 s) |
| build Release pulita | riuscita, 16:41–16:49 |
| suite Release | 1854 eseguiti, 1838 superati, 0 falliti, 16 saltati, 0 disattivati (24 min 17 s) |

Prima passata (`final46.sh`): 1 test fallito in entrambe le configurazioni,
`SourceRepository.CheckedInDataPassesValidation`. Il test fissa «oggi» all'ultima data registrata nei dati (4 novembre
2026) e conta i file di provenienza (6): le fonti del 1492 sono state lette il 14 dicembre 2026 e la provenienza di
`italia_1492` è un file in più. Aggiornati data fissa (14 dicembre 2026) e conteggio (7); i dati non sono stati toccati.
Seconda passata (`final46b.sh`) dopo questa ultima modifica: i risultati della tabella. Benchmark ed esecuzioni CLI
Release vengono dalla prima passata: la modifica riguarda solo quel test, non il codice misurato.

I 16 test saltati sono tutti benchmark o prove che richiedono un file esterno, attivati da una variabile d'ambiente:
`Catalog46.Benchmark` (`AETERNUM_P46_BENCH`, eseguito a parte: sezione J), `Scenario45.Benchmark` (eseguito a parte per
il confronto), `Autosave44.Benchmark`, `SaveManagementBench`, `SaveCompatibilityBench`, `SaveFoundationBench`,
`RebellionBalanceBench`, `BenchStrategy38`, `ChronicleBench37`, `DiplomacyBench`, `TerritoryBench`, `HeraldryBench`,
`StateFormationBench`, `RebellionBench` (benchmark delle fasi precedenti), `Continuity37B.ProbeFirstDivergenceAfterLoading`
(sonda diagnostica) e `Grib.ReadsARealEra5FileWhenOneIsGiven` (serve un file ERA5 reale, assente).

## L. Problemi residui

1. **Scenario regionale.** Le nazioni fuori dall'Italia non esistono in `italia_1492`; la mappa mostra il resto del
   mondo senza proprietari. La telecamera della schermata d'inizio inquadra il mondo intero (comportamento già
   presente).
2. **Stemmi.** Vengono dal catalogo del 1444 per id di entità: Sicilia e Sardegna non ne hanno.
3. **Dati non rivisti.** Nessuna revisione umana; il catalogo mostra «disponibile con avvisi storici».
4. **Data convenzionale** (1º gennaio) e **signorie minori** non distinte.
5. **`--name` di `aeternum_history`** accetta solo ASCII su Windows (argv non UTF-8): il nome mostrato viene dal
   manifesto.
6. **Nessuno scenario al 1618, 1648, 1700 o 1815** (sezione B.2).

## M. Compatibilità

- Formato dei salvataggi 36, invariato; i salvataggi di `italia_1492` registrano scenario e impronta come quelli del
  1444 (test 29–30).
- Manifesti 4.5 senza i nuovi campi restano validi (test 14).
- `world_1444` e `demo_1444`: stesse checksum (sezione I); stessi file generati per il dataset 1444.
- Il catalogo e l'avvio non scrivono mai i file dello scenario (test 31).

## N. Preparazione della 4.7

- `scenario_selection_` contiene id, data d'inizio, versione dei dati e impronta: la 4.7 (scelta della nazione) parte
  da lì, non dal nome.
- Il pulsante «Scegli la nazione» apre per ora la schermata d'inizio esistente.
- Le date rinviate richiedono un dataset in `scripts/history/datasets.js` e i suoi moduli: nessuna modifica al codice.

## O. Tempo effettivo

Inizio 14:33:50 del 14 dicembre 2026; fine 17:14 dello stesso giorno (circa 2 ore e 40 minuti, di cui circa 2 ore di build e suite complete in due passate).
