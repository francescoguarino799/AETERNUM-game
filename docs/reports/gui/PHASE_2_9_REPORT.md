# Fase 2.9 — Map Mode Selector, Heraldry & Visual Refinement: rapporto

Documenti: [audit](PHASE_2_9_AUDIT.md), [piano](PHASE_2_9_PLAN.md), [araldica](PHASE_2_9_HERALDRY.md). Artefatti:
[artifacts/phase-2.9/](../../../artifacts/phase-2.9/README.md).

## A. Stato della fase

**COMPLETATA CON RISERVE** (sezione K). Il repository resta su `main` a `68796ca`: nessun commit, nessun push, nessun cambio
di ramo. Il lavoro locale è intatto; il numero di voci di `git status` è nella sezione H.

## B. Audit

[PHASE_2_9_AUDIT.md](PHASE_2_9_AUDIT.md).
- **Selettore**: nativo, 5 quadrati senza focus né Tab; mancavano le icone di montagna, del tempo e di una religione
  neutra.
- **Bandiere a colore della 2.8**: Stati senza simbolo nel registro, non errori del loader.
- **Difetto della 2.8**: per le guerre dello scenario il pannello diceva «dichiarata da te» e una data che i dati non
  hanno.
- **Pannello della nazione**: il modello era ricostruito dalla simulazione a ogni fotogramma.

## C. Selettore delle mappe

- Migrato sui componenti: `draw_map_lens` (`src/app/thematic_ui.cpp`), geometria pura `game::map_lens_layout`
  (`src/game/hud_chrome.*`). La vecchia `game::map_lens_boxes` è rimossa e il suo test riscritto.
- **Modalità**: le stesse 5 di prima.

  | Modalità | Icona | Tasto |
  |---|---|---|
  | Politica | `flag` | 2 |
  | Economia (con mercati e collegamenti commerciali, che non sono una modalità a sé) | `coins` | 7 |
  | Religione | `aeternum-sanctuary`, originale | 8 |
  | Evoluzione | `history` | 9 |
  | Fisica | `mountain` | 1 |

  Le modalità di sviluppo (tasti 3–6, `--debug`) restano fuori, come prima. Nessuna modalità aggiunta o tolta.
- **Comportamento**: ogni pulsante esegue `run_command("map.mode.…")`, lo stesso percorso dei tasti. Legenda, colori,
  evidenziazione e renderer seguono la modalità in un solo punto (`apply_mode`).
- **Aspetto**:
  - icona e nome; la modalità attiva ha il pulsante pieno, una barra dorata verso la mappa e il nome in oro e grassetto;
  - suggerimento con nome, «(attiva)», descrizione e tasto;
  - sotto 576 unità logiche d'altezza (1280×720 a 150 %), solo icone di 44 unità.
- **Tastiera**: Tab, Invio, frecce su e giù (scelgono la modalità vicina), anello del focus e suggerimento senza mouse;
  nessun clic passa alla mappa.
- **Prove**:
  - `s29_lens.txt`, a 1600×900 e 1280×720 150 %: mouse, tasti 1/2/7/8/9, Tab, Invio, frecce. Dopo ogni passo `lens N`
    verifica modalità e legenda (per esempio Economia → «Sviluppo economico delle province», Religione → «Religione della
    corte del titolare»).
  - `ui probe-hud`: 0 eventi arrivati alla mappa.
  - `MapModes.SelectorStandsClearOfTheOtherControls`: 6 misure × 85/100/125/150/200 %. Il selettore resta nella finestra,
    non tocca minimappa, colonna né bussola (dalla misura minima dei token), ha nomi da 1280×720 125 %, bersagli da almeno
    44 unità, e sta accanto a un pannello aperto.

## D. Araldica

