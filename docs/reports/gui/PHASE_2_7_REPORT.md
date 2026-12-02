# Fase 2.7 — Nation Panel Modernization & GUI Consolidation: rapporto

10 novembre 2026. [Audit](PHASE_2_7_AUDIT.md) · [piano](PHASE_2_7_PLAN.md) · [fonti dei dati](PHASE_2_7_DATA_SOURCES.md) ·
artefatti in `artifacts/phase-2.7/` ([README](../../../artifacts/phase-2.7/README.md)).

## A. Stato della fase

**COMPLETATA CON RISERVE.** Riserve in K. Nessuna critica né alta.

## B. Audit

- **Architettura precedente**: due pannelli della nazione sullo stesso modello e sulle stesse azioni.
  - Quello nativo (`panel_ui.cpp`, predefinito): overlay, rettangoli di clic propri, nessun focus.
  - Quello a componenti: solo con `--ui-components`.
- **Differenze**: mancavano ai componenti
  - l'immagine del territorio e la didascalia dello stemma;
  - la Panoramica con la corte della simulazione (sovrano, erede, governo);
  - tesoro, esercito e guerre nei fatti; il riquadro della descrizione;
  - i rapporti come stemmi cliccabili;
  - le azioni prima delle righe.

  Al nativo mancavano tastiera, focus, scorrimento con la barra e modali.
- **Problemi trovati**:
  - la scheda «Provincia» duplicava il pannello della provincia;
  - i pannelli di sviluppo erano sulla densità dello schermo;
  - le prove «visibili» dello schermo intero delle fasi 2.4–2.6 erano in realtà su una finestra **nascosta**
    (`--screenshot` aggiunge `SDL_WINDOW_HIDDEN`): il difetto era del banco di prova, non del gioco.

## C. Migrazione del pannello della nazione

- **Migrato e verificato**:
  - tutte le schede e le azioni: le azioni sono identiche prima e dopo (`logs/inventory_before.log` e
    `inventory_after.log`: 35/22/23 per VEN/UNG/FRA, 13/7/7 spente con il motivo; confronto riga per riga: identiche);
  - immagine del territorio, didascalia, corte con sovrano ed erede, governo senza sovrano, record dello scenario
    senza partita;
  - fatti con icone Lucide, descrizione, rapporti cliccabili (Tab e Invio compresi);
  - righe con suggerimento e righe che selezionano (Politica), grafici, «Descrizione» come paragrafo.
- **Nuovo**: conferma modale (`ui::confirm`) per le azioni irreversibili, in rosso:
  - `war:*`, `war451:declare:*` (dichiarazioni di guerra);
  - `war45:flee` (la corte lascia la capitale);
  - `war45:scorch:*` e `war45:confirm_scorch:*` (devastazioni).

  Esc e «Annulla» annullano senza effetti; «Conferma» esegue (verificato: guerra dichiarata, stabilità −1, una guerra
  nella barra).
- **Rimosso**:
  - `draw_state_card` (circa 470 righe), `state_card_click`, `draw_card_chart`;
  - i rettangoli di clic nativi e `card_scroll_` (ora `reset_card_scroll` sullo stato del componente);
  - `options.ui_components`, `--ui-components` (ora rifiutato come opzione sconosciuta, test aggiornato) e lo script
    `ui components` (rifiutato con il motivo).
- **Comportamento cambiato, documentato**: un pulsante spento non riceve il clic. Il motivo è nel suggerimento al
  passaggio del mouse; prima un clic sul pulsante spento lo scriveva in un avviso.
- **Codice legacy conservato**: nessuno del pannello. Il prototipo RmlUi (strumento di sviluppo, F7 con `--developer`)
  non è toccato: è fuori ambito e non è un pannello del gioco.

## D. Pannello della provincia

- **Scheda «Provincia» rimossa**:
  - tolti `game::add_province_tab` e la sua chiamata;
  - le righe della mappa tematica e il grafico evolutivo con i tre intervalli sono passati al pannello della provincia
    (`game::evolution_section` al posto di `add_evolution_section`).
- **Comportamenti conservati** (integrazione 2.6 rieseguita senza errori):
  - clic sulla provincia: il suo pannello; clic sul mare: deselezione;
  - il pannello della nazione non si apre da solo; se è aperto segue lo Stato: lo stesso Stato resta sulla sua scheda,
    un altro va alla Panoramica;
  - «Apri lo Stato».
- **Precisazione nuova**: una provincia senza Stato non apre il pannello della nazione (prima mostrava la sola scheda
  «Provincia»).

## E. Unificazione dell'interfaccia

