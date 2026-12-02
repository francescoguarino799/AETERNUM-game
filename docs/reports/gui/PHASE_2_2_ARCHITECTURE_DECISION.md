# Decisione architetturale 2.2: componenti nativi o RmlUi

**Stato:** decisa nella fase 2.2. È da confermare dal responsabile del progetto prima della 2.2b.

**Decisione:** lo strato di componenti dell'interfaccia è **nativo**, sopra `render::MapRenderer`, in modalità immediata con stato conservato per identificativo.
- RmlUi non è adottato.
- Il prototipo RmlUi del gioco (F7, `--rmlui`, `AETERNUM_WITH_RMLUI` acceso per difetto) va spento per difetto e archiviato nella 2.2b.
- In questa fase non ho modificato la build del gioco.

## 1. Il confronto

**Che cosa ho costruito:** le stesse tre viste due volte, nel progetto separato `prototype/ui22` ([README](../../../prototype/ui22/README.md)).
- **Le viste:** la barra superiore con data, pausa, velocità e 3 indicatori; il pannello con intestazione, schede con «Altre», lista di 200 righe e 2 azioni; la conferma con focus, Invio, Esc e clic fuori.
- **Che cosa è identico tra le due versioni:** la mappa vera del gioco sotto l'interfaccia, il modello dei dati, le stringhe it/en, i caratteri (Source Sans 3 e IM FELL), i token, la prova d'input, la macchina, la risoluzione.
- **Macchina:** Intel i7-12700, 16 GB di RAM.

