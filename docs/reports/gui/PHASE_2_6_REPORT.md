# Fase 2.6 — Province & Territorial UI: rapporto

10 novembre 2026. [Audit](PHASE_2_6_AUDIT.md), [piano](PHASE_2_6_PLAN.md), artefatti in `artifacts/phase-2.6/`
([README](../../../artifacts/phase-2.6/README.md)).

## A. Stato della fase

**COMPLETATA CON RISERVE.** Le riserve sono nella sezione J; nessuna è critica.

## B. Audit iniziale

- **Esisteva già** (fasi 2.4–2.5): selezione della provincia con `MapQuery::pick`; velo e contorno della selezione e del
  passaggio del mouse; confine d'oro dello Stato selezionato; tratteggio delle province occupate; scheda «Provincia» nel
  pannello della nazione; tooltip della provincia sulla mappa politica; router unico; componenti di `src/ui`.
- **Problemi trovati**:
  - il clic su una provincia apriva il pannello della nazione: non c'era un pannello della provincia;
  - nessuna vista delle confinanti;
  - nessun tooltip sulla mappa fisica;
  - confini provinciali e occupazioni non spegnibili dall'interfaccia;
  - due fonti di scala: i pannelli nativi del giocatore usavano la densità dello schermo e non la preferenza (riserva
    della 2.5);
  - cultura, religione e popolazione per provincia **vuote in tutte le 2.934 province** dello scenario del 1444.
- **Decisioni**:
  - un modello puro (`game::province_view`) per pannello e tooltip;
  - il pannello è un `ui::side_panel`;
  - il renderer esistente ha ricevuto tre opzioni in più;
  - nessuna mappa culturale o della popolazione, perché mancano i dati;
  - HYDE 3.3 (popolazione stimata) non usato: la sua licenza è segnata «da rileggere da una persona».

## C. Implementazione

### Funzionalità realizzate e verificate

| Funzionalità | Implementata | Test automatico | Verificata a occhio |
|---|---|---|---|
| Clic su una provincia → selezione e pannello; clic sul mare → deselezione | sì | integrazione (clic SDL veri) | sì |
| Pannello della provincia (5 sezioni, confinanti) | sì | 4 test del modello, integrazione | sì |
| Confinanti cliccabili, con Tab e Invio | sì | integrazione | sì |
| Selezione d'oro per il proprio Stato, contorno delle confinanti | sì | — (GL) | sì |
| Tooltip della provincia su mappa politica e fisica | sì | integrazione (`ui hover`) | sì |
| Livelli: confini delle province (P), occupazioni (O), stemmi, fiumi | sì | integrazione | sì |
| Un pannello alla volta sotto 1600 unità; registro ed esercito hanno la precedenza a sinistra | sì | integrazione | sì |
| Scala unica per i pannelli nativi del giocatore | sì | integrazione a 150 % | sì |
| Puntatore che esce dalla finestra: niente tooltip lasciato indietro | sì | `mouse off` | sì |

### File creati

- `src/game/province_view.{hpp,cpp}`
- `src/app/province_ui.cpp`
- `tests/test_province_view.cpp`
- `docs/reports/gui/PHASE_2_6_{AUDIT,PLAN,REPORT}.md`
- `artifacts/phase-2.6/…`

### File modificati

