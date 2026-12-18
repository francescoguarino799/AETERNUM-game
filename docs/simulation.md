# Simulazione della campagna

Fase 3.1 (motore temporale) e 3.2 (salvataggi). Libreria `aeternum_sim`
(`src/sim/`), senza grafica né OpenGL: il gioco disegna lo stato, legge i
resoconti degli avanzamenti e cambia lo stato solo con le azioni e le regole
della simulazione. Tutto funziona anche senza finestra (`aeternum_sim`, test).

## Componenti

| Ruolo | Dove | Note |
|---|---|---|
| Stato della partita (*GameState*) | `sim::GameState` (`simulation.hpp`) | unica fonte dello stato dinamico |
| Orologio (*SimulationClock*) | `sim::SimulationClock` (`clock.*`) | pausa, velocità, tempo reale → giorni; configurato da `data/rules/time.json` |
| Motore (*SimulationEngine*) | `sim::Simulation` (`simulation.*`) | calendario, ordine degli aggiornamenti, eventi, casualità, resoconti |
| Sistemi (*SimulationSystem*) | `Simulation::add_system(nome, fase, funzione)` | una funzione per sistema, giornaliera, mensile o annuale |
| Coda degli eventi (*SimulationEventQueue*) | `GameState::schedule` + `schedule`/`cancel`/`event_status`/`upcoming` | eventi programmati a una data |
| Calendario | `sim/date.*` | unico punto con l'aritmetica delle date |

I sistemi sono funzioni registrate con un nome e una fase, non classi
derivate: il progetto usa già questo stile (callback) e un'interfaccia
virtuale non aggiungerebbe nulla.

## Stato del mondo

| Parte | Contenuto |
|---|---|
| `campaign` (`world::Campaign`) | Stati, titolari e controllori delle province, capitali, sovrani, relazioni: lo strato politico che mappa, etichette e scheda leggono (`Application::campaign_` punta qui; nessuna seconda copia) |
| `scenario`, `player`, `seed` | campagna di partenza (`data/campaigns/<id>`), Stato giocato ("" = osservatore), seme della casualità |
| `start_day`, `end_day`, `today` | date seriali |
| `schedule`, `cancelled`, `fired_keys`, `next_event_id` | eventi in attesa, annullati, chiavi già eseguite, prossimo id |
| `log` | ciò che è accaduto: la storia della partita |
| `provinces`, `countries` | economia (Fase 3.4, [economy.md](economy.md)) |
| contatori | giorni, mesi e anni simulati |

Identificativi stabili: province per id, nazioni per sigla (tag), eventi per id
numerico mai riutilizzato; mai nomi visualizzati o posizioni negli array. Eserciti,
flotte, guerre, commercio, tecnologia e personaggi non esistono ancora:
entreranno in `GameState` con le loro fasi e la loro parte nel salvataggio; non ci
sono campi vuoti preparati in anticipo. I dati statici dello scenario (nomi,
colori, capitali) non vengono modificati e il file dello scenario non viene mai
scritto (test `SimState.StartsFromTheScenarioAndLeavesItUntouched`).

## Calendario

`sim/date.*`: date seriali (giorni dal 1970-01-01) nel calendario gregoriano
prolettico, come il prototipo; le date giuliane delle fonti non vengono
convertite. Passaggi di giorno, mese e anno, anni bisestili (1600 sì, 1700 no),
date non valide, confronto (`<`, `==`), distanza (`days_between`), lettura
`AAAA-MM-GG` e formati italiano e ISO stanno solo qui. Un altro calendario
sarebbe un nuovo `CalendarKind` gestito da queste funzioni.

- Data iniziale: quella dello scenario (`campaign.json`, `start_date`).
- Data finale: `data/rules/time.json` (`end_date`, oggi 31 dicembre 1821).
  Raggiunta la data finale la simulazione non avanza più, l'orologio si mette
  in pausa e la barra mostra «campagna conclusa».

## Un giorno: ordine degli aggiornamenti

`Simulation::run(n)` simula fino a `n` giorni interi (mai oltre la data finale).
Per ogni giorno, in quest'ordine:

1. la data avanza di un giorno;
2. gli eventi programmati per quel giorno (o prima), in ordine di data, poi di
   priorità (più alta prima), poi di id; ogni evento esce dalla coda prima di
   essere eseguito, quindi non può essere eseguito due volte; un evento senza
   regola viene scritto nel registro come `unhandled`; un evento che ne programma
   un altro per lo stesso giorno lo vede eseguito nello stesso passaggio;
3. i sistemi giornalieri;
4. se è il primo del mese, i sistemi mensili;
5. se è il 1° gennaio, i sistemi annuali.

