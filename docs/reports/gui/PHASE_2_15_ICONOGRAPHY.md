# Fase 2.15 — Iconografia

## 1. Inventario (`src/ui/icons.cpp`, `IconRegistry`)

| | Numero |
|---|---:|
| Nomi semantici | 58 |
| Glifi diversi usati | 49 |
| di cui Lucide (licenza ISC, `assets/ui/icons/`) | 48 |
| di cui disegnati per AETERNUM | 1 (`aeternum-sanctuary`) |
| Glifi Lucide presenti ma non usati | 1 (`circle-alert`) |

Un solo sistema di icone, un solo tratto (1,5 a 24 unità), colori dai token del tema. Il set è coerente; la domanda di
questa fase è se **uno stesso glifo con due significati** confonde.

## 2. Glifi condivisi

| Glifo | Significati | Decisione | Perché |
|---|---|---|---|
| `chevron-left` | `nav.previous` / `panel.expand` | **KEEP** | stessa azione fisica (verso sinistra), contesti che non si incontrano |
| `chevron-right` | `nav.next` / `panel.collapse` | **KEEP** | idem |
| `play` | `time.play` / `game.resume` | **KEEP** | «riprendi» è lo stesso gesto, nel menu di pausa e nella barra |
| `history` | `game.continue` / `map.evolution` | **REPLACE** → `game.continue` usa `play` | l'orologio all'indietro dice «storia», ed è giusto per la mappa dell'evoluzione; «Continua» è riprendere la partita, come «Riprendi» |
| `flag` | `game.new` / `map.political` | **KEEP** | il menu principale e il selettore delle mappe non sono mai visibili insieme; entrambi i significati sono «uno Stato» |
| `globe` | `game.scenarios` / `minimap.world` | **KEEP** | idem: menu contro minimappa |
| `scroll-text` | `app.credits` / `nav.journal` | **KEEP** | idem: menu contro partita |
| `coins` | `hud.treasury` / `map.economy` | **KEEP, da tenere d'occhio** | sono visibili insieme (barra in alto e selettore a destra). Il selettore ha sempre l'etichetta «Economia» sotto l'icona, la barra ha la cifra accanto: il contesto distingue. Non cambiato per non toccare il significato delle scorciatoie |
| `swords` | `hud.wars` / `nav.war` | **KEEP** | stesso concetto (le guerre) in due posti: è coerenza, non ambiguità |

Il cambio è uno: `src/ui/icons.cpp`, voce `game.continue`. Nessuna scorciatoia cambia.

## 3. Icona non usata

`circle-alert` resta nel set: è il glifo di riserva per gli avvisi, il file è piccolo e toglierlo non cambia nulla per il
giocatore. **KEEP.**

## 4. Candidato A09 (2.14): barra della mappa nella selezione della nazione

Pulsanti con il solo testo. **KEEP.** Le stesse funzioni nella partita hanno icona ed etichetta; qui sono quattro e il
testo basta. Aggiungere icone sarebbe un altro elemento per ogni pulsante senza un'informazione in più.

## 5. Limite

Nessuna icona nuova disegnata. L'unica icona propria (`aeternum-sanctuary`) è della fase 2.8; un set di icone del
Quattrocento (sigilli, strumenti) richiederebbe un illustratore e non è stato tentato.
