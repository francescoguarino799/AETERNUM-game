# Fase 2.2b: UI Component Foundation, rapporto

**Documenti della fase:**
- questo rapporto;
- [PHASE_2_2B_COLOR_MIGRATION.md](PHASE_2_2B_COLOR_MIGRATION.md): i 179 colori dell'interfaccia nativa classificati per ruolo, generato da `tools/ui_design/legacy_roles.js`.

**Verdetto: completata con riserve** (§13). Le riserve sono elencate a parte (§12) e non sono confuse con i fatti verificati.

## 1. Base

| Voce | Valore |
|---|---|
| Commit, branch | `68796ca`, `main` (nessun cambio di branch, nessun commit, nessun push) |
| Git all'inizio della 2.2b | 269 voci: 84 modificate, 185 non tracciate, 0 in stage |
| Modo di lavoro | in locale, come deciso all'avvio («Implementa in locale», «Resta su main») |
| Gioco | avviato solo nascosto e guidato da script (`--hidden --screenshot --editor-script`), come nella 2.2 |
| `src/sim`, `src/game`, `src/world`, `src/history` | **nessun file toccato** (controllato sulle date di modifica: nessuno cambiato il 9 novembre) |
| Dipendenze di esecuzione nuove | **nessuna**. Le icone Lucide sono dati (JSON), convertiti una volta da uno strumento Node |

## 2. Che cosa è stato fatto, per passo del piano

| Passo | Lavoro | Dove |
|---|---|---|
| 0 | Stato di partenza registrato | §1 |
| 1 | Tema dai token, con controllo dei token richiesti e dei riferimenti interni; tavolozza C++ generata dai token | `src/ui/theme.*`, `src/ui/palette.hpp` (generato da `tools/ui_design/tokens_to_cpp.js`) |
| 2 | `FontAtlas`: corpi in em, glifi estesi, crenatura, sostituto visibile, a capo e «…» sicuri per UTF-8, metriche senza OpenGL | `src/render/font.*`, `src/render/kerning.*` |
| 3 | `MapRenderer`: pila di ritagli annidati, conversione in pixel del framebuffer, stato GL ripristinato, rettangoli arrotondati | `src/render/clip.*`, `map_renderer.*`, `gl.hpp` |
| 4 | `ui::Context`: stato per identificativo, pila delle sovrapposizioni, focus, instradamento dell'input, `begin_frame`/`end_frame` | `src/ui/context.*` |
| 5 | Layout a righe e colonne con vincoli, spaziature dai token, allineamento, ritaglio ereditato, sbordamento esplicito | `src/ui/geometry.hpp`, `src/ui/layout.*` |
| 6 | Componenti, icone, tela di disegno (renderer del gioco e registrazione per i test) | `src/ui/components.*`, `icons.*`, `canvas.*`, `fonts.*`, `sdl_input.hpp` |
| 7 | Integrazione nel gioco: contesto della scena mappa, pannello della nazione sui componenti dietro un flag, correzione U14, RmlUi spento per difetto | `src/app/ui_components.cpp`, `application.*`, `panel_ui.cpp`, `options.*`, `CMakeLists.txt` |
| 8 | Prove: unità, 50 test UI, prototipo ricostruito (24 controlli), script del gioco, schermate a 4 risoluzioni, suite complete | §11 |

La nuova libreria è il target CMake `aeternum_ui` (circa 2.000 righe con le intestazioni). Non dipende da SDL: l'adattatore degli eventi SDL (`ui/sdl_input.hpp`) è solo un'intestazione, usata dal gioco e dal prototipo.

## 3. Testo: `render::FontAtlas`

