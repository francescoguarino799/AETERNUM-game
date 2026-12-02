# Fase 2.12.1 — prestazioni: verifica e chiusura documentale

## 1. Condizioni

| Voce | Valore |
|---|---|
| Hardware | Intel Core i7-12700, 15,7 GB; Intel UHD Graphics 770, driver 32.0.101.7084, OpenGL 3.3.0 (l'unica GPU); schermi a densità 1 |
| Finestra | 1920×1080 nascosta, scala 100 %, `--no-vsync`, seme 1444 |
| Partita | Impero ottomano, 300 giorni simulati prima delle misure, tre guerre (Ungheria, Castriota, Karaman) |
| Script | `artifacts/phase-2.12/scripts/s212_panel.txt`, gli stessi fotogrammi della 2.11 e della 2.12 |
| Calendario | a partita in corso con `bench clock on`: il calendario avanza fra i fotogrammi per il tempo reale, come nel gioco. Non si usa `wait` al posto di `tick`; i giorni simulati sono nella tabella |
| Campioni | 300 fotogrammi per scena, dopo 20 di riscaldamento |
| Ripetizioni | 3 giri. In ogni giro si alternano il binario finale della 2.12 (baseline, copiato prima di ricompilare), il finale della 2.12.1 e lo stesso finale con il modello intero (`card cache whole`, come nella 2.10) |

Lo script è `artifacts/phase-2.12.1/scripts/bench2121.sh`. I log sono in `artifacts/phase-2.12.1/benchmarks/local/`. Le
tabelle complete, compresi fotogramma intero, memoria e GPU, sono in `benchmarks/summary.md`
(`summarize_bench2121.js`).

Durante il primo giro sono girati in parallelo script leggeri: richieste di rete agli archivi, decodifica di poche
immagini, una tavola di miniature. Il confronto resta alla pari, perché i binari si alternano dentro ogni giro; i valori
minimi e massimi dei giri sono riportati.

## 2. Pannello della nazione (CPU per fotogramma, ms; media di 3 giri)

| Scena | Binario | Durata per giro (s) | Giorni | p50 | p95 (giri) | p99 | massimo (giri) |
|---|---|---|---|---|---|---|---|
| ferma, panoramica | 2.12 | 13,7 | 0 | 1,25 | 3,51 (2,19–4,77) | 6,69 | 9,71 (6,91–14,73) |
| ferma, panoramica | 2.12.1 | 13,2 | 0 | 1,18 | 2,58 (2,44–2,80) | 5,77 | 7,49 (6,94–8,11) |
| ferma, Guerra | 2.12 | 13,8 | 0 | 1,51 | 6,92 (6,75–7,14) | 7,54 | 9,11 (8,63–9,92) |
| ferma, Guerra | 2.12.1 | 13,3 | 0 | 1,47 | 6,97 (6,76–7,12) | 7,64 | 8,28 (7,72–8,94) |
| ferma, scheda 5 | 2.12 | 15,2 | 0 | 2,14 | 6,63 (6,06–7,55) | 7,97 | 13,30 (8,28–20,20) |
| ferma, scheda 5 | 2.12.1 | 13,6 | 0 | 2,18 | 5,96 (5,92–6,01) | 7,45 | 8,47 (7,94–9,31) |
| **in corso, Guerra** | 2.12 | 15,4 | 147 | 2,71 | **7,92** (7,80–8,13) | 8,92 | 11,33 (9,93–14,08) |
| **in corso, Guerra** | 2.12.1 | 15,8 | 151 | 3,07 | **8,15** (7,68–8,70) | 9,42 | 11,08 (9,99–12,41) |
| in corso, Guerra | modello intero (2.10) | 16,6 | 159 | 4,73 | 17,12 (16,92–17,39) | 19,32 | 21,47 (18,62–23,14) |

## 3. Barra superiore (CPU della cornice per fotogramma, ms; media di 3 giri)

| Scena | Binario | media | p95 | p99 (giri) | massimo (giri) |
|---|---|---|---|---|---|
| **in corso, pannello chiuso** | 2.12 | 0,77 | 1,80 | **2,89** (2,51–3,30) | 5,13 (3,90–6,27) |
| **in corso, pannello chiuso** | 2.12.1 | 0,69 | 1,51 | **2,53** (2,25–2,68) | 3,32 (2,62–3,76) |
| in corso, pannello chiuso | modello intero (2.10) | 1,02 | 1,81 | 15,25 (13,94–16,34) | 19,47 (16,26–22,26) |
| in corso, Guerra | 2.12 | 0,72 | 1,54 | 2,50 | 2,94 |
| in corso, Guerra | 2.12.1 | 0,70 | 1,50 | 2,48 | 3,07 |
| ferma, Guerra | 2.12 | 0,70 | 1,50 | 2,49 | 6,34 |
| ferma, Guerra | 2.12.1 | 0,65 | 1,22 | 2,38 | 4,16 |

## 4. Confronto con quanto dichiarato nella 2.12

| Dichiarazione della 2.12 | Verifica nella 2.12.1 |
|---|---|
| Barra p99, pannello chiuso: 8,70 → 2,30 ms | **Confermata.** Il 2,30 della 2.12 diventa 2,89 con lo stesso binario in questa sessione e 2,53 con il finale. Il modello intero, come prima della 2.12, dà 15,25: il vantaggio resta. Il valore 8,70 era la baseline di partenza della 2.12; in questa sessione l'analogo è il modello intero (15,25), che però non è lo stesso binario |
| Pannello p95 < 8 ms in ogni scena | **Non confermata in modo stabile.** In questa sessione la scena «in corso, Guerra» dà 7,92 (2.12) e 8,15 (2.12.1); singoli giri fino a 8,70. Le due medie stanno dentro il rumore fra i giri, ma la soglia degli 8 ms non tiene in tutte le sessioni |
| Scheda Guerra in corso: 7,11 → 7,26, obiettivo −25 % non raggiunto | Confermata: nessuna riduzione (§ 5) |
| Correttezza: `card check` uguale | Confermata: i titoli della barra e il modello a parti sono uguali al modello costruito da capo in ogni verifica delle regressioni e delle immagini (rapporto, § 4) |

Il rapporto della 2.12 dava le medie dei p95, ma non il numero di campioni né la durata. Per la barra dava solo p99 e
massimo. Le tabelle qui sopra danno tutti i valori richiesti.

## 5. Scheda Guerra: il calcolo ripetuto sul mondo intero

Tempi per sezione nella scena «in corso, Guerra», media dei giri: guerre e occupazioni 1,26–1,50 ms, trono 1,18–1,32,
negoziato 1,90–2,15; il resto è sotto 0,04. I valori sono uguali nella 2.12 e nella 2.12.1.

Le chiamate sono state seguite nel codice, in sola lettura. Per l'Impero ottomano, che ha 3 guerre e 3 nemici, una
costruzione della parte Guerra scorre **tutte le 2934 province 29 volte**:

| Origine (livello di gioco) | Funzione di `src/sim/` | Giro sulle province per chiamata | Chiamate |
|---|---|---|---|
| `add_war_tab` (`src/game/economy_card.cpp:458`), una per guerra | `war_score` (`diplomacy.cpp:282`) | 1 | 3 |
| `add_war_tab`: elenco delle occupazioni | (livello di gioco) | 1 | 1 |
| trono (`war_card.cpp:157`), se la corona è rappresentata | `throne_pressure` → `occupied_share` (`succession.cpp:50`) | 1 | 1 |
| | `throne_pressure` → `worst_war` → `war_score`, una per nemico | 1 | 3 |
| negoziato (`war_card.cpp:167`), per nemico | `negotiating_score` → `war_score` | 1 | 3 |
| | `negotiating_score` → `goal_progress`: per le guerre dello scenario (obiettivo «unstated») nessun giro | 0 | — |
| negoziato (`war_card.cpp:170`), per nemico, due direzioni | `war_resolve` → `occupied_share` (`war_peace.cpp:62`) | 1 | 6 |
| | `war_resolve` → `realm_development` (`military.cpp:1696`), due per chiamata | 1 | 12 |
| **Totale** | | | **29** |

### Duplicati

- **`war_score`**: 9 chiamate per 3 coppie diverse, ognuna calcolata 3 volte (guerre, trono, negoziato) con risultato
  identico.
- **`occupied_share`**: 7 chiamate per 4 Stati; quella dell'Impero ottomano 4 volte. Esiste in due copie, in
  `succession.cpp` e in `war_peace.cpp`, scritte diversamente ma con lo stesso valore: entrambe portano a 1 lo sviluppo
  mancante o nullo.
- **`realm_development`**: 12 chiamate per 4 Stati; quella dell'Impero ottomano 6 volte.
- **`men_under_arms`** e `enemies_of` scorrono gli eserciti e le relazioni, non le province; sono più leggere.

`war_overview.cpp:32` (il pannello delle guerre a sinistra) chiama a sua volta `negotiating_score` per ogni nemico: un
altro giro per guerra, quando quel pannello è aperto.

### Perché il livello di gioco non può rimediare

I 29 giri sono dentro le funzioni della simulazione. Per condividerli bisognerebbe passare a quelle funzioni risultati
già calcolati, cioè cambiarne la firma, oppure riscriverne le formule nel livello di gioco. Una copia delle formule
divergerebbe con la prima modifica alla simulazione. **`src/sim/` non è stato toccato.**

### Proposta tecnica per la fase autorizzata (non eseguita)

1. In `src/sim/` (per esempio `war_peace.cpp`), una struttura di totali per titolare calcolata **in un solo giro**
   sulle province:
   - sviluppo per titolare, in due varianti: `development_of` con minimo 1, e quello grezzo di `realm_development`;
   - sviluppo occupato per titolare;
   - sviluppo di ogni titolare tenuto da ogni controllore: le coppie titolare→controllore che `war_score` usa.
2. `war_score`, `occupied_share` (le due copie) e `realm_development` leggono i totali invece di scorrere le
   province, con formule **identiche**. Un test confronta i valori vecchi e nuovi su tutte le coppie in guerra in una
   partita del 1444 dopo 300 giorni.
3. **Validità dei totali**: ricalcolati quando cambiano titolare o controllore di una provincia oppure lo sviluppo. Le
   chiavi sono già nella simulazione (`s.changes.owners`, il giorno); in alternativa, una costruzione del pannello
   calcola i totali una volta e li passa alle funzioni con un parametro facoltativo, che non cambia il comportamento
   della simulazione.
4. **Effetto atteso**: da 29 giri a 1 per costruzione, cioè circa 4 ms in meno su 4,5 per l'Impero ottomano. È la sola
   via verso l'obiettivo del −25 % del p95 a partita in corso, che con 8 ms di p95 e 4,5 ms di scheda Guerra è
   raggiungibile. Anche il turno della simulazione, che usa le stesse funzioni per l'IA, ne beneficerebbe.

## 6. Freschezza e correttezza della barra

Il miglioramento della barra (2.12) non riusa dati vecchi. I titoli sono calcolati quando servono, con le stesse
condizioni dei costruttori delle schede (`game::has_*_tab`), che i costruttori usano anche per sé stessi. Il test
`Politics.TheTabPredicatesSayExactlyWhenTheBuildersAddTheirTabs` lo verifica sulle 300 nazioni. `card check` confronta i
titoli con il modello costruito da capo in ogni script delle regressioni e delle immagini (rapporto, § 4).

L'insegna provvisoria aggiunta in questa fase è una texture per Stato, creata una volta e tenuta in memoria (48×32 px).
Non ha costi misurabili: barra e fotogramma intero sono uguali o migliori della 2.12 nelle stesse scene.

## 7. GPU e densità 2

Le scene GPU 1–11 sono state misurate in 3 giri sul binario finale (tabella in `benchmarks/summary.md`). Frame GPU
28,4–37,7 ms, interfaccia 0,15–0,61 ms in media, come nella 2.12. Una seconda GPU e uno schermo a densità 2 non ci sono:
non misurati.
