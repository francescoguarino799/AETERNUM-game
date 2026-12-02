# AETERNUM — Rifornimenti militari attraverso i mercati regionali (P1.2.7, 30 ottobre 2026)

Segue [MILITARY_LOGISTICS_AUDIT.md](MILITARY_LOGISTICS_AUDIT.md). L'audit P1.2.6 ha mostrato che l'88–94 % del logoramento avviene in terra nemica, dove un esercito vive della sola scorta della provincia in cui si trova: una provincia mediana sfama 75 uomini al mese, mentre un esercito medio ne conta 6.000–7.600.

Questa fase lascia gli eserciti attingere anche al **mercato regionale**, entro limiti espliciti, senza un sistema economico parallelo e senza cambiare tasse, produzione, prezzi, commercio o logoramento.

- **Dati:** `artifacts/military-p1.2.7/`:
  - `runs/`: 10, 50 e 100 anni per i seed 1444 e 7, più i roundtrip;
  - `sensitivity/`: la portata a confronto;
  - `illegal_check/`, `runs_observer_fix/`: la verifica degli ingressi segnalati (§6.3);
  - `summary.json`.
- **Convenzioni:** «osservato» = misurato; «dedotto» = ricavato dal codice o dalle regole.

## 1. Audit dei mercati (dal codice)

| Elemento | Com'è oggi |
|---|---|
| Mercato | `build_markets`: province nella stessa cella di 20° × 15°, unite da un confine di terra o da una zona di mare comune. I confini politici non contano. Senza mappa, ogni provincia è un mercato. Appartenenza salvata (`ProvinceGoods::market`) |
| Scorte, produzione, consumo | Per provincia (`GoodFlow`): ogni mese deterioramento, produzione, requisizione degli eserciti sul posto (prima della popolazione), consumo proprio |
| Surplus | Ogni provincia offre al mercato la scorta oltre un mese della propria domanda. Chi manca compra, nei limiti del tesoro del suo Stato. Le province senza Stato non commerciano |
| Collegamenti | Tra mercati, la rete commerciale (merci ed esportazioni dei mercanti) |
| Restrizioni | Dazi ed embarghi tra Stati, nelle esportazioni |
| Conservazione | `InvariantMonitor`: scorta = prima + prodotto + comprato + importato − consumato − venduto − esportato − deteriorato, per ogni provincia e ogni mese |

**Conclusione.** Un mercato è un raggruppamento economico, non logistico.
- Comprende province di molti Stati.
- Comprende province unite solo dal mare.
- Comprende province lontane centinaia di chilometri.

Appartenere allo stesso mercato **non** basta: la requisizione deve anche essere raggiungibile sulla rete di marcia e rispettare chi tiene le province. Questo è possibile senza toccare l'economia (§2), quindi non serviva una proposta alternativa.

## 2. Architettura e algoritmo

**Dove.** Nel sistema mensile `military_supply`, subito dopo i mercati del mese, che ora riceve la rete di marcia (`requisition_and_supply` in `military.cpp`). Non ci sono passi né sistemi nuovi nell'economia.

**Per ogni esercito, in ordine di id:**

1. **Quota locale.** È quella di prima (`supply_of`). In terra propria o alleata i rifornimenti sono pieni; senza mercato valgono 500 ‰. Altrove, l'esercito riceve la sua parte, in proporzione agli uomini, di ciò che gli eserciti della provincia hanno requisito lì.
2. **Quando interviene il mercato.** Solo se l'esercito non ha tutto e si trova in **terra nemica** (tenuta da uno Stato in guerra con il suo) o in una provincia **senza Stato**. In terre neutrali, per esempio durante il rientro forzato, resta la sola quota locale.
3. **Province di origine.** Sono quelle dello **stesso mercato**, raggiungibili entro `reach_days` giorni di marcia sulle terre che l'esercito può attraversare, tenute dal **suo Stato** (anche se occupate) o da un **nemico**.
   - Mai un alleato, un neutrale, una provincia senza Stato o un altro mercato.
   - Ordine: la più vicina prima, a parità di distanza l'id.
4. **Quanto dà ogni provincia.** Al più `source_share` della scorta che ha oltre `civil_reserve_months` del consumo della sua popolazione. Questa disponibilità si calcola una sola volta al mese e si consuma man mano che gli eserciti prendono.
5. **Il prelievo.** Esce dalla scorta della provincia di origine come uscita propria, `GoodFlow::foraged`, accanto a vendite ed esportazioni. Non è consumo della popolazione. Non si paga, non si crea nulla.
6. **Rifornimenti.** Per ogni bene di `supply.goods` (il grano): (quota locale + grano ricevuto) ÷ fabbisogno dell'esercito. Con più beni conta il minimo dei rapporti, mai una somma tra unità diverse (P1.2.6).

