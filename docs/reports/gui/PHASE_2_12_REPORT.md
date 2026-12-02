# Fase 2.12 — Historical Heraldry Verification, Archival Research & Performance Refinement: rapporto

27 novembre 2026. **Esito: COMPLETATA CON RISERVE** (§ 20).

Documenti della fase:
- [PHASE_2_12_AUDIT.md](PHASE_2_12_AUDIT.md);
- [PHASE_2_12_PLAN.md](PHASE_2_12_PLAN.md);
- [PHASE_2_12_HERALDRY_RESEARCH.md](PHASE_2_12_HERALDRY_RESEARCH.md);
- [PHASE_2_12_HUMAN_REVIEW.md](PHASE_2_12_HUMAN_REVIEW.md);
- [PHASE_2_12_PERFORMANCE.md](PHASE_2_12_PERFORMANCE.md).

Prove in `artifacts/phase-2.12/{heraldry,screens,benchmarks,logs,sources,scripts}`.

## 1. Stato iniziale del repository

- **Git**: `main` a `68796ca`, 408 voci in `git status` (lavoro delle fasi precedenti, conservato).
- **Araldica**: riletti sul repository, coincidono con la 2.11:

  | Voce | Valore |
  |---|---|
  | Nazioni con simbolo | 129 |
  | Senza simbolo | 171 |
  | Immagini | 157 |
  | Classi | A 3, B 50, C 16, D 88 |
  | Stato umano | 157 `pending_review`, 0 approvati da una persona |

- **Suite**: 1444 superati e 1 saltato.

## 2. Modifiche eseguite

### Araldica
- **Provenienza d'archivio nel registro**: istituzione, segnatura, posizione, manifesto IIIF, nota sui diritti,
  conversione. `aeternum_heraldry check` controlla questi campi.
- **Strumenti**:
  - nuovo sottocomando `aeternum_heraldry decode`;
  - nuovo `scripts/heraldry/archive_cutout.js`, ritaglio riproducibile da IIIF lungo il contorno dello scudo;
  - in `build.js`: immagini d'archivio solo PD/CC0, attribuzioni separate fra opera, riproduzione e istituzione, stato
    `needs_research` accettato.
- **Pannello**: riga «Fonte» con istituzione e segnatura per le immagini d'archivio.
- **Simbolo nuovo**: Ungheria, dallo stemmario di Zurigo.
- **Proposte dell'assistente** in `data/heraldry/review_proposals.json`, separate dalle decisioni umane.
- **`review_inventory.js`**:
  - gruppi `01_grandi_potenze` e `02_stati_in_guerra_1444`;
  - schede con tutti i campi;
  - `review.html` con originale e ritaglio affiancati;
  - modulo `decisioni_da_compilare.json`.

### Prestazioni
- **Scheda Guerra**: `crown_applies` chiesto una volta, prima di `throne_pressure`.
- **Barra**:
  - titoli delle schede senza costruire le parti (`game::has_*_tab`, `Application::card_part_titles`);
  - `card check` esteso ai titoli della barra.

### Test, documenti, script
- **Test**: `HeraldrySymbols.ArchiveImagesNameTheDocumentAndTheRightsChecked`,
  `Politics.TheTabPredicatesSayExactlyWhenTheBuildersAddTheirTabs`; conteggi araldici aggiornati.
- **Documenti**: `docs/heraldry.md`, `docs/interface.md`, `ASSETS_LICENSES.md`, `ROADMAP.md`;
  `assets/heraldry/ATTRIBUTION.md` rigenerato.
- **Script della fase** in `artifacts/phase-2.12/scripts/`: `bench212.sh`, `summarize_bench212.js`, `regress212.sh`,
  `shots212.sh`, `s212_panel.txt`, `s212_views.txt`.

## 3. Nazioni esaminate

