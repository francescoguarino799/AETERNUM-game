# Simulation Lab: rapporto della fase 1.2

Fase eseguita il 5 e 6 novembre 2026. La fase 1.3 non è iniziata.

**Il protocollo è stato modificato due volte dall'utente durante la fase.** Rispetto al brief iniziale:
- le cinque campagne complete 1444–1821 non sono state avviate;
- dopo l'analisi dei 10 seed è stata eseguita **una sola campagna completa**, con seed 1444;
- sono stati aggiunti i livelli di validazione progressiva e il riutilizzo dei risultati.

## Sintesi

| Domanda | Risposta |
|---|---|
| L'esecuzione senza grafica è affidabile? | **Sì**, alle condizioni del §19: stesso binario, stessi dati, e PC che non va in sospensione |
| CLI, gioco ed export costruiscono lo stesso motore? | Sì, da un'unica procedura. Gli 8 checksum di riferimento sono invariati |
| Un esperimento è identificabile? | Sì: binario, sorgenti, regole, scenario, geografia e IA, tutti con SHA-256 |
| Il determinismo regge? | Sì, su tutte le prove eseguite, comprese 6 riprese da checkpoint |
| La stasi è occasionale? | **No: è sistemica, ma settoriale.** Economia e territorio si fermano in 10 seed su 10; guerre, successioni e diplomazia continuano |
| La causa è tecnica? | **No.** Viene da regole dell'IA, verificate nel codice |
| Il motore regge fino al 1821? | Sì: 138.061 giorni, 0 violazioni degli invarianti, salvataggio finale verificato |

**La stasi va decisa con te:** toglierla richiede di cambiare meccaniche dell'IA, e questa fase non le ha toccate.

### Stato della validazione

| Validazione | Stato |
|---|---|
| **Esplorativa, 10 seed 1444–1544** | **Completata:** 10 corse riuscite, più un tentativo fallito conservato |
| **Completa 1444–1821, seed 1444** | **Eseguita:** in due segmenti, con ripresa dal checkpoint del 1544 |
| **Completa 1444–1821, seed 7, 125, 892, 2048** | **Da eseguire.** Rinviata alla fase 1.9 su istruzione dell'utente |

---

## 1. Stato iniziale del repository

| Voce | Atteso dal rapporto 1.1 | Misurato all'inizio della fase |
|---|---|---|
| Commit | `68796ca` | `68796ca` |
| Voci Git | 245 | 245: 80 modificate, 165 non tracciate, 0 in stage |
| Formato di salvataggio | 26 | 26 |
| Test CI | 1242 superati, 1 saltato | Confermato all'inizio della fase |
| Test Release | 1242 superati, 1 saltato | Confermato |

---

## 2. Modifiche architetturali

### Nuovi file del motore

| File | Contenuto |
|---|---|
| `src/sim/engine.hpp`, `src/sim/engine.cpp` | La procedura unica: lettura delle regole, grafo e ambiente, dati essenziali mancanti, installazione dei 29 sistemi |
| `src/sim/experiment.hpp`, `src/sim/experiment.cpp` | Identità dell'esperimento: SHA-256, manifesto, compilatore, Git |
| `src/sim/world_activity.hpp`, `src/sim/world_activity.cpp` | Registro dell'attività del mondo |
| `src/sim/lab.hpp`, `src/sim/lab.cpp` | `aeternum_sim lab`: una corsa con risultato persistente, checkpoint e ripresa |
| `tests/test_simulation_lab.cpp` | 30 test nuovi |

### File esistenti modificati

| File | Modifica |
|---|---|
| `src/sim/main.cpp` | `run` usa la procedura unica, fallisce senza dati essenziali; sottocomando `lab` |
| `src/app/application.cpp`, `application.hpp` | Il gioco usa la procedura unica. Le regole sono membri di `engine_`, quindi il resto dell'interfaccia non è cambiato |
| `src/export/main.cpp` | L'export usa la procedura unica |
| `src/sim/simulation.hpp`, `simulation.cpp` | `Simulation::running()`: il sistema o l'evento in esecuzione, per i messaggi d'errore |
| `src/sim/diplomacy.cpp` | Contatori `war_gate:*`: solo conteggi, non letti da nessuna regola, non salvati, fuori dal checksum |
| `src/sim/save.cpp` | Due correzioni (§4) |
| `src/sim/court_events.cpp`, `court_events.hpp` | Una correzione (§4) |
| `src/CMakeLists.txt` | SHA-256 diventa la libreria `aeternum_sha256`, usata da province e simulazione; nuovi file in `aeternum_sim` |
| `tests/CMakeLists.txt` | Il nuovo file di test |
| `.gitignore` | `tools/simulation_lab/bin/` e i salvataggi delle corse |

### Strumenti esterni

In `tools/simulation_lab/`, solo Node e nessuna dipendenza nuova:

| File | Ruolo |
|---|---|
| `run_campaign.js` | Lancia le corse |
| `analyze.js` | Analizza i risultati |
| `validation.js` | Sceglie il livello di validazione e trova i risultati riutilizzabili |
| `test_validation.js` | 13 controlli sugli strumenti |
| `configs/` | Protocolli e soglie |
| `README.md` | Uso |

Formato di salvataggio, generatore casuale, regole e parametri non sono cambiati.

