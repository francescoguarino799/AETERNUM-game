# Fase 2.1: architettura UX futura

Rapporto principale: [PHASE_2_1_GUI_UX_AUDIT.md](PHASE_2_1_GUI_UX_AUDIT.md).

**Che cos'è questo documento.** È una direzione progettuale da validare, non un ordine di implementazione. Ogni elemento indica i dati che usa con il livello della [matrice](PHASE_2_1_DATA_UX_MATRIX.md): A esposto, B presente nel motore, C assente. Un elemento di livello C non compare nella GUI.

## 1. Principi

1. **La mappa è il centro.** Non viene mai coperta per intero durante il gioco; i pannelli occupano i lati.
2. **Due pannelli con ruoli fissi:**
   - a sinistra **la mia nazione**, cioè la navigazione dei sistemi;
   - a destra **ciò che ho selezionato**, cioè il contesto.
   - Oggi un solo pannello a destra fa entrambe le cose.
3. **Prevedibilità.**
   - Ogni pannello si apre e si chiude allo stesso modo.
   - Esc chiude sempre il livello più alto.
   - Un clic su un pannello non arriva mai alla mappa.
4. **Gerarchia, in quest'ordine:**
   1. il dato;
   2. la sua spiegazione (tooltip);
   3. le azioni.
   - Le azioni stanno nel piede del pannello o in una sezione «Azioni», non in testa.
5. **Onestà.**
   - Un'azione spenta mostra il motivo al passaggio del mouse, non solo dopo il clic.
   - Una funzione che non esiste non compare: tecnologia, manodopera, flotte, multigiocatore.
6. **Conferme** per tutto ciò che è irreversibile: guerra, rotture, denunce, scioglimento di eserciti, revoca di concessioni, abbandono della partita.
7. **Nessun messaggio importante si perde.** Ogni proposta, offerta di pace o evento arriva nel centro messaggi finché non riceve una risposta o scade.

## 2. Direzione artistica, vincolante

**Proporzioni:** 60% funzionalità e leggibilità moderna, 25% estetica storica europea, 15% dettagli ornamentali e dinastici.

| Token proposto | HEX | Uso | Sostituisce (oggi in `app/style.hpp` e altri file) |
|---|---|---|---|
| `surface.primary` | #18251F verde scuro | Fondo dei pannelli principali, barra superiore | `kGround` (20,16,11) bronzo scuro |
| `surface.secondary` | #26364A blu notte | Navigazione, colonna, schede, pulsante attivo | `kNavy` del menu e della schermata iniziale |
| `accent.gold` | #A58A58 oro antico | Bordi, selezioni, gerarchie, decorazioni | `kGold` (198,162,92), più chiaro |
| `surface.document` | #D8C9A8 pergamena | Solo documenti: eventi, trattati, lettere, enciclopedia | `kParchment` (234,220,186), oggi usato per tutto il pannello |
| `ink` | #292725 carbone | Testo su pergamena, contrasti | `kInk` (44,32,22) |

**Colori derivati, da definire nella 2.2:** testo chiaro su verde, testo attenuato, positivo e negativo (oggi `kGood`/`kBad`), stato attivo (oggi `kWine`), stati di hover e di disabilitato.

**Contrasto minimo:** 4,5:1 per il testo corrente, da verificare nella 2.2 su ogni coppia.

**Tipografia** (decisione della 2.2):
- un carattere leggibile per il testo corrente, i numeri e le tabelle, con licenza OFL e glifi oltre U+017F;
- IM FELL English (già nel progetto, OFL) solo per titoli, nomi di Stati e intestazioni;
- **scala:** 6–7 corpi al posto degli almeno 22 di oggi. Ipotesi da verificare: 12, 14, 16, 20, 24, 32 e 48 px di progetto a scala 1.

**Decorazione:**
- cornici sottili oro su verde;
- ornamenti solo agli angoli dei pannelli principali e sui documenti;
- stemmi in evidenza in intestazioni, liste e barra.
- Nessuna pergamena come fondo generale, nessun carattere gotico.

## 3. Disposizione generale

