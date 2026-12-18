# Schema delle organizzazioni politiche

Fase 5.3, 16 dicembre 2026. Il modello si estende dentro lo schema `aeternum-research/1` ([HISTORICAL_PROVENANCE_SCHEMA.md](HISTORICAL_PROVENANCE_SCHEMA.md)), con campi facoltativi. Non c'è un registro nuovo né un secondo sistema di provenienza.

- Codice: `src/sources/research.hpp`, `research.cpp` (validazione), `parse.cpp` (lettura).
- Test: `tests/test_political_organizations_p53.cpp`.
- Dati sintetici: `tests/fixtures/research/organizations_synthetic_p53.json`.
- Dalla 5.3B i valori chiusi elencati qui stanno in un catalogo versionato, `data/history/vocabulary/political_organizations.json` ([POLITICAL_ORGANIZATIONS_ENUMERATIONS.md](POLITICAL_ORGANIZATIONS_ENUMERATIONS.md)). La coerenza nel tempo è descritta in [POLITICAL_ORGANIZATIONS_TEMPORAL_VALIDATION.md](POLITICAL_ORGANIZATIONS_TEMPORAL_VALIDATION.md).

---

## 1. Entità

| Campo | Novità 5.3 | Contenuto |
|---|---|---|
| `id` | — | identificativo stabile e deterministico (minuscole, cifre, `.`, `_`, `-`) |
| `kind` | nuovo valore `political_organization` | una delle 15 forme della 5.1, oppure `territory` o `political_organization` |
| `names[]` | — | endonimi, esonimi, varianti, attestazioni, con lingua, periodo e fonti (5.1 §4.4) |
| `description` | **nuovo**, facoltativo | che cosa è l'entità, in una frase; i fatti stanno nelle affermazioni |
| `notes` | — | — |

Un'entità è politica se il suo `kind` non è `people` né `territory` (`is_political_kind`).

## 2. Affermazioni: tipi d'informazione nuovi

| `information_type` | Campo richiesto | Soggetto |
|---|---|---|
| `organization_type` | `characteristic.values` | politico |
| `authority_form` (esisteva) | `characteristic.values` | politico |
| `legitimacy`, `power_distribution`, `decision_making`, `succession`, `competence`, `mobilization` | `characteristic.values` | politico |
| `institution` | `characteristic.label` (organo o carica); `values` = competenze, facoltative | politico |
| `political_relation` (esisteva) | `relation` con `nature` | politico |
| `continuity` | `relation` | politico |

I valori ammessi sono in [AUTHORITY_FORMS.md](AUTHORITY_FORMS.md) §4 e in [POLITICAL_ORGANIZATIONS_MODEL.md](POLITICAL_ORGANIZATIONS_MODEL.md) §3 e §5.

In `draft` la mancanza di `characteristic` o di `relation` è un avviso. Negli altri stati è un errore.

### 2.1 `characteristic`

```json
"characteristic": { "values": ["dynastic", "religious"], "label": "" }
```

### 2.2 `relation`

```json
"relation": {
  "type": "subordination",
  "object": "<id di un'entità>",
  "nature": "formal",
  "degree": "partial",
  "competences": ["taxation"]
}
```

| Campo | Obbl. | Valori |
|---|---|---|
| `type` | sì | §5 del modello |
| `object` | sì, tranne `dissolved` e `inactive` (dove è vietato) | entità politica; `people` solo per `authority_over` |
| `nature` | sì per `political_relation` fuori da `draft` | `formal`, `effective`, `claimed`, `nominal`, `unknown` |
| `degree` | no | `full`, `partial`, `nominal`, `unknown` |
| `competences` | no | `administration`, `justice`, `defense`, `taxation`, `trade`, `religion`, `resource_management`, `external_relations`, `other` |

Il periodo della relazione è il `period` dell'affermazione. Fonti, confidenza, controversie, stato e storia sono quelli dell'affermazione.

## 3. Territorio

| Campo di `territory` | Novità 5.3 | Contenuto |
|---|---|---|
| `relation` | **2 valori nuovi**: `jurisdiction`, `claimed` | 14 relazioni; le 12 della 5.1 sono invariate |
| `competences` | **nuovo**, obbligatorio per `jurisdiction` | competenze coperte |
| `discontinuous` | **nuovo**, booleano | controllo intermittente o a macchie |
| `exclusive`, `localization`, `boundary`, `overlaps` | — | come nella 5.1 |

`jurisdiction` e `claimed` non sono mai esclusive. Le relazioni di autorità (`sovereignty`, `control`, `dependency`, `tributary`, `local_authority`, `jurisdiction`, `claimed`) richiedono un soggetto politico.

## 4. Codici d'errore nuovi

