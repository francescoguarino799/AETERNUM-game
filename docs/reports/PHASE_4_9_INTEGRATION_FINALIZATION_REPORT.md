# AETERNUM — Fase 4.9 — Integrazione e finalizzazione della Priorità 3

Data: 15 dicembre 2026. Stato: **completata con riserve**, in attesa di revisione del proprietario.
Nessun commit, nessun push, nessun cambio di branch. Formato di salvataggio invariato (36).

## A. Obiettivo

Verificare che le parti costruite dalla 4.1 alla 4.8 (fondamenta del salvataggio, migrazioni, pagine Salva/Carica,
autosave e recupero, scenari, catalogo, selezione della nazione, identità della campagna) funzionino **insieme**, nel
gioco reale e non solo nei test di unità; correggere i difetti trovati; chiudere o registrare ogni riserva aperta;
decidere se la Priorità 3 si può dichiarare completa.

Nessuna funzione nuova di gioco. Le modifiche sono di robustezza (lettura difettosa, scritture concorrenti) e di
chiarezza (nome non salvato, nome provvisorio, righe non caricabili).

## B. Audit

Ogni passo è stato percorso nel gioco (script in `artifacts/phase-4.9/scripts/`) e nei test
(`tests/test_integration_p49.cpp`, 8 percorsi + benchmark).

| # | Passo | Componente | Funzione | Test esistente | Test aggiunto in 4.9 | Problemi trovati | Esito |
|---|---|---|---|---|---|---|---|
| 1 | Avvio dell'applicazione | `app::Application` | partita osservatore dietro il menu, marker di sessione | 4.4 test 30–36 | percorso 3 | l'osservatore riceve un'identità propria | OK, riserva R-4.9-5 |
| 2 | Catalogo scenari | `world::ScenarioCatalog` | elenco dai manifesti | 4.6 (37 test) | percorso 1, script A | — | OK |
| 3 | Scheda scenario | `validate_scenario` | validazione all'apertura | 4.6 | percorso 1 | — | OK |
| 4 | Selezione della nazione | `game::CountrySelection` | evidenzia, conferma, rifiuta l'esterno | 4.7 (46 test) | percorsi 1 e 5, script A (`start pick` fuori dall'Italia) | — | OK |
| 5 | Avvio | `sim::start_scenario`, `check_launch` | candidata separata | 4.5, 4.7 | percorso 1 per i 3 scenari | — | OK |
| 6 | Identità | `meta.campaign` | id, nome, origine | 4.8 (37 test) | percorsi 2, 4, 6 | — | OK |
| 7 | Gioco e data | `Simulation` | avanzamento | determinismo 0/1/30/365 | sezione N | — | OK, checksum invariate |
| 8 | Salvataggio manuale | `start_save_job`, `write_text_atomic` | file temporaneo, rilettura, `.bak`, `MoveFileEx` | 4.1, 4.3 | percorso 8, script B | una sovrascrittura poteva cancellare il file di un'altra sessione | **corretto**: controllo dell'impronta del file |
| 9 | Salvataggio rapido (F5) | `request_save` | sovrascrive `quicksave.json` | 4.3 | script D | stesso caso del passo 8 | **corretto** dal secondo F5 della sessione |
| 10 | Autosave | `game::autosave` | flussi, rotazione verificata | 4.4 (43 test) | percorso 3, script A/C | i flussi abbandonati si accumulano | Accettata (sezione G) |
| 11 | Elenco dei salvataggi | `save_catalog` su un altro thread | stato, titolo, compatibilità | 4.3, 4.4 | percorso 7, script B | **il gioco si chiudeva** leggendo un file con `"$format": 99`; righe non caricabili titolate con il nome interno | **corretti** |
| 12 | Caricamento | `open_save` → `migrate` → `complete_load` | partita intatta in caso di errore | 4.1 | percorso 7, script B (10 file non validi dalla pagina Carica) | — | OK nel gioco |
| 13 | Migrazione | registro 4.2 | formati 1–36 | matrice 4.2 | `SaveCompatibility.*` ripetuta | — | OK |
| 14 | Recupero dopo interruzione | `check_previous_session` | domanda, ripiego | 4.4 | percorso 3, script B (`crash`) + C | — | OK |
| 15 | Rinomina | intestazione della campagna | nome scritto al salvataggio | 4.8 | script A | nome perso in silenzio uscendo | **parzialmente corretto**: avviso visibile e nelle domande d'uscita |
| 16 | Eliminazione e organizzazione | `delete_save`, ordinamenti, ricerca | — | 4.3 | script C | ricerca che restava piena fra due pagine (solo negli script) | OK |

## C. Architettura integrata

Un solo sistema di salvataggio e un solo catalogo, quelli della 4.1–4.4. Non ne è stato aggiunto un secondo.

```
Scenari (manifesti 4.5) ─► Catalogo (4.6) ─► Selezione (4.7) ─► start_scenario ─► Simulation + meta.campaign (4.8)
                                                                                       │
                              ┌──────── save_game / autosave (4.1, 4.4) ◄──────────────┘
                              ▼
           write_text_atomic: tmp → rilettura → .bak → MoveFileEx       [4.9: confronto dell'impronta prima]
                              │
           save_catalog (altro thread, 4.4) ─► pagine Salva/Carica (4.3, 4.8)
                              │
           open_save (integrità) → migrate (4.2) → meta_from → resolve_campaign → complete_load (4.1)
                                   [4.9: un campo di tipo sbagliato non fa più cadere il gioco]
```