Dentro una fase i sistemi seguono l'ordine di registrazione. Oggi i giornalieri
sono `military_training`, `military_movement`, `military_battles`,
`military_occupation`. I mensili sono `economy`, `ai_economy`, `military_morale`,
`ai_military`, `diplomacy` (le opinioni della partita calano, le tregue finite
spariscono) e `ai_diplomacy` (ogni Stato dell'IA un mese su tre,
[diplomacy.md](diplomacy.md)), poi `court_events` (gli eventi di corte in Lua,
[scripting.md](scripting.md)). L'unico sistema annuale è `dynasty_life`
(morti, nascite, successioni, [dynasties.md](dynasties.md)). Solo al termine di `run` l'interfaccia legge
lo stato: non vede mai uno stato a metà. `run` restituisce un `AdvanceReport`
(giorni, mesi, anni, eventi eseguiti, cambi di titolari o di sovrani, fine
campagna) e il gioco aggiorna confini ed etichette solo se i titolari sono
cambiati. Mesi e anni contano una volta sola anche quando un fotogramma simula
più giorni o anni (test `SimSystems.PeriodicSystemsRunOncePerPeriodInAnyStep`).

Tutto è a thread singolo: nessun accesso concorrente.

## Casualità

Ogni sistema riceve un proprio generatore `Rng::stream(seme, nome, giorno)`
(xoshiro256** inizializzato con splitmix64): ciò che estrae non dipende da quanti
numeri hanno usato gli altri sistemi, quindi cambiare un sistema non sposta la
sequenza degli altri. Il seme è registrato in `GameState` e nel salvataggio;
`--seed N` lo fissa nel gioco, `Setup::seed` nei test. Stesso seme e stessi ordini
danno lo stesso stato, comunque si suddividano i giorni (test
`DeterministicWhateverTheStepping`); `checksum()` lo riassume.

## Orologio, pausa e velocità

`sim::SimulationClock` accumula il tempo reale e restituisce i giorni interi da
simulare; non sposta mai la data da sé. Configurazione in `data/rules/time.json`:
cinque velocità (1, 3, 8, 20, 50 giorni al secondo: «Molto lenta» … «Molto
rapida»), velocità iniziale («Normale»), al massimo 10 giorni per fotogramma,
0,25 s come durata massima di un fotogramma.

- Una partita comincia in pausa; la pausa ferma subito gli aggiornamenti e
  svuota l'arretrato, così la ripresa continua dalla data mostrata.
- Cambiare velocità non cambia la data né l'arretrato.
- Un fotogramma lento non fa perdere giorni: oltre i 10 giorni per fotogramma
  il resto resta nell'arretrato e viene simulato nei fotogrammi successivi.
- Un blocco del rendering più lungo di 0,25 s (finestra trascinata, computer
  occupato) conta solo 0,25 s, come una breve pausa, e l'arretrato non supera due
  fotogrammi: se il computer non regge la velocità scelta la campagna procede più
  lentamente, senza salti.
- I giorni simulati dipendono dal tempo reale, non dal numero di fotogrammi:
  misurato nel gioco, 300 fotogrammi a 60 fps danno 40 giorni a 8 giorni/s, 600
  fotogrammi 80 giorni, 300 fotogrammi a ~1700 fps (0,18 s) un giorno.

Comandi: Spazio (pausa e ripresa), PagSu e PagGiù (velocità), pulsanti della
barra in alto (pausa e cinque velocità). La barra mostra la data della
simulazione e, in parole, lo stato dell'orologio: «in pausa», «Normale · 8
giorni/s», «campagna conclusa». Il calendario non scorre dietro il menu.

## Notifiche e registro della campagna

`sim/journal.hpp` legge il registro della partita (`GameState::log`, salvato con
la partita) e ne tiene ciò che riguarda il giocatore o tutto il mondo; non
conserva una seconda copia dello stato.

| Tipo | Per chi | Avviso | Scritto da |
|---|---|---|---|
| `accounts` | Stato governato | no | chiusura mensile dei conti: entrate, uscite, saldo, tesoro |
| `deficit` | Stato governato | sì | la stessa chiusura, con saldo negativo |
| `forced_loan` | Stato governato | sì | prestito forzato che copre un tesoro negativo |
| `tax`, `invest`, `loan`, `repay` | Stato governato | no | azioni del giocatore |
| `bankruptcy` | ogni Stato (avviso solo per il proprio) | sì, per il proprio | bancarotta |
| `reign_end` | ogni Stato (avviso solo per il proprio) | sì, per il proprio | fine di un regno documentato |
| `message` | tutti | no | messaggi dello scenario |

Le decisioni di routine dell'IA non vengono registrate. Nel gioco, dopo ogni
avanzamento, gli **avvisi** compaiono uno dopo l'altro sotto la barra (al
massimo i quattro più recenti, così una corsa veloce non accumula una coda
infinita); il tasto **J** apre il registro con gli ultimi 14 avvenimenti
(chiuso con J o Esc). Il comando di script `advance` stampa gli stessi avvisi,
`journal on|off` apre e chiude il registro.

## Eventi programmati

`schedule(EventSpec)` restituisce l'id dell'evento; ogni evento ha data, tipo
(il nome della regola che lo esegue), soggetto, testo, fonte, priorità e una
chiave facoltativa.

