# Simulation Lab: audit dell'architettura (Priorità 1.1)

Audit eseguito il 5 novembre 2026 sul repository `aeternum`. Nessun componente del laboratorio è stato implementato.

**Classificazioni usate:** VERIFICATO (dimostrato dal codice o da un test eseguito), PARZIALE (presente ma incompleto), ASSENTE (non implementato), NON VERIFICATO (non dimostrato), PROPOSTA (soluzione futura).

---

## 1. Executive summary

**La simulazione senza interfaccia esiste già.** `aeternum_sim run` ha completato 100 anni con tutti i sistemi, senza SDL né OpenGL, e il suo checksum è ripetibile. La fase 1.2 non deve separare il motore dalla GUI: deve rendere affidabile e identificabile ciò che già gira.

| Domanda | Risposta | Stato |
|---|---|---|
| Serve la GUI per simulare? | No: `src/sim` dipende solo da `geo` e `world` | VERIFICATO |
| La stessa partita è ripetibile? | Sì, con lo stesso binario e gli stessi dati, anche dopo salva e ricarica | VERIFICATO |
| Si può arrivare al 1821? | Il calendario sì; una corsa intera non è mai stata eseguita | NON VERIFICATO |
| Quanto costerebbe una corsa intera? | Stima da 37 a 57 minuti, estrapolata da 100 anni misurati | NON VERIFICATO |
| Il motore fornisce già le statistiche? | Economia e guerra quasi tutte; politica e geopolitica in parte; demografia per niente | PARZIALE |
| Si possono confrontare due IA? | Solo con due binari o due cartelle di dati; l'IA non ha identità | PARZIALE |

**Quattro problemi architetturali contano più degli altri:**

1. **L'installazione dei sistemi è scritta in tre copie**, in `src/sim/main.cpp`, `src/app/application.cpp` e `src/export/main.cpp`. Nessun test dimostra che la partita del gioco e quella del simulatore coincidano.
2. **Una partita non è identificabile.** Né il salvataggio né il checksum registrano regole, binario o dati geografici. Con 244 voci non registrate in Git, nemmeno il commit identifica il codice.
3. **I dati mancanti non bloccano la corsa.** Senza mappa `aeternum_sim` simula senza eserciti, avvisa solo su stderr ed esce con codice 0. Un esperimento potrebbe sembrare valido senza esserlo.
4. **Le statistiche di lungo periodo si perdono.** I conti mensili conservano 24 mesi, la storia delle province 96 cambiamenti per provincia, e le diagnostiche non sopravvivono a un ricaricamento.

**Sul costo:** il 53% del tempo di 100 anni è nel sistema `finance` e il 17% nei mercati; i sistemi giornalieri pesano solo il 2,7%. Saltare giorni non servirebbe e non è necessario: il collo di bottiglia è mensile.

---

## 2. Baseline verificata

| Voce | Atteso dal rapporto E4.5.2 | Misurato | Esito |
|---|---|---|---|
| Commit | `68796ca` | `68796ca` | Coincide |
| Formato di salvataggio | 26 | 26 (`src/sim/save.hpp:29`) | Coincide |
| Voci Git | 243 | **244** | Differisce di 1 |
| Modificati / non tracciati | 80 / 163 | 80 / **164** | Differisce di 1 |
| In stage | 0 | 0 | Coincide |
| Test CI | 1243/1243 | **1242 superati, 1 saltato**, 0 falliti | Vedi sotto |
| Test Release | 1243/1243 | **1242 superati, 1 saltato**, 0 falliti | Vedi sotto |

**La voce in più** è `data/world/agriculture/`, residuo della fase E4.5.3 interrotta da questa priorità.

**Il test saltato** è `Grib.ReadsARealEra5FileWhenOneIsGiven`: richiede la variabile `AETERNUM_GRIB_SAMPLE`, che in questa esecuzione non era impostata (`tests/test_environment.cpp:1298`). Non è un fallimento, ma il totale di 1243 superati non è stato riprodotto.

**Residui di E4.5.3, preservati e non usati dal motore:**

| Percorso | Contenuto | Git |
|---|---|---|
| `tools/validation/hyde_provinces.py` | Incrocio tra HYDE 3.3 e province | Non tracciato (dentro `tools/`, già non tracciata) |
| `data/world/agriculture/hyde33_1444.json` | Tabella derivata, 2934 province | Non tracciato |
| `data/geo/raw/hyde33/` | 8 raster, 538 MB | Ignorato |

Nessun codice di gioco è stato modificato da E4.5.3 né da questa fase. Se E4.5.3 riprende o va abbandonata è una decisione aperta (§20).

---

## 3. Architettura attuale

### Livelli

```
aeternum (gioco)  ── SDL3, OpenGL, app, render, game, editor
aeternum_sim (CLI) ┐
aeternum_export    ┼── aeternum_sim (libreria)
aeternum_tests     ┘        └── aeternum_world ── aeternum_geo
```

**Dipendenze tra moduli** (VERIFICATO, dagli `#include` di `src/`):

| Modulo | Dipende da |
|---|---|
| `sim` | `geo`, `world` |
| `world` | `geo` |
| `game` | `heraldry`, `sim`, `geo`, `world`, `map` |
| `render` | `map`, `geo`, `world` |
| `app` | tutti i precedenti, più `editor`, `importer`, `ui_rml` |

- **Header:** nessun ciclo di `#include` in tutto `src/`.
- **Coppie reciproche tra moduli di `sim`:** 6, tra `.cpp` che includono l'uno l'header dell'altro: `currency`/`economy`, `diplomacy`/`succession`, `economy`/`war_city`, `military`/`succession`, `war_city`/`war_crown`, `war_city`/`war_peace`. Non impediscono la compilazione né il laboratorio, ma rendono più difficile estrarre un singolo sistema.
- **SDL in `sim` e `world`:** nessun include. Il collegamento di `aeternum_sim.exe` non contiene SDL né OpenGL.

### Componenti

| Componente | File | Responsabilità | Dipendenze | Integrazione | Disponibilità | Limitazioni |
|---|---|---|---|---|---|---|
| Entry point gioco | `src/app/main.cpp`, `application.cpp` | Finestra, ciclo, input, scene | SDL3, tutto | `clock_.due(dt)` → `sim_->run(days)` | Non serve al laboratorio | Copia propria di `install_systems` |
| Entry point CLI | `src/sim/main.cpp` | `run`, `economy`, `paths`, `movement`, `exposure`, `campaign` | `aeternum_sim`, `world` | Stesso motore | **Riutilizzabile** | `main` di 440 righe, nessun manifesto, stampa fissa |
| Motore | `sim::Simulation` (`simulation.hpp/.cpp`) | Calendario, eventi, sistemi, checksum | `GameState` | `run()` → `step()` | **Riutilizzabile** | Nessuna misura di tempo per sistema |
| Stato | `sim::GameState` (`simulation.hpp:659`) | Tutto lo stato dinamico | `world::Campaign` | Letto e scritto dai sistemi | **Riutilizzabile** | Struttura unica molto ampia |
| Tempo reale | `sim::SimulationClock` (`clock.*`) | Pausa, velocità, giorni dovuti | `time.json` | Solo nel gioco | Non serve | Nessuna |
| Date | `sim/date.*` | Calendario gregoriano prolettico | Nessuna | Unico punto di aritmetica | **Riutilizzabile** | Date giuliane delle fonti non convertite |
| Stati | `CountryEconomy`, `world::Nation` | Conti, sovrani | `currency` | Mappe ordinate per sigla | **Riutilizzabile** | Stato «vivo» da derivare |
| Province | `world::ProvinceState`, `ProvinceEconomy`, `ProvinceGoods` | Titolare, controllore, sviluppo, merci | Mappa | Mappe ordinate per id | **Riutilizzabile** | Nessuna popolazione |
| Militare | `military.*`, `army_*`, `climate_exposure.*` | Eserciti, battaglie, assedi, rifornimenti, freddo, caldo | Grafo | 6 sistemi giornalieri e 3 mensili | **Riutilizzabile** | File da 3054 righe |
| Economia | `economy.*`, `goods.*`, `trade.*`, `merchants.*`, `policy.*`, `currency.*`, `crises.*` | Conti, mercati, flussi, mercanti, dazi, valute, crisi | Mappa | Sistemi mensili e annuali | **Riutilizzabile** | Scala del grano incoerente (E4.5.2) |
| Diplomazia | `diplomacy.*` | Opinioni, alleanze, trattati, tregue | Grafo, dinastie | 1 sistema e 1 di IA, mensili | **Riutilizzabile** | Nessuna |
| Guerra | `war_peace.*`, `war_goals.*`, `war_city.*`, `war_crown.*`, `succession.*` | Trattati, obiettivi, città, sorte dei sovrani, contese | Militare, diplomazia | Mensili, più uno giornaliero | **Riutilizzabile** | Dipendenze reciproche |
| Dinastie | `dynasty.*`, `politics.*`, `electoral.*` | Corti, successioni, regimi, fazioni | Regole | Mensili e annuali | **Riutilizzabile** | Famiglie mai rimosse |
| Eventi | `GameState::schedule`, `court_events.*` | Coda datata, eventi Lua | Lua, sol2 | Nel passo di ogni giorno | **Riutilizzabile** | Non sono eventi strutturati per l'analisi |
| Clima | `world/seasonal_climate.*`, `climate_history.*`, `movement_environment.*` | Mesi per provincia, 1421–2008 | `data/geo/build` | Attraverso il grafo | **Riutilizzabile** | Dati non versionati; cache non adatta ai thread |
| Logistica | `movement_graph.*`, `requisition_and_supply` in `military.cpp` | Percorsi, approvvigionamento | Boost.Graph | Chiusura del mese | **Parziale** | Rifornimento in patria per regola (E4.5.2) |
| IA | `ai.*`, `think` in `diplomacy.cpp`, `war_*` | Regole in ordine fisso | Regole | 4 o più sistemi mensili | **Parziale** | Nessuna identità di versione |
| Salvataggi | `save.*`, `war_save.*` | JSON atomico, migrazioni | `nlohmann_json` | CLI e gioco | **Riutilizzabile** | Niente regole né binario nel file |
| Validazione | `invariants.*`, `aeternum_validate`, CLI dei dati | Invarianti e dati | Stato | `--check`, caricamento | **Parziale** | Non copre diplomazia, corti, politica |
| Rapporti | `money_report.*`, `military_report.*`, `war_stats.*`, `logistics_stats.*`, `campaign_diagnostics.*` | Osservano senza cambiare il checksum | Stato | Tra un giorno e l'altro | **Riutilizzabile** | Formati diversi, nessuno schema comune |
| Validazione esterna | `tools/validation/`, `scripts/war_report.js` | NetworkX, OR-Tools, aggregati | Python in `.toolchain` | Leggono i JSON | **Riutilizzabile** | Facoltativi |

