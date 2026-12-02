# Fase 1.6: telemetria delle decisioni e analisi delle cause

## 1. Sintesi

**Ora il laboratorio sa dire perché l'IA decide, oltre a che cosa succede.**
- Una telemetria opzionale registra ogni decisione di investimento, guerra, pace, alleanza e indipendenza, con l'esito, il motivo e i valori su cui l'IA ha deciso.
- Registra anche i conti mensili di ogni Stato.
- Non cambia il mondo. Con e senza telemetria checksum e file delle corse coincidono byte per byte, in tre seed su 100 anni e in quattro corse da 20 anni.

**Le quattro criticità hanno una causa verificata nel codice e nei dati di tre seed:**

| Criticità | Evidenza osservata | Causa verificata | Causa probabile | Dati mancanti |
|---|---|---|---|---|
| **A. Sviluppo** | Dopo il primo arresto (1476–1511) il 98,5% dei rifiuti è per il rientro oltre 240 mesi. Nel 1543 rientrano solo 3–13 province su 1707 | Il prezzo di un punto cresce del 50% per livello sopra 3: dal 5 il rientro supera i 240 mesi (A1). Le province del controllo di scenario non si investono mai (A5) | — | Il rientro per singola provincia nel tempo è nel censimento decennale, non mese per mese |
| **B. Tesorerie** | Il 99,6% degli Stati chiude ogni anno in attivo. Si spende il 68% delle entrate. I tesori del mondo passano da 6.480 a 348.040 d.c. in un secolo | Finiti gli investimenti, l'IA economica non ha altro impiego del denaro (B1) | Il quartile più ricco spende in guerra il 2,8% delle entrate, gli altri il 17% (B2) | Movimenti del tesoro fuori dal registro mensile, uno per uno |
| **C. Territorio** | L'annessione non è mai considerata (99–126 paci per seed). Vassalize è l'obiettivo più frequente. Il 77% dei bersagli è scartato per l'opinione troppo alta | L'IA non costruisce mai una richiesta di annessione (C1). Vassalize nasce dalla regola «4 volte lo sviluppo» (C2). Si cede terra solo per guerre di conquista, se l'attaccante la occupa (C3) | Il seed 7 cede di più per più guerre di conquista e più liberazioni (C5) | Perché l'opinione è così alta: le sue componenti non sono registrate |
| **D. Alleanze** | 0 alleanze finite su 39–43 per seed. Oltre 40.000 mesi di alleanza, nessuno valutato per lo scioglimento. Blocchi di guerra per alleanza ×3,1–×3,6 in un secolo | Nessuna procedura dell'IA valuta la fine di un'alleanza (D1). Le alleanze impediscono la guerra (D2) e continuano a nascere fino al massimo (D3) | — | Motivo della creazione oltre il punteggio delle opinioni |

**Tre risultati non previsti:**
1. **La regola «la provincia meno sviluppata è il rientro migliore» non sempre vale (A2).** Lo è nel 99,5–100% dei censimenti: l'effetto è marginale.
2. **Le grandi potenze inattive non hanno bersagli.** Il motivo dominante è quasi sempre l'opinione troppo alta. Per gli Hafsidi sono le alleanze; lo shogunato Ashikaga non ha alcun vicino terrestre.
3. **Delhi, l'Ungheria e gli Yuan sprecano il loro turno di investimento.** La provincia meno sviluppata è quella occupata dal controllo di scenario: l'IA la sceglie, l'investimento fallisce e nessun'altra entra nell'orizzonte.

**Il motore ha ricevuto solo modifiche di registrazione.** Nessuna soglia, regola, decisione o sorteggio è cambiato (§4, §16).

## 2. Baseline iniziale

| Voce | Atteso | Verificato prima di modificare |
|---|---|---|
| Commit, branch | `68796ca`, main | `68796ca`, main |
| Git | 258 voci (83 M, 175 ??), niente in stage | 258 (83 M, 175 ??), 0 in stage |
| Save format | 26 | 26 |
| Test JS | anomaly 43, report 22, validation 12 | 43, 22, 12 |
| CI e Release | 1281 superati, 1 saltato | Rieseguiti a fine fase (§15) |

## 3. Architettura

```
 decide()  think()  open_war_record()  build_demands()       ← le decisioni dell'IA, invariate
     │        │            │                  │
     └────────┴──── if (s.telemetry) note / event(...) ───┘   ← solo con --telemetry; legge, non decide
                               │
     lab: observe() ogni giorno (conti del mese)  ·  close_year() → telemetry.jsonl
                               │
 telemetry.js  → decisions/ (riepiloghi, motivi, flussi, censimento, potenze, cause)
               → root_cause_catalog.json → stato di ogni causa, per seed e tra seed
 report.js     → sezione 13 dei report quando la corsa ha la telemetria
```

