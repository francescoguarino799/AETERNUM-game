# Fase 4.9B — Salvataggi concorrenti e chiusura sicura

Data: 16 dicembre 2026. Stato: **revisione del proprietario favorevole; ultima suite CI passata (sezione N).
Priorità 3 completata con riserve**, in attesa delle prove manuali del proprietario, rinviate alla fine della
macrofase.

Correzione mirata dopo la revisione della 4.9, su tre punti:

- A. F5 senza le garanzie dei salvataggi manuali;
- B. autosalvataggi di due sessioni sulla stessa cartella;
- C. chiusura della finestra senza domanda.

Nessuna modifica alla simulazione, al formato (resta 36), al renderer o alla UI nativa. Nessuna dipendenza nuova.
Nessun commit, push o cambio di branch. Tutte le prove usano cartelle temporanee; nessun salvataggio personale è stato
letto o scritto.

## A. Problemi originali e cause

| # | Problema | Causa |
|---|---|---|
| 1 | Il primo F5 di una sessione sostituiva `quicksave.json` senza controllo | il controllo si faceva solo se la sessione conosceva già il file (R-4.9-2) |
| 2 | Fra il controllo e la scrittura restava una finestra di alcuni millisecondi | controllo e scrittura erano due passi separati, senza blocco fra processi (R-4.9-3) |
| 3 | L'impronta del file era data di modifica + dimensione | un file riscritto con la stessa dimensione nello stesso istante risultava «uguale» |
| 4 | Due sessioni potevano proseguire lo stesso flusso di autosave e sostituirsi a vicenda le copie | `continue_stream` adottava il flusso del file caricato senza sapere se un'altra sessione lo stava scrivendo (R-4.4-8) |
| 5 | Una seconda sessione leggeva il marker della prima come «sessione interrotta» e poteva offrire un recupero falso | un solo `session.marker` per cartella, senza proprietario |
| 6 | La X della finestra, Alt+F4 e la chiusura dal sistema uscivano subito, anche con modifiche non salvate | `SDL_EVENT_QUIT` impostava `running_ = false` direttamente (R-4.9-1) |
| 7 | Esci dal menu e Abbandona dalla pausa avvisavano del nome non salvato ma non offrivano «Salva» | domande separate, nate in fasi diverse |

## B. Soluzioni

Estensioni dei meccanismi esistenti (catalogo, scrittura in background, flussi della 4.4, domande `ui::confirm`).
Nessun secondo sistema di salvataggio o di sessione.

### B.1 Versione del file

`game::FileVersion` sostituisce l'impronta data + dimensione nei controlli di sovrascrittura:

- esiste / leggibile / dimensione / hash FNV-1a a 64 bit **dei byte del file**;
- letta prima di ogni caricamento e dopo ogni scrittura, conservata in `known_versions_`;
- un file cambiato con la stessa dimensione e la stessa data viene riconosciuto (test
  `SaveSafety49B.VersionSeesAChangeOfTheSameSizeAndDate`).

`file_stamp` (data + dimensione) resta solo per la cache dell'elenco, dove un errore costa una riga vecchia e non un
file perso (R-4.4-4, invariata).

### B.2 Protezione fra processi

`game::ProcessLock`:

- Windows: `CreateFileW` con condivisione 0 e `FILE_FLAG_DELETE_ON_CLOSE`; il sistema rilascia il blocco anche se il
  processo cade;
- POSIX: `flock` (scritto, non eseguito: R-4.9B-2).

`game::write_save_guarded` per salvataggi manuali e F5:

1. prende `<cartella>/.aeternum-write.lock` (attesa massima 10 s);
2. **sotto il blocco** rilegge la versione del file e la confronta con quella attesa;
3. se coincide scrive con la scrittura atomica della 4.1 (`.tmp` → verifica → `.bak` → sostituzione);
4. restituisce la nuova versione, che la sessione memorizza.

Se il blocco non si ottiene entro 10 s, niente viene scritto e il giocatore legge «la cartella dei salvataggi è
occupata da un'altra sessione del gioco (o non è scrivibile): niente è stato scritto». Quando la sicurezza non si
può garantire, la scrittura viene rifiutata.