Modifiche della 4.9:

- `sim::open_save` è ora un involucro che intercetta le eccezioni di tipo di `nlohmann::json`. Il vecchio corpo si
  chiama `open_save_fields`. Il controllo di `$format` verifica anche che sia una stringa. È l'unica modifica sotto
  `src/sim/`, giustificata da un arresto reale del gioco. Non tocca la simulazione né il formato.
- `game::save_unchanged(file, expected, error)`: confronta l'impronta del file (`file_stamp`: data di modifica e
  dimensione) con quella che la sessione conosce.
- `Application::known_stamps_`: impronta di ogni file letto o scritto dalla sessione. Si aggiorna in `finish_load`,
  `save_game` e `poll_write_job`.
- La scrittura sul thread di lavoro controlla l'impronta subito prima di `write_save_text`.

## D. Flusso

Il percorso completo è stato giocato con la build Release, a quattro risoluzioni. Ogni campagna è indipendente:

1. **A** — catalogo → `italia_1492` → clic fuori dall'Italia rifiutato → Venezia → avvio → `venezia-1` e `venezia-2`
   dalla pagina Salva → 40 giorni (un autosave) → rinomina lunga (79 caratteri) → domanda d'uscita con l'avviso del
   nome → `venezia-3`.
2. **B** — riavvio → Carica `venezia-3` (con conferma: c'è la partita osservatore) → stessa identità → 30 giorni →
   `venezia-4` → 10 file non validi caricati dalla pagina Carica, uno per uno → quattro errori di scrittura simulati →
   70 giorni → arresto brutale.
3. **C** — riavvio → domanda di recupero → recupero → `venezia-5` caricato e ricaricato (checksum uguale) → due partite
   `world_1444` con la Francia (id diversi) → `demo_1444` con Venezia → file legacy del formato 26 salvato e
   ricaricato due volte con lo stesso id.
4. **D + E** — due sessioni contemporanee sulla stessa cartella (sezione H).

## E. Scenari

| Scenario | Avvio | Nazione | Salva/carica | Checksum dopo il caricamento | Identità |
|---|---|---|---|---|---|
| `world_1444` | 848 ms (Release, 5 esecuzioni) | Francia, due volte | `francia-1`, `francia-bis` | uguale | due id diversi |
| `demo_1444` | < 10 ms | Venezia | `demo-1` | uguale | proprio |
| `italia_1492` | 16 ms | Venezia | `venezia-1…5` | uguale (roundtrip CLI `9ca5397ac95e1246`) | uno solo per 5 file e 2 flussi |

`italia_1492` è regionale: 19 Stati e 50 province. Il percorso 5 verifica che il conteggio resti uguale dopo
salvataggio e caricamento e che `FRA` venga rifiutata. Nel gioco, un clic fuori dall'Italia non seleziona nulla
(script A, `start expect none`).

## F. Salvataggi

Tutti i casi sono stati provati **nel gioco**, dalla pagina Carica, con la partita in corso.
Dopo ogni rifiuto, `game expect same` ha verificato checksum, data, giocatore, scenario e id campagna.

| File | Riga dell'elenco | Messaggio al caricamento | Partita in corso |
|---|---|---|---|
| `vuoto.json` (0 byte) | non valido | «…non è un JSON completo… (file vuoto)» | intatta |
| `troncato.json` | non valido | «…non è un JSON completo…» | intatta |
| `corrotto.json` (1 byte cambiato) | non valido | «Il contenuto non corrisponde al codice di controllo…» | intatta |
| `senza_meta.json` | non valido | campi mancanti | intatta |
| `futuro.json` (`meta.format` 99) | non supportato | formato più recente | intatta |
| `sigillo.json` | non valido | sigillo non corrispondente | intatta |
| `scenario_assente.json` | non valido | scenario non installato | intatta |
| `riferimenti.json` | caricabile (l'elenco legge solo l'intestazione) | rifiutato da `complete_load` | intatta |
| `tipo_errato.json` (`$format` 99) | non valido | «un campo del file ha un tipo non valido» | intatta — **prima della 4.9 il gioco si chiudeva** |
| `non_json.json` | non valido | «Non è un salvataggio di AETERNUM» | intatta |

Errori di scrittura (iniezione di guasti `save_testing::inject_write_fault`):

| Guasto | Caso | Esito nel gioco |
|---|---|---|
| sostituzione non riuscita | sovrascrittura di `venezia-3` | messaggio «…il salvataggio precedente non è stato toccato»; byte di `venezia-3.json` identici (SHA-256) |
| permesso negato | nuovo file | nessun file creato |
| disco pieno | nuovo file | nessun file creato |
| scrittura interrotta | nuovo file | nessun file creato, nessun temporaneo rimasto |

Oltre all'iniezione, un test di unità reale mette un **file al posto della cartella** dei salvataggi (cartella non
disponibile). **Non è stata provata un'interruzione di corrente**: non è riproducibile qui e non viene dichiarata.

Difetto corretto: il messaggio aggiungeva «Il salvataggio precedente … è intatto» anche quando l'errore lo diceva già.

## G. Autosalvataggi e recupero

- Ogni flusso di autosave appartiene a una sessione di gioco (id del flusso nel nome del file), non a un salvataggio.
  Ogni file porta l'id campagna in `meta.campaign`. Il percorso 4 e lo script C verificano che le campagne non si
  mescolino: due partite Francia ricevono flussi e id diversi, e la riga di un autosave mostra la campagna giusta.