```mermaid
flowchart TB
  subgraph Finestra
    TB["Barra superiore: data · pausa e velocità · tesoro (saldo) · stabilità · debito · province · esercito · guerre · messaggi · menu"]
    subgraph Centro
      direction LR
      LP["Pannello sinistro<br/>La mia nazione<br/>(si apre dalla colonna)"]
      MAP["MAPPA<br/>modi · zoom · eserciti · occupazioni · etichette"]
      RP["Pannello destro<br/>Contesto della selezione<br/>(provincia, nazione, esercito, battaglia o assedio, messaggio)"]
    end
    BB["Barra inferiore contestuale: ordini dell'esercito · bozza del trattato · conferme (solo quando serve)"]
  end
  TB --- Centro --- BB
```

| Zona | Misura proposta, ipotesi da verificare con il gioco avviato | Comportamento |
|---|---|---|
| Barra superiore | 48–56 px di progetto, tutta la larghezza | Sempre visibile in partita |
| Colonna di navigazione | 52 px, bordo sinistro | Icone con etichetta al passaggio del mouse |
| Pannello sinistro | 26–30% della larghezza, minimo 380 e massimo 560 px | Si apre dalla colonna e si chiude con la stessa icona, × o Esc; scorre dal bordo |
| Pannello destro | 26–30%, minimo 380 e massimo 560 px | Si apre alla selezione e si chiude con ×, Esc o un clic sul mare |
| Barra inferiore | 64–120 px, centrata tra i pannelli aperti | Solo con un esercito selezionato, una bozza o una conferma |
| Minimappa | Angolo in basso a sinistra; si sposta quando si apre il pannello sinistro | Come oggi |
| Selettore dei modi | Bordo destro della mappa, accanto al pannello destro | Come oggi, solo modi per il giocatore |

**Con entrambi i pannelli aperti** la mappa visibile resta almeno del 40% della larghezza (S). Sotto 1280 px di larghezza logica, l'apertura di un pannello chiude l'altro.

## 4. Navigazione

```mermaid
stateDiagram-v2
  [*] --> MenuPrincipale
  MenuPrincipale --> NuovaPartita: Nuova partita
  MenuPrincipale --> Carica: Carica
  MenuPrincipale --> Opzioni
  MenuPrincipale --> Enciclopedia
  MenuPrincipale --> Crediti
  NuovaPartita --> Partita: Gioca
  Carica --> Partita: Carica
  Partita --> Pausa: Esc / ingranaggio / F10
  Pausa --> Partita: Riprendi
  Pausa --> Salva
  Pausa --> Opzioni
  Pausa --> MenuPrincipale: Abbandona (con conferma)
  Salva --> Pausa
  state Partita {
    [*] --> Mappa
    Mappa --> PannelloDestro: clic su provincia, esercito, battaglia
    Mappa --> PannelloSinistro: colonna / scorciatoia
    PannelloDestro --> Mappa: × / Esc / clic sul mare
    PannelloSinistro --> Mappa: × / Esc
    Mappa --> CentroMessaggi: icona messaggi
    CentroMessaggi --> Modale: apri proposta, offerta o evento
    Modale --> Mappa: risposta / chiudi
  }
```

**Pannello sinistro: la mia nazione.** Le sezioni seguono i dati esistenti.

| Voce | Contenuto | Livello |
|---|---|---|
| Panoramica | Sovrano, governo, capitale, province, tesoro, esercito, guerre, rapporti | A |
| Economia | Bilancio previsto ed effettivo, voci, imposte, debito, investimenti, grafico di 24 mesi | A e B |
| Commercio | Dazi, merci, mercati, trattati, concessioni, flussi del mese | A e B |
| Militare | Elenco di tutti gli eserciti, reclutamento, comandanti, perdite per causa | A e B |
| Diplomazia | Tutte le relazioni con l'opinione, alleanze, tregue, trattati, proposte in attesa | A |
| Corte e dinastia | Linea di successione, erede, reggenza, unioni, contese (oggi divise tra Corte e Guerra) | A |
| Politica | Regime, istituzioni, fazioni, famiglie, crisi, decisioni | A |
| Guerre | Tutte le guerre con punteggio, obiettivi, occupazioni, offerte | A |

La Tecnologia non è una voce: il dato è C.

**Pannello destro: il contesto.** È una pila con «indietro»: provincia → nazione titolare → esercito presente → battaglia.

