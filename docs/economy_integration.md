# Integrazione dell'economia, crisi e bilanciamento (fase commerciale 6)

Questa fase ha verificato che le fasi 1–5 funzionino insieme, ha corretto gli errori
trovati, ha riportato i prezzi a una scala coerente con le entrate degli Stati e ha
aggiunto il riconoscimento delle crisi.

**Tutti i valori sono parametri di progetto, non dati storici.**

- Codice nuovo: `src/sim/crises.hpp/.cpp`.
- Regole: `data/rules/crises.json`; cambiano `goods.json`, `trade.json` e `trade_policy.json`.
- Test: `tests/test_economy_integration.cpp`, 13 test di misura e di comportamento.

## Ordine di un mese

Il test `Integration.MonthlyOrderOfTheSystems` verifica l'ordine in cui si registrano
i sistemi:

| Sistema | Che cosa fa |
|---|---|
| `economy` | conti del mese: tasse, produzione in denaro, spese, interessi e prestiti degli Stati |
| `markets` | per ogni provincia: deterioramento, produzione, requisizioni, consumo proprio; scambi dentro ogni mercato; contratti; commercio dei mercanti tra mercati con trasporto e dazi; prezzi; limiti di conservazione; approvvigionamento |
| `finance` | rate e interessi dei prestiti tra parti, ristrutturazioni, insolvenze, mercato del credito; a gennaio dividendi e quote di gilda; IA degli Stati (compagnie, contratti) |
| `trade_policy` | scadenza di concessioni e trattati; commercio dell'anno; a gennaio revisione dei dazi dell'IA |
| `crises` | riconoscimento e decorso delle crisi da ciò che gli altri sistemi hanno lasciato |
| `ai_economy` | decisioni economiche ordinarie dell'IA |
| `currencies` | ogni anno: credibilità, cambio, livello dei prezzi |

**Indipendenza dall'ordine.** Dentro ogni sistema i risultati non dipendono
dall'ordine dei contenitori:
- le mappe sono ordinate per id;
- le ripartizioni usano il resto maggiore con spareggio sull'indice;
- i candidati sono ordinati con un ordine totale.

I test di determinismo delle fasi 2–5 lo verificano permutando l'ordine dei dati.

## Audit: problemi trovati e corretti

1. **Scala incoerente.** Lo Stato ricavava da un punto di sviluppo 0,125 d.c. al
   mese, ma quel punto produceva merci per soli 0,059 d.c.: le tasse valevano il
   doppio di tutta la produzione. Correzione nella sezione «Scala».
2. **Date «mai».** I giorni seriali prima del 1970 sono negativi, quindi la regola
   «nessun prestito fino al giorno X», con X = 0 cioè «mai», risultava vera. Due
   effetti:
   - 60 false crisi finanziarie nella prima misura;
   - nella scheda tutti i mercanti sarebbero apparsi «INSOLVENTI».

   Ora 0 significa «mai» ovunque.
3. **Trappola di liquidità.** Un mercante indebitato teneva da parte tutta la cassa
   per la rata, quindi non commerciava, non guadagnava e finiva per forza
   insolvente.
   - La riserva è tolta: un'operazione libera compra e vende nello stesso mese e non
     perde mai (protezione sugli arrotondamenti della fase 5), quindi la cassa a fine
     mese non è mai inferiore a quella iniziale.
4. **Dazi dell'IA irraggiungibili.** L'unico movente, il tesoro sotto i 6 mesi di
   entrate, non si verifica mai: i tesori partono da 6 mesi e crescono. Aggiunto il
   movente protezionistico (sezione «IA»).

### Bilanci verificati

`Integration.WorldMeasuresAndBalances`, ogni mese per 24 mesi sul mondo del 1444:

- **Merci.** Per ogni provincia e merce:
  `scorta iniziale + prodotto + comprato + importato − consumato − venduto − esportato − deperito = scorta finale`;
  inoltre il totale importato è uguale al totale esportato. Deperimento e
  requisizioni militari sono flussi espliciti.
- **Denaro.**
  `Σ (saldi commerciali + dazi) degli Stati + Σ (venduto − comprato − trasporto − dazi) dei mercanti = 0`,
  entro l'arrotondamento di una conversione per parte.

**Creazione e distruzione di denaro previste dalle regole**, non errori:
- dotazioni iniziali di tesori e case mercantili;
- entrate e spese dei conti statali (fase 3.4);
- prestiti dei «banchieri» agli Stati;
- annullamento dei debiti alla bancarotta.

