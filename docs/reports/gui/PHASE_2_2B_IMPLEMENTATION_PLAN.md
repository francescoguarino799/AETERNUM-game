# AETERNUM — Fase 2.2b: UI Component Foundation

**Branch di lavoro:** `phase-2.2b-ui-foundation`  
**Stato:** pianificazione tecnica iniziale completata; integrazione bloccata in attesa del sorgente.  
**Decisione architetturale approvata:** componenti nativi sopra `render::MapRenderer`; RmlUi non viene adottato.

## 1. Obiettivo e confini

Portare il prototipo nativo `prototype/ui22/native/ui.*` dentro il motore come infrastruttura UI riutilizzabile, mantenendo la simulazione e i ViewModel esistenti. Non si ridisegnano in questa fase le 33 schermate e non si implementa la 2.3.

La 2.2b consegna:
- un contesto UI che conserva lo stato per ID stabile;
- layout riutilizzabile a righe e colonne;
- gestione unificata di input, focus, hit-testing e livelli;
- componenti base;
- correzioni di testo e clipping nel renderer;
- migrazione dei token nel nuovo sistema;
- test automatici e prove visive integrate.

## 2. Architettura target

Il sistema deve mantenere separati quattro livelli:

1. **Dati e azioni di gioco** — restano in `src/game` e `src/sim`. Nessuna regola di simulazione viene duplicata nei widget.
2. **ViewModel** — conservare `StateCard`, `CardTab`, `CardSection`, `CardRow`, `CardAction`, `HudLayout`, `strategic_indicators` e `game::run_card_action`.
3. **UI framework nativo** — `ui::Context`, stato per ID, layout, componenti, input routing, focus e livelli.
4. **Renderer adapter** — usa `render::MapRenderer`; estendere le primitive necessarie senza creare un secondo renderer o un secondo contesto OpenGL.

Il contesto UI deve iniziare e terminare ogni frame in modo esplicito. Ogni elemento interattivo deve avere un ID stabile e un rettangolo di layout condiviso tra rendering e hit-test. L'ordine di input è dal livello più alto al più basso; il primo elemento che contiene l'evento lo consuma.

## 3. Stato conservato e identità

Proposta di contratto pubblico, da adattare ai namespace e alle convenzioni già presenti nel codice:

- `WidgetId`: ID stabile, non basato sull'indirizzo di memoria del widget.
- `UiStateStore`: conserva selezione, hover, pressed, focus, scroll offset e stato locale per ID.
- `OverlayStack`: menu, modali e conferme in ordine LIFO.
- `FocusManager`: elemento attivo, navigazione Tab/Shift+Tab, Invio/Spazio, restituzione del focus alla chiusura.
- `InputRouter`: mouse, rotella, tastiera; rispetta la pila dei livelli e i rettangoli di clipping.
- `UiContext`: `begin_frame`, costruzione/layout, dispatch, draw e `end_frame`.

Non introdurre una gerarchia di oggetti pesante se lo stato per ID e una descrizione immediata degli elementi risolvono il requisito.

## 4. Layout engine

Implementare un nucleo piccolo e prevedibile:
- `Size`, `Rect`, `Insets`, `Constraints`;
- layout orizzontale e verticale;
- gap e padding ricavati dai token;
- allineamento inizio/centro/fine/stretch;
- misurazione del testo separata dal disegno;
- clipping ereditato;
- overflow esplicito, mai perdita silenziosa dei contenuti.

Evitare di introdurre un clone completo di CSS/Flexbox. Il prototipo nativo deve ottenere il comportamento necessario con righe, colonne, dimensioni min/max e pesi flessibili.

## 5. Correzioni obbligatorie a FontAtlas

Le prove della 2.2 hanno individuato una discrepanza tra il corpo dichiarato e l'altezza effettiva, oltre a caratteri che vengono ridotti ad ASCII.

