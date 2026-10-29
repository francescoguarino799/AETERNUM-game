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
- Nel gioco: **F5** salva (`partita-AAAAMMGG-hhmmss.json`); il salvataggio
  automatico (`autosave.json`) è regolabile nelle Opzioni (disattivato, ogni
  mese, ogni 6 mesi, ogni anno; predefinito ogni anno); «Carica Partita»
  elenca i salvataggi dal più recente. Comandi di script `save NOME`, `load NOME`.
