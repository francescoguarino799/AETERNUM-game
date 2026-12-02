# Fase 2.2: Visual Identity & Design System, rapporto

**Documenti della fase:**
- [PHASE_2_2_DESIGN_SYSTEM.md](PHASE_2_2_DESIGN_SYSTEM.md): token, tipografia, griglia, scala, icone, componenti, localizzazione, asset;
- [PHASE_2_2_ARCHITECTURE_DECISION.md](PHASE_2_2_ARCHITECTURE_DECISION.md): nativo o RmlUi, con le misure;
- [PHASE_2_2_TOKEN_MAPPING.md](PHASE_2_2_TOKEN_MAPPING.md): i 179 colori esistenti mappati sui token, generato.

**Verdetto: completata con riserve** (§5).

## 1. Base

| Voce | Valore |
|---|---|
| Commit, branch | `68796ca`, main |
| Git all'inizio | 262 voci (84 M, 178 ??), niente in stage |
| Binario usato per le schermate del gioco | `build/release/bin/aeternum.exe`, non ricompilato |

**Il gioco è stato avviato solo nascosto**, guidato da script (`--screenshot`, `--editor-script`), come nelle fasi precedenti. Il brief chiede schermate aggiornate del codice attuale.

## 2. Che cosa è stato fatto

| Lavoro | Dove |
|---|---|
| Schermate del codice attuale a 1280×720, 1600×900, 1920×1080, 2560×1440 | `artifacts/phase-2.2/baseline/` (16 PNG, script e registro) |
| Token di colore, tipografia, spaziature, misure, livelli, scala | `assets/ui/theme/tokens.json` |
| Controllo del contrasto (34 coppie) e mappatura dei colori esistenti | `tools/ui_design/check_tokens.js` → `PHASE_2_2_TOKEN_MAPPING.md` |
| Controllo dei glifi dei caratteri sui testi reali | `tools/ui_design/font_coverage.js` |
| Generatore RCSS dai token | `tools/ui_design/tokens_to_rcss.js` |
| Caratteri: confronto Source Sans 3 / IBM Plex Sans, Source Sans 3 adottato | `assets/fonts/SourceSans3-*.ttf`; Plex solo in `prototype/ui22/fonts/` |
| Localizzazione italiano e inglese, insieme reale di stringhe | `assets/localization/it.json`, `en.json` |
| Prototipi nativo e RmlUi delle stesse tre viste, prova d'input di 24 controlli, misure | `prototype/ui22/` (progetto CMake a parte), `build/ui22/` |
| Schermate dei prototipi: 4 risoluzioni, densità 150% simulata, scala 85 e 150%, inglese, Plex | `artifacts/phase-2.2/prototypes/` (20 PNG) |
| Registro delle licenze | `ASSETS_LICENSES.md`, `THIRD_PARTY.md` |

## 3. Punti «da verificare» della 2.1

Verificati sulle schermate del 9 novembre 2026 (`artifacts/phase-2.2/baseline/`):

| Punto | Esito |
|---|---|
| U3 leggibilità del carattere storico | **Confermato.** Etichette in maiuscoletto di pochi pixel nel pannello a 1280×720 (`10_pannello_1280.png`), note di 8–9 px nelle Opzioni (`01_opzioni.png`) |
| U13 pulsanti dell'esercito | **Confermato.** A 1600×900 «Provviste» e «Sciogli» escono dal pannello (`08_esercito_1600.png`); a 1280×720 «Sciogli» finisce sotto il selettore delle mappe (`11_esercito_1280.png`); le righe lunghe sono tagliate a metà parola |
| U15 scala | **Confermato.** Il pannello dell'esercito e il registro non crescono a 2560×1440, mentre barra e pannello della nazione sì (`13_pannello_2560.png`) |
| U26 pannello in pergamena e schede compresse | **Confermato.** 12 schede su due righe a 1280×720 |
| U27 frecce invertite nelle Opzioni | **Confermato** (`01_opzioni.png`) |
| U14 clic attraverso i pannelli non bloccanti | **Resta da verificare** con un clic reale: le schermate non lo mostrano. L'assenza dei blocchi è verificata nel codice nella 2.1 |
| Densità di Windows al 150% sul gioco | **Non verificato**: richiede di cambiare un'impostazione di sistema. Nei prototipi la densità è simulata |

## 4. Verifiche

| Prova | Esito |
|---|---|
| Test della logica UI esistenti (`Hud`, `MainMenu`, `StartScreen`, `RmlUi`, `PoliticalMap*`, `StateLabels*`), binario Release esistente | **50/50 superati**, 0 falliti, 0 saltati |
| Prova d'input del prototipo nativo (24 controlli, eventi SDL veri, 1600×900 con un passo a 1280×720) | **24/24** |
| Prova d'input del prototipo RmlUi, stessi controlli | **24/24** |
| Contrasto dei token | 34 coppie, **0 sotto il minimo** |
| Copertura dei glifi | Source Sans 3 e Plex completi su 99 caratteri; IM FELL senza U+2212 |
| Chiavi di traduzione mancanti nei due prototipi | 0 |
| Suite complete CI e Release | **Non rieseguite**: nessun sorgente del gioco è cambiato (diff di `src/` e `tests/` identico alla 2.1) |