- Il recupero offre l'autosave più recente del flusso interrotto. Nello script C la partita recuperata ha l'id
  Venezia; il caricamento successivo dà la stessa checksum.
- **Accumulo, misurato.** Nella cartella di prova (5 campagne o sessioni) restano 5 flussi: 6 file e 41,8 MB, cioè
  circa 1 MB per autosave di `italia_1492` e 19,2 MB per `world_1444`, più 230 KB di anteprima ciascuno. Ogni flusso
  abbandonato tiene al massimo «copie» file (predefinito 5). Nel caso peggiore, con il mondo intero, una sessione
  abbandonata vale circa 97 MB. Una stessa campagna ripresa da un salvataggio manuale in due sessioni ha **due
  flussi** (Venezia: `7297684a` e `d65fff0c`).
- Nessuna pulizia automatica, come chiede il capitolato. I flussi si eliminano dalla pagina Carica. Riserva R-4.4-7
  accettata.

## H. Identità e sessioni concorrenti

**Significato dell'id** (scritto anche in `docs/simulation.md`): l'id campagna identifica la **campagna d'origine**,
cioè la partita nata da un avvio. **Non** garantisce una sequenza lineare di salvataggi né una sessione unica. Due
sessioni che caricano lo stesso file proseguono con lo stesso id. Non esiste ramificazione, per scelta.

**Regola: non sovrascrivere in silenzio un salvataggio modificato da un'altra sessione.**

- La sessione ricorda l'impronta di ogni file che ha letto o scritto.
- Sovrascrittura dalla pagina Salva: l'impronta del file si legge **quando la domanda si apre**. Se un'altra sessione
  l'ha cambiato, la domanda dice «Attenzione: questo file è stato cambiato da un'altra sessione…» e il pulsante diventa
  «Sovrascrivi comunque».
- Se il file cambia **mentre la domanda è aperta**, la scrittura viene rifiutata: «…è stato cambiato da un'altra
  sessione dopo che questa l'aveva letto o scritto: non è stato sovrascritto».
- Un file comparso o sparito nel frattempo non viene sovrascritto né ricreato.

Prova nel gioco: D ed E sono due processi sulla stessa cartella, sincronizzati con file segnale. E scrive
`francia-1` mentre D ha la domanda aperta; la conferma di D viene rifiutata e il file di E resta. Lo stesso per
`quicksave.json`.

Limiti, registrati:

- resta una finestra di pochi millisecondi fra il controllo e la scrittura;
- il **primo** F5 di una sessione sostituisce `quicksave.json` senza controllo, come prima;
- due sessioni che proseguono lo stesso flusso di autosave si alternano (R-4.4-8).

**Aggiornamento 4.9B:** i tre limiti qui sopra sono stati corretti nella fase 4.9B: blocco fra processi attorno a
controllo e scrittura, controllo anche al primo F5 e flusso di autosave posseduto da una sola sessione. Dettagli e prove
in `docs/reports/PHASE_4_9B_SAVE_SAFETY_REPORT.md`.

## I. Compatibilità e migrazioni

- Formato **36 invariato**.
- Matrice della 4.2 rieseguita in Release: `SaveCompatibility.*` e `Campaign48.P48_2*`/`P48_30*`, 17 test, 0 falliti.
- Natura dei file:
  - **file reali scritti dal gioco**: formato 36 (tutti i salvataggi di questa fase) e formato 26
    (`tests/fixtures/saves`, `vecchia_partita_formato26.json` nello script C);
  - **fixture sintetiche**: formati 1–35 tranne 26, derivati con `down` (riserva R-4.2-1, ancora aperta);
  - **verificati solo per migrazione**: gli stessi sintetici. Nessun file reale di quei formati esiste più.
- Legacy nel gioco: il file 26 si carica come «precedente alla 4.8» con nome provvisorio, si salva come
  `legacy-rinnovato` e si ricarica due volte con lo **stesso id**.

## J. Sicurezza e integrità

- Lettura: nessun file, per quanto malformato, deve chiudere il gioco o toccare la partita in corso. Un difetto reale
  trovato e corretto (`"$format": 99`). `Integration49.Path7` prova tutti i casi di questa sezione e della F.
- Scrittura: sempre atomica (4.1); ora anche **condizionata** all'impronta conosciuta (sezione H).
- Titoli: una riga non caricabile mostra il nome del file e non il nome scritto dentro. Prima, tre file danneggiati
  potevano mostrarsi tutti come «venezia-1».
- Nessun salvataggio personale toccato: tutte le prove usano `--saves` in cartelle temporanee.

## K. Interfaccia e screenshot

Screenshot della build **Release** a 1920×1080, 1600×900, 1366×768 e 1280×720, generati **dopo l'ultima modifica
del codice**: 16 schermate per risoluzione, 64 in tutto, in `artifacts/phase-4.9/screens/`. Quelli di prima della
correzione sono in `screens_pre_fix/`; quelli della build CI, a 1920×1080, in `screens_ci1920/`.

