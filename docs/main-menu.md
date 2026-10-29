# Schermata iniziale e menu principale

Fase 2.9. Il gioco si apre sul menu principale; la mappa è la seconda scena
dello stesso ciclo (`Application::Scene`). Non c'è un secondo ciclo né una
seconda inizializzazione di SDL o OpenGL: il menu usa l'overlay del renderer
della mappa, i font IM FELL già presenti e le texture introdotte per gli stemmi
(Fase 2.8).

## Separazione

| Parte | Dove |
|---|---|
| Voci, layout per risoluzione, navigazione, animazioni, link, crediti, scenari (logica pura, testata) | `src/game/main_menu.*` |
| Disegno, eventi SDL, pagine, comandi di script | `src/app/menu_ui.cpp` |
| Scena e ciclo principale, caricamento della campagna (unico) | `src/app/application.cpp` (`load_campaign_data`) |
| Versione | `project(VERSION)` nel `CMakeLists.txt` principale → `version.hpp` generato (`src/app/version.hpp.in`) |
| Link in basso a destra | `data/config/links.json` |
| Sfondo | `assets/ui/main_menu/background.jpg` + `background.json` |

## Avvio

- Senza opzioni il gioco apre il menu.
- `--view`, `--select`, `--mode`, `--edit`, `--editor-script` descrivono una vista
  della mappa e la aprono direttamente; `--skip-menu` fa lo stesso senza altro.
  Così benchmark, screenshot ed editor continuano a funzionare.
- Dalla mappa, **F10** riapre il menu.

## Voci

| Voce | Che cosa fa davvero |
|---|---|
| Nuova Partita | apre la schermata di selezione ([start-screen.md](start-screen.md)): scenari, tutte le nazioni con ricerca e filtri, mappa interattiva, salvataggi; «Gioca» avvia con `start_campaign()`, lo stesso loader dell'avvio (validazione compresa). |
| Carica Partita | elenca i salvataggi reali (Stato, data di gioco, scenario, data del salvataggio, file danneggiati con il motivo) e carica quello scelto ([simulation.md](simulation.md)). |
| Multigiocatore | dichiara che la rete non esiste: nessun collegamento tentato. |
| Opzioni | salvataggio automatico, schermo intero o finestra (`SDL_SetWindowFullscreen`), dimensione della finestra (1366×768, 1600×900, 1920×1080), sincronizzazione verticale, nomi degli Stati, stemmi e fiumi sulla mappa: applicati subito al motore. Il volume è indicato come non disponibile (non c'è audio). Le impostazioni non sono ancora salvate su disco. |
| Enciclopedia | Stati della campagna caricata (dati, stemma, fonti, stato di verifica), fonti del registro con licenza e stato di revisione; il glossario è dichiarato in sviluppo. |
| Mod | dichiara che non esiste un sistema di mod. |
| Crediti | legge `THIRD_PARTY.md` (librerie, font, strumenti, immagini dell'interfaccia), le fonti in uso del registro, il numero di immagini araldiche e la provenienza dello sfondo. Nessun nome di collaboratore: il repository non ne contiene. |
| Esci | chiede conferma; «Esci» chiude il ciclo e il distruttore rilascia texture, font e renderer prima del contesto GL. |

Tastiera: frecce su/giù, Invio o Spazio, Esc o Backspace (indietro; sul menu
chiede di uscire). In una pagina le frecce agiscono sulla pagina, PagSu/PagGiù
scorrono. Mouse: passaggio (evidenzia), clic, rotella. Il controller non è
supportato: il progetto non inizializza il sottosistema gamepad di SDL.
Nessun suono: il progetto non ha audio.

## Layout e risoluzioni

Tutto è progettato su una griglia 1920×1080 e scalato con il minore dei due
rapporti, mai sotto la soglia che tiene le voci a 16 px. Logo e voci sono
ancorati in alto a sinistra, la versione in basso a sinistra, i link in basso a
destra; le pagine si aprono a destra del logo e del menu, senza coprirli. Lo
sfondo occupa l'intera altezza, ancorato a destra e mai deformato: su schermi
stretti se ne taglia la parte sinistra, su schermi larghi si allarga il muro
scuro, che sfuma nell'immagine.

## Animazioni

Tutte dipendono dal tempo reale, non dai fotogrammi (`game::MenuAnimation`,
test `AnimationDependsOnTimeNotFrames`): il menu appare in 0,7 s, le voci
arrivano una dopo l'altra (0,08 s di ritardo, 0,45 s ciascuna), l'evidenziazione
e l'apertura delle pagine seguono un'attenuazione esponenziale che dà lo stesso
risultato a 30 o a 300 fps.

## Sfondo

`assets/ui/main_menu/background.jpg` (JPEG o PNG, qualsiasi dimensione; il quinto
sinistro dovrebbe essere scuro, perché sfuma nel muro dietro il menu). Il file
attuale è un ritaglio del panorama dell'immagine di riferimento fornita per la
Fase 2.9: il menu, il logo, le scritte e le icone disegnate nella reference sono
esclusi dal ritaglio, perché il menu vero è disegnato dal gioco. Autore e licenza
dell'immagine non sono dichiarati (`background.json`, `status: to_confirm`):
vanno confermati prima di distribuire il gioco. Se il file manca o non si
legge, il menu compare sul fondo scuro e il motivo è scritto nel log.

## Link

`data/config/links.json` contiene Discord, GitHub e sito ufficiale. Oggi sono
vuoti, perché il progetto non ha indirizzi pubblici: in quel caso i pulsanti non
vengono disegnati. Un indirizzo che non comincia con `http://` o `https://` è
ignorato con un avviso. I link si aprono con `SDL_OpenURL`.

## Comandi di script

Per l'automazione (`--editor-script`, [editor.md](editor.md)): `scene menu|map`,
`menu open new_game|load|multiplayer|options|encyclopedia|mods|credits|quit|main`,
`menu focus N`, `menu activate`, `menu back`, `menu quit` (solo con la domanda
aperta), `menu scenario N`, `menu nation TAG|none`, `menu start` (anche nella schermata di
selezione, dove passano per le sue stesse funzioni; i suoi comandi `start ...` sono in
[start-screen.md](start-screen.md)),
`menu option RIGA DELTA` (riga 7: animazioni dell'interfaccia, 8: volume), `menu tab N`, `menu entry TAG`, `menu scroll N`.
Passano per gli stessi percorsi di tasti e clic. Esempio completo:
`artifacts/phase-2.9/sessione_verifica.txt`.