### B.3 F5

`quick_save` chiede prima di scrivere se `quicksave.json` esiste e:

- la sessione non lo conosce (primo F5 sopra un file altrui o di una sessione precedente), oppure
- la versione è cambiata, oppure
- non si può leggere.

Domanda «Sostituire il salvataggio rapido?» con il contenuto del file (campagna, nazione, data di gioco, data del
salvataggio) e tre scelte:

- **Annulla**: il file resta com'era;
- **Salva con un nuovo nome**: apre la pagina Salva con un nome nuovo proposto; il quicksave non viene toccato;
- **Sovrascrivi comunque**: scrive solo se il file è ancora quello mostrato. Il controllo si ripete sotto il blocco al
  momento della scrittura, quindi un cambiamento avvenuto mentre la domanda era aperta non viene mai scavalcato.

Il file sostituito resta come `quicksave.json.bak`. F5 senza conflitti funziona come prima, senza domande.

### B.4 Autosalvataggi fra sessioni

- Ogni flusso ha un proprietario: `autosaves/auto-<flusso>.lock`, tenuto per tutta la sessione che lo scrive.
- Caricando un autosave, la sessione prosegue quel flusso solo se ne ottiene il blocco. Altrimenti apre un **flusso
  suo**, con lo stesso id campagna: «autosave: stream X is written by another session of the game: this one will
  start its own».
- Le copie dell'altra sessione non vengono mai sostituite né cancellate. La rotazione delle 3 copie agisce solo sul
  flusso posseduto.
- Nessuna ramificazione automatica: l'id campagna non cambia. I flussi abbandonati non vengono cancellati (R-4.4-7,
  invariata).
- Il marker di sessione ha un proprietario: `autosaves/session.lock`. Una seconda sessione aperta sulla stessa cartella
  non legge né scrive `session.marker`. Quindi non offre un recupero falso e non cancella quello della prima.
- La domanda di recupero non viene offerta per un flusso il cui blocco è tenuto da un'altra sessione viva.

Documentato in `docs/simulation.md` (sessioni concorrenti).

### B.5 Uscita

Una sola regola per tutte le uscite:

- X della finestra, Alt+F4 e chiusura dal sistema (`SDL_EVENT_QUIT`);
- Esci dal menu principale;
- Abbandona dalla pausa.

`unsaved_changes()` vale vero se la partita ha un giocatore e:

- la checksum dello stato è diversa da quella dell'ultimo salvataggio o caricamento, oppure
- il nome della campagna è stato cambiato e non salvato.

Senza modifiche si esce subito, come prima. Con modifiche si apre la domanda «Ci sono modifiche non salvate», che
dice cosa si perderebbe (giorni giocati, nome nuovo):

- **Salva**: scrive un nuovo salvataggio e chiude (o torna al menu) **solo se la scrittura riesce**. Se fallisce, la
  partita resta aperta e il messaggio spiega perché, chiudendo con «Il gioco non è stato chiuso: la partita è aperta
  com'era, niente è andato perso».
- **Esci senza salvare** / **Abbandona senza salvare**: scelta esplicita.
- **Annulla**: torna alla partita.

Un secondo evento di chiusura mentre la domanda è aperta viene ignorato. Il testo non promette protezione da
interruzioni di corrente.

Interfaccia: `ui::confirm` allarga la finestra oltre 600 px, entro lo schermo, quando tre risposte lunghe non ci
stanno. La prima prova a 1920 mostrava «Salva con un nuovo…» e «Sovrascrivi comun…» tagliati.

## C. Prove con due processi reali

`artifacts/phase-4.9B/scripts/run49b.sh`: processi veri del gioco (`aeternum.exe --hidden --editor-script`) su una
cartella temporanea, sincronizzati con file segnale (`touch` / `wait-for`). Eseguito con la build **Release** a
1920×1080, 1600×900, 1366×768 e 1280×720.

| Script | Ruolo |
|---|---|
| `b_setup` | scenario Italia 1492, Venezia, 40 giorni, F5, un giorno, F5 |
| `b_p1` + `b_p2` | **contemporanei** sullo stesso `quicksave.json` |
| `b_p3` + `b_p4` | **contemporanei** sullo stesso flusso di autosave |
| `b_verify` | quinto processo: riapre e carica **ogni** file lasciato dai quattro |

