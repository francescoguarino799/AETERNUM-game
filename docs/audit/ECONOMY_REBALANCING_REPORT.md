# AETERNUM — Riequilibrio strutturale dell'economia (P0.3, 29 ottobre 2026)

**Stato della fase: completata solo in parte.**

| Sottopasso | Stato |
|---|---|
| 1. Spese ricorrenti | **implementato e validato** |
| Osservabilità del capitale dei mercanti (§5 della richiesta) | **implementata e validata** |
| 2. Flussi commerciali | **implementato e validato in P0.3.2**: opzione A, economia privata per Stato (§9). Le §4–§5 restano come analisi che ha portato alla scelta |
| Circuito fiscale (P0.3.3) | **implementato e validato**: le imposte sono pagate dall'economia privata (§10) |
| Robustezza (P0.3.5) | **validata**: invarianti, validazione dei salvataggi, aritmetica saturante, round-trip e 100 anni (§11) |
| 3. Investimenti dell'IA | non iniziato |
| 8. Dazi protettivi dell'IA | non iniziato |

**Riferimenti:**
- diagnosi: [ECONOMY_LONG_RUN_REPORT.md](ECONOMY_LONG_RUN_REPORT.md) e [ECONOMY_DIAGNOSTICS.md](ECONOMY_DIAGNOSTICS.md);
- dati: `artifacts/economy-rebalancing/`, con `baseline/` e `step1/`, ciascuna con 2, 10 e 50 anni sui seed 1444 e 7, report JSON e MD, registri e `ctest`.

## 1. Baseline

**Stato del codice:**
- commit `68796ca` più le modifiche non committate di P0.2.1 (strumentazione e correzione Lua);
- build `ci` e `release` già allineate al codice, verificato con una ricompilazione senza passi.

**Test:** `ctest` 629 su 629 in `ci` e in `release`.

**Simulazioni:** `artifacts/economy-rebalancing/baseline/`. I checksum coincidono con quelli dopo la correzione Lua di P0.2.1:

| Esecuzione | Checksum |
|---|---|
| seed 1444, 10 anni | `ab2f4515cc3bfd97` |
| seed 1444, 50 anni | `60a5ac8b658fa867` |
| seed 7, 10 anni | `12fceffd7d5cd7d9` |
| seed 7, 50 anni | `00f266d2a67506fc` |

**Stessa campagna per tutti:** `world_1444`, tutti i sistemi come nel gioco. Ogni prova è `aeternum_sim run --seed S --days N --log --report FILE.json --report-tags KOT,VIJ,HAF,OTT,VEN,MIN,ASH,TRL,FRA`, per 2, 10 e 50 anni sui seed 1444 e 7. Le esecuzioni sono state lanciate da uno script di sessione, non versionato; i comandi e i registri di ogni esecuzione sono nei file `.log`.

## 2. Sottopasso 1: spese ricorrenti

### 2.1 Oggetti del modello su cui una spesa si può fondare

È stato verificato che cosa esiste:
- **Esistono:** sviluppo per provincia, numero di province, reggimenti e comandanti esistenti, corti con i loro personaggi, istituzioni della politica interna.
- **Non esistono:** fortificazioni, edifici, guarnigioni, popolazione. Anche `entity_type`, il tipo di entità politica, è vuoto in tutte le 300 nazioni, quindi non c'è un rango dello Stato utilizzabile.

**Scelte conseguenti:**
- **Costi militari invariati:** si pagavano già solo per i reggimenti e i comandanti esistenti (`military_costs`). Non è stato addebitato nessun mantenimento di eserciti o guarnigioni inesistenti.
- **Nessun costo legato al rango:** nei dati non c'è una base per farlo.
- **Corte e amministrazione invariate:** la corte cresce con lo sviluppo, l'amministrazione cresce più che proporzionalmente con le province.
- **Due voci nuove, ciascuna su un oggetto reale:**
  - la riscossione, sulle tasse effettivamente raccolte;
  - la manutenzione, sullo sviluppo oltre la base.

### 2.2 Formule implementate

| Voce | Formula (ogni mese, nei conti di `close_month`) | Unità | Destinatario | Codice |
|---|---|---|---|---|
| **Riscossione** | `collection = tasse del mese × tax_collection_share`, dove le tasse sono già ridotte da politica interna, stabilità e approvvigionamento | ducati di conto, convertiti nella valuta dello Stato con tutto il saldo (`to_national`) | esattori e appaltatori, fuori dal modello, come corte e amministrazione | `economy.cpp` `add_costs` |
| **Manutenzione** | `upkeep = upkeep_per_development_above_base_monthly × Σ province max(0, sviluppo − 3)` | come sopra | città, strade, porti; fuori dal modello | `economy.cpp` `add_costs` |

**Parametri centralizzati** (`data/rules/economy.json`, `expenses`, motivati nel `$comment`; se mancano valgono 0):
- `tax_collection_share = 0,15`. È una scelta di progetto: gli appaltatori e gli esattori dell'età moderna trattenevano una quota del gettito, ma il dataset non ha cifre storiche, quindi non si simula una precisione che non esiste.
- `upkeep_per_development_above_base_monthly = 0,03`, circa un quarto di ciò che un punto rende al lordo (0,125 al mese).

**Coerenza:**
- Le due voci entrano in `Ledger::expenses()` e quindi una sola volta in `balance()`, nel tesoro e nella traccia `accounts`.
- Il **guadagno marginale di un punto** (`development_gain`, `investment_cost`) sottrae la riscossione delle tasse di quel punto e, sopra la base, la sua manutenzione (`point_costs`), con le stesse formule dei conti.
- **Grandezza degli Stati:** la manutenzione dipende dallo sviluppo e non da un fisso, quindi non pesa allo stesso modo su Stati diversi; la riscossione è proporzionale alle tasse.
- **Bonus iniziali:** anche i punti oltre la base dovuti a capitale e costa pagano la manutenzione. Città e porti esistono, e non c'è modo di distinguerli dallo sviluppo comprato.

**Salvataggi:**
- **formato 16:** `last_month` ha due elementi in più;
- **migrazione 15 → 16:** non fa nulla, perché nei salvataggi vecchi le due voci valgono 0 e il mese successivo le calcola.

**Interfaccia:** la scheda Economia mostra «Riscossione» e «Manutenzione», e il pannello HUD le elenca tra le uscite.

### 2.3 Test

**Nuovo:** `EconomyBalance.CollectionAndUpkeepAreCountedOnce`. Verifica:
- la formula di entrambe le voci;
- la somma di `expenses()`;
- che un mese chiuso cambi il tesoro esattamente di `balance()`;
- che uno Stato con una sola provincia resti in attivo;
- salvataggio e caricamento in formato 16 con lo stesso checksum;
- la lettura di un salvataggio in formato 15, con le voci a 0.

**Modificato:** `EconomyBalance.InvestmentCostIsWhatThePointBringsBack`. L'atteso del guadagno marginale ora sottrae riscossione e manutenzione. Era il comportamento specificato dalla regola cambiata, non un indebolimento: il resto del test (rientro, crescita con lo sviluppo, indipendenza dalla politica fiscale) è invariato.

**Suite completa:** 630 su 630 in `ci` (warning trattati come errori) e in `release`.

### 2.4 Risultati (osservati; seed 1444, con il seed 7 tra parentesi)

| Misura | Baseline | Sottopasso 1 |
|---|---:|---:|
| **2 anni:** uscite / entrate fiscali | 37,6% | 50,6% |
| 2 anni: tesoro mediano in anni di entrate | 1,73 | 1,45 |
| **10 anni:** uscite / entrate | 41,7% (43,4%) | 55,1% (55,5%) |
| 10 anni: tesoro mediano in anni di entrate | 3,60 (3,61) | 3,26 (3,30) |
| 10 anni: 90° percentile | 8,63 | 6,81 |
| **50 anni:** uscite / entrate | 43,4% (44,4%) | **58,7%** (58,8%) |
| 50 anni: tesori mondiali | 269.479 (259.970) | **194.852** (194.301) |
| 50 anni: tesoro mediano in anni di entrate | 28,8 (28,9) | **20,2** (20,3) |
| 50 anni: 10° / 90° percentile in anni | 12,3 / 47,6 | 6,3 / 38,0 |
| 50 anni: tesoro mediano (d.c.) | 599 | 443 |
| 50 anni: riscossione | — | 57.973 |
| 50 anni: manutenzione | — | 46.932 |
| 50 anni: investimenti dell'IA (totale) | 45.500 | 27.329 |
| Investimenti per decennio | 22,7 / 13,6 / 5,0 / 2,7 / 1,6 mila | 12,7 / 7,4 / 3,1 / 2,6 / 1,5 mila |
| Tesori negativi, debiti, interessi, bancarotte | 0, 0, 0, 0 | 0, 0, 0, 0 |
| Stato-mesi in deficit | 169 (169) | 168 (147) |
| Crisi di approvvigionamento (50 anni) | 165 (166) | 130 (228) |
| Crisi commerciali, quota tra gennaio e marzo | 380, 81% | 395, 85% |
| Kotte (KOT): tesoro e rango | 6.955, 2° | 6.227, 2° |
| Vijayanagara (VIJ): tesoro e rango | 5.016, 7° | 5.111, 3° |
| Stati che guadagnano più dal commercio che dai conti | 11 | 12 |

