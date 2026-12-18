# AETERNUM — Fase 4.5: architettura degli scenari storici

Priorità 4, quinta microfase. Data: 14 dicembre 2026. Formato dei salvataggi: **36, invariato**. Schema degli
scenari: **1**.

## A. Verdetto

**Completata con riserve.**

Cosa funziona:
- ogni scenario ha un manifesto (`data/campaigns/<id>/scenario.json`) con id stabile, schema versionato, versione dei
  dati, moduli, provenienza generale, limiti e requisiti;
- un lettore (`world::load_scenario`) e un validatore (`world::validate_scenario`) separati dai salvataggi, con tre
  gravità: errore, avviso, informazione;
- una sola funzione costruisce una nuova campagna da uno scenario (`sim::start_scenario`): una candidata a parte che
  sostituisce la partita in corso solo se è stata costruita per intero e passa gli invarianti;
- lo scenario esistente (`world_1444`, più quello dimostrativo `demo_1444`) passa dalla nuova architettura **con le
  stesse checksum di prima**, al giorno 0 e nei giorni successivi;
- la natura di ogni dato (documentato, ricostruzione, approssimazione, originale AETERNUM, sconosciuto) viene dai file
  di provenienza già esistenti;
- CI e Release passano per intero.

Le riserve, in dettaglio nella sezione L:
1. Eserciti e tesori espliciti esistono nello schema e sono provati solo con fixture di test: nessuno scenario reale li
   usa, perché nessun dato storico li fornisce.
2. Restano nel motore riferimenti testuali e regole che presumono il 1444 (sezione B.3). Non impediscono un altro
   scenario, ma ne falserebbero alcune etichette.
3. Il laboratorio (`aeternum_sim lab`), l'esportatore e i benchmark costruiscono ancora la partita con la sequenza
   precedente, che dà lo stesso risultato. Solo il gioco e `aeternum_sim run` passano da `start_scenario`.
4. La prova manuale del proprietario resta rinviata al collaudo di fine macrofase.

## B. Audit precedente

### B.1 Flusso di una nuova partita prima della 4.5

| Passo | Dove | Cosa fa |
|---|---|---|
| 1 | `Application::init` (`src/app/application.cpp`) | Legge la mappa `data/geo/build/world.aegeo`, le regole (`sim::load_engine_rules`) e il grafo dei movimenti (`build_engine_graph`) una volta per sessione |
| 2 | `Application::load_campaign_data` | `world::load_campaign(data/campaigns/<id>/campaign.json)`, poi `world::validate_campaign` contro la mappa |
| 3 | idem | `sim_.emplace(campaign, setup)`: il `GameState` nasce **direttamente al posto della partita in corso** |
| 4 | `sim::install_core_rules` | Gestori degli eventi base (messaggi, fine dei regni) |
| 5 | `sim::schedule_documented_events` | Fine dei regni documentati nel file (168 in `world_1444`) |
| 6 | `sim::install_engine_systems` (`src/sim/engine.cpp`) | Nomi dei luoghi; territorio; economia (crea i conti e i **tesori iniziali**: entrate × `start.treasury_in_months_of_income`); valute; merci, mercanti, politiche, crisi; IA economica; esercito, **eserciti iniziali** (`raise_starting_armies`, dalle regole); IA militare; dinastie (**sovrani**: documentati se il file li ha, generati se il file non dice nulla, nessuno se il file descrive un governo collettivo/vacante/conteso); politica, statualità, ribellioni, Stati, araldica; strategia, diplomazia, trattati (dalle `relations` del file), IA diplomatica, pace, città, corone, eventi di corte; cronaca per ultima |
| 7 | `Application::start_campaign` (`menu_ui.cpp`) | Sceglie il giocatore, porta la camera sulla capitale |

La stessa sequenza (passi 2–6) era ripetuta in `aeternum_sim run`, `aeternum_sim lab`, `aeternum_export` e in circa
60 file di test.

### B.2 Dati: da file o nel codice

