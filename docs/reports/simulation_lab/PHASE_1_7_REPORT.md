# Fase 1.7: l'orizzonte degli investimenti, esperimento controllato

## 1. Sintesi

Tre orizzonti di rientro (240, 300 e 360 mesi), gli stessi tre seed (1444, 7, 125), 100 anni ciascuno, lo stesso binario. Cambia solo l'orizzonte; nient'altro.

**Risultato principale.** Un orizzonte più lungo **sposta il tetto dello sviluppo, ma non toglie l'arresto**.

| | 240 mesi | 300 mesi | 360 mesi |
|---|---:|---:|---:|
| Livello dove si fermano le province | 5 | 6 | 7 |
| Sviluppo medio finale | 5,04–5,05 | 5,98–5,99 | 6,94–6,96 |
| Investimenti in un secolo | 2.477–2.502 | 4.095–4.128 | 5.747–5.786 |
| Primo arresto | 1476–1511 | 1515–1517, nel seed 7 non ancora al 1544 | 1519–1524, nel seed 7 non ancora al 1544 |
| Province ferme nell'ultimo decennio, su circa 1.717 | 1.713–1.715 | 1.708–1.717 | 1.710–1.716 |

Il tetto osservato è quello previsto dalla regola: il prezzo di un punto vale 144 × (1 + 0,5 × (livello − 3)) mesi di guadagno. Quindi l'ultimo punto comprato porta a 5, 6 o 7.

**La criticità B non migliora.**
- I mesi di entrate accumulati restano quasi uguali: mediana 454–476 a 240 mesi, 441–455 a 360.
- Il tesoro del mondo, in valore assoluto, **cresce**: da 337.615–348.082 a 416.194–424.954 d.c. Più sviluppo dà più entrate, e la spesa per lo sviluppo resta piccola (dal 2,7% al 6,6% delle entrate) rispetto a un avanzo di circa il 30%.

**La sostenibilità regge in tutte e tre le varianti:**
- nessun tesoro negativo e nessuna bancarotta;
- al massimo uno Stato in Economic Distress alla fine;
- debito trascurabile (34 d.c. in tutto il mondo nel caso peggiore);
- il 99% degli investimenti a 360 mesi si è già ripagato entro il 1544.

**Effetti geopolitici:**
- **Uomini in armi:** crescono con le entrate. Sullo stesso seed: +13–23% a 300 mesi e +32–44% a 360 (da 237–259 mila a 314–348 mila).
- **Guerre, cessioni, vassallaggi, Stati indipendenti:** non cambiano in modo sistematico; le differenze tra seed sono più grandi di quelle tra varianti.
- **Grandi potenze:** restano inattive negli stessi decenni.

**Raccomandazione (§18):** 300 mesi come compromesso, se l'obiettivo è uno sviluppo più alto e uniforme senza rischi economici. Non risolve né l'arresto né le tesorerie: per quelle serve un intervento sulla struttura (prezzo o impieghi del denaro), non sull'orizzonte. **Il default resta 240.**

## 2. Baseline iniziale

| Voce | Atteso dalla 1.6 | Verificato |
|---|---|---|
| Commit, branch | `68796ca`, main | `68796ca`, main |
| Git | 260 voci (83 M, 177 ??), niente in stage | 260 (83 M, 177 ??), 0 in stage |
| Save format | 26 | 26 |
| Identità dei tre seed, binario | `cc24e7119266`, `d2db1919…` | Presenti in `tele16_*` |
| Test JS | telemetry 18, anomaly 43, report 22, validation 12 | 18, 43, 22, 12 |
| CI e Release | 1287 superati, 1 saltato | Rieseguiti a fine fase (§15) |

**Riferimento dei dieci seed della 1.5:** invariato. Ufficiale `ten_seeds_1444_1544_strict`, secondario `ten_seeds_1444_1544` con `--allow-mixed`. Non usato in questo esperimento, che ha tre seed con identità omogenea.

## 3. Parametrizzazione sperimentale

**Codice letto:**
- `decide` e `payback_census` in `src/sim/ai.cpp`;
- `investment_cost`, `development_gain` e `can_invest` in `src/sim/economy.cpp`;
- `install_engine_systems` in `src/sim/engine.cpp`.

L'orizzonte è `AiEconomyPolicy::max_payback_months`. Prima della fase lo leggeva solo `install_economic_ai`, con la politica di default.

