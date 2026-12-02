# AETERNUM — Diagnostica economica: flussi di denaro, Kotte, strumentazione (P0.2.1, 29 ottobre 2026)

Segue [ECONOMY_LONG_RUN_REPORT.md](ECONOMY_LONG_RUN_REPORT.md).

**Cosa è cambiato in questa fase:**
- è stata aggiunta solo strumentazione di misura;
- è stato corretto il contatore di istruzioni Lua (§6);
- regole economiche, IA, prezzi, moneta e credito sono invariati.

**Dove sono i dati:** [`artifacts/economy-long-run/diagnostics/`](../../artifacts/economy-long-run/diagnostics/).

**Come leggere i numeri:** importi in ducati di conto (d.c.); «osservato» = letto dai report; «dedotto» = calcolato o ipotizzato da quei dati.

> **Aggiornamento P0.3** (dettagli in [ECONOMY_REBALANCING_REPORT.md](ECONOMY_REBALANCING_REPORT.md), §3):
> - **Residuo mondiale di 1 d.c. (§2.3).** Non è un errore contabile: sul JSON la
>   differenza tra cause e variazioni è 0 al millesimo. L'1 d.c. veniva dalla somma
>   manuale di cifre già arrotondate.
> - **I «circa 3.200 d.c. non attribuiti» del capitale dei mercanti (§3.4).** Ora sono
>   spiegati: il report traccia per causa anche ogni capitale mercantile, e ognuno è
>   riconciliato.
>   - La parte non attribuita era il capitale delle compagnie versato dagli Stati
>     (`founded_by_state`, +3.342 in 50 anni).
>   - L'accumulo dei mercanti viene dal margine lordo tra mercati, il 50% delle vendite,
>     meno trasporto e dazi.
>   - La stima di §3.4, che sottraeva i dazi dal lato dei mercanti, era sbagliata.
> - **Spese ricorrenti nei conti mensili.** Dal formato 16 i conti hanno due voci in
>   più: la riscossione delle tasse e la manutenzione dello sviluppo. Le cifre di questo
>   documento sono quelle di prima di queste voci.
>
> **Aggiornamento P0.3.2** (dettagli in [ECONOMY_REBALANCING_REPORT.md](ECONOMY_REBALANCING_REPORT.md), §9):
> - **Correzione sul trasporto (§1.2, §3.4).** Il trasporto **non** esce dall'economia: il
>   mercante lo paga ai vettori dello Stato esportatore insieme al prezzo (`merchants.cpp`,
>   `operate`). Prima di P0.3.2 entrava quindi nel tesoro dell'esportatore.
> - **Merci.** Ora le comprano e le vendono le **economie private** degli Stati, cioè
>   produttori e consumatori delle province, e non più i tesori. Lo Stato incassa un
>   diritto di mercato del 10% sulle vendite delle sue province.
> - **Spese.** Corte, amministrazione, riscossione, manutenzione, esercito, rinforzi,
>   reclutamento, comandanti e investimenti diventano entrate dell'economia privata dello
>   stesso Stato. Gli interessi restano verso i banchieri.
> - **Conseguenza.** Le cause `goods_*` del §1.1 sono ora del conto privato. Il denaro del
>   mondo cresce con tasse e produzione, perché le tasse non sono prelevate dall'economia
>   privata: è un problema aperto (rapporto, §9.7).
>
> **Aggiornamento P0.3.3** (rapporto, §10):
> - **Imposte.** Le imposte (`Ledger::tax`) sono pagate dall'economia privata al tesoro,
>   dopo i mercati del giorno e al più quanto essa ha. Il resto è `uncollected`: perso, non
>   arretrato.
> - **Produzione.** La rendita di produzione resta l'unica creazione continua, dichiarata
>   come `production`. Nella mappa del §1.1, «conti mensili» si divide ora in `production`
>   (creazione), `taxes` (trasferimento), `state_spending` (trasferimento) e `interest`
>   (distruzione).
> - **Classificazione nel report.** Il report classifica ogni causa (`money_kind`) e mostra
>   il residuo non spiegato del denaro del mondo: 0 in ogni anno.
> - **Conseguenza.** Lo Stato tesaurizza e prosciuga il settore privato: a 50 anni il conto
>   privato mediano è vuoto e il 22% delle imposte non si riscuote.
>
> **Aggiornamento P0.3.5** (rapporto, §11):
> - **NaN e overflow.** Denaro, quantità e prezzi sono interi (`int64`, millesimi e
>   milionesimi), quindi NaN e infiniti sono impossibili nello stato monetario. Gli unici
>   `double` dello stato sono le velocità di marcia, controllate dagli invarianti.
> - **Protezioni, tutte senza effetto sui risultati (checksum invariati):**
>   - `mul` e `cost_of` ora saturano invece di traboccare;
>   - le regole con valori non finiti o fuori intervallo sono un errore;
>   - il caricamento non corregge più in silenzio un cambio non positivo.
> - **Validazione dei salvataggi.** `load_save` rifiuta, con il motivo, i salvataggi che
>   violano gli invarianti (`src/sim/invariants.*`).
> - **`aeternum_sim run --check`** verifica gli invarianti e la conservazione delle merci a
>   ogni chiusura del mese: 0 violazioni in 1.200 mesi, seed 1444 e 7.
> - **`--roundtrip-at`** salva, ricarica e continua: a 25 e a 50 anni il checksum finale è
>   identico a quello senza pausa.
> - **Valori raggiunti.** Il saldo più grande dopo 100 anni è circa 2^23,5 millesimi, contro
>   2^63.

