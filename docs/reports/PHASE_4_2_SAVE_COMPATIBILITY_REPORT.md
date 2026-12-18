# Fase 4.2 — Versionamento e compatibilità dei salvataggi

Rapporto della fase 4.2 (Priorità 4). Data: 9 dicembre 2026. Brief: «AETERNUM — FASE 4.2 — Versionamento e
compatibilità dei salvataggi».

Vincoli rispettati:
- nessun commit, nessun push, nessun cambio di branch (`main`), nessun `reset` né `clean`;
- le modifiche locali preesistenti sono intatte (`git status`: 151 voci all'inizio, 153 alla fine; si aggiunge
  `tests/test_save_compatibility.cpp`, gli altri file toccati avevano già modifiche locali);
- nessun salvataggio personale toccato: tutti i test scrivono in cartelle temporanee (`%TEMP%`);
- fase 4.3 non iniziata.

Prerequisito: ho letto per intero `docs/reports/PHASE_4_1_SAVE_FOUNDATION_REPORT.md` e l'ho confrontato con il codice.
Il codice corrispondeva a quanto documentato: formato 36, catena 1 → 36, caricamento transazionale, `complete_load`.
Una differenza: la documentazione parlava di «migrazioni», ma nel codice non esisteva un elenco dei passi né un
resoconto di cosa una conversione aveva fatto (B).

## A. Verdetto

**Completata con riserve.**

Tutti i 13 criteri di accettazione del brief hanno una prova (sezioni C–J). La riserva principale riguarda le prove della
matrice: solo il formato 36 è scritto dal gioco attuale e il 26 è una fixture controllata. I formati 1–25 e 27–35 sono
**fixture sintetiche**: un salvataggio reale riportato indietro con l'inverso documentato di ogni passo. Sono fedeli a
ciò che ogni passo legge, non a ogni byte che una vecchia versione scriveva (sezione K). I vecchi serializzatori non
sono recuperabili: il repository non ha commit.

Formato **invariato (36)**: la fase non aggiunge né cambia dati persistenti. Il rapporto di migrazione vive solo in
memoria e non viene mai scritto (sezione C.4).

## B. Architettura precedente

- **Versione del formato:** `kSaveFormat = 36` in `src/sim/save.hpp`, con un commento che riassume alcuni formati.
- **Versione del gioco:** `meta.game_version`, solo informativa.
- **Versione dei dati:** `meta.scenario_sha256`, lo SHA-256 del file dello scenario all'avvio. Già distinte, già nel
  formato: la fase non le duplica.
- **Catena:** una funzione `migrate(json&, int&, std::string&)` in `save.cpp` con 35 blocchi `if (format == N) { … }`
  in sequenza, ognuno con il suo commento. Comportamento corretto, ma:
  - nessun elenco dei passi interrogabile, quindi nessun modo per un test o uno strumento di sapere quali formati
    esistono e cosa fa ciascun passo;
  - nessun resoconto: dopo il caricamento si sapeva solo `migrated_from`, non quali passi né quanto tempo;
  - un passo che incontrava un dato di tipo sbagliato lanciava un'eccezione **non catturata** da `open_save` (D-1);
  - il numero di formato veniva letto come `int`: un numero fuori scala si avvolgeva su un formato noto (D-2);
  - un formato non intero («36», 36.5, `null`) veniva descritto come «manca la versione del formato» (D-3).
- **Prove:** 7 test di migrazione su 6 formati (1, 26, 29, 30, 33/34, 35), più la fixture controllata del 26.

## C. Architettura finale

### C.1 Registro (`src/sim/save.hpp`, `src/sim/save.cpp`)

```cpp
inline constexpr int kSaveFormat = 36;        // formato scritto
inline constexpr int kOldestSaveFormat = 1;   // formato più vecchio letto
struct SaveMigration { int from; const char* what; bool rebuilt; bool may_warn; };
const std::vector<SaveMigration>& save_migrations();   // 35 passi, 1→2 … 35→36
```

La catena è una tabella (`migration_code()`): per ogni passo, la descrizione e la funzione. I **corpi** delle 35
migrazioni sono quelli di prima, spostati senza modifiche da uno script (diff verificato: le righe tolte sono solo
`format = N;` e `root["meta"]["format"] = N;`, ora fatte dal ciclo). Il numero di formato compare in un solo posto per
il formato corrente e in uno per il più vecchio.