**Conservazione e determinismo:**
- ogni Stato è riconciliato ogni anno, con residuo 0, in tutte le esecuzioni;
- nessun errore di script;
- stesso checksum tra `ci` e `release`, con e senza report: a 2 anni `c05d27feb23f8240`, a 50 anni `3ef390ce9e67abb0`.

**Prestazioni:** 50 anni con report in 327 s contro 359 s della baseline, con due esecuzioni in parallelo; nessuna regressione.

### 2.5 Valutazione

**Riuscito:**
- spese reali e comprensibili, legate a oggetti del modello;
- nessuno Stato in difficoltà, piccoli Stati in attivo;
- nessuna bancarotta e nessun collasso;
- l'avanzo cala in modo uniforme tra grandi e piccoli, perché le due voci crescono con tasse e sviluppo.

**Da solo non basta, ed era previsto:**
- il tesoro mediano a 50 anni resta di 20 anni di entrate, contro l'intervallo diagnostico 0,5–3;
- il credito resta inutilizzato.

**Perché, dalle cifre:**
1. Il **commercio** continua ad accreditare agli Stati il valore lordo delle merci: Kotte e Vijayanagara restano tra i primi tre (§4).
2. Gli **investimenti calano** (−40%), perché la manutenzione abbassa il rendimento di un punto e la regola dei 240 mesi lo esclude prima. È il sottopasso 3.
3. Le **crisi di approvvigionamento** aumentano con il seed 7 (166 → 228): tesori più bassi riducono il budget d'acquisto delle province, che vale il 10% del tesoro dello Stato (`goods.cpp:516`). È un accoppiamento tra fisco e cibo che riguarda il sottopasso 2.

Il sottopasso **non è stato forzato** per avvicinarsi all'intervallo, per esempio alzando le aliquote. Il mezzo giusto sono gli impieghi del denaro (sottopasso 3) e la contabilità del commercio (sottopasso 2).

## 3. Osservabilità: capitale dei mercanti e residuo mondiale

### 3.1 Strumentazione aggiunta

- **`Merchant::trace`** e **`trace_capital()`** (`simulation.hpp`): ogni modifica di `Merchant::capital` viene registrata per causa, nella valuta del mercante:
  - `trade`, cioè vendite meno acquisti, trasporto e dazi (`merchants.cpp`, regolamento);
  - `dividend_paid`;
  - `guild_payout_paid` e `guild_payout_received`;
  - `founded_by_state`;
  - `concession_fee_paid`;
  - `finance_*` (prestiti, tramite `Party::add`).

  Come la traccia degli Stati: spenta per impostazione predefinita, non salvata, fuori dal checksum.
- **Report:** per ogni periodo e ogni mercante, variazione del capitale uguale alla somma delle cause (`merchants_unreconciled`), più la valutazione e la composizione degli scambi (vendite, acquisti, trasporto, dazi, interessi). `reconciled()` richiede ora anche i mercanti.

### 3.2 Risultato: l'accumulo mercantile è spiegato

Esecuzione: `step1/merchants_s1444_y50`, build `ci`, stesso checksum della `release`. In 50 anni il capitale dei mercanti passa da **444,9 a 24.282,7 d.c.** (+23.837,8), e **ogni mercante è riconciliato ogni anno**.

| Causa | d.c. |
|---|---:|
| `trade` | **+21.969,1** |
| `founded_by_state` (capitale delle 247 compagnie nate nei 50 anni, versato dagli Stati) | +3.341,8 |
| `dividend_paid` | −1.475,0 |
| `guild_payout_paid` / `guild_payout_received` | −47,5 / +47,5 |
| valutazione | +2,0 |
| **Totale** | **+23.837,8** |

**Scomposizione di `trade`:**

| Voce | d.c. |
|---|---:|
| vendite agli Stati importatori | 57.695,2 |
| − acquisti dagli Stati esportatori | −28.825,6 |
| = **margine lordo** | **28.869,6**, il **50% delle vendite** |
| − trasporto | −3.170,4 |
| − dazi | −3.730,0 |
| **= `trade`** | **21.969,1** |

Gli interessi tra le parti sono 0.

**Interpretazione:**
- I «circa 3.200 d.c. non attribuiti» di P0.2.1 erano il **capitale delle compagnie versato dagli Stati**: corrisponde al `company_capital` degli Stati, −3.342. La stima di P0.2.1 aveva sbagliato a sottrarre i dazi dal lato dei mercanti.
- L'accumulo nasce dal **margine tra il valore di mercato dell'esportatore e quello dell'importatore**. I prezzi vanno da 0,25 a 4 volte la base, mentre il trasporto costa poco.
- ~~L'unica vera uscita dei mercanti è il trasporto.~~ **Correzione P0.3.2:** il trasporto non esce dall'economia. Il mercante lo paga ai vettori dello Stato esportatore insieme al prezzo (`merchants.cpp`, `operate`): prima entrava nel tesoro dell'esportatore, ora nella sua economia privata. Il mercante non ha quindi uscite verso l'esterno: dazi e dividendi vanno agli Stati, il trasporto ai vettori.

### 3.3 Residuo mondiale di 1 d.c.

Ricalcolato sul JSON della baseline a 50 anni, al millesimo:
- somma delle cause: 264.682.003;
- somma delle variazioni: 264.682.003;
- differenza: **0**;
- scarto tra la fine di un periodo e l'inizio del successivo: 0.

**Non è un errore contabile:** l'1 d.c. veniva dalla somma, scritta a mano in `ECONOMY_DIAGNOSTICS.md`, di cifre già arrotondate all'unità. Non è stato aggiunto nessun test di regressione, perché non c'è un difetto da proteggere.

## 4. Sottopasso 2: flussi commerciali (fermo al confine)

### 4.1 Ricostruzione: chi possiede, chi vende, chi paga, chi incassa (osservato nel codice)

| Percorso | Chi possiede la merce | Chi vende | Chi paga | Chi incassa | Codice |
|---|---|---|---|---|---|
| Produzione | la provincia; la merce nasce dallo sviluppo senza costi | — | — | — | `goods.cpp` |
| Dentro un mercato | la provincia venditrice | la provincia, per lo Stato | **il tesoro dello Stato** della provincia che compra, entro un budget del **10% del suo tesoro** (`goods.cpp:516`) | **il tesoro dello Stato** della provincia che vende | `goods.cpp` (regolamento per Stato) |
| Tra mercati | la provincia esportatrice | la provincia, per lo Stato, a un mercante | il mercante paga il valore di mercato dell'esportatore al **tesoro dell'esportatore**; il **tesoro dell'importatore** paga al mercante il valore di mercato dell'importatore | lo Stato esportatore (valore di mercato) e il mercante (margine) | `merchants.cpp` |
| Trasporto | — | — | il mercante | ~~nessuno: esce dall'economia~~ **lo Stato esportatore** (i suoi vettori), insieme al prezzo: correzione P0.3.2 | `merchants.cpp` |
| Dazi | — | — | il mercante | lo Stato della frontiera | `merchants.cpp`, `policy.cpp` |
| Contratti di fornitura | il mercante | il mercante | lo Stato committente, a prezzo fisso | il mercante | `merchants.cpp` |

**Misure (50 anni, seed 1444, sottopasso 1):**
- **Tra mercati:** gli Stati incassano 28.826 d.c. dalle vendite ai mercanti e pagano 57.695 d.c. per gli acquisti. Il saldo netto, −21.485, va ai mercanti.
- **Kotte:** incassa dai mercanti +4.771 d.c. contro conti per +1.570. Il 70–75% di ciò che guadagna viene dal valore lordo delle spezie.

**Le due incoerenze del modello:**
1. **Il valore lordo delle merci va al tesoro:** lo Stato incassa il 100% del valore delle merci vendute dalle sue province e paga il 100% di quelle comprate. Ma la stessa taratura del modello (`ScaleOfGoodsAgainstTheTreasury`) assume che la produzione valga circa 10 volte ciò che lo Stato preleva da un punto di sviluppo. Il tesoro tratta quindi come propria un'economia dieci volte più grande del fisco che la tassa.
2. **I consumi delle province dipendono dal tesoro:** quanto una provincia può comprare dipende dal tesoro del suo Stato (10% al mese). Un tesoro ricco compra più cibo e più spezie, uno povero ne compra meno, indipendentemente dall'economia della provincia. È la causa più probabile dell'aumento delle crisi di cereali con il sottopasso 1 (§2.5).