| File | Cosa |
|---|---|
| `src/app/application.{hpp,cpp}` | `select_at` (pannello della provincia, deselezione), Esc, un pannello alla volta, opzioni del renderer (confinanti, selezione propria, confini), comandi P e O, uscita del puntatore, compasso |
| `src/app/army_ui.cpp` | tooltip della provincia dal modello (politica e fisica); pannello dell'esercito sulla scala unica |
| `src/app/hud_ui.cpp` | quinto controllo della minimappa «Livelli» con il menu; toast accanto al pannello a destra |
| `src/app/thematic_ui.cpp` | selettore delle mappe accanto al pannello a destra; legenda tematica e grafici sulla scala unica |
| `src/app/war_ui.cpp`, `src/app/politics_ui.cpp` | pannello di guerra e legenda politica sulla scala unica |
| `src/app/editor_mode.cpp` | `province status/select`, `mouse off`, tasti p e o, `minimap 4`, sonda estesa al pannello, tempi nel `bench` |
| `src/app/commands.cpp` | `map.province_borders` (P), `map.occupation` (O) |
| `src/render/map_renderer.{hpp,cpp}` | `FrameOptions::neighbours`, `selection_own`, `show_province_borders` |
| `src/game/hud.cpp`, `src/game/hud_chrome.cpp` | scala unica in `layout_hud`; minimappa non sotto 160 unità (cinque controlli da 28) |
| `src/CMakeLists.txt`, `src/app/CMakeLists.txt`, `tests/CMakeLists.txt` | i nuovi sorgenti |
| `tests/test_ui_components.cpp`, `tests/test_hud_chrome.cpp` | tasti P e O; minimo della minimappa |
| `docs/interface.md`, `docs/editor.md`, `ROADMAP.md` | documentazione |

Nessun file rimosso. `src/sim/` non toccato.

## D. Province & Territorial UI

- **Selezione**
  - Clic sinistro: la provincia e il suo pannello.
  - Clic sul mare o fuori dalle province: deselezione. Le zone di mare restano selezionabili sulla mappa dei mari, in
    modalità sviluppatore.
  - Il trascinamento non seleziona (invariato). La minimappa sposta la vista senza toccare la selezione.
  - Un clic sul segnalino di un esercito seleziona l'esercito (precedenza invariata).
  - Il pannello della nazione non si apre più da solo. Si apre da «Apri lo Stato», dallo stemma della barra o dalla
    colonna; se è aperto segue lo Stato cliccato. È un cambiamento di comportamento rispetto alla 2.5, voluto.
- **Pannello**
  - Intestazione: stemma del titolare, nome, Stato e «capitale»; riga di luogo (regione · continente ·
    costiera/interna · «il tuo Stato»); avviso «Occupata da …» in parole e con l'icona.
  - Azioni: «Apri lo Stato» e «Inquadra».
  - Sezioni con icone:
    - Territorio: autorità locale, popoli, rivendicazioni, attribuzione e affidabilità con la nota del dataset,
      superficie;
    - Economia: sviluppo, entrate del mese da `sim::province_income`, rifornimento;
    - Situazione militare: eserciti, controllo, occupazione o assedio in corso, piazzaforte;
    - Geografia: terreno, altitudine, clima di Köppen, suolo, mari costieri;
    - Province confinanti.
  - Ogni riga che ha una spiegazione ha il suo tooltip.
  - Dati assenti: «Cultura, religione, popolazione — non registrate per provincia», detto una volta, in grigio, con il
    motivo nel tooltip.
- **Tooltip**
  - Dallo stesso modello: nome, Stato (e capitale), occupazione, sviluppo, eserciti, assedio, terreno.
  - Al più 7 righe, nello stile e nel livello dei tooltip di `src/ui`.
- **Livelli**
  - Confini delle province accendibili e spegnibili: con i soli confini fra Stati la mappa politica resta leggibile
    (vista 6).
  - Tratteggio delle occupazioni accendibile e spegnibile.
  - Le mappe tematiche esistenti (economia, religione, evoluzione) sono invariate.
  - Nessuna mappa culturale: nessun dato.
- **Relazioni**
  - Confinanti da `ProvinceRecord::neighbors` (grafo topologico, simmetrico; verificato su un campione del mondo).
  - Per ciascuna: titolare o «stesso Stato», «occupata da …».
  - Nessun calcolo per fotogramma: il modello si ricostruisce solo quando cambiano provincia, giorno, registro o
    giocatore.