- Una chiave già in attesa restituisce l'evento esistente; una chiave già
  eseguita viene rifiutata (id 0): nessun duplicato (gli eventi del dataset
  usano `reign_end:<tag>`).
- `cancel(id)` annulla un evento in attesa; non si annulla ciò che è già stato
  eseguito.
- `event_status(id)`: in attesa, eseguito, annullato, sconosciuto.
- `upcoming(giorno)`: gli eventi in attesa fino a quel giorno, in ordine.
- La coda è un insieme ordinato: inserire costa O(log n), estrarre il primo O(1);
  ogni giorno si guarda solo l'inizio della coda, nessuna scansione completa.

Regole attuali:

- `message`: scrive un messaggio datato nel registro.
- `reign_end`: chiude un regno documentato. Il dataset indica la fine di 112
  regni solo con l'anno: un regno finito «nel 1447» viene chiuso il 1° gennaio
  1448, primo giorno in cui è certamente finito, e il registro lo dice. Il
  successore non è nei dati: il trono resta vacante (la successione è la Fase
  3.18); un erede documentato viene nominato nel registro, non incoronato.

## Nuova partita e ritorno al menu

«Nuova partita» legge lo scenario scelto con lo stesso caricatore dell'avvio
(validazione compresa) in uno stato temporaneo: se fallisce, la pagina mostra
l'errore e la partita precedente resta intatta; se riesce, crea una simulazione
nuova (data iniziale dello scenario, seme, eventi dei dati, economia), rimette
l'orologio in pausa alla velocità iniziale e apre la mappa con la data corretta.

Dalla mappa, Esc (con nulla di aperto) o F10 aprono il menu; dal menu, Esc o F10
tornano alla stessa partita: nessuna seconda simulazione viene creata. La
campagna caricata all'avvio solo per mostrare la mappa dietro il menu non conta
come partita avviata.

## Simulazione accelerata e prestazioni

```
aeternum_sim run [--campaign world_1444] [--seed N] [--days N | --until YYYY-MM-DD] [--log]
```

Stampa data finale, checksum, registro, riepilogo economico e militare, tempi.
Come il gioco installa economia, IA economica, esercito e IA militare (questi
ultimi solo se la mappa importata esiste: servono la rete terrestre). L'intera
campagna (138 061 giorni) con economia e IA economica richiede circa 9,6 s, cioè
0,07 ms per giorno: alla velocità massima (50 giorni/s) il gioco spende meno di
4 ms al secondo nella simulazione. Il costo viene dalle chiusure mensili
(economia e IA passano una volta su tutte le 2934 province); i giorni senza
eventi né sistemi giornalieri non allocano nulla. Nel gioco i comandi di script
`advance N`, `pause on|off` e `speed N` guidano la simulazione; con `--frames N`
il gioco stampa all'uscita data e giorni simulati.

Con l'esercito (fase 4.4A) il costo sale: 5 anni (1827 giorni) richiedono circa
1,4 s, cioè 0,8 ms per giorno: a 50 giorni/s circa 40 ms al secondo. La
misura sull'intera campagna non è stata rifatta.

Misure di ottobre 2026, con tutti i sistemi installati (diplomazia, corti, politica
interna, fasi commerciali):
- 1 anno: 2,4 ms per giorno;
- 50 anni: 13,2 ms per giorno;
- 100 anni: 14,8 ms per giorno.

Lo stato cresce con gli anni: personaggi e registro aumentano
(`docs/audit/ECONOMY_LONG_RUN_REPORT.md`).

### Rapporto sui flussi di denaro

```
aeternum_sim run ... --report FILE.json [--report-every MONTHS] [--report-tags A,B]
```

Scrive `FILE.json` e `FILE.md` (`src/sim/money_report.*`).

**Cosa registra.** Ogni variazione del tesoro di ogni Stato, per causa, nella valuta
dello Stato:
- conti mensili (`accounts`);
- prestiti dei banchieri e rimborsi;
- bancarotta;
- investimenti;
- vendite e acquisti di merci nel mercato (`goods_in_market`) e con i mercanti
  (`goods_with_merchants`);
- dazi;
- contratti;
- dividendi;
- capitale delle compagnie;
- canoni delle concessioni;
- prestiti tra le parti;
- reclutamento e rimborsi;
- comandanti;
- doni;
- guerra civile;
- pagamenti tra Stati.

**Cosa scrive per periodo.** Per ogni periodo (`--report-every` mesi, predefinito 12):
- il tesoro di ogni Stato all'inizio e alla fine;
- le cause in d.c.;
- i conti voce per voce;
- debiti, mesi in deficit e bancarotte;
- le merci esportate e importate;
- il **residuo**, cioè la variazione del tesoro meno la somma delle cause: 0 vuol dire riconciliato.

Gli Stati indicati con `--report-tags` hanno anche una riga per ogni mese.

**Il report non cambia la simulazione:**
- la traccia (`CountryEconomy::trace`) si scrive solo con `GameState::trace_money`
  attivo, non si salva e non entra nel checksum;