### 4.2 Perché il sottopasso si ferma qui

Per correggere le incoerenze bisogna decidere **chi è il venditore e chi il compratore** quando non sono lo Stato. Il modello oggi non ha un soggetto economico privato al di fuori dei mercanti. Le alternative cambiano insieme quattro sistemi:
- il mercato interno (`goods.cpp`);
- i mercanti (`merchants.cpp`);
- la rete senza mercanti (`trade.cpp`);
- la politica commerciale;

e circa 40 test di conservazione e di pagamento. La richiesta dice: non inventare popolazione, non introdurre una tassa solo per togliere denaro, mantenere la conservazione e fermarsi al confine se il sottopasso non si completa in sicurezza. **La scelta del modello è una decisione di progetto**, e non va presa da sola dentro un ribilanciamento.

### 4.3 Opzioni

**A. Economia privata esplicita per Stato.** È la soluzione consigliata.
- **Il soggetto:** un conto per Stato, nella sua valuta, aggregato come le case mercantili: produttori e consumatori delle sue province, non persone.
- **Vendite:** il ricavato va al conto privato. Lo Stato preleva un **diritto di mercato**, sul modello di alcabala e gabelle: la base è il valore venduto dalle sue province, il beneficiario è lo Stato titolare, il trasferimento è contato una volta.
- **Acquisti:** si pagano dal conto privato, con un budget legato al conto privato invece che al tesoro.
- **Chiusura del circuito, da decidere:** le spese dello Stato già destinate fuori dal modello (corte, amministrazione, riscossione, manutenzione) diventano entrate del conto privato del proprio Stato, così il destinatario esiste. Va deciso anche il capitale privato iniziale.
- **Pro:** contabilità completa e simmetrica; Kotte si arricchisce nella sua economia privata e non nel tesoro; il cibo dipende dall'economia della provincia.
- **Contro:** è il cambiamento più ampio (quattro sistemi e i loro test) e la nuova grandezza va tarata.

**B. Quota del produttore, minima.**
- **Vendite:** lo Stato incassa solo il diritto di mercato sulle vendite delle sue province. Il resto è reddito dei produttori, fuori dal modello.
- **Acquisti:** restano pagati dallo Stato, come approvvigionamento pubblico.
- **Pro:** tocca solo le regolazioni; Kotte e Vijayanagara cambiano subito; i test di pagamento si adattano facilmente.
- **Contro:** è **asimmetrica**, perché lo Stato paga tutto ciò che compra ma incassa solo una parte di ciò che vende, e lascia l'accoppiamento tra tesoro e cibo.

**C. Economia privata implicita da entrambi i lati.**
- **Come funziona:** gli Stati non pagano e non incassano più per le merci; il budget d'acquisto dipende dallo sviluppo della provincia.
- **Contro:** il denaro dei consumatori arriverebbe da fuori del modello e quello dei produttori uscirebbe. I mercanti sarebbero finanziati da una fonte illimitata, e il loro accumulo (§3.2) peggiorerebbe. È sconsigliata.

**Raccomandazione:** l'opzione A, preceduta da una decisione esplicita su due punti:
- se le spese dello Stato devono fluire nell'economia privata;
- con quale capitale privato iniziale.

Il diritto di mercato andrebbe tarato con `--report`, insieme ai test di conservazione estesi al conto privato.

## 5. Sottopassi non eseguiti

**Investimenti dell'IA (sottopasso 3).** La richiesta lo vuole dopo la validazione di spese **e commercio**. La diagnosi resta quella di P0.2.1:
- la regola dei 240 mesi su un rientro di 144 × (1 + 0,5 × punti oltre la base) mesi;
- con la manutenzione il rendimento netto di un punto scende, e il blocco arriva prima (investimenti −40%, §2.4).

Va riprogettato in base al nuovo valore di un punto, che dipende dall'esito del sottopasso 2.

**Credito, prezzi, crisi (§7 della richiesta).** Non toccati: credito ancora a 0 e livello dei prezzi fermo, come previsto. Nessuna modifica della formula dei prezzi.

**Dazi protettivi (§8).** Non toccati. La concentrazione delle crisi commerciali tra gennaio e marzo resta: 81–85% (§2.4).

## 6. Test eseguiti e non eseguiti

**Eseguiti:**
- `ctest` completo: 629 su 629 in baseline, 630 su 630 dopo il sottopasso 1 e la strumentazione, sia in `ci` sia in `release`;
- test mirati: `EconomyBalance.*` (11 su 11); `Integration.MoneyReport*` e `Merchants.*` (20 su 20 insieme);
- simulazioni: 2, 10 e 50 anni, seed 1444 e 7, baseline e sottopasso 1, più 2 e 50 anni con la traccia dei mercanti.

**Non eseguiti:**
- simulazioni di 100 anni: la richiesta le riserva alla validazione finale, con i sottosistemi stabilizzati, e non lo sono;
- CI remota: il push di P0.1.2 è fallito per le credenziali;
- prove con il gioco grafico: non autorizzate.

**Non verificabili con gli strumenti attuali:**
- assenza di NaN e overflow nei valori interni dei mercati. Le quantità monetarie sono interi a 64 bit e i report non mostrano valori anomali, ma non è una verifica;
- salvataggio e caricamento su 50–100 anni: `aeternum_sim` non salva. È verificato solo nei test, su orizzonti brevi.

## 7. Limiti residui e tre problemi economici prioritari

1. **Il commercio accredita il valore lordo agli Stati e lega i consumi al tesoro** (§4). Senza questa correzione Kotte e Vijayanagara restano tra i più ricchi, e le carenze dipendono dalla ricchezza dello Stato e non da quella delle province. Serve la decisione su A, B o C.
2. **Gli impieghi del denaro si spengono:** gli investimenti dell'IA calano di 8 volte in 50 anni (§2.4, §5). È l'unico impiego volontario, e senza di esso l'avanzo, oggi al 41% delle entrate fiscali, resta in cassa: il tesoro mediano vale 20 anni di entrate.
3. **Il margine dei mercanti è il 50% delle vendite e non hanno uscite proprie** (§3.2). Il capitale dei mercanti cresce di 55 volte in 50 anni. Va affrontato insieme al sottopasso 2, perché il margine dipende dal prezzo d'acquisto pagato all'esportatore, e con i dazi (§8), che oggi azzerano i flussi a gennaio.

## 8. File modificati in questa fase

**Spese:**
- `data/rules/economy.json`;
- `src/sim/simulation.hpp` (`Ledger::collection`, `upkeep`);
- `src/sim/economy.hpp` e `economy.cpp` (regole, `add_costs`, `point_costs`, `forecast*`, traccia);
- `src/sim/save.hpp` e `save.cpp` (formato 16 e migrazione);
- `src/game/economy_card.cpp`;
- `src/ui_rml/hud_view.cpp`.

**Strumentazione dei mercanti:**
- `src/sim/simulation.hpp` (`Merchant::trace`, `trace_capital`);
- `src/sim/merchants.cpp`;
- `src/sim/policy.cpp`;
- `src/sim/money_report.hpp` e `money_report.cpp`.

**Test:** `tests/test_economy_balance.cpp`.

**Documentazione:**
- `docs/economy.md`;
- `docs/audit/ECONOMY_DIAGNOSTICS.md` (aggiornamento);
- questo file.

**Dati:** `artifacts/economy-rebalancing/`, nuova.

Nessun commit e nessun push. Nessun file preesistente eliminato o sovrascritto tra gli artefatti.

## 9. P0.3.2: economia privata per Stato e contabilità del commercio

**Stato:** implementata e validata. Dati in `artifacts/economy-rebalancing/step2/` (2, 10 e 50 anni, seed 1444 e 7, `ctest`). Investimenti dell'IA, dazi dell'IA e sistema militare **non toccati**.

### 9.1 Architettura: chi rappresenta che cosa

| Soggetto | Che cosa rappresenta | Dove vive il suo denaro |
|---|---|---|
| **Tesoro** | lo Stato | `CountryEconomy::treasury` |
| **Economia privata** (nuova) | produttori, vettori e consumatori delle province di uno Stato, **un solo aggregato** come le case mercantili; non è una popolazione | `CountryEconomy::private_money`, nella valuta dello Stato |
| **Mercanti** | case, gilde e compagnie | `Merchant::capital` |
| Banchieri | chi presta allo Stato | fuori dal modello, come prima |

