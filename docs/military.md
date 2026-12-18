# Eserciti, movimento e guerra terrestre

Macrofase 4 (Diplomazia e guerra). Fondamenta del movimento (fase precedente) e
fase 4.4A: reclutamento, eserciti di reggimenti, comandanti, guerre, battaglie
terrestri, ritirate, rinforzi, occupazione e IA militare di base.
`src/sim/military.*`, `src/sim/movement_graph.*`, `src/sim/ai.*` (IA militare),
`src/app/army_ui.cpp`, `src/game/economy_card.cpp` (schede «Economia» e
«Guerra»); regole in `data/rules/military.json` (unità, movimento, accesso,
combattimento, occupazione, comandanti) e `data/rules/economy.json` (costi).

P1.1 (fondamenta del sistema militare) aggiunge: eserciti iniziali, assedi
delle capitali, rifornimenti e logoramento (sezioni dedicate qui sotto).

**Non esistono ancora**: guerra navale e trasporti per mare, effetti del terreno e
del clima su battaglie, fatica, perdite e assedi (il movimento li ha da E4.1,
«Ambiente e movimento»), livelli di
fortificazione ed edifici militari (la sola piazzaforte è la capitale, con una
guarnigione che dipende dallo sviluppo), tecnologia (l'artiglieria resta
bloccata), popolazione e riserve di uomini, linee di rifornimento oltre la
provincia in cui si trova l'esercito. La guerra **non** è completa.

## Rete terrestre

| Elemento | Fonte | Note |
|---|---|---|
| Vertici | le 2934 province di terra della mappa importata | le 144 zone marittime non sono vertici |
| Collegamenti | `ProvinceRecord::neighbors` della mappa | solo veri confini di terra del grafo topologico (`AdjacencyType::LandBorder`, docs/topology.md); i contatti puntiformi no; due province con più tratti di confine hanno un solo collegamento: 7103 in tutto |
| Lunghezza | distanza sul cerchio massimo tra i punti etichetta delle due province | per una provincia in più parti è il punto della parte maggiore |
| Tipo | `land_border` | stretti e rotte marittime (docs/seas.md) restano fuori: senza regole navali un esercito non attraversa il mare |

Restano **separati**: adiacenza geografica (il grafo, costruito una volta per
partita), accessibilità militare (una regola valutata a ogni ricerca),
proprietà politica e occupazione (dalla campagna), collegamenti marittimi (la
rete delle zone di mare, non usata dagli eserciti).

Isole e territori discontinui: un'isola senza confini di terra non ha
collegamenti e si raggiunge solo per mare; un'exclave è raggiungibile solo se
un percorso terrestre accessibile la collega. Il motivo viene detto al
giocatore.

Mancano nei dati e quindi **non** sono inventati: strade e fortezze
provinciali.
- **Terreno e fiumi:** dal P1.4.2 (E2) esistono come dati statici per provincia e
  per collegamento ([environment.md](environment.md)): quote, classi del terreno,
  quota del passaggio più basso, fiumi attraversati e la loro larghezza misurata.
  Il movimento li usa da E4.1 (sotto).

## Ambiente e movimento (E4.1)

`src/sim/movement_environment.*`; parametri in `data/rules/military.json`,
`movement.environment`. Audit e misure:
[MILITARY_ENVIRONMENT_MOVEMENT.md](audit/MILITARY_ENVIRONMENT_MOVEMENT.md).

```
giorni del tratto = base × geografia × altitudine × clima + attraversamento
base = km ÷ km al giorno dell'esercito
```

| Componente | Dati | Stagione |
|---|---|---|
| Geografia | quote di pianura, collina, altopiano e montagna; zone umide | no |
| Altitudine | salita fino al passaggio, sua quota, catena fra le province | no |
| Clima | copertura e profondità della neve, gelo, `mud_potential`, per classe di terreno e sul passaggio | sì |
| Attraversamento | larghezza o rango del fiume, numero di fiumi, piena, ghiaccio potenziale | sì |

Ogni fonte alimenta una sola componente: nessun effetto conta due volte. Ogni
fattore è ≥ 1 e ha un tetto, quindi un tratto non è mai più breve della base e
nessun passo si chiude.

- **Pianura e montagna della stessa provincia** usano i propri mesi e pesi. Il
  percorso preferisce il terreno basso (`route_preference`).
- **Passaggio:** il tratto vicino al valico legge il clima della fascia altimetrica
  della sua quota, senza gradienti inventati. Una vallata resta praticabile mentre
  il valico è innevato.
- **Fiumi:** nessun ponte, guado o strada, perché il database non li ha. Il
  costo è una media, non un evento.
- **Ghiaccio:** conta solo con media mensile sotto zero, gelo accumulato oltre
  `ice_from_cm` su entrambe le rive, e riduce al massimo metà del costo. Il freddo
  da solo non gela un fiume.
- **Dati mensili:** il valore di un mese vale a metà mese e i giorni in mezzo
  interpolano. Serve a evitare salti al cambio di mese, non aggiunge informazione: non
  è il tempo atmosferico di un giorno. Nessuna oscillazione casuale.
- **Marcia in corso:** ogni giorno aggiunge a `ArmyOrder::leg_progress` la quota del
  tratto che le condizioni di quel giorno consentono. Il tratto si adegua alla
  stagione senza nuovi ordini. Salvataggio: formato 20.
- **Clima storico:** modalità `Constrained`. Le anomalie entrano solo nei mesi con
  `q < 0,68`; fuori dal periodo 1421-2008 vale il riferimento CHELSA.
- **Ricerche:** con una data, ogni tratto si prezza dal giorno in cui la marcia lo
  raggiunge. `find_path` usa allora una ricerca esplicita, perché `astar_search` di
  Boost non è adatta a pesi che dipendono dal giorno.
- **Restano sulla sola distanza:** portata dei rifornimenti (`within_reach`), per non
  toccare l'economia, e scelta della provincia di ritirata (`retreat_target`), per
  non toccare le battaglie. La marcia della ritirata segue invece le condizioni.
- **Senza i dati o con `enabled: false`:** un avviso e il movimento di prima.

**`mud_potential` è esplorativo.** Il suo peso è una scelta di gioco, non una misura
della transitabilità. I dati non contengono il tipo di suolo né il drenaggio: la
permeabilità non è misurata. La quota di roccia e deserto (`bare_drainage`) è solo
un'approssimazione.

Ogni parametro ha la sua classe nel file delle regole (`derived_from_data`,
`literature`, `gameplay`, `provisional`) e un valore senza classe viene rifiutato.
`aeternum_sim movement` stampa gli effetti sui dati reali; `aeternum_sim run
--distance-only` esegue una campagna con il movimento di prima.

Non esistono ancora: effetti sugli assedi (E4.5), malattie.

## Fatica e ritmo di marcia (E4.2)

`src/sim/army_fatigue.*`; parametri in `data/rules/military.json`, `fatigue`.
Formule, fonti e misure:
[MILITARY_ENVIRONMENT_FATIGUE.md](audit/MILITARY_ENVIRONMENT_FATIGUE.md).

Ogni esercito ha una fatica da 0 a 100, separata da morale, uomini, rifornimenti e
clima. Cresce con i giorni di marcia di fila, la distanza coperta e la difficoltà del
tratto calcolata da E4.1, senza rileggere neve, fango o quota. Cala nei giorni senza
marcia, poco nelle soste brevi e di più in quelle lunghe, meno senza rifornimenti, in
una stagione dura e durante un assedio.

Rallenta la marcia e il recupero del morale, in modo progressivo e solo oltre 25
punti. Non tocca forza di combattimento, uomini, danni, attrito o economia.

| Ritmo | Effetto |
|---|---|
| Ordinaria | velocità normale |
| Forzata | fino a +33 % e 2,5 volte la fatica; da 70 punti non guadagna nulla, oltre perde |
| Riposo | si ferma, conserva l'ordine e la quota del tratto, recupera |

Non costa punti: il prezzo della marcia forzata è la fatica che resta. Il ritmo finisce
con l'ordine. La fatica è attiva solo con l'ambiente di E4.1.

## Esposizione climatica (E4.3)

`src/sim/climate_exposure.*`; parametri in `data/rules/military.json`,
`climate_exposure`. Formule, scenari e limiti:
[MILITARY_ENVIRONMENT_EXPOSURE.md](audit/MILITARY_ENVIRONMENT_EXPOSURE.md).

Ogni esercito accumula un'esposizione al freddo e una al caldo. Cresce con la durata in
condizioni dure e cala quando finiscono: una traversata rapida non costa uomini, una
permanenza di settimane sì, sempre di più. Il freddo si legge dalla minima media mensile,
il caldo dalla massima media mensile, per il terreno dove si trova l'esercito, con le
anomalie storiche della modalità `Constrained`.

**Condizione di base:** vestiario ordinario e accampamenti improvvisati. Il gioco non ha
equipaggiamento invernale, tende o ospedali e non li finge. Una sosta in terre con linee di
rifornimento (le stesse della logistica) riduce la severità; quartieri e preparazione sono in
«Campagne: costi, quartieri e preparazione» (E4.4).

**Cause separate:** fame (mensile), battaglia, freddo e caldo hanno ciascuna la propria
colonna in `GameState::losses_by_cause` e nel rapporto militare. Fatica e carenza di
rifornimenti affrettano l'esposizione al freddo, senza generare perdite proprie: una fatica
alta senza freddo non costa uomini. L'esposizione non aumenta la fatica e non tocca il morale.

**Il caldo è solo la temperatura dell'aria:** senza umidità e vento non si misurano
disidratazione o stress fisiologico. Nessuna perdita per malattia: mancano i dati.

