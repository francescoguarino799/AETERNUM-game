# Fase 2.14 — Animazioni

Ogni animazione dice che qualcosa è cambiato. Tutte dipendono dal tempo reale (`ui::Context::dt`, `ease`), non dai
fotogrammi, e con «Riduci animazioni» si annullano.

## 1. Che cosa c'è

| Elemento | Prima | Ora | Durata | Con «Riduci animazioni» |
|---|---|---|---|---|
| Hover dei pulsanti (tutti gli stili) | istantaneo | il colore di hover entra ed esce | 100 ms in entrata, 120 ms in uscita | istantaneo |
| Pressione | istantanea | istantanea (deve rispondere subito) | — | — |
| Apertura delle finestre modali (conferme, pagine sopra la pausa, errori, «in corso») | istantanea | il velo sale dal 35% al 100% e il contenuto appare sotto una copertura che svanisce | 180 ms, uscita cubica | subito tutto |
| Pagine del menu (Opzioni, Carica, Scenari…) | istantanee | il contenuto appare sotto una copertura che svanisce | 160 ms | subito |
| Toast | entrata a tempo (fase 2.5) | invariata | — | subito |
| Pannello della nazione | scorre (fase 2.7) | invariato | — | subito |
| Menu principale | ingresso del titolo e delle voci, deriva dello sfondo (fase 2.3) | invariato | 0,6 s; 90 s il ciclo dello sfondo | fermo |
| Cursore del campo di testo | — | lampeggia ogni 0,5 s | — | fisso |
| Cambio di scheda, filtri, sezioni | istantanei | **istantanei, per scelta**: il contenuto cambia subito e la scheda scelta è segnata dal colore e dal filetto; una dissolvenza qui ritarderebbe la lettura senza dire nulla di più | — | — |
| Selezione di nazione e provincia | contorno, evidenziazione | invariati | — | — |

Non ci sono effetti elastici, rimbalzi, zoom, particelle, rotazioni né neon. Nessuna animazione gira di continuo: lo
sfondo del menu è l'unico movimento continuo, e si ferma con «Riduci animazioni».

## 2. Come è fatto

- **`Context::ease(t, seconds)`.** Da 0 a 1 con uscita cubica (veloce, poi rallenta); vale subito 1 con il movimento
  ridotto.
- **`Context::appear(id, rect, surface, seconds)`.** Disegna sopra il contenuto di una superficie che compare una copertura
  del suo stesso colore, che svanisce dal primo fotogramma in cui la superficie si vede. Per sapere quando è comparsa
  basta una mappa con l'istante di comparsa di ogni superficie disegnata: nessun oggetto per elemento, nessun rifacimento
  del contenuto.
- **Finestre modali.** `begin_modal` e `end_modal` fanno lo stesso con il velo e la scatola.
- **Hover.** Un valore da 0 a 1 nello stato del pulsante (`WidgetState::hover`, che già esisteva per ogni id) avanza di
  `dt / 0,1`. Si disegna il colore di riposo e sopra quello di hover con quell'opacità.

**Costo.** Due rettangoli in più per una finestra che si apre, uno per un pulsante in hover. Il modello della nazione
non viene ricostruito e la simulazione non viene toccata. Nessuna allocazione per fotogramma oltre alle chiavi della
mappa delle superfici, una per finestra aperta. Misure in [PHASE_2_14_PERFORMANCE.md](PHASE_2_14_PERFORMANCE.md).

## 3. Prove

- **`Animation214.ModalsAndPagesAppearAndReducedMotionIsImmediate`.** La copertura c'è al primo fotogramma e non dopo
  0,5 s; con il movimento ridotto non c'è mai; la finestra che si apre ha il suo suono, una volta sola.
- **`Animation214.ButtonHoverFadesInAboutATenthOfASecondAndPressesHaveTheirSound`.** Dopo due fotogrammi l'hover non è
  ancora pieno, dopo circa 100 ms sì.
- **Schermate.** `13_modal`, `14_reduced_motion_pause`, `05b_loading` e le altre: sono istantanee di stati fermi, che
  non mostrano il movimento.
