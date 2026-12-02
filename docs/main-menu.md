# Menu principale, pausa e preferenze

Il guscio dell'applicazione (fase 2.3 del redesign della GUI, rapporto in
[reports/gui/PHASE_2_3_REPORT.md](reports/gui/PHASE_2_3_REPORT.md); il menu era nato
nella fase 2.9 della roadmap del gioco). Il gioco si apre sul menu principale; la
schermata di selezione e la partita sono le altre scene dello stesso ciclo. Non c'è
un secondo ciclo né una seconda inizializzazione di SDL o OpenGL.

## Separazione

| Parte | Dove |
|---|---|
| Scene e pila delle pagine: che cosa è aperto, dove porta «Indietro», quando corre il calendario (logica pura, testata) | `src/app/shell.*`, `tests/test_shell.cpp` |
| Preferenze: lettura, convalida, scrittura atomica (logica pura, testata) | `src/app/preferences.*`, `tests/test_shell.cpp` |
| Voci del menu e della pausa, disposizione della colonna in unità logiche, animazione, link, crediti, scenari | `src/game/main_menu.*`, `tests/test_main_menu.cpp` |
| Disegno con i componenti (`src/ui`), eventi, pagine, opzioni, comandi di script | `src/app/menu_ui.cpp` |
| Scena e ciclo principale, caricamento della campagna (unico) | `src/app/application.cpp` (`load_campaign_data`, `step_simulation`) |
| Versione | `project(VERSION)` nel `CMakeLists.txt` principale → `version.hpp` generato (`src/app/version.hpp.in`) |
| Link | `data/config/links.json` |

## Scene e navigazione

```
menu ── opzioni | carica | enciclopedia | crediti | conferma uscita      (una pagina alla volta)
nuova partita                                                            (schermata di selezione, start-screen.md)
partita ── pausa ── opzioni | conferma abbandono
```

- Menu → Opzioni → Indietro → Menu.
- Partita → Pausa → Opzioni → Indietro → Pausa.
- Partita → Pausa → Riprendi → Partita (la stessa simulazione: nulla viene ricreato).
- Partita → Pausa → Abbandona → conferma → Menu (nessun salvataggio toccato).
- Il calendario avanza solo nella partita con nulla aperto sopra (`Shell::simulation_runs`).

Esc chiude ciò che è in cima: una pagina, la domanda, la pausa; sul menu senza pagine chiede di uscire. Se il focus da
tastiera è visibile, il primo Esc lo nasconde (regola 6 del contesto dei componenti). Nella partita Esc chiude prima
ciò che è aperto sulla mappa, poi apre la pausa; F10 e l'ingranaggio la aprono sempre.

## Avvio

- Senza opzioni il gioco apre il menu.
- `--view`, `--select`, `--mode`, `--edit`, `--editor-script` descrivono una vista della mappa e la aprono direttamente
  (`--skip-menu` fa lo stesso): è una partita in corso, con la sua pausa.
- `--debug` attiva la modalità sviluppatore ([interface.md](interface.md)); `--developer` è il suo alias.

## Menu principale

| Voce | Che cosa fa davvero |
|---|---|
| Nuova partita | fase 2.13: prima la pagina degli scenari (con la mappa vera di ciascuno), poi «Scegli la nazione» apre la schermata di selezione ([start-screen.md](start-screen.md)); «Gioca» avvia con `start_campaign()`, lo stesso loader dell'avvio. «Indietro» dalle nazioni torna agli scenari. |
| Carica partita | fase 2.13: i salvataggi reali con anteprima, ricerca, ordine (più recenti, scenario, nazione) e filtro (manuali, automatici); i file non caricabili restano visibili, in fondo, con la causa ([PHASE_2_13_LOAD_SYSTEM.md](reports/gui/PHASE_2_13_LOAD_SYSTEM.md)). |
| Continua | fase 2.13: riprende il salvataggio valido più recente; spenta, con il motivo, se non ce n'è uno. Mai un file danneggiato perché è il più recente. |
| Scenari | fase 2.13: la stessa pagina degli scenari, aperta per consultarli; «Scegli la nazione» porta alla nuova partita ([PHASE_2_13_SCENARIO_SELECTION.md](reports/gui/PHASE_2_13_SCENARIO_SELECTION.md)). |
| Opzioni | la pagina delle opzioni, uguale a quella della pausa (sotto). |
| Enciclopedia | due schede: gli Stati dello scenario caricato (stemma, dati, fonti, stato di verifica) e le fonti dei dati del registro con licenza, uso e revisione. Nessun glossario: il progetto non ne ha. |
| Crediti | `THIRD_PARTY.md` (librerie, font, strumenti), le fonti in uso del registro, il numero di immagini araldiche, l'origine dello sfondo, le icone. Nessun nome di collaboratore: il repository non ne contiene. |
| Esci | chiede conferma (`ui::confirm`); «Esci» chiude il ciclo e il distruttore rilascia texture, font e renderer prima del contesto GL. |