**Restano invariati:**
- il consumo proporzionale agli uomini;
- la formula del logoramento;
- l'aggiornamento immediato dopo la pace (P1.2.6);
- l'esclusione delle armi dai rifornimenti.

### 2.1 Priorità tra domanda civile e militare (esplicita)

| Dove | Chi viene prima | Perché |
|---|---|---|
| Nella provincia dell'esercito | **l'esercito**: requisisce prima della popolazione, come da P1.1 (invariato) | regola esistente |
| Nelle altre province del mercato | **la popolazione**: conserva un mese del proprio consumo; l'esercito prende al più metà del resto | la stessa soglia che il mercato usa per decidere che cosa una provincia può offrire |

### 2.2 Più eserciti e assenza di doppio conteggio
- Gli eserciti prendono in ordine di id.
- La disponibilità di ogni provincia è una sola per mese e diminuisce a ogni prelievo.
- Il grano ceduto da tutte le province è uguale, al millesimo, a quello ricevuto da tutti gli eserciti. È verificato a ogni chiusura del mese (`given_minus_got`): 0 mesi diversi in tutte le esecuzioni.

## 3. Parametri (`military.json` → `supply.regional`)

| Parametro | Valore | Motivo (scelta di progetto provvisoria, non dato storico) |
|---|---|---|
| `enabled` | `true` | con `false` la partita è identica a P1.2.6, stesso checksum (§6.1) |
| `reach_days` | 7 | circa una settimana di marcia (circa 140 km a 20 km al giorno): il raggio dei foraggiatori attorno a un campo |
| `source_share` | 0,5 | metà dell'eccedenza resta al mercato, per gli scambi |
| `civil_reserve_months` | 1,0 | la riserva che il mercato stesso lascia a ogni provincia |

Valori fuori intervallo (giorni o riserva negativi, quota fuori da 0–1) rendono il file delle regole non valido.

## 4. Osservabilità

Tutte le metriche sono neutrali sul checksum:
- **Lato simulazione:** `GameState::supply_diagnostics`, scritto a ogni chiusura del mese. Non è salvato e la simulazione non lo legge.
  - Grano chiesto, trovato sul posto, dato dal mercato e non trovato, per bene.
  - Eserciti che foraggiano e riforniti dal mercato.
  - Grano dato da ogni mercato.
  - Controllo del doppio conteggio.
  - Rifornimenti usati da ogni esercito per il logoramento.