Punti del capitolato, tutti verificati dalle asserzioni degli script e dai log (citati dalla prova a 1920):

| # | Punto | Esito |
|---|---|---|
| 1 | Stesso salvataggio aperto da due sessioni | P1 e P2 caricano `quicksave.json` |
| 2 | P1 salva | P1 scrive il quicksave |
| 3 | P2 preme F5 | «quick save: quicksave.json was changed by another session: asked first, nothing written» |
| 4 | Conflitto rilevato | domanda aperta (`quick-conflict expect open`), screenshot `b_p2_conflict_question` |
| 5 | File di P1 intatto | P2 sceglie Annulla: «cancelled, quicksave.json left as it was»; `file … same` |
| 6 | Nessuna sovrascrittura senza nuova autorizzazione | il file resta finché P2 non conferma |
| 7 | Modifica durante la domanda | P2 riapre la domanda; P1 riscrive mentre è aperta; P2 conferma «Sovrascrivi comunque»: **rifiutato**, «è stato cambiato da un'altra sessione … non è stato sovrascritto»; il file di P1 resta. Screenshot `b_p2_conflict_refused`. Al tentativo seguente P2 conferma e scrive (controllo ripetuto, versione aggiornata) |
| 7b | Il primo F5 di P1 dopo la scrittura di P2 | domanda; P1 sceglie «Salva con un nuovo nome»: pagina Salva, quicksave intatto, nuovo file `Repubblica di Venezia 1492-02-19.json` |
| 8 | Autosave delle due sessioni | P3: «stream 19f6edfd continued (held by this session)»; P4: «stream 19f6edfd is written by another session of the game: this one will start its own», poi un flusso nuovo; P4 non riceve la domanda di recupero |
| 9 | Nessun file corrotto | `b_verify` carica ogni file della cartella: tutti caricabili, 0 errori |
| 10 | Identità coerente | `campaign expect-file … same` su tutti i file: stesso id campagna; nessuna ramificazione |
| 11 | Riapertura | `b_verify` carica i file di entrambe le sessioni (quicksave, salvataggi manuali, autosave dei due flussi) |

Test automatici del livello `game` (nuovi, `tests/test_save_safety_p49b.cpp`):

- `SaveSafety49B.VersionSeesAChangeOfTheSameSizeAndDate`;
- `SaveSafety49B.LockHasOneHolderAndIsReleased`: un solo detentore, rilascio alla distruzione, attesa limitata;
- `SaveSafety49B.GuardedWriteChecksUnderTheLock`: versione attesa diversa → niente scritto, file precedente intatto;
  blocco tenuto da altri → niente scritto.

Il percorso E2E 8 della 4.9 (`Integration49.Path8…`) è passato a `FileVersion`.

## D. Prove d'uscita con eventi reali di SDL3

Un processo per script, ognuno nella sua cartella temporanea. La chiusura arriva dal sistema, non da una chiamata
interna. Il comando di script `os-close` invia messaggi Windows alla finestra del gioco e lascia che SDL3 li
traduca:

- `x`: `WM_SYSCOMMAND SC_CLOSE`, come il clic sulla X;
- `altf4`: Alt giù, F4 giù, F4 su, Alt su (`WM_SYSKEYDOWN`/`WM_SYSKEYUP`). SDL3 riconosce Alt+F4 solo se ha visto Alt
  premuto; inviare F4 da solo non basta.

Il comando fallisce se non arriva un `SDL_EVENT_QUIT`. Dopo l'uscita lo script scrive `still_running`: il runner
controlla che quel file **non** esista, cioè che il processo sia davvero finito.