- **Confini**
  - La geometria non è stata toccata.
  - Contorno largo della selezione: avorio, d'oro per il proprio Stato.
  - Contorno sottile e chiaro per le confinanti; velo leggero sotto il cursore.

## E. Scaling

- **Una sola fonte**: `hud_.scale` è la scala dell'interfaccia (schermo × preferenza); `layout_hud` la prende da
  `ui::Context`.
- **Pannelli corretti** (passati da `pixel_scale_` a `hud_.scale`): registro, esercito, guerra, legenda politica,
  legenda tematica, grafici del pannello, aiuto F1. Il pannello della nazione nativo usava già `hud_.scale`: ora segue la
  preferenza.
- **Pannelli non toccati**: i pannelli di sviluppo (F3, legende di revisione, diagnostica, mari: solo con `--debug`)
  restano sulla densità dello schermo. Non sono per il giocatore.
- **Opzioni**: è sui componenti dalla 2.3, quindi già sulla scala unica.
- **Risoluzioni e scale**: 1280×720, 1366×768, 1600×900, 1920×1080, 2560×1440, 3840×2160 a 85, 100, 125 (il passo più
  vicino dei token) e 150 % (sezione H).
- **200 %**: non è un passo del giocatore; serve uno schermo a densità 2. La geometria è coperta dal test
  `FrameFitsAtEveryResolutionAndScale` (anche a 2,0). La resa non è verificata a occhio.
- **Risolto**:
  - a 150 % il testo del registro e del pannello dell'esercito ora vale 14–15 unità logiche, prima 10;
  - il pannello della provincia a 1280×720 al 150 % stava in due righe: ora, sotto 1600 unità, va a destra a tutta
    altezza.

## F. Open Source

Nessuna nuova risorsa né dipendenza.
- **Usati**: Lucide (già registrato); dati dell'ambiente (`environment.aeenv`: ETOPO 2022, Köppen-Geiger, WorldCover),
  già usati dal gioco e già in `ASSETS_LICENSES.md`.
- **HYDE 3.3 escluso**: è presente nel repository, ma la licenza è da rileggere.

`THIRD_PARTY.md` e `ASSETS_LICENSES.md` non cambiano.

## G. Test

- **Prima**: 1.408 test (1.407 + 1 saltato), suite della 2.5.
- **Nuovi test unitari**:
  - `ProvinceView.OwnerControllerAndTheFactsOfTheData`;
  - `ProvinceView.OccupationArmiesAndSieges`;
  - `ProvinceView.NeighboursComeFromTheTopologyWithTheirHolders`;
  - `ProvinceView.GeographyFromTheEnvironmentAndNoGameWithoutSimulation`.
- **Test aggiornati**:
  - `UiShortcuts.GameCommandTableIsCompleteAndConflictFree` (P, O);
  - `HudChrome.FrameFitsAtEveryResolutionAndScale` (minimo della minimappa).

| Configurazione | Build pulita (`logs/build_*.txt`) | Suite (`logs/suite_*.txt`) |
|---|---|---|
| CI (avvisi come errori) | riuscita; avvisi solo nei sorgenti di terze parti (SDL3, googletest) | **1.412 test: 1.411 superati, 1 saltato, 0 falliti**; 485 s reali, 457 s di CPU |
| Release | riuscita, stessi avvisi di terze parti | **1.412 test: 1.411 superati, 1 saltato, 0 falliti**; 483 s reali, 459 s di CPU |

Il saltato è `Grib.ReadsARealEra5FileWhenOneIsGiven` (`AETERNUM_GRIB_SAMPLE` non impostata), come prima. Nessun test fallito.

