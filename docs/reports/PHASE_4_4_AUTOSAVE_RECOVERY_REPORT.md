# AETERNUM — Fase 4.4: salvataggi automatici, rotazione e recupero delle partite

Priorità 4, quarta microfase. Data: 14 dicembre 2026. Formato dei salvataggi: **36, invariato**.

## A. Verdetto

**Completata con riserve.**

Cosa funziona:
- gli autosalvataggi sono configurabili: attivi o no, ogni 1, 3, 12 o 60 mesi di gioco, da 2 a 10 copie;
- seguono il calendario della simulazione e partono solo al punto sicuro;
- sono scritti da un'istantanea su un altro thread, uno alla volta;
- stanno in una cartella separata (`autosaves/`), divisi per flusso;
- la rotazione avviene solo dopo che il nuovo file è stato scritto **e ricaricato** con la stessa checksum;
- una sessione interrotta viene riconosciuta e il giocatore sceglie se recuperarla;
- le checksum non cambiano con gli autosave, in nessun giorno;
- CI e Release passano per intero.

Le riserve, in dettaglio nella sezione L:
1. Il caso del collegamento simbolico non è stato eseguito: questo account Windows non può crearne.
2. Nessuna ribellione è nata da sola nei 400 giorni delle tre campagne. Il salvataggio durante una rivolta è provato
   con un'insurrezione preparata dal test, dichiarata come tale.
3. La prima lettura di molti salvataggi grandi non blocca più il gioco, ma i file restano «Verifica in corso» per
   diversi secondi: 13 s con 20 file da 18,6 MB.
4. La prova manuale del proprietario resta rinviata al collaudo di fine macrofase, come nelle fasi precedenti.

## B. Architettura precedente

Audit sul codice, non sui rapporti.

| Domanda dell'audit (§3) | Risposta trovata nel codice |
|---|---|
| Scrittura in background | `Application::start_save_job` (`src/app/save_ui.cpp`): `std::async` con `save_text` + `write_save_text`. `WriteJob` è in `write_job_` |
| Istantanea | `std::make_shared<const sim::Simulation>(*sim_)` sul thread del gioco, prima di avviare il thread |
| Il worker tocca il `GameState`? | No. Legge solo la copia immutabile (`save_text` legge i valori dello stato, non le statistiche condivise) |
| Completamenti | `poll_write_job(wait)` a inizio frame: messaggio, notifica, `refresh_saves()` |
| Messaggi alla UI | `notify()` (avviso sotto la barra) e `save_result_` / `op_error_` per le pagine |
| Impostazioni | `app::Preferences` → `preferences.json`. `autosave_months` valeva 0, 1, 6 o 12; le esecuzioni automatiche non leggono né scrivono il file |
| Cartella dei salvataggi | `SDL_GetPrefPath(...)/saves` oppure `--saves DIR` |
| Metadati (4.3) | `sim::read_save_info`: lettura completa, integrità, migrazioni. Cache per data e dimensione in `refresh_saves`, **sul thread del gioco** |
| Ciclo di vita e chiusura | Il distruttore di `Application` non attendeva esplicitamente i job. Lo facevano i distruttori dei `std::future` di `std::async`, che bloccano finché il thread non finisce |
| Thread | Un `std::async` per scrittura e uno per caricamento, `cancelled_loads_` per i caricamenti annullati. Nessun pool, nessuna coda |

| Funzionalità | Stato prima della 4.4 |
|---|---|
| Scrittura su un altro thread da un'istantanea | **già implementata**, riusata |
| Una scrittura alla volta (`busy_saving`) | già implementata, riusata |
| Autosave per calendario (`maybe_autosave`, `months_run`) | da integrare: scadenza saltata se occupato, nessuna frequenza 3 o 60 mesi, nessun numero di copie |
| Rotazione | da sostituire: 3 file fissi `autosave-N.json` mescolati ai salvataggi manuali, nessuna verifica di caricabilità |
| Flussi per partita | mancante |
| Marker di sessione e recupero | mancante |
| Indicazione di stato degli autosave | mancante |
| Catalogo senza blocchi | mancante (643 ms per 18 MB sul thread del gioco, riserva M.1 della 4.3) |
| Chiusura regolare | da integrare: nessuna attesa esplicita, nessun marker |

