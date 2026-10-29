# Roadmap: storico delle fasi

La roadmap ufficiale, con le otto macro-fasi, lo stato e le percentuali, è
[ROADMAP.md](../ROADMAP.md). Questo file conserva lo storico del lavoro con la
numerazione interna delle fasi (2.x, 3.x).

## Fatto

- **Milestone 1 (0.1.0)** — prototipo Godot con mappa dimostrativa, tempo,
  economia e salvataggi. Conservato in `prototype/godot/` come riferimento per
  le regole già scritte (calendario, bilancio, formato dei salvataggi).
- **Fase 2 (0.2.0)** — motore C++ proprio; pianeta reale da Natural Earth;
  importazione ripetibile; livelli separati; province pilota sull'Italia su
  coste reali; selezione e adiacenze.
- **Punto 1** — registro delle fonti, licenze, provenienza e revisione
  (Natural Earth in attesa di approvazione umana).
- **Fase 2 province** — formato ufficiale delle province con geometrie
  esplicite, validatore geometrico, bozze automatiche protette, flusso di
  disegno con QGIS, revisione, modalità mappa di revisione. Nessun confine è
  ancora approvato.
- **Fase 2.1** — modello dati delle province: id stabili e ciclo di vita
  (rinomina, divisione, fusione, dismissione), varianti dei nomi, tipo,
  metadati tecnici, vista delle fonti, schema 2 con migrazione.
- **Fase 2.2 (mondo)** — province provvisorie su tutte le terre da unità
  amministrative moderne, copertura mondiale, stile da atlante.
- **Fase 2.2** — editor dei confini nel gioco, riferimenti ISTAT 2026,
  `modern_reference` / `gameplay_approximation`, copie di sicurezza. Aosta
  fu ridisegnata sul confine ISTAT 2026 della Valle d'Aosta, ma la
  ricostruzione successiva del set pilota dalle unità amministrative di
  Natural Earth (Fase 2.2 mondo) l'ha sostituita: secondo la cronologia del
  record in `data/world/provinces/italia_pilota/provinces.geojson`, oggi Aosta
  è `generation_method: automatic`, geometria Natural Earth admin-1 «Aoste»
  (sempre confine moderno, non storico).

- **Fase 2.3** — validazione topologica di tutte le province come una sola
  partizione (sovrapposizioni, lacune classificate, confini non coincidenti,
  frammenti, grafo di adiacenza confrontato con il motore), rapporti
  Markdown/JSON/GeoJSON, riparazioni controllate, mappa diagnostica (tasto 5),
  validazione incrementale nell'editor (tasto V). `docs/topology.md`.

- **Fase 2.4** — zone marittime: 144 zone su tutta l'acqua (poligoni marini di
  Natural Earth, oceani divisi per semi), rete di navigazione salvata
  (`navigation.json`, 287 collegamenti), 25 stretti, province costiere (coste,
  non porti), controlli `sea.*` nel validatore, modalità mappa 6 e tasto K.
  `docs/seas.md`.

- **Fase 2.5** — mondo storico al 1º gennaio 1444: censimento per 8
  macroregioni e 45 sottoregioni, 304 entità (300 nella campagna), 184 popoli
  senza Stato, culture, religioni e lingue distinte, 104 governanti, 101
  relazioni; ogni provincia attribuita con sovranità, controllo, autorità
  locale, pretese, confidenza e fonte; 922 articoli citati verificati con
  l'API; pipeline `aeternum_history` (validazione, build ripetibile,
  correzioni manuali, rapporti di copertura per macroregione, registro delle
  modifiche); campagna `world_1444` predefinita nel gioco con scheda
  dell'entità, capitali, province incerte e fonti nel pannello F3. Tutto in
  bozza. `docs/history.md`.

- **Fase 2.6** — confini politici dinamici derivati dai titolari, aggiornati in
  place al cambio di titolare (strumento di sviluppo), scheda dello Stato con
  sovrano, capitale, territorio, governo e fonti dalla campagna; campi mancanti
  (erede, dinastia, stemmi, ritratti) dichiarati. `docs/political-map.md`.

- **Fase 2.7** — nomi degli Stati sulla mappa (ancore nel territorio, densità
  secondo lo zoom), scheda della nazione riprogettata, pannello della provincia
  in basso a sinistra rimosso. `docs/political-map.md`.

