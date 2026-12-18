# Regole di classificazione delle province senza proprietario (1444)

Fase 5.2. Questo documento definisce le categorie del censimento, le regole che le collegano alle fonti e i casi limite. I risultati sono in [PROVINCE_CENSUS_1444.md](PROVINCE_CENSUS_1444.md). Il formato dei dati è descritto in [HISTORICAL_PROVENANCE_SCHEMA.md](HISTORICAL_PROVENANCE_SCHEMA.md) §8. Il metodo generale (le 8 categorie epistemiche, la confidenza, gli stati di revisione) è in [HISTORICAL_METHODOLOGY.md](HISTORICAL_METHODOLOGY.md).

Una classificazione descrive **la forma di organizzazione umana documentata in una provincia al 1444**. Non assegna un proprietario e non crea uno Stato. Non ha effetti sulla simulazione: nessun file letto dal gioco cambia.

---

## 1. Le categorie

| Lettera | `category` | Definizione | Tipi di entità ammessi come prova (`kind`) |
|---|---|---|---|
| A | `centralized_state` | Stato con autorità centrale, amministrazione e territorio riconoscibili | `centralized_state`, `city_state` |
| B | `indigenous_kingdom_or_empire` | Regno, impero o grande organizzazione politica indigena | `kingdom`, `empire` |
| C | `confederation_or_tribal` | Confederazione, lega, organizzazione tribale o chiefdom | `confederation`, `chiefdom` |
| D | `decentralized_populations` | Popolazioni organizzate senza autorità centrale permanente | `decentralized_polity`, `community_without_permanent_center` |
| E | `distinct_authority` | Forme di autorità non riducibili a uno Stato: religiose, consuetudinarie, condivise, regionali | `regional_authority`, `customary_system`, `community_organization`, `shared_authority`, `religious_authority`, `city_state`, `other` |
| F | `inhabited_no_identified_polity` | Territorio abitato, senza un'organizzazione politica identificata nelle fonti usate | `people`, `community_organization`, `community_without_permanent_center` |
| G | `documented_uninhabited` | Territorio di cui una fonte documenta l'assenza di abitanti al 1444 | `territory` (con un'affermazione `human_presence`) |
| H | `undocumented` | Le fonti disponibili non permettono di dire nulla | nessuna prova richiesta |

Queste categorie sono **distinte** dalle 8 categorie epistemiche della Fase 5.1 (`documented`, `reconstruction`, `approximation`, …). La categoria del censimento dice *che cosa* si afferma della provincia. La categoria epistemica di ogni affermazione dice *quanto* è solida la prova.

## 2. Regole di attribuzione

Il validatore (`aeternum_validate`, `src/sources/research.cpp`) controlla le regole marcate con un codice. Le altre sono regole di lavoro per chi rivede i dati.

1. **Ogni classificazione positiva (A–G) cita almeno un'affermazione** del livello di ricerca (`census.no_evidence`). L'affermazione deve esistere (`census.unknown_claim`), nominare questa provincia (`census.claim_elsewhere`), non essere `rejected` o `superseded` (`census.retired_claim`), e avere categoria epistemica di prova. `approximation`, `original` e `unknown` non bastano (`census.not_evidence`).
2. **Il soggetto dell'affermazione deve essere del tipo giusto** per la categoria (tabella §1, `census.subject_kind`). Una popolazione (`people`) non prova un regno: **una cultura non diventa uno Stato**.
3. **G richiede una prova positiva di assenza**: un'affermazione `human_presence` non più in `draft`, con confidenza almeno `medium` (`census.weak_absence`). La mancanza di fonti dà H, mai G.
4. **H esclude ogni altra categoria** e G esclude le categorie di presenza (`census.contradiction`). Un record H ha `presence` `not_verified` o `insufficient`, confidenza `insufficient` (`census.confidence`) e il campo `gaps` che spiega che cosa manca (`census.no_gaps`).
5. **Classificazioni multiple** sono ammesse quando più forme di organizzazione coesistono o si sovrappongono (per esempio F ed E). Ogni categoria ha le proprie affermazioni e non può comparire due volte (`census.duplicate_category`). Nei conteggi le categorie multiple non si sommano come una partizione: si contano le province con almeno una categoria data.
6. **Alternative**: le letture rivali si conservano in `alternatives[]`, con le loro affermazioni. Le alternative non contano come classificazione corrente.
7. **Controversie**: un record `disputed` ha una `controversy` con `status: open` (`census.controversy`). Una controversia si può registrare anche su un record in altro stato.
8. **La confidenza del record non supera quella delle prove**: al massimo la migliore confidenza delle affermazioni citate; al massimo `low` se tutte le prove sono `hypothesis` (`census.confidence`).