---

## 3. Unificazione dell'inizializzazione

**Le tre copie erano davvero diverse**, ed è il caso dell'export:

| Componente | CLI | Gioco | Export prima della fase |
|---|---|---|---|
| Politica, `war_peace`, `war_city`, `war_crown`, eventi di corte | Sì | Sì | **No** |
| Eserciti iniziali | Sì | Sì | **No** |
| Ambiente di marcia | Sì | Sì | **No** |
| `validate_campaign` | **No** | Sì | No |

Ora tutti e tre chiamano `load_engine_rules`, `build_engine_graph` e `install_engine_systems`.

**Differenze legittime che restano:**
- il gioco apre anche un mondo incompleto e lo dice;
- CLI e laboratorio lo rifiutano;
- l'export continua a giocare come Venezia per `--days` giorni;
- ora l'export include gli eserciti, che prima mancavano. Ad esempio, 7 eserciti nella regione di prova.

### Verifiche

| Prova | Esito |
|---|---|
| `EngineComposition.TheCompleteEngineInstallsTheCanonicalSystemsInOrder` | I 29 sistemi, nell'ordine canonico |
| `EngineComposition.NoSystemOfTheEngineIsLeftOutOfTheCanonicalList` | Ogni `add_system` della libreria è nella lista |
| `EngineComposition.GameCliAndExportGoThroughTheSameInstallation` | Controlla il sorgente, perché il gioco non si può collegare a un test |
| Corsa reale di `aeternum_export` | Codice 0 |

**Checksum storici invariati dopo l'unificazione:**

| Corsa | Checksum |
|---|---|
| 20 anni, seed 1444 | `b15095c9c25d6e52` |
| 20 anni, seed 7 | `366f456c3503251e` |
| 20 anni, seed 99 | `ec48bb46aed26137` |
| `--without-e452` | `629ff09973a48a3b` |
| `--without-e451` | `e59a03fcff3d3156` |
| `--without-war` | `a2c715c54ced17ba` |
| `--distance-only`, 5 anni | `4b79cfb8bfdf86b8` |
| Salva e ricarica al giorno 400 | `52f5d41cb58dd396`, e a 5 anni `3eddf17eeaf5cef2` |

**Non dimostrato:** che il gioco grafico produca la stessa partita della CLI. Il gioco non è stato avviato; la condivisione della procedura è dimostrata solo sul sorgente.

---

## 4. Gestione degli errori

| Caso | Prima | Ora |
|---|---|---|
| Senza mappa | Corsa senza eserciti, codice 0 | `run` e `lab` escono con codice 3 e nominano `data/geo/build/world.aegeo` |
| Regola mancante | Sistema non installato, solo un avviso | Codice 3, con componente e file |
| Scenario non valido | Codice 1, oppure accettato senza validazione | Codice 3, con i motivi di `validate_campaign` |
| Errore durante la corsa | Processo terminato senza traccia | `failed` in `result.json`, con data di gioco, seed, sistema e messaggio. Le diagnostiche prodotte restano; codice 6 |
| Cartella già usata | Non applicabile | Rifiutata, codice 2: nulla viene sovrascritto |
| Checkpoint di un altro binario o di altri dati | Non applicabile | Rifiutato, codice 4; i risultati già prodotti restano |
| Interruzione richiesta | Non applicabile | `interrupted`, codice 7 |

**Codici di `lab`:** 0 completata; 5 completata con violazioni degli invarianti.

**Dati facoltativi:** se manca solo la storia del clima, la corsa prosegue con il clima moderno, come documentato in `movement_environment.hpp`. In questo caso viene scritto un avviso nel risultato.

### Tre difetti tecnici trovati dalle corse e corretti

1. **Una capitale spostata da un trattato non era salvata** (`save.cpp`).
   - Dopo un caricamento lo Stato tornava alla capitale dello scenario.
   - Colpiva anche le partite del giocatore.
   - Trovato perché una corsa ripresa dal 1454 divergeva da quella continua.
   - Ora capitale, nome e nota sono campi facoltativi del JSON. Il formato resta 26: un vecchio salvataggio senza quei campi si comporta come prima.
2. **Un testo di evento di corte poteva rompere il salvataggio** (`court_events.cpp`).
   - Il testo veniva tagliato a 240 byte, a volte dentro una lettera accentata.
   - Ne nasceva un testo UTF-8 non valido, e il salvataggio lanciava un'eccezione.
   - Nel gioco avrebbe fatto cadere l'autosave.
   - Trovato dal seed 8191 al checkpoint del 1544.
   - Ora il taglio rispetta i caratteri (`clip_utf8`).
3. **`write_save` lanciava eccezioni.** Ora un testo non serializzabile è un errore restituito, e non resta nessun file `.tmp`.

**Effetto sui risultati:**
- La correzione 1 vale per tutte le corse della campagna: è stata applicata prima.
- La correzione 2 ha cambiato il binario a metà campagna. Effetto verificato:

| Seed | Binario originale | Binario corretto |
|---|---|---|
| 1444, 100 anni | `fb97e76cafd02172` | `fb97e76cafd02172`, tutti i file identici |
| 4096, 100 anni | `9ce982402d0f9ed2` | `9ce982402d0f9ed2`, tutti i file identici |
| 8191 | Fallito al 1544 | Diverge solo dal 1536, l'anno del testo tagliato, poi si completa |