Problemi di thread safety trovati: nessuno nel percorso di scrittura. Due punti da chiarire, non difetti:
- `save_testing::inject_write_fault` usa una variabile globale non atomica: è riservata ai test, che la impostano
  prima di chiamare sullo stesso thread;
- la scrittura di un autosave e la scansione del catalogo leggono la stessa cartella da due thread. Sono solo letture
  di file. Un file comparso o sparito a metà fa riprovare il giro successivo, perché è cambiato il suo «stamp»
  (data e dimensione).

## C. Architettura finale

**Modulo nuovo `src/game/autosave.{hpp,cpp}`**: logica pura e file, senza SDL, provato senza finestra.
- `AutosaveScheduler::at_safe_point(months_run, every, busy)` restituisce `None`, `Save` oppure `Busy`. Con `Busy` la
  scadenza resta «dovuta» (`owed`) e viene salvata al primo punto sicuro libero, con lo stato più recente. Non esiste
  una coda.
- Flussi: `new_stream_id()` dà 8 cifre esadecimali da `std::random_device` e dall'orologio, mai dall'RNG del gioco.
  Le altre funzioni sono `autosave_file_name`, `parse_autosave_name`, `stream_files` e `next_sequence`.
- `write_autosave(snapshot, meta, file, stream, copies, root)` è l'intero lavoro del thread:
  1. `sim::save_text`;
  2. `sim::write_save_text` (atomica, 4.1);
  3. `sim::load_save` del file scritto, con il confronto della checksum dell'istantanea;
  4. `rotate_autosaves`.
- `rotate_autosaves` passa per `game::delete_save` (4.3).
- Marker di sessione: `read_session_marker`, `write_session_marker` (atomica tramite `write_save_text`),
  `check_previous_session`, `starting_marker`.

**Catalogo** (`src/game/save_catalog.*`):
- `SaveScan` è la cache spostata dall'app, ora provabile;
- `file_stamp` calcola lo stamp di data e dimensione;
- `SaveInfo::checking` e `SaveStatus::Checking` («Verifica in corso») segnano i file ancora da leggere;
- rimossa `autosave_file` (la vecchia rotazione su tre slot) con il suo test.

**Applicazione:**
- `maybe_autosave` decide al punto sicuro;
- `start_save_job` per un autosave chiama `write_autosave`;
- `poll_write_job` aggiorna lo stato e il marker;
- `continue_stream` è chiamata da `finish_load`;
- `start_session` e `poll_recovery` gestiscono l'avvio, `end_session` (dal distruttore) la chiusura;
- `draw_recovery` disegna il dialogo, `autosave_status` la riga di stato.

**UI:** `ui::confirm` accetta un terzo pulsante neutro opzionale (`ConfirmResult::Extra`).

**Non duplicato:** serializzazione, scrittura atomica, migrazioni, caricamento transazionale, `complete_load` ed
eliminazione sicura sono quelli di 4.1–4.3. Nessun nuovo worker: è lo stesso `start_save_job`.

**Flusso dei dati:**
1. Punto sicuro: la simulazione ha finito il giorno.
2. Scheduler.
3. Istantanea sul thread del gioco (17,5 ms con il mondo completo).
4. Sull'altro thread: testo, scrittura atomica, ricaricamento, rotazione.
5. Al frame successivo, `poll_write_job` riporta il risultato sul thread del gioco: notifica, stato, marker,
   catalogo.

## D. Configurazione

In `preferences.json`, sezione `game`. Non sono dati della partita: niente nel `GameState`, nessun cambio al formato 36.

| Chiave | Valori | Predefinito |
|---|---|---|
| `autosave` | vero / falso | vero |
| `autosave_months` | 1, 3, 12, 60 | 12 (ogni anno) |
| `autosave_copies` | 2–10 | 5 |

