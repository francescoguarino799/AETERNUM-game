# OpenVic-Simulation: valutazione e prova d'integrazione

Data: 26 ottobre 2026. Repository esaminato:
<https://github.com/OpenVicProject/OpenVic-Simulation>, commit `8d7ac71`
(15 ottobre 2026), sottomoduli `openvic-dataloader` `fa8be93` e `lexy-vdf`
`b397f31`.

La prova è stata fatta **fuori dal repository di AETERNUM**, in una cartella
temporanea (`%TEMP%\ovp`), senza modificare la build principale. Nessun file di
OpenVic è stato copiato in AETERNUM.

**Voto: 3 su 10** (utilità ridotta: studiarne il codice, non integrarlo). Le
ragioni sono nella sezione 6.

---

## 1. Che cos'è, verificato sul codice

| Aspetto | Fatto verificato |
|---|---|
| Licenza | MIT (`LICENSE.md`); dipendenze in `COPYRIGHT`: function2 BSL-1.0, foonathan/memory Zlib, plf_colony Zlib, spdlog, type_safe, ordered-map, xoshiro, lexy-vdf, openvic-dataloader MIT. Compatibile con AETERNUM, con obbligo di avviso di copyright |
| Standard | C++20 (`.clang-format`: `Standard: c++20`) |
| Build | CMake ≥ 3.28 (AETERNUM: 3.24), Ninja, **Python 3 obbligatorio** (generazione di codice in `OpenVicScripts.cmake`), due sottomoduli, 16 dipendenze scaricate da CMake: dryad, fmt 11.2, function2, int128, lexy, memory, openvic_scripts, ordered-map, plf_colony, range-v3, snitch, spdlog, std_function, type_safe, vmcontainer, xoshiro |
| Dimensione | circa 65 000 righe in `src/openvic-simulation` (64 803 sommando i moduli); il modulo più grande è `core` (~20 000: contenitori, ECS, memoria, virgola fissa) |
| Dati | **nessuno.** `Dataloader::search_for_game_path` cerca un'installazione di Victoria 2 (Steam, registro di Windows); l'eseguibile `headless` senza il gioco si ferma con «Search for base directory path failed!» |
| Integrazione documentata | `add_subdirectory(openvic-simulation)` e `openvic::simulation` (README) |

### Sistemi: implementati, parziali, assenti

Stato dedotto dal codice e dai test, **non da partite giocate**: senza i file di
Victoria 2 nessun sistema di gioco può essere eseguito.

| Sistema | Stato nel codice |
|---|---|
| Orologio (`misc/SimulationClock`) | implementato; provato nella prova d'integrazione |
| Numeri a virgola fissa 48.16 (`core/object/FixedPoint`) | implementato; provato |
| Percorsi A* e «fringe» (`pathfinding/`) | implementato, con test |
| Mercato dei beni (`economy/trading/`) | implementato, con test |
| Province, regioni, terreno, modalità di mappa (`map/`) | implementato, dati da Victoria 2 |
| Popolazione, culture, religioni (`population/`) | implementato, dati da Victoria 2, nessun test |
| Produzione, edifici (`economy/`) | implementato con TODO aperti (per esempio «add construction costs to actor»), nessun test |
| Politica, ideologie, riforme, partiti (`politics/`) | implementato, dati da Victoria 2, nessun test |
| Ricerca e invenzioni (`research/`) | implementato, dati da Victoria 2 |
| Eserciti, comandanti, schieramento (`military/`) | **parziale**: tipi di unità, gruppi, movimento con TODO («calculate … movement cost», «check if in combat», «replace with RNG»); nessun file di battaglia o assedio |
| Diplomazia (`diplomacy/`) | **parziale**: relazioni tra Paesi e definizioni di azioni (~1300 righe) |
| Guerre | **assenti** oltre alle definizioni dei casus belli (`Wargoal`) |
| Intelligenza artificiale | **assente**: nessun modulo |
| Salvataggi | **assenti**: nessun codice di scrittura o lettura di una partita |
| Test | 593 casi (snitch), tutti superati nella prova; coprono contenitori, ECS, memoria, percorsi, mercato, registri, parser; **non** popolazione, produzione, politica, militare |

Il modello è quello di Victoria 2 (1836–1936): popolazione per strati e
ideologie, beni industriali, fabbriche, partiti. Non esiste nulla di specifico
per il 1444 (né corti, né feudalità, né successioni dinastiche).

---

## 2. Prova d'integrazione isolata

