# Fase 2.2: design system

**Fonte unica dei valori:** [`assets/ui/theme/tokens.json`](../../../assets/ui/theme/tokens.json). Il file è controllato da `tools/ui_design/check_tokens.js` e convertito in RCSS da `tools/ui_design/tokens_to_rcss.js`.

**Documenti collegati:**
- [PHASE_2_2_ARCHITECTURE_DECISION.md](PHASE_2_2_ARCHITECTURE_DECISION.md): componenti nativi o RmlUi;
- [PHASE_2_2_TOKEN_MAPPING.md](PHASE_2_2_TOKEN_MAPPING.md): i 179 colori esistenti mappati sui token;
- [PHASE_2_2_REPORT.md](PHASE_2_2_REPORT.md): rapporto della fase.

**Direzione approvata, vincolante:** 60% funzionalità e leggibilità moderna, 25% estetica storica europea, 15% dettagli ornamentali e dinastici. La mappa resta al centro.

## 1. Colori

### 1.1 Palette di base, approvata

| Token | HEX | Uso | Regola |
|---|---|---|---|
| `surface.primary` | #18251F | Fondo di barra, pannelli, HUD | Superficie principale |
| `surface.secondary` | #26364A | Navigazione, schede, pulsante secondario | Superficie, mai testo |
| `accent.gold` | #A58A58 | Bordi, selezione, gerarchia, ornamenti | Mai testo piccolo su blu notte (3,73:1) |
| `surface.document` | #D8C9A8 | Eventi, trattati, lettere, enciclopedia | Mai fondo generale della GUI |
| `ink.document` | #292725 | Testo su pergamena e su pulsante oro | — |

### 1.2 Colori funzionali e di stato

Sono la proposta della 2.2, verificata con le 34 coppie di contrasto del §1.3.

| Token | HEX | Uso |
|---|---|---|
| `surface.raised` | #203029 | Riquadri e righe alterne dentro un pannello |
| `surface.sunken` | #111A16 | Campi, targhe (data), liste |
| `surface.overlay` | #0B110E al 60% | Velo sotto le finestre modali |
| `line.subtle` | #3A4A42 | Separatori da 1 unità |
| `text.primary` | #F2EFE6 | Testo principale su superfici scure |
| `text.secondary` | #C3C0B6 | Descrizioni, metadati, schede inattive |
| `text.disabled` | #A4AAA4 | Testo spento, sempre con uno stato non solo cromatico |
| `text.gold` | #D6BC86 | Titoli e valori in evidenza: l'oro leggibile, che sostituisce l'oro di base nel testo |
| `status.success` / `danger` / `warning` / `info` | #8FC49A / #E58D83 / #E0BD75 / #9CC2D3 | Esiti, perdite, avvisi, informazioni |
| `button.gold`, `.hover`, `.pressed` | #A58A58 / #B99C66 / #8E7549 | Pulsante primario, testo `ink.document`; premuto, `text.primary` in grassetto |
| `button.secondary`, `.hover` | #26364A / #314660 | Pulsante secondario, bordo `accent.gold` |
| `button.danger`, `.hover` | #7E2B24 / #94352C | Azioni pericolose |
| `button.disabled` | #2A3631 | Pulsante spento: il motivo va nel tooltip |
| `focus.ring` | #D6BC86 | Anello di focus da 2 unità |
| `document.rule`, `document.ink.secondary`, `document.danger`, `document.success` | #8A7650 / #4E463A / #8E2A20 / #2F5E2A | Filetti e testi su pergamena |

### 1.3 Contrasto

Calcolato con `node tools/ui_design/check_tokens.js`, secondo il rapporto di luminanza relativa delle WCAG 2.x. **34 coppie, 0 sotto il minimo.**

