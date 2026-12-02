# Economia

Macrofase 3 (Governo ed economia). Primo modello: fase 3.4 della numerazione
interna precedente; bilanciamento: **fase 3.1 della Macrofase 3** (27 ottobre
2026). `src/sim/economy.*`, regole in `data/rules/economy.json`. Il dataset del
1444 non contiene popolazione né rendite: tutti i numeri dell'economia sono
**regole di gioco** dichiarate (scelte di progetto), non dati storici. Il
denaro è contato in millesimi di ducato e la stabilità in millesimi di punto:
interi, perché ogni macchina calcoli la stessa partita.

## Province

All'inizio della partita ogni provincia con un titolare riceve uno sviluppo:

- base uguale per tutte (3): non ci sono dati di popolazione per distinguerle,
  e l'area non è una misura onesta (premierebbe le province enormi e vuote);
- +1 se la provincia tocca il mare (dalla mappa importata);
- +2 se è la capitale del suo titolare.

Lo sviluppo cresce solo con gli investimenti (massimo 20).

## Formule

Il primo giorno di ogni mese, per ogni Stato con province (`forecast_all`, una
sola passata sulle province). La previsione mostrata al giocatore (`forecast`) è
lo stesso calcolo; la scheda dell'economia usa le stesse funzioni
(`investment_cost`, `development_gain`, `monthly_interest`, `loan_size`).

