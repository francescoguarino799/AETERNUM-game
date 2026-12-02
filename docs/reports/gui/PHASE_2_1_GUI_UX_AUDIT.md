# Fase 2.1: audit della GUI e architettura UX

Documenti collegati:
- [PHASE_2_1_SCREEN_INVENTORY.md](PHASE_2_1_SCREEN_INVENTORY.md): le 33 schermate, una per una;
- [PHASE_2_1_DATA_UX_MATRIX.md](PHASE_2_1_DATA_UX_MATRIX.md): i dati e le azioni della simulazione disponibili per la GUI;
- [PHASE_2_1_UX_ARCHITECTURE.md](PHASE_2_1_UX_ARCHITECTURE.md): la struttura futura.

**Legenda delle affermazioni:**

| Sigla | Significato |
|---|---|
| **V** | verificato nel codice o nella documentazione, con file e riga |
| **D** | derivato da fatti verificati |
| **S** | stimato |
| **DV** | da verificare: richiede di avviare il gioco, che questa fase non autorizza |
| **NI** | non implementato, assenza accertata |

I percorsi sono relativi alla cartella del repository.

**Metodo.**
- Lettura del codice di `src/app` (19 file, 9.000 righe), `src/game` (40 file, 7.510 righe), `src/render` (11 file, 2.089 righe) e `src/ui_rml` (4 file, 546 righe), e delle intestazioni della simulazione in `src/sim` e `src/world`.
- Quattro letture parallele, per area, e poi un controllo diretto delle affermazioni principali (§7).
- Documentazione: `docs/interface.md`, `docs/main-menu.md`, `docs/start-screen.md`, `docs/rmlui-evaluation.md`, `ASSETS_LICENSES.md`.
- Evidenza visiva: solo le schermate già archiviate in `artifacts/` (`ui-redesign`, `start-screen`, `phase-2.9`, `rmlui-prototype`), tutte del 27 ottobre 2026 e quindi **precedenti** a parte del codice attuale.
- Il gioco non è stato avviato.

## 1. Sintesi

**La GUI attuale è un'interfaccia funzionale disegnata in modalità immediata, senza un sistema di componenti.**
- **Punto di forza:** collega già quasi tutta la simulazione. Il pannello della nazione ha fino a 12 schede, e ogni pulsante chiama una funzione reale del motore, e non ci sono pulsanti morti (V).
- **Punto debole:** è costruita schermata per schermata, con misure in pixel, colori e corpi del testo sparsi nel codice, nessun widget riutilizzabile, nessuna finestra modale e nessun sistema di notifiche adeguato.

**Che cosa c'è:**

| Categoria | Schermate | Quali |
|---|---:|---|
| Complete | 9 | scenari, nazioni, mappa, mappe tematiche, minimappa, pannello della nazione come contenitore, eserciti sulla mappa, pannelli di battaglia e assedio, crediti |
| Parziali | 18 | — |
| Prototipi | 1 | interfaccia RmlUi |
| Assenti | 5 | tecnologia, finestra degli eventi, menu di pausa, multigiocatore, mod |

Dettaglio in [PHASE_2_1_SCREEN_INVENTORY.md](PHASE_2_1_SCREEN_INVENTORY.md).

**I limiti che condizionano tutta la fase 2:**
1. **Nessuna base di componenti.** Non esistono pulsante, scheda, lista scorrevole, tooltip, finestra o campo come oggetti riutilizzabili. Ogni schermata li ridisegna a mano (V, §2.4).
2. **Nessun sistema di design.**
   - La tavolozza ufficiale `src/app/style.hpp` è inclusa da 5 file su 19; altre 78 costanti di colore sono definite in 10 file.
   - Il testo usa almeno 22 corpi diversi, da 12 a 34 pixel di progetto (V).
   - La tavolozza attuale (bronzo, oro, pergamena, vino) non è quella approvata (§8).
3. **Un solo carattere storico.** IM FELL English, tondo e maiuscoletto, poco leggibile ai corpi piccoli. I glifi coprono solo U+0020–U+017F; manca la crenatura (V).
4. **Comunicazione al giocatore insufficiente:**
   - esito delle azioni in un avviso di 5 secondi su una riga, che dopo un'azione riuscita ripete l'ultima voce del registro anche se non c'entra (V);
   - offerte di pace e molti altri fatti esclusi dagli avvisi (V);
   - proposte dell'IA visibili solo nel pannello dello Stato che le fa (V);
   - nessuna conferma per guerra, rotture, scioglimento di eserciti (V).
5. **Scala e risoluzioni gestite a metà.**
   - Solo barra superiore, menu e schermata iniziale si adattano alla finestra, entro limiti fissi.
   - Il resto è in pixel per la densità dello schermo.
   - Non c'è scala dell'interfaccia, né dimensione minima della finestra, né impostazioni salvate (V).
6. **Lacune di flusso:**
   - non c'è menu di pausa: il menu principale fa da pausa, senza «Riprendi» col mouse e senza «Salva»;
   - il salvataggio esiste solo con F5;
   - gli strumenti di sviluppo sono raggiungibili nella partita normale: editor delle province E, cambio di proprietario con F3 e Shift+clic (V).

**La simulazione espone molto più di quanto la GUI mostri bene.** La maggior parte dei dati dei capitoli B.1–B.6 è già letta dall'interfaccia (livello A).

| Livello | Dati principali |
|---|---|
| **B**, presenti ma non mostrati | storia mensile del tesoro (24 mesi); flussi commerciali; perdite per causa; terreni e altitudine per provincia; eventi programmati; prossimi eventi; ex sovrani |
| **C**, assenti dal motore | tecnologia; manodopera; flotte; eventi a scelta; statistiche di partita |

La futura GUI non può mostrarli senza modificare la simulazione (§5).

**Architettura consigliata (§8, §9):**
- la mappa al centro, barra superiore, pannello sinistro per la propria nazione, pannello destro di contesto, barra inferiore solo quando serve;
- tecnicamente, uno **strato di componenti nativo** sopra il renderer esistente, che resta: tema a token, layout a riquadri, pila di livelli con modali, testo con a capo e troncamento, gestione degli input;
- la **logica dei contenuti** resta nei «view model» già presenti in `src/game` (`StateCard`, `HudLayout`, `strategic_indicators`), che sono puri e testati;
- RmlUi resta un prototipo isolato; la decisione finale è un cancello esplicito della 2.2.

