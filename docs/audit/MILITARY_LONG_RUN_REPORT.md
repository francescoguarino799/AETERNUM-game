# AETERNUM — Collaudo militare sul lungo periodo (P1.2, completato in P1.2.2, 30 ottobre 2026)

Verifica di stabilità, determinismo e bilanciamento del sistema militare di P1.1 (eserciti iniziali,
assedi delle capitali, occupazioni, rifornimenti, logoramento) su 10, 50 e 100 anni, con il
simulatore esistente (`aeternum_sim run`).

**Come leggere:**
- importi in ducati di conto (d.c.);
- «osservato» = letto dai report o dai salvataggi;
- «dedotto» = ricavato dal codice o dai dati, non misurato direttamente.

**Due serie di misure, da non confondere:**

| Serie | Codice | Dove |
|---|---|---|
| **Prima di P1.2.1** | P1.1 + osservatore `--military-report` | `artifacts/military-p1.2/runs/` (finali), `runs/first_pass/` (primo passaggio 10/50 anni, osservatore senza la ripartizione per luogo), `baseline/` (1–2 anni) |
| **Dopo P1.2.1** | correzione delle occupazioni dopo la pace (formato 18) | `artifacts/military-p1.2/post-p1.2.1/`; verifiche brevi di P1.2.1 in `artifacts/military-p1.2.1/` |

Riepiloghi numerici, prodotti da `artifacts/military-p1.2/tools/analyze.js`:
`artifacts/military-p1.2/summary_pre_p1.2.1.json` e `summary_post_p1.2.1.json`.

---

## 1. Configurazione e versione del codice

- **Repository:** `HEAD` = `68796ca`, con modifiche non committate (41 file tracciati modificati, 11 file nuovi in `src/` e `tests/`). Nessun commit è stato creato in queste fasi.
- **Impronta dell'albero dopo P1.2.1:** `a971b197d28cd644`. È lo SHA-256 troncato di `git diff` più i file nuovi di `src/`, `tests/` e `data/`, calcolato prima delle esecuzioni finali.
- **Serie «prima di P1.2.1»:** stesso albero senza le modifiche di P1.2.1 (`make_peace`, `occupy`, `taken_from`, formato 18, invarianti). Per quella serie l'impronta non era stata registrata.
- **Scenario e regole:** scenario `world_1444`; regole in `data/rules/*.json`, invariate in tutte le misure (nessuna modifica al bilanciamento).
- **Build:** `build/release`; simulatore `build/release/bin/aeternum_sim.exe`.
- **Comandi.** Ogni esecuzione lunga:
  ```
  aeternum_sim run --seed S --until Y-01-01 --check --report yH_sS_money.json --military-report yH_sS_mil.json
  ```
  Roundtrip a lungo termine:
  ```
  aeternum_sim run --seed S --until 1544-01-01 --check --military-report … --roundtrip-at 18263 rt50_y100_sS_save.json
  ```
  Il giorno 18263 è il 1494-01-01, cioè dopo 50 anni.
- **Strumento nuovo:** l'osservatore `--military-report` (`src/sim/military_report.*`), documentato in [docs/simulation.md](../simulation.md#rapporto-militare-p12). Osserva soltanto, e il checksum non cambia (§8).

## 2. Simulazioni eseguite

Tutte le simulazioni sono state completate. Nessuna prevista è rimasta da fare.

### 2.1 Prima di P1.2.1

| Esecuzione | Seed | Anni | Checksum finale | Mesi controllati | Violazioni | Conti riconciliati | ms/giorno* |
|---|---|---|---|---|---|---|---|
| y10 | 1444 | 10 | `8e2ff087eb4503a7` | 120 | 0 | sì | 16,9 |
| y10 | 7 | 10 | `362f0d48b5565da0` | 120 | 0 | sì | 17,5 |
| y50 | 1444 | 50 | `b193f5d96402041a` | 600 | 0 | sì | 31,2 |
| y50 | 7 | 50 | `85c68057d67169a7` | 600 | 0 | sì | 31,2 |
| y100 | 1444 | 100 | `1a3a599397453a6a` | 1200 | 0 | sì | 34,5 |
| y100 | 7 | 100 | `aeaba58d33d46416` | 1200 | 0 | sì | 34,6 |
| rt50_y100 (roundtrip a 50 anni) | 1444 | 100 | `1a3a599397453a6a` | 1200 | 0 | — | 34,3 |
| rt50_y100 | 7 | 100 | `aeaba58d33d46416` | 1200 | 0 | — | 34,4 |
| first_pass y50 + rt25 (roundtrip a 25 anni) | 1444 / 7 | 50 | `b193f5d9…` / `85c68057…` | 600 | 0 | sì / — | 21 |

