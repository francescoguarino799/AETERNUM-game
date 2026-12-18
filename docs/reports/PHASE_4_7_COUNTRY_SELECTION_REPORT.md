# AETERNUM — Fase 4.7: selezione della nazione e avvio della campagna

Priorità 4, settima microfase. Data: 14–15 dicembre 2026. Formato dei salvataggi: **36, invariato**. Regole della
simulazione: **invariate**. Scenari originali: **non modificati**.

## A. Verdetto

**Completata con riserve.**

Cosa funziona:
- un modello di selezione separato dall'interfaccia (`game::CountrySelection`, senza SDL né OpenGL): nazione
  **evidenziata** e nazione **confermata** sono due cose diverse; il modello porta con sé id, versione dei dati, impronta
  e data dello scenario scelto nel catalogo della 4.6;
- la mappa politica interattiva usa il `MapRenderer` e il picking esistenti: clic su una provincia → lo Stato che la
  tiene, con tutto il suo territorio evidenziato (contorno oro, velatura chiara, breve impulso); spostamento e zoom
  restano quelli della partita;
- la mappa distingue cinque casi: provincia di uno Stato, provincia senza titolare, provincia fuori dallo scenario
  (grigio, non selezionabile), acque, Stato non avviabile; ognuno ha il suo messaggio;
- `italia_1492` funziona come scenario regionale: 19 Stati, 50 province, l'esterno grigio e non selezionabile, la vista
  inquadrata sull'Italia, nessun proprietario inventato fuori;
- elenco con ricerca, ordinamento per nome e per territorio, filtri; mappa ed elenco condividono la stessa scelta;
- scheda in cinque blocchi (politica, territorio, forze armate, economia, diplomazia) costruita solo con dati dello
  scenario; ciò che manca è scritto «Non disponibile», mai inventato;
- conferma esplicita con «Gioca»; prima dell'avvio un controllo ricarica lo scenario e verifica id, versione, impronta,
  esistenza e avviabilità dello Stato; l'avvio passa per `sim::start_scenario` (nessun secondo inizializzatore); se
  fallisce, la partita in corso resta com'era;
- revisione di quattro progetti open source, con licenze verificate: **nessun codice esterno importato**;
- provato nel gioco reale a 1920×1080, 1600×900, 1366×768 e 1280×720, con schermate guardate una per una;
- CI e Release passano per intero; `world_1444` e `demo_1444` con le stesse checksum (sezioni M e N).

Le riserve, in dettaglio nella sezione O:
1. **La prova manuale del proprietario non è stata fatta**: le prove nel gioco sono sessioni scriptate con eventi veri
   di mouse e tastiera, non una persona davanti allo schermo.
2. Lo schema degli scenari non ha flotte né dinastie: nella scheda risultano «Non disponibile».
3. Sopra le aree grigie fuori dallo scenario restano nomi di orientamento moderni (già presenti prima della 4.7).
4. A 1366×768 un messaggio di rifiuto lungo va su due righe e arriva a pochi pixel dai pulsanti.

## B. Stato di partenza

`git status` all'inizio (14 dicembre 2026, 17:29:54): ramo `main`, 196 voci modificate o nuove delle fasi precedenti
non ancora registrate. Nessuna è stata annullata; nessun commit, nessun push, nessun cambio di ramo.

Già presente dalle fasi 2.13/2.14 e 4.6, e riusato:
- schermata d'inizio (`src/app/start_ui.cpp`), catalogo delle nazioni (`NationCatalog`), filtri, regola di avvio
  (`can_start_with`), nazioni consigliate e casuale;
- picking su CPU (`MapQuery::pick`), contorno del territorio (`set_territory_highlight`), camera con zoom che tiene
  fermo il punto sotto il cursore;
- catalogo degli scenari 4.6 con `scenario_selection_` (id, data, versione, impronta);
- `start_campaign()` → `load_campaign_data` → `sim::start_scenario`.

Mancava: distinzione tra evidenziata e confermata, controllo dell'impronta all'avvio, province fuori dallo scenario,
scheda strutturata, ordinamento per territorio, comandi di tastiera.

## C. Revisione open source