**Come resta inerte:**
- `GameState::telemetry` è un `shared_ptr` nullo per difetto, come `war_stats` e `logistics_stats`: non salvato, fuori dal checksum, letto da nessuna regola.
- Ogni chiamata della telemetria segue la decisione, già presa, e riceve i valori che la decisione ha usato.
- I sorteggi restano dove erano e alle stesse condizioni. Dove un'espressione `a && rng.range(...)` è stata spezzata per sapere quale ramo si è preso, il sorteggio avviene esattamente nei casi di prima (§4).
- La telemetria non entra nell'identità dell'esperimento (`config_key`). Così una corsa con e una senza telemetria sono «lo stesso esperimento», e il controllo dei checksum della fase 1.5 (TEC-CHK) le tratta come tali: una differenza sarebbe un errore critico.

**Nessuna seconda implementazione delle regole.** Il censimento degli investimenti chiama le stesse funzioni della decisione (`investment_cost`, `development_gain`), in sola lettura.

## 4. Punti del motore strumentati

| Punto | File e funzione | Che cosa registra |
|---|---|---|
| Investimenti | `src/sim/ai.cpp` `decide` | Per Stato e mese: bloccato dal debito; respinto per riserva, guadagno nullo o rientro oltre l'orizzonte; eseguito; fallito (occupata, al massimo); province non considerate dopo l'arresto della lista |
| Censimento | `src/sim/ai.cpp` `payback_census` | Nel dicembre prima di ogni rilevazione decennale: per ogni provincia costo, guadagno, rientro, fascia di orizzonte (240/300/360/480/720), se pagabile. Per Stato: se la prima provincia esaminata rientra, se ne rientra un'altra, se nessuna |
| Alleanze | `src/sim/diplomacy.cpp` `think` | Cercata e stretta; nessun candidato; sorteggio non uscito; limite raggiunto; non considerata in guerra |
| Indipendenza | `src/sim/diplomacy.cpp` `think` | Contento, troppo debole, instabile, sorteggio, dichiarata |
| Guerra: Stato | `src/sim/diplomacy.cpp` `think` | Instabile, tesoro insufficiente, crisi interna, in guerra, unione personale, nessun bersaglio, sorteggio, dichiarata |
| Guerra: bersaglio | `src/sim/diplomacy.cpp` `think` | Per vicino: patto, tregua, legame (con il tipo di relazione), stesso sovrano, alleato, opinione troppo alta, rischio, non perseguibile, idoneo |
| Obiettivo di guerra | `src/sim/war_peace.cpp` `open_war_record` | L'obiettivo e i due sviluppi confrontati dalla regola del vassallaggio |
| Clausole di pace | `src/sim/war_peace.cpp` `build_demands` | Ogni clausola tentata (scelta, oltre il bilancio, termini non validi); annessione non considerata; cessione non considerata per obiettivo, per difensore vincitore, per nessuna provincia tenuta |
| Conti | `DecisionTelemetry::observe`, dal laboratorio | Il `Ledger` di ogni mese, voce per voce; tesoro a inizio e fine anno; mesi di ogni alleanza in vigore |

**Ordine e sorteggi, controllati riga per riga:**
- **Investimenti:** il ciclo esegue gli stessi controlli nello stesso ordine; si aggiunge solo un contatore.
- **Alleanze e guerre:** `if (!x.empty() && rng.range(...) < p)` è diventato `const bool drawn = !x.empty() && rng.range(...) < p; if (drawn) ...`. Stessa valutazione in corto circuito.
- **Indipendenza:** `if (stab < 0 || rng.range(...) >= p) continue;` è diventato due `if` nello stesso ordine; il sorteggio avviene solo se il primo è falso.

**File nuovi:**
- `src/sim/decision_telemetry.hpp`, `src/sim/decision_telemetry.cpp`.

**Modifiche alle sole registrazioni:**
- `src/sim/simulation.hpp`: il puntatore;
- `src/sim/lab.hpp` e `src/sim/lab.cpp`: opzione `--telemetry`, rifiutata con `--resume`;
- `src/CMakeLists.txt`.

## 5. Schema della telemetria

`telemetry.jsonl`, schema `aeternum-ai-telemetry/1`. La prima riga dichiara:
- lo schema e l'esperimento;
- gli esiti ammessi: `selected`, `rejected`, `not_considered`, `unavailable`, `deferred`, `blocked`, `executed`, `failed`, `census`;
- l'unità del denaro (millesimi di d.c., come `income_dc`);
- che cosa non è registrato.

| Tipo | Campi |
|---|---|
| `tally` | anno, `partial`, Stato, sottosistema, decisione, esito, motivo, numero di volte, primo caso (data, soggetto, valori), minimo, massimo e somma di ogni valore |
| `event` | data, Stato, sottosistema, decisione, esito, motivo, soggetto, valori |
| `ledger` | anno, Stato, mesi, le 12 voci del `Ledger`, entrate, uscite, saldo, tesoro iniziale e finale |
| `alliance` | anno, coppia, mesi in vigore, `dissolution: not_considered / no_ai_procedure` |

