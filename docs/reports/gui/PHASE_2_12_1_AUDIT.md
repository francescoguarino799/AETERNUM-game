# Fase 2.12.1 — Gap Closure, Flag Coverage & Historical Consistency: audit

## Stato all'inizio

30 novembre 2026: `main` a `68796ca`, 424 voci in `git status`. Sono il lavoro conservato delle fasi precedenti, 2.12
compresa. Nessun processo del gioco aperto. I rapporti 2.10, 2.11 e 2.12 sono stati riletti; i numeri qui sotto vengono
dal repository, non dai rapporti.

L'inventario delle lacune è riproducibile: `node scripts/heraldry/review_inventory.js .` riscrive
`data/heraldry/{review_inventory,flag_inventory}.*`. I conteggi della colonna 2.12.1 sono quelli a fine fase.

## Confronto delle lacune

| Lacuna | 2.10 | 2.11 | 2.12 | 2.12.1 | Come si misura |
|---|---|---|---|---|---|
| Nazioni con almeno un simbolo | 127 | 129 | 130 | 130 | `aeternum_heraldry check` |
| Immagini (nazioni della campagna) | 155 | 157 | 158 | 158 | idem; 159 con Grande Perm, entità del dataset ma non nazione della campagna |
| Nazioni senza alcun simbolo | 173 | 171 | 170 | 170 | idem |
| Nazioni senza bandiera vera e propria | — | — | non misurato (tutte le 67 immagini `flag` contavano come bandiere) | **286** (14 con bandiera) | `flag_inventory.json` |
| Nazioni senza bandiera né altra insegna su drappo | — | — | 234, non separato | 234 | idem |
| Nazioni senza stemma | — | — | 227 | 227 | idem |
| Nazioni con solo simboli della casa regnante | — | — | 21 | 21 | idem (`aeternum_heraldry check`: «house only») |
| Nazioni con più simboli | — | — | 28 | 28 | idem |
| Simboli non verificati da una persona | 155 | 157 | 158 | 158 | `human_review.json` vuoto |
| Simboli di un'altra entità (stessa immagine) | Austria e Austria Anteriore; Bisanzio e Morea | gli stessi | gli stessi | gli stessi, motivati (domini della stessa casa; despotato dei Paleologi) | `review_inventory.json`, `same_image_pairs` |
| Elemento Wikidata condiviso | Q62623 (Norvegia, Svezia, Unione di Kalmar) | idem | idem | idem: dal dataset, avviso del controllo | `aeternum_heraldry check` |
| Simboli con fonte non documentata a sufficienza (classe D) | 91 | 88 | 88 | 88 | classi A–D |
| Classi A / B / C / D | 2 / 51 / 11 / 91 | 3 / 50 / 16 / 88 | 3 / 50 / 17 / 88 | 3 / 50 / 17 / 88 | idem |
| Licenze incomplete | 0 | 0 | 0 | 0; licenze ricontrollate oggi file per file alla fonte: nessuna cambiata | `license_recheck.js` |
| Autore accreditato al caricatore | 12 | 12 | 12 | 12, dichiarati come tali | `uploaders.json` |
| Asset non caricati dal gioco | 0 | 0 | 0 | 0 | script `heraldry inventory` |
| Punti dell'interfaccia senza nulla per uno Stato senza simbolo | non misurato | non misurato | intestazione del pannello della nazione e della provincia | 0 | § 3 di [PHASE_2_12_1_FLAGS.md](PHASE_2_12_1_FLAGS.md) |
| Fallback dichiarato come tale | riquadro tratteggiato nel menu e nella barra; colore pieno non dichiarato altrove | idem | idem | insegna provvisoria uguale ovunque | idem |
| Tipo d'insegna delle bandiere (stendardo, carta nautica, battaglia…) | non registrato | non registrato | non registrato | 67 su 67 | `insignia.json` |
| Decisioni umane pendenti | 155 | 157 | 158 | 158 | — |
| Prestazioni non verificate o incomplete | — | — | scheda Guerra −25 % non raggiunto; seconda GPU e densità 2 non disponibili | idem; i rapporti ora danno p50, p95, p99, massimo, campioni e durata | [PHASE_2_12_1_PERFORMANCE.md](PHASE_2_12_1_PERFORMANCE.md) |

## Che cosa mancava, nel dettaglio

### 1. Bandiera e insegna confuse

Le 67 immagini di tipo `flag` comprendevano:
- stendardi d'armi dei sovrani (24);
- bandiere che le carte nautiche occidentali attribuiscono a Stati lontani (14);
- insegne di battaglia di Grunwald e simili (7);
- insegne dinastiche, ecclesiastiche, un pennone e una bandiera commerciale.

Il pannello le chiamava tutte «Bandiera dello Stato». Le bandiere vere e proprie dello Stato o del Comune sono 14, di cui
5 documentate (classe A o B).

### 2. Fallback incoerente

Uno Stato senza simbolo appariva in modo diverso secondo il punto dell'interfaccia:
- riquadro tratteggiato vuoto: barra e nuovo gioco;
- colore pieno non dichiarato: colonna delle guerre, relazioni, stendardi degli eserciti;
- niente: intestazione del pannello della nazione e della provincia, enciclopedia.

### 3. Fonti consultate

Delle 24 schede della 2.12, solo 3 si basano su un confronto con l'originale: Ungheria, Castiglia, Inghilterra. Le
altre 21 si basano sulla descrizione del file. Le schede non lo dicevano.

### 4. Prestazioni

Il rapporto della 2.12 dava tabelle complete, ma non il numero di campioni né la durata. Per la barra dava solo p99 e
massimo.

## Hardware

Invariato dalla 2.12:

| Componente | Valore |
|---|---|
| CPU | Intel Core i7-12700 |
| RAM | 15,7 GB |
| GPU | Intel UHD Graphics 770, driver 32.0.101.7084 (l'unica) |
| Schermi | 1920×1080 e 1680×1050, densità 1 |

## File coinvolti

| Area | File |
|---|---|
| Dati | `data/heraldry/insignia.json` (nuovo), `heraldry.json`, `report.*`, `inventory.*`, `review_inventory.*`, `flag_inventory.*`, `image_quality.*`, `license_recheck.json` (nuovi), `review_proposals.json` |
| Strumenti | `scripts/heraldry/{build,review,review_inventory}.js`; nuovi `image_quality.js`, `license_recheck.js`, `flag_sheet.ps1` |
| Modello e controlli | `src/heraldry/heraldry.{hpp,cpp}` |
| Gioco | `src/game/emblems.{hpp,cpp}` |
| Applicazione | `src/app/{application.hpp,application.cpp,atlas_ui,army_ui,editor_mode,left_panels,menu_ui,miniature_ui,politics_ui,province_ui,start_ui,ui_components}.cpp` |
| Test | `tests/test_heraldry_symbols.cpp` |

Nessuna modifica a `src/sim/` né ai salvataggi.
