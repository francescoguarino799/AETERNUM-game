# Dati geografici

Come AETERNUM ottiene la geografia reale del pianeta, cosa ne fa e cosa **non**
ne ricava.

## Fonte

**Natural Earth**, versione **5.1.2**, file GeoJSON del repository ufficiale
[nvkelso/natural-earth-vector](https://github.com/nvkelso/natural-earth-vector)
al tag `v5.1.2`.

- Licenza: **pubblico dominio**; il credito non è richiesto ("Made with
  Natural Earth" è facoltativo).
  [Condizioni d'uso](https://www.naturalearthdata.com/about/terms-of-use/).
  Licenza, prove testuali e stato di revisione sono registrati nella voce
  `natural_earth_5_1_2` di `data/sources/registry.json`
  (vedi [data-sources-and-licensing.md](data-sources-and-licensing.md)).
- I file non sono nel repository (circa 55 MB): si scaricano con
  `scripts/fetch_natural_earth.ps1` / `.sh`, che verifica ciascuno con l'hash
  git del tag (`data/geo/sources.json`). Un file alterato viene rifiutato.

| Id | File | Livello | Uso |
|---|---|---|---|
| `land_10m` | `ne_10m_land` | fisico | terre emerse e coste, massimo dettaglio |
| `minor_islands_10m` | `ne_10m_minor_islands` | fisico | 2.795 isole minori assenti da `land_10m` |
| `land_50m` | `ne_50m_land` | fisico | terre, zoom medio |
| `land_110m` | `ne_110m_land` | fisico | terre, vista mondiale |
| `lakes_10m`, `lakes_50m` | `ne_*_lakes` | fisico | laghi (nomi italiani `name_it` se presenti) |
| `rivers_10m`, `rivers_50m` | `ne_*_rivers_lake_centerlines` | fisico | fiumi |
| `marine_10m` | `ne_10m_geography_marine_polys` | fisico | oceani, mari, golfi con nome (selezione in mare) |
| `boundaries_10m` | `ne_10m_admin_0_boundary_lines_land` | riferimento moderno | sovrapposizione facoltativa (tasto B) |
| `countries_50m` | `ne_50m_admin_0_countries` | riferimento moderno | attributo "continente" e orientamento |
| `places_10m` | `ne_10m_populated_places_simple` | riferimento moderno | coordinate dei punti seme delle province |

Natural Earth **non** fornisce confini storici. I confini moderni servono solo
come riferimento geografico: non determinano province né possedimenti.

## Livelli separati

```
geografia fisica      land_*, lakes_*, rivers_*, marine          Natural Earth
riferimento moderno   modern_borders, modern_countries           Natural Earth, solo consultazione
province di gioco     provinces                                  data/world/provinces/*.json + coste reali
possedimenti storici  campagna (proprietario, cultura, ...)      data/campaigns/<id>/campaign.json
confini dinamici      (futuro) ricalcolati dai proprietari durante la partita
```

Il file della mappa (`world.aegeo`) contiene i primi tre livelli; la campagna
viene letta a parte all'avvio e può cambiare senza rigenerare la mappa.

## Pipeline di importazione (`aeternum_import`)

1. **Lettura** del GeoJSON (Polygon, MultiPolygon, LineString,
   MultiLineString, Point). Un elemento malformato viene saltato e segnalato con
   il suo indice; un file illeggibile blocca l'importazione.
2. **Validazione e riparazione** di ogni anello: rimozione del punto di
   chiusura, dei duplicati consecutivi e dei vertici non finiti; segnalazione
   delle coordinate fuori intervallo; scarto degli anelli degeneri (tutti i punti
   allineati). Orientamento normalizzato (esterno antiorario, buchi orari), poi
   unione booleana (Clipper2) che risolve autointersezioni e buchi errati.
   Si segnala come riparazione solo una variazione d'area superiore allo 0,01%:
   sotto quella soglia c'è solo l'arrotondamento a 1e-7 gradi (~1 cm).
3. **Antimeridiano.** Un anello con un lato che salta più di 180° di longitudine
   viene "srotolato" in una longitudine continua; se gira attorno a un polo lo si
   chiude passando per il polo (Antartide). Il poligono viene poi ritagliato nelle
   finestre [-540,-180], [-180,180], [180,540] e riportato in [-180, 180]. I lati
   creati dal taglio (lungo ±180° o lungo un polo) sono esclusi dalle linee di costa.
4. **Triangolazione** (earcut, con buchi). Per ogni poligono si confronta l'area
   dei triangoli con quella del poligono: uno scarto superiore all'1% è segnalato.
5. **Province** (vedi [provinces.md](provinces.md)): partizione delle terre
   reali 1:10m entro l'estensione di ogni set, adiacenze, continente.
6. **Scrittura** di `data/geo/build/world.aegeo` (scrittura atomica) e di
   `data/geo/build/import_report.txt` con statistiche e problemi per codice.

Le terre sono importate **un poligono per elemento**, così ogni isola o
continente è selezionabile da solo (`land_10m`: 9.632 poligoni).

### Rigenerazione

L'importatore calcola un'impronta (FNV-1a 64 bit) di: versione
dell'importatore, `sources.json`, dimensione dei file sorgente, contenuto di
`data/world/provinces/*.json`. Se coincide con quella del file esistente non fa
nulla; `--force` rigenera comunque; `--check` restituisce 3 se il file è
superato. Il test `RealData.CacheIsCurrentForTheCheckedInSources` fallisce
quando il file è vecchio.

### Ambiente geografico (`aeternum_import environment`)

L'ambiente statico (quote ETOPO, terreno, superficie, clima di riferimento,
confini e fiumi dei collegamenti) è un file a parte, `data/geo/build/environment.aeenv`.
Così l'impronta di `world.aegeo`, registrata dai salvataggi, non cambia.
Fonti, comandi e formato: [environment.md](environment.md).

## Formato `.aegeo` (versione 1, little-endian)

```
magic "AEGEO\0\r\n" | u32 versione | u64 impronta | str sorgenti
u64 n_livelli, per livello:
  str id | u32 tipo (0 riempimento, 1 linee)
  vec<f32> coordinate (lon, lat)
  vec<{u32 primo, u32 numero, u32 buco}> anelli
  vec<u32> triangoli | vec<u32> segmenti
  u64 n_elementi, per elemento:
    str chiave | str nome | str categoria | 4×f64 limiti | f64 area km²
    u32 anelli (primo, numero) | u32 triangoli (primo, numero) | u32 segmenti (primo, numero)
u64 n_province, per provincia:
  str id | str nome | str set | str regione | str continente
  2×f64 seme | 2×f64 punto etichetta | f64 area km² | u32 elemento | vec<u32> vicini
```

`str` = u32 lunghezza + byte; `vec<T>` = u64 numero + dati. Il lettore rifiuta
magic o versione sbagliati e file troncati, controlla ogni indice e non accetta
conteggi che promettono più byte di quanti il file ne contenga: un file
danneggiato o malevolo produce un errore, non un'allocazione enorme o una
lettura fuori limiti.

## Proiezione

Equirettangolare (`x = lon · cos φ0`, `y = lat`, φ0 = 0). La geometria resta in
lon/lat nel file e viene proiettata quando la si carica sulla GPU; la selezione
usa la proiezione inversa. Una nuova proiezione implementa l'interfaccia
`geo::Projection` senza toccare file, importatore o selezione. Le proiezioni non
lineari richiederanno però di suddividere i lati lunghi prima di proiettarli.

## Risultati verificati (importazione del 23/10/2026)

| Livello | Elementi | Vertici | Triangoli |
|---|---:|---:|---:|
| land_110m | 127 | 5.010 | 4.758 |
| land_50m | 1.421 | 59.247 | 56.407 |
| land_10m (+ isole minori) | 9.632 | 472.054 | 452.792 |
| lakes_10m | 1.355 | 161.219 | 158.948 |
| rivers_10m | 1.454 | 256.386 | — |
| marine | 306 | 57.842 | 58.110 |
| provinces (pilota) | 46 | 3.404 | 3.216 |

- Area delle terre 1:10m: **146,75 milioni di km²** (riferimento ≈ 148,9 M
  incluse le acque interne; Natural Earth esclude il Caspio, ≈ 0,37 M). Scarto
  ≈ 1,2%, coerente con il modello sferico.
- Problemi: 0 errori, 8 avvisi (6 autointersezioni reali riparate in
  `marine_10m`, 2 anelli polari chiusi attraverso il polo).
- Durata: circa 1,2 s; file risultante circa 30 MB.

## Limiti noti

- La scala massima è 1:10m: zoomando molto, coste e isole restano spezzate.
- Le linee hanno spessore 1 pixel (OpenGL core); non ci sono ancora linee spesse.
- Nessuna geometria per zone marittime di gioco: il mare è uno sfondo, i
  poligoni `marine` servono solo a nominare il punto selezionato.
- Il file `.aegeo` assume un host little-endian (verificato a compilazione).
- Le aree sono stimate su una sfera (raggio medio 6.371 km), non sull'ellissoide.
