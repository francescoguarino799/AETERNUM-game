# AETERNUM

Grand strategy storico open source, 1444–1821, con un **motore proprio in
C++20** (SDL3, OpenGL 3.3) e una **mappa del pianeta costruita da dati
geografici reali** ([Natural Earth](https://www.naturalearthdata.com/) 5.1.2).

> **Stato: 0.2.0, fase 2.** Funzionano: importazione ripetibile e verificata
> dei dati, mappa mondiale con coste, isole, laghi, fiumi e mari reali, zoom e
> spostamento, livelli di dettaglio, selezione, livello politico dimostrativo
> separato; sistema delle province con geometrie esplicite e versionate,
> validatore geometrico, bozze automatiche, revisione con protezione delle
> geometrie approvate, registro delle fonti; modello delle province con id
> stabili e ciclo di vita (Fase 2.1); editor dei confini nel gioco con
> riferimenti ISTAT; **province su tutto il mondo** (2 934, da unità
> amministrative moderne di Natural Earth, 99,9999% delle terre coperte) e stile
> da atlante con etichette, data e controlli del tempo (Fase 2.2); zone
> marittime e stretti (Fase 2.4); **mondo politico al 1º gennaio 1444**
> (Fase 2.5): 300 entità, popoli senza Stato, sovranità, controllo e pretese per
> ogni provincia, con fonte e confidenza ([docs/history.md](docs/history.md)).
> Tutte le province sono provvisorie (confini moderni) e tutti i dati storici
> sono **bozze**, nessuno verificato da una persona.
> **Non esistono ancora**: confini storici verificati, tempo ed economia nel
> motore C++ (sono nel prototipo Godot), diplomazia, eserciti, IA. Vedi [Limiti](#limiti).

![Pianeta da Natural Earth](docs/images/world.png)

| Province pilota (forme dalle coste reali) | Livello politico dimostrativo |
|---|---|
| ![Province](docs/images/italy_provinces.png) | ![Politica](docs/images/italy_political.png) |
| **Sud-est asiatico a 1:10m** | **Antimeridiano (Figi)** |
| ![Sud-est asiatico](docs/images/southeast_asia.png) | ![Antimeridiano](docs/images/antimeridian.png) |

## Requisiti

- **Windows 10/11 x64**: nessun requisito preinstallato.
  `scripts/setup_toolchain.ps1` scarica CMake 4.4.4, Ninja 1.13.2 e
  llvm-mingw (Clang 23) in `.toolchain/`, verificando i digest SHA-256.
  In alternativa: Visual Studio 2022, CMake ≥ 3.25 e Ninja già installati.
- **Linux**: CMake ≥ 3.25, Ninja, GCC ≥ 12 o Clang ≥ 15, git, curl, python3 e le
  librerie di sviluppo per SDL3 (elenco in `.github/workflows/ci.yml`).
- GPU con **OpenGL 3.3 core**.
- Rete al primo `configure` (dipendenze, verificate con SHA-256) e al primo
  download dei dati (~55 MB).

## Avvio rapido (Windows, PowerShell)

```powershell
# 1. Toolchain portatile (una volta)
powershell -ExecutionPolicy Bypass -File scripts\setup_toolchain.ps1

# 2. Configura, compila, scarica e verifica i dati, importa, esegue i test
powershell -ExecutionPolicy Bypass -File scripts\build.ps1

# 3. Gioca
build\release\bin\aeternum.exe
```

### Linux

```bash
scripts/build.sh            # configura, compila, dati, importazione, test, test di resa
build/release/bin/aeternum
```

### Passo per passo

```bash
cmake --preset release                              # configura (scarica le dipendenze)
cmake --build --preset release                      # compila
scripts/fetch_natural_earth.sh                      # (o .ps1) scarica e verifica i dati
build/release/bin/aeternum_import                   # data/geo/build/world.aegeo
ctest --preset release                              # test
build/release/bin/aeternum                          # gioco
```

L'importatore non fa nulla se il file è aggiornato; `--force` rigenera,
`--check` dice se è superato, `places NOME` cerca coordinate nei dati.

### Province e fonti

```powershell
scripts\provinces.ps1 validate                      # tutto il mondo (o --set ID, --region, --provinces)
scripts\provinces.ps1 navigation --verify           # rete marittima salvata = geometrie (--write per aggiornarla)
scripts\provinces.ps1 check-verified                # le geometrie approvate non sono cambiate
scripts\provinces.ps1 generate --set italia_pilota --dry-run
scripts\provinces.ps1 record-edits --set ID --by github:<utente> --note "..."
build\release\bin\aeternum_validate.exe             # registro delle fonti e provenienza
```

Editor dei confini nel gioco (tasto **E** su una provincia selezionata):

```powershell
scripts\fetch_istat.ps1                               # riferimenti ISTAT (una volta)
build\release\bin\aeternum.exe --author github:<utente> --edit aosta --reference regioni
```

Comandi, salvataggio, copie di sicurezza e fonti: [docs/editor.md](docs/editor.md).
Province del mondo, regole e copertura: [docs/world.md](docs/world.md)
(`scripts\provinces.ps1 generate --set mondo`, `scripts\provinces.ps1 coverage-report`).
Formato, validatore e revisione: [docs/provinces.md](docs/provinces.md).

## Comandi di gioco

Il gioco si apre sul menu principale ([docs/main-menu.md](docs/main-menu.md)):
frecce e Invio o mouse; «Nuova Partita» apre la schermata di selezione
([docs/start-screen.md](docs/start-screen.md)): scenario, nazione (ricerca, filtri,
clic sulla mappa, consigliate, casuale) o salvataggio, poi «Gioca». `--skip-menu` (o `--view`, `--select`, `--mode`) apre subito la mappa.

| Azione | Comando |
|---|---|
| Interfaccia | barra in alto con gli indicatori reali dello Stato governato, barra a sinistra (Governo, Società, Economia, Guerra, Diplomazia, Registro), minimappa cliccabile in basso a sinistra; il pannello della nazione si apre con un clic su uno Stato e si chiude con × o Esc ([docs/interface.md](docs/interface.md)) |
| Comandi | F1 (o «?» sotto la minimappa); F8: galleria delle miniature 3D degli eserciti ([docs/miniatures.md](docs/miniatures.md)) |
| Menu principale | Esc (con nulla di aperto) o F10; dal menu Esc o F10 tornano alla partita |
| Pausa, velocità | Spazio, PagSu / PagGiù (velocità in `data/rules/time.json`) |
| Salvare | F5 (caricare: «Carica Partita» nel menu) |
| Registro della campagna | `J` (avvenimenti dello Stato governato e del mondo) |
| Eserciti | recluta fanteria o cavalleria dalla scheda Economia (addestramento di 60–90 giorni); clic sull'esercito: pannello con Dividi, Unisci, Comandante, Ferma, Sciogli; clic destro sulla destinazione (di nuovo o Invio per confermare), Backspace ferma, Canc scioglie; sulla mappa miniature con l'insegna della nazione e la forza, segnalini quando si allontana lo zoom, suggerimento al passaggio del mouse ([docs/military.md](docs/military.md)) |
| Diplomazia | scheda Diplomazia: opinioni e loro motivi, alleati e tregue; proponi o rompi un'alleanza, invia un dono ([docs/diplomacy.md](docs/diplomacy.md)); gli Stati dell'IA fanno pace, si alleano e dichiarano guerre da soli |
| Guerra | scheda Guerra dello Stato selezionato: dichiarazione (stabilità −1, gli alleati del bersaglio entrano in difesa) e proposta di pace bianca, che l'altro accetta o rifiuta in base al punteggio; le battaglie avvengono da sole tra eserciti in guerra nella stessa provincia; le province occupate hanno righe diagonali nel colore di chi le controlla |
| Spostare la mappa | trascinare, WASD o frecce |
| Zoom | rotella (verso il cursore), `+` / `-` |
| Selezionare | clic sinistro (provincia, lago, terra emersa, mare) |
| Deselezionare | Esc |
| Modalità mappa | selettore sul bordo destro della mappa, oppure `1` fisica (rilievo e colori del suolo di Natural Earth), `2` politica, `3` province, `4` revisione dei confini, `5` diagnostica topologica, `6` zone marittime, `7` economia, `8` religione, `9` evoluzione delle regioni, con legenda, suggerimento e grafico nella scheda Provincia ([docs/cartography.md](docs/cartography.md)) |
| Stretti | `K` |
| Stemmi sulla mappa | `C` |
| Confini moderni (riferimento) | `B` |
| Fiumi | `R` |
| Mondo intero | `H` |
| Screenshot | F12 (in `screenshots/`) |
| Prototipo RmlUi | F7 o `--rmlui`: barra superiore e pannello nazionale fatti con RmlUi al posto di quelli nativi (prova tecnica, spenta di norma; [docs/rmlui-evaluation.md](docs/rmlui-evaluation.md)) |

Opzioni da riga di comando: `aeternum --help` (vista iniziale, selezione,
modalità, screenshot fuori schermo, misura dei tempi).

## Struttura

```
CMakeLists.txt, CMakePresets.json, cmake/     build e dipendenze fissate
src/geo        tipi, proiezione, GeoJSON, validazione, antimeridiano, triangolazione
src/map        camera, livelli di dettaglio, selezione, testo        (senza GL)
src/world      partizione (bozze), campagne, file .aegeo             (senza GL)
src/geodata    manifest e terre 1:10m condivisi dagli strumenti
src/provinces  province ufficiali: formato, validatore, bozze, revisione, CLI aeternum_provinces
src/sources    registro delle fonti, provenienza, CLI aeternum_validate
src/history    mondo storico al 1444: modello, validazione, regole territoriali, CLI aeternum_history
src/sim        simulazione della campagna: stato, calendario, eventi, salvataggi, economia, IA, CLI aeternum_sim
src/heraldry   stemmi, bandiere, sigilli: registro, decodifica, controlli, CLI aeternum_heraldry
src/game       che cosa c'è sotto il cursore, colori                 (senza GL)
src/importer   pipeline e CLI aeternum_import
src/render     renderer OpenGL 3.3
src/app        eseguibile: SDL3, ciclo principale, input, interfaccia, menu principale
tests/         GoogleTest: unità e integrazione sui dati reali
data/geo/sources.json          elenco verificato dei dataset Natural Earth
data/world/provinces/<set>/    set.json + provinces.geojson (province ufficiali)
data/sources/registry.json     registro delle fonti
data/provenance/               provenienza dei dati storici e di gioco
data/history/1444/             dataset storico (entità, popoli, regole, fonti, rapporti)
data/campaigns/                campagne generate (livello politico)
data/heraldry/                 registro araldico e rapporto di copertura
assets/heraldry/               immagini araldiche per entità e ATTRIBUTION.md
assets/ui/main_menu/           sfondo del menu principale e sua provenienza
data/config/links.json         link del menu (vuoti finché non esistono)
data/rules/economy.json        regole dell'economia (scelte di progetto)
data/rules/time.json           velocità, limiti per fotogramma, data finale della campagna
scripts/                       toolchain, download dei dati, build
third_party/                   stb_easy_font, stb_image
prototype/godot/               prototipo della milestone 1 (Godot), funzionante
docs/                          architettura, dati geografici, province, roadmap
```

`data/geo/raw/` (sorgenti scaricate) e `data/geo/build/` (dati derivati) non
sono nel repository: si rigenerano con i comandi sopra.

## Verifiche

`ctest` esegue 353 test: geometria, proiezione, antimeridiano, validazione,
GeoJSON, triangolazione, selezione, camera, file `.aegeo` (anche danneggiati),
partizione, formato e validatore delle province (integrità, autointersezioni,
buchi, sovrapposizioni, lacune, isole, stretti, adiacenze), bozze, protezione
delle geometrie verificate, fonti e provenienza, modello e ciclo di vita degli id,
migrazione dello schema, editor (vertici, parti, fori, annulla, salvataggio,
copie, protezione), shapefile e UTM, zone marittime, mondo storico al 1444 (i 20
controlli della Fase 2.5), confini politici e scheda dello Stato (Fase 2.6), araldica (i 12 controlli della Fase 2.8), menu principale (layout alle risoluzioni di riferimento, navigazione, animazioni a tempo), simulazione della campagna (calendario, ordine degli aggiornamenti, determinismo), salvataggi, economia e IA economica, campagne, opzioni, e test di integrazione sul pianeta
importato (area delle terre, luoghi noti in terra e in mare, laghi, nessun lato
che attraversa l'antimeridiano, integrità delle province pilota). Questi ultimi
vengono saltati, dichiarandolo, se i dati non sono stati importati.

GitHub Actions ([ci.yml](.github/workflows/ci.yml)) è configurata per compilare
e testare su Linux (GCC) e Windows (Clang), importare i dati reali e su Linux
disegnare due screenshot con Mesa sotto Xvfb. Non è ancora stata eseguita.

## Documentazione

- [Architettura del motore](docs/architecture.md)
- [Dati geografici: fonti, licenze, pipeline, formato](docs/geodata.md)
- [Province: formato, disegno, validazione, revisione](docs/provinces.md) · [Mondo](docs/world.md) · [Editor dei confini](docs/editor.md) · [Campagne](docs/campaigns.md) · [Mondo storico al 1444](docs/history.md) · [Mappa politica e scheda dello Stato](docs/political-map.md)
- [Fonti, licenze, provenienza e revisione dei dati](docs/data-sources-and-licensing.md)
- [Mappa strategica: terreno, modalità di mappa, eserciti](docs/cartography.md) · [Miniature degli eserciti](docs/miniatures.md)
- [Godot 4 come motore grafico: prototipo e decisione](docs/godot4-evaluation.md) ([prototype/godot4-render](prototype/godot4-render/README.md))
- [Diplomazia](docs/diplomacy.md) · [Sovrani, eredi e successioni](docs/dynasties.md) · [Eventi di corte in Lua](docs/scripting.md) · [Chi governa nel 1444](docs/rulers.md) · [Politica interna](docs/politics/README.md)
- [Roadmap verso la mappa del 1444](docs/roadmap.md)
- [Componenti di terze parti](THIRD_PARTY.md) · [Changelog](CHANGELOG.md)

## Limiti

- Province solo nella regione pilota italiana, tutte **bozze automatiche**
  (Voronoi sulle coste reali): nessun confine è approvato né storico.
- Validazione topologica di tutte le province (docs/topology.md): circa 2 minuti sul mondo intero; le
  segnalazioni ancora aperte sono elencate in `build/reports/provinces/validate.md`.
- Zone marittime provvisorie (docs/seas.md): delimitazioni convenzionali da rivedere; nessun porto né movimento navale.
- I possedimenti di `demo_1444` sono dimostrativi e **non verificati**.
- Mondo storico al 1444 (docs/history.md): tutto in bozza; le fonti citate sono articoli di Wikipedia
  verificati nell'esistenza ma non confrontati affermazione per affermazione; granularità delle province
  moderna; 1 217 province senza titolare (40 disabitate), soprattutto in Africa, Americhe e Oceania.
- Nessuna meccanica di gioco nel motore C++: tempo, economia e salvataggi
  esistono per ora solo nel [prototipo Godot](prototype/godot/).
- Interfaccia di debug con font bitmap solo ASCII (gli accenti vengono tolti).
- Linee da 1 pixel; nessuna etichetta sulla mappa.
- Verificato localmente solo con Clang 23 su Windows (Intel UHD 770). GCC,
  MSVC e Linux non sono stati provati: la CI li prevede ma non è ancora stata
  eseguita (il repository non ha ancora un remoto GitHub).

## Licenze

Codice e dati del progetto: [MIT](LICENSE). Dati geografici: Natural Earth,
pubblico dominio — *Made with Natural Earth*. Dipendenze: vedi
[THIRD_PARTY.md](THIRD_PARTY.md).
