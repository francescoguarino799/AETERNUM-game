# AETERNUM — Audit delle fondamenta

Data dell'audit: 26 ottobre 2026. Versione del progetto: 0.2.0 (`project(VERSION)` in `CMakeLists.txt`).
Ambito: sola analisi. Nessun file di codice o di dati è stato modificato per questo audit; tutti i
numeri vengono da comandi eseguiti durante l'audit (sezione 3) o da file del repository indicati.

---

## 1. Riepilogo esecutivo

**Stima complessiva delle fondamenta: circa 73 %** di completezza *tecnica verificata* (criterio
nella sezione 4). **Contenuto storico e geografico verificato da persone: 0 %.**

| Fase | Completezza tecnica verificata | Verificato da persone |
|---|---:|---:|
| 1.1 Audit tecnico e stabilizzazione | **78 %** | — |
| 1.2 Mappa mondiale e province | **78 %** | 0 di 3078 province |
| 1.3 Nazioni e scenario storico | **65 %** | 0 di 300 nazioni |
| 1.4 Identità visiva e schermate principali | **73 %** | 0 di 110 stemmi |

In sintesi:

- **Solido:** il motore compila senza warning, si avvia, supera tutti i 353 test e tutti i validatori
  del repository; la mappa copre il pianeta con 2934 province terrestri e 144 zone marittime con id
  stabili, adiacenze e rete di navigazione; il dataset storico del 1444 è completo come struttura,
  riproducibile e con fonti citate; menu, scheda dello Stato, etichette, confini dinamici e stemmi
  sono integrati e verificati nel gioco.
- **Debole:** i confini delle province sono unità amministrative moderne (non confini del 1444);
  nessun dato è stato rivisto da una persona; 41 nazioni su 300 non possiedono alcuna provincia;
  mancano 95 capitali e 188 sovrani; non esistono dati di cultura, religione o popolazione per
  provincia, né mappe tematiche oltre a politica e mari, né ricerca o tooltip.
- **Bloccato:** il repository **non ha alcun commit** (tutto il lavoro è non versionato) e la CI non
  è mai stata eseguita; entrambe le cose richiedono decisioni del responsabile del progetto.

Nota sui nomi delle fasi: `docs/roadmap.md` non definisce fasi chiamate «1.1–1.4» (usa Milestone 1,
Fase 2, 2.1–2.9, 3.x). In questo audit le quattro fasi sono quelle definite nella richiesta, e il
lavoro esistente è stato ricondotto a esse.

---

## 2. Struttura del repository

```
CMakeLists.txt, CMakePresets.json, cmake/   build, preset release e ci (-Werror), dipendenze con SHA-256
src/geo          1449 righe   tipi, proiezione, GeoJSON, validazione, antimeridiano, triangolazione
src/map           405 righe   camera, livelli di dettaglio, selezione (senza GL)
src/world        1287 righe   mappa del mondo (.aegeo), partizione, campagne
src/geodata       528 righe   manifest Natural Earth, shapefile
src/provinces    8674 righe   formato province, validatore, topologia, mari, navigazione, CLI
src/importer      747 righe   pipeline di importazione e CLI
src/sources      1471 righe   registro delle fonti, provenienza, CLI aeternum_validate
src/history      2040 righe   dataset storico 1444, regole territoriali, CLI aeternum_history
src/heraldry      631 righe   registro araldico, decodifica immagini, CLI aeternum_heraldry
src/sim          1810 righe   simulazione: stato, orologio, eventi, salvataggi, economia, IA, CLI aeternum_sim
src/game         2323 righe   selezione, scheda, etichette, confini politici, menu (logica, senza GL)
src/render       1372 righe   renderer OpenGL 3.3, font, render fuori schermo
src/editor       1016 righe   sessione di modifica delle province
src/app          4660 righe   eseguibile SDL3: ciclo, scene (menu, mappa), interfaccia, editor
tests/           30 file, 7580 righe, 353 test GoogleTest
data/geo         161 MB  sorgenti Natural Earth scaricate (raw/) e mappa importata (build/world.aegeo)
data/world        43 MB  set di province: mondo (2888), italia_pilota (46), mari (144)
data/history     1,4 MB  dataset storico al 1° gennaio 1444
data/campaigns   1,0 MB  world_1444 (300 nazioni, 2934 province), demo_1444
data/sources, data/provenance, data/heraldry, data/rules, data/config, data/reference
assets/          font IM FELL (OFL), 137 immagini araldiche, sfondo del menu
docs/            19 documenti; prototype/godot/ prototipo della milestone 1 (non toccato)
```