### C.2 Flusso

1. **Lettura** (`open_save`): leggibile, dimensione (4.1), JSON completo, intestazione `$format`.
2. **Formato**: presente, intero, letto a 64 bit; più nuovo di 36 → rifiutato; sotto 1 → rifiutato.
3. **Integrità** SHA-256 (dal formato 27).
4. **Catena in memoria** (`migrate`): un passo alla volta, nell'ordine del registro. Ogni passo è dentro `try`: se uno
   fallisce, la catena si ferma e il JSON a metà viene scartato.
5. **Campi obbligatori e scenario.**
6. **Stato candidato** (`load_save`, 4.1): id ripetuti, riferimenti, invarianti, in una `Simulation` nuova.
7. **Ricostruzione** (`complete_load`, 4.1, invariata): sistemi, dati derivati, invarianti dopo la ricostruzione.
8. **Installazione**: solo il gioco (`finish_load`), solo dopo il passo 7.

Nessun secondo percorso di caricamento: gioco e simulatore usano `load_save` + `complete_load` come in 4.1.

### C.3 Risultati

| Esito | Come si riconosce |
|---|---|
| caricamento senza migrazione | `meta.migration.steps` vuoto, `migrated_from = 0` |
| caricamento migrato | `steps` = formati attraversati, `from`, `to = 36`, avviso «salvataggio convertito dal formato N» |
| migrato con avvisi | come sopra, più gli avvisi già previsti (per esempio il 34 con eserciti in marcia) |
| migrazione fallita | `SaveProblem::MigrationFailed` (nuovo): «La conversione dal formato precedente non è riuscita: il file resta com'era (conversione dal formato N al N+1 non riuscita: causa)» |
| formato non supportato | `NewerFormat` (con «serve una versione più recente di AETERNUM; il file non è stato modificato»), `UnknownFormat` (zero, negativo, non intero), `MissingFields` (assente) |

### C.4 Log tecnico

`describe_migration(report)` dà una riga: «formato 26 -> 36: 10 passi in memoria, 3 ms; file non modificato», oppure
«formato 36: corrente, nessuna conversione», oppure il passo fallito. Il gioco la scrive sul log tecnico (stderr) a ogni
caricamento riuscito (`Application::finish_load`). Non entra mai nella cronologia della partita né nel file. Ci sono
formato iniziale, passi, formato finale, durata ed esito; gli avvisi restano dove erano (`warnings` di `load_save`).

## D. Matrice di compatibilità

### D.1 Matrice

Test: `SaveCompatibility.EveryFormatFromOneTo36LoadsKeepsItsDataAndGoesOn`. Per ogni formato verifica:
- intestazione, deserializzazione, catena (`from`, `to`, numero di passi, nessun fallimento), validazione e invarianti
  (`load_save` + `complete_load`);
- dati essenziali contro la partita di partenza (sezione G);
- file identico byte per byte dopo la lettura;
- seconda lettura indipendente con lo stesso stato JSON, lo stesso checksum e gli stessi avvisi;
- prosecuzione di 30 giorni da entrambe le letture con lo stesso checksum e la stessa cronologia.

Partita di partenza: `world_1444`, seme 1444, 45 giorni.