### 2.2 Dopo P1.2.1

| Esecuzione | Seed | Anni | Checksum finale | Mesi controllati | Violazioni | Conti riconciliati | ms/giorno* |
|---|---|---|---|---|---|---|---|
| y10 | 1444 | 10 | `33b2cbd094312b6a` | 120 | 0 | sì | 17,9 |
| y10 | 7 | 10 | `64c80151039298bd` | 120 | 0 | sì | 18,5 |
| y50 | 1444 | 50 | `00e3c35e696d7329` | 600 | 0 | sì | 31,6 |
| y50 | 7 | 50 | `c15a8fb23721762a` | 600 | 0 | sì | 31,4 |
| y100 | 1444 | 100 | `408b521210b53887` | 1200 | 0 | sì | 30,4 |
| y100 | 7 | 100 | `a309e8e2dfe37312` | 1200 | 0 | sì | 30,1 |
| rt50_y100 | 1444 | 100 | `408b521210b53887` | 1200 | 0 | — | 30,3 |
| rt50_y100 | 7 | 100 | `a309e8e2dfe37312` | 1200 | 0 | — | 30,1 |

\* Fino a otto esecuzioni in parallelo, con `--check`, `--report` e `--military-report`: i tempi non
sono confrontabili con quelli di un'esecuzione singola (§8.3).

### 2.3 Determinismo e ripresa (osservato)

- **Stesso seed, stesso checksum, in processi distinti e con opzioni diverse:**
  - prima di P1.2.1: 10 e 50 anni del primo passaggio e delle esecuzioni finali;
  - dopo P1.2.1: 10 anni semplici, 10 e 50 anni con `--check` e rapporto militare (`artifacts/military-p1.2.1/`), 10 e 50 anni con anche il rapporto sul denaro (`post-p1.2.1/`).
- **Roundtrip a 50 anni.** Il checksum al salvataggio coincide con il finale della prova da 50 anni, e il checksum finale a 100 anni con quello della prova continua. Vale per tutti e due i seed, prima e dopo P1.2.1. Ad esempio, dopo P1.2.1 con seed 1444: `00e3c35e…` al salvataggio, `408b5212…` alla fine.
- **Roundtrip a 25 anni** (50 anni totali): identico, prima e dopo P1.2.1.
- **Metriche dopo la ripresa.** I totali del rapporto militare e i checksum di ogni 1° gennaio sono identici con e senza roundtrip: verificato su 2 anni e su 100 anni (roundtrip a 50 anni), seed 1444 e 7, prima e dopo P1.2.1.
- **Esito.** Nessuna divergenza tra salvataggio, caricamento e simulazione continua, e nessuna anomalia dopo il caricamento.

## 3. Metriche militari ed economiche (dopo P1.2.1)

Valori cumulati dall'inizio della campagna. Tra parentesi, gli stessi orizzonti prima di P1.2.1.

### 3.1 Eserciti e reggimenti

| Seed 1444 | 10 anni | 50 anni | 100 anni |
|---|---|---|---|
| Eserciti / reggimenti / uomini all'inizio | 76 / 129 / 129.000 | | |
| Eserciti / reggimenti / uomini alla fine | 83 / 207 / 174.097 | 87 / 290 / 205.862 | 86 / 297 / 175.458 |
| Uomini persi in battaglia | 18.025 | 64.049 (53.418) | 108.680 (69.496) |
| Uomini persi per logoramento | 86.871 | 289.512 (283.435) | 514.753 (450.431) |
| Rinforzi | 51.794 | 144.769 | 252.476 |
| Reclute (reggimenti nuovi) | 122.712 | 384.508 | 664.980 |
| Uomini congedati (eserciti sciolti) | 24.513 | 98.854 | 247.565 |
| Eserciti distrutti in battaglia / dal logoramento | 5 / 0 | 18 / 0 | 36 / 0 |
| Stati rimasti almeno una volta senza reggimenti / volte in tutto | 5 / 6 | 18 / 29 | 21 / 48 |

