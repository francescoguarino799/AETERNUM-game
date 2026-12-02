# Fase 2.10 — piano

Dall'audit ([PHASE_2_10_AUDIT.md](PHASE_2_10_AUDIT.md)).

| # | Passo | File | Verifica |
|---|---|---|---|
| 0 | Misure «prima»: binario della 2.9 conservato, scheda Guerra dell'Impero ottomano | `artifacts/phase-2.10/bench/war_before_*` | log |
| 1 | `FontAtlas::ellipsize` in un passaggio (stesso risultato) | `src/render/font.cpp` | `UiText.EllipsizeInOnePass…`, misure |
| 2 | Profilazione del modello della scheda Guerra per sezione (diagnostica) | `src/game/war_card.*`, `economy_card.cpp`, `editor_mode.cpp` | `bench … war tab model parts` |
| 3 | Nomi delle province nei testi letti dal giocatore (`game::PlaceNames`), log e casella invariati | `src/game/place_names.*`, `hud_ui.cpp`, `left_panels.cpp`, `panel_ui.cpp` | `PlaceNames.*`, immagini |
| 4 | Assedio senza sottotitolo ripetuto; titoli, sottotitoli e intestazioni della colonna a capo | `src/app/left_panels.cpp` | immagini a 4 misure |
| 5 | Araldica: ricerca Commons per i 142 Stati mai cercati; revisione con le regole esistenti; autori dei file «own work»; inventario di revisione A–D; file delle decisioni umane; pagina di revisione | `scripts/heraldry/*`, `data/heraldry/*` | `HeraldryReview.*`, `aeternum_heraldry check`, `build.js --offline --check` |
| 6 | Misure dopo, scene GPU, script per altro hardware | `artifacts/phase-2.10/bench/` | log |
| 7 | Immagini, suite, regressioni 2.3–2.9, documenti | `artifacts/phase-2.10/` | log ed esame |
