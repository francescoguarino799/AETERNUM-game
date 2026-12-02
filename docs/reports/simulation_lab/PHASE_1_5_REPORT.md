# Fase 1.5: rilevamento delle anomalie, dei collassi e della stagnazione

**Il laboratorio ora segnala da solo i problemi di una corsa.** Per ogni problema dice quanto è grave, quanto è sicuro, da quando dura e se si ripete tra i seed. Non corregge nulla: il motore, le regole, l'IA e il calendario sono gli stessi della fase 1.4.

| Domanda | Risposta |
|---|---|
| Che cosa è stato costruito | Un catalogo di 63 rilevatori in cinque categorie, un analizzatore offline (`anomaly.js`), la sezione 12 dei report, il confronto tra seed e il controllo dei checksum dell'archivio |
| Il motore è cambiato? | **No.** Gli hash di sorgenti e regole sono identici a quelli delle corse della 1.4 |
| Costo sulla simulazione | Zero: l'analisi lavora sui file già scritti. Da 0,3 a 1,4 secondi per corsa, fuori dal motore |
| Errori tecnici trovati negli esperimenti archiviati | **Nessuno.** 0 violazioni, 0 riferimenti rotti, 0 salvataggi incoerenti, 68 coppie di corse su 69 con checksum identici; la sola differenza è quella già nota del seed 8191 |
| Criticità strutturali A–D | Riconosciute in automatico e confermate in 10 seed su 10 e nella campagna completa |
| Fatti nuovi | La guerra civile moscovita dello scenario non finisce mai (378 anni). Otto grandi potenze restano inattive per decenni pur avendo i mezzi. Le province di Delhi e degli Yuan restano sotto il «controllo di fatto» dello scenario |
| Test | `test_anomaly.js` 43/43, `test_report.js` 22/22, `test_validation.js` 12/12. CI e Release: 1281 superati e 1 saltato ciascuna |

Fonti: [`anomaly.js`](../../../tools/simulation_lab/anomaly.js), [`anomaly_catalog.json`](../../../tools/simulation_lab/configs/anomaly_catalog.json), [`test_anomaly.js`](../../../tools/simulation_lab/test_anomaly.js). Risultati in `tools/simulation_lab/reports/` (non tracciati da Git).

---

## 0. Baseline verificata

| Riferimento della fase 1.4 | Verificato |
|---|---|
| Commit `68796ca` | Sì |
| Save format 26 | Sì (`kSaveFormat` in `src/sim/save.hpp`) |
| Schema activity `aeternum-activity/3`, report `aeternum-report/2` | Sì |
| Catalogo: 44 metriche, 37 verificate, 3 parziali, 4 assenti | Sì |
| Test report 22/22, validation 12/12 | Sì, prima e dopo le modifiche |
| CI e Release 1281 superati, 1 saltato | Sì: 1281 superati, 1 saltato, 0 falliti in entrambe, a fine fase |
| Git: 258 voci (83 M, 175 ??), niente in stage | Sì, all'inizio della fase |

---

## 1. Architettura

```
  file della corsa  (activity, states, events, wars, sieges, reigns, armies, markets, ai, anomalies, final.save.json)
        │
        ▼
  report.js buildRun            ← le stesse istantanee e statistiche delle fasi 1.3 e 1.4, non ricalcolate
        │
        ▼
  anomaly.js makeContext        ← che cosa la corsa ha davvero: ogni dato mancante è "capacità assente"
        │
        ├── 63 rilevatori (configs/anomaly_catalog.json)
        │      serie: una rilevazione per data → episodi (persistenza, risoluzione, ricomparsa)
        │      eventi: un fatto concluso → episodio storico
        ├── classi economiche per Stato e per data
        ├── correlazioni tra episodi dello stesso Stato
        └── registro delle criticità strutturali A–D
        │
        ▼
  anomalies/  (json, csv, md)   e sezione 12 di ogni report decennale e finale
```

**Scelte.**
- **Analisi offline, nessuna modifica al motore.** Tutto ciò che serviva era già registrato dalle fasi 1.2–1.4. Per questo determinismo e velocità della simulazione non cambiano per costruzione.
- **Nessuno strumento duplicato.** `anomaly.js` usa `buildRun`, `warsOf`, `relationsAt` e `stasisOver` di `report.js` e `alliancesOf` di `report14.js`. `stasisOver` è stato solo esteso per restituire gli anni quieti.
- **Le soglie stanno tutte nel catalogo.** Il catalogo rifiuta una regola senza documentazione o senza rilevatore, e un rilevatore senza regola.

**Cinque modalità:**

| Modalità | Comando |
|---|---|
| Un esperimento | `anomaly.js run` |
| Più seed | `anomaly.js seeds` |
| Dati storici archiviati | `anomaly.js report`, sui `json/` di un report |
| Nuove simulazioni | `report.js run`, che produce anche la diagnostica |
| Senza eseguire il motore | Tutte le precedenti |

## 2. Catalogo dei rilevatori

Ogni regola del catalogo ha: identificativo stabile, nome, categoria, tipo di esito, descrizione, metriche, formula, condizione, finestra, gravità (con le regole di aumento), confidenza, falsi positivi, criterio di risoluzione, affidabilità e parametri.

**A. Anomalie tecniche**

