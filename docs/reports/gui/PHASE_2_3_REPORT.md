# Fase 2.3: Application Shell & Main Menu, rapporto

9 novembre 2026. Piano: [PHASE_2_3_IMPLEMENTATION_PLAN.md](PHASE_2_3_IMPLEMENTATION_PLAN.md). Documentazione d'uso:
[docs/main-menu.md](../../main-menu.md), [docs/interface.md](../../interface.md), [docs/editor.md](../../editor.md).

**Esito: completata con riserve** (sezione 13). Tutto il lavoro è locale su `main`, senza commit né push.

## 1. Architettura realizzata

```
Application
 ├─ Shell (src/app/shell.*)            scena: Menu, Start, Map + pila delle pagine:
 │                                      Options, Load, Encyclopedia, Credits, QuitConfirm, Pause, AbandonConfirm
 ├─ Preferences (src/app/preferences.*) preferences.json: lettura, convalida per campo, schema, scrittura atomica
 ├─ ui::Context (src/ui)                uno solo per menu, pagine, pausa e partita: stessi token, stessa scala
 └─ ui::Shortcuts (src/app/commands.cpp) comandi; ambito Developer per gli strumenti tecnici
```

- **`Shell`** è logica pura (nessun SDL), provata da `tests/test_shell.cpp`. Sostituisce lo `Scene scene_` di
  `Application`, il flag `game_started_` e `game::MainMenu::quit`.
  - Decide dove si può aprire una pagina (la pausa solo su una partita, l'abbandono solo sulla pausa, le opzioni sul
    menu o sulla pausa).
  - Decide dove porta «Indietro»: le opzioni aperte dalla pausa tornano alla pausa.
  - `simulation_runs()` è vero solo nella partita con la pila vuota. È l'unica condizione con cui il ciclo principale
    fa avanzare il calendario (`Application::step_simulation`, usato anche dal comando di script `tick`).
- **Disegno.** Il menu, le sue pagine e la pausa sono disegnati con i componenti delle fasi 2.2b e 2.2C:
  - `ui::panel`, `ui::button`, `ui::confirm`, `begin_modal`/`end_modal`, `ui::tab_bar`, `ui::list`, `begin_scroll`;
  - l'icona del registro semantico, la cornice ornamentale, i tooltip informativi, la scala unica.
- **Nuovi componenti in `src/ui`**, con i loro test:
  - `ui::toggle` (attivo/disattivo, con lo stato scritto accanto);
  - `ui::choice` (un valore fra due frecce).
- **Correzione in `src/ui`.** Una modale aperta sopra un'altra nello stesso fotogramma ora la copre per intero.
  - Prima i testi della prima comparivano sopra la seconda, perché dentro un livello il canvas disegna i testi dopo
    le forme.
  - Ora `begin_modal` accoda un comando `Flush` (test `UiModal.ModalOverModalCoversItsText`).
  - Il difetto è emerso nelle schermate a 1280×720 al 150% (opzioni sopra la pausa).
- **Scene.** MainMenuScene = `menu_ui.cpp` riscritto; StartScene = `start_ui.cpp` invariato (il ridisegno è della
  2.13), che ora entra ed esce dalla scena attraverso la `Shell`; GameScene = la mappa con la pausa sovrapposta.

## 2. Scene implementate

| Transizione | Come | Prova |
|---|---|---|
| Avvio → Menu | senza opzioni di vista | schermata `--screenshot` senza script |
| Menu → Nuova partita (selezione) → Partita | voce, poi «Gioca» (`start_campaign`) | `s23_scenes.txt`: `expect-shell nuova partita`, poi `partita` |
| Nuova partita → Indietro → Menu | `close_start_screen` | `s23_menu.txt` |
| Menu → Carica → Partita | clic sul salvataggio (`load_game`) | `s23_scenes.txt` (il salvataggio fatto dalla pausa ricaricato al 9 gennaio 1444) |
| Partita → Pausa → Riprendi | Esc, F10, ingranaggio | `s23_pause.txt`, `s23_scenes.txt` |
| Partita → Pausa → Opzioni → Indietro → Pausa | `page.back` o Esc | `s23_pause.txt` |
| Partita → Pausa → Abbandona → conferma → Menu | `ui::confirm` | `s23_pause.txt`, `s23_scenes.txt` |
| Menu → Esci → conferma → fine del processo | `ui::confirm` | `s23_scenes.txt`: senza `--screenshot` il gioco si chiude da solo («exit from the main menu», risorse rilasciate) |