| Script | Caso | Esito (4 risoluzioni, Release) |
|---|---|---|
| `c_x_clean` | X senza modifiche | esce subito, nessuna domanda |
| `c_x_changes` | X con giorni giocati e nome nuovo | domanda con entrambe le modifiche; **Annulla** → resta; X di nuovo → **Salva** con scrittura fallita (`write-fault denied`) → resta aperto, messaggio; X di nuovo → **Salva** riuscito → esce |
| `c_altf4_clean` | Alt+F4 senza modifiche | esce subito |
| `c_altf4_changes` | Alt+F4 con modifiche | domanda; **Esci senza salvare** → esce |
| `c_menu_changes` | Esci dal menu con partita modificata | domanda; Annulla; poi Salva → salvato, esce |
| `c_abandon_changes` | Abbandona dalla pausa | domanda «Abbandona senza salvare»; Salva → salvato, torna al menu |

Tutti i casi chiesti dal capitolato sono coperti:

- X senza e con modifiche;
- Alt+F4 senza e con modifiche;
- menu con modifiche e abbandono con modifiche;
- Annulla, salvataggio riuscito prima dell'uscita e salvataggio fallito prima dell'uscita.

## E. Risultati CI e Release

Sequenza rigorosamente in serie (`artifacts/phase-4.9B/scripts/final49b.sh`, tempi in `logs/final_times.txt`):

| Passo | Risultato |
|---|---|
| Build CI pulita (`--clean-first`, `-Werror`) | exit 0 |
| Suite CI completa | **1951 test: 1932 passati, 19 saltati, 0 falliti, 0 disabilitati** |
| Build Release pulita | exit 0 |
| Suite Release completa | **1951 test: 1932 passati, 19 saltati, 0 falliti, 0 disabilitati** |
| E2E 4.9 (`Integration49.*`), Release | 8 passati, 0 falliti (il benchmark è escluso dal filtro) |
| Compatibilità (`SaveCompatibility.*`, `Campaign48.P48_2*`, `P48_30*`), Release | 17 passati, 0 falliti |
| Salvataggi (`SaveSafety49B.*`, `SaveCatalog*`, `Autosave*`, `SaveManagement*`), Release | 64 passati, 0 falliti |

I 19 saltati **non sono contati come passati**. Sono 17 benchmark e 2 diagnostici che partono solo con una variabile
d'ambiente o un file esterno:

- benchmark: `Integration49.Benchmark`, `Campaign48.Benchmark`, `Selection47.Benchmark`, `Catalog46.Benchmark`,
  `Scenario45.Benchmark`, `Autosave44.Benchmark`, `SaveManagementBench.OperationsOfThePanelBySize`,
  `SaveCompatibilityBench.LoadsByFormat`, `SaveFoundationBench.StepsOfASaveAndALoad`,
  `RebellionBalanceBench.Calibration`, `BenchStrategy38.MemoryDecisionsSaveAndLoad`,
  `ChronicleBench37.CampaignsStressAndMeasures`, `DiplomacyBench.CostsCampaignsAndCrises`,
  `TerritoryBench.CostsAndCampaigns`, `HeraldryBench.CostsAndCampaigns`, `StateFormationBench.LongRunsAndCosts`,
  `RebellionBench.CostsAndBalance`;
- diagnostici: `Continuity37B.ProbeFirstDivergenceAfterLoading`, `Grib.ReadsARealEra5FileWhenOneIsGiven`.

1951 = 1948 della 4.9 + 3 test nuovi.

**Ultima modifica dopo la sequenza.** Lo screenshot `b_p2_conflict_refused` mostrava ancora nella pausa la nota
«Salvataggio rapido in attesa di una scelta…» dopo la scelta. Quella nota esiste solo per il comando di script
`pause-menu quicksave`; nel gioco F5 mostra una notifica. Correzione di una riga: la nota si cancella alla chiusura
della domanda. Dopo la correzione (`scripts/post_fix49b.sh`, in serie, build incrementali che ricompilano solo
`menu_ui.cpp`):

- build CI: exit 0;
- sottoinsieme CI (UI, salvataggi, `Integration49.*`, `Campaign48.*`): 181 passati, 4 benchmark saltati, 0 falliti;
- build Release: exit 0;
- suite Release completa: **1951 test, 1932 passati, 19 saltati (gli stessi), 0 falliti**;
- partite 4.9B a 1366×768 Release: 13 processi, 0 fallimenti. Lo screenshot `b_p2_conflict_refused` rifatto e
  riaperto non mostra più la nota.

