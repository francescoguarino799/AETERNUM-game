# Miniature 3D degli eserciti

Gli eserciti sulla mappa sono piccole formazioni di figure tridimensionali:
alfiere con la bandiera dello Stato, fanti e cavalieri secondo i reggimenti
veri dell'esercito. La mappa resta quella di prima, con la sua camera
ortografica. Le figure sono disegnate sopra, in un passaggio 3D con buffer di
profondità.

| Parte | File |
|---|---|
| Modelli, glTF, manifesto, formazioni (senza OpenGL, con test) | `src/game/miniatures.{hpp,cpp}`, `tests/test_miniatures.cpp` (6 test) |
| Generatore dei modelli | `src/game/models_main.cpp` → `aeternum_models` |
| Disegno (istanze, luce, bandiere) | `src/render/miniature_renderer.{hpp,cpp}` |
| Gioco (formazioni sulla mappa, galleria F8) | `src/app/miniature_ui.cpp` |
| Modelli e manifesto | `assets/armies/models/` (anche lo scenario degli assedi: `fortress`, `fortress_breached`, `tent`, `trebuchet`, `siege_tower`, e la sezione `war_scenes`) |
| Battaglie e assedi sulla mappa | `src/game/war_scene.{hpp,cpp}`, `src/app/war_ui.cpp`, `tests/test_battles_sieges.cpp` ([military.md](military.md)) |
| Lettore glTF | `third_party/cgltf/cgltf.h` (cgltf 1.15, MIT) |

## Perché modelli generati dal codice

Prima di scrivere il codice ho cercato modelli realistici di soldati del
Quattrocento con licenza verificabile.

- **CC0 scaricabili**: sono stilizzati low-poly, l'aspetto da evitare. Per
  esempio Quaternius *LowPoly Animated Knight* (FBX/OBJ/Blend), KayKit, un
  cavaliere `.blend` di OpenGameArt.
- **Realistici**: sono a pagamento o con licenze «editoriali» (TurboSquid,
  CGTrader, RenderHub, Fab), quindi non utilizzabili.
- **Sketchfab**: ha modelli realistici CC BY, ma il download richiede un account
  con accesso; da qui non sono scaricabili.

Nessun URL o licenza è stato presunto e nessun modello è stato scaricato.

Per questo i quattro modelli sono geometria procedurale del progetto, scritta
come veri file GLB dal programma `aeternum_models`. Non hanno licenze di terzi:
fanno parte del codice di AETERNUM (`ASSETS_LICENSES.md`). La pipeline è la
stessa che userebbe un modello esterno: il gioco li legge con cgltf dal
manifesto, come qualsiasi glTF.

## I modelli

Sono in metri, in piedi su y = 0, rivolti verso +z.

| Categoria | Che cosa | Triangoli (vicino / lontano) |
|---|---|---:|
| `infantry` | fante con lancia, cappello d'arme, cotta di maglia (gonnella e maniche), giubbone imbottito nel colore dello Stato, scudo a mandorla con borchia | 6 436 / 1 876 |
| `cavalry` | uomo d'arme in armatura a piastre con celata, lancia con pennone, scudo, cavallo baio con gualdrappa nel colore dello Stato, briglia | 9 268 / 2 568 |
| `standard_bearer` | fante con l'asta e la traversa; il drappo lo disegna il gioco | 5 850 / 1 652 |
| `artillery` | bombarda cerchiata su affusto con ruote e un servente. **Non giocabile**: l'artiglieria non è reclutabile (`military.json`); compare solo nella galleria | 5 478 / 1 724 |

Materiali PBR semplici, senza texture:
- tessuto tinto (prende il colore dello Stato);
- calze, maglia, acciaio, cuoio, legno, pelle, crine, mantello del cavallo,
  ottone, ferro.

Il tessuto tinto è marcato `aeternum_tint` negli `extras` del materiale glTF.
L'aspetto viene da proporzioni umane reali e da forme di rotazione (elmi,
giubbone, gonnella di maglia), non da immagini.

Rifare i file: `aeternum_models --out assets/armies/models`. Il programma
riscrive ogni modello e lo rilegge con il caricatore del gioco.

## Usare un modello esterno

Basta una voce in `assets/armies/models/manifest.json`:

```json
{"category": "cavalry", "file": "knight.glb", "height": 2.6, "yaw_degrees": 180,
 "author": "...", "source": "https://...", "license": "CC BY 4.0", "notes": "..."}
```

