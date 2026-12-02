# Simulation Lab

Esperimenti lunghi, ripetibili e confrontabili sul motore di AETERNUM, senza grafica. Il rapporto della prima campagna è in [PHASE_1_2_REPORT.md](../../docs/reports/simulation_lab/PHASE_1_2_REPORT.md).

## Una corsa

```powershell
build\release\bin\aeternum_sim.exe lab --out DIR --seed 1444 --until 1544-01-01 --label prova
```

| Opzione | Effetto |
|---|---|
| `--out DIR` | Cartella della corsa. Se contiene già un risultato, la corsa è rifiutata |
| `--seed N` | Seme, predefinito 1444 |
| `--until YYYY-MM-DD` | Data finale; senza, quella di `data/rules/time.json` (1821-12-31) |
| `--checkpoint-years N` | Un salvataggio ogni N anni, multiplo di 10 (predefinito 50); 0: nessuno |
| `--resume` | Riprende dall'ultimo checkpoint di `--out`; rifiutata se binario, regole o dati sono cambiati |
| `--no-final-save` | Non scrive `final.save.json` |
| `--label NAME`, `--scenario ID`, `--root DIR` | Nome, scenario, radice del repository |

**Codici di uscita:** 0 completata; 2 uso errato o cartella già usata; 3 dati essenziali mancanti; 4 errore di file; 5 completata con invarianti violati; 6 errore durante la corsa; 7 interrotta.

`aeternum_sim run` applica lo stesso controllo dei dati essenziali e restituisce 3.

## File di una corsa

| File | Contenuto | Identico tra due corse uguali |
|---|---|---|
| `metadata.json` | Identità: hash di binario, sorgenti, regole, scenario, geografia, IA; compilatore; Git; seed; date | No: contiene data e percorso |
| `manifest.json` | Gli stessi hash, file per file, e `git status` | Sì, salvo l'id |
| `result.json` | `pending`, `running`, `completed`, `failed` o `interrupted`, con motivo, data di gioco e sistema | No |
| `activity.jsonl` | Una riga all'anno: le cinque categorie, il mondo, il checksum | **Sì** |
| `events.jsonl` | Cambi di proprietario, guerre, legami, bancarotte, Stati scomparsi | **Sì** |
| `states.jsonl` | Ogni dieci anni, una riga per Stato con terre | **Sì** |
| `ai.jsonl` | Ogni dieci anni, l'aumento dei contatori dell'IA | **Sì** |
| `anomalies.jsonl` | Invarianti violati, se ce ne sono | **Sì** |
| `checksum.json`, `metrics.json` | Checksum e mondo alla fine | Sì, salvo i contatori del processo |
| `performance.json` | Tempo reale e memoria | No |
| `console.txt` | Uscita del processo, scritta da `run_campaign.js` | No |
| `checkpoint.save.json`, `checkpoint.lab.json`, `final.save.json` | Salvataggi ordinari del gioco (ignorati da Git) e posizione nei file | No: contengono la data di scrittura |

**Per dimostrare il determinismo** si confrontano byte per byte i file segnati «Sì».

## Una campagna

```powershell
node tools\simulation_lab\run_campaign.js tools\simulation_lab\configs\phase_1_2.json --bin ESEGUIBILE [--only GRUPPO] [--resume]
node tools\simulation_lab\analyze.js
```

- `run_campaign.js` avvia un processo per corsa, salta quelle già completate, continua se un seed fallisce e tiene un registro in `runs/campaign.jsonl`. Se un processo muore senza scrivere il suo esito, marca la corsa `failed` o `interrupted`.
- `analyze.js` legge solo i file delle corse e scrive `summaries/` e `comparisons/`.
- Le soglie di stasi sono in `configs/stasis.json`.

## Report decennali

```powershell
node tools\simulation_lab\report.js run tools\simulation_lab\runs\CORSA
node tools\simulation_lab\report.js compare CORSA CORSA ... --name NOME
node tools\simulation_lab\test_report.js [tools\simulation_lab\runs\continuation_1444_to_1821]
```

**Cosa scrive.** `report.js` legge i file di una corsa e lo scenario, e scrive in `reports/<experiment_id>/`:

| File | Contenuto |
|---|---|
| `decennial/<data>.md` | La situazione iniziale e un report ogni dieci anni |
| `final/<data>.md` | Il report conclusivo del 1821, o l'ultimo stato disponibile di una partita più corta |
| `json/` | Gli stessi dati in forma strutturata, schema `aeternum-report/1` |
| `tables/*.csv` | Stati, guerre, economia, eserciti, territorio, diplomazia, attività, anomalie |
| `calendar.json` | Le date disponibili e mancanti |
| `manifest.json` | Gli hash dei file sorgente e dei risultati, con la storia delle rigenerazioni |

