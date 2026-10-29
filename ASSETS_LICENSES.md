# Licenze degli asset grafici

Indice delle immagini e dei font distribuiti con il gioco. I dettagli (autore,
fonte, impronta SHA-256, modifiche) sono nei file indicati. Le librerie sono in
[THIRD_PARTY.md](THIRD_PARTY.md). Nessun asset viene da un altro videogioco.

| Cartella | Che cosa | Licenza | Dettagli | Stato |
|---|---|---|---|---|
| `assets/fonts/` | IM FELL English e IM FELL English SC di Igino Marini | SIL Open Font License 1.1 | `assets/fonts/OFL-IM-FELL.txt`, THIRD_PARTY.md | verificata |
| `assets/heraldry/` | bandiere e stemmi storici, miniature di Wikimedia Commons | per file: pubblico dominio, CC0, CC BY, CC BY-SA (quest'ultima resta sulla miniatura) | `assets/heraldry/ATTRIBUTION.md` (generato da `scripts/heraldry/build.js`), `docs/heraldry.md` | licenze lette da Commons; nessun simbolo rivisto da una persona |
| `assets/armies/models/` | miniature 3D degli eserciti (fanteria, cavalleria, alfiere, artiglieria), file GLB | come il codice di AETERNUM: geometria procedurale scritta da `aeternum_models` (`src/game/miniatures.cpp`), nessun asset di terzi | `assets/armies/models/manifest.json` (autore, fonte, licenza per modello), `docs/miniatures.md` | generati e riletti dal caricatore del gioco |
| `assets/armies/toen/` | figure 2D degli eserciti, ripiego se i modelli 3D non si caricano: *Toen's Medieval Strategy Sprite Pack v.1.0* di André Marí Coppola | CC BY 4.0 | `assets/armies/ATTRIBUTION.md` | verificata (testo dell'autore nell'archivio) |
| `assets/ui/main_menu/` | sfondo del menu principale | **da confermare**: autore e licenza non dichiarati | `assets/ui/main_menu/background.json` | da confermare o sostituire prima di distribuire |
| `assets/ui/rml/` | documenti del prototipo RmlUi (testo, nessuna immagine) | come il codice del progetto | `docs/rmlui-evaluation.md` | — |
| `data/geo/build/terrain/` (generata, non nel repository) | immagini del terreno della mappa fisica: rilievo ombreggiato (SR_50M 2.0.0), colori Natural Earth II (NE2_50M_SR), fondali (OB_50M) di Natural Earth, ridotti a 4096×2048 da `aeternum_import terrain`; in più la distanza dalla costa calcolata dal progetto | pubblico dominio (Natural Earth, «All versions of Natural Earth raster + vector map data … are in the public domain», naturalearthdata.com/about/terms-of-use) | `data/geo/rasters.json` (URL, byte, SHA-256 degli zip), `docs/cartography.md` | licenza letta sui termini di Natural Earth; archivi verificati con SHA-256; modifiche: riduzione a media di blocchi, luminanza dei fondali, maschera dell'acqua |
| `prototype/godot4-render/.data/raw/`, `prototype/godot4-render/data/` (scaricati e generati, non nel repository) | prototipo Godot 4 ([docs/godot4-evaluation.md](docs/godot4-evaluation.md)): quote e fondali ETOPO 2022 a 30″ e 60″ di NOAA NCEI, estratti dal server ERDDAP di NOAA per −10…30° E, 34…56° N; più i raster esportati dal gioco da `aeternum_export` (province, terre, fiumi, confini) | ETOPO 2022: «The data may be used and redistributed for free but is not intended for legal use», nessuna garanzia (attributo `license` del dataset, salvato in `etopo*_info.json`); il resto come i dati del gioco | `prototype/godot4-render/README.md`, `tools/fetch_etopo.ps1` | licenza letta dagli attributi del dataset; SHA-256 degli estratti nel README; nessuna modifica alle quote, solo unione dei due estratti e pendenze calcolate |

## Elementi disegnati dal codice

Non sono file e non hanno una licenza propria: fanno parte del codice di
AETERNUM.

- Icone dell'interfaccia (moneta, bilancia, spade, corona, libro…): triangoli,
  linee e dischi in `src/app/hud_ui.cpp` (`draw_hud_icon`).
- Cornici, rosa dei venti, segnaposto del simbolo.
- Tratteggio delle province occupate (shader della mappa).
- Fascia d'acqua chiara lungo le coste e doppia linea pallida della costa
  (shader della mappa, `docs/cartography.md`): effetti grafici, non batimetria.
- Icone del selettore delle mappe (tempio, grafico) e stendardi strategici degli
  eserciti: forme in `src/app/hud_ui.cpp` e `src/app/miniature_ui.cpp`.
- Colori delle mappe tematiche: scelte di progetto in `data/rules/map_modes.json`.
- La carta del territorio nell'intestazione del pannello e la minimappa: la
  mappa del gioco disegnata fuori schermo, dagli stessi dati di Natural Earth
  (pubblico dominio, `docs/data-sources-and-licensing.md`).

## Valutati e non usati

- Modelli 3D di soldati (fase delle miniature, docs/miniatures.md):
  - quelli CC0 scaricabili sono stilizzati low-poly (Quaternius *LowPoly
    Animated Knight*, KayKit, un cavaliere `.blend` di OpenGameArt);
  - quelli realistici trovati sono a pagamento o con licenze editoriali
    (TurboSquid, CGTrader, RenderHub, Fab);
  - quelli CC BY di Sketchfab richiedono un account per il download.

  Nessuno è stato scaricato; il manifesto permette di aggiungerne uno con la
  sua licenza.

- *Retro Medieval Kit* di Kenney: CC0, ma contiene solo edifici e mura.
- Soldato low-poly CC0 di OpenGameArt: solo un file `.blend` e un lanciere.
- Illustrazioni di paesaggi per il pannello della nazione: il progetto non ne
  ha e in questa fase non ne sono state cercate né aggiunte. Il pannello usa la
  carta del territorio.
- **Ritratti dei sovrani: rimossi.** Il gioco non mostra volti: il governante è
  un nome, con identità da Wikidata (CC0), in `docs/rulers.md`.
  - Tolti dal progetto i ritratti storici da Wikimedia Commons, i ritratti
    dipinti dal codice e la pipeline FLUX.2 [klein] (mai eseguita, nessuna
    immagine generata).
  - Nessun modello di generazione di immagini è una dipendenza.
- The Epoch Institute, *States Register* (CC BY 4.0) e WhoRuled (dati CC0 e
  righe CC BY-SA di Wikipedia, senza API): valutati per i governanti del 1444,
  non usati (`docs/rulers.md`).
