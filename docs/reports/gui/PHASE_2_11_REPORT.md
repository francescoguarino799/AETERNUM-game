# Fase 2.11 — Human Heraldry Review, Font Coverage & Frame-Pacing: resoconto

## A. Stato della fase

**COMPLETATA CON RISERVE.** La parte tecnica è completa e verificata; la revisione storica umana è predisposta ma non
fatta (nessuna persona ha ancora approvato un simbolo), e alcuni fotogrammi singoli del pannello superano ancora i 10 ms.
La 2.12 non è iniziata.

Documenti: [audit](PHASE_2_11_AUDIT.md), [piano](PHASE_2_11_PLAN.md), [revisione araldica](PHASE_2_11_HERALDRY_REVIEW.md),
[caratteri](PHASE_2_11_FONT_COVERAGE.md), [prestazioni](PHASE_2_11_PERFORMANCE.md). Prove in `artifacts/phase-2.11/`.

## B. Audit iniziale

- Repository: `main` a `68796ca`, 400 voci in `git status` (lavoro delle fasi precedenti, conservato). Nessun commit,
  nessun push, nessun cambio di branch, nessun `reset` o `clean`. `src/sim/` non è stato toccato; i salvataggi no.
- Problemi trovati: nessuna revisione umana e nessuno stato «da ricercare»; un GIF statico non letto dal gioco; l'atlante
  dei caratteri fermo a U+017F (Source Sans 3 aveva già tutto il vietnamita, IM FELL no); il pannello che ricostruiva il
  modello intero (12–15 ms) ~4 volte al secondo anche a partita ferma, con ~6 ms per ricalcolare le rotte commerciali a
  ogni controllo di un contratto; la barra superiore che costruiva lo stesso modello intero per leggere i titoli.
- Architettura: nessun componente nuovo dell'interfaccia; la cache del pannello della 2.9 diventa una cache per parti
  con lo stesso contratto di freschezza; il ripiego dei caratteri sta nell'atlante esistente.

## C. Revisione araldica

| | |
|---|---|
| Simboli esaminati (inventario) | 157 di 129 nazioni (inizio fase: 155 di 127) |
| Classi A / B / C / D | 3 / 50 / 16 / 88 (principale: 3 / 45 / 14 / 67) |
| Approvati da una persona | **0** |
| In attesa (`pending_review`) | 157 |
| Respinti o da ricercare da una persona | 0 |
| Nuovi asset | Vijayanagara (varaha, classe C), Serbia (stemmario Wernigeroder 1486–1492, dal GIF, classe C) |
| Fonte e licenza | entrambi pubblico dominio, pagina Commons e fonte nel registro e in `ATTRIBUTION.md` |
| Stati in guerra nel 1444 senza simbolo | 18 (prima 19); tutti cercati anche con ricerche mirate |

Sistema di revisione: classe documentaria (calcolata) e stato umano (`pending_review`, `approved`, `rejected`,
`needs_research`, solo da una persona) separati; registro `data/heraldry/review_inventory.{json,csv}` con autore e
caricatore distinti, problemi, revisore e data (vuoti); fogli di contatto per otto gruppi e un confronto; pagina
`artifacts/phase-2.11/heraldry/review.html` con le righe di decisione pronte; procedura in cinque passi. Il candidato
ungherese dello stemmario di Zurigo (circa 1340) è una fonte d'epoca ma il ritaglio include gli stemmi vicini: da
ritagliare a cura di una persona.

## D. Serbia

| | |
|---|---|
| Fonte | Commons, «Serbia, Wernigeroder Schaffhausensches Wappenbuch.gif»: lo stemma del Despotato nello stemmario Wernigeroder (1486–1492), pubblico dominio |
| Originale migliore | nessun SVG o PNG dello stesso foglio |
| Formato | GIF89a statico (1 fotogramma), 241×300, 256 colori, indice trasparente dichiarato e mai usato |
| Conversione | `scripts/heraldry/gif_to_png.js` (Node + zlib, solo nella pipeline), senza perdite; GIF animati rifiutati |
| Qualità | 0 pixel diversi su 72.300 rispetto a un decodificatore indipendente; PNG della pipeline identico byte per byte |
| Attribuzione | registro (`source.conversion`) e `ATTRIBUTION.md` («Modifica: …») |
| Nel gioco | caricato come gli altri simboli; il Despotato non ha province nello scenario del 1444 e quindi nessun pannello sulla mappa: lo stemma si vede nella schermata della nuova partita (immagini) e negli elenchi. Non approvato da una persona |

