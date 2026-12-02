# Merci, produzione, domanda e mercati regionali (fase commerciale 2)

- Le **province** producono, consumano e tengono scorte.
- I **mercati regionali**, che riuniscono più province, formano i prezzi e
  scambiano ciò che avanza a una provincia e manca a un'altra.
- Gli scambi tra Stati di valute diverse si pagano con i cambi della fase 1.
- I beni essenziali mancati riducono le entrate della provincia.

**Tutti i valori sono parametri di progetto.** Riguarda quantità, prezzi base,
consumi, aree di produzione e celle dei mercati. Il dataset del 1444 non
contiene produzione, consumi, prezzi né popolazione per provincia: niente di
tutto questo va letto come dato storico.

- Codice: `src/sim/goods.hpp/.cpp`.
- Regole: `data/rules/goods.json`.
- Test: `tests/test_goods.cpp`.

## Grandezze e unità

| Grandezza | Tipo | Unità |
|---|---|---|
| quantità fisica | `Quantity` (intero a 64 bit) | millesimi dell'unità della merce (tonnellata, capo, pezza, cassa, quintale) |
| denaro | `Money` | millesimi della valuta (fase 1) |
| prezzo reale | `MarketGood::price_micro` | milionesimi di ducato di conto per unità, al potere d'acquisto della moneta di conto |
| prezzo nominale | `nominal_price` → `Amount` | milionesimi della valuta del mercato per unità |

**Quantità e denaro non si confondono.** Una scorta di 100 tonnellate di grano
vale `value_of(quantità, prezzo)`, non 100 di qualche moneta. Per questo:
- le due grandezze hanno tipi e funzioni distinti;
- un importo porta sempre la sua valuta (`Amount`).

## Prezzi, valute e livello dei prezzi

Una valuta C ha cambio `r` (milionesimi di d.c. per unità) e livello dei prezzi
`pl` (millesimi). Le conversioni sono:

```
nominale = reale × pl / 1000 × 1e6 / r       (unità di C)
reale    = nominale × r / 1e6 × 1000 / pl
valore di cambio in d.c. = nominale × r / 1e6 = reale × pl / 1000
```

**Come si muove il prezzo nominale:**
- sale se il livello dei prezzi sale;
- sale anche se la valuta vale meno (cambio più basso).

**Il prezzo reale è unico.** Ogni conversione parte da lì, una sola volta
(`to_nominal_micro`, `to_real_micro`, `exchange_value_micro`).

**Il livello dei prezzi ora agisce.** Nella fase 1 era un campo preparato e
fermo. Ora ogni anno copre un terzo della distanza da `1000 × intrinseco / cambio`
(`currencies.json`, voce `price_level`): una valuta che perde credibilità vede
salire i suoi prezzi interni, con ritardo. Ha tre effetti:
1. cambia i prezzi nominali del mercato, cioè quanto paga in unità della sua
   valuta chi compra;
2. cambia il valore in d.c. dei pagamenti. Un mercato con prezzi interni alti
   rispetto al cambio fa pagare di più gli acquirenti stranieri, finché il cambio
   e il livello dei prezzi non si riallineano;
3. cambia il costo degli acquisti nel limite di spesa dei compratori.

La convenzione è verificata dai test: prezzi nominali diversi con prezzi reali
uguali, la normalizzazione che restituisce il valore reale, e nessuna somma tra
valute diverse.

## Merci (catalogo)

11 merci in 4 categorie, con id stabili.

| Categoria | Merci |
|---|---|
| alimentari | cereali, bestiame, pesce, sale |
| materie prime | legname, ferro |
| manufatti | tessuti, utensili, armi |
| merci di pregio | spezie, seta |

Ogni merce ha:
- id, nome, categoria, unità al singolare e al plurale, prezzo base reale;
- regole di produzione:
  - per punto di sviluppo;
  - solo sopra la soglia delle città, per i manufatti;
  - solo sulle coste, per pesce e sale;
  - fasce di latitudine, per cereali e legname;
  - riquadri geografici, per spezie e seta;
- regole di domanda: per sviluppo, per città, per 1000 uomini degli eserciti
  presenti;
- deterioramento mensile e limite di conservazione, in mesi;
- scorte iniziali.

Aggiungere una merce significa aggiungere una voce al file: produzione, domanda,
scorte e prezzi non cambiano. Il caricamento rifiuta id ripetuti, prezzi non
positivi, unità mancanti e conservazione non valida.

