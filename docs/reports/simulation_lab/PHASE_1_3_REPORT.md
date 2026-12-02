# Simulation Lab: rapporto della fase 1.3

Fase eseguita il 6 novembre 2026. La fase 1.4 non è iniziata.

## Sintesi

**La reportistica decennale esiste e funziona sui dati già prodotti.** `tools/simulation_lab/report.js` legge una corsa del laboratorio e lo scenario, e scrive:
- la situazione iniziale;
- un report ogni dieci anni;
- il report conclusivo, oppure l'ultimo stato disponibile di una partita più corta;
- JSON, CSV e un manifesto.

Ogni report si rigenera dagli stessi dati con un risultato identico byte per byte.

**Sono stati generati 11 esperimenti e 2 confronti:**
- la campagna completa del seed 1444, con 39 report;
- le 10 esplorative 1444–1544, con 11 report ciascuna;
- il confronto dei 10 seed;
- una dimostrazione del periodo comune.

**Nessuna meccanica è cambiata.** In C++ cambia solo il registro del laboratorio: istantanea iniziale, cambi di capitale, capitale ed eserciti per Stato. Il checksum delle corse è invariato.

**Nuove simulazioni:** solo 10 corse a zero giorni, una per seed, per l'istantanea iniziale che le corse della 1.2 non avevano. Nessuna campagna.

### Tipi di dato

Ogni report usa queste etichette.

| Tipo | Significato | Esempio |
|---|---|---|
| Simulato | Letto dallo stato della partita | Uomini, tesori, sviluppo, conteggi del registro |
| Derivato | Calcolato da dati simulati con una regola scritta | Mediane, mesi di entrate, Stati subordinati |
| Ricostruito | Rifatto dallo scenario e dagli eventi | Relazioni e proprietari alla data, controllati contro la corsa |
| Statico | Dallo scenario | Nomi, capitali iniziali |
| Non disponibile | Assente dalla corsa | Demografia, fatica, obiettivo delle guerre |
| Interpretazione | Testo di questo documento | Mai nei report |

---

## 1. Baseline del repository

| Voce | Atteso dalla consegna 1.2 | Misurato all'inizio della fase |
|---|---|---|
| Commit | `68796ca` | `68796ca` |
| Voci Git | 258 | 258: 83 modificate, 175 non tracciate, 0 in stage |
| Formato di salvataggio | 26 | 26 |
| Test CI | 1272 superati, 1 saltato | Confermato all'avvio della fase |
| Test Release | 1272 superati, 1 saltato | Confermato |
| Esplorative 1444–1544 | 10 | 10 completate e 1 fallita, in `tools/simulation_lab/runs/` |
| Campagna completa | Seed 1444 | `continuation_1444_to_1821`, ripresa dal 1544 |

**La struttura reale coincide con quella documentata nella 1.2.** Ogni corsa contiene:
- `metadata.json`, `manifest.json`, `result.json`;
- `activity.jsonl`, una riga all'anno;
- `events.jsonl`;
- `states.jsonl`, ogni dieci anni e alla fine;
- `ai.jsonl`, ogni dieci anni;
- `checksum.json` e `performance.json`.

**Mancavano due cose:**
- l'istantanea per Stato del 1444, perché la corsa scriveva solo la riga mondiale di partenza;
- i cambi di capitale.

---

## 2. Architettura della reportistica

Riusa ciò che c'è; aggiunge un solo strumento, e nessuna dipendenza oltre a Node.

| Componente concettuale | Dove | Nuovo o riusato |
|---|---|---|
| Raccolta dei dati | `src/sim/world_activity.*` | Riusato, con 3 aggiunte (§4) |
| Istantanee temporali | `states.jsonl` della corsa; `snapshotOf` in `report.js` | Riusato e aggiunto |
| Cronologia storica | Relazioni, proprietari e capitali alla data | Aggiunto, ricostruito dagli eventi |
| Riepiloghi di nazioni, guerre, economia, militare, politica, territorio, anomalie | Sezioni di `markdownOf`, tabelle di `tablesOf` | Aggiunto |
| Confronto tra esperimenti | `compareRuns` | Aggiunto, con le stesse soglie di `configs/stasis.json` |
| Archiviazione | `tools/simulation_lab/reports/<experiment_id>/` | Aggiunto |
| Analisi della 1.2 | `analyze.js` | Invariato |