| Voce | Regola (ducati al mese) |
|---|---|
| Tasse | sviluppo × 1 ÷ 12 × fattore delle tasse × (1 + 0,10 × stabilità) |
| Produzione | sviluppo × 0,5 ÷ 12 (+25 % sulla costa) × (1 + 0,10 × stabilità) |
| Corte | 0,02 × sviluppo governato |
| Amministrazione | 0,05 × province × (1 + 0,01 × province) |
| Interessi | debito × 5 % ÷ 12 (`monthly_interest`), una volta al mese |
| Esercito | Σ mantenimento per tipo di reggimento (fanteria 0,5, cavalleria 1,2, artiglieria 1,0) + 0,2 per comandante |
| Rinforzi | per ogni reggimento rinforzabile: prezzo di reclutamento × uomini aggiunti ÷ organico pieno × 1,0 (al più 10 % dell'organico al mese) |
| Riscossione (P0.3) | 15 % delle tasse del mese (dopo politica, stabilità e approvvigionamento): la parte che resta a esattori e appaltatori |
| Manutenzione (P0.3) | 0,03 × punti di sviluppo sopra la base (3), sommati sulle province: città, strade e porti |

**Spese verso la gente dello Stato (P0.3.2).** Con l'economia privata (`docs/goods.md`), corte, amministrazione, riscossione, manutenzione, esercito e rinforzi diventano entrate dell'economia privata dello stesso Stato, nella sua valuta e con lo stesso importo, convertito una volta sola. Lo stesso vale per reclutamento, comandanti e investimenti. Gli interessi vanno ai banchieri, fuori dal modello. Il rimborso di un addestramento annullato torna dall'economia privata, per quanto ne ha. Senza economia privata ogni spesa esce dal modello, come prima.

**Imposte pagate dalla gente (P0.3.3).** Con l'economia privata le **tasse** del mese (`Ledger::tax`, cioè le imposte dovute) passano dall'economia privata al tesoro, al più quanto essa ha. L'ordine nel primo giorno del mese è questo:
1. chiusura dei conti: lo Stato paga la sua gente, la produzione entra nel tesoro, le tasse restano in sospeso (`CountryEconomy::tax_pending`);
2. mercati: la gente compra ciò che le serve;
3. riscossione (`collect_taxes`, alla fine del sistema dei mercati).

Ciò che manca è `Ledger::uncollected`: le tasse non riscosse sono **perse**, non diventano un debito della gente, e riducono `income()`. Il controllo del disavanzo conta le tasse in sospeso come entrata; un ammanco si vede il mese dopo.

La **produzione** (`Ledger::production`) non è un'imposta: è la rendita dello Stato su ciò che producono le sue province, e nel modello nessuno la paga. Resta quindi denaro nuovo, che entra dall'esterno. Il report la classifica come creazione (`money_kind`).

Riscossione e manutenzione sono in `expenses` di `economy.json` (`tax_collection_share`,
`upkeep_per_development_above_base_monthly`; assenti = 0) e sono destinate fuori dal
modello, come corte e amministrazione. Formule, motivazioni e misure:
`docs/audit/ECONOMY_REBALANCING_REPORT.md`. I salvataggi di formato 16 le conservano nei
conti dell'ultimo mese; quelli di formato 15 le leggono come zero.

Esercito e rinforzi (Macrofase 4, fase 4.4A, [military.md](military.md)) sono
nella sezione `military` di `economy.json`: prezzi e mantenimento per tipo
(`units`), rinforzi (`reinforcement`), rimborso di un addestramento annullato
(50 %, `recruitment_refund`), costi dei comandanti. Il reclutamento si paga
all'inizio dell'addestramento, fuori dai conti mensili. I rinforzi sono
l'unica spesa che si rinuncia a fare: se tesoro più saldo del mese
diventerebbero negativi, quel mese non arrivano e la voce vale zero.

- **Tasse**: basse (×0,75, stabilità +0,05 al mese), normali, alte (×1,3,
  stabilità −0,08 al mese). La stabilità va da −3 a +3 e tende a zero di 0,02
  al mese.
- **Investimento** (un punto di sviluppo in una provincia propria e non
  occupata): costo = **guadagno nominale del punto × tempo di rientro**.
  - Guadagno nominale: ciò che il punto aggiunge al saldo mensile con tasse
    normali e stabilità zero (tasse + produzione − corte − riscossione delle sue tasse −
    manutenzione, se il punto è sopra la base), calcolato con le stesse
    formule dei conti; il prezzo non cambia con la politica fiscale del titolare.
  - Tempo di rientro: 144 mesi (12 anni) allo sviluppo base, più metà di questo
    per ogni punto sopra la base: sviluppo 4 → 18 anni, 6 → 30, 10 → 54,
    19 → 108. È il vincolo che impedisce di comprare sviluppo all'infinito.
  - Un punto costiero produce di più e costa in proporzione.
- **Prestiti**: 12 mesi di entrate (almeno 1 ducato), interesse 5 % annuo, al
  massimo 5; si rimborsano interi, il più vecchio per primo. Non hanno scadenza:
  non esiste un calendario dei rimborsi, il rimborso è una decisione.
- **Disavanzo**: un tesoro negativo a fine mese viene coperto da un **prestito
  forzato**, se c'è credito e non si è al massimo.
- **Bancarotta**: quando non si può più prendere a prestito, i debiti e gli
  arretrati del mese sono annullati **una volta**, la stabilità va al minimo e
  per **60 mesi** nessun banchiere presta (né prestiti volontari né forzati).
  Nel frattempo un disavanzo resta nel tesoro come arretrato (il tesoro può
  essere negativo) e la stabilità resta al minimo; finito il divieto torna il
  credito. Lo stato del credito (`credit_until`) è salvato con la partita.

## Decisioni

| Decisione | Requisiti | Costo immediato | Costo ricorrente | Beneficio | Durata | Rifiuto |
|---|---|---|---|---|---|---|
| Tasse basse | livello diverso dall'attuale | — | −25 % sulle tasse | +0,05 di stabilità al mese: entrate più alte nel lungo periodo | finché restano | «le tasse sono già a questo livello» |
| Tasse alte | idem | — | −0,08 di stabilità al mese | +30 % sulle tasse | finché la stabilità non scende | idem |
| Investimento | provincia propria, non occupata, sviluppo < 20, tesoro ≥ costo | guadagno × rientro | corte +0,02, manutenzione +0,03 e riscossione delle tasse del punto, al mese | +1 sviluppo: tasse e produzione | permanente | «servono X ducati, il tesoro ne ha Y» e gli altri requisiti |
| Prestito | province, credito aperto, meno di 5 prestiti | — | interessi 5 % annuo | 12 mesi di entrate subito | fino al rimborso | «nessun banchiere presta oltre 5 prestiti», «dopo la bancarotta nessun banchiere presta fino al …» |
| Rimborso | un prestito, tesoro ≥ suo capitale | il capitale | — | niente più interessi su quel prestito | — | «servono X ducati per rimborsare il prestito più vecchio, il tesoro ne ha Y» |

`set_tax_level`, `invest_in_province`, `take_loan`, `repay_loan` controllano i
requisiti con le stesse funzioni `can_*` che l'interfaccia usa per i pulsanti.
Le azioni del giocatore vengono scritte nel registro della partita, quelle di
routine dell'IA no. Ogni mese la chiusura dei conti dello Stato governato scrive
entrate, uscite, saldo e tesoro (`accounts`, o `deficit` con saldo negativo); il
prestito forzato è `forced_loan`; la bancarotta dice fino a quando il credito
resta sospeso. Notifiche e registro: [simulation.md](simulation.md).

## Interfaccia

Scheda dello Stato → **Economia**: tesoro, bilancio previsto, debito, andamento,
credito sospeso (dopo una bancarotta), entrate e uscite voce per voce, tasse,
stabilità, sviluppo, provincia scelta con costo dell'investimento, ciò che
rende al mese e in quanti anni si ripaga. Per lo Stato governato i pulsanti
(tasse, prestito con i suoi interessi mensili, rimborso, investimento nella
provincia selezionata) stanno in cima alla scheda; un pulsante spento spiega
che cosa manca. La barra in alto mostra tesoro e bilancio dello Stato
governato. Comando di script `action ID` (`tax:0..2`, `loan`, `repay`,
`invest:<provincia>`).

## IA economica

Vedi [ai.md](ai.md): stesse azioni e stessi controlli del giocatore, nessun
bonus. Ogni mese rimborsa i prestiti finché può; con stabilità sotto −2 abbassa
le tasse; **senza debiti** investe nella provincia meno sviluppata il denaro
oltre una riserva di **24 mesi di entrate**, solo se quel punto si ripaga entro
**240 mesi**.

## Bilanciamento (fase 3.1 della Macrofase 3)

Strumento: `aeternum_sim economy` (`src/sim/economy_study.*`). Esegue
l'economia e l'IA reali; due sonde nell'ordine mensile, dopo la chiusura dei
conti e dopo l'IA, separano interessi, prestiti forzati, rimborsi e
investimenti, e controllano ogni mese, per ogni Stato, l'identità
`tesoro = precedente + saldo + prestiti forzati`. Sceglie un campione
deterministico (entrate più alte, dimensione intermedia, piccoli Stati, tesoro
minimo, costi alti, margine basso, Venezia come riferimento) e confronta sei
politiche del giocatore su 240 mesi. Rapporti in `docs/reports/economy/`:

- `baseline-60-mesi.md/.json`: regole precedenti;
- `dopo-60-mesi.md/.json`: regole attuali, stesso campione;
- `dopo-600-mesi.md/.json`: 50 anni, per la crescita di lungo periodo.

Criteri fissati prima delle modifiche e risultati:

| # | Criterio | Prima | Dopo |
|---|---|---|---|
| K1 | Identità contabile ogni mese, tutti gli Stati | 0 anomalie | 0 anomalie |
| K2 | Rientro dell'investimento più economico 10–20 anni, crescente con lo sviluppo | 721 mesi (60 anni), mediana | 144 mesi (12 anni); 18 anni a sviluppo 4 |
| K3 | Primo investimento entro 12 mesi (≥ 5 province), entro 5 anni (1 provincia) | attesa mediana 86 mesi; 1 provincia: 276 mesi | mediana 10 mesi; Venezia e grandi Stati subito; 1 provincia: 48 mesi |
| K4 | Nessun livello di tasse sempre migliore | alte sempre meglio (Venezia, 240 mesi: 1.437 contro 1.388), basse mai | alte meglio a 12 mesi (125,3 contro 112,2), peggio a 240 (1.150,6 contro 1.388,1); basse il contrario (1.471,3) |
| K5 | Investire i risparmi conviene su 20 anni | patrimonio 21,5 contro 1.388, con 246 ducati di entrate in più | **in parte**: chi investe tutto, anche nei punti a 30+ anni, a 240 mesi ha meno patrimonio (36,2) ma entrate e sviluppo doppi (Venezia 56 → 115); conviene solo nei punti che si ripagano entro ~20 anni |
| K6 | Prestiti proporzionati; bancarotta che non crea denaro | prestito minimo 50 ducati (125 mesi di entrate per uno Stato di una provincia); bancarotta che annulla i debiti e lascia lo sviluppo comprato; tesoro azzerato a ogni mese di insolvenza | prestito = 12 mesi di entrate; annullamento una sola volta, 60 mesi senza credito, arretrati conservati |
| K7 | IA senza anomalie né cicli di debito; crescita dello sviluppo mondiale ≤ 15 % in 60 mesi | +4,2 % (investimenti in perdita) | +14,0 % (6.177 → 7.043); in 50 anni si ferma a +40 % (8.645) perché l'IA non compra punti oltre i 20 anni di rientro |

Tutti gli Stati restano senza deficit, debiti e bancarotte nei primi 60 mesi
senza scelte del giocatore: in pace e senza eserciti nessuna spesa ricorrente li
mette in difficoltà. Un deficit nasce solo da scelte (debito, tasse) o, in
futuro, dal mantenimento militare.

### Problemi aperti

- **Accumulo di denaro**: il tesoro complessivo passa da 4.797 a 25.262 ducati
  in 60 mesi e a 431.210 in 50 anni: raggiunto il limite di convenienza degli
  investimenti non c'è nulla su cui spendere. La prima spesa ricorrente sarà il
  mantenimento militare (Macrofase 4). Dalla fase 4.4A l'IA recluta: in 5 anni
  di `aeternum_sim run` gli Stati spendono 101,7 ducati al mese in eserciti
  (ultimo mese), senza debiti né disavanzi; lo studio di questa pagina
  (`aeternum_sim economy`) misura ancora l'economia senza eserciti e il suo
  effetto sull'accumulo non è stato rimisurato.
- I valori assoluti (entrate, corte, amministrazione) vengono dal prototipo e non
  da fonti storiche; il bilanciamento riguarda i rapporti, non i livelli.
- 41 nazioni non hanno province e quindi nessuna economia; molti piccoli Stati
  del campione hanno dati deboli (capitale non documentata, attribuzione
  incerta), segnalati nei rapporti.
