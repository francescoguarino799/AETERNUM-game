# Campagne

`data/campaigns/<id>/campaign.json`: nazioni e stato di ogni provincia alla data
iniziale. È il livello storico-politico, separato dalla geografia e dalle
geometrie delle province (che non contengono mai il proprietario).

```json
{
  "id": "demo_1444", "name": "...", "status": "demo", "start_date": "1444-01-01",
  "nations": [ { "tag": "VEN", "name": "Repubblica di Venezia", "color": "#4a7282", "government": "republic" } ],
  "provinces": {
    "venezia": { "owner": "VEN", "culture": "veneta", "religion": "cattolica",
                 "base_tax": 7, "base_production": 10, "base_manpower": 2 }
  }
}
```

Le chiavi di `provinces` sono gli `id` stabili delle province
([provinces.md](provinces.md)). Ogni campo è facoltativo: ciò che non è noto
resta non definito (per esempio la popolazione), non viene inventato. La
validazione segnala province inesistenti, proprietari sconosciuti, tag non
validi e valori fuori intervallo; se la campagna non è valida il gioco mostra la
mappa senza proprietari e un avviso.

La provenienza di ogni valore sta in `data/provenance/campaigns/<id>.json`
([data-sources-and-licensing.md](data-sources-and-licensing.md)).

`demo_1444` riprende i possedimenti dimostrativi del prototipo: **non sono
verificati storicamente** e lo dichiara il campo `status`.

## `world_1444` (predefinita)

Generata da `aeternum_history build` dal dataset `data/history/1444`
([history.md](history.md)); non si modifica a mano. Oltre ai campi sopra usa
campi facoltativi, ignorati dalle campagne che non li hanno:

- nazione: `entity` (id stabile nel dataset), `type`, `region`, `capital` (id di
  provincia) e `capital_name`, `overlord` (tag), `ruler`, `status`,
  `confidence`, `notes`, `cultures` e `religions` della corte, `sources`;
- provincia: `controller`, `local_authority`, `claims` (tag), `attribution`
  (`attributed`, `uncertain`, `no_polity_identified`, `tributary_peoples`,
  `contested_frontier`, `fragmented`, `uninhabited`), `confidence`, `peoples`,
  `rule`, `gap`, `notes`, `sources`;
- `relations`: relazioni in vigore alla data (`type`, `a`, `b`, `since`,
  `status`, `confidence`).

La validazione controlla anche controllori, autorità locali, pretendenti,
signori superiori e capitali, e rifiuta `attributed` senza titolare. Cultura e
religione della popolazione delle province restano non definite.

## Scenari (fase 4.5)

Uno scenario è la fotografia del mondo alla data d'inizio: non è una partita né
un salvataggio. Tre livelli, tre responsabilità:

- **scenario**: `data/campaigns/<id>/scenario.json` (manifesto) e i moduli che
  nomina. Letto e controllato da `world/scenario.hpp`, mai scritto dal gioco;
- **campagna**: la simulazione nata dallo scenario (`sim::start_scenario`, in
  `sim/engine.hpp`), costruita a parte e poi indipendente dal file;
- **salvataggio**: lo stato di una campagna (`sim/save.hpp`), ripristinato
  com'è e mai ricostruito dallo scenario.

### Manifesto, schema 1

| Campo | Obbligatorio | Significato |
|---|---|---|
| `schema` | sì | versione dello schema; un altro numero è rifiutato, mai letto come 1 |
| `id` | sì | id stabile, uguale al nome della cartella, indipendente da `name` |
| `name`, `description` | `name` sì | testo mostrato |
| `start_date` | sì | AAAA-MM-GG, uguale a quella del file di campagna |
| `data_version` | sì | versione dei dati dello scenario (intero ≥ 1), non del gioco né del formato dei salvataggi |
| `period`, `status`, `enabled` | `status` sì | periodo mostrato; stato dei dati (`draft`, `in_review`, `reviewed`); offerto o no |
| `geography` | sì | la mappa su cui è disegnato |
| `modules` | sì | ruolo → `{file, source, section}`, percorsi relativi alla radice del progetto |
| `provenance`, `limitations`, `requirements` | no | provenienza generale, limiti noti, file di regole richiesti |