- `height`: altezza in metri a cui scalare il modello intero. 0 = il file è
  già in metri.
- `yaw_degrees`: rotazione che lo rivolge verso +z.
- `license`: obbligatoria, senza il manifesto è rifiutato.

Il lettore prende:
- le mesh dei nodi `lod0`, `lod1`… come livelli di dettaglio, altrimenti tutte
  le mesh della scena con le loro trasformazioni;
- i materiali PBR;
- la texture del colore di base (PNG/JPEG, incorporata o accanto al file).

Va registrato anche in `ASSETS_LICENSES.md`.

## Sulla mappa

- **Camera**: le figure si vedono da 42° sopra l'orizzonte, proiezione
  ortografica come la mappa. Ogni figura ha un punto d'ancoraggio sullo schermo,
  i piedi. Una figura più in basso sullo schermo è più vicina e copre quelle
  sopra: nessuno sfarfallio.
- **Luce**: una principale da nord-ovest, una di riempimento, riflesso di cielo
  e terra per i metalli, lucentezza secondo la rugosità. In più un contorno più
  scuro e l'ombreggiatura verso terra, come una miniatura dipinta.
- **Formazione** (`game::army_formation`):
  - l'alfiere sul punto della provincia;
  - le figure dei tipi di reggimento in proporzione (resto maggiore; ogni tipo
    presente almeno una volta se c'è posto);
  - fanteria in file di tre davanti, cavalleria dietro;
  - un tipo senza modello non viene disegnato come un altro.

  Le figure sono un'immagine dell'esercito, non un numero di uomini:

  | Zoom | Figure oltre l'alfiere |
  |---|---:|
  | lontano | 1 |
  | medio | 4 |
  | vicino | 6 |

  Mai più dei reggimenti.
- **Scala** (fase della mappa strategica, `manifest.json`): l'altezza di un uomo
  cresce senza salti con lo zoom (`figure_pixels`): 14 pixel con i continenti in
  vista, poi +6,5 a ogni raddoppio dello zoom, fino a 44. Rispetto alla prima
  versione (20, +9, 66) le figure sono più piccole del 27–33 % a ogni zoom (test
  `ArmyPresence.FiguresAreAboutAThirdSmallerAtEveryZoom`). Il drappo
  dell'alfiere è all'80 % della misura del modello (`banner_scale`).
- **Livelli di dettaglio**:

  | Zoom (pixel per grado) | Che cosa si vede |
  |---|---|
  | da 40 in su | modello fine, alfiere e 6 figure |
  | da 9 a 40 | modello leggero, alfiere e 4 figure |
  | da 7,5 a 9 | modello leggero, alfiere e 1 figura |
  | da 5 a 7,5 | le figure sfumano negli stendardi strategici (`strategic_blend`, curva continua) |
  | sotto 5 | solo stendardi strategici |

- **Stendardi strategici**: un'asta con un pennone nel colore dello Stato e la
  forza, «×N» se raggruppa più eserciti. Gli eserciti di uno stesso Stato a meno
  di 26 pixel l'uno dall'altro diventano uno stendardo solo
  (`group_markers`), nel baricentro pesato sugli uomini. Stati diversi non si
  raggruppano mai. Il clic sceglie l'esercito più forte del gruppo; il
  suggerimento dice quanti altri ce ne sono e invita ad avvicinare la vista.
- **Movimento**: l'esercito in marcia è disegnato tra la sua provincia e la
  successiva, in proporzione ai giorni già marciati sulla tappa
  (`leg_progress`), rivolto verso la destinazione (`march_yaw`). Fermo, guarda
  verso chi osserva, un po' girato. La posizione viene solo dalla simulazione:
  nessun movimento finto.
- **Bandiere**:
  - il drappo dell'alfiere ondeggia ed è il simbolo dello Stato *proprietario*
    dell'esercito, preso dal registro araldico, mai quello di chi controlla la
    provincia;
  - senza simbolo documentato, un drappo nel colore dello Stato;
  - il tessuto tinto delle figure (giubboni, gualdrappe, scudi) ha il colore
    politico dello Stato.
- **Più eserciti nella stessa provincia** (`stack_offsets`): file di tre centrate
  sul punto della provincia, ciascuno largo quanto la sua formazione; la fila
  successiva un po' più indietro e spostata di mezzo passo, così nessuna
  formazione ne copre un'altra. Gli scostamenti sono solo del disegno e sempre
  gli stessi: la posizione dell'esercito nella simulazione non cambia.
- **Selezione**: un anello dorato per terra sotto la formazione scelta, rosso
  per una battaglia. Ombra morbida sotto ogni formazione.
- **Forza**: targhetta con gli uomini e triangolo di marcia, in 2D sopra la
  scena. Accanto alla targhetta una tacca dice com'è l'esercito rispetto allo
  Stato governato (`army_side`): oro il proprio, verde acqua un alleato, rosso
  un nemico in guerra, nessuna tacca per gli altri.
- **Clic** (`army_hit_box`): il riquadro copre la formazione ed è largo almeno
  22 pixel e alto almeno 24, così una figura piccola resta facile da prendere
  senza estendersi sulle province vicine. Finché le figure sono l'immagine
  principale (`strategic_blend` sotto 0,5) il clic va a loro, poi agli
  stendardi: mai a tutti e due.
- **Suggerimento**: proprietario, reggimenti, uomini e composizione,
  comandante (o «nessuno»), stato di marcia o battaglia, provincia.
- **Ritirata**: le figure diventano semitrasparenti.
- **Ripiego**: se il manifesto o i modelli di alfiere e fanteria non si
  caricano, la console lo scrive e il gioco disegna le figure 2D di prima
  (`docs/military.md`). Lo stesso si ottiene con il comando di script
  `armies 2d`.

## Prestazioni

- Un solo caricamento all'avvio.
- Una chiamata istanziata per parte di mesh per tutti gli eserciti: una
  categoria ha 8–9 materiali.
- Il drappo è una griglia di 10×6 per esercito.

Misura: PC di sviluppo (Intel UHD 770), 1600×900, Europa a zoom 20 dopo due
anni simulati (tutti gli eserciti del mondo), `--hidden --no-vsync --frames 200`:

| Figure | Tempo per fotogramma |
|---|---:|
| 3D | 3,2–4,3 ms |
| 2D | 2,1–2,3 ms |

Tutti i miei oggetti GL sono rilasciati da `MiniatureRenderer::release`, nel
distruttore dell'applicazione mentre il contesto esiste ancora.

## Galleria

F8 (comando di script `gallery on|off`) mostra i quattro modelli affiancati; un secondo F8 (o `gallery scenery`) mostra lo scenario degli assedi (città, città con la breccia, padiglione, trabucco, torre d'assedio), un terzo la chiude.
Hanno la stessa camera, la stessa luce, la stessa scala e lo stesso colore
dello Stato. Sotto ciascuno: il nome, i triangoli dei livelli e, per
l'artiglieria, «non reclutabile nel gioco».

## Verifiche

- Test automatici: `tests/test_miniatures.cpp` (6 test):
  - modelli sani (indici, normali unitarie, proporzioni);
  - andata e ritorno GLB con materiali e bandiera;
  - file mancanti, non glTF e troncati rifiutati con il motivo;
  - manifesto completo di licenze;
  - formazioni;
  - marcia, scala e dettaglio.
- Partita reale: `artifacts/miniatures/sessione_miniature.txt` con registro e
  schermate:
  - galleria;
  - zoom vicino, medio e lontano;
  - due eserciti nella stessa provincia con la selezione;
  - un esercito a metà della tappa verso Verona, rivolto verso nord-ovest;
  - la stessa vista con le figure 2D.

Non verificati: il rilascio delle risorse GL è stato letto nel codice, non
misurato con uno strumento; la qualità visiva è stata giudicata sulle
schermate.

## Limiti

- **Niente texture**: i dettagli sono nella geometria e nei materiali.
  Modelli scansionati o dipinti da un artista sarebbero più ricchi; la pipeline
  li accetta.
- **Niente animazioni scheletriche**: le figure sono rigide. Il drappo ondeggia,
  la formazione scivola con la marcia vera; nelle battaglie disegnate per intero
  ogni figura ha una posa per istanza (inclinazione, caduta, sollevamento: attributo
  `i_pose` dello shader) e un affondo lungo la sua direzione (`game::combat_pose`,
  [military.md](military.md), «Battaglie e assedi sulla mappa»).
- **Niente fanteria leggera e pesante**: il gioco ha un solo tipo di fanteria,
  quindi un solo modello.
- **Il cavallo è il modello più semplice**: testa e collo sono forme di base.
- **Nessuna ombra proiettata**: solo l'ombra morbida a terra.
