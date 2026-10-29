# AETERNUM — Preparazione del primo commit (Fase 1.1A)

Data: 26 ottobre 2026. Riferimento di partenza: [FOUNDATION_AUDIT.md](FOUNDATION_AUDIT.md).

Questo documento prepara il primo commit e la CI **senza eseguirli**. In questa fase non sono stati
eseguiti `git add`, `git commit`, `git reset`, push, cancellazioni o pulizie: l'indice di Git è
identico a com'era prima. Le uniche modifiche sono `.gitignore`, `.gitattributes`, questo documento e
l'elenco generato `FIRST_COMMIT_FILES.txt`.

---

## 1. Stato iniziale di Git

| Voce | Stato |
|---|---|
| Repository | inizializzato (`.git/` presente), ramo `main` |
| Commit | **nessuno** («your current branch 'main' does not have any commits yet») |
| Remote | nessuno |
| Hook | solo gli esempi di Git, nessun hook attivo |
| Identità configurata | `user.name` = Francesco, `user.email` configurata localmente: da confermare prima del commit |
| Indice (prima di questa fase) | 178 file aggiunti (`A`), **52 aggiunti e poi modificati (`AM`)**, 88 percorsi non tracciati (`??`) |

**Problema critico dell'indice:** per i file in stato `AM` l'indice contiene la versione di quando
furono aggiunti, non quella attuale. Un `git commit` eseguito subito salverebbe codice superato,
per esempio vecchie versioni di `src/app/application.cpp`, `CMakeLists.txt` e `README.md`.
Prima del commit l'indice va riallineato con `git add -A` (sezione 6).

---

## 2. Verifiche effettuate

### File generati, build, cache, eseguibili, file grandi

| Percorso | Dimensione | Natura | Trattamento |
|---|---:|---|---|
| `build/` | — | build CMake, eseguibili, rapporti, screenshot di prova | già ignorato |
| `.toolchain/` | 892 MB | CMake, Ninja, llvm-mingw portatili (`scripts/setup_toolchain.ps1`) | già ignorato |
| `data/geo/raw/` | 82 MB | Natural Earth scaricato e verificato con SHA-256 (`scripts/fetch_natural_earth.*`) | già ignorato |
| `data/geo/build/` | 79 MB | mappa importata `world.aegeo` (`aeternum_import`) | già ignorato |
| `data/reference/raw/`, `build/` | — | ISTAT scaricato (`scripts/fetch_istat.*`) | già ignorati |
| `*.bak`, `data/world/provinces/italia_pilota/backups/` | — | copie di sicurezza locali dell'editor | già ignorati |
| `prototype/godot/.godot/`, `.godot-bin/` | — | cache e binario di Godot | già ignorati |
| `artifacts/**/*.png`, `*.bmp` | **~214 MB** | screenshot di verifica delle fasi | **escluso ora** (sezione 4) |

File più grandi rimasti nel commit: `data/world/provinces/mondo/provinces.geojson` (30,5 MB) e
`data/world/provinces/mari/provinces.geojson` (11,5 MB), sotto la soglia di avviso di GitHub (50 MB)
e il limite (100 MB). Nessun file supera i 31 MB.

### Credenziali e segreti

Ricerca in tutti i file candidati di chiavi API, token, password, chiavi private PEM o OpenSSH,
token GitHub, AWS e Slack, `client_secret`, file `.env`, `.pem`, `.key`, `.p12` e credenziali:
**nessun segreto trovato**. Le uniche corrispondenze sono la parola «token» nel parser di
`third_party/stb/stb_image.h` e in `scripts/history/run.js`, senza valori sensibili. L'unico
indirizzo email presente è quello dell'autore dei font, nella licenza OFL.

Dati personali: **un file contiene percorsi assoluti della macchina con il nome utente**,
`artifacts/phase-3.1/prova_tasti_reali.ps1`, ed è stato escluso. Le altre corrispondenze del nome
sono personaggi storici (Francesco Foscari, Francesco Sforza, Gianfrancesco Gonzaga).

### Condizioni di distribuzione

