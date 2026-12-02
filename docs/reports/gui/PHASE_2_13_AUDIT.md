# Fase 2.13 — Audit del sistema prima dello sviluppo

30 novembre 2026. Stato verificato all'inizio della fase. Il ramo è `main` al commit `68796ca`, con 456 voci in
`git status`: modifiche locali delle fasi precedenti, tutte conservate. I rapporti 2.12, 2.12.1 e 2.12.2 sono presenti, e
i loro risultati (registro araldico, insegna provvisoria, studio Figma) sono nel repository.

## 1. Architettura esistente

| Parte | Dove | Che cosa faceva già |
|---|---|---|
| Scene e pagine | `src/app/shell.*` | menu, schermata di selezione, partita; pagine sopra il menu (Opzioni, Carica, Enciclopedia, Crediti, uscita) e sopra la partita (pausa, abbandono); il calendario corre solo nella partita senza pagine aperte |
| Menu principale e pausa | `src/game/main_menu.*`, `src/app/menu_ui.cpp` | sei voci, colonna a sinistra in unità logiche, animazione a tempo; quattro voci di pausa |
| Schermata di selezione | `src/game/start_screen.*`, `src/app/start_ui.cpp` | schede Scenari, Nazioni, Salvataggi sulla mappa vera dello scenario; disegnata ancora con il vecchio sistema (`overlay_rect`, `menu_hits_`), non con i componenti |
| Avvio di una campagna | `Application::start_campaign`, `load_campaign_data` | un solo caricatore: il file dello scenario riletto da capo, la simulazione nuova |
| Salvataggi | `src/sim/save.*` | formato JSON versionato (26), migrazioni passo per passo dal formato 1, scrittura atomica con `.bak`, elenco con i file danneggiati, rifiuto dei formati più recenti, controllo degli invarianti al caricamento, checksum dello stato ricostruito |
| Partita nel gioco | `Application::save_game`, `load_game`, `maybe_autosave`, `quick_save` | F5 scriveva un file nuovo a ogni pressione (`partita-AAAAMMGG-hhmmss.json`); «Salva» nella pausa faceva lo stesso; un solo file automatico (`autosave.json`) |
| Calendario | `src/sim/clock.*`, `data/rules/time.json` | velocità, pausa, data finale 1821-12-31 uguale per ogni scenario |
| Interfaccia | `src/ui/` | contesto, InputRouter, LayerStack, focus e Tab, modali, `confirm`, Toast, Tooltip, ScrollArea e `list` virtualizzata, `choice`, `toggle`, icone Lucide |

## 2. Dati già salvati

Il salvataggio di formato 26 conteneva tutto lo stato che la simulazione può cambiare:
- titolari e controllori delle province;
- capi di Stato e capitali;
- relazioni, tregue e opinioni;
- eventi in attesa, annullati ed eseguiti;
- il registro e i contatori;
- economia e conti, beni e mercati, commercio, politiche e crisi;
- eserciti con reggimenti, comandanti, battaglie, occupazioni e assedi;
- guerre con obiettivi, logoramento, città danneggiate, corone e prigionieri;
- corti, personaggi, casate, trattati, proposte e cronologia diplomatica;
- politica interna;
- storia delle province.

Il test `Save.RoundTripRestoresTheWholeDynamicState` e quelli delle singole macrofasi ne verificano il ritorno.

## 3. Dati non salvati, per scelta, e ricostruiti

Sono dati derivati o diagnostici, oppure stato dell'interfaccia. Il codice lo dichiara (`src/sim/simulation.hpp`: «not saved»):
- tasse e mercati del giorno;
- flussi commerciali dell'ultimo mese;
- tracce del denaro;
- diagnostica della campagna e statistiche di guerra e di logistica;
- telemetria delle decisioni;
- cadute di capitali del giorno;
- bozze di pace del giocatore;
- conferma della terra bruciata in corso;
- regole delle dinastie (reinstallate dalle regole);
- percorsi degli ordini (ricostruiti il primo giorno).