**Flusso:**

```
runs/<corsa>/            dati originali, mai scritti dal generatore
   + data/campaigns/      scenario: relazioni, proprietari e capitali iniziali
        │
     report.js run        istantanee → aggregazioni → Markdown, JSON, CSV
        │
reports/<experiment_id>/  decennial/, final/, json/, tables/, calendar.json, manifest.json
reports/comparisons/<nome>/   comparison.md, .json, .csv
```

---

## 3. Schema dei dati

**Schema del report: `aeternum-report/1`.** Ogni file JSON contiene:

| Campo | Contenuto |
|---|---|
| Intestazione | `schema`, `experiment_id`, `seed`, `date`, `kind` (`initial`, `decade`, `final`, `last_available`), `reached` |
| `available` | Cosa c'è per quella data |
| `period` | Da, a, anni, ultimo anno parziale |
| `world` | Stato del mondo alla data |
| `rankings` | Cinque classifiche separate |
| `economy_stock`, `military_stock` | Valori alla data |
| `flows` | Somme del periodo |
| `cumulative` | Somme dall'inizio |
| `wars` | Iniziate, concluse con durate, in corso con durata maturata |
| `states` | Per Stato |
| `rising`, `declining` | Stati in crescita e in calo |
| `territorial_events`, `diplomatic_events` | Eventi del periodo |
| `ai` | Contatori dell'IA del decennio |
| `checks` | Incoerenze tra ricostruzione e corsa |

**Schema della corsa: `aeternum-activity/2`** dalla fase 1.3, scritto nella prima riga di `activity.jsonl`. Le corse precedenti non hanno il campo e vengono trattate come versione 1.

**Identificativi stabili:**

| Oggetto | Identificativo |
|---|---|
| Stato | Sigla (`OTT`) |
| Provincia | Id della mappa (`milano`) |
| Guerra | `a|b|data di inizio` |
| Istantanea | Data ISO |
| Esperimento | `experiment_id` |

**Unità:** i soldi sono in ducati di conto (d.c.). Il motore li conta in millesimi, e il generatore li divide per mille una volta sola.

---

## 4. Calendario dei report

| Rilevazione | Data | Contenuto |
|---|---|---|
| Iniziale | 1444-01-01 | Il mondo prima del primo giorno |
| Decennali | 1454-01-01, 1464-01-01, …, 1814-01-01 | 37 rilevazioni, ognuna sui 10 anni precedenti |
| Conclusiva | 1821-12-31 | 1814–1821: 8 anni, l'ultimo senza i conti di dicembre |

**Totale per una campagna completa: 39**, verificato dal test `a full campaign has 39 dates` e dalla campagna reale.

**Le date sono quelle del motore:**
- l'istantanea decennale viene scritta il 1° gennaio, dopo la chiusura dell'anno;
- il periodo di un report va dal 1° gennaio dell'anno della rilevazione precedente al 31 dicembre dell'anno prima della propria data;
- `report.js` usa la stessa aritmetica del motore, gregoriana prolettica. Test: 1700 e 1800 non bisestili, 1600 e 1448 sì, 1444-01-01 → 1821-12-31 = 138.061 giorni.

### Date mancanti (§4.1)

- **Senza dati per Stato:** il report lo dice e non mostra classifiche né valori. Nulla viene interpolato.
- **Partita conclusa prima del 1821:** l'ultimo report si intitola «Ultimo stato disponibile, *data* (la partita non arriva al 1821)». Un report conclusivo non compare mai.
- **`calendar.json`:** elenca ogni data con `reached` e `available`. Per le esplorative, 28 date risultano non raggiunte.