Il seed 8191 era quindi l'unico interessato.

---

## 5. Identificazione degli esperimenti

Ogni corsa scrive `metadata.json` e `manifest.json`:

| Campo | Contenuto |
|---|---|
| `experiment_id` | Etichetta, scenario, seed, 12 caratteri della chiave, data UTC |
| `started_at_utc` | Data e ora |
| `git` | Commit e conteggio di modificati, non tracciati e in stage; la lista completa è nel manifesto |
| `binary` | Percorso, SHA-256, dimensione |
| `sources` | `src/`, `cmake/`, `third_party/`, `CMakeLists.txt`, `CMakePresets.json`, compresi i file non tracciati |
| `sources_newer_than_binary` | File modificati dopo la compilazione: il binario potrebbe non corrispondere al manifesto |
| `rules` | `data/rules/` e `data/scripts/` |
| `scenario_data` | `data/campaigns/<id>/campaign.json` |
| `geography` | `world.aegeo`, `environment.aeenv`, `climate.aeclim`, `climate_history.aehist`, `climate_model.json` |
| `ai` | Hash del codice e dei parametri dell'IA. **Non esiste un numero di versione** |
| `build` | Compilatore, versione, tipo di build, opzioni, `__cplusplus` |
| `seed`, `scenario`, `start_date`, `until_date`, `flags`, `save_format` | Condizioni della corsa |
| `config_key` | SHA-256 di binario, sorgenti, regole, scenario, geografia e opzioni; **senza data né seed** |

**L'esito è a parte:** `result.json` contiene stato, motivo, errori e checksum finale.

**Il checksum del mondo** (`Simulation::checksum`) resta distinto: è in `checksum.json` e ogni anno in `activity.jsonl`.

`validation.js` ricalcola la stessa chiave in Node, e un test la confronta con un `metadata.json` reale.

**Esclusi dal manifesto:** test, documenti e strumenti, che non entrano nel binario, e le cartelle ignorate non lette dal motore.

---

## 6. Manifest e hash utilizzati

| Insieme | File | Note |
|---|---|---|
| Sorgenti | Circa 330 | 52 KB di manifesto per corsa |
| Regole e script | 22 | |
| Geografia | 5 | 248 MB letti; circa 2 secondi all'avvio |

**Due binari, entrambi conservati in `tools/simulation_lab/bin/`, ignorata da Git:**

| Binario | `config_key` | Corse |
|---|---|---|
| `aeternum_sim_1_2.exe` | `4a82e1bf…` | Riproducibilità ed esplorative |
| `aeternum_sim_1_2_fixed.exe` | `2f230130…` | Rifacimento del seed 8191, verifiche, campagna completa, L2 e L3 |

---

## 7. Persistenza delle diagnostiche

| Livello | Dove | Limite |
|---|---|---|
| Stato della partita | Salvataggio, formato 26 | Nessuno |
| Cronologia interna del motore | 24 mesi di conti, 96 cambi per provincia | **Non usata** dal laboratorio |
| Diagnostiche della simulazione | `ai_diagnostics`, non salvate | Il laboratorio ne scrive gli aumenti ogni 10 anni in `ai.jsonl` |
| Statistiche dell'esperimento | `activity`, `events`, `states`, `ai`, `anomalies` (`.jsonl`) | Scritte ogni anno, mai riscritte |
| Aggregati | `summaries/`, `comparisons/` | Rigenerati da `analyze.js` |

**La ripresa da checkpoint** avviene ogni 50 anni, con `checkpoint.save.json` e `checkpoint.lab.json`. Il secondo registra quanto era scritto di ogni file. Riprendendo, ogni file viene accorciato al punto del checkpoint e si prosegue: niente righe doppie né mancanti.

**Il test** `WorldActivityRecord.ItDoesNotDependOnTheShortMemoriesOfTheGame` conta 288 cambi di una provincia che ne ricorda 96.

---

## 8. World Activity

Una riga all'anno con **cinque vettori di conteggi grezzi, senza pesi né punteggio**:

| Categoria | Cosa conta |
|---|---|
| Politica | Successioni, reggenze, cambi di sovrano e di regime, rivoluzioni, contese, abdicazioni, sudditi che si separano |
| Militare | Guerre iniziate e concluse, battaglie, assedi, reggimenti, eserciti spostati, perdite per causa |
| Economica | Sviluppo guadagnato e perso, bancarotte, crisi, contratti, variazione assoluta dei tesori, produzione e consumo per merce, entrate e uscite |
| Territoriale | Cambi di proprietario e di controllore, cessioni, Stati scomparsi e nuovi |
| Diplomatica | Alleanze, legami nuovi e finiti per tipo, trattati per tipo, unioni di corona, dichiarazioni di guerra |

**Fonti:** solo il tipo di voce del log, che non ha limite, e il confronto mensile dello stato con sé stesso. Mai il testo del log.

**Voci speculari:** sono scartate, come `battle_lost` di fronte a `battle_won`. I tipi non classificati non vanno persi: finiscono in `other_log_kinds`. In 10 seed sono stati: `order_cancelled`, `scorch_too_late`, `scorch_cancelled`, `union_ended`, `forced_loan`.

