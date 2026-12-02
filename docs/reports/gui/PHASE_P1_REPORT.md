# P1 — Map Legibility & Marker Density: rapporto finale

**Esito: COMPLETATA CON RISERVE.** Le riserve sono nella sezione 9.

Intervento mirato sulle riserve C01b e C04 della fase 2.15. Nessuna nuova fase avviata.

## 1. Problemi riprodotti

Stessa partita in tutte le prove:
- Impero ottomano dopo 100 giorni;
- l'esercito diviso con «Dividi» e mandato con gli ordini normali contro Larende e Tirana;
- tre assedi: Zurigo, Larende, Tirana.

Binario Release prima di P1, quattro dimensioni: `artifacts/phase-p1-map-legibility/screens/before/`.

| Problema | Riprodotto in | Causa |
|---|---|---|
| C01b | la città copre «Contea di Württemberg» (Zurigo, 160 px per grado), «Beilicato di Karaman» e il nome della provincia (Larende, 110), «Principato dei Castriota» e «dei Dukagjini» (Tirana, 110) | la scena con il campo (circa 400 px a 90 px per grado) è più larga della provincia e sta sul punto del suo nome |
| C04 | figure e targhette sopra decine di nomi di Stato a 7–36 px per grado (79 a 1920×1080 a 7 px per grado) | nessun controllo fra formazioni di province diverse né con i nomi degli Stati |

Dettaglio del percorso di disegno: `PHASE_P1_MAP_LEGIBILITY_AUDIT.md`.

## 2. Soluzione

| Parte | Che cosa fa | Documento |
|---|---|---|
| `game::BoxIndex` | indice a griglia delle scatole sullo schermo, invece di confrontare ogni coppia | — |
| `game::fit_clear` | per un disegno: prima più piccolo sul posto, poi spostato accanto al nome toccato entro un limite, solo dove un controllo lo permette (la provincia); altrimenti «nessun posto» | — |
| `game::cluster_overlapping` | formazioni dello stesso Stato che si toccano → un disegno guidato dalla più forte; per capo, non a catena; selezionato, in battaglia e davanti a una città restano soli | `PHASE_P1_ARMY_DENSITY.md` |
| Città assediata | evita i nomi degli Stati e di ogni provincia: scala 1 → 0,4, poi spostata dentro la provincia, altrimenti il segno compatto; anche i segni evitano i nomi | `PHASE_P1_SIEGE_CITY.md` |
| Eserciti | evitano i nomi degli Stati, le scene e gli altri eserciti: più piccoli, poi spostati, poi in forma di stendardo; stendardi della fascia mondiale solo spostati | `PHASE_P1_ARMY_DENSITY.md` |
| Selezione dei gruppi | il clic sceglie il capo; il pannello elenca il gruppo, ognuno con «Seleziona» (mouse e Tab) | `PHASE_P1_ARMY_DENSITY.md` |
| Script | `army layout [on\|off]` (off: il disegno di prima, per i confronti), `army click-group`, `army pick N`; `bench` stampa il tempo degli eserciti e del layout | — |

I nomi non si spostano: il sistema cartografico resta quello della 2.4.

## 3. File modificati

**Nuovi:**
- `src/game/map_legibility.hpp`, `src/game/map_legibility.cpp`;
- `tests/test_map_legibility.cpp`.

**Modificati:**

| File | Modifica |
|---|---|
| `src/app/miniature_ui.cpp` | layout di città, segni, eserciti, stendardi; disegno con la scala di ciascuno; stendardo in una funzione comune |
| `src/app/atlas_ui.cpp` | registra i riquadri dei nomi degli Stati disegnati e quelli di ogni provincia |
| `src/game/cartography.hpp`, `src/game/cartography.cpp` | il candidato di un nome di provincia porta l'id della provincia |
| `src/app/army_ui.cpp` | il clic ricorda il gruppo; il suggerimento |
| `src/app/left_panels.cpp` | l'elenco del gruppo e «Seleziona» nel pannello dell'esercito |
| `src/app/editor_mode.cpp` | comandi di script; riga «armies» di `bench` |
| `src/app/application.hpp`, `src/app/application.cpp` | stato e misure del layout; tempo di `draw_armies` |
| `src/CMakeLists.txt`, `tests/CMakeLists.txt` | i file nuovi |

Documenti: i sei `PHASE_P1_*.md`, una riga in `ROADMAP.md`.

**Non toccati:**
- `src/sim/`, `data/rules/`, i modelli e il manifest delle miniature: nessun file con data successiva all'inizio di P1;
- i salvataggi;
- le dipendenze;
- il renderer;
- le cinque modalità cartografiche e la tavolozza.

## 4. Comportamento per fascia di zoom

| Fascia (px per grado) | Città assediata | Eserciti |
|---|---|---|
| Mondiale (< 5) | segno compatto, lontano dai nomi se c'è posto | stendardi per Stato e luogo («×N»), spostati lontano dai nomi |
| Continentale (5–9) | segno compatto | figure (1–2) e stendardi sfumati; gruppi per Stato; ridotte, spostate o stendardo |
| Regionale (9–40) | segno compatto | figure (5); gruppi; ridotte, spostate o stendardo |
| Ravvicinata (≥ 40) | scena 3D alla scala più grande che non copre nomi, spostata solo dentro la provincia; altrimenti il segno | massimo dettaglio, nessun gruppo; ridotte o spostate se toccano un nome |

