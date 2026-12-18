# ED-3.7B — Stabilizzazione della memoria storica e continuità della campagna — rapporto

Data: 7 dicembre 2026. Manutenzione dopo ED-3.7 (approvata con riserve). Stato proposto: **completata con riserve**,
in attesa di revisione. ED-3.8 non iniziata.

Ordine seguito: prima la diagnosi, poi la correzione, infine la verifica. Ogni numero qui sotto viene da una prova
eseguita in questa sessione; ciò che non è stato eseguito è detto come tale.

## A. Audit

Punto di partenza (ED-3.7): una partita salvata, caricata e continuata divergeva dalla stessa partita mai salvata,
anche con la cronologia spenta (test `DISABLED_KnownIssueAGameContinuedAfterLoadingDriftsAlsoWithoutTheChronicle`).

Percorsi di caricamento confrontati: applicazione (`Application::finish_load`), simulatore (`--roundtrip-at`), test.
Tutti fanno `load_save`, poi `install_core_rules`, poi l'installazione dei sistemi; nessuno richiama
`schedule_documented_events` (gli eventi programmati sono nel salvataggio). Il percorso dei test è quindi quello del
gioco, e il simulatore da solo riproduce la deriva (seme 1444, 260 giorni: `1dbffbe104ada5c3` continua,
`985ba315692932c2` con salvataggio e caricamento al giorno 200).

Strumento: `Continuity37B.ProbeFirstDivergenceAfterLoading` (`tests/test_continuity.cpp`, attivo solo con
`AETERNUM_CONTINUITY_PROBE=1`). Fa avanzare in parallelo la partita A (mai salvata) e la partita B (salvata e
caricata) e ogni giorno confronta checksum e **stato salvato completo** (il JSON di `save_text` senza `meta`, con
`json::diff`); alla prima differenza scrive i due stati.

Risultato:
- subito dopo il caricamento (giorno 200, 1444-07-19): stesso checksum (`3f325a1af50624be`), **0 differenze**;
- prima divergenza: **il primo giorno dopo il caricamento** (1444-07-20), sistema militare, esercito 109 di VIJ, 4
  campi dell'ordine di marcia:

| Campo | A (mai salvata) | B (caricata) |
|---|---|---|
| `next` | `ind_telangana` | `ind_andhra_pradesh` |
| `days_marched` | 19 | 1 |
| `leg_progress` | 498 190 146 | 52 876 698 |
| `fatigue` | 55 828 | 55 610 |

Causa: il **percorso** dell'ordine (`ArmyOrder::path`) era considerato derivato e non era salvato. Dopo il
caricamento veniva ricalcolato con `find_path(..., s.today)`; dalla E4.1 il costo delle tratte dipende dal giorno
(stagioni), quindi il percorso ritrovato a luglio poteva essere diverso da quello scelto settimane prima. In A il
percorso resta quello scelto finché è percorribile; in B cambiava, e `apply_route` azzerava la tratta in corso. Da lì
la deriva si propaga (posizioni, fatica, battaglie, eventi).

Cause verificate ed escluse dal confronto dello stato completo, giorno per giorno: generatori casuali (lo stato salvato
dopo il caricamento è identico e resta identico per 365 giorni dopo la correzione), ordine di iterazione, timer e
giorni seriali, precisione, identificativi ricreati, contatori incrementati al caricamento. Cache: il peso degli Stati
della cronologia è ricalcolato ogni giorno e un caricamento cade sempre tra due giorni; non influisce.

## B. Continuità dei salvataggi

Correzione (causa, non sintomo): **formato di salvataggio 35**. Il percorso dell'ordine di marcia è salvato
(`armies[].path`, solo per gli eserciti in marcia). Al caricamento è accettato solo se comincia dalla provincia in cui
l'esercito sta entrando (`next`); altrimenti è scartato e ricalcolato come prima. Il controllo giornaliero di
percorribilità resta: un percorso non più percorribile è ricalcolato come in una partita mai salvata.

