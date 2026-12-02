# Mappa strategica: terreno, modalità di mappa, eserciti

Fase «mappa strategica, map mode, informazioni regionali ed eserciti». Codice:
- terreno: `src/geodata/raster.*`, `aeternum_import terrain`, shader in
  `src/render/map_renderer.cpp`, intensità per modalità in
  `src/render/terrain_style.hpp`;
- mappe tematiche: `src/game/thematic.*`, regole in `data/rules/map_modes.json`,
  interfaccia in `src/app/thematic_ui.cpp`;
- eserciti: `src/game/miniatures.*` e `src/app/miniature_ui.cpp`
  ([miniatures.md](miniatures.md)).

Test: `tests/test_map_modes.cpp` (18 test: `Terrain.*`, `MapModes.*`,
`ArmyPresence.*`).

**Il gioco non è stato avviato in questa fase**, per vincolo esplicito: nessuna
schermata, nessuna misura del rendering. Tutto ciò che riguarda l'aspetto sullo
schermo è verificato solo da compilazione e test, non a occhio (vedi «Verifiche»).

## Com'era la mappa prima

| Elemento | Prima | Fonte |
|---|---|---|
| Oceano | colore uniforme con variazione di rumore procedurale | codice |
| Zone marine | tinta per zona, confini tenui | poligoni Natural Earth (marine polys) + set `mari` |
| Terre | pergamena uniforme con macchie procedurali | poligoni Natural Earth (land 10m/50m/110m) |
| Coste | linea scura di 1 pixel | contorno dei poligoni delle terre |
| Rilievo | tratteggio inciso sui poligoni delle catene montuose | Natural Earth geography regions (Range/mtn): poligoni, non altitudini |
| Fiumi e laghi | linee di 1 pixel e poligoni | Natural Earth rivers e lakes 10m/50m |
| Province e confini | colori dalla tavolozza, confini interni sottili, confini di Stato più spessi | set di province del progetto |
| Etichette, capitali, stemmi, eserciti | sovrapposti in 2D (eserciti in 3D) | codice e dati |

Nessun dato altimetrico era usato. Nel progetto c'erano già tre raster Natural
Earth scaricati e non usati (`data/geo/raw/raster/`): sono stati recuperati qui.

## Terreno da Natural Earth

### I dati

| Raster | Che cosa è | Uso |
|---|---|---|
| SR_50M 2.0.0 | rilievo ombreggiato in grigi, ricavato da quote SRTM Plus | ombreggiatura di terre e province |
| NE2_50M_SR | colori Natural Earth II (vegetazione, zone aride, ghiacci) con rilievo | colori del suolo nella mappa fisica, maschera dell'acqua |
| OB_50M | fondali oceanici ombreggiati | bacini degli oceani aperti |

- Licenza: pubblico dominio (termini di Natural Earth).
- Archivi: zip scaricati da `naciscdn.org`, SHA-256 in `data/geo/rasters.json`,
  verificati da `scripts/fetch_natural_earth.ps1` e `.sh`.
- Formato: 10 800 × 5 400 pixel, TIFF non compressi in coordinate geografiche.
  Prima del lettore è stato verificato il file di georeferenziazione `.tfw`.

`aeternum_import terrain` (passo «terrain images» di `scripts/build.ps1` e
`build.sh`):
1. legge i tre TIFF con un lettore del progetto, `geodata::read_tiff` (TIFF di
   base: non compresso, 8 bit, 1 o 3 canali, a strisce; altro rifiutato con il
   motivo);
