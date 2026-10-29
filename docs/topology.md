# Validazione topologica delle province

Il validatore controlla l'integrità geometrica e topologica di **tutte** le
province del mondo in una sola esecuzione, senza avviare il gioco e senza
OpenGL. Segnala, localizza e classifica; ripara solo ciò che può riparare senza
cambiare il significato di una provincia, e solo se richiesto.

> Validità geometrica, coerenza topologica, copertura geografica, accuratezza
> storica e stato editoriale sono cose diverse. Una provincia può superare ogni
> controllo ed essere storicamente sbagliata: nessun controllo di questo
> documento verifica la storia.

## 1. Architettura

```
data/world/provinces/<set>/      file canonici (GeoJSON RFC 7946, WGS84 lon/lat)
        │ provinces::load_dataset / resolve_extents                (src/provinces/io)
        ▼
checks.cpp      per set: schema, anelli, autointersezioni, fori, parti, antimeridiano,
                revisione, fonti, adiacenze del set, copertura dell'estensione
topology.cpp    sul mondo intero come una sola partizione: duplicati, sovrapposizioni,
                confini condivisi, punte, segmenti ripetuti, frammenti, proiezione,
                lacune classificate, grafo di adiacenza
spatial.hpp     sistema locale in km, indice a griglia dei segmenti, aree dei pezzi
repair.cpp      riparazioni controllate (§6)
report.cpp      catalogo dei codici (categoria, causa, suggerimento), testo, JSON,
                Markdown, annotazioni GitHub, ordinamento deterministico
main.cpp        CLI aeternum_provinces (validate, graph, repair, coverage-report, restore)
```

Il motore usa gli stessi dati: `aeternum_import` scrive `world.aegeo` con i
vicini presi dal grafo del validatore, e il validatore confronta poi il file
importato con i file canonici (§3, render).

**Dipendenze.** Nessuna nuova. Le operazioni booleane (intersezioni, unioni,
differenze) usano Clipper2 (Boost Software License, già nel progetto). GEOS è
stato valutato e scartato: licenza LGPL-2.1, che con il collegamento statico
usato su Windows (llvm-mingw) obbliga a distribuire anche gli oggetti per il
ricollegamento; dipendenza C++ pesante; le funzioni che servirebbero
(intersezioni, unioni) Clipper2 le fa già. I controlli specifici (autointersezioni,
confini condivisi, adiacenze) sono algoritmi semplici, testati in
`tests/test_topology.cpp`.

**Indice spaziale.** Le coppie da confrontare vengono da un *sort-and-sweep*
sui riquadri delle province (ordinati per longitudine minima, lista attiva),
con copie dei riquadri a ±360° per le coppie a cavallo dell'antimeridiano. Sul
mondo: 2 934 province, ~11 000 coppie candidate invece di ~4,3 milioni. Le
distanze usano griglie uniformi di segmenti (`SegmentIndex`) e di vertici.

## 2. Comandi

```powershell
scripts\provinces.ps1 validate                                 # tutto il mondo (default: solo diagnosi)
scripts\provinces.ps1 validate --region europe                 # europe, africa, asia, north_america,
                                                               # central_america, south_america, oceania,
                                                               # islands, antarctica
scripts\provinces.ps1 validate --provinces firenze,siena       # incrementale: queste e le vicine
scripts\provinces.ps1 graph --out build\reports\provinces\adjacency.json
scripts\provinces.ps1 graph --check build\reports\provinces\adjacency.json   # salvato vs rigenerato
scripts\provinces.ps1 coverage-report                          # copertura per continente e paese
scripts\provinces.ps1 repair --set mondo --by github:<utente>  # simulazione
scripts\provinces.ps1 repair --set mondo --by github:<utente> --apply          # solo riparazioni sicure
scripts\provinces.ps1 validate                                 # verifica dopo la riparazione
scripts\provinces.ps1 restore --set mondo --from <backup>      # ripristino
```

**Codici di uscita**: `0` nessuna segnalazione, `3` solo segnalazioni non
bloccanti (avvisi, revisione), `1` errori bloccanti, `2` uso errato. `scripts/build`
e la CI accettano `0` e `3`.

**Rapporti** (in `build/reports/provinces/`, mai nei dati canonici):

