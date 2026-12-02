# Valutazione di RmlUi (fase UI-1)

> **Stato dopo la fase 2.2b (9 novembre 2026).** La fase 2.2 ha scelto i componenti nativi
> ([PHASE_2_2_ARCHITECTURE_DECISION.md](reports/gui/PHASE_2_2_ARCHITECTURE_DECISION.md)); il prototipo resta come
> riferimento, non rimosso. `AETERNUM_WITH_RMLUI` è **spento per impostazione predefinita** (le cartelle di build già
> configurate tengono il valore della loro cache); quando è acceso, `--rmlui` e il tasto **F7** funzionano solo con
> `--developer`. Il comando di script `rml` resta disponibile per le prove automatiche.

Prova tecnica controllata, 27 ottobre 2026: un prototipo di interfaccia con
[RmlUi](https://github.com/mikke89/RmlUi) dentro AETERNUM, sulla stessa
finestra SDL3 e sullo stesso contesto OpenGL 3.3, **spento per impostazione
predefinita**. Non sostituisce l'interfaccia del gioco: è un modo di prova
attivabile (`--rmlui`, tasto **F7**, comando di script `rml on`). Tutte le
verifiche sono locali (Windows 11, Clang 23 di llvm-mingw, Intel UHD 770): la CI
remota non è mai stata eseguita.

## 1. Analisi preliminare (prima del codice)

Letti `FOUNDATION_AUDIT.md`, `ROADMAP.md`, `docs/architecture.md` e il codice.
Build iniziale ufficiale (`scripts/build.ps1`): `ci` e `release` verdi, 397/397
test, validatori invariati.

| Elemento | Com'è davvero nel codice | Conseguenza per RmlUi |
|---|---|---|
| Scene | `Application::Scene` {Menu, Map} nello stesso ciclo (`application.cpp`) | il prototipo vive solo nella scena della mappa |
| Ciclo SDL3 | un solo `while (running_)`: `SDL_PollEvent` → `handle()`, `frame()`, `SDL_GL_SwapWindow` | nessun secondo ciclo né seconda finestra: RmlUi entra in `handle()` e alla fine di `frame()` |
| Contesto e loader OpenGL | 3.3 core con MSAA 4×; loader proprio e minimo (`render/gl.hpp`, solo le funzioni usate, via `SDL_GL_GetProcAddress`) | il renderer GL3 di RmlUi ha un suo loader (glad): i due convivono, con simboli separati |
| Testo | stb_truetype in atlanti propri (`render/font.*`), font IM FELL (OFL) in `assets/fonts/` | RmlUi usa FreeType sugli stessi file TTF: nessun font di RmlUi |
| Texture | `heraldry::decode_image` (stb_image) per PNG e JPEG degli stemmi | il renderer di RmlUi legge solo TGA: il gioco gli passa il proprio decodificatore |
| Input | `handle()`: menu, editor, poi un `switch` con pressione e rilascio, trascinamento, rotella, tasti; i pannelli nativi decidono a mano se un clic è loro (`state_card_click`, `army_panel_click`, …) | RmlUi dice se ha usato un evento; il gioco smette di propagarlo solo in quel caso |
| HUD | disegno immediato in `draw_hud()` (rettangoli e testo in overlay), barra in `draw_top_bar`, scheda in `draw_state_card` | con il prototipo acceso barra e scheda native non si disegnano; tutto il resto sì |
| Screenshot | `save_screenshot` disegna in un framebuffer offscreen | il renderer di RmlUi compone sempre sul framebuffer 0: serve un adattamento |
| Build | FetchContent con versione e SHA-256 fissati, archivi grandi in `.deps/` | stesso metodo per RmlUi e FreeType |

## 2. RmlUi e dipendenze scelte

| | Scelta | Verifica |
|---|---|---|
| Versione | **RmlUi 6.3**, tag del 22 agosto 2026, ultima stabile (6.2 gennaio 2026, 6.1 aprile 2025, 6.0 agosto 2024); niente `master` | elenco delle release su GitHub |
| Archivio | `https://github.com/mikke89/RmlUi/archive/refs/tags/6.3.tar.gz`, 3,98 MB | SHA-256 `d977298bb6147610e5984d5db85ddf284020d655a8713913f6982074f1dbdede` calcolato sullo scaricamento (GitHub non pubblica un hash per gli archivi dei tag) |
| Licenza | MIT; inclusi robin_hood e itlib (MIT) e l'header glad del backend (licenza Khronos in stile MIT) | `LICENSE.txt` e intestazioni dei file |
| C++ | C++17 richiesto da RmlUi; il progetto è C++20 | compila con `-Werror` nel nostro codice (le intestazioni di RmlUi sono `SYSTEM`) |
| SDL3 | supportato dalla 6.1 (`RMLUI_SDL_VERSION_MAJOR=3`); la 6.2 corregge il DPI dei backend SDL3 | changelog |
| OpenGL 3 | `RmlUi_Renderer_GL3.cpp` (core 3.3, glad incluso) | caricato e funzionante: «Loaded OpenGL 3.3» |
| Font | motore FreeType: **FreeType 2.13.3** (FTL, citazione obbligatoria, vedi `THIRD_PARTY.md`), dal sito ufficiale | SHA-256 `0550350666d427c74daeb85d5ac7bb353acba5f76956395995311a9c6f063289` calcolato sullo scaricamento; zlib, bzip2, PNG, HarfBuzz, Brotli spenti |
| Immagini | nessuna dipendenza nuova: stb_image del gioco | — |
| Asset di RmlUi | **nessuno**: niente font, immagini, esempi, campioni | `RMLUI_SAMPLES OFF`; si usano gli IM FELL (OFL) già nel repository |
| Aggiornamento | cambiare tag e SHA-256 in `cmake/AeternumDependencies.cmake`; se la riga adattata del renderer cambia, la configurazione si ferma con un errore esplicito | — |
| Compatibilità CMake | il `CMakeLists.txt` di FreeType 2.13.3 chiede le policy di CMake 3.0…3.5; CMake 4.4 lo segnala su stderr e `scripts/build.ps1` si ferma su stderr. I soli file di FreeType sono configurati con `CMAKE_POLICY_VERSION_MINIMUM 3.10` (la variabile `CMAKE_WARN_DEPRECATED` non funziona più, policy CMP0218) | primo `build.ps1 -Preset ci` fallito per questo, corretto senza toccare lo script |
| CI | la chiave della cache di `.deps/` è l'hash di `AeternumDependencies.cmake`: gli archivi nuovi entrano da soli; i job che compilano solo il validatore non scaricano RmlUi | — |

L'opzione CMake `AETERNUM_WITH_RMLUI` (predefinita ON per questa prova) toglie
tutto: con OFF non si scaricano né compilano RmlUi e FreeType e il gioco è
quello di prima (verificato, §8).

## 3. Architettura dell'integrazione

```
  SDL_Event ──► Application::handle ──► rml_handle ──► RmlUiManager (Process*)
                       │                    │ usato dall'interfaccia? sì: fine
                       ▼                    ▼ no
                 mappa, scheda, eserciti (come prima)

  frame(): mappa ─► HUD nativo (senza barra e scheda) ─► rml_frame
           rml_frame: HudView dallo stato (solo se è cambiato) ─► Update ─► BeginFrame/Render/EndFrame
```

| Componente | File | Compito |
|---|---|---|
| `ui_rml::RmlUiManager` | `src/ui_rml/rml_ui.*` | inizializzazione e chiusura di RmlUi, font, documento RML e foglio RCSS, contesto, modello dati `hud`, tooltip, input (restituisce se l'evento è stato usato), ridimensionamento e DPI, aggiornamento e disegno; **non conosce SDL né OpenGL**: riceve un `RenderInterface` e un `SystemInterface` |
| `ui_rml::HudView` | `src/ui_rml/hud_view.*` | ciò che il documento mostra, costruito solo con le funzioni esistenti (`forecast`, `provinces_held`, `regiments_of`, `regiment_limit`, `military_upkeep`, `enemies_of`, i campi di `world::Nation`); non è un secondo modello delle nazioni |
| Collegamento al gioco | `src/app/rml_prototype.cpp` | piattaforma SDL e renderer GL3 ufficiali di RmlUi, `LoadTexture` con `heraldry::decode_image`, eventi SDL → gestore, azioni dei pulsanti → orologio e selezione del gioco |
| Backend | `aeternum_rmlui_backend` (CMake) | `RmlUi_Platform_SDL.cpp` com'è e una copia di `RmlUi_Renderer_GL3.cpp` con una riga cambiata |
| Documento | `assets/ui/rml/prototype.rml`, `prototype.rcss` | barra, pannello, tooltip; nessun numero nel markup |

Scelte:

- **Una sola finestra, un solo ciclo, un solo contesto**: niente
  `RmlUi_Backend_SDL_GL3.cpp`, che crea la propria finestra.
- **Stato OpenGL**: `BeginFrame` del renderer salva lo stato (blend, stencil,
  scissor, viewport, programmi) ed `EndFrame` lo ripristina; il disegno di
  RmlUi viene dopo l'HUD nativo, quindi la mappa del frame seguente parte
  dallo stato salvato. In uscita `glGetError` resta 0 (lo controlla
  `Application::run`).
- **Adattamento minimo del renderer**: `EndFrame` compone nel framebuffer 0.
  La copia in `build/…/generated/rmlui/` compone nel framebuffer legato
  all'inizio del frame (`aeternum_rmlui_output_framebuffer()`), così gli
  screenshot offscreen contengono l'interfaccia. La configurazione fallisce se
  la riga non c'è più. Il renderer principale della mappa non è toccato.
- **Nessuna allocazione inutile**: contesto e documento creati una volta; la
  vista si ricostruisce solo quando cambia la data, il registro, la pausa, la
  velocità o lo Stato selezionato; RmlUi aggiorna solo se le variabili sono
  segnate come cambiate.
- **Chiusura**: `rml_stop()` distrugge gestore (che chiama `Rml::Shutdown`),
  renderer e interfaccia di sistema, in quest'ordine, prima del contesto
  OpenGL (distruttore di `Application`).

## 4. Il prototipo

Barra superiore (dentro la cornice nativa, 40 dp):

| Elemento | Fonte | Tooltip |
|---|---|---|
| Stemma e nome dello Stato selezionato, altrimenti di quello giocato | `world::Nation::name`, `game::card_symbol` | perché quello Stato |
| Tesoro e saldo previsto | `CountryEconomy::treasury`, `forecast().balance()` | entrate, uscite, saldo del mese scorso |
| Entrate | `forecast().income()` | tasse e produzione |
| Stabilità | `CountryEconomy::stability` | scala e effetto per punto da `economy.json` |
| Sviluppo | `total_development` | ruolo nelle entrate e nel limite dei reggimenti |
| Reggimenti / limite | `regiments_of`, `regiment_limit` | eserciti, addestramenti, mantenimento |
| Uomini | **non implementato**, scritto così | perché: nessun dato di popolazione |
| Data | `format_it(state.date())` | quando avanza |
| Pausa | `SimulationClock::toggle_pause` | che cosa fa il clic alla velocità corrente |
| Velocità (una tacca per velocità di `time.json`) | `SimulationClock::set_speed` | nome e giorni al secondo |

Pannello nazionale (a destra, sostituisce la scheda nativa mentre il prototipo
è acceso): stemma, nome, forma di governo, affidabilità dei dati (bozza e
certezza), capitale, sovrano (con tooltip su regno e certezza), province, «Giocato
da te»; schede **Economia** (tesoro, saldo, entrate e uscite voce per voce,
debito, stabilità), **Esercito** (reggimenti, eserciti, addestramenti,
mantenimento, comandanti, guerre), **Diplomazia** disattivata con il tooltip
«non implementata». Il pulsante × chiude la selezione con la funzione della
scheda nativa.

I pulsanti non cambiano nulla da soli: passano `pause`, `speed:N` o `close` al
gioco, che usa le stesse funzioni dei tasti (Spazio, PagSu/PagGiù, Esc).

## 5. Input

- `pointer-events: none` sul `body` (proprietà ereditata) e `auto` su barra e
  pannello: solo i pannelli prendono il mouse.
- Pressione, rilascio e rotella: se RmlUi li usa (`Process*` restituisce
  «consumato», o il cursore è su un pannello per la rotella) il gioco si ferma
  lì; altrimenti l'evento prosegue identico a prima. Un rilascio su un pannello
  chiude un trascinamento iniziato sulla mappa.
- Movimento: arriva sempre anche alla mappa (un trascinamento continua sopra un
  pannello); l'evidenziazione delle province si spegne sotto i pannelli.
- Tasti: passano a RmlUi, che non li ferma (nessun elemento prende il fuoco):
  scorciatoie della mappa invariate.
- Le etichette della mappa evitano il pannello come evitano la scheda nativa.

## 6. Test e verifiche

`tests/test_rmlui.cpp`, 10 test, senza finestra: un `RenderInterface` che conta
geometrie e texture vive e un `SystemInterface` che registra ogni errore o
avviso di RmlUi (un errore di sintassi in RML o RCSS fa fallire il test); dati
della campagna reale del 1444.

| Test | Verifica |
|---|---|
| `DocumentStyleAndFontsLoadWithoutAnyError` | documento, foglio di stile e due font senza errori; la barra misura 40 dp a 7 dp dal bordo |
| `ShutdownReleasesEveryTextureAndGeometryAndCanStartAgain` | due cicli completi: dopo `shutdown` 0 texture e 0 geometrie vive; un documento mancante è un errore, non un crash |
| `TheBarShowsTheRealDateAndTreasuryAndFollowsTheSimulation` | data e tesoro reali; dopo 31 giorni simulati cambiano; nessun ridisegno se lo stato non cambia |
| `TheViewComesFromTheModelAndSaysWhatIsMissing` | i valori coincidono con `forecast`, `provinces_held`, `regiment_limit`; «non implementato» per uomini e diplomazia |
| `ThePanelFollowsTheSelectedStateAndItsTabs` | Stato selezionato, schede, chiusura |
| `PauseAndSpeedButtonsGoThroughTheClockOfTheCampaign` | il clic usa l'orologio; tre tacche accese a velocità 3 |
| `OnlyThePanelsTakeTheMouseTheMapKeepsTheRest` | sulla mappa nulla viene preso; sulla barra sì; rotella sul pannello; tasti alla mappa |
| `TooltipsExplainWithRealNumbersAndGoAway` | il tooltip del tesoro contiene il tesoro reale e sparisce fuori dai pannelli |
| `LayoutFollowsTheWindowSizeAndPixelScale` | 1366×768, 1600×900, 1920×1080: niente fuori dalla finestra; pannello più stretto a 1366; scala 1,5 |
| `TheEmblemOfTheStateIsAnImageOfTheRepository` | lo stemma passa da `LoadTexture`; senza simbolo il segnaposto |

Partita reale (`artifacts/rmlui-prototype/sessione_rmlui.txt` e `.log`, comandi
`rml move-at|click-at|wheel-at SELETTORE` che mandano veri eventi SDL a
`handle()`), schermate in `artifacts/rmlui-prototype/`:

- clic sulla pausa: l'orologio parte e si ferma, la selezione sulla mappa resta
  Venezia (il clic non arriva alla mappa); clic sulla quarta tacca: velocità 4;
- rotella sul pannello: zoom invariato (120); sulla mappa: 144;
- clic sulla mappa fuori dai pannelli: seleziona Milano come sempre;
- 31 giorni simulati: data e tesoro aggiornati (45,1 → 50,7 ducati);
- scheda Esercito di Milano; finestra a 1366×768 e 1920×1080; × chiude la
  selezione; spegnimento: l'interfaccia nativa torna intatta; riaccensione.

Prestazioni (build `ci`, finestra nascosta, `--no-vsync`, 600 frame, vista
sull'Italia; due esecuzioni ciascuna):

| Misura | Interfaccia nativa | Prototipo RmlUi |
|---|---|---|
| Preparazione del frame sulla CPU, senza Stato selezionato | 2,63 e 2,56 ms | 2,91 e 3,24 ms |
| Preparazione del frame sulla CPU, Venezia selezionata | 2,20 e 2,35 ms | 2,90 e 2,74 ms |
| Tempo medio per frame, senza Stato selezionato | 14,97 e 13,98 ms | 14,09 e 13,92 ms |

Il prototipo costa circa **0,3–0,7 ms di CPU per frame**. Con Venezia
selezionata il tempo medio per frame è risultato molto più basso con RmlUi
(3,6–3,9 ms contro 12,9–13,8 ms): la differenza non è spiegata e con la
finestra nascosta il tempo totale non è affidabile, quindi **non è un
miglioramento dichiarato**. Primo frame dopo l'accensione: 12,6 ms (layout e
stemma).

Memoria: memoria privata del processo dopo 1 e dopo 21 accensioni e
spegnimenti nella stessa partita: 607,9 e 551,3 MB contro 559,4 e 555,9 MB.
Nessuna crescita oltre la variabilità tra esecuzioni identiche (~55 MB, che
nasconde perdite piccole); la verifica precisa è il conteggio delle risorse
nel test.

## 7. Problemi residui

- **Due loader OpenGL** (quello del progetto e glad di RmlUi) e **due motori di
  testo** (stb_truetype e FreeType): funziona, ma in un'adozione stabile
  andrebbe scelto un solo motore di testo; il rendering dei glifi differisce
  leggermente da quello nativo.
- La copia adattata del renderer va riverificata a ogni aggiornamento di
  RmlUi (la configurazione lo segnala).
- Il pannello e i tooltip usano il layout di RmlUi, ma le etichette e i
  pannelli nativi (registro, esercito) vengono ancora posizionati a mano:
  convivono, ma due sistemi di layout sono un costo di manutenzione.
- Tooltip con larghezza fissa (300 dp): un testo molto lungo va a capo, ma la
  posizione presume un'altezza massima.
- Scala dell'interfaccia: `dp` = pixel della finestra per pixel di disegno, come
  l'interfaccia nativa; con la scala dello schermo di Windows al 100 % vale 1.
  Il fattore dello schermo (`SDL_GetWindowDisplayScale`) non è usato, né da
  RmlUi né dal resto del gioco.
- Messaggi informativi di RmlUi («Loaded font face …») sul terminale.
- Linux e altri compilatori: non provati (la CI non è mai stata eseguita).

## 8. Esito delle build

Vedi il resoconto finale della fase per i risultati di `scripts/build.ps1` con
`ci` e `release`; la build con `-DAETERNUM_WITH_RMLUI=OFF` compila e passa i
test senza RmlUi né FreeType.

## 9. Valutazione

| Criterio | Esito della prova |
|---|---|
| Qualità e semplicità del layout | buona: barra, pannello a schede, tooltip e media query in circa 360 righe di RML/RCSS, contro le coordinate scritte a mano di `draw_state_card` |
| Facilità dei pannelli | buona: modello dati con `data-for`, `data-if`, `data-class-*`; le schede sono un'assegnazione nel markup |
| Integrazione con il ciclo di gioco | buona e isolata: due chiamate in `handle()` e `frame()`, nessun secondo ciclo |
| SDL3 e OpenGL | piattaforma SDL3 usata così com'è; renderer GL3 con una riga adattata (framebuffer) e il caricamento delle immagini sostituito (solo TGA) |
| Input | corretta con poco codice, grazie al valore di ritorno di `Process*`; ha richiesto `pointer-events` |
| Immagini e font | font del progetto senza problemi via FreeType; immagini solo tramite il decodificatore del gioco |
| Prestazioni | +0,3–0,7 ms di CPU per frame per barra e pannello |
| Dipendenze | due librerie compilate in più (RmlUi, FreeType), 6,6 MB di archivi, tempo di compilazione in più |
| Manutenzione | versioni bloccate; la copia adattata del renderer è un punto da seguire |
| Impatto sul codice esistente | piccolo: circa 30 righe in `application.cpp`, 1 in `atlas_ui.cpp`, i comandi di script; tutto rimovibile con un'opzione |
| Licenze | compatibili (MIT, FTL con citazione) |

**Voto all'utilità concreta di RmlUi per AETERNUM: 7/10.** Mantiene ciò che
promette per i pannelli densi di informazioni: layout, tooltip e schede si
scrivono in modo molto più rapido del disegno immediato attuale, e
l'integrazione con finestra, contesto e input esistenti è riuscita senza
toccare la mappa. Non vale di più perché porta due dipendenze compilate, un
secondo motore di testo e un secondo loader OpenGL, una modifica locale del
renderer da mantenere, e perché la prova copre due elementi, non un'intera
interfaccia (menu, editor, finestre modali non sono state provate).

| Alternativa | Vantaggi | Svantaggi | Giudizio |
|---|---|---|---|
| A. RmlUi come sistema principale | un solo modo di costruire l'interfaccia; layout e stili dichiarativi ovunque | riscrivere menu, editor, scheda, pannelli; due motori di testo finché quello nativo resta per le etichette della mappa; rischio su un'interfaccia che oggi funziona | prematura: non giustificata da una prova su due elementi |
| B. RmlUi per i pannelli complessi | il vantaggio misurato (pannelli, schede, tooltip) dove serve; mappa, etichette e menu restano nativi | due sistemi di interfaccia da mantenere; serve una regola chiara su chi disegna cosa | **raccomandata**, a condizioni (sotto) |
| C. Interfaccia attuale, RmlUi solo come riferimento | nessuna dipendenza nuova | i pannelli futuri (diplomazia, guerra, tecnologia) resterebbero costosi da scrivere a mano | ragionevole se si vuole ridurre le dipendenze |

**Raccomandazione: B**, introdotta per gradi. Prima di adottarla stabilmente:
(1) una CI verde su Windows e Linux con RmlUi; (2) un solo motore di testo per
l'interfaccia (FreeType anche per i pannelli nativi, o un font engine RmlUi su
stb_truetype) oppure l'accettazione esplicita dei due; (3) la prima
sostituzione vera: la scheda dello Stato, con le stesse azioni della scheda
nativa. Finché queste condizioni non ci sono, il prototipo resta spento e
l'interfaccia del gioco è quella nativa. **RmlUi non è adottato**: esiste solo
questo prototipo isolato.
