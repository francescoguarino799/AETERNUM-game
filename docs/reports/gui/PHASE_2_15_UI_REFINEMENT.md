# Fase 2.15 — Rifinitura dell'interfaccia

Le decisioni sui candidati A01–A10 della 2.14 (`artifacts/phase-2.14/art_direction_candidates.md`) e sugli elementi trovati
nelle schermate di questa fase. Una regola: **cambiare solo ciò che una schermata reale mostra sbagliato**; il resto si
tiene con un perché.

## 1. Cambiato

### U01 — L'ornamento solo sulle finestre (A08) · REFINE

- **Prima.** `ui::panel` e `ui::side_panel` chiamavano `ornament_frame`: doppia linea e losanghe d'oro su ogni pannello.
  Nella schermata del pannello della nazione accanto al pannello dell'esercito le cornici erano quattro, tutte uguali.
- **Dopo.** I pannelli hanno un filo d'oro al 60 % (`ctx.frame` con `border.hairline`). L'ornamento resta su:
  - le finestre (`Context::begin_modal`: pausa, domande, salva, carica);
  - i documenti (`frame_box`).
- **File.** `src/ui/components.cpp`. Il test `UiFrameNineSlice.PanelsUseTheOrnamentWhenThereIsOne` è sostituito da
  `OnlyModalWindowsUseTheOrnament`: un pannello ha 0 parti d'immagine, una finestra 8 (`tests/test_ui_components.cpp`).
- **Prove.** `after/*_08_army_panel.png`, `*_11_nation_panel.png` (filo), `*_12_pause.png` (ornamento).

### U02 — «Continua» non usa più l'orologio della mappa dell'evoluzione · REPLACE

Vedi `PHASE_2_15_ICONOGRAPHY.md`. `src/ui/icons.cpp`, una riga.

### U03 — Scena dell'assedio solo da vicino · REBUILD della regola

Vedi `PHASE_2_15_CARTOGRAPHY.md`, C01. `src/app/miniature_ui.cpp`, una riga.

## 2. Tenuto, con il perché

| Id | Elemento | Decisione | Perché |
|---|---|---|---|
| A03 | Menu principale: colonna con spazio sopra le voci | **KEEP** | composizione della 2.3 (titolo al 38 % dell'altezza): lo spazio separa il titolo dalle scelte; la mappa fisica dietro è il gioco stesso, non un'illustrazione di riempimento |
| A04 | Insegna provvisoria ripetuta | **KEEP** | onestà sulle fonti (`PHASE_2_15_HERALDRY_FLAGS.md`) |
| A05 | «Consigliati»: otto riquadri uguali con stemma e sigla | **KEEP, rinviato** | sono riquadri di scelta rapida accanto alla lista completa con i nomi; trasformarli in lista duplicherebbe la lista. Da rivedere se un test con giocatori mostra che la sigla non basta |
| A06 | Interruttori «Attivo/Disattivo» | **KEEP** | il controllo è chiaro, accessibile da tastiera e con la parola oltre alla posizione (2.14); un interruttore «d'epoca» (sigillo, leva) sarebbe decorazione che rallenta la lettura delle opzioni |
| A09 | Barra della mappa nella selezione della nazione | **KEEP** | `PHASE_2_15_ICONOGRAPHY.md`, sezione 4 |
| A10 | Anteprime dei salvataggi 320×180 | **KEEP** | mostrano la regione del giocatore; la cornice è il filo del pannello che le contiene |
| — | Barra superiore, colonna di sinistra, selettore delle mappe | **KEEP** | stesso linguaggio dal 2.5; nessun problema nelle schermate a quattro dimensioni |
| — | Raggi (3, 6, 10), ombre | **KEEP** | nessuna ombra morbida, raggi piccoli: già conformi a `PHASE_2_15_ART_DIRECTION.md` |

## 3. Aperto

| Id | Elemento | Gravità | Perché non ora |
|---|---|---|---|
| C01b | Città assediata da vicino copre il nome della provincia | media | tocca la scala delle miniature |
| C04 | Miniature degli eserciti dense a zoom mondiale | media | tocca il disegno degli eserciti |
| V14, V15, V16 (2.14) | testo piccolo dell'origine del simbolo; «Nessun fatto · non documentato»; scheda Scenari doppia | bassa | invariati, ancora aperti |