[PHASE_2_9_HERALDRY.md](PHASE_2_9_HERALDRY.md), inventario nel gioco in `artifacts/phase-2.9/heraldry/`.
- **300 nazioni**, 112 con un simbolo mostrato (49 stemmi, 49 bandiere, 11 insegne, 3 sigilli); 188 senza, col motivo.
- **Caricamento**: 112 texture su 112, 0 errori, nessuna immagine caricata due volte (112 file, 112 texture).
- `aeternum_heraldry check`: 140 immagini decodificate, 0 errori, 4 avvisi preesistenti (sezione K).
- **Correzioni**: nessun errore di mappatura o caricamento trovato. Il «problema» della 2.8 era l'assenza di simboli.
- **Ricerca nuova**: 9 Stati in guerra nel 1444 mai cercati su Commons.
  - **1 accettato**: le armi Attendolo Sforza (`File:CoA Sforza.svg`, CC BY-SA 3.0, concessione del 1401 citata dalla
    fonte) per il dominio di Francesco Sforza nella Marca.
  - 13 immagini scartate con motivo (successive, moderne, senza fonte, attribuzione incerta), registrate in
    `review.js`.
- Pipeline riproducibile offline. Nessuno stemma inventato, nessuno spostato da un altro Stato.

## E. Guerre