**Il registro non cambia la partita:** il checksum con e senza registro è identico (test `LabDeterminism`).

**Stasi:** la definizione e le soglie sono in `configs/stasis.json`. Esiste stasi solo se almeno 3 categorie su 5 restano sotto il 10% della propria mediana dei primi 30 anni per almeno 20 anni consecutivi. La sola assenza di guerre non basta mai. Le soglie sono configurabili; la sensibilità è al §13.

---

## 9. Test di determinismo

| Prova | Esito |
|---|---|
| Gruppo A: due corse in sequenza, seed 1444, 20 anni | Tutti i file deterministici identici byte per byte; `48e57b7b3d9c32ca` |
| Stesso seed, processi in parallelo | Seed 1444 a 100 anni: 2, 5 o 4 processi danno sempre `fb97e76cafd02172` |
| Ripresa dal 1494, confronto con corsa continua | Seed 1444, 100 anni: tutti i file identici |
| Ripresa dopo un'interruzione vera | 5 seed interrotti per errore al 1526–1534 e ripresi dal 1494. Il seed 4096, rifatto in continuo, è identico in tutti i file |
| Ripresa dopo un fallimento simulato | Test `LabDeterminism.AnInterruptedRunResumedFromItsCheckpointEndsAsAContinuousOne` |
| Checkpoint con altra identità | Rifiutato (test) |
| Preset CI e Release | Binari diversi, stesso checksum a 5 anni: `3eddf17eeaf5cef2` |
| Seed diversi | Mondi diversi |
| Campagna completa | Ripresa dal 1544 al 1821; salvataggio finale ricaricato con lo stesso checksum, `68166846a0f6f45f` |

**Limite:** verificato solo con Clang llvm-mingw su Windows. Su altri compilatori o sistemi non è verificato.

---

## 10. Simulazioni esplorative

**Gruppo B:** 10 seed dal 1444-01-01 al 1544-01-01, 5 processi insieme. La concorrenza era stata verificata prima (§9).

**Cosa è successo durante l'esecuzione:**
- **Il seed 8191 è fallito** al checkpoint del 1544 per il difetto 2 del §4. Il tentativo è conservato come `exploratory_8191`. Dopo la correzione è stato rifatto: `exploratory_8191_rerun`.
- **Cinque corse sono state interrotte per un mio errore.** Per non far partire le campagne complete ho fermato l'orchestratore, e le corse figlie sono terminate con lui. Erano arrivate al 1526–1534. Sono state riprese dal checkpoint del 1494 con lo stesso binario e completate. La ripresa è stata poi verificata sul seed 4096 (§9).

### Medie per decennio dei 10 seed

| Misura | 1444–53 | 1464–73 | 1484–93 | 1504–13 | 1534–43 | Dev. std. ultimo |
|---|---:|---:|---:|---:|---:|---:|
| Guerre iniziate | 15,7 | 11,0 | 10,0 | 7,8 | 6,6 | 1,6 |
| Guerre attive a fine decennio | 3,1 | 2,4 | 1,1 | 0,7 | 1,2 | 0,9 |
| Battaglie | 152 | 65,3 | 49,3 | 35,9 | 24,6 | 12,8 |
| Assedi | 9,8 | 3,0 | 2,2 | 2,2 | 1,6 | 0,7 |
| Reggimenti reclutati | 142 | 63,7 | 63,5 | 44,3 | 33,2 | 10,6 |
| Cambi di controllore | 322 | 162 | 114 | 69,5 | 57,5 | 35,4 |
| **Cambi di proprietario** | 28,6 | 7,1 | 2,4 | 1,1 | **0,4** | 1,3 |
| **Stati scomparsi** | 0 | 0 | 0 | 0 | **0** | 0 |
| **Sviluppo guadagnato** | 922 | 405 | 24,8 | 8,0 | **5,2** | 3,9 |
| Sviluppo a fine decennio | 11.277 | 12.694 | 12.822 | 12.834 | 12.842 | 12,6 |
| **Tesori a fine decennio, migliaia di d.c.** | 24,6 | 84,7 | 161 | 236 | **348** | 3,9 |
| Bancarotte | 0 | 0 | 0 | 0 | 0 | 0 |
| Cambi di sovrano | 71,9 | 93,0 | 99,5 | 92,1 | 93,9 | 6,2 |
| Alleanze nuove | 25,3 | 2,3 | 1,6 | 0,9 | 0,6 | 0,7 |
| **Alleanze finite** | 0 | 0 | 0 | 0 | **0** | 0 |
| Alleanze esistenti | 27,3 | 33,0 | 36,2 | 38,6 | 40,2 | 1,6 |
| Vassalli esistenti | 22,5 | 28,2 | 29,4 | 30,4 | 31,0 | 2,7 |
| Patti e matrimoni | 60,4 | 37,4 | 37,3 | 39,1 | 31,7 | 8,1 |

**Tabelle complete:**
- [comparisons/ten_seeds_by_decade.md](../../../tools/simulation_lab/comparisons/ten_seeds_by_decade.md)
- [comparisons/sectors_by_seed.md](../../../tools/simulation_lab/comparisons/sectors_by_seed.md)
- [comparisons/war_gate_by_decade.md](../../../tools/simulation_lab/comparisons/war_gate_by_decade.md)
- [comparisons/stasis_sensitivity.md](../../../tools/simulation_lab/comparisons/stasis_sensitivity.md)
- `summaries/world_activity_<corsa>.md`, una per corsa

