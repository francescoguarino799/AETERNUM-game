# Fase 2.12.1 — Gap Closure, Flag Coverage & Historical Consistency: rapporto

30 novembre 2026. **Esito: COMPLETATA CON RISERVE** (§ 6).

Documenti della fase:
- [PHASE_2_12_1_AUDIT.md](PHASE_2_12_1_AUDIT.md);
- [PHASE_2_12_1_FLAGS.md](PHASE_2_12_1_FLAGS.md);
- [PHASE_2_12_1_HERALDRY.md](PHASE_2_12_1_HERALDRY.md);
- [PHASE_2_12_1_PERFORMANCE.md](PHASE_2_12_1_PERFORMANCE.md).

Prove in `artifacts/phase-2.12.1/{heraldry,screens,benchmarks,logs,sources,scripts}`.

## 1. Bandiere

| Voce | Valore |
|---|---|
| Nazioni dello scenario | 300, tutte nell'inventario (`data/heraldry/flag_inventory.{json,csv,md}`) |
| Bandiere vere e proprie (dello Stato, del Comune, di guerra, commerciale, pennone) | 14 immagini per 14 nazioni; **storicamente documentate (classe A o B): 5 nazioni** |
| Altre insegne su drappo (stendardi del sovrano, di battaglia, dinastiche, ecclesiastiche, delle carte nautiche, ricostruite) | 53 immagini per 52 nazioni; **documentate (classe A o B): 20 nazioni** |
| Nazioni con bandiera o insegna su drappo documentata | 25 |
| Fallback (insegna provvisoria) | **170** nazioni |
| Nazioni senza alcuna rappresentazione visiva | **0**: lo script `heraldry inventory` del gioco lo conta e fallisce altrimenti |
| Asset aggiunti | **0** |
| Asset respinti | **0** fra quelli esistenti. 2 candidati d'archivio nuovi non integrati e registrati per una persona: il vessillo dei Confederati a St. Jakob an der Birs (1444) nella cronaca di Diebold Schilling (CC0), e la stessa cronaca per Zurigo |

### Che cosa è cambiato

- **Tipo d'insegna.** Ogni bandiera dice che cosa è, con il suo motivo (`data/heraldry/insignia.json` →
  `symbol.insignia`). Il pannello non chiama più «Bandiera dello Stato» uno stendardo d'armi del re, un'insegna di
  battaglia o la bandiera che l'Atlante catalano attribuisce agli Ottomani. `build.js` rifiuta una bandiera senza tipo;
  `aeternum_heraldry check` rifiuta un tipo sconosciuto o incoerente.
- **Insegna provvisoria unica.** Una nazione senza simbolo, o con un file illeggibile, mostra lo stesso fallback
  dichiarato in tutti i punti dell'interfaccia: il colore della mappa in una cornice tratteggiata. Prima c'erano un
  riquadro vuoto, un colore pieno non dichiarato o niente. Il fallback non è un asset e non è nel registro.
- **Gerarchia mantenuta.** Il simbolo principale resta quello scelto dal registro (stemma dello Stato prima della
  bandiera a pari certezza, armi della casa regnante solo in mancanza, mai le armi personali del sovrano). Le bandiere
  non sostituiscono gli stemmi; l'insegna provvisoria compare solo dove manca un simbolo documentato.
- **Qualità.** `image_quality.js` e `flag_sheet.ps1` controllano tutte le 159 immagini con il decodificatore del gioco:
  dimensioni, proporzioni, orientamento, trasparenza, margini, bordo su fondo chiaro e scuro. Nessuna deformazione; due
  limiti di leggibilità (§ 6).

## 2. Stemmi