Cartella: `%TEMP%\ovp` (sorgenti in `src`, build in `b`, prova in `poc`).
Strumenti: gli stessi di AETERNUM (CMake 4.4.4, Ninja, Clang 23 llvm-mingw).

| # | Verifica | Esito | Note |
|---|---|---|---|
| 1 | Configurazione | **riuscita dopo due adattamenti** | serve Python 3 (non installato: usato il pacchetto *embeddable* ufficiale 3.13.1, MD5 verificato con python.org, solo nella cartella della prova); i percorsi lunghi della cartella temporanea superano il limite di 250 caratteri di CMake: spostata in un percorso corto |
| 2 | Compilazione della libreria | **riuscita dopo un adattamento**, 99 s | fmt 11.2 chiama `free()` senza `<cstdlib>`: con Clang 23 + libc++ è un errore. Aggirato con `-include cstdlib` |
| 3 | Compilazione dei test e dell'eseguibile | **riuscita dopo altri due adattamenti**, 156 s | 5 file di test usano `std::vector` e `std::terminate` senza includere `<vector>` ed `<exception>` (con libstdc++/MSVC passa per inclusioni indirette); il collegamento chiede `-liconv`, che llvm-mingw non fornisce: il codice su Windows senza `iconv.h` usa l'API di Windows e non chiama iconv, quindi è bastata una libreria vuota |
| 4 | Test di OpenVic | **593/593 superati** in 2 s | eseguiti da PowerShell: da Git Bash gli eseguibili non partono (il caricatore MSYS non risolve le DLL `api-ms-win-crt-*`) |
| 5 | Collegamento di un eseguibile nostro | **riuscito dopo un adattamento** | l'ABI dipende da `DEBUG_ENABLED`, definito da OpenVic per cartella (non sul target) **in base a una variabile di Godot** (`GODOTCPP_TARGET`); senza ripeterlo il nostro eseguibile e la libreria vedono tipi di allocatore diversi e il collegamento fallisce. Servono anche `-fno-exceptions -fno-rtti`, imposti a tutto il progetto |
| 6 | Entità politica tramite l'API | **riuscita** | `CultureManager::add_graphical_culture_type` + `CountryDefinitionManager::add_country("VEN", …)`: una definizione di Paese |
| 7 | Aggiornamento della simulazione | **non riuscito** | `InstanceManager` non si costruisce con definizioni vuote: il costruttore resta fermo (0 s di CPU, 3 thread in attesa) e il processo va terminato. Per avere un tick servono mappa, beni, popolazioni, ideologie, riforme, unità e *bookmark* caricati dai file di Victoria 2. La causa esatta del blocco non è stata isolata |
| 8 | Componenti indipendenti | **riusciti** | `SimulationClock` avanza (5 tick alla velocità massima); `fixed_point_t(3) / 4 * 4 == 3` |
| 9 | Build principale di AETERNUM | **invariata** | nessun file di OpenVic nel repository; nessuna modifica a CMake o agli script di AETERNUM per la prova |

Un processo della prova bloccata al punto 7 non si è chiuso subito
(«Accesso negato» alla terminazione); è scomparso da solo poco dopo.

---

## 3. Compatibilità con AETERNUM

| Area | Valutazione |
|---|---|
| C++20, CMake, Clang/llvm-mingw | stesso standard; ma tre incompatibilità reali con la nostra toolchain (inclusioni mancanti, iconv, ABI legata a `DEBUG_ENABLED`) e CMake più recente richiesto |
| SDL3 e OpenGL 3.3 | nessun conflitto: OpenVic non disegna (la grafica è nel progetto Godot OpenVic) |
| Eccezioni e RTTI | OpenVic compila tutto con `-fno-exceptions -fno-rtti`; AETERNUM usa eccezioni (nlohmann/json, `std::filesystem`): le unità che includono le intestazioni di OpenVic andrebbero isolate |
| Dipendenze | 16 nuove dipendenze più Python e due sottomoduli; AETERNUM oggi ne ha 5 |
| Modello delle nazioni | `CountryDefinition` richiede cultura grafica, partiti, nomi delle unità, colori per governo; AETERNUM ha `world::Nation` con fonti, confidenza, sovranità e controllo separati |
| Modello delle province | `ProvinceDefinition` viene da una mappa raster di Victoria 2 (colori per provincia); AETERNUM ha poligoni con id stabili, ciclo di vita e provenienza |
| Dati del 1444 | nessun percorso: tutti i caricatori leggono il formato di script di Paradox; usare il nostro dataset richiederebbe di riscrivere i caricatori o di convertire i dati in quel formato |
| Tempo | equivalente a ciò che AETERNUM ha già (`sim::SimulationClock`, calendario a giorni) |
| Economia | modello industriale del XIX secolo, non il nostro |
| Diplomazia, militare, IA | parziali o assenti anche in OpenVic |
| Salvataggi | assenti in OpenVic; AETERNUM li ha (formato 2, migrazione, scrittura atomica) |
| Manutenzione | progetto attivo (commit di ottobre 2026) ma pensato per OpenVic/Godot; seguirlo significherebbe mantenere patch per la nostra toolchain |