### Punti dove la simulazione dipende dalla grafica

**Nessuno** (VERIFICATO). L'accoppiamento è nel verso opposto: il gioco conosce il simulatore, e tre punti d'ingresso ripetono l'installazione dei sistemi.

---

## 4. Ciclo di vita della partita

| # | Operazione | Funzione responsabile | Note |
|---|---|---|---|
| 1 | Creazione | `Simulation::Simulation` (`simulation.cpp:42`) | Riceve `Campaign` e `Setup` |
| 2 | Scenario | `world::load_campaign` | `validate_campaign` c'è **solo nel gioco** |
| 3 | Nazioni | Da `campaign.json`, poi `install_economy` (`economy.cpp:439`) | Tesoro iniziale da `forecast` |
| 4 | Province | `load_campaign`, poi `install_economy`, `build_markets` | Coste e mercati richiedono la mappa |
| 5 | Eserciti | `raise_starting_armies` | Una volta sola (`starting_armies_raised`) |
| 6 | Relazioni | Da `campaign.json`: 101 relazioni di 14 tipi | Attive dall'inizio, comprese 15 guerre |
| 7 | Dinastie | `install_dynasties`, `install_politics` | Generano con flussi `dynasty:<tag>`, `politics:<tag>` |
| 8 | Economia | `install_economy`, `install_currencies`, `install_goods`, `install_merchants`, `install_policy`, `install_crises` | L'ordine conta: le valute convertono i tesori |
| 9 | Casualità | `Setup::seed`; `Rng::stream` per ogni uso | Nessuno stato da inizializzare |
| 10 | Avvio | `install_core_rules`, `schedule_documented_events`, installazioni | 29 sistemi nella configurazione completa |
| 11 | Avanzamento | `Simulation::run` → `step` | Una giornata alla volta |
| 12 | IA | `ai_economy`, `ai_military`, `ai_march_pace`, `ai_diplomacy`, parti di `war_*` | Sistemi come gli altri |
| 13 | Sistemi | Lista ordinata di `Simulation::systems_` | Giornalieri, mensili, annuali |
| 14 | Eventi | `step`, prima dei sistemi | I gestori possono programmarne altri per lo stesso giorno |
| 15 | Salvataggio | `write_save`, `load_save`; poi si reinstallano le regole | `Application::load_game`, `--roundtrip-at` |
| 16 | Conclusione | `finished()`: `today >= end_day` | **Nessuna logica di fine partita** |

**Senza GUI** il motore si inizializza già: VERIFICATO con `aeternum_sim run`.

**Inizializzazioni che sembrano visive ma cambiano la simulazione** (VERIFICATO dal codice):

| Dato | Dove viene letto | Effetto se manca |
|---|---|---|
| `data/geo/build/world.aegeo` | Coste, mercati, grafo | Nessuna costa; **nessun esercito** |
| `environment.aeenv`, `climate.aeclim` | Ambiente di marcia | Marcia sulla sola distanza |
| `climate_history.aehist` (165 MB) | Anni storici | Solo clima moderno di riferimento |
| Regole in `data/rules/` | Ogni sistema | Il sistema non si installa, con solo un avviso |

Questi file sono in `data/geo/build`, **ignorata da Git**: due macchine possono produrre partite diverse senza accorgersene.

**Differenze statiche tra CLI e gioco:**

| Punto | CLI | Gioco |
|---|---|---|
| Stato giocato | `""`, osservatore | Scelto nel menu (`menu_ui.cpp:541`) |
| `validate_campaign` | No | Sì |
| Meta del salvataggio | Vuota: niente versione né hash | Versione e SHA-256 dello scenario |
| Caricamento regole | A ogni installazione | Una volta all'avvio |
| Ordine di installazione | Identico nella lettura del codice | Identico nella lettura del codice |

L'uguaglianza tra partita del gioco e del simulatore a parità di seed e di osservatore è **NON VERIFICATA**: il gioco non è stato avviato, e nessun test la controlla.

---

## 5. Fattibilità headless

| Verifica | Esito | Stato |
|---|---|---|
| Inizializzazione senza GUI | Sì | VERIFICATO |
| Modalità non interattiva | `aeternum_sim run` | VERIFICATO |
| SDL3 per funzioni non grafiche | No, nella libreria e nella CLI | VERIFICATO |
| Input del giocatore richiesto dall'IA | No, con `player = ""` le proposte al giocatore non partono | VERIFICATO |
| Finestra attiva | Non richiesta | VERIFICATO |
| Avanzamento senza rendering | `advance(days)` | VERIFICATO |
| Operazioni asincrone | Nessun thread, `async` o esecuzione parallela in `src/sim` e `src/world` | VERIFICATO |
| Dipendenze dal tempo reale | Solo misure (`steady_clock`) e `saved_at` del salvataggio, fuori dal checksum | VERIFICATO |
| Salto tra giorni o mesi | No, e non serve (§6) | VERIFICATO |
| Elaborazione giornaliera necessaria | Movimento, battaglie, esposizione, assedi, addestramento | VERIFICATO |

### L'interfaccia desiderata

`AETERNUM --headless --start 1444 --end 1821 --seed 1444` non esiste. Il gioco collega SDL e inizializza il video in `Application::init`: aggiungere lì una modalità headless porterebbe dipendenze inutili.

**PROPOSTA:** un sottocomando di `aeternum_sim`, per esempio `aeternum_sim lab --seed 1444 --until 1821-12-31 --out DIR`. Il gioco resta com'è.

### Classificazione delle dipendenze

| Tipo | Dipendenze |
|---|---|
| Strettamente grafiche | SDL3, OpenGL, `render`, `app`, emblemi, miniature, font |
| Di inizializzazione | Mappa, clima e regole: file richiesti anche senza finestra |
| Di simulazione | Boost.Graph (solo header), Lua e sol2, `nlohmann_json`, Clipper2 tramite `geo` |
| Facilmente separabili | `install_systems` verso una funzione unica della libreria |
| Richiederebbero una modifica architetturale | Nessuna necessaria per il laboratorio. L'esecuzione multi-thread di più partite in un processo sì: va evitata (§7) |

### Interventi minimi per la fase 1.2 (PROPOSTA)

1. Spostare l'installazione dei sistemi in una funzione unica della libreria, usata da CLI, gioco ed export.
2. Far fallire la corsa del laboratorio se mancano mappa, clima o regole.
3. Accettare una data di fine esplicita e dichiarare inizio e fine effettivi.
4. Scrivere un manifesto dell'esecuzione.

**Il punto 1 non cambia la partita:** il checksum delle corse note deve restare identico, e questo è il suo test.

---

## 6. Sistema temporale