| Codice | Condizione |
|---|---|
| `organization.not_political` | caratteristica, relazione politica o relazione territoriale di autorità con soggetto `people` o `territory`; oggetto `territory`, oppure `people` fuori da `authority_over` |
| `organization.no_value` | caratteristica senza valori (o istituzione senza `label`) |
| `organization.bad_value` | valore fuori dal vocabolario del tipo d'informazione; competenza sconosciuta |
| `organization.duplicate_value` | valore o competenza ripetuti |
| `organization.unexpected_value` | `characteristic` su un tipo d'informazione che non la prevede |
| `organization.no_relation` | relazione politica o di continuità senza `relation` |
| `organization.bad_relation` | tipo, natura o grado sconosciuti; `nature` mancante; oggetto su `dissolved` o `inactive` |
| `organization.unknown_object` | oggetto mancante o inesistente |
| `organization.self_relation` | relazione con se stessi |
| `organization.unexpected_relation` | `relation` su un tipo d'informazione che non la prevede |
| `organization.no_competences` | giurisdizione senza competenze |

Restano validi tutti i controlli della 5.1 (periodi, fonti, confidenza, controversie, storia, secondo revisore) e della 5.2 (censimento).

## 5. Confronto tra versioni

L'impronta di un'affermazione (`fingerprint`) comprende `characteristic`, `relation`, `territory.competences` e `territory.discontinuous`. Cambiarli senza una nuova revisione è `research.silent_change`. I campi assenti non cambiano l'impronta, quindi le affermazioni della 5.1 e della 5.2 hanno la stessa impronta di prima.

La CI confronta i file con il commit di base (`scripts/check_research_history.sh`, job `sources`).

## 6. Compatibilità e migrazione

- **Nessuna migrazione.** Ogni campo nuovo è facoltativo, ogni valore esistente resta valido con lo stesso significato, nessun id cambia.
- I file della 5.2 (8 file del censimento) si validano senza modifiche: 0 errori.
- Non cambiano né il formato dei salvataggi né i file letti dal gioco.
- Un'eventuale migrazione futura dovrà:
  - creare nuove affermazioni con revisione più alta;
  - lasciare le vecchie `superseded`;
  - mai riscrivere: il confronto lo impedisce.

## 7. Serializzazione

Le chiavi sono ordinate e il rientro è di due spazi, con una riga vuota finale: è la stessa forma canonica della 5.2, che l'output di `dump(2)` di nlohmann riproduce identica. Gli array mantengono l'ordine scritto. Il file sintetico è in questa forma (test `P53_20`).

## 8. Che cosa il modello non fa

- Non assegna organizzazioni a province, né proprietari, né confini.
- Non genera relazioni, genealogie o successioni.
- Non converte i dati del gioco (`entities.json`) né quelli del censimento.
- Non è letto dalla simulazione.

## 9. Casi sintetici

Il file sintetico contiene 23 entità e 42 affermazioni, tutte inventate e marcate come tali.

| # | Caso | Entità | Come |
|---|---|---|---|
| 1 | centralizzata, autorità principale | `synthetic.central` | `organization_type: state`, `power_distribution: centralized`, `authority_form: centralized_state` |
| 2 | dinastica e religiosa | `synthetic.dynastic_religious` | `legitimacy: [dynastic, religious]`, tipi `dynastic_realm` + `religious` |
| 3 | confederazione | `synthetic.confederation` + 2 membri | `confederal`; membri `confederation_member` con competenze |
| 4 | federazione | `synthetic.federation` + unità | `federation_or_union`; unità `federation_member` con competenze cedute, competenze proprie |
| 5 | città senza territorio esteso | `synthetic.city` | `autonomous_city`, `control` di una sola provincia, `fit: partial` |
| 6 | comunità decentralizzata | `synthetic.community` | `decentralized`, `community_consensus` |
| 7 | autorità religiosa su territori diversi | `synthetic.religious` | `jurisdiction` con `religion`, `justice` su province di altre organizzazioni, `overlaps` |
| 8 | rete commerciale | `synthetic.trade_network` | `commercial`, competenze `trade`, `justice`, nessun territorio |
| 9 | due autorità sulla stessa popolazione | `synthetic.central`, `synthetic.religious` → `synthetic.people` | due `authority_over` con competenze diverse |
| 10 | controllo minore della rivendicazione | `synthetic.dynastic_religious` | `claimed` su 3 province, `control` su 1, `discontinuous` |
| 11 | subordinata con autonomia | `synthetic.subordinate` | `subordination` formale parziale + `autonomy` effettiva |
| 12 | scissione | `synthetic.before_split` | due `split_into`, esistenza fino al 1450 |
| 13 | fusione | `synthetic.merging_a`, `_b` | due `merged_into` verso `synthetic.merged` |
| 14 | esistenza nota, struttura no | `synthetic.unknown_structure` | `political_organization`, solo `existence`, `confidence.authority_form: insufficient` |
| 15 | date incerte | `synthetic.uncertain_dates` | `precision: approximate`, `earliest`/`latest`, controversia con alternativa |
| 16 | senza capitale né territorio esclusivo | `synthetic.community` | nessuna affermazione `capital`, relazione `shared` |
| 17 | autorità limitata a una funzione | `synthetic.court` | `jurisdiction` con sola `justice` |
| 18 | trasformazione istituzionale | `synthetic.transforming` | `decision_making: council` 1400–1430, `assembly` 1431–1500, istituzione e successione dal 1431 |
