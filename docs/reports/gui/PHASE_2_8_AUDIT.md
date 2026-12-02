# Fase 2.8 — Native UI Migration & Performance Validation: audit

Stato del repository all'inizio della fase: `main` a `68796ca`, 345 voci in `git status` (lavoro locale delle fasi 2.3–2.7,
conservato). Build CI e Release verdi alla fine della 2.7 (1411 superati + 1 saltato).

## 1. Inventario dei percorsi nativi rimasti

| Pannello | Funzione | File | Disegno | Input | Scala |
|---|---|---|---|---|---|
| Registro (J) | `draw_journal(top)` | `application.cpp:298` | `draw_ornate_frame` + `ui_text`, 14 voci di `sim::recent_notices` | nessuno (solo `panel_blockers_`) | `hud_.scale` |
| Esercito | `draw_army_panel(y)` | `army_ui.cpp:364` | cornice nativa, righe troncate a mano, pulsanti `overlay_rect` | `army_panel_click` → `army_buttons_` (`"!"+motivo` per gli spenti: `notify`) | `hud_.scale` |
| Battaglia / assedio | `draw_war_panel(y)` | `war_ui.cpp:181` | cornice nativa, bandiere `draw_symbol_box`, barre | nessuno nel pannello; `war_click` sceglie i segni sulla mappa | `hud_.scale` |
| Legenda politica | `draw_political_legend()` | `politics_ui.cpp:35` | `overlay_rect` + `ui_text`, rombo della capitale a triangoli, campione tratteggiato | nessuno | `hud_.scale` |
| Legenda tematica | `draw_thematic_legend()` | `thematic_ui.cpp:115` | `overlay_rect` + `ui_text`, simboli dei mercati | nessuno | `hud_.scale` |
| Selettore delle mappe | `draw_map_lens()` | `thematic_ui.cpp:73` | `overlay_rect` + `draw_hud_icon` (icone native: bandiera, moneta, tempio, grafico, montagna) | `hud_hit` (router, tooltip nativo) | `hud_.scale` |
| Aiuto F1 | `draw_help()` | `application.cpp:1104` | `overlay_rect` + `ui_text`; voci dalla tabella dei comandi (`shortcuts_`) in righe piene | nessuno | `hud_.scale` |
| F3 | `draw_debug_panel(top)` | `application.cpp:949` | testo bitmap ASCII (`fold`), **righe non a capo** (la seconda supera 1280 px a 150 %) | nessuno | `hud_.scale` (`ppd` su `pixel_scale_`) |
| Legende di revisione, diagnostica, mari | `draw_legend`, `draw_diagnostic_legend`, `draw_sea_legend` | `application.cpp`, `sea_ui.cpp` | testo bitmap | nessuno | `hud_.scale`; solo modi 4, 5, 6 |
| Aiuto dell'editor | ramo `editing()` di `draw_help` | `application.cpp:1110` | testo bitmap | l'editor non passa dal router (`ui_handle` esce con `editing()`) | `hud_.scale` |

Già sui componenti: barra superiore, colonna, minimappa (2.5), messaggi e toast (2.5), pannello della provincia (2.6),
pannello della nazione e conferme (2.7), menu e pausa.

## 2. Architettura che resta

- `ui::Context`: livelli (Hud, Panel, Overlay, Modal, Tooltip), `InputRouter`, `FocusManager`, tooltip, scorrimento,
  stato per id. Le superfici native sono registrate come aree del router (`native.hud.N`, `native.panel.N`) da
  `register_native_surfaces`: un pannello migrato non deve più comparire in `panel_blockers_` come superficie da
  bloccare, ma resta in `label_blockers_`/`panel_blockers_` per le etichette della mappa.
- Una sola scala: `ui_->scale()` = `hud_.scale` (2.6). I componenti lavorano in unità logiche; `chrome_` è in unità
  logiche, `hud_` in pixel.
- Ordine di Esc (`game.back`): percorso → battaglia/assedio → esercito → registro → provincia → nazione → pausa. Non
  cambia.
- Dati dei messaggi: `game::MessageInbox inbox_` (2.5), letto/non letto per sessione, 500 messaggi; il registro nativo
  legge invece `sim::recent_notices(14)`: due letture dello stesso log, e lo stato di lettura non si vede nel registro.

## 3. Funzioni mancanti o difettose

1. **Azioni spente non raggiungibili da tastiera**: `Context::interact` registra nel focus solo gli elementi abilitati
   (`focusable && enabled`). Il motivo è solo nel tooltip del mouse. Vale per il pannello della nazione (13 azioni
   spente per Venezia), della provincia («Apri lo Stato» senza titolare), messaggi («Segna tutti letti»).
2. **Il motivo non si vede senza mouse**: `draw_tooltip` mostra solo il tooltip dell'elemento sotto il cursore.
3. **Esercito**: pulsanti nativi, non focalizzabili; righe lunghe tagliate (costi del mese, condizioni) senza modo di
   leggerle; uno spento dice il motivo solo con un clic (`notify`).
