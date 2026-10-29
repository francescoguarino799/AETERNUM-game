# Architettura

Questo documento descrive come è organizzato il codice di AETERNUM e perché.
Vale per la versione 0.1.0 (milestone 1).

## Livelli

```
              ┌──────────────────────────────┐
              │ UI  (src/ui, scenes/)         │  mappa, pannelli, input
              └──────────────┬───────────────┘
                             │ legge lo stato, chiama metodi pubblici
┌────────────────────────────▼────────────────────────────────┐
│ Simulation Core (src/core)                                   │
│   GameSession · Simulation · TimeController · Economy · Money│
│   GameDate                                                   │
└───────┬──────────────────────┬───────────────────────┬──────┘
        │                      │                       │
┌───────▼───────┐   ┌──────────▼─────────┐   ┌─────────▼────────┐
│ World Model   │   │ Game Rules         │   │ Persistence      │
│ (src/world)   │   │ (src/rules)        │   │ (src/persistence)│
│ Province,     │   │ GameRules          │   │ SaveGame         │
│ Nation,       │   │ ← data/rules/*.json│   │ → user://saves   │
│ WorldState,   │   └────────────────────┘   └──────────────────┘
│ MapGeometry   │
└───────▲───────┘
        │ costruito da
┌───────┴─────────────────────────┐
│ Historical Data (src/data)      │
│ ScenarioLoader, JsonDocument    │
│ ← data/scenarios, data/maps     │
└─────────────────────────────────┘
```

Regole di dipendenza:

- `src/core`, `src/world`, `src/rules`, `src/data`, `src/persistence` **non** usano
  nodi della scena, `Control`, `Camera2D` o risorse grafiche. Sono `RefCounted`
  e si testano senza avviare la scena principale (`tests/run_tests.gd`).
- `src/ui` dipende dal core, mai il contrario. L'unico punto che collega le due
  parti è `src/ui/main.gd` (composition root).
- Le regole numeriche stanno in `data/rules/*.json`; i contenuti storici in
  `data/scenarios/` e `data/maps/`. Il codice non contiene valori di scenario.
- Nessuna dipendenza circolare: `world` non conosce `core`; `core` usa `world`
  e `rules`; `persistence` usa `core` e `data`.

## Flusso di una partita

1. `GameSession.create(scenario_id)` carica le regole (`GameRules.load_from_dir`)
   e lo scenario (`ScenarioLoader.load_scenario`), che valida i dati e costruisce
   la geometria della mappa (`MapGeometry.build`).
2. La UI mostra la scelta della nazione; il giocatore sceglie un tag.
3. A ogni frame `TimeController.consume(delta)` converte il tempo reale in
   giorni interi; `Simulation.advance_days(n)` avanza il calendario.
4. Il primo giorno di ogni mese `Economy.settle_month` applica entrate e uscite
   a **tutte** le nazioni con la stessa formula: il giocatore non ha regole speciali.
5. `SaveGame.write` salva solo lo stato mutabile; `SaveGame.read` ricarica lo
   scenario e applica lo stato salvato sopra di esso.

## Decisioni

| Decisione | Motivo |
|---|---|
| Godot **4.7.2-stable** bloccato (`tools/godot_version.txt`) | Build riproducibili; `Logger` (4.5+) serve al test runner. Aggiornare il motore è una PR dedicata. |
| Renderer *Compatibility* | Il gioco è 2D; funziona anche su GPU modeste e in CI. |
| GDScript tipizzato obbligatorio | `debug/gdscript/warnings/untyped_declaration = error` in `project.godot`: il codice non tipizzato non compila. |
| Forme delle province derivate da un punto (Voronoi ritagliato sulla costa) | Chi crea mappe modifica un punto per provincia; adiacenze e confini sono calcolati e non possono contraddire il disegno. Vedi `MapGeometry`. |
| Denaro in **millesimi di ducato interi** (`Money`) | I float non sopravvivono esattamente a un giro JSON in Godot; con interi i salvataggi sono esatti e la partita continua identica dopo un caricamento (test `test_loaded_game_continues_identically`). |
| Calendario gregoriano prolettico con anni bisestili | Semplice, verificabile, corretto per gran parte del periodo. Le date giuliane non sono convertite. |
| Salvataggi con solo stato mutabile | File piccoli; le correzioni ai dati statici valgono anche per salvataggi vecchi. Richiede che lo scenario esista ancora. |
| Test runner interno (`tests/`) invece di un addon | Nessuna dipendenza esterna. Gli errori del motore durante un test lo fanno fallire. |
| Documentazione in italiano, codice e messaggi di errore tecnici in inglese | La documentazione segue la lingua del progetto; identificatori e log restano leggibili da contributori internazionali. |

## Prestazioni

La mappa dimostrativa ha 46 province: il calcolo Voronoi (O(n²) per massa di
terra) e il disegno completo in un solo `_draw()` costano meno di un millisecondo.
Prima di mappe con migliaia di province servono:

- un indice spaziale per `WorldState.province_at` e per la costruzione dei confini;
- mesh per provincia memorizzate e ricolorate via shader invece di ridisegnare tutto;
- geometria precalcolata e messa in cache (oggi viene ricalcolata a ogni caricamento).

La simulazione giornaliera non itera sulle province: lo fa solo il saldo mensile.