Limiti dichiarati nei dati:
- il ferro è uniforme, perché mancano dati sui giacimenti;
- il sale è solo marino;
- spezie e seta stanno in riquadri approssimativi di progetto;
- mancano carbone, pietra, rame, carta, artiglieria e prodotti coloniali
  americani. Senza dati sulle risorse o senza i sistemi che li usano (rotte,
  colonie) non sarebbero significativi.

## Sostituto della popolazione e domanda

Non esiste una popolazione: il dataset non ne ha, 0 province su 2934. La domanda
viene dallo **sviluppo** della provincia, la grandezza dell'economia esistente,
più gli **uomini degli eserciti** fermi nella provincia. Non si ricava una
popolazione storica dallo sviluppo.

Per ogni merce e provincia si registra:

| Voce | Significato |
|---|---|
| `demand` | domanda potenziale: abitanti più eserciti |
| `consumed` | consumo effettivo: dalle scorte proprie, da quanto requisito e da quanto comprato |
| `unmet` | domanda insoddisfatta, cioè `demand − consumed` |
| `requisitioned` | preso dagli eserciti presenti, senza pagare |
| `produced`, `bought`, `sold`, `spoiled`, `stock` | produzione, acquisti, vendite, deterioramento e scorte oltre il limite, scorta finale |

Ogni mese, per ogni provincia e merce, vale questa identità (verificata dai
test):

`scorta iniziale + prodotto + comprato − consumato − venduto − deperito = scorta finale`

Dalla fase 3 l'identità include anche importato ed esportato ([trade.md](trade.md)).

**Conseguenze delle carenze.** Una merce `essential` (oggi i cereali) mancata
alla popolazione riduce tasse e produzione della provincia nel mese seguente:
fino al 30% con una carenza totale (`ProvinceEconomy::supply_permille`, letto
da `add_province`). Nessuna merce viene creata per coprire la domanda.

## Mercati regionali

Il modello è ibrido: le province tengono produzione, domanda e scorte; il
mercato forma i prezzi e alloca gli scambi.

**Come si formano i mercati** (`build_markets`), in modo provvisorio e
sostituibile:
- province nella stessa cella di 20° × 15°, unite da un confine di terra o da
  una zona di mare comune;
- la posizione è il `label_point` della provincia. I `seed` della mappa sono
  vuoti per le province ricavate dalle unità amministrative;
- i confini politici non contano;
- una provincia isolata è un mercato a sé;
- senza mappa, ogni provincia è un mercato.

Non è una rete logistica: niente percorsi, capacità né rotte (fase 3).

**Identificativi e salvataggio.**
- Id stabile: `mkt_` più l'id più piccolo tra le province del mercato.
- Nome: «mercato di» più la provincia più sviluppata.
- L'appartenenza è salvata, quindi una partita non dipende dalla mappa.
- Valuta del mercato: quella dello Stato con più sviluppo nel mercato,
  ricalcolata ogni mese.

## Un mese (sistema `markets`, dopo i conti dell'economia)

Ogni fase legge solo ciò che le fasi precedenti hanno finito di scrivere. Una
quantità non viene mai contata due volte e il risultato non dipende dall'ordine
delle province.

**1. Ogni provincia, da sola**, nell'ordine:
1. deterioramento;
2. produzione, una volta al mese;
3. requisizione degli eserciti;
4. consumo proprio;
5. domanda insoddisfatta.

**2. Ogni mercato, merce per merce.**
1. **Offerte.** Ogni provincia offre la scorta oltre un mese della propria
   domanda.
2. **Richieste.** Ogni provincia chiede ciò che manca alla sua popolazione, ridotto
   in proporzione se il costo totale supera ciò che lo Stato può spendere: il 10%
   del tesoro al mese.
3. **Quantità scambiata.** È il minimo tra offerta e richiesta, ripartito tra
   venditori e compratori per resto maggiore, con gli spareggi nell'ordine degli
   id. Le parti sommano esattamente al totale.
4. **Pagamento.** I compratori pagano al prezzo nominale, nella valuta del
   mercato. Il totale pagato viene ripartito tra i venditori secondo le quantità
   vendute, quindi il mercato non crea né distrugge denaro.
5. **Regolamento tra Stati.** Si regola solo il saldo netto di ogni Stato nel
   mercato, convertito con `convert` nella sua valuta.
   - Il saldo va nel tesoro e in `CountryEconomy::trade_balance`.
   - Le province dello stesso Stato si scambiano merci senza movimento di denaro.
   - Le province senza Stato non commerciano.

**3. Prezzi, conservazione e approvvigionamento.**

