# Sovrani, eredi e successioni

`src/sim/dynasty.{hpp,cpp}`, regole in `data/rules/dynasty.json` e
`data/rules/names.json`. La vista per il pannello è in `src/game/court_view.*`.
Test: `tests/test_dynasty.cpp` (14 test, insieme a diplomazia ed eventi di
corte).

Ogni Stato ha una **corte** (`GameState::courts`) con:
- il sovrano, un personaggio;
- l'erede designato, solo nelle monarchie ereditarie;
- la legge di successione;
- il titolo.

I personaggi (`GameState::characters`) e le casate (`GameState::dynasties`)
sono dati della simulazione con id stabili. La successione usa gli id e il
legame `father`, mai i nomi.

## Da dove vengono i personaggi

| Chi | Fonte | Come si vede |
|---|---|---|
| I 112 capi di Stato documentati nel dataset del 1444 | nome, titolo e regno dal dataset | «documentato nello scenario del 1444». L'anno di nascita è **stimato** dal gioco, dall'inizio del regno meno 18–34 anni, ed è detto «età stimata». La casata non è nel dataset: «non registrata nei dati» |
| I capi di Stato non documentati (188 Stati) | generati dalla tradizione onomastica della cultura dello Stato | «personaggio generato, non storico»; casata generata |
| Gli eredi (nessuno è documentato) | generati: figlio o figlia se il sovrano ha almeno 34 anni, altrimenti un fratello; della stessa casata | «personaggio generato, non storico» |

Un caso limite: per il regno di Sunda il dataset registra un regno dal 1371 al
1475. L'età stimata del sovrano nel 1444 è quindi di 94 anni; il dato non è stato
toccato.

Nessun personaggio generato è presentato come storico. Le casate generate
sono toponimi o patronimici plausibili, non nomi di dinastie reali. Alcuni nomi
propri coincidenti con figure famose, come Ulugh Beg, Mansa Musa o Pachacuti,
sono stati esclusi apposta.

### Tradizioni onomastiche

`names.json` ha 45 tradizioni per le 95 culture dello scenario. Ogni
tradizione ha:
- nomi maschili e femminili in uso nel Quattrocento;
- casate;
- schema del nome completo, per esempio «{given} {house}», oppure «{house} {given}»
  per Cina, Corea e Giappone;
- legge di successione predefinita: `male_preference` (figli, poi figlie,
  poi fratelli) oppure `agnatic` (solo uomini).

Le forme elettive hanno legge `elective`: repubbliche, città-Stato, teocrazie,
principati vescovili, ordini militari, leghe, confederazioni e simili
(`elective_kinds`).

## Tratti

Ogni sovrano ha 2 tratti, senza coppie opposte, da 7 possibili (`dynasty.json`):
ambizioso, prudente, diplomatico, aggressivo, opportunista, leale, calcolatore.
Spostano in modo moderato le scelte dell'IA diplomatica
([diplomacy.md](diplomacy.md)):

| Effetto | Che cosa cambia |
|---|---|
| `war_chance` | probabilità di dichiarare guerra (per mille) |
| `war_strength` | margine di forza richiesto prima di attaccare |
| `alliance_chance`, `alliance_opinion` | probabilità di proporre e opinione richiesta per accettare un'alleanza (e un matrimonio) |
| `pact_opinion` | opinione richiesta per un patto di non aggressione |
| `peace_score` | punteggio di guerra sotto cui accetta la pace |
| `betrayal` | quanto peggiora l'opinione verso chi rompe un'alleanza o un patto |

Per esempio un sovrano diplomatico accetta un'alleanza con 15 punti di
opinione in meno, uno aggressivo ne chiede 10 in più (test
`TraitsPushTheChoicesModerately`).

## Vita della corte e successione

Una volta all'anno (`dynasty_life`):

- **Morte**: per i soli personaggi generati, secondo la tabella per età (dall'1,2 %
  sotto i 30 anni al 40 % oltre gli 80). I sovrani documentati non muoiono a
  caso: lasciano il trono alla fine del regno documentata nel dataset (evento
  `reign_end`, già programmato).
- **Nascita**: un sovrano tra 18 e 46 anni senza erede ha un figlio con
  probabilità del 22 %, figlia nel 48 % dei casi se la legge lo ammette. Il nato
  diventa l'erede.
- **Morte dell'erede**: l'erede successivo nella linea, se c'è.

`succeed()` (morte, fine del regno documentata):

1. il primo vivo della **linea di successione**: l'erede designato, poi i figli
   del sovrano (prima i maschi, dal più anziano; le figlie solo con preferenza
   maschile), poi i fratelli;
2. senza erede valido:
   - monarchia: **crisi di successione**, la corte sceglie un parente della
     casata, generato e detto tale;
   - Stato elettivo: **elezione** di un nuovo capo di Stato;
3. il nuovo sovrano regna dalla data corrente; il nuovo erede viene dalla
   famiglia del nuovo sovrano. Se un sovrano adulto non ne ha, ne viene generato
   uno (figlio o fratello);