Moduli: `politics`, `territory` (obbligatori), `diplomacy`, `military`,
`economy`, `provenance`. Nello schema 1 politica, territorio e diplomazia sono
le tre sezioni dello stesso file di campagna (il formato descritto sopra).
`military` ed `economy` hanno `source: "rules"` (li generano le regole del
motore: dati originali AETERNUM) oppure un file dello scenario:
`{"armies": [{"owner", "province", "regiments": {tipo: numero}}]}` (sostituiscono
gli eserciti iniziali delle regole) e `{"treasuries": {tag: intero}}` (tesoro
nelle unità del motore, nella valuta dello Stato).

### Validazione

`aeternum_sim scenario ID [--all]` mostra il risultato. Tre gravità:
**errore** (lo scenario non parte: riferimento impossibile, contraddizione,
struttura), **avviso** (parte, con un limite noto), **informazione**. Nessun
dato viene corretto per superare la validazione.

### Provenienza

Dai `kind` di `data/provenance`: `attested` → documentato, `interpretation` →
ricostruzione storica, `estimate` → approssimazione dichiarata, `design_choice`
→ dato originale AETERNUM, `unknown` → sconosciuto. Un campo senza attribuzione
prende la descrizione generale del file (`defaults`).

## Catalogo degli scenari (fase 4.6)

Il catalogo (`world::ScenarioCatalog`, in `world/scenario.hpp`) elenca gli
scenari leggendo **solo i manifesti**: nessun modulo, nessun mondo. Una
cartella senza `scenario.json` non è uno scenario (avviso
`scenario.manifest_missing`); due cartelle con lo stesso id sono un errore ed
entrambe restano non disponibili. I dati di uno scenario si leggono e si
controllano (`world::validate_entry`, cioè `load_scenario` + `validate_scenario`)
solo quando se ne apre la scheda.

Ordinamento per data reale (anno, mese, giorno; una data illeggibile va in
fondo; a parità, il nome) oppure per nome; ricerca senza distinzione di
maiuscole su nome, sottotitolo e id; filtri per periodo e per tipo.

### Campi aggiunti al manifesto (facoltativi, schema 1)

| Campo | Valori | Significato |
|---|---|---|
| `kind` | `historical`, `demo`, `test` | storico o no; un tipo non dichiarato non è mai offerto come storia |
| `subtitle`, `summary` | testo | riga sotto il titolo, sintesi della scheda |
| `region`, `coverage` | testo | area coperta e cosa contiene |
| `date_precision` | `day` (predefinito), `month`, `year` | come mostrare la data: «1º gennaio 1492», «gennaio 1492», «1492» |
| `historical_status` | `verified`, `partial`, `reconstruction`, `approximation`, `draft`, `unverified` | stato storico dichiarato |
| `sources` | elenco di testi | fonti principali mostrate nella scheda |
| `counts` | `{states, provinces}` | numeri dichiarati; se non coincidono con i dati: avviso `scenario.counts_mismatch` |

Un valore sconosciuto è un errore (`scenario.field_value`). `verified` senza
una revisione registrata nella provenienza è segnalato
(`scenario.historical_status_unsupported`) e il catalogo lo tratta come non
verificato.

### Tre stati separati

- **tecnico**: caricabile, non caricabile, incompleto (un file di modulo
  manca), non supportato (altro schema), non ancora controllato;
- **storico**: lo stato dichiarato, corretto solo verso il basso;
- **giocabilità**: non disponibile (tecnico non caricabile, disattivato,
  duplicato), sperimentale (non storico, come `demo_1444`), disponibile
  (verificato), disponibile con avvisi storici (bozza o ricostruzione con limiti
  dichiarati), in sviluppo (non verificato, o senza limiti dichiarati).

La scelta (`world::select_scenario`) consegna id, data d'inizio, versione dei
dati e impronta del contenuto; se i dati cambiano dopo la scelta il gioco
rifiuta di avviarli e chiede di riaprire il catalogo.

### Dataset regionali

Un dataset storico può coprire una sola regione del censimento
(`"coverage": "regional"` in `regions.json`, elenco in
`scripts/history/datasets.js`): le regole territoriali sono richieste solo per
le sue province. `italia_1492` (Penisola italiana e isole, 1º gennaio 1492) è il
primo: `node scripts/history/run.js italia_1492`, poi
`aeternum_history build --dataset data/history/italia_1492 --campaign italia_1492 --name "Italia 1492"`.