| File | Contenuto |
|---|---|
| `validate.txt` | elenco testuale |
| `validate.md` | riepilogo, tabelle per categoria e per regione, una riga per segnalazione con codice, province, posizione, valore misurato, causa probabile, suggerimento |
| `validate.json` | stesso contenuto strutturato (`level`, `code`, `category`, `set`, `province`, `other`, `at`, `polygon`/`ring`/`vertex`, `value`, `unit`, `cause`, `suggestion`) |
| `diagnostics.geojson` | un punto per segnalazione localizzata: il gioco lo mostra nella modalità mappa **5 Diagnostica** |
| `adjacency.json` | grafo di adiacenza (`aeternum-adjacency/1`) |

La modalità incrementale (`--provinces`) scrive `validate-incremental.md`,
`validate-incremental.json` e `diagnostics-incremental.geojson` e non tocca i
rapporti dell'esecuzione completa. Controlla la struttura delle province
elencate, le sovrapposizioni, i confini e il grafo con le province vicine; non
controlla la copertura della terra né il confronto con `world.aegeo`, che
richiedono il mondo intero. Un id sconosciuto termina con codice 2.

Stessi dati, stesso risultato: le segnalazioni sono ordinate (set, provincia,
codice, posizione), il grafo per (a, b, tipo), i numeri arrotondati.

## 3. Categorie, livelli e tolleranze

Livelli: **errore** (bloccante), **avviso**, **revisione** (serve una persona),
**eccezione documentata** (`set.json` → `exceptions`: territorio
intenzionalmente escluso, sovrapposizione voluta).

| Categoria | Codici | Livello |
|---|---|---|
| geometria | `geometry.ring_too_short`, `ring_unclosed`, `degenerate_ring`, `self_intersection`, `hole_*`, `parts_overlap`, `antimeridian_crossing`, `duplicate_vertex`, `duplicate_segment`, `spike`, `orientation` | errore / avviso |
| coordinate | `geometry.non_finite`, `geometry.out_of_range`, `coordinates.projection_roundtrip` | errore |
| duplicati | `duplicate.geometry`, `overlap.duplicate` (sovrapposizione ≥ 95% della minore) | errore |
| sovrapposizioni | `overlap.area` (> 0,01 km²), `overlap.numeric` (0,0001–0,01 km²: arrotondamento) | errore / revisione |
| lacune | `gap.land`, `gap.sliver` (larghezza < 0,5 km), `gap.island` (isola intera), `gap.lake` (non conteggiata), `gap.unclassified` (nessuna provincia entro 25 km) | errore se `complete_land`, altrimenti avviso; revisione |
| confini | `border.not_coincident` (vertici a 100–500 m dal confine del vicino lungo un tratto comune), `border.near_vertex` (< 5 m) | avviso / revisione |
| multipart | `multipart.distant_fragment` (< 0,1% della provincia e a > 500 km dal resto), `multipart.parts_touch` | revisione / avviso |
| adiacenze | `adjacency.point_contact`, `adjacency.over_sea`, `adjacency.strait_candidate`, `links.*` | revisione / errore |
| grafo | `graph.unknown_id`, `graph.duplicate`, `graph.asymmetric`, `graph.mismatch` | errore |
| motore | `render.missing`, `render.area_mismatch` (> 0,5% e > 0,5 km²), `render.stale`, `render.unreadable` | errore / avviso |

Motivi delle tolleranze:

- **100 m, precisione della fonte.** Natural Earth 1:10m è generalizzato per la
  scala 1:10 000 000 (0,1 mm sulla carta = 1 km). Scarti fra confini vicini
  sotto i 100 m sono sotto la precisione della fonte: vengono contati in una riga
  di riepilogo, non elencati uno per uno.
- **0,01 km²** per sovrapposizioni e **0,05 km²** per lacune: residui del ritaglio
  a 1e-7° (≈1 cm) e delle coste di fonti diverse.
- **1 km** di confine condiviso per un'adiacenza terrestre; sotto è contatto puntuale.
- **10 km** per la prossimità senza contatto (isole vicine, stretti): relazione
  del grafo, mai confine terrestre.
- Nessun limite di dimensione: una provincia di 12 milioni di km² (Antartide) o
  di 0,01 km² è valida.

## 4. Lacune e copertura

Riferimento: terre di Natural Earth 1:10m (`ne_10m_land` + `ne_10m_minor_islands`);
il mare non è mai terra mancante. Ogni lacuna è misurata, localizzata, legata
alle province entro 25 km e classificata (§3). Le lacune nei laghi
(`ne_10m_lakes`) non contano. Il validatore **non crea** province per riempire
le lacune.

## 5. Grafo di adiacenza