| Seed 7 | 10 anni | 50 anni | 100 anni |
|---|---|---|---|
| Eserciti / reggimenti / uomini alla fine | 86 / 217 / 163.503 | 91 / 322 / 205.699 | 91 / 328 / 206.716 |
| Uomini persi in battaglia | 38.912 | 140.722 | 170.769 (155.525) |
| Uomini persi per logoramento | 133.352 | 542.923 | 760.580 (894.704) |
| Eserciti distrutti in battaglia / dal logoramento | 9 / 0 | 34 / 0 | 47 / 0 |
| Stati rimasti almeno una volta senza reggimenti / volte in tutto | 11 / 11 | 23 / 52 | 25 / 71 |

- **Nessun esercito senza proprietario, provincia valida o reggimenti.** Lo controllano sia gli invarianti, ogni mese, sia l'osservatore, ogni giorno: 0 casi.
- **Nessun esercito distrutto solo dal logoramento** (§5.1, D2).
- **Stati che perdono più volte l'ultimo reggimento:** Mamelucchi (MUS) 10 volte con seed 1444 e 14 con seed 7; poi OTT, TIU, CHA, DAI, TRB, GRA, QAR, EMI, ZAY, da 3 a 5 volte ciascuno.

### 3.2 Assedi e occupazioni

| | 1444, 10 anni | 1444, 50 | 1444, 100 | 7, 100 |
|---|---|---|---|---|
| Assedi iniziati / presi / tolti / finiti con la pace | 11 / 5 / 5 / 0 | 37 / 19 / 17 / 1 | 63 / 29 / 33 / 1 | 129 / 48 / 79 / 2 |
| di cui assedi del **proprietario** alla propria capitale | 5 | 15 | 23 | 56 |
| Durata degli assedi presi (mediana / min–max, giorni) | 101 / 85–115 | 101 | 99 / 74–130 | 105 / 1–178 |
| Durata degli assedi tolti (mediana) | 29 | | 28 | 28 |
| Giorni senza avanzamento (di cui con assedianti sotto la guarnigione) | 133 (132) | 439 (438) | 781 (780) | 2.119 (2.117) |
| Capitali prese / liberate con le armi / con la pace | 4 / 1 / 3 | 17 / 2 / 14 | 25 / 4 / 21 | 42 / 5 / 36 |
| Province aperte occupate | 191 | 478 | 850 | 1.415 |

- **Assedi fermi.** Non sono anomali: quasi tutti i giorni senza avanzamento hanno meno assedianti della guarnigione, come vuole la regola. Restano fuori da questa spiegazione 1–2 giorni per esecuzione.
- **Capitali.** Quasi tutte tornano con la pace bianca, che arriva al più tardi dopo 48 mesi di guerra (`diplomacy.json`, `exhaustion_months`).
- **Nessuna capitale resta occupata in stato incoerente.** A fine partita restano 0–1 capitali occupate, sempre durante una guerra in corso.

### 3.3 Rifornimenti e logoramento (100 anni)

| | Seed 1444 | Seed 7 |
|---|---|---|
| Mesi-esercito totali / in carenza | 103.759 / 13.165 (12,7 %) | 107.998 / 16.414 (15,2 %) |
| Fasce di rifornimento (mesi-esercito): 1000 / 750–999 / 500–749 / 250–499 / 0–249 | 90.594 / 5.515 / 1.877 / 639 / 5.134 | 91.584 / 6.081 / 3.622 / 1.132 / 5.579 |
| Carenza per luogo: proprio / alleato / nemico / **altro** | 18 / 0 / 1.687 / **11.460** | 32 / 1 / 2.806 / **13.575** |
| Logoramento per luogo, uomini: proprio / nemico / altro | 5.775 / 361.485 / 147.493 | 7.004 / 531.643 / 221.933 |
| Mesi in terra nemica, di cui con rifornimenti pieni | 1.751, di cui 64 | 2.946, di cui 140 |
| Carenza consecutiva più lunga (mesi) | 1.162 | 931 |

