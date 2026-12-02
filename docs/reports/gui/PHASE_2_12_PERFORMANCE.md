# Fase 2.12 — prestazioni: scheda Guerra e barra superiore

## 1. Condizioni

| Voce | Valore |
|---|---|
| CPU | 12th Gen Intel Core i7-12700 |
| Memoria | 15,7 GB |
| GPU | Intel UHD Graphics 770, driver 32.0.101.7084, OpenGL 3.3.0 – Build 32.0.101.7084 (l'unica) |
| Schermi | 1920×1080 e 1680×1050, densità 1 (nessuno schermo a densità 2) |
| Finestra | 1920×1080 nascosta, scala 100 %, `--no-vsync`, seme 1444 |
| Script | `artifacts/phase-2.12/scripts/s212_panel.txt` (gli stessi fotogrammi della 2.11); `bench clock on` a partita in corso: il calendario avanza fra i fotogrammi, non con `wait` |
| Binari | **baseline**: il Release all'inizio della fase 2.12, copiato prima delle modifiche al pannello; **finale**: il Release di oggi; **intero**: il finale con `card cache whole`, il modello come nella 2.10, solo come riferimento |
| Giri | tre, i binari alternati nella stessa sessione (`bench212.sh`); 300 fotogrammi per scena, dopo 20 di riscaldamento |

Log in `artifacts/phase-2.12/benchmarks/local/`, tabella completa in `benchmarks/summary.md`
(`summarize_bench212.js`). Un primo giro, interrotto quando è cambiata la barra, è in `benchmarks/preliminary_run1/`:
non è usato per le conclusioni.

## 2. Profilo della scheda Guerra

Misure su una costruzione, Impero ottomano dopo 300 giorni, tre nemici. Il profilo è stato preso con un blocco temporaneo
in `war_card.cpp`, poi tolto. I tempi per sezione vengono dalle righe `war tab model parts` del banco:

| Sezione | ms | Da che cosa |
|---|---|---|
| guerre e occupazioni (`add_war_tab`) | 1,2–1,4 | `sim::war_score` una volta per guerra; un giro sulle province per le occupazioni |
| trono | 1,1–1,5 | `sim::throne_pressure`: `occupied_share` e `worst_war`, cioè `war_score` per ogni nemico |
| negoziato | 2,0–2,4 | `sim::negotiating_score` (1,3–1,5 per 3 nemici, ancora `war_score`) e `sim::war_resolve` ×2 (0,9–1,1: `occupied_share`, `realm_development`) |
| pace, corona, prigionieri, provincia | < 0,03 | — |

Tutto il costo è in funzioni di `src/sim/` che scorrono **tutte** le province del mondo e cercano lo sviluppo in una mappa
con chiave stringa. In una costruzione lo stesso `war_score` viene ricalcolato 6–9 volte. Il livello di gioco non può
condividere questi risultati senza riscrivere le formule della simulazione: una copia divergerebbe. Né può
riusare il modello oltre i cambi di partita, perché mostrerebbe dati vecchi.

**Fatto nel livello di gioco** (contenuto identico, `card check` uguale):
- `sim::crown_applies` è chiesto una volta sola e prima di `throne_pressure`. Se la corona non è rappresentata,
  `throne_pressure` non viene calcolata: la sua riga non era comunque mostrata.
- Per l'Impero ottomano la corona è rappresentata, quindi il guadagno lì è nullo; vale per gli Stati senza sovrano
  rappresentato.

**Non fatto, perché richiede `src/sim/`** (da autorizzare a parte):
- un indice delle province per titolare e controllore;
- lo sviluppo in un vettore invece che in una mappa con chiave stringa;
- oppure `war_score` e `occupied_share` calcolati una volta per giorno.

Ciascuna di queste toglierebbe il giro su tutte le province da 6–9 chiamate per costruzione.

## 3. Barra superiore a pannello chiuso

- **Causa del p99** (8,7–12,3 ms secondo la sessione). La vista dello Stato governato (`Application::player_view`)
  deve sapere solo quali schede ha il pannello. Per saperlo, ogni 2 s mentre il registro cresce, ricostruiva le 6 parti
  del modello, una per fotogramma. Il fotogramma della parte Guerra (4–5 ms) e quello dell'Economia sono la coda della
  barra.
- **Modifica (livello di gioco e app)**:
  - ogni costruttore di scheda ha ora la sua condizione in una funzione, `game::has_economy_tab`, `has_war_tab`,
    `has_trade_policy_tab`, `has_court_tab`, `has_politics_tab`, ed è l'unica condizione con cui il costruttore aggiunge
    la scheda;
  - la barra costruisce la base (0,03–0,1 ms) e chiede a ogni altra parte i suoi titoli con
    `Application::card_part_titles`, senza costruirla.
- **Dati non vecchi**: i titoli sono calcolati quando servono, come prima (registro cresciuto e 2 s passati, altro
  Stato, vista fresca richiesta); cambia solo che cosa si calcola.
- **Verifiche**:
  - `card check` confronta ora anche i titoli della barra con `build_card`: 34 confronti nelle regressioni e 16 negli
    script delle immagini, tutti uguali;
  - il test `Politics.TheTabPredicatesSayExactlyWhenTheBuildersAddTheirTabs` controlla, per le 300 nazioni del 1444, che
    il predicato dica esattamente quando il costruttore aggiunge la scheda.

## 4. Risultati (media di tre giri; fra parentesi minimo–massimo dei giri)

| Scena | Binario | Pannello p50 | p95 | p99 | massimo | Barra p99 / massimo | Fotogramma p95 / p99 | Giorni |
|---|---|---|---|---|---|---|---|---|
| ferma, panoramica | baseline | 1,11 | 2,31 (1,91–2,99) | 5,21 | 8,00 | 2,27 / 3,78 | 48,7 / 51,5 | 0 |
| ferma, panoramica | finale | 1,12 | 1,98 (1,88–2,02) | 5,80 | 6,92 | 2,55 / 2,69 | 49,0 / 51,3 | 0 |
| ferma, Guerra | baseline | 1,46 | 6,54 (6,39–6,83) | 7,34 | 8,04 | 2,33 / 3,25 | 51,2 / 54,2 | 0 |
| ferma, Guerra | finale | 1,45 | 6,37 (6,34–6,39) | 6,89 | 7,38 | 2,36 / 2,63 | 50,4 / 52,5 | 0 |
| ferma, scheda 5 | baseline | 2,02 | 5,46 (5,39–5,51) | 6,82 | 7,53 | 2,35 / 2,66 | 50,3 / 53,8 | 0 |
| ferma, scheda 5 | finale | 2,01 | 5,46 (5,40–5,51) | 6,57 | 7,30 | 2,31 / 2,61 | 50,3 / 52,3 | 0 |
| **in corso, Guerra** | baseline | 2,41 | **7,11** (6,95–7,19) | 7,44 | 8,27 | 2,51 / 3,00 | 65,8 / 100,4 | 139 |
| **in corso, Guerra** | finale | 2,12 | **7,26** (7,19–7,34) | 7,68 | 9,01 | 2,51 / 2,61 | 61,5 / 92,1 | 135 |
| in corso, Guerra | intero (2.10) | 4,29 | 15,62 | 16,17 | 19,35 | 14,55 / 16,22 | 75,8 / 134,3 | 151 |
| **in corso, pannello chiuso** | baseline | — | — | — | — | **8,70** / 11,26 | 48,1 / 65,3 | 112 |
| **in corso, pannello chiuso** | finale | — | — | — | — | **2,30** / 2,92 | 45,5 / 67,7 | 111 |
| in corso, pannello chiuso | intero (2.10) | — | — | — | — | 13,88 / 16,57 | 47,4 / 73,4 | 111 |

Memoria privata: 958–1008 MB in tutte le varianti. Le differenze fra binari sono dello stesso ordine di quelle fra giri.

| Obiettivo | Risultato |
|---|---|
| Scheda Guerra in corso: p95 −25 % rispetto alla baseline | **non raggiunto**: 7,11 → 7,26 ms (+2 %, dentro il rumore). Il costo è in `src/sim/` (§ 2) |
| Pannello: p95 < 8 ms | raggiunto in ogni scena: massimo 7,26 ms (in corso, Guerra) |
| Barra: p99 < 10 ms | raggiunto: 2,30 ms a pannello chiuso (era 8,70; −74 %), 2,3–2,6 ms nelle altre scene |
| `card check` mantenuto | sì, esteso ai titoli della barra |

## 5. GPU (scene 1–11 della 2.8, tre giri, binario finale)

| Scena | Frame GPU (3 giri) | Mappa | Interfaccia media / p95 |
|---|---|---|---|
| g01 mappa senza HUD | 33,1 · 33,1 · 33,0 | 30,2 | 0,13 / 0,16 |
| g02 mappa con HUD | 33,1 · 33,1 · 33,1 | 30,2 | 0,21 / 0,23 |
| g03 pannello, scheda Guerra | 34,0 · 34,0 · 34,0 | 30,9 | 0,50 / 0,56 |
| g04 pannello della provincia | 33,3 · 33,3 · 33,3 | 30,2 | 0,34 / 0,39 |
| g05 una guerra | 27,8 · 27,8 · 27,8 | 25,2 | 0,26 / 0,30 |
| g06 più guerre, assedio | 33,3 · 33,3 · 33,3 | 30,2 | 0,45 / 0,51 |
| g07 battaglia | 32,9 · 33,0 · 32,9 | 30,2 | 0,37 / 0,41 |
| g08 registro | 33,3 · 33,3 · 33,3 | 30,2 | 0,44 / 0,51 |
| g09 esercito | 33,2 · 33,2 · 33,2 | 30,2 | 0,29 / 0,32 |
| g10 mappa economica | 32,2 · 32,2 · 32,3 | 29,3 | 0,25 / 0,29 |
| g11 tooltip | 33,3 · 33,1 · 33,1 | 30,2 | 0,18 / 0,21 |

**Seconda GPU e densità 2**: non disponibili su questa macchina (una sola GPU integrata, due schermi a densità 1).
Non misurate. Lo script `bench212.sh` gira invariato su un'altra macchina con `OUT=…/<macchina>`.
