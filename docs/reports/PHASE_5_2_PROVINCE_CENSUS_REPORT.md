# Fase 5.2 — Censimento e classificazione delle 1.217 province

16 dicembre 2026. Stato: **completata con riserve, in attesa di revisione del proprietario.** La Fase 5.3 non è iniziata.

Documenti della fase: [PROVINCE_CENSUS_1444.md](../history/PROVINCE_CENSUS_1444.md) (metodo e risultati), [PROVINCE_CLASSIFICATION_RULES.md](../history/PROVINCE_CLASSIFICATION_RULES.md) (categorie e regole), [HISTORICAL_PROVENANCE_SCHEMA.md](../history/HISTORICAL_PROVENANCE_SCHEMA.md) §8 (formato).

---

## 1. Audit iniziale

- `data/campaigns/world_1444/campaign.json` contiene 2.934 province. Quelle senza `owner` sono **1.217**: il numero della roadmap è confermato, per id.
- Ogni provincia senza proprietario ha già, dalla Fase 2.5:
  - un'attribuzione: `no_polity_identified` 1.122, `uninhabited` 40, `uncertain` 36, `contested_frontier` 11, `tributary_peoples` 5, `fragmented` 3;
  - una confidenza: alta 35, media 323, bassa 859;
  - le popolazioni (1.176 province ne hanno);
  - una regola;
  - un'unica fonte, una revisione di Wikipedia in inglese.
- 87 province sono rivendicate da nazioni del gioco.
- L'infrastruttura della Fase 5.1 (`aeternum-research/1`, validatore, stati di revisione) bastava, con tre estensioni:
  - la sezione `census`;
  - il tipo di entità `territory`;
  - il tipo d'informazione `human_presence`.
- Le 13 aree di ricerca della Fase 5.1 coprono 1.172 province. Restano fuori 45:
  - 20 dell'Europa orientale;
  - 11 dell'Anatolia e del Levante;
  - 14 isole remote.

  Servirà un'area nuova (decisione D3).
- Problemi trovati nel dataset della Fase 2.5. Non sono stati corretti: sono dati preesistenti, segnalati nei record.
  - Note copiate da altre regole: la regola dell'Antartide parla di Capo Verde.
  - Fonti su altri luoghi: le Seychelles citano Mauritius, Bouvet cita le Svalbard, sei province australiane citano Norfolk.
  - Confidenza «alta» basata su una sola fonte enciclopedica.
  - Il campo `continent_id` della mappa segue lo Stato moderno e sbaglia continente in 34 casi; per questo non è stato usato.

## 2. Conteggio e distribuzione

1.217 record per 1.217 province. Nessun duplicato, nessuna provincia mancante, nessun record su province con proprietario o inesistenti: lo controllano il validatore e i test `P52_01`–`P52_05`.

| Continente | Province |
|---|---:|
| Africa | 516 |
| America settentrionale (con Mesoamerica e Caraibi) | 262 |
| America meridionale | 207 |
| Asia | 105 |
| Oceania | 92 |
| Europa | 20 |
| Antartide e isole remote | 15 |

Il dettaglio per macroarea, sottoarea e area di ricerca è in [PROVINCE_CENSUS_1444.md](../history/PROVINCE_CENSUS_1444.md) §3.

## 3. Modello di classificazione

- **Otto categorie A–H**, distinte dalle categorie epistemiche della Fase 5.1.
- Classificazioni multiple e alternative.
- Presenza umana in 5 stati.
- Precisione geografica su 5 livelli.
- Confidenza separata dallo stato di revisione.

Regole principali, applicate dal validatore con 28 codici d'errore `census.*`:

- Una classificazione positiva richiede affermazioni con fonte, che nominino la provincia e il cui soggetto sia del tipo giusto: una popolazione non prova uno Stato.
- G (disabitata) richiede un'affermazione di assenza rivista, con confidenza almeno media. La mancanza di fonti dà H.
- Precisione e confidenza non superano quelle delle fonti.
- L'approvazione è riservata alle persone. Le classificazioni positive richiedono un secondo revisore, e tutte le affermazioni citate devono essere verificate.
- La storia di record e affermazioni non si riscrive. Il controllo vale anche tra un commit e l'altro, in CI.

## 4. Risultati

| Misura | Valore |
|---|---:|
| F, abitata senza organizzazione politica identificata | 1.176 |
| G, disabitata documentata | 5 |
| H, non documentata | 36 |
| A–E, organizzazioni politiche | 0 |
| presenza `probable` / `documented` / `insufficient` / `not_verified` / `absence_documented` | 1.176 / 0 / 35 / 1 / 5 |
| confidenza media / bassa / insufficiente | 152 / 1.029 / 36 |
| stato `draft` / `researching` / `approved_for_integration` | 1.177 / 40 / **0** |
| controversie aperte | 23 |
| record con ricerca ulteriore richiesta | 1.217 |
| affermazioni / entità create | 292 / 194 |

Nessuna provincia ha più di una categoria. Le 36 alternative conservate (la proposta «disabitata» della Fase 2.5 e Pitcairn) non si sommano alle classificazioni.

**Classificazioni sufficientemente documentate: 0 validate.** Le 5 G sono le più solide: ognuna si basa su una citazione esplicita letta nella fonte. Restano comunque `researching`, con una sola fonte terziaria. Le 1.176 F dicono soltanto che le fonti della Fase 2.5 nominano popolazioni nell'area. **Tutte le 1.217 province restano da approfondire.**

## 5. Fonti usate

- Le 220 revisioni di Wikipedia in inglese già citate dalla Fase 2.5, con `oldid`. Nessuna fonte nuova è stata aggiunta al registro.
- Le 17 revisioni delle province «disabitate» sono state lette per intero. L'esito è in [PROVINCE_CENSUS_1444.md](../history/PROVINCE_CENSUS_1444.md) §4:
  - 5 province confermate;
  - 1 con sola assenza di prove (Cayman);
  - 4 regole con fonti che riferiscono insediamenti o visite;
  - 7 regole con fonti che non trattano la provincia.
- Nessun dato importato con licenza NC, ND o sconosciuta. Le risorse candidate della Fase 5.1 (Seshat, D-PLACE, Ethnographic Atlas) non sono state usate. La licenza di Seshat resta una decisione aperta.

## 6. Lacune bibliografiche e linguistiche

- **Un'unica lingua, l'inglese, e un unico tipo di fonte, l'enciclopedia.** Nessuna fonte primaria, accademica o nelle lingue delle aree.
- Le lingue necessarie per area sono elencate in [PROVINCE_CENSUS_1444.md](../history/PROVINCE_CENSUS_1444.md) §3.6: arabo, portoghese, spagnolo, nahuatl, quechua, malese, persiano, russo e altre.
- Per le tradizioni orali indigene (America settentrionale, Oceania) servono i principi CARE e, dove possibile, il coinvolgimento delle comunità. Nessuna è stata consultata.
- Nessuna fonte colloca una popolazione nella singola provincia. Per questo nessuna presenza è `documented` e la precisione massima per le F è «area approssimata».

## 7. Problemi e controversie

- **23 controversie aperte:**
  - la frontiera pontica, 11 province;
  - Galápagos;
  - Spratly;
  - la regola Norfolk/Macquarie, 6 province;
  - le isole subantartiche neozelandesi, 4 province.
- **Candidature A–E non classificate:** kuchkabal yucatechi, Stati hausa, Grande Zimbabwe e Mutapa, Fezzan, autorità dell'Asir e del Dhofar. Restano in F con una nota, finché una fase successiva non scriverà e rivedrà le affermazioni ([PROVINCE_CENSUS_1444.md](../history/PROVINCE_CENSUS_1444.md) §6).
- **Province aggregate:** `col_colombia_col_99`, `ven_venezuela_ven_99` e le Isole minori degli Stati Uniti riuniscono luoghi diversi, quindi una classificazione unica non ha senso storico.

