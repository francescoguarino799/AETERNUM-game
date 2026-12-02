# Fase 2.9 — Map Mode Selector, Heraldry & Visual Refinement: audit

Stato all'inizio: `main` a `68796ca`, 356 voci in `git status` (lavoro locale delle fasi 2.3–2.8, conservato), suite CI e
Release della 2.8 verdi (1425 superati + 1 saltato). Gioco chiuso.

## 1. Selettore delle modalità cartografiche

| Domanda | Stato trovato |
|---|---|
| Come funziona | `draw_map_lens` (`src/app/thematic_ui.cpp`): 5 quadrati nativi (`overlay_rect`) in colonna contro il bordo destro, icone native `HudIcon` (bandiera, moneta, tempio, grafico, montagna), geometria `game::map_lens_boxes` (pixel, `hud_.scale`) |
| Eventi | `hud_hit` (aree native del router, `hud_blockers_`), suggerimento nativo; nessun focus, nessun Tab, nessuna freccia |
| Modalità reali | `render::MapMode`: Fisica, Politica, Province, Revisione, Diagnostica, Mari, Economia, Religione, Evoluzione. Il selettore ne mostra 5 (Politica, Economia, Religione, Evoluzione, Fisica); le 4 di sviluppo solo con i tasti 3–6 e `--debug`. I mercati non sono una modalità: sono la rete commerciale della mappa economica (`draw_markets`, legenda) |
| Scorciatoie | tabella `app/commands.cpp`: 1 Fisica, 2 Politica, 7 Economia, 8 Religione, 9 Evoluzione (3–6 sviluppo) → `run_command` → `apply_mode` |
| Legende | seguono `mode_` a ogni fotogramma (`draw_political_legend`, `draw_thematic_legend`); `apply_mode` ricarica colori, tematica, evidenziazione |
| Icone disponibili | 47 Lucide 0.460.0: c'erano `flag`, `coins`, `globe`, `map`, `landmark` (già Governo); **mancavano** montagna, linea del tempo, un simbolo religioso |
| Icone poco chiare | il «tempio» nativo era un frontone classico; Lucide offre solo `church`, una chiesa cristiana: sbagliata per la mappa religiosa di un mondo con molte fedi |
| Test | `MapModes.SelectorStandsClearOfTheOtherControls` (geometria nativa, 4 misure, scala 1) |

## 2. Araldica

- Registro `data/heraldry/heraldry.json` (304 voci, generato da `scripts/heraldry/build.js` con le decisioni motivate di
  `review.js`), immagini in `assets/heraldry/<entità>/`, attribuzioni generate.
- Mappatura: `nation.entity_id` → record → `heraldry::primary_symbol` → `game::card_symbol` → `state_symbols_[tag]`
  (`atlas_ui.cpp`). Caricamento: `emblem_texture(file, urgent)`, una texture per file, al più 4 decodifiche per fotogramma
  salvo urgenza, un errore ricordato (`failed`) e il segnaposto.
- Ripiego: colore dello Stato (bandiere delle battaglie e degli assedi, colonna sinistra) o segnaposto (pannello).
- `aeternum_heraldry check`: 300 nazioni, 111 con simbolo, 139 immagini decodificate, 0 errori, 4 avvisi (2 immagini
  identiche fra entità, un autore mancante, un elemento Wikidata condiviso).
- **Le bandiere a colore della 2.8 (Zurigo, Confederazione) non sono un errore del loader**: le due entità non hanno
  simbolo (la Confederazione ha 5 immagini scartate con motivo; Zurigo non era mai stata cercata).
- Parti delle 15 guerre dello scenario senza simbolo: 22 su 30 (Ungheria, Confederazione, Zurigo, Sforza nella Marca,
  Etiopia, Adal, Bornu, Bulala, Timbuctù, Mali, Lan Na, Bahmanidi, Vijayanagara, Malwa, Mewar, Oirati, Ming, Champa,
  Đại Việt, Tarasco…). Nove di queste non erano mai state cercate su Commons.

## 3. Guerre dello Stato governato

- Il modello `game::war_fronts` (2.8) legge il registro della guerra. Per le guerre **dello scenario** la simulazione
  apre il registro il primo mese con il motivo `unstated` (`sim/war_peace.cpp`, `negotiate`): il suo primo Stato è
  l'ordine della relazione nei dati, non chi l'ha dichiarata, e la data è quella dell'apertura del registro. **Difetto
  della 2.8**: il pannello diceva «dichiarata da te» e una data per queste guerre.
- Guerre reali giocabili: nello scenario la Francia (con l'Inghilterra) e l'Impero ottomano (con Karaman, i Castriota,
  l'Ungheria) sono in guerra dal primo giorno: si possono mostrare senza fixture.

## 4. Pannello della nazione: CPU

- `draw_state_card_ui` → `prepare_state_card` → `build_card` **a ogni fotogramma**: `build_state_card` più le schede
  Economia, Guerra, Diplomazia, Commercio, Corte, Politica, Simbolo, tutte lette dalla simulazione; poi la pagina è
  impaginata due volte (misura e disegno, con il testo a capo).
- Nessuna misura per parte esisteva: solo il totale (`panel CPU`).

## 5. Rischi

| Rischio | Mitigazione |
|---|---|
| Cambiare il percorso delle modalità | il selettore chiama `run_command(map.mode.*)`, lo stesso dei tasti |
| Icone con provenienza mista | le Lucide restano nel loro file con l'impronta della release; l'icona originale in un file proprio (`aeternum.json`), mai con un nome Lucide (`Icons::add` rifiuta i nomi già presenti) |
| Stemmi attribuiti male | stesse regole di revisione, decisioni scritte in `review.js`, pipeline riproducibile offline |
| Cache con dati vecchi | chiave esplicita + età massima, confronto nel gioco con un modello ricostruito (`card check`) |

## 6. Piano tecnico

[PHASE_2_9_PLAN.md](PHASE_2_9_PLAN.md).
