# Fase 1.9: collaudo finale del Simulation Lab e chiusura della fase 1

## 1. Sintesi esecutiva

**Verdetto: fase 1 completata con riserve (§21).** Le riserve non bloccano la fase 2.

**Le sei campagne complete funzionano.**
- **Esito:** 1444–1821, tre seed, orizzonti 240 e 300 mesi, politica baseline. Tutte completate, una dopo l'altra, senza errori, avvisi o violazioni degli invarianti (4.535 mesi controllati per corsa).
- **Salvataggi:** il salvataggio finale è verificato dal motore in tutte e sei.
- **Determinismo:**
  - il primo secolo di ogni campagna è identico byte per byte alla corsa archiviata della fase 1.7, e per il seed 1444 a 240 mesi anche alla fase 1.8;
  - il checksum del 1821 del seed 1444 a 240 mesi (`68166846a0f6f45f`) è lo stesso della campagna completa della fase 1.2, fatta con un altro binario e ripresa da un checkpoint del 1544.
- **Reportistica:** rigenerabile byte per byte (379 file confrontati due volte).
- **Test:** CI e Release 1.300 superati, 0 falliti, 1 saltato (GRIB). Tutti i test JS superati.
- **Prestazioni:** 59–73 minuti per campagna, al massimo 374 MB di memoria.

**Il mondo, misurato fino al 1821:**

| | 240 mesi | 300 mesi |
|---|---:|---:|
| Sviluppo medio per provincia, 1544 → 1821 | 5,04–5,05 → 5,05–5,06 | 5,98–5,99 → 5,99–6,01 |
| Primo arresto dello sviluppo | 1476–1511 | 1515–1559 |
| Investimenti dopo il 1544, sul totale | 12–34 su 2.502–2.514 | 11–33 su 4.105–4.145 |
| Tesoro del mondo, 1544 → 1821, d.c. | 0,34 → 1,36 milioni | 0,38–0,39 → 1,57–1,59 milioni |
| Mesi di entrate in tesoro, mediana, 1544 → 1821 | 454–476 → 1.773–1.800 | 448–475 → 1.782–1.793 |
| Bancarotte | 0 | 0, 26 e 0, tutte di Kazan nel seed 7 (§8) |
| Uomini in armi alla fine | 229–258 mila | 265–311 mila |
| Alleanze sciolte | 0 | 0 |
| Stati con terre scomparsi | 0 | 0 |

**Che cosa cambia rispetto al secolo delle fasi 1.6–1.8:**
- **Dopo il 1544 il mondo è quasi stazionario.** Le entrate di ogni decennio restano costanti fino al 1744. Il tesoro cresce in modo lineare, perché lo sviluppo è fermo e nessuna spesa assorbe l'avanzo. Le cessioni di territorio dopo il 1544 sono da 0 a 18 per corsa.
- **Le criticità A, B, C e D sono confermate in tutti i seed**, ora su 378 anni (§19).

**Due difetti nuovi, trovati dal collaudo dei salvataggi (§16).** Il primo è di simulazione, il secondo riguarda solo i dati registrati; nessuno dei due corrompe i file.
1. **Un sovrano morto resta sul trono** se un'abdicazione lo aveva rimesso a regnare. Succede a Trebisonda in 3 campagne su 6, fino a 270 anni. La causa è verificata nel codice.
2. **Un erede morto resta registrato come erede della corona minore** in un'unione personale.

**Raccomandazione sull'orizzonte (§20):** lasciare 240 come default e come baseline ufficiale. 300 mesi è sostenibile ma sposta lo sviluppo di un solo livello, una volta, entro il 1559; poi si ferma come a 240.

Non ho cambiato meccaniche di gioco, il save format 26 resta lo stesso e non ho avviato la fase 2.

## 2. Baseline iniziale

| Voce | Atteso | Verificato all'inizio |
|---|---|---|
| Commit, branch | `68796ca`, main | `68796ca`, main |
| Git | 261 voci (84 M, 177 ??), niente in stage | 261 (84 M, 177 ??), 0 in stage |
| Save format | 26 | 26 |
| Binario | — | `build/release/bin/aeternum_sim.exe` = `tools/simulation_lab/bin/aeternum_sim_1_8.exe`, sha256 `84c2ed22…` |
| Test JS | horizon 4, telemetry 18, anomaly 43, report 22, validation 12 | Uguali, rieseguiti prima di ogni modifica |
| Spazio su disco | — | 119 GB liberi, stima della fase circa 3 GB; a fine fase 110 GB |
| Macchina | — | Intel i7-12700, 20 thread logici, 15,7 GB di RAM |

**Rapporti delle fasi 1.2–1.8:** riletti per la baseline delle criticità (§19).

## 3. Configurazione del collaudo

| Corsa | Seed | Orizzonte | Politica | Chiave di configurazione | Flag |
|---|---:|---:|---|---|---|
| A1 `f19_240_1444` | 1444 | 240 | baseline | `a298041ae2a8` | nessuno |
| B1 `f19_300_1444` | 1444 | 300 | baseline | `e8cd88c92e67` | `investment_payback_months=300` |
| A2 `f19_240_7` | 7 | 240 | baseline | `a298041ae2a8` | nessuno |
| B2 `f19_300_7` | 7 | 300 | baseline | `e8cd88c92e67` | idem |
| A3 `f19_240_125` | 125 | 240 | baseline | `a298041ae2a8` | nessuno |
| B3 `f19_300_125` | 125 | 300 | baseline | `e8cd88c92e67` | idem |

**Identità del motore, uguale in tutte e sei:**

| Componente | sha256 |
|---|---|
| Binario | `84c2ed22f188…` |
| Sorgenti | `c30164f540b1…` |
| Regole | `8a3d5ac9987e…` |
| Scenario `world_1444` | `8fdab09a71b6…` |
| Geografia | `37a99bfafcf8…` |

**Le configurazioni sono due:** 240 è il gioco e non porta flag; 300 porta il flag dell'orizzonte. Ogni corsa ha poi un proprio `experiment_id`.

**Gli altri parametri:**
- **calendario:** 1444-01-01 – 1821-12-31, 138.061 giorni;
- **schemi:** `aeternum-lab/1`, `aeternum-activity/3`, `aeternum-ai-telemetry/1`, report `aeternum-report/3`;
- **telemetria** accesa in tutte;
- **checkpoint** ogni 50 anni;
- **salvataggio finale** attivo;
- **politica sperimentale** della fase 1.8 mai usata: l'intestazione di ogni telemetria dichiara `economic_policy: baseline`.

