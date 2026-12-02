# Fase 2.12.2 — Heraldic Identity Reconstruction & Visual Consistency: audit iniziale

## Stato all'inizio

30 novembre 2026: `main` a `68796ca`, 436 voci in `git status`. Sono il lavoro conservato delle fasi precedenti, 2.12.1
compresa. Nessun processo del gioco aperto. Rapporti 2.10–2.12.1 riletti; i numeri sono stati rimisurati.

| Voce | All'inizio (misurato) |
|---|---|
| Nazioni della campagna | 300 |
| Con almeno un simbolo | 130 |
| Senza simbolo (insegna provvisoria) | 170, di cui 37 in Europa |
| Immagini (nazioni della campagna) | 158; 159 nel registro con Grande Perm |
| Classi A / B / C / D | 3 / 50 / 17 / 88 |
| Decisioni umane | 0 |
| Immagini non caricate dal gioco | 0 |
| Origine dichiarata (documento d'epoca o disegno) | **non registrata**: mancava un campo |
| Emblemi a tratti neri su fondo trasparente | 4 quasi invisibili sul fondo scuro dell'interfaccia (mon e tamga) |

## Strumenti disponibili

- **Generatore di immagini**: non disponibile (connettore disconnesso).
- **Rasterizzatore SVG** nel progetto: nessuno. Per i disegni del progetto è stato scritto `scripts/heraldry/design.js`,
  che scrive SVG e PNG dalla stessa geometria, senza dipendenze nuove; il gioco carica solo PNG, come prima.
- **Rete**: Wikipedia e Commons raggiungibili. L'API di Wikipedia limita la frequenza, quindi le pagine sono state
  scaricate una volta con pause di 9 s.

## Lacune trovate

1. **Origine dell'immagine non dichiarata.** Il registro non distingueva una riproduzione di un documento d'epoca
   (stemmario, sigillo) da un disegno moderno.
2. **Stati europei con armi documentate ma senza immagine.** Per esempio Borbone, Orléans, Monaco e Zurigo: la ricerca
   della 2.10 non aveva trovato i file.
3. **Emblemi e sigilli poco visibili** sul fondo scuro.
4. **Grandi armi illeggibili in piccolo**: Borgogna.
5. **Provenienza debole**: Valacchia, che su Commons indica Pinterest come fonte.

L'audit nazione per nazione è in [PHASE_2_12_2_HERALDRY_AUDIT.md](PHASE_2_12_2_HERALDRY_AUDIT.md) e
`data/heraldry/heraldry_audit.md`.

## File coinvolti

| Area | File |
|---|---|
| Strumenti | `scripts/heraldry/{build,review,review_inventory,commons}.js`, `flag_sheet.ps1`; nuovi `design.js`, `heraldry_audit.js` |
| Dati | `data/heraldry/heraldry.json` e file generati; nuovi `visual_audit.json`, `heraldry_audit.{json,md}` |
| Immagini | nuove: `assets/heraldry/{borbone,orleans,monaco,zurigo,vallese,san_marino}/coat_of_arms.*`, `{holstein,ormond,kosaca}/coat_of_arms-dynastic.png` |
| Codice | `src/heraldry/heraldry.{hpp,cpp}`, `src/game/emblems.{hpp,cpp}`, `src/ui/components.{hpp,cpp}`, `src/app/{application.hpp,application.cpp,ui_components,province_ui,left_panels,menu_ui,politics_ui}.cpp` |
| Test | `tests/test_heraldry.cpp`, `tests/test_heraldry_symbols.cpp` |

Nessuna modifica a `src/sim/` né ai salvataggi.
