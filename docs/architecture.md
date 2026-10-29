# Architettura del motore

AETERNUM usa un motore proprio in C++20: SDL3 per finestra e input, OpenGL 3.3
core per il disegno, CMake (preset `release`, `debug`, `ci`) per la
compilazione. Nessun game engine esterno. Il prototipo Godot in
`prototype/godot/` è solo un riferimento storico e non fa parte del motore.

Questo documento descrive il codice com'è in `src/` (aggiornato nella Fase
1.1B). I dettagli dei singoli sistemi sono nei documenti collegati.

## Moduli

Librerie statiche dichiarate in `src/CMakeLists.txt`, dal basso verso l'alto.
Solo `aeternum_render` e l'eseguibile `aeternum` usano OpenGL e SDL; tutto il
resto è logica pura, verificata senza finestra da `aeternum_tests`.

| Libreria | Cartella | Compito | Dipende da |
|---|---|---|---|
| `aeternum_geo` | `src/geo` | tipi lon/lat, proiezioni, GeoJSON, validazione e riparazione dei poligoni, antimeridiano, ritaglio (Clipper2), triangolazione (earcut) | — |
| `aeternum_map` | `src/map` | camera, livello di dettaglio, indice spaziale e selezione, testo (ripiegamento ASCII) | geo |
| `aeternum_world` | `src/world` | mappa del mondo, partizione, campagna (titolari, entità), file binario `.aegeo` | geo |
| `aeternum_sources` | `src/sources` | registro delle fonti, licenze, provenienza, regole di revisione | geo |
| `aeternum_geodata` | `src/geodata` | manifest dei dati scaricati, terre 1:10m pulite, lettura shapefile | geo |
| `aeternum_provinces` | `src/provinces` | formato ufficiale delle province, validatore, topologia, zone marittime e rete di navigazione, bozze, riparazioni, rapporti, SHA-256 | world, sources, geodata |
| `aeternum_importer_lib` | `src/importer` | pipeline di importazione verso `world.aegeo` | world, map, geodata, provinces |
| `aeternum_editor` | `src/editor` | sessione di modifica dei confini, livelli di riferimento | provinces, geodata |
| `aeternum_history` | `src/history` | dataset storico `data/history`, validazione, regole territoriali, costruzione ripetibile della campagna | world, sources |
| `aeternum_heraldry` | `src/heraldry` | registro araldico, decodifica immagini (stb_image), controlli di provenienza e licenza | geo (provinces privata) |
| `aeternum_sim` | `src/sim` | stato della partita, calendario, orologio, eventi, casualità con seme, salvataggi, economia, IA economica e militare, eserciti, guerre e battaglie terrestri | world (Boost.Graph privata) |
| `aeternum_game` | `src/game` | logica dell'interfaccia senza GL: cosa c'è sotto il cursore, mappa politica, etichette degli Stati, scheda dello Stato, scheda economia, emblemi, menu principale, schermata di selezione (catalogo delle nazioni, filtri, consigliate), figure degli eserciti (atlante, composizione, livello di dettaglio), interfaccia strategica (indicatori, rapporti, scheda della provincia, minimappa, disposizione), zone marittime, diagnostica | world, map, heraldry, sim |
| `aeternum_render` | `src/render` | caricatore OpenGL proprio, renderer della mappa, font TrueType, framebuffer fuori schermo | world, map |
| `aeternum_ui_rml` (solo con `AETERNUM_WITH_RMLUI`) | `src/ui_rml` | prototipo d'interfaccia RmlUi della fase UI-1 ([rmlui-evaluation.md](rmlui-evaluation.md)): contesto, documento, modello dati, vista della campagna; senza SDL né GL | sim, RmlUi (FreeType); il gioco aggiunge piattaforma SDL e renderer GL3 di RmlUi (`aeternum_rmlui_backend`, `src/app/rml_prototype.cpp`) |

Eseguibili:

| Eseguibile | Sorgente | Uso |
|---|---|---|
| `aeternum` | `src/app` | il gioco |
| `aeternum_import` | `src/importer/main.cpp` | Natural Earth + province → `data/geo/build/world.aegeo` |
| `aeternum_validate` | `src/sources/main.cpp` | fonti e provenienza (`--release`, `--github`, `--credits`) |
| `aeternum_provinces` | `src/provinces/main.cpp` | `validate`, `check-verified`, `navigation --verify`, bozze e revisione |
| `aeternum_history` | `src/history/main.cpp` | `validate`, `build` (`--check` confronta senza scrivere), `coverage` |
| `aeternum_heraldry` | `src/heraldry/main.cpp` | `check` |
| `aeternum_sim` | `src/sim/main.cpp` | `run` simulazione accelerata senza finestra, `economy` studio economico, `paths` prestazioni del movimento |

Dipendenze esterne, scaricate da CMake (`cmake/AeternumDependencies.cmake`,
versioni fissate): Clipper2 1.5.4, earcut.hpp 2.2.4, nlohmann/json 3.12.0,
Boost 1.89.0 (solo le intestazioni di Boost.Graph, archivio in `.deps/`),
SDL3 3.4.18, GoogleTest 1.17.0. In `third_party/stb`: stb_image,
stb_truetype, stb_easy_font. Elenco e licenze in `THIRD_PARTY.md`.

