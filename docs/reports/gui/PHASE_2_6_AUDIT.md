# Fase 2.6 — Province & Territorial UI: audit

10 novembre 2026, prima di ogni modifica. Repository: `main` a `68796ca`, 332 voci locali non registrate (lavoro delle fasi
2.2b–2.5 e precedenti), nessuna in area; tutte preservate. Riferimento della 2.5: 1.408 test (1.407 + 1 saltato), da
riverificare a fine fase.

## 1. Stato effettivo delle funzionalità territoriali

| # | Domanda | Cosa c'è davvero |
|---|---|---|
| 1 | Rappresentazione delle province | `world::ProvinceRecord` (`src/world/world_map.hpp`): id, nome, `region` (vuota nel mondo 1444), `continent`, area in km², punto dell'etichetta, `feature` nel livello `provinces`, `neighbors` (adiacenza terrestre dal grafo topologico), `sea_zones` costiere, parti insulari. 2.934 province |
| 2 | Identificazione | id testuale (`abruzzo`), indice nel vettore delle province, indice di `feature` nel livello del renderer |
| 3 | Confini provinciali | livello `provinces` del renderer: linee sottili multicampionate (`kProvinceBorder`); confini fra Stati come quad larghi con 4 livelli di dettaglio (fase 2.4); costa come linea sottile. Nessun interruttore per i confini provinciali |
| 4 | Informazioni di una provincia | campagna: `world::ProvinceState` (titolare, controllore, autorità locale, rivendicazioni, attribuzione e affidabilità, popoli senza Stato, note, fonti; cultura, religione, popolazione e basi fiscali **esistono nel tipo ma sono vuote in tutte le 2.934 province** dello scenario 1444); simulazione: `ProvinceEconomy` (sviluppo, costiera, rifornimento), `sim::province_income`, occupazioni, eserciti, assedi, cronologia; ambiente: `data/geo/build/environment.aeenv` (quote, quattro classi di terreno, copertura del suolo, clima di Köppen) letto oggi solo dalla marcia |
| 5 | Selezione | `Application::select_at` → `game::MapQuery::pick` → `selection_` (provincia), `state_` (Stato). Il clic apre **il pannello della nazione** (Panoramica, o la scheda «Provincia» se lo Stato era già aperto); non esiste un pannello della provincia |
| 6 | Evidenziazione | fase 2.4: velo e contorno della provincia selezionata (`kSelectionFill`, `kSelectionLine`), velo e contorno sotto il cursore (`kHover*`), confine d'oro dello Stato selezionato (`set_territory_highlight`). Nessuna distinzione per le province confinanti né per la provincia del proprio Stato |
| 7 | Titolare e controllore | `ProvinceState::owner/controller`; occupazioni della simulazione tratteggiate col colore dell'occupante (solo mappa politica, `show_occupation`, nessun interruttore nell'interfaccia: solo script `occupation`) |
| 8 | Dati territoriali disponibili | vedi sopra; in più HYDE 3.3 (`data/world/agriculture/hyde33_1444.json`: popolazione e coltivi **stimati**), usato solo dagli strumenti di validazione: la sua licenza è segnata «da rileggere da una persona prima di qualsiasi uso» (`docs/validation/OPEN_SOURCE_REGISTER.md`) |
| 9 | Pannelli informativi | pannello della nazione nativo (`panel_ui.cpp`, predefinito) o sui componenti (`--ui-components`); la scheda «Provincia» (`game::add_province_tab`) è l'unica vista di una provincia; registro, esercito, guerra, legende, aiuto, selettore delle mappe nativi |
| 10 | Scala | due scale: i componenti usano `ui_->scale()` (schermo × preferenza); i pannelli nativi `hud_.scale` (finestra/1600×900, 0,85–1,35) oppure direttamente `pixel_scale_` (registro, esercito, guerra, legende): la preferenza del giocatore non li tocca. Riserva della 2.5 |
| 11 | UI e MapRenderer | `FrameOptions` per fotogramma (modo, dettaglio, selezione, hover, occupazione, linee); colori per provincia in palette; superfici native registrate nel router (`register_native_surfaces`) |
| 12 | Test esistenti | `test_hud.cpp` (scheda «Provincia», indicatori), `test_map_view.cpp` (selezione sulla mappa vera, zoom, LOD), `test_map_modes.cpp` (modi tematici, legende), `test_ui*.cpp` (componenti), `test_hud_chrome.cpp` (2.5) |

