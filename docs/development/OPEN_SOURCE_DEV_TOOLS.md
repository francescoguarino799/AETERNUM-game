# Strumenti open source di sviluppo

Fase 5.3B, 17 dicembre 2026. Strumenti usati **solo** per lo sviluppo e la CI. Nessuno è distribuito con il gioco, collegato al codice o necessario per eseguirlo. Nessuna riga del loro codice è copiata nel repository.

Le licenze sono state lette nel file di licenza del repository ufficiale, al tag della versione indicata. I checksum sono stati confrontati con i digest SHA-256 pubblicati da GitHub per gli asset del rilascio, e ricalcolati sui file scaricati.

---

## 1. Adottati

### actionlint 1.7.12

| | |
|---|---|
| Che cosa fa | analisi statica dei workflow GitHub Actions: sintassi, espressioni `${{ }}`, permessi, azioni; passa i blocchi `run:` a ShellCheck se lo trova nel `PATH` |
| Licenza | MIT (`LICENSE.txt`, github.com/rhysd/actionlint, tag v1.7.12) |
| Asset Linux | `actionlint_1.7.12_linux_amd64.tar.gz` — SHA-256 `8aca8db96f1b94770f1b0d72b6dddcb1ebb8123cb3712530b08cc387b349a3d8` |
| Asset Windows | `actionlint_1.7.12_windows_amd64.zip` — SHA-256 `6e7241b51e6817ea6a047693d8e6fed13b31819c9a0dd6c5a726e1592d22f6e9` |
| In CI | job `tooling`: `actionlint .github/workflows/*.yml` |
| Limiti | non esegue i workflow: non sa se un runner, un segreto o un evento esistono davvero; non verifica le impostazioni del repository (branch protection) |

### ShellCheck 0.12.0

| | |
|---|---|
| Che cosa fa | analisi statica degli script shell; con `-s sh` segnala tutto ciò che non è POSIX |
| Licenza | GPL-3.0 (`LICENSE`, github.com/koalaman/shellcheck, tag v0.12.0) |
| Asset Linux | `shellcheck-v0.12.0.linux.x86_64.tar.xz` — SHA-256 `28827970d4166f58329182a0593f506ea54b40e34f18414ff43392baff9dc754` |
| Asset Windows | `shellcheck-v0.12.0.zip` — SHA-256 `42c9b96f4fe8a066c2895af28eb6ddfc95cc90ec17d0b7ddb8ced40237418507` |
| In CI | job `tooling`: `shellcheck -s sh scripts/check_research_history.sh scripts/ci/*.sh`; inoltre da actionlint sui blocchi `run:` |
| Perché la GPL non è un problema | ShellCheck si esegue come programma separato su file nostri; non si collega, non si distribuisce, non se ne copia codice. La GPL regola la distribuzione di ShellCheck, non i file che analizza |
| Limiti | è un'analisi statica: non dimostra che uno script funzioni; per questo gli script della cronologia hanno anche i test avversariali (§3) |

### shfmt 3.15.0

| | |
|---|---|
| Che cosa fa | formattazione e controllo della sintassi degli script shell; con `-ln posix` rifiuta la sintassi non POSIX |
| Licenza | BSD-3-Clause (`LICENSE`, github.com/mvdan/sh, tag v3.15.0) |
| Asset Linux | `shfmt_v3.15.0_linux_amd64` — SHA-256 `f2492d84c0608cccadabf7b1f94f0b669352f17c5d19ecac5f1418b6835f5e41` |
| Asset Windows | `shfmt_v3.15.0_windows_amd64.exe` — SHA-256 `78a8d36b2e43fb791f47e34a8185f0252da0111dba89f86bc66482d0815859a5` |
| In CI | job `tooling`: `shfmt -ln posix -i 4 -ci -d …` (mostra la differenza, non riscrive) |
| Limiti | controlla forma e sintassi, non il comportamento |

## 2. Non adottati

| Strumento | Versione esaminata | Licenza | Perché no |
|---|---|---|---|
| Bats-core | 1.14.0 | MIT (`LICENSE.md`) | I test Bats girano in **bash**. Il controllo della cronologia è uno script POSIX e deve essere provato con una shell POSIX: un test che passa sotto bash non dimostra nulla per dash. L'harness `scripts/ci/test_research_history.sh` è anch'esso POSIX e gira con `dash`, che su Ubuntu è `/bin/sh`. Aggiungerlo porterebbe una dipendenza in più senza aumentare la copertura. |

Per costruire i repository di prova non serve nessuno strumento aggiuntivo: bastano `git`, `mktemp` e `sed`, presenti sul runner.

## 3. Come si usano in locale (Windows)

Gli strumenti non sono nel repository. Per una verifica locale:

1. Scaricare gli asset Windows indicati sopra dalla pagina del rilascio su GitHub. **Mai** usare `latest`.
2. Confrontare il SHA-256 (`Get-FileHash -Algorithm SHA256 <file>` in PowerShell) con quello della tabella; se è diverso, non usarli.
3. Estrarli in una cartella temporanea fuori dal repository ed eseguirli dalla radice del repository:

```
actionlint -shellcheck <percorso>/shellcheck.exe .github/workflows/ci.yml
shellcheck -s sh scripts/check_research_history.sh scripts/ci/select_research_checker.sh scripts/ci/test_research_history.sh
shfmt -ln posix -i 4 -ci -d scripts/check_research_history.sh scripts/ci/select_research_checker.sh scripts/ci/test_research_history.sh
TEST_SHELL=dash dash scripts/ci/test_research_history.sh build/ci/bin/aeternum_validate.exe
```

Git for Windows include una vera `dash` (`/usr/bin/dash`), che non accetta i costrutti di bash: è il modo locale di provare gli script POSIX.

## 4. Ambito e stato degli altri script

I controlli bloccanti riguardano gli script nuovi della 5.3B: `scripts/check_research_history.sh` e `scripts/ci/*.sh`. Gli altri script in `scripts/` sono script **bash** (shebang `#!/usr/bin/env bash`) usati per build e download. Con ShellCheck nel loro dialetto risultano:

- `scripts/build.sh`: 3 note SC2086 (variabili non tra virgolette);
- tutti gli altri: nessuna segnalazione.

Non sono stati modificati in questa fase e non sono inclusi nel controllo bloccante. Includerli è una decisione del proprietario.

## 5. Aggiornare una versione

1. Leggere le note di rilascio e il file di licenza al nuovo tag; se la licenza cambia, fermarsi e chiedere.
2. Prendere il digest SHA-256 dell'asset dalla pagina del rilascio, scaricare l'asset e ricalcolarlo.
3. Aggiornare insieme URL, versione e checksum nel job `tooling` di `.github/workflows/ci.yml` e in questo documento.
4. Eseguire i comandi del §3 e correggere eventuali nuove segnalazioni nella stessa modifica.
