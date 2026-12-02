# Fase 2.8 — Native UI Migration & Performance Validation: rapporto

Documenti: [audit](PHASE_2_8_AUDIT.md), [piano](PHASE_2_8_PLAN.md). Artefatti: [artifacts/phase-2.8/](../../../artifacts/phase-2.8/README.md).
Stato del repository: `main` a `68796ca`, nessun commit, nessun push, nessun cambio di ramo; il lavoro locale delle fasi
precedenti è intatto (345 voci all'inizio, 356 alla fine: le 11 nuove sono file e cartelle di questa fase).

## A. Stato della fase

**COMPLETATA CON RISERVE** (sezione O). Tutti i pannelli nativi del gioco elencati nell'audit sono sui componenti, tranne il
selettore delle mappe (decisione motivata, sezione H) e gli strumenti di sviluppo che il brief lascia nativi (legende di
revisione, diagnostica e mari; aiuto dell'editor). Le azioni spente sono raggiungibili con la tastiera in ogni pannello. Il
timer GPU funziona sulla macchina di prova; misure prima e dopo senza regressioni.

## B. Audit

[PHASE_2_8_AUDIT.md](PHASE_2_8_AUDIT.md): inventario di 10 percorsi nativi, architettura, funzioni mancanti (azioni spente
fuori dall'ordine di Tab, registro senza letto/non letto, F3 non a capo, costo GPU non misurato), duplicazioni (due letture
del log, tre troncamenti a mano, `army_panel_click` accanto al router), rischi e strategia.

## C. Registro

`draw_journal_panel` (`src/app/left_panels.cpp`) legge la casella dei messaggi della 2.5 (`game::MessageInbox`): **nessuna
seconda casella**. Da 14 voci troncate a tutto ciò che la casella tiene (500), scorrevole.
- Letto/non letto della sessione: segno dorato, data in grassetto e «nuovo» in parole; clic o Invio segnano letto; ✓ segna
  tutto.
- Filtri dai dati del log (`game::MessageFilter`): Tutti, Non letti, Avvisi (`Notice::warning`), Il tuo Stato
  (`Notice::own`), Mondo. Ognuno conta; uno vuoto è spento col motivo.
- Categoria dal tipo dell'evento (`game::message_category`): Guerra, Esercito, Economia, Diplomazia, Politica, Corte; un tipo
  non elencato è «Altro», non indovinato.
- Collegamento «Apri …» al pannello dello Stato di cui parla il messaggio, quando non è lo Stato governato.
- Prova reale (`logs/integration_ci.log`): 22 messaggi dopo 200 giorni; «Non letti» 22 → clic su una riga → 21; «Segna
  tutti letti» → 0; il collegamento della prima riga apre il pannello dello Sharifato della Mecca (SHR).

## D. Esercito

`army_panel_model` + `draw_army_surface`: **le stesse righe e gli stessi pulsanti** di `draw_army_panel`, calcolati con le
stesse verifiche (`can_enter_quarters`, `can_prepare`, partner, comandanti liberi); un clic chiama **`run_army_action`**,
il percorso di prima. Rimossi `draw_army_panel`, `army_panel_click`, `army_buttons_` (il router prende i clic).
- Un pulsante spento non fa nulla e dice «Non possibile: …» nel suggerimento (prima: un clic mostrava l'avviso).
- «Sciogli» in rosso; descrizione e tasto (Canc, Backspace) nel suggerimento.
- Le righe lunghe vanno a capo (prima erano tagliate).
- La precedenza dell'esercito scelto non cambia (Esc, il pannello della provincia cede ancora).
- Prova reale: ordine verso Verona (`army route`/`confirm`), poi clic su «Ferma» → «Fatto: esercito 74 … si ferma a venezia
  (ordine verso verona revocato)».

## E. Battaglia, assedio e guerre

`war_panel_model` + `draw_war_surface`: battaglia o assedio come prima (stessa scelta da `selected_battle_`,
`selected_siege_` o dall'esercito), con bandiere dal registro araldico e barre del morale e dell'avanzamento. Sotto, **Le tue
guerre** (`game::war_fronts`, `src/game/war_overview.*`), solo da ciò che il gioco registra:
- lati e chi l'ha dichiarata, data, obiettivo e avanzamento (`sim::goal_progress`), Stato difeso;
- **punteggio negoziale del gioco** (`sim::negotiating_score`, lo stesso della scheda Guerra: nessun punteggio inventato);
- battaglie vinte e perdite dal registro della guerra;
- province occupate da una parte e dall'altra, assedi in corso;
- collegamento alla scheda Guerra.

Una guerra dello scenario senza registro lo dice. Prova reale: assedio di Zurigo da parte della Confederazione dopo 200 giorni
(fase «fermo», guarnigione 1.076, assedianti 1.000); Venezia era in pace, quindi la sezione delle guerre non compare nelle
immagini (è provata dal test `WarOverview.FrontsReadTheRecordScoreOccupationsAndSieges`).

## F. Legende

`draw_legend_surface` + legende politica e tematica riscritte: **stessi dati e stesse funzioni di colore** della mappa
(`game::political_color` su uno Stato campione, `thematic_->legend`, `game::market_map`), campioni disegnati come sulla mappa
(rombo della capitale, tratteggio dell'occupazione, mercati e collegamenti su fondo di pergamena: prima i collegamenti scuri
erano quasi invisibili sul fondo scuro). Sopra la minimappa, accanto alla colonna sinistra o al pannello della provincia
quando sono aperti; scorrono; × le nasconde. Le legende di sviluppo (revisione, diagnostica, mari) restano native e solo
con `--debug`, come chiede il brief.

## G. Aiuto F1

`draw_help` costruito da `app::help_groups(shortcuts_, developer)` sulla tabella dei comandi: gruppi Visuale (con le quattro
righe del mouse), Tempo, Partita, Pannelli, Mappe e livelli, Eserciti, Sviluppo (solo `--debug`); tasti in riquadri,
descrizione nel suggerimento; due colonne quando c'è spazio, scorrimento altrimenti. **Esc lo chiude** (primo nell'ordine di
`game.back`), anche F1 e ×. Il test `UiShortcuts.HelpGroupsComeFromTheCommandTable` verifica che ogni comando con tasti
compaia una volta e che i tasti siano quelli della tabella.

## H. Selettore delle mappe

**Non migrato**, deciso nell'audit (§8): è già un'area del router con suggerimento e tasto, e i tasti 1, 2, 7, 8, 9 fanno lo
stesso; le sue icone (montagna, grafico, tempio) non esistono nell'insieme Lucide installato. Migrarlo richiede risorse nuove
o un cambio d'icone: decisione di progetto. Nessuna immagine «selettore migrato» (vista 9 del brief) quindi.

## I. Accessibilità

Nel solo `ui::Context`, nessun sistema parallelo:
- `interact`: un elemento focalizzabile **spento resta nell'ordine di Tab**; non prende il focus da un clic; Invio e Spazio
  non lo attivano (già così).
- `draw_tooltip`: l'elemento col focus visibile mostra subito il suo suggerimento **ancorato sotto di sé** (sopra se non c'è
  posto), con il motivo; **vince l'ultimo input** (`keyboard_last_`): dopo un Tab il suggerimento del focus, dopo un
  movimento del mouse quello sotto il cursore.
- Nelle pagine scorrevoli le azioni **fuori vista** sono comunque registrate (area vuota, nell'ordine di Tab): lo scorrimento
  porta in vista l'elemento col focus. Era un difetto reale trovato dalle immagini a 1280×720 150 % («Unisci» non
  raggiungibile).
- Vale per tutti i pannelli. Prova reale nel pannello della nazione: `ui tab-to card.action.2` (33 Tab) → «Contratto di
  fornitura: seta per 12 mesi | nessun mercato raggiungibile con seta in eccedenza…»; Invio non cambia nulla.
- Test: `UiAccessibility.DisabledActionsAreReachedByTabAndSayWhy`, `UiAccessibility.MouseTooltipWinsOverTheFocusedOne`.

## J. F3

Sui componenti, solo `--debug`: un fatto per riga; `ui::wrap_lines` va a capo agli spazi, poi in un identificativo dopo
`/ _ - . : | , ;`, solo in mancanza fra due lettere; **nulla tagliato, nulla rimpicciolito**, niente più ASCII (accenti
corretti); scorre se le righe non entrano; sta accanto alla colonna sinistra o al pannello della provincia sulla sinistra (le
prime immagini a 1920×1080 mostravano il pannello della provincia sopra F3: corretto e rifatto). Le segnalazioni della
diagnostica non sono più troncate a 96 caratteri. Test `UiAccessibility.WrapLinesKeepsEveryLetterAndBreaksIdsNaturally`.

## K. Timer GPU

`render::GpuTimer` (`src/render/gpu_timer.*`):
- `GL_TIME_ELAPSED` sul frame e `GL_TIMESTAMP` fra le parti: mappe fuori schermo, mappa, etichette ed eserciti, interfaccia.
- Anello di 4 frame. I risultati si leggono solo con `GL_QUERY_RESULT_AVAILABLE`: **nessun `glFinish`, nessuna attesa** nel
  timer. Il `bench` usa `glFinish` fra i frame come prima, per misurare il tempo del frame.
- Un frame non tornato in tempo è scartato e contato.
- Le funzioni delle query sono **facoltative** nel caricatore (`AETERNUM_GL_OPTIONAL_FUNCTIONS`, `gl::has_timer_queries`):
  senza, o con `--no-gpu-timer`, solo CPU.
- Acceso con `--debug`, altrimenti spento; `bench` lo accende per le sue misure.
- Le query sono distrutte prima del contesto.
- Test con query finte (`tests/test_gpu_timer.cpp`, 5): mai una lettura in attesa, scarti contati, nulla emesso se spento o
  non supportato, tutte le query liberate.

## L. Misure

Macchina: Intel UHD Graphics 770, OpenGL 3.3.0 – Build 32.0.101.7084, Release, 1920×1080, scala 100 %, `--no-vsync` (vsync
off confermato da `SDL_GL_GetSwapInterval`), riscaldamento di 20 frame per scena.

**CPU prima/dopo, alternati** (binario della 2.7 copiato prima di ogni modifica; prima, dopo, prima, dopo; frame fra due
`glFinish`, media ms):

| Scena | Prima 1 | Prima 2 | Dopo 1 | Dopo 2 |
|---|---|---|---|---|
| world_political | 40,90 | 39,84 | 39,88 | 40,06 |
| europe_political | 32,57 | 32,33 | 32,26 | 32,54 |
| close_political | 32,07 | 31,16 | 31,76 | 31,62 |
| europe_physical | 22,18 | 21,99 | 22,11 | 21,76 |
| close_selected | 33,42 | 32,34 | 32,56 | 32,03 |
| europe_hover_tooltip | 33,95 | 33,43 | 33,37 | 33,46 |
| nation_panel | 36,64 | 36,34 | 36,08 | 36,65 |
| nation_panel_economy | 36,08 | 35,75 | 35,99 | 36,27 |
| nation_panel_politics | 35,33 | 35,92 | 35,59 | 35,80 |
| after_open_close_x5 | 33,51 | 33,28 | 33,16 | 33,32 |

**Nessuna regressione**: ogni scena «dopo» è dentro la variazione fra le due «prima». Memoria privata uguale o più bassa
(pannello aperto 1.022–1.052 → 1.009–1.020 MB). Con le esecuzioni alternate la deriva della 2.7 (+2–5 ms) non compare: era
della macchina. Nessuna ottimizzazione fatta (il brief la chiede solo davanti a una regressione misurata).

**Scene GPU** (`scripts/s28_gpu.txt`, 3 esecuzioni × 200 frame, 0 frame scartati su 7.800; media ms; p95 entro 0,3 ms
dalla media in ogni scena GPU):

| # | Scena | CPU frame | GPU frame | GPU mappa | GPU interfaccia |
|---|---|---|---|---|---|
| 1 | mappa senza HUD | 31,7–31,8 | 28,08–28,10 | 25,90–25,92 | 0,056 |
| 2 | mappa con HUD | 32,3–32,6 | 28,15–28,16 | 25,90–25,91 | 0,130 |
| 3 | pannello della nazione | 35,4–36,1 | 28,60–28,63 | 26,13–26,14 | 0,44–0,46 |
| 4 | solo intestazione | 35,2–35,4 | 28,58–28,59 | 26,15–26,16 | 0,40 |
| 5 | senza immagine del territorio | 35,7–35,8 | 28,59–28,60 | 26,13 | 0,43 |
| 6 | senza stemma | 35,4–35,9 | 28,62–28,66 | 26,14–26,16 | 0,45–0,47 |
| 7 | senza stemmi dei rapporti | 35,1–36,0 | 28,62–28,63 | 26,13–26,16 | 0,44–0,45 |
| 8 | grafici (Economia) / senza | 35,6–36,7 / 36,2–36,4 | 28,59–28,63 / 28,59–28,65 | 26,11–26,13 | 0,45–0,46 / 0,45–0,47 |
| 9 | pannello della provincia | 32,9–33,2 | 28,40–28,41 | 25,98–26,00 | 0,29 |
| 10 | nazione + suggerimento | 35,7–35,9 | 28,63–28,69 | 26,14–26,18 | 0,46–0,47 |
| 11 | molte sezioni, scorsa (Politica) | 36,6–36,7 | 28,58–28,61 | 26,10–26,13 | 0,44–0,45 |
| — | registro + esercito | 33,4–33,7 | 28,39–28,41 | 25,98–26,00 | 0,29 |

Lettura:
- La GPU è occupata quasi tutta dalla **mappa** (~26 ms); l'interfaccia intera costa meno di 0,5 ms.
- Il pannello della nazione costa ~0,45 ms di GPU in tutto. Per isolamento: immagine del territorio ~0,02 ms; stemma, stemmi
  dei rapporti, grafici e suggerimento dentro il rumore di misura (±0,02 ms).
- Il suo costo è di **CPU**: 2,4–3,4 ms per frame per costruire e impaginare la pagina (`panel CPU` nei log), più 0,3–0,4 ms
  di riproduzione. Questo spiega la riserva K della 2.7: l'aumento del tempo del frame col pannello aperto è CPU, non GPU.
- La colonna sinistra (registro ed esercito) costa 0,32 ms di CPU (p95 0,50) e 0,29 ms di GPU.

## M. Alta densità e misure

- Una sola scala: `hud_.scale` = `ui_->scale()`. I nuovi pannelli lavorano in unità logiche; `ppd` di F3 resta sulla
  densità dello schermo.
- `window status` legge `SDL_GetWindowSize`, `SDL_GetWindowSizeInPixels`, `SDL_GetWindowPixelDensity` e
  `SDL_GetWindowDisplayScale`. Sulla macchina di prova vale densità 1 e scala 1, sia in finestra 1600×900 sia a schermo
  intero 1920×1080 (`logs/shots/fullscreen_visible.log`).
- **Nessuna prova su uno schermo reale a densità 2** (non disponibile): la scala 200 % è provata solo per geometria.
  - `HudChrome.LeftColumnFitsAtEveryResolutionAndScale`: 6 misure × 85/100/125/150/200 %. La colonna resta nella finestra,
    accanto alla colonna di navigazione, sopra la minimappa, larga 320–460 unità, sotto il 60 % della larghezza; le parti
    impilate non superano lo spazio.
  - `HudChrome.FrameFitsAtEveryResolutionAndScale` (2.5) per la cornice.
- Immagini reali: 6 misure × 85/100/125/150 % (125 va al passo dei token), 9 viste ciascuna. `ui panels` controlla in ogni
  esecuzione che nessuna superficie esca dalla finestra (fallirebbe lo script).

## N. Test

- Nuovi:
  - `UiAccessibility` (3);
  - `UiShortcuts.HelpGroupsComeFromTheCommandTable`;
  - `HudMessages` (2: filtri e categorie, liste filtrate col letto);
  - `HudChrome` (2: colonna a tutte le misure, ripartizione);
  - `WarOverview` (1);
  - `GpuTimer` (5).
- Integrazione con eventi reali: `scripts/s28_integration.txt` → `logs/integration_ci.log`, uscita 0.
  - Registro, esercito, assedio, legende, aiuto, Tab sulle azioni spente dell'esercito e della nazione.
  - `ui probe-hud`: 91 elementi, 0 eventi arrivati alla mappa. 35 elementi fuori vista non hanno area e sono saltati.
- Regressioni 2.3–2.7 e suite complete: sezione «Esiti» in fondo.

## O. Riserve

1. **Densità 2 reale non provata** (solo geometria e scale simulate).
2. **Selettore delle mappe nativo** (H).
3. Il pannello della nazione costa 2,4–3,4 ms di CPU per frame: invariato rispetto alla 2.7, quindi nessuna regressione e
   nessuna ottimizzazione. Resta il candidato per una cache dell'impaginazione in una fase futura.
4. Le «guerre dello Stato governato» sono provate da un test e non da un'immagine: con Venezia nei primi 200 giorni non c'è
   una guerra.
5. Le bandiere dell'assedio di Zurigo mostrano il colore dello Stato: lo stemma non è caricato per quegli Stati. È il
   ripiego previsto, non verificato Stato per Stato.
6. Le misure GPU vengono da una sola macchina (Intel integrata) e solo senza vsync.
7. `ui probe-hud` ora salta le aree vuote (elementi fuori vista): è una correzione della sonda, non del gioco. Un'area vuota
   non riceve il mouse.

## P. Valutazione finale e prossima fase

Criteri del brief soddisfatti con le riserve sopra. Fase 2.9 **non avviata**. HYDE 3.3 non integrato.

## Esiti

**Build pulite** (`--clean-first`, clang con `-Werror`): CI e Release uscita 0, nessun avviso nel nostro codice. I 7 avvisi
nei log sono delle dipendenze. La sola riga «error» è il nome del file `SDL_error.c`.

**Suite complete**, eseguite una per volta:

| Build | Superati | Saltati | Falliti | Tempo |
|---|---|---|---|---|
| CI | 1425 | 1 (GRIB) | 0 | 487 s |
| Release | 1425 | 1 (GRIB) | 0 | 483 s |

I test sono 1426, 14 più della 2.7.

**Integrazione e regressioni 2.3–2.8** (`scripts/regress28.sh`, build CI, finestra nascosta): 14 esecuzioni.
- Integrazione 2.8 a 1600×900 e a 1280×720 150 %.
- Pannello della nazione 2.7, alle stesse due misure.
- Provincia 2.6.
- HUD 2.5, a due misure.
- Sonda dell'input 2.4 e minimappa 2.4.
- Modalità sviluppatore 2.3 (con e senza `--debug`), pausa, menu, scene.

Tutte uscita 0, salvo un errore **dello script, non del gioco**, a 1280×720 150 %:
- sotto 1600 unità c'è un solo pannello laterale alla volta, quindi il collegamento del registro, aprendo la nazione, chiude
  il registro;
- l'Esc seguente dello script apriva allora il menu di pausa, e Tab vi restava dentro;
- lo script ora riapre il registro (`journal on`) prima di provare Esc. Rieseguito: uscita 0 a entrambe le misure.
- `ui probe-hud`: 0 eventi arrivati alla mappa (91 e 84 elementi).

**Immagini**: 28 esecuzioni su 28 con uscita 0. 216 viste (24 configurazioni × 9), 6 di F3, 1 a schermo intero visibile:
223 PNG, esaminate a gruppi. Durante l'esame ho trovato e corretto, rifacendo le immagini interessate, due difetti:
- toast sopra il registro;
- F3 sotto il pannello della provincia.

Ho trovato e corretto anche i riquadri dei tasti troppo larghi nell'aiuto.
