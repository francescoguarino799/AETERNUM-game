# Fase 2.1: inventario delle schermate

Rapporto principale: [PHASE_2_1_GUI_UX_AUDIT.md](PHASE_2_1_GUI_UX_AUDIT.md).

**Sigle delle affermazioni:**

| Sigla | Significato |
|---|---|
| V | verificato nel codice |
| D | derivato |
| DV | da verificare a gioco avviato |
| NI | non implementato |

I percorsi sono relativi a `src/`.

**Criterio dello stato:**

| Stato | Quando |
|---|---|
| **Completa** | ogni controllo visibile fa qualcosa di reale e la funzione della schermata è coperta |
| **Parziale** | funziona, ma ha controlli segnaposto, lacune di funzione o difetti verificati |
| **Prototipo** | esiste come esperimento, non come parte del gioco |
| **Assente** | non esiste; un testo «in sviluppo» non conta come schermata |

**Priorità di redesign:** P1 critica, P2 alta, P3 media, P4 bassa.

## Riepilogo

| Stato | Numero | Schermate |
|---|---:|---|
| Completa | 9 | 2, 3, 7, 8, 9, 13, 21, 24, 30 |
| Parziale | 18 | 1, 4, 5, 6, 10, 11, 12, 14, 15, 17, 18, 19, 20, 22, 23, 26, 27, 29 |
| Prototipo | 1 | 33 |
| Assente | 5 | 16, 25, 28, 31, 32 |
| **Totale** | **33** | più gli strumenti di sviluppo (S1), fuori conteggio |

| # | Schermata | Stato | Priorità | Sottofase |
|---:|---|---|---|---|
| 1 | Menu principale | Parziale | P2 | 2.3 |
| 2 | Nuova partita: scenari | Completa | P3 | 2.13 |
| 3 | Selezione della nazione | Completa | P3 | 2.13 |
| 4 | Caricamento | Parziale | P2 | 2.13 |
| 5 | Salvataggio | Parziale | P2 | 2.3, 2.13 |
| 6 | Schermata di gioco (guscio) | Parziale | P1 | 2.3 |
| 7 | Mappa | Completa | P2 | 2.4 |
| 8 | Mappe tematiche e selettore | Completa | P3 | 2.4 |
| 9 | Minimappa | Completa | P3 | 2.4, 2.5 |
| 10 | Barra superiore | Parziale | P1 | 2.5 |
| 11 | Barra laterale | Parziale | P2 | 2.5, 2.7 |
| 12 | Provincia | Parziale | P1 | 2.6 |
| 13 | Pannello della nazione | Completa come contenitore | P1 | 2.7 |
| 14 | Economia | Parziale | P2 | 2.8 |
| 15 | Commercio | Parziale | P3 | 2.8 |
| 16 | Tecnologia | **Assente** | — | — (motore) |
| 17 | Diplomazia | Parziale | P1 | 2.10 |
| 18 | Politica e governo | Parziale | P2 | 2.10 |
| 19 | Dinastie, corte, successioni | Parziale | P2 | 2.10 |
| 20 | Pannello dell'esercito | Parziale | P1 | 2.9 |
| 21 | Eserciti sulla mappa | Completa | P3 | 2.4, 2.9 |
| 22 | Guerra | Parziale | P2 | 2.11 |
| 23 | Pace e trattati | Parziale | P1 | 2.11 |
| 24 | Battaglie e assedi | Completa, sola lettura | P3 | 2.11 |
| 25 | Eventi | **Assente** | P2 | 2.12 |
| 26 | Notifiche e registro | Parziale | P1 | 2.5, 2.12 |
| 27 | Impostazioni | Parziale | P2 | 2.3, 2.14 |
| 28 | Menu di pausa | **Assente** | P1 | 2.3 |
| 29 | Enciclopedia | Parziale | P4 | 2.13 o successiva |
| 30 | Crediti | Completa | P4 | 2.3 |
| 31 | Multigiocatore | **Assente**, voce segnaposto | P3: togliere o spegnere | 2.3 |
| 32 | Mod | **Assente**, voce segnaposto | P3: togliere o spegnere | 2.3 |
| 33 | Prototipo RmlUi | Prototipo | Decisione 2.2 | 2.2 |
| S1 | Strumenti di sviluppo | Strumenti | P2: isolare | 2.3 |

## Schede