Non sono state introdotte classi sociali, popolazioni o entità produttive nuove.

| Flusso | Chi paga | Chi riceve | Base | Codice |
|---|---|---|---|---|
| Vendita dentro un mercato | economia privata del compratore | economia privata del venditore | prezzo del mercato | `goods.cpp` |
| Vendita a un mercante | il mercante | economia privata dell'esportatore: prezzo **e trasporto**, perché i vettori sono la sua gente | valore di mercato dell'esportatore | `merchants.cpp` |
| Acquisto da un mercante | economia privata dell'importatore | il mercante | valore di mercato dell'importatore | `merchants.cpp` |
| **Diritto di mercato** (nuovo) | economia privata del venditore | tesoro del suo Stato | 10% di ciò che le sue province vendono, dentro il mercato e ai mercanti | `goods.cpp`, `merchants.cpp`, `trade.cpp` |
| Dazi | il mercante | tesoro dello Stato di frontiera | invariati | `merchants.cpp` |
| Contratti di fornitura | **tesoro** del committente: lo Stato è davvero il compratore | il mercante | invariati | `merchants.cpp` |
| Spese mensili | tesoro | economia privata dello stesso Stato | corte, amministrazione, riscossione, manutenzione, esercito, rinforzi | `economy.cpp` `close_month` |
| Interessi | tesoro | banchieri, fuori dal modello | invariati | `economy.cpp` |
| Investimenti, reclutamento, comandanti | tesoro | economia privata: costruttori, reclute, ufficiali | invariati | `spend_on_people` |
| Rimborso di un addestramento annullato | economia privata, al più ciò che ha | tesoro | 50% del prezzo | `military.cpp` |
| **Capitale iniziale** (nuovo) | tesoro | economia privata | vedi §9.2 | `goods.cpp` `install_goods` |
| Doni, guerra civile, bancarotta | invariati: escono o entrano nel modello come prima | | | |

**Ogni voce è stata verificata singolarmente:**
- le spese pagate alla gente dello Stato passano per `spend_on_people`, che scrive lo stesso importo, convertito una volta, nei due conti;
- gli interessi restano verso i banchieri;
- i doni restano un'uscita: vanno alla corte di un altro Stato, non a privati, e questa fase non li tocca;
- senza la sezione `private_economy` in `goods.json` tutto funziona come prima, compreso lo studio `aeternum_sim economy`.

### 9.2 Formule e parametri (`goods.json`, `markets.private_economy`)

I parametri stanno in `goods.json` e non in `economy.json` perché i mercati leggono solo quel file: è coerente con l'architettura esistente.

| Parametro | Valore | Regola |
|---|---:|---|
| `market_dues` | 0,10 | diritto di mercato sulle vendite delle province. È una scelta di progetto, sul modello di alcabala e gabelle; nei dati non c'è un'aliquota storica |
| `purchase_budget_of_money` | 0,50 | in un mese l'economia privata spende al più metà del suo denaro. Il budget sostituisce il vecchio 10% del tesoro, e il conto non scende mai sotto zero |
| `start_months_of_expected_purchases` | 3 | capitale iniziale = 3 × `expected_purchases`, cioè la domanda della gente delle province non coperta dalla propria produzione, a prezzi base, d.c. al mese |
| `start_max_share_of_treasury` | 0,50 | il trasferimento è al più metà del tesoro |

**Misura prima della scelta** (`Integration.PrivateEconomyStartMeasures`, 1444):

| Misura | Valore |
|---|---:|
| Acquisti mensili attesi: mediana | 0,525 d.c. |
| Acquisti mensili attesi: 90° percentile | 3,75 d.c. |
| Tesoro in mesi di acquisti attesi: minimo | 6,7 |
| 10° percentile | 9,0 |
| Mediana | 14,4 |
| 90° percentile | 21,4 |

Con 3 mesi il trasferimento è al più il 45% di un tesoro, in mediana il 21%. **Nessuno Stato raggiunge il tetto e nessun tesoro diventa negativo**, quindi non è servita una formula alternativa.

**Avvio:** in totale 1.174 d.c. passano dai tesori (da 4.797 a 3.622) alle economie private. Ogni Stato ha un importo diverso, proporzionale alla sua domanda. L'importo resta in `CountryEconomy::private_start`, salvato e mostrato nella scheda Economia («avviata con …»).

**Casi limite:**

| Caso | Comportamento |
|---|---|
| Economia senza denaro | le richieste vengono ridotte in proporzione al budget; ciò che manca resta domanda insoddisfatta e il valore non pagato è registrato (`refused_dc`). Nessun saldo negativo, nessun prestito automatico, nessuna merce dal nulla |
| Provincia in eccedenza | vende la scorta oltre un mese di consumo, come prima; incassa la sua economia, il diritto va allo Stato |
| Provincia dipendente dalle importazioni | compra dentro il mercato e dai mercanti con lo stesso budget privato |
| Mercanti | comprano dall'economia esportatrice, pagano a lei il trasporto, rivendono all'importatrice; il margine resta loro |
| Carenza di cereali | come prima, `supply_permille` riduce le entrate della provincia; il tesoro non paga il cibo |

### 9.3 Strumentazione

**Report:**
- per ogni Stato e periodo, il conto privato con inizio e fine, le cause, il residuo, la valutazione, gli acquisti rifiutati e il capitale iniziale;
- per il mondo, i conti privati per causa, i conti negativi e una tabella del **denaro del mondo** (Stati + privati + mercanti);
- `reconciled()` richiede anche i conti privati.

**Cause nuove:**

| Conto | Cause |
|---|---|
| Tesoro | `taxes_and_production`, `interest`, `state_spending`, `market_dues`, `private_start` |
| Economia privata | le stesse con il segno opposto, più `goods_in_market` e `goods_with_merchants` |

Con l'economia privata il tesoro non ha più `goods_*`.

### 9.4 Test

**Nuovi** (`tests/test_private_economy.cpp`, 7 test, più la misura in `test_economy_integration.cpp`):

| Test | Che cosa verifica |
|---|---|
| `StartIsPaidByTheTreasuryWithoutMakingMoney` | tesoro + privato invariato per ogni Stato; tetto; importo uguale alla formula; più di 50 importi diversi |
| `GoodsAreBoughtAndSoldByThePeopleAndTheStateGetsItsDues` | nessuna causa `goods_*` sui tesori; diritti di mercato e spese uguali e opposti nei due conti; conti mai negativi |
| `StateSpendingOnItsPeopleIsTheirIncome` | la spesa uguale alle voci del mese; gli interessi fuori dal modello; ogni variazione dei due conti con la sua causa; un investimento non perde denaro |
| `MerchantsKeepTheirMarginAndNothingIsLost` | in 13 mesi, quello che la gente e i tesori (contratti) pagano ai mercanti è uguale al guadagno dei mercanti più i dazi, entro l'arrotondamento; `trade` = vendite − acquisti − trasporto − dazi |
| `NoMoneyNoPurchasesAndTheShortageIsTheProvinces` | senza denaro nessun acquisto: carenza, `supply_permille` sotto 1000, rifiuto registrato, tesoro intatto, denaro totale invariato. Con il denaro, il compratore paga esattamente ciò che il venditore e il suo Stato ricevono, con il diritto al 10% |
| `SavesKeepThePrivateEconomiesAndOldSavesStartThemOnce` | salvataggio e caricamento con lo stesso checksum dopo 4 mesi; un salvataggio senza economie private le avvia una sola volta dal tesoro |
| `DeterministicAndTheTransfersCancelOut` | stesso checksum con due simulazioni; in 2 anni ogni trasferimento tra settori si annulla **esattamente** e la variazione del denaro del mondo è la somma delle cause di tutti e tre i settori |

**Adattati al nuovo compratore**, con la stessa verifica:
- `Goods.TradeMovesGoodsAndMoneyWithoutCreatingEither`: il denaro dei compratori è sul conto privato;
- `Merchants.SaveLoadMigrationAndReproducibility`: capitale della compagnia = il massimo tra un decimo del tesoro e il minimo, come nella scheda;
- `Integration.MoneyReportReconcilesAndChangesNothing`: le merci sono cause dei conti privati.

**Suite:** 638 su 638 in `ci` (warning trattati come errori) e in `release`.

**Salvataggi:** formato 16, non ancora rilasciato, ampliato con `private_money`, `private_start` e `economy.private_economy`. Un salvataggio di formato 15 o precedente viene caricato e avviato da `install_goods`.

### 9.5 Risultati (osservati; seed 1444, con il seed 7 tra parentesi)