| Coppia | Rapporto | Minimo | Nota |
|---|---:|---:|---|
| `text.primary` su `surface.primary` | 13,80 | 4,5 | Uguale alla specifica |
| `text.primary` su `surface.secondary` | 10,69 | 4,5 | Uguale |
| `text.secondary` su `surface.secondary` | 6,75 | 4,5 | Uguale |
| `text.disabled` su `surface.secondary` | 5,19 | 4,5 | Uguale |
| `ink.document` su `surface.document` | 9,10 | 4,5 | Uguale |
| `ink.document` su `button.gold` | 4,52 | 4,5 | **Al limite**: niente testo sotto `font.sm` sul pulsante oro |
| `accent.gold` su `surface.secondary` | 3,73 | 3,0 (grafica) | Bordi sì, testo no |
| `status.danger` su `surface.secondary` | 4,96 | 4,5 | — |
| `document.success` su `surface.document` | 4,66 | 4,5 | Il più basso tra i testi su pergamena |
| `text.primary` su `button.gold.pressed` | 3,81 | 3,0 | Solo testo grande o in grassetto |
| `text.primary` su pannello al 92% sopra la terra chiara della mappa | 11,78 | 4,5 | Con l'alfa composta |

**Limite:** la trasparenza è verificata per la terra chiara della mappa (#C9B98F). I pannelli dei prototipi sono opachi al 97%. Ogni nuova trasparenza va aggiunta alle coppie del file dei token.

### 1.4 Regole

1. **Ogni colore è un token nominato.** Le schermate non definiscono colori propri. Oggi ci sono 179 colori fuori dai token: 18 in `style.hpp`, 78 costanti locali, 83 letterali, mappati in [PHASE_2_2_TOKEN_MAPPING.md](PHASE_2_2_TOKEN_MAPPING.md). 114 hanno un token equivalente (ΔE < 10), 57 vanno confermati, 8 non hanno equivalente (ΔE ≥ 25).
   - Una parte dei letterali sono colori di dati della mappa: diplomazia, mari, eserciti. Diventano token della categoria `map.*` nella 2.4, non colori dell'interfaccia.
2. **La pergamena solo nei documenti.** Oggi è il fondo di tutto il pannello della nazione.
3. **Mai l'informazione affidata al solo colore.** Positivo e negativo hanno anche il segno (+ e −, quest'ultimo vero U+2212). Gli stati hanno testo o icona. Un pulsante spento ha anche il tooltip con il motivo.
4. **L'oro segnala** focus, selezione, gerarchia e ornamento. Il testo in oro usa `text.gold`, non `accent.gold`.

## 2. Tipografia

### 2.1 Caratteri

| Ruolo | Carattere | File | Licenza |
|---|---|---|---|
| Testo, dati, azioni, tabelle | **Source Sans 3**, Regular e Semibold | `assets/fonts/SourceSans3-*.ttf` | OFL 1.1, nome riservato «Source» |
| Titoli di schermata e di documento, nomi degli Stati | IM FELL English | `assets/fonts/IMFeENrm28P.ttf` | OFL 1.1 |
| Intestazioni storiche brevi, etichette della mappa | IM FELL English SC | `assets/fonts/IMFeENsc28P.ttf` | OFL 1.1 |

**Confronto A/B**, stesse viste e stesse misure. Schermate: `artifacts/phase-2.2/prototypes/native_01_1600.png` (Source Sans 3) contro `native_10_plex.png` (IBM Plex Sans).

| | Source Sans 3 | IBM Plex Sans |
|---|---:|---:|
| Larghezza delle 5 etichette delle schede a 14 px, solo testo | 340,9 px | 365,1 px (+7,1%) |
| Caratteri nel font | 1.614 | 895 |
| Copertura dei 99 caratteri dell'interfaccia (it ed en) | completa | completa |
| Schede in riga a 1600×900 | 3 + «Altre» | 3 + «Altre» |

**Scelta: Source Sans 3.**
- Più compatto a parità di corpo: i pannelli densi ne guadagnano.
- Disegno più caldo, che accompagna i titoli in IM FELL; Plex ha un'impronta tecnica e aziendale.
- Copertura più ampia.

È una scelta di giudizio, fatta sulle schermate; nessuna misura la impone. Plex resta solo nel prototipo e non è distribuito.