- **Fase 2.8** — sistema araldico: registro per id stabile con provenienza,
  licenza, periodo e certezza di ogni immagine; simbolo nella scheda e sulla
  mappa (tasto C), segnaposto provvisorio dove manca; controlli automatici
  (`aeternum_heraldry check`). Nessun simbolo verificato da una persona.
  `docs/heraldry.md`.

- **Fase 2.9** — schermata iniziale: menu principale come prima scena (logo,
  otto voci, versione da CMake, link configurabili), pagine reali o stati
  dichiarati (nessun salvataggio, rete o mod finti), avvio della campagna dal
  menu, opzioni applicate al motore. `docs/main-menu.md`.

- **Fase 3.1** — motore della simulazione: `sim::GameState` unica fonte dello
  stato della partita, calendario a giorni interi con sistemi giornalieri,
  mensili e annuali, eventi programmati, casualità con seme, determinismo
  verificato, simulazione accelerata `aeternum_sim`. `docs/simulation.md`.
- **Fase 3.2** — salvataggi: formato versionato, scrittura atomica, file
  danneggiati riconosciuti, F5, salvataggio automatico, «Carica Partita».
- **Fase 3.4** — economia: sviluppo delle province, conti mensili voce per voce,
  tasse, stabilità, prestiti e bancarotta, investimenti, scheda «Economia» con
  azioni reali; prima IA economica (Fase 3.20, primo livello). `docs/economy.md`,
  `docs/ai.md`.
- **Schermata di selezione ed eserciti sulla mappa** (27 ottobre 2026):
  scenari, nazioni, mappa e salvataggi in una sola schermata; miniature degli
  eserciti; province occupate tratteggiate. `docs/start-screen.md`,
  `docs/military.md`.
- **Redesign dell'interfaccia** (27 ottobre 2026): mappa a tutto schermo,
  barra degli indicatori reali, barra laterale, minimappa, pannello della
  nazione contestuale. `docs/interface.md`.
- **Ancora da fare** (Fase 3.0): mappa interattiva avanzata e mappe tematiche,
  popolazione, governo, religione e cultura, diplomazia, eserciti, movimento,
  guerre, flotte, commercio, tecnologia, edifici, personaggi, eventi, IA
  strategica, fine partita, UI definitiva, tutorial.

## Prossimo

- Vedi «Prossimi passi» in [ROADMAP.md](../ROADMAP.md). Il lavoro storico
  aperto è nei rapporti `data/history/1444/reports/` (lacune, province senza
  titolare, revisione umana delle bozze); porti e movimento navale dipendono
  dalla rete della Fase 2.4.

## Verso una mappa strategica completa del 1444

1. **Fonti storiche per i confini.** Scegliere e documentare fonti con licenza
   compatibile (atlanti storici fuori diritti, dataset accademici aperti come
   quelli derivati da progetti di geografia storica) e stabilire un processo di
   revisione: ogni confine con la sua fonte nella pull request.
2. **Confini provinciali disegnati e rivisti.** Il formato, il validatore e il
   flusso QGIS esistono; resta da disegnare i confini con fonti storiche e farli
   approvare da persone, a partire dall'Italia pilota.
3. **Copertura progressiva per regioni**, ognuna in un proprio set con stato
   `draft` → `verified`: Europa occidentale, Balcani e Anatolia, Nord Africa,
   Medio Oriente, poi il resto del mondo. Anche le terre senza Stati del 1444
   hanno bisogno di province (colonizzazione).
4. **Zone marittime di gioco**: fatte nella Fase 2.4 (provvisorie, da rivedere);
   restano porti, imbarchi e le regole di movimento.
5. **Campagna 1444 verificata**: la base in bozza esiste (Fase 2.5,
   `world_1444`); restano la revisione umana su fonti secondarie, culture,
   religioni e sviluppo per provincia; i dati ignoti restano dichiaratamente ignoti.
6. **Confini politici dinamici**: fatti nella Fase 2.6; resta collegarli a
   guerre, trattati e successioni quando esisteranno.
7. **Integrazione delle regole del prototipo** nel motore C++: tempo, bilancio
   e salvataggi sono fatti (Fasi 3.1, 3.2, 3.4); restano eserciti e movimento
   sul grafo delle adiacenze.
8. **Interfaccia vera**: font TrueType con accenti, schede ed etichette delle
   nazioni sulla mappa sono fatti (Fasi 2.7–2.9); restano mappe tematiche,
   ricerca, tooltip e le schermate delle meccaniche future.