| Contesto | Contenuto | Azioni |
|---|---|---|
| Provincia | Titolare e controllo, sviluppo, merci, città, occupazione o assedio, terreno (B), eserciti | Investire, reclutare, terra bruciata e ricostruzione (se propria) |
| Nazione straniera | Intestazione con stemma, sovrano, governo, opinione nei due sensi, trattati | Diplomazia: alleanza, patto, matrimonio, regalo, embargo, guerra (con conferma) |
| Nazione propria | Rimanda al pannello sinistro | — |
| Esercito | Composizione, comandante, stato, fatica, rifornimento, percorso | Barra inferiore: ordini |
| Battaglia o assedio | Come gli attuali pannelli di `war_ui` | Nessuna, finché il motore non ne espone |
| Messaggio o proposta | Testo, scadenza, conseguenze | Accetta o rifiuta |

**Doppio clic sulla stessa provincia:** come oggi, il primo seleziona lo Stato, il secondo la provincia, oppure con il pannello destro alla provincia e un collegamento allo Stato. È da decidere nella 2.6 con prove d'uso; non è verificato quale dei due sia più chiaro.

## 5. Gerarchia dei pannelli e livelli

```mermaid
flowchart LR
  L0["0 Mappa"] --> L1["1 Barra superiore, colonna, minimappa, selettore"]
  L1 --> L2["2 Pannelli sinistro e destro, barra inferiore"]
  L2 --> L3["3 Centro messaggi, menu di pausa"]
  L3 --> L4["4 Modali: conferme, proposte, eventi, salvataggio"]
  L4 --> L5["5 Tooltip"]
```

