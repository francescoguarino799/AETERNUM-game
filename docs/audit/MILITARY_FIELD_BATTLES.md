# AETERNUM — L'IA e le battaglie in campo aperto (P1.2.9, 30 ottobre 2026)

Fino a P1.2.8 l'IA valutava le forze solo davanti alle capitali (P1.2.5). Contro gli eserciti nemici in campo aperto marciava senza confrontarle. Questa fase introduce una valutazione con la stessa misura delle battaglie, senza toccare le regole del combattimento, del logoramento o dei rifornimenti.

- **Dati:** `artifacts/military-p1.2.9/`:
  - `runs/`: 10, 50 e 100 anni, seed 1444 e 7, più i roundtrip;
  - `baseline_p128_ai/`: la stessa misura con l'IA di P1.2.8;
  - `summary.json`.
- **Convenzioni:** «osservato» = misurato; «dedotto» = ricavato dal codice o dalle regole.

## 1. Audit (dal codice)

| Domanda | Come funzionava |
|---|---|
| Quando decide l'IA | una volta al mese, esercito per esercito, per gli eserciti fermi, riposati (`march_morale`) e fuori dal rientro forzato |
| Come sceglie l'esercito nemico | `g.nearest(..., enemy_army, war_reach_days)`: il **più vicino** entro 90 giorni, escluse le ritirate e gli eserciti dentro una capitale nemica (P1.2.5) |
| Come stima la forza | **non la stimava**: l'ordine di marcia partiva subito. È questo il punto del difetto |
| Probabilità di vittoria | nessuna. La battaglia (`fight`) somma per lato la potenza (uomini × attacco × (0,5 + 0,5 × morale) × (1 + bonus del comandante) × (1 + bonus del difensore per chi tiene il campo)), con un tiro tra 0,75 e 1,25 ogni giorno. Vince chi spezza il morale dell'altro, oppure resiste il difensore dopo 30 giorni |
| Ritirate e rinforzi | chi perde si ritira verso una provincia accessibile, o viene distrutto. Gli eserciti che arrivano si uniscono alla battaglia in corso nella loro parte |
| Eserciti alleati | ignorati: ogni esercito decideva da solo |
| Rivalutazione | nessuna: un esercito in marcia proseguiva fino all'arrivo |

## 2. Sistema di valutazione (`ai.cpp`: `assess_field`, `choose_field`)

**Misura.** È `army_power`, la stessa funzione delle battaglie, nessuna formula parallela.
- **Parte nemica:** gli eserciti nemici nella provincia, con il bonus del difensore, più quelli che possono arrivarci entro `intervene_days`, senza bonus.
- **Parte propria:** l'esercito, più gli eserciti amici (propri o legati da accesso) già lì o in marcia verso di essa.
- **Riunione possibile:** gli eserciti propri riposati, liberi in quel mese e raggiungibili entro `gather_days`, presi dal più vicino finché lo scontro diventa favorevole. Nessun esercito è contato due volte (`committed`); quelli irraggiungibili non contano.

**Esiti**, in rapporto alla potenza nemica:

| Esito | Soglia | Decisione |
|---|---|---|
| favorevole | ≥ 1,3 | attacca |
| equilibrato | ≥ 0,9 | sul proprio suolo attacca, per difendere o liberare; altrimenti si riunisce se basta, o cerca un altro bersaglio |
| sfavorevole | ≥ 0,5 | si riunisce se basta; **sul proprio suolo attacca comunque**: una difesa non si abbandona per le probabilità basse; altrimenti un altro bersaglio |
| estremamente sfavorevole | < 0,5 | si riunisce se basta; attacca solo per difendere la **propria capitale** |

**Quando l'IA rinuncia allo scontro:**
- cerca le province nemiche **senza eserciti** da occupare, oppure le capitali, con la valutazione di P1.2.5;
- se non ce ne sono resta dove si trova e rivaluta il mese dopo.

**Riunione:** i partecipanti si radunano sul più forte, si uniscono e il mese dopo la nuova valutazione li manda all'attacco come un solo esercito, come per le capitali.

**Rivalutazione in marcia:** un esercito che marcia verso un esercito nemico viene rivalutato ogni mese. Se lo scontro non va più cercato (per esempio perché sono arrivati nuovi difensori) viene richiamato con `cancel_order`.