## 2. Architettura esistente e file coinvolti

`src/game/map_query.*` (pick), `src/game/state_card.*` e `src/game/hud.cpp` (`add_province_tab`), `src/game/thematic.*`
(mappe economica, religiosa, evolutiva), `src/render/map_renderer.*` (`FrameOptions`, contorni, veli), `src/app/application.cpp`
(`select_at`, `frame`, `draw_hud`, `run_command`), `src/app/army_ui.cpp` (`draw_map_tooltip`, pannello esercito),
`src/app/panel_ui.cpp` (pannello della nazione), `src/app/hud_ui.cpp` (cornice della 2.5), `src/ui/*` (componenti).

## 3. Funzionalità mancanti

- Un pannello della provincia come elemento principale (oggi è una scheda dentro il pannello dello Stato).
- Province confinanti consultabili e selezionabili.
- Evidenziazione distinta di confinanti e provincia del proprio Stato.
- Tooltip della provincia sulla mappa fisica (oggi solo politica e tematiche).
- Interruttori dei confini provinciali e dell'occupazione nell'interfaccia.
- Deselezione con un clic sul mare o fuori dalle province (oggi il clic sul mare chiude solo il pannello).
- Una sola scala per i pannelli nativi.

## 4. Problemi tecnici

- Due fonti di scala (`hud_.scale` e `ui_->scale()`), più `pixel_scale_` usato come scala dell'interfaccia in 5 pannelli.
- La scheda «Provincia» del pannello della nazione si costruisce dentro `build_card` con tutte le altre schede (economia,
  guerra, diplomazia): consultare una provincia costa quanto consultare uno Stato.
- Cultura, religione, popolazione e basi fiscali per provincia non ci sono nei dati: una mappa culturale o della
  popolazione mostrerebbe solo «nessun dato». **Non vengono introdotte**.

## 5. Dipendenze interne e rischi di regressione

- Gli script delle fasi precedenti usano `pick` e si aspettano lo Stato in `state_` (`expect-state`): resta così.
- Il pannello della nazione nativo, le legende e il registro cambiano misura con la scala unica (a 1920×1080 al 100 %
  diventano più piccoli del 17 %, a 150 % più grandi): da verificare con le immagini.
- I pannelli a sinistra (registro, esercito, guerra) e un pannello della provincia a sinistra possono sovrapporsi.
- Il router della 2.4/2.5: ogni nuova superficie deve essere un'area del router, nessun gestore parallelo.

## 6. Soluzione proposta

1. `game::ProvinceView` (`src/game/province_view.*`): modello puro, solo dati veri, sezioni Territorio, Economia,
   Situazione militare, Geografia (con le confinanti, titolare, controllore, occupazione); riga per il tooltip.
2. Pannello della provincia sui componenti (`ui::side_panel`, bordo sinistro dopo la colonna, sopra la minimappa):
   intestazione con stemma del titolare, sezioni, confinanti cliccabili, «Apri lo Stato», chiusura, Esc.
3. Selezione: il clic su una provincia apre il pannello della provincia; il pannello della nazione resta com'era
   (aperto lo segue, chiuso non si apre); clic sul mare o fuori: deselezione.
4. Renderer: contorno delle confinanti, selezione d'oro per le province del proprio Stato, interruttore dei confini
   provinciali; occupazione e confini nel menu «Livelli» della minimappa (tasti P e O).
5. Una sola scala: `hud_.scale` = scala dell'interfaccia; i pannelli nativi che usavano `pixel_scale_` passano a
   `hud_.scale`.
6. Ambiente (terreno, quote, copertura) letto da `environment.aeenv` per la sezione Geografia; HYDE non usato.