| Gruppo | Nazioni | Simboli |
|---|---|---|
| 01 grandi potenze, 02 Stati in guerra nel 1444 (ogni simbolo una volta) | 21 | 24, schede complete |
| Espansione: Europa nelle pagine di Cgm 145 e risultati Europeana/Met | Norvegia, Ungheria, Impero ottomano | Norvegia non trovata; Ottomano: nessun candidato del 1444 |

Le 24 schede corrispondono ai 23 simboli dei fogli della 2.11 più l'Ungheria. L'elenco viene dai fogli di contatto della
2.11, non è stato rifatto.

## 4. Fonti d'archivio consultate direttamente

| Fonte | Modo | Esito |
|---|---|---|
| e-codices, SNM AG 2760 (stemmario di Zurigo) | immagini del manoscritto via IIIF, manifesto | usata: Ungheria |
| BSB Cgm 145 (Grünenberg) | immagini via IIIF, manifesto | conferme per Castiglia, Inghilterra, Ungheria |
| Metropolitan Museum | API, schede degli oggetti 38.149.1–2 | nessun candidato del 1444 |
| Europeana | API di ricerca | nessun candidato del 1444 |
| British Library, Harley 5860 | catalogo | non pertinente (XVII secolo), nessuna riproduzione |
| Library of Congress, Grünenberg | — | **non consultata**: risposta 403 di Cloudflare, nessun aggiramento |

In tutto: **2** manoscritti consultati sulle immagini dell'originale, **3** cataloghi o API, **1** inaccessibile.

## 5. Simboli nuovi proposti e integrati

**1** proposto e **1** integrato: Ungheria, `assets/heraldry/ungheria/coat_of_arms.png`, classe C.

Ora le nazioni con simbolo sono 130, quelle senza 170, le immagini 158. Gli Stati in guerra nel 1444 ancora senza
simbolo sono 17.

## 6. Simboli approvati da persone

**0.** `data/heraldry/human_review.json` è vuoto. Le 9 proposte `approve` dell'assistente non sono approvazioni.

## 7. Simboli respinti

**0** da una persona. L'assistente propone 1 rifiuto: lo stemma di famiglia dei Castriota, senza fonte d'epoca.

## 8. Simboli in attesa

**158** `pending_review`, cioè tutti. Fra questi ci sono le 14 proposte `needs_research` dell'assistente.

## 9. Classi A–D

| Classe | 2.11 | 2.12 |
|---|---|---|
| A | 3 | 3 |
| B | 50 | 50 |
| C | 16 | 17 (+ Ungheria) |
| D | 88 | 88 |

## 10. Licenze e attribuzioni

- L'immagine nuova è in pubblico dominio: contrassegno «Public Domain» della scheda e-codices, CC0 1.0 nel manifesto. I
  diritti sono stati letti il 27 novembre 2026.
- `ATTRIBUTION.md` distingue:
  - autore dell'opera: anonimo, circa 1330–1345;
  - riproduzione: e-codices, con il DOI;
  - istituzione e segnatura;
  - immagine richiesta e ritaglio.
- Nuova riga in `ASSETS_LICENSES.md`.
- Nessuna immagine di licenza incerta e nessuna immagine generata.

## 11. Caso ungherese

- **Fonte**: AG 2760, pagina 2r, riga superiore. Lo scudo è identificato dalla scritta «VNGERN» fra «BEHAN» e «KÄRNDE».
- **Ritaglio**: lo scudo è inclinato, quindi è stato isolato lungo il contorno (riempimento dall'esterno, chiusura dei
  tratti consumati, fori riempiti), senza prendere gli scudi vicini.
- **Riproducibilità**: il ritaglio è riproducibile senza rete.
- **Limite**: le fasce d'Árpád sono di un secolo prima del 1444 e manca la doppia croce. Per questo la classe è C e la
  proposta `needs_research`.
- **Alternativa**: Cgm 145, immagine 43, circa 1480.
- **Dettagli**: [PHASE_2_12_HERALDRY_RESEARCH.md](PHASE_2_12_HERALDRY_RESEARCH.md) § 2.

## 12. Profilazione della scheda Guerra

