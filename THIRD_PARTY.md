# Componenti di terze parti

Tutte le dipendenze sono fissate a una versione precisa e verificate con hash.
Nessuna viene copiata nel repository, tranne `stb_easy_font.h`, `stb_truetype.h` e `stb_image.h` (file singoli,
pubblico dominio / MIT) e i file di intestazione di cgltf e sol2 (MIT, tabella
«Codice incluso»).

## Librerie (scaricate da CMake al primo `configure`)

| Componente | Versione | Licenza | Uso | Verifica |
|---|---|---|---|---|
| [SDL3](https://github.com/libsdl-org/SDL) | 3.4.18 | zlib | finestra, input, contesto OpenGL | SHA-256 in `cmake/AeternumDependencies.cmake` |
| [Clipper2](https://github.com/AngusJohnson/Clipper2) | 1.5.4 | Boost Software License 1.0 | operazioni booleane sui poligoni (riparazione, ritaglio, partizione) | SHA-256 |
| [earcut.hpp](https://github.com/mapbox/earcut.hpp) | 2.2.4 | ISC | triangolazione di poligoni con buchi | SHA-256 |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.12.0 | MIT | lettura di GeoJSON e file di dati | SHA-256 |
| [Boost Graph Library](https://github.com/boostorg/graph) (dall'archivio CMake ufficiale di [Boost](https://github.com/boostorg/boost/releases/tag/boost-1.89.0)) | 1.89.0 (14 agosto 2025) | Boost Software License 1.0 (`LICENSE_1_0.txt` nell'archivio) | percorsi minimi degli eserciti (A* e Dijkstra), solo `src/sim/movement_graph.cpp` | SHA-256 `67acec02…11f74` in `cmake/AeternumDependencies.cmake` (lo stesso dei metadati della release); archivio tenuto in `.deps/` |
| [RmlUi](https://github.com/mikke89/RmlUi) | 6.3 (22 agosto 2026) | MIT (`LICENSE.txt`); contenitori inclusi robin_hood e itlib MIT; loader OpenGL glad del backend con licenza Khronos (stile MIT) | **solo il prototipo d'interfaccia** della fase UI-1 (`AETERNUM_WITH_RMLUI`, [docs/rmlui-evaluation.md](docs/rmlui-evaluation.md)): libreria, piattaforma SDL e renderer OpenGL 3 ufficiali; il renderer è compilato da una copia con una riga adattata | SHA-256 `d977298b…1dbdede` calcolato sullo scaricamento del tag; archivio in `.deps/`; nessun font, immagine o esempio di RmlUi è usato |
| [FreeType](https://freetype.org) | 2.13.3 | FreeType License (FTL), scelta tra FTL e GPLv2 | motore dei font di RmlUi (solo con il prototipo); zlib, bzip2, PNG, HarfBuzz e Brotli disattivati | SHA-256 `05503506…f063289` calcolato sull'archivio ufficiale di download.savannah.gnu.org; archivio in `.deps/` |
| [Lua](https://www.lua.org) | 5.4.9 | MIT (`LICENSE`/`lua.h` nell'archivio) | eventi di corte in script, in sandbox ([docs/scripting.md](docs/scripting.md)); compilata come libreria statica senza `lua.c` e `luac.c` | SHA-256 `2335b6c5…6fb8e6` in `cmake/AeternumDependencies.cmake`; archivio in `.deps/` |
| [GoogleTest](https://github.com/google/googletest) | 1.17.0 | BSD-3-Clause | test | SHA-256 |
| [stb_easy_font](https://github.com/nothings/stb) | commit `003501f` | pubblico dominio o MIT | testo dell'interfaccia di debug | `third_party/stb/` |
| [stb_truetype](https://github.com/nothings/stb) | v1.26, commit `6e9f34d` | pubblico dominio o MIT | font TrueType della mappa e dell'interfaccia | `third_party/stb/`, SHA-256 `ecd30b05e0dd4fea3a13c26810dd9e1992dc379049482c393d5a19e6b5090aab` |
| [stb_image](https://github.com/nothings/stb) | v2.30, commit `013ac3b` | pubblico dominio o MIT | decodifica PNG e JPEG degli stemmi (Fase 2.8) | `third_party/stb/`, SHA-256 `594c2fe35d49488b4382dbfaec8f98366defca819d916ac95becf3e75f4200b3` |

Citazione richiesta dalla FreeType License per i build con il prototipo RmlUi:
*Portions of this software are copyright © 2024 The FreeType Project
(www.freetype.org). All rights reserved.* Se RmlUi fosse adottato, la stessa
riga andrebbe anche nei Crediti del gioco.

## Prototipo di resa (non fa parte del gioco)

| Componente | Versione | Licenza | Uso | Verifica |
|---|---|---|---|---|
| [Godot Engine](https://godotengine.org) | 4.7.2-stable | MIT | prototipo grafico separato in `prototype/godot4-render` ([docs/godot4-evaluation.md](docs/godot4-evaluation.md)); il gioco non lo usa né lo distribuisce | scaricato dalle release ufficiali su GitHub e verificato con `SHA512-SUMS.txt` della release (`prototype/godot4-render/tools/setup_godot.ps1`); non nel repository |

## Codice incluso (nel repository, `third_party/`)

| Componente | Versione | Licenza | Uso | Verifica |
|---|---|---|---|---|
| sol2 (ThePhD e contributori) | 3.3.0 | MIT (in testa a ogni file) | legame C++–Lua degli eventi di corte, usato solo in `src/sim/court_events.cpp` | `sol.hpp`, `config.hpp`, `forward.hpp` dagli asset della release v3.3.0; **una modifica** in `sol.hpp` per Clang 23, descritta con gli SHA-256 originali e modificato in `third_party/sol2/PATCH.md` |
| cgltf (Johannes Kuhlmann) | 1.15 | MIT (in fondo a `third_party/cgltf/cgltf.h`) | lettura dei modelli glTF/GLB delle miniature (docs/miniatures.md) | da github.com/jkuhlmann/cgltf, tag v1.15, SHA-256 `e378a21c084bf1f288bb799de827bb26906efb024255f1ecf1705ea13f11c6ec` |
| algoritmi di [ElectoralSim](https://github.com/Ayush12358/ElectoralSim) (Ayush Joshi / Ayush Maurya) | 0.2.1, commit `bb2db033` (8 giugno 2026) | Apache License 2.0 (`third_party/electoralsim/LICENSE`, avviso `third_party/electoralsim/NOTICE`) | **porting selettivo in C++**, non il pacchetto Python: ripartizione dei seggi (D'Hondt, Sainte-Laguë, Hare, Droop), coalizioni minime e connesse, tensione e stabilità delle coalizioni, probabilità di caduta di un governo, portafogli di Laver-Shepsle, vincitore di Condorcet; in `src/sim/electoral.cpp` con l'intestazione Apache e le modifiche dichiarate ([docs/politics/ELECTORALSIM_INTEGRATION.md](docs/politics/ELECTORALSIM_INTEGRATION.md)) | codice letto dal repository al commit indicato; risultati attesi dei suoi test riprodotti in `tests/test_politics.cpp` |

## Font (nel repository, `assets/fonts/`)

| Font | Autore | Licenza | Uso | Verifica |
|---|---|---|---|---|
| IM FELL English (`IMFeENrm28P.ttf`) | Igino Marini | SIL Open Font License 1.1 (`OFL-IM-FELL.txt`) | pannelli, barra superiore, nomi delle province | da google/fonts `ofl/imfellenglish`, SHA-256 `fe9705bbde51af802719246d4608d08d37bde956ab99d9a590da996a5221a24c` |
| IM FELL English SC (`IMFeENsc28P.ttf`) | Igino Marini | SIL Open Font License 1.1 | etichette della mappa, titoli | da google/fonts `ofl/imfellenglishsc`, SHA-256 `102324fb5434bb5da7963533426b0ad44c85bbc9e7755067535c9d11464a176b` |

## Immagini dell'interfaccia (nel repository, `assets/ui/`)

| Immagine | Origine | Licenza | Uso | Verifica |
|---|---|---|---|---|
| Sfondo del menu principale (`main_menu/background.jpg`) | ritaglio del panorama dell'immagine di riferimento fornita per la Fase 2.9 | **da confermare**: autore e licenza non dichiarati | sfondo della schermata iniziale | `main_menu/background.json` (SHA-256 dell'originale, ritaglio) |

Prima di distribuire il gioco, la licenza dello sfondo va confermata o l'immagine
sostituita: senza il file il menu si disegna sul fondo scuro.

La OFL permette di distribuire i font con il gioco purché non vengano venduti
da soli e la licenza li accompagni.

Nota su Clipper2 1.5.4: usa `std::back_inserter` senza includere `<iterator>`;
con libc++ recente non compila. `cmake/AeternumDependencies.cmake` forza
l'inclusione per quel solo bersaglio.

Nota su Boost 1.89.0: si usano solo gli algoritmi di Boost.Graph, che sono
header only. `Boost::graph` è invece una libreria compilata (lettori GraphML e
Graphviz, con Regex) con dipendenze compilate (Serialization, Random): il
bersaglio `aeternum_boost_graph` raccoglie soltanto le cartelle di intestazioni
di Boost.Graph e delle sue dipendenze (71), così nessuna libreria di Boost viene
compilata. La Boost Software License non chiede attribuzione per i binari.

## Miniature degli eserciti (nel repository, `assets/armies/`)

| Immagine | Origine | Licenza | Uso | Verifica |
|---|---|---|---|---|
| `toen/tileset-v1.0.png` | *Toen's Medieval Strategy Sprite Pack v.1.0 (16x16)* di André Marí Coppola («Toen»), da OpenGameArt | **CC BY 4.0** (testo dell'autore nell'archivio, copiato in `toen/License and atribution info.txt`; la pagina di OpenGameArt indica CC BY 3.0) | tre figure (fante, cavaliere, macchina d'assedio) tinte al caricamento con il colore della nazione | [assets/armies/ATTRIBUTION.md](assets/armies/ATTRIBUTION.md): SHA-256 dell'archivio e del foglio originale non modificato |

Valutati e non usati: *Retro Medieval Kit* di Kenney (CC0, ma solo edifici e
mura, nessun soldato) e il soldato low-poly CC0 di OpenGameArt (solo file
`.blend`, Blender non è installato; un solo lanciere, nessun cavaliere).

La CC BY chiede l'attribuzione: la pagina «Crediti» del menu la mostra, perché legge
le tabelle di questo file.

## Strumenti (facoltativi, `scripts/setup_toolchain.ps1`)

| Strumento | Versione | Licenza | Verifica |
|---|---|---|---|
| [CMake](https://github.com/Kitware/CMake) | 4.4.4 | BSD-3-Clause | digest SHA-256 di GitHub |
| [Ninja](https://github.com/ninja-build/ninja) | 1.13.2 | Apache-2.0 | digest SHA-256 di GitHub |
| [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) | 20261006 | Apache-2.0 con eccezione LLVM e altre (vedi pacchetto) | digest SHA-256 di GitHub |

Gli eseguibili prodotti con llvm-mingw includono staticamente libc++ e
libunwind (Apache-2.0 con eccezione LLVM: nessun obbligo di attribuzione per
i binari).

## Dati

Questo file riguarda il **software**. Le fonti di **dati** (geografici e
storici), con licenza, prove, obblighi e stato di revisione, sono nel registro
[`data/sources/registry.json`](data/sources/registry.json); regole e
differenze tra i livelli di licenza in
[docs/data-sources-and-licensing.md](docs/data-sources-and-licensing.md).
L'elenco aggiornato delle attribuzioni si ottiene con `aeternum_validate --credits`.

Geografia: [Natural Earth](https://www.naturalearthdata.com/) 5.1.2, **pubblico
dominio** ([condizioni d'uso](https://www.naturalearthdata.com/about/terms-of-use/)).
*Made with Natural Earth.* Storia e simboli (tutti in bozza, vedi il registro):
voci di Wikipedia citate come riferimento, immagini di Wikimedia Commons con la
licenza di ogni file (`assets/heraldry/ATTRIBUTION.md`) e, per la ricerca dei
simboli, i metadati del [Flags Repository](https://github.com/niemela/flags)
(*Flags Repository, Copyright (c) 2026 Fredrik Niemelä, CC BY-SA 4.0*): il
database derivato `data/heraldry/flags_repository.json` resta sotto CC BY-SA 4.0.