4. **Registro**: 14 voci, nessuno scorrimento, nessun letto/non letto, nessun filtro, righe troncate con «...».
5. **Battaglia/assedio**: altezza fissa, testi troncati; nessun riepilogo delle guerre in corso del giocatore (i dati ci
   sono: `sim::enemies_of`, `sim::war_record`, `sim::goal_progress`, `sim::negotiating_score`, occupazioni, assedi).
6. **F3**: righe lunghe escono dallo schermo; testo ASCII senza accenti.
7. **Aiuto F1**: righe piene di voci senza gruppi; non si chiude con Esc (Esc va al primo elemento dell'ordine).
8. **Costo GPU non misurato**: `bench` misura il tempo del frame fra due `glFinish`; nessuna query GPU. La riserva K
   della 2.7 (pannello della nazione +5–11 ms nella Panoramica, CPU invariata) resta da attribuire.

## 4. Componenti riutilizzabili

`ui::side_panel` (intestazione, ×, riduzione, larghezza trascinabile), `ui::panel`, `ui::tab_bar`, `ui::button` (stili,
icona, motivo, conseguenza, comando), `ui::begin_scroll`/`end_scroll` (rotella, barra, tastiera, porta in vista
l'elemento col focus), `ui::label`/`paragraph`, `ui::confirm`, `ui::focus_ring`, `Context::triangle/line/fill/image`
(campioni delle legende, rombo della capitale, tratteggio), icone Lucide registrate (`hud.army`, `hud.wars`,
`nav.journal`, `status.warning`, `nav.next`, `minimap.legend`, `minimap.help` …).

## 5. Duplicazioni

- Registro nativo e anteprima dei messaggi leggono lo stesso log per vie diverse (sopra).
- Tre implementazioni di «taglia la riga con …» a mano (`draw_journal`, `draw_army_panel`, `draw_war_panel`), mentre
  `ui::label` ed `ellipsize` esistono.
- `army_panel_click` + `army_buttons_` duplicano il router.
- Testo dell'aiuto: stessa fonte (`shortcuts_`) ma impaginazione propria.

## 6. Rischi

| Rischio | Mitigazione |
|---|---|
| Rendere focalizzabili gli spenti cambia l'ordine di Tab ovunque | è ciò che chiede la fase; test di `test_ui_components` e degli script esistenti rieseguiti |
| Enter su uno spento | `interact` già esclude `activated` se `!enabled`: test esplicito |
| Pannelli migrati che non bloccano più la mappa | `ui::panel`/`block` prende i clic; test con `ui probe-hud` (nessun elemento «reached the map») |
| Precedenza dell'esercito scelto (Esc, pannello provincia che cede) | nessun cambio a `game.back` né alle condizioni di `draw_province_panel` |
| Query GPU non supportate o lente | caricamento facoltativo (le funzioni mancanti non fanno fallire `gl::load`), nessuna attesa, ripiego sulla sola CPU |
| Misure falsate dalla deriva della macchina (2.7) | binario «prima» copiato a parte e rieseguito accanto al «dopo» nella stessa sessione |

## 7. Strategia di migrazione

1. Accessibilità nel `Context` (un solo sistema): gli elementi focalizzabili spenti entrano nell'ordine di Tab, non si
   attivano, e il tooltip dell'elemento col focus visibile si mostra accanto all'elemento.
2. Registro, esercito, battaglia/assedio + guerre: una colonna sinistra di superfici dei componenti, nello stesso
   ordine di prima, con le stesse azioni (`run_army_action`, `journal_open_`, `selected_battle_`, `selected_siege_`).
3. Legende politica e tematica sui componenti, stessi dati e stesse funzioni di colore della mappa.
4. Aiuto F1 sui componenti, a gruppi, dalla tabella dei comandi; Esc lo chiude.
5. F3 sui componenti: righe a capo, scorrimento; solo con `--debug`.
6. Rimozione dei percorsi nativi sostituiti dopo la verifica (immagini, script, test).
7. Selettore delle mappe: valutato (sezione 8).
8. Timer GPU a query asincrone, scene di misura, isolamento degli elementi del pannello della nazione.

## 8. Selettore delle mappe: decisione

Non migrato in questa fase. È già un'area del router (`hud_hit`, tooltip con il tasto), i tasti 1, 2, 7, 8, 9 fanno
la stessa cosa, e le sue icone (montagna, grafico, tempio) non esistono nel registro Lucide installato
(`assets/ui/icons/lucide.json` non contiene `mountain`, `chart-line`, `church`): migrarlo vorrebbe dire aggiungere
risorse nuove o cambiare le icone, decisione di progetto fuori da questa fase.

## 9. Test e validazione previsti

- Unità: focus degli spenti (Tab, Enter, motivo visibile), modello del registro (filtri, categorie da `kind`),
  modello delle guerre, gruppi dell'aiuto, a capo di F3, anello dei timer GPU (disponibilità, scarto, spegnimento).
- Integrazione negli script: registro con eventi reali dopo mesi di gioco, esercito (azioni e motivi), assedio o
  battaglia reali, legende, aiuto, F3, Tab su un'azione spenta.
- Regressioni 2.3–2.7: gli script della 2.7 (`regress27.sh`).
- Prestazioni: scene CPU della 2.7 + 11 scene GPU, più esecuzioni, binario prima e dopo.
- Immagini: 15 viste, 6 misure × 4 scale, schermo intero visibile.
