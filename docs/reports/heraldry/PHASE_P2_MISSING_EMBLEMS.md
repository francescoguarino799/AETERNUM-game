# Priorità 2 — Completamento degli emblemi mancanti

## 1. Risultato

**Ogni nazione della campagna ha un emblema nel gioco.**

| | Nazioni |
|---|---:|
| simbolo storico (invariato) | 142 |
| emblema originale AETERNUM (nuovo) | **158** |
| insegna provvisoria | **0** |

Nessun nuovo simbolo storico: nessuna fonte nuova trovata in questa fase (`PHASE_P2_SOURCE_RESEARCH.md`). Le 158 nazioni
sono quelle che le fasi 2.8–2.12 avevano già cercato senza trovare un'immagine d'epoca con fonte e licenza. Il loro
record conserva il motivo (`missing_reason`), che il pannello mostra accanto all'emblema.

## 2. Che cosa sono

Emblemi **originali**, fatti per il gioco. **Non sono simboli storici** e non lo dicono mai:
- nel registro: `design_type: ai_original`, `found_via: aeternum_original`, stato storico `NON_VERIFICATO`, certezza
  bassa, nessuna fonte storica, periodo «emblema originale AETERNUM: nessun periodo storico»;
- nel controllo: `aeternum_heraldry check` rifiuta un originale con uno stato documentato, una fonte storica, un altro
  tipo di disegno o un ruolo diverso da quello dello Stato;
- nella classe documentaria: **O**, fuori dalla scala A–D. Una classe alta direbbe ciò che non sono; una bassa li
  confonderebbe con immagini storiche deboli;
- nel gioco: la didascalia è «Emblema originale AETERNUM» (o «Vessillo originale AETERNUM (non storico)»), lo stato
  «non storico · in attesa di revisione». La scheda «Simbolo» dice che non è storico, perché manca un simbolo storico, il
  concetto, la revisione, la fonte (il file SVG), l'autore e la licenza;
- negli elenchi: le grandi potenze consigliate nella schermata d'avvio restano scelte solo fra i simboli documentati.

## 3. Come sono fatti

Da `scripts/heraldry/originals.js`, regole scritte e uguali per tutte le nazioni.
- **Nessun modello di immagini**, nessun prompt, nessun materiale di terzi, nessun simbolo storico ripreso.
- **Deterministici**: la stessa esecuzione dà gli stessi file, byte per byte (`--check` e `build.js --offline --check`).
- **Formati**: il PNG che il gioco carica e l'SVG da cui viene, accanto: `assets/heraldry/<id>/original.{png,svg}`.

### 3.1 La forma segue la tradizione

| Forma | Nazioni | Perché (dal registro, campo `design_rationale`) |
|---|---:|---|
| scudo araldico | 18 | signori, città e comunità dell'Europa latina e del Mediterraneo cristiano: l'araldica è la loro tradizione |
| vessillo | 47 | sovrani del mondo islamico (stendardi, non stemmi); i regni cristiani del Caucaso e della Nubia, che le carte nautiche del XIV–XV secolo rappresentano con vessilli |
| pennone | 22 | regni indù e buddhisti dell'India e del Sud-est asiatico: richiama gli stendardi delle loro tradizioni senza riprenderne alcuno |
| sigillo quadrato | 5 | Ming, Joseon, Dai Viet, i regni tibetani: lo Stato si rappresentava con sigilli d'ufficio; il disegno è geometrico, **non una scrittura** |
| sigillo rotondo | 1 | Vjatka, repubblica della Rus' (bolle rotonde) |
| mon | 1 | Kamakura kubō, casata giapponese |
| tamga | 10 | khanati e confederazioni delle steppe (segni di clan e di sovranità) |
| insegna su asta | 7 | Stati mesoamericani (insegne portate in battaglia); un pannello geometrico, **nessun glifo** |
| insegna rotonda | 47 | dove le fonti consultate non documentano una tradizione di simboli per lo Stato nel 1444 (Africa subsahariana, Ande, Oceania, Haudenosaunee, popoli senza Stato centrale): **una forma neutra**, per non inventare uno stile «tipico» della regione |

La forma neutra è una scelta, non una mancanza. Disegnare per il Regno del Kongo o per gli Inca uno «stile africano» o
«andino» sarebbe proprio lo stereotipo che il brief vieta. L'insegna rotonda dice soltanto «questo Stato, in questo
colore».

