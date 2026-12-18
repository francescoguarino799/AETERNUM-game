# AETERNUM — Fase 4.3: gestione dei salvataggi dall'interfaccia

Priorità 4, terza microfase. Data: 10 dicembre 2026. Formato dei salvataggi: **36, invariato**.

## A. Verdetto

**Completata con riserve.**

Dall'interfaccia il giocatore può:
- salvare con un nome, anche più file della stessa partita;
- vedere l'elenco con le informazioni di ogni file e la sua compatibilità;
- scegliere un file senza caricarlo, poi caricarlo con un'azione esplicita;
- sovrascrivere ed eliminare, sempre dopo una conferma.

Ogni pulsante esegue davvero l'operazione, attraverso le API di 4.1 e 4.2. Nessun secondo motore di salvataggio o di
caricamento. Le riserve sono nella sezione M:
- la lettura dell'elenco legge per intero ogni file sotto 1 GiB, una volta sola per sessione;
- su questo account Windows il caso del collegamento simbolico non è stato eseguito;
- la prova manuale del proprietario resta rinviata al collaudo di fine macrofase.

## B. Architettura precedente

Gran parte del sistema esisteva già dalla fase GUI 2.13/2.14. L'audit di questa fase l'ha letta nel codice, non nei
rapporti.

| Parte | Dove | Cosa faceva |
|---|---|---|
| Pagina «Salva la partita» | `src/app/save_ui.cpp` `draw_save_page` | Campo nome con suggerimento, elenco dei file esistenti, conferma di sostituzione (`menu_ui.cpp`) |
| Pagina «Carica partita» | `save_ui.cpp` `draw_load_page` | Elenco con ricerca, ordine (recenti/scenario/nazione) e tipo. **Un clic su una riga caricava subito** (con conferma solo a partita in corso sulla mappa) |
| Catalogo | `src/game/save_catalog.*` | Validazione dei nomi (`check_save_name`), collisioni senza maiuscole (`find_save_named`), ordinamento e filtri (`arrange_saves`), Continua, rotazione autosalvataggi |
| Lettura dei metadati | `sim::read_save_info` (`src/sim/save.cpp`) | `open_save` completo: JSON, formato, integrità SHA-256, migrazioni 4.2, campi richiesti, scenario presente |
| Elenco della cartella | `Application::refresh_saves` | Scansione dei soli `*.json` della cartella, con cache per data e dimensione del file |
| Scrittura | `save_text` + `write_save_text` su un altro thread, da una copia immutabile della simulazione | Atomica e verificata, `.bak` del precedente, guasti simulabili (`save_testing::Fault`) |
| Caricamento | `load_save` su un altro thread, poi `finish_load` → `complete_load` (4.1) | Transazionale: in caso di errore la partita in corso resta |
| Operazioni lunghe | `Pending` + `draw_pending` | Una sola alla volta, finestra «in corso», annullamento del caricamento nella fase 1 |
| Errori | `draw_op_error` | Finestra con la causa e «Chiudi» |
| Eliminazione | — | **Assente** («Nothing here deletes a file») |

La cartella dei salvataggi è quella di sempre: `SDL_GetPrefPath("AETERNUM","AETERNUM")/saves`, oppure `--saves DIR`.
Non è stata cambiata.

## C. Architettura finale

Tre livelli, ognuno con le sue responsabilità.

- **UI** (`src/app/save_ui.cpp`, `menu_ui.cpp`): input, presentazione, domande di conferma. Non apre e non scrive file
  da sé.
- **Servizio di gestione** (`src/game/save_catalog.*`). Funzioni nuove:
  - `save_compatibility(SaveInfo)`: lo stato del file, ricavato da `read_save_info` e dal registro `save_migrations()`
    di 4.2 (gli avvisi sono il testo `what` dei passi con `may_warn`);
  - `delete_save(dir, file, error)`: l'unica operazione su file che non sia salvare o caricare;
  - `size_label`;
  - tre ordini nuovi in `SaveSort`: `Name`, `GameDate`, `Size`.