Multigiocatore e Mod non ci sono più: erano segnaposto di funzioni inesistenti.

Mouse: passaggio, clic; le voci hanno un suggerimento che dice che cosa fanno. Tastiera: la prima freccia (o Invio)
mostra il focus sulla prima voce, poi su e giù lo spostano e Invio apre; Tab percorre gli elementi della pagina.

## Disposizione

In unità logiche dell'interfaccia (pixel della finestra divisi per la scala unica, `ui::UiScale`): la stessa
disposizione serve ogni finestra e ogni scala, e 1280×720 al 150% sono 853×480 unità. Una colonna a sinistra (27% della
larghezza, tra 300 e 420 unità, mai più stretta del titolo) porta il titolo AETERNUM (IM FELL, 48), una riga sotto, un
filetto d'oro, le voci (alte 46, 38 o 30 secondo l'altezza della finestra) e la versione. Le pagine si aprono a destra
della colonna; quando la finestra è troppo stretta per entrambe, la pagina copre la colonna. I testi non si rimpiccioliscono
per entrare: le note vanno a capo, le pagine lunghe scorrono. Test: `ColumnFitsEveryResolutionAndScale` (4 risoluzioni di
riferimento e altre 3, alle scale 85, 100 e 150%).

## Animazioni

Dipendono dal tempo reale, non dai fotogrammi (`game::MenuAnimation`, test `AnimationDependsOnTimeNotFrames`): la colonna
e il titolo appaiono in 0,6 s, le voci arrivano una dopo l'altra (0,06 s di ritardo, 0,35 s ciascuna) scivolando di poche
unità. Lo sfondo si sposta lentamente di qualche grado verso est e verso ovest (90 s per un ciclo). Con «Animazioni
dell'interfaccia» spenta tutto è subito al suo posto e lo sfondo sta fermo.

## Sfondo

La mappa fisica del gioco, Europa e Mediterraneo, disegnata dal renderer della mappa con una camera propria (non tocca la
vista della partita) e coperta da un velo del colore primario dei token. Nessuna immagine esterna: le immagini del terreno
sono quelle della mappa di gioco ([ASSETS_LICENSES.md](../ASSETS_LICENSES.md)). Il vecchio `assets/ui/main_menu/background.jpg`
(autore e licenza non dichiarati) non viene più caricato; il file resta nel repository, escluso dalla distribuzione.

## Pausa e opzioni

Il menu di pausa e la modalità sviluppatore sono descritti in [interface.md](interface.md).