## Avvio e ciclo principale

- `src/app/main.cpp` legge le opzioni (`options.*`) e chiama `Application::run()`.
- `Application` (`application.*`) apre la finestra SDL3, crea il contesto
  OpenGL, carica `world.aegeo` e i caratteri, poi gira un unico ciclo
  eventi → aggiornamento → disegno.
- Due scene nello stesso ciclo: `Scene::Menu` (menu principale,
  `menu_ui.cpp`) e `Scene::Map` (la mappa). Esc o F10 dalla mappa riaprono
  il menu, che permette di riprendere la partita.
- Il codice dell'applicazione è diviso per area: `atlas_ui.cpp` (cornice,
  barra superiore, legende, etichette), `politics_ui.cpp` (mappa politica,
  scheda dello Stato, economia), `sea_ui.cpp` (zone marittime),
  `editor_mode.cpp` (editor dei confini), `menu_ui.cpp` (menu).
- A ogni fotogramma l'orologio della simulazione converte il tempo reale in
  giorni; la simulazione avanza e restituisce un resoconto; l'interfaccia
  disegna lo stato e lo cambia solo tramite azioni della simulazione.

## Dati e flusso

```
scripts/fetch_natural_earth  →  data/geo/raw/*.geojson (verificati con hash)
aeternum_import              →  data/geo/build/world.aegeo (geografia + province)
aeternum_history build       →  data/campaigns/world_1444/ dal dataset data/history/1444
aeternum                     →  legge .aegeo, campagna, araldica, regole
                                (data/rules/time.json, economy.json)
```

- Geografia e province vivono nel file `.aegeo`; i possedimenti nella
  campagna; lo stato dinamico in `sim::GameState`. I livelli restano separati
  fino al disegno (vedi [provinces.md](provinces.md), [world.md](world.md)).
- `aeternum_history build --check` ricostruisce la campagna e la confronta con
  i file versionati senza scrivere: la procedura di build lo esegue sempre.
- I salvataggi vanno nella cartella utente (`SDL_GetPrefPath`) o in quella
  indicata da `--saves`.

## Province, possesso e mappa politica

- Le province hanno id stabili e ciclo di vita ([provinces.md](provinces.md)).
  La validazione considera tutte le province come una sola partizione
  ([topology.md](topology.md)); le zone marittime e la rete di navigazione
  sono in [seas.md](seas.md).
- Il titolare di ogni provincia viene dalla campagna; i confini politici sono
  derivati dai titolari e aggiornati quando un titolare cambia
  ([political-map.md](political-map.md)).

## Storia e araldica

- `aeternum_history` valida il dataset del 1º gennaio 1444 e ne costruisce la
  campagna in modo ripetibile ([history.md](history.md)).
- `aeternum_heraldry` controlla che ogni immagine araldica abbia provenienza,
  licenza e periodo; nel gioco, dove manca un simbolo, c'è un segnaposto
  dichiarato ([heraldry.md](heraldry.md)).

## Simulazione

Dettagli in [simulation.md](simulation.md), [economy.md](economy.md),
[ai.md](ai.md).

- `sim::GameState` è l'unica fonte dello stato della partita e possiede la
  `world::Campaign`; il gioco ne tiene solo un puntatore.
- `sim::SimulationClock`: pausa, velocità e arretrato di giorni, configurati
  da `data/rules/time.json`.
- `sim::Simulation`: calendario a giorni interi, sistemi giornalieri, mensili
  e annuali registrati come funzioni, eventi programmati con priorità e
  annullamento, casualità con seme; `run` restituisce un `AdvanceReport`.
- Salvataggi (`save.*`): formato versionato (versione 4, con migrazioni da 1, 2 e
  3), scrittura atomica, file danneggiati riconosciuti.
- Eserciti (`military.*`, `movement_graph.*`, [military.md](military.md)):
  reclutamento con addestramento, reggimenti per tipo, comandanti generati,
  guerre come relazioni, battaglie giornaliere con la casualità della partita,
  ritirate, rinforzi, occupazione separata dalla proprietà, IA militare di
  base (`ai.*`); mantenimento nei conti, accesso alle province, ordini e
  marcia quotidiana. La rete terrestre è costruita una volta dalla mappa
  importata; i percorsi minimi usano la Boost Graph Library 1.89.0 (A\*,
  Dijkstra), confinata in `movement_graph.cpp`. Il gioco disegna eserciti,
  percorsi e pannello in `src/app/army_ui.cpp`.
- Economia (`economy.*`) in aritmetica intera (millesimi) e prima IA
  economica (`ai.*`), eseguite ogni mese.
- Notifiche (`journal.*`): legge il registro della partita e ne estrae ciò che
  riguarda il giocatore o il mondo; il gioco ne mostra gli avvisi e il registro
  (tasto J) senza tenere una copia dello stato.