**I codici di motivo** sono quelli che il codice verifica davvero, per esempio:
- `payback_exceeds_horizon`, `insufficient_treasury`, `occupied`, `monthly_limit_reached`, `stopped_at_least_developed`;
- `opinion_too_high`, `risk_too_high`, `bond:alliance+vassal`, `non_aggression_pact`, `truce`, `cannot_prosecute`;
- `no_rule_proposes_annex`, `goal_vassalize`, `over_budget`, `invalid_terms`;
- `chance_not_drawn`, `junior_in_personal_union`, `no_ai_procedure`.

Nessun motivo è dedotto: dove il codice usa un testo (i rifiuti di `can_declare_war`), il codice viene da quel testo.

**Volume:**
- circa 71 MB per 100 anni (15 MB per 20), tutto aggregato per anno e Stato;
- gli eventi uno per uno sono solo le decisioni che cambiano il mondo;
- il censimento è decennale: annuale avrebbe triplicato il file.

**Un anno della telemetria** contiene i dodici turni mensili che si chiudono in esso, dal 2 gennaio al 1° gennaio successivo. L'ultimo anno di una corsa interrotta è marcato `partial`.

## 6. Arresto dello sviluppo (A)

Metodo: telemetria di `decide` e censimento decennale. Seed 1444, 7, 125, dal 1444 al 1544. Primo arresto: 20 anni senza un anno con 5 punti (ECO-DEV-W).

**Decisioni di investimento, seed 1444, per decennio:**

| Decennio | Eseguiti | Rientro oltre 240 mesi | Riserva insufficiente | Provincia occupata |
|---:|---:|---:|---:|---:|
| 1444 | 964 | 1.820 | 28.296 | 43 |
| 1454 | 977 | 20.007 | 10.095 | 246 |
| 1464 | 414 | 28.594 | 2.072 | 574 |
| 1474 | 114 | 30.328 | 638 | 985 |
| 1484 | 4 | 30.692 | 384 | 1.212 |
| 1504 | 1 | 30.599 | 480 | 840 |
| 1534 | 2 | 30.608 | 470 | 857 |

**Censimento, seed 1444:** province che rientrerebbero entro ogni orizzonte (su circa 1.700 province possedute investibili).

| Anno | ≤ 240 mesi | ≤ 300 | ≤ 360 | ≤ 480 | Entro 240 e pagabili |
|---:|---:|---:|---:|---:|---:|
| 1444 | 1.451 | 1.586 | 1.672 | 1.672 | 0 |
| 1453 | 1.041 | 1.607 | 1.695 | 1.703 | 259 |
| 1473 | 110 | 1.479 | 1.699 | 1.702 | 73 |
| 1483 | 15 | 1.521 | 1.700 | 1.705 | 1 |
| 1543 | 13 | 1.478 | 1.675 | 1.707 | 0 |

**Risposte alle domande del brief:**

| Domanda | Risposta, con il dato |
|---|---|
| Il limite dei 240 mesi è il motivo principale? | **Sì.** Dopo il primo arresto è il motivo del 98,5% dei rifiuti (183.720 contro 2.750 per la riserva, seed 1444; 98,5% e 98,8% negli altri due) |
| Quante province avrebbero un investimento valido con un altro orizzonte? | Nel 1543: 3–13 entro 240 mesi; 1.478–1.504 entro 300; 1.667–1.675 entro 360; tutte entro 480 |
| Il capitale c'è quando l'investimento viene valutato? | **Sì, sempre**, quando il motivo è il rientro: il codice controlla la riserva prima del rientro, quindi un rifiuto per rientro ha già superato la riserva. Prima dell'arresto la riserva conta (28.296 rifiuti nel primo decennio); dopo, quasi mai |
| Redditività, costo, selezione o frequenza? | **Costo crescente con il livello** (A1). La selezione (A2) conta nello 0–0,5% dei censimenti. La frequenza (un investimento al mese, A4) quasi mai: il limite è raggiunto 10–27 volte su oltre 100.000 decisioni dopo l'arresto |
| Le province a 5 sono escluse perché al massimo, o confuse? | **Non sono al massimo:** nessuna provincia raggiunge `development_max` (0 nel censimento). Sono escluse dal rientro: dal livello 5 il prezzo vale 288 mesi di guadagno nominale. Poche eccezioni a 239 mesi (Champa, Firenze, Venezia), dove il guadagno effettivo supera il nominale per le tasse; e alcune province a 4 oltre l'orizzonte per guadagni più bassi |

**La provincia meno sviluppata non è sempre la migliore (A2).** In 4 censimenti di Stato del seed 7 e 15 del seed 125 la prima esaminata supera l'orizzonte mentre un'altra lo rispetta. Per la regola `break` l'investimento non avviene. Sono casi rari: lo 0,14% e lo 0,53% dei censimenti; nessuno nel seed 1444.

## 7. Accumulo delle tesorerie (B)