2. controlla che coprano tutto il mondo;
3. li riduce a 4096 × 2048 con la media dei pixel di ogni blocco;
4. scrive due immagini in `data/geo/build/terrain/` (generata, fuori dal
   repository): `land.aetimg` (colori + rilievo) e `sea.aetimg` (fondali, distanza
   dalla costa, maschera dell'acqua). Circa 1,3 secondi, 41 MB.

Il gioco le carica all'avvio. Se mancano o la GPU non le regge, la console lo dice
e la mappa si disegna come prima.

### Immagini dai dati geografici (E3)

`aeternum_import environment` genera anche `physical_land.aetimg`, `physical_sea.aetimg` e `physical_relief.aetimg`, che il gioco preferisce quando esistono:
- **terra:** ogni pixel mescola, nelle loro quote reali, le classi del terreno (pianura, collina, altopiano, montagna, alta montagna oltre 3.000 m), il deserto (clima Köppen BW, montagne escluse), il ghiaccio permanente e le zone umide (WorldCover); alfa è l'ombreggiatura calcolata dalle quote ETOPO;
- **mare:** R è la profondità ETOPO su scala a radice quadrata (255 bassi fondali), G la distanza dalla costa, B la maschera dell'acqua;
- **rilievo fine:** un canale, 8192×4096, che sostituisce alfa e vale per tutte le modalità con il rilievo. L'occhio legge il dettaglio dalla luminosità: costa un terzo di una terra a 8192 RGBA. Facoltativo: se manca, il gioco usa alfa.

Foreste e coltivi non sono dipinti: sarebbero l'uso moderno del suolo. Colori in `data/geo/physical_palette.json`; prima e dopo in `artifacts/environment-e3/physical_map/`; dettagli in `docs/audit/MILITARY_ENVIRONMENT_CLIMATE.md`.

### Che cosa è dato e che cosa è effetto

- **Dato**: il rilievo ombreggiato e i colori del suolo sono immagini di Natural
  Earth costruite da dati reali. Il gioco non legge altitudini come numeri e non
  ha un modello del terreno: non esistono montagne «alte N metri» nella
  simulazione.
- **Fondali**: nel raster OB_50M le piattaforme continentali e i mari chiusi (per
  esempio il Mediterraneo, il Mare del Nord, il Mar Nero) hanno una tinta piatta,
  171 su 255. Quindi **non è una profondità**. Il gioco scurisce solo i bacini
  che il raster ombreggia e lascia il resto com'è.
- **Effetto grafico**: la fascia d'acqua più chiara lungo le coste. È calcolata
  dal progetto come distanza di ogni pixel d'acqua dalla terra più vicina
  (`coast_distance`, maschera dall'immagine dei colori dove l'acqua è
  esattamente 251, 251, 251). Svanisce in circa 12 pixel della texture. È una
  scelta di disegno, non batimetria.
- Anche la doppia linea pallida della costa, sotto quella scura, è un effetto:
  due passate spostate di un pixel in diagonale.

Nella mappa fisica i confini delle province ci sono, con un tratto più lieve di quello politico, tranne nel dettaglio più grossolano del mondo intero.

### Quanto terreno per modalità (`terrain_style`)

| Modalità | Colori del suolo | Rilievo | Fondali e fascia costiera | Incisione dei monti |
|---|---:|---:|---:|---:|
| Fisica | 0,92 | 1,0 | 1,0 | 0 |
| Politica | 0 | 0,55 | 0,85 | 0,45 |
| Economia, religione, evoluzione | 0 | 0,32 | 0,7 | 0 |
| Province, revisione, diagnostica, mari | 0 | 0,4 | 0,7 | 0,45 |

- Nella mappa politica e nelle tematiche i colori del suolo non si mescolano mai
  a quelli degli Stati o dei dati: il rilievo li ombreggia soltanto (test
  `ModesShadeTheMapWithoutTouchingThePoliticalColours`).
- Il tasto del rilievo esistente spegne rilievo e incisione.
- Colori e confini delle province non cambiano: le geometrie, gli id, le
  adiacenze e la proprietà sono quelli di prima.

### Fiumi, laghi, confini

Fiumi e laghi restano quelli di Natural Earth 10m e 50m già importati: nessun
fiume aggiunto, nessuna modifica alla loro resa in questa fase. Confini di
provincia e di Stato sono disegnati come prima; anche nelle mappe tematiche
restano i confini di Stato, così la geografia politica si legge sempre.

## Modalità di mappa

### Il selettore

- **Posizione**: una colonna stretta di cinque pulsanti sul bordo destro della
  mappa, centrata tra la barra superiore e la rosa dei venti. Quando il pannello
  della nazione è aperto, la colonna gli sta accanto e scorre con lui.
- Volutamente lontano:
  - dalla minimappa e dai suoi comandi, in basso a sinistra;
  - dalla barra degli Stati, in alto a sinistra;
  - dall'angolo in basso a destra.
  Il test `SelectorStandsClearOfTheOtherControls` lo verifica da 1280×720 a
  2560×1440.
- **Pulsanti**: politica (bandiera, tasto 2), economia (monete, 7), religione
  (tempio, 8), evoluzione (grafico, 9), fisica (monte, 1). Ognuno ha un
  suggerimento.
- **Modalità attiva**: fondo vinaccia e barretta dorata verso la mappa.
- I due pulsanti di mappa politica e fisica sotto la minimappa sono stati tolti:
  stanno solo nel selettore. Le modalità tecniche (province, revisione,
  diagnostica, mari) restano sui tasti 3–6.
- Comando di script: `mapmode economy|religion|evolution`, oltre ai nomi di
  prima.

### Come funziona

- Ogni modalità tematica calcola colori, legenda e note da `game::thematic_map`
  e carica solo la tavolozza delle province: poche migliaia di texel, quando si
  cambia modalità e una volta al mese di gioco.
- La geometria non si tocca e i colori politici non vengono alterati: tornando
  alla politica si ricalcolano dalla campagna.
- Costruire una mappa non cambia la partita (test
  `ShowingAMapNeverChangesTheGameOrThePoliticalColours`: stesso checksum e stessi
  colori politici dopo tutte le mappe).
- **Legenda**: sopra la minimappa, sempre visibile in una mappa tematica, con il
  numero di province per voce e le note su ciò che manca.
- **Suggerimento sulla provincia** sotto il cursore: i dati di quella mappa.
- **Clic su una provincia**: apre il pannello sulla scheda «Provincia», con in
  cima la sezione «Mappa: …».
- La selezione, lo zoom e lo spostamento funzionano come prima.

### Economia

- **Colore**: lo sviluppo della provincia nella simulazione (`ProvinceEconomy`),
  in cinque classi: 3–4, 5–6, 7–9, 10–13, 14 e oltre.
- **Suggerimento e pannello**: sviluppo, costiera o interna, entrate del mese
  (tasse e produzione con le tasse e la stabilità del titolare,
  `sim::province_income`, le stesse formule dei conti).
- **Nessun dato**: province senza titolare o senza partita in corso.
- **Non esistono nel gioco** e quindi non sono mostrati: commercio, rotte,
  mercati, nodi commerciali, risorse, prosperità. La legenda e il pannello lo
  dicono.

### Religione

- **Colore**: la religione della corte dello Stato titolare, la prima che lo
  scenario elenca. 22 religioni hanno un colore in `map_modes.json`; un'altra ne
  avrebbe uno stabile ricavato dal nome.
- **Mancano nei dati**: la religione di una provincia o della popolazione e le
  minoranze. Il pannello scrive «non nei dati».
- Per 29 Stati lo scenario elenca più religioni di corte: il pannello le mostra
  tutte.
- Non esiste una simulazione religiosa: la mappa non cambia durante la partita,
  e la legenda lo dice.

### Evoluzione

- **Registro**: dall'inizio della partita la simulazione registra quando accade:
  - ogni punto di sviluppo investito (prima e dopo);
  - ogni occupazione e liberazione;
  - ogni ritorno al titolare con una pace bianca (`GameState::province_history`,
    `record_province_change`).

  Al massimo 96 cambiamenti per provincia (i più vecchi escono, il valore
  iniziale resta). Nessun campionamento a ogni fotogramma o giorno.
- **Colore**, in quest'ordine di priorità:
  1. occupata ora;
  2. controllo cambiato e poi tornato;
  3. sviluppo guadagnato (+1, +2–3, +4 e oltre);
  4. nessun cambiamento.
- **Pannello**: la sezione «Evoluzione dello sviluppo» con:
  - un piccolo grafico a gradini (primo e ultimo valore, unità, date agli
    estremi, il salto maggiore segnato);
  - gli ultimi cambiamenti con la data;
  - tre pulsanti per l'intervallo: intera partita, ultimi 10 anni, ultimo anno.
- **Salvataggi**: il registro è nel salvataggio, formato 7. Un salvataggio più
  vecchio si carica con il registro vuoto e lo dice.
- **Non simulati e quindi assenti**: popolazione, prosperità, sviluppo urbano,
  infrastrutture. I cambi di titolare non esistono ancora (solo il controllo
  militare cambia).

### Politica

La modalità politica è quella di prima, ora nel selettore:
- titolare;
- controllo militare con il tratteggio delle occupazioni;
- capitali, confini di Stato;
- legenda delle attribuzioni.

Che cosa manca:
- **Cultura per provincia**: non è nei dati; la cultura delle corti è nel
  pannello dello Stato.
- **Pretese**: lo scenario ne ha per 241 province, ma la scheda le mostra solo
  per le province senza titolare. Mostrarle anche sulla mappa politica è un
  passo da fare.
- **Autonomie**: non esistono nel gioco.

## Eserciti

Riassunto, dettagli in [miniatures.md](miniatures.md):
- figure più piccole del 27–33 % a ogni zoom e drappo all'80 %;
- dissolvenza continua verso stendardi strategici a zoom lontano;
- eserciti vicini dello stesso Stato raggruppati con «×N»;
- più eserciti in una provincia in file sfalsate senza sovrapporsi;
- tacca di colore per proprio, alleato e nemico;
- riquadro di clic di misura minima;
- suggerimento con proprietario, comandante, forza, composizione e posizione.

Gli scostamenti sono solo del disegno: la posizione nella simulazione non cambia
(test `SidesHitBoxesAndTheSimulationUntouched`).

## Prestazioni

- **Simulazione** (`aeternum_sim run --until 1449-01-01`, build ci, 27 ottobre
  2026):
  - stesso checksum di prima della fase (`2d0d0eff4c7d12ba`);
  - da 2,0 a 2,3 ms per giorno simulato su due esecuzioni (2,0–2,2 prima): il
    registro delle province non si misura sopra il rumore.
- **Rendering: non misurato**, perché la misura richiede di avviare il gioco. Che
  cosa costa in più, in teoria:
  - due texture, caricate una volta: circa 43 MB con le mipmap per quella
    RGBA, e da 32 a 43 MB per quella RGB, secondo come il driver la conserva;
    è una stima, non una misura;
  - due letture di texture per frammento di terra o di mare;
  - due passate in più della linea di costa;
  - per gli eserciti, il raggruppamento degli stendardi su quelli in vista.

  Nessuna texture, geometria o buffer viene ricreato a ogni fotogramma. Da
  misurare con `--frames 200` quando si potrà avviare il gioco.

## Verifiche

Eseguite:
- compilazione con Clang 23 e avvisi come errori;
- i 18 test nuovi e la suite completa;
- le build ufficiali `ci` e `release` senza il passo che avvia il gioco
  (`-SkipSmoke`);
- il download con verifica SHA-256;
- la generazione delle immagini dai raster reali, controllata su anteprime PNG
  ridotte delle immagini stesse (orientamento, terre, mare): non schermate del
  gioco.

**Non eseguite**: nessuna verifica visiva del gioco. Restano da guardare a
occhio:
- leggibilità di terreno e coste a ogni zoom;
- intensità dell'ombreggiatura;
- fascia costiera;
- colori delle mappe tematiche;
- posizione del selettore rispetto al pannello mentre scorre;
- dimensioni delle miniature e passaggio agli stendardi;
- grafico del pannello.

## Limiti

- Una texture di 4096 pixel per tutto il mondo: circa 10 km per pixel
  all'equatore. A zoom molto vicino il rilievo è sfumato.
- I colori del suolo appaiono solo nella mappa fisica: deserti e foreste non sono
  dati della simulazione.
- Le zone marine colorate e la fascia costiera usano lo stesso stile d'acqua:
  nei mari chiusi la fascia è l'unico segno di profondità, ed è un effetto.
- Il ripiego 2D degli eserciti (solo se i modelli 3D non si caricano) non è stato
  rimpicciolito né raggruppato.