- **Tempo di un tratto senza ambiente:** i giorni per collegamento si calcolano in un
  solo punto (`leg_days`).

## Campagne: costi, quartieri e preparazione (E4.4)

`src/sim/army_campaign.*` (formule pure) e `military.cpp` (integrazione); parametri in
`data/rules/military.json`, `campaign`, ciascuno classificato. Formule, scenari, simulazioni
e limiti: [MILITARY_ENVIRONMENT_CAMPAIGN.md](audit/MILITARY_ENVIRONMENT_CAMPAIGN.md).

**Cosa si paga, una volta sola.** Paga (`Ledger::military`) e razioni (requisizione di grano)
restano come sono: nessun moltiplicatore sul mantenimento. Si aggiunge una voce di bilancio,
`Ledger::campaign` («Spese di campagna»), somma di combustibile, vestiario, foraggio, acqua,
trasporti, alloggio e preparazione. Ogni componente dipende dalle condizioni del luogo e del
giorno, mai dal calendario: gennaio a Siviglia e gennaio in Jacuzia hanno conti diversi.

**Niente risorse nuove.** Combustibile e vestiario sono il legno e la stoffa del catalogo,
comprati al prezzo del mercato dalle scorte della provincia e poi, in terre con linee di
rifornimento dello stesso mercato, da ciò che eccede la riserva della popolazione, con le stesse
regole del foraggiamento (`supply.regional`), e registrati come uscita dei beni; finite le scorte,
non si comprano e non si pagano. Il foraggio è valutato come grano e non
tocca le scorte: il fieno non esiste nel catalogo. L'acqua è solo denaro.

**Pagamento.** Ogni giorno l'esercito accumula un trentesimo del bisogno mensile; alla chiusura
del mese compra ciò che trova e il conto va nel bilancio della chiusura successiva (un mese di
ritardo). Uno Stato col tesoro a zero, o senza province e quindi senza bilancio, non compra nulla, e
chi non può pagare lascia i quartieri. Ciò che manca (`provided`) affretta
l'esposizione al freddo del mese dopo, sempre come causa «freddo».

**Quartieri.** Ordine `enter_quarters`, in terre con linee di rifornimento e senza nemici nella
provincia, in qualunque stagione: sono le condizioni a renderli convenienti. L'ordine di marcia
e la quota del tratto restano e attendono; `leave_quarters` o un nuovo ordine li riprendono.
Danno più recupero della fatica, severità ridotta e risparmi su combustibile, foraggio e
trasporti, e costano un alloggio. La capienza è `sviluppo × men_per_development` ed è della
provincia, condivisa da tutti gli eserciti che vi sono acquartierati: dividere un esercito non crea
posto. Oltre la capienza, vantaggi e risparmi calano con lo spazio e l'alloggio rincara, fino a tre
volte a cinque volte la capienza. Nessun edificio inventato.

**Preparazione.** `prepare_campaign`, da fermi e in terre con linee di rifornimento, contro il
freddo (stoffa e legno), con la sola scorta di legna, contro il caldo (denaro) o con provviste al
seguito (grano tolto dalle scorte, poi usato solo per ciò che la requisizione non copre). Contro il
freddo si compra ciò che si trova e il livello segue: metà viene dalla legna, metà dalla stoffa. Protezione e quartieri non
superano insieme `max_offset`, sotto 3,0: il freddo peggiore colpisce sempre. La preparazione
svanisce del 10 % al mese.

**IA in guerra.** `season_outlook` proietta l'esposizione con la climatologia, senza conoscere
l'anomalia dell'anno, e `weigh_season` confronta perdite e spese col valore dell'obiettivo:
continua, rallenta, si ferma, va nei quartieri, si prepara, si ritira, riprende. Prima di marciare
dove la terra non la sfama compra provviste, se valgono ciò che costano e il bilancio lo consente.
La ricchezza pesa, il nome e il luogo dello Stato no. La scelta dell'obiettivo, l'occupazione in
corso, gli assedi e il rientro forzato vengono prima e non sono cambiati.

**IA in pace: preparazione preventiva (E4.4.1).** Ogni mese `season_plan` guarda i prossimi 7 mesi
della climatologia nella provincia dell'esercito, con il riparo delle terre amiche, e trova il rischio
che arriva, di freddo o di caldo. Confronta non fare nulla, prepararsi, la sola legna, i quartieri ed
entrambi, in uomini e denaro. Si prepara con al massimo 2 mesi di anticipo, a stagione iniziata solo se
la scorta è il doppio del bisogno, e va nei quartieri quando il rischio è a un mese, cercando entro 20
giorni di marcia una provincia con posto se la sua non ne ha. Limiti (`decide_season_plan`,
`can_spend_on_preparation`): niente prestiti in corso né deficit, al massimo il 10 % del tesoro, 3 mesi
di spese di riserva, 150 giorni tra due preparazioni e un livello sotto 0,3. Uno Stato povero rinuncia e
accetta il rischio.

**Cause dei congedi (E4.4.1).** L'IA scioglie un esercito in un solo punto: in pace, con un disavanzo
(`ai.cpp`, `deficit_calls_for_cuts`). Il piano di rinforzi del mese e il conto stagionale non sono più
un disavanzo, salvo che il tesoro non regga per 3 mesi il disavanzo che resta. Con `--without-campaign`
la regola resta quella di E4.3, per riprodurla. Il giocatore può sciogliere con un ordine; nessun evento
politico o militare e nessun limite di reggimenti scioglie eserciti. Registro evento per evento:
`aeternum_sim run --campaign-report FILE`.

**Divisione e riunione (E4.4.1).** Dividendo, le provviste vanno per uomini, con il resto della divisione
al primo esercito. La preparazione è di ogni uomo: entrambe le parti ne conservano il livello, e con
esso giorno dell'acquisto, forniture ricevute e quartieri. Quanto richiesto nel mese resta al primo, che
lo salda. Riunendo, le provviste si sommano; preparazione e forniture sono medie pesate sugli uomini, la
fatica e l'esposizione non si azzerano; i quartieri restano solo se c'erano entrambi. Le provviste di un
esercito sciolto tornano alle scorte della provincia; quelle di un esercito distrutto vanno perdute.

**Interfaccia.** Righe informative e comandi nel pannello esistente dell'esercito, voce nella
scheda economica; nessun elemento grafico nuovo. `aeternum_sim campaign` stampa i costi per
regione e mese; `aeternum_sim run --without-campaign` riproduce E4.3; `--campaign-no-bills` e
`--campaign-no-season-ai` separano le cause nei confronti; `--campaign-report FILE` scrive congedi,
scorte, spese, preparazioni e un quadro mensile. Risultati: [rapporti](reports/campaign/).

## Guerra e pace (E4.5.1)

Una guerra resta una relazione `war` tra due Stati; `WarRecord` dice perché è iniziata e come va. L'obiettivo si fissa
alla dichiarazione, dal mondo di quel momento; le guerre del dataset restano `unstated`. Il punteggio negoziale somma occupazioni,
capitali, obiettivi, battaglie, perdite, forze, alleati, finanze e sovrani prigionieri: più eserciti da soli non bastano. Un trattato
(`validate_terms`, `apply_treaty`) può cedere o restituire province, imporre riparazioni, liberare Stati, riconoscere l'indipendenza,
creare vassallaggio o unione personale, riscattare sovrani. Dopo la pace l'IA riduce gradualmente l'esercito verso un organico stimato
da minacce, reddito e debiti; il giocatore non viene mai ridotto. `aeternum_sim run --without-war` riproduce E4.4.1.
Dettagli: [MILITARY_WAR_E45.md](audit/MILITARY_WAR_E45.md).

## Cosa fa durare una guerra (E4.5.1 del consolidamento)

Non esiste più una durata minima né un esaurimento a data fissa. Ogni mese `wear_wars` aggiorna il logoramento di ciascun lato: tempo, denaro che finisce, terra occupata, perdite rispetto a ciò che lo Stato può arruolare, instabilità. Una battaglia pesa ciò che è costata in proporzione alle capacità dei due, quindi la stessa sconfitta può decidere una guerra tra piccoli e graffiare una grande potenza. Chi perde firma se il costo sta dentro ciò che sopporta, tolti i mezzi che ha ancora per combattere (`war_resolve`: terra, esercito e alleati, denaro, dimensioni). Chi vince continua finché guadagna terreno o ha gli uomini per ciò che aveva dichiarato, non oltre la stanchezza. Una guerra che nessuno combatte finisce da sola. Le guerre per difendere un alleato finiscono con la pace dell'alleato. `aeternum_sim run --without-e451` riproduce E4.5; `--war-report FILE` e `scripts/war_report.js` misurano le durate. Dettagli: [MILITARY_WAR_E451.md](audit/MILITARY_WAR_E451.md).

## Obiettivi e trattati (E4.5.1 del consolidamento)

L'obiettivo si sceglie alla dichiarazione (`war_goal_options`, `declare_war_for`): conquista, rivendicazione, restituzione, riparazioni, vassallaggio, unione dinastica, riscatto, nessuna pretesa, indipendenza, liberazione. Un suddito che si solleva sospende il legame per la durata della guerra; se perde, il legame torna. Il giocatore scrive il trattato clausola per clausola (`clause_options`, `preview_treaty`), vedendo costo e motivi prima di inviarlo. Una clausola fuori dall'obiettivo costa di più. Lo Stato che rifiuta risponde con condizioni proprie (`counter_terms`): tiene la capitale, cede ciò che costa meno, accorcia ciò che paga, offre denaro per la terra che rifiuta, e dice perché.

## Decisioni dell'IA dopo l'audit logistico (fase E4.5.2 del consolidamento)