| Aspetto | Comportamento | Stato |
|---|---|---|
| Precisione | Giorno intero, data seriale `int` dal 1970 (negativa nel periodo) | VERIFICATO |
| Giornalieri | A ogni passo | VERIFICATO |
| Mensili | Quando `day == 1` | VERIFICATO |
| Annuali | Il 1° gennaio | VERIFICATO |
| Ordine | Eventi, poi giornalieri, mensili, annuali; dentro ogni fase, ordine di inserimento | VERIFICATO |
| Bisestili | Regola gregoriana piena | VERIFICATO |
| Secoli | 1500, 1700 e 1800 non bisestili, 1600 sì | VERIFICATO |
| Data finale | `time.json`: 1821-12-31; `finished()` ferma il ciclo | VERIFICATO |
| A fine partita | Il gioco va in pausa; la CLI stampa il riepilogo | VERIFICATO |

**Calendario:** è gregoriano prolettico anche prima del 1582 (`date.hpp`). Le date giuliane delle fonti non sono convertite: è una scelta documentata, ma un'analisi sulle date storiche deve tenerne conto.

**Il periodo del laboratorio:**

| Grandezza | Valore |
|---|---|
| Inizio dello scenario | 1444-01-01 (`campaign.json`) |
| Primo giorno elaborato | 1444-01-02: `step` avanza la data prima di eseguire |
| Primo mese elaborato | 1444-02-01 |
| Ultimo giorno elaborato | 1821-12-31 |
| Passi giornalieri | 138.061 |
| Chiusure mensili | 4535 |
| Sistemi annuali | 377 volte, dal 1445 al 1821 |

Quindi **il 1° gennaio 1444 non viene elaborato**: il sistema annuale non gira all'inizio e il primo anno ha un mese di chiusure in meno. Non è un errore, ma i report del primo anno devono dichiararlo.

**Copertura climatica:** la storia copre dal 1421 al 2008, con qualità decrescente andando indietro (`climate_history_report.txt`): l'intero periodo è coperto.

**Simulazione accelerata:** `advance` esegue già i giorni più in fretta possibile, e il test `Simulation.DeterministicWhateverTheStepping` conferma che la suddivisione dei passi non cambia il risultato.

**Salti temporali:** **sconsigliati**. Battaglie, marce ed esposizione sono giornaliere, e tutti i giornalieri insieme pesano il 2,7%: il guadagno sarebbe minimo e il rischio alto.

**Limiti della CLI:** `--until` non può superare la fine da `time.json`. `Setup::start` esiste ma non è esposto. Con `--days` la data finale è calcolata implicitamente.

---

## 7. RNG e determinismo

| Aspetto | Implementazione | Stato |
|---|---|---|
| Generatore | xoshiro256** con inizializzazione splitmix64 (`random.*`) | VERIFICATO |
| Seed principale | `GameState::seed`, 64 bit, salvato | VERIFICATO |
| Flussi secondari | `Rng::stream(seed, chiave, giorno)`: un flusso nuovo per ogni sistema o uso | VERIFICATO |
| Casualità non deterministica | Nessun `random_device`, `rand`, `srand` in `sim` e `world` | VERIFICATO |
| Lua | `math.random`, `randomseed`, `load`, `require` rimossi; limite per istruzioni, non per tempo | VERIFICATO |
| Thread | Nessuno | VERIFICATO |
| Tempo esterno | Non influisce sullo stato | VERIFICATO |
| Stato del generatore nei salvataggi | Non serve: i flussi si ricreano da seed, chiave e giorno | VERIFICATO |

**Prove eseguite in questa fase:**

| Prova | Risultato |
|---|---|
| Due corse, seed 1444, 5 anni, con `--check` | `3eddf17eeaf5cef2` entrambe, 0 violazioni in 59 mesi |
| Salva e ricarica al giorno 400, poi fino a 5 anni | `52f5d41cb58dd396` prima e dopo; finale `3eddf17eeaf5cef2`, identico |
| Binari dei preset `ci` e `release` (entrambi build Release), seed 1444, 1 anno | `41017455f233aee9` entrambi |
| Corsa normale contro cronometro esterno, 100 anni | `a2598b7fbb80607e` entrambe |
| Seed diversi, 1 anno | 1444 `41017455f233aee9`, 2 `3b997d3a67abc484`, 3 `f5f39a9f6a8548f5` |

**Strutture dati:**

- Lo stato usa `std::map`, `std::set` e `std::vector`, con ordine stabile.
- `unordered_map` compare solo come indice di ricerca in `movement_graph.cpp`, senza iterazione; `unordered_set` solo per il controllo di id doppi in `world_map_io.cpp`.
- **Mappe indicizzate per puntatore:** `std::map<CountryEconomy*, ...>` in `merchants.cpp:290-294` e `trade.cpp:321-322` vengono iterate, quindi in un ordine che dipende dagli indirizzi. Gli effetti letti sono commutativi: ogni voce tocca solo il proprio Stato con cambi invariati nel ciclo. Oggi non influiscono, ma sono un punto fragile: è il primo posto da guardare se due corse divergessero.

**Rischi non dimostrati:**

| Rischio | Motivo | Stato |
|---|---|---|
| Altri compilatori o sistemi | Solo Clang llvm-mingw su Windows è provato. Ci sono `double` in clima, percorsi, politica e `Rng::uniform`; le funzioni matematiche possono differire | NON VERIFICATO |
| Build Debug | Non confrontata | NON VERIFICATO |
| Indipendenza statistica tra seed | Nessun test statistico sui flussi | NON VERIFICATO |
| Rinominare un sistema | Il nome è la chiave del flusso: cambia i numeri | VERIFICATO dal codice |
| Thread nello stesso processo | `MovementEnvironment` ha una cache `mutable` «non per più thread» | VERIFICATO dal codice |

**Conseguenza per il laboratorio:** una partita per processo, mai più partite per thread nello stesso processo.

**Requisiti di replica (PROPOSTA):** registrare seed, chiave di configurazione e checksum periodici. Una partita con anomalia si replica rilanciando lo stesso comando, oppure dal checkpoint più vicino.

---

## 8. Inventario delle statistiche economiche

«Disponibile» significa leggibile dallo stato; «derivabile» significa calcolabile senza cambiare i sistemi. Le frequenze sono quelle di aggiornamento del motore.

| Metrica | Stato | Fonte | Unità | Frequenza | Limiti | Affidabilità |
|---|---|---|---|---|---|---|
| Tesoreria | Disponibile | `CountryEconomy::treasury`, `treasury_account` | Millesimi di valuta nazionale; d.c. con conversione | Continua | Valute diverse: confrontare in d.c. | Alta: riconciliata da `MoneyReport` |
| Entrate | Disponibile | `Ledger::income()` | Millesimi di d.c. | Mensile | Solo l'ultimo mese | Alta |
| Uscite | Disponibile | `Ledger::expenses()` | Come sopra | Mensile | Solo l'ultimo mese | Alta |
| Reddito netto | Disponibile | `Ledger::balance()` | Come sopra | Mensile | Solo l'ultimo mese | Alta |
| Storia dei conti | Parziale | `CountryEconomy::history` | Tesoro, entrate, uscite | Mensile | **Solo 24 mesi** | Alta |
| Spese militari | Disponibile | `Ledger::military`, `reinforcement`, `campaign`, `war`; `campaign_paid` | Millesimi di d.c. | Mensile | Da sommare | Alta |
| Debito | Disponibile | `CountryEconomy::loans`, `debt()` | Valuta nazionale | Mensile | Nelle corse osservate: 0 | Alta, ma poco informativa |
| Prestiti | Disponibile | `finance_loans` | Valuta del prestatore | Mensile | 0 in 100 anni, seed 1444 | Alta |
| Bancarotte | Disponibile | `bankruptcies`, `credit_until` | Conteggio cumulato | All'evento | Serve il campionamento per la data | Alta |
| Produzione in denaro | Disponibile | `Ledger::production` | Millesimi di d.c. | Mensile | Calcolata dallo sviluppo, non dalle merci | Alta come contabilità |
| Produzione fisica | Disponibile | `GoodFlow::produced` | Millesimi di unità | Mensile | Azzerata ogni mese | Bassa come grandezza fisica: scala incoerente (E4.5.2) |
| Consumo | Disponibile | `GoodFlow::consumed`, `demand`, `unmet` | Millesimi di unità | Mensile | Come sopra | Bassa come grandezza fisica; alta come bilancio interno |
| Scorte e risorse | Disponibile | `GoodFlow::stock` | Millesimi di unità | Mensile | 11 merci | Bilancio verificato da `--check` |
| Mercati | Disponibile | `markets`, `MarketGood` | Quantità | Mensile | 126 mercati su griglia, modello provvisorio | Media |
| Prezzi | Disponibile | `MarketGood::price_micro`, `nominal_price` | Milionesimi di d.c. | Mensile | Tutti parametri di progetto | Media |
| Valute | Disponibile | `Currency::rate_micro`, `price_level`, `rates` | Milionesimi | Annuale | Storia limitata dalle regole | Media |
| Economia privata | Disponibile | `private_money` | Valuta nazionale | Mensile | Astrazione aggregata | Alta come contabilità |
| Saldo commerciale, dazi | Disponibile | `trade_balance`, `customs` | Valuta nazionale | Mensile | Azzerati ogni mese | Alta |
| Flussi tra mercati | Parziale | `trade_flows` | Quantità, d.c. | Mensile | Non salvati | Alta entro il mese |
| Mercanti, contratti | Disponibile | `merchants`, `contracts` | Capitale, quantità | Mensile | Contratti chiusi mai rimossi | Alta |
| Crisi economiche | Disponibile | `crises` | Tipo, stadio, durata | Mensile | Riconoscimento, non effetto | Media |
| Tutti i flussi per causa | Disponibile | `MoneyReport` (`--report`) | d.c. | Periodo configurabile | 8 MB per 20 anni; non attraversa un ricaricamento | Alta |