- Un valore fuori elenco torna al predefinito, con un avviso nel log. Gli altri valori restano.
- La rotazione limita comunque le copie fra 2 e 10, anche se le venisse passato altro.
- Un file di prima della 4.4 (senza la chiave `autosave`) viene letto per quello che voleva dire:
  - 0 diventa «disattivato»;
  - 6 diventa «ogni 3 mesi», il valore più vicino che non perde più progressi di prima;
  - 1 e 12 restano come sono.

## E. Autosalvataggi

**Frequenza.** Si basa su `months_run`, il calendario reale della simulazione, mai sull'orologio del computer. Con la
frequenza annuale e una partita iniziata il 1° gennaio 1444, il primo autosave cade il 1° gennaio 1445 (test 3).
La scadenza segue il calendario:
- se un solo passo attraversa più scadenze, viene salvato una volta lo stato raggiunto;
- il riferimento si allinea all'ultima scadenza (37 mesi con frequenza 12 danno un salvataggio, e il successivo è al
  mese 48).

**Punto sicuro.** È quello già esistente: la fine di `Application::step_simulation`, dopo `sim_->run(days)`. A quel
punto sono conclusi:
- i giorni interi;
- i loro eventi datati e le scadenze;
- i passaggi mensili e annuali.

Più due controlli:
- `maybe_autosave` esce se `sim_->running()` non è vuoto;
- il test 7 verifica che l'istantanea passi gli invarianti.

L'ordine della simulazione non è stato toccato.

**Una volta per intervallo:**
- nessun salvataggio per frame o dopo una pausa (test 6, 1000 frame sullo stesso mese);
- nessun salvataggio per un caricamento: `autosave_.reset(months_run)` in `finish_load` (test 8 e 32);
- una nuova partita riparte da 0 e da un flusso nuovo.

**Concorrenza.** Una scrittura del mondo completo dura circa 2,2 s fra scrittura e ricaricamento, mentre i giorni
scorrono in millisecondi. Nella sessione A, con frequenza mensile:
- due scadenze hanno trovato la scrittura in corso («postponed to the next free safe point»);
- sono state salvate al primo punto libero;
- non si è mai formata una coda.

Nel test di determinismo, 400 giorni senza pause:
- frequenza mensile: 4 file per 13 scadenze;
- trimestrale: 3 per 4;
- annuale: 1 per 1.

È il comportamento richiesto (§6), non una perdita: lo stato salvato è sempre il più recente.

**File.**
- Percorso: `<saves>/autosaves/auto-<flusso>-<progressivo a 6 cifre>-<AAAA-MM-GG>.json`, per esempio
  `auto-1b1d51e4-000005-1444-06-10.json`.
- La data è quella della campagna all'istantanea.
- Collisioni: il flusso distingue due partite con la stessa nazione e data. Il progressivo non torna mai indietro,
  perché segue sia i file sia il marker: un file eliminato a mano non ridà il suo numero (test 26).

**Identificativo del flusso** (§7.3):
- viene creato al primo autosave di una partita nuova;
- vive solo nel nome dei file e nel marker di sessione, non nel `GameState` né nel formato;
- caricando un autosave il flusso continua;
- caricando un salvataggio manuale, rapido o precedente alla 4.4 si apre un flusso nuovo al primo autosave, così un
  salvataggio manuale non viene mai confuso con gli autosave di un'altra partita.

L'identità completa della campagna resta compito della 4.8.

**Risultati nel gioco vero** (sessioni scriptate, sezione K): con il mondo completo l'istantanea sta fra 25 e 42 ms
sul thread del gioco. Sull'altro thread:
- scrittura: 1,1–1,3 s;
- ricaricamento: 1,0–1,2 s;
- rotazione: 4–5 ms.

## F. Rotazione

Politica: per flusso si tengono al massimo N copie, dove N è la preferenza (2–10). Le più vecchie, per progressivo,
vengono eliminate **solo** dopo che il nuovo file è stato:
1. scritto;
2. riletto byte per byte (`write_save_text`);
3. caricato con `load_save` e con la stessa checksum dell'istantanea.

Se il nuovo file non si carica, si elimina solo quel file nuovo e nient'altro.

Protezioni, ciascuna provata:
- **Salvataggi manuali, loro `.bak`, vecchi `autosave-N.json`, un manuale messo nella cartella degli autosave**: mai
  toccati (test 17).