- **Pannelli sui componenti**: nazione, provincia, barra, colonna, minimappa, messaggi, toast, menu, pausa, opzioni,
  conferme.
- **Pannelli ancora nativi, ma sulla scala unica** (`hud_.scale`): registro, esercito, guerra, legende, aiuto, selettore
  delle mappe. La loro riscrittura sui componenti non è stata iniziata: è lavoro proprio.
- **Pannelli di sviluppo portati sulla scala unica** (sempre e solo con `--debug`): F3, legenda di revisione,
  diagnostica, mari. Lo zoom della mappa mostrato in F3 resta in pixel dello schermo, volutamente.
- **Editor delle province**: conserva la sua scala, perché è uno strumento a parte con una sua interfaccia.
- **Duplicazioni eliminate**: due pannelli della nazione → uno; scheda «Provincia» e pannello della provincia → il
  pannello.

## F. Schermo intero e densità

- **Schermo intero verificato a occhio** con una finestra visibile (`logs/shots/fullscreen_visible.log`,
  `screens/fullscreen/`): 1600×900 → 1920×1080 in 0,0, uguale al desktop, con la vista del gioco a 1920×1080; ritorno a
  1600×900. Nuovi comandi `window status` ed `exit`.
- **Densità**: lo schermo disponibile è 1920×1080 a scala 1. Verifiche a occhio a 85, 100, 125 (il passo più vicino dei
  token) e 150 %, a sei risoluzioni. Il 200 % è verificato con test geometrici:
  - `NativeLayoutTakesTheChromeInPixels` a 0,85–2,0;
  - `DensityTwoMatchesTheSameLayoutAtHalfThePixels`: 3840×2160 a densità 2 = 1920×1080 a 100 % raddoppiato, e i
    pannelli restano nella finestra a 2560×1440, 2732×1536 e 3200×1800;
  - `FrameFitsAtEveryResolutionAndScale`.

  **Nessuna verifica su un monitor a densità 2**: non disponibile.

## G. Open source e dati

- **Risorse analizzate**: HYDE 3.3, Maddison 2023, Seshat, Glottolog, D-PLACE, McEvedy & Jones, World Religion Database
  ed Ethnologue, Natural Earth ([PHASE_2_7_DATA_SOURCES.md](PHASE_2_7_DATA_SOURCES.md)).
- **HYDE 3.3**: CC BY 4.0 secondo i metadati DataCite del DOI. La pagina dell'editore è protetta da un controllo
  anti-bot, che non è stato aggirato. Il file del repository è aggregato per intersezione d'area e interpolato fra il
  1400 e il 1500. Decisione: **utilizzabile con limitazioni**, non integrato finché un manutentore non rilegge la pagina
  dell'editore, come chiede il registro del progetto.
- **Seshat**: non utilizzabile (CC BY-NC-SA).
- **Maddison, Glottolog, D-PLACE, McEvedy & Jones**: solo riferimento di ricerca.
- **Fonti commerciali**: escluse.
- **Esito**: nessun dataset nuovo nel gioco, nessun dato storico inventato; `THIRD_PARTY.md` e `ASSETS_LICENSES.md`
  invariati.

## H. Memoria e prestazioni

Stessa macchina (Intel UHD 770), 1920×1080, Release, `--no-vsync`, `scripts/s27_bench.txt` (le scene della 2.6 più il
pannello della nazione). «Prima» = build della 2.6, eseguita all'inizio della fase; «dopo» = due esecuzioni della build
finale, subito dopo la matrice delle immagini.

| Scena | Prima: media / p95 ms | Dopo 1 | Dopo 2 | Memoria prima → dopo (MB) |
|---|---|---|---|---|
| world_political | 40,04 / 44,02 | 42,46 / 46,46 | 45,45 / 56,04 | 979 → 957 |
| europe_political | 32,13 / 36,14 | 36,08 / 47,23 | 34,69 / 40,38 | 869 → 869 |
| close_political | 30,97 / 35,78 | 35,61 / 46,68 | 34,00 / 38,80 | 913 → 913–914 |
| europe_physical | 21,55 / 25,28 | 23,02 / 26,84 | 23,46 / 26,79 | 935 → 931–933 |
| close_selected (provincia) | 32,42 / 37,86 | 35,08 / 40,90 | 35,98 / 39,79 | 990 → 969–971 |
| europe_hover_tooltip | 33,28 / 37,69 | 35,06 / 39,35 | 36,19 / 42,30 | 1.060 → 1.036–1.049 |
| nation_panel (Panoramica) | 36,30 / 41,58 | 41,85 / 53,54 | 47,66 / 73,69 | 1.061 → 1.037–1.051 |
| nation_panel_economy | 39,45 / 48,21 | 47,69 / 71,99 | 42,72 / 51,05 | 1.060 → 989–1.046 |
| nation_panel_politics | 40,34 / 52,82 | 39,60 / 48,79 | 39,17 / 45,11 | 1.060 → 989–1.041 |
| after_open_close_x5 | 34,46 / 39,96 | 38,53 / 49,57 | 38,20 / 43,26 | 1.140 → 1.071–1.102 |