### Istantanea iniziale delle corse della 1.2

Ricostruita da `runs/initial_<seed>`, una corsa a zero giorni con lo stesso seed e lo stesso scenario. Viene accettata solo se la sua prima riga coincide con quella della corsa: è successo per tutti e 10 i seed.

**Non dipende dal seed:** il seed cambia solo le corti, non le righe per Stato. Il report la segnala come «ricostruita».

**Limite:** nell'istantanea iniziale le entrate del mese sono 0, perché nessun mese è ancora stato chiuso. Il tesoro in mesi di entrate risulta quindi «n.d.».

---

## 5. Report generale

Ogni report ha le stesse dieci sezioni:

1. Sintesi generale
2. Situazione geopolitica
3. Economia
4. Militare
5. Politica e diplomazia
6. Cambiamenti territoriali
7. World Activity
8. Anomalie e criticità
9. Confronto con la rilevazione precedente
10. Limiti dei dati

**Il report conclusivo aggiunge** la traiettoria dell'intera partita e la stasi sull'intero periodo.

### Esempio reale

Dal report decennale del 1544, seed 1444 (`reports/verify_1444_fixed-…/decennial/1544-01-01.md`):

```
| Misura | Valore | Tipo |
|---|---:|---|
| Stati con terre | 259 | stato alla data |
| Province | 2934 | stato alla data |
| Con proprietario | 1717 | ricostruito dagli eventi |
| Senza proprietario | 1217 | ricostruito dagli eventi |
| Stati indipendenti | 184 | derivato: con terre, non soggetti ad alcun legame di dipendenza |
| Stati subordinati | 74 | derivato: soggetti di vassallaggio, tributo, appannaggio, Impero, confederazione, sovranità nominale, dominio |
| Stati minori in unione personale | 1 | derivato: restano Stati separati |
| Guerre in corso | 0 | stato alla data |
| Alleanze | 40 | stato alla data |
| Uomini in armi | 240.000 | stato alla data |

Relazioni e proprietari ricostruiti coincidono con i conteggi della corsa.
```

**Ogni report riporta la propria provenienza:**
- esperimento e seed;
- scenario;
- hash di binario, sorgenti, regole, geografia e IA;
- chiave di configurazione;
- stato della corsa.

**Unioni personali:** il minore resta uno Stato separato, conteggiato come «Stati minori in unione personale». Non viene fuso con il maggiore.

---

## 6. Report economico

| Grandezza | Tipo | Unità | Fonte | Aggregazione |
|---|---|---|---|---|
| Tesori sommati, media, mediana, 10° e 90° percentile | Stock alla data | d.c. | `states.jsonl` | Sugli Stati con terre |
| Tesoro in mesi di entrate | Derivato | mesi | `states.jsonl` | Tesoro / entrate dell'ultimo mese, mediana e 90° percentile |
| Entrate e uscite dell'ultimo mese | Flusso di un mese | d.c./mese | `states.jsonl` | Somma |
| Entrate, uscite, reddito netto, spese militari del periodo | Flusso del periodo | d.c. | `activity.jsonl` | Totale e media mensile sui mesi chiusi |
| Sviluppo guadagnato e perso, bancarotte, crisi, contratti | Eventi del periodo | punti o eventi | `activity.jsonl` | Somma |
| Prodotto, consumato, mancato per merce | Flusso del periodo | unità del motore | `activity.jsonl` | Somma |
| Stati con prestiti, Stati falliti | Alla data e cumulato | Stati | `states.jsonl` | Conteggio |

**Accorgimenti nei report:**
- La somma dei tesori è dichiarata «somma di conti nazionali, non ricchezza del mondo».
- Le tonnellate di cereali sono dichiarate come unità del motore, perché non sono tonnellate reali (E4.5.2).

### Criticità della 1.2, visibili nei report

