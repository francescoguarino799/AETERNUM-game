# Validazione temporale delle organizzazioni politiche

Fase 5.3B, 17 dicembre 2026. Controlla che le affermazioni su un'organizzazione siano coerenti nel tempo. Usa i periodi che le affermazioni hanno già (`period`: `from`, `to`, `earliest`, `latest`, `event_date`, `precision`) e non aggiunge campi allo schema `aeternum-research/1`.

- Codice: `validate_temporal` in `src/sources/research.cpp`, chiamata alla fine di `validate_research`.
- Test: `tests/test_stabilization_p53b.cpp` (P53B_01–P53B_06).
- Dati sintetici: `tests/fixtures/research/organizations_temporal_p53b.json`, generato da `scripts/history/synthetic_organizations_fixtures.js`.

Il validatore **non corregge mai** i dati. Segnala soltanto; la correzione passa da una nuova revisione dell'affermazione, con la sua storia.

---

## 1. Severità

| Severità | Quando | Effetto |
|---|---|---|
| **Error** | Contraddizione certa: nemmeno i limiti più larghi dichiarati (`earliest`/`latest`) si incontrano, e nessuna delle due affermazioni dichiara incertezza | blocca la CI (`aeternum_validate` esce con 1) |
| **Warning** | Contraddizione possibile: parte del periodo cade fuori, oppure la contraddizione c'è ma una delle affermazioni dichiara incertezza | annotazione per chi rivede, non blocca |
| **Info** | Situazione insolita ma già spiegata dai dati: la sovrapposizione esiste solo entro l'incertezza dichiarata, oppure le note la motivano | riga `info` / `::notice`, non cambia mai il codice d'uscita |

**L'incertezza non diventa mai certezza.** Un'affermazione dichiara incertezza se:

- ha stato `disputed`;
- ha una controversia aperta;
- ha interpretazioni alternative;
- ha confidenza `low` o `insufficient` sulla cronologia o sull'esistenza;
- ha precisione `approximate` o `unknown`.

In tutti questi casi il risultato scende almeno a Warning.

## 2. Che cosa si confronta

- **Esistenza.** L'arco di vita di un'organizzazione è dato dalle sue affermazioni `existence` vive. Sono vive tutte le affermazioni tranne quelle `rejected`, `superseded` o con `superseded_by`.
  - Se ce n'è più di una, si usa la loro unione e il risultato conta come incerto (Info `temporal.multiple_existence`).
  - Senza un'esistenza datata non si confronta nulla: una data mancante è «non nota», mai «per sempre».
