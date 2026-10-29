# Interfaccia strategica

La mappa occupa tutta la finestra. Intorno restano solo le parti fisse: barra
in alto, barra a sinistra, minimappa. Il pannello della nazione compare solo
quando si seleziona qualcosa.

Codice:

- `src/game/hud.{hpp,cpp}`: logica pura, coperta da `tests/test_hud.cpp`. Contiene gli indicatori, i rapporti, la scheda
  «Provincia», l'ordine delle schede, la geometria della minimappa, lo
  scorrimento del pannello e la disposizione.
- `src/app/hud_ui.cpp`: barra superiore, barra laterale, minimappa, icone,
  cornici, suggerimenti, mappe disegnate fuori schermo.
- `src/app/panel_ui.cpp`: il pannello della nazione.
- `src/app/style.hpp`: una sola tavolozza: bronzo scuro, oro antico, pergamena,
  inchiostro, vino per ciò che è attivo.

## Disposizione

| Parte | Dove | Contenuto |
|---|---|---|
| Barra superiore | tutta la larghezza, 52 px a 1600×900 | rosa dei venti e AETERNUM; simbolo dello Stato governato (clic: il suo pannello); indicatori; «IN PAUSA»; data; pausa e cinque velocità; menu |
| Barra sinistra | colonna di 6 pulsanti tondi | Governo, Società, Economia, Guerra ed eserciti, Diplomazia (il pannello del proprio Stato su quella scheda; di nuovo: chiude), Registro (J) |
| Minimappa | in basso a sinistra | il mondo intero, il rettangolo della vista (in due parti oltre la linea del cambio di data); sotto: stemmi, legenda, vista del mondo, comandi (F1) |
| Selettore delle mappe | colonna stretta sul bordo destro, centrata tra la barra e la rosa dei venti; accanto al pannello quando è aperto | politica, economica, religiosa, evoluzione, fisica ([cartography.md](cartography.md)); i pulsanti di mappa politica e fisica che stavano sotto la minimappa sono passati qui |
| Pannello della nazione | a destra, tutta l'altezza, circa un terzo della larghezza | nascosto all'avvio; scorre dal bordo destro in 0,18 s |
| Rosa dei venti | in basso a destra | lascia il posto al pannello |

`game::layout_hud` adatta le misure alla finestra (scala tra 0,85 e 1,35 della
misura di progetto 1600×900). Il test controlla che barra, colonna, minimappa
e pannello non si sovrappongano e che i 6 pulsanti ci stiano a 1280×720,
1366×768, 1600×900, 1920×1080, 2560×1440 e 3200×1800 (densità 2). Su una
finestra bassa i pulsanti che non ci stanno sopra la minimappa vengono tolti.

I nomi della mappa evitano le parti fisse e il pannello. Clic, rotella e
passaggio del mouse sulle barre non arrivano alla mappa: nessuna provincia
viene selezionata o evidenziata sotto un pannello.

## Indicatori della barra superiore

`game::strategic_indicators` usa solo valori della simulazione:

| Indicatore | Valore | Variazione | Suggerimento |
|---|---|---|---|
| Tesoro | `CountryEconomy::treasury` | saldo previsto del mese (`sim::forecast`) | entrate, uscite, saldo |
| Stabilità | `stability` (punti) | — | intervallo e effetto sulle entrate (`economy.json`) |
| Debito | somma dei prestiti, solo se ce ne sono | — | numero di prestiti |
| Province | province possedute | `-N` province occupate da un nemico | proprietà e controllo |
| Esercito | uomini nei reggimenti | `+N` in addestramento | reggimenti ed eserciti |
| Guerre | nemici in guerra (relazioni `war`) | — | con chi |

Prestigio, manodopera, popolazione e punti amministrativi non esistono nella
simulazione: non c'è un indicatore per loro. Senza economia restano province,
esercito e guerre. Un osservatore (nessuno Stato governato) vede la scritta
«Osservatore: nessuno Stato governato».

## Pannello della nazione

Si apre con:

- un clic su una provincia: lo Stato che la tiene, scheda Panoramica;
- un secondo clic su un'altra provincia dello stesso Stato: la scheda
  Provincia di quella provincia;
- il simbolo nella barra superiore o un pulsante della barra sinistra (il
  proprio Stato);
- lo stemma di uno Stato nei rapporti del pannello.

Un altro Stato aggiorna lo stesso pannello: non se ne apre un secondo.

Si chiude con:

- il pulsante ×;
- Esc: nell'ordine percorso proposto, esercito scelto, registro, pannello, poi
  il menu;
- un clic sul mare o su un punto senza provincia.

Il trascinamento della mappa non apre né chiude nulla. Un clic dentro il
pannello non arriva mai alla mappa.