**Corse precedenti alla fase 1.3.** Non hanno l'istantanea iniziale per Stato: la prende da `runs/initial_<seed>`, una corsa a zero giorni, solo se la sua prima riga coincide.

**Confronti.** `compare` usa solo il periodo coperto da tutte le corse, esclude quelle non completate e segnala configurazioni diverse del motore.

## Statistiche della fase 1.4

Dalla fase 1.4, schema `aeternum-activity/3`, una corsa scrive in più:

| File | Contenuto |
|---|---|
| `markets.jsonl` | Prezzi reali e nominali, offerta e domanda per mercato e merce, all'inizio e ogni dieci anni |
| `armies.jsonl` | Un esercito per riga: fatica, giorni di marcia e di riposo, rifornimento, provviste |
| `wars.jsonl` | Ogni guerra alla sua fine: obiettivo, esito, vincitore, obiettivo raggiunto, clausole |
| `sieges.jsonl` | Ogni assedio alla sua fine: vinto, abbandonato, spezzato da un soccorso, finito con la pace |
| `reigns.jsonl` | Ogni regno alla sua fine: come finisce, successore, se era l'erede o il pretendente |

Le righe per Stato aggiungono debito, interessi, prestiti tra le parti, scorte, provviste, sovrano, erede, reggenza, contese e province tenute ma non possedute. Ogni riga annuale ha la fatica e il rifornimento degli eserciti, ponderati per uomini.

**Il catalogo delle metriche** è in `configs/metrics_catalog.json`.

**Le superfici delle province** sono in `derived/province_area.json`, rigenerabili con `node tools\simulation_lab\province_area.js`.

**Corse più vecchie:** `report.js` le legge ancora e dice «non registrato nella corsa» per ciò che non hanno.

## Anomalie della fase 1.5

```powershell
node tools\simulation_lab\anomaly.js run tools\simulation_lab\runs\CORSA [--no-save]
node tools\simulation_lab\anomaly.js seeds CORSA CORSA ... --name NOME [--allow-mixed]
node tools\simulation_lab\anomaly.js report tools\simulation_lab\reports\ESPERIMENTO
node tools\simulation_lab\anomaly.js archive
node tools\simulation_lab\test_anomaly.js
```

`anomaly.js` diagnostica e non corregge. Legge i file di una corsa, o i `json/` di un report archiviato, e non avvia mai il motore. Ogni soglia è in `configs/anomaly_catalog.json`: 63 regole, ciascuna con formula, finestra, gravità, falsi positivi e criterio di risoluzione.

| Comando | Cosa scrive |
|---|---|
| `run` | `reports/<esperimento>/anomalies/`: `anomalies.json`, `anomalies.csv`, `anomalies.md` (sintesi e notifiche), `episodes.md` (registro), `states.md`, `world.md`, `correlations.csv`, `economic_classes.csv` |
| `seeds` | `reports/comparisons/anomalies_<nome>/`: ricorrenza di ogni regola tra i seed, checksum tra corse dello stesso seed |
| `report` | `anomalies_from_report/` dentro il report: ciò che il report non ha è un limite dei dati |
| `archive` | `reports/comparisons/archive_checksums.md`: ogni coppia di corse dello stesso seed |

`report.js run` fa la stessa analisi. In più, aggiunge a ogni report la sezione 12 e ai `json/` il campo `diagnostics`; lo schema diventa `aeternum-report/3`.

**Corse con identità diverse:** `seeds` le tiene separate. Le riunisce solo quando i checksum dimostrano che i due motori danno lo stesso mondo sullo stesso seed, oppure con `--allow-mixed`, che il confronto dichiara.

## Decisioni dell'IA della fase 1.6

```powershell
build\release\bin\aeternum_sim.exe lab --out DIR --seed 1444 --until 1544-01-01 --telemetry
node tools\simulation_lab\telemetry.js run tools\simulation_lab\runs\CORSA
node tools\simulation_lab\telemetry.js seeds CORSA CORSA ... --name NOME
node tools\simulation_lab\test_telemetry.js
```

**L'opzione `--telemetry`** scrive `telemetry.jsonl` (schema `aeternum-ai-telemetry/1`).
- Non entra nell'identità dell'esperimento e non cambia il mondo: stesso checksum, stessi file.
- Non si può usare con `--resume`.

**Che cosa registra:**

| Tipo di riga | Contenuto |
|---|---|
| `tally` | Un anno, uno Stato: quante volte una decisione ha avuto un esito e un motivo, con il primo caso e minimo, massimo e somma dei valori |
| `event` | Investimenti eseguiti, guerre dichiarate, obiettivi di guerra, alleanze strette |
| `ledger` | I conti dell'anno di ogni Stato, voce per voce |
| `alliance` | Ogni alleanza in vigore: mesi, e il fatto che nessuna procedura dell'IA ne valuti la fine |

