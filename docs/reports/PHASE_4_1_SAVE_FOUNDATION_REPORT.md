# Fase 4.1 — Architettura e affidabilità dei salvataggi

Rapporto della fase 4.1 (Priorità 4). Data: 9 dicembre 2026. Brief: «AETERNUM — FASE 4.1 — Architettura e affidabilità
dei salvataggi». Nessun commit, nessun push, nessun cambio di branch (`main`), nessun `reset` o `clean`. Le modifiche
locali preesistenti sono intatte (`git status`: 148 voci a fine ED-3.9 e all'inizio di 4.1, 151 alla fine: il nuovo test, questo report e
`src/app/save_ui.cpp`, che prima non aveva modifiche locali; `artifacts/` è escluso da git). Nessun
salvataggio personale toccato: test, simulatore e gioco hanno scritto solo in cartelle temporanee (`%TEMP%`, `--saves`).
Nessun processo del gioco o del simulatore lasciato attivo. Fase 4.2 non iniziata.

Confronto iniziale con ED-3.9: il repository corrispondeva allo stato documentato (148 voci, formato 36, stessi file).
Una differenza è emersa nelle prove di continuità: il binario usato da ED-3.9 per campagne e benchmark non era quello
finale (D5). Il rapporto ED-3.9 ha ora una rettifica in testa.

## A. Verdetto

**Completata con riserve.**

Il sistema esistente era già solido: formato versionato, SHA-256 del contenuto, scrittura su file temporaneo con
rilettura e copia `.bak`, caricamento in una `Simulation` nuova. La fase lo consolida, senza un secondo sistema e senza
cambiare il formato (resta 36). Correzioni principali:

- un caricamento che fallisce durante la ricostruzione non distrugge più la partita in corso (D1, il difetto più grave);
- id ripetuti, file vuoti e file enormi sono rifiutati prima di diventare una partita (D2, D3);
- la sostituzione del file è durevole anche dopo un'interruzione di corrente (D4);
- un trasferimento di tesoro fra Stati con la stessa valuta non perde più qualche unità (D6, introdotto da ED-3.9).

Riserve (sezione L): il percorso POSIX non è provato su questa macchina; una differenza di checksum al formato corrente
resta un avviso; nessun test automatico del livello applicazione (`finish_load`), solo una prova reale con script.

## B. Architettura precedente

File: `src/sim/save.{hpp,cpp}` (formato, scrittura, lettura, migrazioni), `src/sim/engine.{hpp,cpp}` (installazione dei
sistemi), `src/app/application.cpp` e `src/app/save_ui.cpp` (gioco), `src/sim/main.cpp` (simulatore `--roundtrip-at`).

Flusso di scrittura:

1. **Istantanea.** `save_text` serializza lo stato nel thread della simulazione, fra due giorni (mai a metà di un
   giorno): il testo è un'istantanea immutabile. Il gioco la scrive poi su un altro thread (`write_save_text`).
2. **Sigillo.** `meta.integrity` = SHA-256 del testo con quel campo vuoto; `meta.checksum` = `Simulation::checksum()`.
3. **Scrittura atomica.** `partita.json.tmp`, `fflush` + `_commit`/`fsync`, rilettura e confronto byte per byte, copia
   del file precedente in `.bak`, rinomina su `partita.json`. Errori tradotti in parole (disco pieno, cartella negata).
   Guasti iniettabili nei test: `save_testing::inject_write_fault` (DiskFull, Denied, Interrupted, Rename).

Flusso di lettura:

1. `open_save`: leggibile, JSON completo, nome del formato, numero di formato (più nuovo = mai aperto per forza),
   integrità SHA-256, migrazione in memoria (1 → 36), campi obbligatori, scenario presente. Ogni problema ha un
   `SaveProblem` e parole proprie.
2. `load_save`: mondo ricostruito dallo scenario in una `Simulation` **nuova**, stato letto sopra, riferimenti
   controllati, `check_invariants`, confronto del checksum (avviso se diverso).
3. Il chiamante installava poi regole e sistemi (`install_core_rules`, `install_engine_systems`), che ricostruiscono i
   dati derivati (indici della cronologia, memoria strategica, nomi dei luoghi, grafi).