Il valore di un assedio si misura sul regno di chi assedia, non su quello del nemico: la stessa capitale vale tutto per un piccolo Stato e poco per una grande potenza. Un esercito inattivo e affamato torna alle proprie linee; ciò che ha occupato resta occupato. L'IA sa che la terra appena conquistata non ha linee di rifornimento (`fed_by_supply_lines`), e non dichiara guerre che non può condurre (`can_prosecute_war`). Una marcia contro il nemico e la ricostituzione di un esercito distrutto non contano come inattività. `aeternum_sim run --without-e452` riproduce E4.5.1. Dettagli: [MILITARY_LOGISTICS_E452.md](audit/MILITARY_LOGISTICS_E452.md).

## Assedi e ambiente (E4.5.2)

Ogni giorno il ritmo dell'assedio segue durezza del luogo (E4.1), freddo, caldo e fatica degli assedianti, mai sotto 0,4. La guarnigione
consuma ogni mese grano e legna reali della città: senza grano è carestia, senza legna nel freddo si logora di più. Le perdite climatiche
degli assedianti restano quelle dell'esposizione.

## Città e terra bruciata (E4.5.3)

I dati non hanno insediamenti: è città la capitale documentata, o una provincia con sviluppo almeno `town_development`. In una città che controlla,
un esercito recupera fatica e morale, ha un riparo, compra provviste dalle scorte reali e riforma i reggimenti, secondo posto e strutture rimaste.
In terra occupata il rifornimento è ciò che c'è davvero nelle scorte, non più pieno per regola. Il proprietario può ordinare quattro livelli di
devastazione, con tempi, costi e danni a scorte, strutture e sviluppo; la devastazione totale chiede conferma. La ricostruzione è lenta e si
accelera pagando. Ogni valore è provvisorio.

## Destino della Corona (E4.5.4)

Con la capitale sotto assedio il sovrano resta (l'assedio rallenta per un tempo limitato) o fugge verso un rifugio raggiungibile (costa legittimità e stabilità).
Se la capitale cade con lui dentro, il destino si estrae una sola volta dal seed: fuga, cattura o morte. La morte passa dalla successione esistente; in cattura
governa l'erede adulto o un consiglio, e dopo 24 mesi può essere proclamato il successore. Uno Stato senza sovrano individuale non ha questa meccanica.

## Percorso minimo (Boost Graph Library 1.89.0)

- Costo di un collegamento: **giorni di marcia** = ⌈km ÷ km al giorno⌉, almeno
  uno, più l'ambiente quando c'è (sopra). Si minimizza il tempo, non la distanza
  (test `MovementGraph.TimeNotDistanceIsMinimised`).
- **A\*** (`boost::astar_search`) è l'algoritmo usato. Euristica: km rimasti in
  linea d'aria ÷ km al giorno, **ammissibile e consistente**.
- **Dijkstra** (`boost::dijkstra_shortest_paths`) resta come controllo e serve
  anche a `nearest` (la provincia più vicina in giorni che soddisfa una
  condizione, entro un massimo): la usa l'IA per trovare il nemico più vicino.
- L'accesso è un `boost::filtered_graph` che nasconde le province in cui
  l'esercito non può entrare; la partenza resta sempre.
- Boost è usato solo in `movement_graph.cpp`, dietro un'interfaccia senza tipi
  Boost; nessuna libreria Boost viene compilata (THIRD_PARTY.md).

## Accesso

Dal titolare di fatto della provincia: chi la controlla, altrimenti il
proprietario. Un esercito entra:

- nelle province del proprio Stato;
- nelle province senza Stato (`access.unowned`);
- in quelle degli Stati legati da una relazione elencata in `access.relations`
  (oggi `alliance`, `vassal`, `personal_union`), in entrambe le direzioni;
- in quelle degli **Stati con cui è in guerra**.

## Unità (`military.json`, `units`)

| Tipo | Uomini | Addestramento | Attacco | Difesa | Morale | km/giorno | Reclutamento | Mantenimento |
|---|---|---|---|---|---|---|---|---|
| Fanteria | 1000 | 60 giorni | 1,0 | 1,0 | 2,0 | 20 | 10 ducati | 0,5 al mese |
| Cavalleria | 1000 | 90 giorni | 1,6 | 0,9 | 2,0 | 30 | 25 ducati | 1,2 al mese |
| Artiglieria | 500 | 120 giorni | 2,0 | 0,6 | 1,5 | 15 | 30 ducati | 1,0 al mese |

L'artiglieria ha `available: false` con il motivo «richiede le tecnologie della
polvere da sparo, non ancora simulate»: il pulsante è disattivato e lo dice.
Ogni unità deve avere un prezzo in `economy.json`, altrimenti le regole non si
caricano. I valori sono scelte di gioco, non dati storici.

Un esercito si muove alla velocità del suo reggimento più lento.

## Reclutamento

Controlli (`can_recruit`, ogni rifiuto ha il suo motivo): provincia propria e
non occupata, unità disponibile, **limite** di un reggimento ogni 10 punti di
sviluppo (almeno uno) **compresi quelli in addestramento**, tesoro sufficiente.
Non esistono popolazione né riserve di uomini: il limite resta quello basato
sullo sviluppo, nessun dato demografico è inventato.

1. **Inizio**: il prezzo si paga subito; nasce un addestramento, non un
   esercito.
2. **Avanzamento**: un giorno in meno ogni giorno della simulazione; la scheda
   «Economia» mostra i giorni rimasti.
3. **Completamento**: il reggimento entra in un esercito fermo dello Stato
   nella provincia, altrimenti forma un nuovo esercito; voce del registro.
4. **Annullamento**: restituisce il 50 % del prezzo (`recruitment_refund`),
   esplicitamente nel registro.

Nessun pulsante crea un esercito completo all'istante. `place_army_for_tests`
lo fa, ma è usata solo dai test e dal banco di prova `aeternum_sim paths`.

## Composizione degli eserciti

Un esercito è un elenco di reggimenti; ogni reggimento ha un id unico mai
riusato, tipo, uomini e massimo, morale e massimo, esperienza (contata, senza
effetti per ora). Operazioni (rifiutate in battaglia o in ritirata, con il
motivo):

- **Dividi**: metà dei reggimenti (gli ultimi) in un nuovo esercito nella
  stessa provincia;
- **Unisci**: due eserciti dello stesso Stato nella stessa provincia; il
  comandante passa all'esercito che resta se questo non ne ha;
- **Stacca**: un reggimento in un nuovo esercito;
- **Sciogli**: elimina l'esercito, libera il comandante, nessun rimborso.

I test controllano che nessun reggimento venga duplicato o perso.

## Comandanti

Il dataset del 1444 non documenta condottieri: i comandanti sono **generati**
(`historical: false`), con nome «Capitano n. N (Stato, generato)». Abilità da 0
a 3, estratta dal flusso casuale della partita `commander` con l'id: stessa
partita, stesso comandante. Assunzione 15 ducati, 0,2 ducati al mese.

Un comandante serve un solo esercito del proprio Stato. Effetto limitato: +8 %
alla potenza per punto di abilità (il migliore della parte).

## Mantenimento ed economia

Mantenimento per tipo di reggimento più i comandanti: voce «Esercito» dei conti
mensili, una volta al mese con gli altri conti. I **rinforzi** sono una voce a
parte («Rinforzi», docs/economy.md). Giocatore e IA usano le stesse funzioni.

## Guerre

Dalla fase «simulazione del mondo» la dichiarazione ha delle conseguenze
(stabilità, opinione, alleati del bersaglio in difesa), la pace bianca va
accettata dall'altra parte e lascia una tregua: [diplomacy.md](diplomacy.md).

Le guerre sono relazioni `war` della campagna: le 15 del 1444 restano e si
combattono. Una dichiarazione (`declare_war`) aggiunge una relazione datata
«dichiarata durante la partita». Rifiutata se gli Stati sono già in guerra o
legati da alleanza, vassallaggio o unione personale. Nessun attacco senza
guerra: eserciti di Stati in pace nella stessa provincia non combattono.

**Pace bianca** (provvisoria, `make_peace`): toglie la guerra, restituisce le
province che la guerra aveva tolto (anche quelle di Stati terzi prese al
nemico, sezione «Pace e occupazioni»), chiude le battaglie tra i due e le
occupazioni rimaste senza guerra. Nessuna cessione di territorio.

## Battaglie (ogni giorno)

Contatto: eserciti di Stati in guerra nella stessa provincia, fuori battaglia e
non in ritirata. Un esercito che arriva dove c'è già una battaglia si unisce
alla propria parte. **Difensore**: chi è arrivato prima, poi il titolare della
provincia, poi la sigla minore.

Ogni giorno, per ciascuna parte:

- potenza = Σ uomini × attacco × (0,5 + 0,5 × morale ÷ morale massimo),
  × (1 + 0,08 × abilità del miglior comandante), × 1,1 se difende,
  × un tiro tra 0,75 e 1,25 dal flusso `Rng` della campagna;
- perdite inflitte = potenza × 0,02 ÷ difesa media (pesata sugli uomini)
  dell'altra parte, ripartite sui reggimenti in proporzione agli uomini;
- colpo al morale di ogni reggimento = (perdite ÷ uomini della parte × 8 +
  0,03 di fatica) × morale massimo.

Una parte è **rotta** con morale 0 o senza uomini. Fine: se si rompe solo il
difensore vince l'attaccante; se si rompono entrambe vince chi conserva più
morale in proporzione; altrimenti, anche dopo 30 giorni, il difensore tiene il
campo. Il numero non basta: 3000 cavalieri ben comandati battono 5000 fanti
stanchi (test `NumbersMatterButMoraleCompositionAndCommandDecide`).

## Ritirata e distruzione

Il perdente si ritira in una provincia vicina accessibile senza nemici: prima
le proprie, poi la più vicina in giorni, poi l'id. In ritirata non combatte né
riceve ordini; la ritirata finisce all'arrivo. È **distrutto** se gli restano
meno del 10 % degli uomini a pieno organico o se non ha vie di ritirata. I
reggimenti senza uomini spariscono.

## Rinforzi e morale

- **Rinforzi** (alla chiusura del mese): ogni reggimento in una provincia
  propria e controllata, fuori battaglia e non in ritirata, recupera fino al
  10 % del suo organico pieno; costo = prezzo di reclutamento × uomini ÷
  organico × 1,0. Se il tesoro non può pagarli, quel mese non arrivano.
- **Morale**: +25 % del massimo al mese per gli eserciti fuori battaglia.

## Occupazione

Un esercito fermo, fuori battaglia, in una provincia tenuta da uno Stato
nemico e senza nemici presenti, la occupa dopo **30 giorni** consecutivi
(`controller`). La **proprietà non cambia**; il proprietario non può reclutare
lì. Il proprietario che torna con un esercito libera la provincia nello
stesso modo. Il progresso si perde se l'esercito se ne va.

### Liberazione (P1.2.4)

Assedio e liberazione sono due transizioni distinte (`occupy`):

| Chi entra | In una provincia tenuta da | Che cosa succede |
|---|---|---|
| un nemico di chi la tiene, non proprietario | un nemico | **occupazione**: 30 giorni; se è una capitale, **assedio offensivo** con guarnigione (sezione «Assedi») |
| il **proprietario** | un nemico che la occupa | **liberazione**: 30 giorni senza nemici presenti, come per ogni provincia, **senza guarnigione** né assedio, anche per la capitale |
| un alleato o un terzo del proprietario, in guerra con l'occupante | l'occupante | **non è un liberatore**: assedia l'occupante (con guarnigione, se è una capitale) e alla fine ne prende lui il controllo, con provenienza dall'occupante (`taken_from`); la provincia torna al proprietario con la pace tra lui e l'occupante (sezione «Pace e occupazioni») |

- Alla fine di una liberazione il controllo torna al proprietario (`liberated`).
  Nessun `siege_won`, nessun `capital_occupied`, nessun `siege_lifted`; la
  proprietà e lo stato diplomatico non cambiano.
- Il proprietario ha la precedenza: se entra dove un alleato sta assediando
  l'occupante, la sua liberazione prende il posto di quell'assedio, che non
  viene annunciato come tolto.
- Prima di P1.2.4 la liberazione di una capitale era trattata come assedio
  (difetto D2 in [MILITARY_LONG_RUN_REPORT.md](audit/MILITARY_LONG_RUN_REPORT.md)).
  - Il formato 19 dei salvataggi converte un assedio del proprietario alla
    propria capitale nella liberazione che è: senza avanzamento, con gli
    stessi giorni.
  - Un invariante vieta che un'occupazione del proprietario sia un assedio.

Chi prende una provincia in partita ne registra la provenienza
(`GameState::taken_from`): lo Stato che la teneva in quel momento, cioè il
proprietario o un altro occupante. I controlli già presenti nei dati dello
scenario (per esempio gli Oirati su province degli Yuan nel 1444) non hanno
provenienza: non nascono da una guerra della partita.

## Pace e occupazioni (P1.2.1)

Alla pace bianca tra A e B (`make_peace`), per ogni provincia controllata da
uno Stato diverso dal proprietario:

| Caso | Dopo la pace |
|---|---|
| proprietario A, controllore B (o viceversa) | torna al proprietario |
| proprietario C (terzo), controllore B, presa ad A | torna a C, se B non è in guerra con C; se lo è, quella guerra la giustifica e B la tiene |
| proprietario C, controllore B, presa a C stesso o a un terzo D | invariata: la giustifica la guerra di B con C o con D, non questa |
| controllore estraneo alla pace | invariata |
| controllo dei dati dello scenario (nessuna provenienza) | invariato |

- La **proprietà non cambia mai**: un firmatario non acquista nulla, e una
  provincia di un terzo torna al suo proprietario, non all'occupante
  precedente.
- **Occupazioni, assedi e liberazioni in corso** che nessuna guerra
  giustifica più finiscono con la pace, senza voci nel registro: la fine è la
  pace stessa. Prima di P1.2.1 una liberazione in corso sopravviveva fino al
  giorno dopo e, se era un assedio, produceva un `siege_lifted` spurio. Il test
  è quello dell'occupazione giornaliera (`occupation_sustained`): prendere una
  provincia a un nemico, o liberare la propria da un nemico.
- Restano gli assedi e le occupazioni di altre guerre. Un assedio interrotto
  dalle regole militari (gli assedianti se ne vanno o vengono distrutti) è
  ancora annunciato con `siege_lifted`.
- **Invarianti** (`check_invariants`): nessuna occupazione senza una guerra
  che la giustifichi; ogni controllo con provenienza è giustificato da una
  guerra del controllore con il proprietario o con chi teneva la provincia.

## Rientro dopo la pace (P1.2.3)

Prima di P1.2.3 un esercito rimasto nelle terre dell'ex nemico alla pace non
poteva più tornare: il percorso attraversava solo terre accessibili e quelle
dell'ex nemico non lo erano più. Restava fermo per decenni, consumandosi senza
morire e pagando il mantenimento (difetto D1 in
[MILITARY_LONG_RUN_REPORT.md](audit/MILITARY_LONG_RUN_REPORT.md)). Ispirata a
Europa Universalis IV, ma senza teletrasporto, ora vale questa regola:

- **Rientro forzato** (`in_forced_return`). Un esercito è in rientro forzato
  quando sta dove il suo Stato non può più entrare (`can_enter` falso): nelle
  terre dell'ex nemico dopo la pace, di un ex alleato, di uno Stato terzo
  tornato ai suoi proprietari. La verifica vale per **tutti** gli eserciti,
  non solo per quelli dei firmatari. È uno stato derivato e non salvato:
  finisce da solo quando l'esercito torna dove può stare, o quando riacquista
  l'accesso (una nuova alleanza, o una guerra con lo Stato che lo ospita).
- **Diritto di rientro.** Un esercito in rientro attraversa solo:
  - le terre del proprio Stato;
  - le terre degli Stati che gli concedono l'accesso (alleanza, vassallaggio,
    unione personale);
  - per tutta la tregua seguita a una pace (`truces`, 60 mesi), le terre
    dello Stato con cui l'ha conclusa.

  Mai terre neutrali. Le terre **nemiche** solo come ultima risorsa (P1.2.8):
  se sulle terre precedenti non c'è nessuna via, il rientro passa anche per
  le terre degli Stati in guerra con l'esercito, dove qualunque esercito del
  suo Stato può entrare. Nessun diritto nuovo, nessun neutrale attraversato
  ([MILITARY_STUCK_ARMIES.md](audit/MILITARY_STUCK_ARMIES.md)).