**Integrazione con eventi SDL veri** (`logs/province_integration.log`, build CI):
- clic veri su Padova e Lubiana;
- `expect-state VEN`;
- confinante scelta dal pannello (Gorenjska) e con la tastiera (Maiusc+Tab, Invio: Carinzia);
- tooltip delle righe;
- `ui probe-hud`: 48 elementi, pannello compreso, **0 eventi arrivati alla mappa**;
- clic sulla minimappa con la selezione conservata;
- Esc, poi deselezione con un clic sul mare;
- menu «Livelli» e tasti P/O;
- il registro nasconde il pannello e lo restituisce;
- «Apri lo Stato» con i due pannelli insieme sopra 1600 unità e uno solo al 150 %;
- un esercito selezionato nasconde il pannello, che torna con Esc.

**Regressioni** (`logs/regression_*.log`): integrazione HUD della 2.5 a 1920×1080 e a 1280×720 al 150 %, sonda delle
superfici native e minimappa della 2.4, modalità sviluppatore, pausa, menu e scene della 2.3. Tutte senza errori.

## H. Visual QA

- **Immagini prodotte**: 336 del gioco vero (14 viste × 6 risoluzioni × 4 scale), più 4 «prima». Tutte le 24 esecuzioni
  senza errori di script (`logs/shots/`).
- **Esaminate a occhio**:
  - 1280×720 al 150 % e all'85 %;
  - 1366×768 al 125 %;
  - 1600×900 al 125 %;
  - 1920×1080 al 100 %;
  - 2560×1440 al 100 e 150 %;
  - 3840×2160 al 150 %.
- **Corretti dopo l'esame**:
  - pannello schiacciato fra barra e minimappa sotto 1600 unità → a destra a tutta altezza;
  - tooltip della provincia rimasto sulla mappa quando il puntatore lascia la finestra → l'uscita del puntatore lo
    toglie, anche ai componenti;
  - tooltip dei componenti sopra il pannello nelle immagini → stessa correzione.
- **Valutazione**:
  - **allineamenti**: colonne etichetta/valore regolari, icone d'oro allineate alla prima riga;
  - **gerarchia**: titolo IM FELL, sezioni in grassetto oro con filetto, valori chiari, note secondarie;
  - **contrasto**: testo su `surface.primary` come la cornice della 2.5;
  - **densità**: 4–6 righe per sezione, il resto scorre;
  - **sovrapposizioni**: il selettore delle mappe, i toast e il compasso si spostano accanto al pannello a destra;
  - **confinanti**: visibili sulla mappa senza coprire i nomi.
- **Problemi residui**:
  - **tooltip a 1366 e 1600 con scala 125–150 %**: nelle immagini della vista 4 il punto fisso dello script cade sul
    selettore delle mappe, quindi si vede il suo tooltip e non quello della provincia. Il tooltip della provincia è
    verificato alle altre misure e dall'integrazione;
  - **2560×1440 e 3840×2160**: in finestra nascosta la densità dello schermo è 1 e l'interfaccia vi appare piccola, come
    da scala unica. La resa a 4K con densità 2 non è verificata.

## I. Performance

Stessa macchina (Intel UHD 770), 1920×1080, Release, `--no-vsync`, 200 fotogrammi, `scripts/s26_bench.txt`. «Prima» =
build della 2.5.

| Scena | Prima: media / p95 ms | Dopo 1 | Dopo 2 | Memoria prima → dopo (MB) |
|---|---|---|---|---|
| world_political | 42,02 / 48,58 | 39,89 / 43,27 | 39,75 / 44,13 | 958 → 958 |
| europe_political | 33,97 / 39,60 | 32,08 / 36,10 | 32,27 / 38,42 | 870 → 870 |
| close_political | 32,39 / 37,30 | 31,14 / 35,85 | 31,24 / 35,71 | 907 → 914–915 |
| europe_physical | 22,94 / 27,65 | 21,74 / 25,68 | 23,98 / 27,98 | 928 → 933–938 |
| close_selected (prima: pannello della nazione; dopo: pannello della provincia) | 37,04 / 45,52 | 32,23 / 36,85 | 36,48 / 44,84 | 962 → 958–985 |
| europe_hover_tooltip | 36,86 / 42,20 | 33,37 / 37,83 | 34,82 / 40,00 | 967 → 1.052–1.060 |

