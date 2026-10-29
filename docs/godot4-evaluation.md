# Godot 4 come motore grafico: prototipo e decisione

28 ottobre 2026.
- Prototipo: [prototype/godot4-render](../prototype/godot4-render/README.md).
- Esportatore dei dati: `src/export/main.cpp` (`aeternum_export`).
- Prove: `artifacts/godot4-render/` (18 schermate reali e 3 file di misure).

Il gioco non è stato modificato: il prototipo è un progetto Godot a parte, e
l'esportatore è un eseguibile in più che legge i dati del gioco e scrive file.
`aeternum.exe` non è stato avviato.

## Che cosa è stato costruito

Un progetto Godot 4.7.2 che mostra l'Europa e il Mediterraneo (40° × 22°) con i
dati veri del gioco: 639 province, 103 Stati, corti e 18 eserciti dopo 120 giorni
di simulazione.

| Richiesta | Fatto | Come |
|---|---|---|
| Mappa con rilievo | sì | griglia spostata dalle quote ETOPO 2022 a 30″ (circa 900 m), esagerazione ×9; una griglia fine segue la telecamera; normali da una texture di pendenze precalcolata |
| Terreni, coste, mare, fiumi | sì | colori da quota, pendenza e latitudine (stilizzati, dichiarati); costa dalla maschera Natural Earth 1:10m; colore del mare dalla profondità reale ETOPO; fiumi e laghi Natural Earth |
| Confini leggibili | sì | i segmenti esatti tra province del gioco (`shared_province_edges`) come nastri larghi un numero fisso di pixel; confini di Stato scuri, di provincia tenui e solo da vicino; selezione in oro |
| Zoom e movimento | sì | rotella verso il cursore, trascinamento, WASD; inclinazione che cresce avvicinandosi |
| Selezione delle province | sì | raggio sul rilievo, indice della provincia da un raster a 120 pixel per grado |
| Esercito in miniature 3D | sì | i modelli GLB del gioco letti a runtime, tunica nel colore dello Stato, ombre; tre livelli: modello fine, leggero, stendardo con la forza da lontano |
| Pannello con il ritratto del sovrano | sì, **con segnaposto** | sovrano, titolo, età, regno, casata, tratti, erede, governo, religione, tesoro, alleati. Il ritratto è un busto in ombra disegnato da uno shader e dichiarato «ritratto da produrre» |
| Pannello della provincia | sì | titolare, occupante, sviluppo ed entrate del mese, quota, superficie, stato dei confini |
| Barra delle modalità | sì | politica, rilievo, economia, religione; legenda per economia e religione |
| Luce e palette coerenti | sì | sole basso da nord-ovest, cielo e luce ambiente tenui, Filmic, nebbia leggera, nessun bloom |

### Che cosa non è stato fatto

- **Ritratti generati con un modello**: in questo ambiente non c'è una pipeline
  di generazione con pesi di licenza verificata. Nessun ritratto è stato prodotto
  né scaricato; in seguito il gioco ha rinunciato ai volti ([rulers.md](rulers.md)).
- **Integrazione GDExtension** della simulazione: non provata. Il prototipo legge
  un'esportazione, non chiama la simulazione dal vivo.
- **Etichette**: i nomi sono testi piatti sulla mappa senza prevenzione delle
  sovrapposizioni. A zoom regionale si accavallano. Il gioco C++ ha già un
  sistema di collocazione (`game::place_labels`); il prototipo no.
- **Stemmi, minimappa, barra degli indicatori, diario, schede di diplomazia,
  economia e guerra, ordini agli eserciti, salvataggi**: non presenti nel
  prototipo.

## Confronto con il renderer attuale

Riferimento: l'ultima schermata reale del gioco, `artifacts/miniatures/02_medio.png`
del 27 ottobre 2026. La fase «mappa strategica» successiva (rilievo Natural
Earth nello shader) non è mai stata vista in esecuzione: il confronto non la
comprende.

| | Renderer attuale (C++, OpenGL 3.3) | Prototipo Godot 4 |
|---|---|---|
| Rilievo | nessuno nella schermata; dalla fase successiva, ombreggiatura da un'immagine di Natural Earth (non vista) | quote reali in 3D, luce, ombre portate delle miniature |
| Mare | tinta piatta | profondità reale, fascia costiera, increspature |
| Confini | linee di 1–2 px dalla geometria | nastri antialiasati della stessa geometria, spessore costante |
| Colori politici | pieni, piatti | ombreggiati dal rilievo, con grana |
| Eserciti | miniature 3D procedurali, già con profondità | gli stessi modelli con ombre e livelli di dettaglio di Godot |
| Interfaccia | completa: barra, binario, minimappa, pannello a schede, stemmi, diario, menu | ridotta: corte, provincia, modalità, legenda |
| Etichette | collocate senza sovrapposizioni, stemmi sulla mappa | piatte, si accavallano |

**Differenza ottenuta**: un salto netto della mappa, cioè rilievo, profondità,
luce, mare e confini (vedi `forward_plus_italia.png`, `forward_plus_alpi_rilievo.png`,
`forward_plus_esercito.png`). Nell'interfaccia e nelle etichette il prototipo è
invece **più indietro** del gioco.