## E. Copertura dei caratteri

- Font esaminati: Source Sans 3 Regular e Semibold (release 3.052R completa), IM FELL English e English SC.
- Glifi mancanti: nessuno in Source Sans 3; 96 delle 134 lettere vietnamite e i segni combinanti in IM FELL. Il «?» della
  2.10 veniva dall'atlante del motore.
- Soluzione: intervalli Latin Extended-B, segni combinanti e Latin Extended Additional nell'atlante; composizione delle
  lettere con segni combinanti (tabelle generate dai dati Unicode); ripiego su Source Sans 3 Regular solo per le lettere
  che IM FELL non ha, all'altezza della x e delle maiuscole di IM FELL, in maiuscoletto nel maiuscoletto.
- Licenze: nessun font nuovo (Source Sans 3 e IM FELL, SIL OFL 1.1, già distribuiti); `THIRD_PARTY.md` dice il nuovo
  uso di Source Sans 3. Copie delle licenze in `artifacts/phase-2.11/fonts/`.
- Test: quattro nuovi `UiTextVietnamese.*` (tutte le lettere e i toni, testi reali, segni combinanti, italiano e inglese
  invariati al centesimo di pixel, linea di base, maiuscoletto). Nel gioco: nessun «has no glyph» per lettere vietnamite
  nei log dell'integrazione.

## F. Prestazioni del pannello della nazione

Profilazione, cause e modifiche in [PHASE_2_11_PERFORMANCE.md](PHASE_2_11_PERFORMANCE.md). In sintesi (tre giri
alternati, stesso binario, ms):

| Scena | p50 | p95 | p99 | massimo |
|---|---|---|---|---|
| ferma, panoramica: 2.10 → 2.11 | 1,55 → 1,42 | 19,86 → **4,07** | 24,55 → 6,83 | 35,71 → 8,25 |
| ferma, Guerra | 1,64 → 1,63 | 19,03 → **7,87** | 25,60 → 9,86 | 29,14 → 14,57 |
| ferma, scheda 5 | 2,20 → 2,46 | 18,49 → **7,13** | 21,45 → 9,25 | 25,29 → 13,56 |
| in corso, Guerra (184–193 giorni simulati) | 10,37 → 5,64 | 22,06 → **10,37** | 27,08 → 13,40 | 37,71 → 17,37 |