Il punto debole era il passo 3: nel gioco avveniva **dopo** aver sostituito la partita in corso (D1).

Determinismo: il generatore casuale non ha stato (`Rng::stream(seed, sistema, giorno)`), quindi basta salvare il seme.
Il checksum include il testo del registro, non l'araldica né la cronologia (che hanno test propri).

## C. Inventario dei dati persistenti

**Salvati** (tutto ciò che la simulazione legge per decidere il giorno dopo): data, seme, giocatore; Stati (tesoro,
valuta, governo, identità, legittimità, stabilità, relazioni); province (proprietario, controllo, edifici, popolazione,
economia, rivolte); personaggi, casate, successioni; eserciti, ordini di marcia **con il percorso** (formato 35),
assedi, occupazioni; guerre, trattati, alleanze, vassallaggi, riconoscimenti; ribellioni e guerre civili; Stati nati in
partita e loro storia; araldica dinamica; cronologia (formato 34); piani strategici (formato 36); mercati, valute,
prezzi, scorte, mercanti; eventi programmati e flag degli eventi di corte; registro.

**Derivati, ricostruiti al caricamento** (da `install_engine_systems`, ora dentro `complete_load`):

| Dato | Da dove si ricostruisce |
|---|---|
| indici della cronologia | `index_chronicle` dalla cronologia salvata |
| `strategic_memory` | dalla cronologia |
| `place_names` | dalla mappa |
| `geography`, grafi di movimento | dalla mappa e dalle regole |
| `diplomacy_rules`, `dynasty_rules`, `strategy_rules`, `war_city_config` | dai file di regole |
| percorso di un ordine senza percorso (formati < 35) | ricalcolato il primo giorno |

**Temporanei o diagnostici, mai salvati** (nessun sistema li legge per decidere): `ai_diagnostics`,
`campaign_diagnostics`, `supply_diagnostics`, `logistics_stats`, `war_stats`, `telemetry`, `trace_money`,
`peace_drafts` (bozze dell'interfaccia), `scorch_confirming` (conferma dell'interfaccia), `capital_falls` (riempito e
svuotato nello stesso giorno da `war_crown_fall`), `trade_flows` (solo interfaccia: vuoto fino al mese successivo al
caricamento).

Verifica: `SaveSystem.RoundTripOfAWholeGame` confronta l'intero JSON dello stato prima e dopo; il nuovo
`SaveFoundation.CompleteLoadKeeps…` fa lo stesso dopo la ricostruzione completa e poi fa avanzare le due partite.

## D. Problemi trovati

| # | Problema | Causa | File | Gravità | Riproducibilità |
|---|---|---|---|---|---|
| D1 | Un caricamento fallito durante la ricostruzione distruggeva la partita in corso | `finish_load` chiamava `reset_campaign()` e sostituiva la simulazione **prima** di installare i sistemi; nessuna eccezione catturata, risultato dell'installazione ignorato, invarianti non ricontrollati dopo la ricostruzione | `src/app/application.cpp`, `src/app/save_ui.cpp`, `src/sim/main.cpp` | P0 (perdita della partita) | sempre, con un file che supera `load_save` ma non l'installazione (es. un riferimento rotto che solo i sistemi rilevano); riprodotto nel test `AFailedCompletion…` |
| D2 | Un id ripetuto in un registro veniva accettato e un elemento spariva in silenzio | lettura in mappe per id: il secondo sovrascrive il primo | `src/sim/save.cpp` | P1 (perdita silenziosa di dati) | sempre, con un file modificato e risigillato; 0 casi nei 3 salvataggi reali da 100 anni (circa 1000 registri ciascuno) |
| D3 | Nessun limite di dimensione; file vuoto senza dettaglio | `open_save` leggeva tutto in memoria; un `bad_alloc` poteva uscire da `open_save` e da `list_saves` | `src/sim/save.cpp` | P2 | sempre, con un file enorme |
| D4 | Rinomina non durevole | `fs::rename` senza `MOVEFILE_WRITE_THROUGH` (Windows) né `fsync` della cartella (POSIX): dopo un'interruzione di corrente la rinomina poteva non esserci | `src/sim/save.cpp` | P2 | solo con un'interruzione di corrente, non riproducibile in test |
| D5 | Binario di ED-3.9 non aggiornato | `sim39.exe` era una copia di una build incrementale precedente all'installazione di `place_names`; poiché il testo del registro è nel checksum («Chiang Rai» contro «Tha Chiang Rai»), i checksum del codice finale divergono dal 1446-06-01 | rapporto ED-3.9 | documentale | trovato bisecando la divergenza (giorni 2000…16000, poi 863…884, poi diff del registro); a giorno 18262 solo 16 stringhe diverse, nessun numero o struttura (`structdiff.js`) |
| D6 | Tesoro arrotondato due volte fra Stati con la stessa valuta | ED-3.9 converte sempre in unità di conto e ritorno (`muldiv`, arrotondamento a metà): con un tasso diverso da 1 qualche unità cambia | `src/sim/state_formation.cpp` | P3 (dato salvato, piccolo) | sempre, in una dissoluzione o unione fra Stati della stessa valuta; test `S29d` |