**Parti misurate (CPU):**
- pannello della nazione: 2,7 / 3,5 / 3,8 ms prima (nativo), 2,5–3,1 ms dopo (componenti), quindi uguale o minore;
- riproduzione dei componenti: da 0,38–0,56 a 0,39–0,71 ms con il pannello aperto;
- pannello della provincia: 0,14–0,20 ms.

**Lettura dei tempi:**
- tutte le scene «dopo» sono più lente di 2–5 ms, anche quelle che non toccano codice cambiato (mappa del mondo, mappa
  fisica): è la deriva della macchina, misurata subito dopo un'ora di immagini;
- le scene con il pannello aperto crescono un po' di più (5–11 ms nella Panoramica). Il costo di CPU non cresce, quindi
  la differenza resta da attribuire: costo GPU dell'immagine del territorio e degli stemmi dei rapporti, o variabilità.
  È una riserva (K), non una causa verificata.

**Memoria:**
- **L'anomalia della 2.6 è indagata.**
- Passo per passo (`bench/memory_before.log` e `memory_after.log`):
  - prima: 1.051 MB all'avvio, 1.118 dopo 10 aperture e chiusure del pannello, 1.050 dopo 20, 1.038 dopo 30;
  - dopo: 1.050, 1.126, 1.045, 981.
- La memoria privata sale e **scende** con le ripetizioni: nessuna crescita lineare, quindi **nessuna perdita**. Le
  oscillazioni di 70–90 MB sono quelle dell'allocatore e del driver (cache di testo e texture riusate o liberate).
- La differenza «+84–92 MB nella scena del tooltip» della 2.6 rientra in queste oscillazioni: nelle stesse scene ora la
  memoria è uguale o più bassa di prima (per esempio 1.060 → 1.036–1.049 MB).
- Nessuna cache duplicata introdotta: il pannello usa lo stesso modello e le stesse texture degli stemmi e del
  territorio del pannello nativo, che è stato rimosso.

## I. Test

- **Prima**: 1.412 (1.411 + 1 saltato).
- **Test nuovi o cambiati**:
  - `HudChrome.DensityTwoMatchesTheSameLayoutAtHalfThePixels` (nuovo);
  - `HudChrome.NativeLayoutTakesTheChromeInPixels` (125 e 200 %, scala unica);
  - `Options.DeveloperModeAndInterfaceComponents` (`--ui-components` rifiutato);
  - `MapModes.EvolutionFollowsWhatHappensAndTheChartIsBuiltFromIt` (sezione evolutiva per il pannello della provincia).
- **Test tolti**: `Hud.ProvinceTabKeepsOwnerAndControllerApart`, con la funzione che verificava. I suoi casi (titolare e
  controllore separati, occupazione in corso, eserciti, assedio di una capitale) sono coperti da `ProvinceView.*`.

| Configurazione | Build pulita | Suite |
|---|---|---|
| CI (avvisi come errori) | riuscita; avvisi solo nei sorgenti di terze parti | 1ª esecuzione (`logs/suite_ci_run1_merchants_timing_failure.txt`): 1.410 superati, 1 saltato, **1 fallito**: `Merchants.Performance`, un limite di tempo reale della simulazione (783 ms contro 648), codice che la fase non tocca; rieseguito da solo 3 volte: superato 3 su 3. 2ª esecuzione completa (`logs/suite_ci.txt`): **1.412 test, 1.411 superati, 1 saltato, 0 falliti**; 490 s |
| Release | riuscita | **1.412 test, 1.411 superati, 1 saltato, 0 falliti**; 566 s reali, 495 s di CPU |

Il saltato è `Grib.ReadsARealEra5FileWhenOneIsGiven` (`AETERNUM_GRIB_SAMPLE` non impostata). Il fallimento di tempo nella 1ª esecuzione CI è dovuto al carico della macchina (la suite gira subito dopo la build pulita), non alla fase; resta segnalato (riserva bassa).