| Dato | Origine |
|---|---|
| Stati, nomi, colori, governi, capitali, sovrani, culture e religioni di corte | `campaign.json` (generato da `aeternum_history` da `data/history/1444`) |
| Province: titolare, controllore, autorità locale, pretese, attribuzione | `campaign.json` |
| Relazioni (101: vassallaggi, unioni, guerre, alleanze, …) | `campaign.json` |
| Provenienza per campo (5400 attribuzioni) | `data/provenance/campaigns/world_1444.json` |
| Geografia | `data/geo/build/world.aegeo` (unica per tutti gli scenari) |
| Tesori iniziali, eserciti iniziali, eredi, case dinastiche dei sovrani non documentati | **regole** (`data/rules/economy.json`, `military.json`, `dynasty.json`) |
| Nessun manifesto, nessuna versione dei dati dichiarata | la «versione» mostrata nel menu era la SHA-256 di `campaign.json` |

### B.3 Dipendenze dal 1444 trovate

| Dove | Cosa | Effetto su un altro scenario |
|---|---|---|
| `Simulation::Simulation` (`simulation.cpp:50`) | Una data iniziale illeggibile diventava **in silenzio** il 1° gennaio 1444 | Corretto per il nuovo percorso: `start_scenario` rifiuta una data non valida. Il costruttore resta com'è per gli altri chiamanti |
| `app/options.hpp`, `sim/lab.hpp`, `sim/main.cpp`, `export/main.cpp`, `heraldry/main.cpp` | `world_1444` come scenario predefinito o fisso | Nessuno per il gioco (si sceglie dal menu); gli strumenti vanno indicati a mano |
| `sim/dynasty.cpp` | Note «sovrano documentato nello scenario del 1444», «l'erede del 1444 non è nei dati» | Testo salvato nella partita ed entra nella checksum: non toccato, per non cambiare la baseline |
| `game/court_view.cpp`, `emblems.cpp`, `ruler_identity.cpp`, `state_card.cpp`, `economy_card.cpp`, `start_ui.cpp`, `ui_rml/hud_view.cpp` | Etichette «dati del 1444», «sul trono nel 1444» | Etichette sbagliate per un'altra data; compito delle fasi d'interfaccia (4.6–4.7) |
| `data/rules/statehood.json` | `documented_1444` per regime | Va generalizzato quando esisterà un secondo scenario |
| `sim/politics.hpp` | `Era::from = 1444` predefinito | Valore predefinito delle ere, sostituito dalle regole |
| `sim/politics.cpp:1197` | `STA` → «Collegio dei cardinali» | Presume il tag dello Stato della Chiesa |
| `sim/main.cpp` (`economy`) | Stati di esempio `VEN`, `OTT`, `TRL` | Solo lo studio economico |

Nessuna inizializzazione presupponeva la presenza di uno Stato specifico: le prove con tre Stati inventati (fixture) si
costruiscono e girano.

### B.4 Problemi di modularità e rischi

- La campagna nasceva al posto di quella in corso: un'eccezione durante l'installazione lasciava una partita a metà.
- La validazione era una funzione sola, con errori e avvisi ma senza informazioni, senza controlli sulle date, sulle
  relazioni ripetute o sulla provenienza.
- Nessuna versione dei dati e nessuno schema: un file di un formato futuro sarebbe stato letto come quello di oggi.
- Rischio di compatibilità: i salvataggi registrano `scenario` (id) e `scenario_sha256` (del solo `campaign.json`).
  Cambiare id o file di campagna avrebbe toccato i salvataggi.

**Modifica minima scelta**: un manifesto accanto al file di campagna, che resta com'è ed è generato dallo stesso
strumento. Lettore e validatore stanno in `world/`. La costruzione si concentra in `sim::start_scenario`, che esegue la
stessa sequenza di prima su una candidata. Nessun dato è stato spostato e nessun valore del codice è finito in JSON.

## C. Architettura finale

