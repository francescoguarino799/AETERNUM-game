# Diplomazia

`src/sim/diplomacy.{hpp,cpp}`, regole in `data/rules/diplomacy.json`, scheda
del pannello in `src/game/diplomacy_card.*`. Test: `tests/test_diplomacy.cpp`
(11 test) e, per patti, matrimoni e proposte, `tests/test_dynasty.cpp`
(`Diplomacy2.*`). I tratti dei sovrani sono in [dynasties.md](dynasties.md).

Prima di questa fase la diplomazia era fatta solo di dati e di due azioni del
giocatore: le 101 relazioni del dataset del 1444, la dichiarazione di guerra e
la pace bianca immediata. Nessuno Stato dell'IA dichiarava guerre né faceva la
pace, quindi le 15 guerre del 1444 non finivano mai. Ora ogni relazione ha uno
stato nella simulazione. Ogni azione ha un controllo, un costo e un effetto.
L'IA usa le stesse funzioni del giocatore.

## Stato nella simulazione

| Dato | Dove | Salvato |
|---|---|---|
| Relazioni (alleanza, guerra e quelle del dataset) | `campaign.relations` | sì (già dal formato 1) |
| Tregue: due Stati, fine | `GameState::truces` | sì, formato 5 |
| Opinione dovuta ai fatti della partita, per «A>B» | `GameState::opinion_events` | sì, formato 5 |
| Trattati: patto di non aggressione (con scadenza), matrimonio dinastico | `GameState::treaties` | sì, formato 6 |
| Proposte dell'IA al giocatore in attesa di risposta | `GameState::proposals` | sì, formato 6 |
| Cronologia diplomatica: data, tipo, i due Stati, motivo | `GameState::diplomatic_history` | sì, formato 6 |

Il patto di non aggressione è distinto dalla tregua. La tregua segue
d'ufficio ogni pace e non si sceglie. Il patto si propone, dura 5 o 10 anni,
si può rompere e aggiunge opinione finché vale. Entrambi impediscono di
dichiarare guerra (`can_declare_war` controlla prima il patto, poi la tregua).

L'opinione totale non si salva: si ricalcola dalle relazioni e dai dati.

## Opinione

Che cosa A pensa di B, da −200 a +200 (`sim::opinion`):

- ogni tipo di relazione tra i due, una volta sola: alleanza +60, unione
  personale +50, legame dinastico +40, vassallaggio +25, … rivalità −60,
  guerra −100;
- religione delle corti: stessa +15, diversa −15; stessa cultura +10;
- confine comune −10 (dalla rete terrestre degli eserciti);
- fatti della partita: dichiarazione di guerra −80 per chi la subisce (−40
  per gli alleati che entrano in difesa), dono +20 (al massimo +100), rottura
  di un'alleanza o di un patto −60, denuncia −25, proposta rifiutata −10. Ogni
  mese questa parte cala di 2 punti verso 0;
- trattati in vigore: patto di non aggressione +10, matrimonio dinastico +15,
  in entrambi i sensi.

Chi subisce la rottura di un'alleanza o di un patto perde altra opinione verso chi
l'ha rotta secondo i tratti del suo sovrano (`betrayal`): da 0 per un
calcolatore a −40 per un leale.

La scheda Diplomazia mostra le due opinioni («Di noi» e «Nostra») e le loro
voci.

## Azioni

Tutte passano per `game::run_card_action` (pannello e comando di script
`action`) e valgono anche per l'IA.