### 2.2 Scala

I corpi sono **in em, come in CSS**. `font.md = 16` significa che il quadrato dell'em misura 16 unità. Non è l'altezza da ascendente a discendente, che è quella che usa oggi `render::FontAtlas` (`stbtt_ScaleForPixelHeight`). Con Source Sans 3 la differenza è circa il 20%, misurata nei prototipi: la 2.2b deve allineare il `FontAtlas`.

| Token | Unità a 100% | Uso | Carattere |
|---|---:|---|---|
| `font.xs` | 12 | Etichette degli indicatori, metadati, legende | Source Sans 3 |
| `font.sm` | 14 | Testo secondario, righe dense, schede, tooltip | Source Sans 3 |
| `font.md` | 16 | Corpo, controlli, valori | Source Sans 3 |
| `font.lg` | 20 | Titoli di sezione, valori in evidenza, logotipo | Source Sans 3 o IM FELL |
| `font.xl` | 24 | Titoli di pannello e di finestra | IM FELL |
| `font.2xl` | 32 | Titoli di schermata e di documento | IM FELL |
| `font.display` | 48 | Titolo del gioco | IM FELL |

**Regole:**
- **Corpo minimo:** nessun testo funzionale sotto `font.xs`. Oggi ci sono note di 8–9 pixel nelle Opzioni, verificato nella 2.2.
- **Interlinea:** 1,35 per il corpo, 1,15 per i titoli.
- **IM FELL** solo da `font.lg` in su, mai per dati o azioni.
- **Cifre** di risorse, date e percentuali in Source Sans 3, allineate a destra nelle tabelle. Il carattere ha cifre tabellari, ma la funzione OpenType `tnum` richiede uno shaper: nei prototipi le cifre sono proporzionali e allineate a destra. Da decidere nella 2.2b se serve.
- **Testo tagliato:** ha sempre il tooltip con il testo intero. È implementato nei prototipi per pulsanti e titoli.

### 2.3 Glifi

Sono verificati con `node tools/ui_design/font_coverage.js` su tutti i caratteri di `assets/localization/*.json` più una riga di prova: 99 caratteri.
- **Source Sans 3 e IBM Plex Sans:** completi.
- **IM FELL:** manca solo il segno meno (U+2212), che non serve ai titoli.
- **Renderer del gioco:** 11 caratteri richiesti stanno oltre U+017F (– — ‘ ’ “ ” • … ‰ € −) e sarebbero ridotti ad ASCII. Il prototipo nativo usa gli intervalli U+0020–U+017F, U+2010–U+2030, U+20AC e U+2212, con la crenatura. La 2.2b deve portare questi intervalli nel `FontAtlas` del gioco, senza ripiego silenzioso ad ASCII.

## 3. Griglia, spaziature, misure

| Gruppo | Token |
|---|---|
| Spaziature, scala di 4 | `space.1` 4, `space.2` 8, `space.3` 12, `space.4` 16, `space.6` 24, `space.8` 32, `space.12` 48 |
| Controlli | `control.compact` 30, `control.standard` 38, `control.prominent` 46 |
| Icone | `icon.sm` 16, `icon.md` 20, `icon.lg` 24 (navigazione), `icon.xl` 32 |
| Bordi | `border.hairline` 1 (separatori), `border.focus` 2 (focus e selezione) |
| Raggi | `radius.control` 3, `radius.panel` 6, `radius.modal` 10. Nei prototipi sono angoli vivi: la sovrapposizione del gioco non ha rettangoli arrotondati (vedi la decisione) |
| Pannelli laterali | dal 26 al 30% della finestra, minimo 380 e massimo 560 unità; barra superiore 52, colonna 52 |

**Regole:**
- **Cornici ornate** solo su pannelli principali e documenti, mai su righe o pulsanti.
- **Allineamento:** etichette a sinistra, valori a destra, azioni nel piede del pannello. I prototipi le mettono in fondo, non in testa come il pannello attuale.

