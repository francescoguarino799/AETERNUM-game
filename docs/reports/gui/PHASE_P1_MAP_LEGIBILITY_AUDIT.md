# P1 — Leggibilità della mappa: audit tecnico iniziale

Intervento mirato sulle due riserve della fase 2.15:
- **C01b**: la città assediata copre il nome della provincia da vicino;
- **C04**: le miniature degli eserciti a zoom mondiale coprono i nomi degli Stati.

Questo documento descrive il percorso di disegno **com'era prima di P1**, letto nel codice.

## 1. Stato del repository

- Branch `main`; ultimo commit `68796ca`.
- `git status`: 476 voci modificate o nuove, tutte delle fasi precedenti e mai committate. Nessuna è stata toccata se non i
  file elencati in `PHASE_P1_REPORT.md`; nessun commit, nessun ripristino.

## 2. File coinvolti

| File | Ruolo |
|---|---|
| `src/app/army_ui.cpp` | `draw_armies`: pulisce le scatole di clic, disegna il percorso, chiama `draw_armies_3d` e `draw_war_markers`; `army_click` (selezione) |
| `src/app/miniature_ui.cpp` | `draw_armies_3d`: formazioni 3D, scene degli assedi e delle battaglie, targhette, stendardi strategici, scatole di clic |
| `src/app/war_ui.cpp` | `draw_war_markers`: il segno compatto di assedi e battaglie (disco con torre o spade) |
| `src/app/atlas_ui.cpp` | `draw_map_labels`: piazzamento dei nomi; `draw_state_names`: i nomi degli Stati disegnati **sopra** gli eserciti (fase 2.5) |
| `src/game/miniatures.*` | livelli di dettaglio, dimensione di una figura, sfumatura verso gli stendardi, raggruppamento degli stendardi |
| `src/game/war_scene.*` | la scena dell'assedio: città, tende, macchine; scala del diorama `structure_scale` |
| `src/game/cartography.*` | candidati dei nomi, `place_labels`, `label_fits` |
| `src/render/miniature_renderer.*` | disegno istanziato dei modelli (non toccato) |

`src/game/army_sprites.*` serve solo il disegno 2D di riserva (modelli non caricati): non è il percorso usato.

## 3. Ordine di disegno di un fotogramma (`Application::frame`)

1. Mappa.
2. `draw_map_labels`: i nomi sono **piazzati** e accodati. I nomi delle province evitano le scatole degli eserciti del
   fotogramma precedente; i nomi degli Stati no (fase 2.4: «gli eserciti possono coprirli in parte, mai nasconderli»).
3. `draw_armies` → `draw_armies_3d`, poi `draw_war_markers`.
4. `draw_state_names`: i nomi degli Stati di nuovo, **sopra** gli eserciti.
5. Interfaccia.

## 4. Come erano disegnate le città assediate

- **Quali.** `game::full_scenes` sceglie fino a 6 assedi in vista (prima quelli del giocatore). Dalla 2.15 solo a dettaglio
  `Near`.
- **Dove.** Sempre al punto della provincia nel grafo dei movimenti (`movement_graph_->point`). È quasi sempre il punto del
  nome della provincia (`label_point`).
- **Quanto grandi.** In metri sulla scala delle figure: `ppm` (pixel per metro di un uomo) × `structure_scale` = 0,55. La
  scena comprende:
  - le mura (circa 11 m);
  - le tende e le macchine fino a `camp_radius` = 5,5 m dal centro;
  - una linea tratteggiata dell'accerchiamento a 1,25 × `camp_radius`.

  A 90 pixel per grado un uomo è alto circa 56 px. La scena con il campo è larga circa 400 px: più di un cantone svizzero e
  di molte province europee.
- **Il segno compatto** (`war_ui.cpp`) sta 30 px sopra il punto della provincia, oppure sopra le mura se la scena c'è.
- **Nessun controllo** con i nomi: la scena si disegnava sul nome della provincia, e il nome dello Stato veniva disegnato
  sopra la scena (leggibile a fatica).

## 5. Come erano scalate e disposte le miniature degli eserciti

| Grandezza | Regola (`game/miniatures.cpp`, `assets/armies/models/manifest.json`) |
|---|---|
| Livello di dettaglio | `Far` sotto 9 px per grado, `Mid` sotto 40, `Near` da 40 |
| Figure per esercito | 1 + 1 / 4 / 6 (alfiere più figure) per Far / Mid / Near |
| Altezza di un uomo | 16 px a 4 px per grado, +9 px per ogni raddoppio dello zoom, al massimo 64 |
| Stendardi strategici | le figure sfumano negli stendardi fra 7,5 e 5 px per grado; sotto 5 solo stendardi |
| Raggruppamento | solo per gli stendardi: stesso Stato entro 26 px → uno, con «×N» |
| Più eserciti in una provincia | file di tre affiancate (`stack_offsets`) |
| Fra province diverse | **nessun controllo**: le formazioni di province vicine si sovrapponevano |

## 6. Selezione

- **Scatole di clic.** `army_boxes_` sono registrate a ogni fotogramma: la formazione con la targhetta quando le figure
  sono il disegno principale (sfumatura < 0,5), lo stendardo altrimenti.
- **Clic.** `army_click` prende la scatola disegnata per ultima sotto il cursore.
- **Gruppo di stendardi.** Un clic selezionava l'esercito più forte; il suggerimento diceva «avvicina la vista per
  separarli». Gli altri eserciti del gruppo non erano raggiungibili senza cambiare zoom.

## 7. Sovrapposizioni già gestite prima di P1

- Nomi fra loro (piazzamento a priorità).
- Nomi delle province contro gli eserciti: il nome cede.
- Eserciti della stessa provincia (file affiancate).
- Stendardi dello stesso Stato vicini (gruppo).
- Battaglie in pieno: le due linee una di fronte all'altra.

## 8. Problemi riprodotti prima di toccare il codice

Stessa partita (Impero ottomano dopo 100 giorni, l'esercito diviso con «Dividi» e mandato contro Larende e Tirana).
Binario Release prima di P1: `artifacts/phase-p1-map-legibility/screens/before/`.

| Problema | Dove si vede | Causa |
|---|---|---|
| C01b | `before/*_s05_zurich_closest.png`: la città copre «Contea di Württemberg»; `*_s07_larende_near.png`: copre «Beilicato di Karaman» e il nome della provincia; `*_s08_tirana_near.png`: copre «Principato dei Castriota» e «Principato dei Dukagjini» | dimensione (la scena è più larga della provincia) e posizione (sul punto del nome) |
| C04 | `before/*_a02`, `*_a03`, `*_a04`: figure e targhette sopra i nomi degli Stati, formazioni di province vicine sovrapposte | densità (nessun controllo fra province) e dimensione (un uomo è alto 38 px a 22 px per grado) |

## 9. Che cosa si poteva fare senza toccare la simulazione

Tutto: posizioni, scale e gruppi sono solo disegno. La simulazione dà la provincia di ogni esercito e lo stato
dell'assedio; P1 legge quei dati e non li scrive. `src/sim/` non è stato toccato.