**Esecuzione:**
- **Protocollo:** `tools/simulation_lab/configs/phase_1_9.json`, con `run_campaign.js --only full_…`.
- **Ordine:** in sequenza, A1, B1, A2, B2, A3, B3.
- **Sospensione del PC:** durante le campagne lo script che le lanciava ha chiesto a Windows di non sospendere la macchina, solo per la propria durata (`SetThreadExecutionState`, nessuna impostazione di sistema cambiata).
- **Registro:** tutte le corse sono in `runs/campaign.jsonl` (eventi `started` ed `ended`, e `phase_1_9_runs`).

## 4. Verifica tecnica preliminare

| Verifica | Metodo | Esito |
|---|---|---|
| Scenario, mondo, geografia, Stati, economia, corti, relazioni, militare, diplomazia, mercati, date | Il laboratorio verifica tutto prima del primo giorno (`missing_for_simulation`, `validate_campaign`, invarianti iniziali). Poi l'invariante mensile copre valute, tesori, merci, mercanti, eserciti, occupazioni | Superata in tutte le corse brevi e complete |
| Default economico baseline, orizzonte 240 | Codice: `economic_policy` e `investment_payback_months` sono assegnati solo in `src/sim/lab.cpp:208-209`, dalle opzioni del laboratorio. Nel gioco, in `run` e nell'esportazione restano ai valori di `engine.hpp` (240, baseline) | Confermato |
| 300 solo nel laboratorio | Il flag compare solo con `--investment-payback-months 300`; la chiave cambia | Confermato (§3) |
| Politica sperimentale mai implicita | Intestazione di ogni telemetria; nessun flag `economic_policy` | Confermato |
| Strumenti | `report.js`, `report14.js` (usato da `report.js`), `anomaly.js`, `telemetry.js`, `horizon.js`, i tre cataloghi e i confronti tra seed | Tutti eseguiti sulle sei campagne |

**Difetti tecnici degli strumenti, corretti perché necessari al collaudo.** Nessuna regola della simulazione è stata toccata.

1. **Lettura dei file grandi.**
   - **Problema:** `report.js`, `anomaly.js`, `telemetry.js` e `report14.js` leggevano i file JSONL con un'unica stringa (`readFileSync(...).split`). Oltre circa 512 MB, il limite delle stringhe di V8, si sarebbero fermati.
   - **Correzione:** un solo lettore a blocchi, `tools/simulation_lab/jsonl.js`, che restituisce le stesse righe nello stesso ordine.
   - **Verifica:** test invariati, e report rigenerati identici a quelli prodotti prima della modifica.
   - **Margine:** la telemetria di una campagna completa è risultata di 253–256 MB.
2. **`run_campaign.js`** non poteva passare opzioni alle corse. Ora un gruppo del protocollo può avere `args`, per telemetria e orizzonte, e `checkpoint_years`. Un gruppo con opzioni proprie non riusa corse esistenti, perché la chiave di riuso non le conosce.
3. **`horizon.js` era scritto per un secolo**, con le date dei decenni fisse fino al 1544.
   - **Date:** ora le date si ricavano dalla corsa. Su un secolo restano le stesse 11, e le prime 40 colonne del confronto della fase 1.7 tornano identiche.
   - **Misure nuove:**
     - sviluppo nel 1544 e alla fine;
     - periodi di arresto e anni di ripresa;
     - alleanze, unioni personali, Stati subordinati, scomparsi e nuovi;
     - perdite per fame e per clima;
     - serie economiche per decennio, grandi potenze per decennio, esito delle cause.
   - **File nuovi:** `decades_economy.csv`, `great_powers.csv`, `causes.csv`.
4. **`TEC-SAVE`** (`anomaly.js saveIntegrity`) controllava i sovrani morti ma non gli eredi morti, che il catalogo dichiarava. Ora li controlla. Aggiunti anche:
   - identificativi ripetuti o oltre il loro contatore;
   - comandanti;
   - riparazioni, cessioni, città e controlli;
   - tregue scadute.
5. **`save_check.js`:** nuova interfaccia a riga di comando sullo stesso `saveIntegrity`, senza regole proprie, per controllare anche i checkpoint, che `anomaly.js` non guarda.

## 5. Compatibilità degli schemi

| Verifica | Esito |
|---|---|
| Esperimenti archiviati 1.2–1.8 letti dagli strumenti modificati | `test_report.js` (campagna completa della 1.2), `test_anomaly.js`, `test_telemetry.js`, `test_horizon.js` sulle corse archiviate: superati |
| Confronto 1.7 rigenerato con il nuovo `horizon.js` | Prime 40 colonne di `per_run.csv` identiche all'archivio |
| Corse senza telemetria | `telemetry.js` le dichiara senza telemetria e non ricostruisce decisioni da altri file (invariato) |
| Dati non registrati | Restano «n.d.», mai zero; per esempio il registro dei conti esiste solo dove c'è la telemetria |
| Salvataggi: 35 finali archiviati, più 12 delle campagne (finali e checkpoint del 1794) | Nessun errore di riferimento. Avvisi solo per i due difetti del §16 |
| Save format | 26 in tutti; nessuna migrazione, nessuna modifica |

## 6. Matrice delle campagne

| Corsa | Checksum finale | Esito | Secondi di simulazione | Decennio più lento | Memoria massima |
|---|---|---|---:|---:|---:|
| A1 | `68166846a0f6f45f` | completata, salvataggio verificato | 3.993 | 124 s | 367 MB |
| B1 | `d67efb5353b70e08` | completata, salvataggio verificato | 3.530 | 114 s | 374 MB |
| A2 | `bda0ba6e87a4a24e` | completata, salvataggio verificato | 4.349 | 167 s | 374 MB |
| B2 | `2488e5ec699ff506` | completata, salvataggio verificato | 3.840 | 127 s | 374 MB |
| A3 | `e269125be9745bae` | completata, salvataggio verificato | 4.106 | 129 s | 369 MB |
| B3 | `0dedb1b4a50de0e7` | completata, salvataggio verificato | 3.574 | 114 s | 368 MB |

Nessuna corsa è stata sostituita, ripetuta o cancellata.

**Una sovrapposizione documentata.** A1 è terminata mentre girava la prova di ripresa tardiva (§16); durante B1 il PC aveva un processo in più. I tempi per decennio di B1 non mostrano pause.

## 7. Risultati delle sei campagne

**Fonte:** `reports/comparisons/horizon_full_1444_1821_three_seeds/` (`comparison.md`, `per_run.csv`, `decades.csv`, `decades_economy.csv`, `states.csv`, `regions.csv`, `levels.csv`, `great_powers.csv`, `causes.csv`). Ogni campagna ha anche il suo report in `reports/<experiment_id>/`: 38 decennali e il finale, JSON, 22 CSV, anomalie e decisioni.

**Periodo e metodo:** 1444–1821, valori per corsa.

