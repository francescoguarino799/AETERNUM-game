# Fase 2.11 — piano

Dall'audit ([PHASE_2_11_AUDIT.md](PHASE_2_11_AUDIT.md)).

| # | Passo | File | Verifica |
|---|---|---|---|
| 0 | Binario Release della 2.10 conservato; inventario e cmap dei font | — | log |
| 1 | Atlante: Latin Extended-B, segni combinanti, Latin Extended Additional; composizione lettera + segno; ripiego per i glifi assenti (Source Sans 3 per IM FELL, maiuscoletto compreso) | `src/render/font.*`, `latin_tables.inc`, `src/ui/fonts.cpp`, `src/app/atlas_ui.cpp` | `UiTextVietnamese.*`, `UiText.*`, immagini |
| 2 | GIF → PNG senza perdite nella pipeline araldica; Serbia | `scripts/heraldry/gif_to_png.js`, `build.js`, `review.js` | confronto pixel per pixel, `--offline --check`, gioco |
| 3 | Ricerca mirata per i 19 Stati in guerra senza simbolo; fonti d'epoca riconosciute (stemmari) | `search.js`, `review.js`, `build.js` | `aeternum_heraldry check` |
| 4 | Revisione umana: quattro stati (`pending_review`, `approved`, `rejected`, `needs_research`), registro aggiornabile, fogli di contatto per gruppo, pagina con le righe di decisione | `review_inventory.js`, `contact_sheets.ps1`, `build.js`, `human_review.json` | `HeraldryReview.*`, prova su un campione |
| 5 | Pannello: modello a parti (visibile subito, nascoste distribuite), rotte commerciali riusate, barra senza modello intero | `src/game/state_card.*`, `economy_card.*`, `src/app/{panel_ui,hud_ui}.cpp` | `CardParts.*`, `card check`, `bench` (p50–p99–massimo) |
| 6 | Misure: GPU tre volte, pannello `whole` contro `on` alternati, binario 2.10 | `artifacts/phase-2.11/scripts/bench211.sh` | log |
| 7 | Immagini, regressioni 2.3–2.10 e suite sulla versione finale, documenti | `artifacts/phase-2.11/` | log ed esame |