**Verifiche della formula** (prima e dopo P1.2.1, ogni orizzonte, entrambi i seed):
- 0 perdite diverse da `floor(uomini × 5 % × mancanza)`;
- 0 perdite a rifornimenti pieni;
- 0 perdite fuori dalla chiusura del mese.

Il logoramento si applica una sola volta al mese, come configurato.

**Logoramento e combattimento.** Il logoramento uccide da 3,5 a 5 volte più uomini delle battaglie (100 anni: 514.753 contro 108.680 con seed 1444; 760.580 contro 170.769 con seed 7). Circa il 70 % viene dalla terra nemica e il 30 % da «altro», cioè dagli eserciti bloccati (§5.1, D1).

### 3.4 Economia e sostenibilità

Mondo, anno che termina all'orizzonte; prima della freccia la stessa misura **prima di P1.1**
(P0.3.5, `artifacts/economy-rebalancing/robustness/y100_s*.json`, senza eserciti iniziali, rifornimenti e assedi).

| Seed 1444 | 1 anno | 10 anni | 50 anni | 100 anni |
|---|---|---|---|---|
| Mantenimento militare (d.c./anno) | 466 → 1.061 | 1.352 → 1.395 | 2.101 → 1.968 | 2.143 → 2.023 |
| Quota militare delle spese | 10,8 % → 21,3 % | 22,0 % → 23,1 % | 26,2 % → 25,1 % | 26,5 % → 25,5 % |
| Saldo del mondo (d.c./anno) | 4.528 → 3.943 | 4.539 → 4.475 | 3.370 → 3.522 | 3.341 → 3.513 |
| Tesori (d.c.) | 6.600 → 6.693 | 26.076 → 25.651 | 154.784 → 158.237 | 330.887 → 340.026 |
| Riserve: anni di entrate (mediana per Stato) | 0,96 → 0,95 | 2,95 → 2,91 | 19,6 → 19,5 | 39,1 → 38,5 |
| Tesori negativi / bancarotte / debiti | 0 / 0 / 0 → 0 / 0 / 0 | idem | idem | idem |

| Seed 7 | 1 anno | 10 anni | 50 anni | 100 anni |
|---|---|---|---|---|
| Mantenimento militare (d.c./anno) | 460 → 1.076 | 1.426 → 1.560 | 2.056 → 2.194 | 2.119 → 2.228 |
| Quota militare delle spese | 10,6 % → 22,2 % | 23,3 % → 25,6 % | 25,7 % → 27,7 % | 26,2 % → 27,1 % |
| Saldo del mondo (d.c./anno) | 4.538 → 3.895 | 4.417 → 4.192 | 3.456 → 3.360 | 3.356 → 3.399 |
| Tesori negativi / bancarotte | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |

**Forza rispetto alla dimensione** (100 anni, dopo P1.2.1):

| Classe (province) | Stati | Senza esercito | Reggimenti per Stato | Reggimenti ogni 100 di sviluppo | Quota del limite | Spesa militare / entrate |
|---|---|---|---|---|---|---|
| 1 | 96 | 96 | 0 | 0 | 0 | 0 |
| 2–5 | 93 | 81–82 | 0,12–0,13 | 0,7–0,8 | 9–10 % | 4,5–4,7 % |
| 6–20 | 51 | 2–3 | 1,6 | 3,1–3,2 | 33–34 % | 16,5–16,6 % |
| 21+ | 19 | 0 | 10,7–12,4 | 5,0–5,8 | 51–59 % | 24,8–27,4 % |

**Andamento nel tempo (seed 1444):**
- mantenimento: 1.060 d.c. nel 1444, 1.426 nel 1448, 1.704 nel 1468, 1.966 nel 1493, 2.130 nel 1518, 2.022 nel 1543;
- uomini: tra 175.000 e 206.000 per tutto il secolo.

## 4. Confronto tra i seed 1444 e 7

- **Stessa struttura:** stessi rapporti tra le cause di perdita, stessa distribuzione degli assedi (presi in circa 100 giorni), stesse classi di forza, stessa economia (differenze di 1–3 punti nella quota militare).
- **Il seed 7 è più bellicoso:**

  | Seed 7 contro seed 1444, 100 anni | Seed 7 | Seed 1444 |
  |---|---|---|
  | Battaglie concluse | 835 | 522 |
  | Assedi iniziati | 129 | 63 |
  | Logoramento (uomini) | 760.580 | 514.753 |

  Anche le guerre iniziate in partita sono di più: 116 contro 92 a 100 anni, 76 contro 47 a 50 anni.