```
data/campaigns/<id>/scenario.json ─┐
data/campaigns/<id>/campaign.json ─┤ world::load_scenario   (struttura, ogni file letto una volta)
data/provenance/campaigns/<id>.json┘        │
                                            ▼
                               world::validate_scenario  (riferimenti contro mappa e regole)
                                            │  ScenarioReport: errori / avvisi / informazioni
                                            ▼ (solo se nessun errore)
                               sim::start_scenario       (candidata: copia del mondo, regole, eventi,
                                            │             sistemi, tesori ed eserciti dello scenario, invarianti)
                                            ▼
                       Application: sim_ = candidata      (la partita in corso cambia solo qui)
```

- **`world/scenario.{hpp,cpp}`** (libreria `aeternum_world`): `ScenarioManifest`, `parse_scenario_manifest`,
  `load_scenario`, `validate_scenario`, `scan_scenarios` (catalogo con id duplicati), `ScenarioReport`,
  `ScenarioProvenance`, `DataOrigin`. Non conosce la simulazione. Usa `sources::parse_provenance` per la provenienza
  e `provinces::sha256_hex` per le impronte.
- **`sim::start_scenario`** e **`sim::unit_type_ids`** (`sim/engine.{hpp,cpp}`), accanto a `complete_load` di 4.1:
  il caricamento di un salvataggio e l'avvio da uno scenario sono le due strade, separate, verso una partita.
- **`Application::load_campaign_data`**: lettura, validazione, candidata, sostituzione. In caso di fallimento la
  partita in corso resta com'era.
- **`aeternum_sim run`**: stesso percorso del gioco.
- **`aeternum_sim scenario ID [--all]`**: verifica uno scenario senza avviarlo. È il piccolo strumento diagnostico,
  da riga di comando, senza interfaccia nuova.

Il salvataggio non è stato toccato: `load_save` + `complete_load` ripristinano la partita e non rileggono lo scenario
(test 35).

## D. Modello dati

Schema 1, documentato in `docs/campaigns.md`.

| Campo | Regola |
|---|---|
| `schema` | Intero; diverso da 1 → errore `scenario.schema_unsupported`, il resto non viene letto |
| `id` | Chiave minuscola (`is_valid_key`), uguale alla cartella e all'`id` del file di campagna. Il nome mostrato può cambiare senza toccarlo |
| `start_date` | AAAA-MM-GG valido nel calendario gregoriano prolettico del motore; uguale a quella del file di campagna |
| `data_version` | Intero ≥ 1, alzato da chi cambia i dati. È distinto dalla versione del gioco (`kVersion`) e dal formato dei salvataggi (36) |
| `status` | `draft`, `in_review`, `reviewed` |
| `enabled` | Offerto o no per una nuova partita (per 4.6) |
| `geography` | La mappa richiesta; deve esistere |
| `modules` | `politics`, `territory` (obbligatori), `diplomacy`, `military`, `economy`, `provenance`; ognuno `{file, source, section}`, percorso relativo alla radice, senza `..` né percorsi assoluti |
| `provenance`, `limitations`, `requirements` | Testo, limiti mostrati con lo scenario, file di regole che devono esistere |

Le quattro versioni restano distinte:
- **schema** (1), il formato del manifesto;
- **dati** (`data_version` 1), la revisione del contenuto;
- **gioco** (`kVersion`);
- **salvataggio** (formato 36).

Il loader calcola anche due impronte:
- `content_sha256`, dei file di tutti i moduli;
- `campaign_sha256`, del solo file di campagna, la stessa che i salvataggi registrano già.

**Moduli di questa fase.** Nello schema 1 politica, territorio e diplomazia sono le tre sezioni (`nations`,
`provinces`, `relations`) dello stesso `campaign.json`: è così che il dataset storico li produce, e dividerli avrebbe
moltiplicato i file senza bisogno. Uno schema futuro potrà separarli, e lo schema 1 rifiuta una divisione che non
saprebbe leggere (`scenario.module_layout`).

`military` ed `economy` possono essere:
- `source: "rules"`: li generano le regole del motore. È il caso di `world_1444`;
- un file dello scenario con `armies` o `treasuries`. Gli eserciti dello scenario sostituiscono quelli delle regole;
  un tesoro dello scenario sostituisce quello calcolato.

