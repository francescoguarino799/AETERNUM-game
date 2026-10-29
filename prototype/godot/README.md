# Prototipo Godot (milestone 1)

Prima versione di AETERNUM (0.1.0), costruita con Godot 4.7.2: mappa
dimostrativa stilizzata, tempo, bilancio mensile, salvataggi, 69 test.

Dalla fase 2 il gioco usa il motore C++ alla radice del repository. Questo
prototipo resta per riferimento: contiene regole già specificate e testate
(calendario, economia, formato dei salvataggi) da portare nel motore.

```powershell
powershell -ExecutionPolicy Bypass -File tools\setup_godot.ps1
powershell -ExecutionPolicy Bypass -File tools\check.ps1
.godot-bin\Godot_v4.7.2-stable_win64.exe --path .
```

Documentazione del prototipo in `docs/` di questa cartella.
