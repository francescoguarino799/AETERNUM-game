<!--
Modello per pull request che aggiungono o modificano dati storici, fonti o
provenienza. Regole complete: docs/data-sources-and-licensing.md
Per usarlo: aggiungi ?template=historical_data.md all'URL di creazione della PR.
-->

## Dati modificati

<!-- Quali file e quali fatti cambiano. Un elenco per soggetto/campo è l'ideale:
     province:padova.owner: SAV -> VEN -->

-

## Fonti

| Fonte (id nel registro) | Citazione precisa (pagina, carta, URL, identificativo) | Nuova nel registro? |
|---|---|---|
|  |  | sì / no |

## Tipo di ogni informazione

- [ ] attestata da una fonte (`attested`)
- [ ] interpretazione storiografica (`interpretation`, con `confidence`)
- [ ] stima (`estimate`, con `estimate_method`)
- [ ] scelta di gioco (`design_choice`, con `rationale`)
- [ ] dichiarata sconosciuta (`unknown`)

## Incertezze e divergenze

<!-- Dove le fonti non concordano, quale valore hai scelto e perché
     (anche in `alternatives` e `rationale` nel file di provenienza).
     Che cosa resta dubbio o da approfondire. -->

## Licenze e attribuzione

- [ ] Ho letto i termini d'uso **del dataset** (non solo del sito) e ho copiato in `license.evidence` le frasi esatte con URL e data
- [ ] Gli obblighi (`attribution_required`, `redistribution_allowed`, `share_alike_required`) riflettono solo ciò che i termini dicono; il resto è `unknown`
- [ ] Nessun dato, geometria o testo è copiato da giochi commerciali o da fonti `verified_incompatible` / `excluded`
- [ ] Se la licenza è share-alike, ambigua o per-elemento, la fonte resta `pending_review` e lo segnalo qui

## Revisione

- [ ] Ho registrato il mio passaggio in `review.history` (`by: "github:<mio utente>"`), senza scrivere l'identità di altri
- [ ] Nessun dato è segnato `verified` da me stesso: lo fa chi rivede
- [ ] `aeternum_validate` termina senza errori (incolla il riepilogo):

```
```

## Per chi rivede

<!-- Chi rivede verifica le citazioni (almeno a campione), la coerenza tra
     fonti e valori e la licenza, poi registra il proprio passaggio
     (verified / needs_revision / rejected) con una nota. -->
