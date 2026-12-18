# Catalogo dei valori delle organizzazioni politiche

Fase 5.3B, 17 dicembre 2026. I valori chiusi del modello delle organizzazioni politiche (5.1–5.3) stanno in **un solo manifesto versionato**:

- Manifesto: `data/history/vocabulary/political_organizations.json`, schema `aeternum-vocabulary/1`, catalogo `political_organizations`, versione 1, per lo schema di ricerca `aeternum-research/1`.
- Lettura e controlli: `src/sources/vocabulary.hpp`, `vocabulary.cpp`.
- Incorporamento: `src/CMakeLists.txt` legge il manifesto alla configurazione e lo compila nel validatore come array di byte (`generated/vocabulary_data.cpp` nella cartella di build). Il manifesto resta l'unica fonte: nel codice non c'è una seconda copia dei valori. Se il manifesto cambia, CMake si riconfigura da solo (`CMAKE_CONFIGURE_DEPENDS`).
- Test: `tests/test_stabilization_p53b.cpp`, P53B_07–P53B_11.

Prima della 5.3B gli stessi valori erano sei insiemi scritti a mano in `research.cpp`. Il contenuto è rimasto identico: i 97 test di ricerca della 5.1–5.3 passano senza modifiche.

---

## 1. Vocabolari

| Vocabolario | Valori | Usato da | Introdotto |
|---|---|---|---|
| `entity_kind` | 17 | `entities[].kind`; il flag `political` dice chi può avere caratteristiche politiche (`people` e `territory` no) | 5.1, 5.2, 5.3 |
| `organization_type` | 10 | affermazioni `organization_type` | 5.3 |
| `authority_form` | 14 | affermazioni `authority_form` | 5.3 |
| `legitimacy` | 11 | affermazioni `legitimacy` | 5.3 |
| `power_distribution` | 8 | affermazioni `power_distribution` | 5.3 |
| `decision_making` | 8 | affermazioni `decision_making` | 5.3 |
| `succession` | 9 | affermazioni `succession` | 5.3 |
| `competence` | 9 | affermazioni `competence`; `relation.competences`; `territory.competences` | 5.3 |
| `institution` | — (`values_from: competence`) | affermazioni `institution`: i valori sono competenze | 5.3 |
| `mobilization` | 7 | affermazioni `mobilization` | 5.3 |
| `political_relation` | 18 | `relation.type` delle affermazioni `political_relation` | 5.3 |
| `continuity` | 6 | `relation.type` delle affermazioni `continuity` | 5.3 |
| `relation_nature` | 5 | `relation.nature` | 5.3 |
| `relation_degree` | 4 | `relation.degree` | 5.3 |
| `territorial_relation` | 14 | `territory.relation` | 5.1, 5.3 |

Totale: 140 valori. Le definizioni dei singoli valori sono nel manifesto; il significato storico è spiegato in [AUTHORITY_FORMS.md](AUTHORITY_FORMS.md) e [POLITICAL_ORGANIZATIONS_SCHEMA.md](POLITICAL_ORGANIZATIONS_SCHEMA.md).

`territorial_relation` è anche un enum del codice (`TerritorialRelation`), perché il motore lo usa per i controlli di esclusività. Il test P53B_08 verifica che gli id del catalogo e quelli dell'enum coincidano esattamente: chi aggiunge un valore da una parte sola rompe la build dei test.

## 2. Campi di un valore

| Campo | Obbligatorio | Significato |
|---|---|---|
| `id` | sì | identificativo tecnico, stabile, minuscolo |
| `label` | sì | nome leggibile (italiano) |
| `definition` | sì | che cosa significa e quando si usa |
| `since` | sì | fase che lo ha introdotto (`5.1`, `5.2`, `5.3`…) |
| `status` | sì | `active`, `deprecated` o `replaced` |
| `replaced_by` | se `replaced` | il valore attivo da usare al suo posto |
| `migration` | se `replaced` | la migrazione dichiarata che lo collega al successore |
| `aliases` | no | vecchie grafie `{id, migration}`, mai accettate così come sono |
| `notes` | se `deprecated` | perché è deprecato e che cosa usare |
| `political` | solo `entity_kind` | se il tipo può avere caratteristiche e relazioni politiche |