### 3.2 Colore e figura

- **Colore**: il colore dello Stato sulla mappa politica, reso più saturo, con un metallo (oro o argento). Per le forme a
  un solo inchiostro (sigilli, mon, tamga) quel colore fa da inchiostro sulla piastrina di pergamena del gioco.
- **Figura**: solo geometria astratta:
  - partizioni, pezze;
  - losanghe, tondi, anelli, scaglioni, una stella a cinque punte (solo negli scudi);
  - motivi a quadrati e losanghe nei sigilli.

  **Mai** croci, mezzelune, scritte, glifi o animali: potrebbero passare per simboli reali o per affermazioni
  religiose.
- **Distinzione**: due emblemi non hanno mai lo stesso disegno (forma, partizione, figura e metallo) in tinte vicine
  (meno di 40° di tono); due miniature 32×32 non sono mai quasi uguali. Se lo sono, la variante cambia finché non lo
  sono più. Il controllo è in `originals.js --check` e nel test `EveryNationHasAnEmblemAndTheOriginalsSaySoInTheInterface`
  (immagini tutte diverse).

### 3.3 Revisioni del disegno fatte guardando i risultati

Il primo foglio dei 158 emblemi (`original_emblems/sheet_all.png`) mostrava difetti che solo l'occhio vede. Sono stati
corretti prima di consegnare:

| Difetto visto | Correzione |
|---|---|
| tre fasce in un cerchio = l'icona «menu» delle app; due scaglioni = una freccia «su»; un anello con un punto = un bersaglio | tolti fuori dagli scudi |
| sigilli a blocchi casuali, simili a pixel art | motivi ordinati (quadrati concentrici, reticolo di losanghe, quinconce) |
| un disco diviso a metà con un punto: un giocattolo | tolto; al suo posto il disco «controcambiato» |
| tamga con un tratto a punta: una freccia; con un anello in basso: un'ancora rovesciata (un simbolo) | punta sostituita da un ferro di cavallo; la coppia «ancora» esclusa |
| un pennone con fascia e anello all'asta: una chiave | sostituito da un orlo |
| i tratti delle tamga con le estremità squadrate, spezzati in piccolo | estremità arrotondate, tratto più spesso |
| gli Ainu (`ezo_ainu`) avevano un sigillo cinese, perché nella regione Corea-Giappone | la regola del sigillo vale solo per gli Stati con una cancelleria: ora insegna rotonda |

## 4. Registro di ogni originale

Per ciascuno, in `data/heraldry/heraldry.json` e `artifacts/phase-p2-national-identity/original_emblems/originals.json`:

| Campo | Contenuto |
|---|---|
| ID della nazione | `entity` |
| file | `assets/heraldry/<id>/original.png`, sorgente `original.svg` |
| data di creazione | 2026-12-02 |
| autore e metodo | `AETERNUM: regole scritte da assistant:claude in scripts/heraldry/originals.js`; nessun modello di immagini |
| concetto | forma e perché, colore, figura (`design_rationale`) |
| riferimenti culturali | tradizione dei simboli, tipo politico, area, religione registrata (`generation_prompt`, che qui è la specifica) |
| revisione umana | `pending_review` |
| diritti | opera del progetto, nessun materiale di terzi; nessuna licenza propria assegnata d'ufficio (`PHASE_P2_LICENSES.md`) |

## 5. Verifica nel gioco

`PHASE_P2_VISUAL_QA.md`: 300 emblemi caricati come texture a quattro dimensioni, 0 falliti. Le schermate mostrano:
- elenco della nuova partita;
- barra e pannello;
- scheda «Simbolo»;
- mappa;
- nazioni senza territorio;
- una nazione per forma e per area.

## 6. Limiti

- **Nessuno li ha approvati.** Sono `pending_review` finché una persona non li esamina (blocco 5 della pagina di
  revisione).
- **Le forme sono scelte per tradizione, non per nazione**: un sultanato del Bengala e uno dell'Arabia hanno entrambi un
  vessillo. La differenza è nel colore e nella figura, non nello stile.
- **Le figure sono astratte per scelta**: riconoscibili, non evocative. Un illustratore con fonti per ogni cultura farebbe
  di più; il progetto non ha inventato iconografie che non può documentare.
- **La copertura storica non è cambiata**: 158 nazioni restano senza simbolo storico, e la ricerca di fonti continua
  (`PHASE_P2_SOURCE_RESEARCH.md`).