Il costo di una costruzione è di circa 4,5 ms, tutto in `src/sim/`:

| Componente | ms |
|---|---|
| `throne_pressure` | 1,4 |
| `negotiating_score` (3 nemici) | 1,3–1,5 |
| `war_resolve` ×2 per nemico | 0,9–1,1 |
| `war_score` per guerra (guerre e occupazioni) | 1,2–1,4 |

Ogni funzione scorre tutte le province del mondo, e `war_score` viene ricalcolato 6–9 volte per costruzione. La
riduzione richiede di modificare `src/sim/`, non autorizzato in questa fase. Vedi
[PHASE_2_12_PERFORMANCE.md](PHASE_2_12_PERFORMANCE.md) § 2.

## 13. Profilazione della barra superiore

- **Causa**: il p99 a pannello chiuso veniva dalla vista dello Stato governato, che ricostruiva le 6 parti del modello
  per leggere i soli titoli delle schede. La parte Guerra costa 4–5 ms.
- **Correzione**: ora si costruiscono solo la base e i titoli, con le stesse condizioni dei costruttori.

## 14. Benchmark prima e dopo

Tre giri, baseline e finale alternati nella stessa sessione, ms:

| Scena | Metrica | Baseline | Finale | Obiettivo |
|---|---|---|---|---|
| in corso, Guerra | pannello p95 | 7,11 | 7,26 | −25 %: **non raggiunto** |
| tutte le scene | pannello p95 massimo | 7,11 | 7,26 | < 8: raggiunto |
| in corso, pannello chiuso | barra p99 | 8,70 | **2,30** | < 10: raggiunto (−74 %) |
| ferma, Guerra | pannello p95 | 6,54 | 6,37 | — |
| in corso, Guerra, modello intero (2.10) | pannello p95 | — | 15,62 | riferimento |

Tabelle complete: `artifacts/phase-2.12/benchmarks/summary.md`, log `benchmarks/local/*.log`.

## 15. Seconda GPU

Non disponibile: una sola GPU, Intel UHD Graphics 770 (driver 32.0.101.7084). Non misurata.

## 16. Alta densità

Non disponibile: entrambi gli schermi (1920×1080, 1680×1050) sono a densità 1. Non verificata.

## 17. Test CI e Release

| Build | Risultato | Log |
|---|---|---|
| CI | 1447 test: 1446 superati, 1 saltato (`Grib.ReadsARealEra5FileWhenOneIsGiven`, senza file ERA5) | `artifacts/phase-2.12/logs/tests_ci.log` |
| Release | 1447 test: 1446 superati, 1 saltato (lo stesso) | `artifacts/phase-2.12/logs/tests_release.log` |

## 18. Regressioni 2.3–2.11 (più la 2.12)

`regress212.sh` sulla build CI finale: **24/24** script con uscita 0 e 0 errori. Gli script comprendono:
- `s212_views` a 2 dimensioni;
- integrazione 2.11 a 2 dimensioni: 0 lettere vietnamite mancanti, 130 simboli caricati, 0 falliti;
- 2.10 con i nomi delle province;
- 2.9;
- 2.8–2.3.

Le 34 verifiche dei titoli della barra sono tutte uguali a `build_card`. Log in `artifacts/phase-2.12/logs/`.

## 19. Immagini verificate

`shots212.sh`, binario Release:
- 4 dimensioni (1280×720 al 150 %, 1366×768 al 125 %, 1920×1080 al 100 %, 2560×1440 al 150 %);
- schermo intero in una finestra visibile.

In tutto 53 PNG in `artifacts/phase-2.12/screens/`, script con 0 errori e 32 `card check` uguali.

Guardate una per una:
- **Ungheria** (1920×1080, 1280×720): lo scudo d'archivio appare nell'intestazione del pannello e sulla mappa, con la
  forma inclinata dell'originale e senza scudi vicini.