- **Nomi simili non del flusso, cartelle con un nome da salvataggio, altri flussi**: mai toccati (test 17 e 18).
- **Collegamenti**: `stream_files` usa `symlink_status` e li salta, e `delete_save` li rifiuta. Su questo account il
  collegamento non si è potuto creare, quindi il caso non è stato eseguito (riserva 1).
- **Cartelle**: mai eliminate.
- **Fallimento della scrittura** (disco pieno, permesso negato, interruzione, rinomina fallita): nessuna eliminazione,
  file precedenti identici byte per byte, nessun `.tmp` rimasto (test 10, 11, 13 e 15).
- **Fallimento della rotazione** (un file tenuto aperto da un altro lettore):
  - il nuovo file resta valido;
  - si elimina il successivo più vecchio, mai uno più nuovo;
  - il giro dopo recupera (test 16).
- **Riferimento all'ultimo autosave valido** (`last_autosave` nel marker): aggiornato solo dopo il successo.

Determinismo: ordinamento per progressivo, poi per nome. L'anteprima `.preview.bmp` va via con il suo file.

## G. Recupero

**Riconoscimento.** Marker `autosaves/session.marker`:
- è JSON, ma con un'estensione diversa da `.json`, quindi non compare mai nell'elenco;
- viene scritto atomicamente con `write_save_text`;
- ha i campi `running`, `stream`, `last_autosave`, `last_sequence`, `pending_recovery`, `started`, `updated`.

| Situazione | Comportamento (test) |
|---|---|
| Marker mancante (primo avvio, versione precedente) | Nessuna interruzione dedotta, nemmeno dalla data dei file (19, 22) |
| Marker corrotto: troncato, tipi sbagliati, percorso con `..`, flusso non esadecimale | Ignorato e riscritto sano (23) |
| Chiusura regolare (`running: false`) | Nessuna domanda (20) |
| Sessione interrotta (`running: true`) | Domanda sull'autosave più recente caricabile del **suo** flusso, anche se un'altra partita ha file più nuovi (21, 26) |
| Crash prima del primo autosave | Nessun punto di recupero, detto nel menu (24) |
| Due avvii consecutivi senza risposta | La domanda resta (`pending_recovery`) finché non si risponde, anche dopo una chiusura regolare (25) |

**Avvio.** La lettura del marker e dei file del flusso avviene su un altro thread (`recovery_job_`). Finché non
finisce, la nuova sessione non scrive il marker: un crash in quel momento lascia intatto quello precedente.

**Finestra** «Recuperare la partita precedente?». Mostra:
- nazione;
- data di gioco;
- scenario;
- ora dell'ultimo autosave e tempo trascorso («secondo la data del file»);
- formato e compatibilità;
- avvisi;
- nome del file.

Tre pulsanti: «Ignora e continua» (preselezionato), «Visualizza salvataggi», «Recupera partita». Niente viene caricato
senza una scelta.

**Autosave danneggiato.** Se il più recente non si legge, la finestra lo nomina, ne dà il motivo e propone il
precedente indicando «la partita riprende dal …» (test 28, sessione D). Se tutti i file sono danneggiati non c'è nessun
punto di recupero.

**Recupero.** «Recupera partita» usa `request_load`, cioè il percorso di 4.1 e 4.2:
- `load_save` su un altro thread, poi le migrazioni;
- `finish_load` e `complete_load`;
- scheduler ripristinato (`reset`);
- flusso ripreso (`continue_stream`);
- le altre copie restano;
- avviso «Partita recuperata dal salvataggio automatico: …, 10 giugno 1444».

Un caricamento fallito lascia la partita in corso com'era (test 31). Nessun salvataggio manuale viene sovrascritto.

## H. Interfaccia

Nessuna schermata nuova.

- **Opzioni → Partita**:
  - «Salvataggio automatico» (interruttore);
  - «Frequenza»: ogni mese, ogni 3 mesi, ogni anno, ogni 5 anni;
  - «Copie conservate»: 2–10.

  Frequenza e copie si disattivano quando l'autosave è spento. Per gli script sono le righe 18 e 19 di
  `menu option`.