| Tipo | Regola |
|---|---|
| `land_border` | almeno 1 km di bordo condiviso (vertici in comune), anche fra set diversi |
| `point_contact` | vertici in comune ma meno di 1 km: non è un collegamento terrestre |
| `proximity` | entro 10 km senza toccarsi: vicinanza geografica, non confine |
| `strait`, `naval` | collegamenti dichiarati in `set.json` |

Il grafo che il gioco usa (vicini in `world.aegeo`) è confrontato con quello
rigenerato dalle geometrie (`graph.mismatch`) e controllato per simmetria.

## 6. Riparazioni

Predefinito: **solo diagnosi**. `repair` senza `--apply` simula e scrive il
registro; con `--apply` applica **solo** le riparazioni sicure:

| Riparazione | Sicura perché |
|---|---|
| rimozione di vertici consecutivi identici | la forma non cambia |
| rimozione di punte di larghezza nulla (A-B-A) | area invariata |
| orientamento degli anelli (esterno antiorario, fori orari) | la forma non cambia |
| eliminazione di anelli senza area | area invariata |
| chiusura degli anelli | errore di serializzazione |

Per ogni provincia: copia della geometria originale (backup del file in
`data/world/provinces/<set>/backups/`), operazioni registrate, area prima e
dopo, impronta prima e dopo, nuovo controllo di integrità, lunghezza dei bordi
condivisi con ogni vicino invariata (≤ 1 m), registro JSON in
`build/reports/provinces/repair-<set>-<data>.json`, evento `repair` nella storia
della provincia. Se una condizione non è rispettata la riparazione è **respinta**
e resta una segnalazione per la revisione manuale. Autointersezioni,
sovrapposizioni e lacune **non** si riparano automaticamente.

**Province verificate (o in revisione)**: escluse, salvo `--include-verified
--reason "motivo"`; anche allora c'è il backup. Una riparazione che cambia
l'impronta canonica riporta la provincia a `needs_revision`; una che cambia solo la
rappresentazione (ordine dei vertici, duplicati) la lascia `verified`.

**Ripristino**: `aeternum_provinces restore --set <set> --from <backup>` (prima di
sostituire il file ne salva un'altra copia).

## 7. Procedura per ogni modifica alle province

1. Modifica (editor del gioco o QGIS) e registra (`record-edits` o salvataggio dell'editor).
2. `validate --provinces <id modificati>`: controllo rapido della provincia e delle vicine
   (nell'editor: tasto **V**).
3. `validate`: controllo completo; zero errori bloccanti prima di proporre la modifica.
4. `aeternum_import` e poi di nuovo `validate`: il confronto con `world.aegeo` deve essere pulito.
5. Nella pull request: rapporto `validate.md`, motivazione e fonti.

## 8. Nel gioco

- **5 Diagnostica**: colora le province per gravità della segnalazione peggiore
  letta da `build/reports/provinces/diagnostics.geojson` (rosso errore,
  arancione avviso, giallo revisione) e segna i punti delle segnalazioni; i dati
  non vengono modificati.
- Al caricamento il motore controlla `world.aegeo` (formato, riferimenti fra
  province e strati, coordinate finite): un file danneggiato blocca l'avvio con un
  messaggio; le segnalazioni geografiche non bloccano il gioco.

## 9. Limiti noti

- Il controllo dei confini non coincidenti guarda i tratti di confine comune:
  due province con bordi paralleli **senza** alcun vertice in comune risultano
  come lacuna sottile o sovrapposizione, non come `border.not_coincident`.
- La prossimità misura dai vertici della provincia più piccola: distanze
  approssimate a qualche decina di metri.
- Le zone marittime (Fase 2.4) hanno i loro controlli `sea.*` (docs/seas.md); quelli di questo documento riguardano le province terrestri.
- Tempi misurati su questo PC (Windows 11, build release): validazione
  completa del mondo (2 934 province) circa 130 s, di cui la maggior parte nelle
  operazioni booleane globali di copertura; `graph` pochi secondi; modalità
  incrementale 0,3 s di controlli (circa 2 s con il caricamento dei dati),
  quindi adatta all'editing (tasto **V**).
- Non si usa il parallelismo: i tempi sopra sono a thread singolo.
- La terra di riferimento contiene anche elementi minuscoli che non sono terre
  reali da assegnare (per esempio un'isola di 1 km² a 0°, 0° in Natural Earth):
  restano segnalati come `gap.island` e non vengono coperti di proposito.
