# Validazione esterna

Questi strumenti leggono ciò che la simulazione esporta e non decidono nulla. Il gioco non ne dipende, e non riproducono la logica del motore: leggono i risultati e il suo grafo.

## Preparazione

```powershell
scripts\setup_validation_env.ps1
```

Installa Python 3.13.3, NetworkX 3.6.1 e OR-Tools 9.15.6755 in `.toolchain\python`, ignorata da Git. Occupa circa 280 MB.

## Esportare da una corsa

```powershell
build\release\bin\aeternum_sim.exe run --seed 1444 --days 7300 --logistics-report l_e452_1444.json --logistics-graph graph.json --logistics-snapshots --war-report e452_1444.json
```

| Opzione | Cosa scrive |
|---|---|
| `--logistics-report FILE` | Fame per territorio e attività, mesi a corto, decisioni d'assedio, contatori dell'IA |
| `--logistics-snapshots` | Aggiunge una fotografia annuale del mondo. Serve a NetworkX e OR-Tools |
| `--logistics-graph FILE` | Il grafo di terra e 200 percorsi del motore per il confronto |
| `--war-report FILE` | Ogni guerra, con l'esito; per `scripts/war_report.js` |
| `--without-e452` | Regole di E4.5.1, da confrontare sullo stesso seed |
| `--without-e451` | Regole di E4.5 |
| `--without-war` | Regole di E4.4.1 |

Le opzioni di rapporto non cambiano il checksum.

## Analizzare

Con `PY = .toolchain\python\python.exe`:

```powershell
$PY tools\validation\hunger_report.py CARTELLA e451,e452 --md fame.md
$PY tools\validation\logistics_network.py graph.json l_e452_1444.json
$PY tools\validation\supply_flow.py graph.json l_e452_1444.json
$PY tools\validation\supply_flow.py --example
node scripts\war_report.js CARTELLA e45,e451,e452 --md durate.md
```

`hunger_report.py` vuole `l_<configurazione>_<seed>.json` nella stessa cartella, e confronta solo i seed presenti per entrambe. `supply_flow.py` e `logistics_network.py` richiedono un rapporto con `--logistics-snapshots`.

## Verificare gli strumenti

```powershell
$PY tools\validation\test_tools.py
```

`logistics_network.py` controlla da solo che le distanze coincidano con quelle del motore e lo dice nel campo `engine_paths`.

## Esperimenti di E4.5.2

| Voce | Valore |
|---|---|
| Seed, 20 anni | 1444, 7, 99, 2, 3, 5, 11, 13, 17, 23 (`--days 7300`) |
| Seed, 50 anni | 1444, 7, 99, 2, 3 (`--days 18250`) |
| Analisi di rete e flussi | Seed 1444 e 7, 20 anni |
| Codice | Commit `68796ca` più le modifiche non ancora registrate; verificare con i checksum |
| Parametri | `data/rules/military.json`, `diplomacy.json`, `dynasty.json` del repository |
| Dataset esterni | Nessuno |
| Checksum 20 anni, E4.5.2 | 1444 `b15095c9c25d6e52`, 7 `366f456c3503251e`, 99 `ec48bb46aed26137` |

**Limiti.** `supply_flow.py` ignora la capacità delle strade, per mancanza di dati: dà un limite superiore. Le fotografie leggono le scorte dopo le requisizioni del mese. Eseguire i test del gioco uno alla volta: in parallelo condividono file temporanei e danno falsi fallimenti.