**Restano invariati:**
- gli eserciti nemici in ritirata non sono bersagli;
- gli eserciti in rientro forzato non vengono valutati;
- capitali (P1.2.5), liberazioni (P1.2.4), rientro forzato (P1.2.3 e P1.2.8), combattimento, occupazione, assedio e pace.

## 3. Parametri (`military.json` → `ai_field_battles`)

| Parametro | Valore | Motivo (scelta di progetto provvisoria, non dato storico) |
|---|---|---|
| `favourable` | 1,3 | il tiro giornaliero va da 0,75 a 1,25: un vantaggio di circa un terzo vince la maggior parte delle battaglie (lo stesso margine delle capitali) |
| `balanced` | 0,9 | circa alla pari, con il bonus del difensore |
| `hopeless` | 0,5 | metà della forza nemica |
| `gather_days` | 45 | come per le capitali |
| `intervene_days` | 30 | come per le capitali |

Il file delle regole non è valido se non vale `0 ≤ hopeless ≤ balanced ≤ favourable`.

## 4. Test (`tests/test_field_battles.cpp`, 10 test, tutti passati)

| # | Caso | Test |
|---|---|---|
| 1 | superiorità (4 contro 1): attacca | `SuperiorItAttacks` |
| 2 | inferiorità evidente (1 contro 4): non cerca lo scontro | `ClearlyInferiorItDoesNotSeekBattle` |
| 3 | equilibrio (3 contro 3 che difendono, 0,91): rinuncia all'estero, attacca sul proprio suolo | `BalancedAbroadDeclinedAtHomeAccepted` |
| 4 | difesa necessaria in inferiorità: sfavorevole sul proprio suolo attacca; nella propria capitale attacca anche senza speranza; senza speranza fuori dalla capitale no | `ANecessaryDefenceInInferiority` |
| 5, 6, 7 | rinforzi raggiungibili: si riuniscono, un solo piano, nessuno marcia da solo; irraggiungibili (provincia isolata): non contano | `ReinforcementsWithinReachGatherOnceOthersDoNotCount` |
| 8 | arrivo di nuovi difensori durante la marcia: richiamata | `NewDefendersCallTheMarchBack` |
| 9 | morale: gli stessi nemici a morale pieno no, a morale spezzato sì | `MoraleCountsInTheOdds` |
| 10 | esercito nemico in ritirata: non è un bersaglio | `ARetreatingEnemyIsNoTarget` |
| 11 | esercito in rientro forzato: non valutato, va a casa | `AnArmyInForcedReturnGoesHome` |
| 12 | determinismo | `Deterministic` |

- **Verifica sul codice vecchio:** con l'IA di P1.2.8 falliscono 7 test su 10. Ritirata, rientro forzato e determinismo passano in entrambe le versioni, come previsto: verificano cose da non cambiare.
- **Regressioni:** P1.2.5 (`AiCapitals.*`), P1.2.8 (`StuckArmies.*`), P1.2.3 (`ForcedReturn.*`) e la suite completa passano: ci 713/713, release 713/713.

## 5. Simulazioni (osservato)

### 5.1 Determinismo e salvataggi
- **Invarianti:** 0 violazioni in tutte le esecuzioni.
- **Roundtrip a 50 anni:** checksum identici alla prova continua, `911ec28ed4880c73` (seed 1444) e `d92a36390e2f2aed` (seed 7).
- **Baseline:** l'IA di P1.2.8, ricompilata con i nuovi contatori, riproduce esattamente i 6 checksum di P1.2.8. Il confronto è quindi a parità di misura.

### 5.2 Confronto con P1.2.8