| Criticità | Valore nel report | Dove |
|---|---|---|
| Tesoro mediano in mesi di entrate | 471,1 (mediana dei 10 seed, 1544); 1786,2 (seed 1444, 1821) | Confronto dei 10 seed; report conclusivo |
| Tesori sommati nel 1821 | 1.363.618 d.c. | Report conclusivo |
| Sviluppo guadagnato | Decennio 1814–1821: 5 punti; mediana dei 10 seed nel 1534–43: 4,5 | Ogni report; confronto |
| Tetto d'investimento dell'IA a 240 mesi | Citato nella riga della criticità | Sezione 8 di ogni report |

Nessuna è stata corretta.

---

## 7. Report militare

| Grandezza | Tipo |
|---|---|
| Uomini in armi, eserciti, dimensione media, guerre in corso, province occupate | Alla data |
| Guerre iniziate e concluse, battaglie, assedi iniziati, vinti e tolti, reggimenti reclutati, massimo mensile di uomini | Nel periodo |
| Perdite in battaglia, per fame, per freddo e caldo | Nel periodo **e** dall'inizio, in colonne separate |
| Durata delle guerre concluse | Media e mediana, dalle date degli eventi mensili |
| Guerre in corso | Solo durata maturata, mai una durata finale |

- **Guerre dallo scenario:** una guerra iniziata prima del 1444 è segnalata, e la sua durata conta solo dal 1444.
- **Classifiche per Stato:** uomini; dal 1° gennaio 1444 anche il numero di eserciti.

**Esempio reale** dal decennio 1534–1543, seed 1444:

```
| Nel periodo | Valore | Dall'inizio |
| Guerre iniziate | 4 |  |
| Battaglie | 20 |  |
| Perdite in battaglia | 5470 | 238.412 |
| Perdite per fame | 11.753 | 527.770 |
| Perdite per freddo e caldo | 1249 | 23.996 |

Guerre concluse nel periodo: 4; durata media 1,63 anni, mediana 1,46 anni.
```

**Non disponibili:** fatica, approvvigionamento e assedi persi in battaglia. Gli assedi tolti sono riportati a parte. I dati logistici esistono con `--logistics-report`, ma non fanno parte delle corse del laboratorio.

---

## 8. Report politico e diplomatico

| Grandezza | Fonte |
|---|---|
| Stati indipendenti, subordinati, minori in unione personale | Derivati dalle relazioni ricostruite alla data |
| Relazioni per tipo | Ricostruite e confrontate con i conteggi della corsa |
| Cambi di sovrano, cambi di regime, sudditi che si separano, alleanze e vassallaggi nuovi e finiti, unioni di corona, patti, matrimoni | Stato della partita, confronto mensile |
| Successioni, crisi di successione, reggenze, abdicazioni, troni contesi, guerre civili per un trono, unioni personali finite, incorporazioni, rivoluzioni, colpi di Stato, dichiarazioni di guerra, trattati di pace | Tipo di voce del registro |
| Perché non nasce una guerra; indipendenza; guerre dinastiche | `ai.jsonl`, ogni dieci anni |

**Distinzioni rispettate:**
- **Unione personale e sovrano comune:** Stati separati.
- **Annessione:** cambio di proprietario con uno Stato che scompare. Mai osservata.
- **Incorporazione:** voce `incorporation`.
- **Vassallizzazione:** legame `vassal` nuovo.
- **Indipendenza:** legame di dipendenza finito.

### Criticità della 1.2, misurate in ogni report

| Criticità | Valore |
|---|---|
| Alleanze finite dall'inizio | 0, fino al 1821 |
| Guerre non dichiarate per un legame | 3713 nell'ultimo decennio del seed 1444 |
| Vassallaggi rispetto alle cessioni | I vassallaggi nuovi sono nella sezione 5; i cambi di proprietario nella sezione 6 |

**«Morti dei sovrani» e «pretendenti»:** non ci sono come voci a sé. Si vedono come cambi di sovrano, successioni e troni contesi.

---

## 9. Report territoriale

