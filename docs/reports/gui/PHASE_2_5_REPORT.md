# Fase 2.5 — Global HUD & Top Bar: rapporto

9 novembre 2026. Piano: [PHASE_2_5_IMPLEMENTATION_PLAN.md](PHASE_2_5_IMPLEMENTATION_PLAN.md). Artefatti:
`artifacts/phase-2.5/` ([README](../../../artifacts/phase-2.5/README.md)).

**Esito: COMPLETATA CON RISERVE.** Le riserve sono nella sezione 19: schermo intero e scala di Windows diversa dal
100 % non verificati visivamente; i pannelli nativi (registro, esercito, guerra, pannello della nazione nativo) non
seguono ancora la scala dell'interfaccia; il confronto dei tempi di fotogramma è dentro la variabilità della macchina.

Legenda usata in ogni tabella: **I** implementata · **T** testata automaticamente · **V** verificata visivamente (ho
guardato l'immagine, non solo generata) · **NV** non verificata · **ND** non disponibile nei dati.

## 1. Architettura iniziale

- Barra superiore, colonna e minimappa erano disegnate a mano in `src/app/hud_ui.cpp` con l'overlay del renderer, in
  pixel del framebuffer e con una scala propria (`hud_.scale` = finestra/1600×900, 0,85–1,35): la preferenza di scala
  del giocatore (85–150 %) non valeva per la HUD.
- Clic e suggerimenti passavano da `hud_hits_` e da superfici native registrate nel router come blocchi (fase 2.4).
- Indicatori veri (`game::strategic_indicators`) ma non cliccabili; quando mancava spazio il ciclo faceva `break`: gli
  ultimi indicatori sparivano senza avviso.
- Colonna di 6 pulsanti tondi nascosta all'osservatore; `layout_hud` toglieva in silenzio i pulsanti su finestre basse;
  una scheda assente (Società e Diplomazia esistono solo se hanno righe) apriva la Panoramica senza dirlo.
- Messaggi: solo gli avvisi, uno alla volta al centro per 5 s, coda di 4; nessuno stato letto/non letto.
- Nessun componente toast; i segnalini degli eserciti coprivano i nomi degli Stati (riserva della 2.4).

## 2. Nuova architettura HUD

| Parte | Dove | Ruolo |
|---|---|---|
| `game::layout_chrome`, `game::fit_items` | `src/game/hud_chrome.{hpp,cpp}` | geometria pura in unità logiche: barra 52, colonna 52, soglie 1600 e 1366 (dai token), «Altro», minimappa |
| `game::MessageInbox` | `src/game/messages.{hpp,cpp}` | messaggi dal registro della campagna (`sim::notices`, sola lettura), chiavi deterministiche, letti/non letti per sessione |
| `ui::ToastQueue`, `ui::draw_toasts` | `src/ui/toast.{hpp,cpp}` | componente riusabile: gravità, coda, deduplica, priorità, limite, chiusura automatica, azione |
| `Context::draw_layer_now` | `src/ui/context.{hpp,cpp}` | disegna subito ciò che un livello ha accodato: la cornice resta sotto i pannelli nativi disegnati dopo |
| `draw_chrome`, `draw_top_bar`, `draw_bar_state`, `draw_navigation`, `draw_minimap_chrome`, `draw_messages`, `draw_toast_area` | `src/app/hud_ui.cpp` | la HUD con i componenti di `src/ui` (livello Hud; menu, messaggi e toast nel livello Overlay) |
| `PlayerView` | `src/app/hud_ui.cpp` | ciò che la barra sa dello Stato governato: schede del suo pannello, sovrano; ricostruito al più ogni 2 s e solo se il registro è cambiato |

Una sola scala (schermo × preferenza), un solo `InputRouter` (ogni elemento è un'area `hud.*`), l'ordine del Tab da
sinistra a destra, i suggerimenti del sistema. `game::layout_hud` resta per i pannelli nativi e prende da
`layout_chrome` le scatole della cornice (`chrome_scale`). `src/sim/` non è stato toccato.

## 3. Top bar

| Funzione | Stato |
|---|---|
| Stemma, nome dello Stato (IM FELL), sovrano (da `court_view`, poi dallo scenario); clic: il pannello dello Stato | I · T (integrazione) · V |
| Osservatore: icona, «Osservatore · Nessuno Stato governato», suggerimento che spiega | I · T · V |
| Data dalla simulazione (`sim::format_it(state.date())`) e stato del tempo su due righe | I · T (`expect-date advanced`) · V |
| Indicatori cliccabili verso la scheda che li spiega, «Altro (N)» per quelli che non entrano | I · T · V |
| Busta dei messaggi con il numero dei non letti («99+» oltre 99) | I · T · V |
| Ingranaggio: menu di pausa (`open_pause`) | I · T (regressioni 2.3) · V |
| Rimosso: marchio «AETERNUM» con la rosa (≈ 260 unità restituite agli indicatori) | I · V |

## 4. Indicatori nazionali

Solo valori della simulazione (`game::strategic_indicators`, invariato):

| Indicatore | Dato | Clic | Stato |
|---|---|---|---|
| Tesoro | `treasury`, saldo previsto del mese | scheda Economia | I · T · V |
| Stabilità | `stability` (millesimi → punti) | scheda Politica | I · T · V |
| Debito | somma dei prestiti, **solo se > 0** | scheda Economia | I · T · V (vista 13 con un prestito vero: `action loan`, lo stesso percorso del pulsante) |
| Province | possedute, `-N` occupate da un nemico | Panoramica | I · T · V |
| Esercito | uomini, `+N` in addestramento | scheda Guerra | I · T · V |
| Guerre | relazioni `war` della campagna (= `war_records`) | scheda Guerra | I · T · V |

Ogni indicatore ha il suggerimento completo (titolo, dettaglio della simulazione, conseguenza del clic). Se il pannello
dello Stato non ha la scheda di destinazione l'indicatore resta visibile, disattivato, e il suggerimento lo dice.
Interessi come voce separata, prestigio, manodopera, morale: **ND**, nessun indicatore inventato.

## 5. Controlli temporali

| Funzione | Stato |
|---|---|
| Più lenta / pausa o riprendi / più veloce, solo i livelli di `SimulationClock` | I · T · V |
| Estremi: il pulsante si spegne con il motivo («È già la velocità più alta») | I · V |
| Velocità corrente nella riga di stato («In pausa · velocità 3 di 5», «nome · 3 di 5») e nel suggerimento (giorni al secondo) | I · V |
| Spazio, PagSu, PagGiù invariati | I · T (`ui key pageup|pagedown`, regressioni 2.3) |

## 6. Colonna laterale

| Funzione | Stato |
|---|---|
| 52 unità, icone Lucide, bordo sinistro sotto la barra | I · T · V |
| Governo, Società, Economia, Guerra ed eserciti, Diplomazia aprono il pannello del proprio Stato su quella scheda (di nuovo: chiude); Registro (J) | I · T (clic veri in `hud_integration.log`) · V |
| Voce attiva: stile pieno e segno d'oro al bordo (non solo colore) | I · V |
| Voce di una scheda che lo Stato non ha: spenta, con il motivo nel suggerimento | I · T (`hud status`) |
| Ripiego silenzioso sulla Panoramica eliminato: una richiesta di scheda assente produce un toast d'avviso | I · NV (nessuno Stato del gioco provato manca di una scheda della colonna) |
| Osservatore: Registro attivo, le altre voci spente con «Sei in modalità osservatore» | I · T · V |
| Finestra troppo bassa: voci da 40 a 32 unità, poi «Altre voci» con quelle che non entrano | I · T (`ShortWindowPutsTheLastEntriesInAMenu`) · NV visivamente (nessuna risoluzione del brief ci arriva) |

Le etichette accanto alle icone non ci sono a nessuna larghezza: 52 unità (token `rail.width`) non bastano per
«Diplomazia» a 12 unità; il nome è nel suggerimento. È una deviazione dal brief, voluta.

## 7. Minimappa

| Funzione | Stato |
|---|---|
| Texture fuori schermo da 640 px, al più ogni 2 s (invariato) | I |
| Superficie verde scura (`surface.primary`) con un filo d'oro; niente cornice ornata | I · V |
| Stemmi, Legenda, Mondo, Comandi come pulsanti a icona con suggerimento; legenda spenta sulla mappa fisica con il motivo | I · T (`minimap N`, `minimap.log`) · V |
| Clic e trascinamento attraverso l'`InputRouter` (`hud.minimap.map`) | I · T (`ui click`, `ui drag`, centro della vista in `hud status`) |
| Corretto in fase: un clic breve (pressione e rilascio tra due fotogrammi) non spostava la vista | I · T |
| Accanto alla colonna; al più un terzo dell'altezza; mai sotto 124 unità (controlli da 28) | I · T · V |

## 8. Toast

| Funzione | Stato |
|---|---|
| Componente in `src/ui`, nessuna dipendenza dal gioco | I · T |
| Gravità info, successo, avviso, errore con icona e parola proprie (non solo colore) | I · T · V |
| Coda, deduplica («×N» e tempo rinnovato), priorità (un errore prende il posto del più lieve, che torna in attesa), massimo 3 (2 sotto 600 unità di altezza), attesa limitata a 16 | I · T |
| Chiusura automatica 4/4/7/9 s, non mentre il mouse è sopra; pulsante di chiusura; clic sul corpo: l'azione | I · T |
| Animazione d'ingresso solo con le animazioni attive | I · T |
| Usato da: avvisi della simulazione (azione: apre i messaggi), `notify()` del gioco con la gravità dalla convenzione dei testi («Fatto», «Non possibile», «non riuscito») | I · V (F5) |
| Chiudere un toast non perde la notizia: è nei messaggi | I · T (`NoticesOfTheInterfaceAreKeptWithTheLog`) |

## 9. Servizio messaggi

| Funzione | Stato |
|---|---|
| Dal registro della campagna (`sim::notices`), senza toccare `GameState`, `journal.cpp` o il salvataggio | I · T |
| Chiave `giorno|tipo|soggetto|fnv1a64(testo)|occorrenza`, uguale per lo stesso registro | I · T |
| Notizie dell'interfaccia (`add_local`, chiave `ui|…`) per la sessione, mai scritte nel registro | I · T |
| Letti/non letti per sessione; azzerati con un'altra partita o con un registro diverso (partita caricata) | I · T |
| Anteprima degli ultimi 12 (M, o clic sulla busta), non letti segnati con punto, grassetto e «nuovo»; clic: letto; «Segna tutti letti»; «Apri il registro» | I · T · V |
| Al più 500 messaggi tenuti; il registro (J) resta la storia completa | I · T |

## 10. Comportamento osservatore

Nessun dato nazionale: niente stemma, nome o indicatori; «Osservatore · Nessuno Stato governato»; colonna con il
Registro attivo e le voci dello Stato spente con il motivo; messaggi e toast disponibili (avvenimenti del mondo).
I · T (`hud status` all'avvio: `identity observer`, `indicators []`) · V (vista 12).

## 11. Responsive design

| Regola | Stato |
|---|---|
| 1280×720, 1600×900, 1920×1080, 2560×1440 a 85, 100, 150 %; 3840×2160 a 100 e 150 % | I · T (`FrameFitsAtEveryResolutionAndScale`, anche 1366×768 e 200 %) · V (sezione 16) |
| Sotto 1600 unità: un solo pannello laterale (registro o pannello della nazione: resta l'ultimo aperto) | I · T (`hud_integration.log`, scala 150 %) · V (vista 4) |
| Sotto 1366: barra compatta, Province ed Esercito in «Altro» | I · T · V |
| Nessun testo sotto 12 unità nella cornice (12 è il minimo: date di stato, badge, parola del toast) | I · V |
| Scala di Windows 125 % e 150 % | NV: richiede di cambiare l'impostazione del sistema |
| Schermo intero visibile | NV, non risolto: nella prova scriptata a finestra visibile (`logs/visible_window.log`, `screens/responsive/visible_*.png`) SDL segnala lo schermo intero ma la finestra resta 1280×720 come nella 2.4; la HUD si dispone correttamente a quella misura (barra compatta, «Altro»), ma lo schermo intero vero non è dimostrato |

## 12. Open source utilizzato e licenze

Solo Lucide (già in uso, ISC): 23 icone in più dalla stessa release `lucide-static` 0.460.0 (impronta SHA-512 del
pacchetto verificata uguale a quella registrata), le 24 precedenti rigenerate identiche; `lucide.json` ora 47 icone.
`THIRD_PARTY.md` e `ASSETS_LICENSES.md` aggiornati (elenco, conteggio, SHA-256 del file). Nessuna nuova dipendenza di
esecuzione.

## 13. File nuovi

`src/game/hud_chrome.{hpp,cpp}`, `src/game/messages.{hpp,cpp}`, `src/ui/toast.{hpp,cpp}`, `tests/test_hud_chrome.cpp`,
`docs/reports/gui/PHASE_2_5_IMPLEMENTATION_PLAN.md`, questo rapporto, `artifacts/phase-2.5/{README.md, screens/…,
logs/…, scripts/…, bench/…}`.

## 14. File modificati

| File | Cosa |
|---|---|
| `src/app/hud_ui.cpp` | barra, colonna, minimappa, messaggi, toast con i componenti; `nation_province`; `PlayerView` |
| `src/app/application.{hpp,cpp}` | ordine del fotogramma (cornice subito, messaggi e toast sopra tutto), un pannello alla volta, `notify` → toast e messaggio, avvisi → toast, `new_game_session`, `draw_state_names`, comando M |
| `src/app/panel_ui.cpp` | `build_card` separato da `prepare_state_card`; scheda assente: toast invece del ripiego silenzioso |
| `src/app/atlas_ui.cpp` | i nomi degli Stati scritti dopo gli eserciti |
| `src/app/editor_mode.cpp` | `hud status|messages|toast`, `ui probe-hud`, `ui try-click`, tasti m/j/pageup/pagedown, tempi della HUD in `bench` |
| `src/app/commands.cpp` | `ui.messages` (M) |
| `src/game/hud.{hpp,cpp}` | `layout_hud(..., chrome_scale)` |
| `src/ui/context.{hpp,cpp}` | `draw_layer_now` |
| `src/ui/icons.cpp` | voci semantiche `hud.*`, `nav.*`, `time.slower`, `minimap.*`, `toast.*` |
| `src/CMakeLists.txt`, `src/ui/CMakeLists.txt`, `tests/CMakeLists.txt` | i nuovi sorgenti |
| `tests/test_ui_components.cpp` | toast, icone della HUD, tasto M nella tabella dei comandi |
| `assets/ui/icons/lucide.json`, `THIRD_PARTY.md`, `ASSETS_LICENSES.md` | icone e licenze |
| `docs/interface.md`, `docs/editor.md`, `ROADMAP.md` | documentazione |

## 15. Test

Nuovi test unitari (12): `HudChrome.FitKeepsEveryItemEitherShownOrInTheOverflow`,
`HudChrome.FrameFitsAtEveryResolutionAndScale`, `HudChrome.ShortWindowPutsTheLastEntriesInAMenu`,
`HudChrome.NativeLayoutTakesTheChromeInPixels`, `HudMessages.KeysAreDeterministicAndReadStateIsKept`,
`HudMessages.AnotherGameStartsOver`, `HudMessages.NoticesOfTheInterfaceAreKeptWithTheLog`,
`HudMessages.OnlyTheNewestAreKept`, `UiToast.QueueLimitsDeduplicatesAndPrefersTheSevere`,
`UiToast.WaitingListIsBoundedAndHoverKeepsAToast`, `UiToast.SeverityReadsWithoutColourAndClicksWork`,
`UiToast.ToastsTakeTheMouseAndTheHudIconsExist`; aggiornato `UiShortcuts.GameCommandTableIsCompleteAndConflictFree` (M).
Due difetti veri trovati dai test e corretti: controlli della minimappa sotto 28 unità a 1366×768 al 200 %; un registro
sostituito con la stessa lunghezza non azzerava i letti.

Integrazione con eventi SDL veri (`artifacts/phase-2.5/logs/`, build CI, finestra nascosta):

| Prova | Esito |
|---|---|
| `hud_integration.log` (1920×1080) e `hud_integration_1280x720_150.log` | 0 errori di script. `ui probe-hud`: 26 elementi, 3 clic sulle superfici vuote, **0 arrivati alla mappa**; Tab: identità → Tesoro → Stabilità → Province…; tempo con i pulsanti e con PagSu/PagGiù, data avanzata; messaggi: 26 non letti → uno letto → tutti letti, M apre, Esc chiude, «Apri il registro» lo apre; colonna: Governo, Economia, Guerra, Diplomazia, Società aprono la loro scheda; indicatori: Tesoro → Economia, Guerre → Guerra (a 150 % dal menu «Altro»); minimappa: trascinamento e clic spostano la vista; un pannello alla volta a 150 % |
| `input_probe.log` (`ui probe-native`, `--debug`) | 0 superfici arrivate alla mappa |
| `minimap.log` | controlli e clic come nella 2.4 |
| `dev_mode_{none,debug,developer}.log` | strumenti di sviluppo solo con `--debug`/`--developer` |
| `regression_{pause,menu,scenes}.log` | 15, 16 e 10 asserzioni della 2.3 superate |

Suite complete (build pulite, una dopo l'altra, non in parallelo): 

| Configurazione | Build pulita (`logs/build_*.txt`) | Suite (`logs/suite_*.txt`) |
|---|---|---|
| CI (avvisi come errori) | riuscita; gli unici avvisi sono nei sorgenti di terze parti (SDL3, googletest) | **1.408 test: 1.407 superati, 1 saltato, 0 falliti**; 473 s reali, 449 s di CPU |
| Release | riuscita, stessi avvisi di terze parti | **1.408 test: 1.407 superati, 1 saltato, 0 falliti**; 479 s reali, 458 s di CPU |

Il saltato è `Grib.ReadsARealEra5FileWhenOneIsGiven` (`AETERNUM_GRIB_SAMPLE` non impostata). Prima della fase: 1.396 (1.395 + 1 saltato); i 12 in più sono quelli nuovi della sezione 15.

## 16. Screenshot

224 immagini del gioco vero (`artifacts/phase-2.5/screens/`), finestra nascosta, eventi veri, build Release finale:
16 viste (le 14 del brief, la 13 in due varianti — debito assente e debito presente dopo un prestito vero — e la 15 in più
su eserciti e nomi) × 14 combinazioni (1280×720, 1600×900, 1920×1080, 2560×1440 a 85, 100, 150 %; 3840×2160 a 100 e
150 %). Tutte le 14 esecuzioni senza errori di script (`logs/shots/`). In più: 3 immagini «prima» (`screens/before/`) e
4 della finestra visibile (`screens/responsive/visible_*`).

| Vista del brief | File |
|---|---|
| 1 mappa mondiale con barra completa | `topbar/*_01_world_full_bar.png` |
| 2 mappa europea con barra completa | `topbar/*_02_europe_full_bar.png` |
| 3 menu Altro aperto | `topbar/*_03_altro_menu.png` (aperto solo dove gli indicatori non entrano) |
| 4 colonna laterale attiva | `sidebar/*_04_column_active.png` |
| 5 minimappa normale | `minimap/*_05_minimap.png` |
| 6 minimappa con pannello laterale aperto | `minimap/*_06_minimap_with_panel.png` |
| 7 menu messaggi aperto | `messages/*_07_messages_open.png` |
| 8 toast informativo | `toast/*_08_toast_info.png` (con il toast vero «Fatto · Partita salvata» di F5) |
| 9 toast di avviso | `toast/*_09_toast_warning.png` |
| 10 toast di errore | `toast/*_10_toast_error.png` |
| 11 barra durante la pausa | `topbar/*_11_paused.png` |
| 12 barra con osservatore | `topbar/*_12_observer.png` |
| 13 barra con debito assente | `topbar/*_13_no_debt_tooltip.png`; presente: `topbar/*_13_debt_present.png` |
| 14 indicatori secondari raggruppati | `topbar/*_14_secondary_grouped.png` («Altro (N)» dove la barra è compatta) |
| (15) eserciti e nomi | `responsive/*_15_armies_and_names.png` |

Controllo a occhio (ho aperto le immagini, non solo generate): ho aperto le immagini a 1280×720 al 150 % (la misura più stretta, 853×480 unità), 1600×900 al 100 %, 1920×1080 al
100 e 150 %, 2560×1440 all'85 % e 3840×2160 al 150 % (fogli di provini), più singole viste a 1280×720 e 1920×1080:
- allineamenti e spaziature: gruppi della barra allineati al centro verticale, separatore dopo l'identità, nessun
  elemento tagliato; il nome dello Stato si accorcia con «…» a 150 % su 1280×720 («Repubblica di Ven…») e intero altrove;
- indicatori: nessuno tagliato; a 853 unità uno in barra e quattro in «Altro (4)», a 1280 unità tre e due;
- leggibilità e contrasto: testo chiaro su `surface.primary`, oro per nome e icone; nessun testo della cornice sotto 12
  unità;
- suggerimenti: completi (indicatori, voci spente con il motivo, tempo con il tasto); in alcune immagini resta visibile
  il suggerimento dell'ultimo pulsante premuto dallo script, perché il puntatore vero è rimasto lì;
- sovrapposizioni: barra, colonna, minimappa, selettore delle mappe e pannello non si coprono; i toast stanno tra la
  minimappa e il pannello; l'anteprima dei messaggi copre la mappa, non la barra;
- icone: tutte Lucide, nitide a ogni scala; la voce attiva si riconosce anche senza colore (segno al bordo);
- eserciti e nomi: «GRANDUCATO DI LITUANIA», «REGNO D'UNGHERIA», «IMPERO OTTOMANO» leggibili sopra le miniature;
- non verificabili sulle immagini: le animazioni (i toast entrano in 0,18 s: verificato dai test, non a occhio) e le
  aree di clic (verificate dai clic veri dell'integrazione).
Alle misure più grandi (2560×1440 all'85 %, 3840×2160) la HUD resta piccola rispetto allo schermo perché la scala dello
schermo, in finestra nascosta, è 1: è il comportamento voluto della scala unica, non un difetto.

## 17. Benchmark

Stessa macchina (Intel UHD 770), 1920×1080, Release, `--no-vsync`, 200 fotogrammi tra due `glFinish`, `scripts/s25_bench.txt`.
«Prima» (`bench/before_release.log`) è la build Release della 2.4 eseguita all'inizio di questa fase, con la vecchia HUD,
da osservatore. «Dopo» sono due esecuzioni della build finale (`after_release_run1.log`, `after_release_run2.log`); le
due bozze `after_release_draft*.log` vengono da build intermedie e mostrano quanto varia la macchina (fino a ±7 ms).

| Scena | Prima: media / p95 ms | Dopo 1 | Dopo 2 | Memoria privata prima → dopo (MB) |
|---|---|---|---|---|
| world_political | 41,90 / 47,87 | 39,31 / 43,38 | 39,34 / 43,37 | 928 → 946 |
| europe_political | 33,32 / 38,90 | 31,66 / 35,87 | 31,48 / 35,82 | 846 → 863 |
| close_political | 36,19 / 44,44 | 30,84 / 35,92 | 30,82 / 35,74 | 888 → 908 |
| europe_economy | 36,48 / 46,09 | 30,43 / 34,13 | 30,58 / 34,45 | 874 → 915 |
| europe_religion | 32,20 / 35,68 | 30,44 / 33,88 | 30,09 / 33,41 | 869 → 920 |
| europe_physical | 22,75 / 25,07 | 21,47 / 24,67 | 21,23 / 24,86 | 911 → 922 |
| europe_panel | 39,62 / 46,19 | 34,82 / 40,19 | 34,81 / 40,89 | 862 → 877 |
| venice_hud (solo dopo) | — | 31,87 / 36,07 | 32,14 / 36,76 | 896 |
| venice_messages (solo dopo) | — | 34,14 / 39,51 | 33,98 / 38,89 | 982–996 |
| venice_toasts (solo dopo) | — | 33,09 / 36,69 | 33,32 / 37,73 | 932–956 |

Parti della HUD (CPU, media / p95): cornice 0,17–0,21 / 0,23–0,30 ms da osservatore, 0,47–0,52 / 0,61–1,04 ms con
Venezia (testo e indicatori in più); anteprima dei messaggi 0,18 / 0,27 ms; toast 0,02 / 0,04 ms con tre toast; la
ricostruzione della vista dello Stato governato costa 1,8–4,6 ms ma avviene al più ogni 2 s e solo se il registro è
cambiato (in pausa mai). Nessuna scena è più lenta di prima; la differenza a favore del «dopo» è dello stesso ordine
della variabilità della macchina e non la attribuisco alla fase. Memoria privata: da +11 a +51 MB nelle stesse scene,
causa probabile gli atlanti dei caratteri delle nuove misure (sezione 19), non verificata. Nelle scene con Venezia la
memoria sale con il registro della campagna dopo mesi di gioco (fino a 996 MB), anche questa causa non misurata a parte.

## 18. Problemi risolti

- Indicatori che sparivano senza avviso → «Altro (N)» con il menu; nessuno si perde (`fit_items`, test).
- Colonna nascosta all'osservatore e pulsanti tolti in silenzio → voci spente con il motivo, menu «Altre voci».
- Ripiego silenzioso sulla Panoramica → toast d'avviso.
- Scala della HUD indipendente dalla preferenza → una sola scala dell'interfaccia.
- Nomi degli Stati coperti dalle miniature → scritti dopo gli eserciti.
- Avvisi persi dopo 5 s → toast e messaggi con letti/non letti; le notizie dell'interfaccia restano nei messaggi.
- Durante la fase: clic breve sulla minimappa senza effetto; controlli della minimappa troppo piccoli a 200 %; registro
  sostituito non riconosciuto; ordine del Tab da destra a sinistra; pulsante «Segna tutti letti» tagliato; titoli
  degli indicatori ripetuti nel menu «Altro».

## 19. Problemi residui

- **Schermo intero visibile**: NV, non risolto: nella prova scriptata a finestra visibile (`logs/visible_window.log`, `screens/responsive/visible_*.png`) SDL segnala lo schermo intero ma la finestra resta 1280×720 come nella 2.4; la HUD si dispone correttamente a quella misura (barra compatta, «Altro»), ma lo schermo intero vero non è dimostrato
- **Scala di Windows 125/150 %** non provata (impostazione di sistema); la scala dello schermo entra già nel calcolo
  (`SDL_GetWindowDisplayScale`), ma senza prova visiva.
- I pannelli **nativi** (registro, esercito, guerra, legende, pannello della nazione senza `--ui-components`, selettore
  delle mappe) usano ancora `hud_.scale`: a 150 % la cornice è più grande di loro e il loro testo (15 pixel) vale
  10 unità logiche, sotto il minimo di 12. Fuori dall'ambito della 2.5 (riscrittura dei pannelli).
- La colonna non ha etichette a nessuna larghezza (vedi sezione 6).
- Le viste 3 e 14 («Altro» aperto, indicatori raggruppati) mostrano «Altro» solo dove gli indicatori non entrano: a
  larghezze logiche ampie l'immagine mostra la barra completa, che è il comportamento voluto.
- Le immagini dei toast di avviso e di errore usano testi del banco di prova: nessuna partita di prova produce un
  errore vero senza guastare qualcosa. Il percorso reale (convenzione dei testi di `notify`) è nel codice ma l'errore
  vero non è stato visto.
- Memoria privata: +11–51 MB nelle stesse scene (sezione 17); la causa probabile sono gli atlanti dei caratteri delle
  nuove misure di testo della cornice (1 MB e oltre per coppia carattere/misura), **non** verificata con una misura
  separata.

## 20. Rinviato alla 2.6 e oltre

Riscrittura dei pannelli nativi (registro, esercito, guerra, legende, selettore delle mappe) sui componenti e sulla
scala unica; pannello della nazione sui componenti come predefinito; etichette della colonna se il token della larghezza
cambierà; prova visiva dello schermo intero e delle scale di Windows; filtri e ricerca nei messaggi; preferenza per
disattivare i toast di certe categorie. Nessuna di queste è stata iniziata.

## Criteri di accettazione

| Criterio | Esito |
|---|---|
| La barra superiore è completamente ridisegnata | sì (sez. 3; viste 1, 2, 11, 12, 13) |
| La data è corretta e sempre aggiornata | sì: dalla simulazione a ogni fotogramma; `expect-date advanced` |
| Pausa e velocità sono controllabili | sì: pulsanti e Spazio, PagSu, PagGiù con eventi veri |
| I sei indicatori nazionali mostrano dati reali | sì: cinque sempre, il Debito quando c'è (prestito vero, vista 13) |
| Gli indicatori hanno tooltip completi | sì (`ui hover`, vista 13) |
| Gli indicatori sono cliccabili verso schermate esistenti | sì: Tesoro → Economia, Guerre → Guerra con clic veri |
| Nessun dato scompare silenziosamente | sì: «Altro (N)», «Altre voci», messaggi per i toast chiusi (test) |
| Il menu Altro funziona | sì dove appare (compatto); clic dal menu verso la scheda nell'integrazione a 150 % |
| La colonna laterale è coerente e funzionante | sì |
| I fallback silenziosi sono stati eliminati | sì nel codice (toast); il caso di una scheda assente non è stato provato con uno Stato reale |
| L'osservatore non vede dati nazionali fittizi | sì (vista 12, `indicators []`) |
| La minimappa è ridisegnata | sì |
| I quattro comandi della minimappa funzionano | sì (`minimap.log`) |
| La minimappa mantiene clic e trascinamento | sì (router; difetto del clic breve corretto) |
| Il servizio minimo di messaggistica funziona | sì |
| Il contatore dei non letti è corretto | sì (test e integrazione: 26 → 25 → 0) |
| I Toast sono riutilizzabili | sì (`src/ui/toast.*`, nessuna dipendenza dal gioco) |
| Non ci sono Toast duplicati | sì (deduplica con «×N», test) |
| Le notifiche non vengono perse chiudendo un Toast | sì (avvisi nel registro e notizie dell'interfaccia nei messaggi, test) |
| Gli eserciti non compromettono più la leggibilità dei nomi degli Stati | sì (vista 15) |
| InputRouter impedisce il click-through | sì (`ui probe-hud` 0, `ui probe-native` 0) |
| La HUD funziona a tutte le risoluzioni previste | sì in finestra (224 immagini); schermo intero non dimostrato |
| La scala dell'interfaccia è rispettata | sì per la cornice; no per i pannelli nativi (riserva) |
| Le prestazioni sono misurate | sì (sez. 17) |
| Le licenze degli asset open source sono documentate | sì |
| I test nuovi sono verdi | sì |
| La suite CI è verde | sì (1.407 + 1 saltato) |
| La suite Release è verde | sì (1.407 + 1 saltato) |
| `src/sim/` è rimasto invariato | sì (nessun file di `src/sim` o `data` più recente dell'inizio della fase) |
| Non sono state introdotte dipendenze non autorizzate | sì (solo icone della stessa release Lucide) |
| Non ci sono commit o push | sì (`main` resta a `68796ca`) |
