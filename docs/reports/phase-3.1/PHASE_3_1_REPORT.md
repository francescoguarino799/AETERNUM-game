# Fase 3.1 — Sistema politico e identità degli Stati

Data: 2 dicembre 2026. Esito: **completata con riserve** (in attesa della revisione del proprietario; la fase 3.2 non è iniziata).

## Nota sulla numerazione

Nel `ROADMAP.md` ufficiale «Fase 3.1» indica già il bilanciamento dell'economia iniziale (27 ottobre 2026), e la Macrofase 3 si intitola «Governo ed economia». In `docs/ROADMAP.md` «Fase 3.1» è invece il motore della simulazione. Nessun documento del repository contiene la «Macrofase 3 — Evoluzione dinamica» citata nel brief. Questa fase usa il nome del brief, ma nel ROADMAP è registrata alla riga «Governo: leggi, riforme, corte, legittimità», senza rinumerare le fasi già chiuse. La numerazione va decisa dal proprietario.

## 1. Audit iniziale: cosa c'era e cosa mancava

| Richiesta del brief | Prima della fase | Dopo |
|---|---|---|
| Stato separato da governo e dinastia | Il tag esisteva già. Il «governo» era solo la coalizione dentro `Polity`, senza identità propria. | Il tag resta l'identificativo permanente. `StateIdentity` tiene nome breve, titolo, storia dei nomi, simbolo, ideologia e governo in carica (id, data, causa). |
| Identità: nome ufficiale, nome breve, storia | C'era solo `Nation::name`, che il salvataggio non conservava. | `Nation::name` resta l'unico proprietario del nome corrente, che ora viene salvato. Il nome breve è ricavato da 25 prefissi ed è segnato come «ricavato»; se non si può ricavare resta «non specificato». |
| Modello di governo (15 forme) | 13 regimi in `politics.json`. | 21 regimi, tutti classificati in `statehood.json` (famiglia, legittimazione, successione, limiti). Gli 8 nuovi, elencati sotto, ereditano le istituzioni da un regime esistente (`like`) e non sono assegnati a nessuno Stato del 1444. La teocrazia corrisponde al regime `ecclesiastical`, la confederazione a `confederal`. |
| Dinastie e successioni | Leggi `male_preference`, `agnatic` ed `elective`, più contese e crisi. | Aggiunta la legge `designated` (erede designato). Il metodo di successione si può leggere: primogenitura, agnatizia, elettiva, designata, contestata, oppure quello del regime se il trono non c'è. Una dinastia porta fondatore, fondazione ed estinzione. Una pretesa dinastica (documentata, generata, crisi, eletta, usurpatore) dà una legittimità dinastica letta dalle regole. |
| Transizioni di regime con regole | Esistevano `reform_to`, `centralize_to` e `overthrow_to`, decisi dalla politica interna. | 13 transizioni dichiarate. Ognuna ha requisiti (legittimità, stabilità, accentramento, fedeltà dell'esercito, crisi, anno) e costi. Quelle non ammesse sono rifiutate con il motivo. |
| Nomi dinamici | Assenti. | `rename_state` registra la storia dei nomi. Una transizione con `rename` cambia il nome («Regno di X» → «Repubblica di X») solo se la famiglia di regime cambia e il nome breve è noto: nessun nome viene inventato. |
| Ideologie con data | Assenti. | 11 ideologie, ciascuna con anno di introduzione e famiglie ammesse. Nel 1444 sono disponibili solo `custom`, `monarchic_tradition`, `theocratic_tradition` e `civic_republicanism` (1400). Le date sono convenzioni del gioco e il file lo dichiara. |
| Stabilità e legittimità | Esistevano `CountryEconomy::stability`, `Polity::legitimacy` e la crisi. | Riusate così come sono, senza nuove variabili. I costi delle transizioni agiscono su queste. |
| Eventi politici strutturati | Esistevano solo le righe di testo `Polity::history`. | `PoliticalEvent` registra id, Stato, tipo (government, regime, succession, dynasty_extinct, rename, ideology, institution), giorno, e per ogni dato il prima e il dopo (governo, regime, dinastia, sovrano, nome, ideologia), con causa e conseguenze. Gli eventi sono salvati. |
| Integrazione nel pannello | La scheda Politica esisteva. | Nuove sezioni «Stato e governo», «Cronologia politica» e, per lo Stato giocato, «Cambi di regime». Le azioni `stc:<id>` sono spente con il motivo quando non sono ammesse. |
| IA | L'IA economica, militare e diplomatica non legge i regimi nuovi. | Il motore completo gira per un anno con la fase attiva ed è deterministico (test 16). L'IA non decide cambi di regime: li producono la politica interna e il giocatore. |

Gli 8 regimi nuovi sono `elective_monarchy`, `mercantile_republic`, `aristocratic_republic`, `constitutional_republic`, `parliamentary_republic`, `provisional_government`, `military_government` e `tribal_government`.

## 2. Architettura

**Prima.** Un solo oggetto, `Polity`, mescolava regime, istituzioni, coalizione e crisi. `Court` teneva il sovrano. Il nome stava solo nello scenario.

**Dopo.** Le parti sono separate, e ciascuna ha un solo proprietario:

- **Stato.** Il tag, il campo `GameState::identities[tag]` e `Nation::name`.
- **Governo.** Il regime e le istituzioni restano in `Polity` (sim/politics). L'id del governo in carica sta in `StateIdentity`. Un governo nuovo si apre a ogni cambio di regime (`change_regime`), di capo (`set_head` / `install_head`) o di coalizione (`resolve_uprising`, `replace_government`), sempre con `open_government` di `political_events.hpp`.
- **Dinastia.** `Court`, `Dynasty` e `Character` (sim/dynasty). Una successione o l'estinzione di una casa non chiude mai lo Stato.
- **Regole.** In `data/rules/statehood.json`. Il caricatore (`load_statehood_rules`) rifiuta un regime di `politics.json` senza classe e una transizione verso un regime sconosciuto.
- **Calendario.** Nessun nuovo sistema mensile: l'elenco canonico dei sistemi e i checksum del laboratorio restano invariati. Le identità si costruiscono all'installazione (`install_statehood`) per gli Stati che non ne hanno, cioè una partita nuova o un salvataggio precedente.
- **Legittimità dinastica.** Si legge su richiesta (`dynastic_legitimacy_of`). −1 significa «secondo le regole». Così il valore è lo stesso in una partita continuata e in una ricaricata: il round trip del salvataggio lo verifica.

## 3. File

**Nuovi:**

- `src/sim/statehood.hpp`
- `src/sim/statehood.cpp`
- `src/sim/political_events.hpp`
- `data/rules/statehood.json`
- `tests/test_statehood.cpp`

**Modificati in `src/sim`**, ogni modifica limitata al sistema politico:

| File | Modifica | Motivo |
|---|---|---|
| `simulation.hpp` | Nuove strutture; nuovi campi in `Dynasty` e `Court`. | Dati della fase. |
| `politics.cpp` / `.hpp` | Il caricatore accetta i regimi `like`. Gli eventi `regime` e `government` sono registrati. Nuove `replace_government` e `install_head`. | Registrare i cambi; installare un capo dopo una transizione. |
| `dynasty.cpp` | Successione designata, evento di successione, estinzione della casa, pretesa. | Successioni ed estinzione. |
| `engine.cpp` / `.hpp` | Carica `statehood.json` e installa le identità. | Integrazione. |
| `save.cpp` / `.hpp` | Formato 28: identità, eventi, contatori, nome delle nazioni, nuovi campi di `Court` e `Dynasty`. Migrazione 27 → 28 senza cambiamenti al file. | Persistenza. |

**Interfaccia:**

- `src/game/politics_card.cpp` / `.hpp`: parametro facoltativo `const sim::StatehoodRules*`.
- `src/app/panel_ui.cpp`: passa le regole e gestisce `stc:`.

**Build:** `src/CMakeLists.txt` e `tests/CMakeLists.txt`.

## 4. Salvataggi

- **Formato 28.** Un salvataggio di formato 27 si carica: è dichiarato convertito, ogni Stato riceve la sua identità e il nome resta quello dello scenario, perché prima della fase non era salvato. Lo verifica un test.
- **Formati precedenti.** Passano per le migrazioni esistenti.
- **Salvataggi dell'utente.** Nessuno è stato toccato o cancellato.

## 5. Test

`tests/test_statehood.cpp` contiene 15 test e copre i 17 scenari del brief:

| # | Scenario | Test |
|---|---|---|
| 1 | Nuovo governo, stesso Stato | `ANewGovernmentIsTheSameState` |
| 2 | Da monarchia a repubblica | `AMonarchyBecomesARepublicAndStaysTheSameState` |
| 3 | La repubblica cambia orientamento | `ARepublicOpensAndClosesItsCouncils` |
| 4 | Estinzione della dinastia, lo Stato resta | `AHouseDiesOutAndTheStateGoesOn` |
| 5 | Successione contestata | `AContestedSuccessionIsShownAsContested` |
| 6 | Sovrano sostituito | `ANewRulerReignsOverTheSameState` |
| 7, 8 | Cambio del nome ufficiale, nome breve conservato | `ARenameKeepsTheShortNameAndTheTag`, test 2 |
| 9, 10 | Province, relazioni e trattati invariati | Controllati in 1, 2, 4, 6, 7 (`expect_same`) |
| 11 | Eventi registrati | In ogni test |
| 12 | Tag stabile | 2, 7 |
| 13 | Transizione non ammessa rifiutata | `ATransitionTheRulesDoNotAllowIsRefused` |
| 14 | Ideologia anacronistica rifiutata | `AnAnachronisticIdeologyIsRefused` |
| 15 | Identità di tutte le 300 nazioni | `EveryNationOf1444HasItsIdentity` |
| 16 | Motore e IA per un anno, deterministici | `TheEngineAndItsAiRunWithThePhase` |
| 17 | Il pannello mostra i valori della simulazione | `ThePanelShowsWhatTheSimulationHolds` |
| — | Regole, classificazione, regimi del 1444 | `RulesClassify…`, `NoRegimeAddedByThePhase…` |
| — | Salvataggio e formato 27 | `IdentitiesEventsAndNamesSurviveASave` |

**Esito delle suite complete:** CI 1519 superati e 1 saltato su 1520; Release 1519 superati e 1 saltato su 1520. Il test saltato è lo stesso di prima della fase.

**Regressioni trovate e corrette durante la fase:**

- Un iteratore su un oggetto temporaneo nel caricamento delle identità rendeva illeggibili i salvataggi.
- La legittimità dinastica, scritta in modo pigro, faceva divergere una partita ricaricata dalla stessa partita continuata. Ora si legge su richiesta.

## 6. Prestazioni

Non c'è un nuovo sistema mensile. Le identità si costruiscono una volta sola, all'installazione. Le interrogazioni della scheda sono lineari nelle province (`existence`) e negli eventi. Non sono state fatte misure dedicate: la suite non mostra variazioni nei tempi del laboratorio.

## 7. Riserve e funzioni parziali

- **Mai vista a schermo né giocata.** La scheda è verificata solo dai test sui dati che mostra.
- **L'IA non sceglie transizioni né ideologie.** Colpi di Stato, rivoluzioni, `interim` e `settle` sono regole con `action: false`: oggi nessun sistema le applica da solo, perché la politica interna usa ancora i propri `overthrow_to`. Collegarle è lavoro delle fasi successive.
- **Comandi mancanti.** Il giocatore non ha ancora un comando nell'interfaccia per rinominare lo Stato, scegliere l'ideologia o designare l'erede. Le funzioni esistono e sono testate.
- **Date convenzionali.** Gli anni di introduzione delle ideologie e delle transizioni sono convenzioni del gioco, non dati storici, e il file lo dichiara.
- **Nome breve.** Si ricava solo dai prefissi noti. Gli altri nomi restano «non specificato».
- **Storia dei simboli.** `past_symbols` esiste ma è vuoto: il cambio di simbolo appartiene alla fase 3.4.
- **Dissoluzione.** `dissolved` esiste ma nessun sistema lo imposta: appartiene alla fase 3.3.

## 8. Preparazione alle fasi 3.2–3.8

Gli eventi politici, gli id dei governi e la storia dei nomi sono la base per le fasi successive:

- per le cronologie;
- per la dissoluzione e la nascita degli Stati (`dissolved`, `existence`);
- per i simboli che cambiano con il regime (`past_symbols`);
- per un'IA che valuti le transizioni (`transitions_for` restituisce già ammissibilità e motivo).