Restano invece trasferimenti, senza creare denaro:
- un prestito insolvente: il denaro era già passato al debitore e il creditore perde
  il residuo;
- canoni, dividendi e quote di gilda.

## Scala dei prezzi

**Origine del problema.** I prezzi della fase 2 erano stati fissati senza riferimento
alle entrate statali.

**Ancora di progetto** (non storica): un punto di sviluppo produce circa **dieci
volte** ciò che lo Stato ne ricava. Ne segue la correzione:
- prezzi base delle merci ×20;
- costi di trasporto ×20, così il rapporto tra trasporto e prezzo resta quello della
  fase 3;
- tetto dei percorsi ×20.

Il test `Integration.ScaleOfGoodsAgainstTheTreasury` verifica il rapporto entro un
fattore 2.

**Che cosa non cambia:**
- quantità, tasse, entrate e spese degli Stati;
- capitali dei mercanti;
- soglie dell'IA in mesi di entrate;
- aliquote, che sono in proporzione.

Il capitale dei mercanti resta lo stesso: davanti a scambi più ricchi diventa un
vincolo vero, non un dono.

**Salvataggi.** Formato 15, con migrazione 14 → 15: i prezzi dei mercati, i costi dei
collegamenti e i prezzi dei contratti salvati sono moltiplicati per lo stesso
fattore. Il test `Integration.MigrationRescalesPrices` lo verifica.

| Misura (mondo del 1444, 2 anni, Venezia al giocatore) | Prima | Dopo la scala | Dopo la protezione |
|---|---:|---:|---:|
| valore della produzione di un punto / entrate dello Stato | 0,47× | 9,4× | 9,4× |
| importazioni tra mercati (valore base, d.c. al mese) | 1 | 37 | 36 |
| entrate degli Stati (d.c. al mese) | 797 | 797 | 797 |
| entrate doganali in 24 mesi | 0 | 0 | 27,1 d.c. |
| Stati con dazi | 0 | 0 | 94 su 258 |
| compagnie fondate | 0 | 3 | 3 |
| contratti di fornitura | 18 | 20 | 20 |
| capitale mancato ai mercanti in 24 mesi | 0 | 0 | 0 |
| prestiti tra parti | 0 | 0 | 0 |
| crisi registrate | 64 (60 false) | 3 | 10 (3 di approvvigionamento, 7 commerciali) |
| Stati IA con tesoro ≥ 24 / ≥ 36 mesi | 130 / 0 | 91 / 7 | 95 / 8 |

## Inflazione e moneta

**Il modello è quello delle fasi 1–2, ora verificato come catena causale:**

`debito insostenibile o bancarotta → credibilità ↓ → cambio ↓ → livello dei prezzi ↑ (con ritardo) → prezzi nominali ↑`

Il prezzo reale resta quello del mercato, quindi l'effetto non è contato due volte. Il
test `Integration.InflationFollowsCredibilityAndMakesNoWealth` verifica le
conseguenze:
- il prezzo nominale sale e torna al reale quando lo si normalizza;
- il tesoro conserva la sua cifra nominale e perde valore;
- un debito nella valuta pesa meno in d.c.;
- nessuna ricchezza reale viene creata;
- livello dei prezzi entro 0,25–4 e cambio sempre positivo.

**Nel mondo, in 2 anni senza guerre, nessuna valuta si muove**: credibilità minima 700,
livello dei prezzi sempre 1000. La causa non c'è: nessuno Stato va in deficit
abbastanza da indebitarsi.

Non ho aggiunto un'inflazione da quantità di moneta. Gli unici stock di moneta, cioè
i tesori e i capitali mercantili, sono tesaurizzati, non spesi: legarvi i prezzi
renderebbe inflazionistico l'accumulo dei tesori, che è un problema noto della fase
3.4, invece di risolverlo.

**Svalutazioni.** Non esistono: il campo `seigniorage` resta preparato.

## Crisi (`GameState::crises`)

Le crisi riconoscono uno squilibrio già presente, con la sua causa scritta e i
numeri. Ne seguono durata e misura e le chiudono quando la misura resta oltre la
soglia di recupero per 3 mesi.

**Non aggiungono penalità.** Il test lo verifica: tesoro e approvvigionamento sono
identici con e senza crisi. Non c'è mai sorteggio.