**Conservazione:**
- ogni tesoro, ogni conto privato e ogni capitale mercantile è riconciliato in ogni anno di ogni esecuzione;
- conti privati negativi: 0;
- errori di script: 0;
- acquisti rifiutati in 50 anni: 4 d.c. (0 con il seed 7).

| Misura (50 anni) | Baseline | Sottopasso 1 | **P0.3.2** |
|---|---:|---:|---:|
| Tesori degli Stati alla fine | 269.479 | 194.852 | **229.783** (226.990) |
| Tesoro mediano, anni di entrate fiscali | 28,8 | 20,2 | **26,7** (26,8) |
| 10° / 90° percentile | 12,3 / 47,6 | 6,3 / 38,0 | **14,5 / 30,3** |
| Massimo | 179 | 168 | **43** |
| Economie private alla fine | — | — | **366.121** (366.030) |
| Capitale dei mercanti | 25.832 | 24.283 | 27.242 (26.810) |
| Denaro del mondo alla fine | 295.311 | 219.135 | **623.146** (619.829) |
| Diritti di mercato agli Stati | — | — | 8.086 |
| Dazi | 3.891 | 3.730 | 4.399 |
| Kotte: tesoro e rango | 6.955, 2° | 6.227, 2° | **2.149, 23°** |
| Vijayanagara: tesoro e rango | 5.016, 7° | 5.111, 3° | **1.105, 64°** |
| Stati in cui dazi e diritti superano i conti fiscali netti | — | — | **0** |
| Crisi di approvvigionamento | 165 (166) | 130 (228) | **104** (177) |
| Crisi commerciali, quota tra gennaio e marzo | 380, 81% | 395, 85% | 351, 83% (278, 80%) |
| Investimenti dell'IA per decennio (migliaia) | 22,7 → 1,6 | 12,7 → 1,5 | 16,5 → 0,2 |
| Bancarotte, debiti, tesori negativi | 0 | 0 | 0 |

**A 2 e 10 anni:**
- tesoro mediano 1,50 e 3,60 anni di entrate (baseline 1,73 e 3,60);
- crisi di approvvigionamento 3 e 38 (baseline 6 e 26), con il seed 7 32 a 10 anni (baseline 32).

**Kotte:**
- **tesoro, 50 anni:** conti fiscali netti +1.563, diritti di mercato +739;
- **economia privata:** incassa +6.836 dal commercio, quasi tutto spezie.

Gli Stati più ricchi ora sono quelli con l'economia fiscale più grande (Hafsidi, Ashikaga, Francia, Khmer, Ungheria, Lituania), non quelli dentro il riquadro delle spezie.

**Prestazioni:** 50 anni con report in 252 s, contro 327 s del sottopasso 1, con due esecuzioni in parallelo; nessuna regressione.

### 9.6 Valutazione rispetto ai criteri

| Criterio | Esito |
|---|---|
| Liquidità iniziale spiegabile e finanziata | **sì**: dal tesoro, proporzionale alla domanda, con tetto, registrata |
| Vendite e acquisti contabilizzati dai soggetti corretti | **sì** |
| Gli Stati non ricevono più il valore lordo delle vendite private | **sì**: solo il 10% di diritti; in nessuno Stato superano i conti fiscali |
| Margini dei mercanti, nessun accumulo inspiegato | **sì**: capitale riconciliato per causa. Il margine resta alto, ma è un problema di prezzi e non di contabilità |
| Ogni trasferimento riconciliato | **sì**, esatto al millesimo tra i settori |
| Nessuna regressione grave dei beni essenziali | **sì**: crisi di approvvigionamento −37% con il seed 1444. Con il seed 7 sono +7% sulla baseline e −22% sul sottopasso 1 |
| Risultati documentati e riproducibili | **sì**: checksum nei registri |

### 9.7 Problemi aperti (non risolti in questa fase)

1. **Il denaro del mondo cresce quanto le entrate fiscali.**
   - **Il fatto:** tasse e produzione nascono da formule, come sempre, mentre ora le spese dello Stato, che prima uscivano dal modello, restano all'economia privata. Il denaro del mondo passa da 5.242 a 623.146 d.c. in 50 anni, e l'economia privata ne tiene il 59%.
   - **Non è creazione inspiegata:** ogni millesimo è attribuito a `taxes_and_production`.
   - **Che cosa rivela:** il circuito non è chiuso, perché **le tasse non vengono prelevate dall'economia privata**. Chiuderlo (tasse e produzione come trasferimenti dall'economia privata, limitati dalla sua liquidità) fermerebbe la crescita, ma cambia il fisco ed è una decisione di progetto.
   - **Effetto attuale:** il budget privato è quasi sempre sufficiente (rifiuti ~0), quindi la liquidità oggi non limita i consumi.
2. **Il tesoro mediano sale a 26,7 anni di entrate,** perché lo Stato non paga più il cibo della sua gente (−21,5 mila su 50 anni nel sottopasso 1). Gli investimenti dell'IA si spengono ancora di più: 212 d.c. nell'ultimo decennio. È il sottopasso 3.
3. **Le crisi commerciali restano concentrate a gennaio** (80–83%): il sottopasso dei dazi non è stato fatto.
4. **Il margine dei mercanti** resta circa il 50% delle vendite. Dipende dal divario di prezzo tra mercati e non è stato toccato.

**Non verificati:** assenza di NaN e overflow nei valori interni (non osservabile; gli importi sono interi a 64 bit); salvataggio e caricamento su 50 anni; 100 anni, che sono rinviati come richiesto.

### 9.8 File di P0.3.2

**Codice:**
- `src/sim/simulation.hpp`: `private_money`, `private_start`, `GameState::private_economy`, `trace_private`, `spend_on_people`, traccia privata e rifiuti;
- `src/sim/simulation.cpp`: checksum;
- `src/sim/goods.hpp` e `goods.cpp`: regole, `expected_purchases`, budget e regolamento privato, diritti, avvio;
- `src/sim/merchants.cpp`: regolamento privato e diritti;
- `src/sim/trade.cpp`: lo stesso, senza mercanti;
- `src/sim/economy.cpp`: spese verso il privato, investimenti;
- `src/sim/military.cpp`: reclutamento, rimborso, comandanti;
- `src/sim/save.cpp`: campi, migrazione;
- `src/sim/money_report.hpp` e `money_report.cpp`;
- `src/game/economy_card.cpp`.

**Dati:** `data/rules/goods.json`.

**Test:**
- `tests/test_private_economy.cpp`, nuovo, e `tests/CMakeLists.txt`;
- `tests/test_economy_integration.cpp`;
- `tests/test_goods.cpp`;
- `tests/test_merchants.cpp`.

**Documentazione:** `docs/goods.md`, `docs/economy.md`, questo file e `docs/audit/ECONOMY_DIAGNOSTICS.md`.

**Dati delle prove:** `artifacts/economy-rebalancing/step2/`, nuova.

## 10. P0.3.3: chiusura del circuito fiscale

**Stato:** implementata e validata. Il circuito fiscale è chiuso e la conservazione monetaria è dimostrata. Resta però aperto il prosciugamento del settore privato (§10.6), che dipende dagli impieghi del tesoro e non dalla contabilità.

**Dati:** `artifacts/economy-rebalancing/step3/`, con 2, 10 e 50 anni, seed 1444 e 7, le prove `probe*` e `ctest`.

**Non toccati:** investimenti dell'IA, dazi dell'IA, sistema militare, costruzioni.

### 10.1 Entrate dello Stato, voce per voce (dal codice)

| Voce | Che cos'è | Chi paga | Trattamento |
|---|---|---|---|
| `Ledger::tax` | **imposte**: dipende da sviluppo, livello delle tasse, politica interna (`political_tax`), stabilità, approvvigionamento; vi si applica la riscossione del 15% | la gente delle province | **ora trasferimento** dall'economia privata al tesoro |
| `Ledger::production` | rendita dello Stato sulla produzione delle province: dipende da sviluppo, costa, stabilità, approvvigionamento, ma **non** dal livello delle tasse né dalla politica | nessuno nel modello | resta **creazione** dichiarata (`production`) |
| Diritti di mercato | 10% delle vendite delle province | economia privata del venditore | trasferimento, invariato (P0.3.2) |
| Dazi | sulle merci tra Stati | mercanti | trasferimento, invariato |
| Dividendi, canoni | dalle compagnie e dai concessionari | mercanti | trasferimento, invariato |
| Prestiti dei banchieri, bancarotta | | banchieri | creazione, invariata |
| Interessi, rimborsi | | Stato → banchieri | distruzione, invariata |