Architettura: C++20, SDL3 3.4.18, OpenGL 3.3 core, toolchain portatile llvm-mingw (Clang) su Windows.
Le librerie sono stratificate dal basso (`geo` → `map`/`world` → `provinces`/`history`/`sim` →
`game` → `render`/`app`); la logica di gioco non dipende da OpenGL (`src/CMakeLists.txt`, intestazione).
Un solo ciclo principale (`Application::run`, `src/app/application.cpp`), due scene nello stesso ciclo
(menu e mappa), interfaccia disegnata come overlay del renderer (`src/render/map_renderer.*`), testo
TrueType con stb_truetype (`src/render/font.*`), texture RGBA con stb_image e mipmap.

---

## 3. Verifiche effettivamente eseguite

| Verifica | Comando | Risultato reale |
|---|---|---|
| Procedura completa del repository | `powershell -File scripts\build.ps1` (configurazione, build, validazione fonti, geometrie verificate, download Natural Earth con verifica, importazione, validazione province, test, smoke test di rendering) | **exit 0** in 7,9 minuti; log in `build/audit_build.log` |
| Compilazione release | parte della procedura | 0 errori, 0 warning |
| Compilazione ci (`-Werror`) | `cmake --build --preset ci` (eseguita oggi, prima dell'audit, sullo stesso albero) | 0 errori, 0 warning |
| Test | `ctest --preset release` | **353/353 superati**, nessuno saltato (anche quelli sui dati reali) |
| Fonti e provenienza | `aeternum_validate` | 0 errori, 0 avvisi |
| Controllo di rilascio | `aeternum_validate --release` | **4 errori**: fonti in uso non approvate da una persona (atteso finché nessuno le approva) |
| Geometrie verificate invariate | `aeternum_provinces check-verified` | 0 errori (non esistono geometrie verificate) |
| Mappa importata aggiornata | `aeternum_import` | «world map is up to date» |
| Validazione province (topologia) | `aeternum_provinces validate` | **0 errori bloccanti**, 1669 avvisi, 121 da verificare a mano, 1 eccezione documentata (`build/reports/provinces/validate.md`) |
| Rete di navigazione | `aeternum_provinces navigation --verify` | 0 errori, 18 da verificare a mano |
| Dataset storico | `aeternum_history validate` | 0 errori, 4 avvisi |
| Riproducibilità della campagna | `aeternum_history build --check` | nessuna differenza: `world_1444` si rigenera identica |
| Araldica | `aeternum_heraldry check` | 0 errori, 3 avvisi; 110/300 nazioni con simbolo candidato, 0 verificati |
| Avvio (menu) | `aeternum --hidden --frames 120` | exit 0, nessun errore OpenGL, 60 fps |
| Avvio (mappa diretta) | `aeternum --skip-menu --hidden --frames 120` | exit 0, 60 fps |
| Smoke test di rendering | parte della procedura | screenshot fuori schermo salvato |
| Unicità degli id | script Node su `data/world/provinces/*/provinces.geojson` | 3078 id, **nessun duplicato**; nessuna sigla di nazione o nome duplicato nella campagna |
| Controllo versione | `git log` | **nessun commit** («does not have any commits yet»); 317 voci in stato staged/non tracciato |

Verifiche **non** eseguite, con il motivo:

- **Clic del mouse reale:** non automatizzabile senza muovere il cursore dell'utente; SDL legge la
  posizione reale del cursore. La selezione è verificata dai test di picking e dai comandi di script
  `pick`, che usano lo stesso percorso del clic; tastiera e rotella sono state verificate con
  messaggi inviati alla finestra nelle fasi precedenti.
- **GCC, MSVC, Linux, CI di GitHub:** il file `.github/workflows/ci.yml` esiste ma non è mai stato
  eseguito (nessun remote, nessun commit). Solo Clang su Windows è verificato.
- **Correttezza storica:** richiede la revisione di una persona su fonti secondarie; nessuna è
  registrata nel repository.

---

## 4. Criterio delle percentuali

Per ogni fase ho elencato le funzionalità richieste, ognuna con un **peso** (importanza per le
fondamenta di un grand strategy del 1444, totale 100) e un **punteggio**:

| Stato | Punteggio |
|---|---|
| COMPLETATA E VERIFICATA | 1 |
| IMPLEMENTATA MA NON VERIFICATA | 0,5 |
| PARZIALE | la frazione misurata (per esempio 205 capitali su 300 = 0,68) o, se non misurabile, la stima motivata nella tabella |
| ASSENTE / BLOCCATA | 0 |

Percentuale di fase = Σ peso × punteggio. Complessivo = media pesata delle fasi: 1.1 20 %, 1.2 30 %,
1.3 30 %, 1.4 20 %. Mappa e scenario pesano di più perché sono il contenuto su cui ogni meccanica
successiva si appoggia. «Verificata» significa provata da test o da esecuzione reale; la verifica
storica o geografica da parte di persone (regola del progetto: solo `github:`/`person:` possono
verificare) è indicata a parte e oggi è nulla.

---

## 5. Stato delle quattro fasi

### Fase 1.1 — Audit tecnico e stabilizzazione: 78 %

| Funzionalità | Peso | Stato | Punteggio | Prove |
|---|---:|---|---:|---|
| Compilazione release (Clang, Windows) | 15 | COMPLETATA E VERIFICATA | 1 | `scripts/build.ps1` exit 0, 0 warning |
| Compilazione `ci` con `-Werror` | 10 | COMPLETATA E VERIFICATA | 1 | `CMakePresets.json`, `cmake/AeternumWarnings.cmake`; 0 warning |
| Avvio del gioco | 15 | COMPLETATA E VERIFICATA | 1 | exit 0 in menu e mappa, smoke test |
| Test automatici | 15 | COMPLETATA E VERIFICATA | 1 | 353/353, `tests/` (30 file) |
| Dipendenze fissate e verificate | 10 | COMPLETATA E VERIFICATA | 1 | `cmake/AeternumDependencies.cmake` (SHA-256), `THIRD_PARTY.md`, `data/geo/sources.json` verificato dal download |
| Architettura documentata | 10 | PARZIALE | 0,6 | librerie separate e senza GL dove serve; `docs/architecture.md` non cita `src/sim`, `src/heraldry`, il menu |
| Portabilità (GCC, MSVC, Linux) e CI | 10 | IMPLEMENTATA MA NON VERIFICATA | 0,5 | `.github/workflows/ci.yml` mai eseguita |
| Controllo versione | 10 | BLOCCATA | 0 | nessun commit; serve l'autorizzazione del responsabile |
| Licenze e controllo di rilascio | 5 | PARZIALE | 0,3 | `aeternum_validate --release` 4 errori; sfondo del menu con licenza «da confermare» (`assets/ui/main_menu/background.json`); Natural Earth in revisione |

Errori noti: nessun errore di compilazione o di test; nessun `TODO`/`FIXME` nel codice (`src/`).
Avvisi aperti: vedi sezione 7.

### Fase 1.2 — Mappa mondiale e province: 78 %

| Funzionalità | Peso | Stato | Punteggio | Prove |
|---|---:|---|---:|---|
| Copertura geografica delle terre | 15 | PARZIALE | 0,95 | 0 errori di copertura; 77 isole minori senza provincia (`gap.island`: 63 sotto 1 km², la maggiore 25,7 km²) |
| Province con id stabili | 10 | COMPLETATA E VERIFICATA | 1 | 2888 + 46 + 144 = 3078 id unici; ciclo di vita degli id (`docs/provinces.md`, test `ProvinceModel*`) |
| Geometrie valide | 10 | COMPLETATA E VERIFICATA | 1 | `aeternum_provinces validate`: 0 errori bloccanti |
| Adiacenze | 10 | PARZIALE | 0,9 | grafo confrontato con il motore; 97 contatti puntiformi da rivedere (`adjacency.point_contact`) |
| Zone marittime e navigazione | 10 | PARZIALE | 0,9 | 144 zone, 287 collegamenti, 25 stretti (`data/world/provinces/mari/`); 18 casi da rivedere |
| Selezione | 10 | COMPLETATA E VERIFICATA | 1 | `src/map/picking.*`, test `Picking*`, comando di script `pick` (stesso percorso del clic) |
| Zoom e navigazione della camera | 10 | COMPLETATA E VERIFICATA | 1 | `src/map/camera.*`, test `Camera*`, livelli di dettaglio |
| Confini storici del 1444 | 20 | PARZIALE | 0,05 | tutte le 2934 province terrestri sono `geometry_source: modern_reference` (unità amministrative moderne), `boundary_status: draft`; esistono formato, editor e flusso QGIS per ridisegnarle, ma nessun confine storico è disegnato |
| Strumenti di modifica e revisione | 5 | COMPLETATA E VERIFICATA | 1 | editor nel gioco (tasto E), test `Editor*`, `docs/editor.md` |

Verificato da persone: 0 province su 3078 (`boundary_status` sempre `draft`).

### Fase 1.3 — Nazioni e scenario storico: 65 %

| Funzionalità | Peso | Stato | Punteggio | Prove |
|---|---:|---|---:|---|
| Nazioni ed entità | 10 | COMPLETATA E VERIFICATA | 1 | 304 entità, 300 nella campagna, sigle uniche; `aeternum_history validate` |
| Proprietà iniziale di ogni provincia | 15 | COMPLETATA E VERIFICATA | 1 | 2934/2934 con attribuzione esplicita: 1554 attribuite, 199 incerte, 1122 senza entità politica identificata, 40 disabitate, altre 19; 1717 con titolare |
| Capitali | 10 | PARZIALE | 0,68 | 205/300; 4 capitali in province di un altro titolare (avvisi `capital_elsewhere`) |
| Forme di governo | 10 | COMPLETATA E VERIFICATA | 1 | 300/300 con tipo e forma di governo |
| Sovrani | 10 | PARZIALE | 0,37 | 112/300; un sovrano non regnante al 1° gennaio 1444 (Georgia, avviso) |
| Eredi e dinastie | 5 | ASSENTE | 0 | struttura dell'erede presente, 0 eredi; dinastie non nel modello |
| Culture, religioni, lingue (livello Stato) | 5 | COMPLETATA E VERIFICATA | 1 | culture 300/300, religioni 299/300 |
| Culture e religioni per provincia | 10 | ASSENTE | 0 | i campi `culture`/`religion` di `ProvinceState` esistono ma la campagna non li valorizza |
| Popolazione e sviluppo storici per provincia | 10 | ASSENTE | 0 | nessun dato; l'economia usa valori di progetto (`data/rules/economy.json`) |
| Fonti e riproducibilità | 10 | COMPLETATA E VERIFICATA | 1 | ogni nazione ha fonti; 922 articoli verificati via API (`data/history/1444/citations.json`); `build --check` senza differenze; 18 lacune documentate |
| Nazioni con territorio (giocabili) | 5 | PARZIALE | 0,86 | 259/300; 41 nazioni senza province (es. Saluzzo, Rimini, Bologna, Trento, Piombino, Liegi), più piccole delle province moderne |

Verificato da persone: 0 nazioni; stato dei dati `draft` 275, `disputed` 25; confidenza alta 92,
media 113, bassa 95; province con confidenza bassa 1319 su 2934.

### Fase 1.4 — Identità visiva e schermate principali: 73 %

| Funzionalità | Peso | Stato | Punteggio | Prove |
|---|---:|---|---:|---|
| Menu principale | 15 | COMPLETATA E VERIFICATA | 1 | `src/app/menu_ui.cpp`, `src/game/main_menu.*`, test `MainMenu*`, screenshot a 3 risoluzioni (`artifacts/phase-2.9/`), uscita con tasti reali (`artifacts/phase-3.1/prova_tasti_reali.log`) |
| Nuova partita e selezione dello Stato | 15 | COMPLETATA E VERIFICATA | 1 | pagina «Nuova partita», avvio con il caricatore esistente, Stato scelto in `GameState::player`; log e screenshot |
| Scheda nazionale | 15 | PARZIALE | 0,9 | `src/game/state_card.*`, `src/app/politics_ui.cpp`, test `PoliticalMap*`; a 900 px d'altezza le schede lunghe vengono tagliate («continua») |
| Etichette politiche | 10 | COMPLETATA E VERIFICATA | 1 | `src/game/state_labels.*`, test `StateLabels*` (dentro il territorio, senza sovrapposizioni) |
| Confini politici dinamici | 5 | COMPLETATA E VERIFICATA | 1 | `src/game/political_map.*`, test di aggiornamento incrementale |
| Stemmi | 10 | PARZIALE | 0,68 | sistema completo e controllato (`aeternum_heraldry check` 0 errori); contenuto 110/300 candidati, 0 verificati (0,5 sistema + 0,5 × 0,37 contenuto) |
| Mappe tematiche | 15 | PARZIALE | 0,22 | esistono fisica, politica, province, revisione, diagnostica, mari (`render::MapMode`); delle nove richieste ci sono politica e accessibilità/navigazione; mancano religione, cultura, sviluppo, economia, commercio, controllo militare, alleanze e guerre |
| Tooltip e ricerca di Stati e province | 10 | ASSENTE | 0 | nessuna funzione di ricerca né tooltip sulla mappa |
| Tipografia e leggibilità | 5 | PARZIALE | 0,9 | IM FELL con accenti; alcuni simboli mancano nel font (‹ › →), già aggirati dove trovati |

---

## 6. Funzionalità per stato

- **COMPLETATE E VERIFICATE:** build release e ci, avvio, 353 test, dipendenze, id stabili, geometrie
  valide, selezione, camera, editor, nazioni ed entità, proprietà iniziale, forme di governo,
  culture/religioni a livello di Stato, fonti e riproducibilità, menu, nuova partita e selezione dello
  Stato, etichette, confini dinamici.
- **IMPLEMENTATE MA NON VERIFICATE:** portabilità GCC, MSVC, Linux e CI.
- **PARZIALI:** documentazione dell'architettura, licenze e rilascio, copertura delle isole minori,
  adiacenze e mari da rivedere, confini storici, capitali, sovrani, nazioni con territorio, scheda
  nazionale alle risoluzioni basse, stemmi, mappe tematiche, glifi del font.
- **ASSENTI:** eredi e dinastie, cultura e religione per provincia, popolazione e sviluppo storici,
  tooltip e ricerca.
- **BLOCCATE:** controllo versione (nessun commit, serve l'autorizzazione del responsabile); verifica
  storica e approvazione delle fonti (serve una persona).

Incoerenze trovate tra documentazione e dati:

1. `docs/roadmap.md` dice «Aosta ridisegnata sul confine moderno», ma il record di Aosta in
   `data/world/provinces/italia_pilota/provinces.geojson` risulta `generation_method: automatic`,
   `modified_at: 2026-10-23`.
2. `docs/roadmap.md`, sezione «Prossimo» e punto 8 («font vettoriale con accenti»), descrive lavoro
   già fatto.
3. `docs/architecture.md` non descrive i moduli `sim`, `heraldry` e il menu.
4. Il dataset storico conta 104 governanti (`aeternum_history validate`), la campagna ne espone 112
   capi di Stato: alcuni governanti reggono più Stati (unioni personali, per esempio Ladislao III
   per Polonia e Ungheria); non è un errore, ma i due numeri non sono spiegati insieme nei documenti.

---

## 7. Problemi prioritari

1. **Nessun commit Git.** Tutto il lavoro di tutte le fasi è solo nell'albero di lavoro e nell'indice:
   un errore o un comando distruttivo lo perderebbe; la CI non può partire. *(Bloccato: decisione
   del responsabile.)*
2. **Confini del 1444 assenti.** Le province sono unità amministrative moderne; un grand strategy del
   1444 su confini moderni condiziona proprietà, capitali, adiacenze e, più avanti, guerre e commercio.
3. **41 nazioni senza territorio.** Esistono nei dati ma non si possono governare.
4. **Nessuna revisione umana.** Tutti i dati sono bozza; il controllo di rilascio fallisce (4 fonti
   non approvate); lo sfondo del menu ha una licenza non confermata; 110 stemmi sono candidati.
5. **Dati per provincia mancanti** (cultura, religione, popolazione): bloccano mappe tematiche,
   religione e cultura, e un'economia storicamente fondata.
6. **Mappe tematiche, ricerca e tooltip assenti.**
7. **95 capitali e 188 sovrani mancanti**, nessun erede.
8. **CI e portabilità mai verificate.**
9. **Avvisi topologici aperti:** 1669 avvisi e 121 casi da rivedere (confini non coincidenti, isole
   minori, contatti puntiformi, sovrapposizioni numeriche con il mare).
10. **Documentazione non allineata** (sezione 6).

---

## 8. Dipendenze tra le funzionalità

```
controllo versione ──► CI (GCC, MSVC, Linux) ──► rilascio
fonti storiche dei confini (licenza) ──► confini 1444 ridisegnati ──► revisione umana (verified)
        │                                      │
        │                                      ├──► province per le 41 nazioni senza territorio
        │                                      └──► proprietà, capitali, adiacenze aggiornate
dati per provincia (cultura, religione) ──► mappe tematiche religione/cultura ──► sistemi 3.7
popolazione/sviluppo (fonti o regole dichiarate) ──► mappa dello sviluppo ──► economia 3.4 rifinita
registro delle fonti approvato ──► controllo di rilascio verde
ricerca e tooltip ──► interfaccia strategica (3.25)
```

---

## 9. Attività da completare, in ordine

1. **Primo commit e baseline Git** (con autorizzazione), poi un remote e la prima esecuzione della CI.
2. **Allineare la documentazione:** `docs/architecture.md` con `sim`, `heraldry` e il menu; `docs/roadmap.md`;
   chiarire il caso Aosta (ripristinare la correzione o correggere la roadmap).
3. **Scegliere e registrare le fonti dei confini del 1444** (licenza compatibile, voce nel registro).
4. **Ridisegnare i confini storici della regione pilota (Italia)** con l'editor e il flusso QGIS
   esistenti, fino allo stato `verified` per mano di una persona; poi estendere per macroregioni.
5. **Dare territorio alle 41 nazioni che ne sono prive**, dividendo le province con gli strumenti del
   ciclo di vita degli id e aggiornando le regole territoriali di `data/history/1444`.
6. **Completare capitali e sovrani documentabili**, lasciando esplicitamente ignoti gli altri.
7. **Aggiungere cultura e religione per provincia** al dataset storico, con fonti e confidenza.
8. **Mappe tematiche** sul meccanismo di colori già esistente: religione, cultura, sviluppo,
   economia, relazioni e alleanze.
9. **Ricerca di Stati e province e tooltip sulla mappa.**
10. **Ciclo di revisione umana:** approvare le fonti (controllo di rilascio), confermare o sostituire
    lo sfondo del menu, rivedere i 110 stemmi candidati, ridurre i 121 casi topologici da verificare.

---

## 10. Le prime dieci attività per completare le fondamenta

Ordinate per importanza e dipendenze tecniche (la stessa lista della sezione 9, che è già in quest'ordine):

1. Versionare il progetto (primo commit) e attivare la CI.
2. Allineare `docs/architecture.md` e `docs/roadmap.md` allo stato reale, incluso il caso Aosta.
3. Fonti dei confini del 1444 scelte, con licenza verificata e registrate.
4. Confini storici della regione pilota ridisegnati e verificati da una persona.
5. Territorio per le 41 nazioni senza province.
6. Capitali e sovrani completati dove documentabili.
7. Cultura e religione per provincia nel dataset storico.
8. Mappe tematiche (religione, cultura, sviluppo, economia, relazioni).
9. Ricerca e tooltip sulla mappa.
10. Revisione umana di fonti, sfondo del menu, stemmi e casi topologici.

---

## 11. Verifiche successive

Aggiunte dopo l'audit; le sezioni 1–10 restano com'erano il giorno dell'audit.

### Fase 1.1A — preparazione del primo commit (26 ottobre 2026)

- Contenuto proposto: 570 file, circa 59,5 MB (`FIRST_COMMIT_PLAN.md`, `FIRST_COMMIT_FILES.txt`);
  esclusi build, toolchain, download, screenshot e due immagini con licenza in sospeso.
- Build da cartella pulita con soli i file proposti (568 in quel momento),
  `build.ps1 -Preset release -SkipSmoke`: **exit 0 in 11,0 minuti, 353/353 test**. Gli unici
  5 avvisi del compilatore sono nel codice di SDL3.

### Fase 1.1B — integrazione con GitHub (26 ottobre 2026)

| Verifica | Risultato reale |
|---|---|
| Remote | `origin` = `https://github.com/francescoguarino799/AETERNUM-game.git`; `git ls-remote` exit 0, nessun ref (repository vuoto) |
| Commit | ancora **nessun commit**; nessun push |
| Passo di coerenza in `build.ps1`/`build.sh` | aggiunti: `aeternum_history validate`, `aeternum_history build --check`, `aeternum_heraldry check`, `aeternum_provinces navigation --verify` |
| `build.ps1 -Preset ci -SkipSmoke` (`-Werror`, come la CI) | **exit 0 in 6,2 minuti**, 353/353 test |
| `build.ps1 -Preset release` (con prova di resa) | **exit 0 in 7,8 minuti**, 353/353 test, screenshot fuori schermo scritto |
| Fonti e provenienza | 0 errori, 0 avvisi |
| Province | 0 errori bloccanti, 1669 avvisi, 121 da rivedere, 1 eccezione documentata (invariato) |
| Dataset storico | 0 errori, 4 avvisi (invariato) |
| `world_1444` riproducibile | ogni file `same`: nessuna differenza |
| Araldica | 0 errori, 3 avvisi; 110/300 nazioni con simbolo, 0 verificati (invariato) |
| Rete marittima | 287 collegamenti salvati = 287 rigenerati; 18 casi da rivedere (invariato) |
| Workflow `.github/workflows/ci.yml` | YAML analizzato con js-yaml: 6 job, `permissions: contents: read`, nessun segreto; passi di build e riepilogo simulati in PowerShell 5.1. **Mai eseguito su GitHub.** actionlint non eseguito |

Effetti sulle percentuali dell'audit (criterio della sezione 4):

- «Architettura documentata» passa da 0,6 a 1: `docs/architecture.md` riscritto sul codice reale.
- «Portabilità e CI» resta 0,5 e «Controllo versione» resta 0, finché il primo commit e il primo
  run della CI non saranno autorizzati ed eseguiti.
- Fase 1.1: da 78 % a **82 %**; complessivo da circa 73 % a **circa 74 %** (riportato in `ROADMAP.md`).

Incoerenza 1 della sezione 6 (Aosta), chiarita: la cronologia del record mostra la modifica manuale
sul confine ISTAT 2026 seguita dalla ricostruzione automatica del set pilota da Natural Earth
admin-1, che l'ha sostituita. I dati non sono stati toccati; `docs/roadmap.md` e `ROADMAP.md` ora
lo dicono. Incoerenze 2 e 3 corrette nei documenti; la 4 resta da spiegare in `docs/history.md`.

Valutazione delle risorse open source per i confini del 1444: `docs/opensource-resources-audit.md`
(sola ricerca, nessuna importazione).
