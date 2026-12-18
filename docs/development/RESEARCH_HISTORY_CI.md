# Controllo fail-closed della cronologia di ricerca

Fase 5.3B, 17 dicembre 2026; attivato su GitHub nella Fase 5.3C, 18 dicembre 2026. Il livello di ricerca (`data/history/research/`) non si sovrascrive mai in silenzio. Le regole sono quelle della 5.1/5.2 (`compare_research_sets`): un'affermazione o un record di censimento non si cancella, non perde la propria storia e non cambia senza una nuova revisione. La 5.3B cambia **come** la CI le applica: ogni situazione in cui il confronto non si può fare con certezza è un fallimento, mai un salto.

## 1. Componenti

| File | Ruolo |
|---|---|
| `scripts/check_research_history.sh` | determina baseline e candidato dall'evento, estrae i file di ricerca dei due commit, li confronta. POSIX, nessuna variabile d'ambiente letta, nessuna opzione per saltare |
| `scripts/ci/select_research_checker.sh` | sceglie di quale commit usare logica e validatore: quello fidato (§3) o, solo nel bootstrap, quello del candidato |
| `ci/research-history-bootstrap.txt` | elenco, approvato dal proprietario, dei commit di partenza anteriori al protocollo (§4) |
| `aeternum_validate --research-diff BASE CAND` | confronta due cartelle di file di ricerca, nient'altro |
| `scripts/ci/test_research_history.sh` | 50 casi avversariali in repository Git temporanei (36 della 5.3B, 14 della 5.3C) |
| job `research-history` in `.github/workflows/ci.yml` | esegue il controllo su `push`, `pull_request` e `workflow_dispatch` |
| `.github/CODEOWNERS` | revisione del proprietario per workflow, script, bootstrap, catalogo, validatore e test della ricerca (5.3C) |

Codici d'uscita dello script: `0` confronto eseguito, nessuna violazione; `1` violazioni; `2` confronto impossibile (fail-closed); `64` uso errato.

## 2. Baseline per evento

| Evento | Baseline | Fallisce se |
|---|---|---|
| `pull_request` | `pull_request.base.sha` (commit di destinazione) | base non è un id completo o non è recuperabile; la PR non contiene la base (va aggiornata) |
| `push` normale | `before` | `before` non recuperabile; `before` non è antenato del candidato (storia riscritta) |
| `push` con `forced: true` | — | sempre: la storia riscritta è respinta esplicitamente |
| `push` di un ramo nuovo (`before` tutto zeri o `created: true`) | merge-base con il ramo predefinito | non c'è storia comune; il ramo creato è proprio quello predefinito (serve il bootstrap) |
| `push` di cancellazione (`deleted: true`) | — | sempre |
| `workflow_dispatch` (5.3C) | input obbligatorio `base_sha` | `base_sha` mancante, non è un id completo di 40 caratteri esadecimali, non è un commit, non è recuperabile, coincide con il candidato o non ne è antenato |
| altro (`schedule`…) | — | sempre: senza un evento noto non c'è una baseline definita |

**Avvio manuale.** *Actions → CI → Run workflow* chiede `base_sha`: l'id completo del commit con cui confrontare il commit scelto per l'esecuzione (`GITHUB_SHA`). Il valore arriva al job solo tramite la variabile d'ambiente `BASE` e viene controllato come id esadecimale completo prima di raggiungere `git`, quindi non può diventare un nome di ramo, un'opzione o un comando. Non ha un valore predefinito: senza `base_sha` il job fallisce. Anche la logica fidata viene da `base_sha`, con le stesse regole di una PR (§3).

Controlli comuni:

- `after` deve coincidere con il candidato;
- il commit estratto (`HEAD`) deve essere il candidato;
- il clone non deve essere shallow;
- il validatore deve esistere ed essere eseguibile;
- un codice d'uscita del validatore diverso da 0 o 1 è un fallimento.

Un commit mancante viene cercato con `git fetch origin <sha>`: se non arriva, il controllo fallisce.

## 3. Logica fidata

Su `pull_request` il workflow viene dalla PR stessa, quindi una PR potrebbe modificare script e validatore che la giudicano. Il job `research-history` riduce questo rischio così:

1. estrae il candidato con tutta la storia (`fetch-depth: 0`);
2. estrae in un worktree separato il **commit fidato**: la destinazione della PR, il `base_sha` di un avvio manuale, oppure il `before` di un push (se manca, la punta del ramo predefinito);
3. se il commit fidato contiene `scripts/check_research_history.sh` con il marcatore `# research-history-protocol: 2`, usa **quello** script e compila il validatore **da quel commit**;
4. altrimenti accetta il commit solo se è elencato nel file di bootstrap (§4); in ogni altro caso fallisce.

**Limite che il codice da solo non può superare:** il file del workflow di una PR è quello della PR. Una PR che modifica `.github/workflows/ci.yml` può togliere il job. La protezione completa richiede le impostazioni del §5, che rendono obbligatorio il controllo e obbligano a una revisione chi tocca workflow e script. `pull_request_target` non si usa: eseguirebbe codice della PR con permessi del repository.

## 4. Bootstrap