- **Guerra a partita in corso** (1920×1080): i dati seguono il calendario (13 gennaio).
- **Barra a pannello chiuso a partita in corso** (1366×768): corretta.
- **Vietnamita** (2560×1440): «Đại Việt», «Lê Nhân Tông» integri.
- **Schermo intero**: colonna delle guerre con lo scudo ungherese e i toast.

Nessun difetto trovato. Nell'immagine 04 il pannello della provincia mostra ancora Hanoi, selezionata dal passo
precedente dello script: è voluto dallo script, non un difetto.

## 20. Riserve ancora aperte

| Gravità | Riserva |
|---|---|
| Alta | **Scheda Guerra: obiettivo −25 % del p95 non raggiunto** (7,11 → 7,26 ms). Il costo è in `src/sim/` (`war_score`, `occupied_share` su tutte le province, ripetuti 6–9 volte). Serve un'autorizzazione separata per modificare la simulazione: indice delle province per titolare, oppure valori calcolati una volta al giorno. |
| Alta | **Nessun simbolo approvato da una persona** (0 su 158). Le proposte sono pronte in `review.html` e `decisioni_da_compilare.json`, ma solo una persona può decidere. |
| Media | Espansione minima: 1 simbolo nuovo. 170 nazioni restano senza simbolo, fra cui 17 in guerra nel 1444. Per molte non esiste un simbolo araldico in senso europeo e non ne è stato inventato uno. |
| Media | Library of Congress non consultata (403 di Cloudflare). La stessa opera è stata letta dalla copia BSB. |
| Media | Ungheria in classe C: lo scudo è di un secolo prima del 1444 e manca la doppia croce. Da decidere fra questo e le armi complete di Cgm 145 (circa 1480). |
| Bassa | Seconda GPU e densità 2 non disponibili su questa macchina: non misurate. |
| Bassa | Il primo giro di misure è stato interrotto quando è cambiata la barra; è conservato a parte come preliminare e non è usato. |

## 21. File modificati e nuovi

- **Codice**:
  - `src/heraldry/{main.cpp,heraldry.cpp,heraldry.hpp}`;
  - `src/game/{emblems.cpp,war_card.cpp,economy_card.{hpp,cpp},trade_policy_card.{hpp,cpp},court_view.{hpp,cpp},politics_card.{hpp,cpp}}`;
  - `src/app/{application.hpp,panel_ui.cpp,hud_ui.cpp,editor_mode.cpp}`.
- **Script**: `scripts/heraldry/{build,review,review_inventory}.js`, nuovo `scripts/heraldry/archive_cutout.js`.
- **Dati e immagini**:
  - `data/heraldry/*` (registro, istantanea, report e inventari rigenerati);
  - nuovo `data/heraldry/review_proposals.json`;
  - nuovo `assets/heraldry/ungheria/coat_of_arms.png`;
  - `assets/heraldry/ATTRIBUTION.md`.
- **Test**: `tests/{test_heraldry,test_heraldry_symbols,test_politics}.cpp`.
- **Documenti**:
  - `docs/heraldry.md`, `docs/interface.md`, `ASSETS_LICENSES.md`, `ROADMAP.md`;
  - nuovi `docs/reports/gui/PHASE_2_12_{AUDIT,PLAN,HERALDRY_RESEARCH,HUMAN_REVIEW,PERFORMANCE,REPORT}.md`.
- **Prove**: nuova cartella `artifacts/phase-2.12/`.

Nessuna modifica a `src/sim/` né ai salvataggi. Nessuna dipendenza nuova; caratteri invariati.

## 22. Stato finale di Git

| Voce | Stato |
|---|---|
| Ramo e commit | `main` a `68796ca`, lo stesso dell'inizio |
| Voci in `git status` | 424 (408 all'inizio): le modifiche locali delle fasi precedenti sono conservate |
| `src/sim/` | nessuna modifica in questa fase: il file più recente è del 6 novembre 2026 |
| Commit, push, cambi di ramo | nessuno |
| `git reset`, `git clean` | non eseguiti |
| Processi | nessun processo del gioco aperto al termine |

La fase 2.13 non è stata avviata.
