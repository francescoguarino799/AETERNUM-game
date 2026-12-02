# Fase 2.12 — Historical Heraldry Verification, Archival Research & Performance Refinement: audit

Stato all'inizio (27 novembre 2026): `main` a `68796ca`, 408 voci in `git status`. Sono il lavoro delle fasi precedenti,
conservato. Nessun commit, nessun cambio di ramo. I numeri della 2.11 sono stati riletti dal repository, non presi dal
rapporto.

## 1. Numeri della 2.11, riverificati

| Voce | Rapporto 2.11 | Ricontrollato |
|---|---|---|
| Nazioni con simbolo | 129 su 300 | 129 (`review_inventory.js`) |
| Immagini | 157 | 157 |
| Errori del registro | 0 | 0 (`aeternum_heraldry check --report`), 3 avvisi |
| Riproducibilità | `build.js --offline --check` | riproducibile |
| Decisioni umane | 0 (`human_review.json` vuoto) | 0 |
| Suite | 1444 superati, 1 saltato | confermati prima delle modifiche |
| Regressioni 2.3–2.11 | 22/22 | — (rifatte sulla versione finale, vedi il rapporto) |

## 2. Araldica: che cosa mancava

- **Ungheria**: nessun simbolo. Nella 2.11 lo stemmario di Zurigo (e-codices, AG 2760) era stato indicato, ma senza
  ritaglio dello scudo e senza un'immagine Commons isolabile.
- Il registro conosceva **solo** file di Wikimedia Commons: mancavano una provenienza d'archivio (istituzione, segnatura,
  posizione, manifesto IIIF, nota sui diritti) e un modo riproducibile per ritagliare uno scudo da un'immagine IIIF.
- Le schede dei gruppi prioritari non avevano tutti i campi richiesti. In particolare mancavano posizione, manifesto,
  datazione della fonte rispetto allo stemma, condizioni di riuso e alternative.
- Mancava la separazione fra **proposta** dell'assistente e **decisione** umana: nella 2.11 esisteva solo
  `human_review.status`.

## 3. Pannello della nazione

- **Profilo della scheda Guerra** (binario Release con un blocco di misura temporaneo, poi tolto), Impero ottomano dopo
  300 giorni, tre guerre, per una costruzione:

  | Componente | Tempo |
  |---|---|
  | `sim::throne_pressure` | 1,38–1,49 ms |
  | `sim::negotiating_score` (3 nemici) | 1,28–1,53 ms |
  | `sim::war_resolve` (2 per nemico) | 0,89–1,07 ms |
  | `sim::crown_applies` | 0,002 ms |
  | `war_weariness`, `war_record`, `enemies_of` | trascurabili |

- **Causa comune**: `sim::war_score` (`src/sim/diplomacy.cpp:282`) e `occupied_share` scorrono tutte le province del mondo.
  Ogni volta cercano lo sviluppo in una mappa con chiave stringa. Lo fanno:
  - `add_war_tab`, una volta per guerra;
  - `worst_war` dentro `throne_pressure`, una volta per nemico;
  - `negotiating_score`, una volta per nemico;
  - `war_resolve`, nei suoi `occupied_share` e `realm_development`.

  Sono tutti nel livello di simulazione (`src/sim/`), che questa fase non può modificare.
- **Barra a pannello chiuso**: a partita in corso la vista del giocatore ricostruisce una parte per fotogramma quando
  scade (2.11). La barra (`chrome`) sale fino al p99 9,6–12,3 ms a seconda della sessione.

## 4. Hardware

| Voce | Valore |
|---|---|
| GPU | una sola: Intel UHD Graphics 770, driver 32.0.101.7084, OpenGL 3.3.0 – Build 32.0.101.7084 |
| Schermi | 1920×1080 principale (Philips 225B) e 1680×1050 (Dell OptiPlex 7400 integrato), entrambi a densità 1 |

Non ci sono una seconda GPU né uno schermo a densità 2: queste misure non si possono fare qui.

## 5. File coinvolti

- **Strumenti**:
  - `src/heraldry/{main,heraldry}.cpp`, `heraldry.hpp`;
  - `scripts/heraldry/{build,review,review_inventory}.js`;
  - nuovo `scripts/heraldry/archive_cutout.js`.
- **Gioco**: `src/game/emblems.cpp`, `src/game/war_card.cpp`.
- **Dati**: `data/heraldry/*`, nuovo `data/heraldry/review_proposals.json`.
- **Immagini**: nuovo `assets/heraldry/ungheria/coat_of_arms.png`.
- **Test**: `tests/test_heraldry.cpp`, `tests/test_heraldry_symbols.cpp`.