| Azione | Condizioni | Costo ed effetto |
|---|---|---|
| Proponi un'alleanza (`ally:TAG`) | due Stati con province, non alleati, non in guerra; al massimo 3 alleanze a testa | l'altro accetta se la sua opinione di chi propone è almeno 30. Se accetta nasce una relazione `alliance`, che dà anche l'accesso militare (`military.json`) |
| Rompi l'alleanza (`unally:TAG`) | essere alleati | relazione tolta, opinione dell'altro −60 |
| Invia un dono (`gift:TAG`) | non in guerra, 10 ducati nel tesoro, effetto dei doni sotto +100 | −10 ducati, opinione dell'altro +20 |
| Dichiara guerra (`war:TAG`) | i controlli di sempre (province, nessun legame, non già in guerra) più nessuna tregua in corso | stabilità −1 per chi dichiara; opinione del bersaglio −80; ogni alleato del bersaglio che può farlo entra in guerra contro l'aggressore |
| Proponi pace bianca (`peace:TAG`) | essere in guerra; l'altro accetta (vedi sotto) | tornano ai proprietari le province che la guerra aveva tolto, anche quelle di Stati terzi prese al nemico; occupazioni e liberazioni rimaste senza guerra finiscono; le battaglie tra i due finiscono; tregua di 60 mesi ([military.md](military.md), «Pace e occupazioni») |
| Patto di non aggressione (`pact:TAG:60` o `pact:TAG:120`) | non in guerra, non alleati, nessun patto tra i due; al massimo 3 a testa | l'altro accetta con un'opinione di almeno 10 (più il `pact_opinion` del suo sovrano); nessuna guerra tra i due fino alla scadenza |
| Rompi il patto (`unpact:TAG`) | un patto in vigore | stabilità −1 per chi rompe, opinione dell'altro −60 |
| Matrimonio dinastico (`marry:TAG`) | due monarchie ereditarie, ognuna con un erede vivo; al massimo 2 a testa | l'altro accetta con un'opinione di almeno 25 (più l'`alliance_opinion` del suo sovrano); una guerra tra i due lo scioglie |
| Denuncia (`denounce:TAG`) | non alleati (prima si rompe l'alleanza) | ognuno pensa dell'altro 25 punti peggio |
| Rispondi a una proposta (`accept:ID`, `decline:ID`) | una proposta in attesa rivolta al giocatore | accetta: il trattato nasce subito; rifiuta: opinione di chi propone −10 |

Ogni azione riuscita, e ogni fine di un trattato, finisce nella cronologia
della coppia con il motivo. La scheda Diplomazia la mostra: «Cronologia con il
nostro Stato» per un altro Stato, «Cronologia diplomatica» per il proprio.

**Punteggio di guerra** di A contro B, da −100 a +100: quota dello sviluppo di
B controllata da A, meno quota dello sviluppo di A controllata da B. Uno Stato
dell'IA accetta la pace bianca se il suo punteggio è sotto +25, oppure dopo 48
mesi di guerra. I mesi si contano dall'inizio documentato della guerra.

L'assedio non esiste: le capitali non si occupano. La dichiarazione di guerra
resta separata dagli assedi, ancora da fare.

### Proposte al giocatore

L'IA non decide mai al posto del giocatore. Quando il suo bersaglio è lo
Stato del giocatore, crea una **proposta** invece di agire:
- tipi: pace bianca, alleanza, patto di non aggressione, matrimonio dinastico;
- probabilità: 25 % per ogni occasione;
- una sola proposta per tipo e per Stato alla volta.

La proposta arriva come avviso e resta per 30 giorni nella scheda Diplomazia di
chi propone, con «Accetta» e «Rifiuta». Senza risposta scade, e il registro lo
dice. L'IA può sempre dichiarargli guerra senza chiedere.

## IA diplomatica

Sistema mensile `ai_diplomacy`, registrato dopo l'IA militare. Ogni Stato
dell'IA guarda alla diplomazia una volta ogni 3 mesi, nel suo mese
(`diplomacy_turn`, dalla sigla): mai a ogni fotogramma, mai tutti insieme.
L'ordine è questo.

1. **Pace.** Dopo almeno 12 mesi di guerra la propone se perde (punteggio
   −15 o meno), se il tesoro è negativo o se la guerra dura da 48 mesi. Il
   nemico decide con la regola sopra.
2. **Alleanza.** Solo in pace, sotto il massimo di alleanze. Sceglie lo Stato
   confinante, o il confinante di un confinante, con la somma più alta delle
   due opinioni, purché entrambe valgano almeno 30. Poi la propone con il 30 %
   di probabilità.
3. **Patto.** A un solo confinante per turno, che apprezza, non alleato e più
   forte (almeno 1,2 volte i suoi uomini), con il 6 % di probabilità.
4. **Matrimonio.** Tra monarchie con eredi, verso un confinante con opinione
   di almeno 25, con il 4 % di probabilità.
5. **Guerra.** Solo in pace, con stabilità almeno 0 e tesoro almeno 20
   ducati. Il bersaglio è un confinante:
   - senza tregua e senza legami;
   - verso cui ha un'opinione di −20 o meno;
   - più debole: uomini propri almeno 1,6 volte quelli del bersaglio e dei
     suoi alleati (ogni parte vale almeno 1 000).

   Sceglie il più debole e dichiara con il 15 % di probabilità.

I tratti del sovrano spostano soglie e probabilità di poco (tabella in
[dynasties.md](dynasties.md)). Per esempio un sovrano aggressivo dichiara
guerra più spesso e con meno margine di forza; un prudente propone più patti.

I confini si calcolano una volta per mese dalla rete terrestre (`all_borders`).
Le probabilità vengono dal flusso casuale della campagna per sistema e giorno
(`docs/simulation.md`): la stessa partita prende le stesse decisioni (test
`WorldEvolvesWithoutThePlayerAndDeterministically`, due esecuzioni, stesso
checksum).

## Il mondo senza il giocatore

`aeternum_sim run --until 1449-01-01` (5 anni, tutte le IA), 27 ottobre 2026:

- 7 guerre dichiarate e 17 paci; restano 5 guerre;
- 18 alleanze strette (20 in vigore alla fine), 17 patti di non aggressione,
  12 matrimoni dinastici (vedi il registro con `--log`);
- 17 tregue in corso;
- 160 battaglie;
- da 2,0 a 2,2 ms per giorno simulato con corti ed eventi di corte (1,44 prima
  delle corti; 0,80 senza diplomazia).

Una prima taratura di patti e matrimoni dava 252 patti e 177 matrimoni in 5
anni. Soglie, probabilità e massimi sono stati abbassati fino ai numeri sopra.
Quanti ne servano in una partita giocata resta da valutare giocando.

Fra le guerre: Castiglia contro Granada, Ming contro Lan Xang, Norvegia contro
Novgorod. Le lunghe guerre del dataset (per esempio Francia–Inghilterra, dal
1337) finiscono nei primi mesi: l'esaurimento si conta dall'inizio documentato.

## Notifiche

Nel registro per tutti:

- `alliance`: alleanza stretta;
- `alliance_broken`: alleanza rotta;
- `ally_joins`: un alleato entra in guerra in difesa di un altro Stato;
- `war_declared` e `peace`: dichiarazioni di guerra e paci.

Anche `pact`, `pact_broken`, `marriage` e `denounce`.

Per il giocatore anche:
- `gift` (dono inviato) e `war_declared_on` (guerra dichiarata al suo Stato);
- `proposal_received`, `proposal_declined`, `proposal_expired`;
- `truce_ended`, `pact_expired`, `marriage_ended`.

`war_declared_on` e `proposal_received` compaiono anche come avviso. Ogni fatto
genera una sola riga: la stessa scadenza non viene ripetuta nei mesi dopo, perché
il trattato scaduto viene tolto nello stesso passaggio.

**Stato eliminato.** Quando uno Stato non ha più province, nel passaggio
mensile:
- le sue alleanze della partita finiscono, con una riga `alliance_broken` che
  dice il motivo;
- i suoi trattati e le proposte che lo riguardano vengono tolti.

## Salvataggi

Il formato 5 aggiunge `truces` (con la data di fine) e `opinion_events`. Un
salvataggio di formato 4 si carica senza tregue né opinioni della partita, con
l'avviso di conversione (test `WorldSaveRoundTripAndFormat4Migration`).

Il formato 6 aggiunge trattati, proposte, cronologia e i loro contatori. Un
salvataggio di formato 5 si carica senza trattati, proposte né cronologia.

## Limiti

- Nessun trattato con condizioni (cessioni, tributi): solo la pace bianca.
- Le alleanze sono solo difensive: l'aggressore non chiama i suoi alleati.
- L'IA propone al giocatore solo pace, alleanza, patto e matrimonio: nessuna
  richiesta di aiuto in guerra né di sussidi.
- La forza di uno Stato è contata in uomini, senza qualità, comandanti o
  distanze.
- Ogni dichiarazione di guerra costa la stessa stabilità: il gioco non ha
  pretesti né casus belli.