- **Salva la partita**: una riga di stato sotto «Partita in corso». Riporta:
  - «Salvataggio automatico ogni mese, 3 copie · ultimo: 10 giugno 1444»;
  - «… in corso…» durante una scrittura;
  - l'errore in giallo, con «I precedenti sono intatti».

  Gli autosave non compaiono fra i file da sovrascrivere e non contano come nomi già presi.
- **Carica partita**: ogni autosave porta «checkpoint automatico (cartella autosaves)» nella riga e nella scheda. Il
  filtro «Automatici» esisteva già. «Elimina…» funziona anche sugli autosave, dentro la loro cartella. La rotazione
  si basa sui file presenti, quindi un'eliminazione manuale non la confonde.
- **Catalogo**: un file nuovo o modificato appare subito come «Verifica in corso» e diventa caricabile quando l'altro
  thread lo ha letto. «Continua» lo ignora finché non è stato verificato e lo dice («Verifica dei salvataggi in
  corso…»).

Screenshot (1920×1080, scala 100) in `artifacts/phase-4.4/screens/`:

| File | Cosa mostra |
|---|---|
| `01` | Opzioni, sezione «Partita» |
| `02` | Pagina Salva con la riga di stato |
| `04` | Domanda di recupero |
| `05` | Partita recuperata |
| `06` | Nessuna domanda dopo una chiusura regolare |
| `07` | Ripiego sull'autosave precedente |
| `08` | «Visualizza salvataggi» sugli Automatici |
| `09` | Opzioni con l'autosave spento |

`03` è la pagina Carica aperta dalla pausa.

## I. Determinismo

Gli autosave:
- non scrivono nel `GameState`;
- non consumano numeri casuali: l'id del flusso viene da `random_device`;
- non creano eventi nella cronologia;
- non cambiano l'ordine della simulazione.

Il thread legge solo una copia.

Test `P44_33_to_36_AutosavesChangeNothingOfTheWorld`: mondo completo (mappa, eserciti, diplomazia, politica), seed
1444, 400 giorni. Autosave scritti su un altro thread mentre la partita prosegue, come nel gioco.
- **33/34/35**: senza autosave, mensili, trimestrali e annuali danno **la stessa checksum in ognuno dei 400 giorni**,
  con lo stesso numero di eventi in cronologia.
- **36**: ognuno dei 3 autosave trimestrali, caricato (`load_save` + `complete_load`) e proseguito fino al giorno 400,
  ha la checksum della partita mai salvata. Coincide anche al momento del caricamento.

**Campagne di validazione** (`Campaigns_WarRebellionSuccessionSavedAndReloaded`): seed 1444, 1453 e 2026, 400 giorni,
autosave trimestrali, 5 copie. In più, al primo giorno di ogni momento rilevante, un autosave scatta su richiesta del
test al punto sicuro.
- Momenti nati dal gioco, non forzati dal test: guerra e successione in tutti e tre i seed (guerra il 2 febbraio 1444,
  il 2 agosto per il seed 1453; successione il 1° gennaio 1445). Nessuna ribellione nei 400 giorni.
- Verifica della rotazione: al massimo 5 file per flusso.
- Ogni file conservato è stato caricato, proseguito per 60 giorni e confrontato con la partita mai salvata: stessa
  checksum, e uguale in ogni giorno anche la partita con gli autosave.

Prove con condizioni **preparate** dal test, e dette tali:
- `Campaigns_PreparedWarSavedTheDayAfter`: guerra CAS–POR dichiarata dal test, autosave il giorno dopo, 90 giorni
  identici;
- `Campaigns_PreparedInsurrectionSavedAndReloaded`: malcontento e movimento in una provincia veneziana, insurrezione
  avviata dal test, autosave il giorno dopo, stato del movimento identico dopo il caricamento, 60 giorni con la stessa
  checksum.

## J. Prestazioni

`AETERNUM_P44_BENCH`, build Release, 5 esecuzioni per misura. Valori in millisecondi: mediana (minimo–massimo). Dati
grezzi in `artifacts/phase-4.4/bench_p44.json`.