| Componente | Nel commit | Licenza | Esito |
|---|---|---|---|
| Codice di AETERNUM | sì | MIT (`LICENSE`) | compatibile |
| stb_image, stb_truetype, stb_easy_font | sì (`third_party/stb/`) | pubblico dominio o MIT | compatibile |
| SDL3, Clipper2, earcut, nlohmann/json, GoogleTest | no (scaricati da CMake con SHA-256) | zlib, BSL-1.0, ISC, MIT, BSD-3 | compatibile |
| Font IM FELL | sì, con `OFL-IM-FELL.txt` | SIL OFL 1.1 | compatibile (la licenza accompagna i font) |
| Province derivate da Natural Earth | sì (`data/world/provinces/`) | pubblico dominio | compatibile; i dati grezzi non sono nel commit |
| Riferimenti ISTAT | solo il manifest (`data/reference/sources.json`) | CC BY 4.0 | compatibile; i dati restano scaricabili |
| Dataset storico 1444 | sì | dati riformulati; Wikipedia citata solo come riferimento (titoli e revisioni) | compatibile secondo il registro (`data/sources/registry.json`) |
| 137 immagini araldiche | sì (`assets/heraldry/`) | pubblico dominio, CC0, CC BY, CC BY-SA, Attribution; autori in `ATTRIBUTION.md` | compatibile; le CC BY-SA restano sotto CC BY-SA |
| Sfondo del menu `assets/ui/main_menu/background.jpg` | **escluso** | autore e licenza non dichiarati | **da confermare** |
| `docs/references/aeternum-world-map-reference.png` | **escluso** | stesso caso: immagine di riferimento fornita, licenza non dichiarata | **da confermare** |
| Screenshot di verifica | esclusi | contengono anche lo sfondo con licenza in sospeso | vedi sezione 4 |

Il controllo di rilascio `aeternum_validate --release` fallisce con 4 errori (fonti in uso non
ancora approvate da una persona): non impedisce il commit né la CI ordinaria, ma impedisce un
rilascio ufficiale. È il comportamento previsto.

### File locali necessari alla build ma non versionabili