Cache: modello a parti (la scheda aperta e l'intestazione subito, le schede chiuse distribuite sui fotogrammi), rotte
commerciali riusate finché la rete non cambia (risultato identico per costruzione), barra senza modello intero.
Invalidazione: la stessa chiave della 2.9; nessun percorso scoperto trovato; scadenza di 250 ms mantenuta per ciò che si
vede, 2 s per i titoli delle schede chiuse. `card check` confronta il modello mostrato con quello costruito tutto
insieme: sempre uguale. Memoria: nessun aumento misurabile oltre la variazione fra i giri.

## G. GPU

Intel UHD Graphics 770, driver 32.0.101.7084, OpenGL 3.3.0 – Build 32.0.101.7084, 1920×1080, 100 %, VSync spento,
riscaldamento, tre giri delle scene 1–11. Interfaccia 0,14–0,65 ms, mappa > 90 % del frame. La variazione fra giri dello
stesso binario (fino a 0,14 ms sull'interfaccia, 4 ms sul frame) è dello stesso ordine dell'aumento di 0,1–0,3 ms
attribuito alla 2.9: non è un costo reale dimostrato, nessuna ottimizzazione. Nessuna seconda GPU: non misurata.

## H. Test

Eseguiti sulla versione finale, dopo l'ultima modifica ad asset, font e sorgenti (log in `artifacts/phase-2.11/logs/`):

| Prova | Esito |
|---|---|
| Build pulita CI (Clang, `-Werror`) e Release | 0 errori; 7 avvisi, tutti di terze parti (SDL3, googletest), come nelle fasi precedenti |
| Suite CI | **1444 passati, 1 saltato** (campione GRIB assente), 0 falliti, 1445 in tutto |
| Suite Release | **1444 passati, 1 saltato**, 0 falliti |
| Test nuovi | `CardParts.*` (9: calendario delle ricostruzioni, freschezza, identità, parte di una scheda), `UiTextVietnamese.*` (4); aggiornato `HeraldryReview.*` (129 mostrati, 157 simboli) |
| Integrazione 2.11 (1920×1080 e 1280×720 150 %) | uscita 0; nessuna lettera vietnamita senza glifo; `card check` uguale in ogni passo (Đại Việt, schede, 20 giorni, azione, calendario in corso); inventario araldico: **129 caricati, 0 falliti** |
| Integrazione 2.10, 2.9 (selettore a due misure, cache, araldica) | uscita 0, nessun errore; nomi delle province nei toast |
| Regressioni 2.8, 2.7 (due misure), 2.6, 2.5 (due misure), 2.4, 2.3 | uscita 0, nessun errore: **22 esecuzioni su 22** (`regress211_driver.log`) |
| Pipeline araldica | `build.js --offline --check` riproducibile; `aeternum_heraldry check` 0 errori |
| Test saltati | 1 (GRIB, come in tutte le fasi) |

Una prima esecuzione delle suite aveva **un test fallito** (`HeraldryReview.EverySymbolShown…`): i conteggi esatti non
erano stati aggiornati dopo l'aggiunta di Serbia e Vijayanagara (127→129, 155→157). Corretti i conteggi (il test resta
un'uguaglianza esatta), le suite sono state ripetute da capo. Le regressioni erano state eseguite sullo stesso binario del
gioco (la correzione tocca solo il file del test).

## I. Verifica visiva

`artifacts/phase-2.11/screens/` (57 immagini), da partite reali alle quattro misure (1280×720 150 %, 1366×768 125 %,
1920×1080 100 %, 2560×1440 150 %) e schermo intero in una finestra visibile; fogli araldici in
`artifacts/phase-2.11/heraldry/`. Esaminate:

| # | Vista | Dove | Esito dell'esame |
|---|---|---|---|
| 1 | simbolo controllato dalla pipeline | `nation/*_01_serbia_new_game` (Serbia, schermata della nuova partita) | stemma intero, non deformato, riga di stato «candidato, certezza bassa — da verificare» |
| 2 | simbolo provvisorio | `nation/*_02_athens_provisional` | armi Acciaiuoli, «Arme della casa regnante · periodo incerto · candidato» |
| 3 | simbolo mancante | `nation/*_03_hungary_missing` | colore dello Stato, «Simbolo non documentato · segnaposto provvisorio» |
| 4 | fogli di contatto | `heraldry/sheets/*.png` | leggibili, riquadri 240×180 |
| 5 | confronto candidato e fonte | `heraldry/confronto_candidato_fonte.png` | GIF e PNG uguali; ritaglio ungherese con gli stemmi vicini |
| 6 | scheda Guerra con simboli | `war/*_04_war_tab`, `*_07_several_wars` | emblemi delle parti in guerra |
| 7 | pannello della provincia con nomi | `nation/*_07_province_names`, `fonts/*_09_vietnamese_province` | nomi del dataset |
| 8 | toast con nome leggibile | `war/*_08_siege_toasts` | «Podunavlje», «Adalia», «Šumadija» |
| 9 | vietnamita nell'interfaccia | `fonts/*_09_vietnamese_province`, `*_10_…` | «Đại Việt (dinastia Lê posteriore)», «Lê Nhân Tông», «Đông Kinh»: nessun glifo vuoto, accenti interi |
| 10 | vietnamita nei titoli | `fonts/*_10_vietnamese_panel_and_map` | titolo IM FELL con le lettere del ripiego sulla stessa linea; sulla mappa «ĐẠI VIỆT» in maiuscoletto (in parte sotto la bandiera di un esercito) |
| 11 | pannello durante la ricostruzione | `nation/*_11_panel_while_running` | partita in corso (14 gennaio), scheda Guerra intera |
| 12 | pannello dopo l'aggiornamento | `nation/*_12_panel_after_update` | 31 gennaio; `card check` uguale al modello costruito ora |
| 13–15 | 1280×720 150 %, 1920×1080 100 %, 2560×1440 | prefissi delle misure | nessun troncamento nuovo; le etichette lunghe delle azioni e la riga di stato del simbolo si accorciano con «…» come prima |
| 16 | schermo intero | `fullscreen/visible_fullscreen_wars` | 1920×1080 a schermo intero (`window status`) |

Correzioni nate dall'esame: la provincia scelta per la Serbia era ottomana (il pannello mostrava l'Impero ottomano): le
quattro immagini sbagliate sono state tolte e la Serbia è mostrata dove il gioco la mostra; la scena «durante la
ricostruzione» non faceva avanzare il calendario (`wait` non lo fa): rifatta con `tick`.

## J. Open source

- Font: nessuno nuovo; Source Sans 3 Regular usato anche come ripiego di IM FELL (stessa licenza OFL 1.1).
- Asset: due immagini da Wikimedia Commons, pubblico dominio, con file d'origine, autore («sconosciuto», opere del XV
  secolo e del 1936) e la conversione dichiarata. `ASSETS_LICENSES.md` e `ATTRIBUTION.md` (generato) aggiornati.
