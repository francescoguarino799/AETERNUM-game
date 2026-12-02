# Fase 2.10 — Heraldic Research, War Panel Optimization & Historical UI Refinement: resoconto

Esito: **COMPLETATA CON RISERVE**. Stato del repository: `main` a `68796ca`, nessun commit, nessun push, nessun cambio di
branch; le modifiche locali delle fasi precedenti sono conservate. `src/sim/` non è toccato. Documenti della fase:
[audit](PHASE_2_10_AUDIT.md), [piano](PHASE_2_10_PLAN.md), [revisione araldica](PHASE_2_10_HERALDRY_REVIEW.md).
Prove in `artifacts/phase-2.10/` (`scripts/`, `logs/`, `bench/`, `screens/`, `heraldry/`).

## A. Sintesi

| Obiettivo | Esito |
|---|---|
| Ricerca araldica | tutti gli Stati senza simbolo cercati su Commons (145); 15 simboli nuovi con fonte e licenza; 112 → **127** nazioni con simbolo; inventario A–D, autori mancanti risolti, sistema di revisione umana provato |
| Scheda Guerra | causa trovata (`FontAtlas::ellipsize` quadratico); disegno della pagina **1,88–2,16 → 0,58–0,61 ms**; nessuna cache nuova |
| Id delle province nei messaggi | nomi nei toast, nell'avviso sulla mappa, nell'anteprima dei messaggi, nel registro e nel pannello; log, casella e salvataggi invariati |
| Sottotitolo dell'assedio | tolto il doppione; titoli, sottotitoli e intestazioni della colonna vanno a capo; esaminato alle quattro misure |
| Hardware aggiuntivo | **non disponibile**: una sola GPU e un solo schermo a densità 1; script riproducibile per un'altra macchina |
| Test | nuovi test per testo, nomi, araldica; suite e regressioni: sezione H |

## B. Araldica

Dettaglio in [PHASE_2_10_HERALDRY_REVIEW.md](PHASE_2_10_HERALDRY_REVIEW.md).

- **Inventario** di tutti i 155 simboli (`data/heraldry/review_inventory.{json,csv}`, `scripts/heraldry/review_inventory.js`):
  autore, fonte, URL, periodo, licenza, modifiche, classe documentaria A–D. Simbolo principale: A 2, B 46, C 10, D 69.
- **Doppioni**: Austria/Austria Anteriore e Bisanzio/Morea restano, voluti e motivati. **Elemento Wikidata condiviso**
  (Kalmar) spiegato: viene dal dataset, non produce simboli sbagliati. **Autori mancanti**: 12 file, ora accreditati al
  primo caricatore, dichiarato come tale (`scripts/heraldry/uploaders.js`, `data/heraldry/uploaders.json`).
- **Ricerca**: 145 Stati cercati, 1.866 file trovati; 15 accettati (4 classe B, 11 classe D), 171 scartati con motivo.
  Fra i 28 Stati in guerra nel 1444 restano senza simbolo gli stessi 19: nessun candidato reggeva le regole.
- **Revisione umana**: `data/heraldry/human_review.json` (vuoto), letto da `build.js` (`--human-review=FILE`); solo
  revisori `person:` o `github:`; provato su un campione separato. Pagina `artifacts/phase-2.10/heraldry/review.html`.
- Commons: licenza letta per ogni file (PD, CC0, CC BY, CC BY-SA); nessuna licenza incerta, nessuno stemma generato.
  Met Open Access ed Europeana non interrogati.
- Pipeline riproducibile senza rete (`build.js --offline --check`: 3 file identici); `aeternum_heraldry check`: 0 errori,
  3 avvisi noti.
- Durante la ricerca l'API di Commons ha risposto una volta con un errore invece dei risultati: `search.js` ora ritenta
  quelle risposte come le richieste fallite.

## C. Scheda Guerra

Profilo (Impero ottomano dopo 300 giorni, tre guerre; `bench`, righe `panel parts`, `panel percentiles`,
`war tab model parts`):