Metodo: i `Ledger` mensili sommati per anno e Stato. Gli investimenti vengono dagli eventi. Il resto è derivato e dichiarato come tale.

**Seed 1444, tutto il mondo, d.c. per anno:**

| Anno | Entrate | Uscite | di cui militari | Investimenti | Quota spesa | Stati in attivo | Tesori a fine anno |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1444 | 9.176 | 5.368 | 1.265 | 0 | 58,5% | 100% | 6.480 |
| 1484 | 11.790 | 7.753 | 1.769 | 22 | 66,0% | 99,6% | 126.433 |
| 1543 | 11.354 | 7.793 | 1.754 | 0 | 68,6% | 99,6% | 348.040 |

**Uscite del 1543 per voce:** corte 2.076, amministrazione 1.347, riscossione 1.355, manutenzione dello sviluppo 1.260, militari 1.754 (truppe, rinforzi, campagne, guerra), interessi 0. Le **tasse non riscosse** salgono da 387 a 2.325.

| Verifica | Risultato |
|---|---|
| Mancanza di investimenti | Sì: dal 1484 gli investimenti valgono 0–22 d.c. l'anno contro un avanzo di circa 3.500 |
| Assenza di guerre | In parte: il quartile più ricco (64 Stati, 686 mesi di entrate) spende in voci militari il 2,8% delle entrate; gli altri il 17% |
| Incapacità di spendere | **Sì, per costruzione:** l'IA economica ha tre soli impieghi (rimborsare, abbassare le tasse, investire), letti nel codice |
| Vincoli decisionali | L'orizzonte di 240 mesi chiude l'unico impiego |
| Insufficienza di meccaniche economiche | Nessun altro capitolo di spesa a scelta dell'IA esiste nel motore |

Lo stesso nei tre seed: quota spesa 68,6–68,9% nel 1543, tesori del mondo 337.615–348.082 d.c.

**Dati non disponibili:** prestiti, doni, riparazioni e riscatti uno per uno. La telemetria ne dà solo la somma, derivata come variazione del tesoro meno saldo e investimenti.

## 8. Guerre e conquiste (C)

**Le valutazioni di guerra, seed 1444, 103.602 in un secolo:**
- 91.397 senza alcun bersaglio idoneo (88%);
- 5.434 per instabilità;
- 3.515 per tesoro insufficiente;
- 1.443 non considerate per unione personale, 1.318 perché già in guerra;
- 406 rinviate dal sorteggio;
- 87 dichiarate.

**I vicini scartati:**

| Motivo | Seed 1444 | Seed 7 | Seed 125 |
|---|---:|---:|---:|
| Opinione troppo alta | 231.554 | 227.573 | 236.632 |
| Rischio troppo alto | 28.601 | 30.926 | 29.689 |
| Legame (alleanza, vassallaggio, unione) | 25.120 | 25.947 | 25.812 |
| Patto di non aggressione | 12.944 | 11.913 | 11.926 |
| Tregua | 2.059 | 2.391 | 1.566 |
| Non perseguibile | 1.349 | 744 | 1.992 |
| Idonei | 732 | 994 | 989 |

**Obiettivi di guerra calcolati dall'IA:**
- seed 1444: vassalize 42, rivendicazione 19, liberazione 16, conquista 8;
- seed 7: 51, 15, 16, 23;
- seed 125: 38, 16, 11, 7.

Ogni obiettivo vassalize ha lo sviluppo dell'attaccante almeno 4 volte quello del bersaglio (rapporto minimo 4,0–4,3). È la regola di `open_war_record` (C2). L'IA sceglie il vicino più debole idoneo, quindi spesso molto più piccolo di sé.

**Le paci, seed 1444, 99 richieste costruite:**

| Clausola | Esito |
|---|---|
| Annessione | **Non considerata 99 volte su 99.** Nessuna pace contiene annex nei tre seed. La clausola esiste e si valida, ma solo il pannello del giocatore la propone (`clause_options`, `war_card.cpp`) |
| Cessione | Non chiesta per l'obiettivo 63 volte (vassalize 41, liberazione 16, difesa di un alleato 4, dinastia 2); una volta perché ha vinto il difensore, una perché non teneva province. Oltre il bilancio 62. Scelta 43 |
| Vassallaggio | Scelto 13; non valido 19; oltre il bilancio 9 |
| Riparazioni | Scelte 92 |

| Domanda | Risposta |
|---|---|
| L'IA considera l'annessione? | **No.** Nessuna regola di `build_demands` la costruisce |
| È esclusa da una regola, un punteggio o una condizione? | Da una regola che manca: non è mai proposta, quindi non viene mai pesata |
| Valuta le cessioni? | Sì, ma solo per obiettivi di conquista e rivendicazione, e solo per le province che occupa |
| Perché vassalize? | Per la regola dei 4 volte lo sviluppo, unita alla scelta del vicino più debole |
| Rifiuti per incapacità militare o per vincoli diplomatici? | Soprattutto per l'opinione (77% dei vicini scartati), poi rischio (10%), legami (8%), patti (4%) |
| Il seed 7 è diverso per una decisione identificabile? | Probabile (C5): più obiettivi di conquista (23 contro 8 e 7) e più clausole territoriali scelte (82 cessioni contro 43 e 47; 60 liberazioni contro 1). Non è dimostrato che sia altro che il corso diverso delle guerre |

