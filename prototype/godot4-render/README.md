# AETERNUM — prototipo di resa in Godot 4

Un progetto Godot 4.7.2 separato dal gioco. Serve a decidere se adottare Godot
come motore grafico ([docs/godot4-evaluation.md](../../docs/godot4-evaluation.md)).
Il gioco C++ non viene toccato. Il prototipo **non simula nulla**: legge i dati
che la simulazione C++ del gioco esporta.

## Che cosa mostra

Europa e Mediterraneo, da −10° a 30° E e da 34° a 56° N:
- 639 province, 103 Stati e gli eserciti del 30 aprile 1444, dopo 120 giorni di
  simulazione;
- rilievo dalle quote reali ETOPO 2022, mare con la profondità reale;
- fiumi e laghi di Natural Earth;
- confini di provincia e di Stato vettoriali;
- nomi degli Stati e delle province;
- eserciti in miniatura 3D (i modelli del gioco) con stendardi a distanza;
- pannello della corte con il ritratto (segnaposto), pannello della provincia;
- barra delle modalità: politica, rilievo, economia, religione.

Comandi:
- muovere la mappa: WASD o frecce, oppure trascinare con il tasto destro o
  centrale;
- zoom: rotella, verso il cursore;
- scegliere una provincia: clic sinistro; Esc toglie la selezione;
- modalità: tasti 1–4 o i pulsanti a destra.

## Preparare e avviare

Dalla radice del repository:

```powershell
# 1. Godot 4.7.2, verificato con gli SHA-512 della release ufficiale
powershell -ExecutionPolicy Bypass -File prototype\godot4-render\tools\setup_godot.ps1
# 2. le quote ETOPO 2022 (estratti ERDDAP, vedi sotto) in prototype\godot4-render\.data\raw\
powershell -ExecutionPolicy Bypass -File prototype\godot4-render\tools\fetch_etopo.ps1
# 3. i dati della regione dal gioco (serve la build: aeternum_export e data\geo\build\world.aegeo)
build\ci\bin\aeternum_export.exe --root .
# 4. aprire il prototipo
prototype\godot4-render\.godot-bin\Godot_v4.7.2-stable_win64.exe --path prototype\godot4-render
```

**Misura automatica** (si chiude da sola): `-- --bench` dopo il percorso.

- Esegue un volo fisso in sei tappe, scrive i tempi di ogni fotogramma, la
  memoria e le chiamate di disegno in `artifacts/godot4-render/bench_<renderer>.json`
  e una schermata per tappa.
- Durante la misura il mouse è ignorato.
- Con `--rendering-method gl_compatibility` usa il renderer OpenGL 3.3.

## Dati e licenze

| Dato | Fonte | Licenza |
|---|---|---|
| Quote e fondali | NOAA NCEI, ETOPO 2022, 30″ o 60″, superficie dei ghiacci; estratti dal server ERDDAP `oceanwatch.pifsc.noaa.gov` (`ETOPO_2022_v1_30s`, `_60s`) | «The data may be used and redistributed for free» (attributo `license` del dataset); nessuna garanzia |
| Terre, laghi, fiumi | Natural Earth 1:10m 5.1.2, dal `world.aegeo` del gioco | pubblico dominio |
| Province, Stati, corti, eserciti | AETERNUM (`data/campaigns/world_1444`, simulazione) | come il progetto |
| Modelli degli eserciti | `assets/armies/models/*.glb`, generati da `aeternum_models` | come il codice del progetto |
| Font | IM FELL English e English SC di Igino Marini, `assets/fonts/` | SIL Open Font License 1.1 |
| Motore | Godot Engine 4.7.2 | MIT |

SHA-256 degli estratti usati per le misure del 28 ottobre 2026. Il server li
rigenera a ogni richiesta: un nuovo download può differire byte per byte, per
esempio nei decimali, pur con gli stessi dati.

| File | SHA-256 |
|---|---|
| `etopo30_w.asc` | `5e829723b44ad5298702a682deb878e2a7a5530cf2cb338eda7d21433a567b98` |
| `etopo30_e.asc` | `cf83a76e2353b505ea7f62f94c520c7944495a7afb7cc15d6e6f7c2655246d69` |
| `etopo_w.asc` | `a1c4b5d88df87274659e64778307bb1013dea2ce8817ce10a4d588f318d79335` |
| `etopo_e.asc` | `68ad8ad687bce46ec03683efa3c38f52b9a59fbe0a7183bc198e03a8ca727366` |

I dati generati (`data/`, `.data/`) e il motore (`.godot-bin/`) non sono nel
repository: vedi `.gitignore`.

## Opzioni diagnostiche della misura

`-- --bench --off=terrain,water,borders,labels,detail,armies,shadows,fog,ui`
spegne le parti elencate. Serve a misurare quanto costa ciascuna.
`-- --ssao` accende l'occlusione ambientale nel Forward+, spenta per
impostazione predefinita.