| Misura | Mondo completo, 200 giorni (19,5 MB) | Mondo solo regole base (0,6 MB) |
|---|---:|---:|
| Istantanea (thread del gioco) | 17,5 (16,9–19,7) | 1,2 (0,8–1,3) |
| Salvataggio manuale (`write_save`) | 1450,7 (829,9–1460,3) | 47,8 (39,5–58,3) |
| Autosave: scrittura | 1100,3 (1081,1–1163,7) | 43,4 (23,8–68,6) |
| Autosave: ricaricamento di verifica | 1085,4 (1069,0–1095,5) | 49,9 (26,0–62,4) |
| Autosave: rotazione (1 file eliminato) | 3,8 (3,6–4,1) | 1,2 (0,6–1,2) |
| Autosave completo con rotazione | 2199,2 (2189,8–2283,1) | 97,8 (51,1–131,0) |
| Recupero: controllo della sessione precedente | 835,2 (814,2–910,4) | 10,8 (9,9–22,7) |
| Recupero: caricamento (`load_save` + `complete_load` per il mondo completo; solo `load_save` per il secondo) | 1219,3 (1107,5–1269,2) | 58,1 (25,8–62,1) |

Catalogo, file dello stesso gioco:

| File | Elenco sul thread del gioco | Prima lettura (altro thread) | Scansioni successive |
|---|---:|---:|---:|
| 5 × 19,5 MB | 0,8 (0,6–2,8) | 3357 (3321–3405) | 0,8 (0,8–0,8) |
| 10 × 19,5 MB | 1,3 (0,8–6,3) | 6651 (6550–6731) | 1,2 (1,2–1,3) |
| 20 × 19,5 MB | 2,9 (2,7–3,7) | 13018 (12847–13325) | 2,4 (2,1–4,8) |
| 5 × 0,6 MB | 0,7 (0,3–0,8) | 108 (47–129) | 0,7 (0,3–1,0) |
| 10 × 0,6 MB | 1,4 (0,7–1,4) | 216 (204–267) | 1,2 (1,2–3,7) |
| 20 × 0,6 MB | 2,7 (1,2–2,9) | 468 (311–471) | 2,5 (2,1–4,7) |

- Prima della 4.4 la prima lettura stava tutta sul thread del gioco (643 ms per un file da 18 MB). Ora il thread del
  gioco spende 1–3 ms per 20 file, e il resto avviene altrove. I controlli d'integrità sono rimasti gli stessi.
- Confronto: il manuale costa una scrittura. L'autosave costa scrittura più ricaricamento, circa il doppio, ma tutto
  sull'altro thread. La rotazione è trascurabile. Il recupero costa un controllo più un caricamento.
- **Memoria**: working set del processo prima e subito dopo l'istantanea del mondo completo: 300,1 → 310,4 MB, cioè
  circa +10 MB. La copia condivide le statistiche immutabili. Con il mondo base la differenza non era misurabile. È
  una misura grossolana (working set, non picco). Durante il ricaricamento di verifica esiste per circa 1 s una
  seconda simulazione sul thread di scrittura, e il suo picco non è stato misurato.
- **Dimensione dei file**: 19,5 MB il mondo completo a 200 giorni, 0,6 MB il mondo base. Ogni autosave ha accanto la
  sua anteprima di 230 KB.

## K. Test

**Build finali**, dopo l'ultima modifica e in sequenza, mai in parallelo:

| Build pulita | Test | Superati | Falliti | Saltati | Disattivati |
|---|---:|---:|---:|---:|---:|
| CI (`build/ci`, 7 min 31 s) | 1777 | 1763 | 0 | 14 | 0 |
| Release (`build/release`, 7 min 13 s) | 1777 | 1763 | 0 | 14 | 0 |

Suite: 25 min 8 s (CI), 24 min 34 s (Release). Nessun avviso nel codice del progetto: in ogni build ci sono 7 avvisi,
tutti di librerie di terze parti, come nella 4.3. Log in `artifacts/phase-4.4/logs/p44_{ci,rel}_{build,suite}.log`.