## E. Correzioni

- **D1.** Nuova `sim::complete_load(loaded, rules, map, graph, error)` in `src/sim/engine.{hpp,cpp}`: seconda metà del
  caricamento (la prima è `load_save`), eseguita sulla partita caricata **prima** che sostituisca qualcosa. Installa
  regole e sistemi dentro `try`, poi ricontrolla gli invarianti sui dati ricostruiti; se qualcosa fallisce restituisce
  `false` con il motivo. `Application::finish_load` ora restituisce `bool` e la chiama prima di `reset_campaign()` e
  della sostituzione; `poll_load_job` mostra l'errore con l'interfaccia di fallimento già esistente. Il simulatore
  (`--roundtrip-at`) usa la stessa funzione. I sistemi non tengono puntatori alla `Simulation` (le chiusure catturano
  regole e grafi per valore): installarli e poi spostare la partita è sicuro, e il test lo verifica avanzando 90 giorni.
- **D2.** `repeated_id` in `save.cpp`: cerca negli array fino a profondità 3 i cui elementi sono oggetti con `"id"`;
  `load_save` rifiuta il file con «salvataggio non valido: id X ripetuto in …».
- **D3.** `kMaxSaveBytes` = 1 GiB (circa 20 volte un salvataggio da 100 anni, 42 MB) in `save.hpp`. `open_save` controlla
  la dimensione prima di leggere: 0 byte → «file vuoto»; oltre il limite → rifiutato senza leggerlo; `bad_alloc`
  durante lettura o analisi → «memoria insufficiente per leggerlo». Tutti come `SaveProblem::Damaged`.
- **D4.** `replace_file` in `save.cpp`: su Windows `MoveFileExW` con `MOVEFILE_REPLACE_EXISTING |
  MOVEFILE_WRITE_THROUGH`; su POSIX `rename` e poi `fsync` della cartella.
- **D5.** Rettifica in testa a `docs/reports/ED_3_9_RESERVATION_CLOSURE_REPORT.md`; le campagne sono state rifatte con il
  codice attuale (sezione H) e il benchmark usa ora il binario finale di ED-3.9 (sezione K).
- **D6.** `treasury_for` in `state_formation.cpp`: con la stessa valuta l'importo passa intatto; con valute diverse la
  conversione di ED-3.9 resta. Usata nella dissoluzione e nell'unione.

Nessuna modifica alla simulazione per facilitare il salvataggio; nessuna dipendenza nuova; formato invariato.

## F. Scrittura

Processo (invariato salvo la rinomina): istantanea fra due giorni → testo sigillato (SHA-256) → `.tmp` → flush su disco
→ rilettura e confronto → copia del file precedente in `.bak` → sostituzione durevole (D4). Nulla è dichiarato salvato
prima che il file sia al suo posto.

Il salvataggio precedente è protetto in due modi: il file vero viene sostituito solo dalla rinomina finale, e la copia
`.bak` resta. Un `.tmp` lasciato da un'interruzione non è mai elencato come salvataggio e il salvataggio successivo lo
rimpiazza (test nuovo).

