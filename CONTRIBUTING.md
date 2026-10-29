# Contribuire ad AETERNUM

Ogni contributo deve lasciare il progetto compilabile, testato e documentato.
Non dichiarare test superati senza averli eseguiti; non esporre funzioni
incomplete come se funzionassero.

## Ambiente

- Windows: `scripts\setup_toolchain.ps1` (toolchain portatile verificata), poi
  `scripts\build.ps1`.
- Linux: `scripts/build.sh` (CMake ≥ 3.25, Ninja, GCC ≥ 12 o Clang ≥ 15).
- I dati Natural Earth si scaricano e verificano con `scripts/fetch_natural_earth.*`;
  non vanno mai aggiunti al repository (`data/geo/raw/` e `data/geo/build/` sono ignorati).

## Prima di aprire una pull request

- `scripts/build.*` termina senza errori: compilazione, importazione, `ctest`,
  test di resa. Incolla il riepilogo nella PR.
- Ogni comportamento nuovo ha un test in `tests/`. La logica geografica e di
  gioco si testa senza finestra.
- Se cambi l'output dell'importatore incrementa `kImporterVersion`
  (`src/importer/pipeline.hpp`); se cambi il formato `.aegeo` incrementa
  `kWorldMapFormatVersion` e aggiorna `docs/geodata.md`.
- Compila senza avvisi nel codice del progetto (`cmake --preset ci` li tratta
  come errori).
- Aggiorna `CHANGELOG.md` e la documentazione toccata.
- Modifiche visive: allega screenshot (`aeternum --screenshot file.bmp --view LON,LAT,PPD`).

## Regole del codice

- C++20, nessuna eccezione che attraversi i moduli di dati: i caricatori
  restituiscono `std::optional` e registrano i problemi in `geo::IssueLog`.
- Solo `src/render` e `src/app` usano OpenGL e SDL.
- I livelli restano separati: la geografia non contiene proprietari, le
  campagne non contengono geometrie, i confini moderni non diventano mai confini storici.
- Nessun valore di gioco o storico nel codice: va nei file di `data/`.
- Nomi: tipi `PascalCase`, funzioni e variabili `snake_case`, membri privati
  con `_` finale; commenti che spiegano il *perché*.

## Dati, fonti e licenze

Regole complete in [docs/data-sources-and-licensing.md](docs/data-sources-and-licensing.md).

- Ogni fonte, geografica o storica, sta nel registro `data/sources/registry.json`
  con licenza citata testualmente (`license.evidence`) e stato esplicito.
  Gratuito o pubblico non vuol dire compatibile.
- Ogni dato storico o di gioco ha una dichiarazione di provenienza in
  `data/provenance/` che cita le fonti del registro, con una citazione precisa.
  Distingui fatti attestati, interpretazioni, stime, scelte di gioco e dati
  sconosciuti; ciò che non è noto resta `unknown`, non si inventa.
- Se le fonti divergono, registra le alternative e spiega la scelta in `rationale`.
- Registra solo il tuo passaggio di revisione (`github:<utente>`). Un dato
  diventa `verified` solo quando lo approva un'altra persona.
- Per le pull request sui dati usa il modello `historical_data.md`
  (`?template=historical_data.md`).
- `aeternum_validate` deve terminare senza errori; gli avvisi vanno letti e,
  se riguardano licenze o giudizi storici, discussi nella PR.
- Non copiare dati, geometrie o testi da giochi commerciali o da fonti
  `verified_incompatible` / `excluded`.
- Nuovi dataset geografici: aggiungili anche al manifest di download con il loro hash.
- Confini delle province: segui il flusso di [docs/provinces.md](docs/provinces.md)
  (QGIS, `record-edits`, `review`). `aeternum_provinces validate` e
  `check-verified` devono terminare senza errori bloccanti (codice di uscita 0
  o 3); non modificare a mano una geometria `verified` senza registrare la
  modifica.
- Dopo ogni modifica alle province segui la procedura di
  [docs/topology.md §7](docs/topology.md): validazione incrementale
  (`validate --provinces ID` o tasto **V** nell'editor), validazione completa,
  importazione, nuova validazione; allega `validate.md` alla PR. Non usare
  `repair --apply` per far sparire segnalazioni che richiedono una scelta.

## Licenza

Contribuendo accetti che il contributo sia distribuito con licenza MIT
(`LICENSE`). Contribuisci solo materiale di cui hai i diritti.

## Condotta

Vale il [Codice di condotta](CODE_OF_CONDUCT.md).
