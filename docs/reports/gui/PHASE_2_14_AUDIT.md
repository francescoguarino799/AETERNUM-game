# Fase 2.14 — Audit dello stato prima della fase

1 dicembre 2026. Verificato nel codice, non solo nei rapporti precedenti.

## 1. Repository

- Ramo `main` al commit `68796ca`, con 464 voci in `git status`: modifiche locali delle fasi precedenti, conservate.
- Il rapporto 2.13 è presente, e i suoi risultati sono nel codice: formato 27, `save_catalog`, `save_ui.cpp`, `text_field`, scrittura su un altro thread.
- Il gioco aperto dal giocatore all'inizio della fase è stato chiuso da lui prima della build Release; nessun salvataggio è stato toccato.

## 2. Componenti dell'interfaccia (`src/ui/`)

| Componente | Stato trovato | Stati presenti |
|---|---|---|
| `button` | completo | normale, hover (cambio istantaneo), premuto, focus (anello), spento (con motivo), selezionato |
| `icon_button`, `tab_bar` (con menu «Altre»), `choice`, `toggle`, `slider`, `number_input` | completi | come sopra; `choice` e `toggle` spenti con motivo |
| `panel`, `side_panel`, `frame_box` | completi | — |
| `begin_modal`/`end_modal`, `confirm` | completi | velo, focus trattenuto, Esc; nessuna transizione; una barra di scorrimento inutile per un arrotondamento |
| `list`, `begin_scroll`/`end_scroll` | completi, virtualizzati | lo scorrimento porta in vista l'elemento con il focus |
| `tooltip`, `cursor_tooltip` | completi | dopo 0,35 s con il mouse, subito con il focus da tastiera (fase 2.8); sotto l'elemento, quindi copriva le voci successive di una colonna |
| Toast (`src/ui/toast.*`) | completo | entrata a tempo, già legata all'opzione «Animazioni» |
| `text_field` (2.13) | essenziale | cursore solo alla fine, nessuna selezione, nessun appunto |
| Dropdown, Checkbox, Select, Row, Card, Divider | non esistono come componenti a sé | i loro ruoli sono di `tab_bar` (menu «Altre»), `toggle`, `choice`, righe di `list`, `panel`, filetti `fill` |

I token sono in `assets/ui/theme/tokens.json`: colori con ruolo e coppie di contrasto, tipografia, spazi, misure, livelli,
scala. Sono già centralizzati, e la palette di riferimento del brief coincide con quella del tema
(`surface.primary` `#18251F`, `surface.secondary` `#26364A`, `accent.gold` `#A58A58`, `surface.document` `#D8C9A8`,
`ink.document` `#292725`). **Non è stata creata una seconda infrastruttura.**

## 3. Input e accessibilità

| Funzione | Stato trovato |
|---|---|
| InputRouter e LayerStack | presenti |
| Focus e Tab | Tab e Shift+Tab, focus trattenuto nelle modali, elementi spenti raggiungibili con il motivo (fase 2.8) |
| Esc | chiude ciò che sta in cima; il primo Esc nasconde il focus visibile |
| Schermata delle nazioni | **fuori dal sistema**: disegno e input propri, nessun focus da tastiera sui suoi pannelli, campo di ricerca senza cursore |
| Testo minimo | `font.xs` = 12 unità (metadati), corpo 16 |
| Lettori di schermo | nessuna integrazione. SDL3 non espone un'API di accessibilità (UI Automation, MSAA, AT-SPI) per l'interfaccia disegnata in OpenGL |

## 4. Animazioni

Erano presenti, legate all'opzione «Animazioni dell'interfaccia» (accesa o spenta, nient'altro):
- l'ingresso del menu (0,6 s);
- lo scorrimento del pannello della nazione;
- l'entrata dei Toast;
- la deriva dello sfondo del menu.

Assenti:
- transizione delle finestre;
- transizione delle pagine;
- hover graduale.

## 5. Audio

**Nessun sistema audio.** Non c'erano codice SDL audio, mixer, gestore, asset sonori, musiche né impostazioni. Il
sottosistema audio di SDL3 è però compilato (`SDL_AUDIO=ON` nella cache di CMake).

## 6. Lacune della 2.13 riprese

| Lacuna | Dove |
|---|---|
| Campo del nome essenziale | `ui::text_field` |
| Caricamento sincrono di 1–2 s su una partita del mondo, senza fasi né annullamento | `Application::load_game` |
| Schermata delle nazioni sul vecchio disegno | `start_ui.cpp` |
| 125% non è un passo della scala | `UiScale` (85–120, 130, 140, 150) |