**Perché solo le imposte.** La scelta è stata misurata prima di implementarla, sui dati di `step2` a 50 anni, seed 1444:
- l'economia privata riceveva circa 398 mila d.c. (spese e investimenti) e ne spendeva circa 32 mila per il commercio;
- prelevare **anche** la produzione, circa 217 mila, le avrebbe tolto circa 250 mila d.c. più di quanto riceve, e il commercio si sarebbe fermato;
- con le sole imposte, circa 401 mila, il conto resta vicino al pareggio, e quello che misura il modello è il prelievo fiscale vero.

### 10.2 Meccanismo e formule

**Il giorno di chiusura del mese**, ordine dei sistemi: `economy`, `markets`, `finance`, `trade_policy`, `crises`, `ai_economy`.

1. **`close_month`** (economia):
   - `treasury += production − interest`, con le cause `production` (creazione) e `interest` (distruzione);
   - `spend_on_people(state_spending)`, lo stesso importo dal tesoro al privato;
   - `tax_pending = to_national(Ledger::tax)`.
2. **`markets`**: la gente compra con il suo budget (al più la metà del denaro privato).
3. **`collect_taxes`**, alla fine dello stesso sistema dei mercati:
   - `paid = clamp(private_money, 0, tax_pending)`;
   - `private −= paid`, `treasury += paid` (causa `taxes` nei due conti);
   - `uncollected = due − paid` va in `last_month.uncollected` (in d.c.) e nella traccia (nella valuta);
   - `tax_pending = 0`.

**Controllo del disavanzo:** in `close_month` usa `treasury + tax_pending`, quindi le imposte in sospeso contano come entrata e un ammanco emerge il mese successivo.

**Imposte non riscosse:**
- sono **perse**, non arretrate: la gente non resta indebitata;
- sono registrate in `Ledger::uncollected`, e `income() = tax + production − uncollected`;
- la scheda Economia e l'HUD mostrano «Tasse non riscosse».

**Perché la riscossione dopo i mercati** (misurato con la prova a 10 anni, seed 1444):

| Quando si riscuote | Crisi di approvvigionamento | Acquisti rifiutati |
|---|---:|---:|
| Prima dei mercati (stesso giorno) | 66 | fino a 4.700 d.c. l'anno |
| **Dopo i mercati** | **40** | fino a 2.900 d.c. l'anno |

Con la riscossione prima, la gente pagava e poi non poteva comprare: una carenza dovuta solo all'ordine dei sistemi, quella che il brief chiede di evitare. Con la riscossione dopo, le carenze sono al livello dello step 2 (38).

**Aliquote:** nessuna è stata modificata.

**Salvataggi:**
- `last_month` ha un elemento in più, `uncollected`;
- il formato 16, non ancora rilasciato, è stato ampliato, e un salvataggio precedente lo legge a 0;
- `tax_pending` vale sempre 0 tra un giorno e l'altro, quindi non si salva e non entra nel checksum.

### 10.3 Classificazione delle cause e report

`money_kind(causa)` classifica ogni causa:

| Tipo | Cause |
|---|---|
| **Trasferimento** tra tesori, conti privati e mercanti | `taxes`, `state_spending`, `market_dues`, `private_start`, merci (`goods_*`), `customs`, `supply_contracts`, dividendi, capitale delle compagnie, quote delle gilde, canoni, `finance_*`, `payment_*`, `trade` dei mercanti; con l'economia privata anche `investment`, `recruitment`, `commander_hire`, `recruitment_refund` |
| **Creazione** | `production`, `loan`, `forced_loan`, `bankruptcy_write_off`, `accounts` (solo senza economia privata) |
| **Distruzione** | `interest`, `loan_repaid`, `gift`, `civil_war`; senza economia privata anche investimenti, reclutamento e comandanti |
| **Valutazione** | i cambi annuali |

**Per Stato e anno, il report riporta:**
- imposte dovute (`accounts_dc.tax`), riscosse (`causes_dc.taxes`) e non riscosse (`accounts_dc.uncollected`);
- variazione del tesoro e del conto privato, ciascuno riconciliato con le sue cause;
- creazione e distruzione dello Stato (`created_dc`, `destroyed_dc`).

**Per il mondo e anno, il report riporta:**
- denaro totale iniziale e finale;
- creato, distrutto, arrotondamento dei trasferimenti, valutazione, cause non classificate;
- `unexplained`, cioè il residuo;
- imposte dovute, riscosse e non riscosse, e gli Stati senza liquidità sufficiente.

**Precisione numerica e discrepanze:**
- il **residuo non spiegato** deve essere esattamente 0;
- l'**arrotondamento dei trasferimenti** è la somma, sui tre settori, delle cause di trasferimento: non è zero solo per le conversioni tra valute diverse, al più mezzo millesimo per conversione.

### 10.4 Test

**Nuovo:** `PrivateEconomy.TaxesArePaidByThePeopleAsFarAsTheyCan`, su due Stati sintetici. Verifica:
- dovuto = riscosso + non riscosso, al millesimo nella valuta;
- causa `taxes` uguale e opposta nei due conti;
- conto privato mai negativo e `tax_pending` a 0;
- conto della gente svuotato quando non basta;
- la perdita visibile in `income()`;
- l'unico denaro nuovo è la produzione.

**Ampliati:**
- `StateSpendingOnItsPeopleIsTheirIncome`: produzione esterna, imposte uguali e opposte, dovuto = riscosso + non riscosso;
- `DeterministicAndTheTransfersCancelOut`: `taxes` tra i trasferimenti esatti, nessuna causa non classificata, residuo 0, arrotondamento ≤ 5 d.c. l'anno, creazione positiva.

**Adattati:**
- `EconomyBalance.CollectionAndUpkeepAreCountedOnce`: un salvataggio di formato 15 aveva 7 voci;
- `Goods.PreexistingEconomyStillWorks`: l'effetto delle carenze di beni sul reddito si misura sul reddito **dovuto**; la parte non riscossa per liquidità è registrata a parte (`taxes_uncollected_permille_of_income` = 98, cioè il 9,8% a 5 anni).

**Suite:** 639 su 639 in `ci` (warning trattati come errori) e in `release`.

### 10.5 Risultati (seed 1444, con il seed 7 tra parentesi)

**Conservazione:**
- ogni tesoro, conto privato e capitale mercantile è riconciliato in ogni anno;
- residuo non spiegato **0** in ogni anno di ogni esecuzione;
- cause non classificate: 0;
- arrotondamento dei trasferimenti: −2,9 d.c. in 50 anni (−2,3);
- conti negativi: 0; bancarotte: 0;
- errori di script: 0.

| Misura (50 anni) | Step 2 | **P0.3.3** |
|---|---:|---:|
| Denaro del mondo alla fine | 623.146 | **219.479** (219.483) |
| di cui creato (produzione) | — | 214.203 (214.165) |
| Tesori degli Stati | 229.783 | **154.468** (154.410) |
| Tesoro mediano, anni di entrate | 26,7 | **14,0** (14,2) |
| 10° / 90° percentile | 14,5 / 30,3 | 8,2 / 27,2 |
| Economie private alla fine | 366.121 | **36.809** (38.012) |
| Conto privato mediano, anni di entrate dello Stato | 21,1 | **0,00** |
| Capitale dei mercanti | 27.242 | 28.202 (27.061) |
| Imposte riscosse / dovute | — | **82,2%** (83,3%) |
| Imposte non riscosse per decennio | — | 10,3 / 11,7 / 20,8 / 21,6 / 22,0% |
| Stati che non pagano tutte le imposte in un anno (primo, massimo, ultimo) | — | 193 / 219 / 219 su 259 |
| Acquisti rifiutati per mancanza di denaro | 4 | **84.781** (82.254) |
| Crisi di approvvigionamento | 104 (177) | **112** (95); baseline 165 (166) |
| Crisi commerciali, quota tra gennaio e marzo | 351, 83% | 319, 82% |
| Kotte: tesoro e rango | 2.149, 23° | 1.806, 20° |
| Vijayanagara: tesoro e rango | 1.105, 64° | 1.015, 40° |
| Investimenti dell'IA per decennio (migliaia) | 16,5 → 0,2 | 12,5 → 0,07 |

**A 10 anni:**
- denaro del mondo 40.241 (step 2: 106.740);
- imposte riscosse 89,6% (90,3%);
- crisi di approvvigionamento 40 (45), contro 38 (32) dello step 2 e 26 (32) della baseline.

**A 2 anni:** imposte riscosse 87,2%; crisi di approvvigionamento 16.

**Determinismo:** il checksum a 10 anni con il seed 1444 è identico tra la build `ci` (prova) e la `release` (`596095e8229d7587`).

**Prestazioni:** 50 anni con report in 282 s (step 2: 252 s), con due esecuzioni in parallelo; differenza entro il rumore.

### 10.6 Valutazione e problemi aperti