La suite CI **completa** e la build CI pulita sono state eseguite prima di questa riga; dopo, in CI, solo il
sottoinsieme.

## F. Partite reali (Release)

| Insieme | Processi | Fallimenti di script |
|---|---|---|
| 4.9B (B + C), 4 risoluzioni | 13 × 4 = 52 | 0 |
| 4.9 regressione (script A–E della 4.9, adattati alle nuove domande), 1920×1080 | 5 | 0 |

`s49_b_resume` termina con codice 3 per scelta: il suo ultimo comando è `crash` (`std::_Exit`), che prepara la prova
di recupero di `s49_c_recover`. Era così anche nella 4.9.

Adattamenti degli script della 4.9, dovuti al comportamento nuovo e non a un errore:

- `s49_a_new`: l'uscita con modifiche ora apre la domanda; lo script la fotografa e annulla;
- `s49_e_other`: il primo F5 sopra il quicksave di D ora chiede; lo script conferma «Sovrascrivi comunque»;
- `s49_d_conflict`: l'F5 finale ora chiede; lo script annulla e controlla che il file sia invariato.

Nessun processo del gioco è rimasto aperto (`tasklist` vuoto alla fine).

## G. Screenshot ispezionati

Convertiti in PNG e aperti uno per uno (`artifacts/phase-4.9B/screens`, 9 per risoluzione):

- `b_p2_conflict_question` (1920, 1280): domanda F5 con il contenuto del file; tre pulsanti interi dopo la
  correzione di `ui::confirm`;
- `b_p2_conflict_refused` (1366): «Salvataggio rapido non riuscito … non è stato sovrascritto»;
- `b_p1_conflict_question`, `b_p1_save_new_name` (1280): pagina Salva con nome nuovo proposto, quicksave elencato e
  intatto;
- `c_exit_question_x` (1280): giorni giocati e nome nuovo «Venezia di prova 49B» nominati;
- `c_exit_question_altf4` (1920), `c_exit_question_menu` (1600), `c_exit_question_abandon` (1280): stesse tre scelte,
  testo adattato («chiude il gioco» / «torna al menu principale»);
- `c_exit_save_failed` (1366): «Salvataggio non riuscito … Il gioco non è stato chiuso: la partita è aperta com'era,
  niente è andato perso».

Nessun testo tagliato o sovrapposto alle 4 risoluzioni.

## H. Checksum e determinismo

`aeternum_sim` Release, seme 1444, identiche alla 4.7/4.8/4.9:

| Scenario | Giorno 0 | Giorno 1 | Giorno 30 | Giorno 365 |
|---|---|---|---|---|
| world_1444 | d5b24f7e4a9fe56a | 9a530d9265590f75 | efdfc5e8af20cb39 | d78e97f8dc4c033c |
| demo_1444 | 4b31d1f10b5b4d7d | 699544a1ba8590e3 | 4a4d79aeb7a23a9d | eef664286291dbe4 |
| italia_1492 | 79acadd5bfd9eee0 | e40065deeb7dbd06 | 13398fcf7801c628 | 5e9e95669dfbdfd0 |

Roundtrip al giorno 30 e confronto al giorno 60 con la corsa continua, tutti identici:

- italia_1492, seme 1492: 9ca5397ac95e1246 prima e dopo, fine 034e64b2c053c676;
- world_1444: efdfc5e8af20cb39 prima e dopo, fine a6e1b423269dbe62;
- demo_1444: 4a4d79aeb7a23a9d prima e dopo, fine 0bef8ef4c14915ee.

La simulazione non è stata toccata.

## I. File modificati

Sorgenti:

- `src/game/save_catalog.hpp/.cpp`: `FileVersion`, `file_version`, `ProcessLock`, `write_save_guarded`,
  `save_unchanged` sulla versione;
- `src/game/autosave.hpp`: `SaveWriteResult::version`, `checksum`;
- `src/app/application.hpp/.cpp`: versioni conosciute, checksum di riferimento, blocchi di flusso e di sessione,
  `SDL_EVENT_QUIT` → domanda;
