# Fase 2.14 — Accessibilità

Distingue che cosa è **implementato**, che cosa è **provato** (e come) e che cosa **non è disponibile**.

## 1. Navigazione da tastiera

| Funzione | Stato | Prova |
|---|---|---|
| Tab / Shift+Tab in ogni schermata con componenti | implementato (fase 2.8) ed esteso alla schermata delle nazioni | `s214_keyboard`, `s213_keyboard`, test `UiAccessibility.*` |
| Percorso completo senza mouse: menu → scenario → nazione (ricerca, Invio) → Gioca → pausa (F10) → Salva con un nome → Esc → Carica → domanda → Carica | implementato | `artifacts/phase-2.14/scripts/s214_keyboard.txt`: superato, nessun `ui click` |
| Focus trattenuto nella finestra in cima, anche con due finestre della stessa profondità (una domanda sopra la pagina Carica) | **corretto in questa fase** | lo script vedeva il Tab uscire dalla domanda verso l'elenco dietro il velo; test `Accessibility214.TabStaysInTheWindowOnTopOfAnother`, `…OverThePauseAndAPageWithAList` |
| Il tasto che apre una domanda non la risponde | **corretto in questa fase** | l'Invio su una riga di Carica apriva la domanda e premeva subito «Annulla», quindi caricare con una partita in corso non era possibile da tastiera; test `TheKeyThatOpensAQuestionDoesNotAnswerIt` |
| Ordine del Tab secondo la lettura | corretto nella barra della schermata delle nazioni (era da destra a sinistra) | `s214_views` (schermata `12b`) |
| Pagina Salva: il campo ha il focus all'apertura | implementato | `s214_views`, `s214_keyboard` |
| Campo di testo da tastiera: frecce, Home/Fine, Maiusc+frecce, Ctrl+A/C/X/V, Canc, Backspace, Invio | implementato | test `TextField214.*`, `s214_views` (Ctrl+A e testo nuovo) |
| Frecce nei menu e negli elenchi; Esc che chiude ciò che sta in cima | invariato | `s213_keyboard` |
| Il primo Esc con il focus visibile lo nasconde | invariato (regola 6 del contesto) | `s213_keyboard` |

## 2. Focus visibile

L'anello di focus d'oro da 2 unità (`focus.ring`) ha contrasto ≥ 3:1 su tutte le superfici dove appare (§ 3). Il campo di
testo con il focus ha anche la cornice d'oro e il cursore. Il suggerimento dell'elemento con il focus si apre subito.
Per le righe larghe (voci di colonna, righe d'elenco) si apre accanto e non sotto, così non copre le voci successive
(V07 dell'audit). Lo si vede nelle schermate `12_focus_menu` e `12b_focus_nations`.

## 3. Contrasto

`scripts/ui/contrast_check.js` calcola il rapporto WCAG 2.2 di ogni coppia della tabella `contrast_pairs` del tema e
di quelle introdotte nelle fasi 2.13–2.14 (18 verifiche). Il tema ne ha ora 41: le 32 di prima e 9 aggiunte. Il report completo è `artifacts/phase-2.14/contrast.md`.

- **Tutte le coppie superano il minimo**: 4,5:1 per il testo, 3:1 per gli indicatori grafici.
- La palette non è stata cambiata, perché non ce n'era bisogno.
- Le 9 coppie nuove usate dai componenti sono entrate in `contrast_pairs`, quindi il test del tema le verifica a ogni build.
- **Voce spenta della colonna** (testo al 55%): 5,14:1. WCAG non lo richiede per i componenti inattivi; il motivo dello
  spegnimento resta nel suggerimento, anche con il focus da tastiera.

## 4. Non solo il colore

| Stato | Oltre al colore |
|---|---|
| Provincia occupata | tratteggio (fase 2.4) |
| Provincia selezionata | contorno |
| Guerra | icona delle spade e testo «In guerra con» |
| Azione non disponibile | pulsante spento e motivo scritto nel suggerimento |
| Errore, avviso, successo | icona e titolo del Toast («Avviso», «Notizia»); la causa scritta |
| Salvataggio non caricabile | «non caricabile» scritto e la causa |
| Interruttori della mappa | etichetta del pulsante e stato «selezionato» |
| Nazione non avviabile | «senza territorio: non avviabile» scritto |

## 5. Testo e leggibilità

- **Corpo 16 unità; testo secondario 14; metadati 12.** Il valore più piccolo (`font.xs`) resta per righe di metadati
  (V14, aperto) e la scala dell'interfaccia lo ingrandisce.
- **Testi lunghi.** Vanno a capo (`paragraph`) o scorrono (`begin_scroll`). Le etichette troppo lunghe hanno «…» e il testo
  intero nel suggerimento. Nessun testo viene rimpicciolito per entrare.
- **Scale e misure.** I passi della scala sono 85–120 a passi di 5, poi 130, 140, 150. **125% non esiste**: la prova a
  1366×768 è al 120%, ed è dichiarata così. Misure provate:
  - 1280×720 al 150%;
  - 1366×768 al 120%;
  - 1920×1080 al 100%;
  - 2560×1440 al 150%;
  - 1600×900 al 100% (tastiera e audio).

## 6. Riduci animazioni

Opzioni → Interfaccia → «Riduci animazioni». È la preferenza `interface.animations` detta al contrario; lo script
`menu option 7` delle fasi precedenti funziona ancora. Quando è attiva:
- niente scorrimento del pannello della nazione;
- niente ingresso del menu;
- niente deriva dello sfondo;
- niente entrata dei Toast;
- niente dissolvenza di finestre e pagine;
- niente hover graduale;
- il cursore del campo di testo non lampeggia.

Restano subito visibili, senza movimento, i cambiamenti di stato: colori, cornici, anello di focus, selezione e messaggi.
Lo verificano il test `Animation214.ModalsAndPagesAppearAndReducedMotionIsImmediate` e la schermata `14_reduced_motion_pause`.

## 7. Senza audio

- **Ogni suono accompagna un testo**, mai al suo posto ([PHASE_2_14_AUDIO.md](PHASE_2_14_AUDIO.md) § 3).
- **Senza dispositivo, con `--no-audio`, con «Silenzia tutto»**, i messaggi sono gli stessi: lo script `s214_audio` gira
  identico nei tre casi e il Toast resta scritto.

## 8. Lettori di schermo

**Non supportati, e non dichiarati.** L'interfaccia è disegnata in OpenGL dal gioco. SDL3 (3.2) non offre un'API
d'accessibilità che esponga i suoi elementi a UI Automation o MSAA su Windows, ad AT-SPI su Linux o a NSAccessibility su
macOS. Un lettore di schermo vede solo la finestra.

Un'integrazione richiederebbe un provider per ogni sistema, per esempio con una libreria come AccessKit: è una dipendenza
nuova e un lavoro a sé. **Non è stata fatta né provata.**
