# Fase 2.2C: piano di implementazione

La 2.2C completa la UI Component Foundation iniziata nella 2.2b ([PHASE_2_2B_REPORT.md](PHASE_2_2B_REPORT.md)).

**Nome dei file.** Il brief chiama i documenti `PHASE_2_2B_IMPLEMENTATION_PLAN.md` e `PHASE_2_2B_REPORT.md`. Il rapporto della 2.2b esiste già e non va sovrascritto, quindi i documenti di questa fase si chiamano `PHASE_2_2C_*`.

## 1. Audit dello stato di partenza (9 novembre 2026)

| Voce | Stato |
|---|---|
| Git | `68796ca`, `main`; 292 voci (98 M, 194 ??), 0 in stage: lo stato in cui si è chiusa la 2.2b |
| Suite | CI e Release: 1.332 superati, 1 saltato (GRIB), eseguite a fine 2.2b sullo stesso codice. Unica aggiunta prima di queste misure: il comando di misura `bench` |
| 50 test della logica UI | 50/50 in CI e Release |

**Che cosa c'è già** (2.2b):
- `ui::Context`: stato per identificativo, livelli, focus, instradamento, ritaglio condiviso con il test dei clic;
- layout a righe e colonne;
- tema dai token;
- testo in em con crenatura, glifi estesi e sostituto visibile;
- componenti Button, TabBar, ScrollArea, List, Panel, Tooltip, Modal, Confirm, Icon (11 Lucide), Frame (cornice semplice), Chart, Slider, NumberInput;
- pannello della nazione sui componenti dietro `--ui-components`;
- correzione U14.

**Che cosa il brief 2.2C chiede in più, verificato sul codice:**

| Richiesta | Oggi | Lavoro |
|---|---|---|
| Ordine di consegna esplicito degli eventi (tooltip → modale → overlay → pannello → HUD → mappa) | ordine per livello, implicito | `ui::LayerStack`, documentato e testato |
| Margini nel layout | assenti | `Item::margin` |
| Numeri e date allineabili | assenti | cifre di larghezza fissa (`FontAtlas`, opzione tabellare), testo allineato a destra |
| Interlinea dei titoli 1,15 | i token lo hanno, i componenti non lo usano | uso nei titoli |
| Gerarchia dei corpi: corpo 16, secondari 14, sezioni 20, pannello 24 | il pannello sui componenti usa 14 per il corpo | adattatore portato ai corpi del brief |
| Schede disabilitate, frecce sinistra e destra | assenti | in `tab_bar` |
| Scrollbar trascinabile, tastiera, prove a 200, 1.000 e 5.000 righe | solo rotella | in `begin_scroll`/`list` |
| Pannello con intestazione (stemma, chiusura), corpo, piede; apertura, chiusura, collasso, ridimensionamento col bordo | `panel` semplice | `ui::side_panel` |
| Tooltip informativi (titolo, descrizione, conseguenze, motivo, scorciatoia) | testo semplice | `ui::TooltipContent` |
| Modale proporzionata al contenuto | larghezza fissa 520 | larghezza dal testo fra un minimo e un massimo |
| Registro delle icone «nome semantico → risorsa», con dimensione e tono | nomi Lucide diretti | `ui::IconRegistry` |
| Cornice a nove fette senza distorsione degli angoli | assente | `ui::nine_slice` e una texture generata dal codice (nessun asset esterno) |
| Scorciatoie centralizzate con identificatori, conflitti, etichette nei tooltip | `switch` sui tasti in `application.cpp` | `ui::Shortcuts` e tabella dei comandi del gioco; il `switch` diventa un `switch` sui comandi |
| Scala `densità × preferenza` con i passi 85–150% | il gioco usa `hud_.scale` | `ui::UiScale` e preferenza `--ui-scale`, `ui scale` |
| `check_tokens.js` collegato al C++ | no | controllo dei token richiesti dal C++ e della tavolozza generata |
| Toast | presente dalla 2.2b | **tolto**: il brief lo esclude (va alla 2.5) |
| Prestazioni prima e dopo | — | comando `bench` e misura del prototipo |

## 2. Ordine di lavoro

| Blocco | Contenuto | File |
|---|---|---|
| A | Audit, misure «prima», piano | questo file, `artifacts/phase-2.2c/bench/` |
| B | `LayerStack`, margini, trascinamenti (`Context::drag`) | `src/ui/context.*`, `layout.*` |
| C | Cifre tabellari, allineamento, interlinea dei titoli, `check_tokens --cpp` | `src/render/font.*`, `src/ui/components.*`, `tools/ui_design/check_tokens.js` |
| D | Button (tooltip ricco, scorciatoia), TabBar (disabilitate, frecce), `side_panel` | `src/ui/components.*` |
| E | Scrollbar trascinabile, tastiera, virtualizzazione provata | `src/ui/components.*`, `tests/test_ui.cpp` |
| F | `TooltipContent`, modale proporzionata | `src/ui/context.*`, `components.*` |
| G | `IconRegistry`, nove fette e cornice generata | `src/ui/icons.*`, `src/ui/frame.*` |
| H | `Shortcuts`, comandi del gioco, scala con preferenza, pannello ridimensionabile | `src/ui/shortcuts.*`, `src/ui/scale.*`, `src/app/commands.*`, `application.cpp`, `ui_components.cpp` |
| I | Integrazione, ottimizzazione, revisione visiva, prove, misure «dopo» | — |
| J | Rapporto, roadmap, indici | `PHASE_2_2C_REPORT.md`, `ROADMAP.md`, `docs/interface.md` |

## 3. Vincoli

- **Rimane fuori:**
  - nessuna meccanica toccata: `src/sim` e `src/game` restano come sono;
  - nessun redesign delle schermate, HUD nuova, menu di pausa, MessageCenter o Toast;
  - nessuna dipendenza nuova;
  - nessun asset esterno nuovo senza licenza registrata. Le icone in più vengono dalla stessa release Lucide già verificata.
- **Le azioni** passano sempre da `game::run_card_action`.
- **Git:** nessun commit e nessun push.
