# Fase 5.3C — Attivazione GitHub, protezione del repository e verifica Ubuntu

18 dicembre 2026. Stato: **completata con riserve, in attesa di revisione del proprietario.** La PR #1 resta aperta e non è stata unita. La Fase 5.4 non è iniziata.

Nessuna organizzazione storica, nessun dato storico nuovo, nessuna modifica a `src/sim/` in questa fase; checksum invariati (12 su 12).

---

## 1. Repository e account

| Punto | Valore verificato |
|---|---|
| Remote `origin` | `https://github.com/francescoguarino799/AETERNUM-game.git` (fetch e push) |
| Identità | repository pubblico, linguaggio C++, owner utente `francescoguarino799`; stesso albero locale del motore C++20/SDL3/OpenGL |
| Account autenticato | `francescoguarino799` con `gh` 2.108.0 (portable, SHA-256 verificato), login via browser del proprietario; scope `repo`, `read:org`, `gist`; permesso `admin` sul repository |
| Collaboratori | solo `francescoguarino799` (admin); nessun team (account utente, non organizzazione) |
| Stato iniziale | `main` = `origin/main` = `9b65cc3f5febd7c245a672cf9207b8844535c64c`; nessun commit locale non pubblicato; 290 file modificati o nuovi non committati, risalenti alle fasi ED-3.1–5.3B |

Nessun token è stato stampato, copiato o salvato nel repository.

## 2. Baseline (D2)

Verifiche su `9b65cc3f5febd7c245a672cf9207b8844535c64c` prima dell'approvazione:

- id completo, oggetto di tipo `commit`;
- è la punta di `refs/heads/main` sul remote (`git ls-remote`), quindi antenato della storia attuale;
- non contiene `scripts/check_research_history.sh` (nessun protocollo 2) né `data/history/research/`;
- la lista di bootstrap conteneva solo la riga proposta dalla 5.3B.