| ID | Rilevatore | Tipo di esito | Condizione | Finestra | Gravità di partenza | Affidabilità |
|---|---|---|---|---|---|---|
| TEC-INV | Invarianti del motore violati | Technical Error | almeno una riga; righe uguali in mesi consecutivi formano un episodio | mensile | Critical | Alta |
| TEC-RUN | Esito della corsa | Technical Error | status failed o errors non vuoto (errore); interrupted (limite dei dati); sorgenti più recenti del binario (avviso) | intera corsa | High | Alta |
| TEC-REC | Ricostruzione diversa dai conteggi della corsa | Invariant Violation | almeno una differenza a una data | ogni rilevazione | Medium | Media |
| TEC-CAL | Integrità temporale | Technical Error | una violazione | intera corsa | High | Alta |
| TEC-RANGE | Valori fuori scala o non finiti | Technical Error | una violazione | ogni riga | High | Alta |
| TEC-REF | Riferimenti inesistenti nei file della corsa | Technical Error | un riferimento sconosciuto | intera corsa | High | Alta |
| TEC-INT | Intervalli invertiti o incoerenti | Invariant Violation | una violazione | intera corsa | High | Alta |
| TEC-DUP | Dati duplicati | Technical Error | una chiave ripetuta | intera corsa | High | Alta |
| TEC-LOSS | Perdite superiori alle forze | Invariant Violation | una violazione | assedio, anno | Medium | Media |
| TEC-CHK | Checksum inattesi | Technical Error | una differenza a parità di chiave e seed (critico); a chiave diversa una differenza è solo informazione | anni comuni | Critical | Alta |
| TEC-SAVE | Integrità del salvataggio finale | Technical Error | un riferimento rotto (errore) o un'incoerenza dubbia (avviso) | fine della corsa | High | Alta |
| TEC-FROZEN | Valore aggregato bloccato | Informational Warning | almeno min_years anni consecutivi uguali | annuale | Low | Bassa |

**B. Anomalie economiche**

| ID | Rilevatore | Tipo di esito | Condizione | Finestra | Gravità di partenza | Affidabilità |
|---|---|---|---|---|---|---|
| ECO-DEF | Disavanzo persistente | Economic Distress | a una rilevazione; persistente da 2 | decennale | Low | Media |
| ECO-NEG | Tesoro negativo | Economic Distress | a una rilevazione; persistente da 2 | decennale | Medium | Alta |
| ECO-DEBT | Debito crescente | Economic Distress | a una rilevazione | decennale | Low | Media |
| ECO-INT | Interessi sproporzionati | Economic Distress | >= min_share | decennale | Medium | Media |
| ECO-BANK | Bancarotta | Economic Distress | > 0 | decennale | High | Alta |
| ECO-LIQ | Eccesso di liquidità di uno Stato | Strategic Anomaly | mesi >= high_months e (tesoro cresciuto di almeno growth, o spesa < low_spend) | decennale | Low | Media |
| ECO-LIQ-W | Accumulo delle tesorerie nel mondo | Strategic Anomaly | >= high_months | decennale | Low | Alta |
| ECO-DEV | Sviluppo fermo con risorse disponibili | Strategic Anomaly | a una rilevazione | decennale | Low | Media |
| ECO-DEV-W | Arresto dello sviluppo nel mondo | Strategic Anomaly | anni fermi >= window_years | annuale | Medium | Alta |
| ECO-MKT | Mercato inattivo | Informational Warning | = 0 a una rilevazione | decennale | Information | Media |
| ECO-UNMET | Domanda mancata persistente | Informational Warning | >= min_share per almeno min_years anni consecutivi | annuale | Low | Media |
| ECO-CONC | Concentrazione della liquidità | Informational Warning | quota >= top10_share o Gini cresciuto di almeno gini_rise dalla prima rilevazione | decennale | Information | Media |

**C. Anomalie militari e logistiche**

| ID | Rilevatore | Tipo di esito | Condizione | Finestra | Gravità di partenza | Affidabilità |
|---|---|---|---|---|---|---|
| MIL-SUP | Eserciti a corto di rifornimenti | Military Distress | >= min_share | annuale | Low | Media |
| MIL-SUPA | Esercito senza rifornimento | Military Distress | < max_supply | decennale | Low | Bassa |
| MIL-HUN | Perdite per fame elevate | Military Distress | >= min_share | annuale | Low | Media |
| MIL-CLI | Perdite climatiche ricorrenti | Military Distress | >= min_share | annuale | Low | Media |
| MIL-FAT | Fatica eccessiva | Military Distress | >= min_share | annuale | Low | Media |
| MIL-STUCK | Esercito fermo e senza rifornimento in guerra | Military Distress | seconda rilevazione | decennale | Medium | Bassa |
| MIL-DEC | Declino militare di uno Stato | Military Distress | a una rilevazione; collasso se persiste | decennale | Low | Media |
| MIL-ZERO | Forze armate perdute in guerra | Military Distress | a una rilevazione | decennale | High | Media |
| MIL-OCC | Territorio nazionale occupato | Military Distress | >= min_share | decennale | Low | Media |
| MIL-SPEND | Spesa militare sproporzionata nel mondo | Economic Distress | >= min_share | annuale | Low | Media |
| MIL-WAR-IDLE | Guerra senza capacità di combattere | Strategic Anomaly | una guerra; nel mondo se la quota sulle guerre concluse >= world_share | guerra | Low | Alta |
| MIL-WAR-LONG | Guerra lunga senza cambiamenti | Strategic Anomaly | una guerra | guerra | Medium | Media |
| MIL-SIEGE-AB | Assedi abbandonati ripetutamente | Military Distress | >= min_repeats | intera corsa | Medium | Alta |
| MIL-SIEGE-STALL | Assedio senza avanzamenti | Military Distress | un assedio | assedio | Low | Media |
| MIL-NOTGT | Guerre senza bersagli raggiungibili | Strategic Anomaly | >= min_share nel decennio | decennale | Low | Media |

**D. Anomalie politiche e dinastiche**

