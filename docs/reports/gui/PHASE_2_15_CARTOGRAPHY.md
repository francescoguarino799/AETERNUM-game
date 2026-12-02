# Fase 2.15 — Cartografia

Revisione sulle schermate reali (`artifacts/phase-2.15/screens/before` e `after`, script `s215_views`: Impero ottomano
dopo 80 giorni, cinque mappe, vista ravvicinata). Riferimenti in `PHASE_2_15_REFERENCE_CATALOG.md`.

| Id | Elemento | Osservazione | Decisione | Gravità | Stato |
|---|---|---|---|---|---|
| C01 | Città assediata in 3D (diorama con mura e macchine) | a zoom continentale copre diverse province attorno al lago di Costanza, in ogni mappa | **REBUILD (regola di scala)**: la scena compare solo a zoom vicino (`MiniDetail::Near`); il segno compatto dell'assedio resta a ogni zoom | alta | **corretto** (`src/app/miniature_ui.cpp`) |
| C01b | Città assediata da vicino (90 px per grado, `after/1920x1080_100_15_siege_near.png`) | la scena c'è, alla scala delle figure, ma copre il nome «Contea di Württemberg» e parte della Svizzera | **REFINE, rinviato**: o una scala propria della scena o un'etichetta che la eviti; tocca la scala delle miniature (`structure_scale` in `assets/armies/models/manifest.json`), non cambiata in questa fase | media | aperto |
| C02 | Rosa dei venti in basso a destra | una sola, in un angolo libero, fuori dalla mappa utile | **KEEP**: convenzione delle carte nautiche (R2, R5) e unico ornamento della carta | — | invariato |
| C03 | Nomi degli Stati in IM FELL maiuscolo spaziato, luoghi in minuscolo | gerarchia chiara | **KEEP**: convenzione delle carte incise (R3) | — | invariato |
| C04 | Miniature degli eserciti a zoom mondiale | molte, ciascuna con la cifra; alcune coprono i nomi degli Stati (es. «Impero ottomano» a 2560×1440) | **REFINE, rinviato**: serve un raggruppamento delle miniature per zoom, che tocca la logica di disegno degli eserciti; non fatto in questa fase | media | aperto |
| C05 | Bandiere degli Stati sulla mappa politica | grandi accanto al nome; qualcuna copre un'etichetta | **KEEP** per ora: sono la sola identità visiva di 142 Stati; da rivedere con C04 | bassa | aperto |
| C06 | Legenda dell'economia con classi vuote («sviluppo 10–13 · 0») | sembra un errore a prima vista | **KEEP**: è una scala fissa; le classi vuote dicono che nessuna provincia arriva lì nel 1444, ed è un'informazione | — | invariato |
| C07 | Linee commerciali lunghe e dritte attraverso l'Asia | attraversano mari e montagne | **KEEP**: sono i collegamenti della simulazione (`src/sim/`, che questa fase non tocca), disegnati come archi astratti e spiegati nella legenda | bassa | invariato |
| C08 | Reticolo, confini, fiumi | sottili, coerenti con la scala | **KEEP** | — | invariato |
| C09 | Grigio «nessun dato» su metà dell'Asia | ampio ma spiegato in legenda | **KEEP**: onestà sui dati | — | invariato |

## Prima e dopo (C01)

- prima: `artifacts/phase-2.15/screens/before/1920x1080_100_02_map_political.png`, `..._04_map_economy.png`;
- dopo: gli stessi nomi in `artifacts/phase-2.15/screens/after/`.

Nelle schermate «dopo» al posto del diorama c'è il segno compatto dell'assedio (il riquadro con la torre).

Lo stesso assedio a tre zoom (`s215_siege`, 1920×1080): `after/1920x1080_100_13_siege_far.png` (22 px per grado) e
`_14_siege_mid.png` (30) mostrano solo il segno; `_15_siege_near.png` (90) mostra la città con le macchine.

## Limite

La regola di scala è stata provata sulle schermate con un assedio (quattro dimensioni) e sui tre zoom sopra. Non c'è un test automatico che
misuri l'area coperta da una miniatura; il comportamento è nel codice con un commento.