| 100 anni | P1.2.8, seed 1444 | P1.2.9, seed 1444 | P1.2.8, seed 7 | P1.2.9, seed 7 |
|---|---|---|---|---|
| Battaglie concluse | 425 | 822 | 713 | 1.268 |
| … vinte dall'attaccante | 239 (56,2 %) | 573 (**69,7 %**) | 403 (56,5 %) | 855 (**67,4 %**) |
| Perdite dell'attaccante / del difensore | 51.296 / 47.510 | 107.603 / 183.505 | 81.436 / 82.014 | 150.101 / 242.997 |
| Perdite per battaglia | 232 | 354 | 229 | 310 |
| Eserciti distrutti in battaglia | 18 | 57 | 29 | 73 |
| Perdite in battaglia / per logoramento | 99.813 / 746.642 | 288.096 / 597.473 | 173.509 / 1.105.773 | 388.881 / 744.633 |
| Perdite totali | 846.455 | 885.569 | 1.279.282 | 1.133.514 |
| Capitali prese; assedi presi su iniziati | 42; 42/49 | **71; 71/80** | 47; 47/50 | **84; 84/94** |
| Province aperte occupate | 1.111 | 1.031 | 1.820 | 1.492 |
| Guerre iniziate / concluse | 112 / 121 | 121 / 135 | 145 / 153 | 142 / 153 |
| Marce verso capitali contro difensori più forti | 0 | 0 | 0 | 0 |
| Giorni-esercito senza via di rientro; ingressi illegali | 72; 0 | 103; 0 | 498; 0 | 105; 0 |
| Fermo in casa in guerra: giorni-esercito, più lunga | 182.148, 1.490 | 197.905, 1.702 | 232.118, 1.584 | 230.016, **2.953** |
| Quota militare delle spese | 25,1 % | 25,5 % | 25,7 % | 21,8 % |
| Tesorerie negative, bancarotte | 0 | 0 | 0 | 0 |

**Decisioni in campo aperto a 100 anni** (seed 1444 / seed 7):
- **valutazioni:** favorevoli 934 / 1.369, equilibrate 91 / 172, sfavorevoli 143 / 289, estremamente sfavorevoli 1.137 / 1.579;
- **esiti:**
  - attacchi 934 / 1.369;
  - attacchi per difesa 239 / 337;
  - rinunce 1.073 / 1.601;
  - riunioni 59 / 102;
  - marce richiamate 9 / 8.

**Lettura.**
- **Le decisioni sono migliori.** L'attaccante vince il 67–77 % delle battaglie, contro il 53–62 % di prima, su ogni orizzonte e seed. Le perdite si spostano sui difensori.
- **L'IA non è più passiva, anzi combatte di più:** le battaglie quasi raddoppiano, le capitali prese crescono del 70–80 %, le guerre concluse restano uguali o aumentano.
  - Rinunciando agli scontri estremamente sfavorevoli, gli eserciti restano interi e attaccano dove vincono.
  - La difesa del proprio suolo aggiunge battaglie volute.
- **Logoramento più basso del 20–33 %:** meno mesi passati in terra nemica (da 2.319 a 2.081 e da 3.745 a 3.007 mesi-esercito) e più battaglie decisive.
- **A 100 anni le storie divergono:** le differenze sui totali non dipendono solo dalla modifica. A 10 anni, dove le storie sono ancora vicine, il quadro è lo stesso: attaccante vincente dal 56 % al 68 % (seed 1444) e dal 62 % al 77 % (seed 7).

## 6. Comportamenti ancora problematici
1. **Meno province aperte occupate** (−7 % con seed 1444, −18 % con seed 7, a 100 anni).
   - L'IA evita le province dove stanno eserciti nemici che non vuole affrontare, e combatte di più invece di occupare.
   - Gli assedi delle capitali però aumentano.
2. **Eserciti fermi in casa più a lungo durante le guerre** (il più lungo da 1.584 a 2.953 giorni con seed 7).
   - Sono eserciti che rinunciano ogni mese a uno scontro estremamente sfavorevole e non hanno un altro bersaglio a portata.
   - È un'attesa legittima, ma lunga. Potrebbe servire un'alternativa (difesa di un'altra frontiera, pace), che chiede una pianificazione strategica non introdotta.
3. **Attacchi validi forse non sfruttati.** L'IA giudica solo l'esercito nemico **più vicino**: se lo rifiuta non cerca il secondo, ma va su una provincia. Le rinunce in equilibrio all'estero (91 / 172 valutazioni) potrebbero includere scontri che, con un avversario poco più debole, avrebbe vinto.
4. **Ritirata da posizioni pericolose:** non introdotta. Un esercito già fermo accanto a un nemico più forte non si sposta di sua iniziativa, e la battaglia la decide chi arriva. Servirebbe una valutazione della minaccia, che è pianificazione.
5. **Riunioni rare** (59 / 102 in 100 anni): gli Stati dell'IA tengono quasi sempre un solo esercito (P1.2.5).
6. **Perdite in battaglia quasi triplicate.** Non c'è un problema di bilanciamento delle battaglie (formule invariate), ma la quota del combattimento sulle perdite totali cresce dal 12–14 % al 33–34 %. Il logoramento resta comunque la prima causa di perdita.
