## Cosa cambia

<!-- Descrivi la modifica e il motivo. Collega l'issue: "Closes #123". -->

## Tipo

- [ ] Meccanica / simulazione
- [ ] Interfaccia
- [ ] Dati storici o di scenario
- [ ] Strumenti, CI, documentazione

## Verifica

- [ ] `scripts/build.sh` (o `scripts\build.ps1`) passa in locale, compresa la validazione delle fonti — incolla il riepilogo:

```
```

- [ ] Ho aggiunto o aggiornato i test per il comportamento modificato
- [ ] Se cambia l'output dell'importatore: `kImporterVersion` incrementato; se cambia il formato `.aegeo`: versione incrementata e `docs/geodata.md` aggiornato
- [ ] Ho aggiornato `CHANGELOG.md` (sezione *Unreleased*)
- [ ] Se cambia la resa: screenshot allegati (`aeternum --screenshot`)

## Dati storici o fonti (se applicabile)

<!-- Per dati storici, fonti, licenze o provenienza usa il modello dedicato:
     aggiungi ?template=historical_data.md all'URL della pull request.
     Regole: docs/data-sources-and-licensing.md -->

- [ ] Ogni dato nuovo o modificato ha una dichiarazione in `data/provenance/` che cita fonti del registro `data/sources/registry.json`
- [ ] Ho indicato quali informazioni cambiano, quali fonti le sostengono e quali incertezze restano
- [ ] Nessun dato copiato da giochi commerciali o da fonti con licenza incompatibile

## Limiti noti

<!-- Cosa resta incompleto o fuori ambito. -->