Dettaglio: [PHASE_4_7_OPEN_SOURCE_REVIEW.md](PHASE_4_7_OPEN_SOURCE_REVIEW.md). Registro:
[THIRD_PARTY_COMPONENTS.md](../THIRD_PARTY_COMPONENTS.md) (creato: non esisteva).

| Progetto | Licenza | Esito |
|---|---|---|
| OpenGS (8cf999c) | MIT | impulso della selezione reimplementato; camera e picking come riferimento |
| OpenVic (76cde68) | MIT (logo CC-BY-SA-4.0) | riferimento architetturale |
| gs-map-editor (77fbbdd) | MIT | non usato (shader HQX di provenienza incerta, immagini a rischio) |
| Age-Of-History-Of-Conquest (1281c98) | GPL-3.0 | solo studio; ordinamento per territorio riscritto da zero; avvio con un tocco rifiutato |

Nessun file, shader, asset o frammento di codice è entrato nel repository.

## D. Architettura

| Strato | File | Ruolo |
|---|---|---|
| Logica (senza SDL/OpenGL) | `src/game/country_selection.{hpp,cpp}` (nuovi) | `CountrySelection`, `classify_pick`, `TerritoryIndex`, `nation_card`, `check_launch`, `ClickGesture`, `step_nation`, `on_escape`, `fit_view` |
| Catalogo | `src/game/start_screen.{hpp,cpp}` | `StartFilter::Sort` (nome / territorio) |
| Colori | `src/game/map_query.{hpp,cpp}` | `kOutsideScenario` per province senza stato nello scenario |
| Disegno | `src/render/map_renderer.{hpp,cpp}` | `territory_wash`, `territory_pulse` in `FrameOptions` |
| Interfaccia | `src/app/start_ui.cpp`, `menu_ui.cpp`, `application.{hpp,cpp}` | input, scheda, fascia regionale, avvio con selezione |
| Script | `src/app/editor_mode.cpp` | `start drag`, `key`, `sort`, `expect` |
| Catalogo 4.6 | `src/app/save_ui.cpp` | righe compatte a 1280×720 (vedi K) |