---

## 11. La campagna completa 1444–1821

**Seed 1444, binario corretto, in due segmenti dello stesso esperimento** (`verify_1444_fixed-…-20261105T162123Z`):

| Segmento | Cartella | Modalità |
|---|---|---|
| 1444–1544 | `verify_1444_fixed` | Insieme ad altri 3 processi |
| 1544–1821 | `continuation_1444_to_1821` | Ripresa dal checkpoint del 1544, insieme a un altro processo per i primi 12 minuti |

**Esito:**

| Voce | Valore |
|---|---|
| Data raggiunta | 1821-12-31 |
| Giorni | 138.061 |
| Mesi controllati | 4535 |
| Violazioni degli invarianti | 0 |
| Checksum finale | `68166846a0f6f45f` |
| Salvataggio finale | Ricaricato e verificato |

**Non è una corsa continua dall'inizio alla fine.** La ripresa dal checkpoint ha però dato risultati identici alla corsa continua in tutte le prove del §9.

### Il mondo per quarti di secolo

| Periodo | Guerre iniziate | Battaglie | Cambi di proprietario | Sviluppo guadagnato | Cambi di regime | Alleanze nuove | Stati con terre | Sviluppo | Tesori, migliaia di d.c. | Alleanze | Vassalli |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1444–1468 | 33 | 249 | 38 | 2238 | 3 | 28 | 259 | 12.589 | 68 | 30 | 27 |
| 1469–1493 | 26 | 172 | 6 | 255 | 2 | 5 | 259 | 12.833 | 161 | 35 | 29 |
| 1494–1518 | 25 | 160 | 0 | 14 | 1 | 3 | 259 | 12.836 | 253 | 38 | 33 |
| 1519–1543 | 13 | 55 | 0 | 9 | 0 | 2 | 259 | 12.836 | 348 | 40 | 33 |
| 1544–1568 | 17 | 30 | 0 | 9 | **134** | 3 | 259 | 12.842 | 440 | 43 | 33 |
| 1594–1618 | 17 | 69 | 0 | 9 | 0 | 1 | 259 | 12.852 | 623 | 44 | 33 |
| 1644–1668 | 15 | 31 | 0 | 3 | 1 | 0 | 259 | 12.854 | 805 | 44 | 33 |
| 1694–1718 | 14 | 51 | 0 | 10 | 1 | 0 | 259 | 12.857 | 987 | 44 | 33 |
| 1744–1768 | 14 | 64 | 0 | 6 | 2 | 0 | 259 | 12.858 | 1170 | 46 | 33 |
| 1794–1818 | 22 | 106 | 2 | 19 | 2 | 0 | 259 | 12.870 | 1353 | 46 | 34 |

**Dal 1544 al 1821:**
- **Guerre:** circa 15 ogni 25 anni, senza esaurirsi. Ci sono guerre in corso in 149 anni su 278.
- **Territorio:** 5 cambi di proprietario in tutto, nel 1779, 1788 e 1807. Gli Stati con terre restano 259 per l'intero periodo.
- **Sviluppo:** fermo, da 12.842 a 12.868.
- **Tesori:** crescono in modo lineare fino a 1,36 milioni di d.c.
- **Regimi:** i 134 cambi del 1544–1568 sono l'accentramento previsto dal 1550 da `politics.cpp` (`centralize_to`), che scatta una volta sola.

---

## 12. Risultati di ogni seed

| Seed | Ultimo anno con almeno 5 punti di sviluppo | Sviluppo dal 1484 | Cambi di proprietario 1444–83 | Dal 1484 | Guerre iniziate 1444–83 | Dal 1484 | Alleanze finite | Stati scomparsi | Anni senza guerre, 1494–1543 |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1444 | 1483 | 32 | 44 | 0 | 50 | 47 | 0 | 0 | 16 |
| 7 | 1510 | 182 | 57 | 20 | 55 | 70 | 0 | 0 | 8 |
| 125 | 1475 | 35 | 38 | 5 | 40 | 34 | 0 | 0 | 11 |
| 892 | 1482 | 60 | 44 | 12 | 48 | 54 | 0 | 0 | 13 |
| 2048 | 1489 | 75 | 34 | 0 | 46 | 41 | 0 | 0 | 18 |
| 4096 | 1487 | 83 | 45 | 1 | 47 | 42 | 0 | 0 | 19 |
| 8191 | 1495 | 36 | 53 | 0 | 46 | 55 | 0 | 0 | 13 |
| 16384 | 1479 | 14 | 36 | 3 | 43 | 53 | 0 | 0 | 18 |
| 32768 | 1515 | 41 | 63 | 13 | 55 | 47 | 0 | 0 | 27 |
| 65535 | 1490 | 48 | 45 | 0 | 52 | 37 | 0 | 0 | 21 |