**Giudizio di prontezza (§13):** le informazioni bastano per iniziare la 2.2, a tre condizioni:
1. la 2.2 decida il carattere tipografico e la base tecnica dei componenti;
2. la base dei componenti sia costruita prima delle schermate (proposta di correzione dell'ordine, §10);
3. l'audit visivo sia completato con il gioco avviato, quando lo autorizzerai.

**Verdetto della sottofase: completata con riserve** (§13).

## 2. Stato tecnico attuale

### 2.1 Applicazione, finestra, ciclo

**Finestra** (`Application::init`, `src/app/application.cpp:356-450`, V):
- SDL3, solo `SDL_INIT_VIDEO`;
- OpenGL 3.3 core, doppio buffer, profondità 24 bit, MSAA 4×;
- finestra ridimensionabile ad alta densità, 1600×900 per difetto;
- vsync attivabile.

**Schermo intero** (`menu_ui.cpp:583-594`, V): solo dalle Opzioni, senza bordi. Le dimensioni della finestra sono tre fisse: 1366×768, 1600×900, 1920×1080.

**Scene** (`application.hpp:116`, V): `Menu`, `Start`, `Map`.
- **Ciclo** (`application.cpp:1081-1136`): eventi → `frame()` → swap.
- **Simulazione:** avanza solo nella scena `Map`, a giorni interi (`SimulationClock::due`).
- **Velocità:** cinque, 1, 3, 8, 20 e 50 giorni al secondo (`data/rules/time.json`).
- **Pausa:** la partita parte in pausa.

**Persistenza** (V):
- nessuna impostazione salvata;
- salvataggi in `SDL_GetPrefPath(...)/saves`;
- salvataggio automatico su `autosave.json`.

**Assenze** (V):
- audio;
- localizzazione: tutte le stringhe sono in italiano nel codice C++;
- composizione IME (`SDL_EVENT_TEXT_EDITING` mai usato).

### 2.2 Input

Il dispatch avviene in `Application::handle` (`application.cpp:530-755`, V), in quest'ordine:
1. scena;
2. F10;
3. editor;
4. RmlUi;
5. mappa.

**Mouse sulla mappa** (`:567-655`, V):
- **trascinamento:** oltre 4 pixel di finestra;
- **rotella:** zoom ×1,2 sul cursore; sul pannello scorre la pagina;
- **tasto destro:** percorso dell'esercito;
- **ordine dei clic:** minimappa → barra → pannello → esercito → guerra → selezione della provincia.

**Tastiera** (V):
- 1–9: modi di mappa;
- spazio: pausa; PagSu e PagGiù: velocità;
- J: registro;
- F1: aiuto;
- F3: debug;
- F5: salva;
- F7: RmlUi;
- F8: galleria;
- F10: menu;
- F12: schermata;
- E: editor;
- K, C, B, R, H: stretti, stemmi, confini moderni, fiumi, vista del mondo;
- frecce e WASD: spostamento; + e −: zoom.

Elenco completo in [PHASE_2_1_UX_ARCHITECTURE.md](PHASE_2_1_UX_ARCHITECTURE.md) §6.

**Hit-test**, in modalità immediata (V):
- i riquadri cliccabili di ogni fotogramma (`hud_hits_`, `menu_hits_`, `card_*_boxes_`, `army_buttons_`, `war_boxes_`) servono agli eventi del fotogramma dopo;
- la barra superiore, la colonna, la minimappa, il selettore delle mappe e la legenda tematica sono «blocchi» che non lasciano passare il clic alla mappa.

**Non sono blocchi**, e i loro spazi vuoti lasciano passare il clic alla mappa (V; effetto in gioco DV):
- il registro, i pannelli dell'esercito e della guerra;
- l'aiuto e il pannello di debug;
- la legenda politica: [hud_ui.cpp:264,418,470](../../../src/app/hud_ui.cpp), [thematic_ui.cpp:80,165](../../../src/app/thematic_ui.cpp) sono i soli `hud_blockers_.push_back`.

### 2.3 Coordinate, telecamera, mappa

**Tre spazi** (V):

| Spazio | Uso |
|---|---|
| Finestra | Eventi SDL |
| Pixel del framebuffer (`pixel_scale_`) | Interfaccia e telecamera |
| Proiezione equirettangolare in gradi (`src/geo/projection.hpp`) | Mappa |

**Dal clic alla provincia** (V): `to_lonlat` → `MapQuery::pick`, con priorità lago > provincia > terra > zona di mare > mare.

**Telecamera** (`src/map/camera.*`, V):
- zoom tra «tutto il mondo in altezza» e 2.000 pixel per grado;
- avvolgimento est-ovest;
- livelli di dettaglio a 5 e 22 pixel per grado.

**Renderer della mappa** (`src/render/map_renderer.cpp`, V), uno strato per volta:

| Strato | Note |
|---|---|
| Oceano | — |
| Zone di mare | — |
| Terra «carta» | rumore e raster |
| Province colorate | tavolozze in texture |
| Tratteggio delle occupazioni | — |
| Rilievo a tratteggio | — |
| Laghi | — |
| Reticolo | — |
| Fiumi | — |
| Confini | linee GL di 1 px, spessore simulato con passate spostate |
| Costa | — |
| Evidenziazioni | — |

- **Shader** GLSL 330 incorporati.
- **Etichette** fuori dal renderer (`atlas_ui.cpp:92-232`), con posizionamento che evita le collisioni e i pannelli.

### 2.4 Disegno dell'interfaccia

**Unico strumento** (`render::MapRenderer`, `map_renderer.hpp:95-125`, V): una sovrapposizione 2D immediata con rettangoli, gradienti, linee, triangoli, immagini, parti d'immagine, testo TrueType con alone e testo di debug `stb_easy_font`.
- **Ordine di disegno:** dipende da `flush_overlay()` messi a mano. Le forme finiscono sotto ogni immagine o testo accodati dall'ultima chiamata.
- **Probabile difetto** (D): il suggerimento delle province della schermata iniziale non chiama `flush_overlay()` (`start_ui.cpp:568-582`).

**Componenti: nessun albero di widget né motore di layout** (V). Esistono solo pezzi:
- `hud_hit`, che registra riquadro, azione e suggerimento;
- `draw_ornate_frame`;
- l'animazione `PanelSlide`;
- un pulsante locale alla schermata iniziale;
- funzioni di layout pure per la barra (`game::layout_hud`), il menu (`layout_main_menu`) e la schermata iniziale (`start_layout`);
- tre funzioni separate per mandare a capo il testo (`menu_ui.cpp:379`, `start_ui.cpp:230`, `panel_ui.cpp:101`).

**Il buono: un modello di contenuto puro.**
- `game::StateCard` / `CardTab` / `CardSection` / `CardRow` / `CardAction{id,label,enabled,reason}` (`src/game/state_card.hpp:40-88`) separa il contenuto dal disegno.
- Le azioni sono stringhe eseguite da `game::run_card_action` (`economy_card.cpp:363-442`).
- Lo stesso percorso è usato dagli script di prova (`editor_mode.cpp:1091`).
- È la base da conservare (§9).

**Testo** (`render::FontAtlas`, stb_truetype, V):
- un atlante R8 per carattere e corpo;
- glifi U+0020–U+017F; il resto ripiega su ASCII;
- niente crenatura, composizione o testo da destra a sinistra.

| Carattere | File | Uso | Corpo dell'atlante |
|---|---|---|---|
| IM FELL English SC | `IMFeENsc28P.ttf` | mappa | 48 px |
| IM FELL English SC | `IMFeENsc28P.ttf` | logo | 96 px |
| IM FELL English | `IMFeENrm28P.ttf` | interfaccia | 40 px |

**Immagini e icone** (V):
- immagini decodificate con stb_image dalla memoria;
- texture RGBA8 con mipmap;
- icone **vettoriali disegnate nel codice**: 19 per la barra (`draw_hud_icon`) e quelle del menu;
- nessun atlante di icone; atlanti solo per i caratteri e per gli eserciti in 2D.

**Scala** (V):

| Parte | Regola |
|---|---|
| Barra superiore | `s = ps·clamp(min(w/1600, h/900), 0,85, 1,35)` |
| Menu | `max(min(w/1920, h/1080), 16/27)` |
| Schermata iniziale | `clamp(..., 0,62, 2,0)` |
| Registro, avviso, aiuto, legende, pannelli di esercito e guerra | pixel fissi × densità |

Il pannello dell'esercito è largo 500 px.

**Prototipo RmlUi** (`src/app/rml_prototype.cpp`, `src/ui_rml/*`, `assets/ui/rml/*`, V):
- attivo con F7 o `--rmlui`, compilato per difetto (`AETERNUM_WITH_RMLUI`);
- sostituisce solo la barra superiore e il pannello;
- tre azioni: pausa, velocità, chiudi;
- valutato 7/10 e **non adottato** (`docs/rmlui-evaluation.md`).

### 2.5 Strumenti per la verifica automatica

**Script** (`run_editor_script`, `editor_mode.cpp:771-1257`, V): `click`, `wheel`, `mouse`, `tab`, `action ID`, `menu ...`, `start ...`, `window W H`, `shot FILE`, `mapmode`, `army ...`, `rml ...`.

Sono la base per il controllo qualità visivo e funzionale delle fasi 2.3–2.15.

**Difetto noto** (D): il comando `save NOTE` dell'editor non è raggiungibile, perché `save` viene preso prima come salvataggio della partita.

**Test della sola logica:**
- `tests/test_hud.cpp`, `test_main_menu.cpp`, `test_start_screen.cpp`, `test_rmlui.cpp`, `test_political.cpp`;
- 50 test, tutti superati (§7).

## 3. Inventario della GUI

| Area | File | Responsabilità | Stato |
|---|---|---|---|
| Guscio | `app/main.cpp`, `application.{hpp,cpp}`, `options.*`, `style.hpp` | Finestra, scene, ciclo, input, avvisi, registro, aiuto, debug | Funzionante, monolitico: `Application` dichiara circa 188 dati membri e 154 funzioni in 517 righe di intestazione (V, conteggio con espressione regolare) |
| Menu | `app/menu_ui.cpp`, `game/main_menu.*` | Menu principale, pagine, opzioni, enciclopedia, crediti | Parziale |
| Schermata iniziale | `app/start_ui.cpp`, `game/start_screen.*`, `data/rules/start_screen.json` | Scenari, nazioni, salvataggi, anteprima | Completa nel nucleo |
| Barra, colonna, minimappa | `app/hud_ui.cpp`, `game/hud.*` | Indicatori, velocità, navigazione, minimappa | Parziale |
| Pannello della nazione | `app/panel_ui.cpp`, `game/state_card.*`, `emblems.*`, `court_view.*`, `ruler_identity.*` | Contenitore e schede | Completo come contenitore |
| Schede | `game/economy_card.*`, `trade_policy_card.*`, `diplomacy_card.*`, `politics_card.*`, `war_card.*`, `hud.cpp:119` (provincia) | Contenuti e azioni | Parziali |
| Mappa | `render/map_renderer.*`, `terrain_style.hpp`, `game/political_map.*`, `cartography.*`, `thematic.*`, `map_query.*`, `state_labels.*`, `app/atlas_ui.cpp`, `thematic_ui.cpp`, `politics_ui.cpp`, `sea_ui.cpp` | Disegno, modi, etichette, legende | Completa |
| Eserciti | `app/army_ui.cpp`, `miniature_ui.cpp`, `game/army_sprites.*`, `miniatures.*`, `war_scene.*`, `render/miniature_renderer.*` | Segnalini, miniature 3D, pannello, ordini | Parziale come pannello, completo come visualizzazione |
| Battaglie e assedi | `app/war_ui.cpp` | Marcatori e pannelli in sola lettura | Completo in sola lettura |
| Registro | `sim/journal.*`, `application.cpp:250-301` | Avvisi, registro J | Parziale |
| Testo e immagini | `render/font.*`, `offscreen.*`, `heraldry/*` | Atlanti, mappe fuori schermo, stemmi | Funzionante, limitato |
| RmlUi | `ui_rml/*`, `app/rml_prototype.cpp` | Prototipo | Prototipo |
| Sviluppo | `app/editor_mode.cpp`, debug F3, galleria F8, modi 3–6 | Strumenti | Raggiungibili in partita |

## 4. Mappatura delle schermate

Il dettaglio per schermata è in [PHASE_2_1_SCREEN_INVENTORY.md](PHASE_2_1_SCREEN_INVENTORY.md).

| # | Categoria del brief | Stato | Dove |
|---:|---|---|---|
| 1 | Menu principale | Parziale | `menu_ui.cpp`; Multigiocatore e Mod sono segnaposto |
| 2 | Nuova partita | Completa | Schermata iniziale, scheda Scenari |
| 3 | Selezione delle nazioni | Completa | Schermata iniziale, scheda Nazioni |
| 4 | Caricamento e salvataggio | Parziale | Carica dal menu e dalla schermata iniziale; salva solo con F5 |
| 5 | Schermata principale di gioco | Parziale | Scena `Map` |
| 6 | Mappa | Completa | Renderer, 9 modi (4 di sviluppo) |
| 7 | HUD | Parziale | Barra superiore e colonna |
| 8 | Province | Parziale | Solo come scheda «Provincia» del pannello della nazione |
| 9 | Nazioni | Completa come contenitore | Pannello a destra, fino a 12 schede |
| 10 | Economia | Parziale | Scheda Economia, più la scheda Commercio |
| 11 | Tecnologia | **Assente** | Non esiste nella simulazione |
| 12 | Diplomazia | Parziale | Scheda Diplomazia |
| 13 | Politica e governo | Parziale | Schede Governo e Politica |
| 14 | Dinastie e successioni | Parziale, sola lettura | Panoramica, Corte, sezione «Trono» della scheda Guerra |
| 15 | Eserciti | Parziale | Pannello dell'esercito e reclutamento nella scheda Economia |
| 16 | Guerre | Parziale | Scheda Guerra e pannelli di battaglia e assedio |
| 17 | Pace e trattati | Parziale | Bozza del trattato e offerte nella scheda Guerra |
| 18 | Eventi e notifiche | Parziale; finestra degli eventi assente | Avviso di 5 s, registro J con 14 righe |
| 19 | Impostazioni | Parziale | Opzioni del menu, 9 voci non salvate |
| 20 | Menu di pausa | **Assente** | Il menu principale fa da pausa |

## 5. Mappatura dei dati disponibili

Matrice completa in [PHASE_2_1_DATA_UX_MATRIX.md](PHASE_2_1_DATA_UX_MATRIX.md). In sintesi:

| Area | Livello A, già esposti | Livello B, presenti ma non esposti o solo in parte | Livello C, assenti dal motore |
|---|---|---|---|
| Nazione | Nome, simbolo, sovrano, dinastia, capitale, province, controllo, governo, stabilità, relazioni | Cessioni subite (`taken_from`, `ceded_from`) | — |
| Economia | Tesoro, previsione del mese, voci del registro, debito, sviluppo, investimenti, valute, merci della provincia scelta, mercanti, contratti, crisi | Consuntivo del mese (`last_month`), storia di 24 mesi (`CountryEconomy::history`), flussi commerciali (`trade_flows`), totali di mercato, cambi annuali | — |
| Militare | Eserciti, composizione, comandanti, percorsi, occupazioni, assedi, battaglie, reclutamento, fatica, rifornimento | Perdite per causa (`losses_by_cause`), esperienza dei reggimenti, `detach_regiment`, `order_return` | Manodopera (solo `base_manpower` letto e mai usato), flotte |
| Diplomazia e politica | Opinione con le componenti, alleanze, vassalli, unioni, tregue, trattati, sovrani, eredi, reggenze, fazioni, corpi, crisi, contese, prigionieri | Ex sovrani, ultima elezione; `unite_crowns`, `force_abdication` senza pulsante | Casus belli, rivendicazioni, sussidi |
| Mappa | Province, proprietari, controllori, confini, coste, fiumi e rilievo (visivi), città di guerra, capitali, mari | Terreno e altitudine per provincia (database ambientale), mappa dei mercati | Raggruppamenti regionali dentro la simulazione |
| Partita | Data, velocità, pausa, salvataggi, caricamento, 2 scenari, avvisi, registro, scelta del giocatore, proposte dell'IA | Eventi programmati (`Simulation::upcoming`), registro completo (`GameState::log`) | Tecnologia, eventi a scelta, statistiche di partita |

**Azioni.** La simulazione espone circa 62 funzioni d'azione per il giocatore (D, conteggio della matrice), e quasi tutte sono già chiamate dall'interfaccia.

Non hanno pulsante:
- `detach_regiment`, `order_return`;
- `merchants::repay`;
- `unite_crowns`, `dissolve_union`, `force_abdication`;
- `start_uprising`, `change_regime`;
- `set_naval_blockade`.

**Conseguenza per la fase 2:** quasi tutte le schermate della roadmap possono essere ridisegnate senza toccare il motore. Le eccezioni sono la 2.8 per la tecnologia e le parti delle 2.9 e 2.12 che richiedono dati di livello C: vanno dichiarate assenti nella GUI, non simulate.

## 6. Audit UX

**Sui problemi visivi.** Quelli verificabili solo a gioco avviato sono marcati DV. Le schermate archiviate (27 ottobre) sono un indizio, non una prova dello stato attuale.

| # | Problema | Evidenza | Impatto | Priorità | Sottofase |
|---:|---|---|---|---|---|
| U1 | Nessun sistema di componenti: ogni schermata ridisegna pulsanti, schede, liste e scorrimento | §2.4, V | Incoerenza visiva, costo alto di ogni schermata | Critica | 2.2, 2.3 |
| U2 | Tavolozza e corpi del testo sparsi nel codice; la tavolozza non è quella approvata | 78 costanti di colore fuori da `style.hpp`; almeno 22 corpi letterali; V | Nessuna gerarchia coerente; redesign impossibile senza token | Critica | 2.2 |
| U3 | Un solo carattere storico, IM FELL, anche per il testo corrente a 12–16 px | `atlas_ui.cpp:52-55`, V; leggibilità nelle schermate archiviate (indizio, DV) | Leggibilità bassa, contrario alla direzione approvata | Alta | 2.2 |
| U4 | Esito delle azioni: «Fatto: …» ripete l'ultima voce del registro anche se non c'entra | `panel_ui.cpp:589`, `army_ui.cpp:576,617`, V | Messaggi sbagliati dopo un'azione riuscita | Alta | 2.12; correzione locale possibile in 2.7 |
| U5 | Offerte di pace, trattati, corone, reggenze, terra bruciata, crisi, contratti, concessioni, embarghi esclusi dagli avvisi | `src/sim/journal.cpp:18-28` contro `war_peace.cpp:945` (`peace_offer`), V | Il giocatore non sa che c'è un'offerta di pace da accettare | Critica | 2.12 |
| U6 | Proposte dell'IA visibili solo nel pannello dello Stato che le fa; nessuna casella dei messaggi | `diplomacy_card.cpp:78-85`, V | Proposte che scadono senza essere viste | Alta | 2.12, 2.10 |
| U7 | Nessuna finestra modale né conferma per guerra, rotture, denunce, embarghi, scioglimento (anche col tasto Canc), revoche | V; unica conferma: terra bruciata di livello 4 | Errori irreversibili con un clic | Alta | 2.3, poi 2.9–2.11 |
| U8 | Menu di pausa assente: il menu principale fa da pausa, senza «Riprendi» col mouse né «Salva» | `menu_ui.cpp:929-933`, V | Flusso di gioco confuso | Alta | 2.3, 2.13 |
| U9 | Salvataggio solo con F5, senza nome, sovrascrittura o cancellazione; la lista dei salvataggi della schermata iniziale non scorre | `application.cpp:716-722`, `start_ui.cpp:419`, V | Salvataggi oltre lo spazio visibile irraggiungibili | Alta | 2.13 |
| U10 | Il pannello della nazione fa tutto: fino a 12 schede su più righe; la pagina inizia con un muro di pulsanti prima dei dati | `panel_ui.cpp:448-499`, `hud.cpp:184`, V; resa a 1280×720 DV | Gerarchia debole, troppi passaggi | Alta | 2.7 |
| U11 | La colonna sinistra apre il pannello del proprio Stato su una scheda; se la scheda manca apre la Panoramica in silenzio; non ci sono voci per Corte, Politica, Commercio | `panel_ui.cpp:82-89`, `hud_ui.cpp:426-438`, V | Navigazione imprevedibile | Media | 2.5, 2.7 |
| U12 | Quantità fisse e bersagli scelti dal codice: prestito, regalo, prestito ai mercanti, compagnia, concessioni, fazioni | `economy_card.cpp:312-316,350-355`, `politics_card`, V | Poche scelte reali | Media | 2.8, 2.10 |
| U13 | Pannello dell'esercito largo 500 px; riga di pulsanti senza a capo, fino a 10 pulsanti; righe troncate senza puntini | `army_ui.cpp:495-511`, V; sbordamento DV | Pulsanti fuori dal pannello | Alta | 2.9 |
| U14 | Pannelli che non bloccano il clic: registro, esercito, guerra, aiuto, debug, legenda politica | §2.2, V; effetto DV | Selezioni involontarie della mappa | Media | 2.3, 2.4 |
| U15 | Scala parziale; nessuna scala dell'interfaccia; nessuna dimensione minima; HiDPI solo col rapporto dei pixel; `--view` non moltiplica per la densità | §2.4, `camera`, V | Interfaccia piccola sugli schermi grandi o densi (DV) | Alta | 2.2, 2.3, 2.14 |
| U16 | Impostazioni non salvate; mancano scala, lingua, tasti, audio | `menu_ui.cpp:560-640`, V | Configurazione persa a ogni avvio | Media | 2.3, 2.14 |
| U17 | Testi superati o fissi: «Mondo al 1º gennaio 1444 …», «1-6: mappe», «Commercio: non simulato», «il sovrano del 1444», verifica fissa dell'enciclopedia, tooltip della diplomazia | `politics_ui.cpp:69`, `application.cpp:996`, `thematic.cpp:145,239`, `state_card.cpp:148`, `menu_ui.cpp:755`, `hud_ui.cpp:431`, V | Informazioni false | Media | 2.4–2.7 |
| U18 | Troncamento dei nomi a byte, che può spezzare un carattere UTF-8 | `menu_ui.cpp:710`, `start_ui.cpp:405`, V | Caratteri corrotti nei nomi accentati (D) | Media | 2.2: componente testo |
| U19 | Strumenti di sviluppo raggiungibili in partita: E editor; F3 con Shift+clic cambia proprietario; modi 3–6; F7 e F8 | `application.cpp:600-606,724-730`, V | Rischio di rompere la partita | Alta | 2.3: modalità sviluppatore separata |
| U20 | Registro J con 14 righe, senza scorrimento, filtri o «vai a»; avviso di una riga senza a capo | `application.cpp:263-300`, V | Storia della partita inaccessibile | Alta | 2.12 |
| U21 | Nessun grafico storico salvo l'evoluzione della provincia; la storia di 24 mesi del tesoro esiste ma non è mostrata | `economy_card.cpp:63-68`, V | Andamento economico illeggibile | Media | 2.8 |
| U22 | Doppio pulsante «Dichiara guerra», generico e per obiettivo | `economy_card.cpp:479-486`, `war_card.cpp:57`, V | Confusione | Media | 2.11 |
| U23 | Illustrazione del menu con autore e licenza «da confermare» | `ASSETS_LICENSES.md:13`, V | Blocco per la distribuzione | Alta | 2.3 |
| U24 | Nessun audio | V | Esperienza muta | Bassa | 2.14 |
| U25 | Legenda: il pulsante non ha effetto nel modo fisico | `application.cpp:803`, V | Controllo apparentemente rotto | Bassa | 2.4 |
| U26 | Pannello della nazione quasi tutto pergamena, intestazione e schede compresse, corpi piccoli in maiuscoletto | Schermate archiviate `ui-redesign/02`, `12` (indizio, DV sul codice attuale) | Contrario a «non trasformare tutta la GUI in pergamena» | Alta | 2.2, 2.7 |
| U27 | Nelle Opzioni le frecce sono invertite: ▶ a sinistra del valore, ◀ a destra | Schermata `phase-2.9/07_opzioni.png` (indizio, DV) | Lettura controintuitiva | Bassa | 2.3 |

**Punti di forza da conservare** (V):
- mappa leggibile, con etichette che evitano i pannelli e mappe tematiche con legenda;
- separazione tra contenuto (`StateCard`) e disegno;
- ogni pulsante del pannello chiama una funzione reale, e un pulsante spento spiega perché;
- la simulazione si ferma fuori dalla mappa;
- titolare e controllo delle province sempre separati;
- nessun dato inventato: indicatori come prestigio e manodopera sono assenti di proposito (`docs/interface.md`);
- script di prova con eventi reali.

## 7. Problemi e criticità verificati direttamente

Ho controllato nel codice queste affermazioni delle letture parallele:
- `politics_ui.cpp:69` scrive sempre «Mondo al 1º gennaio 1444: … tutte in bozza»;
- l'aiuto F1 dice «1-6: mappe» (`application.cpp:996`);
- Multigiocatore, Mod e Glossario sono testi «in sviluppo» (`menu_ui.cpp:435,443,662`);
- la lista dei salvataggi della schermata iniziale si ferma alla fine dello spazio (`start_ui.cpp:419`);
- `hud_blockers_` ha solo 5 inserimenti;
- il troncamento a byte (`menu_ui.cpp:710`);
- l'esito «Fatto: log.back()» (`panel_ui.cpp:589`);
- `peace_offer` fuori dagli elenchi `kWorld` e `kOwn` di `journal.cpp`;
- la riga di pulsanti dell'esercito senza a capo (`army_ui.cpp:500-511`);
- le proposte filtrate per `p.from == card.tag` (`diplomacy_card.cpp:78-85`).

Tutte confermate.

**Test automatici eseguiti** (sola lettura, binario Release esistente, nessuna ricompilazione):
- comando: `aeternum_tests.exe --gtest_filter=Hud.*:MainMenu.*:StartScreen.*:RmlUi.*:PoliticalMap*.*:StateLabels*.*`;
- **50 test in 8 gruppi: 50 superati, 0 falliti, 0 saltati.**

Le suite complete CI e Release non sono state rieseguite: nessun sorgente è cambiato dalla fase 1.9, dove avevano dato 1.300 superati e 1 saltato.

**Criticità bloccanti per la fase 2** (non per la 2.2):
1. la base dei componenti (U1);
2. il carattere tipografico (U3);
3. la licenza dello sfondo del menu (U23).

## 8. Architettura UX consigliata

Dettaglio in [PHASE_2_1_UX_ARCHITECTURE.md](PHASE_2_1_UX_ARCHITECTURE.md). In sintesi:
- **Mappa al centro, sempre visibile.** I pannelli la coprono solo ai lati.
- **Barra superiore:** data, pausa e velocità, tesoro con il saldo del mese, stabilità, debito se c'è, province, esercito, guerre, centro messaggi con contatore, menu. Solo valori esistenti (A); niente prestigio, manodopera o popolazione.
- **Pannello sinistro: la propria nazione.** Governo, Economia, Commercio, Militare, Diplomazia, Dinastia e Corte, Politica, Guerre. Si apre dalla colonna. La Tecnologia non appare: non esiste. Sostituisce l'uso attuale del pannello di destra per il proprio Stato.
- **Pannello destro: il contesto della selezione.** Provincia, nazione straniera, esercito, battaglia o assedio, evento o messaggio. Con un livello di navigazione «indietro».
- **Barra inferiore, solo quando serve:** ordini dell'esercito, bozza del trattato, conferme.
- **Centro messaggi e finestre modali** per proposte, offerte di pace, conferme ed eventi.

**Direzione artistica approvata** (vincolante):
- **Proporzioni:** 60% funzionalità, 25% estetica storica europea, 15% dettagli dinastici.
- **Tavolozza:**

| Colore | HEX | Valore oggi |
|---|---|---|
| Verde scuro | #18251F | Al posto del bronzo scuro di `kGround`, che oggi è RGB 20, 16, 11 |
| Blu notte | #26364A | Esiste già come `kNavy` nel menu |
| Oro antico | #A58A58 | Oggi `kGold` è 198, 162, 92: più chiaro |
| Pergamena | #D8C9A8 | Solo per documenti, eventi e trattati, non per tutto il pannello |
| Carbone | #292725 | — |

- Mappa moderna e pulita.
- Stemmi valorizzati nelle intestazioni e nelle liste.
- Un carattere leggibile per il testo e uno storico solo per titoli e nomi.

## 9. Architettura tecnica consigliata

Ogni scelta con: architettura attuale, problema, proposta, vantaggi, svantaggi, costo (S), dipendenze.

### 9.1 Separazione simulazione / presentazione
- **Attuale:** i contenuti sono in `src/game`, come view model puri e testati. Il disegno e l'input sono in `src/app`. Le azioni sono stringhe verso `run_card_action`. I dati arrivano da `sim_->state()` letto a ogni fotogramma.
- **Problema:**
  - `Application` è monolitica (circa 188 dati membri e 154 funzioni);
  - il filtro degli avvisi sta in `src/sim/journal.cpp` ma è una scelta di presentazione;
  - il pannello è ricostruito a ogni fotogramma (D: costo da misurare).
- **Proposta:**
  - conservare il modello view model (`src/game`) più azioni a stringa;
  - estrarre da `Application` le schermate come oggetti (`MenuScreen`, `StartScreen`, `MapScreen`) e i pannelli come moduli;
  - ricostruire i view model solo quando cambia lo stato: un giorno simulato, un'azione, un cambio di selezione.
  - Il filtro degli avvisi diventa configurazione della GUI (§9.12).
- **Vantaggi:** test della logica senza GL; nessuna modifica al motore.
- **Svantaggi:** il refactoring di `Application` tocca molti file.
- **Costo** (S): medio.
- **Dipendenze:** nessuna verso il motore.

### 9.2 Stato dell'interfaccia
- **Attuale:** decine di membri sparsi (`selected_`, `card_tab_`, `card_scroll_`, `selected_army_`, `show_journal_`, `politics_focus_` …).
- **Proposta:** una struttura `UiState` con selezione, pila di pannelli e modali, scheda e scorrimento per pannello, preferenze. È salvabile per le preferenze e osservabile negli script.
- **Vantaggi:** comportamento prevedibile, «indietro», test.
- **Svantaggi:** migrazione progressiva.
- **Costo** (S): medio-basso.

### 9.3 Gestione delle schermate
- **Attuale:** `enum Scene { Menu, Start, Map }` con un `switch`.
- **Proposta:**
  - una gerarchia piccola di schermate con `enter`, `leave`, `handle`, `draw`;
  - una pila di sovrapposizioni sopra la scena, per il menu di pausa, le modali e il centro messaggi;
  - il menu di pausa diventa una sovrapposizione della scena di gioco, non il menu principale.
- **Costo** (S): basso.
- **Dipendenze:** 9.2.

### 9.4 Componenti riutilizzabili: la decisione centrale
- **Attuale:** nessun componente (§2.4).
- **Opzioni valutate:**

| Opzione | Vantaggi | Svantaggi |
|---|---|---|
| **A. Componenti nativi in modalità immediata con stato trattenuto**, sopra `MapRenderer`: `ui::Context` con tema, pila di layout a riquadri, ID stabili per lo stato (scorrimento, focus, hover), funzioni `button`, `tab_bar`, `list`, `scroll_area`, `text_block` (a capo e troncamento UTF-8), `tooltip`, `modal`, `icon` | Usa il renderer, i caratteri e gli script esistenti; nessuna libreria nuova; migrazione schermata per schermata; resta testabile con gli script | Va scritto e mantenuto, compreso il layout |
| **B. RmlUi per i pannelli complessi** | HTML e CSS, layout e scorrimento già pronti | Secondo motore del testo; integrazione GL da mantenere; il prototipo ha 3 azioni; le condizioni della valutazione (CI su Windows e Linux, un solo motore del testo, prima sostituzione reale del pannello) non sono soddisfatte |
| **C. Libreria immediata esterna** (Dear ImGui) | — | Estetica da strumento, lontana dalla direzione approvata; non dimostrata necessaria |

- **Raccomandazione: opzione A, approccio ibrido.** Componenti immediati per il disegno, con stato e view model trattenuti per i dati. Il prototipo RmlUi resta isolato.
- **La decisione definitiva è un cancello della 2.2:** prototipo di 3 componenti in A, confronto con il prototipo RmlUi esistente, poi scelta registrata.
- **Costo** (S): medio-alto per la base, poi più basso per ogni schermata.

### 9.5 Eventi
- **Attuale:** `SDL_Event` è passato a funzioni in ordine fisso; i riquadri vengono dal fotogramma precedente.
- **Proposta:** consegna dei clic dall'alto in basso lungo la pila (modali, sovrapposizioni, pannelli, mappa). Un pannello consuma sempre il clic sulla propria area. Nessuna azione del motore direttamente dal disegno.
- **Costo** (S): basso, dentro 9.4.

### 9.6 Input
- **Proposta:**
  - una tabella dei comandi (`azione → tasti`) al posto dei `switch`, base per ridefinire i tasti in 2.14;
  - tasti di sviluppo dietro una modalità sviluppatore (`--debug`);
  - IME rimandata.
- **Costo** (S): basso.

### 9.7 Pannelli contestuali
- **Proposta:** il pannello destro è una pila di contesti (provincia → nazione → esercito …) con «indietro». Il pannello sinistro è la navigazione nazionale fissa. Entrambi usano lo stesso componente pannello: intestazione con stemma, schede, corpo scorrevole, piede delle azioni.
- **Costo** (S): medio.

### 9.8 Tooltip
- **Attuale:**
  - `hud_hit` con tooltip della barra, a capo a 340·s;
  - tooltip di riga nel pannello;
  - tooltip della mappa separato;
  - i pulsanti spenti spiegano il motivo solo con un avviso dopo il clic.
- **Proposta:**
  - un solo gestore: ritardo, posizione che evita i bordi, contenuto ricco (titolo, righe, ragione di un pulsante spento);
  - disegnato per ultimo, col proprio `flush_overlay`.
- **Costo** (S): basso.

### 9.9 Finestre
- **Proposta:** finestre centrali modali o non modali (conferma, offerta di pace, evento, salvataggio) e il centro messaggi. Nessuna finestra trascinabile nella prima versione: riduce stato e test.
- **Costo** (S): medio.

### 9.10 Risoluzioni e scala
- **Proposta:**
  - una scala unica dell'interfaccia, data dalla densità del sistema (`SDL_GetWindowDisplayScale`) per una preferenza dell'utente (85–150%);
  - tutte le misure in unità di progetto passano dal tema;
  - una dimensione minima della finestra (proposta: 1280×720);
  - layout con regole a riquadri: pannelli larghi in percentuale con minimo e massimo, pannelli che si riducono a icone sotto una soglia.
- **Costo** (S): medio, trasversale.

### 9.11 Texture e risorse grafiche
- **Attuale:** icone vettoriali nel codice, stemmi caricati a 4 per fotogramma, sfondo del menu.
- **Proposta:**
  - icone come insieme coerente: per iniziare, le vettoriali attuali, ridisegnate sulla griglia del design system;
  - un atlante solo se i file grafici arrivano;
  - cornici e ornamenti come immagini a nove fette (`overlay_image_part` esiste già);
  - un manifesto delle risorse con licenza, come `ASSETS_LICENSES.md`.
- **Costo** (S): basso per il codice; il costo sta nella grafica.

### 9.12 Aggiornamento dei dati
- **Attuale:** tutto è letto a ogni fotogramma. Gli avvisi vengono da `queue_notices` dopo ogni avanzamento.
- **Proposta:**
  - view model ricalcolati a ogni cambio (giorno, azione, selezione);
  - un servizio messaggi della GUI che legge `GameState::log` e decide, con una tabella di configurazione, che cosa è avviso, che cosa va nel centro messaggi e che cosa richiede una decisione (offerte di pace, proposte).
  - L'elenco `kWorld`, `kOwn`, `kWarnings` di `src/sim/journal.cpp` è presentazione: spostarlo o affiancarlo è una modifica da autorizzare con la 2.12, perché il file sta in `src/sim`.
- **Costo** (S): medio.

## 10. Dipendenze tra le fasi

Tabella completa per sottofase in [PHASE_2_1_UX_ARCHITECTURE.md](PHASE_2_1_UX_ARCHITECTURE.md) §9.

**Problemi d'ordine trovati.** Non ho cambiato la roadmap: sono proposte.
1. **Manca una sottofase per la base tecnica dei componenti** (§9.2–9.10). Senza di essa la 2.3 e tutte le successive ricostruirebbero componenti a mano.
   - **Proposta:** la 2.2 produce token, componenti e la decisione tecnica; la 2.3 diventa «Application shell, UI foundation & main menu», costruendo prima la base e poi il guscio e il menu.
   - In alternativa, una sottofase **2.2b UI Component Foundation** tra la 2.2 e la 2.3.
2. **Il centro messaggi (2.12) arriva dopo diplomazia (2.10) e guerra (2.11),** che ne dipendono: le proposte e le offerte di pace devono arrivare al giocatore (U5, U6).
   - **Proposta:** anticipare nella 2.5 un servizio messaggi minimo con contatore e lista, e lasciare alla 2.12 la versione completa con filtri, eventi e impostazioni.
3. **Salvataggio e menu di pausa (2.13) servono già nella 2.3:** il guscio senza pausa né «Salva» rende scomodo il controllo qualità delle fasi intermedie.
   - **Proposta:** menu di pausa con Riprendi, Salva rapido e Opzioni nella 2.3; schermate complete di salvataggio, caricamento e scenari nella 2.13.
4. **La scala dell'interfaccia e il carattere (2.14) vanno decisi nella 2.2,** perché ogni schermata li usa. La 2.14 ne cura solo la rifinitura e l'accessibilità.
5. **La localizzazione non è nella roadmap.** Se è un obiettivo, la tabella delle stringhe va introdotta con la base dei componenti (2.2b o 2.3). Altrimenti va dichiarato: solo italiano.

## 11. Rischi

| Rischio | Probabilità (S) | Impatto | Mitigazione |
|---|---|---|---|
| Ridisegnare le schermate prima della base dei componenti | Alta senza correzione d'ordine | Doppio lavoro, incoerenza | §10.1 |
| Carattere: licenza o leggibilità dei candidati | Media | Ritardo della 2.2 | Scegliere tra caratteri OFL; prova a 12–14 px reali |
| Regressioni funzionali nelle azioni del pannello durante il redesign | Media | Alto | Conservare le azioni a stringa e `run_card_action`; script di prova per ogni schermata |
| Prestazioni: pannelli ricostruiti a ogni fotogramma, più componenti | Bassa-media (D) | Medio | Ricalcolo solo al cambio; misurare con `--frames` |
| Alta densità: misure attuali non verificate su 4K o con scala di Windows 150% | DV | Medio | Prova nella 2.3 con la scala unica |
| Sfondo del menu non distribuibile | Certa finché la licenza non è chiarita | Alto per un rilascio | Sostituirlo o documentarlo in 2.3 |
| Dati di livello C attesi dalle schermate (tecnologia, manodopera, flotte) | Alta | Medio | Dichiarati assenti; nessun segnaposto che sembri funzionante |
| Audit visivo incompleto: gioco non avviato | Certa | Medio | Sessione di schermate autorizzata all'inizio della 2.2 (§12) |

## 12. Raccomandazioni

1. **Accettare l'architettura ibrida** (§9.4 A) come ipotesi di lavoro e chiuderla nella 2.2 con un cancello documentato.
2. **Correggere l'ordine della roadmap** come al §10, con la tua decisione.
3. **Autorizzare all'inizio della 2.2 una sessione di schermate del codice attuale.** Gioco avviato da script, nascosto, come nelle fasi precedenti (`--editor-script`, `shot`), a 1280×720, 1600×900, 1920×1080 e 2560×1440. Serve a chiudere i punti DV.
4. **Nella 2.2:**
   - token di colore dalla tavolozza approvata, con regole d'uso (la pergamena solo per documenti);
   - scala tipografica di 6–7 corpi;
   - due caratteri: IM FELL solo per titoli e nomi, e uno leggibile per il resto, con licenza OFL e glifi oltre U+017F;
   - griglia, spaziature, icone;
   - specifica dei componenti di §9.4.
5. **Correzioni rapide** da fare insieme alla schermata che li contiene, non prima:
   - U4 (messaggio «Fatto»);
   - U17 (testi superati);
   - U18 (troncamento a byte);
   - U22 (doppio pulsante di guerra);
   - U25 (legenda).
6. **Modalità sviluppatore:** E, F3 con Shift+clic, F7, F8 e i modi 3–6 solo con `--debug` (2.3).
7. **Nessun segnaposto che sembri funzionante.** Tecnologia, flotte e manodopera non compaiono. Multigiocatore e Mod vanno tolti dal menu o mostrati come «non disponibile» spenti (2.3).

## 13. Conclusione e prontezza per la 2.2

**Criteri d'accettazione del brief:**

| # | Criterio | Esito |
|---:|---|---|
| 1 | Architettura GUI esistente ricostruita | Sì (§2, §3) |
| 2 | Schermate esistenti censite | Sì, 33 (inventario) |
| 3 | Schermate mancanti identificate | Sì: tecnologia, eventi, pausa, multigiocatore, mod; più le mancanze interne |
| 4 | Dati disponibili mappati | Sì (matrice) |
| 5 | Limiti tecnici documentati | Sì (§2, §6) |
| 6 | Architettura UX futura descritta | Sì (§8 e documento dedicato) |
| 7 | Direzione artistica recepita | Sì (§8, documento UX §2) |
| 8 | Dipendenze delle fasi successive | Sì, con 5 correzioni d'ordine proposte (§10) |
| 9 | Deliverable completi e coerenti | Sì, 4 documenti |
| 10 | Repository e artefatti preservati | Sì: solo 4 file nuovi in `docs/reports/gui/`, nessuna modifica o cancellazione; `git status` prima e dopo nel rapporto di consegna |

**Riserva:** l'audit visivo è fermo alle schermate archiviate del 27 ottobre. I punti DV (U3 resa, U13 sbordamento, U14 effetto, U15 densità, U26, U27) non sono verificati sul codice attuale perché non era autorizzato avviare il gioco.

**Verdetto: completata con riserve.**

**Prontezza per la 2.2: sì.** Le informazioni sono sufficienti per il design system, a condizione che la 2.2:
- includa la decisione sulla base dei componenti e sul carattere;
- parta dalla sessione di schermate del §12.3, se la autorizzi.