## 8. Modifiche tecniche

- **`src/sources/research.hpp`, `research.cpp`:**
  - tipi `CensusRecord`, `CensusClassification`, `CensusGeography`;
  - validazione dei record;
  - copertura (`validate_census_coverage`);
  - confronto tra insiemi di file (`compare_research_sets`), con il nuovo codice `research.census_deleted`;
  - transizioni di stato del censimento;
  - tipo di entità `territory` e tipo d'informazione `human_presence`;
  - la storia delle revisioni ora è controllata da una funzione comune ad affermazioni e record.
- **`src/sources/parse.cpp`:** lettura della sezione `census`.
- **`src/sources/validator.cpp`:** controllo di copertura sulle province senza proprietario e riga di riepilogo «census 1444».
- **`src/sources/main.cpp`:** opzione `--research-base DIR`.
- **CI:** `scripts/check_research_history.sh` e un passo nel job `sources` di `.github/workflows/ci.yml`, con `fetch-depth: 0`. Il passo confronta i file di ricerca con il commit di base (pull request o push precedente) e blocca cancellazioni, storie riscritte e modifiche senza revisione.
- **Non modificati:** `src/sim/`, il formato dei salvataggi, i salvataggi dell'utente, i file letti dal gioco (`campaign.json`, `territory.json`, `peoples.json`, `regions.json`) e i checksum.

## 9. File

**Aggiunti:**
- `data/history/research/census_1444_{africa,asia,europe,mesoamerica,north_america,oceania,remote,south_america}.json` (inventario machine-readable, 2,8 MB);
- `scripts/history/census_1444.js` (generatore deterministico: `--check`, `--write`, `--force`);
- `scripts/check_research_history.sh`;
- `tests/test_province_census_p52.cpp` (18 test);
- `docs/history/PROVINCE_CENSUS_1444.md`;
- `docs/history/PROVINCE_CLASSIFICATION_RULES.md`;
- questo rapporto.

**Modificati:**
- `src/sources/{research.hpp,research.cpp,parse.cpp,validator.cpp,main.cpp}`;
- `tests/CMakeLists.txt`;
- `tests/test_historical_research_p51.cpp`: `P51_22` ora verifica che il livello di ricerca sia valido e che nulla sia approvato, invece di verificare che fosse vuoto;
- `tests/test_sources.cpp`: riepilogo a 9 righe; data di riferimento 2026-12-16, la data registrata nel censimento;
- `.github/workflows/ci.yml`;
- `docs/history/HISTORICAL_PROVENANCE_SCHEMA.md` (§3, §4, §6.1, §8 nuovo);
- `ROADMAP.md`.

## 10. Test eseguiti

| Controllo | Risultato |
|---|---|
| Build CI pulita (`cmake --build build/ci --clean-first`) | riuscita (con `-Werror`) |
| Suite CI completa | **1.972 superati, 19 saltati, 0 falliti** (1.991 test) |
| Build Release | riuscita |
| Suite Release | **1.972 superati, 19 saltati, 0 falliti** (1.991 test, 260 suite) |
| `aeternum_validate` | 0 errori, 1 avviso (il CC BY-SA del Flags Repository, preesistente) |
| Test del censimento (`ProvinceCensus52.*`, 18) | superati, in entrambe le suite |
| `census_1444.js --check` (determinismo) | gli 8 file sono identici byte per byte alla rigenerazione |
| Controllo della storia: script senza base | «nothing to compare», uscita 0 |
| Controllo della storia: base alterata a mano | `research.silent_change` rilevato, uscita 1 |
| Checksum world / demo / italia ai giorni 0, 1, 30, 365 | **12 su 12 invariati**: world `d5b24f7e4a9fe56a`, `9a530d9265590f75`, `efdfc5e8af20cb39`, `d78e97f8dc4c033c`; demo `4b31d1f10b5b4d7d`, `699544a1ba8590e3`, `4a4d79aeb7a23a9d`, `eef664286291dbe4`; italia `79acadd5bfd9eee0`, `e40065deeb7dbd06`, `13398fcf7801c628`, `5e9e95669dfbdfd0` |