**Uguali in tutti i seed:**
- 0 bancarotte;
- 0 invarianti violati;
- 259 Stati con terre;
- tesori a fine periodo tra 338 e 352 migliaia di d.c.;
- le stesse cinque potenze per sviluppo: Ottomani, Timuridi, Mamelucchi, Ungheria e Ayutthaya o Khmer, che insieme hanno circa il 20% dello sviluppo.

---

## 13. Analisi della stasi

### Verdetto

**Sistemica e settoriale.** Riguarda due categorie su cinque, in 10 seed su 10:

| Categoria | Comportamento |
|---|---|
| **Economia** | Lo sviluppo si ferma tra il 1475 e il 1515, mediana 1488 |
| **Territorio** | I cambi di proprietario si fermano dal 1474 circa, e nessuno Stato nasce o scompare in 100 anni né in 378 |
| Guerre | Calano del 58% in un secolo, ma non si fermano |
| Successioni | Continuano allo stesso ritmo |
| Patti | Continuano |

Il mondo non è fermo: è **bloccato nella sua forma**. Non dipende da una condizione iniziale particolare, perché accade con tutti i seed.

**Rispetto alla definizione configurata** (3 categorie su 5, 10%, 20 anni) la stasi generale non scatta in nessun seed. **Il verdetto dipende dalle soglie:**

| Variante | Seed con stasi | Da quando |
|---|---|---|
| Configurata: 10%, 3 categorie, 20 anni | 0/10 | Nessuna |
| Territorio senza i cambi di controllore, 2 categorie, 10% | 9/10 | Tra il 1480 e il 1504 |
| Territorio senza i cambi di controllore, 2 categorie, 25% | 10/10 | Dal 1474–1482 |
| 50%, 3 categorie | 2–4/10 | Dal 1505–1521 |

Le 24 varianti sono in [stasis_sensitivity.md](../../../tools/simulation_lab/comparisons/stasis_sensitivity.md). **La soglia definitiva va decisa nella fase 1.5**, con questa sensibilità davanti.

### Cause, ciascuna verificata nel codice e misurata

**1. Sviluppo: un tetto delle regole dell'IA economica, non un difetto.**

L'IA investe in un punto solo se si ripaga entro 240 mesi (`AiEconomyPolicy::max_payback_months`). Il prezzo vale 144 mesi di guadagno e cresce del 50% per ogni punto sopra la base 3 (`economy.json`). Quindi `144 × (1 + 0,5 × a) ≤ 240` vale solo per `a ≤ 1`.

Sui salvataggi finali:
- quasi tutte le province possedute arrivano allo sviluppo 5 e lì si fermano;
- le province ancora aperte alla regola sono **22 su 2934** nel seed 1444 e **13** nel seed 7;
- quelle a sviluppo 3–4 sono quasi tutte senza Stato.

Il limite era documentato in `docs/ai.md` già dalla fase 3.1.

**Conseguenza:** non c'è una spesa che assorba il denaro, quindi i tesori crescono di circa 3700 d.c. all'anno, con dispersione minima tra i seed (3,9 migliaia a fine periodo). Nel seed 1444 la mediana del tesoro vale **470 mesi di entrate**. Nessuno va in bancarotta.

**2. Territorio: le guerre non cedono più province.**

Dai rapporti di guerra dei seed 1444 e 7, eseguiti apposta:

| Guerre iniziate nel | Province cedute, seed 1444 | Seed 7 |
|---|---:|---:|
| 1444–1468 | 20 | 37 |
| 1469–1493 | 3 | 10 |
| 1494–1518 | 0 | 6 |
| 1519–1543 | 0 | 5 |

- L'obiettivo prevalente diventa `vassalize`.
- La fine è quasi sempre una `capitulation`.
- L'annessione non è mai scelta dall'IA, come già noto da E4.5.2.

**3. Diplomazia: un meccanismo a senso unico che riduce i bersagli.**

- **Le alleanze non finiscono mai.** `break_alliance` è chiamata solo dal pannello del giocatore (`economy_card.cpp:422`). Un'alleanza si chiude solo se uno Stato scompare, e questo non accade. Risultato: 0 alleanze finite in 10 seed.
- **I vassalli aumentano** da 22,5 a 31 e quasi non si separano: le valutazioni d'indipendenza risultano per il 98% «troppo deboli».
- **Un legame impedisce la guerra.** `can_declare_war` rifiuta in caso di alleanza, vassallaggio o unione personale (`military.cpp:2064`).

Il filtro delle guerre, in media per seed e per decennio, tra il primo e l'ultimo decennio:

| Passo del filtro | Primo decennio | Ultimo decennio |
|---|---:|---:|
| Rifiuti per un legame | 959 | 3561 (×3,7) |
| Vicini esclusi per opinione troppo alta | 75% | 75%, stabile |
| Bersagli trovati | 94 | 44 |
| Guerre dichiarate | 15 | 6 |

**4. Non c'è una causa tecnica.** Nessun crash, nessuna violazione, nessun arresto del calendario. I sistemi continuano a lavorare: 93 cambi di sovrano a decennio, circa 100.000 decisioni dell'IA registrate a decennio, guerre fino al 1821.

### Cosa richiederebbe un intervento sulle meccaniche, da autorizzare a parte