- con `--report` la simulazione avanza un giorno alla volta, con gli stessi checksum
  (verificati su 1, 10 e 50 anni, seed 1444 e 7).

### Invarianti e salvataggio a metà percorso (P0.3.5)

```
aeternum_sim run ... [--check] [--roundtrip-at DAYS FILE]
```

**`--check`** verifica a ogni chiusura del mese gli invarianti dello stato (`src/sim/invariants.*`, `check_invariants`):
- nessun conto privato, scorta, quantità o capitale negativo;
- cambi, prezzi e livelli dei prezzi positivi;
- nessun valore bloccato al limite di `int64`;
- ogni valuta e ogni mercato citati esistono;
- velocità di marcia finite e positive;
- eserciti (P1.1): proprietario e provincia esistenti, rifornimenti 0–1000, uomini tra 0 e l'organico, battaglia e comandante esistenti, nessun reggimento in due eserciti; battaglie con eserciti esistenti; occupazioni di province e Stati esistenti, avanzamento 0–1000;
- occupazioni e controlli (P1.2.1): nessuna occupazione, assedio o liberazione senza una guerra che la giustifichi; ogni controllo preso in partita (`taken_from`) giustificato da una guerra del controllore con il proprietario o con chi teneva la provincia;
- liberazione (P1.2.4): nessuna occupazione del proprietario della provincia è un assedio.

Verifica anche che le merci di ogni provincia tornino da un mese all'altro (`InvariantMonitor`; dal P1.2.7 anche il grano ceduto agli eserciti di altre province del mercato, `foraged`, è un'uscita). Le violazioni vanno su stderr e alla fine si stampa il conteggio; con violazioni il codice di uscita è 5.

**`--roundtrip-at DAYS FILE`**, dopo `DAYS` giorni:
- salva la campagna in `FILE`;
- la ricarica con `load_save`;
- reinstalla i sistemi come fa il gioco (`install_core_rules` e gli stessi sistemi della partita);
- continua fino alla fine.

Il checksum finale deve coincidere con quello della stessa esecuzione senza pausa. Non si combina con `--report`, perché la traccia non si salva.

**Validazione dei caricamenti.** Anche `load_save` applica `check_invariants` e rifiuta, con il motivo, un salvataggio che non li rispetta: non lo ripara.

### Rapporto militare (P1.2)

```
aeternum_sim run ... --military-report FILE.json
```

**Parametri.** Un solo argomento: il file JSON da scrivere. Le cartelle mancanti vengono create. Non ha opzioni di periodo: raccoglie giorno per giorno e riassume per anno. Serve la mappa importata (`data/geo/build/world.aegeo`): senza mappa non ci sono eserciti e l'opzione viene ignorata.

**Uso tipico.** Si combina con `--check`, con `--report` e con `--roundtrip-at`; i report del collaudo P1.2 sono in `artifacts/military-p1.2/` (strumento di sintesi: `artifacts/military-p1.2/tools/analyze.js`):

```
aeternum_sim run --seed 1444 --until 1544-01-01 --check --report y100_money.json --military-report y100_mil.json
```

**Come funziona** (`src/sim/military_report.{hpp,cpp}`). Come il rapporto sul denaro, osserva soltanto: dopo ogni giorno confronta lo stato con quello del giorno prima, reggimento per reggimento (gli id non si riusano), e attribuisce ogni variazione:
- uomini persi **in battaglia**: l'esercito era o è in battaglia, o nella sua provincia il registro del giorno riporta una battaglia (anche cominciata e finita nello stesso giorno);
- uomini persi per **logoramento**: alla chiusura del mese, con rifornimenti sotto 1000; la perdita di ogni reggimento è confrontata con la formula (`floor(uomini × attrition_monthly × mancanza)`);
- **rinforzi** (alla chiusura del mese), **reclute** (reggimenti nuovi), uomini **sciolti**;
- ciò che non rientra in nessuna causa è contato come «non spiegato».