| Metrica | A1 | B1 | A2 | B2 | A3 | B3 |
|---|---:|---:|---:|---:|---:|---:|
| Sviluppo medio 1544 | 5,04 | 5,99 | 5,05 | 6,00 | 5,04 | 5,98 |
| Sviluppo medio 1821 | 5,06 | 6,00 | 5,06 | 6,01 | 5,05 | 5,99 |
| Investimenti | 2.513 | 4.135 | 2.514 | 4.145 | 2.502 | 4.105 |
| Primo arresto | 1484 | 1517 | 1511 | 1559 | 1476 | 1515 |
| Province mai investite (su 1.717) | 211 | 95 | 210 | 96 | 211 | 94 |
| Tesoro mondiale 1821, d.c. | 1.363.618 | 1.572.332 | 1.361.996 | 1.579.781 | 1.367.539 | 1.587.888 |
| Tesoro mediano di uno Stato, d.c. | 2.526 | 2.797 | 2.505 | 2.717 | 2.544 | 2.831 |
| Mesi di entrate, mediana | 1.786 | 1.790 | 1.800 | 1.793 | 1.773 | 1.782 |
| Quota delle entrate spesa | 69,0% | 69,9% | 69,4% | 70,0% | 68,6% | 69,3% |
| Stati in crisi economica alla fine | 0 | 0 | 0 | 1 | 0 | 0 |
| Bancarotte | 0 | 0 | 0 | 26 | 0 | 0 |
| Uomini in armi 1821 | 253.739 | 294.676 | 258.000 | 311.000 | 228.770 | 265.097 |
| Guerre dichiarate | 280 | 307 | 285 | 370 | 244 | 251 |
| Cambi di proprietario | 49 | 62 | 81 | 86 | 45 | 45 |
| Stati indipendenti alla fine | 184 | 184 | 181 | 179 | 187 | 187 |
| Alleanze concluse | 44 | 41 | 41 | 45 | 38 | 38 |
| Episodi di grande potenza inattiva | 20 | 19 | 22 | 21 | 16 | 19 |
| Episodi High e Critical | 264 | 298 | 300 | 318 | 261 | 272 |

## 8. Evoluzione economica

**Metodo:** righe annuali (`activity.jsonl`), registro dei conti della telemetria e istantanee per Stato ogni dieci anni. Fonte: `decades_economy.csv`. Valori per decennio, in d.c.

| Decennio concluso nel | Entrate 240 | Entrate 300 | Tesoro mondiale 240 | Tesoro mondiale 300 | Mesi di entrate (mediana) 240 / 300 |
|---|---:|---:|---:|---:|---:|
| 1454 | 93.340–93.471 | 93.474–93.592 | 24.516–24.699 | 23.578–23.697 | 32–34 / 29 |
| 1544 | 112.726–118.313 | 132.941–139.227 | 337.615–348.082 | 380.386–390.974 | 454–476 / 448–475 |
| 1644 | 113.179–116.138 | 133.692–139.557 | 711.188–714.976 | 808.975–822.820 | 936–953 / 919–941 |
| 1744 | 113.085–115.631 | 133.364–137.086 | 1.076.390–1.081.716 | 1.237.553–1.253.166 | 1.410–1.428 / 1.400–1.420 |
| 1821 (1814–1820) | 78.854–81.039 | 93.392–96.304 | 1.358.630–1.364.228 | 1.568.567–1.584.021 | 1.773–1.800 / 1.782–1.793 |

L'ultima riga copre 7 anni, non 10.

**Risposte alle domande del brief:**
- **L'accumulo continua fino al 1821?** Sì, in modo quasi lineare: circa 365 mila d.c. per secolo a 240 mesi e 430 mila a 300.
- **Il rapporto tesoro/entrate cresce ancora?** Sì: da circa 470 mesi nel 1544 a circa 1.790 nel 1821, cioè quasi 150 anni di entrate. È quasi uguale nelle due configurazioni.
- **300 mesi migliora lo sviluppo nel lungo periodo?** No. Lo alza di un livello entro il 1515–1559, poi non più (§9).
- **Lo sviluppo aumenta ancora le entrate?** No. Dopo il 1544 le entrate per decennio restano costanti fino al 1744.
- **Crisi che non comparivano nel secolo?** Una sola, locale: Kazan nel seed 7 a 300 mesi (dettaglio sotto). Nessun'altra bancarotta, nessun debito altrove, nessun tesoro negativo alla fine.
- **Riserve durante le guerre?** Mediana degli Stati in guerra: 101–155 mesi a 240, 54–219 a 300; in pace 837–869. Gli Stati sotto la riserva di 24 mesi dopo il 1454 sono 8–12 a 240 e 14–20 a 300.

**Kazan (KAZ), seed 7 a 300 mesi:**
- **Come ci arriva:** perde due delle tre province e resta con una, che rende circa 0,4 d.c. al mese contro 1 d.c. di spese fisse (corte e amministrazione).
- **Quanto dura:** 312 anni in disavanzo, 26 bancarotte dal 1634 al 1821, debito finale di 20 d.c.
- **Che cos'è:** una trappola dei micro-Stati, che dipende dall'esito territoriale del seed. A 240 mesi Kazan conserva tre province e un bilancio in pareggio.
- **È l'unico Stato in crisi economica** in tutte e sei le campagne.

**Uscite per voce:**
- Corte e manutenzione dello sviluppo crescono con lo sviluppo.
- La voce militare resta tra il 14,4% e il 17,1% delle entrate.
- Gli investimenti si fermano allo 0,7% delle entrate dell'intera corsa a 240 mesi e all'1,2% a 300.
- Interessi: zero ovunque, salvo Kazan.

**Stima `tax_forgone_month` della 1.8:** non usata, come richiesto. La politica è baseline, quindi vale 0 in tutte le corse.

**Valore nominale e sostenibilità:**
- I tesori enormi non sono un rischio: nessuno Stato con terre scende sotto zero, a parte Kazan.
- Sono però una ricchezza che il modello non sa usare, cioè la criticità B.

## 9. Evoluzione dello sviluppo

**Metodo:** eventi di investimento della telemetria, istantanee decennali, salvataggio finale e censimento decennale dei rientri. Fonte: `decades.csv`, `levels.csv`, `regions.csv`, sezione «Arresti e riprese» di `comparison.md`.

