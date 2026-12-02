# Fase 2.13 — Save, Load & Scenario Selection UI: rapporto

30 novembre 2026. **Esito: COMPLETATA CON RISERVE** (§ 15).

Documenti della fase:
- [PHASE_2_13_AUDIT.md](PHASE_2_13_AUDIT.md);
- [PHASE_2_13_SAVE_SYSTEM.md](PHASE_2_13_SAVE_SYSTEM.md);
- [PHASE_2_13_LOAD_SYSTEM.md](PHASE_2_13_LOAD_SYSTEM.md);
- [PHASE_2_13_SCENARIO_SELECTION.md](PHASE_2_13_SCENARIO_SELECTION.md);
- [PHASE_2_13_MIGRATIONS.md](PHASE_2_13_MIGRATIONS.md);
- [PHASE_2_13_UX.md](PHASE_2_13_UX.md).

Prove in `artifacts/phase-2.13/`: script in `scripts/`, log in `logs/`, schermate in `screens/`.

## 1. Architettura implementata

| Livello | File | Che cosa |
|---|---|---|
| Formato e file | `src/sim/save.*` | formato 27; integrità SHA-256; scrittura verificata e atomica con cause distinte; `SaveProblem`; `save_text` + `write_save_text`; migrazione 26 → 27 |
| Catalogo | `src/game/save_catalog.*` (nuovo) | nomi validi come file, percorsi UTF-8, tipi, ordine e filtri, «Continua», rotazione automatica, parole delle righe |
| Scenari | `src/game/main_menu.*` | `ScenarioInfo` con i metadati verificabili; voci del menu (8) e della pausa (5) |
| Shell | `src/app/shell.*` | pagine `Scenarios`, `Save`, `QuickLoadConfirm`; `Load` anche sopra la pausa |
| Interfaccia | `src/app/save_ui.cpp` (nuovo), `menu_ui.cpp`, `start_ui.cpp`, `application.*` | pagine Scenari, Salva, Carica; operazioni in attesa; scrittura su un altro thread; anteprime; F5/F9; finestre d'errore |
| Componenti | `src/ui/context.*`, `components.*`, `sdl_input.hpp`, `icons.cpp` | `text_field`, evento `TextInput`, Backspace/Canc, due icone Lucide già presenti |

Nessun framework nuovo, nessuna dipendenza nuova. Il thread di scrittura usa `std::async` della libreria standard, le
anteprime sono BMP scritte e lette con SDL.

## 2. Formato di salvataggio

JSON `aeternum-save`, formato 27, con i metadati di [PHASE_2_13_SAVE_SYSTEM.md](PHASE_2_13_SAVE_SYSTEM.md) § 1:
- versione del gioco;
- scenario e SHA-256 dei suoi dati;
- data di gioco e Stato giocato;
- data del salvataggio;
- tipo, nome e tempo di gioco;
- seme e checksum dello stato;
- integrità del file.

## 3. Dati serializzati e ricostruiti

