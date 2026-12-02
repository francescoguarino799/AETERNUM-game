# Fase 2.5 — Global HUD & Top Bar: piano tecnico

Scritto il 9 novembre 2026 dopo l'audit iniziale, prima di modificare il codice. Le misure "prima" sono in
`artifacts/phase-2.5/bench/before_release.log` e le schermate "prima" in `artifacts/phase-2.5/screens/before/`.

## 1. Audit: cosa c'è

| Parte | File | Stato trovato |
|---|---|---|
| Barra superiore | `src/app/hud_ui.cpp` (`draw_strategic_bar`) | disegno nativo in pixel del framebuffer, scala `hud_.scale` (finestra/1600×900, 0,85–1,35), **non** la scala dell'interfaccia del giocatore (85/100/150 %). Marchio "AETERNUM" a sinistra (≈ 260 px). Indicatori di `game::strategic_indicators` (dati veri) **non cliccabili**; quando manca spazio il ciclo fa `break`: **gli ultimi spariscono senza avviso**. Velocità: 1 pulsante pausa + 1 per livello di `SimulationClock`. |
| Colonna sinistra | `draw_rail` | 6 pulsanti tondi (Governo, Società, Economia, Guerra, Diplomazia, Registro); **nascosta all'osservatore**; `layout_hud` **toglie pulsanti in silenzio** quando la finestra è bassa; un tab che lo Stato non ha (Società e Diplomazia esistono solo se hanno righe) apre la Panoramica senza dirlo (`prepare_state_card`: `found = 0`). |
| Minimappa | `draw_minimap`, `refresh_offscreen_maps` | texture 640 px fuori schermo, ridisegnata al più ogni 2 s quando cambia: **resta così**. Cornice "ornata" a doppio filo con losanghe. 4 controlli (Stemmi, Legenda, Mondo, Comandi). Clic e trascinamento già via `native_surface_event` (router). |
| Messaggi | `queue_notices`, `draw_notice`, `notify` | solo gli avvisi (`warning`) compaiono, uno alla volta, 5 s, al centro; coda di 4; nessuno stato letto/non letto; il registro (J) mostra gli ultimi 14. |
| Toast | — | non esiste un componente; `notify()` è una stringa sola. |
| Eserciti/etichette | `draw_map_labels` prima di `draw_armies` | i segnalini degli eserciti coprono i nomi degli Stati (riserva della 2.4). |
| Icone | `assets/ui/icons/lucide.json` | 24 icone Lucide; la HUD usa invece icone disegnate a mano (`draw_hud_icon`). |
| Comandi | `src/app/commands.cpp` | Spazio, PagSu, PagGiù, J, F10, Esc. **M libero.** |

Dati disponibili per gli indicatori (senza toccare `src/sim`): tesoro, saldo previsto, stabilità (millesimi), debito
(`CountryEconomy::debt()`, numero di prestiti), province possedute e occupate, uomini e reclutamenti in corso, guerre
(relazioni "war" della campagna = `war_records`). Non disponibili: interessi del debito come voce separata, morale,
manodopera: **non vengono inventati**.

## 2. Decisioni

1. **Una sola scala.** Barra, colonna, minimappa, messaggi e toast sono disegnati con `ui::Context` in unità logiche
   (scala = schermo × preferenza del giocatore). Così 85/100/150 % valgono anche per la HUD e ogni elemento è un'area
   del router (LayerStack Hud/Overlay, InputRouter, focus con Tab, tooltip del sistema).
2. **Geometria pura e testata** in `src/game/hud_chrome.{hpp,cpp}`: misure logiche (barra 52, colonna 52), soglie
   (< 1600 un pannello laterale alla volta, < 1366 compatto), adattamento degli indicatori (`fit_items`: quelli che non
   entrano vanno in «Altro (N)», mai via), colonna (pulsanti 40→32, poi «Altro»), minimappa (220–300, sotto la colonna;
   se la finestra è bassa si rimpicciolisce prima di coprire la colonna). `game::layout_hud` resta per i pannelli
   nativi e prende da qui le scatole della cornice.
3. **Messaggi**: `game::MessageInbox` (`src/game/messages.{hpp,cpp}`), costruita da `sim::notices` (sola lettura).
   Chiave deterministica `giorno|tipo|soggetto|fnv1a64(testo)|n` (n = occorrenza dello stesso contenuto). Letti/non
   letti per sessione, azzerati al cambio di campagna o quando il registro si accorcia (partita caricata). Anteprima
   degli ultimi 12, badge con il conteggio (oltre 99: «99+»). Tasto M (libero).
4. **Toast**: `ui::ToastQueue` + `ui::draw_toasts` (`src/ui/toast.{hpp,cpp}`): gravità info/successo/avviso/errore con
   icona e parola diverse (non solo colore), coda, deduplica (stesso testo → contatore ×N e scadenza rinnovata),
   priorità (errore > avviso > successo > info), massimo 3 visibili, chiusura automatica (4–8 s secondo la gravità),
   azione al clic, animazione solo se le animazioni sono attive. `notify()` e gli avvisi della simulazione passano da qui.
5. **Navigazione**: le voci della colonna si abilitano dai tab che il pannello dello Stato ha davvero (ricalcolati al più
   ogni 2 s e a ogni clic); una voce assente è disattivata con il motivo; se una richiesta di tab non trova la scheda,
   un toast lo dice (niente ripiego silenzioso). L'osservatore vede Registro e Messaggi attivi e le voci dello Stato
   disattivate con il motivo.
6. **Eserciti ed etichette**: i nomi degli Stati vengono ridisegnati sopra i segnalini (seconda passata delle sole
   etichette di Stato) e i segnalini che cadono su un nome vengono attenuati; nessuna etichetta rimossa.
7. **Icone**: 22 icone Lucide in più dalla stessa release (0.460.0, SHA-512 verificato), le 24 precedenti
   rigenerate identiche; THIRD_PARTY.md e ASSETS_LICENSES.md aggiornati.

## 3. Ordine di lavoro

geometria + test → messaggi + test → toast + test → barra → colonna → minimappa → tasto M e comandi di script →
eserciti/etichette → misure → schermate (14 viste × 4 risoluzioni × 3 scale, più 3840×2160) → build CI e Release,
suite complete → rapporto e README.

## 4. Rischi

- Il pannello nazionale nativo usa ancora `hud_.scale`: a 150 % la cornice nuova è più grande dei pannelli nativi.
  Non viene riscritto in questa fase (è della 2.6); si annota.
- Lo schermo intero visibile resta da verificare (riserva della 2.4): si prova, senza dichiararlo risolto senza prova.