Guasti iniettati (`SaveSystem.FailedWritesLeaveThePreviousSaveUntouched`): disco pieno, cartella negata, scrittura
interrotta, rinomina fallita. In ogni caso il file precedente è identico byte per byte e l'errore è in parole.

Prova reale nel gioco (binario CI, `--editor-script`, `--saves` in `%TEMP%`): nuova partita, avanzare 30 giorni,
`save p41` («scritto e verificato in 1071 ms»), avanzare 10, `load p41` riuscito, `load troncato` rifiutato con «File
danneggiato o incompleto: non è un JSON completo…». Lo script si ferma al comando fallito con codice 1, come previsto.

## G. Caricamento

Validazione prima di toccare la partita, in quest'ordine:

| Controllo | Dove | Esito se fallisce |
|---|---|---|
| file leggibile | `open_save` | Unreadable |
| dimensione 0 o oltre 1 GiB | `open_save` (nuovo) | Damaged, con il dettaglio |
| JSON completo (troncato, corrotto) | `open_save` | Damaged |
| è un salvataggio di AETERNUM | `open_save` | NotASave |
| formato noto, non più nuovo | `open_save` | NewerFormat / UnknownFormat |
| integrità SHA-256 | `open_save` | IntegrityFailed |
| migrazione in memoria e campi obbligatori | `open_save` | MissingFields |
| scenario presente | `open_save` | MissingScenario |
| id ripetuti | `load_save` (nuovo) | errore con l'id e il registro |
| riferimenti a Stati, province, personaggi inesistenti | `load_save` | errore con il riferimento |
| invarianti dello stato letto | `load_save` | errore |
| installazione dei sistemi e invarianti dopo la ricostruzione | `complete_load` (nuovo) | errore |
| checksum dello stato | `load_save` | **avviso** (riserva L) |

Staging: tutto avviene in una `Simulation` nuova; la partita in corso viene sostituita solo dopo l'ultimo controllo.
Il file non viene mai scritto durante il caricamento. Un fallimento lascia partita, file e interfaccia come prima
(test `AFailedCompletionIsRefused…`: checksum della partita in corso e byte del file invariati).

Integrità e checksum sono due cose diverse: l'integrità dice se il file è quello scritto; il checksum dice se lo stato
ricostruito è quello salvato. Metadati presenti: format, game_version, scenario, scenario_sha256, player, game_date,
saved_at, label, kind, name, play_seconds, seed, checksum, integrity.

## H. Continuità

| Prova | Esito |
|---|---|
| 3 campagne da 100 anni (semi 1444, 7, 2026), salvate e ricaricate al giorno 18262 | uscita 0, 1200 mesi controllati, 0 violazioni, checksum uguale prima e dopo il ricaricamento |
| stesse campagne senza caricamento (stesso codice) | checksum finale identico: 1444 `03da4e12d678c467`, 7 `9958c969153407b3`, 2026 `5ce2ef48eb90f7b0` |
| ricaricamento a 365 e 3650 giorni, poi +365 / +3650 | identico alla partita mai salvata |
| `Continuity37B` (8 caricamenti per seme, 3 semi: successione, trasferimento, guerra) | superato |
| `Continuity37B` lungo (`AETERNUM_CONTINUITY_LONG=1`): 14 caricamenti per seme, 3 semi, 730 giorni | superato (326 s) |
| `SaveFoundation.CompleteLoadKeeps…`: stato JSON identico dopo la ricostruzione, poi 90 giorni | identico |
| `SaveFoundation.ASuccessionTheDayAfter…`: salvato il giorno prima della prima successione dopo il giorno 40 (seme 1453) | stessa successione, stesso sovrano, stessa cronologia, stesso checksum |

Ricerca della prima divergenza: quando le campagne caricate a metà non coincidevano con quelle di ED-3.9, la bisezione
(per giorni, poi diff del registro e confronto strutturale dei salvataggi) ha portato al giorno 884 e al binario non
aggiornato di ED-3.9 (D5), non a un difetto del salvataggio.

Nota: le 3 campagne da 100 anni sono state eseguite prima della correzione D6. D6 agisce solo su dissoluzioni e unioni,
e nessuno Stato si scioglie o si unisce da solo in queste campagne (come in ED-3.8 e ED-3.9); il confronto A/B a 1826
giorni (sezione K) dà checksum identici fra ED-3.9 finale e 4.1 in tutte le 20 esecuzioni.

