# Fase 2.13 — Interfaccia ed esperienza

## 1. Un solo linguaggio visivo

Le schermate nuove o cambiate sono il menu principale, la pagina Scenari, Carica partita, Salva la partita, le domande di
conferma, la finestra d'errore e lo stato «in corso». Tutte usano gli stessi pezzi del menu e della pausa della fase 2.3:
- la colonna a sinistra, con le voci con icona e il segno d'oro per la voce aperta;
- la pagina a destra della colonna, con il titolo in IM FELL English, il filetto e «Indietro» in basso a sinistra;
- le modali con la cornice d'ornamento e il velo;
- i token del tema: verde profondo, blu notte per la selezione, oro antico per il titolo e l'azione principale, pergamena
  per il testo, rosso per il pericolo;
- Source Sans 3 per l'interfaccia.

Non ci sono card ripetute, gradienti o animazioni nuove: righe d'elenco separate da un filetto, la selezione come una
superficie più chiara con un segno d'oro.

| Elemento | Componente |
|---|---|
| Voci del menu e della pausa | `column_entry`; ora può essere spenta (alfa ridotta) con il motivo nel suggerimento |
| Elenchi di scenari e salvataggi | `ui::list`, virtualizzato, con `interact`, `focus_ring` e `tooltip` per riga |
| Ricerca e nome del salvataggio | `ui::text_field` (nuovo, § 3) |
| Ordine e filtro | `ui::choice` |
| Scheda dello scenario | `ui::begin_scroll`/`end_scroll`, `paragraph`, `image` |
| Sostituzione, caricamento con una partita in corso, F9 | `ui::confirm` (Annulla è il pulsante predefinito) |
| Errore | modale con un solo pulsante «Chiudi» (non c'è nulla da scegliere) |
| Operazione in corso | modale senza pulsanti, finché l'operazione non finisce |
| Esiti | Toast dell'applicazione (`notify`) e una riga sotto il campo del nome |

## 2. Gerarchia del menu principale

1. Nuova partita
2. Carica partita
3. Continua
4. Scenari
5. Opzioni
6. Enciclopedia
7. Crediti
8. Esci

L'ordine è quello del brief. Enciclopedia e Crediti, già esistenti, sono rimasti prima di «Esci». «Continua» è spenta
senza un salvataggio valido, ma resta raggiungibile con la tastiera e dice perché. La colonna entra in ogni risoluzione
provata, anche 1280×720 al 150%, con le voci alte 30 unità (test `ColumnFitsEveryResolutionAndScale`, invariato).

La pausa ha cinque voci: Riprendi, Salva, Carica, Opzioni, Abbandona.

## 3. Il campo di testo

`ui::text_field` (`src/ui/components.*`), con il supporto nel contesto (`src/ui/context.*`, `src/ui/sdl_input.hpp`):

- **Focus.** Un clic o Tab gli danno il focus; mentre ce l'ha, il gioco avvia l'input di testo del sistema
  (`SDL_StartTextInput`: metodi di input, tastiera a schermo) e lo ferma quando lo perde.
- **Scrittura.** Il testo arriva dall'evento `TextInput` (UTF-8). Backspace cancella un carattere intero, anche di più
  byte; Invio conferma. Il cursore resta alla fine: non si sposta dentro il testo e non c'è selezione.
- **Tasti.** Mentre il campo ha il focus, lettere, Spazio, Backspace, Canc, Invio, frecce, Home e Fine sono del campo e
  non arrivano alle scorciatoie del gioco (`C`, `R`, `P`, Spazio per la pausa…).
- **Limite.** Contato in caratteri; i caratteri di controllo vengono scartati.
- **Aspetto.** Cornice d'oro con il focus, rossa per un valore rifiutato (il motivo è scritto accanto); a campo vuoto e
  senza focus, il segnaposto.

Test: `SaveCatalog.TextFieldTypesDeletesSubmitsAndKeepsTheGamesKeys`.

## 4. Tastiera e accessibilità

- **Navigazione.** Tab e Shift+Tab percorrono gli elementi della pagina; le frecce spostano la voce del menu e la scelta
  dello scenario; Invio e Spazio attivano.
- **Esc.** Chiude ciò che sta in cima. Se il focus da tastiera è visibile, il primo Esc lo nasconde, come prima (regola 6
  del contesto); lo script `s213_keyboard` lo verifica.
- **Elementi spenti.** «Continua», le righe dei file non caricabili, i salvataggi che non si possono sostituire e «Scegli
  la nazione» per uno scenario non disponibile restano nell'ordine di Tab e dicono il motivo nel suggerimento.
- **Scorrimento.** La riga con il focus entra in vista da sola (`ui::list`).
- **Testi.** Vanno a capo o si accorciano con «…», con il testo intero nel suggerimento; nessun testo viene
  rimpicciolito.

Lo script `s213_keyboard` (1600×900) percorre il menu, la pagina Scenari, Carica e «Continua» solo con la tastiera.

## 5. Messaggi

Ogni messaggio dice la causa quando la si conosce: le tabelle di [PHASE_2_13_SAVE_SYSTEM.md](PHASE_2_13_SAVE_SYSTEM.md)
§ 2 e [PHASE_2_13_LOAD_SYSTEM.md](PHASE_2_13_LOAD_SYSTEM.md) § 1. Esempi effettivi del gioco:
- «Salvataggio completato: «Repubblica di Venezia 1444-01-14».»
- «Impossibile caricare la partita — File danneggiato o incompleto: non è un JSON completo, forse la scrittura è stata
  interrotta. La partita in corso non è stata toccata.»
- «Scritto da una versione più recente di AETERNUM: questa versione non lo apre (formato 99, questa versione legge fino
  al 27)»
- «Lo scenario della partita non è disponibile (scenario «scenario_rimosso»)»
- «Nessun file sostituito.»

## 6. Risoluzioni

Le schermate sono state prodotte da `artifacts/phase-2.13/scripts/run213.sh` alle quattro misure del brief:
- 1280×720 al 150%;
- 1366×768 «al 125%»;
- 1920×1080 al 100%;
- 2560×1440 al 150%.

**Riserva sul 125%.** Non è un passo della scala del progetto (…, 115, 120, 130, …): `UiScale::snap` lo porta al 120%. Non
ho aggiunto un passo al design system per una prova. La scala dello schermo di Windows, che moltiplica quella
dell'interfaccia, non si può simulare con una finestra nascosta.

Le schermate, in `artifacts/phase-2.13/screens/`, sono elencate in [PHASE_2_13_REPORT.md](PHASE_2_13_REPORT.md) § 12.
