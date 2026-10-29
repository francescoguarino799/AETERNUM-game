# Formato dei dati e modding

Tutti i contenuti sono JSON in UTF-8, versionati con il codice. Un errore nei
dati non fa crashare il gioco: il caricamento si ferma e mostra l'elenco degli
errori (file, chiave, problema). Gli stessi controlli girano nei test.

> **Stato del modding.** Oggi si crea uno scenario aggiungendo una cartella in
> `data/`. Il caricamento di mod esterne (da `user://mods`) e la scelta dello
> scenario nell'interfaccia **non sono ancora implementati**.

## Regole — `data/rules/`

| File | Contenuto |
|---|---|
| `economy.json` | parametri del bilancio (vedi `formulas.md`) |
| `campaign.json` | `end_date` della campagna (`YYYY-MM-DD`) |
| `governments.json` | `{ "chiave": { "name": "Nome visualizzato" } }` |
| `terrains.json` | `{ "chiave": { "name": "Nome visualizzato" } }` |

Governi e terreni sono per ora solo **descrittivi**.

## Mappa — `data/maps/<id>/map.json`

```json
{
  "id": "demo_peninsula",
  "name": "Penisola stilizzata (dimostrativa)",
  "size": [1320, 1320],
  "landmasses": [
    { "id": "mainland", "outline": [[80, 180], [200, 120], ...] }
  ]
}
```

- `size`: area della mappa in unità mappa (limite della telecamera).
- `landmasses`: contorni chiusi delle terre emerse (almeno 3 punti, senza
  auto-intersezioni). Le isole sono masse di terra separate.

La forma di ogni provincia **non** si disegna: è la cella di Voronoi del suo
punto `site`, calcolata solo rispetto alle province della stessa massa di terra
e ritagliata sulla costa. Le adiacenze sono i tratti di confine condivisi.
Per spostare un confine si sposta il `site` delle province vicine.

## Scenario — `data/scenarios/<id>/`

`scenario.json`:

```json
{
  "id": "demo_1444",
  "name": "La Penisola, 1444",
  "description": "Testo mostrato nella schermata iniziale.",
  "start_date": "1444-01-01",
  "map": "demo_peninsula"
}
```

`id` deve coincidere con il nome della cartella.

`nations.json`:

```json
{ "nations": [
  { "tag": "VEN", "name": "Repubblica di Venezia", "short_name": "Venezia",
    "color": "#4a7282", "government": "republic", "capital": "venezia", "treasury": 120 }
] }
```

| Campo | Regola |
|---|---|
| `tag` | 3 lettere maiuscole, unico |
| `name` | obbligatorio |
| `short_name` | facoltativo, usato sulle etichette della mappa |
| `color` | colore HTML `#rrggbb` |
| `government` | chiave di `governments.json` |
| `capital` | id di una provincia posseduta dalla nazione all'inizio |
| `treasury` | ducati iniziali (numero, anche decimale) |

`provinces.json`:

```json
{ "provinces": [
  { "id": "venezia", "name": "Venezia", "owner": "VEN", "site": [738, 212],
    "base_tax": 7, "base_production": 10, "base_manpower": 2,
    "terrain": "coastal", "culture": "veneta", "religion": "cattolica" }
] }
```

| Campo | Regola |
|---|---|
| `id` | minuscolo `snake_case`, unico, stabile (usato nei salvataggi) |
| `owner` | tag di una nazione esistente |
| `site` | punto `[x, y]` dentro una massa di terra |
| `base_tax`, `base_production`, `base_manpower` | interi 1–30 |
| `terrain`, `culture`, `religion` | facoltativi, descrittivi |

Ogni nazione deve possedere almeno una provincia all'inizio.

## Fonti storiche

Lo scenario `demo_1444` è una **semplificazione dimostrativa**: forme e valori
sono approssimativi. Le correzioni storiche sono benvenute, con una fonte
verificabile indicata nella pull request (vedi `CONTRIBUTING.md`). Non copiare
mappe, valori o testi da giochi commerciali.