| Modifica | File |
|---|---|
| `EngineRules::investment_payback_months = 240`: l'orizzonte passato all'IA economica | `src/sim/engine.hpp`, `src/sim/engine.cpp` |
| `LabOptions::investment_payback_months = 240` e `--investment-payback-months 240\|300\|360` | `src/sim/lab.hpp`, `src/sim/lab.cpp` |
| Ogni altro valore è rifiutato (`kLabUsage`), da riga di comando e da API | `src/sim/lab.cpp` |
| Un orizzonte diverso da 240 entra nei `flags` della corsa: `investment_payback_months=300` | `src/sim/lab.cpp` |
| La telemetria dichiara l'orizzonte nell'intestazione (`configuration`) | `src/sim/decision_telemetry.*` |

**Non toccati:**
- il prezzo (`investment_cost`) e il guadagno (`development_gain`);
- l'ordine delle province e la frequenza;
- un investimento al mese e la riserva di 24 mesi;
- le altre soglie;
- diplomazia e guerra.

La decisione e il censimento leggono lo stesso `p.max_payback_months`.

**Tre identità distinte:**

| Identità | Che cosa | Valore |
|---|---|---|
| Motore | binario, sorgenti, regole, scenario, geografia | uno solo: binario `a782ec6a…` per tutte le dieci corse |
| Configurazione | `config_key`, che include i `flags` | 240: `7b94f3b266ab`; 300: `af5f75ab177b`; 360: `1f3914524d4e` |
| Corsa | `experiment_id` | una per corsa, con etichetta, seed e data |

