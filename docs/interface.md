# Interfaccia strategica

La mappa occupa tutta la finestra. Intorno restano solo le parti fisse: barra
in alto, barra a sinistra, minimappa. Il pannello della nazione compare solo
quando si seleziona qualcosa.

Codice:

- `src/game/hud.{hpp,cpp}`: logica pura, coperta da `tests/test_hud.cpp`. Contiene gli indicatori, i rapporti, la scheda
  «Provincia», l'ordine delle schede, la geometria della minimappa, lo
  scorrimento del pannello e la disposizione.
- `src/game/hud_chrome.{hpp,cpp}` e `src/game/messages.{hpp,cpp}` (fase 2.5): la geometria della cornice e i messaggi
  (chiavi deterministiche, letti e non letti per sessione), coperti da `tests/test_hud_chrome.cpp`.
- `src/ui/toast.{hpp,cpp}` (fase 2.5): il componente dei toast, riusabile.
- `src/app/hud_ui.cpp`: barra superiore, colonna, minimappa, messaggi, toast, icone,
  cornici, suggerimenti, mappe disegnate fuori schermo.
- `src/app/panel_ui.cpp`: il modello del pannello della nazione e il percorso dei suoi pulsanti; `src/app/ui_components.cpp`:
  il suo disegno (fase 2.7, l'unico).
- `src/app/style.hpp`: una sola tavolozza: bronzo scuro, oro antico, pergamena,
  inchiostro, vino per ciò che è attivo.
- `src/ui/` (fasi 2.2b e 2.2C): i componenti dell'interfaccia che sostituiranno queste schermate una alla volta:
  contesto con livelli, focus e instradamento dell'input, layout, tema dai token, testo, pulsanti, schede, pannello
  laterale, aree scorrevoli, tooltip, modali, icone, cornici, scorciatoie e scala. Li usano il menu principale, le
  sue pagine e il menu di pausa (fase 2.3) e, dalla fase 2.7, il pannello della nazione (l'unico). Rapporti:
  [PHASE_2_2B_REPORT.md](reports/gui/PHASE_2_2B_REPORT.md), [PHASE_2_2C_REPORT.md](reports/gui/PHASE_2_2C_REPORT.md),
  [PHASE_2_3_REPORT.md](reports/gui/PHASE_2_3_REPORT.md).
- `src/app/commands.cpp` (fase 2.2C): i comandi da tastiera della mappa, con un identificativo per comando; i tasti
  mostrati nei suggerimenti e l'aiuto F1 vengono da qui.
- `src/app/shell.*`, `src/app/preferences.*`, `src/app/menu_ui.cpp` (fase 2.3): scene, pausa, opzioni e preferenze
  ([main-menu.md](main-menu.md)).

## Disposizione (fase 2.5)

Barra, colonna, minimappa, messaggi e toast sono componenti dell'interfaccia (`ui::Context`): una sola scala (schermo
× preferenza del giocatore, 85–150 %), un solo instradamento dell'input, l'ordine del Tab da sinistra a destra, i
suggerimenti del sistema. Misure in unità logiche, da `game::layout_chrome` (`src/game/hud_chrome.{hpp,cpp}`, coperto da
`tests/test_hud_chrome.cpp`).

| Parte | Dove | Contenuto |
|---|---|---|
| Barra superiore | tutta la larghezza, 52 unità | a sinistra lo Stato governato (stemma, nome, sovrano; clic: il suo pannello) o «Osservatore»; gli indicatori (clic: la scheda che li spiega); «Altro (N)» con quelli che non entrano; a destra i messaggi con il numero dei non letti, la data con lo stato del tempo, più lenta / pausa o riprendi / più veloce, il menu |
| Colonna di navigazione | bordo sinistro, 52 unità, sotto la barra | Governo, Società, Economia, Guerra ed eserciti, Diplomazia (il pannello del proprio Stato su quella scheda; di nuovo: chiude), Registro (J). Una voce che lo Stato non ha è spenta e il suggerimento dice perché; all'osservatore resta il Registro |
| Minimappa | in basso a sinistra, accanto alla colonna | superficie verde scura con un filo d'oro; il mondo intero (texture fuori schermo di 640 px, ridisegnata al più ogni 2 s), il riquadro della vista; clic o trascinamento spostano la vista; sotto: stemmi, legenda, vista del mondo, comandi (F1) |
| Messaggi | sotto la busta della barra (M) | gli ultimi 12 avvenimenti del registro, i non letti segnati (punto, data in grassetto, «nuovo»); clic: letto; «Segna tutti letti»; «Apri il registro» |
| Toast | in basso al centro della mappa libera | avvisi della simulazione, conferme e errori; al massimo 3 (2 sotto 600 unità di altezza) |
| Selettore delle mappe | colonna stretta sul bordo destro | politica, economica, religiosa, evoluzione, fisica ([cartography.md](cartography.md)) |
| Pannello della nazione | a destra, tutta l'altezza, circa un terzo della larghezza | nascosto all'avvio; scorre dal bordo destro in 0,18 s |
| Rosa dei venti | in basso a destra | lascia il posto al pannello |

Regole (token `scale.one_side_panel_below` e `scale.icon_rail_below`):

- sotto 1600 unità di larghezza un solo pannello laterale alla volta: il registro e il pannello della nazione non
  stanno aperti insieme, resta l'ultimo aperto;
- sotto 1366 la barra è compatta: Province ed Esercito vanno in «Altro»; gli altri indicatori entrano finché c'è posto
  (`game::fit_items`), il resto va in «Altro (N)»: nessun indicatore sparisce;
- la colonna ha sempre e solo icone (52 unità non bastano per le etichette italiane): il nome è nel suggerimento; se la
  finestra è troppo bassa le voci passano a 32 unità e poi in un menu «Altre voci», mai tolte;
- la minimappa è al più un terzo dell'altezza sotto la barra e non scende sotto 124 unità di larghezza (controlli da 28).

`game::layout_hud` resta per i pannelli nativi (registro, esercito, guerra, legende, pannello della nazione nativo) e
prende da `layout_chrome` le scatole di barra, colonna e minimappa, in pixel.

I nomi della mappa evitano le parti fisse e il pannello. Clic, rotella e passaggio del mouse sulle barre non arrivano
alla mappa (`ui probe-hud`). I nomi degli Stati sono scritti dopo gli eserciti: le miniature non li coprono.

## Province (fase 2.6)

Un clic su una provincia la seleziona e apre il **pannello della provincia**; un clic sul mare o fuori dalle province toglie
la selezione. Il pannello della nazione non si apre più da solo: si apre da «Apri lo Stato» nel pannello, dallo stemma
della barra o dalla colonna; se è già aperto segue lo Stato della provincia cliccata, come prima.

- Modello: `game::province_view` (`src/game/province_view.{hpp,cpp}`, `tests/test_province_view.cpp`): titolare, controllore e
  occupazione; Territorio (autorità locale, popoli, rivendicazioni, attribuzione e affidabilità, superficie), Economia
  (sviluppo, entrate del mese, rifornimento), Situazione militare (eserciti, controllo, occupazione o assedio in corso,
  piazzaforte), Geografia (terreno, altitudine, clima e suolo da `data/geo/build/environment.aeenv`, mari
  costieri), province confinanti dal grafo topologico (`ProvinceRecord::neighbors`). Cultura, religione e popolazione per provincia
  non esistono nello scenario del 1444: il pannello lo dice una volta, non inventa valori.
- Pannello (`src/app/province_ui.cpp`): `ui::side_panel` al bordo sinistro tra la colonna e la minimappa; sotto 1600 unità
  logiche, dove sta un solo pannello laterale alla volta, al bordo destro a tutta altezza. Le confinanti sono righe
  cliccabili (anche con Tab e Invio) che selezionano la provincia e portano la vista su di essa. «Inquadra» porta la vista
  sulla provincia. Esc chiude il pannello (dopo l'esercito e il registro). Registro ed esercito hanno la precedenza sul
  lato sinistro: il pannello si nasconde e torna quando si chiudono; la provincia resta selezionata.
- Mappa: la provincia selezionata ha velo e contorno avorio, d'oro se è del proprio Stato; le confinanti un contorno
  sottile; sotto il cursore un velo leggero; le occupate restano tratteggiate.
- Fase 2.7: sulle mappe tematiche il pannello comincia con «Mappa: …» (le righe del modo di mappa, prima nella scheda
  «Provincia» del pannello della nazione, che non esiste più); sulla mappa evolutiva segue «Evoluzione dello sviluppo»
  con il grafico e i tre intervalli (intera partita, 10 anni, ultimo anno).
- Tooltip della provincia sulla mappa politica e su quella fisica, dal modello: nome, Stato, occupazione, sviluppo,
  eserciti, assedio, terreno.
- Livelli (quinto pulsante della minimappa, «Livelli della mappa»): confini delle province (P), occupazioni (O), stemmi (C),
  fiumi (R), ciascuno un interruttore che dice il suo stato.
- Una sola scala: `hud_.scale` è la scala dell'interfaccia (schermo × preferenza) anche per i pannelli nativi del
  giocatore (pannello della nazione, registro, esercito, guerra, legende, aiuto).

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
esercito e guerre. Un osservatore (nessuno Stato governato) vede «Osservatore · Nessuno Stato governato».
Ogni indicatore apre la scheda che lo spiega: Tesoro e Debito «Economia», Stabilità «Politica», Province la
«Panoramica», Esercito e Guerre «Guerra»; se il pannello dello Stato non ha quella scheda l'indicatore resta visibile
e il suggerimento lo dice.

## Pannello della nazione

Dalla fase 2.7 è disegnato solo con i componenti di `src/ui` (`draw_state_card_ui`, `src/app/ui_components.cpp`): il
pannello nativo di `panel_ui.cpp` e l'opzione `--ui-components` non esistono più. Modello (`prepare_state_card`,
`build_card`) e azioni (`run_card_button`) sono gli stessi di prima.

Si apre con:

- «Apri lo Stato» nel pannello della provincia;
- lo stemma nella barra superiore o una voce della colonna (il proprio Stato, su quella scheda);
- lo stemma di uno Stato nei rapporti del pannello.

Un clic su una provincia **non** lo apre (fase 2.6): apre il pannello della provincia. Se il pannello della nazione è già
aperto segue lo Stato della provincia cliccata (lo stesso Stato: resta sulla scheda in cui era; un altro: Panoramica);
una provincia senza Stato non lo apre. Un altro Stato aggiorna lo stesso pannello: non se ne apre un secondo.

Si chiude con il pulsante ×, con Esc (nell'ordine: aiuto F1 se aperto, percorso proposto, battaglia o assedio, esercito scelto, registro, pannello della
provincia se il pannello della nazione è chiuso, pannello, poi il menu di pausa) o con un clic sul mare. Sotto 1600 unità
logiche sta un solo pannello laterale alla volta (resta l'ultimo aperto).

### Struttura

- **Intestazione** (`ui::side_panel`): stemma dal registro araldico, nome, tipo e forma di governo, fascia del colore
  politico; sotto, la carta del suo territorio disegnata dalla mappa fuori schermo (una volta per Stato e modo di
  mappa) e la didascalia dello stemma («Bandiera dello Stato · periodo incerto…»). Larghezza trascinabile, riducibile.
- **Schede** (`game::order_tabs`, `ui::tab_bar`): Panoramica, Governo, Corte, Politica, Società, Economia, Commercio,
  Guerra, Diplomazia, Storia, Simbolo, solo se hanno dati; quelle che non entrano vanno in «Altre». Frecce sinistra e
  destra fra le schede con il focus. **Nessuna scheda «Provincia»** (fase 2.7): la provincia ha il suo pannello.
- **Panoramica**:
  - **Sovrano o capo politico** dalla corte della simulazione (`game::court_view`): titolo, nome completo, età,
    religione, cultura, regno, casata, tratti, fonte; l'**erede** con il suo posto nella linea di successione; uno
    Stato senza sovrano mostra che cosa lo governa; senza partita, il record dello scenario ([rulers.md](rulers.md)).
  - **Dati principali** in due colonne con icone Lucide: capitale, province, territorio, forma di governo, religione,
    cultura; con una campagna tesoro (con il saldo), esercito e guerre.
  - **Descrizione del dataset** in un riquadro.
  - **Rapporti** come stemmi cliccabili (anche con Tab e Invio) in «Alleanze e legami» e «Guerre e rivalità»: aprono lo
    Stato; senza dati «Nessuno registrato nello scenario».
- **Altre schede**: prima le **azioni** (pulsanti; uno spento dice il motivo nel suggerimento), poi le sezioni con i
  grafici e le righe (etichetta, valore, nota; suggerimento sulle righe che spiegano; nella scheda Politica un clic su una
  persona o una famiglia mostra i dettagli). Le azioni **irreversibili** (dichiarazioni di guerra, fuga della corte,
  devastazioni) sono in rosso e chiedono **conferma** in una finestra modale (`ui::confirm`): Esc e «Annulla» annullano.
- **Pagina scorrevole** (`ui::begin_scroll`): rotella, barra trascinabile, tastiera; intestazione e schede restano ferme.

Inventario (`card inventory TAG`): per Venezia il 1° gennaio 1444 11 schede, 127 righe, 35 azioni, 13 spente con il
motivo; per Ungheria e Francia 22 e 23 azioni.

## Colonna sinistra, legende, aiuto e F3 sui componenti (fase 2.8)

Gli ultimi pannelli nativi del gioco sono disegnati con i componenti di `src/ui` (`src/app/left_panels.cpp`); le loro
azioni passano dalle stesse funzioni di prima.

- **Colonna sinistra**, sotto la barra e sopra la minimappa, accanto alla colonna di navigazione: registro, esercito,
  battaglia o assedio, uno sotto l'altro. Se non entrano, ognuno ha la sua parte e scorre.
- **Registro** (J): legge la casella dei messaggi della 2.5 (`game::MessageInbox`, fino a 500 messaggi; non c'è una
  seconda casella), con letto e non letto: un clic o Invio su una riga la segna letta, e il segno dorato e «nuovo»
  spariscono.
  - Filtri: Tutti, Non letti, Avvisi, Il tuo Stato, Mondo. Ognuno conta i suoi messaggi; uno vuoto è spento. Quelli che
    non entrano vanno in «Altri».
  - Ogni riga dice la data, la categoria (dal tipo dell'evento del log: Guerra, Esercito, Economia, Diplomazia,
    Politica, Corte, altrimenti «Altro»), «avviso» e «nuovo» in parole.
  - Il testo è intero, a capo; nessun «...».
  - Un messaggio su un altro Stato ha il collegamento «Apri …» al suo pannello.
  - ✓ segna tutto letto. × o Esc chiudono.
- **Esercito**: le stesse righe e gli stessi pulsanti di prima, con le stesse verifiche.
  - Un clic chiama `run_army_action`. Uno spento non fa nulla e dice il motivo nel suggerimento, anche col focus.
  - «Sciogli» è in rosso. Le righe lunghe (costi del mese, condizioni) vanno a capo invece di essere tagliate.
- **Battaglia o assedio**: la battaglia o l'assedio scelto sulla mappa, o quello dell'esercito scelto, come prima. Sotto,
  **Le tue guerre** (`game::war_fronts`), per ogni nemico:
  - chi l'ha dichiarata e quando, l'obiettivo e quanto è raggiunto;
  - il punteggio negoziale del gioco (lo stesso della scheda Guerra);
  - battaglie vinte e perdite;
  - province occupate da una parte e dall'altra, assedi in corso;
  - il collegamento alla scheda Guerra di quello Stato.

  Una guerra dello scenario senza registro lo dice.
- **Legende** politica e tematica: stessi dati e stesse funzioni di colore della mappa, campioni disegnati come sulla
  mappa (rombo della capitale, tratteggio dell'occupazione, mercati e collegamenti su fondo di pergamena). Stanno sopra
  la minimappa, o accanto alla colonna sinistra quando è aperta; scorrono se sono alte. × le nasconde, e il pulsante
  «Legenda» della minimappa le riporta.
- **Aiuto F1**: costruito dalla tabella dei comandi (`app::help_groups`) e diviso in gruppi: Visuale (con il mouse),
  Tempo, Partita, Pannelli, Mappe e livelli, Eserciti, e Sviluppo solo con `--debug`. I tasti sono in riquadri. Si
  chiude con F1, con × o con Esc, che ora lo chiude per primo. L'aiuto dell'editor resta il suo.
- **F3** (solo `--debug`): un fatto per riga, a capo agli spazi e poi dopo `/ _ - . : |` negli identificativi
  (`ui::wrap_lines`), mai tagliato né rimpicciolito. Scorre se le righe non entrano. Accanto alla colonna sinistra se è
  aperta. Le segnalazioni della diagnostica sono intere.
- **Selettore delle mappe**: migrato nella fase 2.9 (sezione «Selettore delle mappe»).

### Tastiera e azioni spente

Un'azione spenta (pulsante, scheda, interruttore) resta **nell'ordine di Tab**:
- ha l'anello del focus;
- il suo suggerimento compare subito accanto, con il motivo («Non possibile: …»), senza il mouse;
- Invio e Spazio non fanno nulla, e un clic non prende il focus.

Tra mouse e tastiera vince l'ultimo usato: dopo un Tab si vede il suggerimento dell'elemento col focus, anche se il
cursore resta fermo su un altro.

Nelle pagine che scorrono, le azioni fuori vista sono comunque nell'ordine di Tab: lo scorrimento le porta in vista.

### Misure del frame (GPU)

`render::GpuTimer` misura il frame con query OpenGL asincrone: `GL_TIME_ELAPSED` sull'intero frame e `GL_TIMESTAMP` fra
le parti (mappe fuori schermo, mappa, etichette ed eserciti, interfaccia). Le query sono in un anello di 4 frame:
- i risultati si leggono solo quando `GL_QUERY_RESULT_AVAILABLE` lo dice, senza `glFinish` e senza attese;
- un frame non ancora pronto quando il suo posto torna è scartato e contato;
- senza le funzioni dei timer, o con `--no-gpu-timer`, non si emette nulla e si misura solo la CPU.

È acceso con `--debug`, spento altrimenti; `bench` lo accende per le sue misure. Le query si liberano prima del contesto
OpenGL.

## Selettore delle mappe (fase 2.9)

Colonna contro il bordo destro (accanto al pannello della nazione o della provincia quando sono lì), fra la barra e la
bussola, sui componenti (`draw_map_lens` in `src/app/thematic_ui.cpp`, geometria `game::map_lens_layout`):

| Pulsante | Icona | Tasto | Modalità |
|---|---|---|---|
| Politica | `flag` (Lucide) | 2 | Stati, confini, capitali, occupazioni |
| Economia | `coins` (Lucide) | 7 | sviluppo, mercati regionali e collegamenti commerciali |
| Religione | `aeternum-sanctuary` (originale, `assets/ui/icons/aeternum.json`) | 8 | religione della corte del titolare |
| Evoluzione | `history` (Lucide) | 9 | ciò che è cambiato dall'inizio della partita |
| Fisica | `mountain` (Lucide) | 1 | rilievo, suolo e mari |

- Ogni pulsante esegue il comando del suo tasto (`run_command`): mouse, tastiera e tasti danno la stessa modalità, la
  stessa legenda, gli stessi colori.
- **La modalità attiva** si riconosce in tre modi: pulsante pieno, barra dorata verso la mappa, nome in oro e grassetto.
  Il suggerimento aggiunge «(attiva)», la descrizione e il tasto.
- **Tastiera**: Tab raggiunge ogni pulsante, Invio sceglie, le frecce su e giù passano alla modalità vicina e la scelgono.
  Il suggerimento compare accanto senza il mouse.
- **Misure**: icona e nome quando lo spazio basta, cioè da 1280×720 al 125 %. Sotto, solo icone di 44 unità, con il nome
  nel suggerimento.
- Le modalità di sviluppo (tasti 3–6) restano solo con `--debug` e fuori dal selettore, come prima.

Il santuario a cupola è un'icona del progetto: Lucide ha solo «church», una chiesa cristiana, sbagliata per la mappa
religiosa di un mondo di molte fedi. Il file delle icone del progetto si aggiunge a quello di Lucide (`Icons::add`), che
rifiuta un nome già presente.

## Pannello della nazione: modello riusato (fase 2.9)

Il modello del pannello (la scheda e le sue schede, letti dalla simulazione) costava 2,1–2,3 ms per fotogramma. Ora si
ricostruisce solo quando cambia la partita: sessione, giorni simulati, righe del log, Stato governato, provincia e
titolare scelti, persona in evidenza, o un'azione dell'interfaccia (`card_revision_`). In ogni caso si ricostruisce almeno
ogni 250 ms. L'impaginazione resta per fotogramma, quindi scheda, scala e misure della finestra non servono alla chiave.
`card check` confronta nel gioco il modello mostrato con uno costruito da zero.

## Nomi dei luoghi, testi a capo, scheda Guerra (fase 2.10)

- **Nomi delle province nei messaggi.** Il log della simulazione scrive gli id delle province (`srb_podunavski`).
  `game::PlaceNames` (`src/game/place_names.*`, costruito da `world::WorldMap::provinces`) li sostituisce con il nome
  (`world::ProvinceRecord::name`) solo dove il giocatore legge: toast, avviso sulla mappa, anteprima dei messaggi e suo
  tooltip, righe del registro, pannello della nazione (etichette, valori, note, tooltip, titoli di sezione, azioni). Si
  sostituiscono solo **parole intere** fatte di `[a-z0-9_]` che sono un id del mondo: una parola più lunga, con
  maiuscole o lettere accentate resta com'è; un id sconosciuto resta id. Il log, la casella dei messaggi e i salvataggi
  non cambiano. Dopo una reimportazione nell'editor la tabella si ricostruisce.
- **Colonna sinistra.** Titolo e sottotitolo di registro, esercito e guerra vanno a capo invece di troncarsi; anche le
  intestazioni dei lati di una battaglia o di un assedio («Confederazione elvetica (otto cantoni) · assedia») vanno a
  capo accanto all'emblema. L'assedio non ha più il sottotitolo «fase · avanzamento N%»: fase e avanzamento sono le
  righe sotto, con la barra.
- **Scheda Guerra.** I pulsanti con etichette lunghe accorciate con «…» costavano 1,8 ms per fotogramma:
  `FontAtlas::ellipsize` misurava tutto il testo per ogni lettera tolta. Ora misura una volta le larghezze dei prefissi
  e sceglie il più lungo che entra con i puntini (stesso risultato, provato su oltre 800 casi). Nessuna cache nuova.

## Lettere vietnamite e modello del pannello a parti (fase 2.11)

- **Caratteri.** L'atlante dei caratteri comprende Latin Extended-B, i segni combinanti e Latin Extended Additional: i
  nomi vietnamiti del dataset («Đại Việt») si leggono interi. Source Sans 3 li ha tutti; IM FELL (titoli, nomi della
  mappa) prende le lettere che non ha da Source Sans 3, all'altezza della sua x e delle sue maiuscole e, nel maiuscoletto,
  come maiuscolette. Una lettera seguita da un segno combinante è disegnata come la lettera precomposta.
  [PHASE_2_11_FONT_COVERAGE.md](reports/gui/PHASE_2_11_FONT_COVERAGE.md).
- **Pannello della nazione.** Il modello è diviso in parti (base con intestazione, fatti, simbolo e diplomazia; economia;
  guerra; commercio; corte; politica). Quando la partita cambia, o ogni 250 ms, si ricostruiscono subito la base e la
  parte della scheda aperta; le altre schede, di cui si vede solo il titolo, si ricostruiscono una per fotogramma al più
  ogni 2 s, e subito quando vengono aperte. Un nuovo Stato, sessione, giocatore o persona in evidenza ricostruisce tutto.
  I controlli dei contratti di fornitura della scheda Economia usano le rotte commerciali già calcolate, ricostruite solo
  quando cambiano mercati o collegamenti. La barra superiore non costruisce più il modello intero per i titoli delle
  schede. Script: `card cache on|whole|off|status` (`whole`: il modello intero come nella 2.10, per le misure),
  `card check` (scheda aperta subito, poi il modello intero contro una costruzione completa), `bench` con la riga
  `panel tail` (p50, p95, p99, massimo; ricostruzioni al secondo).
  [PHASE_2_11_PERFORMANCE.md](reports/gui/PHASE_2_11_PERFORMANCE.md).
- **Insegna provvisoria (fase 2.12.1).** Ogni punto che mostra il simbolo di uno Stato (barra, nuovo gioco, pannelli
  della nazione e della provincia, enciclopedia, colonna delle guerre, relazioni, stendardi degli eserciti) lo prende da
  `Application::state_mark`. Se lo Stato non ha un simbolo documentato, o il file non si carica, riceve l'insegna
  provvisoria: il colore della mappa in una cornice tratteggiata (`game::provisional_mark`, [heraldry.md](heraldry.md)).
  Nessun punto resta vuoto; lo script `heraldry inventory` fallisce se una nazione non mostra nulla.
- **Titoli della barra (fase 2.12).** A pannello chiuso, la barra e la colonna devono sapere solo quali schede ha il
  pannello dello Stato governato. Per questo costruiscono la base (un decimo di millisecondo) e chiedono a ogni altra
  parte se aggiungerebbe la sua scheda, senza costruirla. La risposta viene da `game::has_*_tab`, cioè la stessa
  condizione che il costruttore della scheda usa per sé. Prima la barra costruiva quelle parti una per fotogramma solo
  per i titoli; la Guerra di un grande Stato in guerra costa 4–5 ms. `card check` confronta anche questi titoli con il
  modello intero. [PHASE_2_12_PERFORMANCE.md](reports/gui/PHASE_2_12_PERFORMANCE.md).

## Menu di pausa (fase 2.3)

Si apre con Esc (quando sulla mappa non c'è più nulla da chiudere), con F10 e con l'ingranaggio della barra superiore.
È una finestra modale a sinistra; la mappa resta visibile, velata, e non riceve clic, rotella né tasti. Il calendario
non avanza finché la pausa (o qualcosa sopra di essa) è aperta: la scena «partita» con la pila vuota è l'unica in cui
la simulazione corre (`Shell::simulation_runs`, `tests/test_shell.cpp`; provato nel gioco con `tick` e `expect-date`).

| Voce | Che cosa fa |
|---|---|
| Riprendi | chiude la pausa; il tempo riparte da dove si era fermato, con la stessa velocità e lo stesso stato dell'orologio (pausa o no). Anche Esc. |
| Salva | il salvataggio rapido di F5 (stesso nome con data e ora, stessa cartella, stesso formato); l'esito, riuscito o no con il motivo, compare sotto le voci, in verde o in rosso e in parole. |
| Opzioni | la pagina delle opzioni sopra la pausa; «Indietro» o Esc tornano alla pausa. |
| Abbandona | chiede conferma («Vuoi davvero abbandonare questa partita e tornare al menu principale? Gli eventuali progressi non salvati andranno persi.»); solo dopo «Abbandona» si torna al menu principale. Nessun salvataggio viene toccato. |

Frecce su e giù spostano il focus fra le voci, Invio le attiva, Tab percorre gli elementi.

## Modalità sviluppatore (fase 2.3)

Gli strumenti che non fanno parte del gioco rispondono solo con `--debug` (`--developer` resta come alias per gli
script della 2.2b; `--debug` apre anche il pannello F3 all'avvio, come prima):

| Tasto | Strumento |
|---|---|
| E | editor dei confini sulla provincia selezionata ([editor.md](editor.md)) |
| F3 | pannello dei dati e delle fonti della selezione |
| F8 | galleria delle miniature |
| F7 | prototipo RmlUi, spento all'avvio ([rmlui-evaluation.md](rmlui-evaluation.md)) |
| 3–6 | mappe di sviluppo: province, revisione dei confini, diagnostica, mari |

Sono nell'ambito `Developer` della tabella dei comandi (`src/app/commands.cpp`): senza la modalità il tasto non
corrisponde a nessun comando e l'aiuto F1 non li elenca. Il codice degli strumenti non cambia.

## Opzioni e preferenze (fase 2.3)

Le opzioni (dal menu principale o dalla pausa) si applicano subito e si salvano in `preferences.json` nella cartella
delle preferenze di SDL (`SDL_GetPrefPath("AETERNUM", "AETERNUM")`, su Windows `%APPDATA%\AETERNUM\AETERNUM\`):
modalità finestra o schermo intero, dimensione della finestra (1280×720, 1366×768, 1600×900, 1920×1080, 2560×1440),
sincronizzazione verticale, scala dell'interfaccia (85–150%, i passi dei token, `ui::UiScale`), nomi degli Stati, stemmi,
fiumi, animazioni, salvataggio automatico. Nessuna richiede di riavviare il gioco, e la pagina lo dice. Non c'è il volume:
il gioco non ha audio. I tasti C e R cambiano stemmi e fiumi solo per la sessione. Le regole del file (valori predefiniti,
file danneggiato, valori non validi, versione dello schema, scrittura atomica) sono in [main-menu.md](main-menu.md).

## Mappa e interazione (fase 2.4)

Rapporto: [PHASE_2_4_REPORT.md](reports/gui/PHASE_2_4_REPORT.md).

- **Linee.** Confini fra Stati, confine dello Stato selezionato, contorni di selezione e di hover, confini moderni
  (tasto B) sono linee larghe con antialiasing, della stessa larghezza in ogni direzione e a ogni densità dello
  schermo. I confini fra Stati hanno quattro livelli di dettaglio (`map/line_lod.hpp`): a ogni zoom si disegna il
  livello il cui errore sullo schermo resta sotto un pixel. Province e coste sono linee sottili (multicampionate).
- **Selezione e hover.** La provincia sotto il cursore ha un velo leggero e un contorno chiaro sottile; quella
  selezionata un velo più chiaro e un contorno chiaro largo; lo Stato selezionato il confine oro.
- **Occupazioni.** Righe diagonali del colore di chi controlla la provincia, con i bordi sfumati, ogni 9 pixel logici;
  fra le righe resta il colore del titolare.
- **Tooltip della mappa.** Provincia (Stato, occupazione, capitale, assedio, eserciti), esercito, sovrano: il
  componente tooltip di `src/ui`, nello stile e alla scala di tutti gli altri, sempre dentro la finestra.
- **Nomi sulla mappa.** Evitano ogni superficie dell'interfaccia del fotogramma precedente (barre, pannelli, legende,
  registro, aiuto). I nomi degli Stati non sono più scartati dagli eserciti, che possono coprirli in parte.
- **Clic e rotella.** Ogni superficie dell'interfaccia, anche quelle native (barre, legende, registro, pannelli
  dell'esercito e della guerra, aiuto, F3, pannello della nazione), è un'area dello stesso `InputRouter` dei
  componenti. Ciò che arriva su di essa va ai suoi gestori e mai alla mappa. La rosa dei venti è solo decorativa e
  lascia passare i clic, di proposito.
- **Mappa economica.** Mercati regionali (cerchi) e collegamenti commerciali della simulazione: più spessi dove si è
  trasportato di più l'ultimo mese, rossi se chiusi da una guerra o da un blocco. Il tooltip di una provincia dice il
  suo mercato e i suoi collegamenti.
- **Legenda politica.** La data della partita (o dell'inizio dello scenario) e lo stato di revisione delle entità,
  letto dai dati.

## Minimappa

I quattro pulsanti sotto la minimappa sono: stemmi, legenda, vista del mondo, comandi. Il pulsante della legenda
(fase 2.4) agisce su ogni modo di mappa: apre o chiude la legenda politica (chiusa all'avvio) o quella delle mappe
tematiche e di sviluppo (aperta all'avvio). Sulla mappa fisica non fa nulla, e il suggerimento spiega che i suoi colori
sono quelli del terreno.

Ha la geografia vera: la mappa del gioco disegnata fuori schermo a 640 pixel
di larghezza con i colori del modo attuale (`refresh_offscreen_maps`). Viene
ridisegnata solo quando cambiano colori o titolari (`apply_mode`), al massimo
ogni 2 secondi. Il rettangolo della vista viene da `camera.left/right/top/
bottom` a ogni fotogramma. Un clic sposta la vista lì; tenendo premuto la si
trascina. Dalla fase 2.5 il clic e il trascinamento passano dall'`InputRouter` (elemento `hud.minimap.map`), non più
dal gestore nativo; anche un clic breve (pressione e rilascio tra due fotogrammi) sposta la vista.

## Icone

Dalla fase 2.5 barra, colonna, minimappa, messaggi e toast usano le icone Lucide del registro semantico
(`src/ui/icons.cpp`: `hud.*`, `nav.*`, `time.*`, `minimap.*`, `toast.*`), da `assets/ui/icons/lucide.json` (47 icone della
release 0.460.0, licenza ISC: THIRD_PARTY.md, ASSETS_LICENSES.md). Le icone disegnate nel codice (`draw_hud_icon`:
triangoli, linee e dischi) restano solo per il selettore delle mappe e i pannelli nativi.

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

Fase 2.5: `hud status` (ciò che la cornice mostra: indicatori in barra e in «Altro», voci della colonna con il
motivo se spente, messaggi, toast, pannello, vista), `hud messages`, `hud toast SEVERITÀ TESTO` e `hud toast clear` (i
toast del banco di prova, per le immagini del componente), `ui probe-hud` (rotella su ogni elemento della cornice e clic
sulle superfici vuote: nessuno arriva alla mappa), `ui try-click ID` (un elemento che esiste solo ad alcune misure), `ui
key m|j|pageup|pagedown`; `bench` stampa anche i tempi della cornice, dei messaggi e dei toast.

Fase 2.8: `ui panels`, `ui focus [ID]`, `ui tab-to ID`, `ui wheel-on ID N`, `war list|battle|siege|first|none`, `army select own`, `gpu on|off|status`, `bench skip …`; `bench` stampa anche la colonna sinistra e la GPU ([editor.md](editor.md)).

Sessione completa con le schermate: `artifacts/ui-redesign/`; HUD della fase 2.5: `artifacts/phase-2.5/`.

## Limiti

- Le rotte marittime dei mercati sono collegamenti commerciali, non flotte: il gioco non ha flotte.
- Non ci sono illustrazioni di paesaggi né ritratti: il governante è un nome,
  sulla mappa e nel pannello (`docs/rulers.md`).
- La scheda «Tecnologia» non esiste: la simulazione non ha tecnologia.
- A 1280×720 il pannello è largo circa 410 pixel: le righe lunghe vanno a capo
  più spesso.