Tutti sono riproducibili dagli script del repository: toolchain (`scripts/setup_toolchain.ps1`),
dipendenze C++ (FetchContent con SHA-256), Natural Earth (`scripts/fetch_natural_earth.*`, verificato
con `data/geo/sources.json`), mappa importata (`aeternum_import`), ISTAT (`scripts/fetch_istat.*`,
usato solo dall'editor come riferimento, non dai test).

---

## 3. Modifiche preparate

1. **`.gitignore`**
   - Tolto il `/build/` duplicato.
   - Aggiunte, con commento:
     - `/artifacts/**/*.png`, `/artifacts/**/*.bmp`;
     - `/artifacts/phase-3.1/prova_tasti_reali.ps1`;
     - `/assets/ui/main_menu/background.jpg`;
     - `/docs/references/aeternum-world-map-reference.png`.
   - Nessun sorgente, dato o asset necessario alla build è escluso (verificato su 21 percorsi chiave).
2. **`.gitattributes`**: dichiarati binari anche `.ttf`, `.otf`, `.bmp`, `.gif`, `.ico`, `.webp`,
   `.jpeg`, `.pdf`, `.zip`, `.aegeo`, `.shp`, `.shx` e `.dbf`; `OFL-IM-FELL.txt` resta byte per byte
   (oggi ha terminazioni CRLF, che la normalizzazione cambierebbe).
3. **`FIRST_COMMIT_FILES.txt`**: elenco completo, generato, dei file proposti.
4. **Questo documento.**

Effetto: da 704 file e 277,9 MB a **570 file e circa 59,5 MB** (568 prima di aggiungere questo documento e l'elenco). Nella Fase 1.1B si sono aggiunti `ROADMAP.md` e `docs/opensource-resources-audit.md`: oggi **572 file, circa 59,6 MB**.

---

## 4. File proposti ed esclusi

### Inclusi (572 file, circa 59,6 MB; elenco completo in `FIRST_COMMIT_FILES.txt`, rigenerato nella Fase 1.1B)

| Gruppo | File | Contenuto |
|---|---:|---|
| Radice | 15 | CMake, preset, editorconfig, attributi, ignore, README, CHANGELOG, licenza, contributi, condotta, sicurezza, terze parti, audit, piano, elenco dei file |
| `.github/` | 7 | workflow CI, modelli di issue e pull request |
| `cmake/` | 2 | dipendenze con hash, warning |
| `src/` | 148 | tutto il motore e gli strumenti |
| `tests/` | 32 | 353 test |
| `third_party/stb/` | 3 | librerie a file singolo |
| `scripts/` | 24 | build, download verificati, pipeline storica e araldica |
| `data/` | 45 | province, mari, navigazione, dataset 1444, campagne, fonti, provenienza, araldica, regole, configurazione, manifest |
| `assets/` | 143 | font con licenza, 137 stemmi con `ATTRIBUTION.md`, metadati dello sfondo |
| `docs/` | 35 | documentazione e immagini di documentazione (1,7 MB) |
| `artifacts/` | 9 | script di sessione e log con cui ogni screenshot si rigenera |
| `prototype/godot/` | 107 | prototipo della milestone 1, invariato |

### Esclusi e motivazione

| Esclusione | Motivo |
|---|---|
| `build/`, `.toolchain/`, `data/geo/raw/`, `data/geo/build/`, `data/reference/raw/`, `data/reference/build/` | generati o scaricati dagli script; riproducibili; centinaia di MB |
| `*.bak`, `backups/` | copie di sicurezza locali |
| `artifacts/**/*.png`, `*.bmp` (~214 MB) | screenshot di verifica: non servono alla build, gonfierebbero la cronologia per sempre (un file binario nella cronologia non si toglie senza riscriverla), si rigenerano con gli script di sessione versionati. Si possono conservare in locale o allegare a una release di GitHub |
| `artifacts/phase-3.1/prova_tasti_reali.ps1` | contiene percorsi assoluti con il nome utente della macchina |
| `assets/ui/main_menu/background.jpg` | licenza non dichiarata. Senza il file il menu funziona e si disegna sul fondo scuro (documentato) |
| `docs/references/aeternum-world-map-reference.png` | licenza non dichiarata; il collegamento in `docs/world.md` resterà senza immagine finché non viene incluso |

Le esclusioni con licenza in sospeso sono la scelta prudente: un file aggiunto più tardi non costa
nulla, un file da togliere dalla cronologia richiede di riscriverla. Se confermi di avere i diritti
su quelle immagini, basta togliere le due righe da `.gitignore` prima del commit.

---

## 5. Rischi residui

1. **CI mai eseguita.** Il primo push la avvierà. Il job Linux (GCC) non è mai stato provato; sono
   probabili correzioni di portabilità (warning diversi, differenze della libreria standard).
2. **Limite delle API di GitHub.** `scripts/setup_toolchain.ps1` interroga `api.github.com` senza
   token; sui runner condivisi il limite anonimo (60 richieste l'ora) può far fallire il job Windows.
   Rimedio previsto: passare `GITHUB_TOKEN` e mettere in cache `.toolchain/`.
3. **Durata del job Windows.** Toolchain (circa 900 MB scompattati), Natural Earth, importazione e
   validazione delle province richiedono tempo; il job ha un limite di 40 minuti.
4. **Crescita della cronologia.** Ogni revisione dei GeoJSON delle province (30 MB) aggiunge una
   nuova versione compressa. Da rivalutare (Git LFS o file divisi per regione) quando i confini
   storici verranno ridisegnati.
5. **Immagini con licenza in sospeso:** finché restano escluse, un clone non ha lo sfondo del menu
   né l'immagine di riferimento della mappa.
6. **Normalizzazione delle terminazioni di riga:** due file CRLF (un log e lo script escluso)
   verranno salvati con LF; nessun effetto sulla build.
7. **Identità dell'autore:** il commit userà l'identità configurata in Git; va confermata.

---

## 6. Procedura proposta per il primo commit

Ogni passo attende la tua autorizzazione.

1. **Decidere** sulle due immagini con licenza in sospeso (lasciarle escluse o includerle) e sugli
   screenshot (esclusi; facoltativamente da allegare a una release).
2. **Confermare l'identità:** `git config user.name` e `git config user.email`.
3. **Riallineare l'indice** con la versione attuale dei file (risolve i 52 file `AM`):
   `git add -A`
4. **Controllare prima del commit:**
   - `git status --short | cut -c1-2 | sort | uniq -c`: solo `A `, nessun `AM` né `??`;
   - `git diff --cached --name-only | wc -l`: 572 (o il numero di righe di file in `FIRST_COMMIT_FILES.txt`, se lo rigeneri);
   - `git diff --cached --name-only | grep -E "^artifacts/.*\.(png|bmp)$|background\.jpg|world-map-reference"`: nessun risultato;
   - `git diff --cached --name-only | grep -E "^(build|\.toolchain|data/geo/(raw|build))/"`: nessun risultato.
5. **Primo commit:**
   ```
   git commit -m "AETERNUM 0.2.0: engine, world map, 1444 scenario, simulation" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
   ```
6. **Remote e push** (consigliato un repository privato finché le licenze non sono confermate):
   il remote `origin` è già configurato (Fase 1.1B) su
   `https://github.com/francescoguarino799/AETERNUM-game.git`, raggiungibile e vuoto; resta
   `git push -u origin main`, che avvia la CI.
7. **Osservare il primo run della CI** e correggere i job che falliscono, con commit separati.

---

## 7. Piano della CI

Il workflow esiste già (`.github/workflows/ci.yml`) e non è mai stato eseguito. Comprende i job
`sources` (Linux, validatori delle fonti), `release-gate` (solo sui tag), `engine-linux` (GCC,
`scripts/build.sh`, render con Mesa), `engine-windows` (Clang/llvm-mingw, `scripts\build.ps1
-SkipSmoke`), `data` (validità JSON) e `godot-prototype`. Non va duplicato: il job Windows chiama
già la procedura ufficiale.

Copertura delle verifiche richieste:

| Verifica richiesta | Oggi | Proposta |
|---|---|---|
| Configurazione e compilazione (Windows) | `engine-windows` → `build.ps1` | invariata |
| Test | `build.ps1` → `ctest` | invariata; caricare i log dei test come artifact |
| Validatori di fonti, provenienza e geometrie verificate | `build.ps1` e job `sources` | invariata |
| Validazione delle province contro la terra reale | `build.ps1` (con i dati) | invariata |
| Validazione e **riproducibilità di `world_1444`** | **assente** | nuovo passo in `build.ps1` e `build.sh` (sotto) |
| Araldica (file, hash, licenze, provenienza) | **assente** | stesso passo |
| Rete di navigazione | **assente** | stesso passo |
| Licenze e fonti verificabili automaticamente | `aeternum_validate` (`--github`, `--credits`), `--release` sui tag | invariata; licenze delle immagini tramite `aeternum_heraldry check` |
| Build con `-Werror` | preset `ci`, oggi non usato dalla CI | `build.ps1 -Preset ci` nel job Windows |

Modifiche proposte, **da applicare solo dopo la tua approvazione**:

1. Un passo di controlli di coerenza in `scripts/build.ps1` e `scripts/build.sh`, dopo la
   validazione delle province, perché locale e CI eseguano gli stessi comandi:
   ```
   aeternum_history validate
   aeternum_history build --check          # world_1444 riproducibile: exit 3 se differisce
   aeternum_heraldry check
   aeternum_provinces navigation --verify --root .
   ```
2. Nel job `engine-windows`:
   - `env: GITHUB_TOKEN: ${{ secrets.GITHUB_TOKEN }}` per `setup_toolchain.ps1` (lo script
     dovrà usarlo nelle chiamate API);
   - cache di `.toolchain/` con chiave `hashFiles('scripts/setup_toolchain.ps1')`;
   - preset `ci`;
   - `actions/upload-artifact` di `build/reports/` e del log dei test, anche in caso di errore.
3. Facoltativo: cache di `data/geo/build/` con chiave sugli input dell'importatore, per accorciare il
   job.
4. Il render fuori schermo resta solo su Linux (Mesa): i runner Windows non hanno OpenGL 3.3.

La CI potrà dirsi **attiva solo dopo il primo run reale**, con l'esito di ogni job registrato.

**Stato nella Fase 1.1B:** i punti 1, 2 e 4 sono applicati. Il passo di coerenza è in
`build.ps1` e `build.sh`; il job `engine-windows` usa il preset `ci`, la cache di `.toolchain/`,
`GITHUB_TOKEN: ${{ github.token }}` (il token del job, in sola lettura, nessun segreto nuovo),
salva il log, scrive un riepilogo in `$GITHUB_STEP_SUMMARY` e carica log e rapporti anche in caso
di errore. Il workflow parte anche da `workflow_dispatch` e sulle pull request verso `main`. Il
punto 3 (cache di `data/geo/build/`) non è stato applicato. Verifiche locali: YAML analizzato con
js-yaml (struttura e permessi corretti, nessun segreto); passi di build e di riepilogo simulati
in PowerShell 5.1, con esito d'errore propagato e riepilogo leggibile. actionlint non è stato
eseguito. **Il workflow non è mai stato eseguito su GitHub.**

---

## 8. Verifica del contenuto proposto: build da cartella pulita

Il contenuto proposto per il commit (`FIRST_COMMIT_FILES.txt`) è stato copiato file per file in una
cartella vuota, senza operazioni Git, ed è stata eseguita la procedura ufficiale
`scripts\build.ps1 -Preset release -SkipSmoke`. Il toolchain locale è stato messo nel PATH e i
download di Natural Earth sono stati copiati, come farebbe la cache della CI; le dipendenze C++ sono
state scaricate di nuovo e verificate con i loro hash.

Esito (26 ottobre 2026): **exit 0 in 11,0 minuti**; 568 file copiati (questo documento ed
`FIRST_COMMIT_FILES.txt` non esistevano ancora), nessun file mancante; build senza errori (gli
unici 5 avvisi del compilatore sono nel codice di SDL3, fuori da `-Werror`); validazione delle
fonti 0 errori e 0 avvisi; importazione 0 errori e 13 avvisi; province 0 errori bloccanti,
1669 avvisi, 121 da rivedere; **353/353 test superati**.

Limite: la prova usava la versione di `build.ps1` precedente al passo di coerenza della Fase 1.1B
(dataset storico, `world_1444`, araldica, rete marittima). Quei passi sono stati verificati
nell'albero di lavoro con `build.ps1 -Preset ci -SkipSmoke` (exit 0 in 6,2 minuti) e
`build.ps1 -Preset release` (exit 0 in 7,8 minuti, prova di resa compresa), non in una cartella
pulita.