- **Prova reale, nessuna fixture**: l'Impero ottomano giocato, dopo 300 giorni della partita dal 1444, in guerra con
  Karaman, i Castriota e l'Ungheria (guerre dello scenario).
  - Il pannello mostra i tre fronti con bandiere, obiettivo «motivo non documentato», punteggi negoziali −4, +1 e −8.
  - Province occupate dai nemici: 6 da Karaman, 8 dall'Ungheria, con il collegamento alla scheda Guerra.
  - Immagini a 1920×1080 100 %, 1280×720 150 % e 3840×2160 150 % (`screens/war/`), anche scorse e con la scheda Guerra
    del pannello.
  - Prova di passaggio con la Francia (in guerra con l'Inghilterra).
- **Corretto un difetto della 2.8**: per una guerra dello scenario la simulazione apre il registro con il motivo
  `unstated`; il suo primo Stato è l'ordine dei dati e la data è quella dell'apertura del registro. Ora
  `WarFront::declared_known` è falso e il pannello dice «guerra dello scenario: chi l'ha dichiarata e quando non è
  registrato». Nessun cambio a `src/sim/`.
- **Test** (`WarOverview.*`): Stato in guerra e in pace, più nemici, più province occupate, assedi, registro assente,
  registro `unstated`.
- **Limiti**: nella prova reale nessuna battaglia vinta dallo Stato governato. Battaglie e assedi suoi restano provati
  dai test.

## F. Pannello della nazione

**Profilazione** (Release, 1920×1080, due esecuzioni, `bench … panel parts`, ms per fotogramma):

| Parte | Panoramica | Economia | Politica | Guerra |
|---|---|---|---|---|
| Modello in tutto (dalla simulazione) | 2,09–2,27 | 2,24–2,33 | 2,19–2,28 | 2,22–2,32 |
| · scheda Economia | 0,82–0,87 | 0,87–0,91 | 0,89 | 0,88–0,94 |
| · scheda Politica | 0,66–0,74 | 0,73–0,75 | 0,66–0,73 | 0,70–0,72 |
| · scheda Commercio | 0,42–0,44 | 0,43–0,46 | 0,43–0,44 | 0,44–0,45 |
| · base, guerra, corte, diplomazia, simbolo | 0,2 | 0,2 | 0,2 | 0,2 |
| Intestazione | 0,19–0,21 | 0,05–0,06 | 0,05 | 0,05 |
| Misura della pagina | 0,09 | 0,41–0,44 | 0,55–0,58 | 0,08 |
| Disegno della pagina | 0,10 | 0,46 | 0,58–0,62 | 1,36–1,40 |

Il modello era il 65–85 % del costo, ricostruito a ogni fotogramma anche a gioco fermo.

**Cache implementata** del modello di presentazione (non dei dati della simulazione):
- `game::CardModelCache` e `CardModelKey` (`src/game/state_card.hpp`).
- La chiave: sessione, giorni simulati, righe del log, Stato governato, provincia e titolare scelti, persona in
  evidenza, intervallo dei grafici, `card_revision_`.
- `card_revision_` avanza con ogni azione dell'interfaccia: pulsanti del pannello, esercito, percorsi, cambi di
  titolare, `action` degli script.
- **Età massima 250 ms**: un cambiamento arrivato per una via fuori dalla chiave si vede comunque entro un quarto di
  secondo.
- Impaginazione, scala, dimensioni della finestra e scheda non sono nella chiave: la pagina si impagina a ogni fotogramma.
- **Freschezza**: `card check` confronta nel gioco il modello mostrato con uno ricostruito da zero (13.010 caratteri).
  Il controllo è passato in tutti i casi: dopo un'azione reale (fondazione di una compagnia), 3 giorni, la divisione di un
  esercito, un cambio di titolare (Padova a Milano), e alla fine delle misure. Test `CardModelCache.*`: ogni campo della
  chiave e l'età invalidano.
- **Memoria**: una copia della scheda (circa 13 KB di testo).

**Prima/dopo** (CPU del pannello, ms per fotogramma):

| Confronto | Senza cache | Con cache |
|---|---|---|
| Stesso binario, alternate, Panoramica | 3,04 · 3,19 | 0,94 · 0,82 |
| Stesso binario, alternate, Economia | 3,51 · 4,05 | 1,63 · 1,53 |
| Stesso binario, Politica | 3,71 | 1,50 |
| Binario della 2.7 contro il 2.9, alternati, pannello aperto (3 schede) | 2,60–3,25 | 0,47–0,84 |

Risparmio ripetibile del 55–80 %, molto sopra la soglia del 10 % e sopra la variabilità. Le ricostruzioni restano circa 4
al secondo; il p95 resta alto (3–4 ms) nei fotogrammi che ricostruiscono.

## G. Open source

| Risorsa | Provenienza | Licenza | Registri |
|---|---|---|---|
| Icone `mountain`, `history` | `lucide-static` 0.460.0, la release già in uso, riscaricata da `registry.npmjs.org`: SHA-256 e SHA-512 uguali a quelle registrate. Le 47 icone precedenti sono rigenerate identiche | ISC (parti da Feather: MIT) | `THIRD_PARTY.md` (nuova impronta di `lucide.json`), `ASSETS_LICENSES.md` |
| Icona `aeternum-sanctuary` | originale del progetto, `tools/ui_design/aeternum_icons.js` → `assets/ui/icons/aeternum.json` | del progetto | `ASSETS_LICENSES.md` |
| `assets/heraldry/sforza_marca/coat_of_arms-dynastic.png` | Wikimedia Commons, `File:CoA Sforza.svg` (Katepanomegas, elementi di Sodacan), miniatura PNG di 250 px | CC BY-SA 3.0, verificata sul file | `assets/heraldry/ATTRIBUTION.md` (generato), la voce generale di `ASSETS_LICENSES.md` vale già per la cartella |

Nessuna dipendenza nuova. HYDE 3.3 non integrato.

## H. Test

- **Nuovi o riscritti**:
  - `UiIconRegistry.OwnIconsAddWithoutTakingALucideName`;
  - `MapModes.SelectorStandsClearOfTheOtherControls` (riscritto per la nuova geometria);
  - `WarOverview.AScenarioWarDoesNotSayWhoDeclaredItNorWhen`;
  - `CardModelCache.EveryChangeOfTheGameOrOfTheChoiceBuildsItAgain`.
- **Modificato**: il banco di `test_ui_components` carica anche le icone del progetto, come il gioco, perché il test dei
  nomi semantici le richiede.
- **Integrazione** (eventi reali, build CI):
  - selettore (`s29_lens.txt`, due misure);
  - cache (`s29_cache.txt`: 9 `card check`);
  - araldica (`s29_heraldry.txt`: 0 errori di caricamento).
- Suite, regressioni 2.3–2.8, test saltati e falliti: sezione «Esiti» in fondo.

## I. Verifica visiva

- **Immagini**: 274 da 28 esecuzioni, tutte con uscita 0.
  - 6 misure × 4 scale × 11 viste: politica, fisica, economia, mercati, religione, evoluzione, selettore col focus da
    tastiera, pannello della nazione, rapporti con gli stemmi, esercito, assedio.
  - La guerra ottomana a 3 misure (3 viste ciascuna).
  - Lo schermo intero in una finestra visibile (1920×1080) con il selettore, la legenda economica e il pannello.
- **Esaminate** a gruppi: tutte le viste a 1280×720 125 % e 150 %, 1366×768 100 % e 85 %, 1920×1080 100 %, 2560×1440 85 % e
  3840×2160 150 %, la guerra a 1920×1080 e 1280×720, lo schermo intero.
- **Difetti trovati e corretti**, con la matrice rifatta da capo:
  - titolo della legenda evolutiva troncato («…dall'inizio della par…»): ora va a capo;
  - sottotitolo dell'assedio troncato e ripetitivo: ora fase e avanzamento;
  - riga vuota sopra i collegamenti «Guerra con …»;
  - «dichiarata da te» per le guerre dello scenario (sezione E).
- **Il selettore**: il santuario si legge come edificio sacro senza simboli di fede, e il nome sotto l'icona è leggibile da
  85 % a 150 %.

## J. Prestazioni

Release, 1920×1080, `--no-vsync`, Intel UHD Graphics 770, OpenGL 3.3.0 – Build 32.0.101.7084, vsync off. In questa
sessione la macchina era più rumorosa che nella 2.8: lo stesso binario della 2.7 ha dato 41–46 ms sulla mappa del mondo,
contro 41–42 nella 2.8.

**CPU, scene della 2.7** (binario 2.7 e 2.9 alternati, due volte; media ms):

| Scena | 2.7 | 2.9 |
|---|---|---|
| world_political | 46,5 · 41,3 | 44,5 · 41,9 |
| europe_political | 40,0 · 34,2 | 38,0 · 32,6 |
| close_political | 39,0 · 37,3 | 32,4 · 33,7 |
| europe_physical | 25,6 · 22,1 | 22,8 · 22,6 |
| close_selected | 35,0 · 33,1 | 35,9 · 35,1 |
| europe_hover_tooltip | 37,5 · 34,6 | 37,0 · 39,7 |
| nation_panel | 41,8 · 38,9 | 36,4 · 37,5 |
| nation_panel_economy | 41,3 · 37,1 | 35,3 · 38,7 |
| nation_panel_politics | 41,3 · 39,3 | 36,1 · 36,4 |
| after_open_close_x5 | 36,2 · 33,7 | 33,8 · 36,3 |

Nessuna regressione oltre il rumore. La CPU del pannello passa da 2,6–3,3 a 0,47–0,84 ms.

**Memoria privata**: dopo cinque aperture del pannello 1.112–1.120 MB con la 2.7, 1.006–1.016 MB con la 2.9; nelle
altre scene uguale o più bassa.

**GPU** (scene della 2.8, due esecuzioni, 0 frame persi su 5.200):
- l'interfaccia costa 0,10 ms senza HUD, 0,17–0,23 ms con la HUD (selettore compreso), 0,46–0,79 ms col pannello della
  nazione;
- nella 2.8 gli stessi valori erano 0,06, 0,13 e 0,44–0,46 ms. La differenza (al più 0,1–0,3 ms) è fra il selettore,
  che ora è un componente, e la variabilità della sessione (la mappa oscillava fra 26 e 32 ms contro 26 stabili nella
  2.8);
- la mappa resta più del 90 % del tempo GPU.

## K. Riserve

| Gravità | Riserva |
|---|---|
| Alta | Densità 2 reale non provata (nessuno schermo disponibile): 200 % solo per geometria |
| Alta | Misure su una sola GPU (Intel integrata); nessuna validazione su altre macchine |
| Media | 188 nazioni senza simbolo (19 delle 28 in guerra nel 1444); nessun simbolo verificato da una persona |
| Media | Il p95 del pannello resta 3–4 ms nei fotogrammi che ricostruiscono il modello (circa 4 al secondo) |
| Media | GPU dell'interfaccia +0,1–0,3 ms rispetto alla 2.8, in una sessione rumorosa: da rimisurare a macchina ferma |
| Bassa | Il sottotitolo dell'assedio si tronca a 1280×720 150 % con le fasi dai nomi lunghi: ripete la riga «Fase» sotto, ed è intero nel suggerimento |
| Bassa | I toast d'avviso mostrano identificativi grezzi delle province (`srb_podunavski`): testo del log della simulazione, preesistente, non toccato (`src/sim/`) |
| Bassa | Avvisi araldici preesistenti: due coppie di immagini identiche fra entità, un autore mancante, un elemento Wikidata condiviso |
| Bassa | Il binario della 2.8 non è stato conservato: il confronto è col binario della 2.7, che la 2.8 aveva misurato uguale |

## L. Valutazione finale

Il selettore è coerente con il resto dell'interfaccia e accessibile; le modalità e le legende non sono cambiate. L'araldica
è verificata nel gioco, Stato per Stato: nessun errore di caricamento, un simbolo in più con fonte e licenza, nessuno
inventato. La guerra dello Stato governato è vista in una partita reale, e la verifica ha fatto emergere un dato non
fondato della 2.8, ora corretto. Il costo del pannello è profilato; la cache è giustificata dalle misure e controllata
contro i dati vecchi.

## M. Prossima fase (proposte per la 3.0, non iniziata)

- Testi della simulazione con i nomi delle province invece degli identificativi (log e avvisi).
- Una revisione umana dei simboli araldici candidati, e la ricerca per gli Stati in guerra rimasti senza simbolo.
- La misura su un'altra GPU e su uno schermo a densità 2.
- Cache dell'impaginazione per la scheda Guerra, il cui disegno (1,4 ms) è il più caro.

## Esiti

**Build pulite** (`--clean-first`, clang con `-Werror`): CI e Release con uscita 0. I 7 avvisi sono delle dipendenze; la
sola riga «error» è il nome del file `SDL_error.c`.

**Suite complete**, eseguite una per volta:

| Build | Superati | Saltati | Falliti | Tempo |
|---|---|---|---|---|
| CI | 1428 | 1 (GRIB, come sempre) | 0 | 498 s |
| Release | 1428 | 1 (GRIB) | 0 | 484 s |

I test sono 1429, 3 più della 2.8.

**Integrazione e regressioni 2.3–2.9** (`scripts/regress29.sh`, build CI, finestra nascosta): 18 esecuzioni, **tutte con
uscita 0**:
- selettore a due misure;
- cache del pannello;
- araldica;
- integrazione della 2.8 a due misure;
- pannello della nazione 2.7 a due misure;
- provincia 2.6;
- HUD 2.5 a due misure;
- sonda dell'input e minimappa 2.4;
- modalità sviluppatore 2.3 (con e senza `--debug`), pausa, menu, scene.

Il riepilogo segna «2 failures» per l'araldica, ma è un falso positivo del contatore dello script, che cerca la parola
«failed» e la trova in «0 failed»: i due inventari dicono 112 caricati, 0 errori.

**Stato git alla fine**: `main` a `68796ca`, 372 voci. Le 16 in più rispetto all'inizio (356) sono file nuovi o
modificati di questa fase: sorgenti, test, icone, araldica, documenti e artefatti.