## 3. Presenza umana

| `presence.status` | Significato | Condizione |
|---|---|---|
| `documented` | una fonte colloca abitanti in questa provincia | un'affermazione citata ha `localization` almeno `approximate` e `fit` `exact` o `partial` (`census.presence_precision`) |
| `probable` | le fonti collocano abitanti nell'area, non provincia per provincia | affermazioni citate |
| `not_verified` | nessuno ha ancora controllato | — |
| `absence_documented` | una fonte afferma l'assenza | solo con G (`census.presence`) |
| `insufficient` | è stato cercato, le fonti non bastano | — |

`absence_documented` e `insufficient` sono cose diverse: la prima è un'affermazione con una fonte, la seconda è la dichiarazione di una lacuna.

## 4. Precisione geografica

`precision` dice a quale scala vale la classificazione: `province` (4) > `approximate_area` (3) > `macroregion` (2) > `generic` (1) > `uncertain` (0). Non può essere più fine della migliore localizzazione delle affermazioni citate: `precise` → `province`, `approximate` → `approximate_area`, `regional` → `macroregion` (`census.precision`). Una popolazione descritta per una regione intera non è localizzata in ogni provincia.

## 5. Stato di revisione

Il record ha uno stato distinto dalla confidenza. La confidenza dice quanto sono solide le prove, lo stato dice chi le ha controllate.

| Da | A |
|---|---|
| `draft` | `researching` |
| `researching` | `approved_for_integration`, `disputed`, `needs_revision`, `draft` |
| `disputed` | `researching`, `needs_revision`, `approved_for_integration` |
| `needs_revision` | `researching`, `draft` |
| `approved_for_integration` | `needs_revision`, `disputed` |

- L'approvazione è riservata alle persone (`research.not_human`).
- Per una classificazione positiva serve un secondo revisore, diverso dall'autore (`research.not_independent`).
- Si approva solo quando tutte le affermazioni citate sono verificate (`census.not_ready`).
- Ogni cambiamento aggiunge un evento alla storia (`history[]`) con una revisione più alta. La storia non si riscrive (`research.history_rewritten`, `research.silent_change`, `research.census_deleted`). La CI lo controlla rispetto al commit di base (`scripts/check_research_history.sh`).
- Fuori da `approved_for_integration`, `research_needs` dice che cosa resta da fare (`census.no_research_needs`).

## 6. Casi limite

| Caso | Regola |
|---|---|
| Popolazione nominata dalla Fase 2.5, nessuna organizzazione politica | F, presenza `probable`, precisione dalla regola (regione → `macroregion`). Non è D finché una fonte non descrive l'organizzazione. |
| Note della Fase 2.5 che citano un'organizzazione (kuchkabal del Yucatán, Stati hausa, Mutapa) | Resta F finché un'affermazione non ha come soggetto un'entità del tipo giusto, rivista. La candidatura va segnalata in `research_needs`. |
| Isola «disabitata» con una fonte che lo afferma esplicitamente | G, presenza `absence_documented`, confidenza `medium` (una sola fonte enciclopedica). |
| Isola «disabitata» con fonte che dice solo che mancano prove | H: assenza di prove non è prova di assenza (Isole Cayman). |
| Fonte citata che parla di un altro luogo | H con stato `needs_revision`: la fonte non è prova (Seychelles cita l'articolo su Mauritius, Bouvet quello sulle Svalbard). |
| Fonti che riferiscono tracce di insediamento o visite precedenti | H con controversia aperta e alternativa (Galápagos, Norfolk, isole subantartiche neozelandesi). |
| Frontiera contesa o percorsa da nomadi (Campi selvaggi) | F con controversia aperta; nessun confine tracciato. |
| Rivendicazioni di nazioni del gioco | Riportate in `dataset_1444.claimed_by`: dato del gioco, non prova storica. |
| Provincia con proprietario | Fuori dal censimento (`census.not_target`). |