- **Sistema di salvataggio** (`src/sim/save.*`): invariato nella serializzazione. `SaveInfo` riceve tre campi letti
  insieme al file e mai scritti: `bytes`, `modified` (data dell'ultima scrittura del file) e `start_date` (`state.start`).

Cosa non è stato duplicato:
- `complete_load`, il registro delle migrazioni, la scrittura atomica e i controlli d'integrità restano quelli di 4.1/4.2;
- il caricamento passa sempre da `request_load` → `load_save` → `finish_load`;
- la sovrascrittura usa `write_save_text`, lo stesso percorso del salvataggio nuovo.

Il modello dati è pronto per 4.8: ogni file è un elemento indipendente (`SaveInfo`), che porta già scenario, seed,
giocatore e data iniziale. Un futuro identificativo di campagna potrà raggrupparli senza toccare il catalogo. Non ne è
stato inventato uno.

## D. Interfaccia

Si accede da due punti:
- dal **menu principale**: «Carica partita»;
- dalla **pausa**: «Salva» e «Carica».

Stile: gli stessi componenti nativi (`ui::list`, `ui::button`, `ui::choice`, `ui::confirm`, `begin_scroll`), i token del
tema, Source Sans 3 per l'interfaccia e IM FELL English per i titoli. Nessun componente nuovo.

**Carica partita**, in due aree affiancate (una sopra l'altra se la finestra è stretta, sotto 760 punti):
- *elenco*: anteprima o stemma, nome, nazione e data di gioco, poi lo stato di compatibilità colorato e il tipo;
- *scheda* del file scelto:
  - titolo, stato e una frase su cosa succede al caricamento, poi gli avvisi del registro;
  - nome, file, ultima modifica, tempo di gioco, data di gioco, data iniziale, nazione, scenario, seed, formato, versione
    del gioco, tipo, dimensione;
  - ogni dato assente appare come «Non disponibile».
- *azioni*, in basso a destra sulla riga di «Indietro»:
  - «Carica», disattivato con la ragione per un file non caricabile;
  - «Elimina…».

Flusso:
1. Un clic, oppure Su/Giù con il focus, **sceglie** soltanto: non carica mai.
2. «Carica» apre il file. A partita in corso chiede prima: «Caricare questo salvataggio sostituirà la partita
   attualmente in corso. Le modifiche non salvate andranno perse.» (`load.confirm`, ora anche dal menu principale).
3. «Elimina…» chiede conferma (`load.delete`), indicando file, nazione, data di gioco e data di modifica.
4. Esc o «Annulla» chiudono la domanda senza fare nulla. Il pulsante predefinito della domanda è «Annulla».

Lo stato vuoto ha un filetto oro, il titolo «Nessun salvataggio» e una frase su come crearne uno. Con una ricerca senza
risultati dice di cambiare la ricerca.

**Salva la partita**:
- in alto la riga «Partita in corso: nazione · data · scenario»;
- il campo «Nome del salvataggio», con «Nuovo salvataggio» a destra: propone un nome nuovo e libero, a cui aggiunge
  «(2)», «(3)»… se il nome esiste già;
- il pulsante diventa «Salva» per un nome nuovo, «Sovrascrivi…» per un nome che esiste già;
- sotto il campo: il motivo del rifiuto del nome, l'avviso di collisione con il nome del file esistente, oppure l'esito
  con il nome del file;
- l'elenco dei file esistenti: un clic su un salvataggio manuale ne mette il nome nel campo, per sovrascriverlo.

**Operazioni in corso**:
- la finestra «Salvataggio in corso…» o «Caricamento in corso…» blocca le altre azioni: niente doppi clic, una sola
  operazione alla volta (`pending_`);
- «Elimina…» è disattivato mentre un salvataggio viene scritto;
- un errore apre «Impossibile caricare la partita», «Salvataggio non riuscito» o «Eliminazione non riuscita» con la
  causa, e il pannello resta aperto.

Corretto anche, perché visibile in queste pagine: a 1280×720 la pagina del menu principale copre la colonna del menu,
che traspariva attraverso il pannello (difetto già presente in 2.14). Ora il pannello ha un fondo opaco (`draw_page`).

## E. Catalogo

- **Cartella**: solo quella del gioco, mai scansionata ricorsivamente. Si leggono solo i file regolari `*.json` del primo
  livello. Esclusi: `.json.tmp` (scrittura in corso), `.json.bak` (copia precedente), `.preview.bmp`, altri file e le
  directory, anche se si chiamano `*.json`.
- **Metadati**: con `read_save_info`, l'API esistente. Non modifica mai il file. Per un file non caricabile si mostra
  quello che il file dice ancora: meta, data iniziale, formato dichiarato. Nessuna nazione o scenario attribuiti a caso.
- **Formato sconosciuto**: un file la cui intestazione non si legge ha ora formato 0 («Non disponibile»). Prima
  ereditava 36, il valore predefinito di `SaveMeta`, e la scheda avrebbe mostrato un formato falso.
- **Limiti**: quelli di 4.1. Un file oltre 1 GiB viene rifiutato per la sola dimensione, senza leggerlo.
  - Corretto in questa fase: per un file non caricabile `read_save_info` rileggeva il JSON intero per recuperare i meta,
    anche oltre il limite. Ora non lo fa (test `AFileOverTheLimitIsNeverReadWholeForTheList`).
  - Un file valido sotto il limite viene letto per intero, perché l'integrità SHA-256 riguarda tutto il contenuto. Lo
    si fa una sola volta per sessione: `refresh_saves` tiene in cache il risultato per data e dimensione.
- **Ordinamento** (scelta «ordine»): più recenti, per scenario, per nazione, per nome, per data di gioco, per dimensione.
  - Il predefinito, «Più recenti», usa la data dell'ultima scrittura del file, poi l'ora registrata nel file.
  - Un valore mancante va dopo quelli presenti.
  - I file non caricabili restano sempre in fondo e non vengono mai nascosti da un filtro.
- **Filtri**: tipo (tutti, manuali, automatici) e ricerca per nome, Stato, scenario o file.
- **Compatibilità**:

| Stato | Quando | Caricabile |
|---|---|---|
| Compatibile | formato 36 | sì |
| Compatibile con migrazione | formato 35 (nessun passo con limiti) | sì, convertito in memoria |
| Compatibile con avvisi | formati 1–34: passano dal passo 34→35, il cui limite è documentato nel registro («percorso degli ordini di marcia: ricalcolato il primo giorno, può differire da quello preso») | sì |
| Formato non supportato | formato più recente («serve una versione più recente del gioco») o sconosciuto | no |
| Scenario non disponibile | lo scenario del file non è nei dati del gioco (categoria «non supportato») | no |
| File non valido o corrotto | troncato, non JSON, non un salvataggio, integrità violata, migrazione fallita | no |

Gli avvisi non bloccano: «Carica» resta attivo.

## F. Salvataggio

**Creazione.** Il nome viene controllato da `check_save_name`, quello di 2.13. Rifiuta:
- vuoto o solo spazi;
- `/` e `\`, e con essi traversal, percorsi relativi e assoluti;
- `: * ? " < > |` e i caratteri di controllo;
- i nomi riservati di Windows (CON, PRN, AUX, NUL, COM1–9, LPT1–9, anche con estensione);
- il punto iniziale o finale, `..`;
- i nomi degli autosalvataggi e del salvataggio rapido;
- più di 60 caratteri;
- l'UTF-8 non valido.

Spazi e lettere di ogni alfabeto sono ammessi. Il file è sempre `<cartella>/<nome>.json`, la stessa estensione di
sempre.

**Collisioni.** Il confronto ignora maiuscole e minuscole, come fanno Windows e macOS:
- non si sovrascrive mai in automatico: il pulsante diventa «Sovrascrivi…» e la domanda nomina il file;
- in 4.3 la sovrascrittura scrive sul file che esiste, con il suo nome (prima scriveva su `<nome digitato>.json`). Così
  «roma» sostituisce «Roma.json» e non crea un secondo file accanto su un disco che distingue le maiuscole;
- `perform_pending` ricontrolla subito prima di scrivere: un file comparso nel frattempo non viene sovrascritto senza
  la domanda.

**Sovrascrittura.**
- La domanda mostra file, nazione, data di gioco, data del salvataggio esistente e la frase «verrà sostituito: il suo
  contenuto diventa la partita in corso».
- La scrittura è quella durevole di 4.1:
  1. file temporaneo;
  2. rilettura e confronto;
  3. `.bak` del precedente;
  4. sostituzione atomica.
- Se la scrittura fallisce, il file precedente resta intatto e caricabile (provato con i guasti `Interrupted`, `Rename`
  e `Denied`).

**Esito.**
- Successo: il catalogo si aggiorna (`poll_write_job` → `refresh_saves`) e sotto il campo compare «Salvataggio
  completato: «nome», file «nome.json»», più una notifica.
- Errore: la causa sotto il campo e nella finestra di errore; il pannello resta aperto.

**Stato coerente.** Il salvataggio parte da una copia della simulazione presa sul thread del gioco tra due frame, il
punto sicuro di 4.1. Il thread di scrittura legge solo quella copia e non tocca mai `GameState`.

## G. Caricamento

- Scegliere non carica: il log delle esecuzioni lo prova (sezione K).
- «Carica» è attivo solo per i file caricabili. A partita in corso, la domanda prima; poi `request_load`: lettura,
  migrazione e verifica sul thread di caricamento, installazione con `finish_load` → `complete_load`.
- Le migrazioni sono quelle di 4.2. Il log tecnico scrive, per esempio: «AETERNUM: caricato Prova di formato 26.json:
  formato 26 -> 36: 10 passi in memoria, 0 ms; file non modificato».
- Un errore apre la finestra con la causa e la frase «La partita in corso non è stata toccata». Data e stato della
  partita non cambiano (`expect-date same` nello script).
- Dopo un caricamento riuscito il gioco prosegue: nello script il calendario avanza dopo il caricamento
  (`expect-date advanced`).

## H. Eliminazione

`game::delete_save(cartella, file, errore)` elimina solo se tutte queste condizioni valgono:
1. il file esiste ancora;
2. **non** è un collegamento simbolico (`symlink_status`);
3. non è una directory;
4. è un file regolare con estensione `.json`;
5. la cartella che lo contiene, risolta con `canonical` (collegamenti, `..`, maiuscole dell'unità), è **la stessa**
   cartella dei salvataggi, anch'essa risolta.

Così non si eliminano file esterni, sottocartelle, percorsi con `..`, cartelle, collegamenti, `.bak`, `.tmp` o
anteprime. Insieme al file non si elimina nient'altro: la sua copia `.bak` e l'anteprima restano, e la domanda lo dice.

Errori, sempre con il file lasciato com'era:
- «non esiste più»;
- «non è nella cartella dei salvataggi»;
- «è una cartella»;
- «è un collegamento»;
- «non è un file di salvataggio»;
- «impossibile eliminare … (motivo del sistema): il file è rimasto com'era».

Dopo un'eliminazione riuscita:
- l'elenco si aggiorna;
- la riga sparisce e la scelta passa alla prima riga;
- compare la riga «Eliminato «file»» e una notifica.

Dopo un errore la riga resta e la finestra spiega il motivo.

Esclusi, come chiede la consegna: pulizia automatica di temporanei, backup o file di recupero; gestione dei backup
degli autosalvataggi (4.4).

## I. Sicurezza e integrità

- Nessun percorso digitato raggiunge il disco senza passare da `check_save_name`, e `save_path` produce sempre un file
  direttamente nella cartella (verificato nei test per ogni nome ammesso).
- L'eliminazione è protetta dal confronto dei percorsi canonici e dai controlli di tipo (sezione H).
  - Resta una finestra di tempo, minima, fra il controllo e la rimozione: se il file venisse sostituito in
    quell'istante da un collegamento, `remove` eliminerebbe il collegamento, non il suo bersaglio.
  - I collegamenti fisici (hard link) non sono distinguibili da un file normale: eliminarne uno toglie solo quel nome.
- Lettura dell'elenco: il file non viene mai aperto in scrittura e non si leggono byte oltre il limite di 4.1.
- Concorrenza:
  - mai due operazioni insieme (`pending_`);
  - nessuna eliminazione durante la scrittura di un salvataggio;
  - la serializzazione lavora su una copia immutabile, mai su `GameState`;
  - non è stata introdotta nessuna nuova esecuzione asincrona.
- I file personali non sono stati toccati: test, script e benchmark usano solo directory temporanee (`--saves DIR`,
  `test::temp_dir`).

## J. Test

**Nuovi.** `tests/test_save_management.cpp`, 11 test più un benchmark disattivato senza variabile d'ambiente:

| Test | Copre |
|---|---|
| `TheCatalogOfAnEmptyOrMissingFolderIsEmpty` | cartella vuota o assente |
| `TheCatalogListsEverySaveWithWhatItSaysAndTouchesNothing` | più salvataggi; nomi con spazi e Unicode; formati 35 e 34; formato futuro; scenario mancante; troncato; non un salvataggio; `.tmp`, `.bak`, anteprima, `.txt` e directory `*.json` ignorati; metadati mancanti mai inventati (formato 0, nessuna nazione o data); nessun file cambiato dalla lettura |
| `AFileOverTheLimitIsNeverReadWholeForTheList` | file oltre 1 GiB rifiutato in meno di un secondo, formato «Non disponibile» |
| `TheOrdersOfTheListAndTheValuesAFileDoesNotHave` | i quattro ordini richiesti, valori mancanti in fondo, file danneggiati sempre ultimi, accenti, dimensioni in parole |
| `NamesAreCheckedBeforeAFileIsMadeAndNeverLeaveTheFolder` | 22 nomi rifiutati (vuoto, spazi, traversal, assoluti, riservati, caratteri vietati, punti, nomi di sistema); limite di 60; nomi validi con spazi e alfabeti diversi, sempre nella cartella |
| `ANewSaveAppearsInTheCatalogAndACollisionIsFoundWhateverTheCase` | nuovo salvataggio nel catalogo, un secondo nome crea un secondo file, collisione con maiuscole diverse |
| `AFailedWriteLeavesTheFolderAsItWas` | fallimento di scrittura: nessun file, nessun temporaneo |
| `OverwritingReplacesOnlyAfterAGoodWriteAndKeepsThePreviousAsBak` | annullamento (il file non cambia), tre guasti con il precedente integro e caricabile, sovrascrittura riuscita con `.bak` |
| `WhatTheCatalogCallsLoadableIsWhatLoadsAndAFailureChangesNothing` | per ogni file: «caricabile» nel catalogo equivale a `load_save` riuscito; formato attuale, storico e migrabile; formato futuro e corrotto rifiutati; migrazione fallita (rifiutata da catalogo e caricamento, poi il file si riapre); file mai scritto; checksum della partita attiva invariato |
| `DeletingRemovesOnlyTheChosenSaveInsideTheFolder` | eliminazione riuscita (`.bak` e anteprima restano), nome Unicode, file non più esistente, file esterno, traversal, sottocartella, directory, `.bak` e anteprima rifiutati; collegamento simbolico se l'account può crearlo |
| `ASaveTheSystemWillNotDeleteStaysAndSaysWhy` | permessi insufficienti: errore in parole, file intatto |

Il caso del collegamento simbolico **non è stato eseguito su questa macchina**. Windows ha risposto «Il privilegio
richiesto non appartiene al client», e il test lo stampa invece di fallire. Il codice che lo rifiuta
(`is_symlink`) è quindi verificato solo per lettura.

**Integrazione sul gioco reale.** Script dell'editor sul build CI, finestra nascosta, cartella temporanea per ogni
esecuzione: `artifacts/phase-4.3/scripts/s43_views.txt`, `s43_empty.txt`, `run43.sh`; log in `artifacts/phase-4.3/logs/`.

Esito a 1920×1080 al 100% e a 1280×720 al 150%: **0 fallimenti** su entrambi gli script. Verificato:
- la scelta di una riga non carica: `expect-shell menu > carica` dopo ogni clic, e in tutto il log «load requested»
  compare solo due volte, dopo la conferma e dopo F9;
- il caricamento avviene solo dopo la conferma; «Annulla» non carica e lascia invariata la data;
- Esc sulla domanda di eliminazione la chiude senza eliminare: `saves` conta ancora 5 file;
- dopo «Elimina» i file scendono da 5 a 4 e sparisce solo quello scelto;
- il catalogo si aggiorna dopo ogni salvataggio: 4, poi 5, poi 6 con «Nuovo salvataggio»;
- la sovrascrittura chiede conferma e «Annulla» non scrive nulla;
- un caricamento fallito lascia la partita com'era (`expect-date same`);
- dopo un caricamento riuscito il gioco prosegue (`expect-date advanced`).

**Suite complete** (dopo l'ultima modifica, in sequenza):

| Build pulita | Test | Superati | Falliti | Saltati | Disattivati |
|---|---:|---:|---:|---:|---:|
| CI | 1735 | 1722 | 0 | 13 | 0 |
| Release | 1735 | 1722 | 0 | 13 | 0 |

I 13 test saltati sono gli stessi nelle due build, e partono tutti solo con una variabile d'ambiente:
- 11 benchmark:
  - `SaveManagementBench` (4.3, eseguito a parte, sezione L);
  - `SaveCompatibilityBench` (4.2);
  - `SaveFoundationBench` (4.1);
  - gli 8 `bench_*` delle fasi ED-3.x: cronaca, diplomazia, araldica, ribellioni (2), formazione degli Stati, strategia,
    territorio;
- la sonda diagnostica di continuità (`AETERNUM_CONTINUITY_PROBE`);
- il file GRIB esterno dell'ambiente (`AETERNUM_GRIB_SAMPLE`).

Nessun test disattivato. Rispetto a 4.2 (1723) ci sono 12 test in più: gli 11 di 4.3 più il loro benchmark.

Avvisi di compilazione: 7 per build, tutti di terze parti (SDL, googletest), nessuno nel codice del progetto. Log in
`artifacts/phase-4.3/logs/p43_{ci,rel}_{build,suite}.log`; orari in `final_times.txt`.

## K. Verifiche visive

Screenshot reali del gioco in `artifacts/phase-4.3/screens/`, a due misure (`1920x1080_100_*`, `1280x720_150_*`).
Sono stati **aperti e guardati** quelli elencati qui sotto. Le correzioni nate da queste verifiche sono nella sezione D
e qui.

| Condizione della consegna | File aperti |
|---|---|
| 1. Pannello Salva partita | `1280x720_150_01_save_panel`; `1920x1080_100_01_save_panel` (prima esecuzione, ripresa durante la dissolvenza; vedi sotto) |
| 2. Pannello Carica partita | `1920x1080_100_02_load_menu`, `1280x720_150_02_load_menu` |
| 3. Elenco con più salvataggi | `1920x1080_100_03_load_list` (6 file, ultima esecuzione) |
| 4. Nessun salvataggio | `1280x720_150_04_empty` (prima e dopo la correzione della trasparenza) |
| 5. Salvataggio selezionato | `1920x1080_100_09_older_format_selected`, `1920x1080_100_11_invalid_selected`, `1280x720_150_11_invalid_selected` |
| 6. Conferma sovrascrittura | `1920x1080_100_06_overwrite_confirm` |
| 7. Conferma eliminazione | `1920x1080_100_07_delete_confirm`, `1920x1080_100_07b_deleted` |
| 8. Errore di caricamento | `1920x1080_100_08_load_error` |
| 9. Avviso per un formato precedente | `1920x1080_100_09_older_format_selected` |
| 10. Salvataggio in corso | `1920x1080_100_10_saving`; poi `1280x720_150_10b_saved` (esito) |
| Altro | `1280x720_150_06b_load_confirm`, `1920x1080_100_06c_load_confirm_menu`, `1280x720_150_05b_new_save_name` |

Gli screenshot rimasti (per esempio `05_selected`) sono stati prodotti ma non aperti uno per uno.

Problemi trovati e corretti guardando le schermate:
1. Elenco e scheda si toccavano: il token `space.5` non esiste nel tema (che ha 1, 2, 3, 4, 6 e 8) e valeva 0. Ora
   `space.6`. La pagina Scenari usa lo stesso token inesistente in due punti: difetto precedente, non toccato, segnalato
   nella sezione M.
2. Lo screenshot del pannello era scattato durante la dissolvenza d'ingresso e appariva scuro: ogni scatto ora attende
   300 ms, tranne quello del «Salvataggio in corso», che deve cogliere l'operazione.
3. A 1280×720 la colonna del menu traspariva sotto la pagina: fondo opaco.
4. «Eliminato «file»» restava visibile anche su un'altra pagina, dopo un caricamento: ora si cancella all'apertura
   della pagina e a ogni caricamento.
5. Uno scenario mancante appariva come «Formato non supportato»: ora «Scenario non disponibile».
6. La data iniziale di un file non caricabile risultava «Non disponibile» anche quando il file la contiene: ora viene
   letta.

Controllato, senza problemi:
- nessun testo sovrapposto;
- i testi lunghi (percorso della cartella, problemi) sono troncati con «…» e il percorso completo è nel suggerimento;
- la gerarchia: titolo IM FELL oro, stato colorato, etichette secondarie, valori primari;
- il contrasto dei token è quello già verificato in 2.14;
- la riga scelta ha fondo `surface.secondary` e un filetto oro.

## L. Performance

`AETERNUM_P43_BENCH`, build Release, 5 esecuzioni per misura, tempi in millisecondi (mediana, minimo–massimo).

| File | Dimensione | Lettura per l'elenco (`read_save_info`) | Salvataggio (`write_save`, sovrascrittura) | Caricamento (`load_save`) | Eliminazione |
|---|---:|---:|---:|---:|---:|
| Mondo 1444 appena iniziato | 0,6 MB | 10,9 (10,7–11,1) | 28,1 (27,7–29,4) | 27,2 (26,8–28,7) | 0,4 (0,4–0,4) |
| Mondo 1444, 45 giorni con tutto il motore | 18,3 MB | 642,6 (388,7–665,1) | 1110,6 (963,3–1159,3) | 954,9 (940,9–977,2) | 9,2 (1,8–10,7) |
| Fixture formato 26 (demo), migrata | 0,4 MB | 10,0 (9,6–12,0) | — | 18,4 (17,5–19,3) | — |

- Il caricamento qui è solo `load_save`, senza `complete_load` (misurato in 4.2).
- Risultati grezzi in `artifacts/phase-4.3/bench_p43.json`, log in `logs/p43_bench.log`.
- Il file grande pesa 18,3 MB, contro i 10,6 MB del benchmark di 4.2. La differenza non è stata indagata, quindi le due
  misure non vanno confrontate fra loro.

Nel gioco reale, dallo script: snapshot di 1 ms sul thread del gioco, scrittura e verifica in 50–231 ms su un altro thread, caricamento della fixture in 19 ms più 36 ms di installazione.

Nel gioco:
- il salvataggio e il caricamento lunghi stanno su un altro thread, con la finestra «in corso»;
- la lettura per l'elenco avviene sul thread del gioco all'apertura della pagina, una volta per file per sessione
  (cache);
- l'eliminazione è istantanea.

## M. Problemi residui

1. **Lettura dell'elenco.** Ogni file valido viene letto per intero la prima volta, perché l'integrità riguarda tutto il
   contenuto, e la lettura avviene sul thread del gioco. Con molti file grandi la prima apertura della pagina si ferma
   per la somma dei tempi della sezione L. Rimedio consigliato: in 4.4 o più avanti, leggere solo il blocco `meta` (il
   JSON lo scrive prima di `state`) e rimandare la verifica completa al caricamento, oppure leggere su un thread a
   parte.
2. **Collegamenti simbolici**: il rifiuto non è stato eseguito su questo account (sezione J). Restano anche la finestra
   di tempo fra controllo e rimozione e gli hard link (sezione I).
3. **Avvisi solo dal registro.** «Compatibile con avvisi» nasce dai passi `may_warn`. Un file di formato 36 il cui
   scenario è cambiato da allora riceve gli avvisi solo al caricamento: il catalogo non confronta lo SHA-256 dello
   scenario.
4. **Prova manuale del proprietario**: rinviata al collaudo di fine macrofase, come stabilito.
5. **Script delle fasi 2.13 e 2.14.** Il loro passo «clic su una riga carica» ora richiede anche `ui click load.do`.
   Sono artefatti storici, non fanno parte della suite e non sono stati aggiornati.
6. **Token `space.5`** inesistente usato dalla pagina Scenari, difetto precedente: vale 0 e toglie due spaziature.
7. **POSIX**: i permessi di eliminazione sono provati solo su Windows (file in sola lettura). Il ramo POSIX (cartella
   senza permesso di scrittura) è compilato e mai eseguito qui.

## N. Tempo effettivo

Misurato dagli orari dei comandi e dei log di questa sessione (10 dicembre 2026), senza sospensioni del computer:

| Attività | Da | A | Durata |
|---|---|---|---|
| Audit, progettazione, codice, test e script, verifiche visive | 11:33 | 11:59 | circa 26 min |
| Build CI pulita | 11:59:43 | 12:07:26 | 7 min 43 s |
| Suite CI (1735 test) | 12:07:26 | 12:28:45 | 21 min 19 s (gtest: 1278 s) |
| Build Release pulita | 12:28:45 | 12:35:15 | 6 min 30 s |
| Suite Release (1735 test) | 12:35:15 | 12:56:25 | 21 min 10 s (gtest: 1270 s) |
| Benchmark, rapporto e roadmap | 12:56 | 13:00 | circa 4 min |

Totale effettivo: circa 1 ora e 27 minuti (11:33–13:00), di cui 57 minuti di build e suite. La stima della consegna era di 6–10 ore: buona parte del lavoro (pagine, scrittura su un altro thread, conferme, validazione dei nomi) esisteva già da 2.13/2.14, e la fase l'ha completata invece di ricostruirla.

## O. Preparazione per le fasi successive

Pronto per 4.4 (autosalvataggi):
- il catalogo distingue già il tipo (`save_kind`: manuale, automatico, rapido) e lo stato di compatibilità;
- `autosave_file` e la rotazione su 3 slot esistono da 2.13;
- `delete_save` offre un'eliminazione sicura riusabile per la rotazione, se 4.4 la vorrà;
- la pagina Carica mostra già gli automatici e li filtra.

Richiede ulteriori interventi:
- la lettura leggera dei soli metadati (M.1), se 4.4 aumenta il numero di file;
- la gestione dei backup degli autosalvataggi e il recupero dopo un crash (fuori ambito qui);
- l'identità di campagna (4.8): `SaveInfo` ha scenario, seed, giocatore e data iniziale, ma non c'è un identificativo
  permanente e non ne è stato inventato uno.

Il formato resta 36. Nessuna migrazione aggiunta.