- **Nessuna anomalia tecnica distingue i due seed.** I contatori di ciò che non deve accadere sono a 0 in entrambi dopo P1.2.1.

## 5. Problemi

Classificazione: **difetto tecnico dimostrato**, **probabile problema di bilanciamento**, **scelta di design da valutare**, **non verificato**.

### 5.1 Difetti tecnici dimostrati, ancora aperti

**D1 — Eserciti bloccati all'estero dopo la pace (il più grave).** *Corretto in P1.2.3* con il rientro forzato ([military.md](../military.md), «Rientro dopo la pace»). Nei salvataggi a 50 anni gli eserciti bloccati passano da 10 a 0 (seed 1444) e da 11 a 0 (seed 7). Misure in `artifacts/military-p1.2.3/`. Qui sotto, la situazione misurata prima della correzione. *Osservato* nei salvataggi a 50 anni:

| Salvataggio | Eserciti bloccati | Reggimenti | Uomini | Mantenimento |
|---|---|---|---|---|
| prima di P1.2.1, seed 1444 | 7 | 75 su 279 (26,9 %) | 3.480 (1,7 %) | 38,2 su 142,3 d.c./mese (26,8 %) |
| prima di P1.2.1, seed 7 | 16 | 131 su 315 (41,6 %) | 12.403 (6,9 %) | 66,9 su 160,3 (41,7 %) |
| dopo P1.2.1, seed 1444 | 10 | 83 su 290 (28,6 %) | 9.518 (4,6 %) | 42,2 su 147,8 (28,6 %) |
| dopo P1.2.1, seed 7 | 11 | 118 su 322 (36,6 %) | 8.168 (4,0 %) | 60,4 su 163,8 (36,9 %) |