Prove in `artifacts/phase-4.1/`: `campaigns/` (`c_*.txt` con il ricaricamento, `plain_*.txt` senza), `bisection/`
(checksum ogni 2000 giorni dei due binari, registri al giorno 884, ricaricamento a 365 e 3650 giorni contro la partita
mai salvata), `scripts/` (`bench_ab41.ps1`, `structdiff.js`, lo script del gioco), `logs/`. I salvataggi da 42 MB
usati per il confronto strutturale non sono archiviati.

Test A–L del brief, tutti eseguiti in cartelle temporanee:

| | Situazione | Test |
|---|---|---|
| A | partita iniziale | `SaveSystem.RoundTripOfAWholeGameKeepsEveryPersistentField`, `SaveFoundation.CompleteLoadKeeps…` |
| B | campagna avanzata | `Continuity37B.*`, campagne da 100 anni (sopra) |
| C | esercito in marcia | `Military.SavedArmiesResumeTheirMarch`, `Continuity37B.ARouteAfterLoading…` |
| D | guerra | `WarWhole.EverythingSurvivesASave`, `WarWhole.RealASaveInTheMiddleOfAWar…`, `Continuity37B.AWarDeclared…` |
| E | rivolta e guerra civile | `Rebellion.S23_ACivilWarSurvivesASave`, `Continuity38.ForcedASaveDuringARevoltInArms…` (evento forzato, solo test) |
| F | successione | `SaveFoundation.ASuccessionTheDayAfterTheLoadHappensTheSame` (nuovo) |
| G | diplomazia | `WarPeace.ATreatyAtWorkSurvivesASave`, `Continuity38.ForcedATreatyPastItsTerm…` (forzato) |
| H | Stato dinamico | `StateFormation.S44_S45_S46_DynamicStatesSurviveASave` |
| I | cronologia e IA | `Continuity37B.TheChronicleComesBackWhole…`, `Continuity38.PlansAndRelationsComeBackWhole…`, `HeraldryEvolution.P10_I36…` |
| J | ripetizione | `Continuity37B` (8 e 14 caricamenti consecutivi), `SaveFoundation.CompleteLoadKeeps…` |
| K | caricamento fallito | `SaveSystem.EveryBadFile…`, `SaveSystem.MissingReferences…`, `SaveFoundation.AFailedCompletion…`, `…ARepeatedId…`, `…AFileTooBigOrEmpty…` (nuovi) |
| L | scrittura fallita | `SaveSystem.FailedWritesLeaveThePreviousSaveUntouched`, `SaveFoundation.AHalfWrittenTemporaryFile…` (nuovo) |

## I. Compatibilità

Formato invariato: **36**. Nessun checksum cambiato per scelta: le uniche differenze possibili vengono da D6
(dissoluzioni e unioni fra Stati della stessa valuta).

| Formato | Prova | Esito |
|---|---|---|
| 1 | `Save.FormatOneIsMigrated` | migrato e caricato |
| 26 | `SaveSystem.Format26IsMigratedInMemory…`, `SaveSystem.TheFormat26FixtureLoads` | migrato in memoria, file intatto |
| 29 | `StateFormation.S44b_AFormat29SaveLoads` | migrato e caricato |
| 30 | `HeraldryEvolution.U37_AFormat30SaveIsMigrated` | migrato e caricato |
| 33 | `Chronicle37.Format34KeepsTheHistoryAndFormat33IsRebuilt…` | cronologia ricostruita senza inventare |
| 34 (eserciti in marcia, avviso sul percorso ricalcolato) | `Continuity37B.AFormat34SaveLoadsAndARouteThatDoesNotFitIsFoundAgain` | migrato, avviso presente |
| 35 | `Continuity38.AFormat35SaveLoadsAndItsPlansAreChosenAgain` | migrato e caricato |
| 36 | tutti gli altri | caricato |

## J. Test

Nuovi: `tests/test_save_foundation.cpp` (6 test + 1 benchmark condizionato), `StateFormation.S29d` (D6).