## 3. Menu principale

- **Sei voci reali**: Nuova partita, Carica partita, Opzioni, Enciclopedia, Crediti, Esci. Multigiocatore e Mod sono
  stati tolti; nessun testo «in sviluppo» (anche il Glossario dell'enciclopedia, che lo diceva, non c'è più).
- **Icone semantiche** (`game.new`, `game.load`, `app.options`, `app.encyclopedia`, `app.credits`, `app.quit`):
  - 9 icone Lucide aggiunte dalla stessa release 0.460.0, con lo stesso archivio verificato;
  - le 15 esistenti rigenerate identiche (controllato).
- **Tooltip.** Ogni voce ha un suggerimento che dice che cosa fa.
- **Disposizione.** È in unità logiche (`game::layout_menu_column`): colonna a sinistra, titolo AETERNUM in IM FELL a
  48, voci a 46, 38 o 30 secondo l'altezza, pagine a destra.
  - Quando la finestra è troppo stretta, la pagina copre la colonna.
  - La colonna non è mai più stretta del titolo: si allarga, invece di ridurre il carattere.
- **Animazioni.** Comparsa e arrivo delle voci in funzione del tempo reale; lo sfondo deriva lentamente. Tutto è
  spento con «Animazioni dell'interfaccia» disattivata.
- **Tastiera.** La prima freccia mostra il focus; su e giù lo spostano di una voce, Invio apre, Esc chiude o chiede di
  uscire.
  - Difetto trovato e corretto durante le prove: la freccia scorreva tutta la colonna in un fotogramma.
- **Sfondo**: vedi la sezione 7, «Problemi risolti».

## 4. Menu di pausa

