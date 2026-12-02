# Mercanti, compagnie, credito e contratti (fase commerciale 4)

**Con i mercanti installati, il commercio tra mercati non è più automatico.**
Ogni flusso della fase 3 lo porta un attore che:
1. compra la merce nel mercato esportatore, al suo prezzo;
2. paga il trasporto;
3. la vende nel mercato importatore, al suo prezzo;
4. tiene il margine.

Un attore compra solo con il denaro che ha, suo o preso in prestito. Opportunità,
percorsi, capacità ed embarghi restano quelli delle fasi 3 e 3.1
(`trade_opportunities`, `allocate_deals`): nulla è calcolato due volte e nessuno
scambio è duplicato. Senza le regole dei mercanti, la fase 3 resta identica.

**Tutti i valori sono parametri di progetto, non dati storici:** capitali, tassi,
margini e soglie. Nessuna fonte storica è stata usata.

- Codice: `src/sim/merchants.hpp/.cpp`.
- Regole: `data/rules/merchants.json`.
- Test: `tests/test_merchants.cpp`.

## Gli attori (`GameState::merchants`)

| Tipo | Chi è | Dove commercia | Capitale |
|---|---|---|---|
| casa (`house`) | i mercanti di un mercato, come **un aggregato** (non persone); nazionalità: lo Stato con più sviluppo nel mercato | da e verso il suo mercato | dotazione iniziale: 0,05 d.c. per punto di sviluppo del mercato, minimo 0,5 d.c. |
| gilda (`guild`) | le case di uno Stato che ne ha almeno 2 | da e verso i mercati dei membri | ogni casa vi versa il 20% del suo capitale |
| compagnia (`company`) | fondata da uno Stato | da e verso ogni mercato dove lo Stato ha una provincia | trasferito dal tesoro alla fondazione, minimo 5 d.c. |

**Lo Stato non possiede i mercanti.** Tesoro, capitale degli attori, prestiti e
contratti sono separati. Il capitale di un attore è nella valuta del suo Stato
alla fondazione.

**Ogni trasferimento ha una causale:**
- acquisto, trasporto, vendita;
- rata, interesse, erogazione;
- quota di gilda, dividendo;
- capitale della compagnia;
- pagamento di un contratto.

Ogni trasferimento passa per le valute (`convert`).

**Nel mondo del 1444:** 56 case, 4 gilde, capitale iniziale complessivo 444 d.c.
La dotazione iniziale fa parte dello stato iniziale del mondo, come i tesori.

## Un mese

Nel sistema `markets`, dopo gli scambi interni di ogni mercato e prima dei prezzi:

1. **Contratti di fornitura**, in ordine di id.
2. **Commercio libero.** I candidati della fase 3, in ordine di margine per
   tonnellata, divisi tra gli attori che possono prenderli:
   - **raggio:** il candidato tocca un mercato in cui l'attore opera;
   - **operazioni:** al massimo 12 al mese;
   - **finanziamento:** il margine deve pagare un mese di interessi sul suo debito.
     La condizione è `margine × 12 ≥ costo d'arrivo × tasso annuo`; vale 0 per chi
     non ha debiti.

   La ripartizione tra gli attori è proporzionale alla quantità che ciascuno può
   pagare (resto maggiore). Quello che non avevano il denaro per comprare è
   registrato come `unfunded`: è il motivo per chiedere un prestito.
3. **Regolamento.** Ogni Stato e ogni attore una volta sola, convertiti nella
   propria valuta.

Poi, nel sistema `finance`:
- rate e insolvenze;
- mercato del credito;
- a gennaio, dividendi e quote di gilda;
- IA degli Stati.

### Denaro e merci di un'operazione

| Chi | Paga / riceve |
|---|---|
| l'attore | paga ai venditori `prezzo esportatore × quantità` e il trasporto (ai loro vettori); riceve dai compratori `prezzo importatore × quantità` |
| i compratori | pagano il prezzo del loro mercato: è nel loro limite di spesa della fase 2 |
| le merci | escono dalle scorte dei venditori ed entrano nel consumo dei compratori, come nella fase 3 |

Tutto il pagamento avviene prima della vendita, quindi la liquidità limita il
volume: `quantità ≤ (cassa − riserva) / costo d'arrivo`. La riserva comprende le
rate del mese e un millesimo per ogni arrotondamento.

### Cassa e arrotondamenti (P1.3.3)