| | 240 mesi | 300 mesi |
|---|---|---|
| Livello di arresto atteso dalla regola | 5 | 6 |
| Province al livello 5 / 6 alla fine | 1.589–1.599 al 5 | 1.703–1.704 sopra il 5, 0–2 al 5 |
| Livello massimo raggiunto | 9 | 9–10 (province con sviluppo iniziale alto) |
| Primo arresto | 1476–1511 | 1515–1559 |
| Riprese dopo l'arresto (anni con almeno 5 punti) | 1686 (seed 1444), 1567 (seed 125), nessuna nel seed 7 | 1606 (seed 7), nessuna negli altri |
| Arresto ancora aperto nel 1821 | sì, in tutti i seed | sì, in tutti i seed |
| Ultimo investimento | 1716–1807 | 1795–1818 |
| Investimenti dopo il 1700 | 1–12 | 2–10 |
| Province mai investite | 210–211 | 94–96 |

**Che cosa mostrano le campagne complete:**
- **Nessun nuovo tetto dopo il 1544.** Le riprese sono anni isolati.
- **Il tetto economico (5 o 6) è lontano dal massimo del motore (20).** Lo sviluppo si ferma per la regola del rientro, non per il limite del motore.
- **Il censimento del 1813 lo conferma (causa A1):**
  - nel seed 1444 a 240 mesi, solo 6 province su 1.705 rientrano nell'orizzonte;
  - a 300 mesi ne rientrerebbero 1.578;
  - il 99% dei rifiuti dopo l'arresto è per il rientro.
- **Le differenze tra le due configurazioni restano costanti dopo il 1559:** 1.600 punti in più a 300 mesi, né in crescita né in calo.

## 10. Evoluzione militare

| | 240 mesi | 300 mesi |
|---|---:|---:|
| Uomini in armi nel 1544 | 237.175–259.000 | 268.000–296.341 |
| Uomini in armi nel 1821 | 228.770–258.000 | 265.097–311.000 |
| Picco | 244.572–295.491 | 281.821–349.310 |
| Reggimenti levati | 1.215–1.662 | 1.460–2.408 |
| Battaglie iniziate | 905–1.484 | 794–1.728 |
| Uomini persi per fame, cumulati | 524.565–1.402.465 | 546.336–1.951.187 |
| Uomini persi per il clima, cumulati | 30.557–89.424 | 43.686–92.666 |
| Spesa militare / entrate | 15,0–17,1% | 14,4–16,6% |

**Metodo:** righe annuali (`military.*`, `world.men`). Fatica, rifornimento e assedi sono nei CSV di ogni report (`fatigue.csv`, `supply.csv`, `sieges.csv`, `military.csv`).

**Lettura:**
- **Gli eserciti seguono le entrate:** +13–21% a 300 mesi, sullo stesso seed. Non crescono senza limite: dopo il 1544 il numero di uomini è stabile.
- **La spesa militare in rapporto alle entrate non cresce.**
- **La fame è la prima causa di perdita.** Il seed 7 ne ha di più in entrambe le configurazioni, perché ha più guerre. È coerente con il limite di scala del grano documentato nella fase E4.5.2.

## 11. Evoluzione geopolitica

| | 240 mesi | 300 mesi |
|---|---:|---:|
| Guerre dichiarate | 244–285 | 251–370 |
| Guerre in corso alla fine | 0–1 | 0–3 |
| Durata mediana | 335–366 giorni | 334–366 giorni |
| Province cedute (cambi di proprietario) | 45–81 | 45–86 |
| Cambi di proprietario dal 1544 | 2–5 | 0–18 |
| Vassallaggi nuovi | 10–19 | 10–23 |
| Stati con terre, 1444 → 1821 | 259 → 259 | 259 → 259 |
| Stati indipendenti alla fine | 181–187 | 179–187 |
| Stati subordinati alla fine | 81–86 | 81–89 |
| Quota di province del primo Stato | 6,6–7,7% | 6,6–8,0% |
| Annessioni | 0 | 0 |

**Confronto appaiato per seed:**
- **Guerre:** 300 mesi ne porta di più in tutti i seed, ma la differenza va da +7 (seed 125) a +85 (seed 7). Quella tra seed è più grande di quella tra orizzonti.
- **Cambi di proprietario:** +13, +5 e 0.

Non attribuisco quindi un effetto geopolitico sistematico all'orizzonte, se non gli eserciti più grandi.

**In 378 anni nessuno Stato con terre scompare e nessuno nasce,** e l'annessione non è mai proposta (causa C1). È l'immobilità territoriale C, ora su tutto il periodo.

## 12. Diplomazia e dinastie

**Alleanze (criticità D):**
- Da 38 a 45 concluse per corsa, 0 sciolte.
- Da 174.095 a 190.988 mesi di alleanza, nessuno valutato per lo scioglimento (causa D1).
- I rifiuti di guerra per un legame crescono di 3,9–5,7 volte tra il primo e l'ultimo decennio, contro 3,1–3,6 in un secolo.
- I bersagli esclusi per alleanza sono 95.656–105.856.
- **L'opinione resta il filtro dominante:** esclude 875.768–940.068 bersagli, contro 2.452–3.311 bersagli ammessi.

**Dinastie e politica, per corsa:**

| Voce | Valori |
|---|---|
| Cambi di sovrano | 3.374–3.530 |
| Crisi di successione | 571–611 |
| Reggenze | 156–206 |
| Abdicazioni | 2–12 |
| Contese per il trono aperte | 3–18 |
| Contese concluse | 2–13 |
| Corone catturate | 13–27 |
| Sovrani morti nella caduta della capitale | 4–11 |
| Cambi di regime | 141–153 |
| Rivoluzioni | 43–64 |
| Unioni personali nuove | 2–3 |
| Unioni personali finite | 4–8 |
| Cambi di capitale | 2 |

**Regni conclusi:** 3.543–3.700, quasi tutti per morte.

**Corti senza sovrano:** 122 su 300 nel 1821, in A1. Sono gli Stati senza una persona documentata o generata, compresi i 41 senza terre: un limite dei dati dello scenario.

**Guerra civile moscovita:**
- L'etichetta statica dello scenario (MOS–MOS) è presente in tutti i 378 anni (POL-CIV, aperta).
- Nessuna guerra civile simulata nasce come legame negli eventi: le contese dinastiche sono registrate a parte (`throne_contested`), quindi le due cose non si confondono.
- Mosca non dichiara nessuna guerra in 378 anni (telemetria).
- Non l'ho corretta.

**Controllo di fatto (`ScenarioControl`, non modificato):** investimenti falliti per occupazione, per corsa:

| Stato | Investimenti falliti |
|---|---:|
| Ungheria | 20.662–21.112 |
| Delhi | 8.818–8.852 |
| Yuan | 762–11.395 |
| Stato della Chiesa | 0 |

In totale 30.849–38.626 per corsa (causa A5).

**Grandi potenze** (Ashikaga, Ayutthaya, Hafsidi, Khmer, Timuridi, Ottomani, Ungheria, Francia), 37–38 decenni ciascuna, classificate dalla telemetria. Fonte: `great_powers.csv`.