| Schermata | Cosa mostra | Esito |
|---|---|---|
| `a_catalog_italia` | catalogo con `italia_1492` scelto | OK |
| `a_save_page_renamed` | nome lungo (79 caratteri) e avviso «Nuovo nome non ancora salvato…» | OK. A 1280×720 il suggerimento del pulsante «Rinomina» copre la fine dell'avviso finché il mouse resta sul pulsante; da 1366×768 in su c'è spazio per entrambi |
| `a_quit_unsaved_name` | domanda d'uscita con il nome completo che andrebbe perso | OK, nome intero su più righe |
| `a_save_page_saved` | dopo `venezia-3`: l'avviso del nome sparisce | OK |
| `b_load_card` | scheda di `venezia-3` dal menu | **Difetto corretto**: a 1280×720 due etichette erano tagliate («Stato della campa…», «Nome del salvatag…»); ora vanno a capo |
| `b_load_list` / `b_load_list_invalid` | 17 file, 9 non caricabili in fondo, titoli dal nome del file | OK |
| `b_load_refused` | «Impossibile caricare… La partita in corso non è stata toccata.» | OK |
| `b_replace_question` | sovrascrittura normale | OK |
| `b_write_failed` | «…il salvataggio precedente non è stato toccato.» | OK; testo di sistema in inglese (R-4.9-4) |
| `c_recovery` | domanda di recupero con il nome lungo | OK |
| `c_legacy_save_page` | file del formato 26: «(nome provvisorio)», «Campagna precedente alla 4.8.» | OK. A 1280×720 «(nome provvisorio)» è tagliato nel titolo; lo stato resta visibile nella riga sotto |
| `c_load_many` | 25 file, campagne diverse | OK |
| `c_load_card_other` | autosave di un'altra campagna Francia, «(2)» nel nome | OK |
| `d_conflict_question` | «Attenzione: questo file è stato cambiato da un'altra sessione…», pulsante «Sovrascrivi comunque» | OK |
| `d_conflict_refused` | «…è stato cambiato da un'altra sessione… non è stato sovrascritto.» | OK |

Controllati in tutte le schermate: troncamenti, sovrapposizioni, nomi lunghi, file legacy, molte campagne, stati
vuoti, errori e conferme. Il titolo lungo della campagna viene abbreviato con «…» nelle intestazioni, ma compare
intero nelle domande e nella scheda.

I file scritti dal comando di script `saves` hanno il tipo «di prova». È il tipo già esistente per i salvataggi
fatti dagli script, non quello che vede un giocatore.

## L. E2E

`tests/test_integration_p49.cpp`, registrato nella suite:

| Percorso | Test | Esito Release |
|---|---|---|
| 1 Nuova campagna | `Integration49.Path1_NewCampaignInEveryScenario` | passato |
| 2 Continua | `Path2_SaveLoadAndContinueInEveryScenario` | passato |
| 3 Autosave | `Path3_AutosavesInterruptionAndRecovery` | passato |
| 4 Più campagne | `Path4_TwoCampaignsDoNotMix` | passato |
| 5 Regionale | `Path5_RegionalScenarioKeepsItsBounds` | passato |
| 6 Legacy | `Path6_LegacySaveThroughCycles` | passato |
| 7 Errore di caricamento | `Path7_InvalidLoadsLeaveTheGameInProgress` | passato |
| 8 Conflitto di scrittura | `Path8_ConcurrentWritesAndFailedWrites` | passato |

Gli stessi percorsi sono stati giocati nel gioco reale con gli script A–E (sezioni D e K).

## M. CI e Release

Build pulite (cartella cancellata e ricreata), suite eseguite in sequenza, mai in parallelo.

| | Build | Suite | Test | Passati | Saltati | Falliti |
|---|---|---|---|---|---|---|
| CI (`-Werror`, `-Wshadow`) | 41 min 28 s | 25 min 45 s | 1948 | 1929 | 19 | 0 |
| Release | 6 min 54 s | 25 min 47 s | 1948 | 1929 | 19 | 0 |
| Release, E2E `Integration49.*` | — | 10 s | 9 | 8 | 1 | 0 |
| Release, compatibilità | — | 3 min 49 s | 17 | 17 | 0 | 0 |
| Dopo l'ultima modifica (etichette della scheda): CI e Release incrementali, 0 avvisi; suite Release completa | 24 s | 25 min 41 s | 1948 | 1929 | 19 | 0 |

Il gioco Release, dopo l'ultima modifica, è stato eseguito 20 volte (5 script × 4 risoluzioni) con 0 errori di
script. B termina con il codice 3: è l'arresto brutale voluto, che C usa per il recupero.

Un primo giro Release era fallito per un errore dello script, non del gioco. Lo script B cercava ancora la parola
«intatto», che questa stessa fase aveva tolto dai messaggi doppi. B si fermava prima dell'arresto e C, D ed E
fallivano a catena. Corretto lo script, il giro è stato ripetuto per intero.

Rispetto alla 4.8 (1939: 1921 passati, 18 saltati): 9 test in più, cioè 8 percorsi e un benchmark. I 19 saltati
sono:

- 17 **benchmark**, attivati solo da una variabile d'ambiente (`AETERNUM_P49_BENCH` e le analoghe delle fasi
  precedenti): `Integration49`, `Campaign48`, `Selection47`, `Catalog46`, `Scenario45`, `Autosave44`,
  `SaveManagementBench`, `SaveCompatibilityBench`, `SaveFoundationBench`, `RebellionBalanceBench`, `BenchStrategy38`,
  `ChronicleBench37`, `DiplomacyBench`, `TerritoryBench`, `HeraldryBench`, `StateFormationBench`, `RebellionBench`;
- `Continuity37B.ProbeFirstDivergenceAfterLoading`, sonda diagnostica su richiesta;
- `Grib.ReadsARealEra5FileWhenOneIsGiven`, che richiede un file ERA5 reale non presente nel repository.