**Non registrato:** le componenti dell'opinione che la rendono così alta. È il prossimo punto da strumentare se si vuole spiegare il 77%.

## 9. Ciclo delle alleanze (D)

| Misura | Seed 1444 | Seed 7 | Seed 125 |
|---|---:|---:|---:|
| Coppie di alleati | 40 | 43 | 39 |
| Mesi di alleanza | 39.728 | 40.826 | 41.101 |
| Mesi valutati per lo scioglimento | 0 | 0 | 0 |
| Alleanze create | 38 | 41 | 37 |
| Alleanze finite | 0 | 0 | 0 |
| Volte in cui uno Stato ha il massimo di alleanze | 2.060 | 2.242 | 1.859 |
| Vicini bloccati da un'alleanza: primo e ultimo decennio | 727 → 2.612 | 739 → 2.538 | 814 → 2.523 |

**Classificazione richiesta:**
- **Mai valutata per lo scioglimento:** tutte. Non esiste una procedura che la valuti: `break_alliance` ha un solo chiamante, il pannello del giocatore (`economy_card.cpp:422`).
- **Valutata e mantenuta:** nessuna, perché nessuna è valutata.
- **Mantenuta per una condizione valida:** non applicabile.
- **Blocca una dichiarazione di guerra:** sì, e sempre di più (×3,1–×3,6).

Il problema nasce dall'**assenza di una procedura**, non da una procedura che non si attiva né da una regola che mantiene correttamente l'alleanza.

## 10. Grandi potenze inattive

Metodo: per ogni potenza e decennio, la prima classe che si applica, nell'ordine di `root_cause_catalog.json`:
1. subordinata;
2. senza ciclo decisionale;
3. attiva senza territorio;
4. valuta e rifiuta;
5. opportunità senza risorse;
6. attiva che investe;
7. priva di opportunità;
8. risorse senza decisioni.

Otto potenze, dieci decenni, tre seed.

| Potenza | Classe prevalente | Motivo dominante dei vicini scartati | Mesi di tesoro nel 1543 (seed 1444) |
|---|---|---|---:|
| Shogunato Ashikaga (ASH) | Priva di opportunità, 8 decenni su 10 | **Nessun vicino terrestre:** 396 valutazioni, tutte con 0 vicini | 293 |
| Ayutthaya (AYU) | Priva di opportunità; in un seed attiva | Opinione troppo alta | 359 |
| Hafsidi (HAF) | Priva di opportunità dal 1464 | **Alleanza:** l'unico vicino è un alleato, 40 volte su 40 a decennio | 406 |
| Khmer (KHM) | Priva di opportunità | Opinione; patti; nel seed 7 vassallaggi | 323 |
| Timuridi (TIU) | Priva di opportunità | Opinione (seed 1444); alleanza (seed 7 e 125) | 315 |
| Ottomani (OTT) | Attiva senza territorio nei seed 1444 e 7; priva di opportunità nel 125 | Opinione | 262 |
| Ungheria (UNG) | Priva di opportunità | Opinione | 186 |
| Francia (FRA) | Priva di opportunità dal 1464 | Opinione; poi alleanze e vassalli | 322 |

**Nei primi due decenni** queste potenze investono (classe «attiva che investe»). Dal 1464 circa smettono, per la criticità A. Solo 1–3 decenni su 80 per seed sono «opportunità senza risorse» (Ottomani, Timuridi). Nessuna è subordinata, nessuna salta il ciclo decisionale.

**Lettura:** valutano ogni volta e scartano ogni vicino; non manca il denaro, mancano bersagli che le regole permettano. Causa E1: verificata nei tre seed.

## 11. Guerra civile moscovita

| Domanda | Risposta | Fonte |
|---|---|---|
| Origine | Relazione `civil_war.moscovia` dello scenario, `MOS`–`MOS`, dal 1425 | `data/campaigns/world_1444/campaign.json` |
| Come si carica | Come ogni relazione dello scenario, in `campaign.relations` | `world/campaign` |
| Chi la legge | `classify_control` (solo per il rapporto militare), `relation_word` (testo), il pannello del gioco (`hud.cpp`), il conteggio delle relazioni del laboratorio | ricerca di `civil_war` in `src/` |
| Chi può crearla o chiuderla | **Nessuno:** in `src/sim` nessuna regola crea o rimuove una relazione `civil_war` | stessa ricerca |
| Effetti sulle decisioni | Nessuno. `at_war` guarda solo `war`; `opinion_with` esclude uno Stato con se stesso; `internal_weakness` usa le contese e le rivoluzioni, non questa relazione | `military.cpp`, `diplomacy.cpp` |
| Le decisioni di Moscovia, dalla telemetria | Seed 1444 e 125: 400 valutazioni di guerra, nessun bersaglio, 0 guerre. Seed 7: 11 guerre dichiarate. 18 investimenti per seed. Nessun motivo che nomini una guerra civile | telemetria |
| Rispetto alle guerre civili delle contese | Quelle sono `s.contests` con `civil_war = true`, nascono e finiscono con le regole dinastiche (`succession.cpp`) | codice |