**Pressione economica complessiva:** ASSENTE come metrica. È derivabile da saldo, tesoro e prestiti, ma va definita nella fase 1.4.

---

## 9. Inventario delle statistiche militari

| Metrica | Stato | Fonte | Unità | Frequenza | Limiti | Affidabilità |
|---|---|---|---|---|---|---|
| Soldati totali | Disponibile | `Army::men()` | Uomini | Giornaliera | Esclude le guarnigioni | Alta |
| Dimensione eserciti | Disponibile | `armies`, `regiments` | Uomini, reggimenti | Giornaliera | Nessuna | Alta |
| Guarnigioni | Derivabile | `garrison_of` | Uomini | Su richiesta | Solo luoghi fortificati | Alta |
| Reclutamento | Disponibile | `recruitments`; `MilitaryCounters::recruited` | Reggimenti, uomini | Giornaliera | Il contatore richiede il rapporto | Alta |
| Perdite per causa | Disponibile | `losses_by_cause` | Uomini cumulati | All'evento | Battaglia, fame, freddo, caldo; salvate | Alta |
| Battaglie in corso | Disponibile | `battles` | Conteggio | Giornaliera | Rimosse alla fine | Alta |
| Battaglie concluse | Derivabile | `log` (`battle_won`, `battle_lost`); `MilitaryCounters` | Conteggio | All'evento | Il log è testo | Media |
| Vittorie e sconfitte | Parziale | `WarRecord::battles_a/b`; log | Per guerra | Giornaliera | Il record finisce con la guerra | Media |
| Assedi | Disponibile | `occupations` fortificate; `MilitaryCounters::sieges_*` | Conteggio, giorni | Giornaliera | Solo le capitali sono fortificate | Alta |
| Occupazioni | Disponibile | `ProvinceState::controller`, `occupations`, `taken_from` | Province | Giornaliera | Nessuna | Alta |
| Fatica | Disponibile | `Army::fatigue` | Millesimi di punto | Giornaliera | Non aggregata | Alta |
| Fame | Disponibile | `LossLedger::supply`; `supply_permille` | Uomini, millesimi | Mensile | Calcolata a fine mese | Alta |
| Perdite climatiche | Disponibile | `LossLedger::cold`, `heat` | Uomini | Giornaliera | Nessuna | Alta |
| Costi militari | Disponibile | `Ledger`, `campaign_paid` | Millesimi di d.c. | Mensile | Solo l'ultimo mese | Alta |
| Rifornimento per territorio | Disponibile | `LogisticsStats` (`--logistics-report`) | Uomini-giorni | Giornaliera | Solo con il rapporto, non salvato | Alta |
| Guerre per esito e durata | Disponibile | `WarStats` (`--war-report`) | Per guerra | Giornaliera | Solo con il rapporto, non salvato | Alta |
| Forza navale | **ASSENTE** | Nessuna flotta; `naval_blockades` è solo una struttura | Nessuna | Nessuna | Non esiste una marina | Non si applica |

---

## 10. Inventario delle statistiche demografiche

**Il sistema demografico non esiste** (VERIFICATO: nessun campo di popolazione in `GameState`; `docs/goods.md` lo dichiara esplicitamente).

| Metrica | Stato | Note |
|---|---|---|
| Popolazione totale | **ASSENTE** | Non simulata |
| Popolazione provinciale | **ASSENTE** | Non simulata |
| Crescita | **ASSENTE** | Lo sviluppo cresce, ma non è popolazione |
| Mortalità | **ASSENTE** | I morti in guerra non toccano alcuna popolazione |
| Migrazioni | **ASSENTE** | Non simulate |
| Urbanizzazione | **ASSENTE** | `town_development` è una soglia per i manufatti |
| Struttura della popolazione | **ASSENTE** | `SocialGroup` è una quota politica derivata dallo sviluppo |

**Grandezze vicine, da non confondere con la demografia:**

| Grandezza | Fonte | Cosa misura davvero |
|---|---|---|
| Sviluppo | `ProvinceEconomy::development` | Scala economica di progetto |
| Personaggi | `characters` | Nascite e morti delle corti |
| Gruppi sociali | `Polity::society` | Peso politico relativo |
| Tabella HYDE | `data/world/agriculture/hyde33_1444.json` | Stime modellate esterne per il 1444; **non letta dal motore** |

**La fase 1.4 deve riportare «non simulato»**, non zero né una stima ricavata dallo sviluppo. Sul confronto tra sviluppo e HYDE ho un solo dato preliminare, da E4.5.3: circa 45.000 abitanti per punto di sviluppo nel mondo, ma 28.000 in Europa e oltre 700.000 in Cina e India. Lo sviluppo non è quindi un buon sostituto della popolazione.

---

## 11. Inventario delle statistiche politiche

| Metrica | Stato | Fonte | Unità | Frequenza | Limiti | Affidabilità |
|---|---|---|---|---|---|---|
| Numero di Stati | Disponibile | `countries`, `campaign.nations` | 300 | Fisso | Comprende chi non ha terre | Alta |
| Stati con territorio | Derivabile | `provinces_held` | 259 all'inizio | Su richiesta | Nessuna | Alta |
| Stati indipendenti | Derivabile | Relazioni `vassal`, `tributary`, ... | Conteggio | Su richiesta | Va definito cosa conta come subordinazione | Media |
| Stati subordinati | Derivabile | `campaign.relations` | Conteggio per tipo | Su richiesta | 14 tipi di relazione | Media |
| Unioni personali | Disponibile | `personal_union`; `crown_unions` | Conteggio | Su richiesta | Due strutture da leggere insieme | Alta |
| Alleanze | Disponibile | Relazioni `alliance` | Conteggio | Mensile | Nessuna | Alta |
| Opinioni | Derivabile | `opinion_with`, `opinion_events` | Punti | Mensile | Calcolo costoso per tutte le coppie | Alta |
| Guerre in corso | Disponibile | Relazioni `war`, `war_records` | Conteggio | Giornaliera | Nessuna | Alta |
| Trattati | Disponibile | `treaties`; log `treaty` | Conteggio | All'evento | Le clausole sono nel testo o in `WarStats` | Media |
| Annessioni | Parziale | Clausola `annex`; `ceded_from` | Conteggio | All'evento | Non è un evento strutturato; l'IA non le sceglie | Media |
| Successioni | Disponibile | `courts`; log `succession`, `succession_crisis` | Conteggio | All'evento | Il log è testo | Media |
| Rivoluzioni | Disponibile | `Polity::revolution`; log `revolution` | Stato | Mensile | La CLI distingue gli esiti cercando parole nel testo | Media |
| Guerre civili | Disponibile | `Revolution::civil_war`, `contests`, relazione `civil_war` | Stato | Mensile | Tre origini diverse; finora mai sorte nel mondo (E4.5.2) | Media |
| Cambi di regime | Disponibile | `Polity::regime`; log `regime_change` | Conteggio | All'evento | Il log è testo | Media |
| Stabilità | Disponibile | `CountryEconomy::stability`; `Polity::legitimacy` | Millesimi | Mensile | Due grandezze distinte | Alta |
| Crisi politiche | Disponibile | `Polity::crisis` | Livello 0–3 | Mensile | Nessuna | Alta |

**Un difetto del riepilogo attuale:** la CLI stampa «0 peaces» anche quando le guerre si chiudono, perché conta la voce `peace` mentre i trattati strutturati scrivono `treaty`. È la prova che i contatori ricavati dal log non sono una base affidabile per il laboratorio.

---

## 12. Inventario delle statistiche geopolitiche