Si serializza tutto lo stato della simulazione già salvato al formato 26 ([PHASE_2_13_AUDIT.md](PHASE_2_13_AUDIT.md) § 2).
Non si serializzano, e vengono ricostruiti: regole e sistemi, texture, cache, etichette, interfaccia, camera e
diagnostica (§ 3 dell'audit). La fase non ha aggiunto stato di gioco: solo metadati.

## 4. Migrazioni e compatibilità

Il passo 26 → 27 si fa in memoria, è deterministico e non tocca il file ([PHASE_2_13_MIGRATIONS.md](PHASE_2_13_MIGRATIONS.md)).
- **I formati 1–26** restano leggibili.
- **Un file di formato 27** viene rifiutato, come «più recente», dalle versioni precedenti.
- **Il salvataggio reale del giocatore** (`autosave.json`, formato 26, 21 MB) è stato provato su una copia: elencato,
  migrato, caricato e salvato di nuovo. L'originale è identico byte per byte.

## 5. Salvataggio automatico e rapido

- **Automatico.** Rotazione su `autosave-1..3.json`; un file danneggiato non viene mai sovrascritto; il vecchio
  `autosave.json` resta. Frequenza nelle Opzioni, come prima.
- **F5.** Aggiorna `quicksave.json`, il precedente resta come `.bak`. **F9** lo riprende dopo una conferma.
- **Scrittura.** Mai due insieme. Sul thread del gioco restano 15–63 ms per la copia e l'anteprima; costruzione, scrittura
  e verifica avvengono su un altro thread (0,9–1,3 s per 21 MB).

## 6. Scenari realmente disponibili

`world_1444` (300 nazioni, bozza) e `demo_1444` (13 nazioni, dimostrativo). Nessuno scenario aggiunto né simulato. I
metadati vengono dai file e dalle regole; quello che manca è detto «non indicato nei dati»; l'anteprima è la mappa politica
del file dello scenario ([PHASE_2_13_SCENARIO_SELECTION.md](PHASE_2_13_SCENARIO_SELECTION.md)).

## 7. Test di andata e ritorno

`SaveSystem.RoundTripOfAWholeGameKeepsEveryPersistentField` usa una partita del mondo con **tutti i sistemi del motore**
(`install_engine_systems`), fatta avanzare di 485 giorni, poi salvata, caricata e con i sistemi reinstallati come fa il
gioco. Confronta campo per campo:
- data, Stato giocato, seme, contatori;
- titolare e controllore di ogni provincia;
- eserciti (proprietario e posizione);
- relazioni (guerre comprese), trattati, personaggi, casate;
- capi di Stato dopo le successioni;
- paesi (economia), registro, eventi in attesa;
- il checksum.

Poi confronta **come dati**: lo stato riscritto è lo stesso JSON del primo salvataggio, cioè ogni campo persistente
insieme. Infine fa avanzare le due partite di 60 giorni, e restano uguali. Lo completa
`ACopyOfTheGameIsAFaithfulAndFrozenSnapshot`, che verifica l'istantanea usata dalla scrittura senza fermo.

## 8. File danneggiati e caricamento fallito

- **`EveryBadFileHasItsOwnProblemAndStaysOnDisk`.** Nove file sbagliati: troncato, vuoto, un byte cambiato, integrità
  assente, formato più recente, formato inesistente, campi mancanti, scenario mancante, JSON estraneo. Ognuno ha il suo
  problema, nessuno si carica, nessuno viene toccato.
- **`MissingReferencesFailTheLoadWithoutTouchingTheGameInProgress`.** Un esercito assegnato a uno Stato inesistente viene
  rifiutato; la partita in corso e il file non cambiano.
- **`FailedWritesLeaveThePreviousSaveUntouched`.** Disco pieno, permesso negato, interruzione e rinomina simulati: il
  salvataggio precedente resta identico e il file temporaneo viene rimosso.
- **`AnUnreachableFolderIsSaidNotThrown`**, **`AFailedMigrationKeepsTheOriginal`**.
- **Nel gioco** (`s213_views`, quattro misure): F9 su un salvataggio rapido danneggiato mostra la causa; la data e lo Stato
  della partita in corso restano uguali (`expect-date same`).

## 9. Test

| Suite | Risultato |
|---|---|
| CI | **1473 test: 1472 superati, 1 saltato** (`Grib.ReadsARealEra5FileWhenOneIsGiven`, senza file ERA5); erano 1453 |
| Release | **1473 test: 1472 superati, 1 saltato** (lo stesso) |
| Nuovi | `SaveSystem.*` (11: scrittura, `.bak`, guasti, cartella, nove file sbagliati, riferimenti, round trip completo, migrazione 26 → 27, migrazione fallita, fixture, istantanea), `SaveCatalog.*` (9: nomi, Unicode, filtri e ordine, «Continua», rotazione, parole, scenari, pagine della shell, campo di testo) |
| Cambiati | `MainMenu.EntriesInTheRequiredOrder` e `PauseEntries` (8 e 5 voci). Quattro test esistenti modificavano a mano un salvataggio di formato 27, che ora il controllo d'integrità rifiuta prima: `Save.ScenarioChangesAreWarned` e `BattlesAndSieges.SavedAndLoadedDuringASiegeAndABattle` usano un file di formato 26 (quello che simulano: un file più vecchio o uno scenario cambiato); `Robustness.BrokenSavesAreRefusedWithAReason` risigilla il file (`tests/save_test_support.hpp`), perché il guasto arrivi agli invarianti che vuole provare. Nessun controllo è stato tolto |

Durante la fase il primo giro completo aveva 2 fallimenti, proprio questi ultimi due test. Sono stati corretti come
descritto e le due suite rieseguite per intero.

## 10. Script nel gioco

`artifacts/phase-2.13/scripts/run213.sh`, build Release, finestra nascosta. Ogni esecuzione ha una cartella di salvataggi
nuova, preparata con:
- la fixture di formato 26;
- un file troncato;
- un file di formato 99;
- un file con lo scenario mancante;
- un `quicksave.json` danneggiato.

| Script | Misure | Esito |
|---|---|---|
| `s213_views` (menu, scenari, nazione, salvataggio, sostituzione annullata e confermata con `.bak`, elenco con quattro problemi, caricamento con conferma, errore di F9) | 1280×720 150%, 1366×768 «125%», 1920×1080 100%, 2560×1440 150% | 4/4, 0 errori |
| `s213_continue_off` («Continua» spenta con soli file danneggiati) | le stesse quattro | 4/4, 0 errori |
| `s213_keyboard` (menu, Scenari, Carica, «Continua» solo da tastiera) | 1600×900 | 1/1, 0 errori, anche in `regress213.sh` |

In nessuna esecuzione è stato cancellato un file: l'elenco della cartella dopo ogni esecuzione è in
`logs/*_folder_after.txt`.

## 11. Regressioni

`artifacts/phase-2.13/scripts/regress213.sh` (build CI): **31/31**, 0 errori. Contiene:
- tutti gli script delle fasi 2.3–2.12.2;
- `s2122_figma_views` alle due misure;
- lo script della tastiera 2.13.

Tre script della fase 2.3 seguono un percorso che la fase 2.13 ha cambiato, per richiesta del brief: «Salva» ora apre una
pagina, «Nuova partita» passa dagli scenari, il menu ha otto voci. Per loro sono state usate copie adattate
(`s23_menu_213`, `s23_pause_213`, `s23_scenes_213`), che dichiarano in testa che cosa cambia. Gli originali sono intatti.

Le regressioni sono state eseguite prima delle ultime correzioni:
- due test;
- la nota delle Opzioni (solo testo).

Nessuna delle due tocca il comportamento degli script. Le suite CI e Release e lo script della tastiera sono stati invece
rieseguiti dopo.

## 12. Schermate

In `artifacts/phase-2.13/screens/`, PNG, 12 per misura alle quattro misure (48). Quelle a 1920×1080 e a 1280×720 sono state
controllate a vista; delle altre misure, tre.

| Stato richiesto | File |
|---|---|
| 1. Menu principale | `*_01_main_menu.png` |
| 2. Selezione dello scenario | `*_02_scenario_selection.png`, `*_02b_scenario_demo.png` |
| 3. Nazione dopo lo scenario | `*_03_nation_after_scenario.png` |
| 4. Carica con più salvataggi | `*_04_load_game.png` |
| 5. Salva | `*_05_save_game.png` |
| 6. Conferma di sostituzione | `*_06_overwrite_confirm.png` |
| 7. Salvataggio problematico | `*_07_problem_save.png` (suggerimento con la causa), `*_07b_load_confirm.png` |
| 8. Caricamento riuscito | `*_08_load_success.png` |
| 9. Errore di caricamento | `*_09_load_error.png` |
| 10. Menu a risoluzione ridotta | `1280x720_150_01_main_menu.png`, `*_10_continue_off.png` |

## 13. Criteri di completamento

| # | Criterio | Stato |
|---|---|---|
| 1 | Nuova partita dal menu | sì |
| 2 | Selezione con gli scenari reali | sì (2) |
| 3 | Nazione coerente con lo scenario | sì |
| 4 | Salvare | sì |
| 5 | Caricare un salvataggio valido | sì |
| 6 | Il round trip conserva lo stato | sì (motore completo, confronto come dati) |
| 7 | Gli errori non distruggono la sessione | sì (test e gioco) |
| 8 | Nessun salvataggio cancellato | sì |
| 9 | Sovrascrittura con conferma | sì |
| 10 | Formato versionato | sì (27) |
| 11 | Migrazioni documentate e testate | sì |
| 12 | Salvataggio automatico e rapido | sì |
| 13 | Componenti nativi | sì (la schermata delle nazioni resta quella di prima, § 15) |
| 14 | CI e Release superati | sì |
| 15 | Regressioni verificate | sì (con le copie adattate, § 11) |
| 16 | Modifiche locali conservate | sì |

## 14. Modifiche al repository

- **Nuovi:**
  - `src/game/save_catalog.{hpp,cpp}`, `src/app/save_ui.cpp`;
  - `tests/test_save_system.cpp`, `tests/test_save_catalog.cpp`, `tests/save_test_support.hpp`;
  - `tests/fixtures/saves/` (fixture e README);
  - i sette documenti;
  - `artifacts/phase-2.13/`.
- **Cambiati:**
  - `src/sim/save.{hpp,cpp}` (solo serializzazione: nessuna regola di gioco);
  - `src/game/main_menu.*`, `src/app/{shell,menu_ui,start_ui,application,commands,editor_mode,ui_components}.*`;
  - `src/ui/{context,components,sdl_input,icons}.*`;
  - `src/CMakeLists.txt`, `src/app/CMakeLists.txt`, `tests/CMakeLists.txt`;
  - i test elencati al § 9;
  - `docs/simulation.md`, `docs/main-menu.md`, `ROADMAP.md`.
- **Ramo e commit:** `main` a `68796ca`, invariati. Nessun commit, push o cambio di ramo; nessun `reset` o `clean`.
- **`git status`:** 464 voci (456 all'inizio), tutte le modifiche locali precedenti conservate.
- **Salvataggi del giocatore:** non toccati; nessun processo del gioco aperto. Le fasi 2.14 e 2.15 non sono state avviate.

## 15. Problemi residui

| Gravità | Problema |
|---|---|
| Media | **La schermata delle nazioni** è ancora disegnata con il vecchio sistema (non con `src/ui`): il brief chiedeva di mantenerne il flusso, non di rifarla. Le sue schede «Scenari» e «Salvataggi» restano accanto alle pagine nuove |
| Media | **Il 125%** non è un passo della scala dell'interfaccia: la prova a 1366×768 gira al 120%. La scala dello schermo di Windows non si può simulare con una finestra nascosta |
| Bassa | Lo **stato «in corso»** del caricamento dura un frame più il caricamento, che avviene sul thread del gioco (circa 1–2 s per 21 MB): la finestra resta ferma finché non finisce. Il salvataggio invece non ferma il gioco |
| Bassa | Il **campo di testo** non ha cursore mobile, selezione né incolla (scrittura e cancellazione alla fine) |
| Bassa | La finestra di **conferma della sostituzione** mostra una barra di scorrimento anche quando il testo entra: è il comportamento del componente `ui::confirm`, già nelle fasi precedenti |
| Bassa | **Anteprime BMP** da 225 KB accanto ai salvataggi; nessuna anteprima per i file scritti prima della fase (al suo posto lo stemma, se lo scenario è quello caricato) |
| Bassa | Le **regressioni** sono state eseguite prima delle due correzioni finali ai test e alla nota delle Opzioni (§ 11) |