**Verdetto:** una relazione statica dello scenario, un'etichetta senza effetti sulle decisioni. Moscovia decide come gli altri Stati. Causa M1: verificata. Non è stata toccata.

## 12. Controllo di fatto (ScenarioControl)

**Province interessate:** 13 nello scenario.
- Delhi: 2, a Lodi (Punjab, Punjab pakistano).
- Yuan settentrionali: 5, agli Oirati (Mongolia interna, Dornod, Sükhbaatar, Dornogovi, Hentiy).
- Ungheria: 5, a Giskra (cinque province della Slovacchia).
- Stato della Chiesa: 1, a Sforza (Marche).

| Domanda | Risposta | Fonte |
|---|---|---|
| Origine | Il campo `controller` delle province nello scenario | `campaign.json` |
| Differenza dall'occupazione militare | Nessun `taken_from` e nessuna guerra tra controllore e proprietario; il rapporto militare la classifica `scenario_control` | `military_report.cpp classify_control` |
| Condizioni di risoluzione | Una pace bianca libera solo i controlli tra i due firmatari, o presi a uno di loro. «Controls of the scenario's data ... stay». Si risolve solo con una guerra e una pace tra controllore e proprietario, una cessione o un'incorporazione | `military.cpp make_peace`, `war_peace.cpp transfer_province`, `succession.cpp incorporate` |
| Effetti sulle decisioni | **Sì, misurati:** le province occupate non si investono (`can_invest`) | `economy.cpp` |

**Gli investimenti falliti per occupazione:**

| Stato | Seed 1444 | Seed 7 | Seed 125 |
|---|---:|---:|---:|
| Delhi | 2.182 | 2.188 | 2.184 |
| Ungheria | 4.437 | 4.297 | 4.407 |
| Yuan | 762 | 1.099 | 0 |

Il meccanismo è questo:
- la provincia occupata è la meno sviluppata, quindi l'IA la esamina per prima;
- il rientro andrebbe bene, ma l'investimento fallisce;
- l'IA passa alla seguente, che non rientra, e si ferma.

È anche il motivo delle «regioni con meno province al tetto» della fase 1.5: la Slovacchia, 3 su 8. Causa S1: verificata. La semantica non è stata toccata.

## 13. Catalogo delle cause

`tools/simulation_lab/configs/root_cause_catalog.json` (`aeternum-root-causes/1`), 18 cause. Ognuna ha:
- descrizione, criticità e sottosistema;
- evidenza nel codice (file e funzione) e dati necessari;
- criterio di attribuzione e test sui dati;
- spiegazioni alternative e condizioni che la escludono.

**Come si calcola lo stato:**

| Stato | Quando |
|---|---|
| Verified | Il codice la dimostra e il test passa in ogni seed |
| Strong Evidence | Il test passa in ogni seed senza prova nel codice, o il codice la dimostra e passa nella maggioranza |
| Probable | Passa in una parte dei seed |
| Hypothesis | Nessun seed la sostiene: smentita |
| Unresolved | Mancano i dati |

Nessuna percentuale causale: i numeri dicono quanto spesso accade una cosa, non quanto conta.

| Causa | Criticità | Stato, tre seed | In breve |
|---|---|---|---|
| A1 | A | **Verified** | Prezzo crescente contro orizzonte fisso |
| A2 | A | Strong Evidence | La meno sviluppata non è sempre la migliore: 0–0,5% dei casi |
| A3 | A | Hypothesis, smentita | La riserva non è il motivo dopo l'arresto (lo è prima) |
| A4 | A | Hypothesis, smentita | Il limite mensile quasi non si raggiunge |
| A5 | A | **Verified** | Province occupate mai investite |
| B1 | B | **Verified** | Nessun impiego del denaro dopo gli investimenti |
| B2 | B | Strong Evidence | I ricchi spendono meno in guerra |
| C1 | C | **Verified** | Annessione mai proposta |
| C2 | C | **Verified** | Vassalize dalla regola dei 4 volte |
| C3 | C | **Verified** | Cessioni solo per conquista e per province tenute |
| C4 | C | **Verified** | L'opinione scarta la maggior parte dei vicini |
| C5 | C | Probable | Seed 7: più guerre di conquista e liberazioni |
| D1 | D | **Verified** | Nessuna procedura di scioglimento |
| D2 | D | **Verified** | Le alleanze bloccano sempre più guerre |
| D3 | D | **Verified** | Le alleanze nascono fino al massimo |
| E1 | potenze | **Verified** | Nessun bersaglio ammesso |
| M1 | Moscovia | **Verified** | Relazione statica senza effetti |
| S1 | controllo | **Verified** | Controllo eterno che blocca gli investimenti |