| Criterio | Nativo (A) | RmlUi 6.3 (B) |
|---|---|---|
| Prova d'input (24 controlli con eventi SDL veri) | **24/24** | **24/24**, dopo 6 accorgimenti (§2) |
| Tempo dell'interfaccia per fotogramma, 1920×1080, 1000 fotogrammi, fra due `glFinish`, mediana di 5 esecuzioni | media **1,50 ms**, 95° percentile **3,10 ms** (singole esecuzioni 1,32–1,63 / 3,03–4,82) | media **2,11 ms**, 95° percentile **3,88 ms** (1,69–2,36 / 3,35–5,00) |
| Fotogramma intero, mappa più interfaccia | 23,7–25,2 ms | 23,5–27,2 ms |
| Sola mappa (riferimento) | 22,7 ms | — |
| Memoria privata in più dopo 1000 fotogrammi (riferimento: sola mappa +29,8 MB) | +35,8 MB, cioè **circa +6 MB** dovuti all'interfaccia | +55,6 MB, cioè **circa +26 MB** |
| Avvio dell'interfaccia | 6–10 ms | 21–34 ms |
| Dipendenze aggiunte | nessuna (stb_truetype c'è già) | RmlUi più FreeType più il backend GL3 modificato con una patch dal CMake del progetto |
| Compilazione (20 thread) | 4 file del prototipo, circa 2–3 s | 237 oggetti in 34 s (RmlUi, FreeType, backend) |
| Eseguibile | 6,2 MB | 9,2 MB (+3,0 MB) |
| Righe di codice | 707 di strato riusabile (`theme`, `text`, `ui`) più 265 di viste | 340 di C++ di collegamento più circa 160 di RML e RCSS |
| Layout | Coordinate calcolate a mano: va scritto un aiuto al layout | Flexbox e percentuali dichiarativi: il vantaggio principale di RmlUi |
| Tema | Token letti a runtime | RCSS senza variabili: un generatore (`tools/ui_design/tokens_to_rcss.js`) trasforma i token in foglio di stile |
| Testo | Atlante proprio a misura esatta, crenatura, glifi estesi, a capo e «…» sicuri per UTF-8 | FreeType con Unicode completo, `text-overflow: ellipsis` |
| Ritaglio (lista a metà riga) | **Assente**: la sovrapposizione del gioco non ha scissor, quindi solo righe intere | **Presente** |
| Collegamento con i view model C++ | Diretto: legge il modello e chiama `act(id)` | Un modello dati con 27 membri registrati a mano per le stringhe, più le righe, più i callback |
| Localizzazione e testo lungo | Cambio di lingua e a capo della finestra: verificati | Verificati |
| Regressioni nei 50 test della logica UI del gioco | 0 (il gioco non è stato toccato) | 0 |

**Lettura delle misure:**
- Gli intervalli dei tempi si sovrappongono. Il fotogramma è dominato dalla mappa, 23 ms, e l'interfaccia ne vale il 6–9%.
- **Le prestazioni non bastano a decidere.** Il nativo costa meno, soprattutto in memoria (6 contro 26 MB) e all'avvio.

## 2. Che cosa ha richiesto RmlUi per comportarsi come serve al gioco

Tutti questi punti sono verificati con la prova d'input e documentati nel codice (`prototype/ui22/rml/`).
1. **La mappa non riceveva più clic.** Il `body` del documento copre la finestra, quindi `IsMouseInteracting()` era sempre vero. Correzione: `pointer-events: none` sul corpo e `auto` sui pannelli.
2. **Il focus si eredita.** `focus: none` sui contenitori toglie il focus ai loro pulsanti, e senza focus RmlUi non genera il clic (`Context::ProcessMouseButtonDown` esce se `Focus()` fallisce). Correzione: `focus: auto` ripetuto su ogni controllo.
3. **Un clic sul velo della modale dà il focus al documento** e lo toglie al pulsante. `focus: none` sul documento, a sua volta, disattiva i clic su tutto il documento (`FindFocusElement`). Correzione: codice C++ che restituisce il focus all'ultimo pulsante.
4. **Il focus si può dare solo dopo il layout:** `Focus()` subito dopo `Show()` fallisce. Correzione: focus dopo il primo `Update()`.
5. **Niente query sul contenitore.** Le schede che stanno in riga si trovano disponendole tutte, misurandole e disponendole di nuovo: due `Update()` a ogni cambio di lingua o di scala.
6. **Tooltip, percorsi delle immagini e caricamento PNG** vanno scritti in C++:
   - i tooltip non esistono in RmlUi;
   - un percorso relativo viene risolto rispetto al documento;
   - il renderer GL3 ufficiale legge solo TGA.

**Il nativo** ha richiesto invece di scrivere tutto ciò che RmlUi dà già: misura del testo, a capo, schede con «Altre», lista, focus, livelli. Due difetti scoperti dal confronto:
- **la semantica dei corpi:** em contro altezza, da correggere anche nel `FontAtlas` del gioco;
- **il ritaglio**, che manca nella sovrapposizione del gioco.

## 3. Motivazione

**A favore del nativo:**
1. Usa la pipeline di disegno già in gioco, i caratteri, le icone vettoriali, gli script di prova (`click`, `tab`, `shot`) e i view model in C++, senza un secondo motore del testo e senza una seconda pipeline GL da tenere allineata.
2. Il comportamento che il gioco richiede (blocco dei clic per livelli, modale con focus sicuro, «Altre» nelle schede) è scritto in 707 righe che controlliamo. In RmlUi lo stesso comportamento è stato ottenuto con regole di stile non ovvie e con codice di correzione.
3. Memoria, avvio, dimensione dell'eseguibile e dipendenze sono più bassi.
4. Il vantaggio di RmlUi, il layout dichiarativo, si recupera con un aiuto al layout a righe e colonne nella 2.2b. Costa meno di mantenere un secondo sistema.

**Che cosa si rinuncia:**
- flexbox e stile per CSS;
- il ritaglio già pronto;
- FreeType, che qui non era necessario: stb_truetype ha reso bene ai corpi provati.

**Condizioni che riaprirebbero la decisione:**
- un'interfaccia molto più testuale del previsto, come l'enciclopedia completa o documenti lunghi impaginati;
- la scelta di supportare lingue che chiedono uno shaper, cioè scrittura da destra a sinistra o lingue indiche.

In quei casi RmlUi, o uno shaper come HarfBuzz nel nativo, va rivalutato.

## 4. Conseguenze per la 2.2b

1. **`render::FontAtlas`:**
   - corpi in em (`STBTT_POINT_SIZE` o `stbtt_ScaleForMappingEmToPixels`);
   - intervalli U+2010–U+2030, U+20AC e U+2212;
   - crenatura;
   - atlante per corpo effettivo, per la nitidezza a ogni scala;
   - nessun ripiego silenzioso ad ASCII.
2. **`render::MapRenderer`:** ritaglio (scissor) per la sovrapposizione e rettangoli arrotondati per i raggi dei token.
3. **`ui::Context`:** dal prototipo (`prototype/ui22/native/ui.*`) allo strato del gioco, più un aiuto al layout (righe, colonne, spaziature dai token).
4. **Il prototipo RmlUi del gioco:**
   - `AETERNUM_WITH_RMLUI` spento per difetto;
   - F7 solo in modalità sviluppatore;
   - risultato archiviato in `docs/rmlui-evaluation.md` e qui.

   Rimuoverlo è una decisione separata.
