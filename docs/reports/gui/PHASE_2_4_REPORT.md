# Fase 2.4: World Map & Interaction, rapporto

9 novembre 2026. Piano: [PHASE_2_4_IMPLEMENTATION_PLAN.md](PHASE_2_4_IMPLEMENTATION_PLAN.md). Documentazione d'uso:
[docs/interface.md](../../interface.md) («Mappa e interazione»), [docs/editor.md](../../editor.md) (comandi di script).
Prove: [artifacts/phase-2.4/](../../../artifacts/phase-2.4/README.md).

**Esito: COMPLETATA CON RISERVE** (sezione 17). Tutto il lavoro è locale su `main`, senza commit né push.

Legenda dello stato di ogni voce: **I** implementato, **T** testato automaticamente, **V** verificato visivamente sulle
schermate, **N** non verificato, **D** non implementabile con i dati attuali.

## 1. Architettura iniziale e modifiche

Il renderer, la camera, `MapQuery`, i modi, le etichette e i componenti restano quelli di prima; nessun secondo renderer,
nessun secondo sistema di coordinate, nessuna dipendenza nuova.

| Parte | Prima | Ora |
|---|---|---|
| Linee della mappa | core profile (1 px); spessori fatti con passate spostate (4 per i confini fra Stati, 5 per il territorio selezionato, 2 per l'alone delle coste) | linee larghe con antialiasing. **Shader di vertici** su quadrilateri costruiti una volta (confini fra Stati con 4 livelli di dettaglio, confine dello Stato selezionato). **Shader di geometria** sui buffer dei livelli (contorni di selezione e hover, confini moderni). Province e coste sottili, multicampionate |
| Hover e selezione | velo quasi uguale (alfa 60 e 70), contorno da 1 px solo per la selezione | hover: velo leggero e contorno chiaro sottile; selezione: velo più chiaro e contorno chiaro largo; Stato: confine oro |
| Occupazioni | righe a bordo netto, ogni 10 px del framebuffer | righe sfumate su un pixel, ogni 9 px logici (uguali ad alta densità), un po' più scure del colore dell'occupante |
| Blocco dei clic | due elenchi di rettangoli controllati a mano in ogni ramo di `handle()` | le superfici native diventano aree dello stesso `InputRouter` dei componenti (livello Hud, sotto ogni componente); l'evento preso dal router va ai gestori nativi e mai alla mappa |
| Tooltip della mappa | riquadro disegnato a mano; il tooltip politico compariva solo con occupazioni o eserciti | componente tooltip di `src/ui` (`Context::cursor_tooltip`), sempre per ogni provincia, senza righe ridondanti |
| Etichette | gli eserciti scartavano anche i nomi degli Stati; i nomi evitavano solo alcuni pannelli; margine alto fisso a 58 px | `game::label_fits`: ogni superficie del fotogramma precedente; i nomi degli Stati possono essere coperti in parte dagli eserciti, mai nascosti |
| Mappa economica | «Commercio: non simulato» (falso) | mercati e collegamenti reali (`game/market_map.*`) |
| Legende | data fissa «1º gennaio 1444 … tutte in bozza»; pulsante Legenda attivo solo sulla mappa politica | data della partita e stato di revisione letto dai dati; pulsante valido in ogni modo |

## 2. File nuovi

`src/map/line_lod.{hpp,cpp}`, `src/game/market_map.{hpp,cpp}`, `tests/test_map_view.cpp`, il piano e questo rapporto,
`artifacts/phase-2.4/{README.md,screens/,logs/,scripts/,bench/}`.

## 3. File modificati

| Area | File |
|---|---|
| Renderer | `src/render/map_renderer.{hpp,cpp}` (shader delle linee larghe, livelli di dettaglio, hover, tratteggio, coste), `src/render/gl.hpp` (costante dello shader di geometria) |
| Libreria UI | `src/ui/context.{hpp,cpp}` (`cursor_tooltip`, righe ulteriori del tooltip) |
| Logica pura | `src/game/cartography.{hpp,cpp}` (`label_fits`), `src/game/thematic.cpp` (righe e note del commercio) |
| Applicazione | `src/app/application.{hpp,cpp}` (opzioni del fotogramma, tooltip, superfici, aiuto F1 accanto al pannello, legende, avvisi come superfici), `ui_components.cpp` (instradamento delle superfici native), `atlas_ui.cpp` (etichette), `politics_ui.cpp` (legenda politica), `thematic_ui.cpp` (mercati, legenda), `army_ui.cpp` (tooltip), `hud_ui.cpp` (pulsante Legenda, copia delle superfici), `editor_mode.cpp` (comandi di script), `menu_ui.cpp` (schermo intero sul modo del desktop) |
| Build | `src/CMakeLists.txt`, `tests/CMakeLists.txt` |
| Test | `tests/test_map_modes.cpp` (il testo del commercio), `tests/test_ui_components.cpp` |
| Documenti | `docs/interface.md`, `docs/editor.md`, `ROADMAP.md` |

Non toccati: `src/sim` (nessun file più recente dell'inizio della fase), i dati di campagna, le regole del gioco, i
rapporti precedenti, `artifacts/phase-2.3/`, le 16 immagini della vecchia «Fase 2.4» in `artifacts/phase-2.4/`.

## 4. Problemi risolti

1. Linee con spessore che cambia secondo la direzione (passate spostate). **I T V**
2. Hover e selezione quasi indistinguibili. **I V**
3. Bordi a scalini delle righe delle occupazioni; densità diversa sugli schermi ad alta densità. **I V**
4. Nomi degli Stati maggiori (Francia, Svezia, Lituania, Ungheria…) nascosti dagli eserciti a scala europea. **I T V**
5. Nomi disegnati sotto il registro, i pannelli degli eserciti e delle guerre, l'aiuto, F3. **I T V**
6. Una legenda nascosta continuava a respingere le etichette: `legend_box_` non veniva azzerato. Trovato con le prove
   della minimappa. **I T**
7. Clic e rotella: un solo instradamento (sezione 9). **I T**
8. «Commercio: non simulato» e la nota della legenda economica: falsi, sostituiti dai dati. **I T V**
9. Legenda politica con data fissa e «tutte in bozza». **I V**
10. Pulsante Legenda senza effetto fuori dalla mappa politica. **I T**
11. Aiuto F1 sovrapposto al pannello della nazione. **I V**
12. Avviso sotto la barra cliccabile «attraverso». **I T**
13. Schermo intero: ora esplicitamente sul modo del desktop, senza bordi; non cambia mai la risoluzione del monitor
    (riserva 2). **I N**

## 5. Modi cartografici verificati

| Modo | Stato | Note |
|---|---|---|
| Politica | **I T V** | proprietà e controllo distinti (colore del titolare, righe dell'occupante); confini; capitali; legenda con data e revisione dai dati (`275 in bozza, 25 contestate` nello scenario) |
| Economia | **I T V** | le cinque classi di `map_modes.json`; legenda costruita con le stesse soglie della colorazione (`economy_class`); mercati e collegamenti reali |
| Religione | **I V** | religione della corte del titolare, come prima; le province senza titolare in «nessun dato», mai una religione inventata |
| Evoluzione | **I V** | invariato; il grafico del pannello usa lo stesso registro (`province_history`) |
| Fisica | **I V** | invariato; nessuna legenda di dati (il pulsante lo dice) |
| Province, Revisione, Diagnostica, Mari | **I T** | solo con `--debug` (tasti 3–6, già dalla 2.3); il selettore non li offre; il pulsante Legenda vale anche per le loro legende |
| Confini moderni (B) | **I V** | dati presenti nel progetto (`kModernBorders`); ora linea larga discreta sopra i confini storici |
| Mercati | **I T V** | 126 mercati e 425 collegamenti nella partita del 1444. Al primo giorno nessuno è stato ancora usato, e la legenda lo dice («usato l'ultimo mese · 0»). Nessun volume o flusso inventato. Merci e prezzi non sono sulla mappa: lo dice la nota |

## 6. Comportamento delle selezioni

- Catena delle coordinate: finestra × densità = framebuffer → camera → proiezione → longitudine e latitudine. **T**
  (`WindowPointIsTheSamePlaceAtEveryDensity`, densità 1, 1,25, 1,5, 2).
- Zoom col cursore:
  - il punto resta sotto il cursore per ogni posizione e passo; **T**
  - attraverso la linea del cambio di data; **T**
  - ai limiti dello zoom nulla salta; **T**
  - vicino ai poli prevale il limite dei poli (la longitudine resta ancorata). **T**
- `MapQuery::pick`, priorità invariata, provata sui dati reali: lago di Garda → lago, Venezia → provincia `venezia`,
  Tirreno → mare, la stessa provincia oltre la linea del cambio di data. **T**
- Hover distinto dalla selezione; se coincidono si mostra solo la selezione. **V**

## 7. Sistema di etichette

- Livelli di dettaglio esistenti: i candidati e la regola di dimensione dei nomi degli Stati non cambiano.
- Filtro unico `game::label_fits`: vista meno il margine, superfici, segnalini. Il posizionamento per priorità resta
  deterministico. **T**
- Effetto misurato nella vista europea (1920×1080): 69 etichette posate (prima erano assenti Francia, Svezia, Lituania,
  Ungheria, Impero ottomano…). **V**
- Costo, Release, 1920×1080 (media / p95):

| Scena | Costruzione | Collisioni | Accodamento | Etichette |
|---|---|---|---|---:|
| Mondo politico | 0,39 / 0,63 ms | 0,010 / 0,015 ms | 0,26 / 0,54 ms | 45 |
| Europa politica | 0,80 / 1,37 ms | 0,020 / 0,029 ms | 0,37 / 0,77 ms | 69 |
| Primo piano politico | 1,63 / 2,71 ms | 0,022 / 0,029 ms | 0,34 / 0,67 ms | 55 |
| Europa economica | 0,29 / 0,54 ms | 0,010 / 0,015 ms | 0,22 / 0,38 ms | 46 |

Stemmi e capitali: posizioni invariate (stessi ancoraggi); nessuno stemma generato.

## 8. Correzioni alle legende

- Legenda politica: data della partita (o inizio dello scenario) e stato di revisione contato sui dati.
- Legenda economica: righe dei mercati con i simboli disegnati come sulla mappa e i conteggi del mese; nota esatta sul
  commercio.
- Pulsante Legenda: politica (chiusa all'avvio), tematiche e di sviluppo (aperte all'avvio), fisica (nessuna, detto nel
  suggerimento). Provato con clic veri in tutti e cinque i modi del giocatore (`logs/minimap.log`). **T**

## 9. Correzioni del click-through

- Ogni superficie nativa registra la sua area nel contesto, alla fine di `draw_hud` (`register_native_surfaces`):
  - barra superiore, colonna, minimappa, selettore dei modi;
  - legende, registro, pannelli dell'esercito e della guerra, aiuto, F3, avviso;
  - il pannello della nazione.
- Il router decide per tutte e per i componenti, per livello e ordine di disegno.
- Un evento preso su una superficie nativa va a `native_surface_event` (clic dei pulsanti, trascinamento della
  minimappa, rotella del pannello) e mai alla mappa.
- Area disegnata e area cliccabile sono lo stesso rettangolo.
- La rosa dei venti è decorativa e lascia passare i clic, di proposito.
- Test unitario: `UiInput.NativeSurfacesBlockTheMapUnderTheComponents`. **T**
- Prova nel gioco: `ui probe-native`, un clic vero e una tacca di rotella al centro di ogni superficie aperta.
  - Tre modi: 7 + 8 + 7 superfici, **0 arrivate alla mappa** (`logs/input_probe.log`).
  - Poi un clic sulla mappa aperta seleziona ancora (`logs/minimap.log`). **T**

## 10. Comportamento della minimappa

Non ridisegnata (2.5). Stemmi, legenda, vista del mondo, comandi, clic e trascinamento, rettangolo della vista: provati
con clic veri; il trascinamento passa ora per `native_surface_event`. **T**

## 11. Prestazioni prima e dopo

Stessa macchina (Intel UHD 770), stesse 7 scene (`scripts/s24_bench.txt`), 1920×1080, Release, `--no-vsync`, 200
fotogrammi, tempo fra due `glFinish` (`bench/before_release.log`, `bench/after_release.log`):

| Scena | Prima: media / p95 | Dopo: media / p95 | Memoria privata prima → dopo |
|---|---|---|---|
| Mondo politico | 51,07 / 54,44 ms | 44,87 / 52,54 ms | 769 → 928 MB |
| Europa politica | 39,52 / 44,10 ms | 36,47 / 43,09 ms | 802 → 846 MB |
| Primo piano politico | 37,77 / 42,33 ms | 36,34 / 42,75 ms | 856 → 888 MB |
| Europa economica | 35,44 / 39,39 ms | 34,99 / 42,43 ms | 830 → 874 MB |
| Europa religiosa | 35,72 / 42,33 ms | 34,81 / 42,38 ms | 833 → 866 MB |
| Europa fisica | 24,05 / 27,96 ms | 25,20 / 30,27 ms | 833 → 911 MB |
| Europa con pannello | 45,00 / 57,67 ms | 41,24 / 49,09 ms | 827 → 877 MB |

**Un rallentamento trovato e corretto durante la fase** (`bench/bisect_*.log`):
1. La prima versione allargava ogni linea nello shader di geometria. La vista politica del mondo era passata da 51 a
   72 ms.
2. Tratteggio, stemmi ed eserciti non c'entravano (`bisect_hatch_emblems_armies.log`).
3. Spegnendo le sole linee larghe si tornava a 45 ms (`bisect_wide_lines_geometry_shader.log`).
4. Coste di nuovo sottili, perché la fascia chiara lungo la costa la dà già lo shader dell'oceano: restavano +23 ms
   (`bisect_thin_coasts.log`).
5. Quadrilateri nello shader di vertici: ancora +23 ms (`bisect_vertex_shader_quads.log`). La causa erano i
   **224 mila** segmenti dei confini fra Stati, disegnati per intero a ogni scala.
6. Con i livelli di dettaglio (9.230 segmenti nel mondo, 22.606 in Europa, 59.438 in primo piano) le linee larghe
   costano quanto quelle sottili (`bisect_border_lod.log`).

**Costi residui:**
- **Memoria.** I quadrilateri dei quattro livelli costano memoria: +44 – +159 MB di memoria privata nelle misure. La
  differenza fra le scene dipende anche da cache di stemmi e testi.
- **Mappa fisica.** +1,1 ms, nel rumore delle misure su questa macchina (fino a qualche ms fra esecuzioni).
- **Tooltip.** Il tempo del tooltip della mappa non è misurato in queste scene: il cursore non è sulla mappa durante
  `bench`, e il valore stampato è 0.

## 12. Screenshot prodotti

- `screens/before/`: 9 viste di riferimento con il codice di fine 2.3.
- `screens/after/`: 140 schermate:
  - 4 risoluzioni × 3 scale, più 3840×2160 al 100 e 150%;
  - 10 viste ciascuna: mondo, Europa, Europa con legenda, primo piano, selezione con hover e tooltip, economia,
    religione, evoluzione, fisica, pannello.
- Riviste a mano sui casi limite: 1280×720 al 150%, 1920×1080, 2560×1440, 3840×2160 al 150%.
- Visti in quelle schermate:
  - nessun testo tagliato nei nomi e nelle legende;
  - nessuna etichetta sotto un pannello;
  - tooltip dentro la finestra;
  - confini puliti alle quattro densità.
- Restano nomi in parte coperti dagli eserciti (riserva 4).
- Le schermate sono state prodotte con una soglia di errore dei confini di mezzo pixel; quella finale è un pixel.
  Differenza di al più un pixel nella geometria dei confini fra Stati; non sono state rifatte.
- `screens/visible/`: la prova su finestra visibile (riserva 2).

## 13. Test nuovi

- `MapView.*` (10):
  - coordinate a quattro densità;
  - zoom col cursore ovunque, attraverso la linea del cambio di data, ai limiti;
  - livelli di dettaglio dei confini (estremi conservati, angoli mai tagliati, errore sotto la soglia);
  - selezione sulla mappa reale;
  - etichette (vista, pannelli, eserciti, determinismo);
  - mercati della simulazione.
- `UiTooltip.CursorTooltipOnlyOverNothing`, `UiInput.NativeSurfacesBlockTheMapUnderTheComponents`.
- `MapModes.EconomyShowsTheDevelopmentOfTheSimulation` aggiornato: il commercio non è più «non simulato».
- Script nel gioco:
  - `s24_input.txt` (sonda delle superfici);
  - `s24_minimap.txt` (controlli della minimappa e clic sulla mappa);
  - `s23_dev.txt` (modalità sviluppatore);
  - le regressioni della 2.3 (`s23_pause.txt`, `s23_menu.txt`, `s23_scenes.txt`).

Esecuzioni sul codice finale, finestra nascosta, eventi veri attraverso `handle()` (`artifacts/phase-2.4/logs/`):

| Prova | Esito |
|---|---|
| Sonda delle superfici, con `--debug` (`input_probe.log`) | 7 + 8 + 7 superfici in tre modi, 0 arrivate alla mappa |
| Minimappa (`minimap.log`) | legenda in ogni modo come atteso; clic sulla mappa aperta: selezione presente |
| Modalità sviluppatore (`dev_mode_*.log`) | senza flag: E, F3, F8, F7, 3–6 senza effetto; con `--debug` e `--developer`: editor aperto, galleria aperta, modi cambiati |
| Regressioni della 2.3 (`regression_*.log`) | pausa 15, menu 16, scene 10 asserzioni: tutte superate |

## 14. Suite CI

Build pulita, poi `aeternum_tests.exe` per intero (`logs/suite_ci.txt`): **1.396 test, 1.395 superati, 1 saltato, 0 falliti**; 497 s reali, 472 s di CPU. Il saltato è `Grib.ReadsARealEra5FileWhenOneIsGiven` (`AETERNUM_GRIB_SAMPLE` non impostata). Prima della fase: 1.384 (1.383 + 1 saltato).

## 15. Suite Release

Build pulita, poi la suite intera, dopo quella CI e non in parallelo (`logs/suite_release.txt`): **1.396 test, 1.395 superati, 1 saltato (GRIB), 0 falliti**; 511 s reali, 483 s di CPU.

## 16. Problemi residui

- Lo schermo intero non è verificato (riserva 2).
- Su una mappa politica affollata gli eserciti coprono in parte i nomi degli Stati.
- Le linee delle coste sono sottili. La fascia chiara lungo la costa viene dallo shader dell'oceano; senza le immagini
  del terreno resta l'alone largo, che si disegna sopra la linea scura invece che sotto.

## 17. Riserve

1. **Scala del sistema operativo diversa da 100% non provata.** Questo PC ha un monitor da 1920×1080 a scala 1 e un
   secondo da 1680×1050. Le densità 1,25–2 sono provate solo nei test della catena delle coordinate e nelle schermate
   a 3840×2160 (finestra nascosta).
2. **Schermo intero non verificato.** Nella prova su finestra visibile (`logs/visible_window.log`):
   - la finestra si apre, si ridimensiona a 1280×720 e un clic seleziona la provincia sotto il cursore;
   - chiesto lo schermo intero, SDL riporta il flag attivo ma la finestra resta 1280×720 pixel, anche dopo la
     sincronizzazione e un secondo e mezzo di eventi;
   - la causa non è stata trovata.

   Serve una prova a mano. È stato aggiunto `SDL_SetWindowFullscreenMode(window, nullptr)`, che impone lo schermo
   intero senza bordi sul modo del desktop.
3. **Il tempo del tooltip della mappa non è misurato** (sezione 11).
4. **Nomi degli Stati in parte coperti dagli eserciti** sulla mappa politica affollata: è la scelta fatta, perché prima
   sparivano del tutto. Una disposizione che sposti gli eserciti o i nomi è lavoro della 2.5.
5. **Memoria privata più alta** di 44–159 MB per i livelli di dettaglio dei confini.
6. **Mercati.** Al primo giorno nessun collegamento è stato usato. La resa dello spessore per volume è provata nei test
   con dati sintetici, non vista su una partita avanzata.

## 18. Funzionalità rinviate

Barra superiore, colonna, minimappa ridisegnata e centro messaggi (2.5); pannello della provincia (2.6); pannello
nazionale (2.7); schede economiche (2.8); pannello militare (2.9); diplomazia (2.10). La disposizione congiunta di
eserciti e nomi è legata alla nuova HUD (2.5). Nessuna meccanica della simulazione cambiata.

## Criteri di accettazione

| Criterio | Stato |
|---|---|
| Il renderer mantiene tutti gli strati cartografici corretti | sì: ordine esplicito, schermate a 14 combinazioni |
| I confini sono visivamente puliti e coerenti | sì |
| Le occupazioni sono leggibili | sì |
| Zoom e movimento della camera sono affidabili | sì (test) |
| Il cursore seleziona il punto geografico corretto | sì (test della catena, selezione sui dati reali, clic vero) |
| Hover e selezione sono distinguibili | sì |
| Le etichette evitano collisioni e pannelli | sì; gli eserciti possono coprire in parte i nomi (riserva 4) |
| Stemmi e capitali sono posizionati correttamente | invariati, visti nelle schermate |
| Le modalità del giocatore funzionano | sì |
| I modi di sviluppo sono nascosti senza `--debug` | sì |
| Le legende corrispondono ai dati | sì |
| La data politica è dinamica | sì |
| I testi obsoleti sono stati corretti | sì |
| Il sistema di input impedisce ogni clic attraverso i pannelli | sì (sonda: 0 su 22) |
| La minimappa conserva le sue funzioni | sì |
| La mappa funziona alle scale e risoluzioni previste | sì per finestra nascosta e scala del giocatore; scala del sistema e schermo intero no (riserve 1, 2) |
| Le prestazioni sono state misurate | sì |
| I nuovi test sono verdi | sì |
| La suite completa CI è verde | sì (1.395 + 1 saltato) |
| La suite completa Release è verde | sì (1.395 + 1 saltato) |
| Non sono state introdotte dipendenze runtime | sì |
| `src/sim/` è rimasto invariato | sì |
| Non ci sono commit o push | sì |
