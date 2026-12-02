# Fase 2.4: World Map & Interaction, piano di implementazione

## 1. Audit (9 novembre 2026)

| Voce | Stato |
|---|---|
| Git | `main`, `68796ca`; 313 voci (107 M, 206 ??), 0 in stage: lo stato di fine 2.3 |
| Suite | CI e Release: 1.384 test, 1.383 superati, 1 saltato (GRIB), eseguite a fine 2.3 sullo stesso codice |
| Binari | build CI e Release di fine 2.3, nessuna modifica dopo |
| `artifacts/phase-2.4/` | contiene già 16 immagini della vecchia «Fase 2.4» dei mari (26 ottobre): restano intatte; le prove nuove vanno in sottocartelle |
| Baseline delle prestazioni | `artifacts/phase-2.4/bench/before_release.log` (7 scene, 1920×1080, 200 fotogrammi) |
| Schermate «prima» | `artifacts/phase-2.4/screens/before/` |

### Che cosa c'è (verificato nel codice)

- **Catena delle coordinate.** Finestra SDL × `pixel_scale_` = pixel del framebuffer = schermo della `map::Camera`;
  `screen_to_world` porta nelle unità della proiezione e `Projection::inverse` in longitudine e latitudine. La UI usa
  i pixel del framebuffer divisi per la scala unica. Zoom (`Camera::zoom_at`) già ancorato al cursore; il centro si
  avvolge est-ovest; la latitudine è limitata ai poli.
- **Selezione.** `MapQuery::pick` con la priorità lago, provincia, terra, zona di mare, mare.
- **Confini.** Le linee sono quelle del core profile (1 px). Si disegnano a più passate spostate:
  - confini fra Stati: 4 passate;
  - contorno del territorio selezionato: 5;
  - alone delle coste: 2.
  Ne risultano spessori diversi secondo la direzione della linea.
- **Hover e selezione.** Quasi lo stesso riempimento (alfa 60 e 70); la selezione ha in più un contorno da 1 px.
- **Occupazioni.** Righe diagonali nello shader, spaziatura fissa di 10 px del framebuffer (più fitte ad alta
  densità), bordi senza antialiasing.
- **Etichette.**
  - Candidati per livello di zoom (`label_candidates`), nomi degli Stati (`layout_state_label`), posizionamento per
    priorità (`place_labels`).
  - Il filtro `blocked` scarta qualunque etichetta tocchi un indicatore d'esercito: i nomi degli Stati maggiori
    (Francia a scala europea) spariscono sotto gli eserciti.
  - Le etichette evitano barra, minimappa, colonna, pannello, selettore e legenda, ma non registro, pannelli degli
    eserciti e delle guerre, aiuto, pannello F3. Il margine alto è un 58 px fisso.
- **Blocco dei clic.**
  - Due elenchi di rettangoli (`hud_blockers_`, `panel_blockers_`) controllati a mano in ogni ramo di `handle()`.
  - I componenti di `src/ui` passano per `InputRouter`; i pannelli nativi no.
- **Testi obsoleti.**
  - `thematic.cpp`: «Commercio: non simulato».
  - `politics_ui.cpp`: «Mondo al 1º gennaio 1444 … tutte in bozza», con la data fissa anche in partita.
- **Legenda.**
  - Il pulsante «Legenda» della minimappa cambia `show_legend_`, letto solo dalla mappa politica.
  - Le legende tematiche sono sempre visibili e non si possono chiudere.
- **Mercati.**
  - Il motore espone `GameState::markets` (centro in millesimi di grado, province, nome) e `trade_links` (terra o
    mare, aperto o chiuso e perché, volume usato l'ultimo mese).
  - La mappa non li mostra.
- **Confini moderni.** Il livello `kModernBorders` esiste nei dati (tasto B), disegnato a 1 px.
- **Modi.** Cinque del giocatore (tasti 1, 2, 7, 8, 9 e selettore); quattro di sviluppo (3–6) solo con `--debug` dalla
  2.3.

## 2. Interventi

| # | Intervento | Dove |
|---|---|---|
| 1 | Linee larghe con antialiasing in uno shader: ogni segmento è un quadrilatero espanso nel vertex shader in pixel dello schermo; l'antialiasing nel fragment shader. Sostituisce le passate spostate per confini fra Stati, territorio selezionato, contorno di selezione e hover, confini moderni, alone delle coste. Le linee delle province restano sottili. | `render/map_renderer.*` |
| 2 | Hover distinto dalla selezione: solo un contorno chiaro sottile per l'hover; riempimento e contorno oro largo per la selezione | `render/map_renderer.*` |
| 3 | Occupazioni: righe con antialiasing, spaziatura in pixel logici (uguale ad alta densità), bordo scuro sottile della riga per leggerla su ogni colore | shader della mappa |
| 4 | Etichette: evitano tutti i pannelli del fotogramma precedente (un unico elenco); i nomi degli Stati non sono più scartati dagli eserciti; tempi separati per costruzione, collisioni e disegno | `app/atlas_ui.cpp` |
| 5 | Blocco dei clic unificato su `InputRouter`: ogni superficie nativa registra la sua area nel contesto (`ui::Context::block`, livello Hud); un evento preso dal router non arriva mai alla mappa e va ai gestori nativi | `app/application.cpp`, `app/ui_components.cpp` |
| 6 | Tooltip della mappa con il componente della libreria (nuova funzione per un suggerimento che segue il cursore senza un'area) | `ui/context.*`, `app/army_ui.cpp` o dove è il tooltip della mappa |
| 7 | Legenda politica con la data della partita e lo stato di verifica letto dai dati; riga «Commercio» con i dati veri del mercato | `app/politics_ui.cpp`, `game/thematic.cpp` |
| 8 | Mercati sulla mappa economica: centri e collegamenti reali (aperti, chiusi per guerra o blocco, usati l'ultimo mese), nessun flusso inventato | `app/thematic_ui.cpp`, logica pura in `game/` con test |
| 9 | Pulsante «Legenda» valido in ogni modo | `app/hud_ui.cpp`, `thematic_ui.cpp` |
| 10 | Test: camera (ancora dello zoom, avvolgimento, limiti), selezione, etichette, mercati, legende, blocco dei clic; script con eventi veri | `tests/` |

## 3. Rischi

| Rischio | Mitigazione |
|---|---|
| Memoria delle linee larghe sulle coste a 1:10m (molti segmenti) | Geometria costruita al primo uso per livello; misurata e riportata |
| Il router prende eventi destinati ai gestori nativi | I gestori nativi ricevono l'evento dopo il router; prove con clic veri su ogni pannello |
| Prestazioni | Stessa scena prima e dopo (`s24_bench.txt`) |

## 4. Test previsti

- **Unitari:** camera; selezione; etichette (collisioni, pannelli, limiti, determinismo); mercati; legende; classi
  economiche; data dinamica; modi di sviluppo nascosti.
- **Nel gioco:** clic su ogni pannello e legenda senza selezione sotto; zoom col cursore su un punto noto.
- **Schermate:** 4 risoluzioni × 3 scale, 3840×2160 se possibile.
- **Suite complete:** CI e Release.
