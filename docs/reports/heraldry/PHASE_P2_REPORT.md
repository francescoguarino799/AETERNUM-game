# Priorità 2 — National Identity & Heraldry Consolidation: rapporto finale

**Esito: COMPLETATA CON RISERVE — revisione umana residua: tutta** (328 simboli `pending_review`, sezione 6).

## 1. Situazione numerica

| Indicatore | Risultato |
|---|---:|
| Nazioni censite | 300 |
| Nazioni con emblema nel gioco | **300** |
| Nazioni senza emblema | **0** |
| — di cui con simbolo storico | 142 |
| — di cui con emblema originale AETERNUM | 158 |
| Stemmi (storici + originali) | 85 + 18 |
| Bandiere e vessilli | 67 + 69 |
| Insegne e sigilli (emblemi, tamga, mon, sigilli) | 18 + 71 |
| Altri simboli | 0 |
| Asset storici documentati (classe A o B) | 58 di 170 |
| Ricostruzioni storiche (disegni moderni di simboli documentati) | 164 di 170 (6 sono documenti d'epoca) |
| Originali AETERNUM | 158 |
| Asset approvati da un essere umano | **0** |
| Asset ancora in revisione | **328** |
| Asset rifiutati | 0 |
| Asset da ricercare (decisione di una persona) | 0 (14 proposte dell'assistente, non decisioni) |
| Assegnazioni errate corrette | 0 (nessun errore dimostrato) |
| Asset non caricati | 0 |
| Licenze non verificate | 0 |

**Per area** (nazioni: simbolo storico / emblema originale):

| Area | Storico | Originale |
|---|---:|---:|
| Europa occidentale | 26 | 10 |
| Europa settentrionale | 7 | 3 |
| Europa centrale | 38 | 4 |
| Europa orientale | 8 | 6 |
| Balcani | 17 | 2 |
| Mediterraneo (Italia) | 21 | 0 |
| Medio Oriente | 6 | 13 |
| Nord Africa | 5 | 2 |
| Africa subsahariana | 0 | 38 |
| Asia centrale e Iran | 2 | 6 |
| Asia orientale | 2 | 11 |
| Asia meridionale | 4 | 20 |
| Sud-est asiatico | 4 | 21 |
| Oceania | 0 | 3 |
| Nord America | 0 | 1 |
| America centrale | 2 | 7 |
| Sud America | 0 | 11 |

**Altri numeri:**

| | |
|---|---:|
| Simboli creati | 158 (originali) |
| Simboli sostituiti | 0 |
| Assegnazioni corrette | 0 |
| Asset storici mantenuti | 170 |
| Fonti istituzionali consultate in questa fase | 0 (sezione 6) |

## 2. Che cosa è stato fatto

1. **Audit** sullo stato reale, con i numeri dei rapporti precedenti riconciliati (`PHASE_P2_AUDIT.md`).
2. **Inventario** di 300 nazioni per id stabile, in JSON e CSV, per area e forma politica (`PHASE_P2_INVENTORY.md`).
3. **Controllo delle assegnazioni**: tutte, con regole e a vista. Nessun errore dimostrato; 13 casi di periodo e 3 di
   identificativo esaminati uno per uno (`PHASE_P2_ASSIGNMENT_FIXES.md`).
4. **158 emblemi originali AETERNUM**, dichiarati in ogni campo, nel controllo, nella classe (O) e nell'interfaccia
   (`PHASE_P2_MISSING_EMBLEMS.md`).
5. **Pagina di revisione offline** in 18 pacchetti e 5 blocchi, con esportazione nel formato di `human_review.json`
   (`PHASE_P2_HUMAN_REVIEW.md`).
6. **Licenze**: invariate per gli storici; per gli originali dichiarate senza licenza propria (`PHASE_P2_LICENSES.md`).
7. **Verifica nel gioco** a quattro dimensioni (`PHASE_P2_VISUAL_QA.md`).

## 3. File

**Nuovi:**
- `scripts/heraldry/originals.js` (gli emblemi);
- `scripts/heraldry/p2_inventory.js` (inventario e anomalie);
- `scripts/heraldry/p2_review_page.js` (pagina di revisione);
- 158 cartelle `assets/heraldry/<id>/` con `original.png` e `original.svg`;
- i 9 documenti `docs/reports/heraldry/PHASE_P2_*.md`;
- `artifacts/phase-p2-national-identity/` (inventory, review, original_emblems, contact_sheets, screenshots, tests,
  scripts).

**Modificati:**

| File | Modifica |
|---|---|
| `scripts/heraldry/build.js` | disegna e registra gli originali; applica le decisioni umane su di essi; `ATTRIBUTION.md` |
| `scripts/heraldry/design.js` | esporta il rasterizzatore |
| `scripts/heraldry/review_inventory.js` | classe O, gruppo degli originali, conteggi storici separati |
| `src/heraldry/heraldry.{hpp,cpp}` | insegna `original_banner`, `from_original()`, priorità del simbolo storico, controlli `heraldry.original` e `heraldry.no_emblem`, conteggio degli originali, inventario |
| `src/heraldry/main.cpp` | gli originali nel riepilogo e nel report |
| `src/game/emblems.cpp` | didascalia, stato e scheda «Simbolo» di un originale |
| `src/app/editor_mode.cpp` | `card check` elenca le schede (per gli script) |
| `tests/test_heraldry.cpp`, `tests/test_heraldry_symbols.cpp` | test adeguati al nuovo modello; 4 test nuovi |
| dati generati | `data/heraldry/{heraldry.json, commons_snapshot.json, report.*, inventory.*, review_inventory.*, flag_inventory.*, image_quality.*}` |
| documenti | `assets/heraldry/ATTRIBUTION.md`, `ASSETS_LICENSES.md`, `docs/heraldry.md`, `ROADMAP.md` |

**Non toccati:**
- `src/sim/`, regole, dati territoriali, diplomazia, guerre: nessun file con data successiva all'inizio della fase;
- i salvataggi;
- le dipendenze;
- i 170 simboli storici: verificato, i loro dati nel registro sono identici a prima.

## 4. Test e regressioni (build finale)

| Verifica | Risultato |
|---|---|
| `aeternum_tests` CI | 1503 test: 1502 passati, 1 saltato |
| `aeternum_tests` Release | 1503 test: 1502 passati, 1 saltato |
| test nuovi della Priorità 2 (4) e test araldici adeguati (6) | passati |
| `aeternum_heraldry check --report` | 0 errori, 3 avvertenze già note |
| `build.js --offline --check` (pipeline offline riproducibile, originali compresi) | file identici |
| `originals.js --check` (deterministici, tutti distinti) | 158 emblemi, nessun problema |
| `p2_views` a 4 dimensioni | exit 0, 0 errori; 300 emblemi caricati su 300 |
| regressioni 2.3–2.15 e P1 (`regressp2.sh`, 35 esecuzioni) | 35/35 senza errori. La prima esecuzione delle viste P1 è fallita per un difetto dello script di regressione (un segnaposto `REPORT` non sostituito), corretto e rieseguito |
| processi del gioco aperti alla fine | nessuno |
| salvataggi del giocatore | invariati (10 novembre 2026) |

## 5. Problemi storici irrisolti

- 158 nazioni senza simbolo storico, soprattutto fuori d'Europa (Africa subsahariana 38 su 38).
- 7 simboli con dubbi di periodo dichiarati: Kastrioti, Tlaxcala, Triplice Alleanza, Qara Qoyunlu, Palatinato,
  Danimarca, Scozia.
- 90 simboli di classe D.
- 3 avvertenze: Austria / Austria anteriore, Bisanzio / Morea, Wikidata di Kalmar.

## 6. Riserve

1. **Revisione umana: non avvenuta.** 0 approvazioni, 328 simboli in attesa. Una persona deve usare la pagina di
   revisione; l'assistente non può farlo né simularlo.
2. **Nessuna fonte istituzionale nuova consultata e nessun simbolo storico aggiunto.** Le ragioni sono in
   `PHASE_P2_SOURCE_RESEARCH.md`; la ricerca è ordinata per priorità, partendo dai 16 Stati in guerra.
3. **Copertura visiva completa, copertura storica invariata (142/300).** Gli originali coprono il vuoto, non lo
   colmano.
4. **Licenza degli originali da decidere** dal proprietario del progetto; per i 3 Figma resta la revisione legale prima
   di una distribuzione commerciale.
5. **Qualità visiva giudicata solo da me.** Gli originali sono geometrici e sobri per scelta; un illustratore con fonti
   farebbe di più.

## 7. Stato di Git

- Branch `main`, ultimo commit `68796ca`, nessun commit né push.
- `git status`: 643 voci = 480 di prima + 158 cartelle degli originali + 3 script + `docs/reports/heraldry/` +
  `artifacts/phase-p2-national-identity/`.