**Diagnosi che restano impossibili con quanto registrato:**
- le componenti dell'opinione;
- i movimenti del tesoro fuori dal registro uno per uno;
- il motivo di un'alleanza oltre il punteggio;
- la demografia, che non è simulata.

## 14. Confronti fra seed

**Gruppo di riferimento:** le tre corse con telemetria e le tre senza, stesso binario `d2db1919`, stessa identità (`cc24e7119266`). Identità omogenea: nessuna aggregazione di motori diversi. Confronto in `reports/comparisons/decisions_tele16_three_seeds_1444_1544/`.

**Per i dieci seed esplorativi** resta il riferimento ufficiale della fase 1.5:
- `ten_seeds_1444_1544_strict`, nove seed e il seed 8191 a parte;
- `ten_seeds_1444_1544`, con `--allow-mixed` dichiarato, è il confronto secondario.

Non sono stati rifatti.

**Tra i tre seed le cause hanno lo stesso stato.** Fanno eccezione:
- A2, che conta 0, 4 e 15 casi;
- C5, che per definizione distingue il seed 7.

Il primo arresto cade nel 1484, nel 1511 e nel 1476. Il seed 7 arriva più tardi e cede più terra.

## 15. Test e validazione

| Suite | Superati | Falliti | Saltati |
|---|---:|---:|---:|
| CI | 1287 | 0 | 1 |
| Release | 1287 | 0 | 1 |
| `test_telemetry.js` (nuovo) | 18 | 0 | 0 |
| `test_anomaly.js` | 43 | 0 | 0 |
| `test_report.js`, con la campagna completa | 22 | 0 | 0 |
| `test_validation.js` | 12 | 0 | 0 |

CI e Release: 1288 test ciascuna, 1281 di prima e 6 nuovi. Durata 425 e 424 s. Eseguite una dopo l'altra.

**Il test saltato è `Grib.ReadsARealEra5FileWhenOneIsGiven`:** `AETERNUM_GRIB_SAMPLE` non è impostata. È saltato, non superato.

**Test C++ nuovi (6, `Phase16Telemetry`):**
- aggregazione, primo caso ed estremi; ordine stabile; l'anno che riparte;
- conti mensili sommati una volta per mese;
- alleanze mai valutate e tipi di relazione;
- intestazione con schema, esiti e dati non registrati;
- rifiuto di `--telemetry` con `--resume`;
- una corsa di 14 mesi fatta tre volte. Senza telemetria e con: stesso checksum, stessi file, stessa identità, nessun file di telemetria se non richiesto. Due volte con telemetria: stessa telemetria, ogni esito ammesso, l'ultimo anno parziale.

**Test JS nuovi (18):**
- assenza della telemetria detta, mai ricostruita; schema sbagliato rifiutato;
- aggregazioni per decennio; anno del 1° gennaio; primo arresto; censimento e orizzonti cumulati;
- ogni causa con un caso che la sostiene e uno che la smentisce o la lascia irrisolta;
- classi delle potenze; stato delle cause; C5 che richiede più seed;
- catalogo completo; file prodotti;
- la corsa reale del seed 1444.

## 16. Determinismo e checksum

| Confronto | Checksum finale | File della corsa |
|---|---|---|
| Seed 1444, 100 anni, senza e con telemetria | `fb97e76cafd02172` = `fb97e76cafd02172` | 9 file identici byte per byte |
| Seed 7 | `70dd6df3ef6af44c` = `70dd6df3ef6af44c` | identici |
| Seed 125 | `b4bbc23ae55a65ff` = `b4bbc23ae55a65ff` | identici |
| Seed 1444, 20 anni, due senza e due con | `48e57b7b3d9c32ca` in tutte e quattro | identici; la telemetria delle due con è identica (salvo l'intestazione, che porta l'ora) |
| Con l'archivio | — | 110 coppie dello stesso seed, 109 con checksum identici anno per anno. Le nuove corse coincidono con le esplorative della 1.2, la campagna completa, le corse della 1.4 |
| Test di 14 mesi (CI e Release) | uguali | identici |

L'unica coppia diversa dell'archivio è quella nota del seed 8191 dal 1536 (fase 1.2). Il motore con la telemetria spenta coincide con le fasi precedenti: la strumentazione non ha cambiato il mondo.

## 17. Overhead

