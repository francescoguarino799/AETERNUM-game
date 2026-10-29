# Zone marittime, stretti e collegamenti terra-mare

Le zone marittime sono **aree di navigazione**: nodi di una rete che le
meccaniche future (movimento navale, commercio, porti) useranno. Non sono
territori politici e non hanno proprietario.

Il sistema distingue quattro cose, che non vanno confuse:

| Elemento | Dove sta | Che cos'è |
|---|---|---|
| Province terrestri | `data/world/provinces/mondo`, `italia_pilota` | territorio controllabile |
| Zone marittime | `data/world/provinces/mari` (`kind: "sea"`) | aree di navigazione, nodi della rete |
| Elementi geografici | Natural Earth (`data/geo/raw`) | coste, isole, laghi, poligoni marini |
| Collegamenti | `data/world/provinces/mari/navigation.json` | passaggi tra zone, coste tra terra e mare |

Una **costa non è un porto**: i porti, gli imbarchi e gli sbarchi sono una
fase successiva. Nessun collegamento di questa fase è una regola di movimento.

## 1. Fonti

| Dato | Fonte | Licenza | Uso |
|---|---|---|---|
| Acqua e coste | Natural Earth 5.1.2, `ne_10m_land` + `ne_10m_minor_islands` | pubblico dominio | l'acqua è il mondo meno la terra |
| Mari, golfi, stretti | Natural Earth 5.1.2, `ne_10m_geography_marine_polys` (306 poligoni, nome e categoria) | pubblico dominio | divisione dell'acqua in zone |

Già nel progetto e verificati per hash (`data/geo/sources.json`); nessuna
dipendenza nuova. Sistema di coordinate WGS84 lon/lat (EPSG:4326). Precisione:
scala 1:10 000 000, coste generalizzate (centinaia di metri). Le delimitazioni
fra mari di Natural Earth sono **cartografiche e convenzionali**, come quelle di
ogni fonte: non sono limiti ufficiali. Non si usano acque territoriali né zone
economiche esclusive (sono confini giuridici moderni, non aree di navigazione).
Non usate in questa fase: *IHO S-23 Limits of Oceans and Seas* tramite Marine
Regions (licenza non verificata in questa fase: da valutare e registrare prima
di qualsiasi uso), batimetria (non necessaria per zone di questa scala).

## 2. Modello dati

Le zone sono province del modello esistente (stesso formato, stessi id stabili,
storia, stati di revisione, validatore, editor) con `kind: "sea"` e attributi:

```json
"sea": {"category": "ocean | sea | gulf | strait | inland_sea",
        "features": ["Tyrrhenian Sea"], "isolated": false}
```

- `region_id`: il bacino (Atlantico, Mediterraneo e Mar Nero, Indiano,
  Pacifico, Artico, Australe, mari interni).
- `isolated`: dichiarata non collegata all'oceano (il Mar Caspio) con il motivo;
  il validatore la riporta come eccezione documentata, non come errore.
- Gli stretti sono in `set.json` → `straits`: id, nome, posizione, origine della
  posizione (`ne:<poligono Natural Earth>` o `manual`), le due zone collegate,
  `crossing` (riservato: sempre `open`, nessuna condizione è attiva), stato di
  revisione, nota.
- `navigation.json` (`aeternum-navigation/1`): zone, collegamenti (tipo,
  lunghezza del passaggio, punto sul passaggio, stretto), coste di ogni provincia
  terrestre (zone, km di costa, parti insulari), stretti (in acqua, larghezza
  misurata, province sulle rive, distanza dal passaggio), contatti puntuali.
- Nel gioco (`world.aegeo` formato 5): strato `sea_zones`, `SeaZoneRecord`
  (collegamenti, province costiere), `StraitRecord`, e per ogni provincia
  terrestre le zone della sua costa.

## 3. Generazione

`aeternum_provinces generate --set mari` (`generation.method: "sea_zones"`):

1. **Acqua**: il mondo meno la terra 1:10m (la terra ha un solo foro, il Caspio).
2. **Poligoni marini**: l'acqua di ogni poligono Natural Earth, dal più piccolo al
   più grande (un golfo dentro un mare tiene la sua acqua).
