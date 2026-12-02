# Fase 2.14 — Audit visivo

Fatto sulle schermate reali del gioco prima delle correzioni (`artifacts/phase-2.13/screens/`, le prime prove 2.14 in
`artifacts/phase-2.14/screens/`) e rifatto dopo. Le aree guardate sono:
- menu, scenari, nazioni, salvataggio e caricamento;
- HUD e barra superiore;
- pannelli della nazione e della provincia;
- guerra e battaglia, diplomazia, registro e messaggi, Toast, suggerimenti, modali;
- opzioni e pausa;
- minimappa e selettore delle mappe.

Gravità:
- **alta**: impedisce o rende difficile un'azione;
- **media**: un'incoerenza che si nota o un ostacolo per la tastiera;
- **bassa**: una rifinitura.

| Id | Schermata | Problema | Gravità | Impatto | Correzione | Stato |
|---|---|---|---|---|---|---|
| V01 | Selezione della nazione | Disegnata con il vecchio sistema (colori fissi, pulsanti e campo propri), diversa da menu, scenari e caricamento; i suoi pannelli non ricevono il focus da tastiera | alta | due linguaggi visivi nello stesso flusso; la schermata non si usa senza mouse | rifatta sui componenti (`draw_start_ui`): pannelli, schede, campo, `choice`, `list`, pulsanti, suggerimenti; dati, filtri, elenco, scheda, consigliati e flusso invariati | **corretto** |
| V02 | Selezione della nazione | Controlli della mappa nella barra in alto: ordine del Tab da destra a sinistra | media | il focus salta al contrario di come si legge | disegnati da sinistra a destra | **corretto** |
| V03 | Selezione della nazione | Filtro del territorio troncato («Con e senz…») | bassa | il valore si legge solo nel suggerimento | un filtro per riga, a tutta larghezza | **corretto** |
| V04 | Salva | Campo del nome: cursore solo alla fine, niente selezione né appunti | alta | correggere una lettera richiede di cancellare fino a lì | cursore mobile, Home/Fine, selezione con Maiusc, Ctrl+A/C/X/V, Canc, clic nel testo | **corretto** |
| V05 | Salva | All'apertura il campo non ha il focus: da tastiera bisogna arrivarci con Tab | media | un passo in più per l'azione principale della pagina | la finestra dà il focus al campo; si scrive subito | **corretto** |
| V06 | Finestre di conferma | Barra di scorrimento anche quando il testo entra (2.13, riserva) | bassa | sembra che il testo sia più lungo | tolleranza di mezza unità sull'arrotondamento | **corretto** |
| V07 | Menu, pausa | Il suggerimento del focus da tastiera si apre sotto la voce e copre le due successive | media | chi usa la tastiera non vede le voci che sta per raggiungere | per le righe larghe (≥ 240 unità) il suggerimento si apre a destra, se c'è spazio | **corretto** |
| V08 | Carica | La cartella dei salvataggi va a capo su 2–3 righe e sposta l'elenco | bassa | spazio perso a 1280×720 | una riga con «…», la cartella intera nel suggerimento | **corretto** |
| V09 | Pannello della nazione, Diplomazia | Etichette in minuscolo («in guerra con») accanto ad altre con la maiuscola («Alleati») | bassa | incoerenza tipografica | maiuscola iniziale nelle righe | **corretto** |
| V10 | Caricamento | Finestra ferma per 1–2 s senza fasi né uscita | alta | sembra bloccato | fase 1 su un altro thread, con il tempo trascorso e «Annulla»; fase 2 dichiarata | **corretto** |
| V11 | Finestre e pagine | Comparsa istantanea | bassa | il cambio di contesto è brusco | dissolvenza di circa 180 ms (finestre) e 160 ms (pagine del menu), nessuna con «Riduci animazioni» | **corretto** |
| V12 | Pulsanti | Hover istantaneo | bassa | — | colore di hover in circa 100 ms | **corretto** |
| V13 | Opzioni | «Animazioni dell'interfaccia» acceso o spento; nessun «Riduci animazioni» | media | chi soffre il movimento deve rinunciare anche al feedback | «Riduci animazioni»: niente movimento non necessario, cursore fisso, finestre subito; i cambiamenti di stato restano immediati | **corretto** |
| V21 | Selezione della nazione, 1280×720 al 150% | I controlli della mappa si sovrappongono al titolo dello scenario | media | il titolo non si legge | titolo centrato solo se c'è spazio, altrimenti a sinistra e senza l'aiuto, accorciato con «…» se serve | **corretto** (trovato sulle schermate finali) |
| V22 | Selezione della nazione, 1280×720 al 150% | La didascalia del simbolo va a capo più del previsto e copre «Capitale» e «Capo politico» | media | dati coperti | l'intestazione della scheda è alta quanto ciò che contiene; la scheda scorre | **corretto** (trovato sulle schermate finali) |
| V23 | Accessibilità (tutte le finestre) | Una domanda aperta sopra una pagina-finestra: il Tab usciva verso la pagina dietro il velo | alta | da tastiera si perdeva la domanda | focus trattenuto nella finestra aperta per ultima | **corretto** |
| V24 | Accessibilità (tutte le domande) | L'Invio che apre una domanda premeva subito il suo pulsante predefinito («Annulla») | alta | da tastiera non si poteva caricare con una partita in corso | il tasto che apre una finestra non arriva ai suoi pulsanti nello stesso fotogramma | **corretto** |
| V14 | Pannello della nazione, intestazione | La riga dell'origine del simbolo usa il testo più piccolo (12 unità) | bassa | si legge a 100%, più faticosa a lungo | resta: è un metadato, e la scala dell'interfaccia lo ingrandisce; segnalato | aperto |
| V15 | Diplomazia | «Cronologia diplomatica: Nessun fatto · non documentato»: due modi di dire «nulla» | bassa | ridondanza | da riformulare con il resto dei testi vuoti | aperto |
| V16 | Selezione della nazione | La scheda «Scenari» della schermata ripete la pagina Scenari | bassa | due posti per la stessa scelta | resta per non togliere una funzione esistente; «Indietro» porta alla pagina Scenari | aperto |
| V17 | Pannello della provincia | Le ultime righe (mari costieri) richiedono di scorrere a 1920×1080 | bassa | — | lo scorrimento c'è; nessun testo tagliato | accettato |
| V18 | Battaglia | Perdite e morale in rosso | — | — | non dipendono dal colore: c'è l'etichetta e la barra | conforme |
| V19 | Mappa | Occupazioni, selezione, guerra | — | — | tratteggio (occupazione), contorno (selezione), icona e testo nelle righe (guerra): non solo colore | conforme |
| V20 | Toast | Severità | — | — | icona e parola («Avviso», «Notizia») oltre al colore | conforme |

Gli elementi troppo generici o ripetitivi sono per la fase 2.15 e non sono stati toccati qui:
`artifacts/phase-2.14/art_direction_candidates.md`.