| Voce | Valore |
|---|---|
| Stemmi | 73 immagini |
| Nazioni con stemma | 73; con stemma ma senza bandiera né insegna su drappo: 49 |
| Le 24 schede della 2.12 | tutte valide (nessun simbolo di un'altra entità); aggiunti il tipo d'insegna e la consultazione della fonte: 3 su 24 confrontate con un originale, 21 solo con la descrizione del file |
| Proposte dell'assistente | 9 approvare, 1 respingere, 14 ricercare: invariate; aggiornata la nota dell'Ungheria |
| Decisioni umane | **0 ricevute**: `human_review.json` vuoto, 158 simboli `pending_review`. Nessuna approvazione simulata (test `NoApprovalIsSimulated`) |
| Caso ungherese | riaperto e confrontato con Grünenberg (BSB Cgm 145, immagine 43). **Nessuna sostituzione**: lo scudo di Zurigo resta candidato di classe C; la scelta resta a una persona ([PHASE_2_12_1_HERALDRY.md](PHASE_2_12_1_HERALDRY.md) § 3) |

### Il caso ungherese, in breve

In Grünenberg le armi del regno sono due scudi, le fasce e la doppia croce, sotto un solo elmo. Fra i due c'è lo
scudetto del regno di «Wossin», cioè la Bosnia.

Una prima lettura di questa fase lo aveva preso per il corvo dei Corvino. La rubrica ingrandita lo smentisce, e la
correzione è scritta nei documenti e nella proposta.

Grünenberg è più vicino al 1444 e mostra la doppia croce, ma non dà un'arma unica da ritagliare senza comporre due
ritagli o prendere altri simboli. Per questo lo scudo di Zurigo resta.

`review.html` affianca ora bandiera, stemma e insegne di 71 nazioni, per una revisione più rapida.

### Licenze

Tutte le 159 immagini sono state ricontrollate oggi, file per file, alla loro fonte (`license_recheck.js`):
- nessuna licenza è cambiata;
- nessun file è stato sostituito su Commons;
- nessuna licenza è non commerciale o senza opere derivate;
- il manifesto dell'Ungheria dichiara ancora CC0.

Le cronache svizzere sono state lette manifesto per manifesto, perché e-codices non ha una licenza unica.
`ATTRIBUTION.md` è rigenerato e invariato nel contenuto; `ASSETS_LICENSES.md` è aggiornato.

## 3. Prestazioni

Tre giri, 300 fotogrammi per scena (circa 13–16 s), binari alternati nella stessa sessione. Il calendario avanza con
`bench clock on`, per 135–159 giorni simulati nelle scene in corso. Hardware: i7-12700, UHD 770.

| Misura | 2.12 (stesso binario, oggi) | 2.12.1 | Nota |
|---|---|---|---|
| Pannello, in corso, Guerra: p50 / p95 / p99 / massimo | 2,71 / 7,92 / 8,92 / 11,33 | 3,07 / 8,15 / 9,42 / 11,08 | uguali entro il rumore (p95 dei giri 7,68–8,70) |
| Pannello, ferma, Guerra: p50 / p95 / p99 / massimo | 1,51 / 6,92 / 7,54 / 9,11 | 1,47 / 6,97 / 7,64 / 8,28 | |
| Barra, in corso, pannello chiuso: media / p95 / p99 / massimo | 0,77 / 1,80 / 2,89 / 5,13 | 0,69 / 1,51 / 2,53 / 3,32 | il modello intero (prima della 2.12) dà 15,25 di p99 |
| Scheda Guerra per sezione | guerre 1,26–1,36, trono 1,18–1,26, negoziato 1,90–2,02 | guerre 1,30–1,50, trono 1,21–1,32, negoziato 1,94–2,15 | |

### Confronto con le dichiarazioni della 2.12

- **Barra**: miglioramento confermato. La 2.12 dava un p99 di 2,30 ms; oggi 2,89 con lo stesso binario e 2,53 con il
  finale.
- **Pannello sotto gli 8 ms**: non tiene in modo stabile. La scena «in corso, Guerra» dà oggi 7,92 (2.12) e 8,15 (2.12.1).

### Causa non risolta

La scheda Guerra scorre le 2934 province del mondo **29 volte** per costruzione:
- `war_score` ×9, per 3 coppie;
- `occupied_share` ×7;
- `realm_development` ×12;
- l'elenco delle occupazioni ×1.

Tutti questi giri sono dentro `src/sim/`, non modificato. Una proposta circoscritta, con totali per titolare calcolati in
un solo giro e formule identiche, è in [PHASE_2_12_1_PERFORMANCE.md](PHASE_2_12_1_PERFORMANCE.md) § 5, pronta per una fase
autorizzata.

## 4. Qualità

### Test

| Suite | Risultato | Log |
|---|---|---|
| CI | 1451 test: 1450 superati, 1 saltato (`Grib.ReadsARealEra5FileWhenOneIsGiven`, senza file ERA5); erano 1447 nella 2.12, i 4 nuovi sono araldici | `artifacts/phase-2.12.1/logs/tests_ci.log` |
| Release | 1451 test: 1450 superati, 1 saltato (lo stesso) | `artifacts/phase-2.12.1/logs/tests_release.log` |

Test nuovi:
- `HeraldrySymbols.EveryFlagSaysWhatKindOfInsigniaItIs`: inventario delle bandiere, tipi e ruoli, coerenza bandiera e
  nazione, didascalie;
- `HeraldrySymbols.AnInsigniaThatDoesNotFitTheKindIsRefused`: compatibilità della pipeline e del controllo;
- `HeraldrySymbols.TheProvisionalMarkIsTheMapColourInADashedFrame`: fallback distinguibile;
- `HeraldrySymbols.NoApprovalIsSimulated`.

I test araldici esistenti (H01–H12, review, simboli) restano verdi.

### Regressioni

`regress2121.sh` sulla build CI finale: **26/26** script con uscita 0 e 0 errori, dalla 2.3 alla 2.12 più lo script
delle bandiere a due dimensioni.

Una prima esecuzione aveva 2 errori, tutti nello script nuovo delle bandiere: un clic in mare su Copenaghen. Lo script
ora seleziona le province per identificativo; le due esecuzioni rifatte sono superate.

Nelle regressioni:
- 38 `card check` confrontano anche i titoli della barra con il modello costruito da capo, tutti uguali;
- `heraldry inventory` dà 300 nazioni, 130 simboli caricati, 0 falliti, 170 insegne provvisorie, 0 nazioni senza nulla;
- 0 lettere vietnamite mancanti.

### Immagini

`shots2121.sh`, binario Release:
- 4 dimensioni: 1280×720 al 150 %, 1366×768 al 125 %, 1920×1080 al 100 %, 2560×1440 al 150 %;
- schermo intero in una finestra visibile.

In tutto 89 PNG in `artifacts/phase-2.12.1/screens/`. Aperte e controllate:
- **nuovo gioco** con una nazione senza simbolo (Confederazione elvetica, 1920×1080): insegna provvisoria, «simbolo
  provvisorio», didascalia;
- **barra e mappa** (1366×768);
- **pannello della nazione** con l'insegna provvisoria (1280×720);
- **pannello di guerra** con tre parti senza simbolo, Adal, Etiopia e Zurigo (1920×1080 e 1280×720);
- **pannelli** di Danimarca («Bandiera dello Stato»), Inghilterra («Stendardo del sovrano»), Savoia («Stemma dello
  Stato») e Norvegia (insegna provvisoria, «Simbolo non documentato · segnaposto provvisorio»), a 1920×1080;
- **foglio** di tutte le bandiere su fondo chiaro e scuro.

Casi problematici trovati:
- il pennone anseatico è illeggibile a 36×26;
- lo stendardo merinide ha poco contrasto su fondo chiaro;
- uno script ha catturato un riquadro diverso da quello voluto (la colonna delle guerre al giorno 0 non esiste), poi
  corretto con l'assedio del giorno 240.

Le immagini delle altre viste (s212, s210) sono state prodotte e i loro script sono senza errori. In questa fase non le
ho riaperte tutte una per una: riguardano parti non toccate.

## 5. Repository

| Voce | Stato |
|---|---|
| Ramo e commit | `main` a `68796ca`, invariati |
| Voci in `git status` | 436 (424 all'inizio): conservate tutte le modifiche locali precedenti |
| `src/sim/` e salvataggi | **nessuna modifica** |
| Commit, push, cambi di ramo, `reset`, `clean` | nessuno |
| Processi del gioco aperti | nessuno |
| Fase 2.13 | non avviata |

### File nuovi

- **Dati e strumenti**:
  - `data/heraldry/insignia.json`;
  - `data/heraldry/{flag_inventory.json,flag_inventory.csv,flag_inventory.md,image_quality.json,image_quality.md,license_recheck.json}`;
  - `scripts/heraldry/{image_quality.js,license_recheck.js,flag_sheet.ps1}`.
- **Documenti**: `docs/reports/gui/PHASE_2_12_1_{AUDIT,FLAGS,HERALDRY,PERFORMANCE,REPORT}.md`.
- **Prove**: `artifacts/phase-2.12.1/` (script, benchmark, log, immagini, fonti).

### File modificati

- **Strumenti**: `scripts/heraldry/{build,review,review_inventory}.js`.
- **Modello e controlli**: `src/heraldry/heraldry.{hpp,cpp}`.
- **Gioco**: `src/game/emblems.{hpp,cpp}`.
- **Applicazione**: `src/app/{application.hpp,application.cpp,army_ui.cpp,atlas_ui.cpp,editor_mode.cpp,left_panels.cpp,menu_ui.cpp,miniature_ui.cpp,politics_ui.cpp,province_ui.cpp,start_ui.cpp,ui_components.cpp}`.
- **Test**: `tests/test_heraldry_symbols.cpp`.
- **Dati rigenerati**: `data/heraldry/{heraldry.json,report.*,inventory.*,review_inventory.*}`, `data/heraldry/review_proposals.json`
  (nota dell'Ungheria), `assets/heraldry/ATTRIBUTION.md`.
- **Documenti**: `docs/heraldry.md`, `docs/interface.md`, `ASSETS_LICENSES.md`, `ROADMAP.md`.

## 6. Riserve

| Gravità | Riserva |
|---|---|
| Alta | **Nessuna decisione umana**: 0 approvati, 0 respinti da una persona su 158. Le proposte e la pagina di revisione sono pronte, ma il criterio «decisioni umane reali» si può soddisfare solo con un revisore |
| Alta | **Scheda Guerra lenta per causa della simulazione**: 29 giri sul mondo per costruzione; il p95 del pannello a partita in corso oscilla intorno agli 8 ms (7,68–8,70). Serve l'autorizzazione a modificare `src/sim/`, con la proposta già scritta |
| Media | **Copertura storica delle bandiere bassa**: 5 nazioni con una bandiera vera e propria documentata, 25 con bandiera o insegna documentata. È ciò che le fonti consentono; 170 nazioni usano l'insegna provvisoria, dichiarata |
| Media | **Tipi d'insegna classificati dall'assistente** dalle descrizioni già registrate: da confermare da una persona. Dubbi segnalati: Mantova, Bretagna, Danimarca |
| Media | **Due candidati d'archivio non integrati** (Confederazione elvetica, Zurigo; cronaca di Schilling, CC0): il vessillo non si isola dal documento con lo strumento attuale, e la cronaca può proiettare sul 1444 un segno degli anni 1470–1480 |
| Bassa | **Pennone anseatico** (500×34) illeggibile nei riquadri piccoli; non deformato apposta. **Stendardo merinide** poco contrastato su fondo chiaro |
| Bassa | **Ungheria** in classe C, senza la doppia croce; alternativa documentata, decisione a una persona |
| Bassa | **Seconda GPU e densità 2** non disponibili su questa macchina |
| Bassa | Nel primo giro delle misure giravano in parallelo script leggeri; i binari erano comunque alternati dentro il giro |