Questi eserciti si trovano in province tenute da Stati con cui il proprietario non è più in guerra. Sono fermi e senza ordini, con rifornimenti tra 100 e 950 ‰. Esempi dalla serie prima di P1.2.1, seed 1444 (lo stesso schema c'è dopo):
- l'esercito 72 dell'Ungheria resta nella `bgr_kardzhali` ottomana dal 1447: 60 mesi di carenza nel 1452;
- l'esercito 14 della Castiglia resta in Marocco dal 1454.

La carenza consecutiva più lunga arriva a 931–1.162 mesi.

- **Causa dedotta dal codice:**
  - in pace l'IA ordina il rientro (`ai.cpp`, «in peace, armies abroad come home»);
  - `order_move` cerca il percorso solo attraverso province che l'esercito può attraversare (`passable_for`), cioè proprie, alleate o nemiche;
  - finita la guerra, le province dell'ex nemico non sono più attraversabili, l'ordine fallisce in silenzio (`record = false`) e si ripete ogni mese.
- **Perché non muoiono:** il logoramento arrotonda per difetto, quindi sotto i 20 uomini per reggimento la perdita mensile è 0.
- **Effetti:**
  - pagano il mantenimento pieno, che è per reggimento e non per uomo;
  - occupano il limite di reggimenti, quindi l'IA recluta meno a casa;
  - non ricevono rinforzi, possibili solo in provincia propria.
- **Gravità:** alta. Pesa per circa un terzo della spesa militare mondiale e per circa il 30 % del logoramento.
- **Riproducibilità:** completa, entrambi i seed, prima e dopo P1.2.1.
- **Intervento:** fase militare successiva (P1.3), correggendo il rientro dopo la pace (la regola va scelta: accesso di rientro, rimpatrio, scioglimento). Non corretto qui per mandato.

**D2 — La liberazione di una capitale è ancora un assedio.** *Corretto in P1.2.4* ([military.md](../military.md), «Liberazione»): a 100 anni gli assedi del proprietario alla propria capitale passano da 24 a 0 (seed 1444) e da 79 a 0 (seed 7). Misure in `artifacts/military-p1.2.4/`. Situazione prima della correzione: in `occupy()`, `occupation = holder != a.owner && at_war(...)` vale anche per il proprietario che rientra nella propria capitale. Così `siege = occupation && fortified` è vero, e serve avere almeno tanti uomini quanto la guarnigione.
- **Prova nel registro:** «tur_karaman assediata da Beilicato di Karaman» il 1444-07-05, ferma allo 0 % e poi tolta; Edirne deve essere assediata dall'Impero ottomano stesso.
- **Peso:** tra un terzo e la metà degli assedi (dopo P1.2.1: 23 su 63 e 56 su 129 a 100 anni).
- **Contraddice la regola scritta** in `docs/military.md`.
- **Gravità:** media.
- **Riproducibilità:** completa.
- **Intervento:** P1.3, con una correzione di una riga (`occupation` escluso il proprietario), da accompagnare con un test.

### 5.2 Difetti dimostrati e corretti in P1.2.1

| Contatore | 50 anni, prima di P1.2.1 | 50 anni, dopo P1.2.1 | 100 anni, prima (1444 / 7) | 100 anni, dopo |
|---|---|---|---|---|
| Occupazioni incoerenti (giorni) | 12 / 22 | 0 / 0 | 22 / 43 | 0 / 0 |
| Assedi senza assedianti | 1 / 2 | 0 / 0 | 1 / 2 | 0 / 0 |
| Controlli di terzi senza guerra aperti a fine partita | 3 / 1 | 0 / 0 | 3 / 2 | 0 / 0 |
| Durata massima di un controllo di terzi (giorni) | 4.839 / 9.724 | 1.385 | 4.839 / 9.724 | 1.385 |

- **Liberazioni attive dopo la pace:** 0 dopo P1.2.1. Era l'origine delle «occupazioni incoerenti» e degli «assedi senza assedianti», che duravano un giorno.
- **Controlli di terzi dopo P1.2.1:** il contatore `incoherent_controller` non arriva a 0, perché conta anche i controlli legittimi presi al nemico durante una guerra ancora in corso. Durano al più 1.385 giorni, meno di una guerra (al massimo 1.461), e a fine partita non ne resta nessuno. Gli invarianti, che conoscono `taken_from`, non segnalano nulla.

### 5.3 Problemi probabili di bilanciamento

- **B1 — Il logoramento domina le perdite** (3,5–5 volte le battaglie). *Diagnosticato in P1.2.6* ([MILITARY_LOGISTICS_AUDIT.md](MILITARY_LOGISTICS_AUDIT.md)): la causa è la sproporzione di scala tra la domanda di grano degli eserciti e la produzione delle province. Sono stati corretti due errori tecnici minori; le proposte di bilanciamento non sono state applicate. La carenza in terra nemica è quasi totale: solo 64–140 mesi pieni su 1.751–2.946 in terra nemica, e le fasce sotto i 250 ‰ dominano. La domanda di grano di un esercito supera quasi sempre ciò che una provincia può requisire. Va rivalutato dopo D1, che ne spiega circa il 30 %.
- **B2 — Assedi dell'IA con forze insufficienti.** *Affrontato in P1.2.5* ([military.md](../military.md), «IA: attacchi alle capitali»): a 100 anni le marce contro difensori più forti passano da 22 e 47 a 0, e la quota di assedi conclusi con la presa dal 71–75 % all'83–95 %. Misure in `artifacts/military-p1.2.5/`. Situazione prima: dopo P1.2.1 a 100 anni:
  - 48 marce su 84 (seed 1444) e 94 su 157 (seed 7) verso capitali nemiche partono con meno uomini della guarnigione;
  - l'IA filtra solo le capitali come bersaglio di occupazione, non quelle dove si trova un esercito nemico da attaccare;
  - 780–2.117 giorni di assedio passano fermi.
- **B3 — Eserciti inattivi in guerra.** Il 10 % degli eserciti resta fermo in guerra per più di 700–823 giorni di fila; il massimo è 2.761 giorni. Esempi: STA a Roma e nelle Marche, AYU ad Ayutthaya con 12.000 uomini. L'IA marcia solo entro `war_reach_days`.
- **B4 — Guerre lunghe senza attività.** La mediana della pausa più lunga di una guerra è 1.011 giorni (seed 1444); quasi tutte le guerre durano esattamente 48 mesi (mediana 1.461 giorni) e finiscono per esaurimento.
- **B5 — Stati che perdono ripetutamente l'esercito** (MUS 10–14 volte in 100 anni).

### 5.4 Scelte di design da valutare

- **S1 — Eserciti concentrati negli Stati grandi.** Gli Stati di una provincia non hanno mai un esercito (96 su 96), quelli da 2–5 province quasi mai (81–82 su 93). Effetto delle regole: `round(limite × 25 %)` e massimo 50 % del saldo per gli eserciti iniziali, obiettivo di pace dell'IA.
- **S2 — Gli eserciti iniziali pesano solo all'inizio.** Il primo anno il mantenimento raddoppia (da 466 a 1.061 d.c.) e il saldo cala del 13 %; dal decimo anno il divario è entro ±10 %, perché prima l'IA reclutava comunque fino al suo obiettivo.
- **S3 — Controlli dei dati dello scenario.** Restano finché una guerra della partita non li cambia (per esempio OIR sulle province YUA).
- **S4 — La pace bianca è l'unico esito delle guerre.** Le capitali prese tornano quasi sempre con la pace (21 su 25 e 36 su 42).

### 5.5 Problemi residui richiesti dal brief P1.2.2

| # | Problema | Tipo | Gravità | Riproducibilità | Fase possibile |
|---|---|---|---|---|---|
| 1 | La liberazione delle capitali richiede la guarnigione (D2) | difetto tecnico | media | completa: 23–56 assedi del proprietario in 100 anni | P1.3, correzione puntuale con test |
| 2 | Rifornimenti nel mese della pace: il primo del mese la pace (sistema mensile della diplomazia) restituisce la provincia dopo il calcolo dei rifornimenti, e l'esercito resta in carenza fino al mese dopo | difetto minore (ordine dei sistemi) | bassa: 18–33 mesi-esercito in 100 anni, pochi uomini | completa (`short_in_friendly_land`) | P1.3 o fase logistica: ricalcolo dopo la pace, o pace prima dei rifornimenti |
| 3 | Modello logistico provinciale: i rifornimenti dipendono solo dalla provincia in cui sta l'esercito. Mancano linee, depositi e trasporti; l'esercito in terra nemica è quasi sempre affamato (B1); nessun rientro possibile dopo la pace (D1) | limite di modello | alta per le conseguenze (D1, B1) | completa | fase logistica dedicata, dopo D1 |
| 4 | Nessuna fortificazione oltre alle capitali: le altre province si prendono in 30 giorni, senza edifici né livelli di fortezza | scelta di design / limite | media | per costruzione | fase delle fortificazioni, con dati verificati |
| 5 | Nessuna pace con condizioni, guerra navale, riserve di uomini: la guerra finisce sempre in pace bianca entro 48 mesi; le perdite si ripianano solo con denaro (rinforzi e reclute) | limite di modello | media | per costruzione | fasi diplomatica, navale e demografica |

### 5.6 Non verificato

- **Prestazioni di un'esecuzione singola a 50 e 100 anni:** le prove lunghe sono girate in parallelo. Il rallentamento nel tempo non si può leggere dai millisecondi per anno registrati: il carico della macchina cambiava (§8.3).
- **Neutralità del rapporto militare oltre i 10 anni:** verificata su 1, 2 e 10 anni, non su 50 e 100. Su 50 e 100 anni le esecuzioni con e senza rapporto sul denaro coincidono, ma tutte avevano il rapporto militare.
- **Seed diversi da 1444 e 7**, scenari diversi da `world_1444`, partite con un giocatore umano.
- **Un caso trascurabile dell'osservatore** (seed 7, 1528-01-06): un reggimento di 7 uomini sparito senza causa attribuita. Con ogni probabilità è una battaglia di un giorno in una provincia appena raggiunta, che l'osservatore non vede per i reggimenti scomparsi. Vale 7 uomini su circa 1,5 milioni di movimenti.

## 6. Impatto del mantenimento degli eserciti sull'economia

- **La spesa militare è la prima voce dopo i costi fissi:** il 21–28 % delle spese del mondo a ogni orizzonte.
- **Effetto di P1.1, misurato contro P0.3.5:**
  - forte solo il primo anno: mantenimento +128–134 %, saldo −13/−14 %;
  - dal decimo anno entro ±10 %, in entrambi i sensi a seconda del seed.
- **Sostenibilità:** nessuno Stato ha mai avuto tesoro negativo, debito o bancarotta in nessuna esecuzione. I tesori crescono fino a 38–39 anni di entrate (mediana): è l'accumulo già noto da P0.3.3, non un effetto militare.
- **Costo degli eserciti bloccati (D1):** circa un terzo del mantenimento a 50 anni, cioè 42–60 d.c. al mese, per il 4–5 % degli uomini. Con D1 corretto la stessa spesa comprerebbe eserciti veri.
- **Forza e dimensione:** la spesa militare sale con la dimensione, dal 4,5 % delle entrate negli Stati da 2–5 province al 25–27 % in quelli da più di 21; anche i reggimenti per sviluppo crescono con la dimensione (§3.4).

## 7. Regressioni rispetto alla baseline

- **Nessuna regressione tecnica:**
  - invarianti a 0 violazioni in 1.200 mesi, prima e dopo P1.2.1;
  - checksum stabili in ogni ripetizione;
  - conti riconciliati in ogni report sul denaro;
  - nessuna anomalia dopo il caricamento.
- **Differenze volute:**
  - **P1.1 contro P0.3.5:** mantenimento del primo anno raddoppiato (§6).
  - **P1.2.1 contro prima:**
    - i checksum cambiano dal momento della prima pace che restituisce un controllo di terzi, perché `taken_from` entra nel checksum e le paci restituiscono di più;
    - a 10 anni con seed 1444 tutte le metriche militari ed economiche coincidono, tranne i contatori corretti;
    - le traiettorie divergono più avanti. Per esempio, seed 7 a 100 anni: logoramento da 894.704 a 760.580; seed 1444 a 100 anni: battaglie concluse da 359 a 522.
  - **Non si tratta di regressioni.** Lo stesso seed produce una storia diversa, ma con la stessa struttura e gli stessi ordini di grandezza (§3).

## 8. Test eseguiti, risultati e limitazioni

### 8.1 Suite automatiche (osservato)

| Momento | ci | release |
|---|---|---|
| Inizio di P1.2 | 656/656 | 656/656 |
| Dopo P1.2.1 (7 test nuovi in `tests/test_peace_occupations.cpp`) | 663/663 | 663/663 |
| Fine di P1.2.2 | 663/663 | 663/663 |

Log: `artifacts/military-p1.2/baseline/ctest_*.log`, `artifacts/military-p1.2.1/ctest_*.log`, `artifacts/military-p1.2/post-p1.2.1/ctest_*.log`.

### 8.2 Simulazioni

Le simulazioni del §2, tutte con `--check`. Rapporto sul denaro sulle prove continue, rapporto militare su tutte.

### 8.3 Costo dell'osservatore (osservato)

Misura seriale, una esecuzione alla volta: 2 anni, seed 1444, stesso checksum `95bfd5c752e3c605` in tutte le prove.

| Esecuzione | ms per giorno |
|---|---|
| senza opzioni | 3,0 |
| `--check` | 3,2 |
| `--military-report` | 4,2 |

### 8.4 Limitazioni

- l'osservatore deduce le cause confrontando due giorni consecutivi (dettagli in `docs/simulation.md`);
- le battaglie «iniziate» non contano quelle di un solo giorno: il numero affidabile è quello delle concluse;
- i millisecondi per anno sono falsati dal parallelismo.

## 9. Priorità consigliate per la fase successiva

1. **D1:** rientro degli eserciti dopo la pace. Pesa un terzo della spesa militare e circa il 30 % del logoramento, e falsa ogni misura di bilanciamento. Da correggere prima di qualsiasi taratura.
2. **D2:** liberazione delle capitali senza guarnigione (correzione puntuale con test).
3. **Ordine pace/rifornimenti** (residuo 2): basso costo, bassa gravità.
4. **Dopo D1, rimisurare B1–B3:**
   - logoramento in terra nemica: domanda di grano dell'esercito contro requisizione;
   - assedi con forze insufficienti dell'IA;
   - eserciti inattivi in guerra.

   Solo dopo, valutare la taratura di `supply` e `sieges`.
5. **Scelte di design** (S1, S4) e limiti di modello (residui 3–5): da decidere con le fasi logistica, diplomatica e delle fortificazioni.
