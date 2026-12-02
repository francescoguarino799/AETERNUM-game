# Fase 2.3: Application Shell & Main Menu, piano di implementazione

## 1. Audit (9 novembre 2026)

| Voce | Stato |
|---|---|
| Git | `68796ca`, `main`; 300 voci (100 M, 200 ??), 0 in stage: lo stato di fine 2.2C |
| Suite | CI e Release: 1.353 superati, 1 saltato (GRIB), eseguite a fine 2.2C sullo stesso codice |

**Che cosa c'è** (verificato nel codice):
- **Scene:** `enum Scene { Menu, Start, Map }` in `Application`, 26 usi di `scene_`; `game_started_` dice se c'è una partita.
- **Menu principale:** `game::MainMenu` (8 voci, tra cui *Multigiocatore* e *Mod* segnaposto) e `src/app/menu_ui.cpp` (1.073 righe), disegnato a mano con 10 colori locali, icone disegnate nel codice, pagine Opzioni, Carica, Enciclopedia (con un *Glossario* «in sviluppo»), Crediti, conferma d'uscita fatta a mano.
- **Pausa:** non esiste. Esc (a mappa libera), F10 e l'ingranaggio della barra aprono il menu principale (`open_menu`); da lì Esc o F10 tornano alla partita. Il calendario si ferma perché la simulazione avanza solo nella scena `Map`.
- **Opzioni:** 9 righe in memoria; la pagina dice «non vengono ancora salvate su disco»; la riga *Volume* è un segnaposto. Le risoluzioni sono 1366×768, 1600×900, 1920×1080.
- **Sfondo del menu:** `assets/ui/main_menu/background.jpg`, autore e licenza da confermare, escluso dalla distribuzione dalla 2.2.
- **Strumenti di sviluppo:** E (editor), F3 (dati), F8 (galleria), modi 3–6 attivi per chiunque; F7 e `--rmlui` solo con `--developer` (2.2b). `--debug` oggi apre soltanto il pannello F3.
- **Salvataggio rapido:** F5 (`save_game`, cartella `SDL_GetPrefPath/saves`).
- **Componenti** `src/ui` (2.2b, 2.2C): contesto, livelli, modali, `confirm`, pulsanti, schede, liste, pannelli, icone, scorciatoie, scala.

## 2. Architettura

```
Application
 ├─ Shell            scena (MainMenu, Start, Game) + pila delle pagine e dei livelli sovrapposti
 │                    (Options, Load, Encyclopedia, Credits, Pause, QuitConfirm, AbandonConfirm)
 ├─ Preferences      file preferences.json nella cartella delle preferenze di SDL: caricamento, convalida, salvataggio atomico
 ├─ ui::Context      un solo contesto per il menu e per la partita (stessi token, stessa scala)
 └─ ui::Shortcuts    comandi; ambito Sviluppo per gli strumenti tecnici
```

- **`Shell`** (`src/app/shell.*`) è logica pura, senza SDL, provata nei test. Decide le transizioni:
  - Menu → Opzioni → Indietro → Menu;
  - Partita → Pausa → Opzioni → Indietro → Pausa;
  - Pausa → Riprendi → Partita;
  - Pausa → Abbandona → conferma → Menu.
- **La simulazione avanza** solo quando la scena è la partita e la pila è vuota.
- **Scene:**
  - **MainMenuScene:** `menu_ui.cpp` riscritto sui componenti;
  - **StartScene:** `start_ui.cpp` invariato, è della 2.13;
  - **GameScene:** il codice della mappa, più il livello di pausa.

## 3. File coinvolti

| Area | File |
|---|---|
| Shell e preferenze (nuovi) | `src/app/shell.*`, `src/app/preferences.*` |
| Menu | `src/app/menu_ui.cpp` (riscritto), `src/game/main_menu.*` (6 voci, icone semantiche, disposizione in unità logiche) |
| Partita | `src/app/application.*` (scena, pausa, preferenze, F10/Esc/ingranaggio), `src/app/ui_components.cpp`, `src/app/hud_ui.cpp` |
| Comandi | `src/app/commands.cpp` (ambito Sviluppo per E, F3, F8, F7, 3–6) |
| Opzioni da riga di comando | `src/app/options.*` (`--debug` = modalità sviluppatore, `--developer` alias; `--preferences`, `--no-preferences`) |
| Componenti | `src/ui/components.*` (`toggle`, `choice`), `src/ui/icons.cpp` (icone del menu), `assets/ui/icons/lucide.json` |
| Test | `tests/test_shell.cpp` (nuovo), `tests/test_main_menu.cpp`, `tests/test_ui_components.cpp` |

## 4. Ordine

1. **B:** `Shell`, `Preferences`, test.
2. **C:** menu principale sui componenti, 6 voci, sfondo cartografico dalla mappa del gioco.
3. **D:** pausa sovrapposta: Riprendi, Salva (lo stesso salvataggio di F5), Opzioni, Abbandona con conferma.
4. **E:** preferenze persistenti, applicate all'avvio e a ogni modifica.
5. **F:** modalità sviluppatore.
6. **G:** prove nel gioco nascosto, schermate a 4 risoluzioni e 3 scale, misure, suite.
7. **H:** rapporto, roadmap, indici.

## 5. Rischi

| Rischio | Mitigazione |
|---|---|
| Gli script archiviati usano `scene menu`, `menu open …`, `menu nation`, `menu start` | I comandi restano, con lo stesso significato |
| Prove automatiche che scrivono le preferenze dell'utente | Le esecuzioni con `--screenshot`, `--editor-script` o `--hidden` non leggono né scrivono le preferenze, salvo `--preferences FILE` |
| `std::filesystem::rename` su un file esistente in Windows | Provato nei test: sostituzione atomica |
| Cambiare `--debug` | Resta compatibile: apre ancora il pannello F3, in più abilita la modalità sviluppatore |
| Sfondo | La mappa del gioco (dati del progetto, licenze già registrate), nessuna immagine nuova |

## 6. Test previsti

- **Unitari:**
  - transizioni della `Shell`;
  - preferenze: assenti, valide, danneggiate, fuori intervallo, schema futuro, salvataggio e rilettura, cartella non scrivibile;
  - menu a 6 voci;
  - componenti `toggle` e `choice`;
  - comandi di sviluppo nell'ambito Sviluppo.
- **Nel gioco nascosto:**
  - avvio, nuova partita, pausa;
  - la simulazione ferma durante la pausa;
  - salvataggio, opzioni dalla pausa e ritorno;
  - abbandono confermato;
  - persistenza della scala dopo il riavvio;
  - strumenti nascosti senza `--debug`.
- **Schermate:** 1280×720, 1600×900, 1920×1080, 2560×1440; scale 85, 100 e 150%.
- **Suite complete:** CI e Release.
