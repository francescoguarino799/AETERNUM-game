# Fase 2.2C: UI Component Foundation, completamento: rapporto

**Documenti della fase:**
- [PHASE_2_2C_IMPLEMENTATION_PLAN.md](PHASE_2_2C_IMPLEMENTATION_PLAN.md): audit iniziale, che cosa mancava, ordine dei blocchi;
- questo rapporto.

La 2.2C completa la base della 2.2b ([PHASE_2_2B_REPORT.md](PHASE_2_2B_REPORT.md)). Il brief chiedeva di chiamare i file `PHASE_2_2B_*`. Il rapporto 2.2B esiste già e non è stato sovrascritto: i documenti di questa fase sono `PHASE_2_2C_*`.

**Verdetto: completata con riserve** (§11). Le riserve sono separate dai fatti verificati.

## 1. Base e vincoli

| Voce | Valore |
|---|---|
| Commit, branch | `68796ca`, `main`; nessun commit, nessun push |
| Git all'inizio | 292 voci (98 M, 194 ??), 0 in stage |
| Suite prima delle modifiche | 1.332 superati, 1 saltato (GRIB), in CI e Release, eseguite a fine 2.2b sullo stesso codice |
| `src/sim`, `src/game` | non toccati |
| Dipendenze nuove | nessuna |
| Asset nuovi | 4 icone Lucide in più dalla release già verificata; la cornice ornamentale è generata dal codice, non è un file |
| Gioco | solo nascosto e guidato da script |

## 2. Architettura implementata

```
Application ──► ui::Context ──► ui::LayerStack ──► layout (ui::arrange, take_*) ──► componenti ──► ui::Canvas ──► render::MapRenderer
     │                │
     │                ├─ UiStateStore   (stato per id: scorrimenti, larghezze, menu, trascinamenti)
     │                ├─ OverlayStack   (modali aperte)
     │                ├─ FocusManager   (Tab, focus visibile, focus chiuso nella modale e restituito)
     │                └─ InputRouter    (aree del fotogramma precedente, livello più alto per primo)
     ├─ ui::Shortcuts  (comandi con id stabile: tasto → comando; tasti nei tooltip)
     └─ ui::UiScale    (densità del display × preferenza dell'utente)
```

- **Disegno immediato, stato trattenuto.** I componenti sono funzioni chiamate a ogni fotogramma con i dati del view model. Lo stato che deve sopravvivere sta nello `UiStateStore`, per identificativo stabile.
- **`LayerStack`, novità della 2.2C.** Raccoglie i comandi di ciascun livello (Hud, Panel, Overlay, Modal, Tooltip) con i suoi ritagli. Li riproduce dal basso con un `flush` fra un livello e l'altro, così un livello copre tutto ciò che sta sotto.
- **Consegna degli eventi** (§6): tooltip (che non prendono nulla) → modale → overlay → pannello → HUD → mappa. L'area cliccabile, l'area disegnata e il ritaglio sono lo stesso rettangolo.
- **Nessun secondo renderer, nessun motore separato.** Si disegna con `render::MapRenderer`, come la 2.2b; RmlUi e Dear ImGui non sono usati.

## 3. Componenti