| Opzione | Valori | Si applica |
|---|---|---|
| Modalità | Finestra, Schermo intero | subito (`SDL_SetWindowFullscreen`) |
| Dimensione della finestra | 1280×720, 1366×768, 1600×900, 1920×1080, 2560×1440 (spenta a schermo intero) | subito |
| Sincronizzazione verticale | attiva, disattiva | subito (`SDL_GL_SetSwapInterval`) |
| Scala dell'interfaccia | 85, 90, 95, 100, 105, 110, 115, 120, 130, 140, 150% | subito, su tutti i componenti |
| Nomi degli Stati, stemmi, fiumi | attivi, disattivi | subito |
| Riduci animazioni (fase 2.14; era «Animazioni dell'interfaccia», la stessa preferenza al contrario) | attivo, disattivo | subito |
| Salvataggio automatico | disattivato, ogni mese, ogni 6 mesi, ogni anno (fase 2.13: a rotazione su `autosave-1..3.json`) | subito |
| Audio (fase 2.14): volume generale, interfaccia, gioco, musica, ambiente; silenzia tutto, la musica, gli effetti | 0–100% a passi di 10; attivo, disattivo | subito, anche in partita ([PHASE_2_14_AUDIO.md](reports/gui/PHASE_2_14_AUDIO.md)) |

Nessuna opzione richiede di riavviare il gioco; la pagina lo dice e dice dove sono salvate (o perché non lo sono).

## Preferenze

`preferences.json` nella cartella delle preferenze di SDL (`SDL_GetPrefPath("AETERNUM", "AETERNUM")`), mai nella cartella
del gioco. Schema versione 1:

```json
{
  "schema": 1,
  "display": { "fullscreen": false, "width": 1600, "height": 900, "vsync": true },
  "interface": { "ui_scale_percent": 100, "map_names": true, "emblems": true, "rivers": true, "animations": true },
  "game": { "autosave_months": 12 }
}
```

- Letto prima di aprire la finestra; ogni modifica dalla pagina delle opzioni lo riscrive.
- File assente: valori predefiniti (il primo avvio).
- File non leggibile come JSON o non un oggetto: valori predefiniti; il file è spostato in `preferences.json.damaged` e il
  successivo salvataggio ne scrive uno pulito.
- Un valore non valido (tipo sbagliato, fuori intervallo, scala che non è un passo, dimensione impossibile) torna al suo
  predefinito da solo, con un avviso nel log; gli altri restano. Larghezza e altezza vanno insieme.
- Chiavi o sezioni mancanti: predefiniti senza avviso (un file di una versione precedente).
- Schema più recente: si leggono i valori conosciuti; il file non viene sovrascritto.
- Scrittura atomica: `preferences.json.tmp`, poi rinomina sopra il file. Cartella non disponibile: nessun arresto, la pagina
  dice che le opzioni non sono salvate.
- Quello che dà la riga di comando (`--size`, `--no-vsync`, `--ui-scale`, `--no-state-labels`, `--no-emblems`) vale per
  quella esecuzione e prevale sul file.
- `--preferences FILE` usa un altro file; `--no-preferences` non legge né scrive. Le esecuzioni automatiche
  (`--screenshot`, `--editor-script`, `--hidden`, `--frames`) non toccano il file del giocatore, salvo `--preferences`.

## Link

`data/config/links.json` contiene Discord, GitHub e sito ufficiale. Oggi sono vuoti, perché il progetto non ha indirizzi
pubblici: in quel caso non vengono mostrati. Un indirizzo che non comincia con `http://` o `https://` è ignorato con un
avviso. Si aprono con `SDL_OpenURL`.

## Comandi di script

Per l'automazione (`--editor-script`, [editor.md](editor.md)):

- `scene menu|map`; `menu open main|new_game|load|options|encyclopedia|credits|quit`, `menu focus N`, `menu activate`,
  `menu back`, `menu quit` (solo con la domanda aperta), `menu scenario N`, `menu nation TAG|none`, `menu start` (anche
  nella schermata di selezione), `menu option RIGA VALORE` (0 modalità, 1 dimensione, 2 vsync, 3 nomi, 4 stemmi, 5 fiumi,
  6 salvataggio automatico, 7 animazioni, 8 scala: per le scelte il valore è l'indice), `menu tab N`, `menu entry TAG`,
  `menu scroll N`;
- `pause-menu open|resume|save|options|abandon|confirm|back`;
- `shell`, `expect-shell TESTO`, `tick MS`, `mark-date`, `expect-date same|advanced`;
- `ui click ID` e `ui key TASTO` mandano eventi veri attraverso `handle()`: gli identificativi sono quelli delle voci
  (`menu.new`, `menu.options`, `pause.resume`, `pause.save`, …), dei controlli (`opt.ui.scale.next`, `opt.map.rivers`,
  …), di `page.back`, delle domande (`menu.quit.confirm`, `pause.abandon.cancel`, …).

Le prove della fase sono in `artifacts/phase-2.3/`.