Rispetto alla 4.3 (1735 test): +43 test di `test_autosave.cpp`, −1 per la rimozione di
`SaveCatalog.AutosaveRotatesAndNeverOverwritesADamagedSlot` (la vecchia rotazione a slot non esiste più).

**I 14 test saltati** partono solo con una variabile d'ambiente:
- i 13 della 4.3, cioè 11 benchmark (`SaveManagementBench`, `SaveCompatibilityBench`, `SaveFoundationBench` e gli 8
  `bench_*` ED-3.x), la sonda di continuità e il file GRIB esterno;
- `Autosave44.Benchmark` (`AETERNUM_P44_BENCH`), eseguito a parte (sezione J).

**Test automatici** in `tests/test_autosave.cpp`, uno per ogni caso del brief (`P44_01` … `P44_42`). Tutti in
cartelle temporanee.

| Gruppo | Test | Come |
|---|---|---|
| Scheduler | 1–8 | Frequenze 1, 3, 12 e 60 mesi; disattivato; mille frame sullo stesso mese; scadenze multiple; occupato → dovuto; reset dopo un caricamento; punto sicuro (`running()` vuoto, invarianti) |
| Scrittura | 9–13 | Riuscita; `DiskFull`, `Denied`, `Interrupted`, `Rename` iniettati; `.tmp` orfano non elencato; file non caricabile (scenario assente) rimosso; precedenti identici byte per byte |
| Rotazione | 14–18 | Limite e anteprime; prima valido poi elimina; file tenuto aperto; manuali, `.bak`, nomi simili, cartelle; altri flussi; collegamento (non creabile qui) |
| Sessioni | 19–26 | Primo avvio, chiusura regolare, interruzione, marker mancante, marker corrotto in 5 modi, crash precoce, due avvii e due partite, flusso giusto e progressivo |
| Recupero | 27–32 | Il più recente; il più recente troncato (ripiego e motivo); copie più vecchie con la loro checksum; «Ignora»; caricamento fallito con la partita intatta; scheduler e flusso dopo il recupero |
| Determinismo | 33–36 | Un test, sezione I |
| Catalogo | 37–42 | 40 file; prima scansione «Verifica in corso»; scansioni successive senza letture; invalidazione per riscrittura; file cambiato con la stessa dimensione e data; autosave non valido |

Iniezione dei guasti: `sim::save_testing::Fault`, un file tenuto aperto, file troncati o modificati a mano. **Nessuna
vera interruzione di corrente è stata simulata.** Il «crash» delle sessioni è la terminazione del processo
(`std::_Exit`), non uno spegnimento.

Il test 41 documenta un limite della cache per data e dimensione: un file cambiato a mano con la stessa dimensione e la
stessa data conserva la sua riga nell'elenco. Il caricamento però lo rilegge, lo rifiuta per integrità e non lo
carica mai.

**Sessioni scriptate sul gioco vero** (`artifacts/phase-4.4/scripts/run44.sh`). Finestra nascosta, una cartella
temporanea condivisa da sei esecuzioni, log in `logs/s44_*`. Nuovi comandi di script: `play N` (giorni uno alla volta
attraverso il punto sicuro), `crash`, `expect-recovery offer|none` e `autosave-status`.

| Esecuzione | Cosa succede |
|---|---|
| A | Primo avvio, marker mancante. Mensile, 3 copie, 200 giorni in cinque blocchi: 5 autosave (2 scadenze dovute e poi salvate), 2 file ruotati. Processo terminato |
| B | Sessione interrotta riconosciuta. Domanda, «Recupera partita»: caricato `…000005-1444-06-10` in 1167 ms + 198 ms. Il flusso prosegue con `…000006-1444-07-01`, poi chiusura regolare |
| C | Nessuna domanda. Partita nuova con flusso nuovo, 2 autosave, processo terminato |
| (runner) | L'autosave più recente di C viene tagliato a metà |
| D | Domanda con ripiego sul file del 1° febbraio, con il motivo. «Visualizza salvataggi» apre Carica sugli Automatici, niente caricato |
| E | Domanda già risposta e chiusura regolare: nessuna domanda |
| F | Opzioni (screenshot) |