| ID | Rilevatore | Tipo di esito | Condizione | Finestra | Gravità di partenza | Affidabilità |
|---|---|---|---|---|---|---|
| POL-VAC | Trono vacante | Political Crisis | a una rilevazione | decennale | Medium | Alta |
| POL-REG | Reggenza prolungata | Political Crisis | da 2 rilevazioni (almeno dieci anni) | decennale | Information | Media |
| POL-CON | Successione contestata persistente | Political Crisis | a una rilevazione | decennale | Low | Media |
| POL-CAP | Sovrano prigioniero | Political Crisis | a una rilevazione | decennale | Low | Media |
| POL-TURN | Cambi di sovrano frequenti | Political Crisis | >= min_reigns | mobile, window_years | Medium | Alta |
| POL-SUCC | Successione incoerente | Invariant Violation | una violazione | regno | High | Alta |
| POL-DYN | Interruzione dinastica | Historical Outcome | una successione | regno | Information | Alta |
| POL-CIV | Guerra civile persistente | Political Crisis | per almeno min_years anni consecutivi | annuale | Low | Media |
| POL-CAPLOST | Perdita della capitale | Political Crisis | un evento | evento | Medium | Alta |
| POL-FRAG | Disgregazione politica | Historical Outcome | >= min_events | decennale | Information | Alta |
| POL-ALL | Alleanza molto longeva | Strategic Anomaly | età >= min_years | alleanza | Information | Media |
| POL-ALL-W | Alleanze mai interrotte | Strategic Anomaly | = 0 con almeno min_alliances alleanze e almeno min_years anni di corsa | intera corsa | High | Alta |
| POL-BLOCK | Guerre impedite dai legami | Strategic Anomaly | >= min_ratio | decennale | Medium | Media |
| POL-SUB | Stato subordinato che non si libera | Strategic Anomaly | età >= min_years; nel mondo too_weak / looked >= world_share | legame | Information | Media |

**E. Anomalie geopolitiche e strategiche**

| ID | Rilevatore | Tipo di esito | Condizione | Finestra | Gravità di partenza | Affidabilità |
|---|---|---|---|---|---|---|
| GEO-TERR | Stagnazione territoriale | Strategic Anomaly | cambi <= max_changes | mobile, window_years anni a passi di 10 | Medium | Media |
| GEO-CLAUSE | Uso delle clausole di pace | Strategic Anomaly | clausole mai usate (informazione); quota vassalize >= vassalize_share (anomalia) | intera corsa | Low | Media |
| GEO-SNOW | Concentrazione del potere | Strategic Anomaly | quota >= share e crescita >= growth (patologica); quota >= share stabile (predominio); crescita senza quota (legittima) | decennale | Medium | Media |
| GEO-GONE | Stati che scompaiono troppo rapidamente | Strategic Anomaly | >= share | decennale | Medium | Media |
| GEO-INACT | IA inattiva | Strategic Anomaly | un periodo intero | decennale | Information | Bassa |
| GEO-POWER | Grande potenza inattiva | Strategic Anomaly | un periodo intero | decennale | Low | Bassa |
| GEO-STASIS | Stasi del mondo | World Stagnation | almeno min_quiet_categories categorie quiete per almeno window_years anni | annuale | High | Media |
| GEO-SECTOR | Stasi settoriale | Strategic Anomaly | un periodo | annuale | Medium | Media |
| GEO-PEACE | Mondo in pace ma attivo | Historical Outcome | per almeno window_years anni | annuale | Information | Alta |
| GEO-TREND | Mondo progressivamente statico | Informational Warning | almeno min_categories categorie sotto max_ratio | intera corsa | Low | Bassa |

I parametri di ogni regola (soglie, finestre, aumenti di gravità) e i loro motivi sono in `configs/anomaly_catalog.json`; la sintesi qui non li ripete.

## 3. Classificazione

**Cinque categorie:** A tecniche, B economiche, C militari e logistiche, D politiche e dinastiche, E geopolitiche e strategiche.

**Dieci tipi di esito:**

| Tipo | Esempio reale |
|---|---|
| Technical Error | Nessuno negli esperimenti archiviati |
| Invariant Violation | Nessuna; nei test: un regno che inizia prima della fine del precedente |
| Economic Distress | QAR in disavanzo dal 1794 al 1804, campagna completa |
| Military Distress | MIN, esercito 49 in Mongolia al 4,7% di rifornimento (seed 7, 1454) |
| Political Crisis | La guerra civile di Moscovia per 378 anni |
| Strategic Anomaly | Alleanze mai interrotte; grandi potenze inattive |
| World Stagnation | Nessuna con la definizione configurata, come nella fase 1.2 |
| Historical Outcome | Cambi di dinastia; guerre lunghe con battaglie; finestre di pace in equilibrio |
| Data Limitation | 110 Stati senza alcun sovrano nello scenario; debito non registrato prima della 1.4 |
| Informational Warning | Domanda di seta insoddisfatta per 50 anni; controllo di fatto dello scenario |

**Stato di un episodio:**
- **Open:** presente all'ultima rilevazione.
- **Resolved:** rilevato e poi non più.
- **Historical:** un fatto concluso, come una guerra o un regno finiti.
- **Unconfirmed:** confidenza bassa o dati insufficienti.

**Un episodio ha:**
- ID univoco (`EP-` più 12 cifre esadecimali, stabile tra due analisi uguali) e chiave leggibile (regola/entità/data);
- regola, categoria, entità, seed ed esperimento;
- prima e ultima data, data di risoluzione, durata, rilevazioni consecutive, numero di comparsa;
- gravità e confidenza;
- valore iniziale, finale e di picco, e valore di riferimento;
- classificazione, descrizione, evidenze ed episodi correlati.

## 4. Livelli di gravità

| Livello | Nome | Quando |
|---|---|---|
| 0 | Information | Esiti plausibili e misure (cambi di dinastia, equilibrio) |
| 1 | Low | Una rilevazione isolata; un segnale noto |
| 2 | Medium | Persistente per due rilevazioni, o una soglia superata |
| 3 | High | Persistente per tre rilevazioni o più, o una soglia grave |
| 4 | Critical | Solo per i controlli tecnici: invarianti del motore, checksum diversi a parità di identità |