- **Lato rapporto:** `aeternum_sim --military-report`, sezione `logistics.regional`, con in più la fame della popolazione e i mercati che danno di più ([simulation.md](../simulation.md#rapporto-militare-p12)).

**Due difetti dell'osservatore** emersi in questa fase sono stati corretti, senza alcun effetto sulla simulazione:
1. **Perdite del giorno della pace.** Erano classificate come perdite «a rifornimenti pieni»: la correzione P1.2.6 porta i rifornimenti a 1000 dopo il logoramento. L'osservatore leggeva il valore di fine giornata. Ora usa i rifornimenti effettivamente usati. Il report P1.2.6 è stato corretto di conseguenza.
2. **Eserciti uniti dopo la chiusura.** Due eserciti con rifornimenti diversi uniti più tardi nella giornata producevano false discrepanze dalla formula. Stessa soluzione.

Risultato: perdite non spiegate, discrepanze e perdite a rifornimenti pieni sono a 0 in tutte le esecuzioni di P1.2.7.

## 5. Test (`tests/test_regional_supply.cpp`, 7 test, tutti passati)

| # | Caso | Test |
|---|---|---|
| 1 | rifornito dal surplus della provincia | `FedByItsProvince` |
| 2 | rifornito dal mercato regionale | `FedByItsMarket` |
| 3, 4 | mercato senza surplus: niente; con poco surplus: poco, e non basta | `NoSurplusNothingLittleSurplusLittle` |
| 5 | due eserciti sullo stesso surplus: una sola quota, il primo id per primo | `TwoArmiesShareOneSurplus` |
| 6 | priorità civile: la popolazione tiene il suo mese, nulla si prende sotto la riserva | `FedByItsMarket`, `NoSurplusNothingLittleSurplusLittle` |
| 7 | terra nemica occupata: rifornimento pieno dalle proprie linee | `WhoGivesAndWhoDoesNot` |
| 8 | terra alleata: pieno; l'alleato non cede nulla | `WhoGivesAndWhoDoesNot` |
| 9 | provincia senza Stato: foraggia dai nemici; un neutrale e un altro mercato non danno nulla | `WhoGivesAndWhoDoesNot` |
| 10 | nessuna duplicazione: dato = ricevuto, al millesimo | `FedByItsMarket`, `TwoArmiesShareOneSurplus` |
| 11 | nessun grano creato: conservazione delle merci per 200 giorni | `NoGrainIsMade` |
| 12 | determinismo e salvataggio alla vigilia della chiusura (mondo 1444) | `DeterministicAndTheSameAcrossASave` |

**Test aggiornato:** `Supply.AbroadItIsWhatTheProvinceCanGive` verifica ora che i rifornimenti siano (locale + regionale) ÷ fabbisogno, e che il mercato aggiunga e non tolga mai.

**Regressioni:** assedi, battaglie, pace, liberazioni, rientro forzato, IA delle capitali e logistica sono coperti dalla suite completa: ci 696/696, release 696/696.

## 6. Simulazioni (osservato)

### 6.1 Determinismo, salvataggi, neutralità
- **Invarianti:** 0 violazioni in tutte le esecuzioni (10, 50, 100 anni, seed 1444 e 7), compresa la conservazione delle merci con il nuovo flusso `foraged`.
- **Roundtrip a 50 anni:** checksum finali identici alla prova continua, `e89f1e30ede8e4e0` (seed 1444) e `1e248d8e691272de` (seed 7).
- **Regionale disattivata:** riproduce esattamente il checksum di P1.2.6 a 10 anni (`0522a5c37ef13d5d`).

### 6.2 Confronto con P1.2.6

Il logoramento di P1.2.6 è riportato **con** gli uomini che il suo osservatore non riusciva ad attribuire (§4).

| | 10 anni, seed 1444 | 10 anni, seed 7 | 100 anni, seed 1444 | 100 anni, seed 7 |
|---|---|---|---|---|
| Logoramento | 99.054 → 96.048 | 132.598 → 120.785 | 727.006 → 760.470 | 1.142.901 → 1.132.086 |
| Logoramento ÷ battaglie | 4,27 → 3,88 | 4,03 → 4,48 | 7,99 → 7,52 | 7,23 → 5,84 |
| Mesi-esercito in carenza | 427 → 415 | 676 → 630 | 2.289 → 2.498 | 3.602 → 4.138 |
| Grano dato dal mercato, sul chiesto | — → 2,3 % | — → 2,7 % | — → 2,6 % | — → 2,5 % |
| Grano trovato sul posto, sul chiesto | — → 7,4 % | — → 7,4 % | — → 7,3 % | — → 7,5 % |
| Eserciti riforniti dal mercato (mesi-esercito in carenza sul posto) | — → 185 su 463 | — → 319 su 688 | — → 1.068 su 2.719 | — → 1.707 su 4.484 |
| Popolazione: grano mancato sul fabbisogno | — → 2,7 % | — → 2,8 % | — → 2,8 % | — → 2,9 % |
| Quota militare delle spese | 25,6 % → 25,6 % | 25,7 % → 25,5 % | 25,3 % → 26,0 % | 24,8 % → 25,0 % |
| Guerre, battaglie, province occupate | 14, 114, 205 → 14, 114, 204 | 18, 155, 308 → 17, 118, 296 | 111, 400, 1.084 → 114, 451, 1.201 | 144, 658, 1.724 → 146, 775, 1.835 |
| Tesorerie negative, bancarotte | 0 → 0 | 0 → 0 | 0 → 0 | 0 → 0 |

**Come leggere la tabella.**
- **A 10 anni** le partite sono quasi uguali, e l'effetto netto del mercato è piccolo: −3 % e −9 % di logoramento. Con 7 giorni di portata il mercato copre il 2,3–2,7 % del grano chiesto.
- **A 100 anni** le storie divergono, quindi le differenze non sono attribuibili alla sola modifica. L'IA continua a fare campagne: guerre, battaglie e province occupate restano dello stesso ordine o crescono.
- **Mercati che danno di più** (100 anni):
  - seed 1444: Akrotiri (Cipro) 1.375 t, Aragatsotn (Armenia) 820 t, Aïn Témouchent (Algeria) 808 t, Belait (Borneo) 746 t;
  - seed 7: Chongqing 1.525 t, Akrotiri 1.471 t.

### 6.3 Ingressi segnalati come non consentiti (seed 7, 100 anni)
L'osservatore ha segnalato **3 ingressi** in una provincia non accessibile: eserciti cambogiani (KHM) in `vnm_qu_ng_ngai` tra marzo e novembre 1530. Verifica sul salvataggio del 1530-03-06 (`illegal_check/`):
- la provincia, di Champa (CHA), era tenuta da CHA al momento della marcia, ed è nemica della Cambogia: ingresso consentito;
- lo stesso giorno il Đại Việt (DAI), non in guerra con la Cambogia, ha completato l'occupazione (cronologia: cambio di controllo il 1530-03-06);
- il giorno dopo il rientro forzato riporta l'esercito a casa.

Non è un attraversamento illecito: l'osservatore controllava la legalità a fine giornata. Ora conta a parte gli ingressi in province il cui detentore è cambiato lo stesso giorno (`moves_into_a_province_whose_holder_changed_that_day`).

**Prova ripetuta** con l'osservatore corretto (`runs_observer_fix/`):
- stesso checksum, `1e248d8e691272de`;
- 0 ingressi non consentiti;
- 3 ingressi in province cambiate di mano lo stesso giorno.

### 6.4 Portata a confronto (10 anni, seed 1444, `sensitivity/`)

| `reach_days` | Logoramento | Grano dal mercato | Eserciti riforniti dal mercato | Popolazione senza grano | Mesi-provincia di carenza civile > 10 % |
|---|---|---|---|---|---|
| disattivato | 99.054 | 0 % | 0 su 463 | 2,7 % | 17.337 |
| **7** (predefinito) | 96.048 (−3 %) | 2,3 % | 185 su 463 | 2,7 % | 17.345 |
| 15 | 94.086 (−5 %) | 8,1 % | 324 su 516 | 2,7 % | 17.680 |
| 30 | 83.749 (−15 %) | 18,6 % | 325 su 512 | 2,7 % | 17.672 |

## 7. Effetti sulla popolazione e sull'economia
- **Fame della popolazione:** invariata. Il grano che manca resta il 2,7–2,9 % del fabbisogno, con o senza requisizione regionale e a ogni portata misurata. I mesi-provincia con più di un decimo di mancanza crescono al più del 2 % (30 giorni di portata).
- **Perché non cambia.** Le province cedono solo grano oltre un mese del proprio consumo, al più metà. Il grano requisito nella provincia dell'esercito era già preso prima della popolazione da P1.1.
- **Economia degli Stati:** nessuna tesoreria negativa, nessuna bancarotta. La quota militare delle spese resta tra il 25 e il 26 %. La riscossione mancata delle imposte (`uncollected`) varia da −7 % a +2 % secondo l'esecuzione, senza una direzione costante.
- **Effetto indiretto da sorvegliare.** Il grano requisito non si vende più sul mercato, quindi riduce le vendite future delle province di origine (economia privata). A 7 giorni sono quantità piccole (dell'ordine del 2–3 % del grano chiesto dagli eserciti).

## 8. Problemi ancora aperti
1. **La sproporzione di scala resta la causa principale del logoramento** (P1.2.6, §3.4).
   - Anche con il mercato, gli eserciti trovano circa il 10 % del grano che chiedono: 7,3–7,5 % sul posto più 2,3–2,7 % dal mercato.
   - Il mercato regionale rende sostenibili gli eserciti piccoli in aree ricche, non le campagne di 6.000–16.000 uomini dell'IA.
   - Le proposte P1.2.6 di bilanciamento (scala, dimensione degli eserciti) e di IA restano valide e non sono state applicate.
2. **La portata è una scelta di progetto da confermare.** Con 15 o 30 giorni il mercato copre l'8–19 % e il logoramento a 10 anni scende del 5–15 %, sempre senza fame aggiuntiva. È una decisione di bilanciamento, quindi non l'ho presa io.
3. **Eserciti propri in casa.** Continuano a requisire grano prima della propria popolazione (P1.1). L'effetto è economico, da valutare in una fase economica.
4. **Ordine di prelievo.** Gli eserciti prendono in ordine di id. È deterministico ma favorisce gli eserciti più vecchi; una ripartizione proporzionale tra eserciti dello stesso mercato sarebbe più equa.
5. **Eserciti senza via di rientro** (limite di P1.2.3, non di questa fase).

   | Giorni-esercito in rientro forzato senza via, 100 anni, seed 7 | |
   |---|---|
   | P1.2.3 | 162 |
   | P1.2.5 | 797 |
   | P1.2.6 | 881 |
   | P1.2.7 | 2.695 |

   - **Seed 1444:** 65 in P1.2.6, 153 in P1.2.7.
   - **Chi sono:** soprattutto eserciti di Champa e Cambogia in province che il Đại Việt ha tolto a terzi. Con il Đại Việt non c'è né tregua né guerra, quindi il diritto di rientro non apre nessuna via. L'attesa più lunga è di circa 6 anni.
   - **Perché crescono:** la cifra dipende dalla storia della partita, che diverge.
   - **Come intervenire:** è una regola del rientro forzato, da rivedere in una fase militare, per esempio con un diritto di uscita minimo verso la provincia accessibile più vicina.
6. **Mercati via mare.** Una provincia dello stesso mercato unita solo dal mare non dà nulla, perché non è raggiungibile per terra: è corretto per una logistica terrestre, ma andrà ripreso con la guerra navale.