| Richiesta | Prima | Dopo |
|---|---|---|
| Semantica del corpo | altezza da ascendente a discendente (`stbtt_ScaleForPixelHeight`) | due modi: `SizeMode::Em` (quadrato dell'em, come CSS e i token) e `SizeMode::PixelHeight` (quello di prima) |
| Decodifica UTF-8 | sequenze non valide lette come byte, sequenze tagliate fuori dal limite | decodifica completa: sequenze troppo lunghe, surrogati, valori oltre U+10FFFF e sequenze tagliate danno U+FFFD e si avanza di un byte; funzioni pubbliche `decode_utf8`, `encode_utf8` |
| Glifi | U+0020–U+017F | più U+2010–U+2030 (– — ‘ ’ “ ” • … ‰), U+20AC (€), U+2212 (−), U+FFFD |
| Crenatura | assente | in `measure`, `layout`, `wrap`, `ellipsize`, con la stessa aritmetica; coppie in cache |
| Carattere mancante | piegato in silenzio ad ASCII | `MissingGlyph::Replace`: glifo sostitutivo visibile (U+FFFD, o «?» se il carattere non lo ha); `FoldToAscii` resta per i nomi della mappa. In tutti e due i casi il carattere è **registrato una volta** nel log (`AETERNUM: font … has no glyph U+…`) e in `missing()` |
| A capo e «…» | tre funzioni diverse nelle schermate, una con taglio a byte | `wrap` e `ellipsize` nell'atlante: si spezza fra caratteri, mai dentro una sequenza UTF-8 |
| Senza OpenGL | impossibile | l'atlante si carica senza contesto GL (solo metriche): i test usano i caratteri veri |

**Compatibilità con le schermate esistenti.** Il gioco carica i suoi tre atlanti come prima, in `PixelHeight` e `FoldToAscii`: le dimensioni dei testi esistenti non cambiano. Cambiano due cose, volutamente, e vanno dichiarate:
- **le virgolette tipografiche, i trattini, «…» e l'euro** ora si vedono come tali anche nei testi esistenti (IM FELL li ha) invece di diventare ASCII; il segno meno U+2212 resta piegato perché IM FELL non lo ha, ed è registrato;
- **la crenatura si applica anche ai testi esistenti**: IM FELL ha una tabella di crenatura (per esempio «AV» −1,4 px e «To» −2,8 px a 40 px). Le coppie interessate si avvicinano di 1–3 pixel. Le misure usate per disporre le etichette della mappa usano la stessa crenatura, quindi restano coerenti con il disegno.

**Due scoperte.**
1. **La crenatura del prototipo 2.2 non era attiva.** Il prototipo usava `stbtt_GetCodepointKernAdvance`, che con Source Sans 3 restituisce sempre 0: la crenatura di quel carattere sta in lookup GPOS di tipo «extension» (tipo 9), che stb_truetype 1.26 non legge. Il rapporto 2.2 diceva «crenatura» fra le capacità del nativo: era vero per il codice, non per il carattere scelto. Ora `src/render/kerning.cpp` legge le coppie della funzione `kern` del GPOS (formati 1 e 2, anche dentro le extension), con ogni lettura controllata sulla dimensione del file. Prova: `UiFont.KerningIsAppliedAlikeInMeasureAndLayout` («AV» < «A» + «V» con Source Sans 3).
2. **Un difetto di stb_truetype 1.26** (`stbtt_PackFontRangesRenderIntoRects`): l'indice del glifo mancante di un intervallo viene riusato nell'intervallo successivo e legge oltre un intervallo più corto. Con i nuovi intervalli faceva cadere il gioco al caricamento dei caratteri (trovato con AddressSanitizer). Correzione senza toccare la libreria: un intervallo per chiamata.

## 4. Disegno: `render::MapRenderer`

| Richiesta | Fatto |
|---|---|
| Pila di ritagli annidati con intersezione | `push_overlay_clip` / `pop_overlay_clip`; ogni ritaglio è già intersecato con quelli sotto; `overlay_clip()` dice l'area in vigore |
| Da unità logiche a pixel del framebuffer, densità compresa | `render::to_framebuffer(rect, scala)` e `render::scissor_box(rect, larghezza, altezza)`: origine in basso, pixel interi (quelli il cui centro è dentro), limitati al framebuffer |
| Stato GL ripristinato | lo stato dello scissor è letto a `begin_overlay` e rimesso a `end_overlay`; un ritaglio dimenticato non passa al fotogramma dopo |
| Rettangoli arrotondati efficienti | `overlay_rounded_rect` e `overlay_rounded_frame`, nello stesso lotto delle altre forme (nessuna chiamata di disegno in più); segmenti per angolo dal raggio (da 2 a 8) |
| Ritaglio condiviso con il test dei clic | `render::ClipRect` è anche `ui::Rect`: un'area cliccabile registrata dentro un ritaglio è tagliata dallo stesso rettangolo (§6) |
| Mappa geografica invariata | il disegno della mappa non è toccato; con nessun ritaglio impostato la sovrapposizione si comporta come prima |
| Prove | `UiClip.*` (intersezione, conversione a 150%, mezzo pixel, bordi) e `UiFrame.LayersAreReplayedInOrderAndClipsBalanced` |

Aggiunte al caricatore GL: `glScissor`, `glIsEnabled`.

## 5. La libreria `src/ui`

**Contesto** (`ui::Context`, modalità immediata con stato trattenuto):
- `UiStateStore`: scorrimenti, valori, menu aperti per identificativo stabile;
- `OverlayStack`: le finestre modali aperte, dal basso;
- `FocusManager`: ordine di Tab, focus visibile, focus chiuso dentro la modale e restituito quando si chiude;
- `InputRouter`: chi riceve un evento, sulle aree del fotogramma precedente;
- `begin_frame(larghezza_px, altezza_px, scala, ora)` / `end_frame(tela)`: i comandi di ogni livello sono riprodotti in ordine, con un `flush` fra un livello e l'altro.

**Unità.** I componenti lavorano in unità logiche dei token. La scala effettiva (densità dello schermo per scala dell'utente; nel gioco `hud_.scale`) è applicata una volta sola dalla tela. Il testo è cotto alla dimensione in pixel a cui è disegnato, quindi resta nitido a ogni scala.

**Layout** (`ui::arrange`): righe e colonne con base, crescita, restringimento fino al minimo, massimo; spaziatura e margini dai token; allineamento lungo e attraverso. Quando neppure i minimi entrano, il risultato lo dice (`overflow`) invece di sovrapporre in silenzio. Più gli aiuti `take_top/bottom/left/right`, `inset`, `centered`.

**Componenti:**

| Componente | Nome | Note |
|---|---|---|
| Tema | `ui::Theme` | dai token; rifiuta un file senza un token usato dai componenti o con una coppia di contrasto che nomina un colore inesistente; un token sconosciuto in esecuzione è registrato e disegnato magenta |
| Testo | `label`, `paragraph` | taglio con «…» e tooltip con il testo intero; a capo UTF-8 |
| Pulsante | `button` | Primary, Secondary, Danger, Quiet; selezionato; icona; spento con motivo nel tooltip |
| Schede | `tab_bar` | quelle che entrano in ordine, le altre nel menu «Altre»; la scheda attiva è sottolineata (forma, non solo colore) |
| Area scorrevole | `begin_scroll` / `end_scroll` | rotella, barra, ritaglio della vista |
| Lista | `list` | solo le righe visibili, righe parziali tagliate ai bordi |
| Pannello | `panel` | prende tutti i clic sulla sua area, anche i vuoti |
| Cornice | `frame_box` | cornice dei documenti (pergamena) o del pannello |
| Tooltip | `Context::tooltip` | dopo 0,35 s, dentro la finestra, non prende clic |
| Modale e conferma | `begin_modal`/`end_modal`, `confirm` | velo, focus predefinito sulla risposta sicura, Esc annulla, clic sul velo senza effetto |
| Avviso | `Context::toast` | con tono (bordo colorato più testo), scade, non prende clic |
| Icona | `Context::icon` | tratti sulla griglia di 24 unità; senza insieme di icone disegna un riquadro, mai niente |
| Grafico minimo | `line_chart`, `bar_chart` | linea dello zero quando l'intervallo la attraversa |
| Cursore e numero | `slider`, `number_input` | mouse e tastiera; sempre dentro l'intervallo |

**Icone Lucide** (ISC): play, pause, fast-forward, chevron-left, chevron-right, x, check, triangle-alert («alert»), plus, minus, circle-x («close» come cerchio; la «x» semplice è `x`).
- Release `lucide-static` 0.460.0 dal registro npm. L'impronta SHA-512 dell'archivio coincide con quella del registro.
- Convertite da `icon-nodes.json` in polilinee da `tools/ui_design/lucide_to_json.js`, che segue path, archi, curve, rettangoli arrotondati e cerchi senza cambiarne la forma.
- File: `assets/ui/icons/lucide.json` (registra versione, fonte e SHA-512) e `assets/ui/icons/LICENSE-lucide.txt`.
- Registrate in `ASSETS_LICENSES.md` e `THIRD_PARTY.md`.

## 6. Regole dell'input e U14

**Le regole**, ciascuna con il suo test in `tests/test_ui.cpp`:
1. Il livello più alto con un'area sotto il puntatore riceve l'evento; a parità di livello, l'ultimo disegnato (`TopLayerFirstAndTooltipsTakeNothing`).
2. Una modale blocca tutto, mouse e tastiera (`ModalBlocksEverythingAndKeepsTheFocus`).
3. Le aree vuote di un pannello non arrivano alla mappa (`PanelTakesItsEmptyAreasAndTheMapGetsTheRest`).
4. Tooltip e avvisi non prendono clic (`TopLayerFirst…`, `ToastsShowAndExpireWithoutTakingClicks`).
5. Focus visibile; Tab e Maiusc+Tab; Invio e Spazio attivano (`KeyboardFocusIsDrawnAndActivates`).
6. Esc chiude la cosa più in alto: un menu aperto, poi la modale (come Annulla), poi il focus visibile. Altrimenti il tasto è del gioco (`TabsThatDoNotFit…`, `ModalBlocks…`).
7. Area disegnata, area ritagliata e area cliccabile sono lo stesso rettangolo (`ClickAndHitAreasAreClippedLikeTheDrawing`).

**Tasti lasciati al gioco.** Spazio (pausa), Invio, frecce: l'interfaccia li prende **solo** quando il focus da tastiera è visibile o una modale è aperta. Un tasto che l'interfaccia non prende non viene neppure visto dai componenti: un difetto trovato da un test e corretto.

**U14 corretto e verificato con clic reali.**
- **Correzione.** I pannelli che non bloccavano (registro, pannello dell'esercito, pannelli di battaglia e assedio, aiuto, pannello F3, legende politica, di revisione, diagnostica e dei mari) registrano la loro area in `panel_blockers_`.
- **Ordine dei clic.** I clic sui loro pulsanti passano per primi (`army_panel_click`); il resto dell'area non arriva più alla selezione della provincia, agli ordini col tasto destro, al cambio di proprietario con F3, alla rotella e al passaggio del mouse.
- **Il nuovo pannello sui componenti** blocca per costruzione (`ui::panel`).

**Prova** (`artifacts/phase-2.2b/u14/sessione_u14.txt`, partita veneziana dopo 180 giorni, 1600×900). La stessa sessione è stata eseguita con il gioco corretto e con una sua variante che spegne **solo** la correzione: copia dei sorgenti nella cartella temporanea, `over_panel` sempre falso, compilata a parte. Nessun file del repository è stato cambiato per la variante.

| Caso | Senza la correzione | Con la correzione | Stesso punto senza il pannello |
|---|---|---|---|
| Registro (J), clic a destra delle righe (665, 330) | seleziona **Württemberg** (WUR) | nessuna selezione | WUR |
| Pannello dell'esercito, clic a destra del testo (520, 290) | seleziona **Borgogna** (BOR) | nessuna selezione | BOR |
| Pannello della nazione sui componenti, area vuota (1300, 660) | resta Venezia | resta Venezia | Impero ottomano (OTT) |

- Con la correzione, **7 asserzioni su 7** superate (`expect-state`). *Corretto nella fase 2.2C: la prima stesura diceva «9 su 9», ma lo script ne contiene 7.*
- Registri: `sessione_u14_dopo.log` e `sessione_u14_prima_variante.log`; schermate nella stessa cartella.

## 7. Integrazione nel gioco

- **Un contesto per la scena mappa.** Gli eventi passano prima dal contesto, poi al resto. Ciò che il contesto disegna è riprodotto sopra l'HUD nativo alla fine di `draw_hud`. Quando nessun componente è disegnato non prende niente: il gioco si comporta come prima.
- **Il pannello della nazione sui componenti** con `--ui-components`, o con il comando di script `ui components on`. Per difetto il gioco usa il pannello di prima: la sostituzione delle schermate è delle fasi 2.3–2.7.
  - Stesso view model: la costruzione della scheda è estratta in `prepare_state_card`, usata da tutti e due i pannelli.
  - Stesso percorso delle azioni: la funzione `run_card_button` è estratta da `state_card_click` e chiama `game::run_card_action`, `sim::political_action` e le azioni di vista come prima.
  - Contenuto: intestazione con colore politico, nome (IM FELL), tipo e governo; schede con «Altre»; pagina scorrevole con sezioni, righe, note, grafici dell'evoluzione e azioni; pulsanti spenti con il motivo nel tooltip.
- **Verifica delle 12 schede** (comando di script `ui audit`, `artifacts/phase-2.2b/sessione_2_2b.log`): **12 schede, 41 azioni del view model, 41 pulsanti disegnati, 0 mancanti; 18 azioni spente, tutte con il motivo.**
  - Per scheda: Politica 8 (1 spenta), Economia 14 (6), Commercio 13 (5), Guerra 6 (6); le altre otto senza azioni.
- **Un'azione vera dal nuovo pulsante:** «Recluta Fanteria» (scheda Economia) → `Fatto: addestramento di Fanteria a venezia: 10,0 duc., pronta tra 60 giorni`. Un clic su «Recluta Artiglieria», spenta, non aggiunge voci al registro della simulazione (274 voci prima e dopo).
- **Nuovi comandi di script** (`docs/editor.md`): `ui components|click|key|status|audit`, `expect-state any`, `wait MS`.

## 8. RmlUi

- `AETERNUM_WITH_RMLUI` è **spento per difetto** nel `CMakeLists.txt`.
- **Le cartelle di build già configurate** (`build/ci`, `build/release`) tengono **acceso** il valore nella loro cache: lì il prototipo e i suoi 10 test `RmlUi.*` continuano a essere compilati ed eseguiti.
- `--rmlui` e F7 funzionano solo con il nuovo `--developer`. Senza, `--rmlui` stampa che serve `--developer`, e F7 non fa nulla.
- Il comando di script `rml` resta, per le prove automatiche.
- Niente è stato rimosso. Lo stato è annotato in testa a `docs/rmlui-evaluation.md`.

## 9. Migrazione dei colori

**Metodo.** La 2.2 aveva abbinato ogni colore al token più vicino: 114 sotto ΔE 10, 57 fra 10 e 25, 8 oltre. Il brief chiede di migrare per ruolo, non per vicinanza. La classificazione per ruolo d'uso (`tools/ui_design/legacy_roles.js`, tabella in [PHASE_2_2B_COLOR_MIGRATION.md](PHASE_2_2B_COLOR_MIGRATION.md)) mostra che **il colore più vicino ha spesso un ruolo diverso**:
- il testo chiaro dei pannelli è più vicino alla pergamena (`surface.document`) che a `text.primary`;
- i fondi dei pannelli sono più vicini a `surface.sunken` (campi e liste) che a `surface.primary`.

| Classe | Colori | Che cosa succede |
|---|---:|---|
| Migrati: ruolo uguale al token più vicino e ΔE sotto 10 | 6 | ora riferiscono il token: `style::kParchment`, `kInk`, `kGoodInk`, `kBadInk`, il testo della legenda politica, il fondo della minimappa |
| Stesso ruolo, ΔE 10 o più | 11 | cambiamento visibile: con la loro schermata |
| Ruolo diverso dal token più vicino | 63 | vanno al token del loro ruolo con la loro schermata |
| Da decidere: nessun token ha il ruolo | 7 | il vino di ciò che è attivo, l'ombra, il bronzo del passaggio del mouse, il secondo tono della pergamena, il pulsante spento su pergamena |
| Colori dei dati della mappa | 69 | **restano**: etichette, capitali, eserciti, percorsi, colori di revisione e dei mari, miniature |
| Strumenti di sviluppo | 23 | restano: editor, pannello F3, legende di revisione, diagnostica e mari |
| **Totale** | **179** | |

**Perché la migrazione dei 114 non è stata fatta come numero.** Applicare «il più vicino» avrebbe dato ruoli sbagliati: testo colore pergamena, pannelli colore campo. Applicare «il ruolo» ai 81 rimanenti cambia l'aspetto di ogni schermata, che è lavoro delle fasi 2.3–2.7, una schermata alla volta. La tabella dice per ciascuno il token di destinazione.

**Effetto visibile della migrazione fatta.** La pergamena del pannello di prima diventa `#D8C9A8` (era `#EADCBA`) e il suo inchiostro `#292725`: un tono più scuro e meno caldo, la tavolozza approvata.

**La tavolozza C++** (`src/ui/palette.hpp`) è generata dai token. Il test `UiTheme.GeneratedPaletteMatchesTheTokens` impedisce che i due divergano.

## 10. Il prototipo della 2.2 ricostruito su `src/ui`

- `ui22_native` ora è `prototype/ui22/native/main_ui.cpp` sopra `aeternum_ui`.
- La versione della 2.2 resta compilabile come `ui22_native_v22`. Nessun file della 2.2 è stato sovrascritto: è cambiato solo `CMakeLists.txt` del prototipo, con un target in più e il vecchio rinominato, più il README.

| Eseguibile | Prova d'input (24 controlli, eventi SDL veri) |
|---|---|
| `ui22_native` (src/ui) | **24/24** |
| `ui22_native_v22` | **24/24** |
| `ui22_rmlui` | **24/24** |

**Corretto durante la prova:** nei pulsanti compatti delle velocità l'icona e il numero non entravano, e le velocità 2–5 sembravano uguali. Ora mostrano il numero. Il componente, quando l'etichetta non entra, la mette nel tooltip.

## 11. Verifiche

| Prova | Esito |
|---|---|
| Test nuovi della base UI (`Ui*`: UTF-8, caratteri, corpus, ritaglio, layout, tema, tavolozza, icone, input, modale, scorrimento, fotogramma) | **31/31** superati, build CI |
| Test nuovo delle opzioni (`Options.DeveloperModeAndInterfaceComponents`) | superato |
| Corpus della localizzazione (`UiFont.LocalisationCorpusIsCovered`): ogni carattere di `it.json` e `en.json` in Source Sans 3 Regular e Semibold | superato |
| 50 test UI esistenti (`Hud.*:MainMenu.*:StartScreen.*:RmlUi.*:PoliticalMap*.*:StateLabels*.*`) | **50/50** superati, sia nella build CI sia nella Release |
| Suite completa CI (avvisi trattati come errori) | **1.333 eseguiti: 1.332 superati, 1 saltato** (il test GRIB, senza `AETERNUM_GRIB_SAMPLE`), 0 falliti; 500 s di CPU |
| Suite completa Release | **1.333 eseguiti: 1.332 superati, 1 saltato** (GRIB), 0 falliti; 454 s di CPU |
| Prototipo, 24 controlli | 24/24 (§10) |
| U14 con clic reali | 7/7 asserzioni (corretto nella 2.2C: la prima stesura diceva 9/9); difetto riprodotto con la correzione spenta (§6) |
| Azioni delle 12 schede | 41/41 pulsanti, 18 spente tutte con motivo, un'azione eseguita (§7) |
| Script del gioco | `sessione_2_2b.txt` e `sessione_u14.txt` terminati con codice 0 |

**Schermate** (`artifacts/phase-2.2b/`):
- `game/`: il pannello di prima dopo la migrazione dei colori; il pannello sui componenti a 1280×720, 1600×900, 1920×1080, 2560×1440, il menu «Altre», il focus da tastiera, la scheda Economia con le azioni;
- `prototype/`: 4 risoluzioni, densità 150% simulata, scala 85% e 150%, modale, inglese;
- `u14/`: i tre casi, con e senza la correzione.

**Densità reale di Windows al 150%: non provata.** Richiede di cambiare un'impostazione del sistema. È provata solo in simulazione (`--display-scale 1.5` del prototipo), e la conversione da unità logiche a pixel è coperta dai test (`UiClip.ScissorBoxIsFramebufferPixelsFromTheBottom`, `UiFrame.ScaleTurnsPixelsIntoLogicalUnits`).

## 12. Riserve (non sono fatti verificati)

1. **Windows al 150% reale non provato** (§11).
2. **Migrazione dei colori parziale per scelta:** 6 su 179 migrati; 81 colori dell'interfaccia hanno il ruolo e il token assegnati ma cambiano con la loro schermata; 7 aspettano un token nuovo (§9).
3. **Il pannello sui componenti è dietro un flag.** Il gioco per difetto usa ancora il pannello di prima. Nel nuovo mancano gli stemmi delle relazioni cliccabili e la mappa del territorio dell'intestazione, che il pannello di prima ha.
4. **Cambiamenti visibili nei testi esistenti:** crenatura di IM FELL e punteggiatura tipografica reale (§3). Non misurati su ogni schermata; nelle schermate fatte non ho visto testi che escono dai loro spazi.
5. **Cifre tabellari (`tnum`) ancora assenti:** servirebbe uno shaper. La crenatura GPOS c'è, la sostituzione di glifi no.
6. **Nessuna finestra modale del gioco usa ancora `confirm`:** il componente è provato nei test e nel prototipo. Le conferme del gioco sono della 2.3 e seguenti, e le schermate della 2.3 non sono state fatte, come chiesto.
7. **Le cartelle di build esistenti hanno ancora RmlUi acceso** nella cache (§8). Una build nuova lo ha spento.
8. **U13** (pulsanti dell'esercito fuori dal pannello) **è ancora visibile** nelle schermate di U14: è della fase 2.9.

## 13. Criteri di accettazione

| Criterio | Esito |
|---|---|
| Base integrata nel gioco | **Sì**: `aeternum_ui` collegato, contesto nella scena mappa, eventi instradati, pannello sui componenti dietro un flag |
| Correzioni di `FontAtlas` e `MapRenderer` | **Sì** (§3, §4) |
| Componenti testati | **Sì**: 31 test unitari, prototipo 24/24 |
| View model funzionanti | **Sì**: stesso `StateCard`, 41/41 azioni, percorso `run_card_action` |
| Schermate a 4 risoluzioni | **Sì** per il gioco e per il prototipo; il 150% reale no |
| U14 verificato | **Sì**, con clic reali e con il difetto riprodotto a correzione spenta |
| CI e Release verdi | **Sì**: 1.332 superati e 1 saltato (GRIB) in entrambe; erano 1.300 + 1 alla fase 1.8, più 32 test nuovi |
| Rapporto che separa fatti e riserve | **Sì** (§12) |

**Verdetto: completata con riserve.**

## 14. Stato Git

| Voce | Valore |
|---|---|
| Commit, branch | `68796ca`, `main` |
| Voci | 292: 98 modificate (erano 84), 194 non tracciate (erano 185) |
| In stage | 0 |

**File tracciati modificati in questa fase** (alcuni erano già modificati prima):
- radice: `CMakeLists.txt`, `ASSETS_LICENSES.md`, `THIRD_PARTY.md`;
- `src/CMakeLists.txt`, `src/render/{CMakeLists.txt, font.*, gl.hpp, map_renderer.*}`;
- `src/app/{CMakeLists.txt, application.*, army_ui.cpp, editor_mode.cpp, hud_ui.cpp, options.*, panel_ui.cpp, politics_ui.cpp, sea_ui.cpp, style.hpp}` e `src/app/war_ui.cpp`, non tracciato;
- `tests/{CMakeLists.txt, test_options.cpp}`;
- `docs/{editor.md, rmlui-evaluation.md}`.

**File nuovi:**
- `src/ui/` (18 file, compreso il suo `CMakeLists.txt`), `src/render/{clip.*, kerning.*}`, `src/app/ui_components.cpp`;
- `tests/test_ui.cpp`;
- `assets/ui/icons/{lucide.json, LICENSE-lucide.txt}`;
- `tools/ui_design/{lucide_to_json.js, tokens_to_cpp.js, legacy_roles.js}`;
- `prototype/ui22/native/main_ui.cpp`;
- `artifacts/phase-2.2b/` (script, registri, schermate);
- `docs/reports/gui/PHASE_2_2B_{REPORT, COLOR_MIGRATION}.md`.

**Fuori dal repository, cartelle ignorate o temporanee:**
- `build/downloads22b/` (archivio Lucide);
- `build/shots22b/` (BMP);
- la variante per U14 nella cartella temporanea della sessione.

**Nessun file cancellato. Nessun commit o push. Nessun processo lasciato attivo.**