| Stato | 240 mesi: decenni «senza opportunità» su tre seed | 300 mesi |
|---|---:|---:|
| ASH, HAF | 107–108 su 114 | 108 su 114 |
| AYU, FRA, KHM, TIU | 104–106 | 92–104 |
| UNG | 100 | 97 |
| OTT | 90, più 14 «attivo senza territorio» | 84, più 16 |

- **Dopo il 1644**, fra tutte e otto: 5 guerre a 240 mesi (Ottomani 3, Ungheria 2) e 2 a 300 (Ungheria).
- **L'inattività non si risolve nel lungo periodo.** Il motivo resta l'assenza di bersagli ammessi (causa E1), non la mancanza di risorse.
- Il decennio «investente» è quasi sempre uno dei primi.

## 13. Analisi delle anomalie

**Metodo:** catalogo della fase 1.5 (63 regole), applicato a ogni campagna da `report.js` e confrontato tra seed per orizzonte. Fonti: `reports/comparisons/anomalies_full_240/`, `anomalies_full_300/`, e `anomalies/` di ogni report.

**Episodi per corsa:**
- 2.452–2.555 a 240 mesi.
- High: 261–300 a 240 mesi, 272–318 a 300.
- Critical: 0.

**Nessuna anomalia tecnica:** `TEC-INV`, `TEC-RUN`, `TEC-REC`, `TEC-CAL`, `TEC-RANGE`, `TEC-REF`, `TEC-INT`, `TEC-DUP`, `TEC-LOSS` e `TEC-CHK` sono a zero in tutte le corse. L'unica eccezione è `TEC-SAVE` in un seed per orizzonte: Trebisonda (§16).

**Sistematiche in tutti i seed e in entrambe le configurazioni:**

| Regola | Durata |
|---|---|
| ECO-LIQ (eccesso di liquidità) | da circa 300 a 314 episodi per corsa |
| ECO-LIQ-W | aperto dal 1474 al 1821 |
| ECO-DEV (sviluppo fermo con risorse) | 265–277 episodi |
| POL-ALL-W (alleanze mai interrotte) | 1444–1821 |
| POL-BLOCK | 1454–1821 |
| POL-CIV | 1444–1820 |
| GEO-POWER (Ashikaga, Hafsidi e Khmer aperti dal 1474–1484) | fino al 1821 |
| GEO-TERR | 1523–1813 |

**Le criticità strutturali A, B, C e D sono «confermate» in tutti e sei i casi**, con le misure del §19. Nessun problema ricorrente è una regressione della fase 1.9: i primi secoli coincidono byte per byte con le corse archiviate (§15).

**Cause (catalogo della fase 1.6, `causes.csv` e `decisions_full_*`):**
- **Verificate o confermate in tutti i seed, a 240 e a 300 mesi:** A1, A2, A5, B1, C1–C4, D1–D3, E1, M1, S1.
- **Prova forte:** B2.
- **Ipotesi:** A3, A4.
- **C5:** ipotesi a 240 mesi, probabile a 300.

Le distinzioni tra causa verificata e ipotesi sono quelle del catalogo, invariate.

**Demografia, scorte fisiche e popolazione:** non simulate, non ricostruite.

## 14. Confronto 240/300 mesi

**Metodo:** valori per seed, minimo–massimo nella colonna. Ogni differenza è sullo stesso seed. Fonte: `comparison.md`.

| Metrica | 240 mesi | 300 mesi | Differenza sullo stesso seed |
|---|---:|---:|---|
| Sviluppo medio nel 1544 | 5,04–5,05 | 5,98–5,99 | +0,94 in tutti |
| Sviluppo medio nel 1821 | 5,05–5,06 | 5,99–6,01 | +0,94 in tutti |
| Investimenti totali | 2.502–2.514 | 4.105–4.145 | +1.603–1.631 |
| Primo arresto | 1476–1511 | 1515–1559 | 33–48 anni più tardi |
| Province mai investite | 210–211 | 94–96 | −115 |
| Tesoro mondiale | 1.361.996–1.367.539 | 1.572.332–1.587.888 | +15–16% |
| Tesoro mediano | 2.505–2.544 | 2.717–2.831 | +7–11% |
| Mesi di entrate mediani | 1.773–1.800 | 1.782–1.793 | da −7 a +9 |
| Quota delle entrate spesa | 68,6–69,4% | 69,3–70,0% | +0,6–0,9 punti |
| Stati in crisi economica | 0 | 0–1 | Kazan, seed 7 |
| Bancarotte | 0 | 0–26 | Kazan, seed 7 |
| Uomini in armi (1821) | 228.770–258.000 | 265.097–311.000 | +16–21% |
| Guerre dichiarate | 244–285 | 251–370 | +3–30% |
| Cambi di proprietario | 45–81 | 45–86 | 0 – +13 |
| Stati indipendenti | 181–187 | 179–187 | da −2 a 0 |
| Alleanze concluse | 38–44 | 38–45 | −3 – +4 |
| Episodi di grande potenza inattiva | 16–22 | 19–21 | da −1 a +3 |
| Anomalie High e Critical | 261–300 | 272–318 | +11–34 |

**Dove sono gli altri confronti:**
- **andamento decennale:** §8, e `decades.csv` e `decades_economy.csv`;
- **differenze per Stato:** `states.csv`, e «Chi guadagna sviluppo» in `comparison.md`;
- **differenze geografiche:** `regions.csv`.

**Distribuzione del guadagno a 300 mesi:** ampia. Più di 1.600 province salgono dal 5 al 6, quindi il guadagno è diffuso e non concentrato in pochi Stati.

## 15. Determinismo e checksum

| Verifica | Metodo | Esito |
|---|---|---|
| Stessa configurazione, stesso seed | Primo secolo di ogni campagna confrontato con la corsa della 1.7 (binario `a782ec6a`): `activity`, `events`, `states`, `ai`, `markets`, `armies`, byte per byte sulla lunghezza della corsa più corta | Identico nelle 6 campagne |
| Stesso binario, stessa configurazione | A1 contro `e18_baseline_1444` (fase 1.8, stesso binario) | 8 file su 9 identici; le 170.621 righe di telemetria identiche e nello stesso ordine; i 919 regni conclusi identici |
| Corsa completa contro la fase 1.2 | Checksum del 1821, seed 1444, 240 mesi | `68166846a0f6f45f`, uguale a `continuation_1444_to_1821` (altro binario, ripresa dal 1544) |
| Telemetria accesa e spenta | `p19_300_1444_tele` contro `_notele`, 1444–1464, 300 mesi | Checksum e tutti i file identici |
| Reportistica rigenerabile | `report.js` due volte, in cartelle diverse, su A1 e su B3 | 379 file su 379 identici in entrambi i casi (escluso il manifesto, che registra la rigenerazione) |
| Confronti con identità incompatibili | `horizon.js` e `anomaly.js seeds` verificano binario, sorgenti, regole e scenario | Un solo motore; i gruppi per orizzonte sono separati |
| Chiavi distinte 240/300 | `config_key` | `a298041ae2a8` contro `e8cd88c92e67` |
| Default | Codice (§4) | 240 e baseline |
| Esperimenti archiviati leggibili | Test JS, salvataggi archiviati (§5) | Sì |

