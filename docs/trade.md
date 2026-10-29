# Reti commerciali, trasporti e flussi tra mercati (fase commerciale 3)

I mercati regionali della fase 2 ([goods.md](goods.md)) sono i nodi di una rete
di collegamenti via terra e via mare. Ogni mese le merci si spostano da un
mercato in eccedenza a uno in carenza, ma solo quando la differenza di prezzo
paga il trasporto lungo un percorso aperto e con capacità residua.

Non esiste una «forza commerciale»: il commercio nasce da prezzi, scorte,
collegamenti, costi e capacità.

**Tutti i costi, le capacità e i pesi sono parametri di progetto, non dati
storici.** Nessuna fonte verificata è stata usata per il trasporto del XV secolo.

- Codice: `src/sim/trade.hpp/.cpp`; integrazione in `src/sim/goods.cpp`.
- Regole: `data/rules/trade.json`; pesi in `data/rules/goods.json` (`transport.tonnes_per_unit`).
- Test: `tests/test_trade.cpp`.

## La rete

| Collegamento | Quando esiste | Dati usati |
|---|---|---|
| terra | due province di mercati diversi hanno un confine di terra | grafo delle adiacenze della mappa |
| mare | province costiere dei due mercati sulla stessa zona navigata, o su due zone navigate adiacenti | zone di mare e loro passaggi (`SeaZoneRecord::links`) |

**Mare aperto.** Le zone di categoria `ocean` non sono navigate in questa fase:
nessuna traversata oceanica, solo cabotaggio tra mari, golfi e stretti. Così
nessun collegamento unisce automaticamente tutte le coste del mondo.

**Attributi di ogni collegamento:**
- **Id stabile:** `lnk_<mercato a>_<mercato b>_<modo>`, con a < b.
- **Lunghezza:** in km, tra i centri dei due mercati. Il centro è la media dei
  `label_point` delle sue province.
- **Costo:** per tonnellata, `costo per collegamento + costo per 100 km × km / 100`.
- **Capacità:** in tonnellate al mese.
- **Zone attraversate:** solo per il mare.

**Salvataggio.** La topologia si costruisce una volta dalla mappa e viene
salvata, come l'appartenenza ai mercati: una partita caricata non dipende dalla
mappa. Lo stato del mese (aperto, chiuso, usato) si ricalcola.