- **disegno della pagina** 1,83 ms contro 0,38 ms per l'impaginazione: le azioni sono pulsanti con frasi intere, e
  `ui::button` le accorciava con `FontAtlas::ellipsize`, che toglieva una lettera alla volta e rimisurava tutto il testo
  (O(n²) per pulsante, a ogni fotogramma);
- **modello** (dalla simulazione): ~4,7 ms per ricostruire la parte Guerra (negoziato 2,1, guerre e occupazioni 1,3–1,5,
  trono 1,2–1,3), già riusato dalla cache della 2.9 (ricostruito ~4 volte al secondo).

Correzione: `ellipsize` misura una volta le larghezze dei prefissi, nello stesso ordine di `measure` (crenatura e
spaziatura comprese), e prende il prefisso più lungo che entra con i puntini. Stesso risultato del vecchio algoritmo su
oltre 800 casi (`UiText.EllipsizeInOnePassGivesTheSameTextAsMeasuringEveryPrefix`). Una cache dell'impaginazione non serve:
il guadagno supera il 15 % richiesto senza dati da invalidare.

| Misura (ms) | 2.9, giro 1 · 2 | 2.10, giro 1 · 2 |
|---|---|---|
| Disegno della pagina, scheda Guerra | 1,877 · 2,158 | **0,575 · 0,611** (p50 0,63–0,65, p95 0,80–0,83) |
| CPU del pannello, scheda Guerra (media) | 4,71 · 5,78 | 3,37 · 3,72 |
| Intestazione, panoramica | 0,985 · 0,947 | 0,826 · 0,689 |
| Colonna di guerra a sinistra | 0,755 · 0,935 | 0,862 · 0,877 |