**I 24 controlli della prova d'input:**
1. un punto della mappa fuori da ogni elemento;
2. pausa;
3. velocità;
4. clic in un punto vuoto del pannello non passa alla mappa;
5. clic sulla mappa arriva alla mappa;
6. rotella sulla lista;
7. rotella sulla mappa;
8. tooltip del tesoro dentro la finestra;
9. pulsante spento che spiega il motivo;
10. clic sul pulsante spento senza effetto;
11. la modale si apre;
12. il testo della modale va a capo nella finestra;
13. clic fuori dalla modale bloccato;
14. barra superiore sotto la modale bloccata;
15. Invio sul focus predefinito annulla;
16. Tab poi Invio conferma;
17. Esc annulla;
18. clic su Conferma;
19. cambio di lingua;
20. nessuna chiave mancante;
21. schede raggiungibili a 1600×900;
22. schede raggiungibili a 1280×720;
23. barra superiore dentro la finestra a 1280×720;
24. pannello dentro la finestra a 1280×720.

## 5. Criteri di accettazione

| Criterio | Esito |
|---|---|
| `style.hpp` e le 78 costanti sparse mappate sui token, con strategia di migrazione | **Sì.** 179 colori (anche gli 83 letterali): 114 con equivalente, 57 da confermare, 8 senza. Strategia: token `map.*` per i colori dei dati, il resto sui token dell'interfaccia, nella 2.2b, senza nuovi valori locali |
| Palette completa con contrasto controllato | **Sì**, 34 coppie. Riserva: il carbone sul pulsante oro è a 4,52 |
| Carattere scelto dopo il confronto, IM FELL ai soli titoli | **Sì**, Source Sans 3 |
| Scala a 7 corpi nel prototipo, glifi e numeri verificati | **Sì.** Le cifre tabellari OpenType (`tnum`) non sono attive: servirebbe uno shaper |
| Griglia, spaziature, controlli, regole responsive | **Sì** |
| Scala unica a 1280×720, 1600×900, 1920×1080, 2560×1440 e Windows al 150% | **Con riserva**: le 4 risoluzioni, le scale 85 e 150% e la densità 1,5 sono verificate solo in simulazione. **Il 150% reale di Windows non è provato** |
| Prototipi nativo e RmlUi sugli stessi tre casi | **Sì** |
| Decisione architetturale con misure e compromessi | **Sì**: nativo. Da confermare da parte tua |
| Almeno tre componenti funzionanti | **Sì**: Button, Panel con TabBar, Modal con Confirm, più ScrollArea, List, Tooltip e Text |
| Cambio di lingua in un prototipo | **Sì**, in entrambi |
| Registro delle licenze, sfondo del menu escluso dalla distribuzione | **Sì**, come regola nel registro: il progetto non ha ancora un passo di pacchettizzazione |
| Schermate del codice attuale, punti DV della 2.1 chiusi o dichiarati aperti | **Sì** (§3): uno resta aperto (U14), il 150% reale non è provato |
| Test UI esistenti 50/50, test aggiunti elencati | **Sì**: 50/50; aggiunte la prova d'input dei prototipi e i due strumenti di controllo |
| Nulla di non eseguito dichiarato come eseguito | **Sì**: ogni risultato ha un registro o un'immagine |

**Riserve:**
- la densità di Windows al 150% reale non è provata;
- U14 resta da verificare con un clic reale;
- nessuna icona importata: Lucide e game-icons sono definiti come fonti, non scaricati;
- `tnum` non attivo.

## 6. Scoperte che toccano la 2.2b

1. **I corpi del testo del gioco non sono in em.** `FontAtlas` usa l'altezza da ascendente a discendente, quindi i testi risultano circa il 20% più piccoli di quanto dica il corpo.
2. **Il renderer riduce ad ASCII 11 caratteri usati dai testi:** € ’ « … — e altri.
3. **La sovrapposizione del gioco non ha ritaglio né rettangoli arrotondati.**
4. **Pausa e velocità** hanno bisogno di icone vere: il testo «>>>>» non sta nei pulsanti compatti.
5. **RmlUi richiede regole non ovvie** (focus ereditato, `pointer-events`, focus dopo il layout) per comportarsi come serve. Sono documentate nella decisione.

## 7. Stato Git

| Voce | Valore |
|---|---|
| Commit, branch | `68796ca`, main |
| Voci | 269: 84 modificate (stesso numero di prima), 185 non tracciate (+7), 0 in stage |
| Sorgenti del gioco (`src/`, `tests/`, CMake del gioco) | Nessuno modificato |

**File modificati** (erano già modificati prima della fase):
- `ASSETS_LICENSES.md`: righe di Source Sans 3, IBM Plex, token e testi; esclusione dello sfondo del menu;
- `THIRD_PARTY.md`: Source Sans 3.

**File e cartelle nuovi:**
- `assets/fonts/SourceSans3-Regular.ttf`, `SourceSans3-Semibold.ttf`, `OFL-SourceSans3.md`;
- `assets/ui/theme/tokens.json`;
- `assets/localization/it.json`, `en.json`;
- `tools/ui_design/check_tokens.js`, `font_coverage.js`, `tokens_to_rcss.js`;
- `prototype/ui22/` (prototipi, README, font di confronto, RCSS generato);
- `artifacts/phase-2.2/`: le PNG sono ignorate da `.gitignore`, restano lo script e il registro della sessione;
- `docs/reports/gui/PHASE_2_2_*.md` (4 documenti).

**Fuori dal repository, cartelle ignorate:**
- `build/ui22/`, la build dei prototipi;
- `build/downloads22/`, gli archivi scaricati con SHA-256 registrato;
- `build/shots22/`, le schermate in BMP.

**Nessun file cancellato. Nessun commit o push.**
