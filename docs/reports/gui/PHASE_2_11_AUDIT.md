# Fase 2.11 — Human Heraldry Review, Font Coverage & Frame-Pacing: audit

Stato all'inizio (27 novembre 2026): `main` a `68796ca`, 400 voci in `git status` (il lavoro delle fasi precedenti,
conservato), nessun commit. Il binario Release della 2.10 è stato copiato prima di ogni modifica, per le misure «prima».
I numeri della 2.10 sono stati riletti dal repository, non presi dal rapporto.

## 1. Araldica

| Domanda | Stato trovato |
|---|---|
| Simboli presenti | 155 immagini di 127 nazioni (su 300); 304 record nel registro |
| Caricati dal gioco | 127 su 127 mostrati (`heraldry inventory`, integrazione 2.10), 0 errori |
| Provenienza documentata | tutti: pagina Commons, licenza, URL, revisore e data; `build.js --offline --check` riproducibile |
| Revisione storica umana | **nessuna**: `data/heraldry/human_review.json` vuoto; tutti `candidate` |
| Classi documentarie | A 2, B 51, C 11, D 91 (simbolo principale: A 2, B 46, C 10, D 69) |
| Senza autore nella descrizione | 12 file: accreditati al primo caricatore (2.10), dichiarato come tale |
| Immagini identiche | Austria / Austria Anteriore, Bisanzio / Morea: volute e motivate |
| Simboli condivisi via Wikidata | Q62623 (Unione di Kalmar) per Norvegia, Svezia, Unione di Kalmar: viene dal dataset |
| Stati senza simbolo | 173, fra cui 19 dei 28 in guerra nel 1444 |
| Stati di revisione | il registro distingue `candidate` / `verified`, ma non «da ricercare»: manca un terzo esito per il manutentore |
| GIF della Serbia | `Serbia, Wernigeroder Schaffhausensches Wappenbuch.gif` (Commons, pubblico dominio): **statico** (1 fotogramma), 241×300, palette di 256 colori, indice trasparente 255 (mai usato nei pixel); nessuna versione SVG o PNG dello stesso foglio dello stemmario su Commons |

## 2. Caratteri

Controllata la tabella `cmap` dei file distribuiti (script `cmap.js` nella cartella di lavoro, risultati in
[PHASE_2_11_FONT_COVERAGE.md](PHASE_2_11_FONT_COVERAGE.md)):

| File | Lettere vietnamite (134 precomposte) | Segni combinanti U+0300 U+0301 U+0303 U+0309 U+0323 |
|---|---|---|
| `SourceSans3-Regular.ttf`, `-Semibold.ttf` (release 3.052R completa) | **tutte presenti** | presenti |
| `IMFeENrm28P.ttf`, `IMFeENsc28P.ttf` | **96 mancanti** (Ơ ơ Ư ư e quasi tutte le vocali con i toni) | mancanti |

La causa di «Đ?i Vi?t» **non è il font**: è l'atlante del motore (`render::FontAtlas`), che impacchetta solo U+0020–U+017F
più la punteggiatura. Le lettere oltre U+017F diventavano il carattere sostitutivo (interfaccia) o la lettera ASCII più
vicina (nomi sulla mappa, IM FELL). Non c'è composizione dei segni combinanti né un ripiego per i glifi assenti.

## 3. Pannello della nazione

| Domanda | Risposta |
|---|---|
| Perché 14–17 ms | la cache della 2.9 (`game::CardModelCache`) ricostruisce **tutto** il modello (base + 6 schede) in un fotogramma: 12–14 ms per l'Impero ottomano |
| Quanto spesso | a ogni cambio della chiave (giorni, registro, revisione dell'interfaccia, Stato, provincia, giocatore, persona in evidenza) e comunque ogni 250 ms: ~4 volte al secondo a partita ferma |
| Dove va il tempo | Economia ~7 ms, di cui ~6 da `sim::can_sign_contract`: la scheda passa `routes = nullptr`, e ogni controllo di un contratto ricalcola con Dijkstra tutte le rotte del mondo; Guerra ~4,7 ms (negoziato 2,1, guerre e occupazioni 1,3–1,5, trono 1,2–1,3) |
| Altri picchi | `player_view()` (barra superiore) costruiva il **modello intero** per leggere i titoli delle schede, ogni 2 s mentre il registro cresce, anche a pannello chiuso |
| Chi muove `card_revision_` | azioni del pannello (`run_card_button`), azioni ed ordini degli eserciti (`army_ui.cpp`, due punti), decisioni politiche (`politics_ui.cpp`), comandi dell'editor che cambiano titolare; il caricamento cambia sessione; l'IA e la simulazione cambiano la partita solo facendo passare i giorni (nella chiave) |
| Percorsi non coperti | nessuno trovato fra le chiamate che modificano `sim_->state()` nel livello app; non si può escludere un percorso futuro: la scadenza di 250 ms resta come protezione |
| Copie | ogni fotogramma copia il modello (≈13–16 mila caratteri) dalla cache al pannello: costo misurato nel p50 del pannello |

## 4. GPU

Una sola GPU (Intel UHD Graphics 770, driver 32.0.101.7084, OpenGL 3.3.0 – Build 32.0.101.7084) e un solo schermo
1920×1080 a densità 1. Nessuna seconda GPU né schermo a densità 2: non si può misurare qui.

## 5. File coinvolti

`scripts/heraldry/{build,review,review_inventory,search}.js`, nuovi `gif_to_png.js` e `contact_sheets.ps1`;
`data/heraldry/*`; `src/render/font.{hpp,cpp}`, nuovo `src/render/latin_tables.inc` (generato da
`tools/ui_design/latin_tables.js`); `src/ui/fonts.cpp`, `src/app/atlas_ui.cpp`; `src/game/state_card.{hpp,cpp}`,
`src/game/economy_card.{hpp,cpp}`; `src/app/{panel_ui,hud_ui,editor_mode}.cpp`, `application.hpp`; test nuovi
`tests/test_card_parts.cpp` e in `tests/test_ui_components.cpp`.

## 6. Rischi e strategia

| Rischio | Strategia |
|---|---|
| Dichiarare approvazioni umane | stato umano separato dalla classe; solo `person:`/`github:`; nessun test che finga un'approvazione |
| Perdere dettagli nella conversione del GIF | convertitore senza perdite, confronto pixel per pixel con un decodificatore indipendente (System.Drawing); GIF animati rifiutati |
| Cambiare l'aspetto dell'italiano e dell'inglese | il ripiego tocca solo i caratteri che IM FELL non ha; test di larghezze identiche con e senza ripiego |
| Mescolare stili nei titoli | il ripiego (Source Sans 3, già distribuito) è scalato all'altezza della x e delle maiuscole di IM FELL, maiuscoletto per il maiuscoletto; nessun font nuovo |
| Dati vecchi nel pannello | scheda visibile e intestazione sempre ricostruite al cambio della chiave e dopo 250 ms; schede nascoste (se ne vede solo il titolo) entro 2 s; `card check` confronta col modello costruito tutto insieme |
| Cache non invalidabile | la sola cache nuova è quella delle rotte commerciali, con una firma di tutto ciò che `TradeRoutes::rebuild` legge |
| Modificare la simulazione | nulla in `src/sim/`: la scheda passa alla funzione esistente le rotte che accetta già |

## 7. Revisione umana richiesta

Ogni simbolo (157 alla fine della fase) resta `pending_review` finché una persona non lo approva, lo respinge o lo manda
a nuova ricerca. Il candidato ungherese dello stemmario di Zurigo va ritagliato da una persona.