Interventi:
1. Uniformare la semantica della dimensione del font usando unità em e metriche coerenti (ascender, descender, line gap).
2. Decodificare UTF-8 in code point prima del lookup; non indicizzare l'atlante con byte UTF-8.
3. Aggiungere glifi richiesti dalle stringhe reali di `it.json` e `en.json`, inclusi Euro, virgolette, apostrofo tipografico, ellissi, trattini e meno matematico.
4. Implementare crenatura tra coppie di code point e includerla in misura, wrap e draw.
5. Fare in modo che misura e rendering usino le stesse metriche.
6. Non convertire in silenzio glifi mancanti ad ASCII: registrare il code point mancante e usare un glifo di sostituzione visibile.
7. Gestire correttamente a capo e ellissi senza spezzare sequenze UTF-8.
8. Testare il corpus reale delle traduzioni, non solo una lista artificiale di caratteri.

**Fuori obiettivo della 2.2b:** shaping complesso, scritture RTL e ligature avanzate. Se diventano requisito, si rivaluta HarfBuzz o una soluzione equivalente.

## 6. Estensioni obbligatorie a MapRenderer

- Stack di clipping/scissor, annidabile e con intersezione tra rettangoli.
- Conversione coerente da unità logiche a pixel framebuffer, incluso display scale.
- Ripristino dello stato OpenGL anche in caso di uscite anticipate.
- Rettangoli con angoli arrotondati coerenti con i token; preferire una primitiva efficiente, non migliaia di triangoli per frame.
- Testare bordi, clipping parziale e clipping annidato.
- Il clipping deve essere condiviso dal disegno e dall'hit-test: un elemento fuori dal clip non deve ricevere input.

Il renderer della mappa geografica non deve cambiare comportamento per effetto delle nuove primitive UI.

## 7. Componenti e contratto minimo

| Componente | Contratto minimo e stati |
|---|---|
| `Theme` | Token centralizzati caricati da `assets/ui/theme/tokens.json`; nessun nuovo colore locale |
| `Text` | wrap, ellissi UTF-8, allineamento, misurazione coerente |
| `Button` | primary/secondary/danger; normal/hover/pressed/focused/disabled; ID azione e motivo disabilitazione |
| `TabBar` | attiva/inattiva/disabilitata; overflow “Altre”; focus da tastiera |
| `ScrollArea` | rotella, trascinamento barra, tastiera, clip, stato scroll per ID |
| `List` | selezione, focus, righe virtualizzate; dati separati dal disegno |
| `Panel` | header/body/footer, titolo, close, scroll e blocco input sottostante |
| `Tooltip` | ritardo, testo multilinea, posizionamento entro la finestra |
| `Modal` | overlay stack, focus iniziale, focus trap, Esc secondo policy, blocco livelli sottostanti |
| `Confirm` | testo delle conseguenze; focus predefinito su Annulla per azioni distruttive |
| `Toast` | successo/info/avviso/errore; messaggio collegato all'azione corretta, mai riuso dell'ultima riga arbitraria del log |
| `Icon` | mappa semantica ID→asset, colore/dimensione da token |
| `Frame` | cornici sobrie e pannelli con angoli coerenti |
| `Chart` | primitive linea/barre già necessarie al modello; non blocca la 2.2b se resta un adapter minimo |
| `Slider` / `NumberInput` | validazione min/max/step e formato; usati solo dove il motore espone l'azione |

### Icone iniziali

Importare solo il nucleo utile alla fondazione, dalla versione verificata di Lucide (ISC): play, pause, fast-forward, chevron-left/right, x, check, alert, plus/minus e close. Conservare l'avviso ISC e registrare release/commit. Game-icons.net resta opzionale e va usato solo con attribuzione dell'autore.

## 8. Input, livelli e sicurezza delle interazioni

Regole:
- input instradato dal livello più alto al più basso;
- una modale blocca mappa, HUD e pannelli;
- clic su spazi vuoti di un pannello non passa alla mappa;
- tooltip non intercetta input;
- focus visibile per navigazione da tastiera;
- Tab/Shift+Tab e Invio/Spazio sui controlli;
- Esc chiude il livello superiore secondo la policy documentata;
- le azioni irreversibili non vengono attivate da click accidentali;
- rettangoli visibili, hit-test e clip devono derivare dallo stesso layout.

Eseguire il test reale del punto U14 della fase 2.1: click dentro il rettangolo di un pannello non bloccante e verifica che la provincia sottostante non venga selezionata.

## 9. Token e migrazione dei colori