**Sottosistemi:**
- `investment`, e `investment_census` ogni dieci anni;
- `war` (`declare`, `target`, `goal`);
- `peace` (ogni clausola tentata);
- `alliance`;
- `independence`.

**Cosa produce l'analisi:** `telemetry.js` scrive `reports/<esperimento>/decisions/` e valuta le cause di `configs/root_cause_catalog.json`. `report.js run` lo fa da sé quando la corsa ha la telemetria, con la sezione 13 nei report.

## Orizzonte degli investimenti della fase 1.7

```powershell
build\release\bin\aeternum_sim.exe lab --out DIR --seed 1444 --until 1544-01-01 --telemetry --investment-payback-months 300
node tools\simulation_lab\horizon.js compare CORSA CORSA ... --name NOME
node tools\simulation_lab\test_horizon.js
```

**L'opzione `--investment-payback-months`** accetta soltanto 240, 300 o 360.
- 240 è il gioco e non entra nell'identità.
- 300 e 360 compaiono nei `flags` della corsa, quindi nella chiave di configurazione. Lo stesso motore con un'altra configurazione: binario, sorgenti e regole restano uguali.
- Il gioco, la riga di comando `run` e l'esportazione usano sempre 240.

**`horizon.js compare`** scrive in `reports/comparisons/horizon_<nome>/`:
- `comparison.md` e `comparison.json`;
- per seed: `per_run.csv`, `decades.csv`;
- per Stato e regione: `states.csv`, `regions.csv`;
- per livello: `levels.csv`.

## Politica economica della fase 1.8

```powershell
build\release\bin\aeternum_sim.exe lab --out DIR --seed 1444 --until 1544-01-01 --telemetry --economic-policy experimental
node tools\simulation_lab\horizon.js compare CORSA CORSA ... --name NOME --by policy
```

**L'opzione `--economic-policy`** accetta soltanto due valori:
- `baseline`: il gioco, e non entra nell'identità;
- `experimental`: aggiunge il sollievo fiscale (`AiEconomyPolicy::fiscal_relief`) ed entra nei `flags` come `economic_policy=experimental`.

Il gioco, `run` e l'esportazione restano `baseline`.

**Telemetria:** il sottosistema `treasury` registra le decisioni `fiscal_relief` e `fiscal_relief_end`.

**Confronto:** `horizon.js compare --by policy` raggruppa le corse per politica, invece che per orizzonte, e scrive in `reports/comparisons/policy_<nome>/`.

## Collaudo completo della fase 1.9

```powershell
node tools\simulation_lab\run_campaign.js tools\simulation_lab\configs\phase_1_9.json --bin tools\simulation_lab\bin\aeternum_sim_1_8.exe --only full_1444_240,full_1444_300,full_7_240,full_7_300,full_125_240,full_125_300
node --max-old-space-size=14000 tools\simulation_lab\horizon.js compare RUN_DIR ... --name NOME
node tools\simulation_lab\save_check.js SAVE.json ... [--json OUT]
node tools\simulation_lab\test_save_check.js
```

**Protocollo (`run_campaign.js`):** un gruppo può avere `args`, cioè opzioni in più per `aeternum_sim lab`, e `checkpoint_years` proprio. Un gruppo con `args` non riusa corse esistenti.

**File grandi:** tutti gli strumenti leggono i JSONL a blocchi (`jsonl.js`), anche oltre il limite delle stringhe di V8. Per una campagna 1444–1821 con telemetria serve `node --max-old-space-size=12288` o più.

**Campagne complete in `horizon.js`:**
- le date dei decenni seguono la corsa;
- misure del lungo periodo: sviluppo al 1544 e alla fine, arresti e riprese, alleanze, unioni, Stati scomparsi, perdite;
- file `decades_economy.csv`, `great_powers.csv`, `causes.csv`.

**`save_check.js`:** applica a qualsiasi salvataggio, checkpoint compresi, le regole di `TEC-SAVE` (`anomaly.js saveIntegrity`).
- Errori: riferimenti rotti, identificativi ripetuti o oltre il contatore, formato e data dell'intestazione.
- Avvisi: sovrano o erede morti ancora in carica, tregue scadute.

**Campagne lunghe:** il PC si sospende quando nessuno lo usa. Lanciarle da un processo che chiede a Windows di restare sveglio (`SetThreadExecutionState`) e leggere i tempi per decennio in `performance.json`.

Non serve alcuna dipendenza oltre a Node. Non eseguire `aeternum_tests.exe` in parallelo: condivide file temporanei. Le corse del laboratorio hanno cartelle proprie e possono invece girare insieme.