**Differenze nei prefissi:** i soli file che non coincidono byte per byte sono `reigns.jsonl`, `sieges.jsonl` e `wars.jsonl`. La causa è nota: chi chiude la corsa prima scrive i record ancora aperti a quella data. Tutti i record conclusi coincidono, nella stessa posizione.

**Non ho dichiarato nessuna equivalenza solo per lo stesso seed:** ogni affermazione poggia su un confronto di file o di checksum.

## 16. Salvataggi e recupero

| Verifica | Metodo | Esito |
|---|---|---|
| Salvataggio e ricarica a metà corsa | `aeternum_sim run --until 1464-01-01 --check --roundtrip-at 3653`, contro la stessa corsa senza ricarica | Checksum identico `48e57b7b3d9c32ca`, 0 violazioni |
| Ripresa da checkpoint a 300 mesi | `p19_300_7_split`: 1444–1464, poi `--resume` fino al 1484; contro `p19_300_7_continuous` | Checksum identico `33a755cf188a59a6`; `activity`, `events`, `states`, `ai`, `markets`, `armies`, `sieges` e `reigns` identici |
| Ripresa su un mondo maturo | Copia di A1 senza telemetria, ripresa dal checkpoint del 1794 fino al 1804 | Checksum di fine 1803 uguale alla campagna (`025dc68001a34b8a`); 7 file su 9 identici; i 3.351 regni conclusi identici |
| Salvataggio finale verificato dal motore | `final_save_verified` | true in tutte e sei |
| Integrità dei riferimenti | `save_check.js` (regole di `TEC-SAVE`) sui finali e sui checkpoint del 1794 delle sei campagne, e sui 35 finali archiviati | 0 errori. Province, Stati, eserciti, reggimenti, comandanti, corti, personaggi, dinastie, relazioni, tregue, trattati, tesori e conseguenze delle guerre sono coerenti |
| Telemetria e ripresa | — | La telemetria della 1.6 rifiuta `--resume`. Non ho aggirato il limite: le prove di ripresa sono senza telemetria |

**Limite del registratore, non del mondo.** Dopo una ripresa, `wars.jsonl` non è identico:
- il campo `conflict` è rinumerato (27 righe nella prova breve, 11 in quella tardiva);
- per le guerre aperte a cavallo del checkpoint (3 e 11), sviluppo e uomini «all'apertura» sono presi alla ripresa.

Le statistiche di guerra sono diagnostiche e non sono salvate. Il mondo e il checksum non cambiano. Le campagne complete non usano la ripresa, quindi non ne sono toccate.

**Due difetti di simulazione trovati dal controllo.** Non sono corruzioni: il salvataggio rispecchia fedelmente lo stato del motore. Non li ho corretti (regola 13).

1. **Sovrano morto ancora sul trono.**
   - **Dove:** Trebisonda in B1, A3 e B3, più `e18_experimental_7` nell'archivio. In A3 regna morto dal 1551 al 1821.
   - **Causa verificata** (`src/sim/succession.cpp:503-525`):
     - un sovrano che abdica entra in `former_rulers`;
     - se un'abdicazione successiva lo rimette sul trono, nessuno lo toglie da quell'elenco;
     - ogni gennaio la mortalità degli ex sovrani lo fa morire senza chiamare la successione;
     - poi la mortalità annuale delle corti (`dynasty.cpp:240`) lo salta perché è già morto.
   - **Prova nel registro di B1:** abdicazione il 1669-05-01, nuova abdicazione con ritorno sul trono il 1669-06-01, morte il 1671-01-01 senza alcuna voce di successione.
   - **Effetto:** la corona di Trebisonda resta congelata, senza successioni né nascite di eredi.