**La gravità cresce con la persistenza** (`by_observations`) **o con il valore** (`by_value`), come dice ogni regola.
- Una bancarotta è High, mai Critical: è un problema serio, non una violazione tecnica.
- Uno Stato che perde tutte le terre è un Historical Outcome, Information. Diventa Collapsed, High, solo se era già in crisi economica alla rilevazione precedente.

## 5. Livelli di confidenza

| Confidenza | Quando |
|---|---|
| Confirmed | Un fatto esatto: un controllo tecnico, un evento registrato (una bancarotta, un regno finito) |
| High | Almeno tre rilevazioni consecutive (le serie annuali hanno soglie proprie, dette nella regola) |
| Medium | Almeno due |
| Low | Una sola, o un segnale indiretto |
| Insufficient data | La corsa non ha i dati |

La confidenza è separata dalla gravità. Esempio reale: ECO-DEF di OTT nel 1454, seed 1444. Gravità Low, confidenza Low, Unconfirmed: un solo mese di disavanzo in un decennio. **Non è mai una probabilità**, perché nessuna probabilità viene calcolata.

---

## 6. Anomalie tecniche

**Controlli eseguiti su ogni corsa:**
- invarianti del motore, mese per mese;
- esito della corsa;
- ricostruzione di relazioni e province contro i conteggi della corsa;
- anni consecutivi, date valide, nella finestra e in ordine;
- valori finiti e nella scala ammessa;
- riferimenti a Stati e province noti;
- intervalli non invertiti e durate coerenti con le date;
- chiavi uniche;
- perdite non superiori alle forze.

**Su ogni salvataggio finale:**
- proprietari, controllori, partecipanti di relazioni, trattati, tregue e unioni esistenti;
- sovrani ed eredi esistenti;
- personaggi di nazioni e dinastie esistenti;
- eserciti con Stato e provincia;
- reggimenti entro l'organico;
- tesori finiti.

**Tra corse:** checksum anno per anno per ogni coppia dello stesso seed.

**Risultati sugli esperimenti archiviati:**

| Controllo | Esito |
|---|---|
| Invarianti del motore | 0 violazioni in tutte le corse (4535 mesi nella campagna completa) |
| Integrità di file, date, riferimenti e intervalli | 0 errori in 15 corse |
| Integrità dei salvataggi finali | 0 errori in 11 salvataggi da 44 MB (20.778 personaggi, 2934 province ciascuno) |
| Checksum dell'archivio | 69 coppie dello stesso seed: 68 identiche, anche tra i binari 1.2, 1.3 e 1.4 |

**L'unica coppia diversa è `exploratory_8191` contro `exploratory_8191_rerun`, dal 1536.** È la divergenza già documentata nella fase 1.2 (§4): il testo tagliato dentro una lettera accentata, corretto. Le due corse hanno identità diverse, quindi il rilevatore la classifica come «motore cambiato», non come errore. Con identità uguale l'avrebbe dichiarata Critical.

**Il caso dei 240.000 uomini**, rimasto aperto nella fase 1.2, è chiuso:
- nella campagna completa 240.000 compare 21 volte, 241.000 30 volte, 238.000 e 239.000 15 volte ciascuno;
- gli uomini si contano a fine anno con i reggimenti al completo, quindi i valori tondi ripetuti sono attesi.

TEC-FROZEN, che cerca un totale identico per almeno cinque anni di fila, non scatta in nessuna corsa.

## 7. Anomalie economiche

**Classi economiche**, per ogni Stato e ogni data (`economic_classes.csv`):

| Classe | Regola |
|---|---|
| Stable | Nessuna delle condizioni sotto |
| Under Pressure | Disavanzo alla data; tesoro dimezzato; debito in crescita |
| Economic Distress | Disavanzo a due rilevazioni con tesoro in calo; tesoro negativo; interessi ≥ 20% delle entrate; debito ≥ un anno di entrate |
| Severe Economic Crisis | Tesoro negativo con disavanzo; interessi ≥ 40%; debito ≥ tre anni |
| Insolvent | Bancarotta nel periodo, o credito sospeso alla data |
| Collapsed | Tutte le terre perdute dopo almeno una Economic Distress |

**Che cosa mostrano gli esperimenti:**

| Fenomeno | Dato reale |
|---|---|
| Bancarotte, tesori negativi, debito, interessi | **Nessun caso** in nessuna corsa. Il debito si registra dalla 1.4 e resta 0 nei tre seed |
| Disavanzo persistente | Raro: 6 seed su 10 hanno un episodio confermato. Esempio: QAR, 1794–1804, entrate 24,6 e uscite 31,7 d.c. al mese |
| **Eccesso di liquidità** (criticità B) | Sistematico, 10 seed su 10. Circa 250 episodi per seed: Stati sopra 120 mesi di entrate con il tesoro in crescita. Mediana del mondo: 470 mesi nel 1544, 1786 nel 1821; massimo 1.360.386 d.c. |
| Ricchezza giustificabile | Classificata a parte e non segnalata: 5759 rilevazioni nella campagna completa (tesoro alto, fermo, spesa normale) |
| **Sviluppo fermo** (criticità A) | Primo arresto tra il 1476 e il 1516 nei dieci seed (intervallo della 1.2: 1475–1515). Nella campagna completa: dal 1484, un solo anno di ripresa (1686), poi 134 anni fermi. Salvataggio finale: 1594 province possedute su 1717 (92,8%) esattamente a sviluppo 5, 11 sotto, 112 sopra |
| Differenze regionali | Regioni (prefisso del codice di provincia) con meno province al tetto: Slovacchia 3 su 8; poi Mongolia 17 su 20 |
| Mercati inattivi | 84 mercati su 126 senza scambi per tutti i 40 anni misurati (seed 1444, 1.4). Quasi tutti sono in terre senza Stati nello scenario: Americhe, Oceania, Antartide, isole remote. Uno, Illizi nel Sahara, si ferma dal 1464. Avviso, non errore |
| Domanda mancata | Oltre il 50% della domanda insoddisfatta per seta e armi in tutti i 50 anni; per tessuti, spezie e attrezzi nei primi anni. Limite noto della scala delle merci (E4.5.2) |