Gran parte del salto viene dai **dati** e dalle **tecniche**, non dal motore:
- quote reali ETOPO;
- confini come nastri in spazio schermo;
- mare colorato dalla profondità;
- colori composti in spazio lineare.

Tutto questo si può fare anche in OpenGL 3.3 nel renderer attuale, che ha già
una passata 3D con profondità per le miniature. Godot aggiunge senza scriverli:
- luce fisica, ombre, nebbia, tonemapping, antialiasing;
- caricamento glTF e livelli di visibilità con dissolvenza;
- un sistema di interfaccia con temi e font.

## Prestazioni misurate

PC di sviluppo, **Intel UHD Graphics 770** (GPU integrata), finestra 1600×900,
sincronia verticale spenta, 28 ottobre 2026. Volo fisso di sei tappe
(`--bench`); il primo secondo di ogni tappa è escluso. Valori dell'ultima
esecuzione; file `artifacts/godot4-render/bench_*.json`.

| Tappa (distanza della telecamera) | Forward+ (Vulkan) | Mobile (Vulkan) | Compatibility (OpenGL 3.3) |
|---|---:|---:|---:|
| Continente (26) | 34,9 fps · p95 35,3 ms | 49,8 · 26,8 ms | 68,6 · 19,2 ms |
| Italia (7) | 36,5 · 32,0 ms | 58,3 · 19,7 ms | 91,5 · 17,1 ms |
| Alpi, rilievo (2,2) | 55,7 · 20,4 ms | 74,7 · 18,2 ms | 93,3 · 16,1 ms |
| Esercito (0,75) | 58,2 · 22,9 ms | 86,6 · 16,7 ms | 91,2 · 16,7 ms |
| Economia (9) | 53,5 · 18,8 ms | 75,1 · 16,5 ms | 104,6 · 15,3 ms |
| Religione (22) | 43,9 · 25,0 ms | 61,4 · 17,2 ms | 74,3 · 17,5 ms |
| Memoria video (monitor di Godot) | 689–735 MB | 648–693 MB | 420 MB |
| Memoria statica dello script e del motore | 185 MB | 174 MB | 161 MB |
| Caricamento della scena (da `_ready` alla fine) | 1,09 s | 1,13 s | 1,01 s |

Che cosa dicono e che cosa no:
- **Variabilità**: tra esecuzioni identiche il Forward+ varia di circa il 15 %,
  per esempio 39 e 35 fps sulla vista continentale. Una prima serie di 83–145 fps
  non si è più riprodotta e non è usata.
- **Tetto dello schermo**: quando un'esecuzione segna esattamente 144,9 fps
  (6,9 ms) il limite è la frequenza dello schermo, non la GPU.
- **Che cosa costa**, misurato spegnendo una parte alla volta:
  - lo shader del terreno pesa circa metà del tempo;
  - acqua, confini, etichette, ombre e interfaccia pesano poco ciascuno;
  - il Forward+ ha un costo fisso alto sulla GPU integrata: anche senza terreno
    fa 57–109 fps.
- **Avvio del motore**: il caricamento misurato non comprende l'avvio di Godot né
  la compilazione degli shader alla prima esecuzione.
- **Non provato**: GPU dedicate, schermi 4K, regioni più grandi o il mondo intero.

Ottimizzazioni fatte durante il prototipo, con il loro effetto misurato:
- **Confini e terreno**: da 36 a 6 letture di texture per pixel; il terreno non
  proietta ombre. Da 8–16 a 25–45 fps.
- **Tasselli**: confini divisi in 106 tasselli scartati dalla telecamera; quelli
  di provincia nascosti da lontano.
- **Acqua**: da trasparente a opaca.
- **Mezza precisione**: quote e pendenze in mezza precisione con mipmap.
- **Colore di modalità**: disegnato una volta per cambio di modalità in una texture.
- **Griglia fine**: sostituito il `discard` con l'abbassamento della griglia
  grossolana.

Problemi aperti visti nelle schermate:
- **Renderer Mobile**: riquadri neri sui pendii ripidi delle Alpi
  (`mobile_alpi_rilievo.png`); causa non trovata.
- **Compatibility**: in una versione precedente c'erano puntini luminosi
  sull'acqua lontana, per l'assenza di antialiasing in quel renderer. Dopo la
  riduzione dei riflessi non li ho ricontrollati da vicino.
- **Etichette**: sovrapposte a zoom regionale.

## Che cosa si riusa

| Parte | Riuso | Come |
|---|---|---|
| Simulazione (economia, eserciti, diplomazia, dinastie, eventi Lua, salvataggi) | **tutta**, invariata | è una libreria C++ senza grafica (`aeternum_sim`); oggi via esportazione, domani via GDExtension (godot-cpp, MIT) |
| Mondo, province, geometrie, adiacenze, rete degli eserciti | tutto | `world.aegeo` e le librerie `aeternum_world` e `aeternum_game`; l'esportatore li usa già |
| Logica dell'interfaccia (schede, testi, regole delle mappe tematiche, viste della corte) | in gran parte | `game::` produce dati e testi puri, senza disegno: `court_view`, `thematic`, `diplomacy_card`, `economy_card`, `state_card` |
| Dati e regole (`data/`), modelli GLB, font, stemmi | tutti | file del progetto; Godot legge glTF e PNG |
| Disegno (renderer, overlay, `*_ui.cpp`, editor delle province) | **no** | da riscrivere in Godot (scene, shader, Control) |