| Metrica | Stato | Fonte | Unità | Frequenza | Limiti | Affidabilità |
|---|---|---|---|---|---|---|
| Province controllate | Disponibile | `ProvinceState::owner`, `controller` | Conteggio | Giornaliera | Nessuna | Alta |
| Territorio per nazione | Derivabile | Province + `area_km2` della mappa | Province, km² | Su richiesta | Confini provvisori del 2026, non del 1444 | Media |
| Sviluppo per nazione | Derivabile | `ProvinceEconomy::development` | Punti | Mensile | Nessuna | Alta |
| Potenze principali | Derivabile | Sviluppo, reddito, uomini | Da definire | Su richiesta | Nessuna definizione nel motore | Media |
| Dimensione degli Stati | Derivabile | Come sopra | Distribuzione | Su richiesta | Nessuna | Alta |
| Espansioni | Parziale | `ceded_from`; confronto tra campioni | Province | All'evento | `ceded_from` tiene solo l'ultimo | Alta con il campionamento |
| Frammentazione | Derivabile | Quote di sviluppo o territorio | Indice da definire | Su richiesta | Nessuna | Alta |
| Stati scomparsi | Derivabile | `provinces_held == 0` | Conteggio | Su richiesta | Va registrata la data | Alta |
| Stati nuovi | Derivabile | Passaggio da 0 a più province | Conteggio | Su richiesta | Nessuna | Alta |
| Cambi di confine | Parziale | `province_history` | Eventi | All'evento | **Solo sviluppo e controllore, massimo 96 per provincia** | Bassa sul lungo periodo |

**Il campionamento è il modo corretto:** una foto periodica di titolare e controllore di tutte le province, confrontata con la precedente, non dipende da limiti interni.

---

## 13. Sistema di rilevamento delle anomalie

### Strumenti esistenti

| Strumento | Controlla | Quando | Stato |
|---|---|---|---|
| `check_invariants` (`invariants.cpp`) | Valute, tesori, merci, mercati, mercanti, prestiti, contratti, eserciti, battaglie, occupazioni, controlli | Mensile con `--check`; al caricamento | PARZIALE |
| `InvariantMonitor` | Bilancio delle merci, provincia per provincia | Mensile | VERIFICATO |
| `MilitaryCounters` | Perdite senza causa, teletrasporti, assedi senza assedianti, comandanti doppi | Giornaliera con `--military-report` | VERIFICATO |
| `MoneyReport` | Tesori riconciliati con le cause | Con `--report` | VERIFICATO |
| Rifiuto al caricamento | Un salvataggio che viola gli invarianti non si carica | Al caricamento | VERIFICATO |
| `aeternum_validate`, `aeternum_provinces`, `aeternum_history`, `aeternum_heraldry` | Dati e fonti, prima di simulare | Nella build | VERIFICATO |
| `crises` | Crisi di approvvigionamento, finanziarie, commerciali, monetarie | Mensile | VERIFICATO |
| `assert` | **Nessuno** in `src/sim/*.cpp` | Nessuna | ASSENTE |

**Buchi degli invarianti** (VERIFICATO leggendo `check_invariants`): nessun controllo su relazioni diplomatiche, trattati, corti, personaggi, polities e proprietari delle province. La validazione di diplomazia e politica è **ASSENTE**.

**Errori tecnici:** le eccezioni di `at()` non sono catturate durante la corsa. Il processo termina senza un record di ciò che stava facendo. `aeternum_sim` usa il codice 5 per violazioni e 4 per errori di salvataggio, ma nessuno per una corsa degradata.

### Classi di anomalia e metriche necessarie

Nessuna soglia viene definita qui. La tabella indica ciò che le fasi successive dovranno misurare.

| Classe | Esempio | Rilevabile subito? | Metriche necessarie | Disponibilità |
|---|---|---|---|---|
| 1. Errori tecnici | Eccezione, codice d'uscita, dati mancanti | Sì | Stato della corsa, ultimo giorno, ultimo checksum | Parziale |
| 2. Violazioni degli invarianti | Scorta negativa, id inesistente | Sì | Righe di `check_invariants` | Disponibile, da estendere |
| 3. Anomalie numeriche | Valore saturato, salto improvviso | In parte | Serie per Stato, valori limite | Parziale |
| 4. Collassi economici | Tesoro a picco, bancarotte a catena | Serve storia | Serie di tesoro, saldo, debito, bancarotte | Derivabile |
| 5. Collassi militari | Eserciti scomparsi, fame estrema | Serve storia | Serie di uomini, perdite per causa, rifornimento | Derivabile |
| 6. Collassi politici | Cambi di regime a catena, Stati scomparsi | Serve storia | Serie di crisi, regimi, Stati con terre | Derivabile |
| 7. Comportamenti strategici sospetti | Guerre senza azioni, alleanze che bloccano tutto | Serve storia e confronto | Guerre per esito, contatori dell'IA | Parziale |
| 8. Eventi rari ma plausibili | Crollo di un grande Stato | Serve la distribuzione su più seed | Stesse serie, aggregate | Assente |

### Primi fenomeni da studiare, emersi dalla corsa di 100 anni (seed 1444)

Sono osservazioni su **un solo seed**, non conclusioni.

| Fenomeno | Misura |
|---|---|
| Stati con terre | 259 per tutti i 100 anni: nessuno scompare, nessuno nasce |
| Guerre in corso | Da 12 a fine 1444, tra 0 e 2 a ogni decennio successivo |
| Unioni personali | Da 5 a 1 |
| Uomini in armi | Esattamente 240.000 nel 1533 e nel 1543 |
| Sviluppo mondiale | Da 11.312 nel 1453 a 12.826 nel 1483, poi fermo fino al 1543 (12.835) |
| Contratti di fornitura | Da 77 a 8210, chiusi compresi |

**Il primo dato è il più importante da verificare:** con 259 Stati stabili per un secolo, l'obiettivo geopolitico del laboratorio potrebbe misurare un mondo fermo.

---

## 14. Sistema di salvataggio

| Aspetto | Comportamento | Stato |
|---|---|---|
| Formato | JSON, versione 26 | VERIFICATO |
| Migrazioni | Passo dopo passo; versioni più recenti rifiutate | VERIFICATO |
| Scrittura | Atomica: file temporaneo, poi `.bak` della versione precedente | VERIFICATO |
| Seed | Salvato | VERIFICATO |
| Calendario | Salvato: giorno, inizio, fine, contatori | VERIFICATO |
| Eventi | Coda, annullati, chiavi eseguite | VERIFICATO |
| Stato dell'IA | Non c'è stato separato: legge lo stato della partita | VERIFICATO |
| Eserciti | Salvati; il percorso si ricostruisce | VERIFICATO |
| Economia | Salvata | VERIFICATO |
| Diplomazia | Relazioni, tregue, trattati, opinioni, storia | VERIFICATO |
| Ripresa esatta | Al giorno 400: checksum uguale e stesso risultato finale a 5 anni | VERIFICATO |
| Ricaricamento tardi | A 10, 50 e 100 anni il file si ricarica con lo stesso checksum | VERIFICATO |
| Proseguire dopo 10, 50, 100 anni | Non eseguito | NON VERIFICATO |

**Costi misurati:**

| Data | Dimensione | Scrittura | Lettura |
|---|---|---|---|
| Fine 1444 | 18,5 MB | 0,34 s | 0,58 s |
| 1453 | 24,5 MB | 0,91 s | 0,68 s |
| 1493 | 38,1 MB | 1,30 s | 1,08 s |
| 1543 | 44,4 MB | 2,12 s | 1,25 s |

### Cosa manca per un esperimento

| Informazione | Nel salvataggio? | Conseguenza |
|---|---|---|
| Regole in uso | No: vengono riapplicate quelle correnti | Una regola cambiata dopo il salvataggio altera il seguito in silenzio |
| Binario | No | Non si sa con quale codice è stata prodotta |
| Hash dello scenario | Solo dal gioco; dalla CLI è vuoto | Dalla CLI non c'è controllo |
| Dati geografici | No | Clima o mappa diversi non vengono rilevati |
| Flag di confronto (`--without-*`) | No | Il seguito dipende dalla riga di comando |
| Diagnostiche | No: `ai_diagnostics`, `war_stats`, `logistics_stats`, `campaign_diagnostics`, `trace` | I rapporti si interrompono al ricaricamento |

**Il checksum diverso è solo un avviso:** `load_save` carica comunque e aggiunge un messaggio in `warnings`. Il laboratorio deve trattarlo come errore.

**`--roundtrip-at` con `--war-report` perde i dati in silenzio:** il ricaricamento sostituisce lo stato, che ha il puntatore alle statistiche. Solo `--report` è esplicitamente rifiutato con quell'opzione.

### Quattro concetti distinti (PROPOSTA)

| Concetto | Contenuto | Scopo | Base |
|---|---|---|---|
| Salvataggio della partita | Il file di oggi | Riprendere a giocare | Esiste |
| Checkpoint tecnico | Lo stesso file, più manifesto e stato dei collettori | Riprendere una corsa | Da aggiungere |
| Report statistico | Serie e aggregati | Analisi | Da aggiungere |
| Archivio dell'esperimento | Manifesto, serie, checkpoint, log, anomalie | Replica e confronto | Da aggiungere |