## 4. Scala unica e responsive

```
effective_scale = display_content_scale × user_ui_scale
```

- **`user_ui_scale`:** 85, 90, 95, 100, 105, 110, 115, 120, 130, 140 o 150%; il predefinito è 100%. Va salvata con le preferenze nella cartella SDL; la persistenza arriva con la 2.3.
- **`display_content_scale`:** `SDL_GetWindowDisplayScale`, oppure il valore simulato nei prototipi (`--display-scale`).
- **Un solo spazio di layout.** Layout, aree cliccabili, tooltip, testo e prove usano lo stesso spazio di pixel. Niente scala separata per menu, barra e schermata iniziale, come succede oggi con tre regole diverse.
- **Finestra logica minima:** 1280×720.
- **Sotto 1600 unità logiche** un solo pannello laterale per volta.
- **Sotto 1366** la colonna mostra solo icone, e gli indicatori secondari vanno in «Altro». Nessun dato sparisce senza segno: le schede in più vanno in «Altre» (prova automatica: ogni scheda resta raggiungibile).
- **Dal 2560×1440 in su** si allarga il pannello entro il suo massimo, senza ingrandire tutto.

**Verificato nei prototipi:**
- a 1280×720, 1600×900, 1920×1080 e 2560×1440 entrambi tengono barra e pannello dentro la finestra, con tutte le schede raggiungibili. Prove e schermate sono in `artifacts/phase-2.2/prototypes/`.
- Il 150% di Windows è **simulato**: densità 1,5 su una finestra di 2880×1620, cioè 1920×1080 logici. La prova sul sistema reale, con l'impostazione di Windows al 150%, richiede di cambiare un'impostazione di sistema: non l'ho fatto, ed è da eseguire (vedi il rapporto).

## 5. Icone

- **Funzionali** (menu, ricerca, chiudi, impostazioni, calendario, salva, notifiche, frecce, pausa e velocità): **Lucide**, licenza ISC.
- **Tematiche** (fanteria, cavalleria, assedio, diplomazia, commercio, trono): **game-icons.net**, CC BY 3.0, con attribuzione per autore e per icona; alcune sono CC0.
- **Un gruppo, un peso.** Contorno per le funzionali, sagoma piena per le tematiche: mai mescolati nello stesso gruppo.
- **Una mappa centrale** «nome semantico → file», con dimensione e tono. Nessun codice d'icona duplicato: oggi ci sono `draw_hud_icon` e `draw_menu_icon`.
- **Formato:** il renderer non legge SVG. Le icone vanno convertite in un atlante PNG a 1× e 2× (16, 20, 24, 32) **al momento della compilazione degli asset**, con uno strumento in `tools/`, non all'avvio del gioco.
- **I prototipi mostrano il problema:** pausa e velocità scritte come testo («>>>>») non stanno nei pulsanti compatti e vengono tagliate. Servono icone vere.
- **Nessuna icona importata in questa fase.** Lucide e game-icons sono nella lista dei candidati, con licenza da registrare per file all'importazione (§7).

## 6. Componenti

È il contratto per la 2.2b. Tre componenti sono già prototipati e provati in entrambe le implementazioni: Button, Panel con TabBar, Modal con Confirm. A questi si aggiungono ScrollArea con List, Tooltip e Text.

