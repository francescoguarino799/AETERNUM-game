# Fase 2.14 — Salvataggio e caricamento: le riserve della 2.13

## 1. Campo del nome (`ui::text_field`)

| Funzione | 2.13 | 2.14 |
|---|---|---|
| Cursore | solo alla fine | si muove: frecce, Home, Fine, clic nel testo |
| Selezione | nessuna | Maiusc+frecce, Maiusc+Home/Fine, Maiusc+clic, Ctrl+A; fascia di selezione nel colore delle righe scelte |
| Cancellazione | Backspace dell'ultimo carattere | Backspace prima del cursore, Canc dopo, la selezione intera; sempre caratteri interi (UTF-8) |
| Appunti | nessuno | Ctrl+C, Ctrl+X, Ctrl+V con gli appunti di sistema (`SDL_GetClipboardText`/`SDL_SetClipboardText`); un a capo incollato diventa uno spazio, i caratteri di controllo cadono, il limite di caratteri vale anche per l'incolla |
| Scrittura | alla fine | al cursore; sostituisce la selezione; Unicode con il metodo di input di sistema |
| Testo lungo | la parte finale | scorre per tenere in vista il cursore |
| Focus all'apertura della pagina Salva | no | sì |
| Tasti di gioco mentre si scrive | presi dal campo | anche frecce, Home, Fine e le combinazioni di modifica |

Le protezioni del nome non cambiano (`game::check_save_name`, [PHASE_2_13_SAVE_SYSTEM.md](PHASE_2_13_SAVE_SYSTEM.md) § 4):
- vuoto;
- separatori e `../`;
- caratteri vietati;
- nomi riservati;
- lunghezza;
- collisioni con conferma.

Si applicano al valore finale, comunque sia stato scritto: a mano o incollato. Gli stessi test della 2.13 passano
(`SaveCatalog.*`, `SaveSystem.*`). Il nome scritto da tastiera nel percorso `s214_keyboard`, con un trattino aggiunto in
fondo, è diventato il file atteso.

Test: `TextField214.CaretMovesAndEditsInTheMiddle`, `SelectionCopyCutPasteAndSelectAll`,
`EditingChordsAreTheFieldsOnlyWithTheFocus`, `SaveCatalog.TextFieldTypesDeletesSubmitsAndKeepsTheGamesKeys` (2.13, ancora
valido).

## 2. Caricamento

Il caricamento ora è in due fasi:

1. **Su un altro thread:** lettura del file, verifica dell'integrità, migrazione in memoria, ricostruzione del mondo in una
   simulazione nuova, controllo degli invarianti (`sim::load_save`, invariato). Non tocca la partita in corso.
2. **Sul thread del gioco:** la partita nuova prende il posto della vecchia, i sistemi vengono reinstallati, mappa ed
   etichette ricostruite (`finish_load`).

La finestra «Caricamento in corso…»:
- **Fase 1.** Dice «fase 1 di 2, lettura del file, verifica dell'integrità e ricostruzione del mondo» e i secondi trascorsi.
  Offre «Annulla» (anche con Esc): il risultato, quando arriva, viene scartato e nulla cambia. Il thread non può essere
  interrotto a metà, quindi finisce da solo e la sua memoria viene liberata. All'uscita il gioco lo aspetta.
- **Fase 2.** Dice «fase 2 di 2, la partita prende il posto di quella in corso». Non si può annullare: è la sostituzione
  stessa.
- **Mai due insieme.** Un secondo clic non avvia nulla; un salvataggio in scrittura viene atteso prima di sostituire la
  partita.

| Misura (partita del mondo, Impero ottomano, 1444) | Valore |
|---|---|
| Fase 1, sull'altro thread | circa 1,0 s (1037–1048 ms nei log) |
| Fase 2, sul thread del gioco | 150–175 ms |
| Prima della 2.14: tutto sul thread del gioco | 1–2 s di finestra ferma |

Un indicatore di avanzamento in percentuale non c'è. `load_save` è in `src/sim` e non riporta l'avanzamento delle sue
fasi interne, e modificarlo per un indicatore sarebbe un intervento cosmetico su `src/sim`, che il brief esclude. Il tempo
trascorso e la fase in corso sono quello che si può dire senza inventare.

Il comando `load NOME` degli script resta sincrono. I caricamenti degli script dalle pagine sono attesi nello stesso
fotogramma, per regressioni deterministiche. `hold-load on` lascia vedere lo stato «in corso» (schermata `05b_loading`),
`wait-load` lo attende.

## 3. Schermata della nazione

Rifatta sui componenti: [PHASE_2_14_VISUAL_POLISH.md](PHASE_2_14_VISUAL_POLISH.md) § 2.

## 4. Scala dell'interfaccia

I passi reali sono 85, 90, 95, 100, 105, 110, 115, 120, 130, 140, 150%. **Il 125% non c'è**: la 2.13 lo chiedeva a
`--ui-scale` e otteneva 120%. Nella 2.14 le prove a 1366×768 sono dichiarate al 120%. Non è stato aggiunto un passo
alla scala per far tornare il numero del brief.

## 5. Verifiche ripetute della 2.13

- **Suite.** I test `Save.*`, `SaveSystem.*` e `SaveCatalog.*` fanno parte delle suite CI e Release ([PHASE_2_14_REPORT.md](PHASE_2_14_REPORT.md)).
- **Percorso visivo.** `s213_views` è stato rieseguito sulla build finale alle quattro misure: salvataggio, sostituzione,
  file problematici, caricamento, F9 su un file danneggiato.
- **Tastiera.** `s213_keyboard` e `s214_keyboard`.