**Raggiunto:**
- le imposte sono trasferimenti effettivi, mai doppi, mai sotto zero, con dovuto, riscosso e non riscosso distinti;
- il denaro del mondo cambia **solo** per creazioni e distruzioni dichiarate: produzione, prestiti, interessi, doni, guerre civili;
- nessuna regressione grave dei beni essenziali.

**Problema principale (non contabile): lo Stato prosciuga il settore privato.**
- **Il meccanismo:** imposte e produzione valgono circa 1,7 volte ciò che lo Stato restituisce in spese, che sono il 58% delle entrate. Il resto si ferma nel tesoro, e con il seed 1444 l'unico impiego volontario, gli investimenti, scende a 72 d.c. nell'ultimo decennio.
- **L'effetto:** il denaro esce dalla circolazione. A 50 anni il conto privato mediano è vuoto, il 22% delle imposte non si riscuote e gli acquisti rifiutati valgono 85 mila d.c.
- **Le carenze non peggiorano**, perché la gente compra prima di pagare. Ma i consumi non essenziali e il commercio sono frenati dalla liquidità.
- **La cura** non è cambiare le aliquote: è dare al tesoro impieghi che rimettano il denaro in circolazione, cioè investimenti e costruzioni (sottopasso 3), oppure decidere la sorte della rendita di produzione (vedi sotto).
- **Non è una contrazione monetaria inspiegata:** il denaro del mondo cresce, come la produzione, e la sua distribuzione è misurata in ogni anno.

**Altri limiti:**
- **La rendita di produzione** resta l'unica creazione continua. Se debba essere un'imposta, una rendita demaniale con un costo, o essere ridotta, è una decisione di progetto: per ora la quantità è misurata e dichiarata.
- **L'avvio dell'economia privata** (3 mesi di acquisti attesi) è stato tarato prima che pagasse le imposte. Nei primi anni 193 Stati non le pagano per intero. Ritarare il capitale iniziale, misurando prima, è possibile ma non è stato fatto, per non toccare parametri già validati senza una misura dedicata.
- **Crisi commerciali a gennaio** (82%) e **margine dei mercanti**: invariati.

**Non verificati:**
- 100 anni: rinviati come richiesto;
- NaN e overflow nei valori interni: non osservabili;
- salvataggio e caricamento su orizzonti lunghi.

### 10.7 File di P0.3.3

**Codice:**
- `src/sim/simulation.hpp`: `Ledger::uncollected`, `income()`, `CountryEconomy::tax_pending`, `Trace::uncollected_national`;
- `src/sim/economy.hpp` e `economy.cpp`: `close_month`, `collect_taxes`;
- `src/sim/goods.cpp`: `collect_taxes` nel sistema dei mercati;
- `src/sim/save.cpp`: `uncollected` in `last_month`;
- `src/sim/money_report.hpp` e `money_report.cpp`: `money_kind`, imposte, denaro del mondo, residuo;
- `src/game/economy_card.cpp` e `src/ui_rml/hud_view.cpp`: «Tasse non riscosse».

**Test:**
- `tests/test_private_economy.cpp`;
- `tests/test_economy_balance.cpp`;
- `tests/test_goods.cpp`.

**Documentazione:**
- `docs/economy.md`;
- questo file;
- `docs/audit/ECONOMY_DIAGNOSTICS.md`.

## 11. P0.3.5: robustezza numerica, integrità dei salvataggi, simulazioni lunghe

**Stato:** validata.

**Che cosa è cambiato:**
- solo protezioni tecniche e strumenti di verifica;
- **nessun** cambiamento di bilanciamento o di meccanica;
- tutti i checksum delle simulazioni sono identici a `step3` (§11.5).

**Dati:** `artifacts/economy-rebalancing/robustness/`.

### 11.1 Rappresentazione numerica (verificata nel codice)

| Grandezza | Tipo | Note |
|---|---|---|
| Denaro (tesori, conti privati, capitali, prestiti, contratti, voci dei conti) | `Money` = `int64`, millesimi | nessun NaN possibile |
| Quantità di merci | `Quantity` = `int64`, millesimi di unità | |
| Prezzi, cambi, valore intrinseco | `int64`, milionesimi | |
| Prodotti intermedi | `__int128` (`Wide`) in `cost_of`, mercanti, budget; `muldiv` saturante | |
| Sviluppo, stabilità, credibilità, approvvigionamento | interi (millesimi dove serve) | |
| Velocità di marcia (`Regiment`, `Army::km_per_day`) | **`double`** | gli unici valori in virgola mobile dello stato; vengono dalle regole e si salvano con precisione completa |
| Regole | `double` nel JSON | convertite in interi al caricamento |
| Distanze tra mercati | calcolate in `double` | `asin` già protetto da `min(1, ·)` |

Nello stato monetario non esistono valori non finiti: il rischio reale sono l'overflow, la saturazione silenziosa e i valori non validi provenienti da regole o salvataggi.

**Margine dopo 100 anni:** il saldo più grande è di 11.542 d.c., circa 2^23,5 millesimi, contro 2^63. Il margine è di circa 10^12 volte.

### 11.2 Problemi trovati e corretti (con prova)

| # | Problema | Prova | Correzione | Effetto sui risultati |
|---|---|---|---|---|
| 1 | `mul()` (`economy.cpp`) moltiplicava `a × permille` in `int64` senza protezione: un prodotto oltre `int64` è comportamento non definito | `monthly_interest(regole, INT64_MAX)` passa da `mul` | prodotto in `__int128`, risultato saturato come `muldiv` | **nessuno**: dentro l'intervallo il risultato è identico, e i checksum coincidono |
| 2 | `cost_of()` (`goods.cpp`) convertiva in `int64` un quoziente a 128 bit senza saturazione: oltre `int64` restavano i bit bassi, un valore sbagliato | `cost_of(INT64_MAX, INT64_MAX)` | saturazione al massimo | nessuno: checksum identici |
| 3 | Le 10 funzioni che convertono le regole (`milli`, `milli_int`, `micro`, `permille` in `crises`, `diplomacy`, `economy`, `goods`, `merchants`, `military`, `policy`, `trade`) usavano `llround` anche su valori infiniti o fuori intervallo, con risultato non specificato | test con 1e300, −1e300, 1e17 e un diritto di 3e9 | `scaled_rule_value` / `scaled_rule_int` (`src/sim/numbers.hpp`): un valore non finito o troppo grande è un **errore** del file di regole, con il valore nel messaggio | nessuno: i file del progetto sono validi |
| 4 | Il caricamento **correggeva in silenzio** un cambio non positivo, portandolo a 1 (`save.cpp`) | lettura del codice | il valore si legge com'è salvato, e la validazione lo rifiuta | nessuno sui salvataggi validi |
| 5 | Un salvataggio con i tipi giusti ma valori impossibili (scorte o conti privati negativi, cambio zero, valuta inesistente, prezzo zero, approvvigionamento fuori intervallo, saldo saturato) **veniva caricato**. Il checksum diverso dava solo un avviso | 9 salvataggi danneggiati (§11.4) | `load_save` applica `check_invariants` e **rifiuta** con il motivo («salvataggio non valido: …»); non ripara nulla | nessuno sui salvataggi validi (tutti quelli dei test passano) |

**Non trovati:**
- divisioni per zero non protette nei calcoli economici: `muldiv` satura su un divisore nullo, e budget e quote proteggono i denominatori con `max(1, ·)` o con condizioni;
- contatori a rischio: gli id sono `uint64`, i giorni `int` (le date seriali arrivano al 1821);
- campi non inizializzati: ogni campo ha un valore predefinito e il caricamento usa `value(chiave, predefinito)`.

### 11.3 Invarianti (nuovo: `src/sim/invariants.{hpp,cpp}`)

**`check_invariants(stato)`**, da usare ai confini del sistema e non a ogni operazione:

| Ambito | Invariante |
|---|---|
| Valute | cambio, valore intrinseco e livello dei prezzi > 0; credibilità tra 0 e 1000 |
| Stati | valuta esistente; economia privata ≥ 0 (con l'economia privata); capitale iniziale ≥ 0; `tax_pending` = 0 tra un giorno e l'altro; prestiti > 0; non riscosse ≥ 0 e ≤ dovute (con un millesimo di arrotondamento). Il tesoro può essere negativo: il disavanzo resta come arretrato, per regola |
| Tutto il denaro | nessun valore bloccato al limite di `int64`, cioè nessun calcolo saturato |
| Province | sviluppo ≥ 0; approvvigionamento tra 0 e 1000 |
| Merci per provincia | ogni flusso ≥ 0; consumato ≤ domanda; mancante = domanda − consumato; mercato esistente |
| Mercati | valuta esistente; prezzo > 0; quantità ≥ 0 |
| Collegamenti | capacità, uso, costo e distanza ≥ 0 |
| Mercanti | capitale ≥ 0; valuta esistente |
| Prestiti tra le parti | residuo, capitale e arretrati ≥ 0; valuta esistente |
| Contratti | quantità valide; consegnato ≤ totale; prezzo > 0; compratore esistente |
| Eserciti | uomini tra 0 e l'organico; velocità **finite** e > 0 |

**`InvariantMonitor`:** a ogni chiusura del mese applica gli invarianti e la **conservazione delle merci** per provincia:

> scorta prima + prodotto + comprato + importato − consumato − venduto − esportato − deperito = scorta ora

**Dove si applicano:**
- in `load_save`;
- in `aeternum_sim run --check`, con codice di uscita 5 in caso di violazioni;
- nei test.

### 11.4 Test (nuovo `tests/test_robustness.cpp`, 7 test)

| Test | Che cosa dimostra |
|---|---|
| `ArithmeticAtTheLimitsSaturates` | `muldiv`, `cost_of` e `value_of` ai limiti di `int64` saturano; divisore nullo; arrotondamento simmetrico; quantità e prezzi nulli; interessi su un debito al limite |
| `RepeatedConversionsDoNotDrift` | 5.000 andate e ritorni tra la valuta più cara e la più economica, per quattro importi fino a 2^50: al più un millesimo al primo giro, poi un punto fisso. Nessuna amplificazione |
| `RecurringCalculationsAndZeroQuantities` | interessi per 1.200 mesi su un miliardo di d.c., esatti; un mondo a sviluppo zero per 400 giorni senza violazioni e con prezzi positivi |
| `RuleValuesThatAreNotNumbersAreRefused` | regole con 1e300, −1e300, 1e17 e un diritto di 3e9: rifiutate con il messaggio |
| `BrokenSavesAreRefusedWithAReason` | un salvataggio valido passa tutti gli invarianti. Nove danneggiati sono rifiutati con il motivo atteso: conto privato negativo, cambio 0, cambio negativo, valuta inesistente, scorta negativa, prezzo 0, tesoro al limite di `int64`, testo al posto di un numero, approvvigionamento 5000. Rifiutati anche un file troncato, uno vuoto e uno che non è un salvataggio |
| `SavedAndResumedCampaignEndsTheSame` | 12 mesi, salvataggio, caricamento con reinstallazione dei sistemi, altri 12 mesi: checksum e ogni tesoro, conto privato, imposta non riscossa, capitale mercantile, scorta e prezzo **identici** alla campagna senza pausa |
| `InvariantsHoldAndTheMonitorSeesWhenTheyDoNot` | 2 anni senza violazioni; il controllo rileva 7 unità di merce comparse dal nulla, un conto privato negativo e una velocità NaN |

**Suite:** 646 su 646 in `ci` (warning trattati come errori) e in `release`. Nessun test esistente è stato modificato.

### 11.5 Simulazioni (build `release`)

| Esecuzione | Seed 1444 | Seed 7 | Invarianti | Confronto |
|---|---|---|---|---|
| 2 anni `--check` | `8b879d0b2fa7761f` | `ee17746f258015fe` | 23 mesi, 0 violazioni | = `step3` |
| 10 anni `--check` | `596095e8229d7587` | `6f785110d0986e87` | 119 mesi, 0 | = `step3` |
| 50 anni `--check` | `73545fbd92ab632f` | `c29661087589c35e` | 599 mesi, 0 | = `step3` |
| 50 anni, salvato e ricaricato al giorno 9.131 (1468-12-31) | `73545fbd92ab632f` | `c29661087589c35e` | — | **= senza pausa**; checksum uguale prima e dopo il caricamento; 0 avvisi |
| **100 anni** `--check --report` | `a92e0b280144bae1` | `e6ff40280a21f2a3` | **1.200 mesi, 0** | ogni conto riconciliato |
| **100 anni**, salvato e ricaricato al giorno 18.262 (1493-12-31) | `a92e0b280144bae1` | `e6ff40280a21f2a3` | — | **= senza pausa**; il checksum al salvataggio è quello di `step3` a 50 anni; 0 avvisi |

**Il round-trip su orizzonti lunghi è reale:** `aeternum_sim run --roundtrip-at` scrive un vero file di salvataggio, lo ricarica con `load_save` e reinstalla i sistemi come `Application::load_game`. Non è un test unitario al suo posto.

**Checksum:** nessuna variazione rispetto a `step3`, come atteso per protezioni che non toccano i valori nell'intervallo d'uso.

**Tempi:**

| Esecuzione | Tempo (due esecuzioni in parallelo) |
|---|---:|
| 50 anni con `--check` | 272–282 s |
| 100 anni con `--check --report` | 649–681 s |
| 100 anni con round-trip | 660–689 s |

Il costo per giorno sale da 2,9 ms a 2 anni a 18,7 ms a 100 anni; è noto (§3.5 del rapporto di lungo periodo) e non è una regressione di questa fase.

**Esiti economici a 100 anni** (seed 1444; il seed 7 è quasi identico; sono informazione, non fanno parte di questa fase):

| Misura | Valore |
|---|---:|
| Denaro del mondo | da 5.242 a 450.456 d.c. |
| di cui creato (rendita di produzione) | 445.269 |
| Residuo non spiegato | 0 |
| Arrotondamento dei trasferimenti | −7,5 d.c. |
| Tesori degli Stati | 330.887 |
| Tesoro mediano nell'ultimo anno completo | 28,6 anni di entrate (10° percentile 17,7, 90° 52,6) |
| Conti privati | 70.230; mediana 0 |
| Imposte non riscosse | 22,7% (dal 10,3% del primo decennio) |
| Stati che non le pagano tutte | 220 |
| Acquisti rifiutati | 191.736 d.c. |
| Crisi di approvvigionamento | 145 (seed 7: 122) |
| Investimenti dell'IA | 0 negli ultimi tre decenni |
| Conti negativi, bancarotte | 0 |

Il prosciugamento del settore privato (§10.6) continua: il tesoro mediano torna a crescere e il denaro privato resta a zero. È un problema di modello, non di robustezza.

**Nota sull'analisi:** un «NaN%» comparso nel mio script di confronto (non versionato) veniva dall'ultimo periodo del report, di 2 giorni (1544-01-01 → 1544-01-02), dove imposte dovute e non riscosse sono 0 e lo script divideva 0 per 0. Nei dati del report i valori sono interi a zero. Le statistiche finali usano quindi l'ultimo anno completo.

### 11.6 Problemi aperti e verifiche non eseguibili

- **Chiavi duplicate nel JSON:** nlohmann/json tiene l'ultima e non le segnala, quindi un salvataggio con una chiave duplicata non viene rifiutato. I salvataggi scritti dal gioco non ne hanno. Rilevarle richiederebbe un parser diverso: non fatto.
- **Coerenza tra dati storici e salvataggio:** il caricamento ricostruisce la campagna dallo scenario attuale. Se lo scenario è cambiato dopo il salvataggio, `load_save` dà solo l'avviso già esistente sul checksum. La validazione non lo rende un errore: è la scelta precedente del progetto, non modificata.
- **Gioco grafico:** il round-trip è verificato con `aeternum_sim`, che segue lo stesso percorso di caricamento del gioco, ma non con l'interfaccia, che non si poteva avviare.
- **Prestazioni:** il costo per giorno cresce con gli anni (più personaggi, registro più lungo). Non è oggetto di questa fase.
- **Già noti e non toccati, come richiesto:** il prosciugamento del settore privato, gli investimenti dell'IA fermi, i dazi a gennaio (dal 69% al 76% a 100 anni).

### 11.7 File di P0.3.5

**Codice:**
- `src/sim/numbers.hpp` (nuovo);
- `src/sim/invariants.hpp` e `invariants.cpp` (nuovi);
- `src/CMakeLists.txt`;
- `src/sim/economy.cpp`: `mul` saturante, regole;
- `src/sim/goods.cpp`: `cost_of` saturante, regole;
- `src/sim/crises.cpp`, `diplomacy.cpp`, `merchants.cpp`, `military.cpp`, `policy.cpp`, `trade.cpp`: regole;
- `src/sim/save.cpp`: validazione al caricamento, nessuna correzione del cambio;
- `src/sim/main.cpp`: `--check`, `--roundtrip-at`, installazione dei sistemi riusabile.

**Test:** `tests/test_robustness.cpp` (nuovo), `tests/CMakeLists.txt`.

**Documentazione:**
- `docs/simulation.md`;
- questo file;
- `docs/audit/ECONOMY_DIAGNOSTICS.md`.