Verifiche finali, dopo l'ultima modifica al codice, una dopo l'altra (mai in parallelo):

| Configurazione | Build | Test eseguiti | Passati | Saltati | Falliti | Tempo |
|---|---|---:|---:|---:|---:|---:|
| CI (`build/ci`, `--clean-first`) | 889 passi, uscita 0 | 1716 (247 suite) | 1705 | 11 | 0 | 1060 s |
| Release (`build/release`, `--clean-first`) | 889 passi, uscita 0 | 1716 (247 suite) | 1705 | 11 | 0 | 1061 s |

Ultima modifica al codice: la correzione del banco P41 (sezione K). Dopo di essa, in quest'ordine: build CI pulita,
suite CI, build Release pulita, benchmark P41, suite Release. Il giro precedente (prima di quella correzione) aveva dato
gli stessi conteggi in entrambe le configurazioni.

Warning: 10 per build, tutti in codice di terze parti (SDL3: variabili non usate; googletest: conversione `char8_t`).
Nessuno nel codice di AETERNUM.

I test saltati sono tutti condizionati da una variabile d'ambiente, per scelta:

| Test | Perché | Variabile |
|---|---|---|
| `SaveFoundationBench.StepsOfASaveAndALoad` (nuovo) | benchmark | `AETERNUM_P41_BENCH` |
| 8 benchmark: `bench_rebellion_balance`, `bench_strategy`, `bench_chronicle`, `bench_diplomacy`, `bench_territory`, `bench_heraldry`, `bench_state_formation`, `bench_rebellion` | benchmark | ognuno la sua |
| `Continuity37B.ProbeFirstDivergenceAfterLoading` | diagnostica | `AETERNUM_CONTINUITY_PROBE` |
| `Grib.ReadsARealEra5FileWhenOneIsGiven` | serve un file ERA5 esterno | `AETERNUM_GRIB_SAMPLE` |

Rispetto a ED-3.9 (1708 test, 10 saltati): +7 test di `test_save_foundation.cpp`, +1 `S29d`; +1 saltato (il nuovo
benchmark). Il benchmark P41 è stato eseguito a parte (sezione K). La continuità lunga
(`AETERNUM_CONTINUITY_LONG=1`) è stata eseguita a parte sulla build CI (sezione H).

## K. Benchmark

Macchina: Intel Core i7-12700 (20 thread logici), Windows 11 Pro. Build Release pulite. Mediana, minimo e massimo
su 5 esecuzioni.

**1. Simulatore, ED-3.9 finale contro 4.1** (`artifacts/phase-4.1/scripts/bench_ab41.ps1`; 1826 giorni, seme 1444;
«ricaricamento» = `--roundtrip-at`, salvataggio e ricaricamento a metà). `sim39final.exe` è la copia del binario
Release finale di ED-3.9, presa prima di ricompilare per 4.1.

| Binario | Modo | Tempo mediano (min–max) | Picco di memoria | Checksum |
|---|---|---:|---:|---|
| ED-3.9 | senza salvataggio | 15,21 s (15,21–17,24) | 412 MB | `0bb116b1ae27554a` |
| 4.1 | senza salvataggio | 15,22 s (14,99–15,85) | 412 MB | `0bb116b1ae27554a` |
| ED-3.9 | con ricaricamento | 17,99 s (17,38–18,25) | 509 MB | `0bb116b1ae27554a` |
| 4.1 | con ricaricamento | 18,01 s (17,17–18,06) | 509 MB | `0bb116b1ae27554a` |

Nessuna differenza di tempo o di memoria; stesso checksum in tutte le 20 esecuzioni. La memoria è il picco del
processo (riserva L6): il ricaricamento costa circa 97 MB perché per un momento convivono due partite.

**2. Fasi di un salvataggio e di un caricamento** (`SaveFoundationBench.StepsOfASaveAndALoad`, build Release, seme
1444). Ogni caso simula una volta, poi misura 5 cicli completi; ogni ciclo verifica che il checksum ricaricato sia
quello salvato.

