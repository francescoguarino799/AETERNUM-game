# Schema della provenienza storica

Fase 5.1, 16 dicembre 2026. Schema `aeternum-research/1`. Codice: `src/sources/research.hpp`, `src/sources/research.cpp`, lettura in `src/sources/parse.cpp`. Test: `tests/test_historical_research_p51.cpp`.

Le ragioni delle regole sono in [HISTORICAL_METHODOLOGY.md](HISTORICAL_METHODOLOGY.md); qui ci sono i campi, i controlli e i codici d'errore.

---

## 1. La catena

```
Fonte                     data/sources/registry.json        (aeternum-sources/1, esteso in 5.1)
  └─ Affermazione storica data/history/research/*.json      (aeternum-research/1, nuovo)
       └─ Entità storica  stessi file
            └─ Valore di gioco  data/provenance/**/*.json   (aeternum-provenance/1, campo research[] nuovo)
```

- Il **registro** descrive le fonti (§2).
- Il **livello di ricerca** descrive ciò che si sa del passato, indipendentemente dal gioco (§3–§6).
- La **provenienza di gioco** (Fase 4.5) descrive da dove viene un valore usato dal gioco; con il nuovo campo `research` può citare le affermazioni storiche su cui si regge (§7).

Nessun file del motore di simulazione (`src/sim/`) legge questi dati. Il validatore `aeternum_validate` li carica e li controlla insieme al resto.

Stato attuale (Fase 5.2): la cartella `data/history/research/` contiene gli 8 file del censimento 1444 (`census_1444_<macroarea>.json`, §8). Le loro 292 affermazioni sono tutte in `draft`, `researching`, `needs_revision` o `disputed`; il test `P51_22` garantisce che nessuna sia approvata per l'integrazione.

---

## 2. Estensione del registro delle fonti

Campi nuovi, tutti facoltativi; la descrizione è in [HISTORICAL_SOURCES_REGISTER.md](HISTORICAL_SOURCES_REGISTER.md) §1.1.

```json
{
  "id": "example_monograph",
  "title": "…",
  "creator": "…",
  "source_class": "secondary",
  "source_type": "monograph",
  "medium": "print",
  "languages": ["fr"],
  "publisher": "…",
  "publication_date": "…",
  "edition": "2",
  "isbn": "…",
  "limitations": "…",
  "supersedes": "example_monograph_ed1",
  "depends_on": ["example_chronicle_edition"],
  "license": { "…": "…" },
  "data_type": ["historical_entities"],
  "historical_period": { "from": "1400", "to": "1500" },
  "geographic_coverage": "…",
  "usage": "candidate",
  "review": { "status": "draft", "history": [] }
}
```

Una fonte d'archivio usa `"medium": "archival"` e un oggetto `archive`:

```json
"archive": { "institution": "…", "fonds": "…", "series": "…", "unit": "…", "shelfmark": "…" }
```

Tipi ammessi per classe (`source_type`):

| Classe | Tipi |
|---|---|
| `primary` | `archival_document`, `chronicle`, `inscription`, `administrative_record`, `diplomatic_correspondence`, `fiscal_commercial_record`, `historical_map`, `legal_document`, `oral_tradition`, `archaeological_evidence` |
| `secondary` | `monograph`, `edited_volume`, `journal_article`, `archaeological_study`, `regional_history`, `indigenous_studies`, `anthropological_study`, `linguistic_study`, `geographic_reconstruction`, `university_publication` |
| `institutional` | `university`, `archive`, `library`, `museum`, `research_institute`, `scientific_organization`, `cultural_institution` |
| `support` | `encyclopedia`, `bibliographic_catalog`, `reference_work`, `academic_database`, `mapping_project`, `digital_resource`, `dataset` |

Controlli aggiunti al registro:

| Codice | Gravità | Condizione |
|---|---|---|
| `schema.required` | errore | fonte `digital` senza `url` |
| `schema.enum` | errore | `source_class` o `medium` sconosciuti |
| `registry.bad_source_type` | errore | `source_type` senza classe, o non appartenente alla classe |
| `registry.archive` | errore | fonte `archival` senza `archive.institution`, o istituzione vuota |
| `registry.bad_isbn` | errore | ISBN con forma o cifra di controllo errata |
| `registry.bad_doi` | errore | DOI non nella forma `10.<almeno 4 cifre>/<suffisso>` |
| `registry.bad_language` | errore | lingua non in forma BCP-47 |
| `registry.bad_date` | errore | `content_updated_at` non valida o futura |
| `registry.bad_reference` | errore | `supersedes` o `depends_on` verso una fonte inesistente o verso sé stessa |

La confidenza della provenienza di gioco accetta ora anche `insufficient`.

---

## 3. File di ricerca

```json
{
  "schema": "aeternum-research/1",
  "region": "<area di lavoro, testo libero>",
  "entities": [ … ],
  "claims": [ … ],
  "census": [ … ]
}
```

`region` e `claims` sono obbligatori; `entities` è facoltativo (un file può contenere solo affermazioni su entità definite altrove); `census` è facoltativo (§8, Fase 5.2). Identificativi unici in tutti i file insieme.

### 3.1 Esempio (sintetico, non storico)

```json
{
  "schema": "aeternum-research/1",
  "region": "esempio",
  "entities": [
    {
      "id": "example.polity_a",
      "kind": "confederation",
      "names": [
        { "form": "Nome A", "type": "endonym", "language": "und",
          "sources": [ { "source": "example_archive_doc", "locator": { "document": "doc. 3" } } ] },
        { "form": "Nome di gioco A", "type": "game_convention",
          "rationale": "l'endonimo non è attestato in una forma unica" }
      ]
    }
  ],
  "claims": [
    {
      "id": "example.polity_a.existence",
      "summary": "La confederazione A esiste verso la metà del XV secolo",
      "subject": "example.polity_a",
      "information_type": "existence",
      "category": "reconstruction",
      "period": { "from": "1430", "to": "1470", "precision": "decade",
                  "earliest": "1400", "latest": "1490" },
      "area": "costa nord dell'area di esempio",
      "provinces": [ { "province": "<id provincia>", "fit": "approximate" } ],
      "territory": { "relation": "influence", "localization": "regional",
                     "boundary": "fuzzy", "overlaps": ["example.polity_b"] },
      "sources": [ { "source": "example_monograph", "locator": { "page": "112-118" } } ],
      "confidence": { "overall": "medium", "existence": "high", "extent": "low" },
      "alternatives": [
        { "id": "alt1", "summary": "A è una federazione più tarda",
          "sources": [ { "source": "example_article", "locator": { "section": "3" } } ] }
      ],
      "controversy": { "status": "open", "reasons": "…", "unknowns": "…",
                       "dependencies": "l'articolo dipende dalla monografia" },
      "status": "disputed",
      "importance": "major",
      "revision": 3,
      "history": [
        { "revision": 1, "from": "draft", "to": "draft", "by": "github:autore", "at": "2026-12-01", "note": "creata" },
        { "revision": 2, "from": "draft", "to": "researching", "by": "github:autore", "at": "2026-12-02", "note": "ricerca avviata" },
        { "revision": 3, "from": "researching", "to": "disputed", "by": "github:autore", "at": "2026-12-05", "note": "datazioni divergenti" }
      ],
      "notes": "…"
    }
  ]
}
```

---

## 4. Campi

### 4.1 Entità (`entities[]`)