Binari alternati (2.9 conservato all'inizio della fase), `artifacts/phase-2.10/bench/intel_uhd770/war_*_alt*.log`. Il
p95 del pannello (14–17 ms) è il fotogramma che ricostruisce il modello: invariato, è la simulazione (riserva).

## D. Identificativi delle province

`game::PlaceNames` (`src/game/place_names.*`) da `world::WorldMap::provinces`: sostituisce solo **parole intere**
`[a-z0-9_]` che sono un id del mondo. Collegato a toast, avviso sulla mappa, anteprima dei messaggi e tooltip, righe del
registro, pannello della nazione (righe, sezioni, azioni, grafici). Il log della simulazione, la casella dei messaggi e i
salvataggi restano con gli id. Nel gioco: «5 aprile 1444: Podunavlje occupata da Regno d'Ungheria»; un id sconosciuto
(`srb_ignota`) resta com'è (`integration_2_10*.log`). Test `PlaceNames.IdsBecomeNamesOnlyAsWholeWords`: id noto, più id,
nome accentato, nome con spazio, id prefisso di un altro, id sconosciuto, parti di parola, testo senza id, testo vuoto,
mappa vuota. Le stringhe del codice contengono solo 7 parole che sono id (aosta, torino, nizza, como, verona, padova,
venezia), tutte province vere: nessuna parola italiana viene scambiata.

## E. Assedio e colonna sinistra

Il sottotitolo «fase · avanzamento N%» ripeteva le righe sotto: tolto. Titoli e sottotitoli di registro, esercito e
guerra vanno a capo (IM FELL e Source Sans); le intestazioni dei lati di battaglia e assedio vanno a capo accanto
all'emblema. Esaminato a 1280×720 150 %, 1366×768 125 %, 1920×1080 100 %, 2560×1440 150 %: niente troncato, niente
ripetuto.

## F. Prestazioni e hardware

Una sola macchina: Intel UHD Graphics 770, driver 32.0.101.7084, OpenGL 3.3.0 – Build 32.0.101.7084, schermo
1920×1080 a densità 1. **Nessuna misura su altra GPU, nessuna a densità 2**: non è possibile qui. Per un'altra macchina:
`EXE=… OUT=artifacts/phase-2.10/bench/<macchina> BEFORE=<binario precedente> bash artifacts/phase-2.10/scripts/bench210.sh`
(condizioni fisse, ogni log inizia con GPU, driver e OpenGL).

GPU, scene 1–11, due giri (200 fotogrammi ciascuna, `--no-vsync`, tutti misurati):

| Scena | Frame GPU (ms) | Mappa | Interfaccia |
|---|---|---|---|
| g01 mappa senza HUD | 33,5 · 35,3 | 30,5 · 32,1 | 0,15 · 0,18 |
| g02 mappa con HUD | 33,5 · 36,3 | 30,5 · 33,0 | 0,23 · 0,24 |
| g03 pannello, scheda Guerra | 43,1 · 42,6 | 39,1 · 38,4 | 0,66 · 0,77 |
| g04 pannello della provincia | 37,9 · 36,8 | 34,4 · 33,2 | 0,43 · 0,52 |
| g05 una guerra | 33,3 · 29,9 | 30,0 · 27,0 | 0,46 · 0,33 |
| g06 più guerre con assedio | 36,3 · 35,0 | 32,7 · 31,6 | 0,58 · 0,55 |
| g07 battaglia | 35,4 · 36,8 | 32,2 · 33,5 | 0,50 · 0,52 |
| g08 registro | 35,2 · 34,9 | 31,9 · 31,5 | 0,51 · 0,54 |
| g09 esercito | 34,6 · 35,6 | 31,4 · 32,3 | 0,34 · 0,38 |
| g10 mappa economica | 33,9 · 33,1 | 30,7 · 30,1 | 0,32 · 0,29 |
| g11 tooltip | 38,2 · 34,3 | 34,8 · 31,1 | 0,22 · 0,22 |

La mappa resta il 90 % del tempo GPU; l'interfaccia sta fra 0,15 e 0,8 ms, come nella 2.9.

## G. Immagini (QA visivo)

`artifacts/phase-2.10/screens/`, da partite reali (Impero ottomano, Venezia, Francia) alle quattro misure, più lo
schermo intero in una finestra davvero visibile. Esaminate una per una:

| # | Vista | File |
|---|---|---|
| 1 | Pannello con emblema (Venezia; Ferrara, simbolo nuovo) | `nation/*_01_emblem`, `*_01b_new_emblem_ferrara` |
| 2 | Pannello senza simbolo (Ungheria) | `nation/*_02_no_symbol` |
| 3 | Relazioni con emblemi (Impero ottomano) | `nation/*_03b_relations_ottoman` |
| 4 | Stati in guerra nel 1444, scheda Guerra | `war/*_04_war_tab` |
| 5 | Stato in guerra senza emblema (Ungheria, col suo colore) | `war/*_07_several_wars` |
| 6 | Una guerra (Francia) | `war/*_06_one_war` |
| 7 | Più guerre | `war/*_07_several_wars` |
| 8 | Assedi | `war/*_08_siege_toasts` |
| 9 | Battaglia | `war/*_09_battle` |
| 10 | Sottotitolo dell'assedio corretto | `war/*_08_siege_toasts` |
| 11 | Toast con nome di provincia | `war/*_08_siege_toasts` |
| 12 | Toast senza provincia | `toasts/*_12_toast_no_province` |
| 13 | Registro con i luoghi per nome | `journal/*_13_journal_names` |
| 14–15 | 1280×720 150 %, 1920×1080 100 % | prefissi `1280x720_150_`, `1920x1080_100_` |
| 16 | Schermo intero | `fullscreen/visible_fullscreen_wars` |

## H. Test

Eseguiti, con i log in `artifacts/phase-2.10/logs/`:

| Prova | Esito |
|---|---|
| Build CI pulita (Clang, `-Werror`) | 0 errori; 7 avvisi, tutti nel codice di terze parti (SDL3, googletest), come nella 2.9 |
| Suite CI | **1431 passati, 1 saltato** (campione GRIB assente), 1432 in tutto |
| Build Release pulita e suite Release | stessi numeri: 1431 passati, 1 saltato |
| Test nuovi | `UiText.EllipsizeInOnePass…` (oltre 800 casi), `PlaceNames.IdsBecomeNamesOnlyAsWholeWords`, `HeraldryReview.EverySymbolShown…` (127 mostrati, 155 simboli) |
| Integrazione 2.10 (`s210_integration.txt`) a 1920×1080 e 1280×720 150 % | uscita 0; toast con i nomi, id sconosciuto intatto; `card check` uguale al modello costruito da zero; inventario araldico nel gioco: **127 simboli caricati, 0 falliti** |
| Integrazione 2.9 (selettore a due misure, cache, araldica) | uscita 0, nessun errore |
| Regressioni 2.8, 2.7 (due misure), 2.6, 2.5 (due misure), 2.4 (input, minimappa), 2.3 (sviluppo, pausa, menu, scene) | 20 esecuzioni su 20 con uscita 0, nessun errore (`regress210_driver.log`; le righe «0 failed» dell'inventario non sono errori: lo script ora non le conta) |
| Pipeline araldica | `build.js --offline --check` riproducibile; `aeternum_heraldry check`: 0 errori; revisione umana provata su un campione |

Le regressioni sono state eseguite prima dell'ultima ricostruzione del registro araldico; dopo di essa sono stati
ripetuti la suite completa, l'integrazione della 2.10 e le immagini dei pannelli.

## I. File

| File | Che cosa |
|---|---|
| `src/render/font.cpp` | `ellipsize` in un passaggio |
| `src/game/place_names.{hpp,cpp}` | nomi dei luoghi nei testi letti |
| `src/app/{application,hud_ui,left_panels,panel_ui,editor_mode}.cpp`, `application.hpp` | collegamento dei nomi; colonna a capo; righe di `bench` |
| `src/game/war_card.{hpp,cpp}`, `economy_card.cpp` | tempi per sezione della scheda Guerra (diagnostica) |
| `scripts/heraldry/{review_inventory,uploaders,triage}.js` | inventario, autori, primo filtro |
| `scripts/heraldry/{build,search,review}.js` | revisione umana, ritentativi di Commons, decisioni della fase |
| `data/heraldry/{heraldry,commons_snapshot,report,inventory,review_inventory,uploaders,human_review}.*` | registro e inventari |
| `assets/heraldry/<15 entità>/`, `assets/heraldry/ATTRIBUTION.md` | immagini nuove e attribuzioni (generate) |
| `tests/test_{ui_components,hud_chrome,heraldry}.cpp` | test nuovi |
| `docs/{interface,editor,heraldry}.md`, `ROADMAP.md`, `ASSETS_LICENSES.md` | documentazione |

## J. Riserve

| Gravità | Riserva |
|---|---|
| Alta | Nessuna misura su un'altra GPU né a densità 2 (hardware non disponibile); script pronto |
| Media | 173 nazioni senza simbolo, fra cui 19 dei 28 Stati in guerra nel 1444; nessun simbolo approvato da una persona |
| Media | 11 dei 15 simboli nuovi sono di classe D (senza data nel file o anteriori) |
| Media | Il p95 del pannello resta 14–17 ms nei fotogrammi che ricostruiscono il modello dalla simulazione |
| Bassa | Lo stemma della Serbia (stemmario Wernigeroder, 1486–1492) è un GIF: scartato per formato, da convertire |
| Bassa | Source Sans non ha le lettere vietnamite (Đại Việt diventa «Đ?i Vi?t»): preesistente |
| Bassa | Le etichette lunghe delle azioni e i toast lunghi restano accorciati con «…», interi nel tooltip |
| Bassa | Le righe `war tab model parts` danno l'ultima ricostruzione vista: a pannello chiuso il valore non è significativo |

## K. Valutazione

Il costo della scheda Guerra aveva una causa precisa, corretta senza cache e con lo stesso risultato. I nomi dei luoghi
arrivano al giocatore senza toccare la simulazione. L'araldica è ora cercata per tutti gli Stati, con ogni file deciso e
motivato, e c'è un posto dove una persona può approvare: oggi nessuno l'ha fatto, e il documento lo dice.

## L. Prossima fase (proposte, non iniziata)

- Revisione umana dei 155 simboli, dalla pagina `review.html`.
- Fonti fuori da Commons per i 19 Stati in guerra senza simbolo (stemmari digitalizzati, musei con diritti per oggetto).
- Conversione documentata dei GIF (Serbia) in PNG nella pipeline.
- Un carattere con le lettere vietnamite e le altre fuori da Latin Extended-A.
- Misure su un'altra GPU e su uno schermo a densità 2.
