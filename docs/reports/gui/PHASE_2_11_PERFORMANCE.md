# Fase 2.11 — prestazioni: ritmo del pannello della nazione e GPU

Macchina: Intel UHD Graphics 770, driver 32.0.101.7084, OpenGL 3.3.0 – Build 32.0.101.7084; 1920×1080, interfaccia
100 %, `--no-vsync`, finestra nascosta; seme 1444; 20 fotogrammi di riscaldamento prima di ogni misura. Nessun'altra GPU
né schermo a densità 2 disponibili. Script e log: `artifacts/phase-2.11/scripts/bench211.sh`, `s211_panel.txt`,
`summarize_bench211.js`; `artifacts/phase-2.11/bench/intel_uhd770/` (`summary.md` è la tabella generata dai log).

## 1. Profilazione: perché 14–17 ms

`bench` stampa ora anche la riga `panel tail` (p50, p95, p99 e massimo del pannello, del fotogramma e della barra; in
quanti fotogrammi e quante volte al secondo si ricostruisce il modello, e quanto dura; giorni simulati).

| Causa | Misura |
|---|---|
| La cache della 2.9 ricostruisce **tutto** il modello in un fotogramma | 12–15 ms per l'Impero ottomano (base, simbolo, economia, guerra, diplomazia, commercio, corte, politica) |
| Lo fa a ogni cambio della chiave e comunque ogni 250 ms | ~3,7 volte al secondo a partita ferma: sono i fotogrammi del p95 |
| Economia: ~7 ms, di cui ~6 da `sim::can_sign_contract` | la scheda passava `routes = nullptr`: ogni controllo di un contratto ricalcolava con Dijkstra tutte le rotte commerciali del mondo (misurato togliendo le regole del commercio: 7,3 → 1,1 ms) |
| Guerra: ~4,7 ms | negoziato 2,1, guerre e occupazioni 1,3–1,5, trono 1,2–1,3 (righe `war tab model parts`): interrogazioni della simulazione, non toccate |
| La barra superiore costruiva il modello intero | per i titoli delle schede, ogni 2 s quando il registro cresceva, anche a pannello chiuso |

Non sono cause: le chiamate del bilancio (`forecast` 0,1 ms, mantenimento 0,002, limite dei reggimenti 0,04) né la
copia del modello per fotogramma (dentro il p50, invariato).

## 2. Modifiche

1. **Modello a parti** (`game::CardParts`, `game::card_parts_due`, `Application::refresh_card_parts`): base
   (intestazione, fatti, simbolo, diplomazia), economia, guerra, commercio, corte, politica, ognuna ricostruita da sola
   con le stesse funzioni di prima. Base e parte della scheda aperta: subito al cambio della chiave e dopo 250 ms. Parti
   nascoste (se ne vede solo il titolo): dopo 2 s, una per fotogramma e mai in un fotogramma che ha già ricostruito una
   parte; subito quando la loro scheda viene aperta. Nuovo Stato, sessione, giocatore, persona in evidenza o periodo del
   grafico: tutto subito (è un clic).
2. **Rotte commerciali riusate** per i controlli dei contratti (`Application::card_trade_routes`): `TradeRoutes::rebuild`
   legge solo mercati e collegamenti (estremi, costo, aperto o chiuso); una firma di questi dati decide quando
   ricostruirle. Il risultato è lo stesso per costruzione, e `card check` lo confronta con il modello costruito senza.
   La funzione della simulazione accettava già le rotte: nulla cambia in `src/sim/`.
3. **Barra superiore**: quando è il momento (come prima: il registro è cresciuto e sono passati 2 s, o un altro Stato
   giocato, o una vista aggiornata richiesta), prende i titoli dal modello del pannello se mostra lo stesso Stato;
   altrimenti ricostruisce le sue parti una per fotogramma.
4. `card cache whole` riproduce nello stesso binario il comportamento della 2.10, per misurare contro di esso;
   `bench clock on` fa avanzare il calendario fra i fotogrammi (`wait` e `bench` da soli non lo fanno: le scene «in
   corso» di una prima prova erano a partita ferma e sono state rifatte).

## 3. Freschezza e invalidazione

