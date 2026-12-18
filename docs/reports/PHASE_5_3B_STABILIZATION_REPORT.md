# Fase 5.3B — Stabilizzazione del modello, integrità storica e strumenti open source

17 dicembre 2026. Stato: **completata con riserve, in attesa di revisione del proprietario.** La Fase 5.4 non è iniziata.

> **Aggiornamento 18 dicembre 2026 (Fase 5.3C, [rapporto](PHASE_5_3C_GITHUB_ACTIVATION_REPORT.md)).** Le riserve D1–D4 di questo rapporto sono state affrontate:
>
> - bootstrap `9b65cc3…` approvato;
> - protezione di `main` attiva e verificata sul server;
> - CODEOWNERS creato;
> - `workflow_dispatch` con `base_sha` obbligatorio;
> - primo run su Ubuntu (PR #1): `research-history`, `tooling` e `sources` superati.
>
> Restano aperte: il revisore unico (la PR #1 non può essere unita) e i job del motore rossi su GitHub per cause preesistenti o ambientali. Le sezioni seguenti descrivono lo stato al 17 dicembre.

Documenti della fase:

- [POLITICAL_ORGANIZATIONS_TEMPORAL_VALIDATION.md](../history/POLITICAL_ORGANIZATIONS_TEMPORAL_VALIDATION.md): validatore temporale;
- [POLITICAL_ORGANIZATIONS_ENUMERATIONS.md](../history/POLITICAL_ORGANIZATIONS_ENUMERATIONS.md): catalogo versionato dei valori;
- [OPEN_SOURCE_DEV_TOOLS.md](../development/OPEN_SOURCE_DEV_TOOLS.md): strumenti di sviluppo adottati e scartati;
- [RESEARCH_HISTORY_CI.md](../development/RESEARCH_HISTORY_CI.md): controllo fail-closed, bootstrap e impostazioni GitHub.

Nessuna organizzazione storica, nessun dato storico reale, nessuna provincia classificata o assegnata. Il modello concettuale della 5.3 non è cambiato. `src/sim/`, i salvataggi e il loro formato non sono stati toccati.

---

## 1. Audit iniziale

| Punto | Stato prima della 5.3B |
|---|---|
| Controllo della storia in CI | `sh scripts/check_research_history.sh "<base o before>"`: con base vuota, tutta zeri o non trovata usciva con **0** e non confrontava nulla. Un force push o un primo push passavano senza controllo |
| Fonte della logica | lo script e il validatore della PR stessa: una PR poteva indebolirli |
| Protezione di `main` | API pubblica: `"protected": false` (verificato di nuovo il 17 dicembre) |
| Valori chiusi | 6 insiemi scritti a mano in `research.cpp` (tipi di entità, caratteristiche, relazioni, natura, grado, competenze), più l'enum `TerritorialRelation` |
| Coerenza temporale | solo dentro un periodo (`research.bad_period`); nessun confronto tra affermazioni |
| Fixture 5.3 | generata da uno script nello scratchpad, fuori dal repository |
| Strumenti di lint | nessuno in CI per workflow e script shell |
| Ambiente | Windows; Git Bash con una vera `dash` (`/usr/bin/dash`); niente WSL, Docker o macchina Linux; `gh` non installato |

## 2. Controllo fail-closed

Dettagli in [RESEARCH_HISTORY_CI.md](../development/RESEARCH_HISTORY_CI.md).

- **Script riscritto** (`scripts/check_research_history.sh`, protocollo 2):
  - argomenti espliciti per evento, candidato, base, before/after, forced/created/deleted, ref e ramo predefinito;
  - nessuna variabile d'ambiente letta, nessuna opzione per saltare;
  - codici d'uscita: 0 nessuna violazione, 1 violazioni, 2 confronto impossibile, 64 uso errato.
- **Confronto semantico.** Il validatore ha la nuova modalità `--research-diff BASE CAND`: confronta due cartelle estratte dai commit con le regole della 5.1/5.2. Le cancellazioni, le modifiche senza revisione (contenuto, fonti, periodo, provenienza), la storia riscritta o rimossa e il cambio di id falliscono. Le nuove affermazioni, le revisioni corrette, il riordino e la formattazione passano.
- **Eventi:**
  - `pull_request`: base contro head, con entrambi gli SHA verificati;
  - `push`: before contro after, con after uguale al candidato;
  - force push: respinto esplicitamente;
  - ramo nuovo: merge-base con `main`;
  - creazione di `main` da zero: richiede il bootstrap;
  - cancellazione ed eventi non riconosciuti: falliscono.
- **Logica fidata** (`scripts/ci/select_research_checker.sh`): lo script e il validatore vengono dal commit fidato (destinazione della PR o `before`). Se quel commit precede il protocollo, è accettato solo se elencato in `ci/research-history-bootstrap.txt`.
- **Bootstrap:** una riga per il commit `9b65cc3…` (punta di `origin/main`), marcata «approval pending».
- **CI:**
  - nuovo job `research-history` (`contents: read`, `fetch-depth: 0`, valori dell'evento passati tramite `env`, nessun `continue-on-error`, nessun `pull_request_target`);
  - il vecchio passo nel job `sources` è sostituito dai test avversariali e dal controllo delle fixture.

## 3. Test avversariali

`scripts/ci/test_research_history.sh` crea repository Git temporanei con file di ricerca sintetici. Ogni caso controlla il **codice d'uscita**.

| # | Caso | Atteso | Esito |
|---|---|---|---|
| 1 | push lineare | 0 | 0 |
| 2 | pull request | 0 | 0 |
| 3 | push di più commit, before recuperabile | 0 | 0 |
| 4 | before inesistente anche su origin | 2 | 2 |
| 5 | after diverso dal candidato | 2 | 2 |
| 6 | ramo nuovo con merge-base | 0 | 0 |
| 7 | ramo nuovo senza storia comune | 2 | 2 |
| 8 | force push (`forced: true`) | 2 | 2 |
| 9 | before presente ma non antenato (storia riscritta, `forced: false`) | 2 | 2 |
| 9b | before solo su origin: recuperato con fetch, poi respinto | 2 | 2 |
| 10 | clone shallow | 2 | 2 |
| 11 | cancellazione silenziosa di un'affermazione | 1 | 1 |
| 12 | modifica senza nuova revisione | 1 | 1 |
| 13 | nuova revisione valida | 0 | 0 |
| 14 | fonte cambiata senza revisione | 1 | 1 |
| 15 | voci di storia rimosse | 1 | 1 |
| 16 | riordino innocuo | 0 | 0 |
| 17 | a capo e formato (CRLF, interruzioni di riga) | 0 | 0 |
| 18 | errore del validatore (esce con 3) | 2 | 2 |
| 18b | validatore mancante | 2 | 2 |
| 19 | ref illeggibile (un albero, non un commit) | 2 | 2 |
| 19b | ref illeggibile (id abbreviato) | 2 | 2 |
| 20 | tentativo di bypass con variabili d'ambiente (`SKIP_CHECK=1` e simili) su una cancellazione | 1 | 1 |
| 21 | PR non aggiornata rispetto alla destinazione | 2 | 2 |
| 22 | evento non riconosciuto (`workflow_dispatch`) | 2 | 2 |
| 23 | push di cancellazione del ramo | 2 | 2 |
| 24 | `main` creato da zero | 2 | 2 |
| 25 | flag malformato (`--forced maybe`) | 2 | 2 |
| 26 | nessun argomento | 64 | 64 |
| 27 | opzione sconosciuta (`--skip true`) | 64 | 64 |
| 28 | checkout diverso dal candidato | 2 | 2 |
| 29 | commit fidato con protocollo 2: si usa la sua logica | 0 | 0 |
| 30 | commit senza protocollo, elencato nel bootstrap | 0 | 0 |
| 31 | commit senza protocollo, non elencato | 2 | 2 |
| 32 | lista di bootstrap mancante | 2 | 2 |
| 33 | id fidato malformato | 2 | 2 |

Nota sul caso 3. In un push legittimo il `before` è sempre antenato del candidato, quindi è già nel clone completo. Un `before` che va recuperato con `fetch` non è mai un antenato, e infatti viene respinto (caso 9b). Il percorso di recupero è comunque provato.

## 4. Validatore temporale

Dettagli in [POLITICAL_ORGANIZATIONS_TEMPORAL_VALIDATION.md](../history/POLITICAL_ORGANIZATIONS_TEMPORAL_VALIDATION.md).

- Riusa i periodi esistenti (`from`/`to` come arco fermo, `earliest`/`latest` come arco largo) e il confronto per prefisso comune della 5.1. Nessun campo nuovo.
- Controlli:
  - caratteristiche e relazioni fuori dall'esistenza;
  - affermazioni dopo lo scioglimento;
  - eventi di continuità senza data o fuori dall'esistenza;
  - esistenza che continua dopo fine, fusione o successione;
  - controparte assente all'evento;
  - intervallo prima del successore;
  - relazioni fuori dall'esistenza dell'altra parte;
  - caratteristiche esclusive in conflitto nello stesso periodo;
  - più esistenze vive.
- Severità: Error solo per contraddizioni certe sui limiti più larghi e senza incertezza dichiarata; Warning per quelle possibili; Info per le situazioni già spiegate dai dati. La nuova severità Info è in `geo::IssueLog` e appare come `info` / `::notice`; non cambia mai il codice d'uscita.
- Ogni messaggio riporta organizzazione, affermazione, relazione, problema, periodo, ragione e suggerimento. Il validatore non corregge nulla.
- Fixture T01–T24: 5 successi, 10 Error, 4 Warning, 5 Info. **19 anomalie rilevate**, tutte e solo quelle attese.

## 5. Catalogo dei valori

Dettagli in [POLITICAL_ORGANIZATIONS_ENUMERATIONS.md](../history/POLITICAL_ORGANIZATIONS_ENUMERATIONS.md).

- `data/history/vocabulary/political_organizations.json`: 15 vocabolari, 140 valori. Ogni valore ha id, etichetta, definizione, fase di origine, stato e note; i valori sostituiti hanno successore e migrazione.
- È l'unica fonte: CMake lo incorpora nel validatore come array di byte. I sei insiemi scritti a mano in `research.cpp` sono stati rimossi; restano nel codice solo i nomi dei tipi di informazione che usano ciascun vocabolario.
- Stati distinti: valido, deprecato (Warning), sostituito, alias, incompatibile e sconosciuto (Error). Nessuna conversione silenziosa, nessun valore creato automaticamente.
- `territorial_relation` coincide con l'enum del codice; un test lo verifica.

## 6. Generatore di fixture

`scripts/history/synthetic_organizations_fixtures.js` (Node, nessuna dipendenza nuova):

- `--check`: genera in una cartella temporanea e confronta byte per byte; esce con 1 se un file manca o è diverso;
- `--write`: non sovrascrive un file diverso senza `--force`; scrive su un file temporaneo e lo rinomina, così l'originale sopravvive a un errore;
- `--self-test`: verifica determinismo, assenza di BOM, solo LF, marcature sintetiche, rifiuto senza `--force`, conservazione dopo un errore e rilevazione di una differenza di un byte.

Rigenera la fixture della 5.3 **identica byte per byte** e produce la nuova fixture temporale. L'ordinamento è per code point (`<`), non `localeCompare`: sulle id attuali i due coincidono, ma solo il primo è indipendente dalla lingua del sistema.

## 7. Strumenti open source

Dettagli in [OPEN_SOURCE_DEV_TOOLS.md](../development/OPEN_SOURCE_DEV_TOOLS.md).

| Strumento | Versione | Licenza | Decisione |
|---|---|---|---|
| actionlint | 1.7.12 | MIT | adottato (CI, job `tooling`) |
| ShellCheck | 0.12.0 | GPL-3.0 | adottato come eseguibile esterno, `-s sh` |
| shfmt | 3.15.0 | BSD-3-Clause | adottato, `-ln posix -d` |
| Bats-core | 1.14.0 | MIT | **non adottato**: gira in bash, non prova nulla per uno script POSIX |

Versioni fissate, nessun `latest`, SHA-256 verificati contro i digest di GitHub. Strumenti solo di sviluppo, mai distribuiti, nessun codice copiato.

## 8. Modifiche tecniche

| File | Modifica |
|---|---|
| `src/geo/issues.hpp` | severità `Info`, `info()`, `warning_count()`, `info_count()` |
| `src/sources/vocabulary.hpp`, `vocabulary.cpp`, `vocabulary_embedded.hpp` | catalogo: lettura, controlli, stato di un valore, catalogo incorporato |
| `src/CMakeLists.txt` | incorporamento del manifesto, `vocabulary.cpp` in `aeternum_sources` |
| `src/sources/research.cpp` | valori dal catalogo (`check_vocabulary`), `is_political_kind` dal flag `political`, `validate_temporal` |
| `src/sources/main.cpp` | `--research-diff`, stampa `info` / `::notice`, conteggio Info |
| `scripts/check_research_history.sh` | riscritto, fail-closed |
| `scripts/ci/select_research_checker.sh`, `scripts/ci/test_research_history.sh` | nuovi |
| `ci/research-history-bootstrap.txt` | nuovo, approvazione in sospeso |
| `.github/workflows/ci.yml` | job `research-history` e `tooling`; job `sources`: test avversariali e fixture al posto del vecchio passo |
| `scripts/history/synthetic_organizations_fixtures.js` | nuovo |
| `tests/fixtures/research/organizations_temporal_p53b.json` | nuova fixture sintetica |
| `tests/test_stabilization_p53b.cpp`, `tests/CMakeLists.txt` | 12 test nuovi |
| `data/history/vocabulary/political_organizations.json` | nuovo |
| `docs/history/POLITICAL_ORGANIZATIONS_SCHEMA.md` | rimando al catalogo e alla validazione temporale |

Gli altri programmi che stampano un `IssueLog` (`heraldry`, `history`, `importer`) non producono Info e non sono stati modificati.

## 9. Verifiche

| Controllo | Ambiente | Risultato |
|---|---|---|
| Build CI pulita (`--clean-first`, `-Werror`) | Windows, clang | riuscita; 7 avvisi, tutti in SDL3 e googletest (esterni, preesistenti), 0 nel codice del progetto |
| Suite CI completa | Windows | **2.007 superati, 19 saltati, 0 falliti** (2.026 test, 262 suite) |
| Build Release | Windows | riuscita, 0 avvisi |
| Suite Release completa | Windows | **2.007 superati, 19 saltati, 0 falliti** (2.026 test) |
| Test della fase (`Stabilization53B.*`, 12) | Windows | tutti superati; fixture temporale: 19 diagnostiche su 19 affermazioni, tutte attese |
| Test 5.1–5.3 e fonti (97) | Windows | tutti superati senza modifiche |
| `aeternum_validate --root .` | Windows | 0 errori, 1 avviso (licenza CC BY-SA del Flags Repository, preesistente), 0 info |
| `--research-diff` | Windows | 0 con una base vuota; 1 con le 8 file del censimento rimosse (1.703 errori); 2 con una cartella inesistente |
| Harness avversariale, 36 casi | Windows, **dash** di Git for Windows (shell POSIX) | **36 superati, 0 falliti**, con il validatore CI e con quello Release |
| Generatore di fixture `--check` / `--self-test` | Windows, Node | entrambe le fixture identiche byte per byte; self-test superato |
| Census 5.2 (`census_1444.js --check`) | Windows, Node | gli 8 file identici |
| actionlint 1.7.12 con ShellCheck integrato | Windows (analisi statica) | 0 segnalazioni su `ci.yml`; l'integrazione è stata provata su un workflow volutamente errato |
| ShellCheck 0.12.0 `-s sh`, shfmt 3.15.0 `-ln posix` | Windows (analisi statica) | 0 segnalazioni sui tre script della fase |
| Checksum world / demo / italia ai giorni 0, 1, 30, 365 | Windows, Release | **12 su 12 invariati** (world `d5b24f7e4a9fe56a` / `9a530d9265590f75` / `efdfc5e8af20cb39` / `d78e97f8dc4c033c`; demo `4b31d1f10b5b4d7d` / `699544a1ba8590e3` / `4a4d79aeb7a23a9d` / `eef664286291dbe4`; italia `79acadd5bfd9eee0` / `e40065deeb7dbd06` / `13398fcf7801c628` / `5e9e95669dfbdfd0`) |
| Ubuntu reale / GitHub Actions | — | **non eseguito**: nessun commit né push (vincolo della fase); niente WSL, Docker o macchina Linux |

**Test saltati.** Sono gli stessi 19 della 5.3, confrontati per nome e identici nelle due suite: 18 benchmark e una sonda attivati da variabili d'ambiente, più `Grib.ReadsARealEra5FileWhenOneIsGiven`, che richiede un file ERA5 reale. Nessun test della 5.3B è saltato.

Distinzione degli ambienti:

- analisi statica: actionlint, ShellCheck, shfmt;
- Windows locale: build, suite, validatore, checksum;
- shell POSIX locale: dash di Git for Windows, cioè la stessa shell di `/bin/sh` su Ubuntu, ma su Windows (git e il validatore sono eseguibili Windows);
- Ubuntu reale e GitHub: nessuna esecuzione.

## 10. Limiti e problemi aperti

- **Il controllo non è mai girato su GitHub.** I job `research-history` e `tooling` sono verificati con actionlint e con l'harness sotto dash, ma non sono stati eseguiti. Al primo push possono emergere differenze del runner: `dash` e `node` presenti, `.deps` scaricate nel worktree fidato, permessi di `git fetch` per SHA.
- **La protezione di `main` non è attiva** (`"protected": false`). Senza di essa:
  - un force push avviene comunque, e la CI lo segnala solo dopo;
  - una PR può modificare il workflow e togliere il job.

  Le impostazioni del [§5 di RESEARCH_HISTORY_CI.md](../development/RESEARCH_HISTORY_CI.md) vanno applicate a mano.
- **Bootstrap in sospeso.** La riga di `ci/research-history-bootstrap.txt` è marcata «approval pending»: l'approvazione spetta al proprietario.
- **`workflow_dispatch` fa fallire il job `research-history`** per scelta (nessuna baseline): un'esecuzione manuale della CI risulterà rossa.
- **PR non aggiornate falliscono**: una PR deve contenere la punta attuale della destinazione.
- **Validazione temporale:**
  - limitata ai periodi dichiarati; le affermazioni senza date non vengono confrontate;
  - le caratteristiche incompatibili sono controllate solo per `power_distribution`, `decision_making` e `succession`;
  - i valori incompatibili non hanno un codice proprio: usano quello del campo, con il vocabolario indicato nel messaggio.
- **Il catalogo** copre il modello delle organizzazioni. I vocabolari della 5.1/5.2 (precisioni, categorie del censimento, tipi di nome) restano nel codice. Il catalogo non ha ancora alcuna migrazione reale.
- **Script bash preesistenti** (`scripts/build.sh`: 3 note SC2086) non toccati e fuori dal controllo bloccante.
- **Le riserve della 5.2 e della 5.3 restano invariate.**

## 11. Decisioni per il proprietario

1. **D1 — Impostazioni GitHub.** Applicare branch protection o ruleset, i controlli obbligatori, il divieto di force push e di cancellazione, e CODEOWNERS per workflow e script ([RESEARCH_HISTORY_CI.md §5](../development/RESEARCH_HISTORY_CI.md)). Non le ho applicate: serve la tua autorizzazione esplicita.
2. **D2 — Bootstrap.** Approvare il commit `9b65cc3f5febd7c245a672cf9207b8844535c64c` come baseline iniziale e sostituire «approval pending» con nome, data e motivo.
3. **D3 — Primo run su Ubuntu.** Il primo push della 5.3B è anche la prima prova su GitHub; i risultati dei job `research-history`, `tooling` e `sources` vanno letti prima di considerare chiusa la fase.
4. **D4 — `workflow_dispatch`.** Tenerlo rosso (fail-closed, scelta attuale) oppure escludere il job dagli avvii manuali, sapendo che un job saltato conta come superato nei controlli obbligatori.
5. **D5 — Estensione dei lint** agli script bash esistenti.
6. **D6 — Catalogo.** Approvare il catalogo come elenco ufficiale dei valori del modello (contenuto invariato rispetto alla 5.3).

## 12. Risposte puntuali

1. **Il controllo fail-closed è attivo?** Nel codice sì: script, selettore della logica fidata e job CI sono pronti, e 36 casi su 36 lo dimostrano localmente sotto dash. Su GitHub non è ancora attivo, perché nulla è stato committato.
2. **Il force push è rilevato e rifiutato?** Sì: `forced: true` esce con 2, e una storia riscritta con `forced: false` esce con 2 (casi 8, 9 e 9b). Impedire il push stesso richiede la branch protection.
3. **La branch protection è configurata?** No. Va applicata a mano (D1); l'API conferma `"protected": false`.
4. **La CI è stata eseguita su Ubuntu?** No. Sono stati eseguiti l'analisi statica, la suite su Windows e gli script sotto dash su Windows.
5. **Strumenti adottati:** actionlint 1.7.12 (MIT), ShellCheck 0.12.0 (GPL-3.0, solo come eseguibile esterno), shfmt 3.15.0 (BSD-3-Clause).
6. **Strumenti scartati:** Bats-core 1.14.0 (MIT), perché gira in bash e non prova la compatibilità POSIX.
7. **Anomalie temporali rilevate dai test:** 19 sui 24 casi (10 Error, 4 Warning, 5 Info), tutte e solo quelle attese. I 5 casi validi non ne producono.
8. **Il generatore di fixture è versionato e riproducibile?** Sì: è nel repository, riproduce byte per byte la fixture della 5.3 ed è controllato in CI con `--check` e `--self-test`.
9. **I checksum sono invariati?** Sì, 12 su 12.
10. **Il modello è pronto per organizzazioni storiche reali?** Dal punto di vista tecnico sì: catalogo stabile, coerenza temporale e storia protetta. Prima del primo dato reale servono però D1–D3 (protezione attiva, bootstrap approvato, primo run su GitHub) e le decisioni ancora aperte della 5.2 e della 5.3.
