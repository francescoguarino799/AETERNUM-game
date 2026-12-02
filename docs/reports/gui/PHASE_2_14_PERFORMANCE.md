# Fase 2.14 — Prestazioni

## 1. Che cosa è stato misurato

`artifacts/phase-2.14/scripts/bench214.sh` usa gli stessi fotogrammi della 2.12 (`s212_panel.txt`): Impero ottomano dopo
300 giorni, tre guerre, pannello della nazione su tre schede, in pausa e in corso, poi chiuso.
- **Condizioni.** 1920×1080 nascosta, scala 100%, `--no-vsync`, 300 fotogrammi per scena.
- **Confronto nello stesso binario Release e nella stessa sessione**, tre giri alternati:
  - **«con animazioni e audio»**: come lo ha il giocatore. Il suono va sul driver «dummy» di SDL: stesso mixer e stesso
    thread, in silenzio;
  - **«senza animazioni né audio»**: «Riduci animazioni» attivo e `--no-audio`, cioè quello che la 2.14 aggiunge, spento.

Log e tabelle sono in `artifacts/phase-2.14/benchmarks/local/` (`summary.md` da `summarize_bench214.js`).

**Una prima misura è stata scartata.** È in `benchmarks/first_run_with_contention/`: durante quei giri compilavo e facevo
girare test e script, e i numeri andavano in direzioni opposte (un giro con un p95 di 54 ms contro 8–9 negli altri). La
misura qui sotto è stata ripetuta con la macchina libera.

## 2. Pannello della nazione (CPU per fotogramma, ms; media di 3 giri)

| Scena | senza animazioni né audio: p50 / p95 / p99 | con animazioni e audio: p50 / p95 / p99 |
|---|---|---|
| ferma, panoramica | 1,36 / 4,39 / 6,79 | 1,12 / 3,26 / 5,59 |
| ferma, Guerra | 1,47 / 6,95 / 7,83 | 1,28 / 6,11 / 6,68 |
| ferma, scheda 5 | 2,09 / 6,12 / 7,69 | 1,78 / 5,08 / 6,42 |
| in corso, Guerra | 3,90 / 8,12 / 8,81 | 2,93 / 7,15 / 7,66 |

## 3. Barra superiore (CPU della cornice, ms)

| Scena | senza: media / p95 / p99 | con: media / p95 / p99 |
|---|---|---|
| in corso, pannello chiuso | 0,79 / 1,91 / 2,76 | 0,74 / 1,70 / 2,75 |
| in corso, Guerra | 0,75 / 1,76 / 2,83 | 0,71 / 1,59 / 2,24 |
| ferma, panoramica | 0,78 / 1,68 / 2,56 | 0,67 / 1,37 / 2,07 |

## 4. Lettura

**Nessuna regressione misurabile.** In ogni scena la versione con animazioni e audio è uguale o un poco più veloce
dell'altra. Non è un guadagno delle animazioni: è la variazione fra i giri, che arriva fino a ±1 ms sul p95 del pannello
(intervalli completi in `summary.md`).

Quello che la 2.14 aggiunge per fotogramma:
- un valore di hover per pulsante, in uno stato che esisteva già;
- due rettangoli per una finestra che compare;
- una chiave in una mappa per superficie aperta;
- il mixer sul thread audio, che con poche voci somma poche centinaia di campioni a buffer.

Con la 2.12.1 (altra sessione, quindi solo un ordine di grandezza):
- p95 del pannello «in corso, Guerra»: 8,15 ms allora, 7,15–8,12 ms ora;
- p99 della barra a pannello chiuso: 2,53 allora, 2,75 ora.

Stesso ordine, dentro il rumore delle sessioni. L'obiettivo «p95 < 8 ms in ogni scena», già dichiarato instabile nella
2.12.1, resta tale: senza le aggiunte della 2.14, la scena in corso dà 8,12.

## 5. Le altre operazioni

| Operazione | Misura |
|---|---|
| Salvataggio di una partita del mondo da 21 MB | 15–60 ms sul thread del gioco (copia e anteprima), circa 1 s su un altro thread (2.13) |
| Caricamento | fase 1 circa 1,0 s su un altro thread; fase 2 150–175 ms sul thread del gioco (2.14) |
| Avvio dell'audio | 12 clip da 5,7 a 103 KB caricate una volta all'avvio (in tutto 565 KB di WAV) |
| Anteprima di uno scenario | una volta per scenario e per sessione, fuori dal disegno |

## 6. Limiti della misura

- **Macchina.** Una sola: Intel UHD 770, la stessa delle fasi precedenti.
- **GPU.** Il tempo della GPU non è stato rimisurato in questa fase: le animazioni aggiungono pochi rettangoli
  all'interfaccia, il cui costo GPU nella 2.12.1 era 0,15–0,61 ms in media.
- **Build misurata.** La misura è stata fatta prima delle ultime correzioni:
  - la barra in alto e la scheda della schermata delle nazioni;
  - due test;
  - due script.

  Nessuna tocca il pannello della nazione o la barra superiore misurati.