## N. Checksum e determinismo

`aeternum_sim` Release, seme 1444 (`release_cli_ab.txt`):

| Giorni | `world_1444` | `demo_1444` | `italia_1492` |
|---|---|---|---|
| 0 | d5b24f7e4a9fe56a | 4b31d1f10b5b4d7d | 79acadd5bfd9eee0 |
| 1 | 9a530d9265590f75 | 699544a1ba8590e3 | e40065deeb7dbd06 |
| 30 | efdfc5e8af20cb39 | 4a4d79aeb7a23a9d | 13398fcf7801c628 |
| 365 | d78e97f8dc4c033c | eef664286291dbe4 | 5e9e95669dfbdfd0 |

- `world_1444` e `demo_1444` sono **identici alla 4.7 e alla 4.8**.
- `italia_1492` con seme 1444 è una base nuova: le fasi precedenti la misuravano con seme 1492.
- Roundtrip, cioè salvataggio e caricamento al giorno 30 e poi prosecuzione fino al 60:
  - `world_1444`: `efdfc5e8af20cb39` prima e dopo; al 60 `a6e1b423269dbe62`, uguale alla corsa senza roundtrip;
  - `demo_1444`: `4a4d79aeb7a23a9d` prima e dopo; al 60 `0bef8ef4c14915ee`, uguale;
  - `italia_1492` (seme 1492): `9ca5397ac95e1246` prima e dopo; al 60 `034e64b2c053c676`, uguale alla 4.8.

## O. Benchmark

Macchina: Intel Core i7-12700 (12ª gen.), 16 GB RAM, Intel UHD 770, Windows 11 Pro 10.0.26100. Build Release
(clang++ llvm-mingw 20261006, `-O3 -DNDEBUG`). Metodo: test `Integration49.Benchmark` con `AETERNUM_P49_BENCH=1`, 5 esecuzioni, mediana, eseguito da
solo dopo la suite. Le misure CI (debug con controlli) sono più lente e servono solo come prova che il test gira:
non vanno confrontate.