---

## 4. Cosa conviene riutilizzare come idea

- **Percorsi A* sul grafo delle province** (`pathfinding/`), quando arriverà il
  movimento degli eserciti: come riferimento di progettazione; AETERNUM ha già
  il grafo delle adiacenze e la rete marittima.
- **Mercato dei beni** (`economy/trading/`), per un futuro commercio.
- **Test di contenitori e casualità** come esempio di copertura.

La virgola fissa non serve: AETERNUM usa già interi in millesimi, deterministici
su ogni piattaforma.

---

## 5. Le tre alternative

| | A. Dipendenza stabile | B. Componenti selezionati o adattatori | C. Motore attuale, OpenVic come riferimento |
|---|---|---|---|
| Vantaggi | molto codice già scritto (~65 000 righe), test dell'infrastruttura | prendere solo l'A* o il mercato, con licenza MIT | nessun rischio per i sistemi esistenti; si studiano soluzioni già pensate |
| Svantaggi | modello Victoria 2, nessun dato, l'istanza non parte senza dati Paradox; 16 dipendenze, Python, ABI fragile, niente eccezioni; nessun salvataggio, guerra o IA | ogni componente si porta dietro `core` (memoria, contenitori, registri) e le stesse incompatibilità; adattatori da mantenere a ogni aggiornamento | il lavoro resta da fare in AETERNUM |
| Costo tecnico | molto alto: riscrivere i caricatori o convertire il 1444 in formato Paradox, isolare eccezioni e RTTI, mantenere patch | medio-alto per un beneficio piccolo | basso |
| Raccomandazione | **no** | **no, per ora**; riconsiderare l'A* solo se servisse davvero il loro codice | **sì** |

---

## 6. Motivazione del voto (3/10)

- **Codice riutilizzabile:** poco senza i dati di Victoria 2; i soli pezzi
  indipendenti provati (orologio, virgola fissa) esistono già in AETERNUM.
- **Funzionalità operative:** nessun sistema di gioco eseguibile senza i file
  di un gioco commerciale; guerra, IA e salvataggi assenti anche lì.
- **Compatibilità:** stesso C++20, ma tre adattamenti necessari solo per
  compilare e collegare, un'ABI che dipende da una variabile di Godot, nessuna
  eccezione.
- **Adattamento:** il modello del 1836 (popolazione per strati, ideologie,
  industria) non corrisponde al 1444 di AETERNUM.
- **Test:** buoni sull'infrastruttura (593 casi), assenti sui sistemi di gioco.
- **Tempi:** l'integrazione richiederebbe più lavoro di quello che farebbe
  risparmiare.
- **Manutenzione:** patch locali da riportare a ogni aggiornamento.
- **Licenza:** MIT, nessun ostacolo.
- **Rischio:** alto per i sistemi esistenti (salvataggi, determinismo, eccezioni).

Il voto non è 1–2 perché il codice è di buona qualità, MIT, attivo, con parti
(percorsi, mercato) utili da studiare. Non è 5 o più perché nessun componente
porta un risparmio misurabile senza modifiche importanti.

## 7. Riprodurre la prova

```
git clone --recurse-submodules https://github.com/OpenVicProject/OpenVic-Simulation.git
# percorso corto; Python 3 nel PATH o -DPython3_EXECUTABLE
cmake -S src -B b -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_CXX_FLAGS="-include cstdlib -include vector -include exception" \
  -DCMAKE_EXE_LINKER_FLAGS="-L<cartella con libiconv.a vuota>" -DPython3_EXECUTABLE=<python.exe>
cmake --build b -j 8
b/bin/Release/openvic-simulation.tests.exe      # da PowerShell, con llvm-mingw/bin nel PATH
```

L'eseguibile di prova (`poc/main.cpp`, `poc/CMakeLists.txt`) aggiunge
`DEBUG_ENABLED NOMINMAX -fno-exceptions -fno-rtti` e prova i punti 6–8.