| Per periodo | Fonte |
|---|---|
| Cambi di proprietario, con provincia, da e a | `events.jsonl` |
| Cambi di controllore | Confronto mensile |
| Cessioni registrate | `ceded_from` |
| Liberazioni di province occupate | Registro |
| Stati scomparsi e nuovi | `events.jsonl` |
| Cambi di capitale | `events.jsonl` dalla fase 1.3; per le corse precedenti: «non registrati» |

- **Classifiche separate**, senza indice composito: province possedute, sviluppo, uomini, tesoro, entrate dell'ultimo mese.
- **Stati in crescita e in calo:** i primi cinque per variazione di province, poi di sviluppo, rispetto alla rilevazione precedente.
- **Cronologia delle nazioni:** in `tables/states.csv`, una riga per Stato e per rilevazione, e in `tables/territory.csv`.
- **«Prima apparizione nella simulazione»:** è la prima riga dello Stato in `states.csv`. Non va confusa con la nascita storica.

---

## 10. Limiti demografici

Ogni report dichiara: **«Demografia: non simulata.»** Popolazione, natalità, mortalità, urbanizzazione e migrazioni non esistono nel motore, e lo sviluppo non è una popolazione.

**Dati statici esistenti ma non usati:** la tabella HYDE della fase E4.5.3 interrotta (`data/world/agriculture/hyde33_1444.json`). Va tenuta distinta dai risultati simulati, ed è rinviata alla roadmap demografica.

---

## 11. World Activity Timeline

Ogni report mostra le cinque categorie del decennio e la differenza rispetto al precedente. Sono conteggi grezzi con gli stessi campi di `configs/stasis.json`, mai sommati tra loro. Quando i due periodi hanno lunghezza diversa, il report lo dice: è il caso del conclusivo, con 8 anni contro 10.

Il report conclusivo ha anche:
- la traiettoria di tutte le 39 rilevazioni;
- la sezione «Stasi nell'intera partita», con la definizione usata, i periodi trovati e il silenzio più lungo di ogni categoria.

**Esempio reale**, dal report conclusivo del seed 1444:

```
Nessun periodo di stasi secondo questa definizione.

| Categoria | Soglia annua di quiete | Silenzio più lungo (anni a zero) |
| Politica   | 1,0 | nessun anno a zero |
| Militare   | 1,8 | 1524–1526, 3 anni |
| Economia   | 8,1 | 1640–1644, 5 anni |
| Territorio | 1,8 | 1549–1553, 5 anni |
| Diplomazia | 0,4 | 1534–1536, 3 anni |
```

**Le criticità strutturali** (sviluppo, tesori, territorio, alleanze) sono nella tabella fissa «Criticità strutturali note dalla fase 1.2» di ogni report: valore del periodo e riferimento alla 1.2.

Ogni report dice anche che la sola assenza di guerre non è stasi.

---

## 12. Confronto tra seed

`report.js compare` mette a confronto più corse. Per ogni data comune e per 18 misure calcola: media, mediana, deviazione standard, minimo, massimo, 10° e 90° percentile.

**Regole:**
- solo le date coperte da tutte le corse incluse;
- escluse le corse non completate, con il motivo;
- segnalate le configurazioni diverse del motore;
- conteggio delle corse in cui uno Stato è tra i primi cinque per sviluppo.

### Confronti prodotti

**`reports/comparisons/ten_seeds_1444_1544/`**
- 10 corse;
- `exploratory_8191` esclusa, perché fallita;
- 2 configurazioni segnalate: il seed 8191 rifatto usa il binario corretto.

**Esempio reale al 1544-01-01:**

```
| Misura | Media | Mediana | Dev. std. | Min | Max | 10° | 90° |
| Stati con terre | 259,0 | 259,0 | 0,0 | 259,0 | 259,0 | 259,0 | 259,0 |
| Alleanze | 40,2 | 40,0 | 1,6 | 38,0 | 43,0 | 38,9 | 42,1 |
| Tesoro mediano in mesi di entrate | 470,8 | 471,1 | 7,2 | 453,6 | 479,4 | 465,6 | 476,6 |
| Cambi di proprietario nel decennio | 0,4 | 0,0 | 1,3 | 0,0 | 4,0 | 0,0 | 0,4 |
| Sviluppo guadagnato nel decennio | 5,2 | 4,5 | 3,9 | 1,0 | 13,0 | 1,9 | 11,2 |
```