Riga registrata in `ci/research-history-bootstrap.txt` (l'unica non commentata):

```
9b65cc3f5febd7c245a672cf9207b8844535c64c approved 2026-12-18 by project owner: initial authorised baseline of the research-history check, the last main commit before protocol 2
```

Il selettore ora accetta solo righe con l'id esatto seguito da `approved`. Casi nuovi dell'harness:

- 44: riga in sospeso, respinta;
- 45: id più lungo o riga commentata, respinti;
- 46: la lista del repository approva solo questo commit;
- 47: per questo commit il selettore sceglie `bootstrap`.

## 3. Branch, commit e Pull Request

Hai approvato il contenuto della branch durante la fase: la 5.3B non compila senza il lavoro non committato delle fasi precedenti (`research.cpp` è della 5.1, i `CMakeLists.txt` registrano tutto). La branch `phase/5.3c-github-activation` parte da `9b65cc3` e contiene:

| Commit | Contenuto |
|---|---|
| `372aecd` | fasi ED-3.1–4.9B (simulazione, GUI, salvataggi, scenari, identità della campagna), raggruppate perché condividono i file |
| `4fbe8f3` | fasi 5.1–5.3 (livello di ricerca, censimento, modello delle organizzazioni) |
| `83b59d0` | fase 5.3B; contiene anche le modifiche 5.3C agli stessi file (script, workflow) |
| `89e19be` | fase 5.3C: bootstrap approvato, CODEOWNERS, documentazione |
| `31c9e67` | correzione dopo il primo run: fixture dei salvataggi versionate (§6) |
| commit di questo rapporto | rapporto 5.3C, documentazione aggiornata, ROADMAP |

Solo lo stato finale è stato compilato e testato; i commit intermedi non sono stati compilati uno per uno. Esclusi: `build/`, cache, log, artefatti. Nessun file locale perso: dopo i commit la working tree è pulita.

**Pull Request:** <https://github.com/francescoguarino799/AETERNUM-game/pull/1>, «Phase 5.3C — GitHub protection and Ubuntu validation». Aperta verso `main`, nessun auto-merge, nessun merge, nessun force push. `main` è rimasta su `9b65cc3`.

## 4. `workflow_dispatch` (D4)

- Input `base_sha`: stringa, obbligatoria, senza valore predefinito.
- Arriva al job solo tramite la variabile d'ambiente `BASE`.
- Prima di raggiungere `git` è controllato come id esadecimale completo di 40 caratteri.
- Lo script (`--event workflow_dispatch`) richiede che sia un commit recuperabile, diverso dal candidato e suo antenato; poi esegue `--research-diff`.
- Anche la logica fidata viene da `base_sha`.

Prove locali (harness, dash): casi 34–43, 10 su 10. Prove su GitHub:

| Prova | Esito |
|---|---|
| Avvio senza `base_sha` | rifiutato da GitHub: HTTP 422 «Required input 'base_sha' not provided» |
| Avvio con `base_sha` vuoto | HTTP 422, stesso messaggio |
| `base_sha` = `9e7b050…` (vecchia `main`, non antenato, senza protocollo) — run 50307688614 | job `research-history` **fallito** (exit 2): «the trusted commit … has no protocol 2 and is not an approved bootstrap baseline» |
| `base_sha` = `9b65cc3…` — run 50307837663 | job `research-history` **superato**: bootstrap approvato, «compared 0 earlier file(s) with 8 current file(s): 0 errors, 0 warnings» |

Dopo l'esito del job della cronologia, gli altri job dei due run manuali sono stati annullati.

## 5. Protezione di `main` e CODEOWNERS (D1)

**Prima:** `GET …/branches/main/protection` → 404 «Branch not protected»; `GET …/rulesets` → `[]`. Nessuna regola da conservare.

**Dopo** (riletta via API): le impostazioni complete sono in [RESEARCH_HISTORY_CI.md §5](../development/RESEARCH_HISTORY_CI.md).
- `protected: true`;
- pull request con 1 approvazione, revisione del Code Owner, revisioni obsolete annullate;
- branch aggiornata (`strict`), `enforce_admins: true`;
- force push e cancellazione vietati.

Controlli obbligatori, con i nomi dei check run pubblicati da GitHub:

- `Research history has no silent overwrites (fail-closed)`
- `Workflow and shell lint (actionlint, ShellCheck, shfmt)`
- `Sources, provenance and verified boundaries (blocking)`
- `Data files are well formed`

**CODEOWNERS** (`.github/CODEOWNERS`, nuovo):
- assegna `@francescoguarino799`, identità verificata via API, unico collaboratore;
- copre: workflow, CODEOWNERS stesso, `scripts/ci/`, `scripts/check_research_history.sh`, la lista di bootstrap, `data/history/vocabulary/`, `src/sources/`, i test delle fonti e della ricerca (`test_sources`, p51, p52, p53, p53b), `tests/fixtures/research/`;
- `GET …/codeowners/errors` → nessun errore.

## 6. Esecuzione su GitHub Actions Ubuntu (D3)

Runner `ubuntu-24.04`, immagine 20261129.29.1. Job della fase:

| Run | Evento, commit | Job | Esito | Durata |
|---|---|---|---|---|
| 50301914966 | `pull_request`, `89e19be` | Research history (fail-closed) | **superato** | 62 s |
| | | Workflow and shell lint | **superato** | 8 s |
| | | Sources, provenance and verified boundaries | **superato** | 95 s |
| | | Data files are well formed | superato | 11 s |
| 50307499165 | `pull_request`, `31c9e67` | Research history (fail-closed) | **superato** | 49 s |
| | | Workflow and shell lint | **superato** | 7 s |
| | | Sources, provenance and verified boundaries | **superato** | 118 s |
| | | Data files are well formed | superato | 15 s |

Nessun retry. Avvisi: GitHub segnala che `actions/checkout@v4` usa Node.js 20, deprecato e forzato su Node 24 (non bloccante). Nel job `research-history`:
- l'avviso `research.history_bootstrap` è atteso per questa prima PR;
- il confronto riporta 0 file precedenti, 8 attuali, 0 errori.

Che cosa hanno provato sul runner reale:

- checkout con `fetch-depth: 0`;
- worktree del commit fidato e selettore del protocollo (bootstrap);
- compilazione del validatore con CMake e Ninja e download delle dipendenze in `.deps`;
- script eseguiti da `/bin/sh` (dash), con i codici d'uscita propagati;
- 50 casi avversariali sotto dash (job `sources`);
- `--check` e `--self-test` delle fixture;
- actionlint 1.7.12, ShellCheck 0.12.0 e shfmt 3.15.0 scaricati con le versioni fissate e i digest SHA-256 verificati da `sha256sum -c`.

**Job del motore (non obbligatori), entrambi falliti:**

- **Engine (Linux, GCC):** `aeternum_import` termina con `std::bad_alloc` durante l'import. **Preesistente**: identico nel run 46900753964 su `main` (`9b65cc3`, 2 dicembre). Non indagato oltre: è fuori dalla 5.3C.
- **Engine (Windows, Clang):** nel primo run 7 test falliti, due cause.
  1. La regola `saves/` del `.gitignore` (per i salvataggi di gioco) escludeva anche `tests/fixtures/saves/`. Su un clone pulito mancava la fixture di formato 26. **Corretto** (`31c9e67`): la fixture e il suo README sono versionati, la regola ha un'eccezione mirata. La fixture contiene solo personaggi generati dal gioco. Nel secondo run i 4 test collegati passano.
  2. Il runner non ha i dati di ambiente e clima (`data/geo/build/environment.aeenv`, `climate.aeclim`, `climate_history.aehist`). In locale vengono dai dataset CHELSA/ERA5 scaricati a novembre; la procedura CI non li genera. Senza di essi il grafo di movimento non ha il modello dei tempi: il sistema `ai_march_pace` non viene registrato (37 sistemi invece di 38) e le checksum dei test dal giorno 1 in poi sono diverse. **3 test** (`Catalog46.P46_27`, `P46_28`, `Scenario45.P45_31`) falliscono ancora. Non corretto: richiede o la generazione dei dati di clima in CI, o una guardia nei test simile a `NEED_WORLD`. È una decisione del proprietario, e la simulazione non va toccata.

Nel secondo run la suite Windows su GitHub ha eseguito 2.016 test: 3 falliti, gli altri superati o saltati.

## 7. Prove della configurazione GitHub (§8 della consegna)

Prove fatte sul server, mai su `main`. La branch di prova e la PR in bozza sono state create apposta e poi rimosse:

| # | Prova | Dove | Esito |
|---|---|---|---|
| 1 | PR regolare con baseline valida | PR #1, due run | superata |
| 2 | Push lineare | harness (caso 01) | 0 |
| 3 | Force push identificato | server: branch di prova protetta | **respinto** (`GH006`, `protected branch hook declined`); CI: caso 08 → 2 |
| 4 | Storia riscritta con `forced: false` | harness (09, 9b) | 2 |
| 5 | Baseline assente | harness (04) | 2 |
| 6 | Commit non recuperabile | harness (04, 37) | 2 |
| 7 | PR non aggiornata | harness (21); su GitHub impedito da `strict` | 2 |
| 8 | Evento sconosciuto | harness (22, `schedule`) | 2 |
| 9 | `workflow_dispatch` senza `base_sha` | GitHub | HTTP 422; harness (35) → 2 |
| 10 | `workflow_dispatch` con `base_sha` valido | GitHub, run 50307837663 | superato |
| 11 | `workflow_dispatch` con commit non antenato | GitHub, run 50307688614; harness (39) | fallito come atteso (2) |
| 12 | Modifica silenziosa | harness (11, 12, 14, 15, 43) | 1 |
| 13 | Revisione valida | harness (13) | 0 |
| 14 | Workflow candidato che toglie il job | GitHub, PR #2 in bozza (chiusa, branch cancellata) | **BLOCKED**: 3 controlli obbligatori su 4 riportati, il quarto non arriva mai |
| 15 | Validatore candidato che indebolisce il confronto | harness (29: con un commit fidato di protocollo 2 si usa la sua logica) | 0 come atteso; **non dimostrabile su GitHub** finché `main` non contiene il protocollo 2 (oggi vale il bootstrap) |
| — | Push diretto senza PR | server: branch di prova | **respinto** (`GH006`) |
| — | Cancellazione | server: branch di prova | **respinto** (`GH006`) |

La branch di prova `test/5.3c-protection-probe` aveva le stesse regole di `main`. Partiva da `9b65cc3`, era stata creata via API, e ogni tentativo l'ha lasciata su `9b65cc3`. Alla fine ho tolto la sua protezione e l'ho cancellata.

## 8. Regressione locale finale

Eseguita in sequenza sul commit `31c9e67` (lo stesso codice C++ del commit finale):

| Controllo | Risultato |
|---|---|
| Build CI pulita (`--clean-first`, `-Werror`) | riuscita; 7 avvisi, tutti in SDL3 e googletest (come nella 5.3B) |
| Suite CI | 2.026 test: **2.007 superati, 19 saltati, 0 falliti** |
| Build Release | riuscita, 0 avvisi |
| Suite Release | **2.007 superati, 19 saltati, 0 falliti** |
| Test saltati | gli stessi 19 della 5.3B, confrontati **per nome**, in entrambe le suite |
| Checksum world / demo / italia, giorni 0, 1, 30, 365 | **12 su 12 identici alla 5.3B** |
| `aeternum_validate --root .` | 0 errori, 1 avviso preesistente, 0 info |
| Census 5.2 `--check` | 8 file identici |
| Fixture `--check` / `--self-test` | identiche; self-test ok |
| Harness avversariale (dash) | **50 superati, 0 falliti** |
| actionlint, ShellCheck `-s sh`, shfmt `-ln posix` | nessuna segnalazione (anche sul runner) |

## 9. Limiti e problemi aperti

- **Revisore unico.** Il proprietario è l'unico collaboratore. GitHub non permette di approvare la propria PR, e con `enforce_admins` e la revisione del Code Owner **la PR #1 non può essere unita** finché non c'è un secondo revisore con accesso in scrittura. Le regole non sono state indebolite: la scelta spetta a te.
- **Job del motore rossi su GitHub** (§6): `bad_alloc` su Linux, preesistente; 3 test di checksum su Windows senza dati di clima. Per questo non sono tra i controlli obbligatori: la «suite CI completa» non è un controllo obbligatorio di `main`.
- **Logica fidata non ancora provata su GitHub.** Finché `main` non contiene il protocollo 2, ogni PR viene confrontata con la propria logica (bootstrap). Lo stesso vale per la lista di bootstrap, letta dal candidato. La protezione reale contro una PR che indebolisce script o validatore oggi è CODEOWNERS più la revisione obbligatoria.
- **Annotazione persa:** il messaggio `::error` del selettore finisce nella cattura `$(…)` del workflow e non diventa un'annotazione. Il job fallisce comunque e il motivo si legge nel log (stderr). Difetto minore, non corretto.
- **`actions/checkout@v4` su Node 20 deprecato:** avviso di GitHub, da aggiornare in una fase successiva.
- **Impostazioni Actions per le PR da fork** lasciate al valore predefinito: non rientravano nelle autorizzazioni.
- Le riserve della 5.2, della 5.3 e della 5.3B non risolte qui restano invariate.

## 10. Decisioni per il proprietario

1. **Secondo revisore.** Aggiungere un collaboratore con accesso in scrittura che possa approvare, oppure decidere esplicitamente un'altra regola per le tue PR. Senza questa decisione la PR #1 resta bloccata.
2. **Dati di clima in CI.** Generarli nel job Windows, oppure far saltare i test di checksum quando mancano (come `NEED_WORLD`); poi valutare se rendere obbligatorio il job.
3. **`bad_alloc` nell'import Linux:** indagine separata.
4. **Merge della PR #1:** dopo la revisione, da parte tua o del revisore. Dopo il merge `main` conterrà il protocollo 2 e il bootstrap non sarà più consultato.

## 11. Esito per criterio (§12 della consegna)

| # | Criterio | Esito |
|---|---|---|
| 1 | Repository identificato | sì |
| 2 | Baseline verificata e approvata | sì |
| 3 | CODEOWNERS con identità reali | sì (0 errori su GitHub) |
| 4 | Protezione di `main` configurata | sì, riletta via API |
| 5 | Controlli obbligatori = job effettivi | sì, nomi dai check run |
| 6 | Divieto di force push verificato | sì, sul server (branch di prova) |
| 7 | Divieto di cancellazione verificato | sì, sul server (branch di prova) |
| 8 | `workflow_dispatch` richiede e valida `base_sha` | sì |
| 9 | Branch pubblicata | sì |
| 10 | PR aperta | sì, #1 |
| 11 | Job eseguiti su Ubuntu | sì |
| 12–14 | `research-history`, `tooling`, `sources` superati | sì, in due run |
| 15 | Test obbligatori eseguiti e superati | i controlli obbligatori sì; la suite del motore su GitHub no (§6) |
| 16 | Nessun bypass noto | nessuno sulla protezione di `main`; restano il revisore unico e il bootstrap letto dal candidato (§9) |
| 17 | Checksum invariati | sì |
| 18 | Nessuna modifica alla simulazione | sì, in questa fase |

**Pronto per organizzazioni storiche reali?** L'infrastruttura sì: la storia è protetta e i controlli sono attivi su GitHub. Prima di aggiungere dati reali servono però il merge della PR #1, che oggi richiede la decisione 1, e le decisioni ancora aperte della 5.2 e della 5.3.