### 1. Menu principale: parziale, P2, 2.3
- **File:** `app/menu_ui.cpp`, `game/main_menu.*`; `open_menu` in `application.cpp:105-113`.
- **Funzioni:** 8 voci (`main_menu.cpp:16-25`).
  - Funzionano: Nuova partita, Carica partita, Opzioni, Enciclopedia, Crediti, Esci con conferma.
  - Multigiocatore e Mod sono testi «in sviluppo» (`menu_ui.cpp:435,443`).
  - Link del progetto da `data/config/links.json`, nascosti con URL vuoti.
- **Dati:** versione, crediti, registro delle fonti, campagna caricata.
- **Input:** frecce, Tab, Invio, Spazio, Esc, Backspace, mouse, rotella, PagSu e PagGiù.
- **Problemi** (V):
  - fa da menu di pausa ma non ha «Riprendi» col mouse, solo Esc o F10 (`:929-933`);
  - non c'è «Salva»;
  - codice morto della vecchia pagina Nuova partita (`:428,511-523,849-852,951-960`);
  - griglia fissa 1920×1080 con scala minima 16/27;
  - sfondo `assets/ui/main_menu/background.jpg` con licenza «da confermare» (`ASSETS_LICENSES.md:13`).
- **Dipendenze:** `sim::list_saves`, registro delle fonti, campagna.

### 2. Nuova partita, scenari: completa, P3, 2.13
- **File:** `app/start_ui.cpp:289-345`, `game/start_screen.*`.
- **Funzioni:** elenco degli scenari (`list_scenarios`) con data, numero di Stati e stato; un clic carica la campagna di anteprima.
- **Dati:** 2 scenari, `world_1444` (circa 300 Stati) e `demo_1444` (13).
- **Problemi** (V):
  - «Descrizione storica: non presente nei dati.» è sempre scritto (`:336`);
  - nessuna impostazione di partita (difficoltà o opzioni) (NI).

### 3. Selezione della nazione: completa, P3, 2.13
- **File:** `app/start_ui.cpp:289-565`, `game/start_screen.*`, `data/rules/start_screen.json`.
- **Funzioni:**
  - ricerca testuale;
  - filtri per regione e per territorio;
  - elenco virtualizzato con stemma;
  - clic sulla mappa;
  - pannello destro con capitale, capo politico, governo, province, religione, cultura e affidabilità dei dati;
  - nazioni «Consigliate»;
  - Nazione casuale, Indietro, Gioca.
- **Input:** testo, Backspace UTF-8, Esc, Invio, H, rotella, trascinamento.
- **Problemi** (V):
  - le schede delle consigliate mostrano solo la sigla (`:530-531`);
  - il pannello destro perde le righe oltre il bordo, senza scorrimento (`:482`);
  - i filtri `type` e `playable_only` esistono ma non sono esposti;
  - nessuna navigazione con le frecce;
  - il suggerimento della provincia non chiama `flush_overlay` (D);
  - testo fisso «nel 1444» (`:594`).

### 4. Caricamento: parziale, P2, 2.13
- **File:** `menu_ui.cpp:453-493` (Carica partita), `start_ui.cpp:400-433` (scheda Salvataggi), `application.cpp:183-223` (`load_game`).
- **Funzioni:** elenco dei salvataggi, file danneggiati segnalati, avviso se lo scenario è cambiato, partita caricata in pausa.
- **Problemi** (V):
  - nel menu la rotella è annullata a ogni fotogramma; scorrono solo le frecce (D, `:465-466`);
  - nella schermata iniziale la lista non scorre (`:419`);
  - nessuna cancellazione o rinomina.

### 5. Salvataggio: parziale, P2, 2.3 e 2.13
- **File:** `application.cpp:716-722` (F5) e `:241-248` (automatico).
- **Funzioni:**
  - F5 salva in `partita-AAAAMMGG-hhmmss.json`;
  - il salvataggio automatico ogni 0, 1, 6 o 12 mesi sovrascrive `autosave.json`.
- **Problemi** (V):
  - nessuna finestra di salvataggio, nome o sovrascrittura guidata;
  - il tooltip dell'ingranaggio promette «Salvataggi» ma il menu sa solo caricare (`hud_ui.cpp:309`).

