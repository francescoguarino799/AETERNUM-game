# Fase 2.8 — piano

Dall'audit ([PHASE_2_8_AUDIT.md](PHASE_2_8_AUDIT.md)). Ogni passo si chiude con la build CI e i test toccati.

| # | Passo | File | Verifica |
|---|---|---|---|
| 0 | Misure «prima» (scene della 2.7) col binario della 2.7 copiato a parte | `artifacts/phase-2.8/bench/before_run*.log` | log |
| 1 | Accessibilità nel `Context`: spenti focalizzabili, Enter inerte, tooltip dell'elemento col focus ancorato all'elemento | `src/ui/context.{hpp,cpp}` | `test_ui_components`, `test_ui_context` |
| 2 | Modelli puri: categorie e filtri dei messaggi, guerre del giocatore, gruppi dell'aiuto, righe di F3 | `src/game/messages.*`, `src/game/war_overview.*`, `src/game/help_view.*` | nuovi test |
| 3 | Colonna sinistra sui componenti: registro (con `inbox_`), esercito (con `run_army_action`), battaglia/assedio e guerre | `src/app/left_panels.cpp` | script + immagini |
| 4 | Legende politica e tematica sui componenti | `politics_ui.cpp`, `thematic_ui.cpp` | script + immagini |
| 5 | Aiuto F1 e F3 sui componenti | `application.cpp`, `left_panels.cpp` | script + immagini |
| 6 | Rimozione dei percorsi nativi sostituiti (`draw_journal`, `draw_army_panel`, `army_panel_click`, `army_buttons_`, `draw_war_panel`, legende native, `draw_debug_panel`) | `application.*`, `army_ui.cpp`, `war_ui.cpp` | build `-Werror` |
| 7 | Timer GPU: query `GL_TIMESTAMP` facoltative in un anello, mai bloccanti; riga `gpu` in `bench`; isolamento degli elementi del pannello della nazione solo per le misure | `src/render/gpu_timer.*`, `src/render/gl.*`, `editor_mode.cpp` | test dell'anello, scene |
| 8 | Comandi di script per le prove (`ui focus`, `bench isolate`, `gpu status`) | `editor_mode.cpp` | script |
| 9 | Prove: unità, integrazione, regressioni 2.3–2.7, suite CI e Release pulite | `artifacts/phase-2.8/logs/` | log |
| 10 | Misure: CPU e GPU prima/dopo, 11 scene GPU, più esecuzioni | `artifacts/phase-2.8/bench/` | log |
| 11 | Immagini: 15 viste, 6 misure × 4 scale, schermo intero visibile, F3 | `artifacts/phase-2.8/screens/` | esaminate |
| 12 | Documenti: rapporto A–P, `ROADMAP.md`, `docs/interface.md`, `docs/editor.md` | | |

Fuori fase: selettore delle mappe (decisione nell'audit, §8), HYDE 3.3, fase 2.9.
