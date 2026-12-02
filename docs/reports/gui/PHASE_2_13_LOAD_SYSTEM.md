# Fase 2.13 — Sistema di caricamento

Codice: `src/sim/save.cpp` (`open_save`, `read_save_info`, `list_saves`, `load_save`), `src/game/save_catalog.*` (ordine,
filtri, «Continua»), `src/app/save_ui.cpp` (pagina «Carica partita», operazioni in attesa, finestre d'errore).

## 1. Che cosa si controlla, e in che ordine

`open_save` legge il file **solo in lettura** e si ferma al primo problema. Ogni problema ha il suo tipo (`SaveProblem`) e
le sue parole (`describe_problem`):

| Controllo | Problema | Parole mostrate |
|---|---|---|
| Il file si apre | `Unreadable` | «Il file non si può aprire» |
| È un oggetto JSON completo | `Damaged` | «File danneggiato o incompleto: non è un JSON completo, forse la scrittura è stata interrotta» |
| Ha `$format: aeternum-save`, `meta` e `state` | `NotASave` | «Non è un salvataggio di AETERNUM» |
| Ha la versione del formato | `MissingFields` | «Mancano dati obbligatori del salvataggio (manca la versione del formato)» |
| Formato non più recente di questa versione | `NewerFormat` | «Scritto da una versione più recente di AETERNUM: questa versione non lo apre (formato N, questa versione legge fino al 27)» |
| Formato esistente | `UnknownFormat` | «Versione del formato non riconosciuta» |
| Dal formato 27: integrità presente e uguale allo SHA-256 del contenuto | `IntegrityFailed` | «Il contenuto non corrisponde al codice di controllo: il file è stato modificato o danneggiato dopo il salvataggio» |
| Migrazione in memoria al formato attuale | `UnknownFormat` | come sopra, con il passo che manca |
| Scenario e data di gioco presenti | `MissingFields` | con il campo che manca |
| Lo scenario esiste in `data/campaigns` | `MissingScenario` | «Lo scenario della partita non è disponibile (scenario «…»)» |

Il test `EveryBadFileHasItsOwnProblemAndStaysOnDisk` prova nove file sbagliati, tutti con il tipo atteso:
- troncato;
- vuoto;
- con un byte dello stato cambiato;
- senza integrità;
- di formato più recente;
- di formato inesistente;
- senza scenario;
- con lo scenario mancante;
- un JSON estraneo.

Ogni file resta identico dopo la prova, e il caricamento dà la stessa causa dell'elenco.

## 2. Caricamento transazionale

`load_save`:

1. legge il file e lo controlla come sopra;
2. migra il JSON in memoria;
3. ricarica lo scenario dal suo file;
4. costruisce una **nuova** `Simulation` e vi applica lo stato salvato;
5. controlla gli invarianti e i riferimenti (`check_invariants`): un esercito di uno Stato inesistente, una battaglia con
   un esercito inesistente, un controllo senza guerra…;
6. confronta il checksum ricostruito con quello registrato. Una differenza è un avviso, non un errore: lo scenario può
   essere cambiato dopo il salvataggio.

Solo se tutto riesce `Application::load_game` sostituisce la partita in corso, reinstalla regole e sistemi come per una
partita nuova e ricostruisce mappa, etichette e camera.

Se qualcosa fallisce non viene restituito nulla: la partita in corso è un altro oggetto, mai toccato, e il file non viene
mai scritto. Lo verificano tre test:
- `MissingReferencesFailTheLoadWithoutTouchingTheGameInProgress`: un esercito assegnato a «ZZZ», rifiutato con la causa;
  il checksum della partita in corso resta lo stesso, il file pure;
- nel gioco, lo script `s213_views` (F9 su un salvataggio rapido danneggiato): `mark-date` prima, `expect-date same`
  dopo, la partita e lo Stato invariati;
- `AFailedMigrationKeepsTheOriginal`.

## 3. Durante il caricamento

La richiesta viene prima mostrata («Caricamento in corso…», una finestra modale con il nome del salvataggio) e poi
eseguita all'inizio del frame successivo, fuori dal disegno. Fino ad allora:
- le righe dell'elenco e le voci del menu sono spente;
- una seconda richiesta non parte (`request_load` la ignora);
- un salvataggio in scrittura su un altro thread viene atteso prima di sostituire la partita.

## 4. Pagina «Carica partita»

Dal menu principale o dalla pausa (voce nuova «Carica»).

- **Ricerca.** Per nome, Stato, sigla, scenario o file, senza distinzione di maiuscole e accenti (`text_field`).
- **Ordine.** Più recenti, per scenario o per nazione (`choice`).
- **Filtro.** Tutti, manuali (manuali, rapidi, di prova) o automatici.
- **Conteggio.** «N salvataggi, M non caricabili (mostrati in fondo, mai cancellati)», con la cartella.
- **Ogni riga** mostra:
  - l'anteprima della mappa, o lo stemma dello Stato quando manca e lo scenario è quello caricato, oppure «nessuna
    anteprima»;
  - il nome e il tipo;
  - lo Stato, la data in gioco e lo scenario;
  - la data del salvataggio nell'ora locale, il tempo di gioco se registrato, la versione del gioco e, per un file
    convertito, «formato N, convertito in memoria al caricamento»;
  - il file.
- **File che non si caricano.** Restano visibili, dopo gli altri, con qualunque filtro: in rosso, con la causa e la nota
  «Il file resta nella cartella: non viene cancellato». Sono raggiungibili con Tab ma non attivabili. Nessun file viene
  nascosto o rimosso.
- **Con una partita in corso.** Il caricamento chiede prima conferma: «La partita in corso viene sostituita… I progressi
  non salvati andranno persi».
- **Errore.** Una finestra con un solo pulsante «Chiudi» dice la causa esatta e aggiunge «La partita in corso non è stata
  toccata» quando c'è una partita.

La scansione legge e verifica l'integrità di ogni file. Un file già letto, con data e dimensione invariate, non viene riletto.

## 5. «Continua»

`game::continue_save` sceglie il salvataggio **caricabile** più recente, secondo la data scritta nel file. Non sceglie mai
un file danneggiato perché è il più recente (test `ContinueNeverPicksADamagedFile`). Senza un salvataggio valido la voce è
spenta e il suggerimento dice perché:
- «Nessun salvataggio nella cartella»;
- oppure «Nessun salvataggio valido: i file presenti non si possono caricare».

Lo verifica lo script `s213_continue_off`: in una cartella con soli file danneggiati, il clic non apre nulla.

## 6. Caricamento rapido (F9)

Sopra la mappa compare una domanda che ferma il calendario (pagina `QuickLoadConfirm` della shell), poi viene caricato
`quicksave.json`. Se il file manca, un messaggio lo dice. Se è danneggiato, il caricamento prova e fallisce con la causa,
lasciando la partita in corso invariata.

## 7. Compatibilità verificata con un file reale

`%APPDATA%\AETERNUM\AETERNUM\saves\autosave.json` è un salvataggio di formato 26 scritto dalla versione precedente durante
una partita del giocatore: 21 MB, Impero ottomano, 1° gennaio 1447. È stata provata solo una **copia** nella cartella
temporanea:
- elencata come caricabile e migrata;
- caricata, con l'avviso «salvataggio convertito dal formato 26 al formato 27»;
- salvata di nuovo in formato 27 e riletta.

L'originale è identico byte per byte dopo le prove. Il file non è stato copiato nel repository.
