# Fase 2.12.2 — Heraldic Identity Reconstruction & Visual Consistency: rapporto

30 novembre 2026. **Esito: COMPLETATA CON RISERVE** (§ 13).

Documenti della fase:
- [PHASE_2_12_2_AUDIT.md](PHASE_2_12_2_AUDIT.md);
- [PHASE_2_12_2_HERALDRY_AUDIT.md](PHASE_2_12_2_HERALDRY_AUDIT.md);
- [PHASE_2_12_2_DESIGN_RULES.md](PHASE_2_12_2_DESIGN_RULES.md);
- [PHASE_2_12_2_HERALDRY.md](PHASE_2_12_2_HERALDRY.md);
- [PHASE_2_12_2_AI_ASSETS.md](PHASE_2_12_2_AI_ASSETS.md);
- [PHASE_2_12_2_VISUAL_QA.md](PHASE_2_12_2_VISUAL_QA.md);
- [PHASE_2_12_2_FIGMA_STUDIO.md](PHASE_2_12_2_FIGMA_STUDIO.md) (studio araldico in Figma, § 15).

Prove in `artifacts/phase-2.12.2/`.

## 1. Numero totale di nazioni

**300**, tutte esaminate: una scheda per nazione in `data/heraldry/heraldry_audit.{json,md}`.

## 2. Stemmi storici conservati

**158 su 158** immagini di partenza conservate, nessuna cancellata né modificata: oggi in `assets/heraldry/` sono
cambiati solo i file nuovi. Fra queste, 6 sono riproduzioni di documenti d'epoca (`design_type: historical`) e 152
disegni moderni da fonti.

## 3. Stemmi storici corretti

**4 corretti nell'interfaccia, nessuno nell'immagine.** I mon degli Ashikaga e di Ryūkyū e le tamga di Aq Qoyunlu e
Ramadanidi erano quasi invisibili sul fondo scuro. Ora emblemi e sigilli sono disegnati su una piastrina chiara, quindi
anche i sigilli di Moscovia, Pskov e Tver ne beneficiano.

1 correzione è solo proposta: sostituire la grande arma di Borgogna con il solo scudo.

## 4. Ricostruzioni storiche

**12 nuove**, tutte di Stati europei che ne erano privi, con fonte, pagina e revisione:
- **7 disegni di Commons** finora non trovati: Borbone, Orléans, Monaco, Zurigo, Holstein, Ormond, Kosača;
- **2 disegni del progetto** da una blasonatura documentata: Vallese e San Marino.

- **3 disegnati con l'AI di Figma** da una blasonatura documentata (studio Figma, § 15): Norvegia, Slesia, Austria interna.

Classi: Zurigo A; Borbone, Orléans, Monaco e Ormond B; Vallese, San Marino, Norvegia, Slesia e Austria interna C; Holstein e Kosača D.

## 5. Stemmi originali AI

**0.** Nella prima parte della fase nessun generatore di immagini era disponibile. Poi è stato collegato Figma (§ 15), ma
l'ho usato solo per ridisegnare armi documentate, che restano `historical_reconstruction`, non `ai_original`. Nessun emblema originale
è stato inventato. Per le nazioni senza simbolo, uno scudo inventato sarebbe preso per storico (Europa) o sarebbe uno
stereotipo (culture senza araldica europea). Il registro e i controlli sono pronti a riceverne, sempre dichiarati e mai
in classe A. Vedi [PHASE_2_12_2_DESIGN_RULES.md](PHASE_2_12_2_DESIGN_RULES.md) § 2.

## 6. Asset provvisori

**0** asset `provisional`. Le **158** nazioni senza simbolo mostrano l'insegna provvisoria della 2.12.1, che non è un
asset né un simbolo storico.

## 7. Nazioni ancora senza emblema

**158 senza un simbolo documentato** (erano 170). **0 senza rappresentazione visiva**: lo script `heraldry inventory`
del gioco conta 142 simboli caricati e 158 insegne provvisorie, e fallirebbe se una nazione non mostrasse nulla.

## 8. Duplicazioni

**0 eliminate, 2 motivate**: Austria e Austria Anteriore (domini della stessa casa), Bisanzio e Morea (appannaggio dei
Paleologi). Nessuna nuova.

## 9. Asset non caricati

**0** su 142 simboli mostrati: tutte le texture si caricano. Lo ha verificato lo script del gioco nelle regressioni e
nelle immagini.

## 10. Licenze e provenienza

- **Le 7 immagini nuove di Commons**: licenza letta file per file (4 pubblico dominio, 3 CC BY-SA). Autore o primo
  caricatore dichiarato come tale; come sono state trovate (pagina e revisione, o query di ricerca); istantanea per
  ricostruire senza rete.
- **I 2 disegni del progetto**: opera del progetto, senza materiale di terzi. Il registro dichiara strumento, modello
  («nessuno»), specifica, scelte, data e diritti, e lascia aperta la tutela d'autore di un'opera prodotta da un
  assistente AI. Nessuna licenza CC0 assegnata d'ufficio.
- **I 3 disegni Figma**: output di Figma AI secondo i Figma AI Terms (l'output appartiene al cliente, nessuna garanzia
  di non violazione, nessuna licenza commerciale esplicita); revisione legale aperta prima di una distribuzione
  commerciale. Registro con file, pagina, frame, nodo, prompt e alternative.
- **Origine di ogni immagine**: dichiarata con `design_type` (6 documenti d'epoca, 164 disegni moderni da fonti, 0
  originali).
- **Pagina di revisione**: la scheda «Simbolo» del pannello ha la riga «Origine dell'immagine».
- **Documenti aggiornati**: `ATTRIBUTION.md` rigenerato, `ASSETS_LICENSES.md` e `docs/heraldry.md` aggiornati.

