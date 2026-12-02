# Fase 2.9 — stemmi e bandiere: audit e copertura

Inventario completo, una riga per nazione dello scenario del 1° gennaio 1444, **come lo carica il gioco**:
[`artifacts/phase-2.9/heraldry/inventory_1444.csv`](../../../artifacts/phase-2.9/heraldry/inventory_1444.csv). Lo
stesso dopo 200 giorni di partita, con le battaglie e gli assedi in corso: `inventory_day200.csv`. Le colonne:
- sigla, entità, nome;
- quanti stemmi, bandiere e altri simboli ha il registro;
- il simbolo mostrato (tipo e file), se il file esiste e se è caricato come texture;
- il ripiego;
- se lo Stato è in guerra nel 1444 o in battaglia o assedio;
- fonte e licenza, oppure il motivo dell'assenza.

L'inventario del registro (`data/heraldry/inventory.csv`, `aeternum_heraldry check --report`) resta quello di
riferimento per periodo, certezza e stato storico.

## Come funziona

```
nation.entity_id → heraldry::Registry::find → primary_symbol → game::card_symbol → state_symbols_[tag]
                → emblem_texture(file): una texture per file, decodifica stb_image, errore ricordato → segnaposto
```

## Copertura (gioco, 1° gennaio 1444)

| | Nazioni |
|---|---:|
| Nello scenario | 300 |
| Con almeno uno stemma e una bandiera | 24 |
| Solo stemma | 33 |
| Solo bandiera | 41 |
| Solo insegna o sigillo | 14 |
| **Senza simbolo** (ripiego: colore dello Stato e segnaposto) | 188 |
| Simbolo mostrato | 112: 49 stemmi, 49 bandiere, 11 insegne, 3 sigilli |
| Caricati come texture | 112 su 112, **0 errori** |
| File distinti e texture in memoria | 112 e 112: nessuna immagine caricata due volte |

`aeternum_heraldry check`: 300 nazioni, 112 con simbolo (98 dello Stato, 14 solo della casa regnante), 140 immagini
decodificate, 0 errori, 4 avvisi preesistenti:
- due coppie di immagini identiche fra entità diverse: Austria Anteriore e Austria, Morea e Bisanzio (file distinti,
  quindi due texture: costo trascurabile);
- un autore mancante su Commons (Ramadanidi);
- un elemento Wikidata condiviso da Norvegia, Svezia e Unione di Kalmar (associazione da rivedere).

`node scripts/heraldry/build.js . --offline --check`: pipeline riproducibile senza rete, 3 file identici.

## Il caso della 2.8

Le bandiere a colore nel pannello dell'assedio di Zurigo **non erano un errore** del loader né della mappatura:
- la Confederazione aveva 5 immagini esaminate e scartate con motivo;
- Zurigo non era mai stata cercata. La ricerca di questa fase non ha trovato un simbolo isolabile (solo libri, fotografie,
  cronache); il ripiego resta.

## Priorità: gli Stati in guerra nel 1444

Le 15 guerre dello scenario coinvolgono 28 Stati (l'Impero ottomano è in tre). Con un simbolo:
- Stato della Chiesa, Sforza nella Marca, Francia: stemma;
- Inghilterra, Impero ottomano, Castriota, Karaman, Ayutthaya: bandiera;
- Triplice Alleanza: insegna.

Senza simbolo: 19, ognuno con il motivo nel registro.

**Ricerca di questa fase** (`scripts/heraldry/search.js`, ricerche standard e due mirate per Zurigo, log in
`artifacts/phase-2.9/logs/heraldry_search.log`). Riguarda i nove Stati in guerra mai cercati: Zurigo, Sforza nella Marca,
Bornu, Bulala, Timbuctù, Bahmanidi, Malwa, Mewar, Tarasco. Le decisioni, con le stesse regole di revisione
([docs/heraldry.md](../../heraldry.md)), sono in fondo a `scripts/heraldry/review.js`.

| Entità | Decisione |
|---|---|
| **sforza_marca** | **accettato**: `File:CoA Sforza.svg` (Katepanomegas, 2011, CC BY-SA 3.0, elementi di Sodacan). Armi degli Attendolo Sforza, il leone d'oro con la mela cotogna, concesse da Roberto di Baviera nel 1401 e portate come conti di Cotignola: il titolo di Francesco Sforza nel 1444. La descrizione cita Maspoli, «Arme e imprese viscontee sforzesche», *Archivum heraldicum* 111 (1997). Ruolo «casa regnante», certezza media, stato `RICOSTRUZIONE_DOCUMENTATA`, candidato non verificato da una persona. Trasformazione: miniatura PNG di Commons, 250 px |
| sforza_marca | scartati: armi di Francesco duca di Milano (dal 1450, successive); due fotografie; armi di un cardinale del XVII secolo; armi di Ludovico il Moro (dal 1479) |
| bornu | scartati: la bandiera di «Organa» nell'atlante di Dulcert del 1339 (attribuzione al Kanem discussa, e anteriore al trasferimento dei Sayfawa nel Bornu); tre disegni moderni senza fonte |
| malwa | scartato: un'immagine senza data né fonte d'epoca |
| mewar | scartati: bandiere e stemma dello Stato principesco di Udaipur (coloniali, successivi) |
| zurigo, timbuctu_tuareg, bahmanidi | nessun simbolo isolabile fra i risultati (libri, fotografie, carte) |
| bulala, tarasco | nessun risultato |

Risultato: **+1 Stato con simbolo** (Sforza nella Marca). Nessuno stemma inventato, nessuno spostato da un altro Stato. Gli
altri restano col ripiego e con il motivo registrato.

## Quando manca lo stemma

Il ripiego non cambia:
- nelle bandiere delle battaglie e degli assedi e nella colonna sinistra, un riquadro del colore dello Stato;
- nel pannello, il segnaposto con «Simbolo non documentato»;
- nella scheda Simbolo, il motivo.

Il colore viene dai dati della campagna: è un'identità, non uno stemma.

## Test

- Integrazione: `heraldry inventory` fallisce se un simbolo mostrato non si carica (`logs/heraldry_inventory.log`:
  0 errori).
- Unità (preesistenti, nella suite): lettura del registro, mappatura per entità, simbolo primario, segnaposto
  (`HeraldrySymbols.*`, `Heraldry.*`).

## Limiti

- **Nessun simbolo è verificato da una persona**: tutti restano candidati.
- 188 nazioni senza simbolo. Molte sono in Africa, in Asia e nelle Americhe, dove Commons ha soprattutto ricostruzioni
  moderne senza fonte, scartate per regola.