L'avvio resta uno: `start_campaign(&selezione)` → `load_campaign_data` → `check_launch` → `Setup::player` →
`sim::start_scenario`. Impostare il giocatore in `Setup` equivale a impostarlo subito dopo (il costruttore della
simulazione lo copia; l'IA salta il giocatore): il percorso del menu senza selezione è invariato.

## E. Modello di selezione

- `highlight(catalogo, sigla)`: evidenzia; se la sigla cambia, toglie la conferma.
- `confirm(catalogo)`: conferma solo la nazione evidenziata e solo se `can_start_with` lo permette.
- `check_launch(selezione, scenario ricaricato, rapporto)` rifiuta, con un messaggio in italiano, se: nulla è
  confermato; lo scenario non si carica più; l'id è diverso; la versione dei dati è diversa; l'impronta è cambiata
  («torna al catalogo»); lo Stato non esiste più; lo Stato non è avviabile.
- In caso di rifiuto la scena d'inizio riappare con lo scenario e la nazione di prima e il motivo nella riga dei
  messaggi; la partita in corso non viene toccata (test 34–35).

## F. Mappa interattiva

- Clic (pressione e rilascio entro 4 pixel) = scelta; oltre = trascinamento, nessuna scelta (test 42).
- Rotella: zoom sul punto sotto il cursore; trascinamento: spostamento; **H** o «Vista iniziale»: inquadratura iniziale.
- Evidenziazione: contorno oro dello Stato più le province, velatura `kTerritoryWash` e impulso di 0,6 s (idea di
  OpenGS, riscritta).
- Messaggi: acque «nessuno Stato da scegliere qui»; fuori dallo scenario «fuori dallo scenario, non descritta dai suoi
  dati»; senza titolare «nessuno Stato la governa nello scenario»; Stato non avviabile: il motivo della regola.
- Tastiera: su/giù scorrono le nazioni visibili nell'elenco; **Esc** toglie prima l'evidenziazione, al secondo esce.

## G. Elenco, ricerca, filtri

Ricerca per nome, sigla e capitale; filtri per regione e territorio («Tutti gli Stati», «Solo avviabili», «Senza
territorio (non avviabili)»); ordinamento «Per nome» / «Per territorio» (province, decrescente, stabile). Ogni riga
mostra capitale e numero di province, oppure «senza territorio: non avviabile». Scegliere nell'elenco o sulla mappa
aggiorna la stessa `CountrySelection` (test 13–15).

## H. Scheda dello Stato

Solo dati dello scenario (`nation_card`):

| Blocco | Voci |
|---|---|
| Politica | nome, denominazione, governo, capitale (con «non controllata all'inizio» se occorre), dinastia, sovrano o capo di fatto o governo collegiale, in carica dal, religione, cultura |
| Territorio | province, superficie sulla mappa (circa, km²), territori principali, distribuzione (contiguo / in N parti), enclavi |
| Forze armate | eserciti (dallo scenario, oppure «non definiti dallo scenario: le regole li creano all'avvio, dati AETERNUM, non storici»), flotte, guerre, occupazioni |
| Economia | tesoro (dallo scenario o «calcolato dalle regole all'avvio»), reddito («calcolato dalla simulazione dopo l'avvio») |
| Diplomazia | relazioni dello scenario, signore, soggetti, oppure «nessuna nello scenario» |
| Fonti | stato dei dati e nota del dataset |

Le voci mancanti sono in grigio con «Non disponibile» (test 20–22). La dinastia è sempre «Non disponibile nello
scenario»: le dinastie le genera il motore.

## I. Scenario regionale (`italia_1492`)

- 50 province definite; le altre 2884 province di terra non hanno stato nello scenario: grigie, non selezionabili, con
  il loro messaggio (test 26). Nessun proprietario è inventato.
- All'apertura la vista inquadra i punti delle 50 province nell'area libera tra i pannelli; una fascia in alto dice
  «Scenario regionale… le aree grigie non fanno parte dello scenario» (forma corta a schermi stretti).
- Saluzzo e Bologna (Bentivoglio) non hanno province: sono nell'elenco, non avviabili, con il motivo (test 8, 15).
- `world_1444` definisce tutte le 2934 province di terra: per lui il grigio non compare mai (test 23).

## J. Identità visiva

Renderer nativo (SDL3 + OpenGL 3.3); nessun framework aggiunto. Caratteri Source Sans 3 e IM FELL English; colori del
tema esistente (#18251F, #26364A, #A58A58, #D8C9A8, #292725). Intestazioni dei blocchi della scheda in oro con filo
sottile; valori mancanti in grigio secondario.

## K. Prove nel gioco reale

Sessione `artifacts/phase-4.7/scripts/s47_selection.txt`, lanciata con `run47.sh` (salvataggi in cartella
temporanea, mai `%APPDATA%`) a quattro risoluzioni; registri in `artifacts/phase-4.7/logs/s47_<misura>_100.log`,
schermate in `artifacts/phase-4.7/screens/` (7 per risoluzione, 28 in tutto).

Passi: catalogo → `italia_1492` → clic fuori (Tunisia) → clic sul mare → clic su Venezia → trascinamento (nessuna
scelta) → zoom → H → frecce → Esc due volte → rientro dal catalogo → ricerca «Mila» → ordinamento per territorio →
Saluzzo (Gioca rifiutato) → Venezia → Gioca → partita su Venezia, 1º gennaio 1492 → 30 giorni → salvataggio → 30 giorni
→ caricamento → 30 giorni.

| Risoluzione | Uscita | Fallimenti dello script | Schermate guardate |
|---|---|---|---|
| 1920×1080 | 0 | 0 | apertura, Venezia, fuori scenario, Saluzzo |
| 1600×900 | 0 | 0 | apertura |
| 1366×768 | 0 | 0 | fuori scenario, Saluzzo |
| 1280×720 | 0 | 0 | Venezia, fuori scenario, elenco Milano, partita avviata |

Difetti trovati e corretti con queste prove: a 1280×720 la pagina «Scenari» della 4.6 mostrava una riga e mezza e
`italia_1492` non era cliccabile (righe compatte, altezza adattiva); testo della fascia regionale troncato (forma
corta); nord Italia sotto la fascia (area libera ridotta); messaggio «fuori dallo scenario» sopra i pulsanti a 1366
(accorciato); spazio in più dopo le righe mancanti della scheda. Nessun processo del gioco lasciato attivo.

**La prova manuale del proprietario non è stata eseguita.**

## L. Prestazioni

Release, 5 esecuzioni ciascuna, `artifacts/phase-4.7/bench_p47.json` (`AETERNUM_P47_BENCH`). Mediana (minimo–massimo).

| Misura | world_1444 | italia_1492 |
|---|---|---|
| clic → Stato (`pick` + `classify_pick`) | 10,1 µs (8,1–73,4) | 8,5 µs (8,2–15,0) |
| evidenziazione del territorio | 2,85 ms (2,68–7,92) | 3,99 ms (3,83–4,45) |
| scheda (`nation_card`) | 146 µs (125–340) | 24,9 µs (23,2–45,4) |
| ricerca nell'elenco | 27,2 µs (20,6–32,6) | 7,1 µs (6,4–7,4) |
| apertura della schermata (carica, valida, indici) | 107 ms (102–198) | 22,5 ms (21,6–24,0) |
| cambio di Stato (evidenziazione + scheda) | 2,96 ms (2,73–7,14) | 4,25 ms (3,86–4,64) |
| avvio della campagna (`check_launch` + `start_scenario`) | 510 ms (438–722) | 11,6 ms (11,4–11,9) |
| memoria aggiunta all'apertura | 20,1 MB (19,8–20,7) | 9,1 MB (8,9–9,6) |

Tutto ciò che segue un clic resta sotto i 5 ms (mediana), ben dentro un fotogramma. L'avvio di `world_1444` è lo stesso
ordine della 4.6 (501 ms): il controllo aggiunto non pesa.

## M. Test e verifiche finali

`tests/test_country_selection.cpp`: 46 test (`Selection47.P47_01` … `P47_46`, uno per caso del capitolato) più il
benchmark.

| Gruppo | Test |
|---|---|
| Mappa | 01 clic valido, 02 proprietario dello scenario, 03 scegliere non cambia altro, 04 tutte le province evidenziate, 05 mare, 06 fuori scenario, 07 senza titolare, 08 non avviabile, 09 Stato di una provincia, 10 Stato in più parti |
| Elenco | 11 ricerca, 12 ordinamento, 13 scelta dall'elenco, 14 elenco e mappa condividono la scelta, 15 non avviabili nell'elenco |
| Scheda | 16 politica, 17 territorio, 18 forze armate, 19 economia, 20 dati mancanti non inventati, 21 dinastia, 22 capitale mancante |
| Scenari | 23 world_1444, 24 italia_1492, 25 demo, 26 province fuori da uno scenario regionale |
| Controlli | 27 impronta cambiata, 28 versione non supportata, 29 scenario non caricabile, 30 conferma esplicita |
| Avvio | 31 la campagna parte, 32 il giocatore guida lo Stato confermato, 33 gli altri restano all'IA, 34 errore d'avvio, 35 la partita in corso è conservata, 36 salvataggio, 37 caricamento, 38 la partita prosegue |
| Interazione | 39 spostamento, 40 zoom, 41 lo zoom tiene il punto sotto il cursore, 42 clic durante il trascinamento, 43 tastiera, 44 Esc, 45 cambio di Stato, 46 ritorno al catalogo |

Il test 35 verifica la logica (scenario rifiutato, partita precedente intatta); nel gioco l'errore è stato provato
con uno Stato non avviabile (Saluzzo), non con un file di scenario alterato.

Verifiche finali in sequenza dopo l'ultima modifica al codice (`artifacts/phase-4.7/scripts/final47.sh`, log in
`artifacts/phase-4.7/logs`):

| Passo | Esito |
|---|---|
| build CI pulita (`--clean-first`) | riuscita, 0 avvisi (`-Werror`) |
| suite CI | 1901 eseguiti, 1884 superati, 0 falliti, 17 saltati, 0 disattivati |
| build Release pulita | riuscita |
| suite Release | 1901 eseguiti, 1884 superati, 0 falliti, 17 saltati, 0 disattivati (24 min 52 s) |
| benchmark P47 | riuscito (sezione L) |
| checksum CLI Release | identiche (sezione N) |

Gli orari della suite CI (18:03 → 00:37) e della build Release (00:37 → 09:06) comprendono una sospensione notturna del
PC: non misurano la durata reale (nella 4.6: 24 minuti e 7 minuti).

I 17 test saltati sono benchmark o prove che richiedono un file esterno, attivati da una variabile d'ambiente:
`Selection47.Benchmark` (`AETERNUM_P47_BENCH`, eseguito a parte: sezione L), `Catalog46.Benchmark`,
`Scenario45.Benchmark`, `Autosave44.Benchmark`, `SaveManagementBench`, `SaveCompatibilityBench`, `SaveFoundationBench`,
`RebellionBalanceBench`, `BenchStrategy38`, `ChronicleBench37`, `DiplomacyBench`, `TerritoryBench`, `HeraldryBench`,
`StateFormationBench`, `RebellionBench` (benchmark delle fasi precedenti), `Continuity37B.ProbeFirstDivergenceAfterLoading`
(sonda diagnostica) e `Grib.ReadsARealEra5FileWhenOneIsGiven` (serve un file ERA5 reale, assente).

## N. Determinismo e compatibilità

| Scenario | Giorno 0 | Giorno 1 | Giorno 30 | Giorno 365 |
|---|---|---|---|---|
| `world_1444` (4.6) | d5b24f7e4a9fe56a | 9a530d9265590f75 | efdfc5e8af20cb39 | d78e97f8dc4c033c |
| `world_1444` (4.7, Release) | d5b24f7e4a9fe56a | 9a530d9265590f75 | efdfc5e8af20cb39 | d78e97f8dc4c033c |
| `demo_1444` (4.6) | 4b31d1f10b5b4d7d | 699544a1ba8590e3 | 4a4d79aeb7a23a9d | eef664286291dbe4 |
| `demo_1444` (4.7, Release) | 4b31d1f10b5b4d7d | 699544a1ba8590e3 | 4a4d79aeb7a23a9d | eef664286291dbe4 |

`italia_1492`, 60 giorni con salvataggio e ricarica al giorno 30: checksum finale 034e64b2c053c676, uguale alla corsa
senza ricarica e alla 4.6.

- Formato dei salvataggi 36, invariato; nessun salvataggio esistente alterato.
- File degli scenari non modificati; il catalogo e la schermata li leggono soltanto.
- Il percorso del menu senza selezione imposta il giocatore come prima.

## O. Problemi residui

1. **Prova manuale del proprietario non fatta.**
2. **Flotte e dinastie**: lo schema dello scenario non le contiene; nella scheda «Non disponibile».
3. **Nomi moderni sopra le aree grigie** («Republika Srpska», «Baden-Württemberg»…): etichette di orientamento già
   presenti prima della 4.7.
4. **Sicilia e Sardegna senza stemma** (dalla 4.6).
5. **Zoom massimo** della schermata d'inizio limitato a 60 × scala.
6. **1366×768**: il messaggio di rifiuto di Saluzzo occupa due righe e arriva a pochi pixel dai pulsanti; leggibile,
   non sovrapposto.
7. **Test 35** prova la conservazione della partita con la logica, non con un errore provocato nel gioco.
8. **gs-map-editor**: le sue immagini di esempio potrebbero derivare da un gioco commerciale; non usate.

## P. Fuori ambito e preparazione della 4.8

Non fatti, come da capitolato: difficoltà, personalizzazione della nazione, scelta del sovrano, multigiocatore,
editor. La 4.8 non è iniziata.

`CountrySelection` contiene già tutto ciò che serve a una schermata successiva (scenario con impronta, nazione
confermata); `check_launch` è il punto unico in cui aggiungere altri controlli prima dell'avvio.

## Q. Tempo effettivo

Inizio 14 dicembre 2026, 17:29:54; codice finito e verifiche finali avviate alle 17:56; verifiche finali concluse il
15 dicembre alle 09:31. Il tempo di orologio comprende una sospensione notturna del PC durante suite CI e build
Release: il lavoro effettivo non è misurabile da questi orari. Le due suite durano circa 25 minuti ciascuna quando il PC
è attivo (Release: 24 min 52 s).