4. `Nation::head` viene aggiornato con il nuovo sovrano generato: lo usano la
   scheda e il salvataggio, e lo aggiorna solo `succeed`;
5. registro: `succession`, `succession_crisis`, `election` (avvisi per lo
   Stato del giocatore), `heir_born`, `heir_died`.

Tutto viene dai flussi casuali della campagna (seme, Stato, giorno): la stessa
partita ha le stesse corti e le stesse successioni. In 5 anni senza giocatore
(`aeternum_sim run --until 1449-01-01`) ci sono state 68 successioni (1 crisi,
25 elezioni) e 3 nascite di eredi.

## Governanti documentati e Stati senza sovrano

- **Sovrano documentato.** Viene dal dataset del 1444 con la sua identità:
  Q-id Wikidata, nome breve e completo, data di nascita con il calendario,
  religione, cultura.
- **Età.** Quella mostrata si calcola dalla data documentata e dalla data della
  partita. Se la data non basta a determinarla, lo si dice.
- **Stato senza persona identificata** (governo collegiale, carica vacante,
  capo conteso, capo non identificato). Ha una corte senza sovrano: nessun re
  inventato, nessuna successione, nessun erede.
- Niente volti: il governante è un nome. Tutto in [rulers.md](rulers.md).

## Corone unite e troni contesi (E4.5.1)

Le regole sono in `data/rules/dynasty.json`, sezione `succession`, e il codice in `src/sim/succession.*`. Sono valori di bilanciamento, non dati storici.

| Legame | Sovrano | Politica estera | Province |
|---|---|---|---|
| Unione personale | uno solo | segue il maggiore | restano del minore |
| Sovrano comune | uno solo | propria | restano del minore |
| Incorporazione | uno solo, poi uno Stato | comune | passano al maggiore, per legge, dopo anni di unione |
| Annessione | lo Stato finisce | nessuna | passano al vincitore, con tutto il territorio occupato |
| Successione contestata | in disputa | propria | invariate |

In un'unione c'è un solo trono da riempire: l'erede del maggiore prende entrambe le corone. L'unione si rompe se la casa si estingue o se la legge del minore rifiuta l'erede. Un'unione documentata nello scenario resta una relazione finché il minore non cambia sovrano.

Una contesa si apre solo se ci sono insieme pressione sul trono (`throne_pressure`: eredi, minore età, legittimità, stabilità, occupazione, guerra, fazioni, esercito) e un pretendente (`find_claimant`: un ex sovrano vivo, un parente adulto di un re bambino, il capo di una fazione ostile, una casa straniera per matrimonio). Niente viene estratto a caso. Se il seguito cresce diventa guerra civile, e un sostenitore straniero può entrare in guerra.

L'abdicazione forzata nasce da una guerra perduta e da un regno in rovina, da una lunga prigionia o da una clausola di pace. A differenza della morte costa legittimità e stabilità, e l'ex sovrano resta vivo come possibile pretendente. Un minore regna sotto reggenza fino ai 16 anni.

## Interfaccia

- **Panoramica**:
  - titolo del sovrano e nome completo;
  - un elenco di voci: età, religione, cultura, regno, casata, tratti con il
    loro effetto, fonte;
  - l'erede, rientrato, con la parentela, l'età, i tratti e «1° nella linea di
    successione»; senza erede, perché;
  - senza sovrano: che cosa governa lo Stato.
- **Corte**: legge, linea di successione completa, schede di sovrano ed erede
  (con religione, cultura e fonte del sovrano), oppure il governo.
- **Mappa**: il nome breve del sovrano sotto il nome dello Stato, con il
  tooltip.
- Un clic su un altro Stato aggiorna tutto: il pannello si ricostruisce a ogni
  fotogramma dalla simulazione.

## Politica interna

Le corti sono il vertice della politica interna ([politics/README.md](politics/README.md)):
- il sovrano guida il partito di corte;
- consiglieri, nobili, magistrati e membri delle assemblee sono personaggi
  generati di famiglie persistenti.

Una deposizione o una rivoluzione cambia il sovrano della corte.

## Salvataggi

Il formato 6 salva:
- corti;
- personaggi (nascita, morte, tratti, padre, origine; dal formato 8 l'identità documentata, docs/rulers.md);
- casate;
- contatori degli id.

Un salvataggio di formato 5 si carica senza corti: `install_dynasties` le
costruisce dalla campagna nello stesso modo a ogni caricamento (test
`SavesKeepCourtsAndOldSavesGetTheSameCourtsEachTime`). Caricare un salvataggio
con corti non genera nuovi personaggi.

## Limiti

- Nessuna reggenza per un erede minorenne: sale al trono anche bambino.
- Nessun matrimonio tra personaggi: il matrimonio dinastico è un trattato tra
  Stati ([diplomacy.md](diplomacy.md)), non sposta persone.
- I tratti non cambiano nel tempo e non agiscono sull'economia.
- Un solo erede designato; la linea comprende figli e fratelli presenti nel
  gioco, non cugini (la crisi li genera quando servono).