Migrazione 34 → 35 (`sim/save.cpp`, `migrate`): nessuna trasformazione. Un salvataggio del 34 non ha percorsi e li
ricostruisce il primo giorno, come prima: può quindi ancora divergere dopo il caricamento (detto nel commento della
migrazione e qui). Nessun campo esistente è cambiato.

File toccati per la correzione: `src/sim/save.{hpp,cpp}` (formato, scrittura, lettura, migrazione),
`src/sim/simulation.hpp` e `src/sim/military.cpp` (solo commenti: il percorso non è più «derivato»),
`docs/military.md` (tabella dei campi salvati). Nessuna regola della simulazione è cambiata.

Verifica:
- simulatore, seme 1444: 400 giorni `a1bb1acda286a3ca` e 1000 giorni `db9d902745d20f92`, **uguali** con e senza
  salvataggio al giorno 200 (prima: diversi); il checksum della partita continua è lo stesso di prima della
  correzione;
- sonda: nessuna differenza di checksum né di stato salvato per 365 giorni dopo il caricamento;
- `Military.SavedArmiesResumeTheirMarch` (test esistente) affermava il vecchio contratto («the route is derived, not
  saved»): aggiornato al nuovo («salvato come preso»), non disattivato; il suo controllo che la marcia prosegua uguale
  per 90 giorni resta.

Test di regressione (`tests/test_continuity.cpp`, `tests/test_chronicle.cpp`):
- `ARouteAfterLoadingIsTheRouteTaken`: ogni esercito in marcia ha lo stesso percorso dopo il caricamento; 30 giorni
  dopo stesso stato;
- `AWarDeclaredBeforeTheSaveGoesOnTheSame`: guerra dichiarata il giorno prima del salvataggio, 90 giorni dopo stesso
  stato;
- `AFormat34SaveLoadsAndARouteThatDoesNotFitIsFoundAgain`: un file del 34 si carica (migrato da 34, stesso checksum,
  percorsi ricostruiti); un percorso che non parte da `next` è ignorato;
- `Chronicle37.AGameContinuedAfterLoadingIsTheSameGameWithItsChronicle`: è il test disattivato di ED-3.7, ora
  **attivo**, senza spegnere la cronologia, con e senza guerra: stesso checksum e stessa cronologia (id, giorno, tipo,
  importanza, collegamenti).

## C. Determinismo

`Continuity37B.ASeedSavedAndLoadedAgainAndAgainIsTheGameNeverSaved`: semi 1444, 7 e 2026. B è salvata e ricaricata
più volte, ogni volta dal caricamento precedente:
- ai confini del calendario: giorno 0 (inizio), 30 e 31 (prima e dopo il primo aggiornamento mensile), 364 e 365
  (prima e dopo il primo annuale);
- il giorno della prima guerra, della prima successione, della prima rivolta e del primo trasferimento di province
  della partita A;
- confronto: checksum ogni giorno, stato completo alla fine.

Due varianti:
- normale (nella suite): 400 giorni, 8 caricamenti per seme;
- lunga (`AETERNUM_CONTINUITY_LONG=1`): 730 giorni, anche un caricamento ogni 120 giorni, stato completo a ogni
  caricamento; 14 caricamenti per seme.

Esito: tutte e due passano, su tutti e tre i semi. Momenti incontrati in ogni seme: guerra, successione,
trasferimento. **Nessuna rivolta** è avvenuta nei primi due anni di questi semi, quindi il caricamento durante una
rivolta non è coperto da questa prova (riserva).

Cronologia dopo il caricamento (`TheChronicleComesBackWholeAndIndexingAgainChangesNothing`, seme 7, un anno):
- stesso numero di eventi, stessi id (= posizione + 1), giorni, categorie, tipi, importanza, provenienza,
  collegamenti, episodi e guerre, nello stesso ordine;
- nessun fatto due volte (`source:source_id` unico);
- la stessa pagina di interrogazione;
- ricostruire gli indici due volte non cambia il registro né le interrogazioni.

## D. Importanza degli eventi