| Campo | Obbl. | Contenuto |
|---|---|---|
| `id` | sì | identificativo stabile (minuscole, cifre, `.`, `_`, `-`) |
| `kind` | sì | `centralized_state`, `kingdom`, `empire`, `city_state`, `confederation`, `regional_authority`, `chiefdom`, `customary_system`, `community_organization`, `decentralized_polity`, `shared_authority`, `community_without_permanent_center`, `people`, `religious_authority`, `territory` (Fase 5.2: un luogo di cui si afferma la presenza o l'assenza di abitanti), `other`, `political_organization` (Fase 5.3) |
| `names[]` | no (avviso se vuoto) | §4.4 |
| `notes` | no | — |

### 4.2 Affermazione (`claims[]`)

| Campo | Obbl. | Contenuto |
|---|---|---|
| `id` | sì | identificativo stabile |
| `summary` | sì | sintesi in una frase |
| `subject` | sì | id di un'entità |
| `information_type` | sì | `existence`, `location`, `chronology`, `authority_form`, `territorial_extent`, `territorial_relation`, `name`, `population`, `ruler`, `dynasty`, `capital`, `political_relation`, `collective_identity`, `claim`, `human_presence` (Fase 5.2), `other`; Fase 5.3: `organization_type`, `legitimacy`, `power_distribution`, `decision_making`, `succession`, `competence`, `mobilization`, `institution`, `continuity` |
| `category` | sì | una delle 8 categorie |
| `period` | sì fuori da `draft` | §4.3 |
| `area` | no | descrizione testuale dell'area |
| `provinces[]` | no | `{province, fit}`; `fit`: `exact`, `partial`, `approximate`, `uncertain` |
| `territory` | sì per informazioni territoriali o con province | `relation`, `exclusive` (bool), `localization`, `boundary`, `overlaps[]`; Fase 5.3: `competences[]`, `discontinuous` (bool) |
| `sources[]` | sì per `documented`, `reconstruction`, `territorial_inference`, `estimate`, `hypothesis` fuori da `draft` | `{source, locator, note}` |
| `confidence` | `overall` sì fuori da `draft` (salvo `unknown`, `original`) | `overall`, `existence`, `location`, `chronology`, `authority_form`, `extent`: `high`, `medium`, `low`, `insufficient` |
| `alternatives[]` | no | `{id, summary, sources, method, note}` |
| `controversy` | sì se `disputed` | `{status: open|consensus, reasons, consensus, unknowns, dependencies}` |
| `method` | sì per `estimate` e `territorial_inference` fuori da `draft` | come è stato ottenuto il dato |
| `status` | sì | uno dei 9 stati |
| `importance` | no | `standard` (predefinito) o `major` |
| `superseded_by` | sì se `superseded` | id dell'affermazione che la sostituisce |
| `incorporates_material` | no | `true` se si copia testo, geometria o tabella da una fonte |
| `revision` | sì | numero dell'ultima revisione |
| `history[]` | sì | §5 |
| `notes` | sì per `approximation` e `original` | motivazione |
| `characteristic`, `relation` | Fase 5.3, secondo il tipo d'informazione | [POLITICAL_ORGANIZATIONS_SCHEMA.md](POLITICAL_ORGANIZATIONS_SCHEMA.md) |

Localizzatore (`locator`): almeno uno tra `page`, `chapter`, `section`, `paragraph`, `document`, `shelfmark`, `url`, `resource_id`.

### 4.3 Periodo

`event_date`, `from`, `to`, `earliest`, `latest` sono date ISO parziali (`YYYY`, `YYYY-MM`, `YYYY-MM-DD`); `precision` è obbligatoria (`day`, `month`, `year`, `decade`, `century`, `approximate`, `unknown`). Controlli: date valide; `from ≤ to`; `earliest ≤ from` e `to ≤ latest`; la lunghezza delle date coerente con `precision` (`year` → 4 caratteri, `month` → 7, `day` → 10); con `precision: unknown` niente `from`/`to`. Il confronto tra date di precisione diversa avviene sulla parte comune: `1450` e `1450-06` sono compatibili.

### 4.4 Nomi

| Campo | Obbl. | Contenuto |
|---|---|---|
| `form` | sì | forma del nome |
| `type` | sì | `endonym`, `exonym`, `contemporary_attestation`, `historiographic`, `transliteration`, `variant`, `game_convention` |
| `language` | sì tranne `game_convention` | BCP-47 (`und` se indeterminata) |
| `script` | no | sistema di scrittura |
| `period` | no | periodo d'uso |
| `meaning` | no | significato: solo con `sources` |
| `sources[]` | avviso se vuoto (tranne `game_convention`) | — |
| `rationale` | sì per `game_convention` | perché il gioco usa questo nome |

---

## 5. Stati e transizioni

| Da | A |
|---|---|
| `draft` | `researching`, `rejected`; `draft` (revisione) |
| `researching` | `documented` (solo categoria `documented`); `reconstruction_verified` (`reconstruction`, `territorial_inference`, `estimate`); `approved_for_integration` (`approximation`, `original`, `unknown`, `hypothesis`); `disputed`; `needs_revision`; `rejected`; `draft`; `researching` (revisione) |
| `documented`, `reconstruction_verified` | `approved_for_integration`, `needs_revision`, `disputed`, `superseded` |
| `disputed` | `researching`, `needs_revision`, `approved_for_integration`, `superseded`, `rejected`; `disputed` (revisione) |
| `needs_revision` | `researching`, `draft`, `rejected`; `needs_revision` (revisione) |
| `approved_for_integration` | `needs_revision`, `disputed`, `superseded` |
| `rejected` | `draft` |
| `superseded` | nessuna (finale) |

Una «revisione» (stesso stato di partenza e di arrivo) cambia il contenuto senza cambiare lo stato; è ammessa solo negli stati aperti.

Storia (`history[]`):

- il primo evento è la creazione (`draft` → `draft`, revisione 1);
- revisioni numerate 1, 2, 3… senza buchi; `revision` della affermazione = ultima revisione;
- ogni evento parte dallo stato in cui era arrivato il precedente, e l'ultimo arriva allo stato dichiarato;
- `by`, `at` (data completa, non futura, non decrescente) e `note` (la motivazione) obbligatori;
- gli stati `documented`, `reconstruction_verified`, `approved_for_integration` e `superseded` richiedono `github:<utente>` o `person:<nome>`;
- un'affermazione `major` è approvata da una persona diversa dall'autore (chi ha scritto la revisione 1) e da chi l'ha verificata.

---

## 6. Codici d'errore del livello di ricerca

Gravità: **E** errore (blocca la CI), **A** avviso.

| Codice | Gr. | Condizione |
|---|---|---|
| `research.duplicate_id` | E | id di entità, affermazione o alternativa ripetuto |
| `research.bad_id` | E | forma dell'id non valida |
| `research.bad_entity_kind` | E | `kind` fuori lista |
| `research.no_name` | A | entità senza nomi |
| `research.bad_name` | E | tipo di nome sconosciuto, nome senza lingua, convenzione senza motivazione, lingua non BCP-47 |
| `research.invented_etymology` | E | `meaning` senza fonti |
| `research.unknown_subject` | E | soggetto o `overlaps` non tra le entità |
| `research.bad_information_type` | E | tipo d'informazione fuori lista |
| `research.no_period` | E (A in `draft`) | periodo mancante |
| `research.bad_period` | E | periodo incoerente (§4.3) |
| `research.no_sources` | E (A in `draft`) | categoria che richiede fonti senza fonti |
| `research.unknown_source` | E | fonte non nel registro |
| `research.no_locator` | E | riferimento senza localizzatore in un'affermazione giudicata (`documented`, `reconstruction_verified`, `approved_for_integration`, `disputed`) |
| `research.generic_citation` | A | riferimento all'opera intera in un'affermazione non ancora giudicata |
| `research.bad_url` | E | URL del localizzatore malformato |
| `research.older_edition` | A | citata un'edizione superata (`supersedes`) |
| `research.no_rationale` | E | approssimazione o contenuto originale senza `notes` |
| `research.no_method` | E | stima o inferenza territoriale senza `method` |
| `research.unlicensed_material` | E | `incorporates_material` con una fonte la cui licenza non è `verified_compatible` |
| `research.presented_as_fact` | E | stato `documented` per categoria non `documented`; `reconstruction_verified` per categoria non ricostruttiva |
| `research.no_confidence` | E | confidenza complessiva mancante fuori da `draft` |
| `research.confidence_category` | E | `unknown` con confidenza diversa da `insufficient`; ipotesi con confidenza `medium` o `high` |
| `research.insufficient` | E | confidenza `insufficient` verificata o approvata |
| `research.dependent_sources` | A | confidenza `high` da più fonti che derivano tutte dalla stessa |
| `research.no_territory` | E | informazione territoriale o province senza `territory` |
| `research.bad_territory` | E | `localization` o `boundary` fuori lista |
| `research.exclusive_relation` | E | relazione non esclusiva per natura dichiarata `exclusive` |
| `research.bad_fit` | E | `fit` fuori lista |
| `research.forced_mapping` | E | provincia `exact` con localizzazione `regional` o `unknown` |
| `research.unknown_province` | E | provincia inesistente in `world_1444` |
| `research.duplicate_province` | E | stessa provincia due volte nella stessa affermazione |
| `research.bad_controversy` | E | stato della controversia fuori lista, consenso senza testo, `disputed` senza controversia aperta |
| `research.superseded` | E | `superseded` senza `superseded_by`, verso un id inesistente o sé stessa, o catena circolare |
| `research.no_history` | E | storia vuota |
| `research.bad_revision` | E | numerazione delle revisioni errata |
| `research.broken_history` | E | un evento non parte dallo stato precedente |
| `research.bad_transition` | E | transizione non ammessa |
| `research.status_mismatch` | E | la storia non arriva allo stato dichiarato |
| `research.no_reviewer` | E | `by` vuoto |
| `research.no_reason` | E | `note` vuota |
| `research.not_human` | E | stato riservato alle persone impostato da `assistant:` o `script:` |
| `research.not_independent` | E | affermazione `major` approvata dall'autore o dal verificatore |
| `research.bad_date` | E | data della storia non completa, decrescente o futura |

### 6.1 Confronto tra versioni (`compare_research_versions`)

| Codice | Condizione |
|---|---|
| `research.claim_deleted` | un'affermazione presente prima manca dopo |
| `research.entity_deleted` | un'entità presente prima manca dopo |
| `research.history_rewritten` | gli eventi già registrati sono cambiati o sono stati tolti |
| `research.silent_change` | contenuto cambiato senza una revisione più alta |

Dalla Fase 5.2 il confronto copre anche i record del censimento (`research.census_deleted`) e avviene sull'insieme dei file (`compare_research_sets`): spostare un record da un file all'altro non è una cancellazione.

In CI il job `sources` esegue `scripts/check_research_history.sh <commit di base>`: estrae i file di ricerca del commit di base (base della pull request, oppure il commit precedente del push) e li confronta con quelli attuali tramite `aeternum_validate --research-base DIR`. Una cancellazione, una storia riscritta o una modifica senza nuova revisione bloccano la CI. Senza un commit di base, per esempio al primo push di un ramo, il controllo non ha nulla da confrontare e lo dice.

---

## 7. Collegamento ai valori di gioco

Il formato `aeternum-provenance/1` accetta in ogni dichiarazione un campo facoltativo `research`: la lista degli id delle affermazioni storiche su cui si regge.

```json
{ "field": "owner", "value": "…", "kind": "interpretation", "confidence": "low",
  "sources": [ … ], "research": ["example.polity_a.existence"] }
```

| Codice | Gr. | Condizione |
|---|---|---|
| `research.link_unknown` | E | id di affermazione inesistente |
| `research.link_kind` | E | `kind` del valore incompatibile con la categoria dell'affermazione (tabella in [HISTORICAL_METHODOLOGY.md](HISTORICAL_METHODOLOGY.md) §2.1) |
| `research.link_retired` | E | affermazione `rejected` o `superseded` |
| `research.link_not_approved` | E per contenuti `official`, A per `development` | affermazione non `approved_for_integration` |
| `research.link_period` | E | la data `valid_from` del valore di gioco cade fuori dai limiti dell'affermazione (`earliest`/`latest`, altrimenti `from`/`to`) |

Il campo è facoltativo: nessun valore di gioco esistente lo usa, e nessun valore esistente è cambiato.

---

## 8. Censimento delle province (`census[]`, Fase 5.2)

Un record per provincia, ordinato per id (`census.order`). Le categorie e le loro regole sono in [PROVINCE_CLASSIFICATION_RULES.md](PROVINCE_CLASSIFICATION_RULES.md). I risultati sono in [PROVINCE_CENSUS_1444.md](PROVINCE_CENSUS_1444.md). I test sono in `tests/test_province_census_p52.cpp`.

| Campo | Obbl. | Contenuto |
|---|---|---|
| `province` | sì | id della provincia sulla mappa del mondo |
| `name` | no | nome di gioco |
| `geography` | sì | `continent` (`europe`, `africa`, `asia`, `north_america`, `south_america`, `oceania`, `antarctica_and_remote_islands`), `macroregion`, `subregion`, `research_area` (una delle 13 aree della Fase 5.1, o assente), `modern_reference`, `area_km2`, `coastal` |
| `dataset_1444` | no | stato nel dataset della Fase 2.5: `attribution`, `rule`, `confidence`, `gap`, `claimed_by[]` |
| `classifications[]` | sì, almeno una | `{category, claims[], note}`; `category` è una delle 8 categorie A–H |
| `alternatives[]` | no | letture rivali, con la stessa forma |
| `presence` | sì | `{status, claims[]}`; `status`: `documented`, `probable`, `not_verified`, `absence_documented`, `insufficient` |
| `precision` | sì | `province`, `approximate_area`, `macroregion`, `generic`, `uncertain` |
| `confidence` | sì | `high`, `medium`, `low`, `insufficient` |
| `controversy` | sì se `disputed` | come nelle affermazioni |
| `research_needs` | sì fuori da `approved_for_integration` | che cosa resta da cercare |
| `gaps` | sì per H | che cosa manca nelle fonti |
| `status` | sì | `draft`, `researching`, `needs_revision`, `disputed`, `approved_for_integration` |
| `revision`, `history[]` | sì | come nelle affermazioni (§5) |
| `notes` | no | — |

### 8.1 Codici d'errore del censimento

| Codice | Condizione |
|---|---|
| `census.unknown_province` | provincia assente dalla mappa |
| `census.bad_geography` | continente o area di ricerca fuori dalle liste, campi geografici vuoti |
| `census.bad_presence`, `census.bad_precision`, `census.bad_status` | valore fuori dalla lista |
| `census.no_classification` | nessuna classificazione |
| `census.bad_category`, `census.duplicate_category` | categoria sconosciuta o ripetuta |
| `census.no_evidence` | classificazione positiva senza affermazioni |
| `census.unknown_claim`, `census.claim_elsewhere`, `census.retired_claim` | affermazione inesistente, che non nomina la provincia, ritirata o sostituita |
| `census.not_evidence` | affermazione `approximation`, `original` o `unknown` |
| `census.subject_kind` | tipo dell'entità incompatibile con la categoria |
| `census.weak_absence` | G senza un'affermazione `human_presence` rivista con confidenza almeno `medium` |
| `census.contradiction` | H insieme ad altre categorie, oppure G insieme a categorie di presenza |
| `census.presence` | stato di presenza incoerente con le categorie |
| `census.presence_precision` | `documented` senza un'affermazione localizzata nella provincia |
| `census.precision` | precisione più fine delle fonti |
| `census.confidence` | confidenza superiore a quella delle prove; H non `insufficient` |
| `census.no_gaps`, `census.no_research_needs` | campi descrittivi mancanti |
| `census.controversy` | `disputed` senza controversia aperta |
| `census.not_ready` | approvato con affermazioni non verificate |
| `census.order` | record non ordinati per id |
| `census.duplicate`, `census.missing`, `census.not_target` | copertura: provincia censita due volte, provincia senza proprietario senza record, record su una provincia con proprietario |

La storia del record usa i codici `research.*` del §6. Le classificazioni positive richiedono un secondo revisore, diverso dall'autore, per l'approvazione.

Il riepilogo del validatore aggiunge una riga: «census 1444: N records for M provinces without an owner; X undocumented, Y approved by a person».
