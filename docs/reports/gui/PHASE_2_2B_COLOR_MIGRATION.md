# Migrazione dei colori per ruolo (generato da tools/ui_design/legacy_roles.js)

Ogni colore dell'interfaccia nativa (`src/app`, `src/game`) con il **ruolo** che ha dove è usato. Il «token più vicino» della 2.2 è riportato per confronto: quando ha un ruolo diverso, decide il ruolo.

| Decisione | Colori |
|---|---:|
| da decidere: nessun token ha questo ruolo | 7 |
| migrato | 6 |
| resta: colore dei dati | 69 |
| resta: strumento di sviluppo | 23 |
| ruolo diverso dal più vicino: con la sua schermata | 63 |
| stesso ruolo, ΔE ≥ 10: con la sua schermata | 11 |
| **totale** | **179** |

| File | Riga | Tipo | Nome | Colore | Alfa | Ruolo (token) | Più vicino | ΔE | Decisione |
|---|---:|---|---|---|---:|---|---|---:|---|
| `src/app/application.cpp` | 29 | costante locale | kPanel | #14181A | 205 | sviluppo | `surface.sunken` | 5,18 | resta: strumento di sviluppo |
| `src/app/application.cpp` | 30 | costante locale | kText | #ECE6D6 | 255 | sviluppo | `text.primary` | 4,91 | resta: strumento di sviluppo |
| `src/app/application.cpp` | 31 | costante locale | kTextDim | #B0ACA0 | 255 | sviluppo | `text.disabled` | 5,20 | resta: strumento di sviluppo |
| `src/app/application.cpp` | 270 | letterale | — | #14100B | 246 | `surface.primary` | `surface.sunken` | 6,88 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/application.cpp` | 273 | letterale | — | #D6BA78 | 255 | `text.gold` | `status.warning` | 4,69 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/application.cpp` | 274 | letterale | — | #AA9E80 | 255 | `text.secondary` | `accent.gold` | 15,27 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/application.cpp` | 286 | letterale | — | #E08468 | 255 | `status.danger` | `status.danger` | 11,18 | stesso ruolo, ΔE ≥ 10: con la sua schermata |
| `src/app/application.cpp` | 286 | letterale | — | #ECE0C4 | 255 | `text.primary` | `surface.document` | 8,68 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/application.cpp` | 286 | letterale | — | #AA9E80 | 255 | `text.secondary` | `accent.gold` | 15,27 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/application.cpp` | 301 | letterale | — | #120E0A | 230 | `surface.primary` | `surface.sunken` | 7,23 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/application.cpp` | 302 | letterale | — | #C4A058 | 255 | `accent.gold` | `button.gold.hover` | 10,16 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/application.cpp` | 303 | letterale | — | #ECE0C4 | 255 | `text.primary` | `surface.document` | 8,68 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/application.cpp` | 986 | letterale | — | #E2DDCC | 255 | dati | `text.primary` | 7,68 | resta: colore dei dati |
| `src/app/application.cpp` | 1032 | letterale | — | #181410 | 200 | `surface.primary` | `surface.sunken` | 6,52 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/application.cpp` | 1035 | letterale | — | #C8BC9C | 255 | `text.secondary` | `surface.document` | 5,07 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/application.cpp` | 1041 | letterale | — | #14120E | 170 | sviluppo | `surface.sunken` | 5,92 | resta: strumento di sviluppo |
| `src/app/army_ui.cpp` | 20 | costante locale | kGold | #C4A058 | 255 | `accent.gold` | `button.gold.hover` | 10,16 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/army_ui.cpp` | 21 | costante locale | kInkDark | #181410 | 235 | dati | `surface.sunken` | 6,52 | resta: colore dei dati |
| `src/app/army_ui.cpp` | 22 | costante locale | kPanel | #120E0A | 232 | `surface.primary` | `surface.sunken` | 7,23 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/army_ui.cpp` | 23 | costante locale | kText | #ECE0C4 | 255 | `text.primary` | `surface.document` | 8,68 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/army_ui.cpp` | 24 | costante locale | kSoft | #AA9E80 | 255 | `text.secondary` | `accent.gold` | 15,27 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/army_ui.cpp` | 25 | costante locale | kWarn | #E08468 | 255 | `status.danger` | `status.danger` | 11,18 | stesso ruolo, ΔE ≥ 10: con la sua schermata |
| `src/app/army_ui.cpp` | 26 | costante locale | kRoute | #E8C470 | 255 | dati | `status.warning` | 6,25 | resta: colore dei dati |
| `src/app/army_ui.cpp` | 27 | costante locale | kPreview | #96BEE6 | 255 | dati | `status.info` | 12,62 | resta: colore dei dati |
| `src/app/army_ui.cpp` | 28 | costante locale | kBattle | #C82820 | 255 | dati | `document.danger` | 26,63 | resta: colore dei dati |
| `src/app/army_ui.cpp` | 29 | costante locale | kButton | #781E1A | 235 | — | `button.danger` | 4,99 | da decidere: nessun token ha questo ruolo |
| `src/app/army_ui.cpp` | 30 | costante locale | kButtonOff | #463E32 | 235 | `button.disabled` | `document.ink.secondary` | 3,50 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/army_ui.cpp` | 36 | letterale | — | #787878 | 255 | dati | `text.disabled` | 18,98 | resta: colore dei dati |
| `src/app/army_ui.cpp` | 86 | letterale | — | #3C3226 | 230 | dati | `document.ink.secondary` | 8,78 | resta: colore dei dati |
| `src/app/army_ui.cpp` | 220 | letterale | — | #14100C | 110 | dati | `surface.sunken` | 6,93 | resta: colore dei dati |
| `src/app/army_ui.cpp` | 229 | letterale | — | #463422 | 255 | dati | `document.ink.secondary` | 10,09 | resta: colore dei dati |
| `src/app/army_ui.cpp` | 486 | letterale | — | #14100B | 246 | `surface.primary` | `surface.sunken` | 6,88 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/atlas_ui.cpp` | 19 | costante locale | kGold | #C4A058 | 255 | dati | `button.gold.hover` | 10,16 | resta: colore dei dati |
| `src/app/atlas_ui.cpp` | 20 | costante locale | kGoldDim | #967842 | 255 | dati | `button.gold.pressed` | 6,24 | resta: colore dei dati |
| `src/app/atlas_ui.cpp` | 21 | costante locale | kWine | #781E1A | 255 | dati | `button.danger` | 4,99 | resta: colore dei dati |
| `src/app/atlas_ui.cpp` | 22 | costante locale | kHaloLand | #EEE2C2 | 150 | dati | `surface.document` | 8,83 | resta: colore dei dati |
| `src/app/atlas_ui.cpp` | 24 | costante locale | kStateLabel | #281A12 | 235 | dati | `ink.document` | 9,64 | resta: colore dei dati |
| `src/app/atlas_ui.cpp` | 25 | costante locale | kStateLabelHalo | #F4EAD0 | 175 | dati | `text.primary` | 9,29 | resta: colore dei dati |
| `src/app/atlas_ui.cpp` | 27 | costante locale | kRulerLabel | #5C3A28 | 225 | dati | `document.ink.secondary` | 14,84 | resta: colore dei dati |
| `src/app/atlas_ui.cpp` | 30 | costante locale | kEmblemEdge | #281A12 | 200 | dati | `ink.document` | 9,64 | resta: colore dei dati |
| `src/app/atlas_ui.cpp` | 154 | letterale | — | #000000 | 0 | dati | `surface.sunken` | 9,83 | resta: colore dei dati |
| `src/app/atlas_ui.cpp` | 299 | letterale | — | #46341E | 255 | dati | `document.ink.secondary` | 11,62 | resta: colore dei dati |
| `src/app/atlas_ui.cpp` | 299 | letterale | — | #3A2E1E | 255 | dati | `document.ink.secondary` | 11,18 | resta: colore dei dati |
| `src/app/editor_mode.cpp` | 33 | costante locale | kPanel | #14181A | 215 | sviluppo | `surface.sunken` | 5,18 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 34 | costante locale | kText | #ECE6D6 | 255 | sviluppo | `text.primary` | 4,91 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 35 | costante locale | kTextDim | #B0ACA0 | 255 | sviluppo | `text.disabled` | 5,20 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 36 | costante locale | kError | #F07864 | 255 | sviluppo | `status.danger` | 18,05 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 37 | costante locale | kWarning | #F0C86E | 255 | sviluppo | `status.warning` | 9,85 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 38 | costante locale | kOk | #96D28C | 255 | sviluppo | `status.success` | 15,31 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 39 | costante locale | kEdited | #961818 | 255 | sviluppo | `document.danger` | 9,58 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 40 | costante locale | kOthers | #3C3832 | 170 | sviluppo | `document.ink.secondary` | 7,65 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 41 | costante locale | kReference | #844096 | 200 | sviluppo | `button.secondary.hover` | 47,57 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 42 | costante locale | kReferenceHot | #B034C4 | 255 | sviluppo | `button.secondary.hover` | 76,95 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 43 | costante locale | kDrawing | #1E5ABE | 255 | sviluppo | `button.secondary.hover` | 45,64 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 44 | costante locale | kVertex | #FAF8F0 | 255 | sviluppo | `text.primary` | 3,15 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 45 | costante locale | kVertexEdge | #281414 | 255 | sviluppo | `ink.document` | 12,21 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 46 | costante locale | kSelected | #FFD628 | 255 | sviluppo | `status.warning` | 41,60 | resta: strumento di sviluppo |
| `src/app/editor_mode.cpp` | 765 | letterale | — | #0C0E10 | 240 | sviluppo | `surface.sunken` | 7,06 | resta: strumento di sviluppo |
| `src/app/hud_ui.cpp` | 28 | letterale | — | #0A0806 | 200 | — | `surface.sunken` | 8,06 | da decidere: nessun token ha questo ruolo |
| `src/app/hud_ui.cpp` | 272 | letterale | — | #1E170F | 250 | `surface.primary` | `surface.sunken` | 8,46 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/hud_ui.cpp` | 272 | letterale | — | #1E170F | 250 | `surface.primary` | `surface.sunken` | 8,46 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/hud_ui.cpp` | 272 | letterale | — | #100C08 | 250 | `surface.primary` | `surface.sunken` | 7,54 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/hud_ui.cpp` | 273 | letterale | — | #100C08 | 250 | `surface.primary` | `surface.sunken` | 7,54 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/hud_ui.cpp` | 289 | letterale | — | #46341E | 255 | `accent.gold` | `document.ink.secondary` | 11,62 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/hud_ui.cpp` | 409 | letterale | — | #46321C | 120 | — | `document.ink.secondary` | 12,74 | da decidere: nessun token ha questo ruolo |
| `src/app/hud_ui.cpp` | 481 | letterale | — | — | — | `surface.secondary` | — | — | migrato |
| `src/app/hud_ui.cpp` | 488 | letterale | — | #100C08 | 220 | `surface.primary` | `surface.sunken` | 7,54 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/hud_ui.cpp` | 553 | letterale | — | #16110C | 250 | `surface.primary` | `surface.sunken` | 7,14 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/menu_ui.cpp` | 24 | costante locale | kWall | #0D0A08 | 255 | `surface.primary` | `surface.sunken` | 7,84 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/menu_ui.cpp` | 25 | costante locale | kGold | #C6A25C | 255 | `accent.gold` | `button.gold.hover` | 9,33 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/menu_ui.cpp` | 26 | costante locale | kGoldBright | #F0D088 | 255 | `text.gold` | `status.warning` | 6,79 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/menu_ui.cpp` | 27 | costante locale | kGoldDim | #7A6038 | 255 | `accent.gold` | `button.gold.pressed` | 8,40 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/menu_ui.cpp` | 28 | costante locale | kNavy | #111E38 | 238 | `surface.secondary` | `surface.secondary` | 12,29 | stesso ruolo, ΔE ≥ 10: con la sua schermata |
| `src/app/menu_ui.cpp` | 29 | costante locale | kButton | #0C0A09 | 196 | `surface.raised` | `surface.sunken` | 7,79 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/menu_ui.cpp` | 30 | costante locale | kPanel | #0F0C0A | 236 | `surface.primary` | `surface.sunken` | 7,50 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/menu_ui.cpp` | 31 | costante locale | kText | #EAE0C6 | 255 | `text.primary` | `surface.document` | 9,14 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/menu_ui.cpp` | 32 | costante locale | kTextDim | #AC9C7A | 255 | `text.secondary` | `accent.gold` | 12,50 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/menu_ui.cpp` | 33 | costante locale | kWarn | #D67860 | 255 | `status.danger` | `status.danger` | 12,20 | stesso ruolo, ΔE ≥ 10: con la sua schermata |
| `src/app/menu_ui.cpp` | 249 | letterale | — | #4E3A20 | 255 | `accent.gold` | `document.ink.secondary` | 12,43 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/menu_ui.cpp` | 265 | letterale | — | #000000 | 200 | `surface.overlay` | `surface.sunken` | 9,83 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/menu_ui.cpp` | 267 | letterale | — | #BA8E46 | 255 | `text.gold` | `button.gold.hover` | 13,51 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/menu_ui.cpp` | 268 | letterale | — | #281A0C | 220 | `surface.sunken` | `ink.document` | 11,60 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/menu_ui.cpp` | 820 | letterale | — | #000000 | 130 | `surface.overlay` | `surface.sunken` | 9,83 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/miniature_ui.cpp` | 27 | letterale | — | #787878 | 255 | dati | `text.disabled` | 18,98 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 243 | letterale | — | #60AA96 | 255 | dati | `status.success` | 16,21 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 244 | letterale | — | #CE3A2C | 255 | dati | `document.danger` | 24,47 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 270 | letterale | — | #120E0A | 55 | dati | `surface.sunken` | 7,23 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 271 | letterale | — | #120E0A | 45 | dati | `surface.sunken` | 7,23 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 273 | letterale | — | #C82820 | 230 | dati | `document.danger` | 26,63 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 308 | letterale | — | #120E0A | 60 | dati | `surface.sunken` | 7,23 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 311 | letterale | — | #120E0A | 50 | dati | `surface.sunken` | 7,23 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 432 | letterale | — | #28221C | 230 | dati | `ink.document` | 4,18 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 466 | letterale | — | #14100B | 225 | dati | `surface.sunken` | 6,88 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 502 | letterale | — | #14100B | 200 | dati | `surface.sunken` | 6,88 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 503 | letterale | — | #342618 | 255 | dati | `ink.document` | 10,91 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 505 | letterale | — | #CE3024 | 255 | dati | `document.danger` | 27,38 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 516 | letterale | — | #14100B | 200 | dati | `surface.sunken` | 6,88 | resta: colore dei dati |
| `src/app/miniature_ui.cpp` | 567 | letterale | — | #96805C | 120 | dati | `document.rule` | 4,39 | resta: colore dei dati |
| `src/app/panel_ui.cpp` | 466 | letterale | — | #C4B898 | 255 | — | `surface.document` | 6,49 | da decidere: nessun token ha questo ruolo |
| `src/app/panel_ui.cpp` | 470 | letterale | — | #F4E8CC | 255 | `text.primary` | `text.primary` | 10,62 | stesso ruolo, ΔE ≥ 10: con la sua schermata |
| `src/app/panel_ui.cpp` | 470 | letterale | — | #6E604C | 255 | `document.ink.secondary` | `document.ink.secondary` | 12,48 | stesso ruolo, ΔE ≥ 10: con la sua schermata |
| `src/app/politics_ui.cpp` | 24 | costante locale | kPanel | #14181A | 205 | `surface.primary` | `surface.sunken` | 5,18 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/politics_ui.cpp` | 25 | costante locale | kText | — | — | `text.primary` | — | — | migrato |
| `src/app/politics_ui.cpp` | 26 | costante locale | kTextDim | #B0ACA0 | 255 | `text.secondary` | `text.disabled` | 5,20 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/politics_ui.cpp` | 27 | costante locale | kCapital | #241A12 | 235 | dati | `ink.document` | 8,41 | resta: colore dei dati |
| `src/app/politics_ui.cpp` | 28 | costante locale | kCapitalRim | #F0E4C4 | 230 | dati | `surface.document` | 9,52 | resta: colore dei dati |
| `src/app/politics_ui.cpp` | 29 | costante locale | kCapitalLost | #962820 | 235 | dati | `document.danger` | 4,18 | resta: colore dei dati |
| `src/app/politics_ui.cpp` | 117 | letterale | — | #3C345A | 255 | dati | `button.secondary.hover` | 14,93 | resta: colore dei dati |
| `src/app/politics_ui.cpp` | 121 | letterale | — | #3C3226 | 230 | dati | `document.ink.secondary` | 8,78 | resta: colore dei dati |
| `src/app/politics_ui.cpp` | 122 | letterale | — | #78688C | 255 | dati | `button.secondary.hover` | 22,52 | resta: colore dei dati |
| `src/app/politics_ui.cpp` | 178 | letterale | — | #EEE2C2 | 170 | dati | `surface.document` | 8,83 | resta: colore dei dati |
| `src/app/sea_ui.cpp` | 17 | costante locale | kLinkOpen | #96C4CC | 70 | dati | `status.info` | 5,79 | resta: colore dei dati |
| `src/app/sea_ui.cpp` | 18 | costante locale | kLinkNarrow | #BCD2C8 | 120 | dati | `text.secondary` | 10,19 | resta: colore dei dati |
| `src/app/sea_ui.cpp` | 19 | costante locale | kLinkStrait | #D6B260 | 200 | dati | `status.warning` | 6,72 | resta: colore dei dati |
| `src/app/sea_ui.cpp` | 20 | costante locale | kLinkSelected | #F6E8C4 | 235 | dati | `surface.document` | 10,93 | resta: colore dei dati |
| `src/app/sea_ui.cpp` | 21 | costante locale | kStraitMark | #DEBA68 | 245 | dati | `status.warning` | 5,23 | resta: colore dei dati |
| `src/app/sea_ui.cpp` | 22 | costante locale | kStraitRim | #1E1812 | 220 | dati | `surface.sunken` | 7,74 | resta: colore dei dati |
| `src/app/sea_ui.cpp` | 23 | costante locale | kStraitText | #EEDCAC | 235 | dati | `surface.document` | 10,10 | resta: colore dei dati |
| `src/app/sea_ui.cpp` | 24 | costante locale | kCoastLink | #ECD6A0 | 170 | dati | `text.gold` | 9,24 | resta: colore dei dati |
| `src/app/sea_ui.cpp` | 26 | costante locale | kPanel | #14181A | 205 | sviluppo | `surface.sunken` | 5,18 | resta: strumento di sviluppo |
| `src/app/sea_ui.cpp` | 27 | costante locale | kText | #ECE6D6 | 255 | sviluppo | `text.primary` | 4,91 | resta: strumento di sviluppo |
| `src/app/sea_ui.cpp` | 28 | costante locale | kTextDim | #B0ACA0 | 255 | sviluppo | `text.disabled` | 5,20 | resta: strumento di sviluppo |
| `src/app/sea_ui.cpp` | 90 | letterale | — | #AA9678 | 220 | dati | `accent.gold` | 12,70 | resta: colore dei dati |
| `src/app/sea_ui.cpp` | 90 | letterale | — | #DCE6E2 | 200 | dati | `text.primary` | 6,60 | resta: colore dei dati |
| `src/app/sea_ui.cpp` | 133 | letterale | — | #141E22 | 170 | sviluppo | `surface.sunken` | 6,34 | resta: strumento di sviluppo |
| `src/app/start_ui.cpp` | 20 | costante locale | kPanel | #100D0A | 236 | `surface.primary` | `surface.sunken` | 7,22 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/start_ui.cpp` | 21 | costante locale | kPanelSoft | #18130E | 226 | `surface.raised` | `surface.sunken` | 7,01 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/start_ui.cpp` | 22 | costante locale | kRule | #7A5C32 | 255 | `line.subtle` | `button.gold.pressed` | 9,98 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/start_ui.cpp` | 23 | costante locale | kGoldS | #C4A058 | 255 | `accent.gold` | `button.gold.hover` | 10,16 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/start_ui.cpp` | 24 | costante locale | kGoldBright | #E2C480 | 255 | `text.gold` | `status.warning` | 3,99 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/start_ui.cpp` | 25 | costante locale | kInk | #ECE0C4 | 255 | `text.primary` | `surface.document` | 8,68 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/start_ui.cpp` | 26 | costante locale | kInkDim | #AA9E80 | 255 | `text.secondary` | `accent.gold` | 15,27 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/start_ui.cpp` | 27 | costante locale | kInkFaint | #766C58 | 255 | `text.disabled` | `document.rule` | 12,20 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/start_ui.cpp` | 28 | costante locale | kWarnS | #E08468 | 255 | `status.danger` | `status.danger` | 11,18 | stesso ruolo, ΔE ≥ 10: con la sua schermata |
| `src/app/start_ui.cpp` | 29 | costante locale | kSelected | #3A2C1A | 240 | `surface.secondary` | `document.ink.secondary` | 12,65 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/start_ui.cpp` | 30 | costante locale | kButtonS | #221B13 | 245 | `surface.raised` | `ink.document` | 7,54 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/start_ui.cpp` | 31 | costante locale | kPlay | #7A201A | 250 | `button.gold` | `button.danger` | 4,93 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/start_ui.cpp` | 575 | letterale | — | #0C0A08 | 240 | `surface.primary` | `surface.sunken` | 7,68 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/style.hpp` | 17 | style.hpp | kGround | #14100B | 246 | `surface.primary` | `surface.sunken` | 6,88 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/style.hpp` | 18 | style.hpp | kGroundSoft | #221B12 | 240 | `surface.raised` | `ink.document` | 7,93 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/style.hpp` | 19 | style.hpp | kBronze | #46321C | 255 | — | `document.ink.secondary` | 12,74 | da decidere: nessun token ha questo ruolo |
| `src/app/style.hpp` | 20 | style.hpp | kGold | #C6A25C | 255 | `accent.gold` | `button.gold.hover` | 9,33 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/style.hpp` | 21 | style.hpp | kGoldBright | #EECE86 | 255 | `text.gold` | `status.warning` | 6,09 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/style.hpp` | 22 | style.hpp | kGoldDim | #7C6038 | 255 | `accent.gold` | `button.gold.pressed` | 8,37 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/style.hpp` | 23 | style.hpp | kParchment | — | — | `surface.document` | — | — | migrato |
| `src/app/style.hpp` | 24 | style.hpp | kParchmentDeep | #DCCAA2 | 255 | — | `surface.document` | 3,91 | da decidere: nessun token ha questo ruolo |
| `src/app/style.hpp` | 25 | style.hpp | kInk | — | — | `ink.document` | — | — | migrato |
| `src/app/style.hpp` | 26 | style.hpp | kInkSoft | #624C34 | 255 | `document.ink.secondary` | `document.ink.secondary` | 11,09 | stesso ruolo, ΔE ≥ 10: con la sua schermata |
| `src/app/style.hpp` | 27 | style.hpp | kRuleInk | #785C3C | 170 | `document.rule` | `document.rule` | 10,70 | stesso ruolo, ΔE ≥ 10: con la sua schermata |
| `src/app/style.hpp` | 28 | style.hpp | kWine | #7A201A | 255 | — | `button.danger` | 4,93 | da decidere: nessun token ha questo ruolo |
| `src/app/style.hpp` | 29 | style.hpp | kText | #ECE0C4 | 255 | `text.primary` | `surface.document` | 8,68 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/style.hpp` | 30 | style.hpp | kTextDim | #B0A07E | 255 | `text.secondary` | `button.gold.hover` | 12,70 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/style.hpp` | 31 | style.hpp | kGood | #8ABA68 | 255 | `status.success` | `status.success` | 21,77 | stesso ruolo, ΔE ≥ 10: con la sua schermata |
| `src/app/style.hpp` | 32 | style.hpp | kBad | #DE765E | 255 | `status.danger` | `status.danger` | 14,77 | stesso ruolo, ΔE ≥ 10: con la sua schermata |
| `src/app/style.hpp` | 33 | style.hpp | kGoodInk | — | — | `document.success` | — | — | migrato |
| `src/app/style.hpp` | 34 | style.hpp | kBadInk | — | — | `document.danger` | — | — | migrato |
| `src/app/thematic_ui.cpp` | 22 | costante locale | kLegendPanel | #14110D | 228 | `surface.primary` | `surface.sunken` | 6,43 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/thematic_ui.cpp` | 116 | letterale | — | #000000 | 0 | dati | `surface.sunken` | 9,83 | resta: colore dei dati |
| `src/app/thematic_ui.cpp` | 162 | letterale | — | #968A6E | 255 | `text.secondary` | `document.rule` | 10,41 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/thematic_ui.cpp` | 191 | letterale | — | #1A150F | 235 | `surface.primary` | `surface.sunken` | 7,00 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/war_ui.cpp` | 20 | costante locale | kInkDark | #181410 | 235 | dati | `surface.sunken` | 6,52 | resta: colore dei dati |
| `src/app/war_ui.cpp` | 21 | costante locale | kMuted | #968C76 | 255 | `text.secondary` | `document.rule` | 13,49 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/war_ui.cpp` | 25 | letterale | — | #787878 | 255 | dati | `text.disabled` | 18,98 | resta: colore dei dati |
| `src/app/war_ui.cpp` | 113 | letterale | — | #463E32 | 255 | dati | `document.ink.secondary` | 3,50 | resta: colore dei dati |
| `src/app/war_ui.cpp` | 227 | letterale | — | #3C3226 | 255 | dati | `document.ink.secondary` | 8,78 | resta: colore dei dati |
| `src/app/war_ui.cpp` | 241 | letterale | — | #14100B | 246 | `surface.primary` | `surface.sunken` | 6,88 | ruolo diverso dal più vicino: con la sua schermata |
| `src/app/war_ui.cpp` | 277 | letterale | — | #14100B | 246 | `surface.primary` | `surface.sunken` | 6,88 | ruolo diverso dal più vicino: con la sua schermata |
| `src/game/map_query.cpp` | 111 | letterale | — | #000000 | 0 | dati | `surface.sunken` | 9,83 | resta: colore dei dati |
| `src/game/map_query.cpp` | 144 | letterale | — | #F0C496 | 255 | dati | `text.gold` | 9,32 | resta: colore dei dati |
| `src/game/map_query.cpp` | 144 | letterale | — | #DE8A40 | 255 | dati | `status.warning` | 28,20 | resta: colore dei dati |
| `src/game/map_query.cpp` | 145 | letterale | — | #B0D6A0 | 255 | dati | `status.success` | 10,59 | resta: colore dei dati |
| `src/game/map_query.cpp` | 145 | letterale | — | #609854 | 255 | dati | `document.success` | 23,14 | resta: colore dei dati |
| `src/game/map_query.cpp` | 146 | letterale | — | #ECA89C | 255 | dati | `status.danger` | 12,01 | resta: colore dei dati |
| `src/game/map_query.cpp` | 146 | letterale | — | #C85442 | 255 | dati | `button.danger.hover` | 17,13 | resta: colore dei dati |
| `src/game/map_query.cpp` | 147 | letterale | — | #969696 | 255 | dati | `text.disabled` | 7,99 | resta: colore dei dati |
| `src/game/map_query.cpp` | 148 | letterale | — | #F5E28C | 255 | dati | `status.warning` | 14,67 | resta: colore dei dati |
| `src/game/map_query.cpp` | 148 | letterale | — | #D6B23C | 255 | dati | `status.warning` | 21,74 | resta: colore dei dati |
| `src/game/seas.cpp` | 53 | letterale | — | #E6DCC2 | 255 | dati | `surface.document` | 7,91 | resta: colore dei dati |
| `src/game/seas.cpp` | 55 | letterale | — | #CCB68C | 255 | dati | `text.gold` | 6,86 | resta: colore dei dati |
