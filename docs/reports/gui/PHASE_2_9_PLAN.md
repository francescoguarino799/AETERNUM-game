# Fase 2.9 — piano

Dall'audit ([PHASE_2_9_AUDIT.md](PHASE_2_9_AUDIT.md)).

| # | Passo | File | Verifica |
|---|---|---|---|
| 1 | Icone: `mountain` e `history` dalla stessa release Lucide (impronte verificate); santuario originale in `assets/ui/icons/aeternum.json`; voci semantiche `map.*`; `Icons::add` per il secondo file | `tools/ui_design/*`, `src/ui/icons.*` | `UiIconRegistry` |
| 2 | Selettore sui componenti: `game::map_lens_layout` (unità logiche, nomi o sole icone), pulsanti con icona, nome, barra della modalità attiva, suggerimento con il tasto; Tab, Invio, frecce su e giù; `run_command` dei tasti | `src/game/hud_chrome.*`, `src/app/thematic_ui.cpp` | `MapModes.SelectorStandsClearOfTheOtherControls`, script `s29_lens.txt` |
| 3 | Araldica: ricerca Commons per gli Stati in guerra mai cercati, decisioni in `review.js`, registro rigenerato; inventario come lo carica il gioco (`heraldry inventory`) | `scripts/heraldry/review.js`, `editor_mode.cpp` | `aeternum_heraldry check`, `build.js --offline --check` |
| 4 | Guerre: chi ha dichiarato e quando non mostrati per le guerre dello scenario (`declared_known`); prova reale con l'Impero ottomano | `src/game/war_overview.*`, `left_panels.cpp` | `WarOverview.*`, `s29_war.txt` |
| 5 | Pannello della nazione: profilazione per parti; cache del modello solo se misurata | `panel_ui.cpp`, `ui_components.cpp`, `state_card.hpp` | `CardModelCache.*`, `card check`, misure alternate |
| 6 | Immagini, misure, suite, regressioni 2.3–2.8, documenti | `artifacts/phase-2.9/` | log ed esame |