| Operazione (mediana) | `italia_1492` | `world_1444` | Riferimento precedente |
|---|---|---|---|
| Scansione del catalogo scenari | 0,75 ms | 1,62 ms | 4.6: 0,58–1,41 ms |
| Avvio dello scenario | 15,8 ms | 848 ms | 4.6: 501 ms (mondo) |
| Scrittura del salvataggio | 44,2 ms | 1195 ms | 4.3: 1045 ms (mondo, 45 giorni) |
| Lettura dei metadati (riga dell'elenco) | 30,7 ms | 675 ms | 4.3: 610 ms |
| Caricamento e installazione | 48,6 ms | 936 ms | 4.3: 921 ms |
| Autosave (scrittura + verifica + rotazione) | 82,4 ms | 1857 ms | 4.4: circa 2,2 s (mondo) |
| Controllo di recupero | 16,9 ms | 596 ms | — |
| Dimensione del file | 1,0 MB | 18,7 MB | — |
| Picco di memoria del processo di test | 504 MB | | — |

Nel gioco reale, Release, primo frame di ogni pagina (minimo–massimo sulle 4 risoluzioni):

| Pagina | Tempo |
|---|---|
| pagina Scenari | 257–282 ms |
| pagina Carica dal menu (15 file) | 49–55 ms |
| pausa, prima apertura sulla mappa | 1,6–1,9 s (caricamento delle miniature, una volta per sessione) |
| pausa, seconda apertura | 3–9 ms |
| pagina Salva | 17–21 ms |

L'elenco dei salvataggi si legge su un altro thread: 14–17 file sono verificati in circa 0,22–0,24 s.

L'avvio di `world_1444` è più lento che nella 4.6 (848 contro 501 ms). La 4.8 aggiunge solo un id e un nome. La
differenza più probabile è il carico della macchina durante questa misura, eseguita dopo 2 ore di suite. Non è stata
indagata oltre e resta come osservazione (R-4.9-8).

Benchmark delle fasi precedenti, rieseguiti nella stessa sequenza, in `artifacts/phase-4.9/bench/`:

- 4.2: `bench_p42.json`
- 4.3: `bench_p43.json`
- 4.4: `bench_p44.json`
- 4.6: `bench_p46.json`
- 4.8: `bench_p48.json`

## P. Registro unificato delle riserve

Stati possibili:

- **Risolta**
- **Risolta parzialmente**
- **Accettata** (limite noto, scelta motivata)
- **Rinviata** (ad altra priorità)
- **Ancora aperta**

| ID | Fase | Descrizione | Gravità | Stato | Prova | Intervento 4.9 | Motivazione |
|---|---|---|---|---|---|---|---|
| R-4.1-1 | 4.1 | POSIX (`rename` + `fsync` della cartella) mai eseguito | media | Ancora aperta | — | nessuno | serve una build Linux in CI, mai eseguita (Fase 1) |
| R-4.1-2 | 4.1 | Checksum diverso al formato corrente = solo avviso | bassa | Accettata | 4.2 | nessuno | bloccare file buoni dopo correzioni legittime è peggio |
| R-4.1-3 | 4.1 | Errore della copia `.bak` ignorato | bassa | Accettata | 4.1 | nessuno | il file nuovo è già verificato prima della sostituzione |
| R-4.1-4 | 4.1 | `trade_flows` vuoto dopo il caricamento fino al mese successivo | bassa | Accettata | 4.1 | nessuno | solo interfaccia; la simulazione non lo legge |
| R-4.1-5 | 4.1/4.2 | Nessun test automatico del livello applicazione (`finish_load`) | media | Risolta parzialmente | percorso 7, script B | caricamenti falliti provati nel gioco con verifica automatica dello stato | il gioco non ha un'istanza senza finestra per gtest |
| R-4.1-6 | 4.1/4.4 | Memoria misurata solo come picco del processo | bassa | Accettata | sezione O | nessuno | sufficiente per la soglia di questa priorità |
| R-4.1-7 | 4.1 | Interruzione di corrente non verificabile | media | Ancora aperta | — | nessuno; non dichiarata come provata | serve hardware o una VM con spegnimento reale |
| R-4.2-1 | 4.2 | Formati diversi da 26 e 36 solo sintetici | media | Ancora aperta | sezione I | distinzione esplicita reali / sintetici | i file reali di quei formati non esistono più; da conservare un file a ogni nuovo formato |
| R-4.2-2 | 4.2 | Tesoro dei formati 1–15 diverso dal file (R3/R4 delle migrazioni) | bassa | Accettata | matrice 4.2 | nessuno | comportamento storico conservato; somma verificata |
| R-4.3-1 | 4.3 | Elenco letto per intero sul thread del gioco | media | Risolta (4.4) | 44 ms primo frame | — | spostato su un altro thread nella 4.4 |
| R-4.3-2 | 4.3/4.4 | Collegamenti simbolici non eseguiti | bassa | Ancora aperta | — | nessuno | privilegio mancante sull'account |
| R-4.3-3 | 4.3 | Catalogo non confronta lo SHA-256 dello scenario | bassa | Accettata | 4.3 | nessuno | gli avvisi arrivano al caricamento |
| R-4.3-4 | 4.3–4.8 | Prova manuale del proprietario non fatta | media | Rinviata → **Rinviata alla fine della macrofase** (decisione del proprietario, 16/12/2026) | — | — | la revisione dei rapporti 4.9/4.9B è stata favorevole; le prove manuali, compresi Alt+F4 con tastiera fisica (R-4.9B-4), si fanno alla fine della macrofase |
| R-4.3-5 | 4.3 | Script storici 2.13/2.14 non aggiornati | bassa | Accettata | — | nessuno | artefatti storici, fuori dalla suite |
| R-4.3-6 | 4.3 | Token `space.5` inesistente nella pagina Scenari | bassa | Ancora aperta | — | nessuno | estetico, non legato alla Priorità 3 |
| R-4.4-2 | 4.4 | Ribellione solo come condizione preparata | bassa | Accettata | 4.4 | nessuno | riguarda l'autosave durante eventi, già coperto da guerra e successione organiche |
| R-4.4-3 | 4.4 | 20 file grandi «Verifica in corso» per circa 13 s | media | Accettata | 0,24 s con 17 file misti | nessuno | non blocca il gioco; costo del controllo d'integrità completo |
| R-4.4-4 | 4.4 | Cache per data e dimensione: file cambiato con stessi valori mostra la riga vecchia | bassa | Accettata | 4.4 test 41 | nessuno | il caricamento lo rifiuta comunque |
| R-4.4-5 | 4.4 | Autosave mensili accorpati a velocità massima sul mondo | bassa | Accettata | 4.4 | nessuno | voluto, scritto nel log |
| R-4.4-6 | 4.4 | Chiusura attende l'autosave in corso (fino a circa 2 s) | bassa | Accettata | 4.4 | nessuno | evita file a metà |
| R-4.4-7 | 4.4 | Flussi abbandonati si accumulano | media | Accettata | sezione G, misurato | analisi e misura | il capitolato esclude la pulizia aggressiva; eliminabili dalla pagina Carica |
| R-4.4-8 | 4.4 | Più istanze sulla stessa cartella non gestite | media | Risolta parzialmente → **4.9B: Risolta parzialmente** | script D/E; 4.9B P3/P4 | sovrascrittura silenziosa bloccata; 4.9B: flusso e marker con proprietario (blocco fra processi) | 4.9B: le sessioni non si alternano più sullo stesso flusso; resta che la seconda sessione non ha il marker, quindi niente recupero se si chiude male (R-4.9B-3) |
| R-4.4-9 | 4.4 | Tempo trascorso nella domanda di recupero calcolato dalla data del file | bassa | Accettata | 4.4 | nessuno | detto così nel testo |
| R-4.5-1 | 4.5 | Eserciti e tesori espliciti provati solo con fixture | bassa | Rinviata | — | nessuno | nessuno scenario li usa ancora |
| R-4.5-2 | 4.5 | Testi e regole che dicono «1444» | bassa | Rinviata | — | nessuno | cambiare le note cambia le checksum; da fare con il prossimo scenario |
| R-4.5-3 | 4.5 | Laboratorio ed esportatore sulla sequenza precedente | bassa | Accettata | 4.5 test 29–31 | nessuno | stato identico |
| R-4.5-4 | 4.5 | Moduli nello stesso `campaign.json` | bassa | Rinviata | — | nessuno | richiede lo schema 2 |
| R-4.5-6 | 4.5 | Una sola geografia caricata all'avvio | media | Rinviata | — | nessuno | priorità successiva |
| R-4.6-1 | 4.6 | Scenario regionale, non mondiale | media | Accettata | percorso 5 | confini verificati dopo salvataggio | scelta di contenuto della 4.6 |
| R-4.6-2 | 4.6/4.7 | Sicilia e Sardegna senza stemma | bassa | Ancora aperta | — | nessuno | dati araldici, fuori dalla Priorità 3 |
| R-4.6-3 | 4.5/4.6 | Dati non rivisti da una persona | media | Rinviata | — | nessuno | revisione umana dei dati storici |
| R-4.6-6 | 4.6 | Nessuno scenario al 1618, 1648, 1700, 1815 | media | Rinviata | — | nessuno | contenuto, non infrastruttura |
| R-4.7-2 | 4.7 | Flotte e dinastie assenti dallo schema dello scenario | bassa | Rinviata | — | nessuno | schema 2 |
| R-4.7-3 | 4.7 | Nomi moderni sopra le aree grigie | bassa | Ancora aperta | — | nessuno | etichette precedenti alla 4.7 |
| R-4.7-7 | 4.7 | Test 35 (avvio fallito) solo logico | bassa | Risolta parzialmente | percorso 1 | — | l'errore di avvio non si provoca dal gioco senza modificare i dati |
| R-4.8-1 | 4.8 | Rinomina scritta solo al salvataggio successivo | media | Risolta parzialmente | script A, `quit_unsaved_name` | avviso «Nuovo nome non ancora salvato…» nell'intestazione e nelle domande d'uscita e di abbandono | scrivere subito il nome riscriverebbe un salvataggio senza che il giocatore lo chieda; la chiusura con la X della finestra sulla mappa esce ancora senza domanda (R-4.9-1). **4.9B:** ogni uscita ora chiede, il nome non salvato compreso → Risolta per la perdita silenziosa |
| R-4.8-2 | 4.8 | Nome legacy ricavato, definitivo solo dopo un salvataggio | bassa | Risolta | script C, `legacy_save_page` | etichetta «(nome provvisorio)» finché non viene salvato | — |
| R-4.8-3 | 4.8 | Unicità del nome solo sui salvataggi dell'elenco corrente | bassa | Accettata | — | nessuno | i nomi doppi non creano ambiguità: i file sono distinti per id e per nome di file |
| R-4.8-4 | 4.8 | Nessuna ramificazione; due sessioni con lo stesso id | media | Risolta parzialmente (invariato in 4.9B) | percorso 8, script D/E; 4.9B P1–P4 | significato dell'id definito; sovrascrittura silenziosa bloccata; 4.9B: anche per F5 e autosave | la ramificazione è esclusa dal capitolato |
| R-4.8-5 | 4.8 | Stati `Damaged`/`Inconsistent` riscritti così come sono | bassa | Accettata | — | nessuno | nessuno strumento di riparazione previsto |
| R-4.8-6 | 4.8 | Id del salvataggio = impronta d'integrità | bassa | Accettata | — | nessuno | scelta di progetto |
| R-4.8-7 | 4.8 | Test 35 della 4.8 solo logico | bassa | Risolta | script B | caricamenti falliti nel gioco | — |
| R-4.8-8 | 4.8 | Prove nel gioco con la build CI | media | Risolta | sezione K | tutte le prove finali con la Release, 4 risoluzioni | — |
| R-4.9-1 | 4.9 | Chiusura con la X della finestra sulla mappa: nessuna domanda, nome non salvato perso | media | Ancora aperta → **Risolta (4.9B)** | 4.9B script C (X, Alt+F4, menu, abbandono) | 4.9B: una sola domanda per tutte le uscite | — |
| R-4.9-2 | 4.9 | Primo F5 della sessione senza controllo d'impronta | bassa | Accettata → **Risolta (4.9B)** | 4.9B P1/P2 | 4.9B: un file sconosciuto alla sessione fa sempre chiedere | — |
| R-4.9-3 | 4.9 | Finestra di pochi ms fra controllo e scrittura | bassa | Accettata → **Risolta (4.9B)** | test `SaveSafety49B.*`, 4.9B P2 | 4.9B: controllo e scrittura sotto un blocco fra processi | vale fra sessioni del gioco; un altro programma non prende il blocco (R-4.9B-1) |
| R-4.9-4 | 4.9 | Messaggi di sistema in inglese («Permission denied») e nome di file con iniziale maiuscola negli avvisi | bassa | Ancora aperta | screenshot `write_failed` | nessuno | precedente; testo, non dati |
| R-4.9-5 | 4.9 | La partita osservatore dietro il menu riceve un'identità | bassa | Accettata | — | — | non viene salvata se il giocatore non lo chiede |
| R-4.9-6 | 4.9 | Una campagna ripresa in più sessioni ha più flussi di autosave | bassa | Accettata | sezione G | — | il flusso è per sessione per costruzione (4.4) |
| R-4.9-7 | 4.9 | `riferimenti.json` appare caricabile nell'elenco | bassa | Accettata | percorso 7 | — | l'elenco legge solo l'intestazione; il caricamento lo rifiuta senza danni |
| R-4.9-8 | 4.9 | Avvio di `world_1444` misurato a 848 ms contro 501 ms della 4.6 | bassa | Ancora aperta | sezione O | nessuno | probabile rumore della macchina; da rimisurare a macchina scarica |

Riserve aggiunte dalla fase 4.9B (dettagli in `PHASE_4_9B_SAVE_SAFETY_REPORT.md`, sezione L):

| ID | Fase | Descrizione | Gravità | Stato |
|---|---|---|---|---|
| R-4.9B-1 | 4.9B | Il blocco protegge solo fra sessioni del gioco; un altro programma che modifica il file nella finestra fra controllo e scrittura non viene fermato | bassa | Accettata |
| R-4.9B-2 | 4.9B | Blocchi POSIX (`flock`) scritti ma mai eseguiti | media | Ancora aperta |
| R-4.9B-3 | 4.9B | La seconda sessione sulla stessa cartella non tiene il marker: se si chiude male, nessuna domanda di recupero | bassa | Accettata |
| R-4.9B-4 | 4.9B | Alt+F4 provato con messaggi di sistema inviati alla finestra, non con una tastiera fisica | bassa | Accettata |
| R-4.9B-5 | 4.9B | Il primo F5 di una nuova sessione sopra un quicksave più vecchio chiede sempre | bassa | Accettata |
| R-4.9B-6 | 4.9B | Attesa del blocco fino a 10 s, poi rifiuto | bassa | Accettata |
| R-4.9B-7 | 4.9B | Uscita dal menu con partita aperta provata solo tramite il comando di script `scene menu` | bassa | Accettata |

## Q. File modificati in questa fase

Sorgenti:

- `src/sim/save.cpp`: involucro `open_save`, controllo del tipo di `$format`.
- `src/game/save_catalog.hpp`, `src/game/save_catalog.cpp`: `save_unchanged`; titolo dal nome del file per le righe
  non caricabili.
- `src/game/autosave.hpp`: `SaveWriteResult::stamp`.
- `src/app/application.hpp`, `src/app/application.cpp`: impronte conosciute, stati del nome (non salvato, provvisorio).
- `src/app/save_ui.cpp`: scrittura condizionata, domanda «Sovrascrivi comunque», avviso del nome, messaggi d'errore, etichette della scheda di caricamento che vanno a capo.
- `src/app/menu_ui.cpp`: avviso del nome nelle domande d'uscita e d'abbandono, F5 condizionato.
- `src/app/editor_mode.cpp`: comandi di script `game`, `file`, `write-fault`, `load-ui`, `expect-error`,
  `expect-result`, `touch`, `wait-for`, `first-frame`, `campaign expect-file`.

Test:

- `tests/test_integration_p49.cpp` (nuovo).
- `tests/CMakeLists.txt`.
- `tests/test_save_catalog.cpp`: titolo di un file danneggiato.

Documenti:

- `docs/simulation.md`: significato dell'id, sessioni concorrenti, letture difettose.
- `ROADMAP.md`.
- Questo rapporto.

Artefatti: `artifacts/phase-4.9/` (script, log, benchmark, screenshot).

Il resto delle modifiche locali del repository viene da fasi precedenti non ancora committate ed è stato conservato
senza toccarlo.

## R. Problemi non risolti

1. ~~**Chiusura con la X della finestra** sulla mappa: esce senza domanda e un nome non salvato si perde (R-4.9-1).~~
   Corretto nella 4.9B.
2. **POSIX e interruzione di corrente** non provati (R-4.1-1, R-4.1-7, R-4.9B-2).
3. **Fixture sintetiche** per i formati diversi da 26 e 36 (R-4.2-1).
4. ~~**Più sessioni sullo stesso flusso di autosave** si alternano; nessun blocco fra processi (R-4.4-8).~~ Corretto
   nella 4.9B; resta R-4.9B-3.
5. **Collegamenti simbolici** non eseguiti (R-4.3-2).
6. **Prova manuale del proprietario** non fatta (R-4.3-4): rinviata alla fine della macrofase.

## S. Giudizio finale sulla Priorità 3

**Aggiornamento 4.9B:** il giudizio qui sotto era quello proposto alla fine della 4.9. Dopo la revisione del
proprietario la fase 4.9B ha corretto F5, autosave fra sessioni e chiusura della finestra. La Priorità 3 **non è
dichiarata completata**: la dichiarazione spetta al proprietario dopo la revisione di questo rapporto e di
`PHASE_4_9B_SAVE_SAFETY_REPORT.md`.

**Aggiornamento finale (16 dicembre 2026):**

- la revisione della 4.9B è stata favorevole;
- l'ultima suite CI completa sul codice definitivo, con build pulita, è passata: 1951 test, 1932 superati, 19 saltati,
  0 falliti, 0 disattivati (rapporto 4.9B, sezione N).

**Priorità 3: completata con riserve**, in attesa delle prove manuali del proprietario (R-4.3-4), rinviate alla fine
della macrofase.

Giudizio originale della 4.9: **Completata con riserve.**

Criteri soddisfatti:

- Il percorso campagna completo (scenario → nazione → partita → salvataggio → caricamento → prosecuzione) funziona nei
  tre scenari, nel gioco reale e nei test.
- Checksum invariate e roundtrip identici.
- Nessun file malformato chiude il gioco o tocca la partita in corso; l'unico caso che lo faceva è stato corretto.
- Un errore di scrittura non distrugge mai il salvataggio precedente.
- Un salvataggio cambiato da un'altra sessione non viene sovrascritto in silenzio.
- Formato 36 invariato; matrice di compatibilità passata.
- Suite CI e Release pulite, 0 falliti.

Le riserve aperte sono registrate nella sezione P. Nessuna può causare la perdita silenziosa di un salvataggio
esistente. L'unica perdita silenziosa rimasta riguarda un **nome non ancora salvato** con la chiusura dalla X della
finestra (R-4.9-1).

La dichiarazione resta subordinata alla revisione del proprietario, compresa la prova manuale (R-4.3-4).