**Cosa scrive nel JSON:**
- `start`: eserciti, reggimenti, uomini al primo giorno;
- `total`: tutti i contatori sull'intera esecuzione:
  - uomini per causa;
  - reggimenti ed eserciti creati, uniti, sciolti, distrutti in battaglia o dal logoramento;
  - battaglie (concluse dal registro, perdite dichiarate);
  - assedi iniziati, presi, tolti, finiti con la pace, giorni sospesi in battaglia, giorni fermi (e quanti con meno assedianti della guarnigione);
  - capitali e province prese e liberate (con le armi o con la pace);
  - rifornimenti per fascia (mesi-esercito e uomini-mese) e per luogo (proprio, alleato, nemico, altro);
  - controlli della formula del logoramento;
  - guerre iniziate e finite;
  - marce dell'IA verso capitali nemiche (e quante con meno uomini della guarnigione);
  - casi che non dovrebbero mai accadere: occupazioni incoerenti, controlli senza guerra, assedi senza assedianti, errori di comandanti ed eserciti;
  - capitali (P1.2.5, in `ai`): marce offensive verso capitali altrui; quante con l'esercito sotto la guarnigione, quante sotto anche contando gli eserciti amici già lì o diretti lì, quante contro difensori più forti; assedi cominciati sotto la guarnigione; decisioni dell'IA (`GameState::ai_diagnostics`: consigliati, rinviati, sconsigliati, ordini di riunione; non salvate, dopo un caricamento ripartono da zero); in `capitals_given_up`, per motivo (`garrison`, `defenders` o entrambi), Stato e capitale, i mesi in cui l'IA ha rinunciato all'attacco;
  - rientro forzato (P1.2.3, `forced_return`): rientri iniziati e conclusi, giorni-esercito in rientro e quanti senza via, uomini persi per logoramento durante il rientro, spostamenti in province non consentite (controllati nei giorni senza chiusura del mese, perché una pace il primo del mese cambia l'accesso dopo la marcia);
- `years`: per ogni 1° gennaio:
  - checksum e millisecondi spesi nell'anno;
  - eserciti, reggimenti, uomini, guerre, province e capitali occupate;
  - mantenimento, rinforzi, entrate e spese dell'anno in d.c.;
  - tesori, debiti, tesori negativi;
  - eserciti in rientro forzato quel giorno (P1.2.3), con reggimenti, uomini, quanti senza via e il loro mantenimento mensile alla tariffa delle regole, accanto al mantenimento di tutti gli eserciti;
  - i contatori dell'anno;
- `states`: ogni Stato ogni 10 anni (e alla fine): province, sviluppo, eserciti, reggimenti, limite, uomini, spese militari e conti degli ultimi 12 mesi, tesoro, debito, perdite, volte in cui ha perso l'ultimo reggimento;
- in `sieges` (P1.3.3): `interrupted`, ogni assedio interrotto (tolto, o finito con altri eserciti presenti) con provincia, assediante, assediato, inizio, fine, giorni, livello, avanzamento, assedianti all'inizio e alla fine, guarnigione all'inizio e alla fine, rifornimenti medi e minimi, giorni con nemici presenti, giorni con battaglie, giorni di blocco, se è del giocatore, e la **causa**; e `interrupted_by_cause`. Le cause sono decise dalla sorte, il giorno dopo, del più numeroso degli assedianti del giorno prima (gli eserciti del suo Stato nella provincia, non in ritirata): `destroyed_in_battle`, `retreated_after_battle`, `destroyed_by_attrition`, `disbanded`, `merged_away`, `ordered_away_by_ai`, `ordered_away_by_player` (partito o in partenza: un esercito con un ordine non assedia), `forced_return`, `holder_changed` (la provincia ha cambiato mano), `no_besieger_yesterday`, `fighting`, `others_there`, `other`. È diagnostica del report: si disattiva non chiedendo il report e non cambia la simulazione (stessi checksum);
- in `sieges` (P1.3.4): `log`, ogni assedio concluso (presa, tolto, pace, altro) con guarnigione piena e finale, guarnigione ogni 30 giorni, giorno in cui scende al quarto (`surrender_threshold_day`, -1 mai), giorni di blocco e sotto la guarnigione, battaglie, assedianti all'inizio e alla fine; e (P1.3.4) `war_army_days`, giorni-esercito degli Stati in guerra per attività (`besieging`, `blockading`, `occupying`, `marching`, `fighting`, `other`) e `most_armies_in_sieges_on_a_day`; contatori dell'IA `siege_choice:*` (capitali pesate per preferenza, scelte per preferenza, non convenienti, ordini verso province aperte o eserciti);
- nei contatori dell'IA (P1.3.3): `siege_plan_blockade`, `siege_given_up:*`, `war_army_months:blockading`; e (mercanti) `merchant_operations_unpaid`, `merchant_operations_at_a_loss`;
- in `total.sieges` (P1.3.2): `besieger_attrition_men` e `besieger_combat_men`, uomini persi dagli assedianti mentre assediano (al logoramento, e nelle battaglie in quella provincia);
- `battle_days`: distribuzione della durata delle battaglie concluse, in giorni (dalla riga «battaglia di P (N giorni)» del registro);
- `sieges`, `wars`, `armies`, `third_party_control`, `forced_return_days`: distribuzioni (durata degli assedi presi e tolti, delle guerre, delle pause senza attività, delle soste più lunghe in guerra o in carenza, dei rientri conclusi e di quelli ancora aperti alla fine) e casi notevoli;
- `logistics` (P1.2.6–P1.2.7):
  - a ogni chiusura del mese, mesi-esercito, mesi in carenza, uomini persi per logoramento e uomini-mese, suddivisi per luogo, fonte della carenza, dimensione dell'esercito, sviluppo della provincia, guerra o pace, compagnia e uomini nella provincia;
  - le province con più grano chiesto dagli eserciti e con il deficit più alto, e l'esercito più grande;
  - in `regional`, il grano chiesto, trovato sul posto, dato dal mercato e non trovato; gli eserciti che hanno foraggiato e quelli riforniti dal mercato; i mesi in cui il grano dato dalle province è diverso da quello ricevuto (deve essere 0);
  - il grano che la popolazione ha chiesto e non ha avuto, e i mesi-provincia in cui le è mancato più di un decimo;
  - in `top_markets_giving_to_armies`, i mercati che hanno dato di più;
  - il logoramento è attribuito con i rifornimenti effettivamente usati (`GameState::supply_diagnostics`, `army:<id>`): né un'unione di eserciti né una pace più tardi nella giornata ne falsano la classificazione;
- `army_classes` (P1.2.8): ogni esercito, ogni giorno, in una classe, con giorni-esercito, durata più lunga e periodi conclusi:
  - in battaglia, in ritirata;
  - in rientro forzato con ordine o senza via;
  - ordine fermo;
  - in marcia, in guerra o in pace;
  - fermo in una provincia di nessuno Stato;
  - in guerra in terra nemica (occupa, assedia, tiene);
  - fermo in terra neutrale (non deve accadere);
  - fermo in casa, in guerra o in pace;
- `no_way_home`: logoramento durante l'attesa senza via, eserciti che riprendono la marcia, che lasciano l'attesa in altro modo o che finiscono mentre attendono, e ricerche della via fatte;
- in `ai_war_army_months`, dal P1.2.9 anche le battaglie in campo aperto:
  - le probabilità valutate (`field_odds_*`);
  - attacchi, attacchi per difesa, rinunce, riunioni e marce richiamate (`field_*`);
  - battaglie vinte dall'attaccante e dal difensore, con le perdite di ciascuno (`battles_*`);
  - P1.3.2: uomini delle guarnigioni logorati dagli assedi (`siege_garrison_losses`) e città arrese per fame (`siege_surrenders`);
- `ai_war_army_months`: perché l'IA ha lasciato fermi i suoi eserciti in guerra, mese per esercito (morale basso, rientro forzato, occupazione o assedio in corso, attesa della riunione, nessun bersaglio a portata, ordine rifiutato), accanto a quanti ne ha mandati;
- esempi `no_way_home_30_days` e `no_way_home_365_days`: la scheda di un esercito senza via, con le guerre, gli accessi e le tregue del suo Stato, le province che controlla, chi tiene le province intorno e perché non vi può passare, e la distanza sulla carta dalla sua provincia più vicina; `aeternum_sim` passa all'osservatore la rete di marcia per descriverle;
- `examples` / `example_counts`: i primi 12 casi di ogni anomalia, con il conteggio.

Sulla console stampa un riepilogo di quattro righe.

**Limiti:**
- le cause sono dedotte confrontando due giorni: una battaglia e un rinforzo nello stesso giorno sullo stesso reggimento si compensano;
- il luogo dei rifornimenti è quello di fine giornata: se il primo del mese una pace cambia chi tiene la provincia dopo il calcolo dei rifornimenti, l'esercito risulta in carenza «in terra amica» (contato in `short_in_friendly_land`);
- `incoherent_controller` conta i giorni-provincia che le regole non spiegano: controllo rimasto dopo la pace, controllore inesistente o senza provenienza. I controlli di terzi presi al nemico durante una guerra ancora in corso, che P1.2.1 consente, ora stanno in `third_party_control_days`; la sezione `control` li riporta per classe, con durate e casi insoliti ([MILITARY_ENVIRONMENT_CONSOLIDATION.md](audit/MILITARY_ENVIRONMENT_CONSOLIDATION.md)). Prima del consolidamento di E4.3 il contatore univa le due cose: va letto insieme agli invarianti;
- le battaglie «iniziate» contano solo quelle ancora in corso a fine giornata; il numero affidabile è quello delle concluse.

**Neutralità.** Il checksum è lo stesso con e senza il rapporto: verificato su 1 anno (seed 1444), su 2 anni (seed 1444 e 7, prima e dopo P1.2.1) e su 10 anni (seed 1444 e 7, dopo P1.2.1).

**Costo (misurato, 30 ottobre 2026, seed 1444, 2 anni, una sola esecuzione alla volta).** La simulazione avanza un giorno alla volta:

| Esecuzione | ms per giorno |
|---|---|
| senza opzioni | 3,0 |
| con `--check` | 3,2 |
| con `--military-report` | 4,2 |

Il rapporto aggiunge quindi circa 1,1 ms per giorno (+38 %). Le esecuzioni lunghe del collaudo, otto in parallelo con `--check`, `--report` e `--military-report`, hanno richiesto 30–35 ms per giorno a 100 anni: circa 18–21 minuti l'una.
## Salvataggi (Fase 3.2)

`src/sim/save.*`. Un salvataggio è un file JSON (`$format: aeternum-save`,
`meta.format` = 7) con:

- metadati: versione del gioco, scenario e SHA-256 del suo file, Stato giocato e
  nome, data di gioco, data e ora reali (UTC), etichetta (manuale, automatico,
  script), seme, checksum dello stato;
- stato: date di inizio, fine e corrente, contatori, titolare e controllore di
  ogni provincia, capo di Stato di ogni nazione, relazioni, eventi in attesa con
  id, priorità e chiave, eventi annullati, chiavi eseguite, registro, economia,
  eserciti con i loro reggimenti, addestramenti, comandanti, battaglie in
  corso, avanzamento delle occupazioni e contatori degli id, tregue e
  opinioni dovute ai fatti della partita (formato 5, [diplomacy.md](diplomacy.md)),
  corti, personaggi, casate, trattati, proposte e cronologia diplomatica
  (formato 6, [dynasties.md](dynasties.md)), cambiamenti di sviluppo e di
  controllo di ogni provincia (formato 7, [cartography.md](cartography.md);
  un registro: come la cronologia diplomatica, non entra nel checksum, che
  resta quello delle partite di prima).

Il caricamento rilegge lo scenario, riapplica lo stato salvato e confronta il
checksum ricostruito con quello registrato: se lo scenario è cambiato nel
frattempo, la partita si carica con un avviso. Continuare da un salvataggio
produce lo stesso futuro della partita originale (test
`RoundTripRestoresTheWholeDynamicState`). Ogni nuovo sistema che aggiunge stato a
`GameState` deve aggiungerlo anche qui, con un test di andata e ritorno.

- Scrittura atomica: file temporaneo nella stessa cartella, copia del
  precedente in `.bak`, poi rinomina.
- File danneggiati, troncati o estranei compaiono nell'elenco con il motivo e
  non si caricano; un formato più recente viene rifiutato.
- Migrazioni: `migrate()` porta i formati vecchi a quello attuale un passo alla
  volta. 1 → 2: gli eventi ricevono id (le vecchie sequenze partivano da 0, gli id
  da 1), priorità 0 e nessuna chiave; nessun evento annullato. Un file convertito
  si carica con l'avviso «convertito dal formato 1» e senza confronto del
  checksum, la cui definizione è cambiata (test `Save.FormatOneIsMigrated`).
  2 → 3 (Macrofase 4, docs/military.md): gli eserciti (`armies`,
  `next_army_id`) e la voce «Esercito» dei conti; un file di formato 2 non ne
  ha, quindi riceve un elenco vuoto. Il percorso di un ordine non si salva: si
  ricostruisce il primo giorno dopo il caricamento.
  3 → 4 (fase 4.4A, docs/military.md): un esercito aveva un numero di
  reggimenti e diventa un elenco di reggimenti di fanteria con id nuovi, a
  pieno organico e morale (riempiti da `install_military` con le regole
  caricate); addestramenti, comandanti, battaglie e occupazioni partono
  vuoti; il conto del mese riceve la voce «Rinforzi» a zero
  (test `LandWarfare.SavesOfFormatThreeBecomeInfantry`).
  4 → 5 (diplomazia, docs/diplomacy.md): nessuna tregua e nessuna opinione
  della partita (test `Diplomacy.WorldSaveRoundTripAndFormat4Migration`).
  5 → 6 (dinastie): corti, personaggi, casate, trattati, proposte e cronologia
  vuoti. Al caricamento `install_dynasties` costruisce le corti dalla campagna,
  sempre allo stesso modo (test
  `Dynasty.SavesKeepCourtsAndOldSavesGetTheSameCourtsEachTime`).
  6 → 7 (mappa strategica): il registro delle province parte vuoto; ciò che
  accadde prima non era registrato e la mappa dell'evoluzione lo dice (test
  `MapModes.ProvinceHistoryIsSavedAndOlderSavesStartWithout`).