## 11. Test

| Suite | Risultato |
|---|---|
| CI | 1453 test: 1452 superati, 1 saltato (`Grib.ReadsARealEra5FileWhenOneIsGiven`, senza file ERA5); erano 1451 nella 2.12.1 |
| Release | 1453 test: 1452 superati, 1 saltato (lo stesso) |
| Araldica (`Heraldry*`, `Emblem*`) | 29 superati |
| Regressioni 2.3–2.12.2 (`regress2122.sh`) | **31/31**, 0 errori: le 29 precedenti rieseguite sulla build finale, più lo script dello studio Figma (`s2122_figma_views`) alle due misure, eseguito a parte e poi aggiunto allo script; `card check` dei titoli della barra uguali al modello intero |
| Pipeline | `build.js --offline --check`: riproducibile, compresi i disegni del progetto ridisegnati e confrontati byte per byte; `aeternum_heraldry check`: 0 errori |

Test nuovi o estesi:
- `HeraldrySymbols.EverySymbolDeclaresItsDesignType`: tipologia, distinzione `historical` / `ai_original`, rifiuto di
  un originale che si dica documentato;
- `HeraldrySymbols.EmblemsAndSealsAreDrawnOnALightPlate`;
- in `H10` e `HeraldryReview`, i disegni del progetto (SVG presente, fonti con pagina, nessun modello) e i conteggi
  (142 nazioni, 170 immagini; i disegni Figma con file, nodo e prompt, mai «ricostruzione documentata»).

Restano dalle fasi precedenti:
- `NoApprovalIsSimulated`: assenza di approvazioni simulate;
- il test sui duplicati;
- il test delle insegne;
- il test dell'insegna provvisoria.

## 12. Verifica visiva

Galleria per aree e fogli di contatto prima e dopo; 93 immagini del gioco alle 4 dimensioni e a schermo intero.
Controllate a vista quelle della fase: San Marino, Zurigo, Monaco, Ashikaga sulla piastrina, Norvegia. Dettagli e casi
problematici in [PHASE_2_12_2_VISUAL_QA.md](PHASE_2_12_2_VISUAL_QA.md).

## 13. Problemi ancora aperti

| Gravità | Problema |
|---|---|
| Alta | **Nessuna decisione umana**: 0 su 170 simboli. Le schede, la galleria e la pagina di revisione sono pronte |
| Media | **158 nazioni senza simbolo documentato**. Per le 17 europee con una tradizione araldica rimaste servono altri gruppi dello studio Figma o un disegno affidato a una persona: Provenza, Angiò, Nevers… Per le altre 141 un simbolo inventato sarebbe uno stereotipo |
| Media | **Studio Figma fermato dal piano Starter**: 3 pagine invece di 9, limite di chiamate MCP raggiunto dopo il gruppo 1, pagina «C — Review & Export» vuota |
| Media | **Licenza degli output di Figma AI**: nessuna licenza commerciale esplicita né garanzia di non violazione; serve una revisione legale prima della distribuzione |
| Media | **Nessun emblema originale**: il brief li chiedeva «quando possibile». Ho giudicato che non lo fosse senza falsare la storia; se una persona li vuole comunque, le regole e il registro sono pronti |
| Media | **Stile non uniforme** fra i file di Commons (autori diversi): uniformarli richiede di ridisegnare disegni documentati, da decidere da una persona |
| Bassa | **Borgogna** (cercare il solo scudo), **Valacchia** (provenienza), **Triplice Alleanza** (glifo isolabile), **Kosača** (cimiero) |
| Bassa | **Disegni del progetto in classe C**: per il Vallese l'ordine dei colori non è nella fonte; per San Marino gli smalti sono moderni |

## 14. Stato finale di Git

| Voce | Stato |
|---|---|
| Ramo e commit | `main` a `68796ca`, invariati |
| Voci in `git status` | 452 (436 all'inizio): conservate tutte le modifiche locali precedenti |
| `src/sim/` e salvataggi | nessuna modifica |
| Commit, push, cambi di ramo, `reset`, `clean` | nessuno |
| Immagini esistenti | nessuna cancellata né sovrascritta |
| Processi del gioco aperti | nessuno |
| Fase 2.13 | non avviata |

## 15. Studio araldico in Figma

Su richiesta successiva, la fase ha aperto lo studio Figma; i dettagli sono in
[PHASE_2_12_2_FIGMA_STUDIO.md](PHASE_2_12_2_FIGMA_STUDIO.md).

- **File creato**: «AETERNUM — HERALDRY STUDIO», https://www.figma.com/design/EM4CqJQNYx7jVZNrntKOFE.
- **Struttura**: 3 pagine, il massimo del piano Starter, con le aree del brief come frame. Design system con tinture,
  4 componenti (scudo, rotella, drappo, sigillo) e regole.
- **Gruppo 1**: Norvegia, Slesia, Austria interna. Per ognuna un brief e da 2 a 3 direzioni generate con
  `generate_vector_illustration` (7 in tutto) e un verdetto scritto sulla tela; le scartate restano nel file.
- **Esportazione**: SVG e PNG trasparenti, ripuliti in locale con `scripts/heraldry/figma_export_clean.js` dal
  contesto che l'esportazione di Figma include. Le esportazioni grezze sono conservate.
- **Nel gioco**: 142 simboli caricati, 0 falliti. Schermate controllate a vista: nuova partita, barra e pannello
  della Norvegia, Slesia, Austria interna.
- **Non fatto**: gli altri gruppi e la pagina C, perché il limite di chiamate MCP del piano Starter è stato
  raggiunto.