## 5. Verifiche di collisione

Report `army layout`, stesso binario con layout spento (prima) e acceso (dopo), 18 viste × 4 dimensioni:
`logs/layout_summary.md`.

**Nomi degli Stati toccati da un esercito, prima → dopo:**

| Vista | 1280×720 | 1366×768 | 1920×1080 | 2560×1440 |
|---|---|---|---|---|
| continentale (a02) | 71 → 24 | 71 → 24 | 79 → 24 | 57 → 12 |
| regionale (a03) | 17 → 3 | 18 → 3 | 27 → 4 | 32 → 5 |
| Italia (a04) | 13 → 2 | 12 → 2 | 21 → 4 | 28 → 4 |
| Balcani (a05) | 13 → 3 | 15 → 3 | 22 → 4 | 30 → 4 |

**Città da vicino.** Nessuna scena 3D disegnata tocca un nome. Nomi toccati da città o segni, prima → dopo:
- Larende e Tirana a 110 px per grado: 1 → 0 a ogni dimensione;
- Zurigo a 160: 1 → 0;
- Zurigo a 90: 1 → 1 (il segno, sezione 9).

## 6. Selezione

- `army click-group`: un clic su un gruppo seleziona il più forte (19) e il gruppo è «19 81».
- `army pick 1`: seleziona 81, con il gruppo ancora elencato.
- Schermate `after/*_a09_group_panel.png` e `*_a10_group_pick.png` a quattro dimensioni.
- Nessun esercito perso nei gruppi: test `HundredsOfArmiesAllAccountedFor` (600 eserciti).
- Le regressioni sulla selezione di province ed eserciti, gli ordini, battaglie e assedi, i suggerimenti, la minimappa e i
  nomi sono passate (sezione 7).

## 7. Test e regressioni (build finale)

| Verifica | Risultato |
|---|---|
| `aeternum_tests` CI | 1499 test: 1498 passati, 1 saltato (`logs/tests_ci.log`) |
| `aeternum_tests` Release | 1499 test: 1498 passati, 1 saltato (`logs/tests_release.log`) |
| Test nuovi (`MapLegibility*`, 9, compresi nei 1499) | passati in entrambe |
| `p1_views` alle 4 dimensioni, 3 serie (prima, dopo, legacy) | 12 esecuzioni, exit 0, 0 errori; 216 schermate |
| Regressioni 2.3–2.15 (`regressp1.sh`, 34 esecuzioni: le 33 della 2.15 più le viste della 2.15 con le cinque mappe) | 34/34 exit 0 e 0 errori; nomi corretti, 0 lettere vietnamite mancanti, 142 simboli caricati |
| Stabilità: stessa vista due volte, zoom avanti e indietro | stessi hash |
| Processi del gioco aperti alla fine | nessuno |
| Salvataggi del giocatore | non usati né toccati |

## 8. Prestazioni

`PHASE_P1_PERFORMANCE.md`:
- il layout costa 0,2–1,0 ms CPU in media (p95 al massimo 1,7 ms);
- il fotogramma intero non mostra regressioni distinguibili dal rumore fra il binario di prima, il nuovo con il layout
  spento e il nuovo acceso;
- una prima misura con un indice troppo denso (2,6–2,9 ms) è stata scartata dopo la correzione.

## 9. Riserve

1. **La scena 3D da vicino entra raramente.** Nelle province piccole o fitte di nomi (Zurigo, Larende) cede al segno
   compatto. Il criterio «visibile quando lo spazio lo consente» è rispettato (Tirana la mostra), ma lo spazio manca
   spesso. Lo spostamento dentro la provincia nelle prove non è mai servito.
2. **Il segno di Zurigo a 90 px per grado** tocca ancora la «TT» di «Württemberg»: il cantone è troppo piccolo per
   spostarlo dentro.
3. **Alla fascia continentale e mondiale** restano circa un terzo delle sovrapposizioni con i nomi degli Stati (per
   esempio 79 → 24). Sono ridotte, non sparite, e i nomi restano leggibili perché disegnati sopra. Il criterio «non più
   sistematicamente» è rispettato nei numeri, non in assoluto.
4. **Nessuna cache.** Il brief suggeriva di ricalcolare solo quando cambia la camera. Il layout si ricalcola a ogni
   fotogramma da ciò che c'è sullo schermo: costa al massimo circa 1 ms e non può mostrare dati vecchi. La stabilità è
   provata dagli hash.
5. **Un solo stato di partita** con tre assedi; nessuna prova con centinaia di assedi, oltre al test con 600 eserciti.
6. **Nessuna revisione umana**: le schermate le ho guardate io. Il 125 % non è stato provato (la scala non ha quel passo).

## 10. Stato di Git

- Branch `main`, ultimo commit `68796ca`, nessun commit né push.
- `git status`: 480 voci, cioè le 476 di prima più 4 nuove:
  - `src/game/map_legibility.hpp`, `src/game/map_legibility.cpp`;
  - `tests/test_map_legibility.cpp`;
  - la cartella `artifacts/phase-p1-map-legibility/`.

  I documenti sono in `docs/reports/gui/`, già non tracciata prima di P1. I file modificati della sezione 3 erano già
  fra le voci modificate.
- Nessun file ripristinato o cancellato fuori dalle cartelle di prova di P1.
