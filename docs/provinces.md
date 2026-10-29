# Province

Le province sono unità territoriali del gioco. Hanno **geometrie esplicite,
versionate e revisionate**: la generazione automatica produce solo bozze.
Proprietari, culture e popolazione stanno nelle campagne, mai nelle province.

## 1. Formato ufficiale

Ogni regione di lavoro è una cartella `data/world/provinces/<set>/`:

| File | Contenuto | Chi lo modifica |
|---|---|---|
| `set.json` | definizione della regione: estensione, copertura attesa, regioni, semi per le bozze, stretti dichiarati, eccezioni documentate | a mano |
| `provinces.geojson` | **le province ufficiali**: geometria + stato + provenienza + revisione | QGIS o qualsiasi editor GeoJSON, e i comandi `aeternum_provinces` |

### `provinces.geojson`

Un `FeatureCollection` GeoJSON (RFC 7946) con `"aeternum_schema": "aeternum-provinces/2"`,
`"set": "<id>"` e `"retired": [...]` (id dismessi, §1.2). Ogni feature è una
provincia. *Obbl.* = obbligatorio; un campo facoltativo mancante resta vuoto,
non viene mai riempito con un valore inventato.

| Proprietà | Obbl. | Contenuto |
|---|---|---|
| `id` | sì | `snake_case`, univoco in tutti i set, **stabile** (§1.2) |
| `name` | sì | nome principale visualizzato |
| `names` | no | varianti `{"la": "Mediolanum", "de": "Mailand"}`, chiavi BCP 47 (`it`, `la`, `grc`, `de-CH`); fonti come claim `names.<lingua>` |
| `kind` | sì | `land`; `sea` per le zone marittime (con l'oggetto `sea`, docs/seas.md); `lake` si può salvare ma non è ancora supportato |
| `predecessors` | no | id dismessi da cui deriva (divisione, fusione, sostituzione) |
| `region_id` | regione dichiarata in `set.json` (facoltativo) |
| `continent_id` | `africa`, `antarctica`, `asia`, `europe`, `oceania`, `north_america`, `south_america` |
| `boundary_status` | `draft`, `in_review`, `verified`, `needs_revision`, `rejected` (§3) |
| `generation_method` | `automatic`, `manual`, `manual_corrected` |
| `geometry_source` | sì | `generated_draft`, `gameplay_approximation` (prima `manual_drawing`, ancora letto), `modern_reference`, `historical_reconstruction`, `adopted_dataset` ([editor.md §5](editor.md)) |
| `source_refs` | no* | fonti **della geometria**: `[{source, citation, locator, accessed_at, dataset_version}]`, `source` = id nel registro `data/sources/registry.json`; `dataset_version` fissa la versione usata. *Senza fonti: avviso |
| `notes` | no | metodo, scelte manuali, incertezze |
| `area_km2` | no | area calcolata, scritta dagli strumenti e controllata dal validatore |
| `revision` | sì | `created_at`, `modified_at` (date della prima e dell'ultima voce della storia, `unknown` se la storia è vuota; scritte dagli strumenti), `geometry_hash` (ultima geometria registrata), `verified_geometry_hash` (geometria approvata), `history` |

Nei campi dello stato (`boundary_status`, `generation_method`,
`geometry_source`) sono obbligatori i valori elencati; nel gioco i metadati
stanno nel record della provincia e la geometria nello strato `provinces`,
collegati dall'indice `feature`.

La geometria è `Polygon` o `MultiPolygon` in WGS84, anelli chiusi, esterno
antiorario e buchi orari. Le province che attraversano l'antimeridiano vanno
divise in parti a ±180°. Gli strumenti riscrivono il file in forma canonica
(un anello per riga, 7 decimali, chiavi in ordine fisso), così un `git diff`
mostra esattamente cosa è cambiato.

Ogni voce di `history` registra `at` (data), `by` (`github:<utente>`,
`person:<nome>`, `assistant:<nome>`, `automation:<nome>`), `action`
(`generated`, `edit`, `review`, `migrated`, `rename`), `from`/`to` per le revisioni,
`note` (cosa e perché), `geometry_hash` dopo l'evento e, se noto, `tool`
(programma usato: `aeternum_provinces generate`, `qgis 3.40`). `rename` e
`migrated` non toccano la geometria e quindi non riaprono una revisione.

**Impronta della geometria.** `geometry_hash` è uno SHA-256 della geometria in
forma canonica: non cambia se si cambia solo il vertice iniziale di un anello,
l'orientamento, l'ordine delle parti o la precisione oltre 1e-7° (~1 cm).
Qualsiasi spostamento reale di un vertice lo cambia.

### 1.1 Esempi

Provincia valida (geometria abbreviata):

```json
{"type": "Feature",
 "properties": {
  "id": "milano", "name": "Milano", "names": {"la": "Mediolanum"}, "kind": "land",
  "region_id": "lombardia", "continent_id": "europe",
  "boundary_status": "draft", "generation_method": "manual", "geometry_source": "manual_drawing",
  "source_refs": [{"source": "natural_earth_5_1_2", "citation": "ne_10m_land", "dataset_version": "5.1.2"}],
  "notes": "Confine nord sul crinale; scelta di gioco, non storica.", "predecessors": [],
  "revision": {"created_at": "2026-10-20", "modified_at": "2026-10-20",
               "geometry_hash": "sha256:…", "verified_geometry_hash": "",
               "history": [{"at": "2026-10-20", "by": "github:utente", "action": "edit",
                            "note": "disegnata in QGIS", "geometry_hash": "sha256:…", "tool": "qgis 3.40"}]}},
 "geometry": {"type": "MultiPolygon", "coordinates": [[[[9.0, 45.3], [9.4, 45.3], [9.4, 45.6], [9.0, 45.3]]]]}}
```

Provincia **non valida**, con gli errori che produce:

```json
{"type": "Feature",
 "properties": {"id": "Milano", "name": "", "kind": "swamp", "names": {"Latin": "Mediolanum"},
                "boundary_status": "approved", "revision": {"history": []}},
 "geometry": {"type": "Polygon", "coordinates": [[[9.0, 45.3], [9.4, 45.3], [9.0, 45.3]]]}}
```

Errori: `schema.bad_id` (maiuscola), `schema.required` (nome vuoto,
`generation_method`, `geometry_source`, `created_at`, `modified_at`),
`schema.enum` (`swamp`, `approved`), `schema.bad_lang` (`Latin`),
`geometry.ring_too_short`, `revision.missing_hash`; avvisi:
`metadata.unknown` (nessuna storia), `schema.no_continent`, `seed.missing`, `sources.none`.

### 1.2 Identificativi stabili

Un `id` identifica **una porzione di territorio con un significato di gioco**,
non un nome né una posizione.

- Formato: minuscole ASCII, cifre e `_`, inizia con una lettera, al massimo 64
  caratteri (`val_demone`, `contado_di_nizza`). Univoco in **tutti** i set,
  compresi gli id dismessi.
- Si sceglie una volta, a mano o dal seme, di solito dal nome storico o
  geografico più riconoscibile; **non** si ricava mai da indice, ordine del
  file, coordinate o contatori dell'importazione. Il file può essere riordinato:
  ogni riferimento (campagne, provenienza, salvataggi) usa l'id.
- **Cambio di nome**: `rename` cambia `name`, l'id resta. Il vecchio nome
  resta nella storia; se ha valore storico va anche in `names`.
- **Modifica dei confini**: l'id resta (anche per spostamenti grandi); cambia
  `geometry_hash` e la revisione riparte (§3).
- **Nuovo dataset geografico**: l'id resta; si aggiorna `dataset_version`
  nelle fonti dopo aver ricontrollato la geometria.
- **Nuova provincia**: id nuovo, mai uno dismesso.
- **Divisione** (`sicilia` → `val_di_mazara`, `val_demone`, `val_di_noto`):
  si disegnano le nuove province, poi `retire --reason split --successors …`.
  Se una delle parti è la continuazione evidente dell'originale può tenere
  l'id originale e non si dismette nulla.
- **Fusione** (`a` + `b` → `a`): `retire b --reason merge --successors a`.
  Fusione in una provincia nuova: si disegna `c`, poi si dismettono `a` e `b`.
- **Sostituzione** (stesso territorio, significato diverso): `--reason replace`.
- **Dismissione** senza successori: `--reason retire`.

Un id dismesso diventa una voce di `"retired"` con `id`, ultimo `name`,
`at`, `by`, `reason`, `successors`, `note` e `last_geometry_hash`; ogni
successore lo elenca in `predecessors`. Non viene **mai** riusato: il validatore
segnala `id.reused` e il generatore di bozze rifiuta un seme con un id dismesso.
Solo una persona può dismettere una provincia `verified`.

### 1.3 Fonti e provenienza

Il modello tiene separati:

| Cosa | Dove |
|---|---|
| fonte della geometria | `source_refs` della provincia |
| fonti di nome, varianti e altri attributi | claim in `data/provenance/province_sets/<set>.json` (campo `name`, `names.la`, `region_id`…) |
| licenza e stato di verifica della fonte | solo nel registro `data/sources/registry.json` (letti ogni volta, mai copiati) |
| stato della provincia | `boundary_status` |
| note e incertezze | `notes` della provincia, `rationale` dei claim |

`aeternum_provinces show --set ID --province ID` unisce le tre cose: per ogni
fonte della geometria la licenza, la revisione e l'uso nel registro (e se la
versione fissata è superata); per ogni attributo se la provenienza è
`explicit`, `default` (solo la dichiarazione generale del file) o
`missing`; l'elenco delle incertezze. Una provincia è **storicamente
verificata** solo se è `historical_reconstruction`, `verified` da una
persona, e ogni sua fonte è approvata da una persona con licenza
`verified_compatible`. Una geometria generata o importata da un dataset
moderno non lo è mai, anche se `verified` per il gioco.

### 1.4 Versioni dello schema e migrazione

- La versione del file è `aeternum_schema`. Un campo facoltativo nuovo che i
  lettori vecchi possono ignorare non cambia versione; un campo obbligatorio
  nuovo o un significato diverso sì.
- Il lettore accetta la versione corrente e le precedenti documentate
  (`aeternum-provinces/1`: `kind` = `land`, date ricavate dalla storia).
- Gli strumenti **non riscrivono** un file in versione vecchia: chiedono di migrarlo.
  ```
  scripts/provinces.ps1 migrate --by github:<utente>
  ```
  copia prima il file in `provinces.geojson.aeternum-provinces-1.bak` (mai
  sovrascritta; ignorata da git, l'originale resta anche nella storia git),
  aggiunge un evento `migrated` a ogni provincia e lascia invariate geometrie,
  impronte e stati.
- Per una versione futura: aggiungere la costante della versione precedente,
  leggerla con valori espliciti per i campi nuovi, estendere `migrate` e un test
  con un file della versione precedente (vedi `tests/test_province_model.cpp`).

### `set.json`

```json
{
  "schema": "aeternum-province-set/2",
  "id": "italia_pilota", "name": "...", "purpose": "pilot", "description": "...",
  "coverage": "complete_land",
  "continent_id": "europe",
  "extent": [[5.4, 46.4], ...],
  "regions": [{ "id": "lombardia", "name": "Lombardia" }],
  "generation": { "method": "voronoi_land",
                  "seeds": [{ "id": "milano", "name": "Milano", "region_id": "lombardia",
                              "seed": [9.2031, 45.4719], "seed_source": "ne_10m_populated_places_simple: Milan" }] },
  "links": [{ "a": "val_demone", "b": "calabria_ultra", "type": "strait", "note": "Stretto di Messina" }],
  "exceptions": [{ "code": "coverage.gap", "province": "", "note": "motivo documentato" }]
}
```

- `coverage`: `complete_land` = ogni terra dentro l'estensione deve
  appartenere a una provincia (lacune = errori); `partial` = regione in
  espansione (lacune = avvisi).
- `links`: collegamenti attraverso il mare, dichiarati (`strait` o `naval`).
- `exceptions`: un problema noto e accettato con motivazione. Resta nel
  rapporto come `exception`, non blocca.

La provenienza dei dati del set (semi, nomi, geometrie) è in
`data/provenance/province_sets/<set>.json` (vedi
[data-sources-and-licensing.md](data-sources-and-licensing.md)).

## 2. Livelli separati

| Livello | Dove |
|---|---|
| Geografia fisica | Natural Earth, `data/geo/` |
| Confini moderni (solo riferimento) | Natural Earth, mai usati come confini di provincia |
| **Province di gioco** | `data/world/provinces/` |
| Possedimenti storici | `data/campaigns/` |
| Confini politici dinamici | calcolati dai proprietari durante la partita (fase futura) |

## 3. Stati del confine

| Stato | Significato |
|---|---|
| `draft` | provvisorio, non approvato |
| `in_review` | proposto per la revisione |
| `verified` | controllato e approvato **per il gioco** da una persona |
| `needs_revision` | da correggere (anche automaticamente dopo una modifica) |
| `rejected` | non accettato |

Transizioni ammesse (le stesse delle fonti, Fase 1):
`draft → in_review → verified | needs_revision | rejected`,
`needs_revision → in_review | draft`, `verified → needs_revision`, `rejected → draft`.

Regole aggiuntive per i confini:

- solo una persona (`github:` o `person:`) può portare a `verified`;
- **chi ha disegnato la geometria attuale non può verificarla**: serve un'altra persona;
- non si verifica una provincia con errori bloccanti nel validatore;
- una geometria `automatic` può essere verificata solo con una nota del
  revisore che spieghi il controllo fatto: superare i controlli tecnici non basta;
- se una geometria verificata (o in revisione) cambia, `record-edits` la riporta
  a `needs_revision`, e il validatore blocca ogni modifica non registrata;
- `verified` significa approvato per il gioco. Un confine è una ricostruzione
  storica solo se `geometry_source` è `historical_reconstruction` (o
  `adopted_dataset`), con fonti storiche in `source_refs` (obbligatorie).

## 4. Disegnare o correggere una provincia

Il modo principale è l'**editor nel gioco** ([editor.md](editor.md)): vertici,
parti, nuove province, riferimenti ISTAT sotto la mappa, salvataggio con copia
di sicurezza e la stessa registrazione descritta qui sotto. QGIS resta
un'alternativa per lavori grandi o per strumenti che l'editor non ha (nuovi
fori, editing topologico di molte province):

1. **Riferimenti.** Esporta gli strati di riferimento della regione:
   ```
   scripts/provinces.ps1 export-reference --set italia_pilota --out build/reference/italia_pilota
   ```
   Crea `land_10m.geojson` (coste e isole reali dentro l'estensione),
   `extent.geojson` e `seeds.geojson`.
2. **Apri in QGIS** questi tre strati e `data/world/provinces/italia_pilota/provinces.geojson`.
   Attiva lo *snapping* sui vertici e sui segmenti di `provinces` e `land_10m`
   (tolleranza 10 px), così i confini condivisi coincidono e le coste seguono i dati.
3. **Modifica** con lo strumento vertici:
   - spostare vertici; aggiungerli (doppio clic su un segmento) o toglierli;
   - una nuova isola della stessa provincia: *Aggiungi parte* (MultiPolygon);
   - un'enclave: *Aggiungi anello* (buco);
   - una provincia nuova: *Aggiungi elemento*, poi compila `id` e `name`
     (gli altri campi si completano con il passo 5);
   - lascia invariato `id`: è l'identità della provincia.
   Quando sposti un confine condiviso, sposta anche il vicino (con lo snapping
   QGIS può modificarli insieme: *topological editing*).
4. **Salva** il layer (GeoJSON).
5. **Registra la modifica**, con autore e motivo:
   ```
   scripts/provinces.ps1 record-edits --set italia_pilota --by github:<utente> --note "Elba assegnata a Piombino: era nella cella di Bastia"
   ```
   Il comando trova le geometrie cambiate (impronta diversa), le segna
   `manual_corrected` se erano automatiche, riporta a `needs_revision` quelle
   verificate o in revisione, aggiorna area e storia, riscrive il file in forma
   canonica ed **elenca le province vicine da ricontrollare**.
6. **Valida**:
   ```
   scripts/provinces.ps1 validate --set italia_pilota --report build/reports/provinces/italia_pilota.txt
   ```
7. **Aggiorna `geometry_source`, `source_refs` e `notes`** se la geometria ora
   rappresenta una scelta manuale o una ricostruzione storica (con fonti), e la
   provenienza in `data/provenance/province_sets/`.
8. **Chiedi la revisione**: `review --to in_review`, poi una pull request con
   il modello per dati storici. Chi rivede, se tutto è corretto:
   ```
   scripts/provinces.ps1 review --set italia_pilota --province siena --to verified --by github:<revisore> --note "confronto con la costa e con i vicini"
   ```

Senza QGIS: `extract` scrive una provincia in un file GeoJSON da modificare
con qualsiasi editor; `replace` la rimette nel set (poi `record-edits`).

## 5. Bozze automatiche

```
scripts/provinces.ps1 generate --set italia_pilota [--dry-run] [--note "..."]
```

- Metodo `voronoi_land`: le terre 1:10m dentro l'estensione si dividono tra i
  semi della stessa massa di terra (celle di Voronoi, longitudine scalata per il
  coseno della latitudine centrale); un seme in acqua va alla terra più vicina;
  le isole senza seme vanno al seme più vicino. Non attraversa mai uno stretto.
- Rigenera **solo** le province `automatic` in stato `draft`. Le altre
  (manuali, corrette, in revisione, verificate, respinte) sono conservate e la
  loro area è esclusa dalle bozze; i loro semi continuano a competere, così i
  vicini non si espandono di nascosto. Le bozze nuove sono `draft`, `automatic`,
  `generated_draft`, con Natural Earth come riferimento della costa.
- Non usa i confini moderni dei Paesi.
- Scrive un rapporto in `build/reports/provinces/<set>-generate-<data>.txt` con
  parametri, numero di geometrie create, aggiornate, invariate, conservate,
  bozze senza seme, e tutti i controlli del validatore sul risultato
  (geometrie non valide, sovrapposizioni, lacune, duplicati, adiacenze, isole, stretti).
- `--dry-run` produce solo il rapporto.

Le bozze sono uno strumento per partire, **non una ricostruzione storica**.

## 6. Validatore

```
scripts/provinces.ps1 validate                       # tutte le regioni
scripts/provinces.ps1 validate --set italia_pilota   # una regione
scripts/provinces.ps1 validate --report FILE --json FILE --github
scripts/provinces.ps1 adjacency --set italia_pilota  # tabella delle adiacenze
scripts/provinces.ps1 check-verified                 # solo protezione delle geometrie (veloce, senza dati geografici)
scripts/provinces.ps1 diff --old vecchio.geojson --new nuovo.geojson
```

Codici di uscita: 0 nessun errore, 1 errori, 2 uso errato. Livelli:
`error` (bloccante), `warning`, `review` (serve un giudizio umano),
`exception` (eccezione documentata in `set.json`). Ogni messaggio indica set,
provincia e, se possibile, parte, anello, vertice e coordinate.

| Gruppo | Controlli |
|---|---|
| Schema | sintassi, versione, campi obbligatori, valori ammessi, id validi e unici (anche tra set), regioni e continenti esistenti, coerenza metodo/fonte geometria, estensioni non sovrapposte, semi dentro l'estensione |
| Integrità | Polygon/MultiPolygon, geometria vuota, anelli < 4 posizioni, anelli non chiusi, coordinate non finite o fuori intervallo, vertici duplicati, anelli degeneri, orientamento, **autointersezioni** (con indici dei lati e punto), buchi fuori dall'esterno, buchi che toccano l'esterno o si sovrappongono, parti di un multipoligono sovrapposte, lati che attraversano l'antimeridiano, area memorizzata diversa da quella reale |
| Relazioni | sovrapposizioni tra province, lacune, isole non assegnate, parti fuori dall'estensione, province sul mare, confini che passano solo sul mare |
| Adiacenze | contatti puntuali, stretti candidati non dichiarati, stretti dichiarati troppo larghi o già confinanti via terra |
| Revisione | impronta mancante, **modifica non registrata**, **geometria verificata modificata**, storia incoerente, transizioni non ammesse, verifica non umana o senza revisione, geometria automatica verificata senza nota |
| Fonti | riferimenti inesistenti nel registro, fonti escluse o incompatibili, licenze non verificate in geometrie verificate, ricostruzioni storiche senza fonte storica, `modern_reference` senza fonte moderna, `modern_reference` approvata (revisione), geometrie manuali senza note |

Il validatore **non ripara mai** i file. L'importatore ripara solo una copia per
il disegno e registra la riparazione nel suo rapporto.

### Tolleranze

| Tolleranza | Valore | Perché |
|---|---|---|
| Sovrapposizione ignorata | 0,01 km² | rumore numerico tra confini condivisi |
| Lacuna ignorata | 0,05 km² | schegge del ritaglio |
| Fuori estensione ammesso | 0,05 km² | idem |
| Provincia sul mare | avviso oltre 1% e 1 km², errore oltre 25% | le coste disegnate a mano non coincidono al metro con la costa 1:10m |
| Confine condiviso minimo | 1 km | sotto è un contatto puntuale, non un confine |
| Distanza di contatto | 50 m | due confini più vicini si toccano |
| Stretto candidato | fino a 30 km di mare | oltre, solo collegamento navale dichiarato |
| Area memorizzata | 0,5% | ricalcolo |
| Precisione delle coordinate | 1e-7° | motore di ritaglio (Clipper2) |

Le aree delle schegge prodotte dalle operazioni booleane si misurano in un piano
locale in km: la formula sferica a trapezi, esatta per le province, lascia un
residuo fino a ~1 km² sulle schegge lunghe e degeneri (andata e ritorno sulla
stessa linea), che produrrebbe falsi positivi.

## 7. Adiacenze

| Tipo | Regola |
|---|---|
| `land_border` | confine condiviso di almeno 1 km (campioni ogni ~200 m entro 50 m dall'altro confine) su terra |
| `point_contact` | contatto in un punto o per meno di 1 km: non è confine (segnalato per revisione) |
| `sea_contact` | i confini si toccano solo sul mare: **errore** |
| `strait` | stretto **dichiarato** in `set.json`, distanza ≤ 30 km di mare |
| `naval` | collegamento navale dichiarato (base per le future zone marittime) |
| `strait_candidate` | separate da ≤ 30 km di mare, non dichiarate: serve una decisione |
| nessuna | tutto il resto, incluse province vicine separate da terra |

Una distanza piccola tra centroidi non crea mai un'adiacenza. Nel gioco solo
`land_border` diventa vicinanza terrestre.

## 8. Copertura

Il validatore riassume, per regione: terra dentro l'estensione, area coperta,
lacune, area e numero di province per stato, area automatica e manuale,
province con errori. Una regione è *completamente verificata* solo se tutte le
province sono `verified`, non ci sono errori e (per `complete_land`) non ci sono lacune.

## 9. Nel gioco

Il gioco legge le province dal file `.aegeo` prodotto da `aeternum_import`,
che usa le geometrie ufficiali (nessuna forma inventata all'importazione).
La modalità mappa **4 Revisione** colora le province per stato del confine,
con le bozze automatiche più chiare di quelle toccate da una persona; la
selezione mostra stato, metodo e fonte della geometria.

## 10. Regione pilota attuale

Aggiornamento successivo (Fase 2.2, mondo): le 46 province sono unioni di
unità amministrative moderne assegnate a mano (`generation.method:
"admin_units"`), `modern_reference`, `draft`; il resto del mondo è nel set
`mondo` ([world.md](world.md)).

Aggiornamento del 23/10/2026 (Fase 2.2): **Aosta** usa il confine ISTAT 2026
della Valle d'Aosta come `modern_reference` (non verificato storicamente) e le
bozze vicine sono state rigenerate; le altre 45 province sono ancora bozze
automatiche. Analisi e dettagli in [editor.md §7](editor.md).

Stato precedente:

`italia_pilota`, 46 province, `complete_land`, migrata il 23/10/2026 dal
vecchio formato a semi: le geometrie sono state rigenerate con lo stesso
algoritmo e gli stessi semi (identiche: 3.404 vertici, 3.216 triangoli, come
prima). Tutte sono `draft` / `automatic` / `generated_draft`: **nessun confine è
storicamente verificato né approvato**. Il validatore riporta 0 errori e 2
problemi per revisione umana (stretti candidati Corsica–Siena e Roma–Napoli,
dovuti a isole assegnate dal Voronoi: l'Elba e l'arcipelago toscano finiscono
alla Corsica, le Pontine sono divise tra Roma e Napoli).

## 11. Stato dell'implementazione

Fatto (Fase 2.2): editor nel gioco ([editor.md](editor.md)), riferimenti ISTAT
importati da shapefile UTM, `modern_reference` / `gameplay_approximation`,
copie di sicurezza con `backups` / `restore`, `compare-reference`.

Fatto (Fase 2.1): formato `aeternum-provinces/2` con varianti dei nomi, tipo, metadati
tecnici, ciclo di vita degli id (`rename`, `retire`, `predecessors`,
`retired`), fonti con versione, vista della provenienza (`show`),
migrazione con copia di sicurezza, controlli e test
(`tests/test_province_model.cpp`, `tests/test_province_system.cpp`):

```
ctest --preset release -R "Province"        # modello, formato, validatore, pilota
ctest --preset release                      # tutto
```

Da fare: zone `sea`/`lake` disegnate e validate, validatore topologico avanzato e grafo di adiacenza (Fase 2.3), confini
storici con fonti, varianti dei nomi per il pilota (nessuna è stata inserita:
servono fonti).

## 12. Limiti

- L'editor nel motore ha controlli minimi; la topologia resta al validatore (§6) e alla Fase 2.3.
- I confini interni delle bozze sono Voronoi, non storici.
- La tabella delle adiacenze usa un campionamento: lunghezze approssimate a ~0,2 km.
- I collegamenti `strait`/`naval` fra province terrestri (attraversamenti) sono distinti dagli stretti marittimi del set `mari` (docs/seas.md), che collegano zone di mare.
- Il controllo delle autointersezioni è quadratico per anello (adeguato fino a
  qualche migliaio di vertici per anello).