- **Destinazione** (`order_return`): la provincia del proprio Stato più
  vicina in giorni di marcia sulle terre attraversabili; se non ce n'è,
  quella più vicina di uno Stato che concede l'accesso. La ricerca è un
  Dijkstra sulla rete esistente, deterministico. L'ordine è un normale ordine
  di marcia: stesso movimento, stessi giorni per tratto.
- **Quando parte.** Prima della marcia del giorno (`military_movement`), un
  esercito in rientro senza un ordine verso casa riceve la sua via (con la
  cadenza descritta in «Nessuna via»); gli ordini verso altre terre vengono
  annullati. La pace (sistema mensile) precede la
  marcia del giorno dopo: un esercito si mette in cammino il giorno dopo la
  pace.
- **Durante il rientro:**
  - un ordine verso terre non proprie e senza accesso viene rifiutato (anche
    dall'IA), quindi niente nuove battaglie offensive né assedi;
  - nelle terre di uno Stato in pace non si combatte e non si occupa comunque;
  - composizione, comandante e forza restano gli stessi;
  - mantenimento, rifornimenti e logoramento seguono le regole di sempre (nelle
    terre dell'ex nemico i rifornimenti sono la requisizione della provincia).
- **Percorso chiuso in marcia.** Se una provincia del percorso diventa
  inaccessibile, la marcia ricalcola la via; se la destinazione non va più
  bene, ne sceglie un'altra.
- **Nessuna via.** Per esempio fra terre di uno Stato neutrale, dopo la fine
  della tregua, o per uno Stato che non controlla più nessuna provincia:
  l'esercito **resta dov'è**, senza ordini. Non viene spostato né distrutto.
  - Dal P1.2.8 la marcia non cerca più la via ogni giorno, ma il 2 di ogni
    mese (dopo paci, alleanze e guerre del primo).
  - Cerca anche quando la provincia in cui sta l'esercito cambia di mano, oggi
    o ieri.
  - Un ordine diventato incompatibile si annulla subito, e l'esercito cerca
    allora la sua via.
- **Salvataggi:** nessun campo nuovo. Il rientro si ricava dalla posizione,
  dalle relazioni e dalle tregue salvate; l'ordine di rientro è un normale
  ordine salvato, con il suo percorso (dal formato 35, ED-3.7B).

Una pace conclusa senza diplomazia (`make_peace` da sola, senza tregua) non
concede il diritto di rientro. Nel gioco e in `aeternum_sim` la pace passa
sempre dalla diplomazia (`propose_peace`), che lascia la tregua.

## Assedi (P1.1, `military.json` → `sieges`)

Le **capitali** sono le sole piazzeforti (`fortified`): il gioco non ha edifici e il
dataset non documenta fortezze; il livello delle mura viene dal regno (P1.3.2,
«Fortificazioni» qui sotto). Una capitale si prende solo con un assedio:

- **Guarnigione** = sviluppo × `garrison_men_per_development` (300) uomini, più gli
  uomini del livello delle mura (P1.3.2), meno il logoramento dell'assedio in corso.
- Ogni giorno, se gli assedianti (eserciti di Stati in guerra con chi tiene la
  provincia, fuori battaglia, senza nemici presenti) hanno almeno tanti uomini
  quanto la guarnigione, l'avanzamento cresce di
  `min(rapporto, max_strength_ratio) × (0,5 + rifornimenti ÷ 2) ÷ days_at_parity`
  (rapporto = uomini ÷ guarnigione; i giorni alla parità del livello delle mura,
  120 per tutte a fortificazione spenta; al più 2 volte più veloce). Con meno uomini l'assedio resta fermo; con assedianti affamati va
  fino a metà velocità.
- Una **battaglia** nella provincia sospende l'assedio senza perderne
  l'avanzamento; se gli assedianti se ne vanno o vengono distrutti l'assedio è
  **tolto** (`siege_lifted`) e l'avanzamento si perde; la pace lo chiude in
  silenzio e restituisce le province occupate («Pace e occupazioni»).
- A 100 % la capitale passa sotto il **controllo** dell'assediante
  (`siege_won`, `capital_occupied`). **Nessuna annessione**: la proprietà e la
  capitale dello Stato non cambiano, le altre province restano sue; il
  proprietario non recluta più lì e i suoi eserciti si raccolgono altrove
  (`home_province`).
- L'IA militare valuta ogni attacco a una capitale altrui (sezione seguente).
  La propria capitale occupata si libera senza guarnigione (P1.2.4) e non
  passa da questa valutazione.

### Fasi di un assedio (lettura, `sieges.phases`)

`sim::siege_view` descrive un assedio in corso con i dati che la simulazione ha
già: chi assedia e chi difende, giorni trascorsi, avanzamento, guarnigione,
uomini e rifornimenti degli assedianti, avanzamento al giorno al ritmo attuale,
giorni che mancano a quel ritmo. Il nome della fase è una **lettura** di giorni
e avanzamento, **non una regola**: l'unica regola resta quella dell'avanzamento
qui sopra. Non cambia nulla dello stato né del checksum.

| Fase | Quando |
|---|---|
| accerchiamento | i primi `encirclement_days` (10) giorni, sotto il 15 % |
| preparazione | sotto `preparation` (15 %) |
| logoramento della guarnigione | sotto `attrition` (50 %) |
| pressione sulle mura | sotto `pressure` (85 %) |
| breccia | da `pressure` in su, fino alla presa |
| fermo | assedianti meno della guarnigione: nessun avanzamento |
| sospeso | gli assedianti combattono lì o c'è un esercito nemico: nessun avanzamento |

Un assedio veloce può saltare la preparazione: con il doppio della guarnigione
supera il 15 % nei primi dieci giorni. I giorni mancanti sono «al ritmo di
oggi»: alla chiusura del mese i rifornimenti degli assedianti in terra nemica
possono calare, e l'assedio rallentare. Le soglie sono nel file delle regole e
vengono controllate (0 ≤ preparation ≤ attrition ≤ pressure ≤ 1).

### Fortificazioni (P1.3.2, `sieges.fortification`)

Fino a P1.3.1 ogni capitale aveva gli stessi 120 giorni alla parità. La
guarnigione era sviluppo × 300, e lo sviluppo delle capitali è 5 o 6
dappertutto: un assedio durava circa tre mesi ovunque e non poteva superare
l'anno. Ora:

- **Livello delle mura.**
  - Il dataset non documenta fortezze: le mura seguono lo **sviluppo totale del
    regno** di cui la capitale è la sede, cioè le province che il suo
    proprietario possiede. Livello 1 + le soglie raggiunte di
    `realm_development` (15, 40, 100).
  - Nel 1444: 120 Stati al livello 1, 47 al 2, 21 al 3, 13 al 4.
  - È una misura dei mezzi per costruire le mura, **non un dato sulle mura**.
    Sbaglia proprio sulle piazzeforti più celebri: Costantinopoli, Rodi,
    Vienna e Genova risultano al livello 1
    ([audit/MILITARY_SIEGE_BALANCE.md](audit/MILITARY_SIEGE_BALANCE.md)).
- **Per livello:**
  - giorni alla parità `days_at_parity`: 100, 160, 240, 330, al posto dei 120
    di sopra;
  - uomini in più nella guarnigione `extra_garrison`: 0, 1.000, 2.500, 5.000.
  - La guarnigione piena va quindi da 1.500 a 6.800 uomini.
- **Ritmo in milionesimi.** L'avanzamento giornaliero tiene il resto oltre il
  millesimo (`progress_rest`). Prima l'arrotondamento al millesimo allungava
  gli assedi lunghi: 330 giorni alla parità ne duravano 334, e al rapporto 1,2
  ne duravano 334 invece di 275.
- **Blocco e logoramento.**
  - Una città è **chiusa** quando gli assedianti sono almeno `blockade_share`
    (metà) della guarnigione rimasta. Anche se sono meno della guarnigione e
    l'assedio non avanza.
  - Ogni 30 giorni di blocco la guarnigione perde `attrition_monthly` (2 %);
    dopo `provisions_months` (6) mesi di blocco `famine_monthly` (8 %).
  - L'assedio va avanti contro gli uomini rimasti, quindi accelera.
- **Resa.** Quando la guarnigione scende a `surrender_share` (25 %) di quella
  piena, la città si arrende (`siege_won`, «arresa per fame»).
- **IA.** Un esercito dell'IA in una capitale nemica resta lì finché gli
  assedianti del suo Stato sono almeno tanti quanto la guarnigione rimasta
  (come prima), oppure almeno `blockade_share` di essa (il blocco,
  `war_army_months:blockading` nel report). Prima se ne andava appena aveva meno
  uomini della guarnigione, e il logoramento non poteva servire.
- **Fine dell'assedio.** Un assedio tolto perde il logoramento: il successivo
  ricomincia dalla guarnigione piena. Battaglie, sospensioni, pace e
  liberazione sono come prima.
- **Chi legge la guarnigione rimasta.** `garrison_of` dà la guarnigione meno il
  logoramento dell'assedio in corso. La leggono l'IA (quanti uomini servono per
  continuare o unirsi), il report e `siege_view`, che ora riporta anche
  livello, guarnigione piena, perdite, giorni di blocco e ritmo in
  milionesimi.
- **Disattivazione.** `enabled: false` ripristina la regola di P1.1.
- **Salvataggio.** I tre campi nuovi dell'assedio (`progress_rest`,
  `garrison_losses`, `blockade_days`) sono facoltativi e nessuna migrazione è
  necessaria. Entrano nel checksum solo se diversi da zero, quindi i
  salvataggi precedenti mantengono il loro.

Durate (dedotte dalla formula, senza logoramento) = giorni del livello ÷
rapporto (al più 2) ÷ (0,5 + rifornimenti ÷ 2). Le durate misurate sono in
[audit/MILITARY_SIEGE_BALANCE.md](audit/MILITARY_SIEGE_BALANCE.md).

### IA: attacchi alle capitali (P1.2.5, `military.json` → `ai_capital_attacks`)

Ogni mese, per ogni esercito in guerra riposato e fuori dal rientro forzato
(`ai.cpp`, `assess_capital`):

1. **Bersagli.**
   - Prima viene l'esercito nemico più vicino **in campo aperto**: un esercito
     nemico dentro una capitale nemica fa parte della sua difesa, non è un
     bersaglio a sé.
   - Poi la provincia nemica aperta più vicina oppure, se è più vicina o alla
     stessa distanza, la capitale nemica più vicina, ma solo dopo la
     valutazione.
   - Come prima, la propria capitale occupata da liberare e gli eserciti
     nemici dentro le proprie province sono bersagli normali.
2. **Valutazione della capitale.**
   - **Uomini:** quelli dell'esercito più quelli degli eserciti amici (dello
     stesso Stato o legati da accesso, in guerra con chi tiene la capitale)
     già lì o già in marcia verso di essa. Devono essere almeno guarnigione ×
     `siege_margin` (1,2).
   - **Potenza** (la stessa delle battaglie: uomini, attacco, morale,
     comandante): almeno la potenza dei difensori × `battle_margin` (1,3).
   - **Difensori:** gli eserciti nemici nella capitale (con il bonus del
     difensore) e quelli che possono arrivarci entro `intervene_days` (30)
     giorni di marcia.