- La valutazione di OpenVic-Simulation come motore alternativo è in
  [openvic-evaluation.md](openvic-evaluation.md): non integrato.

## Disegno

- Ogni livello è un vertex buffer `(x, y, indice elemento)` più un buffer di
  triangoli e uno di segmenti, caricati una volta (`GL_STATIC_DRAW`). Niente
  viene riletto, ritriangolato o ricaricato per fotogramma.
- I colori per elemento (proprietario, modalità di mappa) vengono da una
  **texture palette** letta nel fragment shader con l'indice dell'elemento:
  cambiare proprietario a una provincia aggiorna un texel, non la geometria.
- **Livello di dettaglio** per pixel per grado: 1:110m sotto 5, 1:50m sotto 22,
  poi 1:10m (`map/lod.hpp`). La selezione usa sempre 1:10m.
- **Avvolgimento est-ovest:** il mondo è disegnato fino a tre volte con uno
  scostamento di ±360° quando la vista attraversa l'antimeridiano.
- Testo: `render::FontAtlas` con stb_truetype e il carattere IM FELL English
  (`assets/fonts`, SIL OFL) per mappa e interfaccia; stb_easy_font resta solo
  per la sovrapposizione di debug.
- Antialiasing MSAA 4x (se il driver lo rifiuta si riprova senza).
  Screenshot e test di resa in un framebuffer fuori schermo, quindi
  funzionano anche con finestra nascosta.
- `aeternum_render` non dipende da SDL: riceve una funzione per caricare i
  puntatori OpenGL (`gl::load`).

## Selezione

`game::MapQuery` cerca, in quest'ordine: lago, provincia, terra emersa (1:10m),
mare con nome, oceano aperto. Ogni livello ha una griglia uniforme sui limiti
degli elementi (`map::FeatureIndex`) e un test punto-nel-poligono esatto che
rispetta i buchi; se più elementi contengono il punto vince il più piccolo.

## Build, test e controlli

- `scripts/build.ps1` (Windows) e `scripts/build.sh` (Linux/macOS) sono la
  procedura ufficiale: configurazione e build, fonti e provenienza, geometrie
  verificate invariate, download verificato di Natural Earth, importazione,
  validazione delle province, dataset storico, `world_1444` riproducibile,
  araldica, rete marittima, test, prova di resa fuori schermo.
- `scripts/setup_toolchain.ps1` installa in `.toolchain/` CMake, Ninja e
  llvm-mingw con verifica SHA-256, senza diritti di amministratore.
- Test: un solo eseguibile `aeternum_tests` (GoogleTest, `tests/`), eseguito
  con `ctest --preset <preset>`.
- CI: `.github/workflows/ci.yml`. Il job Windows esegue `build.ps1` con il
  preset `ci` (avvisi trattati come errori), senza prova di resa perché i
  runner Windows non hanno OpenGL 3.3; il job Linux esegue `build.sh` e la
  prova di resa con Mesa.

## Prestazioni misurate

Misura della Fase 2, prima della mappa politica, delle etichette e della
simulazione; non ripetuta da allora. Intel UHD Graphics 770, 1600×900,
MSAA 4x, senza vsync (`--no-vsync --frames 300`):

| Vista | Dettaglio | Tempo per fotogramma |
|---|---|---:|
| Mondo intero | 1:110m | 0,8 ms |
| Italia | 1:10m | 2,4 ms |
| Sud-est asiatico | 1:10m | 2,4 ms |
| Pacifico sull'antimeridiano (due copie) | 1:10m | 4,1 ms |

## Scelte e motivazioni

| Scelta | Motivo |
|---|---|
| Natural Earth GeoJSON + nlohmann/json invece di GDAL | Nessuna dipendenza di sistema pesante; file verificabili con hash; letti solo all'importazione. |
| Clipper2 per riparazione, ritaglio e partizione | Robusto su poligoni con buchi e autointersezioni, licenza permissiva, aritmetica intera deterministica. |
| earcut per la triangolazione | Gestisce buchi e poligoni enormi velocemente; licenza ISC. |
| File binario proprio `.aegeo` | Caricamento immediato, indici validati, nessuna dipendenza in lettura. |
| Geometria in lon/lat, proiezione al caricamento | La proiezione è sostituibile senza rigenerare i dati. |
| Caricatore OpenGL scritto a mano | Poche decine di funzioni, nessun codice generato. |
| Simulazione senza grafica, sistemi come funzioni | Testabile e deterministica senza finestra; stesso stile a callback del resto del codice. |
| Economia in interi (millesimi) | Risultati identici su ogni piattaforma e compilatore. |
| Toolchain portatile (llvm-mingw) su Windows | Build riproducibile senza installare Visual Studio; runtime C++ collegato staticamente. |

## Limiti noti

- Indice spaziale a griglia uniforme: sufficiente per circa 2900 province, da
  rivedere se il numero crescerà molto.
- Nessuna suddivisione in tessere: tutto il mondo è caricato in memoria.
- Le prestazioni sopra non sono state rimisurate dopo le Fasi 2.6–3.4.