- `src/app/save_ui.cpp`: scrittura protetta, versione al caricamento, salvataggio prima dell'uscita;
- `src/app/menu_ui.cpp`: F5 con domanda, domanda d'uscita unica, `unsaved_changes`, `ask_exit`, `leave`;
- `src/app/editor_mode.cpp`: comandi di script `os-close`, `exit-question`, `quick-conflict`, `unsaved`,
  `autosave-stream`;
- `src/ui/components.cpp`: larghezza di `confirm` con tre risposte lunghe.

Test:

- `tests/test_save_safety_p49b.cpp` (nuovo);
- `tests/CMakeLists.txt`;
- `tests/test_integration_p49.cpp`.

Documenti:

- `docs/simulation.md`;
- `ROADMAP.md`;
- `docs/reports/PHASE_4_9_INTEGRATION_FINALIZATION_REPORT.md` (riserve aggiornate, nessuna riga cancellata);
- questo rapporto.

Artefatti: `artifacts/phase-4.9B/` (script, log, screenshot); script 4.9 adattati in `artifacts/phase-4.9/scripts/`.

## L. Riserve rimanenti

Aggiornate nel registro della 4.9 (sezione P), senza cancellare righe:

- **Risolte:** R-4.9-1 (X della finestra), R-4.9-2 (primo F5), R-4.9-3 (finestra fra controllo e scrittura);
- **Aggiornate:** R-4.4-8 (più istanze: resta parziale per R-4.9B-3), R-4.8-1 (nome non salvato: la perdita
  silenziosa è chiusa), R-4.8-4 (invariata nello stato, estesa a F5 e autosave).

Nuove:

| ID | Descrizione | Gravità | Stato | Motivazione |
|---|---|---|---|---|
| R-4.9B-1 | Il blocco vale fra sessioni del gioco. Un altro programma che modifica il file proprio fra il controllo e la scrittura non viene fermato | bassa | Accettata | bloccare il file stesso impedirebbe la sostituzione atomica; il controllo della versione resta |
| R-4.9B-2 | `flock` POSIX scritto ma mai eseguito | media | Ancora aperta | nessuna build Linux (come R-4.1-1) |
| R-4.9B-3 | La seconda sessione sulla stessa cartella non tiene il marker: se cade, nessuna domanda di recupero; i suoi autosave restano nell'elenco e caricabili | bassa | Accettata | dividere il marker per sessione è un secondo sistema di sessione, escluso dal capitolato |
| R-4.9B-4 | Alt+F4 provato con messaggi inviati alla finestra, non con una tastiera fisica | bassa | Accettata | il percorso dentro SDL3 è lo stesso; la prova manuale del proprietario lo conferma (R-4.3-4) |
| R-4.9B-5 | Il primo F5 di una nuova sessione sopra un quicksave più vecchio chiede sempre | bassa | Accettata | è il prezzo di non sovrascrivere mai un file sconosciuto |
| R-4.9B-6 | Con un'altra sessione che scrive, l'attesa del blocco arriva a 10 s, poi rifiuto | bassa | Accettata | una scrittura dura decine di ms; 10 s copre dischi lenti |
| R-4.9B-7 | Uscita dal menu principale con una partita aperta raggiunta negli script solo con il comando `scene menu` | bassa | Accettata | il gioco non ha un pulsante che porti al menu lasciando la partita aperta; il caso esiste per robustezza |

Restano aperte dalle fasi precedenti (registro 4.9): POSIX e interruzione di corrente (R-4.1-1, R-4.1-7), fixture
sintetiche (R-4.2-1), collegamenti simbolici (R-4.3-2) e prova manuale del proprietario (R-4.3-4). Nessuna protezione
contro l'interruzione di corrente viene promessa.

## M. Stato

Al momento della consegna la fase 4.9B attendeva la revisione del proprietario. La revisione è stata **favorevole**
(16 dicembre 2026); dopo, nessuna modifica al codice. Stato finale nella sezione O.

## N. Ultima suite CI sul codice definitivo

Eseguita dopo la revisione, senza modifiche ai sorgenti. Log: `artifacts/phase-4.9B/logs/last_ci_build.log`,
`last_ci_suite.log`, `last_ci_times.txt`.

**Corrispondenza fra build e sorgenti:**