1. **Sviluppo:** un orizzonte d'investimento o una spesa per il denaro accumulato (`AiEconomyPolicy`, `economy.json`).
2. **Alleanze:** un modo per l'IA di uscirne (`think` in `diplomacy.cpp`).
3. **Fine delle guerre:** cessioni e annessioni nelle paci (`war_peace.cpp`).
4. **Vassalli:** indipendenza e integrazione.

Nessuna di queste è stata toccata.

---

## 14. Analisi delle anomalie

| Anomalia | Esito |
|---|---|
| Violazioni degli invarianti | 0 in tutte le 19 corse, compresi 4535 mesi della campagna completa |
| Crash | Nessuno. Un fallimento è stato rilevato e registrato: il salvataggio del seed 8191, corretto |
| Divergenza dopo il caricamento | Trovata e corretta: la capitale spostata |
| Fenomeni sospetti, non tecnici | Mondo bloccato (§13). Tesori senza limite. Esattamente 240.000 uomini in armi in alcuni anni, osservato già nella fase 1.1 e non indagato |

---

## 15. Tempi di esecuzione

### Esplorative, 5 processi insieme su 20 processori logici

| Seed | Secondi | Secondi all'anno |
|---|---:|---:|
| 1444 | 1217 | 12,2 |
| 7 | 1253 | 12,5 |
| 125 | 1243 | 12,4 |
| 892 | 1218 | 12,2 |
| 2048 | 1176 | 11,8 |
| 4096 | 1035 | 10,3 |
| 8191, tentativo fallito | 1039 | 10,4 |
| 8191, rifatto | 908 | 9,1 |
| 16384 | 1064 | 10,6 |
| 32768 | 1088 | 10,9 |
| 65535 | 1050 | 10,5 |

Il gruppo di 10 seed ha richiesto circa 41 minuti di tempo reale, in due turni da 5.

### Campagna completa, seed 1444

| Misura | Valore |
|---|---|
| Calcolo, sommando i decenni | **circa 62 minuti** |
| Ritmo stabile dopo il 1544 | Circa 116 secondi per decennio, mediana; non cresce fino al 1821 |
| Tempo reale registrato | 56.661 secondi, cioè 15,7 ore |

**Il tempo reale non è una misura valida.** Il PC è andato in sospensione due volte, alle 18:05 e alle 03:22 secondo il registro di Windows. Il processo ha usato 2929 secondi di CPU per il segmento 1544–1821, e il decennio 1754–1764 risulta di 3760 secondi.

### Prove precedenti e livelli di validazione

| Prova | Tempo |
|---|---|
| Gruppo A, 20 anni, una corsa alla volta | 77–79 s |
| L2, 10 anni, da solo | 29 s di simulazione, 36 s con avvio e identità |
| L3, 50 anni, 3 processi insieme | 350–353 s per corsa |
| 100 anni, 2 processi insieme | 750 s (`verify_4096_continuous`) |

**Costi fissi di ogni corsa:**
- avvio e identità: circa 6 secondi, di cui circa 2 per gli hash della geografia;
- un checkpoint: 2–5 secondi.

---

## 16. Consumo di memoria

| Corsa | Memoria privata all'inizio | Alla fine | Picco |
|---|---:|---:|---:|
| 20 anni | Circa 285 MB | 297–299 MB | 532–555 MB |
| 100 anni | Circa 285 MB | 316–326 MB | 641–679 MB |
| 1444–1821 | 307 MB | 361 MB | 953 MB |

**Il picco cade durante la scrittura di un salvataggio,** che costruisce tutto il JSON in memoria.

**Cinque processi insieme:** circa 1,6 GB in esercizio e fino a 3,4 GB se salvano nello stesso momento. Su questa macchina non c'è stata pressione di memoria.

---

## 17. Dimensioni dei risultati

| Elemento | Dimensione |
|---|---|
| File JSONL di una corsa di 100 anni | 0,8 MB |
| File JSONL della campagna completa | 2,9 MB |
| `manifest.json` | 52 KB a corsa |
| Salvataggio al 1544 | 44 MB |
| Salvataggio al 1794 | 72 MB |
| Salvataggio al 1821 | 75 MB |
| Cartella di una corsa di 100 anni | 122 MB, quasi tutto salvataggi |
| Cartella della campagna completa | 207 MB |
| Tutte le corse | 1,7 GB |

**Cosa entra in Git:** i salvataggi (`*.save.json`, `*.bak`) e i binari congelati sono ignorati. Il resto, circa 30 MB, è versionabile se lo vorrai.

---

## 18. Test CI e Release

| Suite | Superati | Saltati | Falliti |
|---|---:|---:|---:|
| CI | 1272 | 1 | 0 |
| Release | 1272 | 1 | 0 |

- **Totale:** 1273 test, 30 in più dei 1243 della fase 1.1. Eseguite una dopo l'altra, dopo l'ultima modifica.
- **Test saltato:** `Grib.ReadsARealEra5FileWhenOneIsGiven`, perché `AETERNUM_GRIB_SAMPLE` non è impostata. Non è un test superato.
- **Strumenti Node:** `test_validation.js`, 13 su 13.
- **Test esistenti:** nessuno è stato modificato.

### I 30 test nuovi

| Gruppo | Test |
|---|---:|
| `EngineComposition` | 3 |
| `EngineErrors` | 2 |
| `LabErrors` | 5 |
| `ExperimentIdentity` | 4 |
| `WorldActivityRecord` | 10 |
| `SavePersistence` | 3 |
| `LabDeterminism` | 3 |

