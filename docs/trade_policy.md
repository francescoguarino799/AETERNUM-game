# Politica commerciale: dazi, concessioni, trattati (fase commerciale 5)

Gli Stati governano le condizioni degli scambi con tre strumenti:
- **dazi** sulle merci che passano la frontiera;
- **concessioni** a compagnie e gilde;
- **trattati commerciali** bilaterali.

Agiscono sul commercio eseguito dai mercanti della fase 4
([merchants.md](merchants.md)): ne cambiano costi, ricavi e convenienza.

**Tutte le aliquote, i canoni e le soglie sono parametri di progetto, non dati
storici.**

- Codice: `src/sim/policy.hpp/.cpp`; applicazione in `src/sim/merchants.cpp` (`operate`).
- Regole: `data/rules/trade_policy.json`.
- Interfaccia: `src/game/trade_policy_card.*`, scheda «Commercio» dello Stato.
- Test: `tests/test_policy.cpp`.

## Dove si applicano i dazi

Un dazio si paga quando una merce passa tra province di **due Stati diversi** ed è
portata da un mercante. Paga il mercante:

| Dazio | Chi lo riscuote | Base imponibile | Aliquota |
|---|---|---|---|
| d'esportazione | lo Stato del venditore | valore alla partenza = prezzo dell'esportatore × quantità | quella dello Stato esportatore, o la sua per la merce |
| d'importazione | lo Stato del compratore | valore d'arrivo = (prezzo dell'esportatore + trasporto) × quantità | quella dello Stato importatore, o la sua per la merce |

**Formule** (prezzi come valore di cambio in d.c., aliquote in millesimi):
- dazio d'esportazione = `⌈q × prezzo_esportatore × e / 1000⌉`;
- dazio d'importazione = `⌈q × (prezzo_esportatore + trasporto) × i / 1000⌉`;
- margine di una coppia di Stati = `prezzo_importatore − costo_d'arrivo − dazi per unità`.

Una coppia di Stati il cui margine non paga i dazi non scambia in commercio
libero: un dazio troppo alto ferma l'operazione invece di portarla in perdita.

**Ordine dei calcoli.** Per ogni operazione:
1. si escludono le coppie vietate (embarghi) e le coppie senza margine;
2. si ripartisce la merce, con un accordo per Stato compratore;
3. per ogni lotto si pagano prezzo, trasporto e dazi.

Ogni Stato incassa il totale una volta al mese, convertito nella sua valuta:
`customs` e `customs_base` in `CountryEconomy`.

**Dove non si applicano dazi:**
- **dentro uno Stato:** non c'è frontiera;
- **negli scambi tra province dello stesso mercato** (fase 2): li comprano e
  vendono i tesori stessi, quindi un dazio sarebbe pagato da uno Stato a sé stesso;
- **nel commercio automatico della fase 3**, senza mercanti: nessuno pagherebbe;
- **sulle consegne di un contratto, per lo Stato che lo ha firmato:** non tassa
  ciò che ha ordinato. Il dazio d'esportazione dell'origine resta.

**Conservazione verificata.** Ogni mese:

`Σ (saldi commerciali + dazi) degli Stati + Σ (venduto − comprato − trasporto − dazi) dei mercanti = 0`

È esatto con valute alla pari; altrimenti resta l'arrotondamento di una
conversione per parte. Il dazio non è contato due volte: lo paga solo il
mercante, lo incassa solo lo Stato.

**Arrotondamenti.** Un'operazione libera si fa solo se il margine atteso supera
la perdita massima da arrotondamento: 1 millesimo per lotto pagato, 1 per il
trasporto, 2 per lotto con dazi.

È una correzione della fase 4. Con pochissima cassa i mercanti compravano lotti
minuscoli in perdita: −31 millesimi in un anno nel test. Con i valori di progetto,
un mese di sale tra due province di sviluppo 10 vale meno di 2 millesimi di
margine, e i mercanti ora lo lasciano.

## Concessioni

Una concessione è un privilegio di uno Stato (il concedente) a una sua compagnia,
una sua gilda o un attore straniero:

| | |
|---|---|
| ambito | una merce, nelle province del concedente in un mercato |
| privilegio | solo il beneficiario compra o vende quella merce con quelle province; è esente dai dazi del concedente su quella merce |
| durata | 120 mesi di base, al massimo 240 |
| canone | 1 d.c. per anno, pagato **una volta**, dal capitale del beneficiario al tesoro del concedente |
| stato | `active`, `expired` alla scadenza, `revoked` dal concedente |

**Regole:**
- solo compagnie e gilde attive;
- solo in un mercato dove il concedente ha province;
- una sola concessione per merce, mercato e concedente;
- nessuna tra Stati divisi da un embargo;
- il beneficiario deve poter pagare il canone.

La revoca non rimborsa il canone e non annulla gli scambi già fatti.

**Effetti economici.** Una concessione non genera ricavi da sola: il beneficiario
guadagna solo commerciando, con le sue regole di cassa, capacità, percorsi ed
embarghi. La quantità che gli altri attori non possono prendere passa, in un
secondo giro, agli attori che possono.

Questa ridistribuzione è una correzione della fase 4. Prima la quota di un attore
escluso da un lotto andava persa; lo stesso valeva per i lotti esclusi da un
embargo.

**Limite.** Le merci non hanno nazionalità: una concessione riguarda le province
del concedente, non «le merci nazionali».

## Trattati commerciali

Sono due tipi di `Treaty`:

| Tipo | Effetto | Durate |
|---|---|---|
| `trade_exemption` | nessun dazio tra le due parti | 60 o 120 mesi |
| `tariff_reduction` | dazi tra le due parti ridotti del 50% | 60 o 120 mesi |

**Consenso.** Il trattato richiede il consenso dell'altra parte. Uno Stato IA
risponde subito con questa regola (`would_accept_trade_treaty`):
- **rifiuta sempre** se c'è guerra o embargo tra i due;
- **esenzione:** accetta solo se non riscuote dazi d'importazione, perché altrimenti
  ci rimetterebbe;
- **riduzione:** accetta se il suo tesoro non ha bisogno delle entrate doganali,
  cioè vale almeno 6 mesi di entrate.

Lo Stato del giocatore non può ricevere proposte: risponde dalla propria scheda.
Uno Stato IA non propone trattati.

**Unicità e fine:**
- un solo accordo commerciale alla volta per coppia di Stati;
- ciascuna parte può porvi fine subito;
- alla scadenza il trattato finisce con il messaggio giusto e tornano i dazi
  ordinari;
- nulla di già pagato cambia.

**Correzione preesistente.** Il sistema diplomatico annunciava ogni trattato
scaduto come «patto di non aggressione». Ora il messaggio dice il tipo.

## La gerarchia delle condizioni

Per ogni scambio, in quest'ordine; un passo successivo non annulla mai uno
precedente:

1. **guerra:** collegamenti tra nemici chiusi; nemici mai in commercio (`trade.cpp`);
2. **blocco navale:** collegamenti per mare chiusi ai nemici di chi blocca;
3. **embargo:** nessuno scambio tra i due Stati, da parte di nessuno (`goods.cpp`, `merchants.cpp`);
4. **concessione:** solo il beneficiario commercia la merce con le province del concedente in quel mercato;
5. **dazi**, meno le esenzioni dei trattati e delle concessioni: un costo; se il margine non lo paga, nessuno scambio.

Un trattato non riapre una rotta chiusa e non permette uno scambio vietato. Un
privilegio non annulla un embargo. La revoca di un embargo non toglie gli altri
impedimenti. La fine di un trattato riporta i dazi ordinari.

## Intelligenza artificiale

**Dazi.** Ogni gennaio, e solo allora, uno Stato IA:
- mette un dazio d'importazione del 10% (entrate) se il tesoro vale meno di 6 mesi
  di entrate;
- lo toglie sopra i 24 mesi;
- tra le due soglie non cambia nulla, così non oscilla.

I beni essenziali (cereali) restano senza dazio d'importazione: un dazio
aggraverebbe una carenza.

**Trattati.** Risponde alle proposte con la regola descritta sopra.

**Concessioni.** Non ne concede in questa versione.

Tutte le decisioni usano le stesse azioni del giocatore (`set_tariff`,
`propose_trade_treaty`).

## Interfaccia: scheda «Commercio»

**Contenuto:**
- dazi d'importazione e d'esportazione, con la regola scritta per esteso e le
  aliquote per merce;
- entrate doganali del mese e valore delle merci tassate;
- le prime tre merci importate ed esportate del mese, con quantità e valore ai
  prezzi base;
- trattati commerciali, concessioni concesse e ricevute, embarghi proclamati e
  subiti.

**Azioni sul proprio Stato:**
- dazi d'importazione e d'esportazione ai livelli 0, 5, 10, 25 e 50%;
- concessioni sulle merci della provincia selezionata, alla compagnia o gilda più
  ricca;
- revoca di una concessione.

**Azioni sulla scheda di un altro Stato:** proporre un'esenzione o una riduzione
dei dazi per 5 o 10 anni, o porre fine all'accordo. Le azioni non disponibili
mostrano il motivo, anche il rifiuto previsto dell'altro Stato.

La scheda non mostra stime d'impatto: indica la regola applicata e i valori del
mese.

## Salvataggi

**Formato 14:**
- `goods.policies`: dazi per Stato e per merce, data dell'ultima modifica;
- `goods.concessions`, con il contatore degli id;
- `customs` e `customs_base` per Stato;
- dazi pagati da ogni mercante.

I trattati stanno con gli altri trattati, con la loro scadenza.

**Migrazione 13 → 14.** Nessuna trasformazione: una partita del formato 13 non
aveva dazi.

**Checksum.** Comprende le politiche (aliquote) e le concessioni (stato,
scadenza). Una partita senza politica commerciale ha la stessa checksum di prima.

## Limiti della fase 4 (misurati, `Policy.Phase4LimitsMeasured`)

Mondo del 1444, 2 anni:
- **Prestiti tra privati:** 0. Il capitale che è mancato ai mercanti in 24 mesi è
  **0**: il capitale iniziale (444 d.c. in tutto) non è mai un vincolo con i volumi
  di oggi, quindi nessuno chiede prestiti.
- **Compagnie:** 0. Lo Stato IA più ricco (il Gujarat) ha un tesoro di 29 mesi di
  entrate; la soglia dell'IA per fondare una compagnia è 36.

**Nessun parametro è stato cambiato.** Abbassare la soglia o i capitali iniziali
servirebbe solo a far comparire attività, e non serve a verificare questa fase: i
test sintetici le provano. È una decisione di bilanciamento aperta.

## Limiti

- **Dazi dell'IA nel mondo del 1444:** nessuno in 2 anni. Nessun tesoro scende
  sotto i 6 mesi di entrate: si parte da 6 e si cresce. Le entrate doganali sono quindi
  nulle finché il giocatore non mette dazi. La regola è provata in
  `Policy.AiReviewsItsDutiesInJanuary`.
- **Volumi monetari.** Sono piccoli rispetto alla risoluzione di un millesimo,
  perché sono piccoli i prezzi di progetto della fase 2. Nel mondo i dazi del mese
  sono pochi millesimi di d.c. per Stato.
- **Dazi per merce:** l'IA li usa solo per esentare i beni essenziali. Il giocatore
  ha le azioni sulle aliquote generali.
- **Trattati:** nessuno tra Stati IA e nessuna proposta dell'IA al giocatore.
- **Concessioni:** nessuna concessione dell'IA. Niente monopoli coloniali o
  compagnie storiche.
- **Contrabbando:** non esiste.