| Crisi | Si apre | Effetti (dei sistemi esistenti) | Finisce |
|---|---|---|---|
| approvvigionamento (`state:TAG`) | 3 mesi di fila con almeno il 10% del valore dei beni essenziali mancante alla popolazione; la causa elenca le merci | entrate delle province ridotte (fase 2), prezzi più alti, contratti e importazioni | 3 mesi sotto il 10% |
| finanziaria (`merchant:ID`) | rate in ritardo («late») o prestito insolvente («insolvent») | arretrati; nessun credito per 24 mesi dopo l'insolvenza | 3 mesi senza arretrati né esclusione |
| commerciale (`state:TAG`) | commercio con altri mercati sotto il 50% della media degli ultimi mesi, **solo con una causa** tra guerre, blocchi, embarghi o dazi introdotti negli ultimi 2 mesi | quelli di guerra, blocco, embargo e dazi | sopra l'80% della media iniziale |
| monetaria (valuta) | credibilità ≤ 35% o livello dei prezzi ≥ 150%; la causa cita bancarotta, debito, stabilità | cambio e potere d'acquisto | credibilità ≥ 50% e prezzi ≤ 130% |

**Ristrutturazione.** Un debitore a un mese dall'insolvenza che ha commerciato
nell'anno riceve, una volta sola, il residuo ridistribuito sul **doppio** del
termine: la rata si dimezza e nulla è condonato.

**Insolvenza.** Si applica la regola della fase 4. Non ci sono catene di contagio né
salvataggi.

**Interfaccia.** La sezione «Crisi economiche» della scheda Economia mostra per lo
Stato, i suoi mercanti e la sua valuta:
- la causa e da quanti mesi dura;
- quando finisce e che cosa aiuta;
- quante crisi sono già state superate.

## Mercanti, compagnie, credito: l'analisi

| Sistema | Condizione | Quanto spesso, nel mondo | Perché | Decisione |
|---|---|---|---|---|
| compagnie | tesoro ≥ 36 mesi di entrate, a gennaio | 3 fondate in 2 anni (8 Stati oltre la soglia) | i tesori crescono di circa un mese di entrate al mese | soglia invariata: con 24 mesi sarebbero 95 Stati al secondo anno, cioè più di un terzo del mondo |
| credito | un mercante a cui manca capitale per un margine che vede | mai (capitale mancato = 0) | il denaro torna nello stesso mese e ogni casa importa per meno di 1 d.c. al mese contro un capitale di 0,5–4 d.c. | nessun prestito forzato; `Integration.CreditWhenThereIsARealNeed` prova che il credito nasce dove c'è il bisogno |
| dazi (entrate) | tesoro < 6 mesi | mai | i tesori crescono | invariato, ma non è più l'unico movente |
| dazi (protezione) | importazioni dell'anno > 1,5 volte le esportazioni, almeno 1 d.c. | 94 Stati al primo gennaio | spezie, seta e tessuti vengono da pochi produttori | **nuovo** |

## IA

- **Movente protezionistico.** Ogni gennaio uno Stato IA confronta le importazioni e
  le esportazioni dell'anno (merci non essenziali, ai prezzi base):
  - mette un dazio d'importazione del 10% se le importazioni superano 1,5 volte le
    esportazioni;
  - lo toglie quando le esportazioni le raggiungono e il tesoro è ampio.

  L'isteresi evita le oscillazioni. Le decisioni avvengono solo a gennaio e i cereali
  restano esenti.
- **Movente fiscale.** È quello della fase 5.
- **Stesse azioni del giocatore** (`set_tariff`, `found_company`, `sign_contract`),
  nessuna risorsa gratuita. Il test `Integration.AiProtectsAgainstALastingDeficit` lo
  verifica.
- **Non fatto:** l'IA non propone trattati e non concede monopoli. Le proposte
  andrebbero integrate con le proposte diplomatiche esistenti, rivolte oggi solo al
  giocatore: lo lascio a una fase futura.

## Prestazioni

Build `ci`, mondo del 1444, un anno, misura dei test:
- 108–175 ms senza mercanti né politica;
- 177–197 ms con tutto.

## Limiti

- **Moneta:** nessun deficit nei primi anni senza guerra, quindi credibilità e prezzi
  fermi. La loro dinamica va osservata in una campagna lunga con le guerre.
- **Accumulo dei tesori:** irrisolto (fase 3.4).
- **Capitale circolante:** le rate prendono tutta la cassa del debitore, anche quella
  per commerciare. Un mercante ristrutturato può fallire comunque. Va deciso se una
  rata debba lasciare una parte di capitale circolante.
- **Protezione:** riguarda molti Stati (94 su 258); va confermata sul lungo periodo.
- **Interfaccia:** non osservata nel gioco: verificata solo per compilazione e dati.
- **Collaudo di lungo periodo:** non eseguito
  ([piano](reports/economy/piano-collaudo-lungo-periodo.md)).