**Nel mondo del 1444:** 126 mercati, 158 collegamenti via terra, 247 via mare,
26 mercati senza alcun collegamento (isole sull'oceano).

**Non rappresentati.** Strade, fiumi navigabili, porti e terreno non esistono nei
dati: la terra costa uguale ovunque. Il modello è pronto per ricevere costi per
collegamento da dati futuri: `cost_micro` e `capacity` sono per singolo
collegamento.

## Costi e capacità

| | Terra | Mare |
|---|---:|---:|
| costo per tonnellata ogni 100 km | 0,0015 d.c. | 0,0001 d.c. |
| costo per tonnellata per collegamento (carico, porti) | 0 | 0,0003 d.c. |
| capacità al mese | 150 t | 800 t |

**Una sola convenzione.** Il costo è reale (d.c. al potere d'acquisto della
moneta di conto) per tonnellata. Il costo di una merce è il suo peso per unità
moltiplicato per quel costo. Pesi per unità:
- cereali, pesce, sale, legname, ferro: 1 t;
- bestiame: 0,4 t per capo;
- tessuti: 0,02 t per pezza;
- utensili e armi: 0,05 t per cassa;
- spezie e seta: 0,1 t per quintale.

Il trasporto non ha perdite: nessun calo implicito.

**Capacità condivisa.** Le merci che usano lo stesso collegamento ne dividono la
capacità. Va per prima la merce con il margine più alto per tonnellata.

## Percorsi

**Algoritmo.** Dijkstra sul costo per tonnellata, da ogni mercato, sui soli
collegamenti aperti:
- da ogni mercato si tengono le 24 destinazioni più economiche entro 0,05 d.c.
  per tonnellata;
- spareggio a parità di costo: il percorso che passa per il mercato con l'id
  minore, poi per il collegamento con l'id minore.

**Invalidazione.** I percorsi si ricalcolano solo quando cambia l'insieme dei
collegamenti aperti (`TradeRoutes::refresh`). In pace si calcolano una volta
sola. Non sono salvati: si ricostruiscono identici dallo stato.

## Arbitraggio e flussi

Ogni mese, dopo gli scambi interni di ogni mercato e prima dei prezzi:

1. **Offerte e richieste residue.**
   - L'offerta di un mercato è la scorta delle sue province oltre un mese della
     loro domanda.
   - La richiesta è ciò che manca ancora alla popolazione, già ridotto dal limite
     di spesa del suo Stato (fase 2).
2. **Candidati.** Per ogni coppia esportatore → importatore collegata da un
   percorso e ogni merce, si confrontano i prezzi come **valore di cambio in d.c.**
   del prezzo nominale di ogni mercato, mai come numeri di valute diverse.
   - Il flusso conviene solo se `prezzo importatore − prezzo esportatore − trasporto > 0`.
   - Gli Stati principali dei due mercati non devono essere in guerra.
3. **Allocazione.**
   - Ordine: margine per tonnellata decrescente, poi id della merce,
     dell'esportatore e dell'importatore. L'ordine è totale, quindi il risultato
     non dipende dall'ordine delle strutture dati.
   - Ogni flusso è limitato dall'offerta, dalla richiesta e dalla capacità residua
     di ogni collegamento del percorso.
   - Le quantità si ripartiscono tra le province per resto maggiore.
4. **Applicazione.** Ogni flusso è applicato per intero e una volta sola:
   - l'origine perde esattamente ciò che la destinazione riceve;
   - l'importato è consumato subito, come l'acquistato nel mercato;
   - nessun flusso può fallire a metà.

**Conservazione delle merci.** Per ogni provincia e merce vale:

`scorta iniziale + prodotto + comprato + importato − consumato − venduto − esportato − deperito = scorta finale`

**Prezzi.** Con il modello della fase 2 invariato, l'importato si aggiunge
all'offerta vista dal mercato importatore e l'esportato si toglie da quella
dell'esportatore. I prezzi si avvicinano e il margine si chiude. Limiti e
smorzamento della fase 2 restano.

## Chi paga e chi incassa

| | |
|---|---|
| L'importatore paga | il prezzo dell'esportatore più il trasporto, in d.c., arrotondato per eccesso: nessuna quantità arriva gratis |
| L'esportatore incassa | tutto il pagamento, trasporto compreso: le merci viaggiano con i suoi vettori |
| Conversione | il saldo netto di ogni Stato, una volta sola al mese, con `convert` dalla moneta di conto alla sua valuta |
| Commissioni, dazi, pedaggi | nessuno (fase 5) |

Il trasporto non viene registrato due volte: è parte del pagamento all'esportatore.

Il denaro non si crea. In d.c. i saldi degli Stati si annullano salvo
l'arrotondamento, mezzo millesimo per conversione. I test lo verificano su un
anno del mondo e con cambi diversi tra le parti.

### Produzione in denaro e produzione fisica

Le due rappresentazioni restano separate e non sono unificate:
- `Ledger::production` è il reddito dallo sviluppo;
- le merci sono fisiche.

Il commercio muove denaro solo nei pagamenti tra Stati e il trasporto rientra in
quei pagamenti, quindi i ricavi commerciali non duplicano `Ledger::production`.

## Guerra e blocchi navali

- **Guerra.** Un collegamento tra mercati i cui Stati principali (quelli con più
  sviluppo) sono in guerra è chiuso, con motivo `war`. Due Stati in guerra non
  commerciano tra loro neppure passando per un terzo mercato.
- **Blocchi navali.** Il sistema militare **non ha flotte**, quindi non esistono
  blocchi reali. È pronta solo la struttura:
  - `GameState::naval_blockades` (zona → Stato che la blocca), impostata da
    `set_naval_blockade` e rimossa da `lift_naval_blockade`;
  - un blocco chiude i collegamenti per mare attraverso quella zona verso i
    nemici di chi blocca, con motivo `blockade`;
  - i percorsi si ricalcolano.

  Nessuna regola di gioco crea blocchi. Servono flotte e controllo delle zone di
  mare: è un prerequisito mancante.

## Mercanti (fase 4)

Con le regole dei mercanti installate, i flussi descritti sopra non sono più
automatici: li eseguono mercanti e compagnie con il loro capitale, sugli stessi
candidati (`trade_opportunities`). Vedi [merchants.md](merchants.md).

## Embarghi commerciali (fase 3.1)

**Cos'è.** Uno Stato proclama un embargo contro un altro e lo mantiene finché non
lo revoca. Non ha costi diplomatici in questa versione.

**Dove si attiva.** Nella scheda dello Stato bersaglio, scheda «Diplomazia», con
le azioni «Proclama un embargo commerciale» e «Revoca l'embargo commerciale». La
sezione «Embarghi commerciali» tiene separati quelli imposti dal nostro Stato e
quelli imposti contro di noi.

**Rappresentazione.** Non serve una struttura nuova: è un `Treaty` di tipo
`embargo` con `a` = chi lo proclama, `b` = il bersaglio e `until = 0`.
- Le altre letture dei trattati filtrano per tipo o per scadenza.
- È salvato con i trattati e il checksum lo include già.
- Il formato di salvataggio non cambia (12) e non serve migrazione.
- Quando uno Stato perde tutte le province i suoi trattati finiscono, embarghi
  compresi.

**Applicazione.** Mentre un embargo di A contro B è in vigore, nessuna provincia
di A scambia merci con una provincia di B, in nessuna direzione:
- **dentro un mercato:** gli scambi della fase 2;
- **tra mercati:** i flussi della fase 3, qualunque sia il percorso. Il controllo
  riguarda gli Stati delle due province, non i mercati attraversati, quindi un
  percorso attraverso il mercato di un terzo non aggira il divieto.

**Come si ripartisce** (`allocate_deals`):
- **senza coppie vietate tra i partecipanti:** una ripartizione unica, identica
  alla fase 3;
- **con una coppia vietata:** i compratori si raggruppano per Stato, in ordine di
  sigla. Ogni gruppo compra in proporzione solo dai venditori consentiti e paga
  solo loro.

**Elusione.** Nel modello attuale le merci comprate o importate si consumano
subito e non entrano nelle scorte: un terzo vende soltanto ciò che produce. Non
può quindi rivendere al bersaglio le merci di chi ha proclamato l'embargo. Non si
traccia l'origine della merce, perché il modello non la riesporta mai.

**Sostituzione.** Resta possibile: un terzo che compra da A consuma meno della
propria produzione e può venderne di più a B. È un effetto economico lecito, non
contrabbando.

**Rispetto a guerra e blocchi navali.** Sono condizioni distinte:
- un embargo non chiude collegamenti, che restano aperti per gli altri Stati;
- un embargo non riapre ciò che una guerra o un blocco chiudono;
- la revoca di un embargo non riapre ciò che resta chiuso per altri motivi.

**Effetti economici.** Vengono solo da offerta, domanda e accesso:
- il bersaglio ha carenze maggiori e prezzi più alti;
- chi proclama l'embargo vende meno e il suo prezzo non sale;
- dove esistono, si usano altri fornitori leciti.

Nessun moltiplicatore e nessuna compensazione.

**Limite.** Gli scambi dentro un mercato con un embargo tra i partecipanti
danno la precedenza ai compratori per ordine di sigla. La scelta è
deterministica ma non proporzionale tra Stati diversi.

## Effetto sulle carenze (misure, `Trade.ShortageMetrics`)

Mondo del 1444, 2 anni, con economia, valute, merci, commercio e IA economica:

| | Province |
|---|---:|
| con carenza di cereali, senza commercio tra mercati | 79 |
| con carenza di cereali, con commercio | 79 |
| di cui senza Stato (nessuno paga: non commerciano per costruzione) | 30 |
| di cui senza cereali coltivati (oltre 62°) | 30 |
| di cui altre (Svezia e Finlandia, tra 55° e 62°), tutte in mercati collegati | 19 |

Nel mondo non arrivano cereali da altri mercati.
- **Merci che viaggiano:** spezie, seta e tessuti, che valgono molto per
  tonnellata; per esempio spezie dall'India al Mediterraneo, seta dalla Cina.
- **Perché i cereali no.** Con le regole dei prezzi della fase 2, una carenza del
  30% alza il prezzo di circa il 18%. Il margine tra Baltico e Finlandia, circa
  0,0006 d.c./t, resta sotto il trasporto, circa 0,0011 d.c./t.
- **Il meccanismo funziona.** Nei test, con margine sufficiente i cereali
  arrivano e la carenza e il suo costo in entrate diminuiscono
  (`GoodsFlowFromSurplusToDeficit`).
- **Nessuna correzione forzata.** Elasticità dei prezzi e costi di trasporto non
  sono stati ritoccati per ottenere un risultato migliore. È una decisione di
  bilanciamento aperta.

## Prestazioni (build `ci`, mondo del 1444)

Prima della fase 3 un mese di mercati costava circa 6–14 ms: la misura varia
molto tra le esecuzioni.

| Misura | Valore |
|---|---|
| costruzione dei percorsi | 1,2–1,4 ms, una volta in pace |
| un mese di mercati con commercio tra mercati | 7,6–8,7 ms |
| un anno, economia + merci + IA economica | 99–141 ms senza commercio, 118–175 ms con commercio |

Il collaudo di lungo periodo con tutti i sistemi (`aeternum_sim`) **non è stato
eseguito**: non è autorizzato.

## Limiti

- **Tempi di viaggio:** non modellati. Un flusso arriva nel mese in cui parte,
  anche dall'India al Mediterraneo.
- **Lunghezze:** misurate tra i centri dei mercati, che sono grandi (celle di
  20°×15°). Per il mare la lunghezza non segue la costa.
- **Ritrasporto:** le merci importate si consumano subito e non vengono
  riesportate.
- **Mercati senza Stato:** non commerciano.
- **Diritti di transito:** non esistono. Un collegamento è aperto o chiuso solo
  per guerra o blocco; trattati di transito, dazi ed embarghi sono della fase 5.
