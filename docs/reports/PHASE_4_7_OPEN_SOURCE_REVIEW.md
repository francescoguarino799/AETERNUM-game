# Fase 4.7: revisione dei progetti open source

Data: 14 dicembre 2026. Scopo: vedere come altri giochi di strategia risolvono
la scelta della nazione sulla mappa (picking, evidenziazione, camera, elenco,
avvio) prima di scrivere la versione di AETERNUM.

Metodo: clone superficiale in una cartella temporanea fuori dal repository,
lettura della licenza (file LICENSE, COPYRIGHT, intestazioni), lettura dei file
elencati sotto. Nessun file è stato copiato nel repository.

Classi usate: **riusato** (codice copiato), **adattato** (codice copiato e
modificato), **algoritmo reimplementato** (idea riscritta da zero),
**riferimento architetturale**, **non usato**.

## Riepilogo

| Progetto | Licenza | Esito |
|---|---|---|
| OpenGS | MIT | algoritmo reimplementato (impulso della selezione); riferimento architetturale (camera smorzata, picking per colore) |
| OpenVic | MIT | riferimento architetturale |
| gs-map-editor | MIT | non usato |
| Age-Of-History-Of-Conquest | GPL-3.0 | solo studio; due comportamenti riscritti da zero |

**Codice esterno riusato o adattato: nessuno.** Registro:
[THIRD_PARTY_COMPONENTS.md](../THIRD_PARTY_COMPONENTS.md).

## 1. OpenGS

- Fonte: https://github.com/Thomas-Holtvedt/opengs, commit 8cf999c (26 novembre 2026).
- Licenza: MIT, © 2025 Thomas-Holtvedt. Verificata nel file LICENSE.
- Tecnologia: Godot 4 / GDScript, shader Godot.
- File letti: `map/map.gd`, `map/map_highlight.gd`, `map/map_shaders/jfa.glsl`,
  `map2d.gdshader`, `core/utils/camera_controller.gd`,
  `core/utils/pva_calculator.gd`, `country_label.gd`.

| Elemento | Come funziona lì | Decisione per AETERNUM | Classe |
|---|---|---|---|
| Picking per colore | legge il pixel della mappa delle province sotto il cursore e lo cerca in una tabella colore→provincia | AETERNUM ha geometria vettoriale e già un indice spaziale (`MapQuery::pick`, 2.13): resta quello | riferimento architetturale |
| Evidenziazione | passa allo shader la provincia/nazione evidenziata e la colora | AETERNUM ha già `set_territory_highlight` (contorno oro): aggiunta solo una velatura chiara del territorio (`territory_wash`) | riferimento architetturale |
| Impulso della selezione | `pulse_selection` anima con un tween lo spessore del bordo | riscritto: `territory_pulse` allarga il contorno del 90% e torna normale in 0,6 s dopo la scelta | algoritmo reimplementato |
| Bordi JFA/SDF | jump flooding in compute shader GLSL 450 per bordi a distanza | non adottato: richiede compute shader, AETERNUM usa OpenGL 3.3; i bordi sono già vettoriali | non usato |
| Camera | zoom e spostamento smorzati con dimezzamento esponenziale | la camera di AETERNUM (`zoom_at` che tiene fermo il punto sotto il cursore) basta per la schermata; nessun cambiamento | riferimento architetturale |
| Etichette dei paesi | etichetta curva per paese | AETERNUM ha già il suo sistema di nomi | non usato |

## 2. OpenVic

- Fonte: https://github.com/OpenVicProject/OpenVic, commit 76cde68 (11 dicembre 2026).
- Licenza: MIT, © 2023 OpenVicProject. Il file COPYRIGHT indica il logo come
  CC-BY-SA-4.0 e le dipendenze gli (MIT) e godot-cpp (MIT). Verificata.
- Tecnologia: Godot 4 + simulazione in C++ separata.
- File letti: `LobbyMenu.gd`, `ProvinceIndexSampler.gdshaderinc`, `MapView.gd`.

| Elemento | Come funziona lì | Decisione | Classe |
|---|---|---|---|
| Lobby | date di partenza («bookmark») più elenco dei salvataggi nella stessa schermata | conferma l'impostazione già scelta (catalogo 4.6 + nazioni + salvataggi in schede) | riferimento architetturale |
| Indice delle province su GPU | texture con l'indice della provincia, letta nello shader | non necessario: picking su CPU già sotto il millisecondo | non usato |
| Segnali hover/clic | la vista emette segnali, la simulazione non conosce la mappa | stesso principio in AETERNUM: `game::CountrySelection` e `classify_pick` non dipendono da SDL/OpenGL | riferimento architetturale |

## 3. gs-map-editor

- Fonte: https://github.com/OneBogdan01/gs-map-editor, commit 77fbbdd (19 gennaio 2026).
- Licenza: MIT, © 2025 Bogdan Mocanu. Verificata.
- File letti: `src/source/camera_controller.cpp`, `demo/shaders/generate_borders.glsl`.

| Elemento | Decisione | Classe |
|---|---|---|
| Camera C++ | nulla di nuovo rispetto alla camera di AETERNUM | non usato |
| Bordi da texture (confronto dei 4 vicini) | serve per mappe raster; AETERNUM disegna bordi vettoriali | non usato |
| Shader HQX per bordi morbidi | il README dice che viene da OpenGS; l'origine dell'algoritmo HQX (spesso LGPL) non è chiara: escluso | non usato |
| Immagini di esempio (`color_lookup_map.png` e simili) | potrebbero derivare dalla mappa di un gioco commerciale: rischio di licenza, escluse | non usato |

## 4. Age-Of-History-Of-Conquest

- Fonte: https://github.com/exgg1453/Age-Of-History-Of-Conquest, commit 1281c98 (16 agosto 2026).
- Licenza: **GPL-3.0**. Nessun codice può entrare in AETERNUM. Letti solo per
  capire il comportamento: `ui/MapScreen.java`, `map/MapCameraController.java`.

| Comportamento osservato | Decisione | Classe |
|---|---|---|
| Elenco dei paesi ordinato per nome, con numero di province e colore | AETERNUM aveva già nome e colore; aggiunti numero di province nella riga e ordinamento «Per territorio», scritti da zero (`StartFilter::Sort`) | algoritmo reimplementato (da comportamento, nessun codice letto riusato) |
| Un tocco sul paese avvia subito la partita | **rifiutato**: il brief chiede conferma esplicita; in AETERNUM il clic evidenzia e solo «Gioca» conferma | non usato |
| Camera centrata sulla capitale | AETERNUM centra sulla capitale o sulla prima provincia (già dalla 2.13) | non usato |

## Rischi e cose non verificate

- Le licenze sono state lette nei file del repository al commit indicato; non
  è stata verificata la storia delle licenze nei commit precedenti.
- La provenienza dello shader HQX di gs-map-editor resta da chiarire; non serve
  ad AETERNUM.
- Nessun asset (immagini, font, loghi) di questi progetti è stato usato.