Esito: 0 errori di script. Codici di uscita 3 per le esecuzioni terminate di proposito, 0 per le altre.

**Prove manuali**: nessuna in questa fase. Restano rinviate al collaudo di fine macrofase.

## L. Problemi residui

1. **Collegamenti simbolici**: protezione nel codice, ma non eseguita (privilegio mancante su questo account), come
   nella 4.3.
2. **Rivolta**: nessuna ribellione organica nelle tre campagne di 400 giorni. Il caso è coperto solo da
   un'insurrezione preparata. Guerra e successione invece sono organiche.
3. **Prima lettura del catalogo**: non blocca più il gioco, ma 20 file da 19,5 MB restano «Verifica in corso» per
   circa 13 s. Rimedio possibile: leggere prima il solo blocco `meta` per la riga e lasciare la verifica completa al
   caricamento, oppure una cache su disco per data e dimensione.
4. **Cache per data e dimensione**: un file cambiato con la stessa dimensione e la stessa data mostra la riga vecchia.
   Il caricamento lo rifiuta comunque (test 41).
5. **Autosave frequenti sul mondo completo**: ogni autosave dura circa 2,2 s sull'altro thread. A velocità massima con
   frequenza mensile, alcune scadenze vengono accorpate nella successiva. È voluto e scritto nel log, ma il giocatore
   avrà meno file che mesi.
6. **Chiusura durante un autosave**: si attende la sua fine (fino a circa 2,2 s con il mondo completo), così non resta
   mai un thread attivo né un file a metà. Non c'è annullamento.
7. **Flussi abbandonati**: gli autosave di partite vecchie restano finché il giocatore non li elimina. La rotazione
   lavora solo dentro un flusso.
8. **Più istanze contemporanee del gioco sulla stessa cartella**: non gestite. Il marker è uno solo.
9. **Tempo trascorso** nella domanda di recupero: calcolato dalla data del file, e detto così.
10. **Memoria**: misura grossolana (sezione J). Il picco della verifica non è stato misurato.
11. **POSIX**: tutto è provato solo su Windows.

## M. Tempo effettivo

Dagli orari dei comandi e dei log di questa sessione (14 dicembre 2026):

| Attività | Da | A | Durata |
|---|---|---|---|
| Audit, progettazione, codice, test, sessioni scriptate, verifiche visive | 09:37 | 10:31 | circa 54 min |
| Build CI pulita | 10:31:47 | 10:39:18 | 7 min 31 s |
| Suite CI (1777 test) | 10:39:18 | 11:04:26 | 25 min 8 s |
| Build Release pulita | 11:04:38 | 11:11:52 | 7 min 13 s |
| Suite Release (1777 test) | 11:11:52 | 11:36:26 | 24 min 34 s |
| Benchmark | 11:36:40 | 11:39:52 | 3 min 12 s |
| Rapporto, roadmap | 11:40 | 11:50 | circa 10 min |

Totale: circa 2 ore e 13 minuti, di cui 64 minuti di build e suite. La stima del brief era di 6–10 ore. Scrittura su
un altro thread, istantanea, scrittura atomica, caricamento transazionale ed eliminazione sicura esistevano già, e
sono stati riusati.

## N. Preparazione per 4.5

Componenti disponibili:
- `game::SaveScan`: catalogo con cache, lettura su un altro thread, stato «Verifica in corso»;
- flussi di autosave con identificativo esterno (`auto-<flusso>-…`), da agganciare all'identità di campagna della 4.8
  senza cambiare formato;
- marker di sessione e `check_previous_session`, riusabili per qualsiasi recupero all'avvio;
- `ui::confirm` con tre risposte;
- comandi di script `play`, `crash`, `expect-recovery` e `autosave-status` per le prove del gioco vero.

Dipendenze ancora aperte:
- identità di campagna (4.8) per raggruppare gli autosave per partita fra flussi diversi;
- lettura del solo `meta` per righe immediate, se il catalogo crescerà ancora;
- gestione di più istanze sulla stessa cartella, se diventerà necessaria.

**La fase 4.5 non è stata iniziata.**