**Estensione futura.** Un secondo schema avrà il suo lettore accanto a `parse_scenario_manifest`. Le migrazioni degli
scenari, se serviranno, staranno lì e non nel registro delle migrazioni dei salvataggi della 4.2. Con un solo schema
non è stato costruito alcun sistema di migrazione.

## E. Provenienza storica

Non è stato inventato nulla. La classificazione viene dai `kind` dei file di provenienza già esistenti
(`data/provenance/campaigns/*.json`, schema `aeternum-provenance/1`), letti per la prima volta dall'avvio di una
partita:

| `kind` | Natura (fase 4.5 §9) | `world_1444` | `demo_1444` |
|---|---|---:|---:|
| `attested` | documentato | 470 | 0 |
| `interpretation` | ricostruzione storica | 4930 | 0 |
| `estimate` | approssimazione dichiarata | 0 | 0 |
| `design_choice` | dato originale AETERNUM | 0 (+ predefinito) | 1 (+ predefinito) |
| `unknown` | sconosciuto | 0 | 46 |
| verificate da una persona | | **0** | **0** |

- Un campo senza attribuzione prende la descrizione generale del file (`defaults`). In entrambi gli scenari è
  `design_choice`: per esempio il colore di uno Stato è un dato originale AETERNUM.
- `ScenarioProvenance::of(subject, field)` restituisce la natura di un singolo campo, per le schede della 4.6.

**Incertezza**:
- dati sconosciuti e incerti non sono errori: 1319 attribuzioni incerte o di bassa confidenza sono solo
  un'informazione;
- 130 Stati di `world_1444` descrivono un governo senza un sovrano identificato (collettivo 38, non identificato 86,
  conteso 4, vacante 2), e il motore non inventa nessuno: il validatore lo dice;
- i dati generati dalle regole (eserciti, tesori, eredi) sono dichiarati come originali AETERNUM sia nel manifesto sia
  nel rapporto di validazione;
- il manifesto di `demo_1444` dice che i suoi dati sono segnaposto del prototipo, non storia.

Durante il lavoro è emerso un errore mio. La prima versione del validatore affermava che il gioco genera un sovrano
per ogni Stato senza capo nei dati, e il manifesto lo ripeteva. Il test 34 ha mostrato che non è vero per i 130 Stati
con un governo descritto. Ho corretto messaggio, manifesto e test prima delle verifiche finali.

## F. Integrazione

- `world_1444` e `demo_1444` hanno ora un `scenario.json` scritto a mano. I file `campaign.json` e di provenienza sono
  **identici byte per byte** a prima: nessun dato storico è stato cambiato.