- Nessuna dipendenza nuova (il convertitore GIF usa Node e zlib, già nell'ambiente; nulla nel gioco). HYDE 3.3 escluso.

## K. Riserve

| Gravità | Riserva |
|---|---|
| Alta | Nessun simbolo approvato da una persona: la revisione storica è predisposta (157 `pending_review`), non fatta |
| Alta | Una sola GPU integrata, nessuno schermo a densità 2 |
| Media | Massimi singoli del pannello oltre 10 ms: 13,6–14,6 a partita ferma (due scene), 17,4 a partita in corso (la scheda aperta si ricostruisce a ogni giorno che passa) |
| Media | La barra a pannello chiuso e partita in corso ha ancora p99 12,3 ms (era 17,2) |
| Media | 171 nazioni senza simbolo, fra cui 18 dei 28 Stati in guerra nel 1444; musei e archivi fuori da Commons non interrogati |
| Media | 88 simboli di classe D |
| Bassa | Nei titoli in IM FELL le lettere vietnamite con i toni hanno il disegno di Source Sans (alla stessa altezza) |
| Bassa | La Serbia non ha un pannello sulla mappa (nessuna provincia nello scenario): il suo simbolo si vede solo negli elenchi |
| Bassa | Il candidato ungherese dello stemmario di Zurigo va ritagliato da una persona |
| Bassa | Misure confrontabili solo dentro una sessione: la velocità della macchina cambia fra sessioni |

## L. Valutazione finale

I picchi del pannello avevano due cause precise, entrambe nel livello di presentazione: il modello ricostruito tutto
insieme e le rotte commerciali ricalcolate per ogni controllo. Correggerle ha portato il p95 da 18–22 a 4–10 ms senza
mostrare dati più vecchi di prima, e il confronto col modello costruito tutto insieme lo conferma. Il vietnamita era un
limite del motore, non del font: ora si legge senza un font nuovo. L'araldica ha un sistema di revisione completo,
due simboli in più con fonti d'epoca e una conversione verificata pixel per pixel. Manca la parte che solo una persona può
fare: approvare i simboli.

## M. Prossima fase (proposte per la 2.12, non iniziata)

- Revisione dei simboli da parte del manutentore, a partire dai 16 delle grandi potenze e dagli 11 degli Stati in guerra.
- Ricerca fuori da Commons (musei e archivi con diritti per oggetto) e ritaglio documentato dello stemmario di Zurigo
  per l'Ungheria.
- Ridurre il costo della scheda Guerra (negoziato, trono) se la simulazione offre interrogazioni più economiche.
- Un serif con il vietnamita per i titoli, se lo si vuole uniforme.
- Misure su un'altra GPU e su uno schermo a densità 2.