**Registrati in `metadata.json` di ogni corsa:**
- `flags` (l'orizzonte);
- hash del binario, dei sorgenti, delle regole e dello scenario;
- seed, data iniziale e finale, durata.

**Nella telemetria:** l'intestazione riporta l'orizzonte.

**Il binario precedente non cambia:** `aeternum_sim_1_6.exe` resta com'era.

## 4. Il default resta 240

| Verifica | Esito |
|---|---|
| `AiEconomyPolicy{}`, `load_engine_rules()`, `LabOptions{}` | 240 (test `Phase17Horizon.TheGameAndTheLaboratoryDefaultTo240Months`) |
| Il gioco, `aeternum_sim run`, l'esportazione | Usano `install_engine_systems` con le regole caricate: 240. Nessuna loro opzione cambia il valore |
| 240 detto esplicitamente | Stessa chiave di configurazione del default (test) |
| 240 con il nuovo binario contro la 1.6 | **Identico** nei tre seed: stessi checksum, stessi 9 file, stessa telemetria a parte l'intestazione (§14) |

## 5. Disegno sperimentale

| Configurazione | Seed | Orizzonte | Periodo | Corsa |
|---|---|---:|---|---|
| A | 1444, 7, 125 | 240 | 1444–1544 | `h17_240_<seed>` |
| B | 1444, 7, 125 | 300 | 1444–1544 | `h17_300_<seed>` |
| C | 1444, 7, 125 | 360 | 1444–1544 | `h17_360_<seed>` |
| B, ripetuta | 1444 | 300 | 1444–1544 | `h17_300_1444_repeat` |

**Condizioni comuni:**
- dieci corse indipendenti dallo stesso scenario, tutte con `--telemetry`;
- nove con salvataggio finale, la ripetizione senza;
- nessuna ripresa, nessun checkpoint;
- eseguite insieme, ognuna nel proprio processo e nella propria cartella.

Il laboratorio garantisce che i risultati non dipendono dalla concorrenza: la ripetizione e il confronto con la 1.6 lo confermano (§14).

**Registro:** tutte le corse sono in `runs/campaign.jsonl`. Nessuna è fallita, nessuna è stata sostituita.

**Analisi:** `tools/simulation_lab/horizon.js compare`, che legge le corse attraverso `report.js`, `anomaly.js` e `telemetry.js`. Risultati in `reports/comparisons/horizon_240_300_360_three_seeds/`.

## 6. Risultati dei tre seed

Valori per seed, nell'ordine 240 / 300 / 360 mesi.

| Metrica | Seed 1444 | Seed 7 | Seed 125 |
|---|---|---|---|
| Investimenti totali | 2.479 / 4.102 / 5.786 | 2.502 / 4.128 / 5.777 | 2.477 / 4.095 / 5.747 |
| Province investite | 1.505 / 1.622 / 1.706 | 1.507 / 1.620 / 1.704 | 1.503 / 1.622 / 1.697 |
| Province mai investite | 212 / 95 / 11 | 210 / 97 / 13 | 214 / 95 / 20 |
| Province al livello 5 | 1.596 / 2 / 14 | 1.596 / 4 / 10 | 1.597 / 0 / 2 |
| Province sopra il livello 5 | 99 / 1.702 / 1.689 | 108 / 1.699 / 1.691 | 97 / 1.703 / 1.690 |
| Sviluppo medio finale | 5,04 / 5,98 / 6,96 | 5,05 / 5,99 / 6,96 | 5,04 / 5,98 / 6,94 |
| Spesa per sviluppo, d.c. | 29.962 / 60.690 / 100.087 | 30.291 / 61.129 / 99.784 | 30.019 / 60.587 / 99.501 |
| Tesoro del mondo finale, d.c. | 348.040 / 388.270 / 416.962 | 337.615 / 380.386 / 416.194 | 348.082 / 390.974 / 424.954 |
| Mesi di entrate, mediana | 470 / 467 / 446 | 476 / 475 / 455 | 454 / 448 / 441 |
| Quota delle entrate spesa | 69,6% / 70,9% / 72,6% | 70,4% / 71,3% / 72,4% | 69,3% / 70,5% / 71,8% |
| Stati in attivo, mediana degli anni | 99,6% / 99,6% / 99,6% | 99,6% / 99,2% / 99,6% | 99,8% / 99,6% / 99,6% |
| Stati in crisi alla fine (Distress o peggio) | 0 / 0 / 0 | 0 / 1 / 1 | 0 / 0 / 1 |
| Guerre dichiarate | 97 / 92 / 108 | 125 / 130 / 120 | 74 / 72 / 87 |
| Cambi di proprietario | 44 / 44 / 64 | 77 / 78 / 76 | 43 / 45 / 44 |
| Primo arresto | 1484 / 1517 / 1519 | 1511 / non entro il 1544 / non entro il 1544 | 1476 / 1515 / 1524 |
| Investimenti dal 1488 | 7 / 170 / 393 | 95 / 314 / 742 | 14 / 90 / 264 |

**Lettura:**
- **Sviluppo e investimenti:** dipendono quasi solo dall'orizzonte. Le differenze tra seed sono dell'1–2%.
- **Guerre e territorio:** dipendono soprattutto dal seed. Il seed 7 resta il più bellicoso (120–130 guerre) in tutte e tre le varianti.

## 7. Evoluzione dello sviluppo

**Sviluppo del mondo:**

| Anno | 1444: 240 / 300 / 360 | 7: 240 / 300 / 360 | 125: 240 / 300 / 360 |
|---:|---|---|---|
| 1444 | 10.361 | 10.361 | 10.361 |
| 1464 | 12.300 / 13.082 / 13.595 | 12.247 / 13.031 / 13.483 | 12.312 / 13.089 / 13.576 |
| 1484 | 12.826 / 14.238 / 15.584 | 12.713 / 14.090 / 15.221 | 12.818 / 14.319 / 15.670 |
| 1504 | 12.829 / 14.444 / 15.998 | 12.835 / 14.336 / 15.838 | 12.825 / 14.412 / 16.052 |
| 1524 | 12.833 / 14.461 / 16.125 | 12.853 / 14.453 / 16.093 | 12.834 / 14.435 / 16.104 |
| 1544 | 12.836 / 14.460 / 16.136 | 12.857 / 14.477 / 16.138 | 12.833 / 14.454 / 16.106 |

**Investimenti cumulati:**

| Anno | 1444: 240 / 300 / 360 | 7: 240 / 300 / 360 | 125: 240 / 300 / 360 |
|---:|---|---|---|
| 1454 | 964 / 1.025 / 1.061 | 918 / 978 / 1.010 | 900 / 956 / 995 |
| 1474 | 2.355 / 3.534 / 4.530 | 2.234 / 3.404 / 4.236 | 2.420 / 3.604 / 4.563 |
| 1494 | 2.473 / 4.057 / 5.546 | 2.446 / 3.905 / 5.243 | 2.463 / 4.035 / 5.628 |
| 1514 | 2.476 / 4.089 / 5.721 | 2.495 / 4.079 / 5.635 | 2.474 / 4.068 / 5.708 |
| 1544 | 2.479 / 4.102 / 5.786 | 2.502 / 4.128 / 5.777 | 2.477 / 4.095 / 5.747 |

Gli altri decenni (1454–1544, ogni dieci anni) sono in `decades.csv`, con:
- province investite nel decennio e cumulate;
- spesa cumulata;
- province ferme;
- province entro e oltre l'orizzonte nel censimento.

**Le verifiche richieste:**

| Domanda | Risposta |
|---|---|
| L'arresto avviene ancora intorno al 1488? | A 240 sì: primo arresto nel 1476–1511, come nelle fasi 1.2–1.6 |
| Quanto è ritardato a 300 e 360? | Di circa 30–40 anni: 1515–1517 e 1519–1524. Nel seed 7 non si osserva un arresto di 20 anni entro il 1544 né a 300 né a 360 |
| Gli investimenti proseguono fino al 1544? | **Rallentano fino a quasi fermarsi:** nell'ultimo decennio 0–12 investimenti a 300 mesi e 1–7 a 360. Ultimo investimento nel 1528–1544 a 300 e nel 1543 a 360 |
| Quali Stati ne beneficiano di più? | In valore assoluto quelli con più province: Ottomani +405 (300) e +801 (360), Timuridi, Sultanato mamelucco, Ayutthaya, Khmer, Hafsidi, Ungheria |
| Stati che accumulano senza investire? | Tutti accumulano: la quota investita sale solo dal 2,7% al 6,6% delle entrate (§9) |
| Crescita distribuita o concentrata? | **Distribuita:** guadagnano 224 Stati a 300 e 257 a 360. I primi dieci fanno il 36% del guadagno, quanto pesano nelle province |
| Le province raggiungono il massimo o si fermano per il costo? | Si fermano per il costo. Il massimo è 20 e nessuna lo raggiunge; il tetto è il livello in cui il prezzo supera l'orizzonte: 5, 6 o 7. A 360 il 97–98% delle province possedute è esattamente a 7 |

## 8. Distribuzione geografica

Sviluppo medio delle province per regione (prefisso del codice di provincia), 62 regioni con almeno 10 province, media dei tre seed (`regions.csv`).

| | Da 240 a 300 | Da 240 a 360 |
|---|---:|---:|
| Aumento tipico | +1,0 | +2,0 |
| Aumento minimo | Indonesia +0,57, Grecia +0,62 | Mongolia +0,80 |
| Aumento massimo | Lituania +1,07 | Lituania, Azerbaigian +2,13 |

Le regioni che crescono meno sono quelle con più province occupate o già sopra il tetto:
- la **Mongolia** ha province sotto il controllo di scenario degli Oirati;
- l'**India** ha il Punjab tenuto da Lodi.

Nessuna regione cresce in modo sproporzionato: l'eccesso di investimenti in una regione non si osserva.

## 9. Effetti sulle tesorerie

| Metrica, tre seed | 240 | 300 | 360 |
|---|---:|---:|---:|
| Tesoro del mondo finale, d.c. | 337.615–348.082 | 380.386–390.974 | 416.194–424.954 |
| Tesoro mediano, d.c. | 638–639 | 698–733 | 735–795 |
| Mesi di entrate, mediana | 454–476 | 448–475 | 441–455 |
| Mesi di entrate, media | 476–487 | 470–476 | 448–454 |
| Spesa per lo sviluppo / entrate del secolo | 2,6–2,7% | 4,6–4,7% | 6,6–6,7% |
| Quota delle entrate spesa | 69,3–70,4% | 70,5–71,3% | 71,8–72,6% |
| Spesa militare / entrate | 15,2–17,7% | 14,3–16,5% | 14,0–15,8% |
| Gini dei tesori alla fine | 0,594–0,604 | 0,597–0,606 | 0,596–0,601 |

| Domanda | Risposta |
|---|---|
| Il capitale finanzia gli investimenti? | Sì, ma ne usa poco: a 360 mesi la spesa di sviluppo del secolo è 22 volte il tesoro iniziale mediano, appena il 6,6% delle entrate |
| Quanto diminuisce l'accumulo? | **Non diminuisce.** In valore assoluto il tesoro del mondo cresce del 12–13% (300) e del 20–23% (360). In mesi di entrate (mediana) cala dello 0–1% a 300 e del 3–5% a 360 |
| Le entrate restano sopra le uscite? | Sì: il 99,2–99,8% degli Stati chiude in attivo |
| Stati con tesoro negativo? | Nessuno |
| Cambia la distribuzione della ricchezza? | No: il Gini resta tra 0,594 e 0,606 |
| I più ricchi investono di più in proporzione? | Investono di più in valore, perché hanno più province. La quota investita resta piccola per tutti |
| Eccesso di investimenti in qualche regione? | No (§8) |

**Perché la B non migliora:**
- lo sviluppo in più aumenta le entrate (tasse e produzione), e le uscite crescono meno;
- l'unico impiego del denaro resta l'investimento, che a un nuovo tetto si ferma di nuovo.

È la causa B1 della fase 1.6, confermata in un mondo diverso.

## 10. Stabilità economica

| Metrica | 240 | 300 | 360 |
|---|---:|---:|---:|
| Investimenti consentiti dalla regola (superato il test del rientro) | 2.477–2.502 eseguiti più i falliti per occupazione | lo stesso | lo stesso |
| Eseguiti con rientro oltre 240 mesi | 0 | 1.685–1.753 | 3.354–3.416 |
| Rientro massimo tra gli eseguiti, mesi | 239–240 | 298–300 | 360 |
| Già ripagati entro il 1544 | 2.475–2.498 | 4.081–4.099 | 5.646–5.720 |
| Non ancora ripagati entro il 1544 | 2–4 | 4–29 | 39–131 |
| Spesa di sviluppo / tesoro iniziale, mediana per Stato | 7,1–7,3 volte | 13,6 volte | 22,2–22,7 volte |
| Spesa di sviluppo / entrate, mediana per Stato | 2,6–2,8% | 4,4–4,5% | 6,1–6,4% |
| Stati scesi sotto 24 mesi di entrate dopo il 1454 | 8–12 | 13–20 | 25–31 |
| Debito finale nel mondo | 0 | 0 | 0–34 d.c. |
| Bancarotte | 0 | 0 | 0 |
| Stati in Economic Distress alla fine (catalogo 1.5) | 0 | 0–1 | 0–1 |

**Come leggere «ripagato»:** un investimento è ripagato quando il guadagno mensile al momento della decisione, moltiplicato per i mesi fino al 1544, supera il costo. È un'approssimazione: il guadagno può cambiare con tasse e stabilità.

Un investimento non ancora ripagato **non è un fallimento**: a 360 mesi uno fatto nel 1520 non può essersi ripagato entro il 1544.

**Lettura:**
- Più Stati scendono vicino alla riserva di 24 mesi, perché investono di più. Ma la regola stessa impedisce di investire sotto la riserva, e nessuno va in negativo.
- La crescita resta sostenibile in tutte e tre le varianti.

## 11. Effetti geopolitici

| Metrica, tre seed | 240 | 300 | 360 |
|---|---:|---:|---:|
| Guerre dichiarate | 74–125 | 72–130 | 87–120 |
| Guerre concluse | 87–140 | 87–143 | 102–134 |
| Durata mediana, giorni | 396–486 | 335–426 | 365–427 |
| Province cedute | 43–77 | 44–78 | 44–76 |
| Vassallaggi nuovi | 8–16 | 10–19 | 13–17 |
| Cambi di proprietario | 43–77 | 44–78 | 44–76 |
| Stati indipendenti alla fine | 182–187 | 180–186 | 181–183 |
| Quota di province del primo Stato | 6,6–7,7% | 6,6–8,0% | 6,6–7,7% |
| Uomini in armi alla fine | 237.175–259.000 | 268.000–296.341 | 313.892–348.000 |
| Spesa militare, d.c. | 169.097–202.444 | 185.248–218.852 | 207.476–237.860 |

**Confronto appaiato, stesso seed:**
- **Gli eserciti crescono sempre con l'orizzonte:** da 240.000 a 294.385 a 346.000 uomini nel seed 1444. È l'effetto delle entrate più alte: l'IA militare dimensiona l'esercito sul bilancio.
- **Guerre e territorio cambiano in modo diverso per seed**, senza una direzione comune:
  - seed 1444: 44 / 44 / 64 cambi di proprietario;
  - seed 7: 77 / 78 / 76;
  - seed 125: 43 / 45 / 44.

  L'aumento del seed 1444 a 360 mesi non si ripete negli altri due: non si può attribuire all'orizzonte.
- **Obiettivi e clausole** restano nella stessa proporzione: vassallaggio, riparazioni e cessioni come nella 1.6. Nessuna annessione in nessuna corsa. La criticità C non cambia.

**Il rapporto di potenza tra Stati** si sposta poco: gli Ottomani crescono di più in valore assoluto, ma la quota di province del primo Stato resta del 6,6–8%.

## 12. Grandi potenze

Sviluppo finale, investimenti, mesi di tesoro a fine corsa e decenni di inattività (GEO-POWER, fase 1.5). Seed 1444; gli altri due in `comparison.md` e `states.csv`.

| Potenza | Sviluppo 240 / 300 / 360 | Investimenti | Mesi di tesoro | Guerre | Decenni inattivi |
|---|---|---|---|---|---|
| Ashikaga | 226 / 270 / 315 | 52 / 96 / 141 | 295 / 272 / 239 | 0 / 0 / 0 | 8 / 8 / 7 |
| Ayutthaya | 255 / 306 / 357 | 75 / 126 / 177 | 361 / 318 / 295 | 0 / 0 / 0 | 6 / 6 / 6 |
| Hafsidi | 246 / 294 / 343 | 72 / 120 / 169 | 407 / 421 / 365 | 0 / 0 / 0 | 8 / 8 / 7 |
| Khmer | 245 / 294 / 343 | 80 / 129 / 178 | 324 / 286 / 261 | 1 / 1 / 1 | 7 / 6 / 6 |
| Timuridi | 360 / 432 / 504 | 136 / 208 / 280 | 319 / 319 / 287 | 2 / 2 / 2 | 5 / 6 / 4 |
| Ottomani | 571 / 708 / 931 | 197 / 314 / 435 | 262 / 226 / 130 | 9 / 8 / 11 | 2 / 3 / 1 |
| Ungheria | 255 / 303 / 351 | 92 / 140 / 188 | 187 / 161 / 137 | 1 / 1 / 0 | 6 / 4 / 3 |
| Francia | 220 / 264 / 308 | 77 / 121 / 165 | 323 / 309 / 299 | 1 / 1 / 1 | 7 / 6 / 5 |

**Lettura:**
- Tutte investono di più e accumulano un po' meno in mesi di entrate.
- Nessuna diventa attiva in guerra: i bersagli restano scartati per opinione e legami, come nella 1.6 (E1). L'orizzonte non tocca quella causa.
- Gli Ottomani sono l'eccezione parziale: nel seed 1444 a 360 mesi arrivano a 133 province (contro 114) e il loro tesoro scende a 130 mesi.

**Delhi, Ungheria e Yuan:** il consumo del turno di investimento continua, come richiesto non corretto.

| Stato | Investimenti falliti per occupazione (seed 1444) | Sviluppo 240 / 300 / 360 |
|---|---|---|
| Delhi | 2.182 / 2.144 / 2.118 | 16 / 18 / 20 |
| Ungheria | 4.437 / 3.867 / 4.037 | 255 / 303 / 351 |
| Yuan | 762 / 1.980 / 270 | 24 / 27 / 25 |

Gli Yuan hanno un tesoro quasi nullo (1–89 mesi): per loro conta la riserva, non l'orizzonte.

## 13. Confronto delle tre varianti

**Tabella principale:** intervallo sui tre seed. I valori per seed sono al §6.

| Metrica | 240 mesi | 300 mesi | 360 mesi |
|---|---:|---:|---:|
| Investimenti totali | 2.477–2.502 | 4.095–4.128 | 5.747–5.786 |
| Punti di sviluppo aggiunti | 2.477–2.502 | 4.095–4.128 | 5.747–5.786 |
| Province investite | 1.503–1.507 | 1.620–1.622 | 1.697–1.706 |
| Province ferme nell'ultimo decennio | 1.713–1.715 | 1.708–1.717 | 1.710–1.716 |
| Province al livello 5 | 1.596–1.597 | 0–4 | 2–14 |
| Sviluppo medio finale | 5,04–5,05 | 5,98–5,99 | 6,94–6,96 |
| Spesa totale per sviluppo, d.c. | 29.962–30.291 | 60.587–61.129 | 99.501–100.087 |
| Tesoreria mondiale finale, d.c. | 337.615–348.082 | 380.386–390.974 | 416.194–424.954 |
| Mesi di entrate mediani | 454–476 | 448–475 | 441–455 |
| Quota media delle entrate spesa | 69,3–70,4% | 70,5–71,3% | 71,8–72,6% |
| Stati in attivo | 99,6–99,8% | 99,2–99,6% | 99,6% |
| Stati in crisi economica | 0 | 0–1 | 0–1 |
| Guerre dichiarate | 74–125 | 72–130 | 87–120 |
| Cambi di proprietario | 43–77 | 44–78 | 44–76 |

Il confronto completo di 43 metriche, per seed e in intervallo, è in `comparison.md`. Gli altri file: `per_run.csv`, `decades.csv`, `states.csv`, `regions.csv`, `levels.csv`, `comparison.json`.

**Anomalie della fase 1.5:**
- episodi di gravità High o Critical: 125–133, 117–141, 106–116;
- grande potenza inattiva: 8–12, 10–13, 8–11;
- nessun errore tecnico in nessuna corsa.

**Giudizi per dimensione.** Nessun punteggio complessivo, per mancanza di una metodologia che pesi dimensioni diverse.

| Dimensione | 240 | 300 | 360 |
|---|---|---|---|
| Continuità dello sviluppo | Debole: arresto 1476–1511 | Migliore: arresto 1515–1517, e uno dei tre seed non si arresta entro il 1544. Poi un nuovo tetto | Simile al 300, tetto più alto. Investimenti fino al 1543 |
| Distribuzione geografica | Uniforme al tetto 5 | Uniforme, +1 livello quasi ovunque | Uniforme, +2 livelli. Il 97–98% delle province nello stesso livello: il mondo diventa più omogeneo, non più vario |
| Sostenibilità economica | Piena | Piena: 0–1 Stati in Distress, nessun debito | Buona: 25–31 Stati vicini alla riserva, 0–1 in Distress, debito trascurabile, 39–131 investimenti non ancora ripagati |
| Utilizzo della tesoreria | Minimo (2,7% delle entrate) | Basso (4,7%) | Basso (6,6%). In nessun caso l'accumulo si riduce |
| Equilibrio geopolitico | Riferimento | Invariato, eserciti +13–23% | Invariato nei rapporti, eserciti +32–44% |
| Stabilità complessiva | Stabile e statica | Stabile, più sviluppata | Stabile, più militarizzata |

## 14. Determinismo e checksum

| Confronto | Checksum finale | File |
|---|---|---|
| 240, seed 1444: binario 1.7 contro la 1.6 (`tele16_1444`) | `fb97e76cafd02172` = `fb97e76cafd02172` | 9 file identici; telemetria identica salvo l'intestazione |
| 240, seed 7 contro la 1.6 | `70dd6df3ef6af44c` = | identici |
| 240, seed 125 contro la 1.6 | `b4bbc23ae55a65ff` = | identici |
| 300, seed 1444, corsa e ripetizione | `5dc2cc3c2c7029f7` = `5dc2cc3c2c7029f7` | file e telemetria identici |

**Le varianti sono distinguibili:**

| Seed | 300 mesi | 360 mesi |
|---|---|---|
| 1444 | `5dc2cc3c2c7029f7` | `414cce4c50ffbb3a` |
| 7 | `81a314a26e00f13b` | `b55f1417a2c86d9e` |
| 125 | `b49528dbb9ac1b79` | `f91019429a3d83bd` |

Ognuna ha la propria chiave di configurazione e la stessa identità di motore.

**Telemetria:**
- l'intestazione riporta `investment_payback_months`;
- ogni rifiuto per rientro e ogni investimento eseguito ha `horizon_months` uguale all'orizzonte della corsa (test `TheHorizonReachesTheDecisionAndTheCensus`);
- il censimento classifica entro l'orizzonte le province tra 240 e 300 mesi a 300 mesi (stesso test);
- non altera i checksum: lo dimostrano già la 1.6 e il confronto 240 contro 1.6 di questa fase.

**Invarianti del motore:** 0 violazioni in tutte le dieci corse.

## 15. Test CI e Release

| Suite | Superati | Falliti | Saltati |
|---|---:|---:|---:|
| CI | 1291 | 0 | 1 |
| Release | 1291 | 0 | 1 |
| `test_horizon.js` (nuovo) | 4 | 0 | 0 |
| `test_telemetry.js` | 18 | 0 | 0 |
| `test_anomaly.js` | 43 | 0 | 0 |
| `test_report.js`, con la campagna completa | 22 | 0 | 0 |
| `test_validation.js` | 12 | 0 | 0 |

CI e Release: 1292 test ciascuna, 1287 della 1.6 e 4 nuovi. Durata 450 e 451 s. Eseguite una dopo l'altra.

**Il test saltato è `Grib.ReadsARealEra5FileWhenOneIsGiven`:** `AETERNUM_GRIB_SAMPLE` non è impostata. È saltato, non superato.

**Test C++ nuovi (4, `Phase17Horizon`):**
- default a 240 nel gioco, nelle regole e nel laboratorio;
- valori non ammessi rifiutati (250, 0, −240, 1200, testo; 299 da API);
- identità: stesso motore, chiave diversa, `flags` con l'orizzonte, 240 esplicito uguale al default;
- l'orizzonte arriva alla decisione e al censimento, in una corsa di 10 anni con telemetria.

**Test JS nuovi (4):**
- livello raggiunto con ogni orizzonte;
- lettura dell'orizzonte dai `flags`;
- tabella delle metriche completa;
- le corse reali a 240 e 300 mesi, cioè stesso motore, chiavi diverse, nessun investimento oltre l'orizzonte.

**Compatibilità con il laboratorio della 1.6:** i test `Phase16Telemetry` e `test_telemetry.js` passano invariati.

## 16. Overhead

| Misura | Valore |
|---|---|
| Tempo per corsa, dieci insieme | 240: 2.276–2.315 s; 300: 2.144–2.207 s; 360: 2.086–2.149 s |
| Tempi per decennio | Regolari, da 101 a 317 s, nessuna pausa della macchina. Le corse a 360 sono un po' più veloci, senza una spiegazione verificata |
| Memoria a fine corsa | 313–327 MB, invariata tra le varianti |
| Telemetria | 71,2–72,9 MB per corsa, un poco di più con più investimenti |
| Cartella di una corsa con salvataggio finale | 115–119 MB |
| Overhead della telemetria | Quello misurato nella 1.6: +0,2–0,5% |
| Confronto delle dieci corse (`horizon.js`, con anomalie e decisioni) | 47 s |
| Costo del parametro a 240 | Nullo: lo stesso valore di prima, passato da un campo |

## 17. Problemi e limiti

1. **Tre seed:** bastano per gli effetti sullo sviluppo, coerenti all'1–2%. Non bastano per gli effetti geopolitici, dove la variazione tra seed è grande.
2. **Cento anni:** a 360 mesi alcuni investimenti tardivi non hanno avuto il tempo di ripagarsi. Non si sa come si comporta il nuovo tetto sul lungo periodo (1544–1821).
3. **«Ripagato»** usa il guadagno al momento della decisione.
4. **«Province ferme nel decennio»** significa province possedute senza un investimento nel decennio. Una provincia può perdere sviluppo in guerra senza contare.
5. **Le regioni** sono il prefisso del codice di provincia, non le regioni storiche.
6. **Le dieci corse** sono state eseguite insieme. I tempi assoluti sono quindi più alti che da sole, ma i risultati non dipendono dalla concorrenza (§14).
7. **Il consumo del turno** di Delhi, Ungheria e Yuan e le altre criticità (B, C, D) non sono state toccate, come richiesto.

## 18. Raccomandazione

**Dati:**
- L'orizzonte controlla direttamente il livello a cui le province si fermano: 5, 6 o 7. Non controlla se si fermano.
- Più sviluppo vuol dire più entrate, eserciti più grandi e tesori più grandi in valore assoluto.
- Nessuna variante crea problemi finanziari.

**Interpretazione:**
- **360 mesi** dà il mondo più sviluppato. Ha però il costo militare più alto (+32–44% di uomini) e porta più Stati vicino alla riserva, senza ridurre l'accumulo.
- **300 mesi** dà circa metà del beneficio sullo sviluppo con il minimo dei rischi.

**Proposta:**
- Se si vuole cambiare l'orizzonte, **300 mesi** come compromesso: sviluppo medio da 5 a 6, arresto rinviato di circa 30 anni, nessun rischio economico misurato, effetti geopolitici limitati.
- **Nessuna delle tre varianti risolve le criticità A e B:** l'arresto si ripresenta a un nuovo tetto e l'accumulo resta.
- Per risolverle serve agire sulla struttura:
  - un prezzo che non cresca più del guadagno, o un orizzonte legato al livello, per la A;
  - un impiego del denaro accumulato, per la B (causa B1 della 1.6).

  È da valutare in una fase dedicata.

**Incertezze:**
- tre seed e un secolo;
- l'effetto sul periodo 1544–1821 non è misurato;
- gli effetti sulle guerre restano indistinguibili dalla variabilità tra seed.

**Il default resta 240 mesi.** La scelta spetta al responsabile del progetto.

## 19. Stato Git finale

| Voce | Valore |
|---|---|
| Commit, branch | `68796ca`, main, invariato |
| Voci di `git status` | 260: 83 modificate, 177 non tracciate. Le stesse della 1.6: i file toccati erano già modificati o non tracciati |
| In stage | Niente |
| Commit e push | Nessuno |
| Gioco grafico | Mai avviato |
| Processi attivi | Nessuno |

**File modificati in questa fase:**
- motore: `src/sim/engine.hpp`, `src/sim/engine.cpp`, `src/sim/lab.hpp`, `src/sim/lab.cpp`, `src/sim/decision_telemetry.hpp`, `src/sim/decision_telemetry.cpp`. Tutti già non tracciati, con le aggiunte delle fasi precedenti intatte;
- test: `tests/test_simulation_lab.cpp`;
- `tools/simulation_lab/README.md`.

**File nuovi in cartelle già non tracciate:**
- `tools/simulation_lab/horizon.js`, `tools/simulation_lab/test_horizon.js`;
- questo rapporto.

**Binario congelato:** `tools/simulation_lab/bin/aeternum_sim_1_7.exe` (`a782ec6a…`), nome nuovo; nessun binario precedente sovrascritto.

**Corse nuove:** `runs/h17_*`, dieci, registrate in `campaign.jsonl`.

**Confronto:** `reports/comparisons/horizon_240_300_360_three_seeds/`.

**Il default del gioco resta 240 mesi.** La fase 1.8 non è iniziata.