**Test saltati (19).** I nomi sono quelli della suite Release:

- `Autosave44.Benchmark`
- `BenchStrategy38.MemoryDecisionsSaveAndLoad`
- `Campaign48.Benchmark`
- `Catalog46.Benchmark`
- `ChronicleBench37.CampaignsStressAndMeasures`
- `Continuity37B.ProbeFirstDivergenceAfterLoading`
- `DiplomacyBench.CostsCampaignsAndCrises`
- `Grib.ReadsARealEra5FileWhenOneIsGiven`
- `HeraldryBench.CostsAndCampaigns`
- `Integration49.Benchmark`
- `RebellionBalanceBench.Calibration`
- `RebellionBench.CostsAndBalance`
- `SaveCompatibilityBench.LoadsByFormat`
- `SaveFoundationBench.StepsOfASaveAndALoad`
- `SaveManagementBench.OperationsOfThePanelBySize`
- `Scenario45.Benchmark`
- `Selection47.Benchmark`
- `StateFormationBench.LongRunsAndCosts`
- `TerritoryBench.CostsAndCampaigns`

Tutti dipendono da una variabile d'ambiente (benchmark) o da dati esterni non presenti (ERA5, ambiente reale). La Fase 5.1 ne aveva saltati 19: il numero coincide. I nomi della 5.1 non erano stati registrati. Tutti i 19 nomi compaiono già nelle esecuzioni precedenti registrate nella sessione di lavoro, quindi nessun test nuovo è saltato. I test del censimento non sono mai saltati.

## 11. Test non eseguiti

- Il passo CI nuovo non è stato eseguito su GitHub: niente commit e niente push, come da istruzioni. È stato provato in locale lo stesso script con il validatore Windows. La parte Linux (`sh`, `mktemp`, `git ls-tree`) non è stata provata su Ubuntu.
- Le prove manuali del proprietario (riserva R-4.3-4) restano rinviate alla fine della macrofase, come deciso.
- Nessuna verifica del censimento nel gioco, perché il gioco non legge questi dati.

## 12. Limitazioni residue

- Il controllo della storia in CI compara con il commit di base. Finché i file di ricerca non sono in git, il primo push non ha nulla da confrontare.
- Le revisioni dell'assistente non contano come revisione umana: tutti i 40 record rivisti restano `researching`.
- Le note della Fase 2.5 con errori (§1) sono conservate nei dati preesistenti. Il censimento li segnala, ma non li corregge.

## 13. Decisioni per il proprietario

1. **D1 — Revisione umana.** Chi rivede le 5 G e i 35 H rivisti, e con quale secondo revisore.
2. **D2 — Fasi 5.4–5.8.** La divisione proposta in [PROVINCE_CENSUS_1444.md](../history/PROVINCE_CENSUS_1444.md) §7 va approvata o cambiata.
3. **D3 — Area di ricerca nuova** per l'Europa orientale e l'Anatolia (31 province fuori dalle 13 aree).
4. **D4 — Province aggregate** (`col_colombia_col_99`, `ven_venezuela_ven_99`, Isole minori degli Stati Uniti): dividerle sulla mappa o classificarle come aggregate.
5. **D5 — Licenza di Seshat**, ancora aperta dalla Fase 5.1.
6. **D6 — Errori della Fase 2.5** (note copiate, fonti su altri luoghi, confidenza «alta» da una sola fonte): correggere `territory.json` in una fase successiva. Toccherebbe dati letti dal gioco e quindi i checksum.