- **Apertura**: Esc (quando sulla mappa non c'è più nulla da chiudere), F10 e l'ingranaggio della barra superiore.
  Prima aprivano il menu principale.
- **Forma**: una finestra modale a sinistra, nello stesso linguaggio del menu. La mappa resta visibile sotto il velo.
- **Input**: nessun clic, rotella o tasto arriva alla mappa, alla barra o ai comandi del gioco.
  - `handle()` manda ogni evento ai componenti e, se non lo prendono, a `pause_handle`.
- **Riprendi.** Riprende la stessa simulazione: nulla viene ricreato. L'orologio resta com'era (velocità, pausa
  dell'orologio).
- **Salva.** È lo stesso salvataggio di F5 (`quick_save`, estratto dal comando `game.save`): stesso nome con data e ora,
  stessa cartella, stesso formato.
  - L'esito compare sotto le voci, in verde o in rosso, con il motivo quando c'è.
- **Opzioni**: la stessa pagina del menu, come finestra sopra la pausa; «Indietro» o Esc tornano alla pausa.
- **Abbandona**: `ui::confirm` con il testo richiesto. Dopo la conferma si torna al menu principale; nessun
  salvataggio viene toccato (lo prova `s23_scenes.txt`, che ricarica il file dopo l'abbandono).

## 5. Preferenze

| Gruppo | Valori |
|---|---|
| Schermo | finestra o schermo intero; dimensione 1280×720, 1366×768, 1600×900, 1920×1080, 2560×1440; sincronizzazione verticale |
| Interfaccia | scala 85, 90, 95, 100, 105, 110, 115, 120, 130, 140, 150% (`ui::UiScale`, predefinita 100); nomi degli Stati; stemmi; fiumi; animazioni |
| Partita | salvataggio automatico: disattivato, ogni mese, ogni 6 mesi, ogni anno |

- Nessun volume: il gioco non ha audio.
- Ogni modifica si applica subito e si salva; nessuna richiede il riavvio, e la pagina lo dice.
- La pagina dice anche dove sono salvate le opzioni, o perché non lo sono (esecuzione automatica, cartella non
  disponibile, file di una versione più recente).
- I passi della scala sono quelli dei token: un test controlla che `ui_scale_choices()`, `ui::UiScale::default_steps()`
  e `scale.user_steps` coincidano.

## 6. Persistenza

`preferences.json` in `SDL_GetPrefPath("AETERNUM", "AETERNUM")` (su questo PC `%APPDATA%\AETERNUM\AETERNUM\`, la stessa
cartella dei salvataggi), schema versione 1, scritto con nlohmann/json (già nel progetto: nessuna dipendenza nuova).

| Caso | Comportamento | Prova unitaria | Prova nel gioco |
|---|---|---|---|
| Primo avvio, file assente | valori predefiniti | `MissingFileGivesTheDefaults` | `preferences_run1.log` («not found, defaults») |
| File valido | letto | `SaveAndReadBack` | `preferences_run2.log` |
| File danneggiato | predefiniti, file spostato in `.damaged`, riscritto pulito al primo salvataggio | `DamagedFileGivesDefaultsAndIsKeptAside`, `NotAnObjectIsDamaged` | `preferences_damaged.log` |
| Valori fuori intervallo o del tipo sbagliato | quel valore al predefinito, gli altri restano | `OneInvalidValueDoesNotLoseTheOthers`, `ValidationOfEachRange` | `preferences_invalid.log` (scala 300 e stemmi «no» sostituiti; 1280×720, fiumi spenti, salvataggio ogni 6 mesi mantenuti) |
| Schema più recente | letti i valori noti, file non sovrascritto | `NewerSchemaIsReadButNotOverwritten` | `preferences_newer.log` (scala 120%, file identico dopo una modifica) |
| Schema assente | letto come versione 1, con un avviso | `MissingSchemaIsReadAsVersionOne` | — |
| Scrittura | `preferences.json.tmp` poi rinomina; nessun `.tmp` lasciato; sostituisce il file esistente | `SaveAndReadBack`, `SaveReplacesAnExistingFile` | — |
| Cartella non disponibile | nessun arresto; la pagina dice che non sono salvate | `FolderNotAvailableDoesNotThrow` | `preferences_no_folder.log` |
| Riavvio | scala 110%, fiumi e animazioni spenti, finestra 1366×768 ritrovati al secondo avvio | — | `preferences_run1.log`, `preferences_run2.log` (finestra del secondo avvio: 1366×768, senza `--size`) |

La riga di comando prevale per quell'esecuzione (`--size`, `--no-vsync`, `--ui-scale`, `--no-state-labels`,
`--no-emblems`). Le esecuzioni automatiche non toccano il file del giocatore, salvo `--preferences FILE`; tutte le prove
di questa fase hanno usato file temporanei.

## 7. Modalità sviluppatore

- `--debug` attiva la modalità sviluppatore e apre il pannello F3 all'avvio, come prima.
- `--developer`, usato dagli script della 2.2b, resta come alias: stessa modalità, F3 chiuso all'avvio, così le
  schermate di quegli script non cambiano.
- E, F3, F8, F7 e i modi 3–6 sono nell'ambito `Developer` della tabella dei comandi. Senza la modalità quei tasti non
  corrispondono a nulla, l'aiuto F1 non li elenca e il selettore delle mappe non li ha mai offerti.
- Il codice degli strumenti e il prototipo RmlUi (spento per difetto) non sono cambiati.

Prova nel gioco con tasti veri (`s23_dev.txt`, `logs/dev_mode_*.log`), una provincia selezionata (Venezia) prima di E:

| Tasto | Senza flag | `--debug` | `--developer` |
|---|---|---|---|
| F3 | nulla | chiude il pannello aperto all'avvio | apre il pannello |
| F8 (tre volte) | nulla | galleria aperta, seconda pagina, chiusa | uguale |
| 3, 4, 5, 6 | nulla (resta il modo d'avvio) | province, revisione, diagnostica, mari | uguale |
| F7 | nulla | prototipo RmlUi acceso | uguale |
| E | nulla | editor su Venezia | uguale |

## 8. File modificati

| Tipo | File |
|---|---|
| Nuovi | `src/app/shell.{hpp,cpp}`, `src/app/preferences.{hpp,cpp}`, `tests/test_shell.cpp`, questo rapporto e il piano, `artifacts/phase-2.3/{README.md,screens/,scripts/,logs/}` |
| Riscritti | `src/app/menu_ui.cpp`, `src/game/main_menu.{hpp,cpp}` (le funzioni sui dati delle pagine invariate), `docs/main-menu.md` |
| Modificati | `src/app/application.{hpp,cpp}` (scene, pausa, preferenze, `step_simulation`, aiuto F1 dalla tabella), `editor_mode.cpp` (comandi di script), `commands.cpp`, `options.{hpp,cpp}`, `ui_components.cpp`, `hud_ui.cpp` (ingranaggio → pausa), `start_ui.cpp`, `politics_ui.cpp`, `rml_prototype.cpp`, `src/app/CMakeLists.txt`, `tests/CMakeLists.txt` |
| Libreria `src/ui` | `components.{hpp,cpp}` (`toggle`, `choice`), `context.{hpp,cpp}` (`Flush` fra modali), `icons.cpp` (10 icone semantiche) |
| Asset | `assets/ui/icons/lucide.json` (24 icone) |
| Test | `tests/test_main_menu.cpp`, `test_options.cpp`, `test_ui_components.cpp` |
| Documenti | `docs/interface.md`, `docs/editor.md`, `docs/main-menu.md`, `ROADMAP.md`, `ASSETS_LICENSES.md` |

Non toccati: `src/sim` (nessun file più recente dell'inizio della fase), le regole del gioco, i rapporti 2.2B e 2.2C, i
binari congelati, `assets/ui/main_menu/background.jpg`.

## 9. Test

Suite complete, eseguite in sequenza sul codice definitivo dopo una build pulita di entrambe le configurazioni
(`artifacts/phase-2.3/logs/suite_ci.txt`, `suite_release.txt`):

| Configurazione | Test | Superati | Saltati | Falliti | Tempo (reale / CPU) |
|---|---:|---:|---:|---:|---|
| CI (avvisi come errori) | 1.384 | 1.383 | 1 | 0 | 530 s / 485 s |
| Release | 1.384 | 1.383 | 1 | 0 | 552 s / 478 s |

Prima della fase: 1.354 (1.353 + 1 saltato). I 30 test in più sono di questa fase.

Test nuovi o riscritti:

- `Shell.*` (12): transizioni, pagine ammesse, Esc, pausa e calendario, abbandono, uscita.
- `Preferences.*` (12): i casi della sezione 6.
- `MainMenu.*` (4 nuovi, 4 invariati): sei voci senza segnaposto, voci della pausa, colonna a 7 formati × 3 scale con
  il titolo che non sborda, animazione in funzione del tempo.
- `Options.*` (2 nuovi): `--debug` e l'alias; preferenze e valori dati sulla riga di comando.
- `UiShortcuts.GameCommandTableIsCompleteAndConflictFree` (aggiornato): i tasti di sviluppo solo nell'ambito
  Developer, mai sotto una modale.
- `UiScale.PreferenceChoicesAreTheTokenSteps`, `UiComponents.ToggleChangesAndSaysItsState`,
  `UiComponents.ChoiceStepsThroughItsValues`, `UiModal.ModalOverModalCoversItsText`.

Prove nel gioco (finestra nascosta, eventi veri attraverso `handle()`, asserzioni `expect-shell` ed `expect-date`):

| Script | Asserzioni | Esito |
|---|---:|---|
| `s23_pause.txt` | 15 | tutte superate |
| `s23_menu.txt` | 16 | tutte superate |
| `s23_scenes.txt` | 10 | tutte superate; processo uscito da solo dopo «Esci» confermato |
| `s23_dev.txt` × 3 | stato stampato a ogni tasto | come nella tabella della sezione 7 |
| `s23_prefs1/2.txt` + 4 file preparati | stato stampato | come nella tabella della sezione 6 |

Il calendario, in `logs/pause.log`: in partita è passato dal 1° gennaio al 16 marzo 1444 in 1,5 s (velocità 5). In
pausa è rimasto al 16 marzo per 2 s, e anche nelle opzioni sopra la pausa. Dopo «Riprendi» è ripartito fino al 30
maggio. Le date esatte dipendono dal tempo reale di ogni esecuzione.

Il test saltato è `Grib.ReadsARealEra5FileWhenOneIsGiven`: **saltato** perché `AETERNUM_GRIB_SAMPLE` non è impostata,
come nelle fasi precedenti.

## 10. Prestazioni

`bench 300` a 1920×1080, finestra nascosta, `--no-vsync`, sul codice definitivo (`artifacts/phase-2.3/bench_ci.log`,
`bench_release.log`; script `s23_bench.txt`). Tempo del fotogramma fra due `glFinish`, in ms:

| Scena | CI media / p95 | Release media / p95 | Riproduzione dei componenti, media (Release) | Memoria privata |
|---|---|---|---:|---:|
| partita | 48,1 / 61,6 | 50,0 / 55,1 | 0,020 | 765 MB |
| partita + pausa | 51,0 / 63,5 | 52,4 / 57,7 | 0,138 | 771 MB |
| partita + pausa + opzioni | 60,9 / 82,6 | 55,3 / 63,7 | 0,822 | 777 MB |
| menu | 25,4 / 30,2 | 25,4 / 29,7 | non misurata (riserva 4) | 779 MB |
| menu + opzioni | 26,3 / 31,2 | 26,6 / 32,4 | non misurata | 766 MB |
| menu + enciclopedia | 26,1 / 30,9 | 27,2 / 32,4 | non misurata | 768 MB |

- **Pausa.** Aggiunge circa 2,5–3 ms al fotogramma della partita. Le opzioni sopra la pausa aggiungono circa 3 ms in
  Release (in CI il p95 è più alto e più rumoroso).
- **Menu.** Con la mappa fisica di sfondo costa circa metà del fotogramma della partita (meno livelli disegnati).
- **Ripetibilità.** Una prima misura, sul codice di poco precedente, aveva dato 44–47 ms per la partita: su questo PC
  le misure variano di qualche millisecondo da un'esecuzione all'altra.
- **Contesto.** Sono tempi con il PC impegnato; la memoria non cresce aprendo e chiudendo pause e pagine.
- **Confronto.** Nessun confronto con la 2.2C a parità di scena: la scena misurata qui è diversa.

## 11. Screenshot

`artifacts/phase-2.3/screens/`: 84 immagini, 1280×720, 1600×900, 1920×1080, 2560×1440 alle scale 85, 100 e 150%; viste
pausa, opzioni dalla pausa, conferma di abbandono, menu, opzioni, enciclopedia, conferma d'uscita. Riviste a mano
soprattutto ai due estremi (1280×720 al 150%: 853×480 unità; 2560×1440 all'85%). Problemi visti e corretti in questa
fase, poi ricontrollati sulle schermate rifatte:

- testi della pausa visibili sopra la finestra delle opzioni (sezione 1);
- titolo più largo della colonna a 1600×900 al 150%;
- «Indietro» troncato in «Indie…» al 150%;
- note delle opzioni troncate: ora vanno a capo e la riga cresce;
- nomi lunghi dell'elenco degli Stati troncati senza il nome intero: ora c'è il tooltip.

## 12. Problemi risolti

- F10, Esc e l'ingranaggio aprivano il menu principale dalla partita: ora aprono la pausa, e il menu principale non è
  più raggiungibile con una partita in corso se non abbandonandola.
- La simulazione si fermava «perché la scena era il menu»; ora c'è una regola sola e provata (`simulation_runs`).
- Sfondo di licenza incerta (`background.jpg`) non più caricato; al suo posto la mappa fisica del gioco
  (`ASSETS_LICENSES.md` aggiornato). Il file resta nel repository, escluso dalla distribuzione.
- Opzioni solo in memoria: ora persistenti.
- Strumenti di sviluppo raggiungibili da chiunque: ora solo con `--debug`.
- Aiuto F1 scritto a mano (citava E, F3, 1–6 a chiunque e «Esc/F10: menu»): ora generato dalla tabella dei comandi.
- Menu disegnato con 10 colori locali e icone disegnate nel codice: ora token, componenti e icone del registro.
- Bug dei componenti: modale sopra modale (sezione 1).

## 13. Riserve

1. **Nessuna verifica a una scala dello schermo reale diversa da 1.** Le schermate sono state fatte su questo PC con la
   finestra nascosta, con la scala del giocatore. Il comportamento su un display Windows al 150% non è stato provato
   (era già una riserva della 2.2C).
2. **Schermo intero e cambio della dimensione della finestra non sono stati provati visivamente.** Il codice usa
   `SDL_SetWindowFullscreen` e `SDL_SetWindowSize`, come il menu della 2.9. La preferenza della dimensione è provata
   (finestra del secondo avvio 1366×768), lo schermo intero no: le prove girano con la finestra nascosta.
3. **Il clic sul salvataggio automatico, nella prova del doppio avvio, non è andato a segno.** La riga, a 110%, era
   fuori dalla vista scorrevole e lo script ha cliccato un punto tagliato. Il valore del salvataggio automatico è
   provato da `preferences_invalid.log` (6 mesi letti e mantenuti) e dai test unitari.
4. **Il valore «components replay» nella scena del menu non è misurato.** Il contatore si aggiorna solo in `draw_hud`:
   nel menu il numero stampato da `bench` è quello dell'ultimo fotogramma della mappa.
5. **Il primo Esc con il focus da tastiera visibile nasconde il focus invece di chiudere la pagina.** È la regola 6 del
   contesto della 2.2b: un secondo Esc chiude. Non è stato cambiato.
6. **Dopo «Abbandona» la simulazione abbandonata resta in memoria** (non è una partita, l'orologio è fermo).
   - Serve come campagna dell'enciclopedia finché «Nuova partita» o «Carica» non la sostituiscono.
   - L'enciclopedia mostra quindi gli Stati com'erano alla data dell'abbandono.
7. **Le esecuzioni con `--skip-menu` (strumenti e script) partono ancora nel modo «Province».** È il valore predefinito
   di `--mode`, invariato. Il giocatore che passa dal menu entra nella mappa politica.
8. **Le fonti delle immagini del terreno usate dallo sfondo** (ETOPO, WorldCover, Köppen-Geiger) restano da approvare
   prima di un rilascio, come per la mappa stessa (`ASSETS_LICENSES.md`).
9. **La cartella `artifacts/phase-2.3/` conteneva già le prove della vecchia «Fase 2.3» delle province.** Non sono
   state toccate; le prove nuove sono in sottocartelle e un README spiega la coesistenza.

## 14. Funzionalità rinviate

Come da brief: barra superiore e HUD (2.5), mappa (2.4), pannelli (2.6–2.9), salvataggi con nome e gestione dei file
(2.13), ridisegno della schermata di selezione (2.13), rimappatura dei tasti e audio (2.14), integrazione totale (2.15).
Il contatore della CPU dei componenti nel menu (riserva 4) e una prova dello schermo intero su una finestra visibile
(riserva 2) sono piccoli lavori lasciati alla 2.4 o a una verifica manuale.

## 15. Criteri di completamento

| Criterio | Stato |
|---|---|
| Application Shell riorganizzato | sì (`Shell`) |
| Scene distinte | sì |
| Transizioni tra scene funzionanti | sì (sezione 2, provate) |
| Main Menu completo | sì |
| Nessun pulsante segnaposto | sì |
| Multiplayer e Mods rimossi dal menu | sì |
| Nuova partita collegata al flusso esistente | sì |
| Caricamento collegato al flusso esistente | sì |
| Crediti funzionanti | sì |
| Uscita con Confirm | sì |
| Sfondo del menu con licenza risolta | sì, con la mappa del gioco; le fonti del terreno restano da approvare come per la mappa (riserva 8) |
| Menu di pausa indipendente dal menu principale | sì |
| Riprendi funzionante | sì |
| Salvataggio rapido funzionante | sì |
| Opzioni accessibili durante la partita | sì |
| Abbandona con conferma | sì |
| Simulazione sospesa durante la pausa | sì (provata con il calendario) |
| Preferenze salvate su disco | sì |
| Preferenze ripristinate al riavvio | sì |
| Scala UI persistente | sì |
| Modalità sviluppatore isolata | sì |
| RmlUi non attivo per difetto | sì |
| UI Foundation 2.2B/2.2C riutilizzata | sì (più due componenti e una correzione in `src/ui`) |
| Nessuna regressione delle azioni esistenti | suite complete verdi; azioni della mappa invariate |
| Nessuna modifica alle meccaniche di simulazione | sì (`src/sim` non toccato) |
| Suite CI superata | sì (1.383 + 1 saltato) |
| Suite Release superata | sì (1.383 + 1 saltato) |
| Screenshot alle quattro risoluzioni | sì (84, anche a 3 scale) |
| Documentazione aggiornata | sì |
| Revisione visiva superata | fatta da me sulle schermate, con 5 difetti trovati e corretti; manca una revisione su finestra visibile, a schermo intero e su un display con scala di sistema diversa (riserve 1 e 2) |