Punto di partenza (100 anni, seme 1444): 5474 eventi, 324 importanti, 1 maggiore (l'avvio), 0 epocali. Pesi misurati
con la formula della cronologia (quota millesimale dello sviluppo mondiale):
- all'inizio: un solo Stato sopra la soglia di grande potenza di allora, 25 ‰ (Ottomani, 33 ‰); 13 Stati sopra 10 ‰,
  25 sopra 5 ‰;
- dopo 100 anni: 2, 16 e 27.

Con la soglia a 25 ‰ quasi nessun evento poteva salire per il peso degli Stati. Dei 324 eventi importanti, 239 erano
estinzioni di dinastie, importanti per categoria anche in uno Stato di una provincia.

Regole nuove, per portata e non per categoria (`data/rules/chronicle.json`, `sim/chronicle.cpp`), date al momento
della registrazione dal mondo di quel giorno:

| Regola | Valore |
|---|---|
| grande potenza (`great_power_permille`) | 25 → **10** ‰ |
| trasferimento di province in un evento territoriale (`major_transfer_permille`, `epochal_transfer_permille`) | maggiore da 5 ‰, epocale da 15 ‰ |
| pace che sposta molto territorio | maggiore, mai epocale (il territorio pesa nelle sue cessioni) |
| Stato fondato, indipendente, restaurato, unificato o finito (`major_state_permille`, `epochal_state_permille`) | maggiore da 5 ‰, epocale da 15 ‰ |
| estinzione di una dinastia | normale; importante da 5 ‰; maggiore in una grande potenza |
| fine di una guerra (sull'episodio intero) | importante da 4 Stati (`great_war_states`); un livello in più dopo 5 anni (`long_war_years`); maggiore se sposta 5 ‰; mai epocale |

Nessun doppio conteggio:
- ogni fatto può essere epocale in un solo punto: il territorio nelle cessioni, la dimensione di uno Stato nel suo
  evento politico, la guerra mondiale nell'ingresso che la porta a 8 Stati;
- la fine di una guerra misura l'episodio (Stati, durata, province che hanno cambiato titolare, ciascuna una volta),
  non i livelli delle sue parti;
- in una guerra di più coppie, la portata conta una sola volta, alla fine dell'ultima coppia; le altre finiscono come
  sono cominciate.

Nessun ricalcolo:
- gli eventi già registrati (anche nei salvataggi) tengono l'importanza con cui sono stati registrati;
- il caricamento non ricalcola nulla;
- non è stata aggiunta alcuna procedura di ricalcolo del passato.

Prima e dopo, stesse condizioni (stesso codice di simulazione, stessi semi; `artifacts/phase-ed-3.7b/importanza_prima.json`,
`importanza_dopo.json`):

| Campagna | Eventi (prima = dopo) | Importanti | Maggiori | Epocali | Checksum |
|---|---|---|---|---|---|
| 1444, 30 anni | 2646 | 111 → 86 | 1 → 10 | 0 → 0 | uguale |
| 7, 30 anni | 2712 | 109 → 101 | 1 → 10 | 0 → 0 | uguale |
| 2026, 30 anni | 2866 | 99 → 89 | 1 → 16 | 0 → 0 | uguale |
| 1444, 100 anni | 5474 | 324 → 239 | 1 → 25 | 0 → 0 | uguale |

Nei 100 anni, per tipo (prima → dopo):
- dichiarazioni di guerra: 65 normali, 5 importanti → 16 normali, 50 importanti, 4 maggiori;
- fini di guerra: 86 normali, 8 importanti → 31 normali, 53 importanti, 10 maggiori;
- paci: 68 normali, 26 importanti → 62 normali, 30 importanti, 2 maggiori;
- estinzioni di dinastia: 239 importanti → 231 normali, 8 maggiori;
- successioni importanti: 8 → 62.

Nessun evento epocale: in queste campagne non avvengono fondazioni, unificazioni, dissoluzioni né cessioni grandi (le
42 cessioni dei 100 anni sono piccole), né guerre di 8 Stati. Non è stata introdotta alcuna quota.

Osservazione, non della cronologia: 6 delle 8 estinzioni maggiori in 100 anni riguardano la Confederazione Qara
Qoyunlu (QAR, grande potenza a 12–17 ‰), con dinastie che si estinguono ogni 5–20 anni. È il comportamento della
simulazione dinastica, che la cronologia riporta; non è stato toccato.

Casi forzati (test costruiti dal test, non dalla simulazione; marcati `Forced` nel nome, `tests/test_chronicle.cpp`,
suite `Chronicle37B`). Le quote sono calcolate dal test con la stessa formula, scegliendo le province necessarie:
- cessione di una provincia: normale; da 5 ‰: maggiore; da 15 ‰: epocale; la stessa cessione registrata di nuovo è
  lo stesso evento;
- fondazione di una provincia: importante; indipendenza da 5 ‰: maggiore; unificazione da 15 ‰: epocale;
- dissoluzione piccola: importante; da 15 ‰: epocale;
- rivoluzione (cambio di regime): importante; in una grande potenza: maggiore;
- estinzione di dinastia in uno Stato senza territorio: normale; negli Ottomani: maggiore;
- guerra minore (2 Stati, breve): la fine come la dichiarazione;
- grande guerra (4 Stati): la fine almeno importante e mai epocale;
- pace che cede il 15 ‰: maggiore, non epocale;
- guerra di due coppie nello stesso episodio: la portata solo alla fine dell'ultima.

Simulazione, eventi originali, provenienza, id, determinismo e persistenza non cambiano. Lo mostrano le tabelle sopra
(stessi checksum e stesso numero di eventi) e i test di continuità.

### Correzioni minori (ED-3.7B.5)

**Guerra aperta e chiusa nello stesso giorno.** L'osservatore giornaliero confronta le relazioni di guerra, quindi una
guerra dichiarata e finita prima che guardasse (nello stesso giorno, o tra due giorni) non compariva. Ora legge anche
le dichiarazioni di oggi e di ieri nella storia diplomatica, che è già salvata: nessuno stato nuovo, nulla da perdere
in un caricamento. Una dichiarazione senza guerra nella cronologia da quel giorno è registrata come dichiarata e
finita, collegata, una volta sola. Test: `Chronicle37.AWarOpenedAndClosedTheSameDayIsToldOnce`.

Limite: le guerre che non passano dalla storia diplomatica (guerre d'indipendenza, guerre senza dichiarazione
registrata) restano viste solo dall'osservatore. Nelle campagne misurate la correzione non ha aggiunto eventi (stessi
conteggi del rapporto di ED-3.7: 2646, 2712, 2866, 5474).

**Ricerca Unicode.**
- Indice e testo cercato sono piegati senza maiuscole e senza accenti delle lettere latine: «citta» trova «Città»,
  «OUCHI» trova «ōuchi»;
- i nomi conservati non cambiano;
- la funzione è quella della ricerca delle nazioni, spostata da `game::fold_for_search` a `sim::fold_text` (il
  vecchio nome la richiama), quindi nessun doppione. Test: `Chronicle37.TheSearchIgnoresCaseAndAccents`.

**Mappa storica.** La fascia dice in tre righe la completezza della ricostruzione, ciò che è del passato («titolari e
controllo delle province») e ciò che resta di oggi («nomi sulla mappa, eserciti, pannelli»). Con la cronologia
aperta sta a destra della sua finestra.

**Memoria.** Misurata (sezione G) prima di intervenire: invariata, nessuna ottimizzazione necessaria, nessun evento
scartato.

## E. Prova manuale

**La prova manuale con mouse e tastiera non è stata eseguita da me.** In questa sessione non ho il controllo dello
schermo del computer (nessuno strumento di controllo del desktop disponibile). Il brief dice che una prova scriptata
non equivale a una manuale, quindi questa sezione non la dichiara fatta.

Eseguito al suo posto, come prova scriptata con **input reali**. Lo script del gioco invia eventi SDL attraverso lo
stesso `handle()` di una partita: tasto L, Esc, F5, clic sugli elementi disegnati, rotella, testo digitato nel campo
di ricerca, Ctrl+A e Backspace. Due processi distinti:
- `artifacts/phase-ed-3.7b/sessione_ui_1.txt`, `.log`: nuova partita, apertura con L e dalla barra, inizio 1444,
  dieci anni, scorrimento, evento, evento collegato, tre filtri, ricerca (anche senza accenti), periodi,
  Inizio/Oggi, pagine, cronologia di uno Stato, storia di guerra e di trattato (guerra e pace forzate), cronologia di
  una provincia, mappa storica del giorno prima, ritorno al presente, Esc, salvataggio rapido (F5) e con nome;
- `sessione_ui_2.txt`, `.log`: un processo nuovo (gioco chiuso e riaperto), caricamento, consultazione di nuovo.

27 schermate in `artifacts/phase-ed-3.7b/screenshots/`, aperte e controllate una per una.

Risultati:
- dopo il caricamento in un processo nuovo: stessi 1154 eventi, stessi id della cessione, della pace e della fine
  (1152, 1153, 1154);
- storia del trattato e mappa storica funzionano come prima del salvataggio;
- l'orologio resta in pausa durante tutta la consultazione;
- il primo Esc chiude la mappa storica, il secondo la cronologia;
- la mappa storica cambia solo i colori dei titolari: il mondo di oggi non cambia (la cronologia resta di 1154 eventi,
  la data resta 22 gennaio 1454).

Difetti trovati dalla prova e corretti:
- la fascia della mappa storica copriva l'angolo della finestra della cronologia, compreso il pulsante di chiusura: ora
  è a destra della finestra quando è aperta;
- la fine di una guerra registrata il giorno dopo la sua pace (pace firmata tra due giorni) non era collegata alla
  pace e diceva «fine senza trattato registrato». Ora cerca anche la pace del giorno prima; test
  `Chronicle37B.AWarEndedTheDayAfterItsPeaceIsLinkedToIt`.

Problemi dello script, non del gioco: i pulsanti «Mappa a questa data» e «Mappa il giorno prima» stanno in fondo al
dettaglio scorrevole. Un clic sul loro centro senza scorrere cade sulla mappa, seleziona una provincia e chiude la
cronologia, come previsto. Lo script ora scorre prima, come farebbe un giocatore.

Lista dei 23 controlli per la prova manuale del proprietario: sezione I.

## F. Test

Nell'ordine del brief, una prova alla volta, nessuna in parallelo. Ogni prova comprende i test aggiunti dopo le
suite precedenti. Log in `artifacts/phase-ed-3.7b/`.

| # | Prova | Esito |
|---|---|---|
| 1 | build CI pulita (clang, `-Werror`, `--clean-first`) | riuscita, 6 min 49 s; avvisi solo nelle dipendenze esterne (SDL, googletest) |
| 2 | suite CI completa | **1678 superati, 0 falliti, 9 saltati**, 0 disattivati (1687 test, 15 min 40 s) |
| 3 | build Release pulita | riuscita, 5 min 27 s |
| 4 | suite Release completa | **1678 superati, 0 falliti, 9 saltati**, 0 disattivati (14 min 37 s) |
| 5 | cronologia (`Chronicle37*`) | 21 superati |
| 6 | determinismo (`Continuity37B` con `AETERNUM_CONTINUITY_LONG=1`, `*Determin*`, `*SameSeed*`, `*SameHistory*`) | 42 superati, 1 saltato (la sonda) |
| 7 | salvataggi (`*Save*`, `*Load*`) | 110 superati, 1 saltato (la sonda) |
| 8 | migrazione (`*Migrat*`, `*Format*`) | 67 superati, 1 saltato (benchmark ED-3.3) |
| 9 | integrazione (`*Integration*`) | 15 superati |
| 10 | stress | il filtro trova solo il benchmark della cronologia, saltato senza variabile; eseguito a parte con 50 000 eventi (sezione G): 0 problemi di coerenza, eventi uguali dopo il caricamento |

Prima esecuzione della suite CI: 1 fallito, `Military.SavedArmiesResumeTheirMarch`. Affermava il vecchio contratto
(percorso non salvato), che è la causa della deriva. È stato aggiornato al nuovo contratto, non disattivato, e la
suite CI è stata rieseguita da capo (riga 2).

I 9 test saltati sono gli stessi in CI e in Release, tutti voluti, ciascuno con una variabile d'ambiente:
- 7 benchmark di fase (ED-3.2, 3.2B, 3.3, 3.4, 3.5, 3.6, 3.7);
- la sonda di continuità;
- `test_environment`, che chiede un campione GRIB.

Il test disattivato di ED-3.7 ora è attivo. Nessun test è stato disattivato.

Test nuovi:
- `test_continuity.cpp`: 5 test più la sonda;
- `test_chronicle.cpp`: 8 test (guerra aperta e chiusa nello stesso giorno, ricerca senza accenti, 5 casi forzati
  di importanza compresa la guerra di più coppie, fine di guerra collegata alla pace del giorno prima); con i 13 di
  ED-3.7 fanno i 21 della riga 5;
- il test di ED-3.7 riattivato.

## G. Performance

Almeno 5 esecuzioni per misura, macchina senza altre prove in corso. Valori: minimo, mediana, massimo e coefficiente di
variazione (cv). File: `artifacts/phase-ed-3.7b/prima_dopo_simulazione.txt`, `bench_stress_50000.json`,
`importanza_prima.json`, `importanza_dopo.json`.

Simulazione prima/dopo, 1826 giorni, stessi semi, 5 esecuzioni alternate:
- «prima» è il simulatore di ED-3.6, che dà la stessa simulazione di ED-3.7;
- «dopo + salvataggio» salva e ricarica al giorno 913 e continua.

| Seme | Prima (ms: min / med / max, cv) | Dopo | Dopo + salvataggio al giorno 913 | Checksum (tutte e tre) |
|---|---|---|---|---|
| 1444 | 12 783 / 13 188 / 14 976, 5,7 % | 13 110 / 13 409 / 13 866, 2,0 % | 15 047 / 15 330 / 16 379, 3,2 % | `f8669e21a3a64720` |
| 7 | 13 477 / 13 969 / 15 334, 4,7 % | 13 810 / 14 013 / 14 298, 1,2 % | 15 605 / 16 263 / 16 513, 2,1 % | `f13a7f3bb50dace7` |
| 2026 | 13 327 / 13 629 / 15 287, 5,2 % | 13 347 / 14 038 / 15 224, 4,4 % | 15 467 / 15 811 / 16 355, 2,2 % | `897a916b9dc9e835` |

Lettura delle tabelle:
- **simulazione:** dopo/prima, tra +0,3 % e +3 % sulla mediana, dentro la variabilità delle misure;
- **checksum:** identici in tutti e tre i casi, quindi la continuità tiene anche su 5 anni nel simulatore;
- **continuazione dopo il caricamento:** la partita con un salvataggio e un caricamento costa circa 2 s in più su
  1826 giorni. Il conto comprende la scrittura, il caricamento e la continuazione; il costo per giorno dopo il
  caricamento non è stato isolato.

Cronologia, campagna reale (seme 1444, 30 anni, 2646 eventi, 5 ripetizioni):

| Misura | Min | Mediana | Max | cv |
|---|---|---|---|---|
| salvataggio (ms) | 1839 | 1917 | 1999 | 2,7 % |
| caricamento (ms) | 1604 | 1615 | 1647 | 0,9 % |
| indici (ms) | 11,2 | 11,5 | 11,7 | 1,5 % |
| osservatore delle guerre, 1000 giorni (ms) | 7,6 | 7,7 | 7,9 | 1,4 % |

Altre misure della stessa campagna: 11,3 ms per giorno, file di 36,0 MB, cronologia stimata 4,1 MB.

Cronologia, stress con 50 000 eventi sintetici (5 ripetizioni; ED-3.7 → ED-3.7B, mediane in ms):

| Misura | ED-3.7 | ED-3.7B (min / max, cv) |
|---|---|---|
| registrazione di 50 000 eventi | 390 (7,8 µs l'uno) | 401 (395 / 489, 8,5 %; 8,0 µs l'uno) |
| ricostruzione degli indici | 544 | 625 (574 / 729, 8,9 %) |
| ricerca testuale con risultati | 8,3 | 9,1 (8,3 / 14,6, 22,5 %) |
| ricerca testuale senza risultati | 4,3 | 4,2 (4,0 / 4,8, 6,3 %) |
| pagina del mondo / pagina profonda | 0,50 / 0,48 | 0,68 / 0,57 (cv 24,6 % / 12,2 %) |
| per Stato / per provincia / per decennio | 0,006 / 0,003 / 0,044 | 0,006 / 0,003 / 0,063 |
| categoria con importanza | 0,79 | 1,05 (0,79 / 1,30, 16,6 %) |
| mappa storica | 0,094 | 0,088 |
| controllo di coerenza | 39,9 | 39,6 |
| salvataggio | 2436 | 2268 (2195 / 2544, 5,4 %) |
| caricamento | 2887 | 2862 (1611 / 2996, 26,7 %) |
| memoria stimata / file | 65,2 MB / 40,5 MB | identici |

Lettura:
- la ricostruzione degli indici costa il 15 % in più: è la piegatura degli accenti nel testo dell'indice;
- la ricerca testuale resta sotto i 10 ms di mediana su 50 000 eventi;
- per le interrogazioni sotto il millisecondo la variabilità di questa esecuzione è alta (cv fino al 71 %): le
  differenze non sono significative;
- memoria: misurata prima di qualsiasi intervento, non c'era motivo di ottimizzare; nessun evento viene scartato.

## H. Riserve

**Bloccanti**: nessuna nota.

**Importanti**
- La prova manuale con mouse e tastiera non è stata eseguita (sezione E): resta al proprietario.
- Un salvataggio del formato 34 o precedente non ha i percorsi e può ancora divergere dopo il caricamento, come prima;
  da un salvataggio del 35 in poi la continuità è verificata.
- Il caricamento durante una rivolta non è coperto dalla prova di continuità: nei primi due anni dei semi 1444, 7 e
  2026 non c'è stata una rivolta.

**Minori**
- La storia di un trattato di pace mostra solo la pace: la cessione è registrata un attimo prima e non porta l'id
  del trattato. È collegata alla pace (eventi collegati) e alla guerra (storia della guerra). Il registro è solo in
  aggiunta, quindi non è stata riscritta (da ED-3.7).
- La mappa storica non porta la vista sulle province cambiate.
- Le soglie di importanza sono tarate su campagne in cui i confini cambiano poco (nessun evento epocale in 100 anni).
  In campagne più movimentate vanno riguardate con gli stessi strumenti (matrice tipo × importanza nel benchmark).
- Estinzioni ripetute nelle dinastie della Qara Qoyunlu (sezione D): da guardare nella simulazione dinastica, non
  nella cronologia.
- La ricerca piega gli accenti delle lettere latine (Latin-1 ed Extended-A), non altri alfabeti; lo fa lo stesso
  codice della ricerca delle nazioni, spostato da `game` a `sim/text_fold`.

**Future**
- Collegare al trattato le cessioni della stessa pace quando la pace è registrata (oggi solo come eventi collegati).
- Procedura esplicita e verificabile per ricalcolare l'importanza del passato, se il proprietario la vorrà: oggi non
  esiste, per scelta.

## I. Prerequisiti ED-3.8

- Revisione del proprietario di ED-3.7B, con la prova manuale.
- Prova manuale (mouse e tastiera, 23 controlli del brief):
  1. nuova partita;
  2. apertura con L;
  3. apertura dalla barra;
  4. inizio 1444;
  5. scorrimento;
  6. un evento;
  7. un evento collegato;
  8. filtro per categoria;
  9. filtro per importanza;
  10. filtro per provenienza;
  11. ricerca;
  12. periodi;
  13. Inizio e Oggi;
  14. pagine;
  15. cronologia di uno Stato;
  16. cronologia di una provincia;
  17. storia di una guerra;
  18. storia di un trattato;
  19. mappa storica;
  20. ritorno al presente;
  21. salvataggio;
  22. chiusura e caricamento;
  23. nuova consultazione.

  Durante la prova vanno guardati anche navigazione con Tab ed Esc, focus e pausa.
- Decidere se i salvataggi del 34 vanno solo caricati (come ora) o se avvisare il giocatore che la continuità è
  garantita dal 35.