## 8. Anomalie militari

| Rilevatore | Esito reale |
|---|---|
| MIL-HUN, perdite per fame | 10 seed su 10, Medium. Esempio, seed 1444: 1444–1447, 12.166 morti di fame su 178.196 uomini (6,8%) contro 4997 in battaglia. Che la fame uccida più delle battaglie è storicamente plausibile; la regola guarda la quota sugli uomini |
| MIL-DEC, declino militare | 2 seed su 10 con un episodio confermato; 8 solo con letture isolate, non confermate |
| MIL-ZERO, forze armate perdute in guerra | Nessun caso. Le smobilitazioni in pace sono escluse |
| MIL-OCC, territorio occupato | Episodi brevi, non confermati: MAR 5 province su 13 nel 1464, CHA 5 su 6 nel 1474. Le persistenti sono controllo di fatto dello scenario (§15) |
| MIL-SPEND, spesa militare | Mai sopra il 50% delle entrate del mondo |
| MIL-WAR-IDLE, guerre senza capacità di combattere | Da 6 a 14 per seed, su 59–82 guerre concluse. In ogni seed tre vengono già così dallo scenario (`unarmed`) |
| MIL-WAR-LONG, guerre lunghe senza cambiamenti | Nessuna nelle corse con il registro delle guerre. Nella campagna completa, senza registro, QAR–GEO dura 10,4 anni: resta non confermata perché le battaglie non sono registrate |
| MIL-NOTGT, guerre senza bersagli raggiungibili | 3 seed su 10. Nella campagna completa, 1554–1594: 71 mesi-esercito su 109 senza bersaglio raggiungibile |

## 9. Anomalie logistiche

| Rilevatore | Esito reale, corse con logistica (fase 1.4) |
|---|---|
| MIL-SUP, mesi-esercito a corto | Mai oltre il 25%, nessun episodio. Rifornimento medio ponderato circa 96% |
| MIL-FAT, fatica | Mai oltre il 25% degli uomini-mese sopra 50 punti |
| MIL-SUPA, esercito senza rifornimento | Seed 7: MIN, esercito 49, 3463 uomini in Mongolia (`mng_selenge`) al 4,7% nel 1454 |
| MIL-STUCK, esercito fermo e affamato in guerra | Nessun caso |
| MIL-SIEGE-AB, assedi abbandonati ripetutamente | Seed 1444: MIN abbandona due volte l'assedio di Ysyk-Köl nel 1451 |
| MIL-SIEGE-STALL, assedi senza avanzamenti | Nessun caso |

**Esiti degli assedi, seed 1444:** 19 vinti, 3 abbandonati, 2 spezzati da un soccorso. Gli esiti restano distinti; un abbandono singolo non è una sconfitta.

## 10. Anomalie politiche

| Rilevatore | Esito reale |
|---|---|
| **POL-CIV, guerra civile persistente** | **10 seed su 10, e la campagna completa: la guerra civile di Moscovia (MOS, dal 1425 nello scenario) è in vigore dal primo all'ultimo anno, 378 anni.** High, Open |
| POL-CAPLOST, perdita della capitale | 10 seed su 10. Lan Na (LAA) perde Chiang Mai ad Ayutthaya nel 1446 in 9 seed; Champa (CHA) perde Bình Định a Dai Viet nel 1462 in 5 |
| POL-ALL-W, alleanze mai interrotte (criticità D) | 10 seed su 10, i tre della 1.4 e la campagna completa: 0 alleanze finite su 35–46 |
| POL-ALL, alleanze longeve | 34–40 per seed oltre i 50 anni; nella campagna completa 46 |
| POL-BLOCK, guerre impedite dai legami | Rifiuti per un legame, ultimo decennio contro il primo: ×3,3–×4,5 nei seed, ×5,65 nella campagna completa |
| POL-SUB, subordinati che non si liberano | Campagna completa: 1 suddito separato in 378 anni, 97,5% delle valutazioni d'indipendenza «troppo deboli» (61.601 su 63.190). 86 legami di dipendenza durano oltre 100 anni, 73 tutti i 378 |
| POL-FRAG, disgregazione | 11 decenni con separazioni o Stati nuovi nella campagna completa. Information |

**Perché la guerra civile di Moscovia non finisce.** Una ricerca nel codice mostra che in `src/sim` nessuna regola crea o chiude una relazione di tipo `civil_war`. Le guerre civili simulate sono le contese per il trono (`s.contests`), un'altra struttura. La relazione dello scenario resta quindi in vigore per costruzione. L'effetto sul gioco (Moscovia trattata come in guerra civile per quattro secoli) non è stato misurato. La correzione non è autorizzata.

## 11. Anomalie dinastiche