Dalla parte dell'applicazione non si salvano: texture, framebuffer, cache delle etichette e degli stemmi, pannelli aperti,
camera, modalità della mappa, velocità del calendario, messaggi letti e non letti (per sessione).

## 4. Lacune trovate

| Lacuna | Conseguenza | Fatto nella fase |
|---|---|---|
| Nessun controllo d'integrità del contenuto | un file modificato o danneggiato ma ancora JSON valido si caricava con un solo avviso | SHA-256 del contenuto (formato 27) |
| Il file temporaneo non veniva riletto prima della sostituzione | una scrittura incompleta non riconosciuta avrebbe sostituito il file precedente | verifica byte per byte |
| Errori di scrittura generici («impossibile scrivere») | il giocatore non sapeva se mancava spazio o permesso | cause distinte: disco pieno, permessi, cartella non accessibile, interruzione, rinomina |
| Problemi dei file solo in testo libero | l'interfaccia non poteva distinguerli | `SaveProblem` con nove tipi |
| Nessun tipo né nome dei salvataggi | manuali e automatici non distinguibili; nomi solo dal timestamp | `kind`, `name`, tempo di gioco |
| Nessun «Continua», nessuna pagina degli scenari | — | aggiunte |
| «Salva» senza nome, senza conferma prima di sovrascrivere | — | pagina «Salva» con nome e conferma |
| Un solo `autosave.json` sovrascritto ogni volta | un file danneggiato ne perdeva l'unica copia | rotazione su tre file; un file danneggiato non viene mai sovrascritto |
| F5 creava un file nuovo a ogni pressione | la cartella cresceva senza limite | un solo salvataggio rapido, F9 per riprenderlo |
| Il salvataggio bloccava il gioco (circa 1 s per una partita del mondo da 21 MB) | un'interruzione a ogni autosave | copia della simulazione (15 ms) e scrittura su un altro thread |
| Nessun campo di testo nei componenti | impossibile dare un nome | `ui::text_field`, eventi di testo e Backspace nel contesto |
| Percorsi costruiti da `std::string` | su Windows passano dalla code page: un nome come «Città» diventa un altro file | percorsi costruiti da UTF-8 (`game::save_path`, `game::utf8_path`) |
| La scheda «Scenari» della schermata di selezione non mostrava periodo, regione, province, versione dei dati | — | metadati verificabili in `ScenarioInfo` |

## 5. Componenti dell'interfaccia riusati

`ui::panel`, `button`, `choice`, `list`, `begin_scroll`/`end_scroll`, `confirm`, `begin_modal`/`end_modal`, `tooltip`,
`focus_ring`, `paragraph`, il Toast dell'applicazione (`notify`), le icone semantiche. In più: `text_field` (nuovo) e due
icone del set Lucide già presenti nel progetto (`history`, `globe`). Nessun framework nuovo.

## 6. Compatibilità e rischi per i salvataggi esistenti

- **Il salvataggio reale del giocatore.** Nella cartella c'era `%APPDATA%\AETERNUM\AETERNUM\saves\autosave.json`: 21 MB,
  formato 26, Impero ottomano, 1447. Non è stato aperto per scrivere né toccato.
- **La copia.** Una copia letta dal codice della fase risulta caricabile, migrata in memoria al formato 27. Il confronto
  byte per byte dopo le prove dice che l'originale è identico.
- **I formati.** I formati 1–26 restano leggibili attraverso le migrazioni esistenti più la 26 → 27. Un file di formato 27
  non è leggibile dalle versioni precedenti, che lo rifiutano come formato più recente.
- **Il vecchio file automatico.** `autosave.json` non è più scritto, ma resta nell'elenco, caricabile, e non viene mai
  cancellato né usato come slot della rotazione.
- **I file `partita-*.json`.** Quelli scritti dal vecchio F5 restano come salvataggi manuali.