| Caso | Giorni | Stati (nati in partita) | Eventi di cronologia | Personaggi | File MB | Serializzazione ms | Scrittura e verifica ms | Lettura, validazione, deserializzazione ms | Sistemi, ricostruzione, invarianti ms |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| iniziale | 0 | 300 (+0) | 277 | 7466 | 17,9 | 820 (669–987) | 239 (138–256) | 944 (764–1027) | 9 (9–11) |
| 5 anni | 1826 | 300 (+0) | 766 | 9850 | 22,5 | 1026 (1014–1054) | 289 (259–320) | 1125 (1107–1155) | 13 (13–16) |
| 50 anni (cronologia grande) | 18263 | 300 (+0) | 3039 | 19670 | 39,7 | 1911 (1874–2080) | 521 (408–634) | 1993 (1966–2032) | 23 (22–25) |
| 5 anni, 30 Stati nuovi (forzati, solo banco) | 1826 | 330 (+30) | 946 | 10955 | 24,6 | 1098 (1094–1137) | 333 (322–2261) | 1188 (1180–1215) | 15 (15–16) |

Lettura dei numeri:
- il costo cresce con la dimensione del file, circa 50 ms per MB in lettura e in serializzazione;
- `complete_load` (nuovo) costa 9–23 ms, l'1 % del caricamento;
- la scrittura con rilettura e confronto è la parte più breve, perché il testo è già pronto;
- il massimo di 2261 ms in un ciclo dei 30 Stati è un'esecuzione isolata (le altre 4 restano tra 322 e 333 ms): un
  ritardo del disco, non riprodotto.

Nel gioco la serializzazione avviene nel thread della simulazione (la partita si ferma per circa 1–2 s); scrittura e
verifica avvengono su un altro thread.

Il caso con molti Stati nati in partita, alla prima esecuzione, ne fondava 0: la secessione forzata chiedeva una sola
provincia e le regole ne vogliono almeno 2 contigue. Il banco ora sceglie 2 province confinanti e **fallisce** se non
fonda il numero dichiarato. Le verifiche finali (sezione J) sono state rifatte dopo questa correzione.

## L. Problemi residui

1. **POSIX non provato.** Il ramo `rename` + `fsync` della cartella compila solo fuori da Windows; questa macchina non lo
   esegue. Raccomandazione: una build Linux in CI.
2. **Checksum diverso = avviso.** Al formato corrente un checksum diverso dopo il caricamento è solo un avviso, come
   prima. Renderlo un errore rischia di bloccare file buoni dopo una correzione legittima del codice (come D6); è una
   scelta da fare in 4.2 insieme all'interfaccia che lo mostra.
3. **Errori della copia `.bak` ignorati.** Se la copia di sicurezza non riesce, il salvataggio prosegue: il file nuovo è
   comunque verificato prima della rinomina.
4. **`trade_flows` vuoto dopo un caricamento** fino al mese successivo: solo interfaccia, la simulazione non lo legge.
5. **Nessun test automatico del livello applicazione.** `finish_load` è provato con uno script reale nel gioco, non da
   un test; `complete_load`, che contiene la logica, sì.
6. **Memoria nel benchmark** misurata solo come picco del processo.
7. **D4 non verificabile con un test**: serve un'interruzione di corrente reale.

## M. Stato delle fasi successive

API pronte, senza interfaccia, salvataggi automatici o gestione delle campagne (non richiesti in 4.1):

| API | Per |
|---|---|
| `save_text` + `write_save_text` (istantanea nel thread della simulazione, scrittura su un altro) | salvataggi automatici senza fermare il gioco |
| `write_save` con `SaveMeta::kind` (`manual`, `auto`, `quick`, `script`) e `name` | salvataggi manuali e rapidi |
| `read_save_info`, `list_saves` (tutti i file, anche quelli non caricabili, con `SaveProblem` e parole) | schermata dei salvataggi |
| `load_save` + `complete_load` (transazionale in due metà) | caricamento dall'interfaccia, dal menu, dalla riga di comando |
| `describe_problem`, `SaveProblem` | messaggi all'utente |
| `kMaxSaveBytes`, controlli prima della lettura | elenchi di molti file |
| `save_testing::inject_write_fault` | test delle fasi successive |

Fase 4.2 non iniziata.
