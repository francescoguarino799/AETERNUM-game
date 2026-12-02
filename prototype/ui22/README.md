# Prototipi dell'interfaccia, fase 2.2

Le stesse tre viste costruite due volte, sullo stesso sfondo, con gli stessi dati, testi, caratteri, prove d'input e misure:
- la barra superiore;
- il pannello con le schede «Altre», la lista lunga e due azioni;
- la finestra di conferma.

| Eseguibile | Implementazione |
|---|---|
| `ui22_native` | Dalla fase 2.2b: lo strato dell'interfaccia del gioco, `src/ui` (target `aeternum_ui`), in `native/main_ui.cpp` |
| `ui22_native_v22` | La versione nativa della 2.2, con tema, testo e contesto propri (`native/main_native.cpp`, `theme.cpp`, `text.cpp`, `ui.cpp`), tenuta per confronto |
| `ui22_rmlui` | RmlUi 6.3 con il backend SDL e OpenGL 3 che il gioco già compila (`rml/`) |

**Lo sfondo** è la mappa vera del gioco (`data/geo/build/world.aegeo`).

**La decisione** è registrata in [PHASE_2_2_ARCHITECTURE_DECISION.md](../../docs/reports/gui/PHASE_2_2_ARCHITECTURE_DECISION.md).

## Compilare

È un progetto CMake a parte: aggiunge AETERNUM come sottocartella e compila solo ciò che collega. Le cartelle e i target del gioco non vengono toccati. In Git Bash:

```bash
source scripts/env.sh
R=$PWD/build/release/_deps   # sorgenti delle dipendenze già scaricati dal gioco
cmake -S prototype/ui22 -B build/ui22 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DFETCHCONTENT_SOURCE_DIR_SDL3=$R/sdl3-src -DFETCHCONTENT_SOURCE_DIR_RMLUI=$R/rmlui-src -DFETCHCONTENT_SOURCE_DIR_FREETYPE=$R/freetype-src \
  -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=$R/nlohmann_json-src -DFETCHCONTENT_SOURCE_DIR_BOOST=$R/boost-src -DFETCHCONTENT_SOURCE_DIR_CLIPPER2=$R/clipper2-src \
  -DFETCHCONTENT_SOURCE_DIR_EARCUT=$R/earcut-src -DFETCHCONTENT_SOURCE_DIR_LUA=$R/lua-src -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=$R/googletest-src
node tools/ui_design/tokens_to_rcss.js prototype/ui22/rml/components.rcss.in prototype/ui22/rml/components.rcss
ninja -C build/ui22 ui22_native ui22_native_v22 ui22_rmlui
```

## Eseguire

Dalla radice del repository:

```bash
build/ui22/bin/ui22_native.exe --root . --size 1600x900 --test        # la prova d'input: 24 controlli
build/ui22/bin/ui22_rmlui.exe  --root . --size 1920x1080 --measure 1000 # tempo e memoria dell'interfaccia
build/ui22/bin/ui22_native.exe --root . --size 1920x1080 --measure 1000 --no-ui  # la sola mappa, riferimento
build/ui22/bin/ui22_native.exe --root . --size 1920x1080 --display-scale 1.5 --shot out.bmp   # 150% simulato
```

**Opzioni:**
- `--scale S`: preferenza dell'utente, da 0,85 a 1,5;
- `--display-scale D`: densità simulata dello schermo;
- `--lang it|en`;
- `--font ss3|plex` (non in `ui22_native` dalla 2.2b: usa i caratteri dei token, come il gioco);
- `--modal`;
- `--shot FILE.bmp`.

**Tasti:** L cambia lingua. La finestra visibile si apre senza `--shot`, `--test` e `--measure`.

**`UI22_DEBUG=1`** stampa le larghezze delle schede, le azioni e il focus.

**I font del confronto** sono in `fonts/`, con le loro licenze OFL. IBM Plex Sans resta qui e non è distribuito.