## 1. Mappa delle fonti e dei flussi di denaro

### 1.1 Tesori degli Stati (`CountryEconomy::treasury`, nella valuta dello Stato)

| Causa (nome nel report) | Codice | Quando | Tipo | Segno |
|---|---|---|---|---|
| tesoro iniziale | `economy.cpp` (`install_economy`: 6 mesi di entrate) | una volta, prima del 1° giorno | **creazione** | + |
| conversione nella valuta nazionale | `currency.cpp` (`install_currencies`) | una volta, prima del 1° giorno | valutazione | ± |
| `accounts`: tasse e produzione meno corte, amministrazione, interessi, militare, rinforzi | `economy.cpp` `close_month` | ogni mese, per ogni Stato con province | tasse e produzione: **creazione** (formule dello sviluppo); spese: **distruzione** | ± |
| `forced_loan`, `loan` | `economy.cpp` (prestito forzato o volontario dei banchieri) | con tesoro negativo, o su scelta | **creazione** (banchieri esterni) | + |
| `loan_repaid` | `economy.cpp` `repay_loan` | su scelta (l'IA rimborsa appena può) | **distruzione** | − |
| `bankruptcy_write_off` | `economy.cpp` (tesoro negativo azzerato) | bancarotta | **creazione** (debito cancellato) | + |
| `investment` | `economy.cpp` `invest_in_province` | IA ogni mese (§3.3), o giocatore | **distruzione**, in cambio di sviluppo | − |
| `goods_in_market`: saldo netto delle merci comprate e vendute nel mercato | `goods.cpp` (scambi dentro il mercato) | ogni mese | **trasferimento** tra Stati | ± |
| `goods_with_merchants`: merci vendute e comprate dai mercanti tra mercati | `merchants.cpp` (regolamento) | ogni mese | **trasferimento** Stati ↔ mercanti | ± |
| `goods_between_markets` (senza mercanti) | `trade.cpp` | ogni mese, solo senza regole dei mercanti (non nella campagna) | trasferimento | ± |
| `customs`: dazi pagati dai mercanti alle frontiere | `merchants.cpp` | ogni mese | **trasferimento** mercanti → Stato | + |
| `supply_contracts`: rate pagate dai compratori | `merchants.cpp` | ogni mese | trasferimento Stato → mercante | − |
| `dividends`: dividendi delle compagnie | `merchants.cpp` (gennaio) | ogni anno | trasferimento compagnia → Stato | + |
| `company_capital`: capitale versato a una compagnia | `merchants.cpp` `found_company` | IA o giocatore | trasferimento Stato → compagnia | − |
| `concession_fee` | `policy.cpp` `grant_concession` | su scelta | trasferimento mercante → Stato | + |
| `finance_*`: prestiti tra le parti (erogazione, rate, rimborsi) | `merchants.cpp` `Party::add` | ogni mese e su scelta | trasferimento | ± |
| `recruitment`, `recruitment_refund`, `commander_hire` | `military.cpp` | IA o giocatore | **distruzione** (rimborso: creazione parziale) | ∓ |
| `gift` | `diplomacy.cpp` `send_gift` | IA o giocatore | **distruzione**: nessuno riceve il denaro | − |
| `civil_war` | `politics.cpp` (quota mensile del tesoro in guerra civile) | ogni mese di guerra civile | **distruzione** | − |
| `payment_sent`, `payment_received` | `goods.cpp` `pay()` | nessun chiamante nella campagna | trasferimento | ± |
| valutazione | cambi annuali (`currency.cpp`) | gennaio | **valutazione**: il tesoro nazionale non cambia, il suo valore in d.c. sì | ± |

È stata cercata ogni modifica di `treasury` in `src/sim`, `src/game` e `src/app`:
- l'interfaccia chiama solo le funzioni elencate sopra;
- gli eventi di corte in Lua toccano stabilità, opinioni e registro, mai il denaro.

### 1.2 Capitale dei mercanti (`Merchant::capital`)

**Creazione:**
- il capitale iniziale delle case (`merchants.cpp`, `house_capital_per_development`), all'installazione e quando nasce una casa.

**Trasferimenti con gli Stati:**
- vendite e acquisti di merci;
- contratti;
- dazi;
- dividendi;
- capitale delle compagnie;
- canoni delle concessioni;
- prestiti.

**Trasferimenti tra mercanti:**
- quote delle gilde;
- prestiti tra case.

**Distruzione:**
- il **trasporto** (`MerchantResults::transport`), pagato a vettori che non esistono nel modello.

## 2. Strumentazione aggiunta

### 2.1 Traccia per causa

`simulation.hpp`:
- `CountryEconomy::trace`, una mappa causa → importo nella valuta nazionale più i conti mensili sommati in d.c.;
- `GameState::trace_money`;
- `trace_treasury()`, chiamata accanto a ogni modifica del tesoro elencata nel §1.1.

**Garanzie:**
- **spenta per impostazione predefinita;**
- non viene salvata e non entra nel checksum;
- non cambia nessun calcolo: ogni chiamata aggiunge una riga di traccia, oppure ricava in una variabile la quantità già sottratta, come in `politics.cpp`.

### 2.2 Report (`src/sim/money_report.{hpp,cpp}`)

**Opzione nuova:**

```
aeternum_sim run … --report FILE.json [--report-every MONTHS] [--report-tags A,B]
```

Documentata in `docs/simulation.md`. Senza `--report` il comportamento è identico.

**Contenuto, per ogni Stato e periodo:**
- tesoro iniziale e finale, nella valuta e in d.c.;
- le cause in d.c.;
- il **residuo**, cioè la variazione del tesoro meno la somma delle cause, nella valuta, al millesimo;
- la **valutazione**: ciò che il cambio ha mosso in d.c.;
- conti voce per voce;
- debito con i banchieri, prestiti tra le parti dati e ricevuti;
- mesi in deficit, bancarotte;
- province e sviluppo;
- merci esportate e importate, per bene.

**Contenuto, per il mondo e periodo:**
- tesori;
- capitale dei mercanti;
- trasporto e dazi pagati dai mercanti;
- cause sommate;
- Stati non riconciliati.

**Righe mensili** per gli Stati di `--report-tags`.

### 2.3 Neutralità verificata (osservato)

| Esecuzione | Checksum senza report (P0.2) | Con report | Riconciliato |
|---|---|---|---|
| seed 1444, 1 anno | `d4efe840c741fa0d` | `d4efe840c741fa0d` | sì |
| seed 1444, 10 anni | `278c8c2964c96ce2` | `278c8c2964c96ce2` | sì |
| seed 7, 10 anni | `19baddc8f23f8616` | `19baddc8f23f8616` | sì |
| seed 1444, 50 anni | `896a2a941a20db73` | `896a2a941a20db73` | sì |
| seed 7, 50 anni | `ccb5e34a6f93dd05` | `ccb5e34a6f93dd05` | sì |

- **Ogni riga di ogni report ha residuo 0:** per ogni Stato e per ogni anno, la variazione del tesoro è esattamente la somma delle cause.
- **Riconciliazione mondiale, 50 anni, seed 1444.** La variazione dei tesori misurata è di +264.682 d.c.; la somma delle cause (§3.1) dà 264.681. La differenza di 1 d.c. viene dall'arrotondamento delle conversioni in d.c.
- **Test nuovo:** `Integration.MoneyReportReconcilesAndChangesNothing`, 200 giorni del mondo del 1444. Controlla:
  - lo stesso checksum con e senza report;
  - che tutto sia riconciliato;
  - che il mercato interno sia a somma zero entro gli arrotondamenti.
- **Costo:** 50 anni passano da 241 s a 307 s (+27%), perché la simulazione avanza un giorno alla volta e scatta una fotografia al mese.

## 3. Risultati (osservati, 50 anni, seed 1444; il seed 7 in parentesi)

### 3.1 Mondo: da dove viene il denaro dei tesori

| Causa | 1444–1494 |
|---|---:|
| `accounts` (tasse + produzione − spese) | **+341.338** (331.032) |
| `investment` | −45.500 |
| `goods_with_merchants` | −22.584 |
| `recruitment` | −4.520 |
| `supply_contracts` | −4.124 |
| `company_capital` | −3.959 |
| `customs` | +3.891 |
| `dividends` | +1.392 |
| `commander_hire` | −1.305 |
| valutazione | +51 |
| `goods_in_market` | +1 (somma zero) |
| **Tesori degli Stati** | **4.797 → 269.479** (259.970) |
| Capitale dei mercanti | **445 → 25.832** (25.007) |
| Trasporto pagato dai mercanti | 3.203 |

**I conti mensili nel loro complesso (somma su 50 anni e su tutti gli Stati):**

| Entrate | d.c. | Spese | d.c. |
|---|---:|---|---:|
| tasse | 391.504 | corte | 94.208 |
| produzione | 212.088 | amministrazione | 66.366 |
| | | militare | 100.972 |
| | | rinforzi | 710 |
| | | interessi | **0** |
| **Totale** | **603.592** | **Totale** | **262.256** |

Le spese sono il **43,4%** delle entrate fiscali.

**Per decennio:**

| Decennio | Tesori a fine decennio | `accounts` | Investimenti | Merci con i mercanti | Dazi |
|---|---:|---:|---:|---:|---:|
| 1444–1453 | 33.910 | 59.303 | −22.663 | −3.041 | +400 |
| 1454–1463 | 80.455 | 67.666 | −13.640 | −4.895 | +758 |
| 1464–1473 | 140.036 | 70.626 | −4.961 | −5.221 | +832 |
| 1474–1483 | 203.998 | 71.766 | −2.682 | −4.607 | +929 |
| 1484–1493 | 269.479 | 71.977 | **−1.554** | −4.820 | +972 |

**Distribuzione a fine periodo** (259 Stati con territorio):

| Misura | Valore |
|---|---:|
| Tesoro mediano | 599 d.c. |
| 90° percentile | 2.306 d.c. |
| Tesoro in **anni** di entrate fiscali: 10° percentile | 12,3 |
| Mediana | **28,8** |
| 90° percentile | 47,6 |
| Massimo | 179 |

**Debito e insolvenza:**
- Stati con debito, con i banchieri o tra le parti, in qualunque anno: **0**;
- interessi pagati: **0**;
- bancarotte: **0**;
- mesi in deficit: 169 Stato-mesi su circa 155.000, sempre assorbiti dal tesoro.

### 3.2 Caso Kotte: spiegato e riconciliato

**Kotte (KOT), 8 province:**
- sviluppo da 30 a 41;
- tesoro da **23,6 a 6.954,6 d.c.** in 50 anni, il 2° del mondo; con il seed 7, 6.703,2;
- riconciliato al millesimo in ogni anno.

| Causa (50 anni) | d.c. |
|---|---:|
| `goods_with_merchants`: merci vendute ai mercanti | **+5.069,1** |
| `accounts` (tasse 3.181,9 entrate − 1.011,8 spese) | +2.170,1 |
| `dividends` | +37 |
| `goods_in_market` | −57,1 |
| `investment` | −225,1 |
| `company_capital` | −27 |
| `supply_contracts` | −26 |
| `recruitment` | −10 |
| **Variazione** | **+6.931,0** (6.954,6 − 23,6) |

**Merci esportate in 50 anni:**
- **1.138,6 quintali di spezie**;
- 60,1 di grano;
- 16,1 di attrezzi.

**Il 70% di ciò che Kotte guadagna viene dalla vendita di spezie.** Il prezzo medio realizzato è di 5.069 / 1.138,6 = 4,45 d.c. al quintale, contro una base di 8.

**Perché accade, secondo le regole attuali (dedotto dal codice e dai dati):**
1. **`data/rules/goods.json`, spezie:**
   - prezzo base 8 d.c., la seconda merce dopo la seta;
   - produzione 0,05 per punto di sviluppo al mese, ma solo in un **riquadro di progetto**: Asia, lat −11..25, lon 70..135;
   - domanda 0,005 per punto, solo nelle città.

   Kotte (Ceylon) e Vijayanagara (India meridionale) sono dentro il riquadro, quasi tutta l'Europa e il Mediterraneo fuori: lì le spezie si comprano.
2. **Chi incassa:** il ricavato delle merci vendute da una provincia va **per intero nel tesoro del suo Stato** (`docs/goods.md`, «Chi paga, chi incassa»; `merchants.cpp`, regolamento). Non esiste un settore privato che trattenga una parte, né una tassa sulle vendite: lo Stato è il venditore.
3. **Cosa limita le vendite:** a Kotte non manca l'offerta, ma il **capitale dei mercanti**. Il ricavo cresce con il capitale dei mercanti del mondo:
   - primi 10 anni: 369 d.c. dalle spezie, circa 37 l'anno;
   - anni 10–50: 4.700 d.c., circa 117 l'anno;
   - nel frattempo il capitale dei mercanti cresce di 58 volte (§3.1).

**Lo stesso meccanismo:**
- Vijayanagara (VIJ, 4 province): `accounts` +456, merci ai mercanti **+4.604**, cioè il **91%**;
- in tutto **11 Stati** su 259 guadagnano più dal commercio che dai conti mensili, tra cui Ming (seta) e Đại Việt.

**Valutazione.** Il comportamento è **corretto secondo le regole** e non è un bug: il tesoro è riconciliato. Rivela però **due problemi di modello**:
- lo Stato incassa il 100% del valore lordo delle merci delle sue province;
- un riquadro geografico unico rende ogni Stato al suo interno esportatore della merce più cara, in quantità proporzionale allo sviluppo e senza costi di produzione.

### 3.3 Perché gli investimenti si spengono

**La regola** (`ai.cpp`, `economy.cpp` `investment_cost`, `data/rules/economy.json`):
- il rientro di un punto è di 144 × (1 + 0,5 × punti oltre la base) mesi;
- l'IA compra solo con un rientro entro **240 mesi**;
- quindi una provincia riceve **al massimo 1 punto oltre la base**: 144 × 1,5 = 216 mesi va bene, 144 × 2 = 288 no.

**Osservato:**
- gli investimenti mondiali scendono da 22.663 d.c. nel primo decennio a 1.554 nel quinto;
- l'unico impiego volontario del denaro si esaurisce da solo, mentre i conti restano positivi per circa 72.000 d.c. a decennio.

### 3.4 Anche i mercanti accumulano

- **Crescita:** il capitale passa da 445 a 25.832 d.c. Gli Stati versano ai mercanti, in netto, 22.584 d.c. per merci e 4.124 per contratti; poi ci sono i capitali delle compagnie.
- **Uscite:** l'unica uscita reale è il trasporto, 3.203 d.c.
- **Componente non misurata:** circa **3.200 d.c.**, il 12% della crescita del capitale dei mercanti, non è spiegata dalle voci tracciate. Le cause probabili, dedotte: il capitale delle case nuove, i prestiti e le quote tra mercanti, la valutazione dei capitali in altre valute. Il report traccia per causa solo i tesori degli Stati, non il capitale dei mercanti (§5).

## 4. Entrate e spese osservabili

**Per Stato, esatte e riconciliate:** tutte le voci del §1.1.

**Conti mensili per voce:**
- tasse;
- produzione;
- corte;
- amministrazione;
- interessi;
- militare;
- rinforzi.

**Commercio:**
- vendite e acquisti nel mercato e con i mercanti;
- dazi riscossi;
- contratti;
- dividendi;
- capitale delle compagnie;
- canoni.

**Credito:**
- prestiti dei banchieri, forzati e volontari, e rimborsi;
- prestiti tra le parti, con erogazione, rate, rimborsi e residuo dato e ricevuto;
- bancarotte.

**Spese:**
- reclutamento, rimborsi, comandanti;
- doni;
- guerra civile.

**Merci:**
- quantità esportate e importate, per bene.

**Mondo:**
- tesori;
- capitale dei mercanti;
- trasporto e dazi pagati dai mercanti.

## 5. Limiti residui della strumentazione

- **Capitale dei mercanti:** misurato solo in totale, non per causa. La componente di circa 3.200 d.c. del §3.4 resta da attribuire.
- **Prezzi, scorte, domanda insoddisfatta per mercato:** non sono nel report. Le carenze di cereali di P0.2 non sono ancora spiegate.
- **Azioni dell'IA:** dazi, compagnie e prestiti sono ancora registrati con `record=false`. Si vedono solo i loro effetti in denaro.
- **Valore per bene:** il ricavato per bene non è separato. Le quantità esportate più il ricavato totale permettono solo un prezzo medio, come per Kotte.
- **Costo:** il report aumenta il tempo di simulazione del 27%, e il JSON di 50 anni pesa 16 MB.

## 6. Bug Lua del limite di istruzioni: confermato e corretto

È un risultato separato dalla diagnosi economica.

**Causa.**
- `court_events.cpp` impostava `lua_sethook(…, LUA_MASKCOUNT, 200000)` una sola volta, alla creazione dello stato Lua.
- Lua conta le istruzioni di tutte le chiamate insieme, e il contatore riparte solo quando l'hook scatta o viene reimpostato.
- Il limite, dichiarato «per call», valeva in realtà per tutte le chiamate cumulate.

**Test di regressione.** In `CourtEvents.BrokenOrHostileScriptsAreRefusedOrStopped` è stata aggiunta una condizione da circa 60.000 istruzioni che restituisce `false`, valutata in 6 passate.
- **Prima della correzione:** fallisce con «troppe istruzioni» nelle passate 1, 2, 3 e 5, su AAA, BBB, CCC e di nuovo AAA.
- **Dopo la correzione:** passa.
- Il ciclo infinito dello stesso test viene ancora fermato.

**Correzione.** `restart_instruction_count()` reimposta lo stesso hook prima di ogni condizione e di ogni effetto, e così azzera il contatore. Nient'altro cambia: stesso limite, stesso messaggio, stessa logica degli eventi.

**Effetto sulla campagna** (50 anni, seed 1444):

| Misura | Prima | Dopo |
|---|---|---|
| Errori `script_error` | 12 | **0** |
| Seed 7 | 12 | 0 |
| Registro (14.487 righe, escluse le voci `script_error`) | — | identico riga per riga |
| Successioni, eventi di corte, patti, matrimoni | — | identici |
| Totali economici | — | identici al millesimo |
| Checksum | `896a2a941a20db73` | `60a5ac8b658fa867` |
| Seed 7 | `ccb5e34a6f93dd05` | `00f266d2a67506fc` |

Il checksum cambia **solo** perché include il registro e le chiavi `court_error:*` che spariscono con gli errori (`simulation.cpp`, `checksum`).

**Interpretazione, dedotta:** le condizioni interrotte per errore sarebbero risultate false, quindi nessun evento è andato perso in queste due partite. Con script più pesanti o su più anni, invece, avrebbe potuto perdersene qualcuno.

## 7. Le tre cause strutturali principali, ordinate per impatto

**1. Avanzo fiscale strutturale, senza spese che crescano con la ricchezza.**
- **Evidenza:** le spese sono il 43,4% delle entrate. I conti portano ai tesori +341.338 d.c. in 50 anni, il 129% della crescita finale dei tesori.
- **Esito:** il tesoro mediano vale 28,8 anni di entrate. Nessun interesse pagato, nessuno Stato indebitato.
- **Effetto:** l'avanzo cresce ogni decennio (da 59.303 a 71.977) perché lo sviluppo cresce, mentre le spese fisse no: corte, amministrazione e mantenimento non dipendono dal tesoro, né da un'ambizione dello Stato.

**2. L'unico impiego volontario del denaro si spegne da solo.**
- **Evidenza:** gli investimenti scendono da 22.663 a 1.554 d.c. a decennio (§3.3), per la regola dei 240 mesi applicata a un rientro che cresce del 50% per punto.
- **Esito:** dopo circa 20 anni il denaro non ha più usi.

**3. Il valore lordo delle merci va per intero agli Stati, e i mercanti accumulano senza uscite.**
- **Evidenza:** Kotte guadagna il 70% dalle spezie, Vijayanagara il 91%, e 11 Stati incassano più dal commercio che dai conti (§3.2).
- **Mercanti:** il loro capitale cresce di 58 volte (§3.4), con il trasporto come sola uscita.
- **Effetto:** la ricchezza si concentra dove il riquadro produttivo coincide con merci care, e non dove c'è l'economia più grande.

Il problema dei dazi protettivi di gennaio, che azzerano i flussi (P0.2), resta aperto. Non è stato toccato in questa fase.

## 8. Proposta per P0.3 (non implementata)

**Obiettivo misurabile con `--report`, su 50 anni e con i seed 1444 e 7:**
- tesoro mediano tra 0,5 e 3 anni di entrate fiscali (oggi 28,8);
- almeno il 10% degli Stati con debito in qualche momento;
- interessi pagati diversi da zero;
- bancarotte rare ma presenti;
- riconciliazione sempre a 0.

**1. Spese ricorrenti legate alle ambizioni e alle dimensioni.** Agisce sulla causa 1.
- **Mantenimento in pace di guarnigioni e fortificazioni per provincia:** prepara P1.2 (assedi).
- **Corte che cresce con il prestigio e il rango:** con una componente proporzionale alle entrate, non al tesoro, per non punire il risparmio.
- **Manutenzione dello sviluppo:** una quota delle entrate per punto oltre la base.
- **Taratura:** i valori vanno tarati con il report, puntando a spese tra il 75% e il 90% delle entrate in pace.

**2. Investimenti con un orizzonte coerente.** Agisce sulla causa 2.
- **Rendere disponibili investimenti in edifici o infrastrutture**, oppure ridurre la crescita del rientro per punto, così che l'IA trovi impieghi anche dopo 20 anni.
- **Usare il credito per gli investimenti** quando il rendimento supera l'interesse del 5%: oggi non accade mai.

**3. Separare il ricavo privato da quello dello Stato.** Agisce sulla causa 3.
- **Lo Stato incassa** un'imposta sulle vendite o sul commercio delle sue province, per esempio il 10–20%.
- **Il resto resta ai produttori**, aggregati come economia privata della provincia: aumenta la domanda locale, non il tesoro.
- **Uscite per i mercanti:** consumo delle famiglie mercantili, perdite, rischio.
- **Spezie:** sostituire il riquadro unico con aree di produzione documentate o più strette.

**Prima di P0.3 conviene anche:**
- registrare le decisioni dell'IA (`record=false` oggi);
- tracciare per causa il capitale dei mercanti, che è un'estensione diretta della traccia attuale.

Entrambe sono strumentazione, senza effetti sul gioco.

## 9. File modificati in questa fase

**Strumentazione:**
- `src/sim/simulation.hpp` (`CountryEconomy::trace`, `GameState::trace_money`, `trace_treasury`);
- chiamate di traccia accanto alle modifiche del tesoro in `src/sim/economy.cpp`, `goods.cpp`, `trade.cpp`, `merchants.cpp` (`Party::add` riceve la causa), `military.cpp`, `diplomacy.cpp`, `policy.cpp`, `politics.cpp`;
- `src/sim/money_report.hpp` e `money_report.cpp` (nuovi);
- `src/CMakeLists.txt` (il nuovo file nella libreria);
- `src/sim/main.cpp` (`--report`, `--report-every`, `--report-tags`).

**Correzione Lua:** `src/sim/court_events.cpp`.

**Test:**
- `tests/test_dynasty.cpp`: regressione del limite Lua;
- `tests/test_economy_integration.cpp`: `MoneyReportReconcilesAndChangesNothing`.

**Documentazione:**
- `docs/simulation.md`: opzione `--report` e misure dei tempi;
- questo file.

**Dati:** `artifacts/economy-long-run/diagnostics/` (nuova): report JSON e MD, registri, `ctest_ci_after.log`.

**Preservati invariati:** `docs/audit/ECONOMY_LONG_RUN_REPORT.md` e tutti gli artefatti di P0.2.