A livello di manifesto, `migrations` elenca le migrazioni dichiarate (`{id, description}`). Oggi è vuoto: nessun valore è stato ancora deprecato, sostituito o rinominato.

## 3. Come viene giudicato un valore

| Stato | Esempio | Esito nel validatore |
|---|---|---|
| **valido** | `centralized` in `power_distribution` | accettato |
| **deprecato** | un valore con `status: deprecated` | Warning `vocabulary.deprecated`: resta leggibile |
| **sostituito** | un valore con `status: replaced` | Error `vocabulary.replaced`, che indica il successore e la migrazione |
| **alias** | una vecchia grafia elencata in `aliases` | Error `vocabulary.alias`, che indica il valore corretto e la migrazione |
| **incompatibile** | `state` (un `organization_type`) usato come `power_distribution` | Error con il codice del campo (`organization.bad_value`, `organization.bad_relation`, `research.bad_entity_kind`); il messaggio dice a quale vocabolario appartiene |
| **sconosciuto** | `centralised` | Error con il codice del campo: `unknown …` |

Regole:

- Nessuna conversione silenziosa: un alias o un valore sostituito non viene mai riscritto dal validatore, che chiede di correggere il dato con una nuova revisione.
- Un valore sconosciuto non viene mai aggiunto automaticamente: controllarlo non modifica il catalogo (P53B_09).
- Gli id sono stabili: un id non si rinomina, non si riusa per un altro significato e non si cancella. Un valore che non serve più diventa `deprecated`; uno che cambia nome diventa `replaced`, con una migrazione dichiarata.

## 4. Controlli sul manifesto

`parse_vocabulary` rifiuta un manifesto con:

- schema diverso da `aeternum-vocabulary/1` o senza `vocabularies` (`vocabulary.schema`);
- `version` non positiva (`vocabulary.version`);
- id ripetuti in un vocabolario, oppure un alias uguale a un valore (`vocabulary.duplicate`);
- `status` diverso da `active`, `deprecated` o `replaced` (`vocabulary.status`);
- `label`, `definition` o `since` vuoti, oppure un valore deprecato senza `notes` (`vocabulary.incomplete`);
- un valore sostituito senza successore attivo o senza migrazione dichiarata, oppure un alias senza migrazione dichiarata (`vocabulary.migration`);
- un `values_from` che rimanda a un vocabolario inesistente (`vocabulary.schema`).

Il manifesto incorporato è controllato la prima volta che il validatore lo usa. Se fosse invalido, il programma si ferma invece di validare con un catalogo sbagliato. I test P53B_07 e P53B_10 impediscono che un manifesto simile arrivi nel repository.

## 5. Come aggiungere o cambiare un valore

1. Si apre una modifica che tocca solo il manifesto (e, se serve, la documentazione storica che giustifica il valore).
2. **Nuovo valore:** `status: active`, `since` con la fase corrente, una definizione che lo distingua dai valori vicini. Se il nuovo valore rende ambigui dati esistenti, va descritto nel resoconto della fase.
3. **Valore da abbandonare:** non si cancella. Diventa `deprecated` con `notes`. I dati che lo usano restano validi, con un Warning.
4. **Valore da rinominare:**
   - si aggiunge il nuovo valore `active`;
   - il vecchio diventa `replaced`, con `replaced_by` e `migration`;
   - la migrazione si dichiara in `migrations` con una descrizione;
   - i dati vanno aggiornati con nuove revisioni delle affermazioni, perché il validatore li segnala come errore finché non sono corretti.
5. **Alias:** solo per grafie storiche già presenti nei dati, sempre con una migrazione dichiarata.
6. Si incrementa `version` quando cambia il significato di un valore esistente o quando si aggiunge una migrazione. Non serve per l'aggiunta di un valore nuovo.
7. Prima di proporre la modifica: build e test P53B_07–P53B_11.
8. Un valore di `territorial_relation` richiede anche la modifica dell'enum `TerritorialRelation` e delle regole di esclusività in `research.cpp` (P53B_08).

Chi rivede la modifica controlla che l'id non sia già stato usato in passato (la storia Git del manifesto) e che la definizione non sovrapponga due valori.