All'avvio o al caricamento di una partita il pannello è chiuso: la telecamera
va sulla capitale, la selezione no. L'animazione si spegne in Opzioni,
«Animazioni dell'interfaccia».

### Struttura

- **Intestazione**: il simbolo dello Stato dal registro araldico (o il
  segnaposto tratteggiato «simbolo provvisorio»), il nome, la forma di
  governo, lo stato di verifica del simbolo. A destra c'è la carta del suo
  territorio, disegnata dalla mappa stessa fuori schermo una volta per Stato
  e per modo di mappa, con il territorio evidenziato. Non è un'immagine di
  paesaggio: il progetto non ne ha, e una stessa immagine per tutti sarebbe
  ingannevole.
- **Schede** (`game::order_tabs`), presenti solo se hanno dati:
  - Panoramica;
  - Provincia;
  - Governo;
  - Società;
  - Economia e Guerra (con una campagna in corso);
  - Diplomazia;
  - Storia;
  - Simbolo.
- **Panoramica**:
  - **Sovrano o capo politico**: titolo, nome completo e un elenco di voci
    (età sulla data della partita, religione, cultura, regno, casata, tratti,
    fonte), senza volti né riquadri vuoti ([rulers.md](rulers.md)).
    - Uno Stato senza sovrano identificato mostra che cosa lo governa.
    - La dinastia è scritta «non registrata nei dati».
  - **Dati in due colonne con il loro segno**: capitale, province,
    territorio, forma di governo, religione, cultura. Con una campagna in
    corso anche tesoro (con il saldo), esercito e guerre.
  - **Descrizione del dataset** (`Nation::notes`) in un riquadro.
  - **Rapporti** come stemmi cliccabili, divisi in «Alleanze e legami» e
    «Guerre e rivalità» (`game::relation_marks`: le relazioni dello scenario
    e le guerre dichiarate in partita). Senza dati: «Nessuno registrato nello
    scenario».
- **Provincia** (`game::add_province_tab`):
  - titolare (proprietà legale) e controllo, sempre separati;
  - capitale;
  - attribuzione e confidenza;
  - cultura, religione e popolazione se registrate;
  - sviluppo, occupazione in corso (giorni su 30), eserciti presenti;
  - «Assedio: non simulato» sulle province che si prendono solo con un
    assedio;
  - la nota del dataset.

  Una provincia senza Stato titolare apre lo stesso pannello con la sua sola
  scheda.
- **Pagina scorrevole**: la rotella sul pannello scorre la pagina, non la
  mappa. Intestazione e schede restano ferme. Una barra sottile a destra
  indica la posizione.

## Minimappa

Ha la geografia vera: la mappa del gioco disegnata fuori schermo a 640 pixel
di larghezza con i colori del modo attuale (`refresh_offscreen_maps`). Viene
ridisegnata solo quando cambiano colori o titolari (`apply_mode`), al massimo
ogni 2 secondi. Il rettangolo della vista viene da `camera.left/right/top/
bottom` a ogni fotogramma. Un clic sposta la vista lì; tenendo premuto la si
trascina.

## Icone

Sono disegnate nel codice con triangoli, linee e dischi (`draw_hud_icon`), in
un solo colore: moneta, bilancia, pergamena con sigillo, vessillo, spade,
corona, figure, trattato, libro, ingranaggio, bandiera, monte, scudo,
legenda, mondo, aiuto. Nessun file esterno, quindi nessuna licenza da
dichiarare (`ASSETS_LICENSES.md`).

## Comandi di script

Con `--editor-script` ([editor.md](editor.md)):

- `click X Y`: pressione e rilascio veri attraverso `handle()`, in coordinate
  della finestra;
- `wheel X Y [N]`: rotella;
- `mouse X Y`: movimento, per i suggerimenti;
- `tab N`: scheda del pannello, 0 = Panoramica;
- `close`;
- `pick LON LAT`.

`click` e `wheel` stampano lo stato del pannello (Stato e scheda), del
registro, il modo di mappa, lo scorrimento e lo zoom.

Sessione completa con le schermate: `artifacts/ui-redesign/`.

## Limiti

- La mappa stessa non è cambiata in questa fase: stessi dati di Natural Earth,
  nessuna texture di rilievo né rotta marittima (il gioco non ha flotte).
  Migliorarla richiede dati di rilievo con licenza verificata: è un lavoro a
  parte.
- Non ci sono illustrazioni di paesaggi né ritratti: il governante è un nome,
  sulla mappa e nel pannello (`docs/rulers.md`).
- La scheda «Tecnologia» non esiste: la simulazione non ha tecnologia.
- A 1280×720 il pannello è largo circa 410 pixel: le righe lunghe vanno a capo
  più spesso.
