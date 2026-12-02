# Fase 2.13 — Migrazioni

## 1. Il meccanismo, già esistente

`migrate()` in `src/sim/save.cpp` porta un JSON di formato N al formato attuale un passo alla volta (1 → 2, 2 → 3, …,
25 → 26). Ogni passo:
- ha una versione di partenza e una di arrivo;
- è un codice deterministico sul JSON, senza caso e senza orologio;
- dichiara con un commento che cosa aggiunge e perché un dato assente significa «nessuno».

La fase 2.13 lo usa così com'è e aggiunge il passo 26 → 27. I passi precedenti sono descritti in
[docs/simulation.md](../../simulation.md#salvataggi-fase-32) e coperti dai loro test (`Save.FormatOneIsMigrated`,
`LandWarfare.SavesOfFormatThreeBecomeInfantry`, `War451Save.AFormat25SaveReadsAsNoneOfIt`, …).

## 2. 26 → 27

| Campo | Valore dopo la migrazione | Motivo |
|---|---|---|
| `kind` | `auto` se `label` è «automatico», `script` se è «script», altrimenti `manual` | l'etichetta del formato 26 diceva già il tipo |
| `name` | l'etichetta, se non è una delle tre fisse; altrimenti vuoto | gli script potevano dare un nome come etichetta |
| `play_seconds` | -1 | non era registrato; l'interfaccia non mostra nulla invece di un tempo inventato |
| `integrity` | vuoto | un file scritto prima che esistesse non può essere verificato. Per questo non viene rifiutato: dal formato 27 in poi un'integrità vuota è invece un errore |

Nessun dato dello stato cambia: il checksum dello stato migrato è quello della partita salvata. I test lo verificano su una
copia convertita (`Format26IsMigratedInMemoryDeterministicallyAndTheFileIsKept`) e sulla fixture
(`TheFormat26FixtureLoads`).

## 3. Sicurezza delle migrazioni

- **Il file originale non viene mai riscritto.** La migrazione lavora su una copia in memoria del JSON letto e l'originale
  resta identico byte per byte; i test lo confrontano dopo ogni caricamento. Il file diventa di formato 27 solo se il
  giocatore salva di nuovo, con un altro nome o sostituendolo dopo la conferma.
- **Il risultato viene verificato prima di essere usato.** Una migrazione riuscita produce un JSON che passa per lo stesso
  caricamento transazionale di un file attuale: invarianti, riferimenti, scenario.
- **Se fallisce, niente cambia.** Un formato che nessuna versione ha scritto, o un passo mancante, restituisce l'errore; il
  file e la partita in corso restano come erano (`AFailedMigrationKeepsTheOriginal`).
- **Determinismo.** Due caricamenti dello stesso file danno lo stesso stato (stesso checksum) e gli stessi metadati.
- **L'avviso.** Un file convertito si carica con «salvataggio convertito dal formato 26 al formato 27», e la riga
  dell'elenco lo dice prima di caricarlo.

## 4. Fixture e salvataggi delle versioni precedenti

- **`tests/fixtures/saves/format26_demo_1444_VEN.json` è una fixture controllata**, non un salvataggio scritto da una
  versione precedente. È stata scritta dal codice di questa fase (scenario dimostrativo, Venezia, 31 gennaio 1444) e poi
  convertita alla forma del formato 26: senza i quattro campi nuovi, con `format` 26. Il `README.md` accanto lo dichiara.
  Il test verifica che si carichi, che lo stato ricostruito abbia il checksum registrato (la conversione non ha alterato
  nessun numero) e che il file resti identico.
- **Un salvataggio autentico della versione precedente esiste:** l'`autosave.json` del giocatore (formato 26, 21 MB). Non
  è nel repository e non è stato toccato. Una sua copia, nella cartella temporanea, è stata letta, migrata, caricata e
  salvata di nuovo in formato 27 senza errori ([PHASE_2_13_LOAD_SYSTEM.md](PHASE_2_13_LOAD_SYSTEM.md) § 7).
- **I formati da 1 a 25** sono coperti dai test esistenti, che li costruiscono dal formato attuale togliendo i campi.

## 5. Per le migrazioni future

Un formato 28 aggiunge un blocco `if (format == 27) { …; format = 28; }` in `migrate()` e sposta `kSaveFormat`. Servono:
- un test di andata e ritorno;
- un test che costruisca un file di formato 27 e lo carichi;
- una riga in questo documento.

Una migrazione che perde dati deve dirlo nel commento e nel documento, con il motivo.
