# P1 — Controllo visivo

## 1. Come sono state fatte le schermate

`artifacts/phase-p1-map-legibility/scripts/p1_views.txt`, lanciato da `runp1.sh`, finestra nascosta, ogni esecuzione con
una cartella dei salvataggi nuova (mai quelli del giocatore).

**La partita.**
- Impero ottomano. L'esercito 62 è diviso con l'azione «Dividi» del pannello e mandato con gli ordini normali contro le
  capitali di Karaman (Larende) e di Scanderbeg (Tirana), le due guerre che l'Impero ha all'inizio.
- Dopo 100 giorni: Larende assediata al 7 %, Tirana al 47 %, Zurigo (dagli Svizzeri) allo 0 %.
- 18 viste.

**Tre serie a ogni dimensione.**

| Serie | Binario | Cartella |
|---|---|---|
| prima | Release **prima di P1** (copia conservata) | `screens/before/` |
| dopo | Release finale | `screens/after/` |
| legacy | Release finale con `army layout off`: il disegno di prima nello stesso binario, con le misure | `screens/legacy/` |

**Dimensioni.** 1280×720 al 150 %, 1366×768 al 120 %, 1920×1080 al 100 %, 2560×1440 al 150 %. In tutto 72 schermate per
serie; ogni esecuzione con exit 0 e 0 errori dello script. **Il 125 % non è stato provato**: la scala non ha quel passo;
1366×768 usa il 120 %.

## 2. Viste

| Vista | Camera (lon, lat, px per grado chiesti) | Fascia |
|---|---|---|
| s01 Zurigo | 8,55, 47,37, 4 | mondiale |
| s02 Zurigo | 8,55, 47,37, 8 | continentale |
| s03 Zurigo | 8,55, 47,37, 30 | regionale |
| s04 Zurigo | 8,55, 47,37, 90 | ravvicinata |
| s05 Zurigo | 8,55, 47,37, 160 | ravvicinata |
| s06 tre assedi | 26,5, 39,5, 45 | ravvicinata (soglia) |
| s07 Larende | 33,2, 37,2, 110 | ravvicinata, nome lungo («Beilicato di Karaman», «Larende (Karaman) e Konya») |
| s08 Tirana | 19,8, 41,3, 110 | ravvicinata, due nomi vicini («Principato dei Castriota», «dei Dukagjini») |
| a01 Europa | 15, 48, 4 | mondiale |
| a02 Europa | 15, 48, 7 | continentale (figure e stendardi insieme) |
| a03 Europa centrale | 10, 49, 30 | regionale, alta densità |
| a04 Italia | 12,5, 42,5, 36 | regionale |
| a05 Balcani | 21, 43, 36 | regionale, Stati diversi |
| a06 selezionato | 30, 39, 36 | l'esercito 62 selezionato fra gli altri |
| a07 | 10, 49, 55 | ravvicinata |
| a08 | 10, 49, 90 | ravvicinata |
| a09 gruppo | 15, 48, 7 | clic su un gruppo (`army click-group`), il pannello con l'elenco |
| a10 gruppo | come a09 | un altro esercito del gruppo scelto dall'elenco (`army pick 1`) |

Il valore px per grado del report (`army layout`) è quello effettivo. Ai bordi lo zoom minimo dipende dalla finestra: a
2560×1440 la vista chiesta a 4 diventa 8.

## 3. Numeri per vista

Tutte le viste, a tutte le dimensioni:
- `artifacts/phase-p1-map-legibility/logs/layout_summary.md`, da `summarize_layout.js`;
- per ogni vista: eserciti in vista, disegni, gruppi, stendardi compatti, nomi toccati prima → dopo, scene e segni,
  hash.

Sintesi a 1920×1080 (nomi degli Stati toccati da un esercito; nomi toccati da città o segni di assedio):

| Vista | Eserciti in vista | Nomi di Stato: prima → dopo | Assedi: scene / segni | Nomi da città e segni: prima → dopo |
|---|---:|---|---|---|
| a02 continentale | 85 | 79 → 24 | 0 / 0 | 2 → 2 |
| a03 Europa centrale | 38 | 27 → 4 | 0 / 0 | 2 → 2 |
| a04 Italia | 35 | 21 → 4 | 0 / 0 | 2 → 2 |
| a05 Balcani | 38 | 22 → 4 | 0 / 0 | 2 → 2 |
| a06 selezionato | 30 | 13 → 1 | 0 / 0 | 2 → 1 |
| s04 Zurigo 90 | 14 | 6 → 2 | 1 / 1 | 1 → 1 |
| s05 Zurigo 160 | 6 | 2 → 0 | 0 / 1 | 1 → 0 |
| s07 Larende 110 | 5 | 2 → 1 | 0 / 1 | 1 → 0 |
| s08 Tirana 110 | 6 | 3 → 1 | 0 / 1 | 1 → 0 |

«Prima» è la serie legacy: stesso binario, stessa partita, `army layout off`.

## 4. Immagini esaminate

Guardate una per una da me (Claude), non da una persona.

| Immagine | Esito |
|---|---|
| `before/1920x1080_100_s05_zurich_closest` | la città copre «Contea di Württemberg» (C01b riprodotto) |
| `before/1920x1080_100_a03_central_europe` | figure e targhette sopra «Regno di Danimarca», «Ducati di Pomerania», la «M» di «Impero ottomano» (C04 riprodotto) |
| `legacy/1920x1080_100_s08_tirana_near` | la città copre «Principato dei Castriota» e «Principato dei Dukagjini» |
| `after/1920x1080_100_s08_tirana_near` | il segno compatto accanto ai nomi, che si leggono; gli eserciti davanti a Tirana visibili |
| `legacy/` e `after/1920x1080_100_s07_larende_near` | prima la città su «Beilicato di Karaman»; dopo segno compatto e nome libero |
| `after/1920x1080_100_s04_zurich_near` | la città cede al segno; **il segno tocca ancora la «TT» di «Württemberg»**: il cantone è troppo piccolo per spostarlo dentro (residuo) |
| `after/1920x1080_100_s06_two_sieges` e `after/2560x1440_150_s06_two_sieges` | Tirana in 3D ridotta, nessun nome coperto; Larende col segno accanto al nome |
| `after/1920x1080_100_a02_europe_continental` | densità ancora alta in Europa: figure ridotte, alcune come stendardi; restano 24 sovrapposizioni con nomi, che si leggono perché disegnati sopra |
| `after/1920x1080_100_a04_italy` contro `before` | gli eserciti sui nomi spostati o ridotti (per esempio il Sultanato mamelucco: l'esercito non sta più sulla bandiera) |
| `after/1280x720_150_a05_balkans` | Balcani leggibili, segni degli assedi accanto ai nomi |
| `after/1920x1080_100_a10_group_pick` | pannello «Insieme sulla mappa: 2 eserciti» con «Seleziona»; selezionato l'esercito 81 dopo il 19 |

## 5. Stabilità

| Prova | Esito |
|---|---|
| Stessa vista due volte, a 500 ms (a02, a03) | stesso hash a tutte le dimensioni |
| Zoom 20 → 24 → 28 → 24 → 20 | si ritrovano gli stessi hash a 24 e a 20: la disposizione dipende dallo zoom, non dalla storia |

## 6. Limiti

- Un solo stato di partita (100 giorni, tre assedi). Non c'è una situazione con centinaia di assedi.
- Il controllo «il testo è davvero visibile» è fatto sulle scatole dei nomi disegnati e guardando le immagini, non con un
  confronto di pixel.