3. **Zone**: `set.json` → `generation.zones` dice quali poligoni formano ogni
   zona. Le zone che nominano lo stesso poligono (gli oceani, il Mediterraneo
   aperto, il Mar Nero, il Mar Rosso, i Caraibi…) se lo dividono con celle di
   Voronoi dei loro semi: **convenzione di gioco**, documentata, non un limite
   ufficiale (oceani di qualche milione di km², non una griglia).
4. **Resto**: l'acqua dei poligoni non elencati e quella fuori da ogni poligono
   va alla zona con cui condivide il bordo più lungo (o, se tocca una zona senza
   bordo comune, alla più vicina entro 100 m).
5. **Pulizia**: schegge e punte larghe meno di un metro lasciate dal ritaglio
   delle coste (una piccola apertura solo dove resta un incrocio); l'area di una
   zona non cambia più di 10 parti per milione (controllato). Pezzi minuscoli
   (meno di 100 km²) che risultano dentro un'altra zona vengono tolti e contati.

Le operazioni sull'intero pianeta sono fatte a tasselli di 30° (`clip_difference_tiled`):
una sola operazione booleana su migliaia di poligoni con fori annidati si è
dimostrata inaffidabile. Gli id vengono da `set.json`, mai dalla geometria:
rigenerare tiene gli id; due esecuzioni producono lo stesso file (stesso hash).
Si rigenerano solo le zone `automatic` in `draft`; le zone corrette a mano o in
revisione restano e la loro acqua è tolta alle altre. Una zona tolta da
`set.json` viene ritirata (l'id non si riusa).

**Cosa rigenera e cosa conserva**

| Comando | Effetto |
|---|---|
| `generate --set mari [--dry-run]` | rigenera le zone automatiche in bozza; conserva quelle modificate o in revisione |
| `navigation` | ricostruisce rete, coste e stretti; scrive solo `build/reports/provinces/navigation.json` |
| `navigation --write` | aggiorna `data/world/provinces/mari/navigation.json` (dati del gioco) |
| `navigation --verify` | confronta il file salvato con quello che danno le geometrie |
| `navigation --route A,B` | percorso più breve fra due zone |
| `validate` | tutto, terra e mare; non modifica nulla |
| `aeternum_import` | porta zone, rete e stretti nel gioco (da `navigation.json`) |

## 4. Rete di navigazione

Due zone sono collegate dove i loro bordi coincidono **sull'acqua** per almeno
1 km: le zone sono acqua, quindi un bordo comune è un passaggio reale. Due zone
che si toccano in un punto (o per meno di 1 km) non sono collegate e il contatto
è riportato. La terra fra due mari non crea alcun collegamento.

| Tipo | Regola |
|---|---|
| `open_sea` | passaggio di almeno 50 km |
| `narrow` | passaggio sotto i 50 km senza stretto dichiarato |
| `strait` | uno stretto dichiarato dista meno di 150 km dal passaggio fra le sue due zone |

La rete si interroga con `NavigationGraph::neighbours`, `route` (Dijkstra sulle
distanze zona → passaggio → zona) e `components`.

## 5. Stretti

25 stretti, tra cui Gibilterra, Bosforo, Dardanelli, Passo di Calais (Manica),
Øresund e Grande Belt (accessi al Baltico), Hormuz, Bab el-Mandeb, Malacca e
Singapore, Formosa, Bering, Messina, Otranto, Kerch, Bonifacio, Corea, Tsugaru,
La Pérouse, Luzon, Sonda, Torres, Magellano, Yucatán, Mona e Passo Sopravento.
Per ognuno il validatore controlla che il punto sia in acqua, che le due zone
abbiano un passaggio comune e quanto il punto dista dal passaggio; misura la
larghezza come corda più corta per il punto, da costa a costa, su Natural Earth
1:10m (18 direzioni): **misura approssimata**, non una larghezza ufficiale.
Le posizioni `manual` sono inserite a mano e controllate solo automaticamente;
le altre sono il punto più lontano dalla costa dentro il poligono Natural Earth.

## 6. Terra e mare

Una provincia terrestre è **costiera** su una zona dove la parte del suo bordo
che non confina con nessun'altra provincia terrestre corre lungo la costa della
zona (entro 1 km: le coste delle unità amministrative e quelle di Natural Earth
differiscono di qualche centinaio di metri) per almeno 1 km (o per un quarto del
perimetro di un'isola piccola). Non si usa mai la distanza del centroide.
Le parti di provincia senza alcun confine terrestre che toccano il mare sono
contate come isole. Le isole vicine non vengono unite e non nasce alcun confine
terrestre attraverso l'acqua.

## 7. Controlli (codici `sea.*`)

| Codice | Livello | Che cosa |
|---|---|---|
| `sea.overlap` / `sea.overlap_numeric` | errore / revisione | zone sovrapposte (oltre 0,01 km² e 5 m di larghezza) o arrotondamento |
| `sea.on_land` | errore | parte di una zona sulla terra (isola inglobata) |
| `sea.gap` | avviso | acqua senza zona |
| `sea.isolated`, `sea.unreachable` | errore (eccezione se dichiarata) | zona senza passaggi, gruppo separato dall'oceano |
| `sea.point_contact` | revisione | zone che si toccano senza passaggio |
| `sea.passage_on_land` | errore | punto di un passaggio sulla terra |
| `sea.strait_*` | errore / avviso / revisione | stretto sulla terra, non collegato, lontano dal passaggio, senza rive, zona o id sconosciuti |
| `sea.unknown_zone`, `sea.duplicate_link` | errore | collegamento verso una zona inesistente, doppio |
| `sea.graph_mismatch`, `sea.coast_mismatch` | errore | `navigation.json` diverso da ciò che danno le geometrie |
| `sea.missing_info`, `sea.on_land` (attributi) | errore | zona senza attributi, attributi su una zona non marina |

Gli errori geometrici delle zone (anelli, autointersezioni, fori) sono gli
stessi delle province terrestri (`geometry.*`) e riportano il set `mari`; nei
rapporti le zone hanno la regione `mari` (`validate --region mari`). Nessuna
anomalia viene corretta automaticamente; le riparazioni seguono le regole di
`docs/topology.md`.

## 8. Nel gioco

- Tutte le modalità: le zone sono nell'acqua (stile oceano, tonalità appena
  diverse) con confini tenui; si selezionano con un clic sul mare.
- **6 Mari**: zone per bacino, rete (passaggi in mare aperto, stretti, stretti
  dichiarati in oro), nomi delle zone secondo lo zoom, province costiere in
  pergamena più scura, legenda.
- **K**: stretti in ogni modalità (con il nome da vicino).
- Zona selezionata: i suoi collegamenti evidenziati; pannello con tipo, bacino,
  superficie, collegamenti, stretti, province costiere e la dicitura "nessun
  proprietario". Provincia selezionata: zone della sua costa (o "provincia
  interna"), porto non definito, e nella modalità 6 i collegamenti alle sue zone.

## 9. Numeri e limiti (26 ottobre 2026)

- 144 zone, 7 bacini; acqua 363 330 012 km², tutta assegnata (lacune 0).
- 287 collegamenti (251 in mare aperto, 12 passaggi stretti, 24 attraverso stretti dichiarati), 2
  gruppi: l'oceano mondiale e il Caspio (isolato per geografia).
- 1 157 province costiere su 2 934 (281 su più zone, 602 con parti insulari).
- Generazione 15–22 s; rete 3–4 s; `navigation` con copertura circa 20 s.
- **Limiti**: delimitazioni convenzionali (Natural Earth e semi scelti a mano,
  da rivedere); i passaggi molto stretti dipendono da come la costa 1:10m li
  disegna (la Primera Angostura di Magellano è chiusa a questa scala); le
  larghezze degli stretti sono approssimate; le linee della rete nella modalità 6
  sono uno schema (centro della zona → passaggio → centro), non rotte; le zone
  non sono state riviste da una persona; nessuna zona per laghi o fiumi.
