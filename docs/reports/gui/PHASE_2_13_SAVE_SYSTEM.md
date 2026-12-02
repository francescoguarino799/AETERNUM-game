# Fase 2.13 — Sistema di salvataggio

Codice: `src/sim/save.*` (formato, scrittura, lettura), `src/game/save_catalog.*` (nomi, tipi, rotazione),
`src/app/save_ui.cpp` e `src/app/menu_ui.cpp` (pagina «Salva», F5, salvataggio automatico). Test:
`tests/test_save_system.cpp`, `tests/test_save_catalog.cpp`, `tests/test_save.cpp`.

## 1. Formato 27

Un file JSON con `"$format": "aeternum-save"`, un oggetto `meta` e un oggetto `state`.

| Campo di `meta` | Contenuto |
|---|---|
| `format` | 27; le versioni precedenti sono migrate al caricamento ([PHASE_2_13_MIGRATIONS.md](PHASE_2_13_MIGRATIONS.md)) |
| `game_version` | la versione di AETERNUM che ha scritto il file (`project(VERSION)`, oggi 0.2.0) |
| `scenario`, `scenario_sha256` | l'id dello scenario e lo SHA-256 del suo `campaign.json` quando la partita è cominciata, cioè la versione dei dati dello scenario |
| `player`, `player_name` | lo Stato giocato (vuoto per l'osservatore) |
| `game_date` | la data della campagna |
| `saved_at` | data e ora reali, UTC (l'interfaccia le mostra nell'ora locale) |
| `kind` | `manual`, `auto`, `quick`, `script` |
| `name` | il nome dato dal giocatore; vuoto per i salvataggi automatici e rapidi |
| `label` | l'etichetta dei formati precedenti, scritta ancora per compatibilità |
| `play_seconds` | il tempo reale passato nella partita (pausa compresa, menu escluso); -1 se non registrato |
| `seed`, `checksum` | il seme e il checksum dello stato (`Simulation::checksum`) |
| `integrity` | SHA-256 del contenuto del file con questo campo vuoto |

L'integrità si calcola sul JSON compatto, con le chiavi ordinate e i numeri nella forma più breve esatta. Il test
`WritesFormat27WithItsIntegrityAndNoTemporaryFile` lo ricalcola da fuori, quindi chiunque può verificarlo.

La «versione precedente del file» è `meta.migrated_from` al momento della lettura: il formato in cui il file era scritto.
Non si scrive nel file.

## 2. Scrittura

`write_save` = `save_text` (il testo) + `write_save_text` (la scrittura):

1. **Istantanea.** Il testo intero del salvataggio, con la sua integrità.
2. **File temporaneo.** `<file>.tmp` nella stessa cartella, scritto, svuotato su disco (`_commit` o `fsync`) e chiuso.
3. **Verifica.** Il file temporaneo viene riletto e confrontato byte per byte con il testo.
4. **Copia del precedente.** Se il file esiste, la versione precedente diventa `<file>.bak`.
5. **Sostituzione.** Il file temporaneo prende il nome con una rinomina atomica (`std::filesystem::rename`, che su Windows
   sostituisce il file esistente).

Un fallimento a qualunque passo cancella il file temporaneo, lascia intatto il salvataggio precedente e lo dice:

| Causa | Messaggio |
|---|---|
| Cartella non creabile o non è una cartella | «la cartella dei salvataggi non è accessibile: …» |
| Permesso negato all'apertura | «permessi insufficienti per scrivere nella cartella dei salvataggi (…)» |
| Disco pieno (scrittura corta con `ENOSPC`) | «spazio insufficiente sul disco: la partita non è stata salvata» |
| Altro errore di scrittura o di chiusura | «scrittura interrotta (…): la partita non è stata salvata» |
| Il file riletto non coincide | «verifica non riuscita: …» |
| Rinomina non riuscita | «impossibile sostituire … : il salvataggio precedente non è stato toccato» |

Per i test, `save_testing::inject_write_fault` fa fallire la scrittura successiva in uno di questi punti: disco pieno,
permesso negato, interruzione, rinomina. Il test `FailedWritesLeaveThePreviousSaveUntouched` li prova tutti: il file resta
identico byte per byte e il file temporaneo non resta su disco. `AnUnreachableFolderIsSaidNotThrown` prova una cartella che
è in realtà un file.

L'interfaccia dice «Salvataggio completato» solo dopo il passo 5.

## 3. Senza fermare il gioco

Su una partita del mondo da 21 MB (la copia del salvataggio reale del giocatore) costruire il testo costa circa 1 s.
Per questo i salvataggi del gioco (pagina «Salva», F5, automatico) usano due fasi:

- **Sul thread del gioco.** Una copia della `Simulation` (immutabile, condivisa solo con il thread di scrittura), i
  metadati e i pixel dell'anteprima: 15–60 ms misurati.
- **Su un altro thread.** `save_text` sulla copia, poi `write_save_text`: 0,9–1,3 s misurati per 21 MB.

La copia non legge nulla della partita che continua. Il salvataggio legge solo i valori dello stato, non le statistiche
condivise che la copia punta (`shared_ptr` di diagnostica). Il test `ACopyOfTheGameIsAFaithfulAndFrozenSnapshot` verifica
due cose:
- la copia salva esattamente lo stesso stato dell'originale;
- resta uguale mentre l'originale avanza.

Il filesystem è usato solo dall'altro thread, gli oggetti della GPU solo dal thread del gioco.

`poll_write_job`, all'inizio di ogni frame, raccoglie il risultato. Se la scrittura è riuscita, scrive l'anteprima e
mostra il Toast; altrimenti mostra la causa.

- **Mai due scritture insieme.** Il salvataggio automatico salta il mese se un'altra scrittura è in corso; F5 lo dice;
  la pagina «Salva» resta in «Salvataggio in corso…».
- **All'uscita.** Il distruttore della `std::future` aspetta la fine della scrittura: il gioco non si chiude a metà file.
- **Negli script.** Il comando `save` resta sincrono; `saves` aspetta la scrittura in corso.

## 4. Pagina «Salva»

Dalla pausa, voce «Salva». La pagina mostra:
- il campo «Nome del salvataggio», con un nome suggerito (lo Stato e la data di gioco);
- sotto il campo, perché un nome è rifiutato, oppure che esiste già, oppure l'esito dell'ultimo salvataggio;
- il pulsante «Salva», che diventa «Sostituisci…» quando il nome esiste già;
- l'elenco dei salvataggi esistenti, con tipo, Stato, data in gioco e data del salvataggio. Un salvataggio manuale si può
  scegliere per sostituirlo (il suo nome va nel campo). Quelli automatici e rapidi e i file non caricabili non si scelgono,
  e il suggerimento dice perché.

**Sostituzione.** Viene chiesta sempre, con il nome, lo Stato, la data e la data del salvataggio esistente, e dice che il
file precedente resta come `.bak`. «Annulla» non cambia nulla e lo dice («Nessun file sostituito»). Anche dopo la conferma,
la sostituzione avviene solo se la conferma c'è stata: un file con lo stesso nome comparso nel frattempo non viene
sovrascritto senza domanda.

**Nomi** (`game::check_save_name`, test `NamesThatAreFilesEverywhere`). Il nome è anche il nome del file (`<nome>.json`),
costruito da UTF-8 senza passare dalla code page del sistema. Sono ammesse le lettere di ogni lingua; gli spazi ai lati
vengono tolti. Sono rifiutati, ciascuno con il suo messaggio:
- il nome vuoto e quello più lungo di 60 caratteri (caratteri, non byte);
- il testo UTF-8 non valido e i caratteri di controllo;
- `/` e `\`, quindi nessun percorso, nemmeno `../`;
- `< > : " | ? *`;
- un punto all'inizio o alla fine;
- i nomi riservati di Windows (`CON`, `PRN`, `AUX`, `NUL`, `COM1`–`9`, `LPT1`–`9`, anche con estensione);
- i nomi riservati ai file del gioco (`autosave`, `autosave-N`, `quicksave`).

Due nomi che differiscono solo per maiuscole e minuscole sono lo stesso file, come su Windows.

## 5. Salvataggio rapido e automatico

- **F5.** Aggiorna `quicksave.json`; il precedente resta come `quicksave.json.bak`. L'esito arriva con un Toast a scrittura
  finita.
- **F9.** Riprende `quicksave.json` dopo una conferma, perché sostituisce la partita in corso. Un salvataggio rapido
  danneggiato non viene nascosto: il caricamento prova, fallisce e dice perché ([PHASE_2_13_LOAD_SYSTEM.md](PHASE_2_13_LOAD_SYSTEM.md)).
- **Salvataggio automatico.** Ogni 1, 6 o 12 mesi, oppure disattivato (Opzioni, `preferences.json`, predefinito ogni anno).
  Ruota su `autosave-1.json`, `autosave-2.json` e `autosave-3.json`: prima uno slot libero, poi il più vecchio valido. Un
  file non caricabile non viene mai sovrascritto; se lo sono tutti e tre, il salvataggio automatico salta e un messaggio lo
  dice. Il vecchio `autosave.json` resta dov'è, caricabile e mai riusato (test `AutosaveRotatesAndNeverOverwritesADamagedSlot`).

## 6. Anteprima

Con ogni salvataggio del gioco viene scritto `<nome>.preview.bmp`, 320×180 pixel. È la mappa del gioco com'è al momento
dell'istantanea, nella modalità in uso, inquadrata sul territorio dello Stato giocato (il mondo per l'osservatore), e la
disegna lo stesso renderer della mappa. Viene scritta dopo il salvataggio e con la stessa sequenza file temporaneo più
rinomina; se manca, il salvataggio è comunque intero. Il formato BMP evita una dipendenza nuova: SDL lo scrive e lo legge.

## 7. Dati serializzati e ricostruiti

Serializzato: tutto lo stato elencato in [PHASE_2_13_AUDIT.md](PHASE_2_13_AUDIT.md) § 2, più i metadati del § 1.

Ricostruito al caricamento:
- le regole e i sistemi del motore (`install_core_rules`, `install_engine_systems`, come per una partita nuova);
- le texture della mappa e degli stemmi;
- le etichette;
- la minimappa;
- i pannelli chiusi;
- la camera sulla capitale;
- il calendario in pausa;
- i messaggi di una sessione nuova.