| Componente | Che cosa c'è | Prove |
|---|---|---|
| Theme | token da `assets/ui/theme/tokens.json`; tavolozza C++ generata; `check_tokens.js --cpp` controlla il C++ contro i token | `UiTheme.*`, `check_tokens.js --cpp` |
| Text | a capo e «…» sicuri per UTF-8, allineamento, interlinea 1,35 per il testo e 1,15 per i titoli, **cifre tabellari** (le cifre prendono la larghezza della più larga: numeri e date in colonna) | `UiFont.*`, `UiText.TabularFiguresLineUp` |
| Button | Primary, Secondary, Danger, Quiet; normale, hover, premuto, focus, spento; agisce al rilascio sullo stesso elemento della pressione; tooltip con descrizione, conseguenza, motivo e tasto; `icon_button` si nomina dal registro | `UiInput.*`, `UiTooltips.*` |
| TabBar | attiva, inattive, hover, **disabilitate con motivo**, menu «Altre», **frecce sinistra e destra**; nessuna scheda scompare | `UiTabs.*`, 12 schede a 1280×720 |
| ScrollArea, List | rotella; **barra trascinabile**; clic sul binario per pagina; **tastiera** (frecce, PagSu, PagGiù, Inizio, Fine); ritaglio; virtualizzazione con una riga in più a ogni bordo, perché Tab la raggiunga e la vista segua il focus | `UiScrollBar.*` (200, 1.000 e 5.000 righe) |
| Panel | `panel` semplice e **`side_panel`**: intestazione con stemma, titolo su due righe se serve, sottotitolo, riduzione e chiusura; corpo; piede; **larghezza regolabile trascinando il bordo o con le frecce**, fra minimo e massimo; la mappa tiene sempre almeno metà della colonna; **riduzione a striscia** con stemma | `UiSidePanel.*` |
| Tooltip | 0,35 s; titolo, testo, conseguenza, motivo (con icona d'avviso), tasto come tasto disegnato; dentro la finestra; sopra tutto; non prende clic; nessun tooltip che ripeta solo l'etichetta | `UiTooltips.*` |
| Modal, Confirm | velo; focus iniziale su Annulla; Esc annulla; Invio attiva il controllo col focus; Tab gira dentro la modale; input sotto bloccato; clic fuori senza chiusura e senza spostare il focus; **larghezza dal testo** fra 360 e 600 unità; un testo più alto della finestra scorre | `UiInput.Modal*`, `UiConfirm.*` |
| Icon | **registro semantico** (`action.close` → `x`, con dimensione, tono e nome per il tooltip): 17 nomi su 15 icone Lucide | `UiIconRegistry.*`, `UiIcons.*` |
| Frame | cornice semplice e **a nove fette**: angoli che non si deformano, lati uniformi lungo la lunghezza, centro lasciato alla superficie; ornamento generato dai colori del tema | `UiFrameNineSlice.*` |
| Shortcuts | comandi con id, etichetta, descrizione, ambito (Globale, Mappa, Sviluppo), conflitti, `rebind` per la 2.14, etichette in italiano | `UiShortcuts.*` |
| Scale | `display_content_scale × user_ui_scale`, passi 85–150% dai token, `--ui-scale P`, script `ui scale P` | `UiScaleSteps.*` |
| Slider, NumberInput, Chart | dalla 2.2b; i pulsanti di NumberInput usano il registro delle icone | `UiInput.SliderAndNumberInputStayInRange` |

**Tolto:** il Toast della 2.2b. Il brief lo esclude («Sistema Toast», «MessageCenter»: fase 2.5 e seguenti).

## 4. Integrazione nel gioco

- **Comandi da tastiera centralizzati** (`src/app/commands.cpp`).
  - I 43 casi dello `switch` sui tasti della scena mappa sono diventati 35 comandi con identificativo stabile, più F10 (`game.menu`, gestito come prima in testa a `handle`): 36 comandi in tutto. `Application::run_command` li esegue per id.
  - **Nessun tasto è stato riassegnato.** Il test `UiShortcuts.GameCommandTableIsCompleteAndConflictFree` verifica ogni tasto di prima e l'assenza di conflitti.
  - **Due differenze, da dichiarare:**
    1. un tasto semplice ora non risponde se è premuto insieme a Ctrl (Maiusc e Alt continuano a non contare): le combinazioni con Ctrl restano libere per le associazioni della 2.14;
    2. F7 è nell'ambito «Sviluppo», come la 2.2b già imponeva con `--developer`.
- **Tasti nei suggerimenti.** La barra superiore (pausa, velocità, menu, registro) legge i tasti dalla tabella invece di averli scritti a mano («Tasto: Spazio.»).
- **Scala unica per i componenti.** Il contesto del gioco usa `SDL_GetWindowDisplayScale × preferenza`, non più la scala della barra legata alle dimensioni della finestra.
- **Il pannello della nazione sui componenti** (`--ui-components`):
  - è un `side_panel` con stemma, titolo su due righe se serve, larghezza regolabile e memorizzata, riduzione a striscia, cornice ornamentale;
  - corpi del design system: titoli di sezione 20, valori 16 con cifre tabellari, etichette e note 14;
  - schede con «Altre», pulsanti alti 38 con il motivo nel tooltip quando sono spenti;
  - stesso view model e stesso percorso delle azioni (`run_card_button` → `game::run_card_action`).
- **Difetto trovato e corretto nel pannello.** La pagina era misurata alla larghezza intera ma disegnata più stretta, per via della barra di scorrimento. Le righe andavano a capo diversamente e gli ultimi pulsanti finivano oltre la fine dello scorrimento. L'ha trovato la verifica `ui audit`: 6 azioni irraggiungibili prima della correzione, 0 dopo.

## 5. Decisioni tecniche

1. **Cifre tabellari senza shaper.** Source Sans 3 ha le cifre tabellari come variante OpenType (`tnum`), che richiederebbe uno shaper. In modo tabellare ogni cifra prende la larghezza della più larga ed è centrata in essa: colonne allineate, nessuna dipendenza nuova.
2. **Cornice a nove fette generata.** Nessuna immagine ornamentale con licenza verificata era disponibile. Una texture 64×64 disegnata dal codice con i colori del tema evita un asset da registrare. Ha i lati uniformi, così nulla si deforma allungandola.
3. **Clic concluso separato dalla pressione in corso.** Una nuova pressione arrivata prima della fine del fotogramma che chiudeva il clic precedente perdeva il trascinamento: l'ha trovato un test. Ora il clic concluso (`click_from_`, `click_to_`) è distinto dall'elemento premuto (`pressed_on_`).
4. **Una riga oltre il bordo nelle liste virtualizzate.** Senza, Tab non poteva superare l'ultima riga visibile.
5. **La mappa tiene almeno metà della colonna.** Il massimo del pannello è il minore fra `panel.max` e metà della larghezza; il minimo `panel.min` vale sempre.
6. **Comandi in `src/app`, tabella pura.** `commands.cpp` non dipende da SDL ed è compilato anche nei test; la traduzione dei tasti SDL sta in `ui/sdl_input.hpp`.

## 6. Prove

**Test unitari della base UI:** 52.
- `tests/test_ui.cpp`: 30.
- `tests/test_ui_components.cpp`: 22. Coprono cifre tabellari, margini, scorciatoie e tabella dei comandi, scala, registro delle icone, nove fette e ornamento, pannello laterale, scrollbar e virtualizzazione, schede, tooltip, modale, ordine dei livelli.

| Prova | Esito |
|---|---|
| 52 test UI + 4 delle opzioni (build CI, avvisi come errori) | **56/56** |
| 50 test della logica UI esistenti | 50/50 (nelle suite complete) |
| Suite completa CI (avvisi come errori) | **1.354 eseguiti: 1.353 superati, 1 saltato** (GRIB, senza `AETERNUM_GRIB_SAMPLE`), 0 falliti; 458 s di CPU |
| Suite completa Release | **1.354 eseguiti: 1.353 superati, 1 saltato** (GRIB), 0 falliti; 451 s di CPU |
| Prototipo ricostruito sulla base, 24 controlli d'input | **24/24** |
| `check_tokens.js --cpp` | 34 coppie di contrasto sopra il minimo; tavolozza C++ aggiornata; 48 token richiesti e 17 voci del registro presenti |
| Sessione 2.2C nel gioco (`artifacts/phase-2.2c/sessione_2_2c.txt`) | codice 0; 12 schede, 41 azioni, 41 pulsanti, 18 spente con motivo |
| U14, sessione della 2.2b rieseguita | 7/7 asserzioni |

**Virtualizzazione** (`UiScrollBar.VirtualisedListsCostTheSameAtAnyLength`): con 200, 1.000 e 5.000 righe si disegnano al più 25 righe per fotogramma. Il tempo per fotogramma è registrato nel risultato del test e resta sotto il limite di 20 ms in tutti i casi.

**Correzione al rapporto 2.2b.** Diceva «9 asserzioni su 9» per U14, ma lo script ne contiene 7: la cifra è corretta nel rapporto, con una nota.

## 7. Prestazioni, prima e dopo

**Gioco** (`artifacts/phase-2.2c/bench/`): stessa sessione, 1920×1080, 300 fotogrammi per misura. «Pannello» è il tempo di CPU per costruire e disporre il pannello; «riproduzione» è il tempo per riprodurre i componenti nel renderer.

| Caso | Prima (2.2b): fotogramma media / p95 | Dopo (2.2C): fotogramma media / p95 | Pannello prima → dopo (media) | Riproduzione prima → dopo (media) |
|---|---|---|---|---|
| Pannello di prima (3 misure) | 48,8–51,0 / 52,6–61,4 ms | 44,8–48,2 / 51,7–58,5 ms | 3,71–3,86 → 3,00–3,44 ms | — |
| Pannello sui componenti (3 misure) | 47,5–55,8 / 52,5–90,3 ms | 45,8–47,8 / 52,0–55,1 ms | 2,98–3,04 → 2,52–2,68 ms | 0,30–0,36 → 0,25–0,28 ms |
| Componenti, scheda Economia | 50,6 / 59,3 ms | 46,7 / 53,8 ms | 4,04 → 3,54 ms | 0,37 → 0,39 ms |
| Senza pannello | 47,8 / 62,2 ms | 43,9 / 53,6 ms | — | — |

**Come leggere i fotogrammi.**
- Il fotogramma intero è dominato dalla mappa: senza pannello costa 44–48 ms su questa macchina, Intel UHD 770, finestra nascosta.
- Le differenze fra «prima» e «dopo» stanno dentro la variabilità fra ripetizioni (fino a 8 ms sulla media nella stessa sessione). **Non dichiaro un miglioramento del fotogramma.**
- Il tempo di CPU del pannello invece scende in modo coerente in tutte le misure, di circa 0,4–0,5 ms. La causa più probabile è la ricerca diretta dei glifi latini nel `FontAtlas`, che prima scorreva gli intervalli: non l'ho isolata con una misura a parte.

**Prototipo** (solo interfaccia, fra due `glFinish`, 1000 fotogrammi, 3 esecuzioni):

| | Prima | Dopo |
|---|---|---|
| Interfaccia, media | 3,07–3,16 ms | 1,42–1,82 ms |
| Interfaccia, 95° percentile | 5,75–5,78 ms | 3,20–3,84 ms |
| Memoria dell'interfaccia | +34,0–34,2 MB | +36,2–36,7 MB |

La memoria cresce di circa 2 MB: la texture della cornice e gli atlanti in più.

**Memoria del gioco.**
- Nella sessione «dopo» la memoria privata cresce di circa 64 MB passando al pannello sui componenti (prima: 32–72 MB).
- Sono gli atlanti dei caratteri a ogni dimensione e scala usata, che restano in memoria.
- Non è un costo per fotogramma, ma è un costo reale e resta fra le riserve.

## 8. Schermate e revisione visiva

**Schermate** (`artifacts/phase-2.2c/game/`):
- 1280×720, 1600×900, 1920×1080, 2560×1440;
- scala 85% e 150%;
- tooltip con motivo, tooltip della barra con il tasto;
- menu «Altre», focus da tastiera;
- pannello allargato e ridotto a striscia.

Nel prototipo (`artifacts/phase-2.2c/prototype/`): modale, densità 150% simulata, 1920×1080.

**Revisione con gli occhi di un prodotto da pubblicare.** Le risposte sono mie, sulle schermate.

| Domanda | Risposta | Intervento |
|---|---|---|
| Sembra un vero videogioco? | Il pannello sui componenti sì: cornice ornamentale sobria, stemma, gerarchia chiara, pulsanti riconoscibili. La barra superiore e le altre schermate di prima no: sono ancora quelle di prima | Le schermate sono delle fasi 2.3–2.15 |
| Caratteri leggibili senza sforzo? | Sì: valori 16, etichette 14, sezioni 20, titoli 24; nessun dato a 12 | Prima della revisione i valori erano a 14: portati a 16 |
| Tipografia uniforme? | Nel pannello sui componenti sì (Source Sans 3; IM FELL solo per il nome dello Stato). Il resto del gioco usa ancora IM FELL ovunque | Fasi successive |
| Icone dello stesso sistema? | Nei componenti sì, tutte Lucide dal registro. La barra e la colonna usano ancora le icone disegnate nel codice (`draw_hud_icon`) | Duplicazione da togliere con la nuova barra (2.5) |
| Pulsanti coerenti? | Sì: un solo componente, quattro stili, stesse altezze | — |
| Pannelli proporzionati, spazio sfruttato bene? | Sì; il pannello si allarga col bordo e si riduce a striscia | Il titolo veniva tagliato a 1280: ora va a capo |
| Finestre di misura appropriata? | La modale segue il testo | Era larga 520 fissi: ora va da 360 a 600 |
| Tooltip utili? | Dicono motivo, conseguenza e tasto; nessuno ripete solo l'etichetta | L'icona d'avviso si ripeteva su ogni riga: ora una volta |
| Scorciatoie riconoscibili? | Sì nei tooltip; manca ancora la schermata d'aiuto generata dalla tabella | Fase 2.14 |
| La mappa resta al centro? | Sì: il pannello non prende mai più di metà della colonna e si riduce a striscia | — |
| Elementi provvisori o da sviluppatore? | Nel pannello sui componenti nessuno. Nel gioco restano il pannello F3, l'editor e i modi 3–6 | Modalità sviluppatore separata: fase 2.3 |

## 9. File

**Nuovi:**
- `src/ui/`: `shortcuts.*`, `scale.*`, `frame.*`;
- `src/app/`: `commands.*`, `process_memory.*`;
- `tests/test_ui_components.cpp`;
- `docs/reports/gui/PHASE_2_2C_{IMPLEMENTATION_PLAN, REPORT}.md`;
- `artifacts/phase-2.2c/`.

**Riscritti o estesi:**
- `src/ui/`: `context.*`, `components.*`, `canvas.*`, `icons.*`, `layout.*`, `fonts.hpp`, `sdl_input.hpp`, `CMakeLists.txt`;
- `src/render/`: `font.*`, `gl.hpp`, `map_renderer.*`;
- `src/app/`: `ui_components.cpp`, `application.*`, `editor_mode.cpp`, `hud_ui.cpp`, `options.*`, `CMakeLists.txt`;
- `tests/`: `test_ui.cpp`, `CMakeLists.txt`;
- `assets/ui/icons/lucide.json`, rigenerato con 15 icone;
- `tools/ui_design/check_tokens.js`;
- `prototype/ui22/native/main_ui.cpp`.

**Documenti:**
- `ASSETS_LICENSES.md`, `THIRD_PARTY.md`: le righe di Lucide sono aggiornate, non duplicate;
- `ROADMAP.md`, `docs/interface.md`, `docs/editor.md`;
- `PHASE_2_2B_REPORT.md`: la correzione delle asserzioni U14.

**Script nuovi:** `ui scale`, `ui hover`, `ui drag`, `bench`. **Opzione nuova:** `--ui-scale P`.

## 10. Criteri di completamento

| Criterio | Esito |
|---|---|
| UI Context funzionante | **Sì** |
| Layout stabile | **Sì** (margini, vincoli, sbordamento dichiarato) |
| Stack di livelli e input | **Sì** (`LayerStack`, test dell'ordine) |
| Theme collegato ai token | **Sì**, con controllo `--cpp` |
| FontAtlas corretto; UTF-8 e glifi estesi | **Sì** (2.2b), più cifre tabellari |
| Tipografia leggibile e coerente; corpi adeguati | **Sì** nei componenti |
| Button completo e uniforme | **Sì** |
| TabBar completa | **Sì** |
| ScrollArea e List virtualizzate | **Sì** |
| Panel completo, ridimensionabile | **Sì** |
| Tooltip informativi | **Sì** |
| Modal e Confirm | **Sì** |
| Registro Icon centralizzato | **Sì** per i componenti; le icone di prima della barra restano (§8) |
| Icone e pulsanti uniformi | **Sì** nei componenti |
| Frame completato | **Sì** |
| Scala globale coerente | **Sì** nei componenti; la barra di prima ha ancora la sua scala |
| Scorciatoie da tastiera | **Sì** |
| Navigazione da tastiera | **Sì** |
| Nessun click-through | **Sì** (U14 e componenti) |
| Spazio dello schermo usato bene | **Sì** nel pannello |
| Nessuna regressione nei test esistenti | **Sì**: 1.353 superati e 1 saltato in CI e Release (erano 1.332 + 1; +21 test nuovi, tolto quello del Toast) |
| Schermate alle 4 risoluzioni | **Sì** |
| Benchmark prima e dopo | **Sì** (§7) |
| Documentazione aggiornata | **Sì** |
| Revisione visiva superata | **Sì per i componenti**; il gioco nel suo insieme no, perché le schermate di prima restano fino alle fasi 2.3–2.15 |

## 11. Riserve e rinvii

1. **Le schermate di prima restano** (barra, colonna, menu, registro, pannelli dell'esercito): il loro rifacimento è delle fasi 2.3–2.15 e non è stato anticipato. Il pannello sui componenti è ancora dietro `--ui-components`.
2. **Due sistemi d'icone e due scale convivono** finché la barra non è rifatta (2.5).
3. **Windows al 150% reale non provato**: la scala è provata in simulazione e nei test.
4. **Memoria:** gli atlanti dei caratteri restano per ogni dimensione usata (§7). Un limite o uno svuotamento al cambio di scala è da fare.
5. **La preferenza di scala non è salvata**: la persistenza è della 2.3.
6. **Schermata d'aiuto generata dalla tabella dei comandi:** non ancora; la tabella c'è.
7. **Cifre tabellari per larghezza fissa**, non per `tnum` OpenType: forme delle cifre invariate.
8. **La sessione della 2.2b** si ferma al clic su un'azione, perché la pagina è più lunga coi corpi nuovi. Lo script è lasciato com'era, come registro storico; la sessione 2.2C copre lo stesso caso.

**Verdetto: completata con riserve.**
