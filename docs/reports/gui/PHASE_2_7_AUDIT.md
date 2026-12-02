# Fase 2.7 — Nation Panel Modernization & GUI Consolidation: audit

10 novembre 2026, prima delle modifiche. `main` a `68796ca`, 340 voci locali non registrate (lavoro delle fasi
precedenti), tutte preservate. Riferimento 2.6: 1.412 test (1.411 + 1 saltato).

## 1. Le due implementazioni del pannello della nazione

| | Nativo (`panel_ui.cpp`, `draw_state_card`) | Componenti (`ui_components.cpp`, `draw_state_card_ui`) |
|---|---|---|
| Attivazione | **predefinito** | solo con `--ui-components` o lo script `ui components on` (`options.ui_components`, `ui_components_`) |
| Modello | `prepare_state_card` → `build_card` (lo stesso) | lo stesso |
| Azioni | `run_card_button(id)` | `run_card_button(id)` (lo stesso percorso) |
| Disegno | overlay del renderer, scala `hud_.scale`, rettangoli di clic propri (`card_tab_boxes_`, `card_action_boxes_`, `card_relation_boxes_`, `card_close_box_`), `state_card_click` dal gestore nativo | `ui::side_panel`, `ui::tab_bar`, `ui::begin_scroll`, `ui::button`, router, focus, tooltip del sistema |
| Intestazione | stemma grande, titolo in maiuscoletto, tipo e governo, didascalia del simbolo («Bandiera dello Stato · periodo incerto»), **immagine del territorio** disegnata dalla mappa (`card_map_texture_`), fascia del colore politico | stemma, titolo, sottotitolo, fascia del colore politico. **Mancano** immagine del territorio e didascalia del simbolo |
| Panoramica | **corte della simulazione** (`game::court_view`): sovrano con nome completo, età, religione, cultura, regno, casata, tratti, origine; erede con linea di successione; o il governo senza sovrano; senza partita il record dello scenario. Fatti principali in due colonne con icone (capitale, province, territorio, forma di governo, religione, cultura, tesoro, esercito, guerre); descrizione del dataset in un riquadro; **relazioni come stemmi cliccabili** («Alleanze e legami», «Guerre e rivalità») | solo il record dello scenario (`card.head`) e i fatti come righe. **Mancano** corte della simulazione, tesoro/esercito/guerre, riquadro della descrizione, relazioni |
| Altre schede | pulsanti prima delle righe; un clic su un pulsante spento dice il motivo; righe etichetta/valore/nota; «Descrizione» come paragrafo; grafici; righe con suggerimento e righe che selezionano (Politica) | righe con suggerimento e selezione, grafici, pulsanti dopo le righe, pulsanti spenti con il motivo nel tooltip |
| Tastiera e focus | nessuno | Tab, Invio, frecce sulle schede, Esc dal router |
| Scorrimento | rotella sul pannello (`card_scroll_`) | `ui::begin_scroll`: rotella, barra trascinabile, tastiera |
| Modali | nessuno | nessuno (il sistema li offre: `ui::confirm`) |

## 2. Inventario (`card inventory`, `artifacts/phase-2.7/logs/inventory_before.log`)

Dal modello condiviso, sul codice di oggi:

| Stato | Schede | Righe | Azioni | Disattivate (con motivo) |
|---|---|---|---|---|
| VEN (giocato) | 12: Panoramica, Provincia, Governo, Corte, Politica, Società, Economia, Commercio, Guerra, Diplomazia, Storia, Simbolo | 134 | 35 | 13 |
| UNG (estero) | 12 | 134 | 22 | 7 |
| FRA (estero) | 12 | 131 | 23 | 7 |

Le cifre storiche (12 schede, 41 azioni, 18 disattivate) dipendevano dallo Stato e dalla data: oggi variano fra 22 e 35
azioni secondo lo Stato. Azioni per famiglia (VEN): decisioni politiche `pol:*` (8), compagnia di Stato, tasse (3),
prestito, rimborso, investimento, reclutamento (3), comandante, dazi (10), corte assediata e terra bruciata `war45:*`
(6); per uno Stato estero trattati commerciali `trade_treaty:*` e dichiarazione di guerra `war:*`. Tutte passano da
`run_card_button` → `sim::political_action` o `game::run_card_action`: **la parità delle azioni è garantita dal codice
comune**; la migrazione riguarda la presentazione.

## 3. La scheda «Provincia»

`game::add_province_tab` (`src/game/hud.cpp`) la aggiunge a ogni pannello di Stato; le mappe tematiche le aggiungono le
righe del modo di mappa (`game::theme_rows`) e, sulla mappa evolutiva, la sezione «Evoluzione dello sviluppo» con il
grafico e i tre intervalli (`add_evolution_section`). Il pannello della provincia della 2.6 mostra già titolare,
controllo, sviluppo, eserciti, assedio: la scheda è un duplicato, tranne le righe tematiche e il grafico evolutivo,
**da spostare** nel pannello della provincia. `select_at` chiede ancora la scheda «Provincia» sulle mappe tematiche.

## 4. Altri pannelli e scala

| Pannello | Architettura | Scala |
|---|---|---|
| Provincia, barra, colonna, minimappa, messaggi, toast, menu, pausa, opzioni | componenti | unica |
| Registro, esercito, guerra, legenda politica e tematica, aiuto F1, selettore delle mappe | nativi | unica (`hud_.scale`, 2.6) |
| F3 (dati), legenda di revisione, legenda diagnostica, legenda dei mari | nativi, solo `--debug` | **`pixel_scale_`** (densità dello schermo) |
| Editor delle province (E) | strumento a parte, solo `--debug` | sua scala (`kTextScale × pixel_scale_`) |

## 5. Schermo intero e densità

Con `--screenshot` la finestra è creata **nascosta** (`application.cpp`, `SDL_WINDOW_HIDDEN`): le prove «visibili» delle
fasi 2.4–2.6 erano nascoste, e una finestra nascosta non viene ridimensionata dallo schermo intero. Una prova con la
finestra davvero visibile (nuovo comando di script `exit` per chiudere senza `--screenshot`, nuovo `window status`) dà:
1600×900 → **1920×1080 a 0,0** (il desktop), e ritorno a 1600×900. **Lo schermo intero funziona**; il difetto era del
banco di prova. Densità: lo schermo disponibile è 1920×1080 a scala 1; nessuno schermo a densità 2.

## 6. Test esistenti

`test_hud.cpp` (scheda «Provincia», ordine delle schede), `test_map_modes.cpp` (sezione evolutiva sulla scheda
«Provincia»), `test_ui_components.cpp` (pannello laterale, schede, scorrimento, conferma), `test_province_view.cpp`,
script di integrazione 2.3–2.6.

## 7. Rischi

- Gli script d'integrazione delle fasi precedenti che usano `ui components on` o i rettangoli del pannello nativo.
- Le scorciatoie della pausa (Esc chiude prima il pannello): il router deve continuare a darle al gioco.
- Il grafico evolutivo e le righe tematiche non devono andare persi togliendo la scheda «Provincia».
- La memoria: il pannello a componenti costruisce le stesse schede (nessuna cache nuova).

## 8. Piano di migrazione

Vedi [PHASE_2_7_PLAN.md](PHASE_2_7_PLAN.md).