Parti misurate (CPU):

| Parte | Prima | Dopo |
|---|---|---|
| Pannello aperto al clic su una provincia | pannello della nazione 3,0–3,1 ms per fotogramma | pannello della provincia 0,14–0,16 ms (p95 0,19–0,29) |
| Costruzione del modello della provincia | — | 4,0–7,0 ms, una volta per provincia, giorno o voce di registro nuova (comprende la prima lettura dei dati ambientali) |
| Tooltip della mappa | 0,007 / 0,009 ms | 0,006–0,008 / 0,008–0,011 ms |
| Invio del passaggio della mappa (contorni delle 6 confinanti compresi) | 0,072 ms | 0,054–0,062 ms |
| Cornice della HUD | 0,55–0,65 ms | 0,52–0,67 ms |

Nessuna scena è più lenta. La differenza a favore del «dopo» nelle scene senza selezione è dello stesso ordine della
variabilità della macchina, e non la attribuisco alla fase. Nella scena con la provincia selezionata il guadagno è reale
e spiegato: al posto del pannello della nazione (3 ms di CPU) c'è quello della provincia (0,15 ms). Selezione, contorni
delle confinanti e tooltip non aggiungono un costo misurabile alla mappa. Allocazioni nel ciclo: i contorni delle
confinanti riusano un vettore membro; il modello si ricostruisce solo quando qualcosa cambia.

## J. Riserve

| Priorità | Riserva |
|---|---|
| Media | Cultura, religione e popolazione per provincia non esistono nei dati del 1444: il pannello lo dice. Servono dati (o la revisione della licenza di HYDE 3.3) prima di una mappa culturale o della popolazione |
| Media | Resa a 200 % e su schermi ad alta densità non verificata a occhio (manca uno schermo a densità 2); schermo intero visibile ancora non dimostrato (riserva della 2.4–2.5) |
| Bassa | Pannelli di sviluppo (F3, legende di revisione, diagnostica, mari) ancora sulla densità dello schermo |
| Bassa | Il pannello della nazione nativo non è ancora sui componenti (lo è con `--ui-components`); la sua scheda «Provincia» ripete in parte il nuovo pannello |
| Bassa | Vista 4 a 1366 e 1600 con scala 125–150 %: il tooltip ripreso è quello del selettore delle mappe (sezione H) |
| Bassa | Memoria privata: nella scena con il tooltip +84–92 MB rispetto a prima, non attribuita. La misura passo per passo (`bench/memory_steps.log`) non mostra crescita né alla selezione, né al caricamento dei dati ambientali, né al passaggio del mouse |

## K. Valutazione finale

- Il giocatore ora sceglie una provincia sulla mappa e ne legge subito:
  - di chi è, chi la controlla, se è occupata (in parole);
  - che cosa rende, chi c'è dentro;
  - su che terreno sta e chi le confina, potendo passare alle vicine dal pannello.
- Tutto è costruito sui sistemi esistenti: router, LayerStack, `side_panel`, tooltip, renderer, nessuna struttura
  parallela.
- Ogni valore viene dai dati; le assenze sono dette.
- La riserva della scala è chiusa per i pannelli del giocatore.
- Restano limiti di dati (cultura, popolazione) e di verifica su schermi ad alta densità, non di implementazione.

## L. Prossimo passo (2.7, non iniziata)

- Portare il pannello della nazione sui componenti come predefinito, togliendo la scheda «Provincia» ripetuta.
- Decidere sulla licenza di HYDE 3.3 e sui dati culturali per provincia prima di nuove mappe.
- Verificare l'interfaccia su uno schermo a densità 2 e in schermo intero.
- Portare sulla scala unica anche i pannelli di sviluppo.
