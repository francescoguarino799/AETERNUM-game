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
