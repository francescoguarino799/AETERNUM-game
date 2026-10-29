# Eserciti, movimento e guerra terrestre

Macrofase 4 (Diplomazia e guerra). Fondamenta del movimento (fase precedente) e
fase 4.4A: reclutamento, eserciti di reggimenti, comandanti, guerre, battaglie
terrestri, ritirate, rinforzi, occupazione e IA militare di base.
`src/sim/military.*`, `src/sim/movement_graph.*`, `src/sim/ai.*` (IA militare),
`src/app/army_ui.cpp`, `src/game/economy_card.cpp` (schede «Economia» e
«Guerra»); regole in `data/rules/military.json` (unità, movimento, accesso,
combattimento, occupazione, comandanti) e `data/rules/economy.json` (costi).

**Non esistono ancora**: assedi (le capitali non si possono occupare), trattati
di pace con condizioni (c'è solo la pace bianca), guerra navale e trasporti per
mare, diplomazia (alleati che entrano in guerra), terreno e fortezze, tecnologia
(l'artiglieria resta bloccata), popolazione e riserve di uomini. La guerra
**non** è completa: questa fase copre il combattimento terrestre.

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

Mancano nei dati e quindi **non** sono inventati: terreno, fiumi da guadare,
strade, fortezze. I giorni per collegamento si calcolano in un solo punto
(`leg_days`): terreno e altri modificatori potranno entrarvi senza cambiare il
resto.

## Percorso minimo (Boost Graph Library 1.89.0)

- Costo di un collegamento: **giorni di marcia** = ⌈km ÷ km al giorno⌉, almeno
  uno. Si minimizza il tempo, non la distanza (test
  `MovementGraph.TimeNotDistanceIsMinimised`).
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
province occupate tra i due Stati, chiude le loro battaglie. Nessuna cessione
di territorio. L'IA non dichiara guerre e non fa la pace.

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
lì. Le **capitali richiedono un assedio**, non ancora simulato: non vengono
occupate. Il proprietario che torna con un esercito libera la provincia nello
stesso modo. Il progresso si perde se l'esercito se ne va.

## Eserciti, ordini e calendario

| Campo | Salvato | Note |
|---|---|---|
| id | sì | unico nella partita, mai riusato |
| proprietario, provincia | sì | |
| reggimenti (id, tipo, uomini, morale, esperienza) | sì | |
| km al giorno | sì | il reggimento più lento |
| comandante, battaglia, ritirata | sì | |
| destinazione, provincia successiva, giorni marciati | sì | |
| percorso | **no** | ricostruito il primo giorno dopo il caricamento con lo stesso algoritmo deterministico |

Salvati anche addestramenti, comandanti, battaglie, avanzamento delle
occupazioni e contatori degli id (formato 4, docs/simulation.md).

Sistemi giornalieri nell'ordine: `military_training`, `military_movement`,
`military_battles`, `military_occupation`; mensile: `military_morale`. Il
movimento:

1. controlla che ogni provincia del percorso sia ancora accessibile; se no,
   ricalcola il percorso; se non ne esiste uno, **annulla l'ordine** e lo scrive
   nel registro con il motivo;
2. aggiunge un giorno di marcia (non per gli eserciti in battaglia);
3. all'arrivo l'ordine si chiude.

Tutto dipende solo dai giorni della simulazione: passi di 1, 7 o 30 giorni
danno la stessa partita; la stessa seme dà le stesse battaglie.

## Interfaccia

- Mappa: miniature o segnalini (sezione seguente), croce rossa sulle
  battaglie, barra dei giorni sulle province in occupazione, tratteggio sulle
  province occupate, percorso arancione per le ritirate.
- **Clic** su un esercito: pannello con composizione per tipo (uomini e
  massimo, morale), mantenimento, comandante, battaglia, ritirata, arrivo
  previsto; pulsanti **Dividi**, **Unisci**, **Assegna/Togli comandante**,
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
| Capitale | non viene occupata: l'assedio **non è simulato**, il suggerimento lo dice |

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