- sorgente modificato più di recente in `src`, `tests` e `data`: `src/app/menu_ui.cpp`, 16/12/2026 12:23:10;
- build CI **pulita** (`cmake --build build/ci --clean-first`, 902 passi, `-Werror`), iniziata alle 13:04:19 e
  finita alle 13:11:03 con exit 0;
- `aeternum_tests.exe` alle 13:11:01 e `aeternum.exe` alle 13:10:43: entrambi ricompilati da zero dopo l'ultima
  modifica dei sorgenti.

**Risultati della suite completa** (`aeternum_tests.exe`, 25 min 35 s):

| Voce | Numero |
|---|---|
| Test eseguiti | 1951 (258 gruppi) |
| Superati | **1932** |
| Falliti | **0** |
| Saltati | **19** (non contati come superati) |
| Disattivati (`DISABLED_`) | **0** |

**Saltati e motivazione**, cioè il messaggio di `GTEST_SKIP`: partono solo con una variabile d'ambiente.

- 17 benchmark, che misurano tempi e scrivono un file JSON:

  | Test | Variabile |
  |---|---|
  | `Integration49.Benchmark` | `AETERNUM_P49_BENCH` |
  | `Campaign48.Benchmark` | `AETERNUM_P48_BENCH` |
  | `Selection47.Benchmark` | `AETERNUM_P47_BENCH` |
  | `Catalog46.Benchmark` | `AETERNUM_P46_BENCH` |
  | `Scenario45.Benchmark` | `AETERNUM_P45_BENCH` |
  | `Autosave44.Benchmark` | `AETERNUM_P44_BENCH` |
  | `SaveManagementBench.OperationsOfThePanelBySize` | `AETERNUM_P43_BENCH` |
  | `SaveCompatibilityBench.LoadsByFormat` | `AETERNUM_P42_BENCH` |
  | `SaveFoundationBench.StepsOfASaveAndALoad` | `AETERNUM_P41_BENCH` |
  | `BenchStrategy38.MemoryDecisionsSaveAndLoad` | `AETERNUM_ED38_BENCH` |
  | `ChronicleBench37.CampaignsStressAndMeasures` | `AETERNUM_ED37_BENCH` |
  | `DiplomacyBench.CostsCampaignsAndCrises` | `AETERNUM_ED36_BENCH` |
  | `TerritoryBench.CostsAndCampaigns` | `AETERNUM_ED35_BENCH` |
  | `HeraldryBench.CostsAndCampaigns` | `AETERNUM_ED34_BENCH` |
  | `StateFormationBench.LongRunsAndCosts` | `AETERNUM_ED33_BENCH` |
  | `RebellionBalanceBench.Calibration` | `AETERNUM_ED32B_BENCH` |
  | `RebellionBench.CostsAndBalance` | `AETERNUM_ED32_BENCH` |

- 2 diagnostici:
  - `Continuity37B.ProbeFirstDivergenceAfterLoading`: parte con `AETERNUM_CONTINUITY_PROBE=1`;
  - `Grib.ReadsARealEra5FileWhenOneIsGiven`: serve un file ERA5 reale (`AETERNUM_GRIB_SAMPLE`).

**Avvisi:**

- nel codice del progetto (`src`, `tests`): **0** (la build CI usa `-Werror`);
- nella libreria esterna SDL3 (`build/ci/_deps/sdl3-src`): 10 righe di avviso, tutte `-Wunused-but-set-global` in
  `SDL_events.c` e `SDL_render_vulkan.c`. È codice di terzi, non modificato e presente anche nelle fasi precedenti;
- nell'output della suite: nessun avviso. Le sole righe che contengono «warning» sono nomi di test.

Nessun processo del gioco è rimasto aperto.

## O. Stato finale

- Revisione della 4.9B: **favorevole**.
- Ultima suite CI sul codice definitivo: **passata**, 0 falliti.
- **Priorità 3: completata con riserve**, in attesa delle prove manuali del proprietario (R-4.3-4), rinviate alla fine
  della macrofase.
- Le riserve aperte sono nel registro della 4.9 (sezione P) e nella sezione L di questo rapporto. Nessuna può far
  perdere in silenzio un salvataggio esistente.
- La Priorità 4 non è iniziata.