**Il difetto** (osservato, seed 1444, aprile 1472):
- la casa di Hordaland (mercante 8, moneta norvegese) aveva 77 millesimi di cassa;
- ha comprato 0,206 unità di sale da Åland per Brest pagando 108 di merce, 18 di trasporto e 102 di dazi, e lo ha venduto per 116;
- il capitale è sceso a −35 millesimi e vi è rimasto per diciotto anni (151 violazioni dell'invariante).

**La causa:**
- con i dazi gli affari sono uno per Stato acquirente (15), e in ogni affare ogni lotto (14) arrotonda per eccesso acquisto e dazio;
- la riserva (3 millesimi per lotto + 2) e il controllo del margine contavano un solo giro di arrotondamenti;
- su quantità minime gli arrotondamenti superavano la merce stessa: l'operazione era in perdita e costava più della cassa.

**La correzione:**
- un'operazione viene **prezzata per intero prima di pagare qualunque cosa**: acquisto, trasporto, dazi e ricavo di ogni lotto di ogni affare, con gli stessi arrotondamenti del pagamento;
- si fa solo se l'attore può pagarla con la sua cassa e, per il libero commercio, se ricava più di quanto spende;
- altrimenti la quantità viene ridotta a quello che la cassa paga (al più tre volte), oppure l'operazione non si fa;
- niente viene comprato, spostato o tassato prima: tutto o niente;
- il pagamento usa i numeri già calcolati.

**Cassa spendibile:** è il massimo importo in ducati di conto che, riconvertito nella moneta dell'attore, non supera il capitale (`spendable`). La conversione arrotonda alla metà lontano da zero: senza questo limite un capitale poteva valere una frazione di millesimo in più del vero.

**Diagnostica** (non salvata, fuori dal checksum, nel report militare): `merchant_operations_unpaid` (operazioni che la cassa non pagava) e `merchant_operations_at_a_loss` (operazioni che gli arrotondamenti avrebbero reso in perdita).

**Test** (`tests/test_merchant_cash.cpp`): cassa sufficiente e insufficiente, trasporto, dazi con molti lotti e più Stati acquirenti, più operazioni in un mese, arrotondamenti fra valute, acquisti e vendite insieme, conservazione del denaro del commercio. Il test con molti lotti e dazi fallisce con il codice precedente («un'operazione in perdita») e passa con quello nuovo.

**Formula del profitto:** `ricavo − costo delle merci − trasporto − interessi pagati + interessi ricevuti`.

**Verifiche dei test:**
- `Σ saldi commerciali degli Stati + Σ (venduto − comprato − trasporto) degli attori = 0`;
- tutto ciò che è importato è stato esportato da un attore, una volta sola.

## Credito (`GameState::finance_loans`)

| Campo | |
|---|---|
| creditore, debitore | `state:<TAG>` o `merchant:<id>`; prendono a prestito solo mercanti e compagnie |
| valuta | quella di chi presta: il rischio di cambio è del debitore |
| capitale, residuo, tasso | 8% annuo, rate uguali in 24 mesi |
| stato | `active`, `repaid`, `defaulted` |
| pagati, arretrati | capitale e interessi separati; arretrati di capitale e di interesse separati |

**Erogazione.** Una volta sola, dal denaro di chi presta. È rifiutata se:
- manca la copertura;
- l'importo è nullo;
- chi chiede non è un mercante;
- è un prestito a sé stessi;
- un embargo divide i due Stati;
- il debito supererebbe il 100% del capitale del debitore;
- il debitore è insolvente.

**Rata mensile.** Interesse = `residuo × tasso / 12`. Quota di capitale = `capitale / mesi`,
oppure tutto il residuo alla scadenza.

**Ordine dei pagamenti.**
1. arretrati di interesse;
2. interesse;
3. arretrati di capitale;
4. capitale.

Ciò che manca diventa arretrato.

**Insolvenza.** Tre mesi di fila senza pagare per intero:
- il prestito è `defaulted` e chi presta perde il residuo;
- il debitore non riceve prestiti per 24 mesi;
- nessun fallimento a catena: è materia della fase 6.

**Rimborso anticipato.** Al massimo il residuo, con fondi sufficienti.

**Mercato del credito.**
- **Chi chiede:** un attore a cui è mancato capitale (`unfunded > 0`).
- **Chi presta:** un attore inattivo dello stesso Stato, cioè che nel mese ha usato
  meno della metà della sua cassa.
- **Quanto:** al massimo il 30% della cassa del prestatore, entro il limite di
  debito del richiedente.
- **Ordine:** deterministico, per id.

## Contratti di fornitura (`GameState::contracts`)

Uno Stato contratta la consegna mensile di una merce che manca alla sua
popolazione in un mercato.

**Alla firma, per regola:**
- **origine:** il mercato più economico per costo d'arrivo, con eccedenza il mese
  prima, un percorso aperto e nessun embargo;
- **venditore:** l'attore con più cassa che opera nell'origine o nella destinazione
  e che può trattare con l'acquirente;
- **quantità al mese:** la carenza attuale, per al massimo 24 mesi;
- **prezzo:** costo d'arrivo più il 10%, fisso nella valuta dell'acquirente.

Il venditore guadagna o perde a seconda di come si muovono i prezzi: è il rischio
del contratto.

**Ogni mese.** La consegna è il minimo tra:
- quanto è dovuto, cioè la quota del mese, il residuo o il fabbisogno attuale delle
  province dell'acquirente;
- l'offerta disponibile;
- la capacità del percorso;
- la cassa del venditore;
- ciò che l'acquirente può pagare.

L'acquirente paga solo quanto è consegnato. Le merci arrivano solo alle province
dell'acquirente e si consumano subito, quindi non possono essere rivendute.

**Stati del contratto.**

| Stato | Quando |
|---|---|
| `completed` | consegnato il totale, o scaduto il termine |
| `defaulted` | 3 mesi di fila sotto il dovuto, o venditore sparito |
| `cancelled` | annullato dall'acquirente, che può farlo sempre e senza penale; il venditore non può annullare |

Il trasporto non dura mesi: la merce arriva nel mese in cui parte, come nella fase 3.

## Intelligenza artificiale

Gli attori usano tutti la stessa regola, quella descritta sopra:
- comprano dove conviene;
- si fermano senza cassa;
- prendono a prestito quando manca capitale;
- tengono da parte le rate.

**Gli Stati IA, con le stesse azioni del giocatore:**
- **compagnie:** a gennaio ne fondano una con il 10% del tesoro, se il tesoro vale
  36 mesi di entrate;
- **contratti:** ogni mese firmano un contratto per i cereali, il bene essenziale,
  se la loro popolazione ne manca, al massimo uno al mese per Stato.

**Informazione.** L'IA usa le stesse informazioni economiche del giocatore: i
prezzi del mese, perché l'informazione imperfetta non esiste ancora.

Nessuna IA riceve denaro gratuito.

## Interfaccia

Scheda «Economia» dello Stato, sezione **«Mercanti e finanza»**:
- **attori dello Stato**, fino a 8 righe: capitale nella valuta; nel tooltip
  acquisti, vendite, trasporto, utile del mese, dell'anno e totale, operazioni,
  debito, capitale mancato, insolvenza;
- **prestiti** concessi e ricevuti dallo Stato e dai suoi attori: residuo, tasso,
  scadenza, pagati, arretrati, «INSOLVENTE»;
- **contratti** dello Stato: consegnato sul totale, prezzo, ultimo mese, termine,
  «IN RITARDO», «INADEMPIUTO».

**Azioni del giocatore:**
- «Fonda una compagnia di Stato»;
- «Presta … ai mercanti del …», cioè alla casa più grande dello Stato;
- «Annulla il contratto n. …»;
- nella sezione merci della provincia, «Contratto di fornitura: <merce> per 12 mesi»
  per ciò che manca.

Le azioni non disponibili mostrano il motivo. I dettagli sono nei tooltip delle
righe: non esiste ancora una selezione del singolo attore.

## Salvataggi

**Formato 13:**
- `goods.merchants`, `goods.loans`, `goods.contracts`, con i contatori degli id;
- per ogni attore, i risultati del mese, dell'anno e totali.

**Migrazione 12 → 13.** Nessuna trasformazione: `install_merchants` crea case e
gilde. Caricare un formato 13 non ricrea nulla, e dopo il caricamento nessuna
rata, interesse o consegna si ripete: i test lo verificano su 200 giorni.

**Checksum.** Capitale, stato e credito di ogni attore; residuo, arretrati e stato
dei prestiti; consegnato e stato dei contratti. Una partita senza mercanti ha la
stessa checksum di prima.

## Misure (build `ci`, mondo del 1444, giocatore Venezia, 2 anni, `Merchants.*`)

| | |
|---|---:|
| case / gilde all'inizio | 56 / 4 |
| capitale mercantile: inizio → dopo 2 anni | 444 → 469 d.c. |
| contratti firmati dall'IA (cereali) | 18: 9 completati, 9 in corso |
| cereali consegnati con contratto | 1476 t |
| compagnie fondate dall'IA | 0 (nessun tesoro raggiunge 36 mesi di entrate) |
| prestiti tra privati | 0 (il capitale basta ai volumi attuali) |
| un anno: senza mercanti / con mercanti | 112–132 ms / 187–188 ms |

Il collaudo di lungo periodo con tutti i sistemi (`aeternum_sim`) **non è stato
eseguito**: non è autorizzato.

## Politica commerciale (fase 5)

Dazi, concessioni e trattati commerciali cambiano costi e convenienza delle
operazioni: vedi [trade_policy.md](trade_policy.md).

Due correzioni della fase 5 riguardano questo modulo:
- un'operazione libera si fa solo se il margine supera la perdita massima da
  arrotondamento;
- la quota di un attore escluso da un lotto passa, in un secondo giro, agli altri.

## Limiti

- **Case:** sono aggregati e non scompaiono. Una casa senza cassa smette di
  commerciare finché non riceve denaro (vendite, quote, prestiti).
- **Gilde:** non hanno ruolo politico. Le quote si versano solo alla creazione.
- **Compagnie:** niente privilegi, monopoli o concessioni (fase 5).
- **Prestiti:** gli Stati prestano ma non prendono a prestito dai privati; i loro
  prestiti verso i «banchieri» restano quelli dell'economia.
- **Credito:** fallimenti a catena e crisi bancarie sono della fase 6.
- **Contratti:** la consegna è limitata al fabbisogno del mese, perché le merci non
  entrano nelle scorte (vedi gli embarghi). Nessuna penale.
- **Rischio:** non c'è rischio di viaggio, perché i tempi di viaggio non esistono.
- **Interfaccia:** i dettagli degli attori sono nei tooltip.