## Che cosa richiederebbe una riscrittura

In ordine di peso:
1. L'interfaccia completa: barra, binario, pannello a schede con le sue azioni,
   diario, menu, opzioni, salvataggi, schermata iniziale, suggerimenti.
2. L'interazione con la mappa: ordini e percorsi degli eserciti, selezione degli
   eserciti, script di sessione (`--editor-script`) usati per le prove.
3. L'editor delle province e la diagnostica topologica.
4. Etichette con collocazione, stemmi sulla mappa, minimappa.
5. Le prove: oggi i test non toccano la grafica; servirebbero prove
   automatiche delle scene Godot (headless e schermate).

## Costo stimato

**Stima, non misura.** Si basa sulla dimensione dell'interfaccia attuale (circa
8 800 righe in `src/app` e `src/render`) e sul tempo del prototipo (una sessione
per mappa, pannelli minimi ed esportatore).

| Passo | Stima |
|---|---|
| GDExtension della simulazione: avanzamento del tempo, azioni, salvataggio e caricamento, checksum verificati da Godot | 1–2 settimane |
| Mappa al livello del prototipo, più etichette con collocazione, stemmi e minimappa | 2–3 settimane |
| Interfaccia completa con le azioni (economia, guerra, diplomazia, corte, diario, menu, salvataggi) | 4–6 settimane |
| Interazione con gli eserciti e prove automatiche | 2–3 settimane |
| Editor delle province (o tenerlo nel programma C++ attuale) | 2–4 settimane, oppure 0 se resta in C++ |

Totale indicativo: **11–18 settimane** di lavoro per arrivare alla parità
funzionale.

## Dipendenze e licenze

| Componente | Licenza | Nota |
|---|---|---|
| Godot Engine 4.7.2 | MIT | scaricato da GitHub con verifica SHA-512 (`tools/setup_godot.ps1`); non è nel repository |
| godot-cpp (per una futura GDExtension) | MIT | non usato in questa fase |
| ETOPO 2022 30″ e 60″ (NOAA NCEI) | uso e ridistribuzione gratuiti, senza garanzia (attributo `license` del dataset) | estratti dal server ERDDAP di NOAA; testo della licenza salvato con i dati |
| Natural Earth 1:10m | pubblico dominio | già nel gioco |
| Modelli, font, dati del gioco | come il progetto; font OFL 1.1 | già registrati in `ASSETS_LICENSES.md` |

Nessun asset di terzi aggiunto, nessun modello 3D scaricato, nessun ritratto.

## Rischi per salvataggi e simulazione

- **Determinismo**: la simulazione resta in C++. Il rischio è nel confine
  GDExtension: chiamate dal ciclo di Godot che cambiano l'ordine dei sistemi, o
  conversioni in virgola mobile nei dati passati. Da coprire con lo stesso
  checksum di oggi.
- **Salvataggi**: il formato JSON e le migrazioni restano in C++; Godot non deve
  scriverli. Rischio basso se si mantiene questa regola.
- **Due programmi in parallelo** durante la migrazione: dati e regole sono
  condivisi, ma l'interfaccia andrebbe tenuta in due posti fino alla parità.
- **Hardware**: sulla GPU integrata solo il renderer Compatibility tiene i
  60 fps sulla vista continentale. Il Forward+ va previsto come opzione per GPU
  dedicate.

## Raccomandazione

**Migrare gradualmente, con un punto di decisione dopo il primo passo.**

Perché non mantenere semplicemente il renderer attuale:
- il prototipo dimostra un salto di qualità della mappa grande e misurabile;
- Godot dà subito luce, ombre, materiali, glTF, livelli di dettaglio e un sistema
  di interfaccia con temi, che nel renderer attuale andrebbero scritti a mano.

Perché non migrare tutto subito:
- l'interfaccia attuale è molto più completa del prototipo;
- la riscrittura costa mesi;
- una parte importante del salto visivo (quote reali, confini a nastro, mare in
  profondità, colori lineari) è indipendente dal motore.

Ordine proposto:
1. **GDExtension della simulazione**: la stessa partita deve avanzare dentro
   Godot con lo stesso checksum di `aeternum_sim run`, e salvare e caricare
   attraverso il codice C++. Se questo passo non riesce in modo pulito,
   fermarsi e portare invece le tecniche del prototipo nel renderer OpenGL
   attuale.
2. **Mappa Godot sulla simulazione dal vivo**, renderer Compatibility come
   predefinito (misurato sulla GPU integrata), Forward+ come opzione.
3. **Interfaccia**, una scheda alla volta, riusando i dati di `game::`.
4. **L'editor delle province resta nel programma C++** finché serve.

Il gioco attuale resta funzionante e di riferimento fino alla parità.
