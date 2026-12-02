# Mappatura dei colori esistenti sui token (generato da tools/ui_design/check_tokens.js)

Costanti in style.hpp: 18; costanti locali: 78; letterali in linea: 83. ΔE: distanza CIE76 dal token più vicino (sotto 10: stesso ruolo visivo; oltre 25: colore senza equivalente, da decidere nella migrazione: token nuovo o colore dei dati della mappa).

| File | Riga | Tipo | Nome | Colore | Alfa | Token più vicino | ΔE |
|---|---:|---|---|---|---:|---|---:|
| `src/app/application.cpp` | 29 | costante locale | kPanel | #14181A | 205 | `surface.sunken` | 5,18 |
| `src/app/application.cpp` | 30 | costante locale | kText | #ECE6D6 | 255 | `text.primary` | 4,91 |
| `src/app/application.cpp` | 31 | costante locale | kTextDim | #B0ACA0 | 255 | `text.disabled` | 5,20 |
| `src/app/application.cpp` | 268 | letterale | — | #14100B | 246 | `surface.sunken` | 6,88 |
| `src/app/application.cpp` | 270 | letterale | — | #D6BA78 | 255 | `status.warning` | 4,69 |
| `src/app/application.cpp` | 271 | letterale | — | #AA9E80 | 255 | `accent.gold` | 15,27 |
| `src/app/application.cpp` | 283 | letterale | — | #E08468 | 255 | `status.danger` | 11,18 |
| `src/app/application.cpp` | 283 | letterale | — | #ECE0C4 | 255 | `surface.document` | 8,68 |
| `src/app/application.cpp` | 283 | letterale | — | #AA9E80 | 255 | `accent.gold` | 15,27 |
| `src/app/application.cpp` | 298 | letterale | — | #120E0A | 230 | `surface.sunken` | 7,23 |
| `src/app/application.cpp` | 299 | letterale | — | #C4A058 | 255 | `button.gold.hover` | 10,16 |
| `src/app/application.cpp` | 300 | letterale | — | #ECE0C4 | 255 | `surface.document` | 8,68 |
| `src/app/application.cpp` | 963 | letterale | — | #E2DDCC | 255 | `text.primary` | 7,68 |
| `src/app/application.cpp` | 1008 | letterale | — | #181410 | 200 | `surface.sunken` | 6,52 |
| `src/app/application.cpp` | 1010 | letterale | — | #C8BC9C | 255 | `surface.document` | 5,07 |
| `src/app/application.cpp` | 1016 | letterale | — | #14120E | 170 | `surface.sunken` | 5,92 |
| `src/app/army_ui.cpp` | 20 | costante locale | kGold | #C4A058 | 255 | `button.gold.hover` | 10,16 |
| `src/app/army_ui.cpp` | 21 | costante locale | kInkDark | #181410 | 235 | `surface.sunken` | 6,52 |
| `src/app/army_ui.cpp` | 22 | costante locale | kPanel | #120E0A | 232 | `surface.sunken` | 7,23 |
| `src/app/army_ui.cpp` | 23 | costante locale | kText | #ECE0C4 | 255 | `surface.document` | 8,68 |
| `src/app/army_ui.cpp` | 24 | costante locale | kSoft | #AA9E80 | 255 | `accent.gold` | 15,27 |
| `src/app/army_ui.cpp` | 25 | costante locale | kWarn | #E08468 | 255 | `status.danger` | 11,18 |
| `src/app/army_ui.cpp` | 26 | costante locale | kRoute | #E8C470 | 255 | `status.warning` | 6,25 |
| `src/app/army_ui.cpp` | 27 | costante locale | kPreview | #96BEE6 | 255 | `status.info` | 12,62 |
| `src/app/army_ui.cpp` | 28 | costante locale | kBattle | #C82820 | 255 | `document.danger` | 26,63 |
| `src/app/army_ui.cpp` | 29 | costante locale | kButton | #781E1A | 235 | `button.danger` | 4,99 |
| `src/app/army_ui.cpp` | 30 | costante locale | kButtonOff | #463E32 | 235 | `document.ink.secondary` | 3,50 |
| `src/app/army_ui.cpp` | 36 | letterale | — | #787878 | 255 | `text.disabled` | 18,98 |
| `src/app/army_ui.cpp` | 86 | letterale | — | #3C3226 | 230 | `document.ink.secondary` | 8,78 |
| `src/app/army_ui.cpp` | 220 | letterale | — | #14100C | 110 | `surface.sunken` | 6,93 |
| `src/app/army_ui.cpp` | 229 | letterale | — | #463422 | 255 | `document.ink.secondary` | 10,09 |
| `src/app/army_ui.cpp` | 486 | letterale | — | #14100B | 246 | `surface.sunken` | 6,88 |
| `src/app/atlas_ui.cpp` | 19 | costante locale | kGold | #C4A058 | 255 | `button.gold.hover` | 10,16 |
| `src/app/atlas_ui.cpp` | 20 | costante locale | kGoldDim | #967842 | 255 | `button.gold.pressed` | 6,24 |
| `src/app/atlas_ui.cpp` | 21 | costante locale | kWine | #781E1A | 255 | `button.danger` | 4,99 |
| `src/app/atlas_ui.cpp` | 22 | costante locale | kHaloLand | #EEE2C2 | 150 | `surface.document` | 8,83 |
| `src/app/atlas_ui.cpp` | 24 | costante locale | kStateLabel | #281A12 | 235 | `ink.document` | 9,64 |
| `src/app/atlas_ui.cpp` | 25 | costante locale | kStateLabelHalo | #F4EAD0 | 175 | `text.primary` | 9,29 |
| `src/app/atlas_ui.cpp` | 27 | costante locale | kRulerLabel | #5C3A28 | 225 | `document.ink.secondary` | 14,84 |
| `src/app/atlas_ui.cpp` | 30 | costante locale | kEmblemEdge | #281A12 | 200 | `ink.document` | 9,64 |
| `src/app/atlas_ui.cpp` | 154 | letterale | — | #000000 | 0 | `surface.sunken` | 9,83 |
| `src/app/atlas_ui.cpp` | 299 | letterale | — | #46341E | 255 | `document.ink.secondary` | 11,62 |
| `src/app/atlas_ui.cpp` | 299 | letterale | — | #3A2E1E | 255 | `document.ink.secondary` | 11,18 |
| `src/app/editor_mode.cpp` | 32 | costante locale | kPanel | #14181A | 215 | `surface.sunken` | 5,18 |
| `src/app/editor_mode.cpp` | 33 | costante locale | kText | #ECE6D6 | 255 | `text.primary` | 4,91 |
| `src/app/editor_mode.cpp` | 34 | costante locale | kTextDim | #B0ACA0 | 255 | `text.disabled` | 5,20 |
| `src/app/editor_mode.cpp` | 35 | costante locale | kError | #F07864 | 255 | `status.danger` | 18,05 |
| `src/app/editor_mode.cpp` | 36 | costante locale | kWarning | #F0C86E | 255 | `status.warning` | 9,85 |
| `src/app/editor_mode.cpp` | 37 | costante locale | kOk | #96D28C | 255 | `status.success` | 15,31 |
| `src/app/editor_mode.cpp` | 38 | costante locale | kEdited | #961818 | 255 | `document.danger` | 9,58 |
| `src/app/editor_mode.cpp` | 39 | costante locale | kOthers | #3C3832 | 170 | `document.ink.secondary` | 7,65 |
| `src/app/editor_mode.cpp` | 40 | costante locale | kReference | #844096 | 200 | `button.secondary.hover` | 47,57 |
| `src/app/editor_mode.cpp` | 41 | costante locale | kReferenceHot | #B034C4 | 255 | `button.secondary.hover` | 76,95 |
| `src/app/editor_mode.cpp` | 42 | costante locale | kDrawing | #1E5ABE | 255 | `button.secondary.hover` | 45,64 |
| `src/app/editor_mode.cpp` | 43 | costante locale | kVertex | #FAF8F0 | 255 | `text.primary` | 3,15 |
| `src/app/editor_mode.cpp` | 44 | costante locale | kVertexEdge | #281414 | 255 | `ink.document` | 12,21 |
| `src/app/editor_mode.cpp` | 45 | costante locale | kSelected | #FFD628 | 255 | `status.warning` | 41,60 |
| `src/app/editor_mode.cpp` | 764 | letterale | — | #0C0E10 | 240 | `surface.sunken` | 7,06 |
| `src/app/hud_ui.cpp` | 28 | letterale | — | #0A0806 | 200 | `surface.sunken` | 8,06 |
| `src/app/hud_ui.cpp` | 265 | letterale | — | #1E170F | 250 | `surface.sunken` | 8,46 |
| `src/app/hud_ui.cpp` | 265 | letterale | — | #1E170F | 250 | `surface.sunken` | 8,46 |
| `src/app/hud_ui.cpp` | 265 | letterale | — | #100C08 | 250 | `surface.sunken` | 7,54 |
| `src/app/hud_ui.cpp` | 266 | letterale | — | #100C08 | 250 | `surface.sunken` | 7,54 |
| `src/app/hud_ui.cpp` | 282 | letterale | — | #46341E | 255 | `document.ink.secondary` | 11,62 |
| `src/app/hud_ui.cpp` | 402 | letterale | — | #46321C | 120 | `document.ink.secondary` | 12,74 |
| `src/app/hud_ui.cpp` | 474 | letterale | — | #18283C | 255 | `surface.secondary` | 6,46 |
| `src/app/hud_ui.cpp` | 481 | letterale | — | #100C08 | 220 | `surface.sunken` | 7,54 |
| `src/app/hud_ui.cpp` | 546 | letterale | — | #16110C | 250 | `surface.sunken` | 7,14 |
| `src/app/menu_ui.cpp` | 24 | costante locale | kWall | #0D0A08 | 255 | `surface.sunken` | 7,84 |
| `src/app/menu_ui.cpp` | 25 | costante locale | kGold | #C6A25C | 255 | `button.gold.hover` | 9,33 |
| `src/app/menu_ui.cpp` | 26 | costante locale | kGoldBright | #F0D088 | 255 | `status.warning` | 6,79 |
| `src/app/menu_ui.cpp` | 27 | costante locale | kGoldDim | #7A6038 | 255 | `button.gold.pressed` | 8,40 |
| `src/app/menu_ui.cpp` | 28 | costante locale | kNavy | #111E38 | 238 | `surface.secondary` | 12,29 |
| `src/app/menu_ui.cpp` | 29 | costante locale | kButton | #0C0A09 | 196 | `surface.sunken` | 7,79 |
| `src/app/menu_ui.cpp` | 30 | costante locale | kPanel | #0F0C0A | 236 | `surface.sunken` | 7,50 |
| `src/app/menu_ui.cpp` | 31 | costante locale | kText | #EAE0C6 | 255 | `surface.document` | 9,14 |
| `src/app/menu_ui.cpp` | 32 | costante locale | kTextDim | #AC9C7A | 255 | `accent.gold` | 12,50 |
| `src/app/menu_ui.cpp` | 33 | costante locale | kWarn | #D67860 | 255 | `status.danger` | 12,20 |
| `src/app/menu_ui.cpp` | 249 | letterale | — | #4E3A20 | 255 | `document.ink.secondary` | 12,43 |
| `src/app/menu_ui.cpp` | 265 | letterale | — | #000000 | 200 | `surface.sunken` | 9,83 |
| `src/app/menu_ui.cpp` | 267 | letterale | — | #BA8E46 | 255 | `button.gold.hover` | 13,51 |
| `src/app/menu_ui.cpp` | 268 | letterale | — | #281A0C | 220 | `ink.document` | 11,60 |
| `src/app/menu_ui.cpp` | 820 | letterale | — | #000000 | 130 | `surface.sunken` | 9,83 |
| `src/app/miniature_ui.cpp` | 27 | letterale | — | #787878 | 255 | `text.disabled` | 18,98 |
| `src/app/miniature_ui.cpp` | 243 | letterale | — | #60AA96 | 255 | `status.success` | 16,21 |
| `src/app/miniature_ui.cpp` | 244 | letterale | — | #CE3A2C | 255 | `document.danger` | 24,47 |
| `src/app/miniature_ui.cpp` | 270 | letterale | — | #120E0A | 55 | `surface.sunken` | 7,23 |
| `src/app/miniature_ui.cpp` | 271 | letterale | — | #120E0A | 45 | `surface.sunken` | 7,23 |
| `src/app/miniature_ui.cpp` | 273 | letterale | — | #C82820 | 230 | `document.danger` | 26,63 |
| `src/app/miniature_ui.cpp` | 308 | letterale | — | #120E0A | 60 | `surface.sunken` | 7,23 |
| `src/app/miniature_ui.cpp` | 311 | letterale | — | #120E0A | 50 | `surface.sunken` | 7,23 |
| `src/app/miniature_ui.cpp` | 432 | letterale | — | #28221C | 230 | `ink.document` | 4,18 |
| `src/app/miniature_ui.cpp` | 466 | letterale | — | #14100B | 225 | `surface.sunken` | 6,88 |
| `src/app/miniature_ui.cpp` | 502 | letterale | — | #14100B | 200 | `surface.sunken` | 6,88 |
| `src/app/miniature_ui.cpp` | 503 | letterale | — | #342618 | 255 | `ink.document` | 10,91 |
| `src/app/miniature_ui.cpp` | 505 | letterale | — | #CE3024 | 255 | `document.danger` | 27,38 |
| `src/app/miniature_ui.cpp` | 516 | letterale | — | #14100B | 200 | `surface.sunken` | 6,88 |
| `src/app/miniature_ui.cpp` | 567 | letterale | — | #96805C | 120 | `document.rule` | 4,39 |
| `src/app/panel_ui.cpp` | 457 | letterale | — | #C4B898 | 255 | `surface.document` | 6,49 |
| `src/app/panel_ui.cpp` | 461 | letterale | — | #F4E8CC | 255 | `text.primary` | 10,62 |
| `src/app/panel_ui.cpp` | 461 | letterale | — | #6E604C | 255 | `document.ink.secondary` | 12,48 |
| `src/app/politics_ui.cpp` | 23 | costante locale | kPanel | #14181A | 205 | `surface.sunken` | 5,18 |
| `src/app/politics_ui.cpp` | 24 | costante locale | kText | #ECE6D6 | 255 | `text.primary` | 4,91 |
| `src/app/politics_ui.cpp` | 25 | costante locale | kTextDim | #B0ACA0 | 255 | `text.disabled` | 5,20 |
| `src/app/politics_ui.cpp` | 26 | costante locale | kCapital | #241A12 | 235 | `ink.document` | 8,41 |
| `src/app/politics_ui.cpp` | 27 | costante locale | kCapitalRim | #F0E4C4 | 230 | `surface.document` | 9,52 |
| `src/app/politics_ui.cpp` | 28 | costante locale | kCapitalLost | #962820 | 235 | `document.danger` | 4,18 |
| `src/app/politics_ui.cpp` | 116 | letterale | — | #3C345A | 255 | `button.secondary.hover` | 14,93 |
| `src/app/politics_ui.cpp` | 120 | letterale | — | #3C3226 | 230 | `document.ink.secondary` | 8,78 |
| `src/app/politics_ui.cpp` | 121 | letterale | — | #78688C | 255 | `button.secondary.hover` | 22,52 |
| `src/app/politics_ui.cpp` | 176 | letterale | — | #EEE2C2 | 170 | `surface.document` | 8,83 |
| `src/app/sea_ui.cpp` | 17 | costante locale | kLinkOpen | #96C4CC | 70 | `status.info` | 5,79 |
| `src/app/sea_ui.cpp` | 18 | costante locale | kLinkNarrow | #BCD2C8 | 120 | `text.secondary` | 10,19 |
| `src/app/sea_ui.cpp` | 19 | costante locale | kLinkStrait | #D6B260 | 200 | `status.warning` | 6,72 |
| `src/app/sea_ui.cpp` | 20 | costante locale | kLinkSelected | #F6E8C4 | 235 | `surface.document` | 10,93 |
| `src/app/sea_ui.cpp` | 21 | costante locale | kStraitMark | #DEBA68 | 245 | `status.warning` | 5,23 |
| `src/app/sea_ui.cpp` | 22 | costante locale | kStraitRim | #1E1812 | 220 | `surface.sunken` | 7,74 |
| `src/app/sea_ui.cpp` | 23 | costante locale | kStraitText | #EEDCAC | 235 | `surface.document` | 10,10 |
| `src/app/sea_ui.cpp` | 24 | costante locale | kCoastLink | #ECD6A0 | 170 | `text.gold` | 9,24 |
| `src/app/sea_ui.cpp` | 26 | costante locale | kPanel | #14181A | 205 | `surface.sunken` | 5,18 |
| `src/app/sea_ui.cpp` | 27 | costante locale | kText | #ECE6D6 | 255 | `text.primary` | 4,91 |
| `src/app/sea_ui.cpp` | 28 | costante locale | kTextDim | #B0ACA0 | 255 | `text.disabled` | 5,20 |
| `src/app/sea_ui.cpp` | 90 | letterale | — | #AA9678 | 220 | `accent.gold` | 12,70 |
| `src/app/sea_ui.cpp` | 90 | letterale | — | #DCE6E2 | 200 | `text.primary` | 6,60 |
| `src/app/sea_ui.cpp` | 133 | letterale | — | #141E22 | 170 | `surface.sunken` | 6,34 |
| `src/app/start_ui.cpp` | 20 | costante locale | kPanel | #100D0A | 236 | `surface.sunken` | 7,22 |
| `src/app/start_ui.cpp` | 21 | costante locale | kPanelSoft | #18130E | 226 | `surface.sunken` | 7,01 |
| `src/app/start_ui.cpp` | 22 | costante locale | kRule | #7A5C32 | 255 | `button.gold.pressed` | 9,98 |
| `src/app/start_ui.cpp` | 23 | costante locale | kGoldS | #C4A058 | 255 | `button.gold.hover` | 10,16 |
| `src/app/start_ui.cpp` | 24 | costante locale | kGoldBright | #E2C480 | 255 | `status.warning` | 3,99 |
| `src/app/start_ui.cpp` | 25 | costante locale | kInk | #ECE0C4 | 255 | `surface.document` | 8,68 |
| `src/app/start_ui.cpp` | 26 | costante locale | kInkDim | #AA9E80 | 255 | `accent.gold` | 15,27 |
| `src/app/start_ui.cpp` | 27 | costante locale | kInkFaint | #766C58 | 255 | `document.rule` | 12,20 |
| `src/app/start_ui.cpp` | 28 | costante locale | kWarnS | #E08468 | 255 | `status.danger` | 11,18 |
| `src/app/start_ui.cpp` | 29 | costante locale | kSelected | #3A2C1A | 240 | `document.ink.secondary` | 12,65 |
| `src/app/start_ui.cpp` | 30 | costante locale | kButtonS | #221B13 | 245 | `ink.document` | 7,54 |
| `src/app/start_ui.cpp` | 31 | costante locale | kPlay | #7A201A | 250 | `button.danger` | 4,93 |
| `src/app/start_ui.cpp` | 575 | letterale | — | #0C0A08 | 240 | `surface.sunken` | 7,68 |
| `src/app/style.hpp` | 11 | style.hpp | kGround | #14100B | 246 | `surface.sunken` | 6,88 |
| `src/app/style.hpp` | 12 | style.hpp | kGroundSoft | #221B12 | 240 | `ink.document` | 7,93 |
| `src/app/style.hpp` | 13 | style.hpp | kBronze | #46321C | 255 | `document.ink.secondary` | 12,74 |
| `src/app/style.hpp` | 14 | style.hpp | kGold | #C6A25C | 255 | `button.gold.hover` | 9,33 |
| `src/app/style.hpp` | 15 | style.hpp | kGoldBright | #EECE86 | 255 | `status.warning` | 6,09 |
| `src/app/style.hpp` | 16 | style.hpp | kGoldDim | #7C6038 | 255 | `button.gold.pressed` | 8,37 |
| `src/app/style.hpp` | 17 | style.hpp | kParchment | #EADCBA | 252 | `surface.document` | 6,70 |
| `src/app/style.hpp` | 18 | style.hpp | kParchmentDeep | #DCCAA2 | 255 | `surface.document` | 3,91 |
| `src/app/style.hpp` | 19 | style.hpp | kInk | #2C2016 | 255 | `ink.document` | 8,56 |
| `src/app/style.hpp` | 20 | style.hpp | kInkSoft | #624C34 | 255 | `document.ink.secondary` | 11,09 |
| `src/app/style.hpp` | 21 | style.hpp | kRuleInk | #785C3C | 170 | `document.rule` | 10,70 |
| `src/app/style.hpp` | 22 | style.hpp | kWine | #7A201A | 255 | `button.danger` | 4,93 |
| `src/app/style.hpp` | 23 | style.hpp | kText | #ECE0C4 | 255 | `surface.document` | 8,68 |
| `src/app/style.hpp` | 24 | style.hpp | kTextDim | #B0A07E | 255 | `button.gold.hover` | 12,70 |
| `src/app/style.hpp` | 25 | style.hpp | kGood | #8ABA68 | 255 | `status.success` | 21,77 |
| `src/app/style.hpp` | 26 | style.hpp | kBad | #DE765E | 255 | `status.danger` | 14,77 |
| `src/app/style.hpp` | 27 | style.hpp | kGoodInk | #346828 | 255 | `document.success` | 7,33 |
| `src/app/style.hpp` | 28 | style.hpp | kBadInk | #96281E | 255 | `document.danger` | 4,72 |
| `src/app/thematic_ui.cpp` | 22 | costante locale | kLegendPanel | #14110D | 228 | `surface.sunken` | 6,43 |
| `src/app/thematic_ui.cpp` | 116 | letterale | — | #000000 | 0 | `surface.sunken` | 9,83 |
| `src/app/thematic_ui.cpp` | 162 | letterale | — | #968A6E | 255 | `document.rule` | 10,41 |
| `src/app/thematic_ui.cpp` | 191 | letterale | — | #1A150F | 235 | `surface.sunken` | 7,00 |
| `src/app/war_ui.cpp` | 20 | costante locale | kInkDark | #181410 | 235 | `surface.sunken` | 6,52 |
| `src/app/war_ui.cpp` | 21 | costante locale | kMuted | #968C76 | 255 | `document.rule` | 13,49 |
| `src/app/war_ui.cpp` | 25 | letterale | — | #787878 | 255 | `text.disabled` | 18,98 |
| `src/app/war_ui.cpp` | 113 | letterale | — | #463E32 | 255 | `document.ink.secondary` | 3,50 |
| `src/app/war_ui.cpp` | 227 | letterale | — | #3C3226 | 255 | `document.ink.secondary` | 8,78 |
| `src/app/war_ui.cpp` | 241 | letterale | — | #14100B | 246 | `surface.sunken` | 6,88 |
| `src/app/war_ui.cpp` | 276 | letterale | — | #14100B | 246 | `surface.sunken` | 6,88 |
| `src/game/map_query.cpp` | 111 | letterale | — | #000000 | 0 | `surface.sunken` | 9,83 |
| `src/game/map_query.cpp` | 144 | letterale | — | #F0C496 | 255 | `text.gold` | 9,32 |
| `src/game/map_query.cpp` | 144 | letterale | — | #DE8A40 | 255 | `status.warning` | 28,20 |
| `src/game/map_query.cpp` | 145 | letterale | — | #B0D6A0 | 255 | `status.success` | 10,59 |
| `src/game/map_query.cpp` | 145 | letterale | — | #609854 | 255 | `document.success` | 23,14 |
| `src/game/map_query.cpp` | 146 | letterale | — | #ECA89C | 255 | `status.danger` | 12,01 |
| `src/game/map_query.cpp` | 146 | letterale | — | #C85442 | 255 | `button.danger.hover` | 17,13 |
| `src/game/map_query.cpp` | 147 | letterale | — | #969696 | 255 | `text.disabled` | 7,99 |
| `src/game/map_query.cpp` | 148 | letterale | — | #F5E28C | 255 | `status.warning` | 14,67 |
| `src/game/map_query.cpp` | 148 | letterale | — | #D6B23C | 255 | `status.warning` | 21,74 |
| `src/game/seas.cpp` | 53 | letterale | — | #E6DCC2 | 255 | `surface.document` | 7,91 |
| `src/game/seas.cpp` | 55 | letterale | — | #CCB68C | 255 | `text.gold` | 6,86 |