| Rilevatore | Esito reale, corse con le corti (fase 1.4) |
|---|---|
| POL-VAC, trono vacante | Nessuno Stato perde un sovrano che aveva. **110 Stati con terre non hanno mai un sovrano**: lo scenario non ha i loro dati di corte. È registrato come limite dei dati, non come crisi |
| POL-REG, reggenza prolungata | Seed 7: Francia, reggenza per Isabeau a due rilevazioni, 1474–1484. Medium; due rilevazioni sono plausibili per un minore |
| POL-CON, POL-CAP | Nessun trono conteso e nessun sovrano prigioniero a due rilevazioni |
| POL-TURN, cambi frequenti | 13 Stati nel seed 1444, per esempio l'arcivescovato di Magdeburgo: 4 regni in 10 anni, 1446–1456 |
| POL-DYN, interruzioni dinastiche | 131 nel seed 1444. Historical Outcome, Information |
| POL-SUCC, successioni incoerenti | Nessuna certa. Un dubbio in tutti e tre i seed: Niskala Wastu Kancana di Sunda finisce il regno a 127 anni, su una nascita stimata dal motore. È un avviso sulla qualità dei dati |

## 12. Anomalie geopolitiche

| Rilevatore | Esito reale |
|---|---|
| **GEO-POWER, grande potenza inattiva** | **10 seed su 10.** Shogunato Ashikaga, Ayutthaya, Hafsidi, Khmer e Timuridi in 10 seed; Ottomani e Ungheria in 9; Francia in 7. Esempio, seed 1444: Hafsidi 1474–1821, sviluppo 246, 6000 uomini immutati, nessuna guerra, nessun legame, tesoro di 205 mesi di entrate nel 1494 e di 1585 nel 1821. Francia 1474–1524, poi si risolve |
| GEO-INACT, IA inattiva | Circa 190 Stati per seed. La grande maggioranza è subordinata: 2453 rilevazioni nella campagna completa classificate «mancanza di opportunità», Information |
| GEO-TERR, stagnazione territoriale (criticità C) | 7 seed su 10. Campagna completa: dalla finestra 1474–1523 alla 1764–1813, mai più di 5 cambi di proprietario in 50 anni, mentre si iniziano fino a 41 guerre per finestra |
| GEO-CLAUSE, clausole di pace | Seed 1444, 1444–1494: riparazioni 55, cessioni 43, status quo 12, vassallaggi 9, riscatti 7, liberazioni 1. **Mai usate: annex, return_province, personal_union.** Obiettivo vassalize nel 39% delle guerre con obiettivo |
| GEO-SNOW, concentrazione del potere | Nessuna concentrazione patologica, nessun calo forte degli Stati indipendenti |
| GEO-GONE, scomparse rapide | Nessuno Stato scompare in nessuna corsa |

## 13. World Stagnation

La definizione resta quella di `configs/stasis.json`: almeno 3 categorie su 5 sotto il 10% della propria mediana iniziale, per almeno 20 anni.
- **Il catalogo rifiuta una definizione con meno di 2 categorie.** Un test lo verifica.
- **La confidenza viene dalle 12 varianti delle soglie:** quota 10, 25 o 50%; 2 o 3 categorie; 10 o 20 anni.

| Rilevatore | Che cosa dice | Risultato |
|---|---|---|
| GEO-STASIS | Stasi generale | **0 seed su 10 con la definizione configurata**, come nella fase 1.2. Nella campagna completa compare in 4 varianti su 12: avviso Low, non confermato |
| GEO-SECTOR | Due categorie quiete insieme, cioè il mondo «bloccato nella sua forma» | 9 seed su 10. Campagna completa: economia e territorio quieti nel 1548–1685 (137 anni) e nel 1723–1778, mentre militare e diplomazia continuano |
| GEO-PEACE | Militare quieta e almeno tre altre attive: un mondo in pace, non fermo | Esiste per escludere il falso positivo. Nessun caso negli esperimenti; in un test con 30 anni senza guerre produce solo un'informazione |
| GEO-TREND | Mediana degli ultimi 30 anni contro i primi 30 | 3 seed su 10 con almeno 3 categorie sotto il 25% |

La fase 1.2 rimandava alla 1.5 la scelta della soglia definitiva. **La soglia configurata resta com'è.** Il sistema mostra insieme stasi generale, stasi settoriale e sensibilità, e lascia la decisione a chi la autorizza.

## 14. Correlazione tra episodi

- **Regola:** due episodi dello stesso Stato, di categorie diverse, si sovrappongono nel tempo con 10 anni di tolleranza. Da tre categorie in su sono una «possibile crisi nazionale multidimensionale».
- **Esclusioni:** i rilevatori delle criticità A e B, condivise da quasi tutti gli Stati, non entrano nelle correlazioni.
- **Tre livelli, mai confusi:** correlazione osservata; possibile relazione causale (dal catalogo `relations`); causa verificata nel codice. È verificata una sola relazione: POL-ALL-W e POL-BLOCK, perché `can_declare_war` rifiuta la guerra tra alleati.

**Esempi reali:**
- Oirati (OIR), seed 1444, 1474–1494: disavanzo e 4 province su 10 controllate da altri. Due categorie, nessuna causa dichiarata.
- Qara Qoyunlu (QAR), campagna completa, 1794–1821: disavanzo persistente e declino militare.
- Champa (CHA), seed 7: economia, militare e politica insieme, l'unica possibile crisi multidimensionale nei tre seed della 1.4.

## 15. Falsi positivi individuati

Trovati applicando i rilevatori agli esperimenti reali, e corretti nel rilevatore, mai nei dati:

| Falso positivo | Correzione |
|---|---|
| `capital_changed` ha province in `from` e `to`: 4 «Stati inesistenti» per seed | Controllati come province |
| Nello schema 1 le merci annuali non hanno la domanda: 2200 falsi errori «consumato oltre la domanda» per corsa | L'identità si controlla solo se la domanda è registrata; altrimenti è un limite dei dati |
| `civil_war MOS–MOS`: una relazione con se stessi | È la convenzione dello scenario per le guerre civili; ammessa solo per questo tipo |
| 944 rilevazioni di sviluppo fermo in Stati già tutti al livello 5 | Separate: «al tetto della regola dei 240 mesi (criticità A)», Low. Restano High solo gli Stati fermi sotto il tetto con i mezzi per investire |
| 186 correlazioni nel seed 1444, quasi tutte tra le criticità strutturali | Regole strutturali escluse: ne restano 2 |
| Delhi e Yuan «occupati» per 50 anni senza guerra | Sono le province che lo scenario assegna a Lodi e agli Oirati. È la classe `ScenarioControl` del motore (`military_report.cpp`), voluta: ora è un avviso, «controllo di fatto dello scenario, mai risolto» |
| Tra seed, una variante delle soglie contava come stasi in 7 seed su 9 | Contano solo gli episodi confermati |
| Tutti i 126 mercati «inattivi» nell'istantanea iniziale, prima di qualsiasi scambio | L'istantanea prima del primo giorno non è una rilevazione di inattività |
| Una guerra lunga | Con battaglie o cessioni è Historical Outcome, Information |
| Un tesoro grande | Se non cresce e la spesa è normale è ricchezza giustificabile, non segnalata |
| 110 Stati senza sovrano | Limite dei dati dello scenario, non trono vacante |
| Uno Stato subordinato inattivo | Mancanza di opportunità, Information |

**Falsi positivi esclusi nei test:**
- un disavanzo isolato resta Low e non confermato;
- un tesoro negativo non è un errore tecnico;
- un esercito fermo in pace non è bloccato;
- un mondo senza guerre ma attivo non è in stasi;
- un impero grande e stabile è un predominio, Information;
- un'età impossibile su una nascita stimata è un avviso.

## 16. Metriche mancanti

**Per queste diagnosi servono modifiche al motore, non autorizzate:**

| Diagnosi richiesta | Che cosa manca |
|---|---|
| Spesa militare sproporzionata per Stato | La spesa militare è registrata solo per il mondo |
| Disavanzo persistente mese per mese | Per Stato si registra un mese ogni dieci anni |
| Esercito isolato (nessuna via di rifornimento) | Le vie di rifornimento non sono registrate |
| Ordini incompatibili con lo stato dell'esercito | Gli ordini non sono registrati |
| Battaglie con partecipanti inesistenti | Le battaglie sono solo nel salvataggio e nei contatori |
| Perdite degli assedianti; perdite per Stato e per causa | Non registrate |
| Contratti duplicati, prestiti non riconciliabili | Contratti e prestiti sono registrati solo in aggregato per Stato |
| Motivo della fine di un'alleanza | Non registrato (e nessuna alleanza finisce) |
| Parti dei trattati diversi dalla pace | Solo il numero |
| Sviluppo provinciale nel tempo | Solo nel salvataggio finale |
| Declino delle istituzioni, insoddisfazione | Nessuna misura dedicata; la stabilità è registrata ma non è un'istituzione |

**Non esistono nel modello:**
- **Demografia: non simulata.** Nessun rilevatore usa popolazione, e nessuno misura una disuguaglianza sociale. Il Gini di ECO-CONC misura i tesori degli Stati.
- Scorte di Stato e dei mercati: nessun rilevatore le inventa.

**Le corse prima della 1.4 non registrano:**
- debito;
- logistica;
- eserciti uno per uno;
- registro di guerre, assedi e regni;
- corti;
- province tenute.

Su quelle corse 19 rilevatori su 63 scrivono «dati non registrati in questa corsa», mai zero.

## 17. Compatibilità con i vecchi esperimenti

| Formato | Esperimento | Esito |
|---|---|---|
| `aeternum-activity/1` | 10 esplorativi, campagna completa | Letti; 19 limiti dei dati dichiarati |
| `aeternum-activity/2` | `overhead_1_3` | Letto; 23 limiti dei dati (20 anni) |
| `aeternum-activity/3` | Tre corse da 50 anni della 1.4 | Lette; 3 limiti dei dati |
| `aeternum-report/1` | Test sintetico | Letto; i rilevatori senza dati sono limiti |
| `aeternum-report/2` | Copie dei report della 1.4 prima della rigenerazione | Lette: 569 e 544 episodi, 47 e 41 limiti |
| `aeternum-report/3` | Report rigenerati | Nuovo campo `diagnostics`; `deep` e le sezioni 1–11 invariati |

**Prima di aggregare, `seeds` confronta le identità.** Corse con chiavi diverse restano in gruppi separati, salvo due casi:
- i checksum dimostrano l'equivalenza sullo stesso seed;
- l'opzione `--allow-mixed`, dichiarata nel confronto.

I dieci seed esplorativi sono stati confrontati in due modi:
- `ten_seeds_1444_1544_strict` tiene separate le due identità: 9 più 1;
- `ten_seeds_1444_1544` li riunisce con `--allow-mixed`. La sola differenza è la correzione del testo tagliato, che cambia il solo seed 8191 dal 1536 (§6).

Nessuna nuova simulazione è stata eseguita: né campagne complete, né ripetizioni delle esplorative, né corse brevi.

**Un limite preesistente:** la campagna completa ha lo stesso identificativo della corsa da cui è ripresa (`verify_1444_fixed`). I loro report e la loro diagnostica finiscono nella stessa cartella. Lì ora c'è la campagna completa, come nella fase 1.4.

## 18. Risultati dei test

