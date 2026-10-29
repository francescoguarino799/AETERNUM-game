# Araldica: stemmi, bandiere, sigilli e insegne

Fase 2.8, estesa nella fase 1.4 (27 ottobre 2026). Ogni entità del dataset
storico (`data/history/1444`) ha un record araldico, identificato dallo stesso
id stabile (mai dal nome visualizzato). Il record dice quale simbolo rappresenta
lo Stato nel 1444, da dove viene l'immagine, di chi è, con quale licenza, quale
periodo documenta, quanto è sicura l'attribuzione e, quando non c'è simbolo,
perché. Se nessuna immagine regge questi controlli il gioco mostra un segnaposto
dichiaratamente provvisorio.

Nessun simbolo è *verificato*: la revisione è stata fatta da un assistente
(`assistant:claude`) leggendo le descrizioni di Wikimedia Commons. Solo una
persona (`github:` o `person:`) può portare un simbolo a `verified` e a
`VERIFICATO_STORICAMENTE`, come per le fonti
([data-sources-and-licensing.md](data-sources-and-licensing.md)). I controlli
automatici verificano file, identificativi, provenienza e licenze, **non
l'autenticità storica**.

## Copertura (misurata sulle 300 nazioni della campagna)

`aeternum_heraldry check --report` → `data/heraldry/report.md`,
`data/heraldry/inventory.{md,csv}` (una riga per nazione: id, sigla, nome
ufficiale e visualizzato, Wikidata, voci del Flags Repository, simbolo, tipo,
ruolo, periodo, fonte, licenza, certezza, stato storico, revisione).