| Misura | Valore |
|---|---|
| Tempo, tre coppie da 100 anni eseguite insieme | Con telemetria 1.367, 1.414 e 1.400 s; senza 1.364, 1.409 e 1.393 s: **+0,2–0,5%** |
| Tempo, corse da 20 anni una dopo l'altra | Da 52 a 75 s, con o senza: la variazione della macchina supera la differenza, non misurabile così |
| Una corsa da 20 anni con telemetria | Il secondo decennio ha impiegato 2.722 s contro circa 30: una pausa della macchina di circa 45 minuti. Tempo non valido, file validi; registrato in `runs/campaign.jsonl` |
| Memoria a fine corsa | +4 MB su 20 anni (295 contro 291 MB), +16 MB su 100 (325 contro 309); picco invariato (409 MB) |
| File | 71 MB di telemetria per 100 anni, 15 MB per 20 |
| Analisi offline | 2–3 s per corsa (`telemetry.js run`); 5 s per il confronto dei tre seed; 8 s per rigenerare i tre report completi |
| Telemetria spenta | Nessun costo: un puntatore nullo controllato |

## 18. Problemi non risolti

1. **Perché l'opinione è così alta da scartare il 77% dei vicini.** Le sue componenti (religione, cultura, relazioni, eventi) non sono nella telemetria: è la principale diagnosi aperta per la criticità C.
2. **C5, seed 7:** probabile, non dimostrata.
3. **Movimenti del tesoro fuori dal registro**, uno per uno: solo la somma derivata.
4. **La telemetria non riprende una corsa interrotta:** `--resume` è rifiutato, perché la telemetria ripartirebbe da zero a metà anno.
5. **Il volume:** 71 MB per secolo, circa 270 MB per una campagna completa. Accettabile, ma non leggero.
6. **Le corse archiviate non hanno telemetria**, e nessuna decisione viene ricostruita per loro.
7. **Nessuna campagna completa** è stata eseguita con la telemetria, come richiesto.

## 19. Modifiche Git

| Voce | Valore |
|---|---|
| Commit, branch | `68796ca`, main, invariato |
| Voci di `git status` | **260**: 83 modificate, 177 non tracciate. Erano 258: le 2 nuove sono `src/sim/decision_telemetry.hpp` e `.cpp` |
| In stage | Niente |
| Commit e push | Nessuno |
| Gioco grafico | Mai avviato |
| Processi attivi | Nessuno; le corse e i test sono terminati |

**File preesistenti già modificati prima della fase, che ora contengono anche le aggiunte della 1.6:**
- `src/sim/ai.cpp`, `src/sim/diplomacy.cpp`, `src/sim/simulation.hpp`, `src/CMakeLists.txt`;
- le loro modifiche precedenti sono intatte.

**File già non tracciati, con aggiunte della 1.6:**
- `src/sim/war_peace.cpp`, `src/sim/lab.cpp`, `src/sim/lab.hpp`;
- `tests/test_simulation_lab.cpp`;
- in `tools/simulation_lab/`: `report.js` e `README.md`.

**File nuovi in cartelle già non tracciate:**
- `tools/simulation_lab/telemetry.js`;
- `tools/simulation_lab/test_telemetry.js`;
- `tools/simulation_lab/configs/root_cause_catalog.json`;
- questo rapporto.

**Binario congelato:** `tools/simulation_lab/bin/aeternum_sim_1_6.exe` (`d2db1919…`), nome nuovo; nessun binario precedente sovrascritto.

**Corse nuove** in `tools/simulation_lab/runs/`, registrate in `campaign.jsonl`:
- `tele16_*` e `notele16_*`, seed 1444, 7 e 125;
- `overhead16_*`, quattro corse da 20 anni.

Una prima serie di sei corse, fermata verso il 1491 per aggiungere il riepilogo del censimento, è stata cancellata da me prima di rifarla; è dichiarato nel registro.

La fase 1.7 non è iniziata.

## 20. Raccomandazioni per la fase 1.7

Da decidere a parte; nessuna è stata applicata.

1. **Sviluppo (A1):** un orizzonte che segua il prezzo, o un prezzo che non cresca più del guadagno.
   - Dal censimento: con 300 mesi sarebbero valide circa 1.480 province su 1.707; con 360, circa 1.670.
   - Va scelto con un esperimento comparato, non dal censimento da solo.
2. **Tesorerie (B1):** un impiego del denaro accumulato, oltre agli investimenti. Senza A risolta, B resta.
3. **Paci (C1–C3):**
   - una regola che proponga l'annessione o la cessione anche nelle guerre di vassallaggio;
   - o una regola del vassallaggio meno automatica del rapporto 4:1.
4. **Alleanze (D1):** una procedura di valutazione periodica. Oggi manca del tutto.
5. **Strumentazione:** le componenti dell'opinione nelle valutazioni di guerra, prima di toccare la diplomazia.
6. **Scenario:**
   - decidere se la guerra civile moscovita e i controlli di fatto debbano poter finire;
   - escludere dalla scelta di investimento le province occupate, che oggi consumano il turno di Delhi, Ungheria e Yuan.
7. **Ordine consigliato:** A1, poi B1; D1 e C con un confronto sugli stessi seed; ogni volta L3 con le corse appaiate della fase 1.2.