- **Arco fermo e arco largo.** L'arco fermo è `from`–`to`; l'arco largo è `earliest`–`latest`, oppure `from`–`to` dove mancano.
- **Date parziali.** Si confrontano sulla parte comune: «1450» e «1450-06» sono uguali. Per questo un evento **sul confine** (un'esistenza che finisce nel 1450 e un successore che inizia nel 1450) è sempre ammesso.
- **Data di un evento.** Per gli eventi di continuità è `event_date`, oppure `from` se manca.

## 3. Regole

| Codice | Controllo | Error | Warning | Info |
|---|---|---|---|---|
| `research.bad_period` (5.1) | fine prima dell'inizio, `earliest` dopo `from`, `event_date` fuori dal periodo | sempre | — | — |
| `temporal.outside_existence` | una caratteristica, una relazione territoriale o politica del soggetto fuori dalla sua esistenza | archi larghi disgiunti, nessuna incertezza | archi larghi disgiunti ma incertezza dichiarata; oppure il periodo sborda oltre l'arco largo | archi fermi disgiunti ma larghi sovrapposti; oppure sborda solo oltre l'arco fermo |
| `temporal.relation_outside_existence` | una relazione politica fuori dall'esistenza dell'**altra** parte | come sopra | come sopra | come sopra |
| `temporal.after_dissolution` | un'affermazione che inizia dopo lo scioglimento (`continuity` / `dissolved`) | senza note né incertezza | con incertezza dichiarata | spiegata nelle `notes` o nella nota del periodo |
| `temporal.continuity_undated` | un evento di continuità senza `event_date` né `from` | — | sempre | — |
| `temporal.continuity_outside_existence` | l'evento cade fuori dall'esistenza del soggetto | come `outside_existence` | | |
| `temporal.continues_after_end` | l'esistenza (ferma) prosegue dopo `dissolved`, `merged_into`, `succeeded_by` o `split_into` | senza incertezza | con incertezza | — |
| `temporal.continuity_object_gone` | l'altra parte (successore, partner della fusione, entità da cui ci si separa) era già finita, oppure per una fusione o una separazione non esisteva ancora | senza incertezza | con incertezza | — |
| `temporal.continuity_gap` | il successore (`succeeded_by`, `split_into`) compare solo dopo l'evento | — | sempre: un interregno è possibile ma va spiegato | — |
| `temporal.conflicting_characteristic` | due valori incompatibili di `power_distribution`, `decision_making` o `succession` nello stesso periodo | entrambi fermi, periodi fermi sovrapposti, nessuna incertezza | sovrapposti solo negli archi larghi | una delle due dichiara incertezza o controversia |
| `temporal.multiple_existence` | più affermazioni di esistenza vive | — | — | sempre |

Note sulle regole:

- **Valori incompatibili.** Due affermazioni sono in conflitto solo se i loro insiemi di valori non hanno nulla in comune. I valori neutri (`unknown`, `undetermined`, `mixed`, `other`) non contano. Un cambiamento nel tempo (consiglio fino al 1430, assemblea dal 1431) non è un conflitto.
- **Trasformazione.** Una trasformazione istituzionale si descrive con caratteristiche datate in successione, come nel caso 18 della 5.3. Il passaggio a un'organizzazione diversa si descrive con `succeeded_by`. Non esiste un tipo «transformation» separato.
- **Separazione.** `separated_from` richiede che l'entità da cui ci si separa esista alla data dell'evento. Il soggetto può esistere anche prima, come parte dipendente.
- **Fusione e scissione.** Ogni parte ha la propria affermazione; il controllo vale per ciascuna.

## 4. Formato dei messaggi

Ogni diagnostica contiene, in quest'ordine:

1. il file e l'affermazione (`… claim '<id>'`);
2. l'organizzazione e l'affermazione: `organisation '<id>', claim '<id>'`;
3. la relazione, se c'è: `relation 'tipo' -> 'oggetto'`;
4. il problema;
5. il periodo confrontato tra parentesi quadre;
6. `Why:` la ragione;
7. `Suggestion:` che cosa fare.

Esempio (caso T03):

```
ERROR temporal.outside_existence  fixture claim 'synthetic.t03.form': organisation 'synthetic.t03', claim 'synthetic.t03.form': 'power_distribution' lies outside the existence of 'synthetic.t03' [period 1460..1490 vs existence of 'synthetic.t03' 1400..1450]. Why: even the widest declared bounds do not meet. Suggestion: correct the period or the existence with a new revision, or declare the controversy
```

## 5. Che cosa non fa

- Non deduce date, non chiude periodi aperti e non sceglie tra datazioni alternative.
- Non confronta affermazioni ritirate (`rejected`, `superseded`).
- Non controlla affermazioni senza periodo: per lo schema ogni affermazione ha un periodo (`research.no_period`), anche solo `earliest`/`latest` con precisione `unknown`.
- Non controlla i dati di gioco della Fase 2.5 né le province.

## 6. Casi di prova T01–T24

Fixture sintetica; ogni affermazione dichiara in `"$expect"` le diagnostiche attese. Il test P53B_01 verifica che ogni affermazione riceva esattamente quelle e nient'altro.

| Caso | Situazione | Esito atteso |
|---|---|---|
| T01 | caratteristica dentro l'esistenza | successo |
| T02 | periodo che finisce prima di iniziare | Error `research.bad_period` |
| T03 | caratteristica fuori da un'esistenza ferma | Error `outside_existence` |
| T04 | come T03, ma l'affermazione è controversa | Warning `outside_existence` |
| T05 | fuori da `from`/`to`, dentro `latest` | Info `outside_existence` |
| T06 | caratteristica che sborda oltre l'esistenza | Warning `outside_existence` |
| T07 | sborda oltre `to`, dentro `latest` | Info `outside_existence` |
| T08 | caratteristica dopo lo scioglimento, senza spiegazione | Error `after_dissolution` |
| T09 | come T08, spiegata nelle note | Info `after_dissolution` |
| T10 | evento di continuità senza data | Warning `continuity_undated` |
| T11 | scioglimento dopo la fine dell'esistenza | Error `continuity_outside_existence` |
| T12 | esistenza che prosegue dopo lo scioglimento | Error `continues_after_end` |
| T13 | successore già finito | Error `continuity_object_gone` |
| T14 | successione sul confine | successo |
| T15 | successore che compare dopo un intervallo | Warning `continuity_gap` |
| T16 | fusione in un'organizzazione non ancora esistente | Error `continuity_object_gone` |
| T17 | scissione sul confine in due successori | successo |
| T18 | separazione da un'entità già finita | Error `continuity_object_gone` |
| T19 | alleanza con un'organizzazione già finita | Error `relation_outside_existence` |
| T20 | alleanza che finisce con l'alleato | successo |
| T21 | due distribuzioni del potere ferme e contraddittorie | Error `conflicting_characteristic` |
| T22 | come T21, una delle due è controversa | Info `conflicting_characteristic` |
| T23 | cambio della regola di successione nel tempo | successo |
| T24 | due datazioni dell'esistenza tenute affiancate | Info `multiple_existence` |

Totale: 5 successi, 10 Error, 4 Warning, 5 Info (19 affermazioni segnalate). Altri test:

- P53B_03: la stessa contraddizione di T03 con precisione `approximate` scende a Warning.
- P53B_04: un'affermazione rifiutata non viene confrontata.
- P53B_05: ogni messaggio contiene tutte le parti del §4.
- P53B_06: la fixture della 5.3 non riceve diagnostiche temporali.

I dati di ricerca reali (`data/history/research/`, censimento 5.2) non producono diagnostiche temporali: `aeternum_validate --root .` riporta 0 Info.