Il primo commit protetto non può essere verificato dalla CI: prima della 5.3B il ramo predefinito non contiene il protocollo. La procedura, separata dalla pipeline normale:

1. Il proprietario controlla il commit di partenza: oggi `9b65cc3f5febd7c245a672cf9207b8844535c64c`, la punta di `origin/main`, che non contiene ancora `data/history/research/`.
2. Lo approva con una riga in `ci/research-history-bootstrap.txt` nel formato `<sha completo> approved <AAAA-MM-GG> by <approvatore>: <motivo>`, nella stessa PR che introduce la 5.3B. Dalla 5.3C il selettore accetta **solo** le righe `approved` con l'id esatto: una riga proposta o in sospeso, un id più lungo o una riga commentata vengono respinti (casi 44–47).
3. La PR della 5.3B viene confrontata con quel commit usando la propria logica; il job lo dichiara con un avviso `research.history_bootstrap`.
4. Dopo il merge, il ramo predefinito contiene il protocollo 2 e il file di bootstrap non viene più consultato per i commit successivi.

Non esiste `SKIP_CHECK` né altra variabile o opzione che salti il controllo (casi 20 e 27 dell'harness). Un nuovo bootstrap serve solo se la storia del ramo predefinito viene ricreata; richiede la stessa approvazione esplicita.

**Stato al 18 dicembre 2026 (5.3C):** la riga di `9b65cc3f5febd7c245a672cf9207b8844535c64c` è `approved 2026-12-18 by project owner`. Prima dell'approvazione è stato verificato che l'id è completo, è un commit, è la punta di `main` su origin, non contiene `scripts/check_research_history.sh` né `data/history/research/`. Il file contiene solo questa riga.

**Attenzione:** la lista di bootstrap viene letta dal candidato, perché il commit di partenza non la contiene. Una PR verso una destinazione senza protocollo 2 potrebbe quindi aggiungere la propria riga. Il rischio esiste solo finché `main` non contiene il protocollo 2, e CODEOWNERS richiede la revisione del proprietario per quel file.

## 5. Impostazioni GitHub attive (Fase 5.3C)

Applicate il 18 dicembre 2026 dall'account proprietario `francescoguarino799` (admin, unico collaboratore) con `PUT /repos/francescoguarino799/AETERNUM-game/branches/main/protection`. Prima: nessuna protezione (404) e nessun ruleset, quindi nessuna regola da conservare. Riletta dopo l'applicazione con `GET …/branches/main/protection`:

| Impostazione | Valore verificato |
|---|---|
| `protected` | `true` |
| Pull request obbligatoria | sì, 1 approvazione |
| Revisione del Code Owner | sì (`.github/CODEOWNERS`, 0 errori secondo `GET …/codeowners/errors`) |
| Revisioni obsolete annullate a ogni nuovo commit | sì |
| Branch aggiornata prima del merge (`strict`) | sì |
| Controlli obbligatori (app GitHub Actions, id 15368) | `Research history has no silent overwrites (fail-closed)`; `Workflow and shell lint (actionlint, ShellCheck, shfmt)`; `Sources, provenance and verified boundaries (blocking)`; `Data files are well formed` |
| Regole applicate anche agli amministratori | sì (`enforce_admins: true`) |
| Force push | vietato |
| Cancellazione | vietata |
| Firma dei commit, storia lineare, blocco del ramo | non attivati (non concordati) |

I nomi dei controlli sono quelli pubblicati da GitHub nei check run della PR #1, non quelli dei job YAML.

**Non obbligatori:** i job `Engine (Windows…)` e `Engine (Linux…)` falliscono su GitHub per cause ambientali preesistenti o estranee alla 5.3C (rapporto 5.3C §6). Renderli obbligatori oggi bloccherebbe ogni merge. `Godot prototype` è un riferimento storico.

**Prove sul server** (rapporto 5.3C §7), con una branch di prova con le stesse regole, poi rimossa. Push diretto, force push e cancellazione sono stati tutti respinti (`GH006: Protected branch update failed`), anche dall'account admin. Una PR in bozza che toglieva il job `research-history` dal workflow è rimasta `BLOCKED`: il controllo obbligatorio non arriva mai.

**Revisore unico.** Il proprietario è l'unico collaboratore e GitHub non permette di approvare la propria PR. Con `enforce_admins` e la revisione del Code Owner, nessuna PR può essere unita finché non c'è un secondo revisore con accesso in scrittura, oppure finché il proprietario non decide esplicitamente di cambiare queste regole. È voluto: le regole non sono state indebolite.

**Non modificato:** *Settings → Actions → General* (approvazione dei workflow delle PR da fork) resta sul valore predefinito di GitHub; non rientrava nelle autorizzazioni della fase.

Verifica in qualsiasi momento:

- `GET /repos/{owner}/{repo}/branches/main` → `"protected": true`;
- `GET /repos/{owner}/{repo}/branches/main/protection` (token con accesso admin).

## 6. Che cosa non copre

- Su `main` un force push è impedito dalla protezione del ramo (§5). Su altri rami è respinto dalla CI, ma solo dopo che il push è avvenuto.
- Il controllo riguarda solo `data/history/research/*.json` (non ricorsivo, come nella 5.2).
- Sulle tag `v*` la baseline è il merge-base con il ramo predefinito.