3. **Esiti.**
   - **Consigliato:** basta l'esercito, con gli amici già impegnati. Marcia
     sulla capitale.
   - **Rinviato:** basterebbe con gli altri eserciti riposati dello Stato,
     liberi quel mese, che arrivano alla capitale entro `gather_days` (45),
     presi dal più vicino finché bastano. Gli eserciti irraggiungibili non
     contano, e nessun esercito è contato in due operazioni.
     - I partecipanti si **riuniscono prima** sull'esercito più forte (a
       parità, l'id più basso). Una volta insieme si uniscono e, il mese
       dopo, la nuova valutazione li manda all'attacco come un solo esercito.
     - Così l'assedio non comincia con chi arriva per primo.
   - **Sconsigliato:** l'IA va su un altro bersaglio, se ce n'è uno.
4. **Rivalutazione.** La valutazione si rifà ogni mese: nessuna decisione
   resta bloccata. Un esercito che sta già assediando resta finché ha almeno
   gli uomini della guarnigione: è la regola dell'assedio, non cambiata.

I valori sono **scelte di progetto provvisorie, non dati storici**:
- `siege_margin` copre il logoramento di un assedio di circa 120 giorni in
  terra nemica (fino al 5 % al mese) e le perdite della marcia;
- `battle_margin` copre il tiro giornaliero delle battaglie, da 0,75 a 1,25.