**Integrazione con eventi SDL veri** (`logs/nation_integration*.log`, 1920×1080 e 1280×720 al 150 %):
- apertura dallo stemma della barra;
- schede con clic veri, «Altre», frecce;
- azioni vere (tasse alte, prestito: il registro cresce) e motivo di un'azione spenta nel suggerimento;
- rotella sulla pagina;
- `ui probe-hud`: 0 eventi arrivati alla mappa;
- «Apri lo Stato» dalla provincia ungherese;
- conferma della guerra annullata con Esc e con «Annulla», poi eseguita con «Conferma»;
- stemma dei rapporti che apre la Polonia;
- chiusura con × e con Esc;
- al 150 % un solo pannello laterale alla volta.

**Regressioni** (`logs/regression_*.log`, tutte senza errori): integrazione province 2.6, HUD 2.5 (a 1920×1080 e a
1280×720 al 150 %), sonda delle superfici e minimappa 2.4, modalità sviluppatore, pausa, menu e scene 2.3.

## J. Visual QA

- **Immagini prodotte**: 494 del gioco vero:
  - 24 combinazioni × 20 viste (la Panoramica, 10 schede, azioni, motivo, provincia, «Apri lo Stato», conferma,
    secondo Stato, nazione → provincia, registro, esercito);
  - 12 dei pannelli di sviluppo;
  - 2 dello schermo intero visibile.
- **Esaminate a occhio**:
  - fogli di provini a 1920×1080 (Panoramica, Politica, Economia, motivo, «Apri lo Stato», conferma, Polonia, nazione →
    provincia);
  - 1280×720 al 150 % e all'85 %;
  - 1366×768 al 125 %;
  - 3840×2160 al 150 %;
  - pannelli di sviluppo;
  - schermo intero.
- **Problemi trovati e corretti durante la fase**:
  - i rapporti in fondo alla Panoramica non erano raggiungibili senza scorrere: aggiunto lo scorrimento negli script;
  - le dichiarazioni di guerra `war451:declare:*` non chiedevano conferma: aggiunte;
  - il passo del prestito a 1280×720 al 150 % non è disegnato, perché è sotto la piega: comportamento corretto della
    pagina scorrevole.
- **Problemi residui**:
  - F3 a 1280×720 al 150 % ha righe lunghe tagliate dal bordo, perché il pannello di sviluppo non va a capo;
  - a 2560×1440 e 3840×2160 con densità 1 l'interfaccia appare piccola, come vuole la scala unica.

## K. Riserve

| Priorità | Riserva |
|---|---|
| Media | Tempo di fotogramma con il pannello della nazione aperto: il costo di CPU del pannello è uguale o minore e la riproduzione cresce di circa 0,2 ms, ma il fotogramma cresce un po' più delle scene senza pannello (sezione H). Il costo GPU dell'immagine del territorio e degli stemmi dei rapporti non è misurato a parte |
| Media | Registro, esercito, guerra, legende, aiuto e selettore delle mappe sono ancora disegnati nativamente (sulla scala unica): da portare sui componenti |
| Media | HYDE 3.3: licenza verificata sui metadati DataCite, non sulla pagina dell'editore; integrazione rinviata a una decisione del manutentore |
| Bassa | Verifica a occhio su un monitor a densità 2 non eseguita (hardware non disponibile; test geometrici superati) |
| Bassa | F3 non va a capo: righe tagliate a misure piccole con scala alta (solo `--debug`) |
| Bassa | Un'azione spenta non riceve il focus da tastiera: il motivo si legge solo al passaggio del mouse |
| Bassa | `Merchants.Performance` (limite di tempo reale, simulazione) è sensibile al carico della macchina: fallito una volta nella suite CI subito dopo la build, superato 4 volte su 4 dopo |

## L. Valutazione finale

- Il pannello della nazione ha ora una sola implementazione, sui componenti, con tutte le azioni di prima (verificato
  riga per riga sull'inventario), più tastiera, scorrimento e conferme.
- La provincia ha un solo luogo, il suo pannello.
- La scala è unica anche per i pannelli di sviluppo.
- La «riserva dello schermo intero» delle tre fasi precedenti era un difetto del banco di prova: lo schermo intero
  funziona, ed è dimostrato con una finestra visibile.
- La memoria non mostra perdite.
- L'architettura è più semplice: circa 500 righe di disegno nativo e un'opzione in meno.

## M. Prossima fase (2.8, non iniziata)

- Portare registro, esercito, guerra, legende e aiuto sui componenti.
- Misurare il costo GPU dei pannelli con un timer GPU.
- Far andare a capo F3.
- Decidere su HYDE 3.3 con il manutentore.
- Verificare l'interfaccia su un monitor ad alta densità quando disponibile.