Usare `tokens.json` come unica fonte per l'interfaccia. La mappatura dei 179 colori della 2.2 è guida per la migrazione:
- 114 con equivalente: migrare e verificare il ruolo visivo;
- 57 da confermare: classificare prima di sostituire;
- 8 senza equivalente: decidere se introdurre token semantici o lasciarli come colori dati della mappa.

Non convertire automaticamente i colori che codificano dati geografici, militari o territoriali in token decorativi UI. Le modifiche vanno fatte solo dopo che i sorgenti sono disponibili.

## 10. RmlUi

- La versione RmlUi non è scelta per il gioco.
- Conservare il prototipo come riferimento documentale/benchmark.
- Non rimuovere ora il codice esistente: verificare il wiring della build e isolare RmlUi dietro un'opzione disattivata di default.
- F7 e `--rmlui` non devono essere disponibili nella build normale; l'eventuale accesso resta riservato alla build/flag developer.
- Rimozione completa è una decisione separata, non necessaria per completare la 2.2b.

## 11. Piano di esecuzione

| Ordine | Pacchetto | Dipendenza | Uscita verificabile |
|---:|---|---|---|
| 0 | Baseline repository/build | Sorgenti completi | commit, diff, build e test iniziali |
| 1 | Theme + unità logiche | tokens.json | loader e test dei token |
| 2 | FontAtlas | Source Sans 3 e IM FELL | test UTF-8, metrica, kerning e corpus traduzioni |
| 3 | MapRenderer clip/round rect | renderer attuale | test clip nested e screenshot |
| 4 | UiContext + input/focus/overlay | renderer e SDL | test hit-test, focus, modal stack |
| 5 | Layout row/column | UiContext | test vincoli, overflow e scale |
| 6 | Button/TabBar/ScrollArea/List/Panel/Tooltip/Modal/Confirm/Toast/Icon | component core | demo integrata e script input |
| 7 | Adapter ViewModel | StateCard e Hud | azioni reali preservate |
| 8 | QA e rapporto | tutto | suite, immagini, misure e residui |

## 12. Test di accettazione

### Test unitari
- UTF-8: caratteri accentati, simboli e punteggiatura del corpus it/en.
- Font: metriche em, ascender/descender, kerning, misura vs draw, wrap, ellissi.
- Layout: dimensioni min/max, righe, colonne, gap, padding, overflow.
- Clip: rettangoli normali, annidati, fuori finestra, coordinate DPI.
- Input: priorità livelli, pannelli che bloccano la mappa, hover/pressed/focus.
- Modal: focus iniziale, Tab/Shift+Tab, Invio, Esc, click esterno e restore focus.
- Scroll: wheel, barra, contenuto virtualizzato, clip.
- Theme: token obbligatori presenti, riferimenti inesistenti rifiutati.
- Icon: mapping completo per le icone usate; nessun asset mancante silenzioso.

### Test integrati
- 50 test UI preesistenti: tutti verdi.
- 24 prove d'input native del prototipo: tutte verdi dopo l'integrazione.
- U14: click reale dentro pannelli e verifica mancata selezione mappa.
- Azioni delle 12 schede nazionali preservate.
- Script editor `click`, `wheel`, `tab`, `action ID`, `window`, `shot`.
- Risoluzioni 1280×720, 1600×900, 1920×1080, 2560×1440.
- DPI Windows 150% reale, non solo simulato, quando l'ambiente lo consente.
- Nessun cambiamento a `src/sim` salvo correzione esplicitamente approvata.

### Criteri di regressione
- Suite CI e Release eseguite, non solo test UI.
- Nessuna nuova dipendenza runtime non approvata.
- Niente schermate della 2.3 in questo branch.
- Nessun file preesistente sovrascritto senza diff e motivazione.

## 13. Definition of Done

La 2.2b si considera completata solo quando:
- il framework nativo è integrato nel gioco, non solo nel prototipo;
- font e renderer hanno le correzioni sopra;
- componenti e input sono testati;
- i ViewModel e le azioni esistenti funzionano;
- le quattro risoluzioni sono state documentate con screenshot;
- U14 è verificato;
- test CI/Release sono verdi;
- il rapporto finale distingue fatti verificati e riserve.