Le decisioni dell'IA sono contate in `GameState::ai_diagnostics`
(consigliati, rinviati, sconsigliati, ordini di riunione) solo per i
rapporti: non salvate, fuori dal checksum, non lette dalla simulazione.

### IA: battaglie in campo aperto (P1.2.9, `military.json` → `ai_field_battles`)

Prima di P1.2.9 l'IA marciava sull'esercito nemico più vicino in campo aperto
senza confrontare le forze. Ora, per ogni esercito in guerra riposato e fuori
dal rientro forzato (`ai.cpp`, `assess_field`, `choose_field`):

1. **Probabilità.** Si confrontano la potenza della propria parte e quella
   nemica, con la potenza delle battaglie (`army_power`: uomini, attacco,
   morale, comandante).
   - **Parte propria:** l'esercito, più gli eserciti amici (propri o legati da
     accesso) già sul posto o in marcia verso di esso.
   - **Parte nemica:** gli eserciti nemici sul posto, con il bonus del
     difensore, e quelli che possono arrivarci entro `intervene_days` (30).
2. **Esiti**, in rapporto alla potenza nemica:

   | Esito | Soglia |
   |---|---|
   | favorevole | ≥ `favourable` (1,3) |
   | equilibrato | ≥ `balanced` (0,9) |
   | sfavorevole | ≥ `hopeless` (0,5) |
   | estremamente sfavorevole | sotto |

3. **Decisioni.** «Riunirsi» vale solo se, con gli eserciti riposati entro
   `gather_days` (45), lo scontro diventa favorevole. I partecipanti si
   riuniscono sul più forte e attaccano il mese dopo, come per le capitali.
   - **Favorevole:** attacca.
   - **Equilibrato:** attacca sul proprio suolo, per difenderlo o liberarlo;
     altrimenti si riunisce, se basta, o cerca un altro bersaglio.
   - **Sfavorevole:** si riunisce, se basta; sul proprio suolo attacca
     comunque (una difesa non si abbandona per le probabilità basse);
     altrimenti cerca un altro bersaglio.
   - **Estremamente sfavorevole:** si riunisce, se basta; attacca solo per
     difendere la propria capitale.
4. **Altro bersaglio.** Le province nemiche senza eserciti; le capitali con la
   valutazione di P1.2.5.
5. **Rivalutazione.** Un esercito già in marcia verso un esercito nemico viene
   rivalutato ogni mese, e richiamato (`cancel_order`) se lo scontro non va
   più cercato.
6. **Esclusioni.** Gli eserciti nemici in ritirata non sono bersagli, come
   prima. Gli eserciti in rientro forzato non vengono valutati.

Valori **provvisori di progetto, non dati storici**. Le decisioni e l'esito
delle battaglie, per attaccante e difensore, sono contati in
`GameState::ai_diagnostics` (`field_*`, `battles_*`): diagnostica, fuori dal
checksum.

Valori scelti per il gioco, **non dati storici**.

### IA: strategia degli assedi (P1.3.3, `military.json` → `ai_sieges`)

