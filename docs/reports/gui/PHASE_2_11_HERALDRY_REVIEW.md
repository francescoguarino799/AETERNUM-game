# Fase 2.11 — revisione araldica umana: sistema, inventario, ricerca, Serbia

**Nessun simbolo è stato approvato o respinto da una persona in questa fase.** Tutti i 157 simboli sono
`pending_review`. La fase prepara tutto il necessario perché il manutentore li riveda; le decisioni dell'assistente
(`assistant:claude`, sulle descrizioni dei file di Commons) sono proposte, non verifiche.

## 1. Due campi indipendenti

| Campo | Valori | Chi lo decide |
|---|---|---|
| Classe documentaria | A documentazione forte · B attendibile ma incompleta · C attribuzione incerta · D certezza bassa | calcolata da `scripts/heraldry/review_inventory.js` sui campi del registro (stato storico, fonti d'epoca riconosciute, periodo) |
| Revisione umana | `pending_review` · `approved` · `rejected` · `needs_research` | **solo una persona**, in `data/heraldry/human_review.json` (`reviewer` `person:` o `github:`) |

Un simbolo non diventa `approved` perché ha una fonte: la classe A dice che il file documenta bene, la revisione umana
dice che una persona l'ha controllato. `build.js` applica le decisioni (approvato → `verified` e
`VERIFICATO_STORICAMENTE` con nome e data della persona; respinto → fra gli scartati con il motivo; `needs_research` →
il simbolo resta, l'inventario lo segnala) e ignora, dicendolo, una decisione firmata da un assistente o con un valore
sconosciuto. Nessun test finge un'approvazione: la prova del flusso (2.10) usa un file temporaneo e un registro di
campione separato.

## 2. Registro di revisione

`data/heraldry/review_inventory.{json,csv}`, rigenerato da `node scripts/heraldry/review_inventory.js .`: una riga per
simbolo con entità, nome, regione, priorità, in guerra nel 1444, percorso, tipo, ruolo, principale o no, classe e motivo,
**stato della revisione umana, revisore e data (vuoti finché nessuno decide)**, nota, stato storico, certezza, periodo,
anni d'uso e di attestazione, fonti d'epoca, file e URL di Commons, **autore e caricatore distinti**, fonte indicata,
licenza, condividi allo stesso modo, modifiche (miniatura di Commons, o conversione dal GIF), **problemi** (autore non
indicato, autore sconosciuto, immagine condivisa, anni d'uso fuori dal 1444, fonte d'epoca lontana, armi della casa e non
dello Stato), immagini identiche. Una riga anche per ogni Stato senza simbolo, con il motivo.

| | Inizio fase | Fine fase |
|---|---:|---:|
| Nazioni con un simbolo | 127 | **129** |
| Simboli | 155 | **157** |
| Classe A / B / C / D (tutti) | 2 / 51 / 11 / 91 | **3 / 50 / 16 / 88** |
| Classe A / B / C / D (principale) | 2 / 46 / 10 / 69 | **3 / 45 / 14 / 67** |
| Approvati · respinti · da ricercare da una persona | 0 · 0 · 0 | **0 · 0 · 0** |
| In attesa (`pending_review`) | — | 157 |
| Autore accreditato al primo caricatore | 12 | 12 |
| Stati in guerra nel 1444 senza simbolo | 19 | **18** |

Le classi sono cambiate anche per una regola: `build.js` riconosce ora come fonti d'epoca gli stemmari Wernigeroder
(1486–1492), di Grünenberg (1483), di Wijnbergen (fine XIII secolo) e di Zurigo (circa 1340) quando la descrizione del
file li nomina. Ne sono toccati Serbia, Valacchia, Mann e Granada (classe C) e il Sacro Romano Impero (classe A: il suo
file cita lo stemmario Wernigeroder e il periodo comprende il 1444).

## 3. Fogli di contatto e pagina di revisione

`artifacts/phase-2.11/heraldry/`:

| File | Che cosa |
|---|---|
| `review.html` | la pagina per il manutentore: per ogni gruppo il foglio PNG e le schede dei simboli (immagine grande, classe e motivo, periodo, fonti d'epoca, licenza, autore e caricatore, modifiche, problemi, link a Commons, stato della revisione) con tre righe pronte da copiare in `human_review.json` (`approved`, `rejected`, `needs_research`); il procedimento in cinque passi; gli Stati senza simbolo con i candidati da riprendere |
| `sheets/1_grandi_potenze.png` … `8_attribuzioni_incomplete.png` | gli otto gruppi richiesti: grandi potenze (16), Stati in guerra nel 1444 (11), case regnanti (26), Stati italiani (26), europei (104), extraeuropei (27), classe D (88), attribuzioni incomplete (15) |
| `sheets/9_confronto_piu_simboli.png` | confronto degli Stati con più simboli e delle immagini condivise (59 simboli) |
| `confronto_candidato_fonte.png` | esempio di confronto: il GIF originale della Serbia e il PNG del gioco; il candidato ungherese scartato; un simbolo accettato con la sua fonte |
| `contact_sheets.json` | l'elenco da cui `scripts/heraldry/contact_sheets.ps1` disegna i fogli |

Riquadri di 240×180 px su bianco, proporzioni conservate; sotto ogni simbolo Stato, sigla e identificativo, tipo e
ruolo, classe e stato della revisione, fonte in breve.

## 4. Procedura per il manutentore

1. Aprire `review.html` (o il CSV); per ogni simbolo aprire il file su Commons dal link, leggere descrizione, fonte e
   licenza.
2. Confrontare la datazione con il 1444 (anni d'uso, o data della fonte che lo attesta).
3. Controllare che il simbolo sia dello Stato (o della sua casa, se così indicato), non di un omonimo, di un sovrano
   precedente o di un ramo diverso; segnalare un'attribuzione sbagliata con `rejected` e la nota.
4. Copiare in `data/heraldry/human_review.json` la riga `approved`, `rejected` o `needs_research`, con
   `person:Nome Cognome` (o `github:login`), la data e una nota.
5. Eseguire `node scripts/heraldry/build.js .`, `node scripts/heraldry/build.js . --offline --check`,
   `aeternum_heraldry check --report`, `node scripts/heraldry/review_inventory.js . --out=…` e i fogli.

Nulla di questo cambia il gioco mentre gira: il registro è letto all'avvio.

## 5. Ricerca: i 19 Stati in guerra nel 1444

34 ricerche mirate su Commons (stemmari, sigilli, monete, cronache, emblemi; `artifacts/phase-2.11/logs/heraldry_targeted.log`),
decise in `scripts/heraldry/review.js` (blocco `S211`).

| Stato | Esito |
|---|---|
| Vijayanagara | **accettato**: il varaha (cinghiale) con sole, luna e pugnale, insegna dei re su monete e concessioni, disegno dal *Vijayanagara Sexcentenary Commemoration Volume* (1936); certezza bassa, classe C |
| Ungheria | **scartato, da riprendere**: le fasce d'Árpád («VNGERN») nello stemmario di Zurigo (circa 1340, Museo nazionale svizzero, AG 2760), fonte d'epoca; ma il ritaglio su Commons contiene parti degli stemmi vicini. Scartati anche: armi personali del re Vladislao I (non rappresentano lo Stato), la «ricostruzione contemporanea» del suo stemma, il sigillo disegnato nel 1896, le armi degli Hunyadi (famiglia), monete, una pagina intera dello stemmario di Gelre |
| Zurigo, Confederazione | scene di cronache e stemmi dei comuni zurighesi (Edlibach, circa 1490): non isolabili |
| Etiopia, Oirati, Đại Việt, Ming, Bahmanidi | solo simboli successivi (Haile Selassie, Zungari, Nguyễn), fotografie di sigilli in un museo, monete |
| Adal, Mali, Timbuctù, Bornu, Bulala, Malwa, Mewar, Champa, Lan Na, Tarasco | nessun simbolo dello Stato fra i risultati; per la maggior parte di questi Stati non esiste un simbolo araldico in senso europeo, e nessuno è stato inventato |

Musei, archivi e biblioteche fuori da Commons (Met Open Access, Europeana, stemmari digitalizzati) non sono stati
interrogati in questa fase: è il passo successivo per l'Ungheria (un ritaglio documentato dello stemmario di Zurigo) e
per gli Stati europei.

## 6. Serbia: dal GIF al gioco

| | |
|---|---|
| Fonte | [File:Serbia, Wernigeroder Schaffhausensches Wappenbuch.gif](https://commons.wikimedia.org/wiki/File:Serbia,_Wernigeroder_Schaffhausensches_Wappenbuch.gif): lo stemma del Despotato («Hertzog despot zu Ratzn») nello stemmario Wernigeroder, 1486–1492 |
| Autore, licenza | autore sconosciuto (opera del XV secolo), pubblico dominio; caricato da Zoupan il 14 marzo 2014 |
| Ricerca di un originale migliore | nessuna versione SVG o PNG dello stesso foglio su Commons; il GIF è la riproduzione della pagina |
| Formato originale | GIF89a, **un solo fotogramma** (statico), 241×300, palette globale di 256 colori, indice trasparente 255 dichiarato ma mai usato nei pixel (immagine tutta opaca) |
| Conversione | `scripts/heraldry/gif_to_png.js` (Node e zlib, nessun programma esterno, nulla nel gioco): decodifica LZW, colori della palette invariati, trasparenza come alfa 0, righe interlacciate rimesse in ordine, GIF animati rifiutati; PNG RGBA. `build.js` lo applica ai GIF accettati, dal file originale, e lo scrive in `ATTRIBUTION.md` («Modifica: …») e nel registro (`source.conversion`) |
| Qualità | confronto pixel per pixel con un decodificatore indipendente (System.Drawing di Windows): **0 pixel diversi su 72.300**, differenza massima per canale 0. Il PNG della pipeline è identico byte per byte a quello verificato |
| Registro | `assets/heraldry/serbia/coat_of_arms.png`, stemma dello Stato, certezza bassa, attestato 1486–1492, classe C, `pending_review` |
| Nel gioco | caricato come texture con gli altri 128 (inventario dell'integrazione); pannello della Serbia nelle immagini della fase |

La Serbia resta **senza simbolo approvato** finché una persona non ne verifica l'attribuzione.

## 7. Verifiche

- `node scripts/heraldry/build.js . --offline --check`: «3 files identical (304 records)».
- `aeternum_heraldry check --report`: 0 errori, 3 avvisi noti (le due coppie volute, l'elemento Wikidata condiviso).
- `HeraldryReview.*`: inventario dei simboli mostrati, file, licenza, origine, autore, nessuno verificato, doppioni solo
  nelle coppie motivate (conteggi aggiornati a 129 e 157).
- Nel gioco: `heraldry inventory` carica tutti i simboli mostrati (regressioni della fase).

## 8. Limiti

- Le decisioni dell'assistente si basano sulle descrizioni di Commons; le fonti d'epoca nominate non sono state
  consultate.
- 88 simboli sono di classe D.
- La classe C dello stemma di Vijayanagara viene dalla parola «monete» nel testo della decisione: il disegno è del 1936.