2. **Erede morto ancora registrato nella corona minore di un'unione.**
   - **Dove:** 12 dei 35 salvataggi finali archiviati, per esempio Napoli nell'unione con l'Aragona, e Danimarca, Norvegia e Svezia con un unico erede.
   - **Causa verificata:** la mortalità dinastica avviene solo nella corte maggiore (`dynasty.cpp:236`), che si aggiorna (`heir_died` è registrato per l'Aragona), ma la corte minore conserva il vecchio riferimento.
   - **Effetto:** solo sui dati. Le successioni della corona minore passano dalla maggiore.

**Save format 26:** invariato, nessuna migrazione.

## 17. Test CI e Release

| Suite | Superati | Falliti | Saltati |
|---|---:|---:|---:|
| CI (1.301 test) | 1.300 | 0 | 1 |
| Release (1.301 test) | 1.300 | 0 | 1 |
| `test_horizon.js` | 6 | 0 | 0 |
| `test_telemetry.js` | 18 | 0 | 0 |
| `test_anomaly.js` | 43 | 0 | 0 |
| `test_report.js`, con la campagna completa della 1.2 | 22 | 0 | 0 |
| `test_validation.js` | 12 | 0 | 0 |
| `test_save_check.js` (nuovo) | 5 | 0 | 0 |

**Test saltato:** `Grib.ReadsARealEra5FileWhenOneIsGiven`. `AETERNUM_GRIB_SAMPLE` non è impostata: è saltato, non superato.

**Come sono state eseguite le suite:**
- CI e Release una dopo l'altra, dopo le campagne;
- `ninja: no work to do` in entrambe, perché in questa fase non è cambiato nessun file C++.

**Test nuovi o aggiornati:**
- `test_horizon.js`, 2 test nuovi:
  - date dei decenni per un secolo e per una campagna completa;
  - arresti e riprese.
- `test_horizon.js`, 1 test aggiornato, solo per l'etichetta passata da «secolo» a «corsa».
- `test_save_check.js`, 3 test:
  - un salvataggio coerente;
  - 13 tipi di riferimento rotto inseriti apposta e rilevati;
  - sovrano o erede morto e tregua scaduta come avvisi;
- `test_save_check.js`, 2 test sui salvataggi archiviati.

## 18. Prestazioni e memoria

| Misura | Valore |
|---|---|
| Tempo di simulazione per campagna | 3.530–4.349 s (59–73 minuti), da 25,6 a 31,5 ms per giorno |
| Durata per decennio | 28–32 s nel primo decennio, poi 95–167 s; crescita regolare con il mondo, nessuna pausa |
| Memoria del motore | 290 MB all'inizio, 367–374 MB al massimo; nessun errore di allocazione |
| File per campagna | 473–492 MB: telemetria 253–256 MB, salvataggio finale 70–75 MB, checkpoint con copia di riserva circa 138 MB, mercati circa 7,6 MB, Stati circa 7,4 MB |
| Report per campagna | 212–214 MB, 379 file; 18–24 s di CPU, 1,2–1,6 GB di memoria |
| Confronto delle sei campagne | 120 s, 1,1 GB |
| Anomalie tra seed | 8 s per orizzonte |
| Decisioni tra seed | 37 s per orizzonte, 1,4 GB |
| Spazio usato dalla fase | circa 4,5 GB tra corse, report e prove |

**Interruzioni esterne.** Finite le campagne, il PC si è sospeso più volte. Due generazioni di report risultano così di 21.585 e 63.823 s di tempo reale contro 22–24 s di CPU. Non è tempo di calcolo: per i report riporto il tempo di CPU. Le campagne, protette dalla sospensione, non hanno pause nei tempi per decennio.

## 19. Criticità residue

| Criticità | Stato iniziale (1.6–1.8, 100 anni) | Stato finale (1.9, 378 anni) | Frequenza e persistenza | Effetti osservati | Causa | Fase futura |
|---|---|---|---|---|---|---|
| **A. Arresto dello sviluppo** | Arresto 1476–1511 al livello 5 | Arresto aperto nel 1821 in tutti i seed; 300 mesi lo rinvia al 1515–1559 e al livello 6 | 6 su 6, continuo | Riprese isolate (1 anno); 1–12 investimenti dopo il 1700 | Verificata: il rientro supera l'orizzonte (A1) | Fase 2, prezzi o impieghi dello sviluppo |
| **B. Accumulo delle tesorerie** | 454–476 mesi di entrate | 1.773–1.800 mesi di entrate | 6 su 6, crescita lineare | Nessuna crisi; ricchezza inutilizzata | Verificata: nessun impiego del denaro (B1, e audit della 1.8) | Fase 2, esigenze di spesa reali; mercati, istituzioni |
| **C. Immobilità territoriale** | Nessuna annessione | 0 annessioni, 259 Stati con terre dal 1444 al 1821 | 6 su 6 | 0–18 cambi di proprietario dopo il 1544 | Verificata: l'annessione non è mai proposta (C1); vassalize dominante (C2) | Fase 2, guerra e pace |
| **D. Alleanze permanenti** | 0 alleanze finite in 100 anni; blocchi ×3,1–×3,6 | 0 finite in 378 anni; blocchi ×3,9–×5,7 | 6 su 6 | 95–106 mila bersagli esclusi per alleanza | Verificata: nessuna procedura di scioglimento (D1) | Fase 2, diplomazia |
| **E1. Grandi potenze senza bersagli** | Inattive negli stessi decenni | «Senza opportunità» nell'81–98% dei decenni, quasi sempre oltre il 90% | Sistematica | Dopo il 1644 da 2 a 5 guerre in tutto, a seconda dell'orizzonte | Verificata: nessun bersaglio ammesso | Fase 2, diplomazia |
| **Opinione troppo alta** | Scarta il 77% dei bersagli | 876–940 mila esclusioni contro 2.452–3.311 bersagli ammessi | Sistematica | Primo filtro delle guerre | Probabile: le componenti dell'opinione non sono registrate | Fase 2, diplomazia |
| **Sovrano morto sul trono** (nuova) | Non rilevata | Trebisonda in 3 campagne su 6, fino a 270 anni | 3 su 6 complete, 1 su 35 archiviate | Corona congelata | Verificata nel codice (§16) | Correzione dedicata, da autorizzare |
| **Erede morto nella corona minore** (nuova) | Non rilevata | 12 su 35 salvataggi archiviati | Ricorrente nelle unioni | Solo dati vecchi | Verificata (§16) | Correzione dedicata, da autorizzare |
| **Trappola dei micro-Stati** (nuova) | Non rilevata | Kazan nel seed 7 a 300 mesi: 26 bancarotte | 1 su 6 | Un solo Stato | Probabile: spese fisse oltre le entrate di una provincia | Fase 2, economia |
| **Guerra civile moscovita statica** | POL-CIV aperta | Aperta per tutto il periodo; Mosca 0 guerre | 6 su 6 | Mosca inattiva | Verificata: nessuna regola chiude il legame dello scenario | Scenario |
| **Controllo di fatto** | A5 | 30–39 mila investimenti falliti per corsa | 6 su 6 | Delhi, Ungheria e Yuan sprecano il turno di investimento | Verificata (A5) | Scenario e IA economica |
| **Dati storici e sovrani** | 170 corti su 300 con un capo documentato | 122 corti senza sovrano nel 1821 | Permanente | — | Dati dello scenario | Fase dei dati storici |
| **Limiti del modello** | — | Demografia e scorte fisiche non simulate; nessuna infrastruttura acquistabile; mercati regionali da sviluppare; sistema navale incompleto; movimenti del tesoro fuori dal registro non dettagliati | Permanenti | — | Non simulati, non inventati | Fasi dedicate |
| **Laboratorio: guerre dopo una ripresa** | — | `wars.jsonl` non byte-identico dopo `--resume` | Solo con ripresa | Nessuno sul mondo | Verificata: statistiche diagnostiche non salvate | Laboratorio |

## 20. Raccomandazione sull'orizzonte

**Che cosa dicono i dati sul periodo completo:**
- **Continuità dello sviluppo:** 300 mesi alza il livello di un punto, poi si ferma come 240. La differenza non cresce dopo il 1559.
- **Sostenibilità:** entrambe sostenibili. L'unica crisi (Kazan, seed 7, 300 mesi) dipende dall'esito territoriale del seed.
- **Eserciti:** +16–21% a 300 mesi, stabili dopo il 1544, senza spesa sproporzionata (14,4–16,6% delle entrate).
- **Effetti geopolitici:** guerre +3–30%, cambi di proprietario 0 – +13. Differenze tra seed più grandi di quelle tra orizzonti.
- **Grandi potenze:** inattive in entrambe.
- **Crisi di lungo periodo:** nessuna attribuibile all'orizzonte.

**Interpretazione:**
- La raccomandazione della fase 1.7 resta valida solo nel senso di allora: 300 mesi è un compromesso sicuro per uno sviluppo più alto e uniforme.
- Sul periodo completo non porta benefici continui: è un salto di livello una tantum.
- Non risolve né A né B.

**Raccomandazione:**
- **Mantenere 240 mesi** come default del gioco e come orizzonte della baseline ufficiale: è comparabile con tutte le corse archiviate.
- **Tenere 300 mesi come configurazione sperimentale** documentata.
- Valutarne l'adozione solo insieme alle modifiche della fase 2 sul prezzo dello sviluppo o sugli impieghi del denaro.

La decisione spetta al responsabile del progetto: il default non è stato cambiato.

## 21. Verdetto finale sulla macrofase 1

**Fase 1 completata con riserve (verdetto B).**

**Criteri soddisfatti:**
- **Campagne complete:** il motore ne simula sei senza errori tecnici.
- **Coerenza:** campagne tecnicamente coerenti, con 0 violazioni degli invarianti e salvataggi verificati.
- **Riproducibilità:** il laboratorio è riproducibile per corse, report, telemetria, ripresa e salvataggi (§15, §16).
- **Verificabilità:** i dati sono verificabili; ogni numero di questo rapporto ha una fonte nei file elencati.
- **Diagnosi:** il catalogo delle anomalie e delle cause riconosce le criticità per tutti i 378 anni, e i limiti sono espliciti (§19).
- **Prestazioni:** circa un'ora per campagna, meno di 400 MB di memoria.
- **Baseline:** esiste una baseline ufficiale (§22).

**Riserve.** Nessuna è bloccante, ma vanno affrontate nelle fasi successive.

1. **Due difetti di simulazione nelle successioni**, con causa verificata ma non corretti per la regola di questa fase:
   - un sovrano morto resta sul trono (3 campagne su 6);
   - un erede morto resta nella corona minore (12 salvataggi archiviati su 35).
2. **Il registratore delle guerre non è byte-identico dopo una ripresa.**
3. **Le criticità di gameplay A, B, C, D ed E1 persistono per tutto il periodo.** Dopo il 1544 il mondo è quasi stazionario: è il limite principale del modello per la fase 2.
4. **La macchina si sospende quando nessuno la usa.** Le campagne lunghe vanno eseguite con la protezione dalla sospensione usata in questa fase.

**Perché non è il verdetto C:** non ci sono errori di determinismo, corruzioni dei salvataggi o instabilità del laboratorio.

## 22. Baseline ufficiale per la fase 2

| Voce | Valore |
|---|---|
| Commit di riferimento | `68796ca` (main), con le modifiche non committate elencate da `git status` al §23 |
| Binario | `tools/simulation_lab/bin/aeternum_sim_1_8.exe`, sha256 `84c2ed22f1885279c31091d9ac6d498d79de7f1fc596a0b5386a1ed2761c5a51` |
| Sorgenti | `c30164f540b1fbb30de12f94a323eb506deb94176825ec584488d96fa08d7d60` |
| Regole | `8a3d5ac9987e61c945515b85dc41224c8f129eb32dfc70bc6ac350cbab0be7eb` |
| Scenario | `world_1444`, `8fdab09a71b63c155d6f99e5495a5f7065f65cf4cb4d5db36098b730d4bbc228` |
| Geografia | `37a99bfafcf8923d3790b67750e941257e63718455690d729bab6c0941fd3db6` |
| Save format | 26 |
| Configurazione economica | baseline |
| Orizzonte ufficiale | 240 mesi, chiave `a298041ae2a8…` |
| Orizzonte sperimentale | 300 mesi, chiave `e8cd88c92e67…` |
| Seed validati | 1444, 7, 125 |
| Campagne complete archiviate | `tools/simulation_lab/runs/f19_{240,300}_{1444,7,125}`, con i checksum del §6 |
| Report | `tools/simulation_lab/reports/f19_*`, e i confronti `horizon_full_1444_1821_three_seeds`, `anomalies_full_{240,300}`, `decisions_full_{240,300}` |
| Test | CI e Release 1.300 superati, 1 saltato (GRIB); JS: horizon 6, telemetry 18, anomaly 43, report 22, validation 12, save_check 5 |
| Anomalie aperte | §19 |
| Reportistica | `report.js` (con `report14.js`), `anomaly.js` e `configs/anomaly_catalog.json` (63 regole), `horizon.js`, `save_check.js` |
| Telemetria | `--telemetry` (`aeternum-ai-telemetry/1`), `telemetry.js`, `configs/root_cause_catalog.json` |
| Protocollo | `tools/simulation_lab/configs/phase_1_9.json`, con `run_campaign.js` |
| Limiti del modello | §19 |

**Come confrontare una modifica della fase 2:**
1. Eseguire lo stesso protocollo con il nuovo binario.
2. Confrontare con `horizon.js compare`, oppure `report.js compare`, insieme alle corse `f19_*`.
3. Leggere il primo secolo byte per byte: deve cambiare solo ciò che la modifica tocca.

Nessun commit è stato creato per fissare la baseline. I binari storici e le corse archiviate sono intatti.

## 23. Stato Git finale

| Voce | Valore |
|---|---|
| Commit, branch | `68796ca`, main, invariati |
| Voci di `git status` | 261: 84 modificate, 177 non tracciate, 0 in stage. Uguale all'inizio: tutti i file toccati stanno in cartelle già non tracciate (`tools/simulation_lab/`, `docs/reports/simulation_lab/`) |
| File C++ | Nessuno modificato |
| Commit, push | Nessuno |

**File della fase.**

Creati:
- `tools/simulation_lab/jsonl.js`;
- `tools/simulation_lab/save_check.js`;
- `tools/simulation_lab/test_save_check.js`;
- `tools/simulation_lab/configs/phase_1_9.json`;
- questo rapporto.

Modificati:
- `tools/simulation_lab/report.js`, `anomaly.js`, `telemetry.js`, `report14.js`: lettore a blocchi;
- `anomaly.js`: anche controlli di `TEC-SAVE`;
- `tools/simulation_lab/configs/anomaly_catalog.json`: descrizione di `TEC-SAVE`;
- `tools/simulation_lab/horizon.js`;
- `tools/simulation_lab/test_horizon.js`;
- `tools/simulation_lab/run_campaign.js`;
- `tools/simulation_lab/README.md`;
- `tools/simulation_lab/runs/campaign.jsonl`: solo righe aggiunte.

Corse prodotte:
- campagne `runs/f19_*`;
- verifiche `runs/p19_300_1444_tele`, `p19_300_1444_notele`, `p19_300_7_split`, `p19_300_7_continuous`, `p19_resume_1794`.

Report prodotti:
- `reports/f19_*`;
- `reports/comparisons/horizon_full_1444_1821_three_seeds`;
- `reports/comparisons/anomalies_full_240`, `anomalies_full_300`;
- `reports/comparisons/decisions_full_240`, `decisions_full_300`.