| Formato | Fixture reale | Migrazioni | Caricamento | Invarianti | Ricostruzioni e limiti noti | Avvisi |
|---:|---|---|---|---|---|---|
| 1 | No, sintetica | 1→36, 35 passi | riuscito | rispettate | R1 R3 R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 2 | No, sintetica | 2→36, 34 passi | riuscito | rispettate | R1 R3 R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 3 | No, sintetica | 3→36, 33 passi | riuscito | rispettate | R1 R3 R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 4 | No, sintetica | 4→36, 32 passi | riuscito | rispettate | R1 R3 R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 5 | No, sintetica | 5→36, 31 passi | riuscito | rispettate | R1 R3 R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 6 | No, sintetica | 6→36, 30 passi | riuscito | rispettate | R2 R3 R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 7 | No, sintetica | 7→36, 29 passi | riuscito | rispettate | R2 R3 R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 8 | No, sintetica | 8→36, 28 passi | riuscito | rispettate | R2 R3 R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 9 | No, sintetica | 9→36, 27 passi | riuscito | rispettate | R3 R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 10 | No, sintetica | 10→36, 26 passi | riuscito | rispettate | R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 11 | No, sintetica | 11→36, 25 passi | riuscito | rispettate | R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 12 | No, sintetica | 12→36, 24 passi | riuscito | rispettate | R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 13 | No, sintetica | 13→36, 23 passi | riuscito | rispettate | R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 14 | No, sintetica | 14→36, 22 passi | riuscito | rispettate | R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 15 | No, sintetica | 15→36, 21 passi | riuscito | rispettate | R4 R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 16 | No, sintetica | 16→36, 20 passi | riuscito | rispettate | R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 17 | No, sintetica | 17→36, 19 passi | riuscito | rispettate | R5 R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 18 | No, sintetica | 18→36, 18 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 19 | No, sintetica | 19→36, 17 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 20 | No, sintetica | 20→36, 16 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 21 | No, sintetica | 21→36, 15 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 22 | No, sintetica | 22→36, 14 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 23 | No, sintetica | 23→36, 13 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 24 | No, sintetica | 24→36, 12 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 25 | No, sintetica | 25→36, 11 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 26 | Sì, controllata (repository) + sintetica | 26→36, 10 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 27 | No, sintetica | 27→36, 9 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 28 | No, sintetica | 28→36, 8 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 29 | No, sintetica | 29→36, 7 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 30 | No, sintetica | 30→36, 6 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 31 | No, sintetica | 31→36, 5 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 32 | No, sintetica | 32→36, 4 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 33 | No, sintetica | 33→36, 3 passi | riuscito | rispettate | R6 R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 34 | No, sintetica | 34→36, 2 passi | riuscito | rispettate | R7 R8 | «convertito»; percorsi (se ci sono marce) |
| 35 | No, sintetica | 35→36 | riuscito | rispettate | R8 | «convertito» |
| 36 | Sì, dal gioco attuale | nessuna | riuscito | rispettate | — | nessuno |

Legenda delle ricostruzioni, tutte già previste dalle migrazioni esistenti e documentate nel codice; nessuna è nuova:

| Codice | Formati | Cosa succede | Conseguenza |
|---|---|---|---|
| R1 | 1–5 | corti, personaggi e dinastie non esistevano: costruiti dalla campagna, sempre allo stesso modo | i sovrani sono quelli dello scenario e i personaggi nascono al caricamento |
| R2 | 6–8 | la politica interna non esisteva: istituzioni e persone politiche costruite da campagna e corti | le persone politiche sono nuove; gli altri personaggi restano (verificato per id) |
| R3 | 1–9 | i tesori erano in ducati di conto: convertiti una volta nella valuta nazionale | differenza di arrotondamento entro lo 0,1 % (verificato) |
| R4 | 1–15 | le economie private non esistevano: avviate dal tesoro, che ne cede una quota | il tesoro scende, il denaro privato sale della stessa cifra (somma verificata all'unità) |
| R5 | 1–17 | le occupazioni lasciate da una pace senza guerra vengono chiuse una volta | nessuna in questa partita; comportamento invariato |
| R6 | 1–33 | la cronologia del mondo viene ricostruita dai registri, con le lacune dichiarate | provenienza «migration» |
| R7 | 1–34 | il percorso delle marce non era salvato: ricalcolato il primo giorno | una marcia può prendere un'altra strada; avviso al giocatore |
| R8 | 1–35 | i piani strategici non erano salvati: scelti alla prima revisione mensile | l'IA sceglie di nuovo il suo obiettivo |

### D.2 Come sono prodotte le fixture sintetiche

`down(root, n)` in `tests/test_save_compatibility.cpp` è l'inverso del passo `n → n+1`: toglie ciò che il passo aggiunge e
riporta indietro ciò che cambia. Si parte dal salvataggio della partita di partenza al formato 36 e si applica
`down(35)`, `down(34)`, … fino al formato voluto. Poi il file viene sigillato, se ≥ 27, e scritto in JSON compatto in una
cartella temporanea.

| Passo invertito | Cosa fa `down` |
|---|---|
| 35 | toglie `strategies` |
| 34 | toglie `path` dagli eserciti |
| 33 | toglie `chronicle` |
| 32 | toglie `diplomacy` e la vita dei trattati (`proposed`, `status`, `ended`, `end_reason`, `cause`, `source`, `political_event`, `clauses`) |
| 31 | toglie `territory` |
| 30 | toglie `heraldry` |
| 29 | toglie `claims` dalle province |
| 28 | toglie `rebellion` |
| 27 | toglie `statehood` e il nome delle nazioni |
| 26 | `meta`: toglie `kind`, `name`, `play_seconds`, `integrity`; `label` = «manuale» |
| 25 | toglie `war.unions`, `war.contests` |
| 24 | toglie `war`; conti di 11 voci |
| 23 | toglie `campaign.prepared_on` |
| 22 | toglie `campaign` degli eserciti, `campaign_due`, `campaign_paid`; conti di 10 voci |
| 21 | toglie `exposure`, `losses_by_cause` |
| 20 | toglie `fatigue`, `pace` |
| 19 | toglie `leg_progress` |
| 18 | nulla: non c'è un assedio della propria capitale da riconvertire (il test lo verifica) |
| 17 | toglie `taken_from` |
| 16 | toglie `starting_armies_raised` e `supply` degli eserciti |
| 15 | toglie `private_economy`, `private_money`, `private_start`; conti di 7 voci |
| 14 | prezzi dei mercati, costo dei collegamenti e prezzi dei contratti divisi per 20; toglie `crises`, `imports_year`, `exports_year` |
| 13 | toglie politiche commerciali, concessioni, dazi |
| 12 | toglie mercanti, prestiti, contratti |
| 11 | toglie collegamenti, blocchi, bilancia commerciale |
| 10 | toglie `goods` |
| 9 | tesori e prestiti riportati in ducati di conto al tasso salvato; toglie valute |
| 8 | toglie `politics` e i personaggi che sono persone politiche |
| 7 | aggiunge `portrait` vuoto ai personaggi |
| 6 | toglie `province_history` |
| 5 | toglie corti, personaggi, dinastie, trattati, proposte, storia diplomatica |
| 4 | toglie `truces`, `opinion_events` |
| 3 | un esercito torna a un numero di reggimenti; conti di 6 voci |
| 2 | toglie eserciti, arruolamenti, comandanti, battaglie, occupazioni; conti di 5 voci |
| 1 | eventi con `seq` al posto di `id`, `priority`, `key`; `next_seq`; toglie annullati ed eseguiti |

Restano nel file i campi aggiunti più tardi **dentro** blocchi che il formato già aveva, quando il passo non li nomina
(per esempio campi delle province). I lettori li leggono come qualunque campo. Quindi una fixture sintetica non dimostra
che un file vecchio senza quei campi si legge, ma i lettori usano valori predefiniti per tutti i campi opzionali
(`value(chiave, predefinito)`).

Durante la costruzione delle fixture ho trovato un difetto **della fixture, non del gioco**. La prima versione di
`down(8)` lasciava le persone politiche tra i personaggi; al caricamento la politica le creava di nuovo e i personaggi
raddoppiavano (7466 → 14619). Un vero file di formato 8 non le aveva. Ora `down(8)` le toglie.

## E. Migrazioni

Ogni passo legge solo il file: nessun orologio, nessun numero casuale, nessuno stato globale. L'unica dipendenza esterna
è il gancio di test `fail_migration_at`, sempre spento fuori dai test. La durata misurata (`ms`) è diagnostica e non
entra nello stato. Le trasformazioni sono quelle di prima, verificate dalle loro fasi e ora dalla matrice.

| Passo | Cosa fa (dal registro) | Costruisce all'installazione | Può avvisare |
|---|---|---|---|
| 1 → 2 | eventi con id, priorità e chiave; eventi annullati ed eseguiti | no | no |
| 2 → 3 | eserciti: nessuno ancora arruolato | no | no |
| 3 → 4 | un esercito di N reggimenti diventa N reggimenti di fanteria | no | no |
| 4 → 5 | diplomazia: tregue e opinioni, nessuna ancora | no | no |
| 5 → 6 | corti, personaggi, dinastie, trattati, proposte, storia diplomatica: vuoti, le corti si costruiscono all'installazione | sì | no |
| 6 → 7 | storia delle province: vuota, quanto accaduto prima non era registrato | no | no |
| 7 → 8 | niente ritratti; identità documentata dei sovrani dallo scenario | no | no |
| 8 → 9 | politica interna: costruita all'installazione da campagna e corti | sì | no |
| 9 → 10 | valute nazionali: costruite all'installazione, tesori convertiti una volta dai ducati di conto | sì | no |
| 10 → 11 | beni e mercati regionali: costruiti all'installazione dalle province | sì | no |
| 11 → 12 | rete commerciale fra i mercati: costruita all'installazione | sì | no |
| 12 → 13 | mercanti, prestiti, contratti: case e corporazioni create all'installazione | sì | no |
| 13 → 14 | politica commerciale: nessun dazio | no | no |
| 14 → 15 | prezzi dei beni, trasporto e contratti moltiplicati per 20 come nelle regole | no | no |
| 15 → 16 | conti con riscossione e manutenzione (letti 0 fino al mese dopo); economie private avviate all'installazione | sì | no |
| 16 → 17 | assedi delle capitali, rifornimento, eserciti iniziali considerati già arruolati | no | no |
| 17 → 18 | da chi era stata presa ogni provincia controllata, dalla storia delle province; chiuse le occupazioni senza guerra | no | no |
| 18 → 19 | un proprietario che libera la propria capitale non la assedia: diventa liberazione | no | no |
| 19 → 20 | quota della tappa percorsa: assente = nessuna | no | no |
| 20 → 21 | fatica e ritmo di marcia: assenti = riposato, ritmo ordinario | no | no |
| 21 → 22 | esposizione e perdite per causa: assenti = nessuna | no | no |
| 22 → 23 | quartieri, preparazione, debiti di campagna: assenti = nessuno | no | no |
| 23 → 24 | giorno dell'ultima preparazione: assente = nessuno | no | no |
| 24 → 25 | cause delle guerre, trattati in vigore, eserciti di pace, città, corone, prigionieri: assenti = nessuno | no | no |
| 25 → 26 | logoramento delle guerre, unioni di corone, troni contesi: assenti = nessuno | no | no |
| 26 → 27 | tipo e nome del salvataggio dall'etichetta; tempo di gioco non registrato (-1); integrità vuota | no | no |
| 27 → 28 | identità degli Stati, eventi politici, nomi delle nazioni: costruiti all'installazione | sì | no |
| 28 → 29 | malcontento, movimenti, guerre civili: assenti = nessuno | no | no |
| 29 → 30 | Stati nati in partita e rivendicazioni: assenti = nessuno, rivendicazioni dello scenario | no | no |
| 30 → 31 | araldica dinamica: costruita all'installazione dal registro e dagli Stati nati in partita | sì | no |
| 31 → 32 | cronologia territoriale e rivendicazioni: costruite all'installazione dalla storia delle province | sì | no |
| 32 → 33 | vita dei trattati e archivio diplomatico: costruiti all'installazione da alleanze, tregue ed eventi | sì | no |
| 33 → 34 | cronologia del mondo: ricostruita all'installazione dai registri, con le lacune dichiarate | sì | no |
| 34 → 35 | percorso degli ordini di marcia: ricalcolato il primo giorno, può differire da quello preso | sì | sì |
| 35 → 36 | piani strategici: scelti alla prima revisione mensile | sì | no |

Campi aggiunti e valori predefiniti: «assente = nessuno» per i blocchi aggiunti; i valori sono nei lettori di
`save.cpp`, ognuno con il formato in commento. Campi rimossi: `portrait` (7 → 8), `seq` e `next_seq` (1 → 2). Campi
rinominati: `seq` → `id` (+1). Campi trasformati: reggimenti (3 → 4), prezzi ×20 (14 → 15), controlli (17 → 18),
assedi (18 → 19), tipo e nome dall'etichetta (26 → 27). Perdite non evitabili: nessun dato salvato viene scartato senza
regola; i dati che i formati vecchi **non avevano** vengono costruiti (R1–R8), mai inventati come storia (la cronologia
ricostruita dichiara le lacune).

## F. Integrità

- **File originale.** La catena lavora su una copia in memoria del JSON; il file viene aperto solo in lettura. La
  matrice verifica che ogni file resti identico byte per byte, prima e dopo due caricamenti e 30 giorni di gioco; lo
  stesso vale per la fixture del repository. Un salvataggio successivo scrive il formato 36 in un file nuovo solo con le
  API normali (test K).
- **Migrazione fallita.** `SaveCompatibility.AStepThatFailsInTheMiddleOfTheChain…`:
  - un guasto simulato al passo 20 → 21 su un file di formato 10 produce `MigrationFailed` con il passo nel testo,
    sia in `read_save_info` sia in `load_save`;
  - un guasto **reale**: un prezzo non numerico in un file di formato 14 fa fallire il passo 14 → 15. Prima di questa
    fase l'eccezione sarebbe uscita da `open_save`;
  - in entrambi i casi la partita in corso ha lo stesso checksum e prosegue, il file resta identico e, spento il
    guasto, lo stesso file si carica.
- **Formati rifiutati.** `SaveCompatibility.NewerInvalidAndMissingFormats…`, 13 casi più il file troncato: 37, 2^40,
  oltre 2^63, «36» testo, 35,5, `null`, 0, −3, un negativo che con la lettura a 32 bit diventava 36, assente,
  intestazione di un altro gioco, senza stato, contenuto alterato. Ognuno ha il suo `SaveProblem`, le sue parole e il
  file intatto; nessuno viene letto come formato 36.
- **Valori obbligatori.** Scenario e data di gioco sono obbligatori a ogni formato (1, 26, 36 verificati). I blocchi
  opzionali seguono la regola del loro passo (matrice).
- **Garanzie di 4.1** mantenute: `complete_load` non è cambiata; restano id ripetuti, dimensione, scrittura durevole e
  partita attiva protetta. Le suite 4.1 passano (sezione J).

## G. Conservazione dei dati

Verificato per ogni formato dalla matrice, contro la partita di partenza:

| Dato | Formati in cui è verificato |
|---|---|
| data, seme, giocatore, id e contatore degli eventi programmati, registro | 1–36 |
| proprietario di ogni provincia (2934), numero di nazioni | 1–36 |
| controllore di ogni provincia | 18–36 (17 → 18 chiude per regola i controlli senza guerra) |
| eserciti: id, proprietario, provincia, numero di reggimenti, contatore | 3–36 |
| personaggi e contatore | 9–36; 6–8 tutti tranne le persone politiche (R2) |
| sovrano di ogni corte, numero di trattati | 6–36 |
| tesori | 16–36 all'unità; 10–15 tesoro + denaro privato all'unità (R4); 1–9 entro lo 0,1 % (R3) |
| identità degli Stati | 30–36 |
| cronologia (numero di eventi) | 34–36 |
| piani strategici | 36 |
| checksum dello stato | 36 |

Altri dati già coperti dai test di dominio sui formati 34, 35 e 36: araldica (`HeraldryEvolution.P10_I36`, U37 per il 30),
cronologia (`Chronicle37.Format34…`), percorsi (`Continuity37B.AFormat34…`), piani e relazioni
(`Continuity38.AFormat35…`), ribellioni, guerre e trattati (4.1, sezione H). Il generatore casuale non ha stato da
salvare (`Rng::stream`): basta il seme, verificato.

## H. Determinismo e continuità

- **Due letture indipendenti dello stesso file** (test L): stesso stato JSON, stesso checksum, stessi avvisi, per tutti
  i 36 formati.
- **Continuità** (test M): 30 giorni dopo ciascuna lettura, stesso checksum e stessa cronologia, per tutti i 36
  formati.
- **Andata e ritorno** (test K): fixture del 26 e sintetica del 5 caricate, salvate nel formato 36 e ricaricate senza
  passi; stesso stato, stesso checksum, stessa partita dopo 30 giorni.
- **Partita mai migrata:** il formato 36 dà il checksum della partita di partenza.

## I. Performance

Build Release pulita; `SaveCompatibilityBench.LoadsByFormat`, 5 esecuzioni per caso, mediana (minimo–massimo) in ms.
Le fixture sintetiche vengono dalla stessa partita (`world_1444`, 45 giorni): un formato più vecchio pesa meno perché
contiene meno blocchi. La fixture del 26 è dello scenario `demo_1444`, molto più piccolo, e non si confronta
direttamente con le altre.

| Caso | Formato | Passi | File MB | Solo catena | `load_save` intero | `complete_load` |
|---|---:|---:|---:|---:|---:|---:|
| sintetico 36 | 36 | 0 | 10,6 | < 0,05 | 489 (473–553) | 5,6 (5,3–7,9) |
| sintetico 35 | 35 | 1 | 10,5 | < 0,05 | 482 (474–524) | 5,5 (5,1–6,2) |
| sintetico 34 | 34 | 2 | 10,5 | < 0,05 | 475 (467–496) | 5,3 (5,1–5,7) |
| fixture 26 (demo) | 26 | 10 | 0,4 | < 0,05 | 8,7 (8,5–25) | 0,6 (0,6–0,7) |
| sintetico 10 | 10 | 26 | 8,2 | 0,2 (0,2–0,2) | 228 (222–230) | 25 (24–26) |
| sintetico 1 | 1 | 35 | 0,5 | 0,2 (0,2–0,2) | 23 (22–24) | 429 (423–435) |

Lettura:
- **La catena costa meno di un millisecondo** anche con 35 passi: i passi aggiunti dalle fasi recenti cambiano solo il
  numero di formato, quelli vecchi toccano blocchi piccoli. Il registro non aggiunge un costo misurabile: il formato 36
  non attraversa alcun passo, e 489 ms contro 475–482 dei formati 34–35 sono rumore (gli intervalli si sovrappongono).
- Il tempo di `load_save` segue la dimensione del file, non il numero di passi.
- Per i formati molto vecchi pesa `complete_load`: corti, personaggi, politica, mercati ed economie private vengono
  costruiti all'installazione (429 ms per il formato 1). È il costo previsto delle ricostruzioni R1–R8, pagato una volta.

**Memoria di picco: non misurata per formato.** Il banco gira nel processo dei test e il picco del processo
mescolerebbe i casi. Il picco di un caricamento del formato 36 è quello della fase 4.1 (509 MB con salvataggio e
ricaricamento di una partita da 5 anni, sezione K di quel rapporto); i formati più vecchi hanno file più piccoli.

## J. Test

Verifiche finali, dopo l'ultima modifica, una dopo l'altra (mai in parallelo):

| Configurazione | Build | Test eseguiti | Passati | Saltati | Falliti | Disattivati |
|---|---|---:|---:|---:|---:|---:|
| CI (`build/ci`, `--clean-first`) | 890 passi, uscita 0 | 1723 (249 suite) | 1711 | 12 | 0 | 0 |
| Release (`build/release`, `--clean-first`) | 890 passi, uscita 0 | 1723 (249 suite) | 1711 | 12 | 0 | 0 |

Rispetto a 4.1 (1716 test, 11 saltati): +7 test di `test_save_compatibility.cpp` (6 test più il benchmark, che è
saltato). Nessun test disattivato o tolto. Warning: 10 per build, tutti in codice di terze parti (SDL3, googletest).

I 12 test saltati partono solo con una variabile d'ambiente:
- `SaveCompatibilityBench.LoadsByFormat` (nuovo, `AETERNUM_P42_BENCH`): eseguito a parte, sezione I;
- `SaveFoundationBench` e altri 8 benchmark: `bench_rebellion_balance`, `bench_strategy`, `bench_chronicle`,
  `bench_diplomacy`, `bench_territory`, `bench_heraldry`, `bench_state_formation`, `bench_rebellion`;
- `Continuity37B.ProbeFirstDivergenceAfterLoading`: diagnostica;
- `Grib.ReadsARealEra5FileWhenOneIsGiven`: serve un file ERA5 esterno.

Durata delle suite: Release 1268 s. La suite CI risulta di 55.283 s perché il PC è andato in sospensione durante la
notte (iniziata alle 17:47 del 9 dicembre, finita alle 09:08 del 10). Il risultato è valido, la durata no.

Prove in `artifacts/phase-4.2/`: log delle due suite, log e JSON del benchmark, lo script che ha trasformato la catena in
registro (`p42_registry.js`) e quello che genera la matrice (`p42_matrix.js`).

Test nuovi: `tests/test_save_compatibility.cpp`, con 6 test più 1 benchmark condizionato. Il test di continuità lunga
(`AETERNUM_CONTINUITY_LONG=1`) non è stato rieseguito in questa fase: `complete_load` e il formato 36 non sono cambiati.

| Brief | Test |
|---|---|
| A formato corrente | matrice, formato 36 (nessun passo, checksum uguale) |
| B formati precedenti | matrice, 1–35 |
| C catena completa | matrice, formato 1 (35 passi) |
| D determinismo | matrice, seconda lettura |
| E file originale | matrice; fixture 26; test del fallimento |
| F migrazione fallita | `AStepThatFailsInTheMiddleOfTheChain…` (simulata e reale) |
| G partita attiva | stesso test: checksum della partita in corso invariato |
| H formato futuro | `NewerInvalidAndMissingFormats…` (37, 2^40, oltre 2^63) |
| I corruzione | stesso test (intestazione, contenuto alterato, troncato) + 4.1 |
| J valori mancanti | `RequiredValuesAreRequiredAtEveryFormat` + matrice |
| K andata e ritorno | `AnOlderSaveSavedAgainIsOfTheCurrentFormat…` |
| L ripetibilità | matrice, seconda lettura |
| M continuità | matrice, 30 giorni da entrambe le letture |
| registro | `TheRegistryHasOneStepPerFormatInOrder` |

## K. Problemi residui

1. **Fixture sintetiche.** Solo il 36 (gioco attuale) e il 26 (fixture controllata) sono file scritti da un gioco; gli
   altri sono derivati con `down`. I campi aggiunti più tardi dentro blocchi già esistenti restano nel file (D.2).
   Consiglio: da questa fase, a ogni nuovo formato conservare in `tests/fixtures/saves` un piccolo salvataggio del
   formato che si lascia, scritto dal gioco di allora (per esempio dello scenario `demo_1444`, 0,4 MB).
2. **Formati 1–15 e 1–9.** Il tesoro letto non è quello del file: una parte passa all'economia privata (R4) e, sotto il 10,
   c'è l'arrotondamento della conversione (R3). È il comportamento delle migrazioni di allora, conservato; la somma è
   verificata.
3. **Un checksum diverso al formato corrente resta un avviso** (riserva di 4.1, invariata).
4. **POSIX non provato** (riserva di 4.1, invariata).
5. **Nessun test automatico del log tecnico del gioco.** `describe_migration` è chiamata da `finish_load`, che si prova
   solo con il gioco (riserva 4.1/5).

## L. Preparazione alle fasi successive

Le fasi 4.3 e 4.4 non sono definite nel brief di 4.2 oltre all'elenco «interfaccia Salva/Carica, browser, slot,
eliminazione, autosalvataggi, rotazione, catalogo delle campagne» (4.3–4.8). Pronti:

| Componente | Per |
|---|---|
| `list_saves` / `read_save_info` con `SaveProblem` (ora anche `MigrationFailed`) e `meta.migrated_from` | browser e slot: mostrare «formato N, convertito al caricamento» o perché non si apre |
| `SaveMeta::migration` + `describe_migration` | dettaglio tecnico di un salvataggio nel browser |
| `kOldestSaveFormat`, `save_migrations()` | messaggio «questa versione legge dal formato 1 al 36» |
| `NewerFormat` con l'azione consigliata | messaggio per i salvataggi di versioni future |
| `save_text` + `write_save_text`, `SaveMeta::kind` (4.1) | autosalvataggi e rotazione |
| `fail_migration_at`, `inject_write_fault` | test delle fasi successive |

## M. Tempo effettivo

Misurato dagli orari dei file, non stimato:
- lettura del brief, audit e progettazione: dall'arrivo del brief alla copia di sicurezza di `save.cpp`, alle 17:17
  (circa 25 minuti, non misurati con precisione: l'ora di arrivo del brief non è registrata);
- implementazione del registro e della diagnostica: 17:17–17:25;
- test della matrice, fixture e correzioni: 17:25–17:40, inclusi 2 giri della matrice (174 s e 177 s);
- verifiche finali: dalle 17:40 del 9 dicembre alle 09:36 del 10, con la sospensione notturna del PC in mezzo. Tempo di calcolo
effettivo stimato dalle durate note: build CI pulita circa 7 minuti (17:40–17:47), build Release circa 7 minuti (09:08–09:15), benchmark meno di un
minuto, suite Release 21 minuti (1268 s).

Più del previsto: la fixture del formato 8 (persone politiche) e la regola dei tesori dei formati ≤ 15. Non erano
difetti del gioco, ma bisognava capirli prima di scrivere le attese giuste.