| Suite | Esito |
|---|---|
| `test_anomaly.js` | **43/43**: 2 sul catalogo, 7 tecnici (checksum compresi), 7 economici, 6 militari, 5 politici, 5 geopolitici, 6 su gravità, confidenza, durata, risoluzione, correlazioni, ricorrenza e determinismo, 1 di compatibilità con report/1, 4 sugli esperimenti archiviati |
| `test_report.js` | 22/22, con la campagna completa |
| `test_validation.js` | 12/12 |
| CI | 1281 superati, 1 saltato, 0 falliti (408,6 s). Il test saltato è GRIB: `AETERNUM_GRIB_SAMPLE` non è impostata, quindi è saltato, non superato |
| Release | 1281 superati, 1 saltato, 0 falliti (402,8 s). Stesso test GRIB saltato, per lo stesso motivo. Le due suite sono state eseguite in sequenza; la build non aveva nulla da ricompilare, perché nessun sorgente è cambiato |

## 19. Overhead

| Misura | Valore |
|---|---|
| Sulla simulazione | **Zero.** Il motore non è stato modificato: hash dei sorgenti `8036ea345d43` e delle regole `8a3d5ac9987e`, gli stessi delle corse della 1.4. Il binario congelato della 1.4 (`dcb4855ee423`) resta quello di riferimento. Il determinismo non può cambiare |
| Analisi di una corsa da 50 anni (1.4) | 0,29 s di analisi, 32 MB |
| Analisi di una corsa da 100 anni con salvataggio da 44 MB | 0,43 s, 76 MB |
| Analisi della campagna completa, 378 anni, con salvataggio | 1,36 s, 137 MB |
| Rigenerazione di tutti i 14 report archiviati, con la diagnostica | 17 s |
| Confronto dei dieci seed | 6–9 s |
| Checksum di tutto l'archivio, 69 coppie | 0,07 s |

## 20. Criticità strutturali monitorate

Sono nel catalogo come casi di riferimento, con baseline, fonte e livello della causa. **Il loro ripetersi non è una regressione della fase 1.5.**

| Criticità | Baseline 1.2 | Osservato ora | Stato | Causa |
|---|---|---|---|---|
| **A. Arresto dello sviluppo** | Livello 5; arresto 1475–1515, mediana 1488; 240 mesi | Primo arresto 1476–1516 nei dieci seed; campagna completa: 1484, 92,8% delle province possedute a 5 | Confermata, 10/10 e campagna completa. Le corse da 50 anni finiscono troppo presto | Verificata nel codice (1.2) |
| **B. Accumulo delle tesorerie** | 470 mesi nel 1544; 1,36 milioni nel 1821 | 454–479 mesi nel 1544 nei dieci seed; 1786 mesi e 1.360.386 d.c. nel 1821 | Confermata ovunque | Probabile: conseguenza di A |
| **C. Immobilità territoriale** | 259 Stati; 5 cambi 1544–1821; nessuna annessione; prevale vassalize | 259 Stati in ogni corsa; 5 cambi dal 1544 nella campagna completa; annex mai usata; vassalize 39% nel seed 1444 | Confermata nella campagna completa e in 9 seed su 10. **Il seed 7 è diverso**: cede più province, come già nella tabella della 1.2 | Verificata nel codice (1.2) |
| **D. Alleanze permanenti** | 0 finite in 10 seed; rifiuti ×3,7 | 0 finite ovunque; rifiuti ×3,3–×4,5 nei seed, ×5,65 nella campagna completa | Confermata ovunque | Verificata nel codice (1.2) |

## 21. Problemi ancora aperti

Per ognuno: anomalia osservata, interpretazione, causa e correzione.

1. **Guerra civile moscovita eterna.**
   - Osservata in 10 seed su 10 e nella campagna completa.
   - Interpretazione: un dato dello scenario che nessuna regola chiude.
   - Causa verificata con una ricerca nel codice; effetto sul gioco non misurato.
   - Correzione non autorizzata.
2. **Grandi potenze inattive con tesori enormi.**
   - Osservate in 10 seed su 10: Ashikaga, Ayutthaya, Hafsidi, Khmer e Timuridi sempre; Ottomani, Ungheria e Francia quasi sempre.
   - Interpretazione: inattività decisionale, non mancanza di mezzi.
   - Causa probabile: le criticità A, C e D (niente da comprare, poche conquiste, guerre bloccate dai legami). Non verificata Stato per Stato.
   - Correzione non autorizzata.
3. **Controllo di fatto dello scenario mai risolto** (Delhi, Yuan).
   - Osservato nei tre seed della 1.4.
   - Interpretazione: comportamento voluto del motore (`ScenarioControl`), ma dura per tutta la corsa.
   - Causa verificata nel codice.
   - Da decidere se debba mai risolversi.
4. **Le criticità A–D**, invariate e monitorate (§20).
5. **Un sovrano di Sunda di 127 anni**, su una data di nascita stimata dal motore. Dati, non regole.
6. **La campagna completa condivide l'identificativo** con la corsa da cui riprende (§17).
7. **La soglia definitiva della stasi** non è stata scelta: sono disponibili la definizione configurata, quella settoriale e la sensibilità (§13).

## 22. Stato finale di Git

| Voce | Valore |
|---|---|
| Commit | `68796ca`, invariato |
| Voci di `git status` | 258: 83 modificate, 175 non tracciate. Le stesse dell'inizio della fase, perché i file nuovi stanno in cartelle già non tracciate (`tools/simulation_lab/`, `docs/reports/simulation_lab/`) |
| In stage | Niente |
| Commit e push | Nessuno |
| Gioco grafico | Mai avviato |
| Processi attivi | Nessuno |

**File nuovi:**
- `tools/simulation_lab/anomaly.js`
- `tools/simulation_lab/configs/anomaly_catalog.json`
- `tools/simulation_lab/test_anomaly.js`
- questo rapporto

**File modificati:**
- `tools/simulation_lab/report.js`: schema 3, sezione 12, cartella `anomalies/`, `stasisOver` con gli anni quieti, esportazioni;
- `tools/simulation_lab/README.md`.

**Nessun file in `src/`, `data/` o nei test C++ è stato toccato.**

La fase 1.6 non è iniziata.