L'IA prevede un assedio con le sue stesse regole (`sim::forecast_siege`), usando solo ciò che vede:
- la guarnigione rimasta, che è nel suggerimento e nel pannello della provincia;
- i suoi assedianti e i loro rifornimenti; per una capitale non ancora raggiunta, `planning_supply` (0,5);
- i giorni che la guerra può ancora durare: `war_horizon_months` (48, l'esaurimento di `diplomacy.json`) meno i mesi già combattuti, almeno `min_horizon_days` (120).

La previsione applica giorno per giorno ritmo, logoramento e carestia della guarnigione e resa, e il logoramento degli assedianti dove mancano i rifornimenti. Non cambia nulla dello stato.

| Situazione | Scelta | Diagnostica |
|---|---|---|
| Abbastanza uomini e potenza (P1.2.5) e la città cade prima della fine possibile della guerra | attaccare subito | `capital_advised` |
| Abbastanza con i rinforzi raggiungibili, e in tempo | raccogliere i rinforzi | `capital_deferred` |
| Troppo pochi per premere ma potenza sufficiente contro i difensori, almeno `blockade_margin` (1,2) volte gli uomini del blocco, potenza sufficiente (con il `battle_margin` di P1.2.5) contro tutti i nemici che possono arrivare entro `relief_days` (60), e il blocco la prende in tempo | iniziare un blocco | `siege_plan_blockade` |
| Non cadrebbe in tempo | cambiare obiettivo | `why:time:<sigla>><provincia>` |
| Assedio in corso con assedianti almeno pari alla guarnigione | continuare | `war_army_months:besieging` |
| Assedio in corso con la città chiusa e la caduta prevista in tempo | mantenere il blocco | `war_army_months:blockading` |
| Assedio in corso che non finirebbe in tempo, oppure assedianti che non chiudono più la città | abbandonarlo | `siege_given_up:too_long`, `siege_given_up:too_weak` |
| Nemici che possono raggiungere le mura entro `ai_field_battles.intervene_days` con probabilità disperate | abbandonarlo | `siege_given_up:relief` |

- **Preferenza per le capitali:** una capitale nemica fino a `capital_preference_days` giorni più lontana della provincia aperta più vicina resta l'obiettivo. Dal P1.3.4 vale **0**: i 30 giorni di P1.3.3 toglievano eserciti all'occupazione delle province aperte (con seed 7 a 100 anni, 1.160 province occupate contro 1.438). Vedi `audit/MILITARY_SIEGE_BALANCE.md`, §Q2.
- **Convenienza** (P1.3.4, `capital_value_weight`, 0 = spento): una capitale è l'obiettivo solo se sviluppo × peso, per giorno di marcia e d'assedio previsto, non è inferiore allo sviluppo della provincia aperta più vicina per giorno di marcia e occupazione. Provato a 2 e a 4; resta spento perché con la preferenza a 0 interviene raramente e non migliora il quadro.
- **Nessun vantaggio nascosto:** le regole dell'assedio e delle battaglie sono le stesse per tutti; l'IA non sa nulla che il giocatore non veda.
- **Disattivazione:** `enabled: false` ripristina l'IA di P1.3.2 (test `AiCapitals.*` sulle regole di P1.2.5).

## Rifornimenti e logoramento (P1.1, `military.json` → `supply`)

Alla chiusura del mese, dopo i mercati (sistema `military_supply`):

- **Rifornimenti** di ogni esercito (0–1000 ‰): pieni in una provincia tenuta
  dal proprio Stato o da uno Stato legato (alleanza, vassallaggio, unione
  personale). Altrove valgono ciò che la provincia ha potuto **requisire** per
  lui sul suo mercato (grano: domanda `troops`, ottenuto `requisitioned`, nel
  flusso delle merci della provincia); senza mercati, `without_markets_permille`
  (500).
  - Tutti gli eserciti della provincia attingono alla stessa scorta e
    ricevono la stessa quota.
  - Contano solo i beni di `supply.goods`, cioè il grano, ognuno nella sua
    unità. Le altre merci chieste dagli eserciti (armi, in casse) restano una
    domanda economica. Prima di P1.2.6 venivano sommate alle tonnellate di
    grano, e un esercito con tutto il grano restava al 95,2 %.
- **Dopo la pace** (P1.2.6) un esercito nella provincia restituita al suo
  Stato ha subito rifornimenti pieni. Prima conservava fino al mese dopo il
  valore misurato quando la provincia era ancora del nemico.
- **Dal mercato regionale** (P1.2.7, `supply.regional`,
  [MILITARY_REGIONAL_SUPPLY.md](audit/MILITARY_REGIONAL_SUPPLY.md)).
  - **Chi.** Un esercito in terra nemica, o di nessuno Stato, che non trova
    tutto nella sua provincia.
  - **Da dove.** Dalle province dello **stesso mercato** entro `reach_days`
    (7) giorni di marcia sulle terre che può attraversare, tenute dal suo
    Stato (anche occupate) o da un nemico, la più vicina per prima. Mai da un
    alleato, da un neutrale o da un altro mercato.
  - **Quanto.** Ogni provincia dà al più `source_share` (50 %) della scorta
    oltre `civil_reserve_months` (1) mese del consumo della sua popolazione:
    la popolazione viene prima.
  - **In che ordine.** Gli eserciti prendono in ordine di id; ciò che uno
    prende, il successivo non lo trova.
  - **Conservazione.** Il grano esce dalla scorta della provincia di origine
    (`GoodFlow::foraged`, un'uscita come vendite ed esportazioni): niente
    grano creato, niente pagato.
  - **Calcolo.** I rifornimenti sono (quota locale + grano ricevuto) ÷
    fabbisogno dell'esercito; con più beni, il minore dei rapporti.
  - **Fuori dalla regola.** In terre neutrali (per esempio durante il rientro
    forzato) l'esercito conta solo sulla sua provincia.
- **Logoramento**: ogni reggimento perde `attrition_monthly` (5 %) × la quota
  mancante dei suoi uomini, arrotondato per difetto. Nessuna perdita a
  rifornimenti pieni né per gli eserciti in battaglia. Una sola volta al mese,
  qualunque sia il passo del calendario.
- I reggimenti rimasti senza uomini spariscono; un esercito senza reggimenti è
  distrutto (`army_destroyed`), il suo comandante torna libero. Al giocatore il
  registro scrive gli uomini persi (`attrition`).
- I rinforzi restano quelli di sempre: solo in provincia propria e controllata.

## Eserciti iniziali (P1.1, `military.json` → `starting_armies`)

All'avvio di una nuova partita, una volta sola (`starting_armies_raised`),
ogni Stato con province riceve un esercito a pieno organico nella sua
provincia di raccolta (`home_province`: la capitale se la controlla,
altrimenti la provincia propria e controllata più sviluppata):

- reggimenti = round(limite di reggimenti × `share_of_limit`, 25 %), ridotti
  finché il mantenimento non supera `max_share_of_balance` (50 %) del saldo
  mensile dello Stato; uno Stato senza saldo positivo non ne riceve;
- `cavalry_share` (25 %) di cavalleria, il resto fanteria; la cavalleria è la
  prima a essere tolta.

Sono eserciti **proporzionati e deterministici, non storici**: nessun dato
verificato sugli eserciti dei singoli regni del 1444 è presente nel progetto e
nessuno viene inventato. Nel mondo 1444 nascono 129 reggimenti. Un salvataggio
non riceve mai eserciti al caricamento (anche uno di formato < 17, dove il
segnale manca e vale «già fatto»). Il mantenimento di questi eserciti cambia
volutamente i saldi economici rispetto alle misure P0.3.

## Eserciti, ordini e calendario

| Campo | Salvato | Note |
|---|---|---|
| id | sì | unico nella partita, mai riusato |
| proprietario, provincia | sì | |
| reggimenti (id, tipo, uomini, morale, esperienza) | sì | |
| km al giorno | sì | il reggimento più lento |
| rifornimenti (‰) | sì | formato 17; assente = 1000 |
| comandante, battaglia, ritirata | sì | |
| destinazione, provincia successiva, giorni marciati | sì | |
| percorso | sì (dal formato 35, ED-3.7B) | prima del 35 era ricostruito dopo il caricamento: con le stagioni (E4.1) il costo dipende dal giorno, e la via ritrovata poteva essere un'altra; un salvataggio del 34 lo ricostruisce ancora così |

Salvati anche addestramenti, comandanti, battaglie, avanzamento delle
occupazioni e contatori degli id (formato 4, docs/simulation.md); dal formato
17 anche l'assedio di ogni occupazione (`fortified`, `progress`) e il segnale
`starting_armies_raised`. La migrazione 16 → 17 non cambia nulla: i valori
mancanti prendono i default (nessun assedio, rifornimenti pieni, eserciti
iniziali già fatti).

Formato 18 (P1.2.1): la provenienza dei controlli (`taken_from`). La migrazione
17 → 18 la ricava dall'ultimo cambio di controllo nella cronologia della
provincia; senza cambio registrato il controllo vale come dato dello scenario.
Applica una volta le regole della pace a ciò che le paci del formato 17 avevano
lasciato senza guerra: un controllo di terzi non più giustificato torna al
proprietario, una liberazione sopravvissuta alla pace viene tolta. Così il
salvataggio caricato rispetta gli invarianti, che `load_save` verifica.

Sistemi giornalieri nell'ordine: `military_training`, `military_movement`,
`military_battles`, `military_occupation` (anche gli assedi); mensili:
`military_morale`, `military_supply`. Il
movimento:

1. controlla che ogni provincia del percorso sia ancora accessibile; se no,
   ricalcola il percorso; se non ne esiste uno, **annulla l'ordine** e lo scrive
   nel registro con il motivo;
2. aggiunge un giorno di marcia (non per gli eserciti in battaglia);
3. all'arrivo l'ordine si chiude.

Tutto dipende solo dai giorni della simulazione: passi di 1, 7 o 30 giorni
danno la stessa partita; la stessa seme dà le stesse battaglie.

## Interfaccia

- Mappa: miniature o segnalini (sezione seguente), il segno di ogni battaglia
  e di ogni assedio («Battaglie e assedi sulla mappa»), barra dei giorni sulle
  province in occupazione aperta, tratteggio sulle province occupate, percorso
  arancione per le ritirate.
- **Clic** sul segno di una battaglia o di un assedio: il suo pannello; lo
  stesso pannello compare sotto quello dell'esercito selezionato quando
  combatte o assedia. **Esc** lo chiude.
- **Clic** su un esercito: pannello con composizione per tipo (uomini e
  massimo, morale), mantenimento, comandante, battaglia, ritirata, arrivo
  previsto, rifornimenti (con la nota sul logoramento quando mancano);
  la barra di una capitale mostra l'avanzamento dell'assedio, il suggerimento
  la guarnigione; pulsanti **Dividi**, **Unisci**, **Assegna/Togli comandante**,
  **Ferma**, **Sciogli**; un pulsante disattivato dice perché.
- **Clic destro** su una provincia: percorso proposto; secondo clic destro o
  **Invio** conferma; **Esc** annulla. **Backspace** ferma, **Canc** scioglie.
- Scheda dello Stato → «Economia»: voci «Esercito» e «Rinforzi», sezione
  «Forze di terra» (reggimenti, eserciti, addestramenti con i giorni rimasti,
  limite, mantenimento, comandanti), un pulsante di reclutamento per tipo con
  il prezzo, annullamento degli addestramenti, assunzione di un comandante.
- Scheda dello Stato → «Guerra»: guerre in corso, province occupate,
  dichiarazione di guerra e pace bianca con lo Stato selezionato.
- Registro (J) e notifiche: addestramenti, guerre e paci, battaglie
  (iniziate, vinte, perse), eserciti distrutti, occupazioni e liberazioni.
- Comandi di script: `action recruit:<provincia>:<tipo>`,
  `action cancel_recruit:<id>`, `action hire_commander`, `action war:<SIGLA>`,
  `action peace:<SIGLA>`, `army select ID|last`, `army route <provincia>`,
  `army confirm|stop|disband|split|merge|commander|where`.

## Rappresentazione sulla mappa

Dalla fase delle miniature gli eserciti sono formazioni di figure 3D
([miniatures.md](miniatures.md)). Le figure 2D descritte qui sotto restano
come ripiego quando i modelli non si caricano, o con il comando di script
`armies 2d`.

### Eserciti

Codice: `src/game/army_sprites.{hpp,cpp}` (taglio delle figure, atlante,
composizione, livello di dettaglio; coperto da
`tests/test_armies_occupation.cpp`) e `draw_armies` in `src/app/army_ui.cpp`.

- **Figure**: dal foglio di Toen (`assets/armies/toen/tileset-v1.0.png`,
  CC BY 4.0, [ATTRIBUTION.md](../assets/armies/ATTRIBUTION.md)), riga 16 contando da 0: fanteria
  (colonna 1), cavalleria (3), artiglieria (4), 16×16 pixel. Il file resta
  quello originale: al caricamento i pixel blu della squadra (blu − rosso ≥ 60)
  diventano una maschera grigia che il disegno colora con il colore della
  nazione; il resto della figura resta com'è. Filtro nearest, scala intera
  (×2 o ×3), così i pixel restano netti.
- **Composizione dai dati**: una figura per ogni tipo di reggimento presente
  nell'esercito, la più numerosa davanti (`army_figures`). Un esercito di sola
  fanteria non mostra cavalli; un tipo che il foglio non ha non viene disegnato
  con un'altra figura (`unknown` lo conta).
- **Insegna**: un'asta con il simbolo dello Stato dal registro araldico (lo
  stesso della scheda); senza simbolo documentato, un drappo nel colore della
  nazione.
- **Forza**: targhetta sotto le figure con gli uomini (`3,0k`, `859`),
  arancione in battaglia.
- **Stato**: bordo dorato se selezionato, rosso in battaglia; triangolo
  dorato in marcia, arancione in ritirata; figure attenuate in ritirata.
- **Più eserciti nella stessa provincia**: uno accanto all'altro, centrati sul
  punto della provincia; nessun esercito viene spostato dove la simulazione non
  lo mette.
- **Livello di dettaglio** (`army_detail`, pixel per grado): sotto 9 il
  segnalino compatto (riquadro nel colore del proprietario con il numero di
  reggimenti e un'asta verso il punto); da 9 la miniatura ×2; da 40 ×3.
- **Suggerimento** al passaggio del mouse: esercito, nazione, reggimenti,
  uomini, tipi con il numero, comandante, battaglia/ritirata/marcia con la
  destinazione. I nomi della mappa evitano le miniature.

### Province occupate

Una provincia è **occupata** quando nello stato della campagna il
`controller` non è vuoto ed è diverso dal proprietario
(`game::occupation_colors`). Solo questo dato conta:

| Situazione | Sulla mappa |
|---|---|
| Esercito presente, nessuna occupazione | solo l'esercito |
| Occupazione in corso (meno di 30 giorni) | barra dei giorni nel colore di chi occupa; il colore della provincia non cambia |
| Occupata | colore del proprietario, con righe diagonali nel colore di chi la controlla |
| Capitale sotto assedio | segno dell'assedio (torre in un anello che si riempie) e, da vicino, la città con accampamento e macchine; il suggerimento dice percentuale, giorni e fase |
| Capitale presa | come ogni provincia occupata: tratteggio, proprietà invariata |

Il tratteggio è nel fragment shader della mappa politica: una seconda
tavolozza per feature (unità 1) dà il colore dell'occupante (¾ della sua
luminosità, alfa 235); le righe seguono `gl_FragCoord` (passo 10 pixel, 36%
di riga), quindi restano tagliate esattamente dalla geometria della provincia
e non si allargano con lo zoom. Fra le righe resta il colore del proprietario.
La legenda mostra il campione tratteggiato con il numero di province occupate
e la barra dell'occupazione in corso. Il suggerimento su una provincia
occupata, in occupazione o con eserciti dice proprietario, controllore,
avanzamento, eserciti presenti.

Il dataset `world_1444` registra già 14 province con un controllore diverso dal
proprietario: sono tratteggiate dall'inizio. Il tratteggio viene da `controller`,
che è salvato: dopo il caricamento la mappa è la stessa (verificato,
`artifacts/armies-occupation/05_dopo_caricamento.png`). Il comando di script
`occupation on|off` lo spegne per i confronti.

### Battaglie e assedi sulla mappa

Tutto viene dalla simulazione: `game::battle_views` legge `sim::Battle` (lati,
eserciti, uomini impegnati, perdite, morale, comandante), `sim::siege_view`
legge l'assedio. `game::war_scene` (`src/game/war_scene.{hpp,cpp}`, senza
OpenGL, coperto da `tests/test_battles_sieges.cpp`) ne ricava che cosa
disegnare; il disegno è in `src/app/war_ui.cpp` (segni e pannelli) e in
`src/app/miniature_ui.cpp` (scene 3D). Nessuna di queste funzioni scrive lo
stato. I movimenti dipendono dall'orologio dell'interfaccia e da semi fissi
(id della battaglia, provincia), mai dal generatore casuale della campagna: una
battaglia vista o non vista finisce allo stesso modo (test
`DrawingNeverChangesTheSimulation`).