| Che cosa si vede | Al più vecchio di |
|---|---|
| Intestazione, fatti, simbolo, relazioni, scheda aperta | un cambio della partita (giorni, registro, azioni dell'interfaccia: ricostruiti nel fotogramma stesso), e comunque 250 ms |
| Titoli delle schede chiuse | 2 s più qualche fotogramma; aprendo la scheda il suo contenuto si ricostruisce subito se ha più di 250 ms |
| Titoli delle schede nella barra (pannello chiuso) | come nella 2.10: 2 s dopo che il registro è cresciuto, più un fotogramma per parte |

Chi muove la revisione: azioni del pannello, eserciti, decisioni politiche, comandi dell'editor; il caricamento cambia
sessione; la simulazione cambia la partita facendo passare i giorni, che sono nella chiave. Nessun percorso scoperto è
stato trovato; la scadenza di 250 ms resta come protezione per quelli futuri. Prove: `card check` (scheda aperta e
intestazione confrontate subito, poi le parti in attesa ricostruite e il modello intero confrontato con `build_card`)
passa in `s29_cache.txt` (azione economica, giorni, esercito diviso, cambio di titolare, altro Stato), in
`s211_integration.txt` (Đại Việt, Impero ottomano, schede, 20 giorni, azione, calendario in corso) e nelle partite delle
immagini; `CardParts.*` (9 test) sul calendario delle ricostruzioni.

## 4. Risultati

Tre giri, modello della 2.10 (`whole`) e a parti (`on`) alternati nello stesso binario finale, 300 fotogrammi per scena.
Tempi in ms, media dei tre giri (fra parentesi minimo–massimo dei giri). La sessione delle misure finali era più rumorosa
di una precedente (stesso codice del pannello): là la 2.10 dava p95 15,0–17,6 e la 2.11 2,7–6,8; i rapporti sono simili.

| Scena | Modello | Pannello p50 | p95 | p99 | massimo | Fotogramma p95 / p99 / massimo | Barra p99 / massimo | Ricostruzioni al s | Ricostruzione p95 / massimo | Memoria MB | Giorni |
|---|---|---|---|---|---|---|---|---|---|---|---|
| ferma, panoramica | 2.10 | 1,55 | 19,86 (18,45–22,66) | 24,55 | 35,71 | 80,1 / 95,6 / 134,1 | 2,89 / 6,57 | 3,6 | 22,16 / 33,32 | 909 | 0 |
| ferma, panoramica | 2.11 | 1,42 | **4,07** (2,73–4,83) | 6,83 | **8,25** | 59,4 / 66,9 / 78,2 | 2,19 / 3,02 | 5,6 | 4,89 / 6,14 | 929 | 0 |
| ferma, Guerra | 2.10 | 1,64 | 19,03 (18,25–20,08) | 25,60 | 29,14 | 72,2 / 85,7 / 94,8 | 2,36 / 2,70 | 3,7 | 22,70 / 26,88 | 909 | 0 |
| ferma, Guerra | 2.11 | 1,63 | **7,87** (7,68–8,03) | 9,86 | **14,57** | 65,9 / 74,9 / 84,2 | 2,57 / 5,35 | 7,9 | 6,62 / 12,77 | 929 | 0 |
| ferma, scheda 5 | 2.10 | 2,20 | 18,49 (17,75–19,34) | 21,45 | 25,29 | 78,7 / 92,0 / 99,5 | 2,44 / 3,92 | 3,6 | 18,29 / 21,74 | 909 | 0 |
| ferma, scheda 5 | 2.11 | 2,46 | **7,13** (6,42–7,68) | 9,25 | **13,56** | 62,3 / 70,3 / 77,3 | 2,84 / 3,79 | 8,1 | 5,61 / 9,50 | 929 | 0 |
| in corso, Guerra | 2.10 | 10,37 | 22,06 (20,02–23,71) | 27,08 | 37,71 | 111,0 / 147,7 / 182,2 | 18,38 / 24,65 | 8,3 | 21,45 / 35,97 | 938 | 193 |
| in corso, Guerra | 2.11 | **5,64** | **10,37** (9,88–10,89) | 13,40 | **17,37** | 102,3 / 133,7 / 158,4 | **3,28** / 6,44 | 10,9 | 8,29 / 14,86 | 954 | 184 |
| in corso, pannello chiuso | 2.10 | — | — | — | — | 70,6 / 80,3 / 114,3 | 17,15 / 22,44 | — | — | 948 | 131 |
| in corso, pannello chiuso | 2.11 | — | — | — | — | 71,1 / 89,7 / 118,0 | **12,33** / 15,67 | — | — | 973 | 136 |

- **p95 dei fotogrammi di ricostruzione**: da 18,5–22,1 a 4,1–10,4 ms, cioè −53 / −80 % (obiettivo −40 %: raggiunto in
  ogni scena).
- **Picchi oltre i 10 ms**: a partita ferma il p99 è sotto i 10 ms in tutte le scene, ma il massimo (un fotogramma su 300)
  supera i 10 ms in due scene su tre (13,6–14,6, contro 25–29 della 2.10). A partita in corso la scheda aperta cambia a
  ogni fotogramma e si ricostruisce a ogni fotogramma (5,6 ms di mediana): p95 10,4, massimo 17,4 contro 22,1 e 37,7.
  Ridurli ancora vorrebbe dire ricostruire la scheda aperta meno spesso di quanto cambi la partita, cioè mostrare dati
  vecchi: non fatto.
- **Barra a pannello chiuso**: p99 da 17,2 a 12,3 ms (il modello intero di 2 s in 2 s diventa una parte per fotogramma).
- **Memoria**: 909–948 MB con la 2.10, 929–973 con la 2.11, nella stessa sessione; differenze dello stesso ordine fra i
  giri dello stesso modello. Gli atlanti dei caratteri hanno fino a 576 glifi in più (latino esteso e vietnamita) e le rotte
  della scheda Economia sono tenute in memoria: nessun aumento ingiustificato misurabile.
- **Controllo incrociato** col binario della 2.10 (sua scheda Guerra, `s210_war_profile.txt`, primo giro di misure):
  CPU del pannello media 2,9–4,5 ms, p95 14,6–18,6; binario 2.11 1,9–2,1 e 6,4–6,8.

## 5. GPU in condizioni controllate

Scene 1–11 della 2.8, tre giri, 200 fotogrammi ciascuna, tutti misurati (`gpu_run*.log`):

| Scena | Frame GPU (3 giri) | Mappa (media) | Interfaccia media / p95 (giri) |
|---|---|---|---|
| g01 mappa senza HUD | 33,2 · 37,6 · 37,0 | 32,7 | 0,17 / 0,23 (0,14 · 0,17 · 0,20) |
| g02 mappa con HUD | 33,3 · 33,5 · 37,4 | 31,5 | 0,28 / 0,33 (0,22 · 0,25 · 0,36) |
| g03 pannello, scheda Guerra | 34,2 · 37,1 · 36,6 | 32,5 | 0,60 / 0,82 (0,54 · 0,62 · 0,65) |
| g04 pannello della provincia | 33,4 · 37,3 · 35,9 | 32,2 | 0,40 / 0,53 (0,36 · 0,43 · 0,41) |
| g05 una guerra | 27,9 · 30,6 · 31,8 | 27,2 | 0,30 / 0,40 (0,28 · 0,30 · 0,32) |
| g06 più guerre con assedio | 33,6 · 33,5 · 37,3 | 31,4 | 0,52 / 0,63 (0,50 · 0,46 · 0,60) |
| g07 battaglia | 33,2 · 36,9 · 35,4 | 32,1 | 0,45 / 0,61 (0,41 · 0,50 · 0,44) |
| g08 registro | 33,5 · 34,2 · 34,9 | 31,0 | 0,46 / 0,60 (0,47 · 0,45 · 0,47) |
| g09 esercito | 33,4 · 34,7 · 34,7 | 31,1 | 0,32 / 0,42 (0,31 · 0,32 · 0,34) |
| g10 mappa economica | 32,7 · 32,5 · 33,4 | 29,9 | 0,26 / 0,34 (0,28 · 0,25 · 0,26) |
| g11 tooltip | 33,6 · 33,7 · 33,6 | 30,6 | 0,19 / 0,25 (0,20 · 0,19 · 0,19) |

**L'aumento di 0,1–0,3 ms della 2.9.** Fra un giro e l'altro dello stesso binario, nella stessa sessione, l'interfaccia
varia fino a 0,14 ms (g02: 0,22–0,36) e il frame fino a 4 ms. La 2.10 misurava 0,15–0,18 (g01), 0,23–0,24 (g02),
0,66–0,77 (g03); la 2.11 0,14–0,20, 0,22–0,36, 0,54–0,65. L'aumento rispetto alla 2.8 è dello stesso ordine della
variazione della macchina e non si ripete in modo stabile su un componente: nessun costo reale dimostrato, quindi
nessuna ottimizzazione. La mappa resta più del 90 % del tempo GPU.

## 6. Limiti

- Una sola GPU (integrata) e un solo schermo a densità 1.
- I massimi singoli superano ancora i 10 ms (13,6–14,6 a partita ferma su due scene, 17,4 in corso).
- Le misure di una sessione sono confrontabili solo dentro la sessione: la macchina cambia velocità fra una sessione e
  l'altra (stessi binari: p95 della 2.10 15–17 in una, 18–20 nell'altra).