| Componente | Stati e comportamento | Vincoli | Nel prototipo |
|---|---|---|---|
| Theme | Colori, tipografia, spaziature, bordi, scala dai token | Unica fonte; niente colori in linea | sì (`native/theme.*`) |
| Text | A capo, «…» sicuro per UTF-8, allineamento, crenatura, glifi estesi | Misura e area cliccabile coerenti; corpi in em | sì (`native/text.*`) |
| Button | Primary, secondary, danger, quiet; hover, pressed, focus, disabled con motivo nel tooltip | Ha l'id dell'azione; esegue solo al rilascio sullo stesso elemento | sì |
| TabBar | Attiva, inattiva, hover; «Altre» con menu | Nessuna scheda persa | sì (prova a 1280×720: 3 in riga + 2 in «Altre») |
| ScrollArea / List | Rotella, barra, virtualizzazione | La rotella sulla lista non arriva alla mappa | sì: 200 righe, disegnate solo le visibili; manca il ritaglio delle righe parziali |
| Panel | Intestazione con stemma, schede, corpo, piede, chiudi | Il clic non passa alla mappa | sì |
| Tooltip | Ritardo 0,35 s, contenuto a più righe, dentro la finestra | Disegnato sopra tutto | sì |
| Modal / Confirm | Velo, titolo, conseguenze, Annulla (focus predefinito) e azione | Blocca tutto ciò che sta sotto; Esc annulla; Invio sul focus; Tab tra i pulsanti; il clic fuori non chiude e non sposta il focus | sì |
| Toast | Successo, info, avviso, errore | Mai una voce del registro non correlata (difetto attuale U4) | no: 2.5 e 2.12 |
| MessageCenter | Non letto, letto, in attesa, scaduto, filtrato | I messaggi che chiedono una decisione restano fino alla risposta | no: 2.5 e 2.12 |
| Icon | Nome, dimensione, tono, tooltip | Mappa centrale | no: 2.2b |
| Frame | Cornice semplice e a nove fette | Sobria | parziale (bordi da 1 unità) |
| Chart | Linea e barre, assi, valori nel tooltip | Leggibile senza colore | no: 2.8 |
| Slider / NumberInput | Valore, minimo e massimo, passo, convalida | Solo dove il motore accetta quantità | no: 2.8 e 2.13 |

**I view model del gioco restano separati dal disegno:**
- `StateCard`, `CardTab`, `CardSection`, `CardRow`, `CardAction`;
- `HudLayout`;
- `strategic_indicators`.

`game::run_card_action` resta il percorso delle azioni. Nei prototipi lo stesso schema è `Model::act(id)`.

## 7. Localizzazione

- **File:** `assets/localization/it.json` e `en.json`. Chiavi stabili per dominio (`ui.menu.*`, `ui.hud.*`, `ui.panel.*`, `ui.army.*`, `ui.confirm.*`).
- **Segnaposto** nominati: `{n}`, `{value}`, `{men}`.
- **Ripiego** dall'italiano all'inglese e viceversa, con un registro delle chiavi mancanti. Nella prova automatica le chiavi mancanti sono 0.
- **Cambio di lingua** dimostrato in entrambi i prototipi (tasto L; prova «Economia → Economy»; schermata `*_09_inglese.png`).
- **I nomi storici della campagna non si traducono**, come «Repubblica di Venezia» e le voci del modello.

**Da fare nella 2.2b, e oltre:**
- formattazione separata di date, numeri e valute: nel prototipo la data resta «29 giugno 1444» anche in inglese;
- plurali prima dei testi con quantità;
- migrazione delle stringhe del gioco, oggi tutte letterali italiane nel codice. Non è dichiarata fatta.

## 8. Asset e licenze

Il registro adottato dal repository resta `ASSETS_LICENSES.md`, con le librerie e i font in `THIRD_PARTY.md`. Non ho creato un secondo registro.

**Registrati nella 2.2:**
- Source Sans 3: release 3.052R, SHA-256 dell'archivio e dei file, licenza dal tag;
- IBM Plex Sans: solo nel prototipo, non distribuito;
- token e testi.

**Sfondo del menu:** **escluso dalla distribuzione** finché autore e licenza non sono confermati. Il progetto non ha ancora un passo di pacchettizzazione: la regola vale per il futuro passo di rilascio, e lo sfondo va sostituito o documentato nella 2.3.

**Regole** (dalla shortlist della 2.2):
- licenza per singolo asset;
- copia della licenza e versione esatta conservate;
- preferenza per CC0, pubblico dominio, MIT, ISC e OFL;
- CC BY con attribuzione completa;
- mai «free» come licenza.

OpenGameArt, Sketchfab e Commons richiedono una verifica file per file.