---

## 19. Livelli di validazione e riutilizzo dei risultati

### I cinque livelli

Definiti in `configs/validation_levels.json`. `validation.js select --baseline CORSA` confronta i file con il manifesto di una corsa e indica il livello e i test mirati.

| Livello | Cosa | Tempo misurato | Richiesto da |
|---|---|---|---|
| L1 | Suite CI e Release | Circa 3,5 minuti ciascuna | Interfaccia, rendering, documenti, strumenti, test |
| L2 | 1 seed, 10 anni | 36 s | Strumenti del laboratorio nel motore |
| L3 | 3 seed, 50 anni, con confronto | Circa 6 minuti | Economia, diplomazia, dinastie, politica |
| L4 | 10 seed, 100 anni, con confronto | Circa 41 minuti | IA strategica, guerra, esercito |
| L5 | 1444–1821 | Circa 62 minuti di calcolo | Calendario, motore, salvataggi, dati geografici, scenario |

**Regole di scelta:**
- vince il livello più alto tra i file cambiati;
- un file non riconosciuto richiede L5, per prudenza;
- i gruppi L2–L5 si lanciano con `run_campaign.js configs/validation_levels.json --only L3`.

**Esempio verificato:** una modifica a `src/app/hud_ui.cpp` richiede L1, nessuna simulazione storica.

### Riutilizzo dei risultati

`run_campaign.js` non lancia una corsa se ne esiste già una con:
- la stessa `config_key`, calcolata da `validation.js` con lo stesso algoritmo del motore;
- lo stesso seed;
- una data finale almeno pari;
- esito completato, senza violazioni.

**Verificato in questa fase:** L2 e L3 con seed 1444 non sono stati rieseguiti, perché coincidevano con l'inizio della campagna completa.

**Per una data intermedia** vale il checksum di quell'anno in `activity.jsonl`. Il controllo: L2 rieseguito con `--no-reuse` ha dato il 1453 uguale (`0d42343a941d8419`), e L3 con seed 7 coincide con l'esplorativa al 1493.

**Le baseline restano:** le corse non vengono mai sovrascritte e quelle fallite sono conservate.

### Checkpoint storici

Riutilizzabili solo con la stessa `config_key`; `--resume` rifiuta tutto il resto. **Un binario nuovo invalida tutti i checkpoint**, anche se il cambiamento non tocca la partita: dimostrare l'equivalenza richiede una corsa di verifica, come quella dei seed 1444 e 4096.

### Parallelismo

Verificato in questa fase:

| Requisito | Esito |
|---|---|
| Isolamento | Un processo per corsa |
| Cartelle | Separate |
| Memoria | Misurata (§16) |
| Interferenze | Nessuna |
| Riproducibilità | Stessi checksum con 1, 2, 4 e 5 processi |

**Le suite di test restano una alla volta:** condividono file temporanei. Le campagne complete sono state eseguite da sole.

---

## 20. Problemi ancora aperti

1. **Il mondo bloccato** di economia, territorio e alleanze (§13) richiede decisioni sulle meccaniche dell'IA, da autorizzare a parte.
2. **Le campagne complete per i seed 7, 125, 892 e 2048** sono da eseguire nella fase 1.9.
3. **Il tempo reale di una campagna completa non è stato misurato senza interruzioni,** per la sospensione del PC. Le corse lunghe vanno fatte con la sospensione disattivata.
4. **Fermare `run_campaign.js` termina anche le corse in esecuzione.** Si recupera con `--resume`, ma un arresto ordinato dell'orchestratore è da prevedere nella fase 1.6.
5. **Il gioco grafico non è stato confrontato con la CLI.**
6. **Il determinismo è verificato solo con Clang su Windows.**
7. **Il riepilogo di `aeternum_sim run` stampa ancora «0 peaces»** per le paci strutturate: difetto di sola stampa, segnalato nella fase 1.1.
8. **Esattamente 240.000 uomini in armi** in alcuni anni: non indagato.
9. **Picco di memoria fino a 953 MB** durante il salvataggio: va tenuto presente se si aumentano i processi.
10. **I residui di E4.5.3** (strumento HYDE e tabella derivata) restano dove erano: non toccati né usati.

---

## 21. Stato finale di Git

| Voce | Valore |
|---|---|
| Commit | `68796ca` |
| Voci totali | **258**: 83 modificate, 175 non tracciate |
| In stage | 0 |
| Commit o push | Nessuno |

**Rispetto all'inizio della fase, 245 voci:**
- **3 file modificati per la prima volta:** `.gitignore`, `src/sim/court_events.hpp`, `src/export/main.cpp`;
- **10 voci non tracciate nuove:** gli 8 file in `src/sim` (`engine`, `experiment`, `lab`, `world_activity`, `.hpp` e `.cpp`), `tests/test_simulation_lab.cpp` e la cartella `docs/reports/simulation_lab/`;
- `tools/simulation_lab/` rientra in `tools/`, già non tracciata.

**Nessuna operazione distruttiva.** L'unico processo terminato da me è il mio orchestratore (§10). Gioco grafico mai avviato. Nessun processo rimasto attivo.