**Segni**, sempre presenti per ogni battaglia e ogni assedio in vista, a
qualunque zoom, anche con le figure 2D:
- **battaglia**: due spade incrociate su un disco scuro, anello per metà nel
  colore di chi è arrivato (sinistra) e per metà in quello di chi teneva il
  campo (destra), un leggero battito; sotto, una barra con il morale rimasto
  ai due lati. Quando la battaglia finisce il segno sfuma per sei secondi
  con le spade nel colore del vincitore, letto dal registro (`battle_won`);
- **assedio**: una torre nel colore di chi difende, dentro un anello che si
  riempie con l'avanzamento nel colore dell'assediante (attenuato quando
  l'assedio è fermo o sospeso).

**Scene complete** (`game::full_scenes`): al più `max_full_battles` battaglie
e `max_full_sieges` assedi in vista (6 e 6, `manifest.json` → `war_scenes`),
prima quelli dello Stato governato, poi i più grandi; gli altri restano col
segno. Le scene sfumano negli stendardi strategici come le figure.
- **Battaglia**:
  - i due schieramenti si fronteggiano sul punto della provincia
    (`battle_field`): chi è arrivato a sinistra, chi teneva il campo a destra,
    a `battle_gap` metri, le riserve dietro;
  - la prima fila colpisce (affondo e inclinazione in avanti), le altre
    ondeggiano; con il morale sotto il 30 % le figure arretrano (`combat_pose`);
  - fra le linee giacciono figure cadute nei colori dei due lati, in
    proporzione agli uomini persi (`fallen_figures`, al più `max_fallen`);
  - il terreno è calpestato e cerchiato con i colori dei due lati, con un po'
    di polvere sulla linea di contatto.

  Altri eserciti presenti ma fuori dalla battaglia stanno un passo indietro.
- **Assedio** (`siege_scene`):
  - la città fortificata (mura merlate, torri, porta, mastio con la bandiera
    di chi la tiene);
  - l'accampamento: un padiglione ogni `tent_men` assedianti, da 1 a
    `max_tents`, nel colore dell'assediante;
  - le macchine, secondo l'avanzamento raggiunto: nessuna durante
    l'accerchiamento, un trabucco dalla preparazione, due dal logoramento, la
    torre d'assedio sotto le mura dalla pressione;
  - dalla breccia le mura crollate (`fortress_breached`) e il fumo;
  - la linea tratteggiata dell'accerchiamento;
  - i proiettili dei trabucchi con la polvere sulle mura, solo mentre
    l'assedio avanza.

  Gli eserciti assedianti stanno davanti alle mura. Un assedio fermo conserva
  accampamento e macchine, inattivi. Da lontano: la città e un padiglione.

**Modelli**: città intatta e con la breccia, padiglione, trabucco e torre
d'assedio sono geometria procedurale del progetto (`aeternum_models`, licenza
del codice). Sono disegnati a `structure_scale` (0,55) rispetto agli uomini,
come un diorama. Le figure in battaglia sono quelle delle miniature, con una
posa per istanza nello shader (inclinazione, caduta, sollevamento): nessuna
animazione scheletrica, nessuna libreria nuova
([audit/OPEN_SOURCE_MILITARY_ASSETS.md](audit/OPEN_SOURCE_MILITARY_ASSETS.md)).

**Pannello della battaglia** (sotto quello dell'esercito, o da un clic sul
segno):
- per ogni lato: bandiera, nome, ruolo, il comandante che la battaglia conta
  (il più abile del lato) con l'abilità, uomini impegnati (chi c'era all'inizio
  più chi si è unito, come arrivava), presenti, perdite, morale con la barra;
- giorno e massimo dei giorni, e chi prevale: è **provvisorio**, dal confronto
  del morale rimasto (la battaglia finisce quando il morale di un lato si
  esaurisce);
- dopo la fine resta qualche secondo con «Conclusa: vince …».

**Pannello dell'assedio**:
- bandiere di assediante e difensore, fase, avanzamento con la barra e i
  giorni;
- guarnigione, assedianti e numero di eserciti, rifornimenti degli
  assedianti;
- data prevista della resa al ritmo di oggi, oppure «nessun progresso»;
- una nota su come si prendono capitali e province aperte.

**Dati aggiunti alla simulazione**: `Battle::attacker_engaged` e
`defender_engaged`. Sono gli uomini portati sul campo da ciascun lato, fissati
all'inizio e cresciuti con ogni esercito che si unisce. Sono salvati e non
entrano nel checksum. Un salvataggio precedente li ricava al caricamento dagli
uomini presenti più le perdite. Il formato del salvataggio resta 19: i campi
sono facoltativi.

**Da verificare a vista** (il gioco grafico non è stato avviato in questa
fase): scala e leggibilità delle città e delle macchine, accostamento con le
figure, lettura delle pose, sovrapposizione dei segni con i nomi della mappa,
costo per fotogramma. Le istruzioni per osservarli sono in
[audit/MILITARY_BATTLES_SIEGES.md](audit/MILITARY_BATTLES_SIEGES.md).

### Prestazioni del disegno (misurate)

PC di sviluppo (Intel UHD 770), 1600×900, mondo dopo due anni simulati
(Venezia in guerra), `--hidden --no-vsync --frames 200`, 27 ottobre 2026
(`artifacts/armies-occupation/prestazioni_*.txt`, risultati in
`prestazioni_risultati.txt`):

| Vista | ci | release | build precedente |
|---|---:|---:|---:|
| Mondo (zoom 5, segnalini) | 1,55 ms | 2,20 ms | 2,33 ms |
| Europa (zoom 20, miniature) | 3,74 ms | 3,68 ms | 4,00 ms |
| Lombardia (zoom 260, ×3) | 5,51 ms | 5,56 ms | 5,47 ms |
| Europa, mappa fisica | 1,35 ms | 1,72 ms | — |
| Europa senza tratteggio | 4,01 ms | 3,48 ms | — |
| Europa senza stemmi | 4,20 ms | 3,65 ms | 2,79 ms |

Con il vsync il gioco resta a 60 fotogrammi al secondo. Nota sul metodo: con
finestra nascosta e senza vsync, dopo circa 250 fotogrammi il driver blocca
una presentazione per 3,5–4,7 secondi; succede anche con la build precedente
(14,5 ms di media su 1500 fotogrammi), quindi le misure usano 200 fotogrammi.

## Verifiche (27 ottobre 2026)

- **Partita reale** (`artifacts/land-warfare/`, script e registri): Venezia
  recluta tre reggimenti di fanteria (l'artiglieria è rifiutata con il motivo,
  la cavalleria per il tesoro di 15,1 ducati), che sono pronti dopo 60 giorni;
  poi dichiara guerra a Milano, assume un comandante generato (abilità 0) e
  marcia su Cremona (19 giorni). Cremona viene occupata il 23 maggio 1444 e
  resta di Milano. Il salvataggio fatto durante l'occupazione, una volta
  caricato, porta alla stessa data di occupazione. L'IA di Milano recluta un
  reggimento e attacca: la battaglia di Cremona (4–5 agosto) dura 2 giorni,
  con perdite di 30 contro 141; Milano si ritira nella capitale e a settembre
  riceve i rinforzi (859 → 959 uomini).
- **Cinque anni senza interfaccia** (`aeternum_sim run --until 1449-01-01`,
  con economia, esercito ed entrambe le IA): 191 reggimenti in 54 eserciti di
  50 Stati, 31 comandanti, 110 battaglie, 1 esercito distrutto, 45 province
  occupate; nessuno Stato in debito, in bancarotta o in disavanzo. Due
  esecuzioni danno lo stesso checksum (`698a26040415d1f4`); 0,8 ms per giorno
  simulato.

Limiti osservati: l'IA non confronta le forze e attacca anche con un solo
reggimento contro tre; le battaglie tra forze impari durano pochi giorni.

## Prestazioni (misurate)

`aeternum_sim paths` sulla mappa reale, sul PC di sviluppo, build `ci`
(Release), 27 ottobre 2026 (fase precedente):

| Misura | Risultato |
|---|---|
| Costruzione del grafo | 2934 vertici, 7103 collegamenti in 2,6 ms |
| A\*, 1000 coppie deterministiche | media 0,026 ms, caso peggiore 0,22 ms |
| Dijkstra, stesse coppie | media 0,035 ms, caso peggiore 0,32 ms |
| 121 eserciti in marcia contemporaneamente per 60 giorni | 0,067 ms al giorno per il movimento |