- **Clic:** viene consegnato dall'alto verso il basso. Il primo livello che contiene il punto lo consuma.
- **Una modale aperta** blocca i livelli 0–3.
- **Esc** chiude il livello più alto aperto. A mappa libera apre il menu di pausa.
- **La simulazione si ferma** con il menu di pausa e con le modali che chiedono una decisione (impostazione dell'utente da prevedere nella 2.12). Non si ferma con i pannelli.

## 6. Comandi da conservare, riordinare e isolare

| Oggi (V) | Proposta |
|---|---|
| Spazio: pausa; PagSu e PagGiù: velocità | Restano; in più 1–5 sui pulsanti della barra |
| 1–9: modi di mappa (3–6 di sviluppo) | F-modi solo per il giocatore (Politica, Economia, Religione, Evoluzione, Fisica); 3–6 solo in modalità sviluppatore |
| J: registro | Centro messaggi (M o J) |
| F1: aiuto | Resta, con la tabella dei comandi generata dalle associazioni |
| F5: salva | Resta (salvataggio rapido), più «Salva» nel menu di pausa |
| F10, Esc: menu | Menu di pausa |
| K, C, B, R, H | C, R, H restano; K e B solo per lo sviluppo |
| E: editor; F3 debug con Shift+clic; F7 RmlUi; F8 galleria; F12 schermata | Solo con `--debug` (modalità sviluppatore); F12 resta |
| Frecce, WASD, + e −, rotella | Restano |
| Invio, Backspace, Canc sull'esercito | Invio conferma il percorso; Canc chiede conferma prima di sciogliere |

Con 2.14 arriva una tabella delle associazioni per ridefinire i tasti.

## 7. Stato dell'interfaccia

`UiState`, una struttura unica, sostituisce i membri sparsi di `Application`:
- `scene`: Menu, Start o Game;
- `overlays`: pila di menu di pausa, centro messaggi e modali;
- `left_panel`: sezione aperta, scorrimento per sezione;
- `right_stack`: pila di contesti (tipo e id), scheda e scorrimento per contesto;
- `selection`: provincia, Stato, esercito, battaglia;
- `map`: modo, livelli visibili (nomi, stemmi, fiumi, occupazioni);
- `prefs`: scala dell'interfaccia, animazioni, salvataggio automatico, schermo intero, finestra, vsync. Le preferenze vengono **salvate** in un file nella cartella delle preferenze di SDL.

`UiState` è leggibile dagli script di prova (`status`), così le prove possono controllare lo stato senza guardare i pixel.

## 8. Componenti

**Da costruire una volta**, nella 2.2b o all'inizio della 2.3:

| Componente | Sostituisce oggi | Note |
|---|---|---|
| `Theme` (token di colore, tipografia, spaziature, scala) | `style.hpp` più 78 costanti sparse | Unica fonte dei valori |
| `Text` (a capo, troncamento UTF-8 con «…», allineamento, numeri tabellari) | 3 funzioni di a capo, troncamenti a byte | Usa `FontAtlas` |
| `Button` (primario, secondario, pericoloso; spento con motivo nel tooltip) | Pulsanti ridisegnati per schermata | Ha l'id dell'azione |
| `TabBar` (una riga con «altre ▾» oltre lo spazio) | Schede su più righe | — |
| `ScrollArea` (rotella, barra, scorrimento con tastiera) | `card_scroll_`, `start_scroll_`, `page_scroll_` | — |
| `List` / `Table` (virtualizzata, ordinabile) | Elenchi a mano | Eserciti, Stati, salvataggi, registro |
| `Panel` (intestazione con stemma, schede, corpo, piede delle azioni) | Pannello della nazione, dell'esercito, di guerra | Due posizioni: sinistra e destra |
| `Tooltip` (ritardo, posizione, contenuto ricco) | 3 sistemi di tooltip | Disegnato per ultimo |
| `Modal` e `Confirm` | Assenti | Pila dei livelli |
| `Toast` e `MessageCenter` | Avviso di una riga e registro di 14 righe | Il servizio legge `GameState::log` |
| `Icon` (vettoriali attuali sulla griglia del tema) | `draw_hud_icon`, `draw_menu_icon` | — |
| `Frame` (cornice a nove fette) | `draw_ornate_frame` | — |
| `Chart` (linea e barre) | Grafico dell'evoluzione | Usa `card.charts` |
| `Slider` e `NumberInput` | Assenti: quantità fisse | Prestiti, regali, contratti |

**Base tecnica.**
- **Approccio:** modalità immediata sopra `render::MapRenderer`, con stato trattenuto in `UiState` e view model in `src/game`.
- **Alternativa:** RmlUi; la scelta è un cancello della 2.2.
- **Che cosa resta valido:**
  - le azioni a stringa e `game::run_card_action`;
  - `StateCard` e le sue sezioni, che diventano il contenuto dei pannelli.

## 9. Dipendenze delle sottofasi 2.2–2.15

| Fase | Prerequisiti | Sistemi tecnici | Componenti | Dati | Rischi | Criteri di accettazione |
|---|---|---|---|---|---|---|
| 2.2 Visual Identity & Design System | 2.1; sessione di schermate del codice attuale | Tema, caratteri, icone | Specifica di tutti i componenti di §8; prototipo di 3 componenti; confronto con RmlUi | — | Carattere: licenza e leggibilità | Token approvati; scala tipografica; carattere scelto con licenza; decisione nativo o RmlUi registrata; tavole a 1280×720 e 2560×1440 |
| 2.2b (proposta) UI Component Foundation | 2.2 | `ui::Context`, layout, pila dei livelli, input, scala unica, preferenze salvate | `Theme`, `Text`, `Button`, `TabBar`, `ScrollArea`, `List`, `Panel`, `Tooltip`, `Modal`, `Toast`, `Frame` | — | Sottostimare il layout | Componenti provati con script; nessuna regressione nei 50 test della logica UI; prestazioni invariate |
| 2.3 Application Shell & Main Menu | 2.2 (e 2.2b) | Scene come oggetti, `UiState`, menu di pausa, modalità sviluppatore | `Panel`, `Button`, `Modal` | Salvataggi (A) | Rottura degli script di prova | Menu senza voci segnaposto; menu di pausa con Riprendi, Salva e Opzioni; impostazioni salvate; strumenti di sviluppo solo con `--debug`; licenza dello sfondo risolta |
| 2.4 World Map & Interaction | 2.3 | Renderer della mappa, etichette, modi, selezione, blocchi del clic | `Tooltip`, legenda | Mappa (A); mercati (B) | Prestazioni delle etichette | Nessun clic attraverso i pannelli; testi superati corretti; legende coerenti; modi di sviluppo nascosti |
| 2.5 Global HUD & Top Bar | 2.3, 2.4 | Barra, colonna, minimappa, servizio messaggi minimo (proposta) | `Icon`, `Tooltip`, `Toast`, contatore dei messaggi | Tesoro, saldo, stabilità, debito, province, esercito, guerre (A); consuntivo (B) | Spazio a 1280 px | Indicatori cliccabili verso le sezioni; nessun indicatore tolto in silenzio; contatore dei messaggi |
| 2.6 Province & Territorial | 2.4, 2.5 | Pannello destro, contesto provincia | `Panel`, `Table`, `Chart` | Provincia (A); terreno e altitudine (B) | Scelta tra uno e due clic | Provincia raggiungibile con un clic; azioni sulla provincia nel suo pannello |
| 2.7 National Dashboard | 2.5, 2.6 | Pannello sinistro, pila del pannello destro | `TabBar`, `Panel` | Nazione (A) | Ridistribuire 12 schede | Pannello sinistro per la propria nazione; pannello destro per le altre; nessuna caduta silenziosa su un'altra scheda |
| 2.8 Economy, Trade & Technology UI | 2.7 | Grafici, quantità scelte | `Chart`, `Slider`, `NumberInput`, `Table` | Economia (A); storia, flussi, mercati (B) | Il nome della fase include la tecnologia, che è C | Grafico di 24 mesi; flussi del mese; quantità scelte dal giocatore dove il motore le accetta; **tecnologia dichiarata assente** (o fase rinominata) |
| 2.9 Military & Army | 2.4, 2.7 | Barra inferiore degli ordini, elenco degli eserciti | `List`, `Button`, `Confirm` | Militare (A); perdite, esperienza (B) | Selezione multipla non prevista dal motore | Pulsanti sempre visibili; conferma per sciogliere; elenco degli eserciti; `detach_regiment` esposto se richiesto |
| 2.10 Diplomacy, Politics & Dynasties | 2.7; servizio messaggi | Pannello delle relazioni, Corte riunita | `Table`, `Modal`, `Confirm` | Diplomazia e politica (A) | Proposte che scadono | Proposte nel centro messaggi; conferme per le rotture; Corte con reggenza, unioni e contese |
| 2.11 War & Peace | 2.9, 2.10 | Quadro delle guerre, trattato come documento | `Modal` (documento in pergamena), `Chart` | Guerra (A) | Molte clausole | Un solo pulsante di guerra con obiettivo; offerte di pace come avviso e modale; bozza leggibile |
| 2.12 Events, Notifications & Message Center | 2.5 (servizio minimo) | Filtri dei tipi di messaggio, configurazione | `MessageCenter`, `Modal`, `List` | Registro (A); eventi programmati (B); eventi a scelta (C) | Il filtro sta in `src/sim/journal.cpp`: richiede un'autorizzazione | Nessun tipo importante escluso; registro completo con filtri e «vai a»; eventi di corte come documento informativo |
| 2.13 Save, Load & Scenario Selection | 2.3 | Finestre di salvataggio e caricamento, schermata iniziale | `List`, `Modal`, `NumberInput` (nome) | Salvataggi, scenari (A) | — | Salvataggio con nome, sovrascrittura e cancellazione con conferma; liste scorrevoli |
| 2.14 Visual Polish, Accessibility & Audio | Tutte le schermate | Audio (assente: da aggiungere), tasti, scala | — | — | L'audio è un sistema nuovo, con risorse e licenze | Contrasto verificato; scala 85–150%; tasti ridefinibili; audio con licenze |
| 2.15 Full GUI Integration & QA | Tutte | Script di prova per ogni schermata | — | — | Regressioni | Schermate a 4 risoluzioni; tutte le azioni provate; test e suite verdi |

**Correzioni d'ordine proposte** (dettaglio nel rapporto principale §10). Nessuna è applicata.
1. Aggiungere la 2.2b, oppure includerla nella 2.3.
2. Un servizio messaggi minimo nella 2.5.
3. Il menu di pausa con Salva nella 2.3.
4. La scala e il carattere decisi nella 2.2.
5. Decidere se la localizzazione è un obiettivo.

## 10. Principi di responsive design

- **Scala unica:** `scala = densità del sistema × preferenza dell'utente (85–150%)`. Tutte le misure sono in unità di progetto. Oggi le scale sono tre, diverse, più molti pixel fissi.
- **Finestra minima:** 1280×720 logici. Sotto, l'avviso suggerisce di ridurre la scala.
- **Soglie:**
  - sotto 1600 px logici, un solo pannello laterale per volta;
  - sotto 1366, la colonna mostra solo icone e la barra superiore raggruppa gli indicatori secondari in un menu.
- **Mai togliere un dato in silenzio:** ciò che non ci sta va in un riepilogo «altro».
- **Testo:** nessun corpo sotto 12 px logici; righe lunghe a capo, troncamento solo con tooltip completo.
- **Prove obbligatorie in ogni sottofase:** 1280×720, 1600×900, 1920×1080, 2560×1440, più la scala di Windows al 150%, con gli script `window W H` e `shot`.