### 6. Schermata di gioco (guscio): parziale, P1, 2.3
- **File:** `application.{hpp,cpp}` (scene e ciclo), `hud_ui.cpp`, `panel_ui.cpp`, `army_ui.cpp`, `war_ui.cpp`.
- **Funzioni:**
  - mappa a tutto schermo;
  - barra, colonna, minimappa, selettore;
  - pannello della nazione a destra;
  - pannelli di esercito, guerra e registro sovrapposti;
  - avviso centrato;
  - aiuto F1 e debug F3.
- **Problemi** (V):
  - nessuna pila di pannelli o modali;
  - pannelli che non bloccano il clic (registro, esercito, guerra, aiuto, debug, legenda politica);
  - aiuto F1 superato («1-6: mappe», `:996`);
  - strumenti di sviluppo in partita (S1).

### 7. Mappa: completa, P2, 2.4
- **File:** `render/map_renderer.*`, `terrain_style.hpp`, `map/camera.*`, `game/map_query.*`, `political_map.*`, `cartography.*`, `state_labels.*`, `app/atlas_ui.cpp`, `politics_ui.cpp`.
- **Funzioni:**
  - 9 modi, di cui 5 per il giocatore e 4 di sviluppo;
  - selezione e passaggio del mouse;
  - zoom sul cursore;
  - etichette che evitano i pannelli, stemmi, nomi dei sovrani, capitali;
  - occupazioni tratteggiate;
  - fiumi;
  - confini moderni (B).
- **Problemi:**
  - linee di 1 px simulate con passate multiple (V);
  - legenda politica con testo fisso «1º gennaio 1444» e non bloccante (V);
  - resa a 4K e alta densità DV.

### 8. Mappe tematiche e selettore: completa, P3, 2.4
- **File:** `app/thematic_ui.cpp`, `game/thematic.*`, `data/rules/map_modes.json`.
- **Funzioni:** Politica, Economia (5 classi di sviluppo), Religione, Evoluzione (con grafico nel pannello), Fisica; legende; suggerimenti.
- **Problemi** (V): «Commercio: non simulato» (`thematic.cpp:145,239`), falso.

### 9. Minimappa: completa, P3, 2.4 e 2.5
- **File:** `hud_ui.cpp:467-512,600-633`.
- **Funzioni:**
  - mappa vera fuori schermo a 640 px, ridisegnata al massimo ogni 2 s;
  - rettangolo della vista;
  - clic e trascinamento;
  - 4 comandi: Stemmi, Legenda, Vista del mondo, Comandi.
- **Problemi** (V): il pulsante Legenda non ha effetto fuori dal modo politico (`application.cpp:803`).