- Il gioco (`load_campaign_data`, chiamato all'avvio e da «Nuova partita») e `aeternum_sim run` passano da
  `load_scenario` → `validate_scenario` → `start_scenario`.
- Gli altri percorsi (laboratorio, esportatore, studio economico, benchmark e test esistenti) chiamano ancora la
  sequenza di prima, che produce lo stesso stato (test 29–31). Migrarli è un lavoro meccanico che non cambia nessun
  risultato, ed è rimandato.
- Il menu continua a leggere `campaign.json` per l'anteprima. Il catalogo dalla lista dei manifesti (`scan_scenarios`)
  è pronto per la 4.6.

**Gioco vero** (`artifacts/phase-4.5/scripts/s45_start.txt`, finestra nascosta, cartella temporanea dei salvataggi):
- avvio con `world_1444`, con i 4 avvisi delle capitali stampati nel log;
- «Nuova partita» con `demo_1444`, 5 giorni;
- «Nuova partita» con `world_1444` come Venezia, 10 giorni;
- 0 errori di script, codice di uscita 0, nessun processo rimasto (`logs/s45_start.log`).

## G. Baseline

Registrata **prima** di qualsiasi modifica, con il binario Release pulito della 4.4 (`aeternum_sim run`, seed 1444,
`logs/baseline_pre45_cli.txt`). Poi con il nuovo percorso:

| Scenario | Giorni | Prima della 4.5 | Dopo (CI) | Dopo (Release) |
|---|---:|---|---|---|
| world_1444 | 0 | d5b24f7e4a9fe56a | d5b24f7e4a9fe56a | d5b24f7e4a9fe56a |
| world_1444 | 1 | 9a530d9265590f75 | 9a530d9265590f75 | 9a530d9265590f75 |
| world_1444 | 30 | efdfc5e8af20cb39 | efdfc5e8af20cb39 | efdfc5e8af20cb39 |
| world_1444 | 365 | d78e97f8dc4c033c | — | d78e97f8dc4c033c |
| demo_1444 | 0 | 4b31d1f10b5b4d7d | 4b31d1f10b5b4d7d | 4b31d1f10b5b4d7d |
| demo_1444 | 1 | 699544a1ba8590e3 | 699544a1ba8590e3 | 699544a1ba8590e3 |
| demo_1444 | 30 | 4a4d79aeb7a23a9d | 4a4d79aeb7a23a9d | 4a4d79aeb7a23a9d |
| demo_1444 | 365 | eef664286291dbe4 | — | eef664286291dbe4 |

Nel test 30 la sequenza precedente e quella nuova, nello stesso binario con il seed 2026, danno gli stessi
indicatori.

| Indicatore | world_1444 | demo_1444 |
|---|---|---|
| Data | 1444-01-01 | 1444-01-01 |
| Stati, conti, corti | 300 | 13 |
| Province con dati | 2934 | 46 |
| Distribuzione territoriale (titolare/controllore di ogni provincia) | stessa impronta | stessa impronta |
| Capitali e governi | stessa impronta | stessa impronta |
| Sovrani | stessa impronta | stessa impronta |
| Eserciti | 76, 129 reggimenti | 3, 3 reggimenti |
| Tesori | stessa impronta | stessa impronta |
| Relazioni | 101 | 0 |
| Personaggi, dinastie | 7474, 3708 | 377, 182 |
| Eventi in calendario | 168 | 0 |

Anche le checksum dei 60 giorni successivi coincidono, uno per uno.

Release (`logs/release_cli_ab.txt`): tutte e otto le checksum uguali alla baseline, compresi i 365 giorni.

**Nessuna differenza da spiegare**: la checksum non è cambiata.

## H. Validazione

Esito sui due scenari reali (`aeternum_sim scenario`):

| Scenario | Errori | Avvisi | Informazioni |
|---|---:|---:|---:|
| world_1444 | 0 | 4 | 11 |
| demo_1444 | 0 | 0 | 9 |

- **Avvisi di world_1444**: 4 capitali in una provincia di un altro Stato. SIG ha la capitale in
  `gbr_highlands_and_islands`, che è di SCO; PAL in `deu_baden_wurttemberg`, di WUR; NAS in `grc_notio_aigaio`, di
  CAV; BAH in `ind_karnataka`, di VIJ. A questa scala sono effetto delle province moderne, quindi non errori.
- **Informazioni**:
  - 2 moduli generati dalle regole (militare, economia);
  - 41 Stati senza province a questa scala;
  - 130 Stati con un governo senza sovrano identificato;
  - 12 province controllate de facto senza guerra fra le parti (Oirati, Lodi, Jiskra);
  - 1319 attribuzioni incerte;
  - la provenienza;
  - lo stato `draft`;
  - i 3 limiti del manifesto.
- La guerra civile di MOS ha lo stesso Stato da entrambe le parti, e per una guerra civile è ammesso.

Controlli, per gravità:

| Gravità | Codici |
|---|---|
| Errore | `scenario.syntax`, `schema_missing`, `schema_unsupported`, `id_missing`, `id_invalid`, `id_mismatch`, `duplicate_id`, `date_invalid`, `date_mismatch`, `data_version`, `field_missing`, `field_type`, `status`, `module_missing`, `module_structure`, `module_path`, `module_layout`, `module_unreadable`, `requirement_missing`, `nation_not_yet`, `nation_ended`, `ruler_dead`, `ruler_reign_over`, `relation_self`, `relation_duplicate`, `treasury_type`, `treasury_range`, `treasury_unknown_state`, `army_structure`, `army_owner`, `army_position`, `army_empty`, `army_unit`; più quelli di `validate_campaign`: `campaign.bad_tag`, `duplicate_tag`, `unknown_nation`, `unknown_overlord`, `unknown_capital`, `unknown_province`, `unknown_owner`, `bad_attribution`, `attributed_without_owner`, `development_range`, `population_range` |
| Avviso | `scenario.module_unknown`, `capital_not_owned`, `ruler_not_yet`, `relation_type`, `army_abroad`, `provenance_missing`, `provenance_unreadable`, `provenance_target`, `provenance_subject`, `manifest_missing` (nel catalogo); `campaign.verified_nation` |
| Informazione | `scenario.no_diplomacy`, `module_rules`, `nation_without_land`, `ruler_generated`, `ruler_not_identified`, `control_without_war`, `provinces_without_data`, `uncertain_attribution`, `provenance`, `disabled`, `status`, `limitation` |

Una data nota solo all'anno o al mese copre tutto il suo periodo: un sovrano morto «nel 1444» non risulta morto prima
del 1° gennaio 1444 (test 12). Il validatore non modifica nulla: legge dati costanti e segnala (test 22).

## I. Determinismo e isolamento

| Test | Risultato |
|---|---|
| 21 | Due validazioni di `world_1444` danno lo stesso elenco, nello stesso ordine |
| 27 | Due avvii dallo stesso scenario, e un terzo riletto dal disco: stessa checksum al giorno 0 e al giorno 31 |
| 36 | `world_1444`, poi `demo_1444`, poi di nuovo `world_1444`: il terzo ha la checksum del primo; `demo_1444` ha quella della sequenza precedente |
| 37 | Una partita giocata 120 giorni e ancora viva non lascia nulla all'avvio successivo: stessa checksum e stessi indicatori di un avvio pulito |
| 38 | Un avvio che fallisce dopo l'installazione dei sistemi (tesoro per uno Stato senza conti) non lascia nulla: l'avvio successivo è identico a uno pulito. Uno scenario illeggibile non restituisce nulla |
| 25 | Un avvio fallito (reparto sconosciuto, data impossibile) non tocca la partita in corso: checksum e giorno invariati |
| 28 | Dopo avvio, 40 giorni e un cambiamento nella campagna, `scenario.json`, `campaign.json` e la provenienza hanno la stessa SHA-256 e la stessa data di modifica |

Nessuna cache globale. Ogni `Scenario` è un valore: ogni campagna ne riceve una copia del mondo. Le regole, la mappa e
il grafo sono condivisi e immutabili, come prima.

## J. Prestazioni

Release, 5 esecuzioni per scenario (`Scenario45.Benchmark`, dati in `artifacts/phase-4.5/bench_p45.json`). Mediana (min–max), in ms.

| Fase | world_1444 | demo_1444 |
|---|---:|---:|
| Lettura manifesto | 0.3004 (0.2074–0.5764) | 0.2598 (0.2204–0.8544) |
| Caricamento moduli | 86.3581 (75.7276–144.127) | 1.434 (1.3043–1.4777) |
| Validazione | 8.7518 (8.3862–15.0283) | 0.1324 (0.094–0.1984) |
| Costruzione stato iniziale | 1.1289 (1.0048–1.7918) | 0.012 (0.0091–0.0139) |
| Regole, eventi, sistemi | 552.9513 (458.2092–721.873) | 7.5319 (7.2638–8.2593) |
| Invarianti | 6.379 (3.4512–7.0308) | 0.0553 (0.0546–0.0774) |
| start_scenario totale | 645.3003 (421.6144–764.4229) | 7.6611 (7.5376–8.5239) |
| Dimensione moduli | 4.46 MB | 22.5 kB |
| Memoria aggiunta (working set, mediana) | 20.2 MB | 0.5 MB |

Il costo è quasi tutto nell'installazione dei sistemi, che è la stessa di prima. Il manifesto e la validazione aggiuntiva costano meno di 10 ms sul mondo intero. La simulazione non cambia: 365 giorni di world_1444 in Release, 2259,6 ms contro 2254,0 ms della baseline, cioè rumore.

## K. Test

Eseguiti in sequenza, mai in parallelo. Log in `artifacts/phase-4.5/logs/`.

**Primo passaggio** (build pulite con `--clean-first`):

| Passo | Esito |
|---|---|
| Build CI pulita (-Werror) | exit 0 |
| Suite CI | 1816 test: 1800 superati, **1 fallito**, 15 saltati |
| Build Release pulita | exit 0 |
| Suite Release | 1816 test: 1800 superati, **1 fallito**, 15 saltati |

Il test fallito era `EngineComposition.GameCliAndExportGoThroughTheSameInstallation`, una guardia che legge i sorgenti. Pretendeva che `src/sim/main.cpp` chiamasse `sim::install_engine_systems(` direttamente. Ora la CLI passa da `sim::start_scenario(`, che chiama l'installazione al suo interno. La guardia è stata aggiornata: accetta l'una o l'altra chiamata e verifica che `start_scenario` in `engine.cpp` installi davvero i sistemi. Il codice del motore non è stato toccato.

**Secondo passaggio** (build incrementali dopo la sola modifica del test):

| Passo | Esito |
|---|---|
| Build CI | exit 0 |
| Suite CI | 1816 test: **1801 superati, 0 falliti**, 15 saltati |
| Build Release | exit 0 |
| Suite Release | 1816 test: **1801 superati, 0 falliti**, 15 saltati |
| `Scenario45.Benchmark` (Release) | superato |

I 15 saltati sono i 14 di prima più `Scenario45.Benchmark`, che gira solo con `AETERNUM_P45_BENCH`.
Partita reale (`scripts/s45_start.txt`): exit 0, 0 fallimenti.

**Test della fase** in `tests/test_scenario.cpp` (`Scenario45.P45_01` … `P45_38`, uno per caso del brief):

| Gruppo | Test | Come |
|---|---|---|
| Manifesto | 1–6 | Manifesto reale; due cartelle con lo stesso id; id assente o non valido; 5 date impossibili più il 29 febbraio 1444 valido e una data diversa dal file; schema 2 e schema assente; modulo obbligatorio mancante, file assente, percorso fuori dal progetto |
| Dati | 7–16 | Fixture valida avviata; Stato senza sigla, sigla non valida, sigla ripetuta; provincia inesistente; titolare e controllore inesistenti; capitale inesistente (errore) o di un altro Stato (avviso); sovrano non documentato (generato e dichiarato) o morto prima dell'inizio; alleanza con Stato inesistente, ripetuta a parti invertite, vassallo di sé stesso; esercito fuori mappa, reparto sconosciuto, numero zero, poi uno valido piazzato; guerra senza secondo partecipante; tesoro testuale, negativo, decimale, enorme, di uno Stato inesistente, poi uno valido applicato |
| Validazione | 17–22 | Errore bloccante; avvisi reali che non bloccano; informazioni; quattro errori insieme; determinismo; nessuna correzione e file intatto |
| Caricamento | 23–28 | Lettura reale con conteggi e provenienza; candidata separata dallo scenario; fallimento senza effetti sulla partita in corso; dati derivati; ripetibilità; file originali intatti |
| Integrazione | 29–35 | Sequenza precedente e nuova: stessa checksum, stessi indicatori, 60 giorni uguali, stessi sistemi nello stesso ordine; coerenza territoriale (1717 province con titolare), diplomatica, politica (170 sovrani documentati, 130 governi senza sovrano inventato); salvataggio dopo l'avvio in formato 36 ricaricato con la stessa checksum |
| Isolamento | 36–38 | Sezione I |

Le fixture sono scenari sintetici con id `fixture_*` e tre Stati inventati (Alfa, Beta, Gamma) su province reali della
mappa, scritti in cartelle temporanee. Servono solo per la struttura e non dimostrano alcun risultato storico.

## L. Problemi residui

1. **Eserciti e tesori espliciti**: schema, validazione e applicazione sono provati solo con fixture. Il primo scenario
   che li userà dovrà documentarne la provenienza.
2. **Testi del 1444** (sezione B.3): note salvate nei personaggi ed etichette dell'interfaccia dicono «1444». Cambiare
   le note cambierebbe la checksum. Vanno rese dipendenti dalla data dello scenario quando esisterà un secondo
   scenario, insieme a `documented_1444` delle regole.
3. **Percorsi non migrati**: laboratorio, esportatore, studio economico e benchmark costruiscono la partita con la
   sequenza di prima. Lo stato è identico (test 29–31), ma la validazione completa e gli invarianti all'avvio valgono
   solo per gioco e `aeternum_sim run`.
4. **Moduli in un file solo**: nello schema 1 politica, territorio e diplomazia stanno nello stesso `campaign.json`.
   Separarli richiede uno schema 2 e una modifica a `aeternum_history`.
5. **Provenienza**: 0 attribuzioni verificate da una persona in entrambi gli scenari. La classificazione distingue
   documentato e ricostruito, ma tutto resta bozza.
6. **Geografia unica**: lo scenario dichiara la mappa che usa, ma il gioco ne carica una sola all'avvio. Uno scenario
   su un'altra mappa non è ancora possibile.
7. **Costruttore di `Simulation`**: per i chiamanti che non passano da `start_scenario` resta il ripiego silenzioso
   sul 1° gennaio 1444 per una data illeggibile.
8. **Prestazioni**: misurate su una sola macchina Windows.

## M. Compatibilità

- **Salvataggi**: formato 36 invariato. `SaveMeta::scenario` è l'id del manifesto, uguale a prima. `scenario_sha256`
  è ancora la SHA-256 di `campaign.json`, rimasto identico: i salvataggi esistenti non segnalano «scenario cambiato».
- **Caricamento**: invariato (`load_save` + `complete_load`); un salvataggio non riavvia lo scenario.
- **Migrazioni della 4.2**: non toccate; nessuna migrazione degli scenari.
- **Autosalvataggi della 4.4**: invariati.
- **Dati**: `campaign.json` e provenienza intatti, più due `scenario.json`. `aeternum_validate`: 0 errori, 1 avviso
  già presente prima.
- **Riga di comando**: `aeternum_sim run` ha la stessa uscita e le stesse checksum, e in più rifiuta uno scenario
  non valido con codice 3 (come prima per una campagna non valida) o 1 (manifesto illeggibile).

## N. Preparazione delle fasi successive

**Pronto per la 4.6** (catalogo e scelta della data):
- `world::scan_scenarios`: elenco dei manifesti, con id duplicati e cartelle senza manifesto;
- campi mostrabili: `name`, `description`, `start_date`, `period`, `status`, `enabled`, `limitations`,
  `data_version`;
- `ScenarioReport`: un'anteprima può mostrare errori, avvisi e informazioni senza avviare nulla;
- `ScenarioProvenance::of`: la natura di ogni campo, per le schede storiche.

**Pronto per la 4.7** (scelta della nazione e avvio):
- `world::load_scenario` + `validate_scenario`: gli Stati realmente esistenti alla data, con capitale, sovrano o
  governo;
- `sim::start_scenario`: crea la partita a parte, senza toccare quella in corso, e il giocatore si imposta dopo, come
  oggi.

**Per la 4.8** (identità della campagna): già disponibili l'id dello scenario d'origine (`GameState::scenario`, salvato)
e l'impronta del file di campagna (`SaveMeta::scenario_sha256`, salvata). Non salvati, perché non necessari ora e per
non toccare il formato 36: `data_version` e la data iniziale dello scenario (la seconda è ricavabile da
`GameState::start_day`). Il flusso degli autosalvataggi della 4.4 resta l'unico identificativo di partita.

## O. Tempo effettivo

| Tratto | Ore |
|---|---|
| Inizio (`git status`) | 12:14 |
| Codice, test e documenti finiti | ~12:33 |
| Primo passaggio di verifica (build pulite e suite) | 12:33 – 13:36 |
| Correzione della guardia e secondo passaggio | 13:37 – 14:25 |
| Benchmark, A/B Release, validazione degli scenari | 14:25 – 14:26 |

Totale: circa 2 ore e 15 minuti, quasi tutte di build e suite.

**La fase 4.6 non è stata iniziata.**