| Stato storico del simbolo principale | Nazioni |
|---|---:|
| `VERIFICATO_STORICAMENTE` | 0 |
| `RICOSTRUZIONE_DOCUMENTATA` (disegno moderno di un simbolo che una fonte d'epoca documenta) | 43 |
| `PERIODO_INCERTO` (raffigurazione generica, senza data, o di un periodo vicino) | 68 |
| `NON_VERIFICATO` | 0 |
| `MANCANTE` (segnaposto, con il motivo) | 189 |

111 nazioni hanno un simbolo (98 dello Stato, 13 solo della casa regnante); 139
immagini. Le 304 entità del dataset hanno un elemento Wikidata; 61 hanno voci
nel Flags Repository. **La raccolta storica non è completa**: 189 nazioni restano
senza simbolo.

## File

| Percorso | Contenuto |
|---|---|
| `scripts/heraldry/external_ids.js` | per ogni entità, l'elemento Wikidata che Wikipedia collega alla voce già citata dal dataset |
| `scripts/heraldry/collect.js` | legge l'infobox della voce citata e chiede a Commons descrizione, date, autore e licenza dei file nominati |
| `scripts/heraldry/search.js` | per gli Stati senza simbolo cerca su Commons (bandiera, stemma, Atlante catalano, stendardo medievale) |
| `scripts/heraldry/flags_repository.js` | candidati dal [Flags Repository](https://github.com/niemela/flags), commit fissato, associati solo per elemento Wikidata |
| `scripts/heraldry/commons.js` | la richiesta a Commons condivisa |
| `scripts/heraldry/review.js` | la decisione su ogni immagine: accettata (tipo, ruolo, certezza, periodo, data) o scartata (motivo) |
| `scripts/heraldry/build.js` | scarica le immagini accettate e scrive registro, istantanea e attribuzioni; `--offline --check` le rigenera senza rete e le confronta |
| `data/heraldry/heraldry.json` | registro letto dal gioco (formato 2, generato) |
| `data/heraldry/commons_snapshot.json` | che cosa diceva Commons di ogni file accettato (generato): rende la pipeline riproducibile senza rete |
| `data/heraldry/external_ids.json` | Wikidata e voce di ogni entità (generato) |
| `data/heraldry/flags_repository.json` | voci del Flags Repository per entità (generato; database derivato, **CC BY-SA 4.0** con la citazione) |
| `data/heraldry/report.{md,json}`, `inventory.{md,csv}` | copertura e inventario (`aeternum_heraldry check --report`) |
| `assets/heraldry/<entità>/` | immagini, una cartella per id stabile |
| `assets/heraldry/ATTRIBUTION.md` | autore, file d'origine, licenza e condizioni di ogni immagine |
| `src/heraldry/` | modello, lettura, decodifica (stb_image), controlli, inventario, CLI `aeternum_heraldry` |
| `src/game/emblems.*` | che cosa mostrano scheda, menu e mappa (logica pura) |

## Modello (formato 2)

Un simbolo ha un **tipo** e un **ruolo**, indipendenti:

- tipo: `coat_of_arms` (stemma), `flag` (bandiera, vessillo o stendardo), `seal`
  (sigillo), `emblem` (insegna politica: tamga, mon, glifo, simbolo su monete).
  Le tradizioni non europee conservano il loro tipo di simbolo: nessuno viene
  ridisegnato come scudo europeo;
- ruolo: `state` (lo Stato), `dynastic` (la casa regnante), `ruler` (il sovrano
  in persona), `military`, `city` (la capitale).

Le sette categorie richieste corrispondono così: bandiera = `flag`; stemma
statale = `coat_of_arms` + `state`; stemma dinastico = `coat_of_arms` +
`dynastic`; sigillo = `seal`; insegna politica = `emblem`; ricostruzione
storica = stato storico `RICOSTRUZIONE_DOCUMENTATA`; segnaposto provvisorio =
record senza simboli (`MANCANTE`, con `missing_reason`).

Per ogni simbolo il registro conserva anche:

- **stato storico** (`historical_status`) separato dallo stato della revisione
  (`status`: candidato o verificato), con le regole di `build.js`: certezza media
  → ricostruzione documentata, bassa → periodo incerto; verificato solo da una
  persona;
- **anni d'uso** (`used_from`, `used_to`, EDTF: «1385», «14XX») quando il testo
  del periodo li dichiara, oppure **anni di attestazione** (`attested_from`,
  `attested_to`) quando quegli anni sono la data della fonte che mostra il
  simbolo (stemmario di Gelre, Grunwald, portolani, monete, sigilli, cronisti).
  Un periodo d'uso che non comprende il 1444 è un avviso del controllo;
- **fonti storiche** (`historical_sources`: primaria o secondaria, citazione,
  URL) riconosciute nel testo della revisione, più la pagina del file su Commons;
- **provenienza**: archivio d'origine, come è stato trovato (infobox, ricerca,
  Flags Repository con l'id della voce), URL esatto dell'immagine scaricata,
  autore, licenza, attribuzione, «condividi allo stesso modo», restrizioni,
  revisore e data della revisione;

e per ogni record gli **identificativi esterni** (Wikidata, voce, voci del Flags
Repository e se il loro periodo comprende la data iniziale) e il **motivo**
dell'assenza di simbolo.

Il **simbolo principale** (scheda, menu, barra, mappa) è il simbolo dello Stato
più certo, a parità di certezza lo stemma prima di sigillo o insegna e poi della
bandiera. Se lo Stato non ne ha, si usano le armi della casa regnante,
presentate come tali. Le armi personali di un sovrano non rappresentano mai lo
Stato. `symbol_for(record, Kind::Flag)` dà la bandiera dello Stato per gli
elenchi di schieramenti; `primary_symbol_at(record, anno)` sceglie tra i simboli
il cui periodo d'uso comprende l'anno: **un nuovo sovrano non cambia il simbolo
dello Stato** (il simbolo dipende solo dall'id dell'entità); un simbolo il cui
uso è finito sì. Cambi di dinastia, indipendenze o nuove identità richiederanno
regole proprie: il modello le permette, non le implementa.

## Regole di revisione

Un'immagine è scartata se:

- documenta un periodo successivo al 1444 o anteriore e cambiato prima;
- è un simbolo moderno (regioni, città, Stati attuali, movimenti);
- è una ricostruzione senza fonte d'epoca, o la descrizione stessa la dichiara
  inventata o speculativa (anche quando il Flags Repository la dichiara
  «reconstructed»);
- non è un simbolo isolabile (fotografie, scene miniate, mappe, monete intere);
- la licenza non è libera, manca, o il file non ha un'origine documentata.

Le raffigurazioni medievali generiche (Atlante catalano del 1375, *Libro del
conoscimiento*) sono accettate con certezza bassa e il periodo lo dice.

## Risorse open source valutate (27 ottobre 2026)

| Risorsa | Versione | Licenze verificate | Esito |
|---|---|---|---|
| [Flags Repository](https://github.com/niemela/flags) | commit `4fdac218` (28 settembre 2026), indice SHA-256 `eba09cd2…7d586` | metadati e database CC BY-SA 4.0; codice MIT; immagini SVG di terzi con la licenza del file d'origine (vedi `sources` di ogni voce) | **usato come strumento di ricerca**. Schema ricco (status `reconstructed`/`de-facto`, periodi EDTF, predecessori, fonti), associazione per elemento Wikidata: 61 entità con voci, 47 con un periodo che comprende il 1444. Ma i periodi sono spesso quelli dello Stato e non del disegno (Venezia «12XX–1797» con un file del 1659–1675). Dei 10 file nuovi rivisti ne sono stati accettati 2 (Castiglia, Pomerania, certezza bassa); 8 voci senza file d'origine né licenza per file scartate. Nessuna immagine del repository è usata: si usa il file di Commons citato |
| [Heraldicon](https://github.com/heraldry/heraldicon) | `main`, commit `a9a8d7aa` (26 ottobre 2026) | codice GPL-3.0; il database di stemmi è sul sito heraldicon.org, non nel repository, con licenze scelte per ogni stemma | **non integrato**. È un'applicazione web in Clojure/ClojureScript con un formato EDN proprio: portarla nel motore C++ vorrebbe dire un secondo linguaggio e, per la GPL, cambiare la licenza del gioco (MIT). Il modello (blasonatura ↔ dati ↔ resa, regole per periodo) è un buon riferimento per stemmi configurabili futuri; si può usare come **strumento esterno** da una persona, esportando SVG con la licenza del singolo stemma, poi lo stesso processo di revisione |
| [flag-icons](https://github.com/lipis/flag-icons) | commit `ac7e0eb3` (16 ottobre 2026) | MIT | **non usato**: bandiere degli Stati attuali per codice ISO 3166, nessuna per il 1444. Potrà servire solo per schermate tecniche o moderne |

Nessun SVG viene rasterizzato nel gioco: le immagini sono le miniature PNG che
Wikimedia produce dai file SVG (riproducibili dall'URL registrato); non serve una
libreria SVG.

## Controlli automatici

`aeternum_heraldry check [--report] [--no-decode] [--registry FILE] [--only id,id]`
(codice di uscita 1 se ci sono errori):

| Codice | Severità | Che cosa |
|---|---|---|
| `heraldry.missing_nation` | errore | una nazione della campagna senza record |
| `heraldry.unknown_entity` | errore | un record per un id che non esiste nel dataset |
| `heraldry.association` | errore | file fuori da `assets/heraldry/<id>/` o record con chiave diversa |
| `heraldry.duplicate_record`, `heraldry.duplicate_file` | errore | doppioni |
| `heraldry.missing_file`, `heraldry.unreadable` | errore | file assente o non decodificabile |
| `heraldry.size`, `heraldry.sha256` | errore | dimensioni o contenuto diversi dal registro |
| `heraldry.format`, `heraldry.historical_status` | errore | formato sconosciuto, stato storico assente o non valido |
| `heraldry.provenance`, `heraldry.period`, `heraldry.review` | errore | provenienza, URL dell'immagine, periodo, revisore o data mancanti |
| `heraldry.license` | errore | licenza assente o non libera (NC, ND, fair use) |
| `heraldry.license_terms` | errore | «condividi allo stesso modo» incoerente con la licenza, attribuzione mancante |
| `heraldry.verified_by` | errore | `verified` o `VERIFICATO_STORICAMENTE` senza una persona |
| `heraldry.missing_reason` | errore | nessun simbolo e nessun motivo |
| `heraldry.period_range` | errore | anni non in EDTF o che finiscono prima di iniziare |
| `heraldry.period_start` | avviso | anni d'uso che non comprendono la data iniziale |
| `heraldry.shared_external_id` | avviso | lo stesso elemento Wikidata per più entità (associazione da rivedere: oggi svezia, norvegia e unione_kalmar citano tutte «Kalmar Union») |
| `heraldry.external_id` | avviso | un'entità senza elemento Wikidata |
| `heraldry.duplicate_image` | avviso | la stessa immagine per due entità (rami della stessa casa: austria/austria_anteriore, bizantino/morea) |
| `heraldry.author` | avviso | Commons non indica né autore né fonte (ramadanidi) |
| `heraldry.orphan_file` | avviso | immagine in `assets/heraldry/` che nessun record nomina |

Gli script di build eseguono anche `node scripts/heraldry/build.js --offline
--check` (se Node.js c'è): registro, istantanea e attribuzioni rigenerati dai
soli file versionati devono essere identici a quelli nel repository.

## Interfaccia

- **Scheda dello Stato**: il simbolo principale è nell'intestazione, in un
  riquadro di 76 px che conserva le proporzioni. Sotto il nome una riga dice che
  cos'è, se lo Stato ha anche un simbolo di altro tipo, lo stato storico e la
  revisione («Stemma dello Stato (anche bandiera) · ricostruzione documentata ·
  candidato, certezza media — da verificare»). Senza simbolo: riquadro neutro
  tratteggiato «simbolo provvisorio». La scheda *Simbolo* dà stato storico, anni
  d'uso o di attestazione, revisione e data, fonti d'epoca nominate, file e
  archivio d'origine, autore, licenza e condizioni, gli altri simboli e gli
  identificativi esterni.
- **Nuova partita**: ogni nazione dell'elenco ha il suo simbolo o un piccolo
  riquadro tratteggiato; sotto gli scenari, la nazione scelta con il simbolo
  grande e la stessa riga di stato.
- **Barra superiore**: il simbolo dello Stato giocato accanto al suo nome.
- **Mappa**: l'emblema sta sopra il nome dello Stato, solo quando il nome è di
  almeno 15 px, ed entra nel calcolo delle sovrapposizioni. Tasto **C** (o
  `--no-emblems`) per nasconderli. Nessuna minimappa nel gioco.
- **Guerre, schieramenti, registro**: oggi sono righe di testo; il simbolo per
  sigla è già disponibile (`state_symbols_`, `symbol_for`) per quando quelle
  liste avranno righe con immagini. Nessuna meccanica è stata aggiunta per
  mostrarlo.
- **Prestazioni**: immagini decodificate solo al primo uso, al massimo 4 per
  fotogramma; texture con mipmap fino alla chiusura.

## Rifare i dati

```
node scripts/heraldry/external_ids.js .
node scripts/heraldry/collect.js .
node scripts/heraldry/search.js . <id>...            # Stati ancora senza simbolo
node scripts/heraldry/flags_repository.js .
# decisioni in scripts/heraldry/review.js
node scripts/heraldry/build.js . --only=id,id        # prova su un campione (build/heraldry/sample)
node scripts/heraldry/build.js .
node scripts/heraldry/build.js . --offline --check   # riproducibilità senza rete
build/release/bin/aeternum_heraldry check --report
```

Il campione provato prima dell'importazione completa (27 ottobre 2026): Francia
(monarchia), Venezia (repubblica), Castiglia (più simboli), Khanato di Crimea
(non europeo, tamga), Menceyatos di Tenerife (nessuna documentazione):
0 errori.

## Limiti

- Le immagini vengono da Wikimedia Commons: sono disegni moderni (SVG) di simboli
  storici, non riproduzioni di oggetti d'epoca.
- La revisione si basa sulla descrizione dei file e sulle didascalie delle voci,
  non su un confronto con stemmari o sigilli originali; le fonti d'epoca nominate
  non sono state consultate.
- Anni d'uso e di attestazione sono estratti dal testo della revisione con regole
  documentate in `build.js`; tre testi ambigui hanno i valori espliciti.
- 189 nazioni non hanno un simbolo documentabile con questo metodo, soprattutto
  fuori dall'Europa: restano con il segnaposto e il motivo.