### 10. Barra superiore: parziale, P1, 2.5
- **File:** `hud_ui.cpp:262-410`, `game/hud.cpp:50-102`.
- **Funzioni:**
  - stemma del proprio Stato, che apre il suo pannello;
  - 6 indicatori con tooltip: Tesoro con il saldo previsto, Stabilità, Debito (solo se c'è), Province (− occupate), Esercito (+ in addestramento), Guerre;
  - «IN PAUSA», data, pausa e velocità;
  - ingranaggio che apre il menu.
- **Problemi** (V):
  - gli indicatori non sono cliccabili;
  - quelli che non ci stanno vengono tolti senza segnale (`:389`);
  - nessun centro messaggi;
  - l'osservatore vede una scritta.

### 11. Barra laterale: parziale, P2, 2.5 e 2.7
- **File:** `hud_ui.cpp:414-458`.
- **Funzioni:** Governo, Società, Economia, Guerra ed eserciti, Diplomazia, Registro.
- **Problemi** (V):
  - una scheda assente fa cadere in silenzio sulla Panoramica (`panel_ui.cpp:82-89`), e il pulsante non risulta attivo;
  - mancano Corte, Politica, Commercio;
  - tooltip della Diplomazia superato (`:431`);
  - nascosta all'osservatore.

### 12. Provincia: parziale, P1, 2.6
- **File:** `game/hud.cpp:119-191` (`add_province_tab`), `state_card.cpp:94-121` (provincia senza Stato).
- **Funzioni:**
  - titolare e controllo separati, capitale, attribuzione e affidabilità;
  - cultura, religione, popolazione se registrate;
  - sviluppo (costiera o interna), occupazione in giorni, eserciti presenti, assedio e guarnigione;
  - nota del dataset;
  - nei modi tematici la sezione «Mappa»;
  - nel modo Evoluzione il grafico con 3 intervalli.
- **Problemi:**
  - non è una schermata propria ma una scheda del pannello della nazione: aprirla chiede un secondo clic (V);
  - le azioni sulla provincia (investire, reclutare) stanno nella scheda Economia, dopo aver scelto la provincia (V);
  - `docs/interface.md:121` dice «Assedio: non simulato», ma il codice lo mostra (V).

### 13. Pannello della nazione: completo come contenitore, P1, 2.7
- **File:** `app/panel_ui.cpp`, `game/state_card.*`, `emblems.*`, `court_view.*`, `ruler_identity.*`, `hud.cpp:183-191` (ordine delle schede).
- **Funzioni:**
  - intestazione con stemma o segnaposto tratteggiato, nome, tipo e governo, carta del territorio fuori schermo;
  - fino a 12 schede: Panoramica, Provincia, Governo, Corte, Politica, Società, Economia, Commercio, Guerra, Diplomazia, Storia, Simbolo;
  - pagina scorrevole;
  - pulsanti azione;
  - righe con suggerimento;
  - stemmi dei rapporti cliccabili;
  - si chiude con ×, Esc o un clic sul mare.
- **Problemi** (V):
  - schede su più righe;
  - azioni come muro di pulsanti in cima, prima dei dati (`panel_ui.cpp:448-469`);
  - i pulsanti spenti spiegano il motivo solo dopo il clic, con un avviso;
  - nessuna scorciatoia per le schede;
  - la Panoramica scrive «il sovrano del 1444» in modo fisso (`state_card.cpp:148`);
  - il pannello è ricostruito a ogni fotogramma (D).

### 14. Economia: parziale, P2, 2.8
- **File:** `game/economy_card.cpp:35-361`.
- **Dati** (A): tesoro, valuta e cambio, saldo previsto, debito e prestiti, voci di entrata e uscita, livello delle imposte, stabilità, sviluppo, costo e rientro dell'investimento sulla provincia scelta, merci della provincia scelta con prezzi e scorte, forze di terra, crisi economiche, mercanti, finanza, contratti.
- **Azioni** (tutte reali): imposte (3 livelli), prestito, rimborso, investimento, reclutamento per tipo, annullamento del reclutamento, comandante, contratto, annullamento del contratto, compagnia, prestito ai mercanti.
- **Problemi** (V):
  - quantità fisse (prestito, compagnia al 10% del tesoro, prestito al 5% e solo alla casa più grande);
  - annullamento per i soli primi 3 reclutamenti (`:350-355`);
  - nessun grafico: della storia di 24 mesi mostra solo il primo e l'ultimo valore (`:63-68`);
  - il reclutamento è qui, non nel militare.

### 15. Commercio: parziale, P3, 2.8
- **File:** `game/trade_policy_card.cpp`.
- **Dati:** dazi, entrate doganali, prime 3 importazioni ed esportazioni, trattati commerciali, concessioni, embarghi.
- **Azioni** (reali): 10 pulsanti di dazio (5 livelli × 2), concessioni (fino a 3, beneficiario scelto dal codice), revoca, trattati e loro fine.
- **Problemi** (V): nessun quadro dei flussi (`trade_flows` mai letto); il livello attuale si vede solo nel testo della riga.

### 16. Tecnologia: assente
- **Verificato:** nessun dato in `src/sim`, `src/world` o `data/rules`; `docs/interface.md:174`. Serve una funzione del motore, fuori dalla fase 2.

### 17. Diplomazia: parziale, P1, 2.10
- **File:** `game/diplomacy_card.cpp:26-135`.
- **Dati:** opinione nei due sensi con le componenti, alleati e limite, tregue, patti, matrimoni, embarghi, proposte in attesa, cronologia (ultimi 10).
- **Azioni** (reali): alleanza e rottura, regalo (importo fisso), patto per durata e rottura, matrimonio, embargo e revoca, denuncia, accetta e rifiuta.
- **Problemi** (V):
  - le proposte dell'IA si vedono solo nel pannello di chi le fa (`:78-85`);
  - nessuna casella dei messaggi;
  - nessuna conferma per rotture e denunce;
  - manca un quadro di tutte le relazioni.

### 18. Politica e governo: parziale, P2, 2.10
- **File:** `game/politics_card.cpp:100-341`, `state_card.cpp:205` (Governo).
- **Dati:** regime ed era, legittimità, accentramento, lealtà dell'esercito, corpi e seggi, società, governo e coalizione, fazioni, famiglie (prime 8), crisi e rischi, storia (ultime 6); persona o famiglia selezionata.
- **Azioni** (reali, `sim::political_action`): concedere o nominare (per le 2 fazioni più ostili), reprimere, accentrare, elezioni, coalizione.
- **Problemi** (V): bersagli scelti dal codice; nessuna conferma; la focalizzazione su una persona può sopravvivere al cambio di Stato (D).

### 19. Dinastie, corte, successioni: parziale, P2, 2.10
- **File:** `game/court_view.cpp`, `ruler_identity.cpp`, `panel_ui.cpp:268-344`, `war_card.cpp:107-129` (Trono).
- **Dati:** legge di successione e linea completa, sovrano (nome, età, religione, cultura, casata, regno, tratti, fonte), erede.
- **Dove sono gli altri dati:** reggenza, unione, contesa e pressione sul trono stanno nella scheda Guerra, non in Corte.
- **Azioni:** nessuna in Corte; l'unica è «incorpora» nella scheda Guerra.
- **Problemi:**
  - informazioni divise fra tre schede (V);
  - nessun albero genealogico (NI);
  - nessun ritratto, per scelta (`docs/rulers.md`);
  - `docs/dynasties.md:175` nega le reggenze, che il codice ha (V).

### 20. Pannello dell'esercito: parziale, P1, 2.9
- **File:** `app/army_ui.cpp:365-620`.
- **Dati:** posizione, composizione per tipo (uomini e morale), mantenimento, comandante, battaglia, ritirata o marcia con arrivo, fatica, costi della campagna, clima, esposizione, anteprima del percorso.
- **Azioni** (reali): percorso col tasto destro e conferma, Dividi (sempre a metà), Unisci (con il primo esercito idoneo), comandante (il primo libero), Ferma, Ritmo, Quartieri, Prepara freddo, Prepara caldo, Provviste, Sciogli (senza conferma; anche col tasto Canc).
- **Problemi** (V):
  - larghezza fissa 500 px;
  - pulsanti su una riga senza a capo (`:500-511`), sbordamento DV;
  - righe tagliate senza puntini;
  - selezione di un solo esercito; da lontano un clic sceglie il più forte del gruppo;
  - `detach_regiment` e `order_return` senza pulsante;
  - reclutamento fuori dal pannello.

### 21. Eserciti sulla mappa: completa, P3, 2.4 e 2.9
- **File:** `app/miniature_ui.cpp`, `game/miniatures.*`, `war_scene.*`, `render/miniature_renderer.*`, `game/army_sprites.*`, `app/army_ui.cpp:52-267`.
- **Funzioni:** miniature 3D con stendardi e stemmi, raggruppamento a distanza, scene di battaglia e assedio, figure 2D di riserva, suggerimenti.
- **Problemi:** l'artiglieria è modellata ma non reclutabile (V).

### 22. Guerra: parziale, P2, 2.11
- **File:** `game/economy_card.cpp:444-491`, `war_card.cpp`.
- **Dati:** guerre in corso (da quando, origine, punteggio, mesi), occupazioni nei due sensi, trono, obiettivi e punteggio negoziale scomposto, stanchezza e risolutezza, assedio della capitale, luogo del sovrano, prigionieri e riscatti, città della provincia scelta (scorte, terra bruciata, ricostruzione).
- **Azioni** (reali): dichiarazione generica e per obiettivo, resta o fuggi, riscatto, terra bruciata (livello 4 con conferma), ricostruzione, incorporazione.
- **Problemi** (V):
  - due pulsanti per dichiarare guerra (`economy_card.cpp:479-486`, `war_card.cpp:57`);
  - nessun quadro delle guerre;
  - nessuna barra del punteggio.

### 23. Pace e trattati: parziale, P1, 2.11
- **File:** `game/war_card.cpp:54-81,145-156,281-337`.
- **Dati:** bozza con ogni clausola e il suo costo, risposta attesa con motivi, controproposta probabile, offerte ricevute.
- **Azioni** (reali): aggiungi, togli e azzera clausole; invia; riscrivi un'offerta; accetta e rifiuta; pace bianca; richieste.
- **Problemi** (V):
  - un'offerta di pace ricevuta non genera avviso né riga nel registro (`peace_offer` fuori da `sim/journal.cpp`);
  - dopo le modifiche della bozza il messaggio «Fatto» ripete una voce estranea;
  - tutte le clausole sono pulsanti, senza raggruppamento.

### 24. Battaglie e assedi: completa in sola lettura, P3, 2.11
- **File:** `app/war_ui.cpp`.
- **Funzioni:**
  - marcatori di assedio (anello di avanzamento) e di battaglia (barra del morale), con dissolvenza di 6 s;
  - pannelli di battaglia (giorno, comandanti, impegnati, perdite, morale) e di assedio (fase, guarnigione, assedianti, rifornimento, data prevista).
- **Problemi** (V): 500 px fissi; testo tagliato; nessuna azione, come ritirata o levare l'assedio.

### 25. Eventi: assente, P2, 2.12
- **Verificato:** gli eventi di corte sono 4 script Lua con effetti automatici (`data/scripts/court.lua`, `sim/court_events.hpp`). Compaiono solo come riga `court_event` nel registro.
- Non c'è nessuna finestra e nessuna scelta (NI).
- Gli eventi programmati (`Simulation::upcoming`) non hanno interfaccia.

### 26. Notifiche e registro: parziale, P1, 2.5 e 2.12
- **File:** `sim/journal.*`, `application.cpp:250-301`.
- **Funzioni:**
  - avviso centrato di 5 s, una riga, fino a 4 in coda;
  - registro J con le ultime 14 righe colorate per avvertimento, proprie, del mondo.
- **Problemi** (V):
  - nessuno scorrimento, filtro o «vai a»;
  - righe troncate;
  - avviso senza a capo;
  - elenchi dei tipi incompleti (offerte di pace, trattati, corone, reggenze, crisi, finanza, politica commerciale).

### 27. Impostazioni: parziale, P2, 2.3 e 2.14
- **File:** `menu_ui.cpp:560-640`.
- **Funzioni** (reali): schermo intero, 3 dimensioni di finestra, vsync, nomi, stemmi, fiumi, salvataggio automatico, animazioni.
- **Volume:** «non disponibile».
- **Problemi** (V):
  - nulla viene salvato su disco;
  - nessuna scala dell'interfaccia, tasti o lingua;
  - le impostazioni si raggiungono solo dal menu principale;
  - frecce invertite nella schermata archiviata (DV).

### 28. Menu di pausa: assente, P1, 2.3
- **Verificato:** F10, l'ingranaggio, oppure Esc quando non c'è altro da chiudere, aprono il menu principale. La simulazione si ferma, ma non ci sono Riprendi, Salva e Abbandona.

### 29. Enciclopedia: parziale, P4
- **File:** `menu_ui.cpp:650-756`.
- **Funzioni:** Stati della campagna con dati e fonti; Fonti dei dati.
- **Problemi** (V):
  - Glossario «in sviluppo»;
  - riga «Verifica» fissa per tutti (`:755`);
  - troncamento dei nomi a byte (`:710`).

### 30. Crediti: completa, P4, 2.3
- **File:** `menu_ui.cpp:758-815`.
- **Funzioni:** tabelle di `THIRD_PARTY.md`, fonti in uso, conteggio delle immagini araldiche, credito dello sfondo; scorrevole.

### 31. Multigiocatore: assente
- Solo il testo «Non disponibile: in sviluppo.» (`menu_ui.cpp:435`). Da togliere o spegnere.

### 32. Mod: assente
- Solo il testo «Nessun sistema di mod: in sviluppo.» (`menu_ui.cpp:443`). Da togliere o spegnere.

### 33. Prototipo RmlUi: prototipo, decisione 2.2
- **File:** `app/rml_prototype.cpp`, `ui_rml/*`, `assets/ui/rml/*`.
- **Funzioni:** barra e pannello alternativi (F7, `--rmlui`) con pausa, velocità e chiudi.
- **Problemi** (V): scritte «non implementato»; nessuna azione delle schede; valutato 7/10 e non adottato.

### S1. Strumenti di sviluppo: isolare, P2, 2.3
- **Verificato:**
  - editor delle province (E);
  - pannello di debug (F3), con Shift+clic che cambia proprietario (`application.cpp:600-606`);
  - galleria delle miniature (F8);
  - modi di mappa 3–6 (Province, Revisione, Diagnostica, Mari);
  - prototipo (F7).
- Sono tutti raggiungibili in una partita normale.