**Il formato 26 non va toccato per questo:** manifesto e collettori possono stare in file propri accanto al salvataggio.

---

## 15. Architettura dell'IA

**Tipo:** regole deterministiche in ordine fisso, non un sistema a utilità generale né un agente con memoria propria. Usa le stesse azioni del giocatore (`can_*`, poi l'azione). `player` è escluso esplicitamente da ogni sistema.

| Livello | Dove | Frequenza | Decide |
|---|---|---|---|
| Economia | `decide` in `ai.cpp` | Mensile | Debiti, tasse, investimenti |
| Militare | `command` in `ai.cpp` | Mensile | Reclutamento, marce, assedi, ritirate, stagione |
| Ritmo di marcia | `choose_paces` | Giornaliera | Andatura e soste |
| Diplomazia | `think` in `diplomacy.cpp` | Mensile, ogni Stato ogni 3 mesi | Pace, alleanze, guerra, patti, indipendenza |
| Pace | `war_peace.*` | Mensile | Clausole, offerte, contrattazione |
| Terra bruciata | `ai_scorched_earth` in `war_city.cpp` | Mensile | Ordini di devastazione |
| Corona | `war_crown.*`, `succession.*` | Mensile | Fuga, reggenza, pretendenti |
| Eventi di corte | `data/scripts/court.lua` | Mensile | Effetti con condizioni |

**Regole locali e strategiche:** la strategia è un insieme di regole locali su obiettivo, previsione d'assedio e stagione. Non esiste un piano nazionale di più anni.

**Regole condivise:** tutte le nazioni usano le stesse. La differenza viene da stato e tratti del sovrano (`effects`).

**Parametri configurabili:**

| Dove | Cosa | Stato |
|---|---|---|
| `data/rules/diplomacy.json`, sezione `ai` | Soglie diplomatiche | Configurabile |
| `data/rules/military.json`, voci `ai_*` | Assedi, stagione, ritirate | Configurabile |
| `data/rules/dynasty.json` | Tratti | Configurabile |
| `data/scripts/court.lua` | Eventi | Configurabile |
| `AiEconomyPolicy`, `AiMilitaryPolicy` (`ai.hpp`) | Riserve, margini, portata | **Costanti nel codice**: valori predefiniti di una struct, non letti da file |
| Struttura delle regole | Ordine delle decisioni | Nel codice |

**Identità della versione:** ASSENTE. Le opzioni `--without-e452` e simili selezionano fasi storiche, non versioni generiche.

---

## 16. Possibilità di confronto tra versioni

| Requisito | Oggi | Stato |
|---|---|---|
| Stessi scenari | `--campaign` | VERIFICATO |
| Stessi seed | `--seed` | VERIFICATO |
| Stesse condizioni iniziali | Sì con stessi dati; non dichiarato | PARZIALE |
| Stessi parametri | Da garantire a mano | PARZIALE |
| Identificazione della versione | Assente | ASSENTE |
| Baseline e candidata | Due binari, oppure `--root` su due cartelle | PARZIALE |

`--root` cambia regole e dati insieme, e richiede anche `data/geo/build`. Le opzioni `--without-*` hanno riprodotto le fasi precedenti in E4.5.2: la regressione è provata, ma non è stata rieseguita in questa fase.

**Il punto statistico:** due IA partono dallo stesso seed, ma alla prima decisione diversa le partite divergono. I flussi casuali restano allineati per sistema e giorno, non per significato. Il confronto vale perciò solo su **più seed appaiati**: lo conferma l'esperienza di E4.4.1, dove un effetto del +36–62% su 3 seed si è rivelato rumore su 10.

**PROPOSTA:** una «chiave di configurazione» calcolata e registrata in ogni esperimento:

```
config_key = sha256(binario + regole + script + scenario + hash di data/geo/build + flag)
```

**Non serve un sistema di versionamento delle regole dentro il motore.** Serve l'impronta. Le due costanti `AiEconomyPolicy` e `AiMilitaryPolicy` possono rimanere nel codice, perché cambiano l'hash del binario; spostarle nei file di regole è facoltativo.

---

## 17. Analisi delle prestazioni

**Macchina:** Windows 11, 20 processori logici, build Release, un processo alla volta.

### Tempo

| Corsa (seed 1444) | Tempo della simulazione | ms al giorno, media |
|---|---|---|
| 1 anno | 1,8 s | 5,0 |
| 5 anni | 11,9 s | 6,5 |
| 20 anni | 69,8 s | 9,6 |
| 50 anni | 309,8 s | 17,0 |
| 100 anni | 803,5 s | 22,0 |

**Seed 7:** 77,6 s a 20 anni e 325,8 s a 50, quindi simile. Il cronometro esterno ha misurato 696 s sui 100 anni, contro gli 803 s della corsa normale: la differenza del 13% va considerata rumore della macchina, non è stata spiegata.

### Per decennio (cronometro esterno, seed 1444)

| Decennio fino a | Secondi | ms/giorno | Contratti | Mercanti | Personaggi | Log |
|---|---:|---:|---:|---:|---:|---:|
| 1453 | 26,8 | 7,4 | 669 | 111 | 11.764 | 2426 |
| 1463 | 43,5 | 11,9 | 1394 | 232 | 14.197 | 4972 |
| 1473 | 59,5 | 16,3 | 2101 | 295 | 16.584 | 7141 |
| 1483 | 79,9 | 21,9 | 2848 | 312 | 19.042 | 9107 |
| 1493 | 90,3 | 24,7 | 3714 | 316 | 19.673 | 10.885 |
| 1503 | 93,0 | 25,5 | 4601 | 317 | 19.659 | 12.731 |
| 1513 | 90,0 | 24,7 | 5470 | 317 | 19.653 | 14.584 |
| 1523 | 91,4 | 25,0 | 6379 | 317 | 19.997 | 16.202 |
| 1533 | 53,9 | 14,8 | 7285 | 317 | 20.474 | 17.354 |
| 1543 | 67,4 | 18,5 | 8210 | 317 | 20.759 | 18.610 |

### Per sistema (100 anni, 696 s)

| Gruppo | Secondi | Quota |
|---|---:|---:|
| `finance` (mensile) | 370 | 53,2% |
| `markets` e commercio (mensile) | 119 | 17,1% |
| `ai_diplomacy` | 52 | 7,4% |
| `politics` (mensile e annuale) | 43 | 6,1% |
| `ai_military` | 32 | 4,6% |
| Militare giornaliero | 18 | 2,7% |
| `war_peace` | 12 | 1,7% |
| `court_events` | 11 | 1,6% |
| `diplomacy` | 8 | 1,2% |
| Dinastie e successione | 9 | 1,2% |
| `crises` | 7 | 1,0% |
| Tutto il resto | 15 | 2,2% |

**Lettura:**

- **Costo giornaliero:** circa 0,5 ms al giorno.
- **Costo mensile:** circa 565 ms a chiusura, su 100 anni. È qui che va il tempo.
- **Il collo di bottiglia è `finance`,** che passa da 3 a oltre 50 s per decennio e poi scende a 30–38. I contratti continuano a crescere mentre il costo cala, quindi **la sola crescita dei contratti non lo spiega**: la causa esatta è NON VERIFICATA. Per trovarla serve misurare dentro `finance`, non basta il confronto per sistema.
- **La diplomazia e l'IA militare non sono il problema**, e restano stabili nel tempo.

### Costo di avvio e memoria

| Voce | Valore |
|---|---|
| Avvio, dati e installazione | 1,2 s |
| Memoria privata dopo l'avvio | 271 MB |
| Dopo 100 anni | 308 MB |
| Crescita | 0,33 MB all'anno, circa |
| Checksum | Da 6 a 18 ms |

### Crescita delle strutture

| Struttura | Inizio | 100 anni | Limite |
|---|---:|---:|---|
| `log` | 576 | 18.610 | **Nessuno**, ed è nel checksum |
| `contracts` | 77 | 8210 | **Nessuno**: quelli chiusi restano |
| `families` | 3538 | 6164 | **Nessuno** per le estinte |
| `dynasties` | 3708 | 6578 | **Nessuno** |
| `characters` | 7466 | 20.759 | Sfoltiti, crescita lenta |
| `crises` | 26 | 713 | **Nessuno** |
| `diplomatic_history` | 25 | 1148 | **Nessuno** |
| `province_history` | 53 | 4130 | 96 per provincia |
| `merchants` | 60 | 317 | Si stabilizza |

### Rapporti

Con tutti i rapporti attivi una corsa di 20 anni passa da 71 a 82 s, circa il 15% in più. `money.json` pesa 8,2 MB in 20 anni: non è adatto a corse di 378 anni con molti seed senza riduzione.

### Stima per 1444–1821

**NON VERIFICATA.** Una corsa intera non è stata eseguita. L'estrapolazione assume che il costo resti nell'intervallo osservato dopo il primo secolo.

| Voce | Calcolo | Risultato |
|---|---|---|
| Primo secolo | Misurato | 696–804 s |
| 278 anni restanti | Da 5,4 a 9,3 s all'anno | 1500–2590 s |
| **Corsa intera, un processo** | Somma | **37–57 minuti** |
| Memoria finale | 308 MB + 0,33 MB × 278 | Circa 400 MB |
| Salvataggio finale | Crescita lineare da 44 MB, con il ritmo degli ultimi 50 o dei primi 100 anni | Da 80 a 115 MB |
| Log finale | Circa 186 voci all'anno | Circa 70.000 voci |

**Mille anni-simulazione:** circa 1,6–2,5 ore di un singolo processo.

**In parallelo:** 10 partite richiederebbero circa 4 GB di memoria. La scalabilità con più processi su questa macchina è **NON VERIFICATA** in questa fase: le fasi precedenti ne hanno lanciati diversi, ma senza misurarne il rendimento. I 20 processori logici non equivalgono a 20 core uguali.

### Metodo per la fase 1.2 (PROPOSTA)

Il cronometro usato qui è temporaneo e fuori dal repository. Inserisce sistemi vuoti tra le installazioni che leggono l'orologio; poiché i flussi casuali dipendono dal nome del sistema, non altera la partita, come prova il checksum identico dopo 100 anni. Lo stesso principio può diventare un'opzione diagnostica. Per il primo vero test serve poi una **corsa intera su un seed**, autorizzata esplicitamente.

---

## 18. Architettura proposta del laboratorio

**Tutta questa sezione è PROPOSTA.** Dei dieci componenti suggeriti dal brief, alcuni non hanno motivo di essere classi: il motore non va riempito di ciò che uno script fa meglio.

```
┌───────────────────── C++ (aeternum_sim, una partita per processo) ────────┐
│ install_all_systems → Simulation → LabRecorder (legge tra un giorno e l'altro)│
│      manifest.json, series.jsonl, events.jsonl, checkpoints/, status.json │
└──────────────────────────────────────┬────────────────────────────────────┘
┌────────────────────── Strumenti esterni, solo libreria standard ──────────┐
│ orchestrazione multi-seed   analisi anomalie   report   confronto tra IA  │
└───────────────────────────────────────────────────────────────────────────┘
```

| Componente | Forma | Responsabilità | Input | Output | Dipendenze | Riuso | Test |
|---|---|---|---|---|---|---|---|
| 1. Simulation Runner | Sottocomando `aeternum_sim lab` | Una partita fino alla data | Seed, data, cartella | File di corsa, codice d'uscita | Motore | Ciclo di `main.cpp` | Checksum uguale a `run` |
| 2. Headless Adapter | **Non serve** | `aeternum_sim` lo è già | Nessuno | Nessuno | Nessuna | Tutto | Nessuno |
| 3. Scenario Initializer | Funzione `install_all_systems` in libreria | Una sola installazione | Radice, regole | Simulazione pronta | Tutti i sistemi | 3 copie attuali | Checksum invariati |
| 4. Seed Manager | **Nessuna classe**: lista nel piano, seed nel manifesto | Seed indipendenti e registrati | Piano | Manifesto | Nessuna | `Setup::seed` | Ripetizione |
| 5. Metrics Collector | `LabRecorder` in C++ | Campiona lo stato | Stato | `series.jsonl` | Stato | Modello di `MoneyReport` | Checksum invariato |
| 6. Report Generator | Script esterno | Decenni, grafici, tabelle | Serie | Markdown, HTML | Node o Python | `war_report.js` | Dati sintetici |
| 7. Anomaly Detector | **Metà e metà**: invarianti in C++, serie all'esterno | Segnala | Stato, serie | `anomalies.jsonl` | Invarianti | `check_invariants` | Casi costruiti |
| 8. Multi-seed Orchestrator | Script esterno | Lancia processi, riprende, limita il parallelismo | Piano | Stato | Nessuna | Schema delle fasi E4 | Interruzione simulata |
| 9. Experiment Storage | **Cartelle e file** | Conserva | Corse | Archivio | File system | Nessuno | Integrità con hash |
| 10. AI Comparator | Script esterno | Confronta su seed appaiati | Due esperimenti | Rapporto | Python o Node | `hunger_report.py` | Esperimenti identici devono dare differenza zero |

### Separazione

| Livello | Tecnologia | Motivo |
|---|---|---|
| Motore | C++ | Esiste già, deterministico |
| Orchestrazione | Script esterno | Un processo per partita isola errori e cache |
| Analisi | Node o Python, solo libreria standard | Node c'è; Python è facoltativo; nessuna dipendenza nel motore |
| Archiviazione | File JSON e JSONL | Leggibili, confrontabili, senza database |

**Nessuna dipendenza nuova.** SQLite o Parquet possono attendere un bisogno dimostrato.

### Formato comune di esportazione

JSON Lines con schema versionato: un record per riga, scrivibile durante la corsa e leggibile anche se il processo si interrompe.

**`manifest.json`:**

```json
{
  "schema": "aeternum-lab/1",
  "run_id": "world_1444-1444-ab12cd34",
  "scenario": "world_1444", "scenario_sha256": "...",
  "seed": 1444,
  "start": "1444-01-01", "until": "1821-12-31",
  "save_format": 26,
  "binary_sha256": "...", "git_head": "68796ca", "git_dirty": true,
  "rules_sha256": "...", "script_sha256": "...", "geo_build_sha256": "...",
  "flags": [], "config_key": "..."
}
```

**`series.jsonl`, una riga per Stato e campione:**

```json
{"day":"1454-01-01","kind":"state","tag":"VEN","provinces":14,"development":61,"treasury_dc":812345,"income_dc":2310,"expenses_dc":2011,"men":12400,"stability":1200,"regime":"republic"}
```

**`series.jsonl`, una riga mondiale:**

```json
{"day":"1454-01-01","kind":"world","checksum":"a101d701dca1d7a1","states_with_land":259,"wars":2,"alliances":26,"men":215738,"losses":{"battle":1,"supply":2,"cold":3,"heat":4}}
```

**`events.jsonl`, un evento strutturato:**

```json
{"day":"1467-05-02","kind":"province_owner","province":"milano","from":"MLO","to":"VEN","cause":"sampled"}
```

**`status.json`:** stato della corsa, ultimo giorno, ultimo checksum, codice d'errore.

I valori qui sopra sono esempi di forma, tranne checksum e totali mondiali del 1453 presi dalla corsa misurata. I rapporti attuali restano validi: il nuovo formato non li sostituisce, e il laboratorio può chiederli come file accessori.

---

## 19. Dipendenze tecniche

| Dipendenza | Uso | Nel laboratorio | Stato |
|---|---|---|---|
| Boost.Graph | Percorsi | Necessaria, già presente | VERIFICATO |
| Lua, sol2 | Eventi di corte | Necessaria, già presente | VERIFICATO |
| `nlohmann_json` | Regole e salvataggi | Necessaria, già presente | VERIFICATO |
| Clipper2 | Attraverso `geo` | Collegata, già presente | VERIFICATO |
| SDL3, OpenGL, RmlUi | Solo gioco | Non usate | VERIFICATO |
| Node | Report esistenti | Facoltativa, già installata | VERIFICATO |
| Python, NetworkX, OR-Tools | `tools/validation` | Facoltative | VERIFICATO |
| `data/geo/build` | Mappa e clima | **Obbligatoria e non versionata** | VERIFICATO |
| `psapi` | Memoria su Windows | Già collegata | VERIFICATO |

**Nessuna dipendenza nuova** è proposta.

---

## 20. Rischi

| # | Rischio | Gravità | Risposta proposta | Fase |
|---|---|---|---|---|
| 1 | Partita del gioco diversa da quella del simulatore | Alta | Installazione unica e checksum | 1.2 |
| 2 | Corsa degradata con codice 0 | Alta | Errore bloccante nel laboratorio | 1.2 |
| 3 | Modifiche non registrate: il commit non identifica il codice | Alta | Commit di base o `binary_sha256` obbligatorio | Decisione |
| 4 | Una corsa intera fallisce oltre i 100 anni | Alta | Corsa di prova autorizzata | 1.2 |
| 5 | Un mondo fermo: 259 Stati per un secolo | Alta | Misura multi-seed; è un tema di gioco, non del laboratorio | 1.4, 1.5 |
| 6 | Scala del grano incoerente falsa le statistiche fisiche | Media | Etichettare come non fisiche; E4.5.3 da decidere | Decisione |
| 7 | Crescita di `finance` non spiegata | Media | Misura interna | 1.2 |
| 8 | Strutture senza limite | Media | Misura su corsa intera; eventuali potature cambiano il checksum | 1.9 |
| 9 | Statistiche ricavate dal testo del log | Media | Campionare lo stato, non il log | 1.3 |
| 10 | Rapporti persi al ricaricamento | Media | Collettore con stato proprio | 1.7 |
| 11 | Checksum diverso tratto come avviso | Media | Errore nel laboratorio | 1.7 |
| 12 | Determinismo solo sul compilatore attuale | Media | Confrontare solo con la stessa `binary_sha256`; prova su Linux quando disponibile | 1.9 |
| 13 | Spazio su disco: fino a 115 MB per checkpoint | Bassa | Pochi checkpoint e rotazione | 1.7 |
| 14 | Parallelismo oltre la memoria o i core reali | Bassa | Limite configurabile, misura | 1.6 |
| 15 | Conclusioni tratte da pochi seed | Alta | Minimo dichiarato nel piano | 1.6, 1.8 |

---

## 21. Roadmap tecnica 1.2–1.9

**Tutta PROPOSTA.** I criteri di completamento sono al §22.

### 1.2 Motore di simulazione automatica

- **Obiettivo:** avviare e completare una partita senza GUI, con esito affidabile.
- **Dipendenze:** decisioni del §20 sul commit di base.
- **File probabili:** `src/sim/main.cpp`, nuovo `src/sim/install_all.*`, `src/app/application.cpp`, `src/export/main.cpp`, `src/CMakeLists.txt`, `tests/`.
- **Riuso:** motore, ciclo di `main.cpp`, `--check`, salvataggi.
- **Modifiche:** installazione unica; sottocomando `lab`; errori bloccanti su dati mancanti; manifesto; stato della corsa; cattura delle eccezioni al confine del processo; misura interna di `finance`.
- **Rischi:** rompere la parità del checksum spostando l'installazione; la corsa intera può scoprire difetti mai visti.
- **Test:** checksum noti a 5 e 20 anni identici; data di fine; dati mancanti; una corsa intera su un seed.

### 1.3 Report e registrazione decennale

- **Obiettivo:** serie periodiche e report ogni 10 anni.
- **Dipendenze:** 1.2.
- **File probabili:** nuovo `src/sim/lab_recorder.*`, `src/sim/main.cpp`, nuovo `tools/lab/report.*`.
- **Riuso:** schema di `MoneyReport` (legge lo stato tra i giorni), `MilitaryYear`.
- **Modifiche:** `LabRecorder`, schema `aeternum-lab/1`, generatore del report.
- **Rischi:** campionare il giorno sbagliato rispetto alla chiusura; file troppo grandi.
- **Test:** checksum invariato con e senza registratore; somma delle perdite nelle serie uguale a `losses_by_cause`.

### 1.4 Statistiche multidisciplinari

- **Obiettivo:** coprire le metriche dei §8–12.
- **Dipendenze:** 1.3.
- **File probabili:** `src/sim/lab_recorder.*`, `tools/lab/`.
- **Riuso:** gli inventari di questo documento.
- **Modifiche:** metriche derivate (subordinazione, potenze, frammentazione, Stati vivi); foto di titolari e controllori; dichiarazione esplicita di ciò che non è simulato.
- **Rischi:** definizioni arbitrarie; demografia scambiata per sviluppo.
- **Test:** casi sintetici per ogni metrica derivata; `null` e «non simulato» per la demografia.

### 1.5 Rilevamento dei collassi e delle anomalie

- **Obiettivo:** segnalare anomalie tecniche e strategiche.
- **Dipendenze:** 1.3, 1.4; distribuzioni dalla 1.6 per le soglie relative.
- **File probabili:** `src/sim/invariants.*`, nuovo `tools/lab/anomalies.*`.
- **Riuso:** `check_invariants`, `InvariantMonitor`, `MilitaryCounters`, `crises`.
- **Modifiche:** invarianti su relazioni, corti, politica; le 8 classi del §13; soglie derivate da dati.
- **Rischi:** invarianti nuovi potrebbero rifiutare al caricamento salvataggi oggi validi: vanno prima applicati solo in corsa.
- **Test:** ogni classe con uno stato costruito che deve scattare e uno sano che non deve.

### 1.6 Multi-seed e orchestrazione

- **Obiettivo:** partite indipendenti e aggregati.
- **Dipendenze:** 1.2, 1.3.
- **File probabili:** nuovo `tools/lab/orchestrate.*`.
- **Riuso:** schema dei confronti E4.5, `hunger_report.py`, `war_report.js`.
- **Modifiche:** piano, un processo per seed, limite di parallelismo, ripresa delle corse interrotte, aggregati con dispersione.
- **Rischi:** saturazione della memoria; correlazione tra seed non testata; file temporanei condivisi.
- **Test:** un processo ucciso a metà; risultato uguale tra corsa seriale e parallela; misura del rendimento.

### 1.7 Salvataggio e archivio esperimenti

- **Obiettivo:** riprendere una corsa esattamente e conservarne i risultati.
- **Dipendenze:** 1.2, 1.3.
- **File probabili:** `src/sim/lab_recorder.*`, `src/sim/main.cpp`, `tools/lab/`.
- **Riuso:** `write_save`, `load_save` senza cambiare il formato.
- **Modifiche:** checkpoint periodici; stato del registratore; rifiuto se manifesto o checksum non coincidono; archivio con hash.
- **Rischi:** dimensione dei file; serie duplicate o mancanti alla ripresa.
- **Test:** ripresa a 10, 100 e 300 anni con checksum finale uguale alla corsa continua; serie identiche.

### 1.8 Confronto tra versioni dell'IA

- **Obiettivo:** esperimenti comparativi riproducibili.
- **Dipendenze:** 1.6, 1.7.
- **File probabili:** nuovo `tools/lab/compare.*`, eventualmente `--rules-root` in `src/sim/main.cpp`.
- **Riuso:** `config_key`, seed appaiati, flag `--without-*` come casi di prova.
- **Modifiche:** regole in cartella separata dai dati geografici; rapporto con differenze appaiate e intervalli.
- **Rischi:** conclusioni da pochi seed; cambiare insieme IA e altri parametri.
- **Test:** baseline contro se stessa dà differenza zero; `--without-e452` contro corrente trova la differenza già nota.

### 1.9 Collaudo e stabilizzazione

- **Obiettivo:** validare l'intero laboratorio.
- **Dipendenze:** 1.2–1.8.
- **File probabili:** `tests/`, `.github/workflows/ci.yml`, documentazione.
- **Riuso:** suite esistente, regressioni per fase.
- **Modifiche:** corsa corta in CI; eventuali potature approvate; guida d'uso.
- **Rischi:** tempi di CI; potature che cambiano checksum e invalidano i confronti precedenti.
- **Test:** esperimento completo da zero; replica di un'anomalia da checkpoint; confronto su un secondo sistema se disponibile.

---

## 22. Criteri di completamento di ciascuna fase

| Fase | La fase è conclusa quando |
|---|---|
| 1.2 | Una partita 1444–1821 finisce senza GUI con codice 0; dati mancanti danno errore; i checksum di riferimento non cambiano; gioco, CLI ed export usano una sola installazione; costo e memoria reali sono documentati |
| 1.3 | Ogni corsa produce manifesto, serie e un report per decennio; il registratore non cambia il checksum; i totali delle serie coincidono con quelli del motore |
| 1.4 | Ogni metrica del §8–12 è fornita, derivata con definizione scritta o dichiarata non simulata; nessuna è inventata |
| 1.5 | Le 8 classi hanno un rilevatore e un test positivo e negativo; le soglie hanno una giustificazione dai dati |
| 1.6 | N seed girano con parallelismo limitato; corse seriali e parallele danno gli stessi checksum; un'interruzione non perde le corse complete; gli aggregati riportano la dispersione |
| 1.7 | Una corsa interrotta e ripresa dà lo stesso checksum finale e le stesse serie; un manifesto non coincidente è rifiutato; ogni esperimento è verificabile con gli hash |
| 1.8 | Un confronto identifica in modo univoco le versioni; baseline contro se stessa dà zero; una differenza nota viene ritrovata; il risultato riporta l'incertezza |
| 1.9 | Esperimento completo riprodotto da zero; un'anomalia replicata da checkpoint; suite CI e Release verdi; documentazione d'uso completa |

---

## 23. Stato finale di Git

Verificato dopo la scrittura di questo documento.

| Voce | Valore |
|---|---|
| Commit | `68796ca` |
| Voci totali | **245** |
| Modificati | 80 |
| Non tracciati | 165 (164 all'inizio della fase, più questo documento) |
| In stage | 0 |
| Commit o push di questa fase | Nessuno |
| File creati da questa fase nel repository | Solo questo documento |
| Codice, regole, dati storici, salvataggi | Non modificati da questa fase |
| Gioco grafico | Mai avviato |
| Processi lasciati attivi | Nessuno |