**`reports/comparisons/full_with_a_shorter_run/`** dimostra il periodo comune: la campagna completa confrontata con un'esplorativa si ferma al 1544. Il periodo 1544–1821 non si può confrontare, perché solo una corsa lo copre.

---

## 13. Formati prodotti

Per ogni esperimento, in `reports/<experiment_id>/`:

| Formato | File |
|---|---|
| Markdown | `decennial/<data>.md`; `final/<data>.md` |
| JSON | `json/<data>.json`, schema `aeternum-report/1` |
| CSV | `tables/states.csv`, `wars.csv`, `economy.csv`, `military.csv`, `armies.csv`, `territory.csv`, `diplomacy.csv`, `activity.csv`, `anomalies.csv` |
| Calendario | `calendar.json` |
| Provenienza | `manifest.json` |

**Coerenza tra formati:** il test `JSON, CSV and Markdown say the same numbers` la verifica.

**Dimensioni:** tutti i report e i confronti occupano 26 MB. La sola campagna completa produce 39 Markdown, 39 JSON, 9 CSV, e `states.csv` ha 10.180 righe.

---

## 14. Archiviazione

- **Struttura:** `tools/simulation_lab/reports/`, accanto a `runs/`. I dati originali non vengono copiati, ma indicati per hash.
- **Manifesto di ogni esperimento:**
  - corsa sorgente;
  - hash di ciascun file letto;
  - hash di binario, sorgenti, regole, geografia e IA, con la chiave di configurazione;
  - corrispondenza tra lo scenario sul disco e quello della corsa;
  - hash del generatore e della configurazione delle soglie;
  - hash di ogni file scritto;
  - storia delle rigenerazioni, con l'indicazione se ingressi e uscite sono rimasti uguali.
- **Corse mai scritte:** test `the run itself is never written to`.
- **Rigenerazione:** stessi ingressi, stesse uscite, byte per byte (test e manifesto). Il manifesto della campagna completa registra 6 rigenerazioni precedenti all'attuale, tutte con gli stessi ingressi:
  - 3 con uscite uguali;
  - 3 con uscite diverse, una per ogni modifica del generatore durante lo sviluppo: allineamento delle tabelle, sezione sulla stasi, provenienza delle capitali.

  L'ultima, fatta senza modifiche, ha dato uscite identiche.

---

## 15. Test eseguiti

| Suite | Superati | Saltati | Falliti |
|---|---:|---:|---:|
| CI (`aeternum_tests`) | 1274 | 1 | 0 |
| Release (`aeternum_tests`) | 1274 | 1 | 0 |
| `test_report.js`, nuovo | 17 | 0 | 0 |
| `test_validation.js` | 12 | 0 | 0 |

**Note sulle suite C++:**
- Eseguite una dopo l'altra, dopo l'ultima modifica al C++.
- **Test saltato:** `Grib.ReadsARealEra5FileWhenOneIsGiven`, perché `AETERNUM_GRIB_SAMPLE` non è impostata.
- **Test nuovi:** 2, `WorldActivityRecord.TheInitialSnapshotIsTheWorldBeforeItsFirstDay` e `AMovedCapitalIsAnEvent`.
- Nessun test esistente modificato.
- Il checksum della corsa breve di `LabDeterminism` resta `864bd3460985a148`, come prima.

**Test dei report** (`test_report.js`), su corse sintetiche e sulla campagna completa reale:

| Area | Test |
|---|---|
| Calendario | 39 date; 11 per una corsa al 1544; bisestili e secoli; 138.061 giorni |
| Statistiche | Mediana, percentili, dispersione; dati mancanti esclusi, non contati come zero |
| CSV | Celle con virgole e virgolette |
| Stock e flussi | Somme del periodo, valori alla data, etichette |
| Guerre | Durata finale delle concluse, solo maturata delle aperte, identificativi unici |
| Ricostruzione | Relazioni e proprietari; un'incoerenza viene segnalata |
| Date senza dati | Dette, mai riempite |
| Partita corta | Mai un report conclusivo |
| Coerenza | JSON, CSV e Markdown |
| Rigenerazione | Identica, e tracciata |
| Corsa sorgente | Mai scritta |
| Confronto | Periodo comune, esclusioni, configurazioni diverse |
| Anomalie | Assenza di guerre mai chiamata stasi; mai «bug» |
| Campagna reale | 39 report, ricostruzione uguale alla corsa in tutte le date |

---

## 16. Nuove simulazioni

**Dieci corse a zero giorni**, `runs/initial_<seed>` per i 10 seed della 1.2:

| Voce | Valore |
|---|---|
| Binario | `aeternum_sim_1_3.exe`, con il registro della 1.3 |
| Durata | Circa 2–3 secondi ciascuna |
| Scopo | Solo l'istantanea iniziale per Stato |
| Verifica | Prima riga identica a quella delle corse archiviate |

Nessuna campagna, esplorativa o completa, è stata eseguita.

---

## 17. Problemi ancora aperti

### Metriche disponibili e mancanti

| Area | Disponibili | Mancanti |
|---|---|---|
| Mondo | Stati, province, indipendenti, subordinati, relazioni per tipo | Capitali nelle corse della 1.2: dallo scenario, con avviso |
| Economia | Tesori, entrate, uscite, spese militari, sviluppo, bancarotte, prestiti, crisi, contratti, merci | Debito in d.c. per Stato (solo il numero di prestiti); scorte alla data; prezzi |
| Militare | Uomini, eserciti, battaglie, assedi iniziati, vinti e tolti, reggimenti, perdite per causa, durate delle guerre | Fatica, approvvigionamento, obiettivo ed esito di ogni guerra, assedi persi |
| Politica | Successioni, reggenze, regimi, rivoluzioni, contese, unioni, separazioni | Morti dei sovrani come voce a sé; pretendenti per nome |
| Territorio | Proprietari, controllori, cessioni, Stati nati e scomparsi; capitali dalla 1.3 | Superficie in km² per Stato |
| Demografia | Nulla | Tutto: non simulata |

**Altri limiti:**
- Le corse della 1.2 hanno l'istantanea iniziale solo attraverso le corse a zero giorni. Le nuove corse la scrivono da sole.
- Il report conclusivo copre 8 anni, non 10. Il dicembre 1821 non ha i suoi conti, perché si chiuderebbero il 1° gennaio 1822.
- Il confronto 1544–1821 tra seed attende le quattro campagne complete rinviate alla fase 1.9.
- Le criticità della 1.2 (sviluppo, tesori, territorio, alleanze) restano aperte: qui sono solo misurate.

---

## 18. Stato finale di Git

| Voce | Valore |
|---|---|
| Commit | `68796ca` |
| Voci totali | **258**: 83 modificate, 175 non tracciate |
| In stage | 0 |
| Commit o push | Nessuno |

**Rispetto all'inizio della fase, nessuna voce nuova:**

| Percorso | Modifica | Perché non aggiunge una voce |
|---|---|---|
| `src/sim/world_activity.*`, `src/sim/lab.cpp`, `tests/test_simulation_lab.cpp` | Modificati | Già non tracciati |
| `tools/simulation_lab/report.js`, `test_report.js`, `reports/`, `runs/initial_*` | Nuovi | Dentro `tools/`, già non tracciata |
| Questo documento | Nuovo | Dentro `docs/reports/simulation_lab/`, già non tracciata |

**Nessuna operazione distruttiva.** Nessun gioco grafico avviato. Nessun processo rimasto attivo.