- Cartella: `SDL_GetPrefPath("AETERNUM", "AETERNUM")/saves` (su Windows
  `%APPDATA%\AETERNUM\AETERNUM\saves`), oppure `--saves DIR`.
- Formato 27 (fase 2.13 della GUI, [PHASE_2_13_SAVE_SYSTEM.md](reports/gui/PHASE_2_13_SAVE_SYSTEM.md)):
  - integrità: SHA-256 del contenuto in `meta.integrity`; un file cambiato dopo la scrittura viene rifiutato;
  - tipo (`kind`: manuale, automatico, rapido, script), nome dato dal giocatore e tempo di gioco;
  - scrittura verificata: il file temporaneo viene riletto e confrontato byte per byte prima della sostituzione;
  - errori con la loro causa (disco pieno, permessi, cartella non accessibile, rinomina);
  - problemi dei file classificati (`SaveProblem`);
  - scrittura senza fermare il gioco: `save_text` costruisce il testo dalla copia della simulazione, poi
    `write_save_text` lo scrive verificato.
  Migrazione 26 → 27 in [PHASE_2_13_MIGRATIONS.md](reports/gui/PHASE_2_13_MIGRATIONS.md).
- Identità della campagna (fase 4.8, [rapporto](reports/PHASE_4_8_CAMPAIGN_IDENTITY_REPORT.md)): blocco facoltativo
  `meta.campaign` nel formato 36, **senza cambiare il numero di formato**: `version`, `id` (32 cifre esadecimali, creato una
  volta all'avvio con `std::random_device`, mai con i numeri casuali della partita), `name`, `created_at`, `origin`
  (scenario, `scenario_version`, `scenario_sha256`, `start_date`, `nation`, `nation_name`, `seed`) e `origin_complete`. Solo
  metadati: fuori dallo stato e dalla checksum, protetti dal sigillo `meta.integrity`. Un file senza blocco (precedente alla
  4.8, di qualunque formato) viene letto come **legacy**: id ricavato dal contenuto del file (lo stesso a ogni lettura),
  scenario, data iniziale, nazione e seed dal salvataggio stesso, il resto sconosciuto. Un blocco illeggibile è «danneggiato»
  (stesso trattamento), uno che contraddice il salvataggio è «non coerente»: la partita si carica comunque.
  L'id identifica la campagna **d'origine**: non garantisce che i salvataggi collegati formino una sola sequenza lineare né
  che una sola sessione la stia giocando (due sessioni dallo stesso file restano la stessa campagna; nessuna ramificazione).
- Sessioni concorrenti e letture difettose (fase 4.9, [rapporto](reports/PHASE_4_9_INTEGRATION_FINALIZATION_REPORT.md)):
  - una sessione ricorda l'impronta (`game::file_stamp`: ora di scrittura e dimensione) di ogni file che ha caricato o
    scritto; subito prima di scrivere, `game::save_unchanged` controlla che il file sia ancora quello. Un nuovo
    salvataggio non sostituisce un file comparso nel frattempo; una sovrascrittura confermata non sostituisce un file
    cambiato dopo la domanda; F5 non sostituisce il salvataggio rapido se un'altra sessione l'ha riscritto dopo questa (il
    primo F5 di una sessione lo sostituisce come prima). La domanda di sovrascrittura avvisa se il file è cambiato da
    quando questa sessione l'ha letto o scritto. Resta aperta la finestra della scrittura stessa;
  - un campo di tipo inatteso (un numero dove serve un testo) rende il file «danneggiato»: prima della 4.9 un file così
    nella cartella chiudeva il gioco durante la lettura dell'elenco;
  - un nuovo nome della campagna non ancora salvato è detto nella pagina Salva e nelle domande di uscita e abbandono.
  Formato invariato (36).
- Salvataggi concorrenti e chiusura sicura (fase 4.9B, [rapporto](reports/PHASE_4_9B_SAVE_SAFETY_REPORT.md)), che
  sostituisce i limiti del punto precedente:
  - l'impronta è `game::FileVersion` (esistenza, dimensione, hash dei byte); `file_stamp` resta solo per la cache
    dell'elenco;
  - salvataggi manuali e F5 passano da `game::write_save_guarded`: blocco fra processi `<cartella>/.aeternum-write.lock`
    (`game::ProcessLock`, attesa massima 10 s), controllo della versione **sotto il blocco**, poi la scrittura atomica.
    Senza blocco niente viene scritto;
  - F5 chiede se `quicksave.json` è sconosciuto alla sessione, cambiato o illeggibile: Annulla, Salva con un nuovo nome,
    Sovrascrivi comunque (ricontrollato al momento della scrittura);
  - ogni flusso di autosave ha un proprietario (`autosaves/auto-<flusso>.lock`): una sessione che carica un autosave il
    cui flusso è tenuto da un'altra ne apre uno suo, con lo stesso id campagna, e non tocca le copie dell'altra. I
    flussi abbandonati non vengono cancellati;
  - il marker di sessione ha un proprietario (`autosaves/session.lock`): una seconda sessione sulla stessa cartella non
    lo legge né lo scrive, quindi niente recupero falso (e niente recupero per lei se cade);
  - ogni uscita (X della finestra, Alt+F4, Esci, Abbandona) con modifiche non salvate (checksum diversa dall'ultimo
    salvataggio o caricamento, o nome non salvato) chiede: Salva (esce solo se la scrittura riesce), Esci/Abbandona senza
    salvare, Annulla.
- Nel gioco (fase 2.13):
  - **F5** aggiorna il salvataggio rapido (`quicksave.json`, il precedente resta come `.bak`); **F9** lo riprende, dopo
    una conferma;
  - «Salva» nella pausa apre la pagina con il nome e chiede conferma prima di sostituire un file;
  - il salvataggio automatico ruota su `autosave-1..3.json` ed è regolabile nelle Opzioni (disattivato, ogni mese, ogni
    6 mesi, ogni anno; predefinito ogni anno);
  - «Carica partita» (dal menu o dalla pausa) e «Continua» sono descritte in
    [PHASE_2_13_LOAD_SYSTEM.md](reports/gui/PHASE_2_13_LOAD_SYSTEM.md).
  Comandi di script: `save NOME`, `load NOME`, `saves`.