```
offerta = Σ produzione del mese + Σ scorta / mesi di conservazione
domanda = Σ domanda potenziale
pressione = (domanda − offerta) / (domanda + offerta)          (−1..1)
obiettivo = base × (1 + elasticità × pressione)                limitato a 0,25–4 × base
prezzo  += (obiettivo − prezzo) × 0,25                          smorzato, mai nullo
```

Le scorte contano distribuite sui mesi in cui si conservano: altrimenti una
costa con due anni di sale terrebbe il prezzo sempre al minimo.

Alla fine si applica il limite di conservazione (al massimo `mesi ×
max(domanda, produzione)`) e si calcola l'approvvigionamento dei beni essenziali.

## Chi paga, chi incassa, in quale valuta

| Passo | Valuta |
|---|---|
| prezzo | nella valuta del mercato, quella dello Stato con più sviluppo nel mercato |
| il compratore paga | `convert(importo nella valuta del mercato → sua valuta)`, sull'**economia privata** del suo Stato (P0.3.2; prima sul tesoro) |
| il venditore incassa | `convert(importo nella valuta del mercato → sua valuta)`, sull'economia privata del suo Stato |
| diritto di mercato | il 10 % di ciò che le province vendono, dall'economia privata del venditore al tesoro del suo Stato |
| commissioni di cambio | nessuna: non servono in questa fase e non sono introdotte |

**Economia privata (P0.3.2).** Ogni Stato ha un conto per i produttori e i consumatori delle sue province (`CountryEconomy::private_money`, nella sua valuta).

Il conto:
- incassa ciò che le province vendono, nel mercato e ai mercanti, trasporto compreso: i vettori sono la sua gente;
- paga ciò che compra;
- riceve ciò che lo Stato spende per la sua gente (`economy.md`);
- in un mese spende al più la metà del suo denaro, quindi non scende mai sotto zero;
- è avviato una volta con 3 mesi di acquisti attesi (`expected_purchases`), pagati dal tesoro, al più metà del tesoro.

I contratti di fornitura restano pagati dal tesoro dello Stato che li firma. Parametri: `markets.private_economy` in `goods.json`. Formule e misure: `docs/audit/ECONOMY_REBALANCING_REPORT.md`.

Il costo della conversione non esiste: entrambe le parti convertono allo stesso
cambio, passando per la moneta di conto. In d.c. le due parti si bilanciano
salvo l'arrotondamento: mezzo millesimo per conversione. I test lo verificano su
un anno del mondo del 1444.

`pay()` è il pagamento generico tra due Stati, testato con cambi diversi.

## Salvataggi

**Formato 11:**
- `state.goods.provinces`: mercato, geografia e i nove flussi di ogni merce;
- `state.goods.markets`: nome, valuta, province, e per ogni merce prezzo,
  offerta, domanda e quantità scambiata;
- `economy.provinces[id][2]`: l'approvvigionamento;
- `countries.<tag>.trade_balance`: il saldo commerciale del mese.

**Migrazione 10 → 11.** Il passo di migrazione non trasforma nulla.
`install_goods` trova la partita senza mercati e li costruisce dalla mappa, come
in una partita nuova, con scorte iniziali deterministiche.

**Checksum.** Include scorte, mercato di appartenenza, prezzi,
approvvigionamento (se diverso da 1000), saldo commerciale (se diverso da 0) e
livello dei prezzi (se diverso da 1000). Una partita senza merci ha la stessa
checksum di prima.

## Prestazioni

Misurate con `tests/test_goods.cpp`, build `ci`, mondo del 1444 con 2934
province, 11 merci e i mercati costruiti dalla mappa:
- un mese di tutti i mercati costa 9–11 ms;
- un anno di campagna con economia e IA economica passa da circa 20–30 ms a
  140–155 ms.

Il calcolo avviene una volta al mese, non per frame né per evento
dell'interfaccia. Il collaudo di lungo periodo con tutti i sistemi
(`aeternum_sim`) **non è stato eseguito**: non è autorizzato.

## Limiti e debito

- La produzione in denaro dell'economia (`Ledger::production`) resta quella di
  prima, calcolata dallo sviluppo. Le merci sono uno strato fisico che tocca il
  denaro in due punti:
  - gli scambi tra Stati;
  - la riduzione delle entrate per carenza.

  Unificare le due rappresentazioni, cioè ricavare la produzione in denaro dal
  valore delle merci, cambierebbe il bilanciamento dell'economia. È una decisione
  da prendere con uno studio di lungo periodo.
- Gli eserciti requisiscono senza pagare, e una carenza non li indebolisce ancora.
- Nessuna catena di produzione: i manufatti non consumano materie prime.
- Il commercio tra mercati è nella fase 3 ([trade.md](trade.md)).
