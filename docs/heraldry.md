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

**Priorità 2 (2 dicembre 2026).** Ogni nazione della campagna ha un emblema nel gioco:
- 142 hanno un simbolo storico;
- 158 un **emblema originale AETERNUM**, dichiarato non storico (sezione «Emblemi originali AETERNUM» in fondo).

Nessuna insegna provvisoria resta, salvo che una persona rifiuti un originale. I conteggi qui sotto, della fase 2.12.2,
restano quelli dei simboli storici. Rapporti in [reports/heraldry/](reports/heraldry/PHASE_P2_REPORT.md).

## Copertura (misurata sulle 300 nazioni della campagna)

`aeternum_heraldry check --report` → `data/heraldry/report.md`,
`data/heraldry/inventory.{md,csv}` (una riga per nazione: id, sigla, nome
ufficiale e visualizzato, Wikidata, voci del Flags Repository, simbolo, tipo,
ruolo, periodo, fonte, licenza, certezza, stato storico, revisione).

| Stato storico del simbolo principale | Nazioni |
|---|---:|
| `VERIFICATO_STORICAMENTE` | 0 |
| `RICOSTRUZIONE_DOCUMENTATA` (disegno moderno di un simbolo che una fonte d'epoca documenta) | 53 |
| `PERIODO_INCERTO` (raffigurazione generica, senza data, o di un periodo vicino) | 86 |
| `NON_VERIFICATO` | 0 |
| `MANCANTE` (segnaposto, con il motivo) | 161 |

139 nazioni hanno un simbolo (115 dello Stato, 24 solo della casa regnante); 167
immagini (fase 2.9: in più le armi Attendolo Sforza per il dominio di Francesco Sforza
nella Marca, [PHASE_2_9_HERALDRY.md](reports/gui/PHASE_2_9_HERALDRY.md); fase 2.10: la ricerca su Commons per tutti gli
Stati rimasti senza simbolo, 15 accettati, [PHASE_2_10_HERALDRY_REVIEW.md](reports/gui/PHASE_2_10_HERALDRY_REVIEW.md); fase
2.11: ricerche mirate sugli Stati in guerra nel 1444, il varaha di Vijayanagara e lo stemma serbo dello stemmario
Wernigeroder convertito dal GIF, [PHASE_2_11_HERALDRY_REVIEW.md](reports/gui/PHASE_2_11_HERALDRY_REVIEW.md); fase 2.12:
lo scudo d'Ungheria ritagliato dall'originale dello stemmario di Zurigo, prima immagine presa da un archivio e non da
Commons, [PHASE_2_12_HERALDRY_RESEARCH.md](reports/gui/PHASE_2_12_HERALDRY_RESEARCH.md); fase 2.12.2: nove Stati europei
con armi documentate, sette da Commons e due disegnati dal progetto da una blasonatura,
[PHASE_2_12_2_HERALDRY.md](reports/gui/PHASE_2_12_2_HERALDRY.md)).
Le 304 entità del dataset hanno un elemento Wikidata; 61 hanno voci nel Flags Repository. **La raccolta storica non è
completa**: 161 nazioni restano senza simbolo, tutte cercate (infobox e Commons): 96 con candidati scartati con il
motivo, 65 senza un simbolo isolabile fra i risultati.

## File

| Percorso | Contenuto |
|---|---|
| `scripts/heraldry/external_ids.js` | per ogni entità, l'elemento Wikidata che Wikipedia collega alla voce già citata dal dataset |
| `scripts/heraldry/collect.js` | legge l'infobox della voce citata e chiede a Commons descrizione, date, autore e licenza dei file nominati |
| `scripts/heraldry/search.js` | per gli Stati senza simbolo cerca su Commons (bandiera, stemma, Atlante catalano, stendardo medievale) |
| `scripts/heraldry/flags_repository.js` | candidati dal [Flags Repository](https://github.com/niemela/flags), commit fissato, associati solo per elemento Wikidata |
| `scripts/heraldry/commons.js` | la richiesta a Commons condivisa |
| `scripts/heraldry/review.js` | la decisione su ogni immagine: accettata (tipo, ruolo, certezza, periodo, data) o scartata (motivo) |
| `scripts/heraldry/archive_cutout.js` (fase 2.12) | ritaglio riproducibile di uno scudo da un'immagine IIIF d'archivio (vedi «Immagini d'archivio») |
| `scripts/heraldry/build.js` | scarica le immagini accettate e scrive registro, istantanea e attribuzioni; `--offline --check` le rigenera senza rete e le confronta |
| `data/heraldry/heraldry.json` | registro letto dal gioco (formato 2, generato) |
| `data/heraldry/commons_snapshot.json` | che cosa diceva Commons di ogni file accettato (generato): rende la pipeline riproducibile senza rete |
| `data/heraldry/external_ids.json` | Wikidata e voce di ogni entità (generato) |
| `data/heraldry/flags_repository.json` | voci del Flags Repository per entità (generato; database derivato, **CC BY-SA 4.0** con la citazione) |
| `data/heraldry/report.{md,json}`, `inventory.{md,csv}` | copertura e inventario (`aeternum_heraldry check --report`) |
| `assets/heraldry/<entità>/` | immagini, una cartella per id stabile |
| `assets/heraldry/ATTRIBUTION.md` | autore, file d'origine, licenza e condizioni di ogni immagine |
| `data/heraldry/review_proposals.json` (fase 2.12) | proposte dell'assistente per i gruppi prioritari: **non** sono decisioni |
| `data/heraldry/insignia.json` (fase 2.12.1) | il tipo d'insegna di ogni bandiera, con il motivo (sotto, «Tipi d'insegna») |
| `data/heraldry/flag_inventory.{json,csv,md}` (fase 2.12.1, generato) | bandiere, altre insegne su drappo e stemmi di ogni nazione; le tre misure di copertura (storica, visiva, provvisoria) |
| `data/heraldry/image_quality.{json,md}` (fase 2.12.1, generato) | dimensioni, proporzioni, trasparenza, margini e bordo di ogni immagine, con il decodificatore del gioco (`scripts/heraldry/image_quality.js`) |
| `data/heraldry/license_recheck.json` (fase 2.12.1, generato) | licenza, versione e proporzioni di ogni immagine chieste di nuovo alla fonte (`scripts/heraldry/license_recheck.js`, rete) |
| `scripts/heraldry/flag_sheet.ps1` (fase 2.12.1) | tutte le bandiere (dalla 2.12.2 anche stemmi, emblemi e sigilli: argomento `flag|other|all`) come le disegna il gioco, a due misure, su fondo chiaro e scuro |
| `scripts/heraldry/figma_export_clean.js` (fase 2.12.2, studio Figma) | toglie da un'esportazione di Figma il contesto della tela (i tre rettangoli di fondo nell'SVG, lo slot nel PNG reso trasparente dal bordo) e ritaglia sul disegno; le esportazioni grezze restano in `artifacts/phase-2.12.2/figma/raw_exports/` |
| `scripts/heraldry/design.js` (fase 2.12.2) | i disegni del progetto da una blasonatura (geometria scritta a mano, SVG e PNG dalla stessa geometria, nessun generatore di immagini) |
| `scripts/heraldry/heraldry_audit.js` (fase 2.12.2) | la scheda di audit di ogni nazione (`data/heraldry/heraldry_audit.{json,md}`) e, con `--out`, la galleria per aree |
| `data/heraldry/visual_audit.json` (fase 2.12.2) | che cosa ha mostrato guardare le immagini: qualità, nota, decisione e motivo |
| `src/heraldry/` | modello, lettura, decodifica (stb_image), controlli, inventario, CLI `aeternum_heraldry` (dalla 2.12 anche `decode IN OUT`: un'immagine in RGBA grezzo, per i JPEG serviti da IIIF) |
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
| `heraldry.author` | avviso | Commons non indica né autore né fonte (nessuno dalla fase 2.10: il primo caricatore da `uploaders.json`) |
| `heraldry.orphan_file` | avviso | immagine in `assets/heraldry/` che nessun record nomina |

Gli script di build eseguono anche `node scripts/heraldry/build.js --offline
--check` (se Node.js c'è): registro, istantanea e attribuzioni rigenerati dai
soli file versionati devono essere identici a quelli nel repository.

## Interfaccia

- **Scheda dello Stato**: il simbolo principale è nell'intestazione, in un
  riquadro di 76 px che conserva le proporzioni. Sotto il nome una riga dice che
  cos'è, se lo Stato ha anche un simbolo di altro tipo, lo stato storico e la
  revisione («Stemma dello Stato (anche bandiera) · ricostruzione documentata ·
  candidato, certezza media — da verificare»); per una bandiera, il suo tipo
  d'insegna («Stendardo del sovrano», «Bandiera attribuita dalle carte nautiche»,
  «Insegna di battaglia»...). Senza simbolo (o se il file non si carica):
  l'insegna provvisoria (fase 2.12.1, sotto). La scheda *Simbolo* dà stato storico, anni
  d'uso o di attestazione, revisione e data, fonti d'epoca nominate, file e
  archivio d'origine, autore, licenza e condizioni, gli altri simboli e gli
  identificativi esterni.
- **Nuova partita**: ogni nazione dell'elenco ha il suo simbolo o l'insegna
  provvisoria; sotto gli scenari, la nazione scelta con il simbolo
  grande e la stessa riga di stato.
- **Barra superiore**: il simbolo dello Stato giocato accanto al suo nome.
- **Mappa**: l'emblema sta sopra il nome dello Stato, solo quando il nome è di
  almeno 15 px, ed entra nel calcolo delle sovrapposizioni. Tasto **C** (o
  `--no-emblems`) per nasconderli. Nessuna minimappa nel gioco.
- **Guerre, relazioni, eserciti**: la colonna delle guerre, le relazioni del
  pannello e gli stendardi degli eserciti (2D e miniature 3D) mostrano il simbolo
  o l'insegna provvisoria, dalla stessa funzione (`Application::state_mark`).
- **Insegna provvisoria (fase 2.12.1)**: per una nazione senza simbolo
  documentato, il suo colore della mappa in un campo 3:2 con una cornice
  tratteggiata di un inchiostro chiaro e uno scuro (`game::provisional_mark`).
  Nessuna immagine del registro le somiglia; è disegnata dal codice, mai su disco
  né nel registro; la didascalia dice «Simbolo non documentato · segnaposto
  provvisorio». Sulla mappa, sopra il nome, non compare: la mappa stessa è del
  colore dello Stato.
- **Prestazioni**: immagini decodificate solo al primo uso, al massimo 4 per
  fotogramma; texture con mipmap fino alla chiusura.

## Origine dell'immagine (fase 2.12.2)

Ogni simbolo dichiara `design_type`:

- `historical`: riproduzione di un documento d'epoca (stemmario, sigillo, oggetto; i ritagli d'archivio);
- `historical_reconstruction`: disegno moderno di un simbolo che le fonti descrivono (quasi tutti i file di Commons e i
  disegni del progetto);
- `ai_original`: disegno originale senza attestazione, mai classe A né «ricostruzione documentata» (il controllo lo
  rifiuta);
- `provisional`: asset ancora da valutare.

L'insegna provvisoria non è un asset e non ha `design_type`.

**Disegni del progetto.** `review.js` può accettare `design: '<id>'` invece di un file. `build.js` lo disegna con
`design.js` in `assets/heraldry/<entità>/<tipo>.png`, con l'SVG accanto, e scrive `found_via: "project_design"` con:
- `design_file` e `design_rationale`, cioè le scelte che la fonte lascia aperte;
- `generation_tool` e `generation_model` («nessuno»);
- `generation_prompt`, che qui è la specifica, e `generation_date`;
- `license_status`.

Le fonti con pagina e revisione sono obbligatorie. Le regole di disegno sono in
[PHASE_2_12_2_DESIGN_RULES.md](reports/gui/PHASE_2_12_2_DESIGN_RULES.md).

**File indicati direttamente.** `via: 'direct'` accetta un file di Commons nominato dalla decisione, con la pagina che lo
indica (`article`, `article_revid`, `caption`) o la ricerca che lo ha trovato (`search_query`) e le fonti (`sources`).
`build.js` ne chiede i dati a Commons e li mette nell'istantanea come per gli altri.

**Piastrina.** Emblemi e sigilli, spesso tratti neri su fondo trasparente, sono mostrati su una piastrina chiara
(`CardSymbol::plate`).

## Tipi d'insegna (fase 2.12.1)

Una bandiera nel senso moderno, nel 1444, l'hanno pochi Stati. Ogni immagine di tipo `flag` dice che cosa è
(`data/heraldry/insignia.json` → `symbol.insignia`, `symbol.insignia_note`):

- `state_flag` bandiera dello Stato;
- `communal_flag` insegna del Comune;
- `war_flag` bandiera di guerra;
- `trade_flag` bandiera commerciale;
- `pennant` pennone;
- `royal_banner` stendardo del sovrano (le sue armi su drappo);
- `dynastic_banner` insegna della casa regnante;
- `battle_banner` insegna di battaglia;
- `ecclesiastical_banner` insegna di un principato ecclesiastico o di un Ordine;
- `chart_flag` bandiera attribuita allo Stato dalle carte nautiche o dai libri di viaggio occidentali;
- `reconstructed_flag` bandiera ricostruita da un sigillo o da uno studio moderno.

Gli stemmi, i sigilli e gli emblemi hanno il tipo del loro genere (`arms`, `seal`, `emblem`). `build.js` rifiuta una
bandiera senza tipo; `aeternum_heraldry check` rifiuta un tipo sconosciuto o incoerente (`heraldry.insignia`). Il
pannello chiama la bandiera con il suo tipo e ha la riga «Tipo d'insegna».

## Immagini d'archivio (fase 2.12)

Un simbolo può venire da una riproduzione digitale dell'originale in un archivio, invece che da Commons. In
`review.js` la decisione ha `via: 'archive'` e un blocco `archive` con:
- `institution`, `shelfmark` (segnatura), `locator` (pagina, riga, scritta che identifica lo scudo);
- `page_url`, `iiif_manifest`;
- `author` (dell'opera), `reproduction` (chi l'ha digitalizzata);
- `license`, `rights_note` (che cosa dice l'archivio di quell'oggetto, con la data della lettura);
- `cutout`.

`build.js` accetta solo «Public domain» o «CC0». Chiede la regione IIIF, la decodifica con `aeternum_heraldry decode`
e ritaglia lo scudo con `archive_cutout.js`. I parametri del ritaglio sono:
- `image`, `region` [x, y, w, h], `width`;
- `seed`: un punto fuori dallo scudo;
- `ink`: la luminanza sotto cui un pixel è inchiostro;
- `close`: i pixel di chiusura dei tratti consumati del contorno;
- `outline`: i pixel di contorno riportati nello scudo.

Il ritaglio procede così:
1. riempie dall'esterno i pixel non d'inchiostro;
2. si ferma con un errore se il riempimento tocca il bordo della regione, cioè se il contorno ha un varco;
3. riempie i fori interni;
4. rende trasparente il resto.

I colori dell'archivio restano invariati. Il risultato va in cache come gli altri file, quindi `--offline --check` lo
rifà senza rete.

Il registro scrive `found_via: "archive"` con `institution`, `shelfmark`, `locator`, `iiif_manifest`,
`rights_note` e `conversion`. `aeternum_heraldry check` li richiede (`heraldry.provenance`, `heraldry.license`).
`ATTRIBUTION.md` distingue l'autore dell'opera, la riproduzione digitale e l'istituzione. Il pannello mostra «Fonte:
istituzione, segnatura — posizione».

## Revisione umana (fasi 2.10–2.12)

Chi rivede che cosa, e con quali stati:

| Stato | Dove | Chi lo assegna |
|---|---|---|
| verificato da fonte (classe A–D, sotto) | calcolato dai campi del registro | `review_inventory.js` |
| proposta (`candidate`) | `scripts/heraldry/review.js` | l'assistente o una persona |
| proposta di decisione (`proposed_decision`, fase 2.12) | `data/heraldry/review_proposals.json` | l'assistente: `approve`, `reject` o `needs_research` con motivazione e prove; mostrata accanto a `human_review.status`, mai contata come decisione |
| `pending_review` (in attesa) | ogni simbolo senza decisione in `human_review.json` | nessuno: è lo stato di partenza |
| `needs_research` (da ricercare, fase 2.11) | `data/heraldry/human_review.json` | **solo una persona**: il simbolo resta com'è, l'inventario lo segnala |
| `approved` (`verified`, `VERIFICATO_STORICAMENTE` nel registro) | `data/heraldry/human_review.json` | **solo una persona** (`person:` o `github:`) |
| `rejected` | `data/heraldry/human_review.json` | **solo una persona**: il simbolo passa fra gli scartati con il motivo |

Le classi documentarie misurano che cosa dice il file, non l'autenticità:

| Classe | Regola |
|---|---|
| A — documentazione forte | ricostruzione documentata, una fonte primaria citata, periodo che comprende il 1444 (o approvato da una persona) |
| B — documentato, da confermare | ricostruzione documentata (fonte secondaria o periodo d'uso non dichiarato) |
| C — attribuzione incerta | periodo incerto, ma una fonte d'epoca è nominata (stemmario, carta nautica, monete); dalla 2.11 riconosciuti anche gli stemmari Wernigeroder, di Grünenberg, di Wijnbergen e di Zurigo |
| D — certezza bassa | periodo incerto, solo la descrizione del file |

Una decisione umana in `human_review.json`:

```json
{ "entity": "venezia", "file": "Variant war flag of the Serene Republic of Venice.svg",
  "decision": "approved", "reviewer": "person:Nome Cognome", "date": "2026-11-12",
  "note": "confrontato con ..." }
```

`file` è il nome del file su Commons (con o senza `File:`) o il percorso del registro (`assets/heraldry/<id>/…`);
`decision` è `approved`, `rejected` (con `note` come motivo) o `needs_research`; un altro valore è segnalato. `build.js` ignora le decisioni il cui revisore non è
`person:` o `github:` (un assistente non può approvare) e lo dice; `--human-review=FILE` usa un altro file. Il file è
vuoto finché una persona non decide.

| Script | Che cosa |
|---|---|
| `scripts/heraldry/review_inventory.js [root] [--out=DIR]` | `data/heraldry/review_inventory.{json,csv}` (una riga per simbolo: autore, fonte, URL, periodo, licenza, modifiche, classe A–D, stato della revisione umana) e con `--out` la pagina `review.html` con le miniature, i duplicati, gli elementi Wikidata condivisi e gli Stati mancanti in ordine di priorità |
| `scripts/heraldry/uploaders.js` | per i file la cui descrizione su Commons non nomina un autore, il primo caricatore (per Commons l'autore di un «own work»), in `data/heraldry/uploaders.json`; `build.js` lo usa solo quando l'autore manca e dice che è il caricatore |
| `scripts/heraldry/contact_sheets.ps1 DIR` (fase 2.11) | i fogli di contatto PNG che `review_inventory.js --out=DIR` elenca in `contact_sheets.json`: otto gruppi (grandi potenze, in guerra nel 1444, case regnanti, Italia, Europa, fuori d'Europa, classe D, attribuzioni incomplete) e il confronto degli Stati con più simboli; riquadri di 240×180 px con Stato, sigla, tipo, classe, stato della revisione e fonte |
| `scripts/heraldry/gif_to_png.js IN OUT` (fase 2.11) | un GIF fermo di Commons in PNG RGBA senza perdite (colori della palette, trasparenza come alfa); un GIF animato è rifiutato. `build.js` lo usa per i file GIF accettati, dal file originale, e lo dice in `ATTRIBUTION.md` |
| `scripts/heraldry/triage.js [root] [id ...]` | primo filtro dei risultati di `search.js`: solo i file che per nome possono essere un simbolo, con licenza, autore, data e descrizione. Non decide: decide `review.js` |

## Rifare i dati

```
node scripts/heraldry/external_ids.js .
node scripts/heraldry/collect.js .
node scripts/heraldry/search.js . <id>...            # Stati ancora senza simbolo
node scripts/heraldry/triage.js . <id>... > lista.txt # primo filtro dei risultati
node scripts/heraldry/flags_repository.js .
# decisioni in scripts/heraldry/review.js
node scripts/heraldry/uploaders.js .                 # autori mancanti: il primo caricatore
node scripts/heraldry/build.js . --only=id,id        # prova su un campione (build/heraldry/sample)
node scripts/heraldry/build.js .
node scripts/heraldry/build.js . --offline --check   # riproducibilità senza rete
build/release/bin/aeternum_heraldry check --report
node scripts/heraldry/review_inventory.js . --out=artifacts/phase-2.12.1/heraldry   # inventario A–D, bandiere, schede, pagina di revisione
powershell -File scripts/heraldry/contact_sheets.ps1 artifacts/phase-2.12.1/heraldry   # fogli di contatto (Windows)
node scripts/heraldry/image_quality.js .              # qualità delle immagini (decodificatore del gioco)
node scripts/heraldry/license_recheck.js .            # licenze e versioni chieste di nuovo alla fonte (rete)
```

Il campione provato prima dell'importazione completa (27 ottobre 2026): Francia
(monarchia), Venezia (repubblica), Castiglia (più simboli), Khanato di Crimea
(non europeo, tamga), Menceyatos di Tenerife (nessuna documentazione):
0 errori.

## Limiti

- Le immagini vengono da Wikimedia Commons, tranne una: sono disegni moderni (SVG) di
  simboli storici, non riproduzioni di oggetti d'epoca. L'eccezione è l'Ungheria (fase 2.12),
  ritagliata dalla riproduzione dello stemmario di Zurigo.
- La revisione si basa sulla descrizione dei file e sulle didascalie delle voci,
  non su un confronto con stemmari o sigilli originali. Fanno eccezione, dalla fase 2.12,
  lo stemmario di Zurigo (e-codices) e quello di Grünenberg (BSB Cgm 145), consultati per
  Ungheria, Castiglia e Inghilterra. Le altre fonti d'epoca nominate non sono state consultate.
- Anni d'uso e di attestazione sono estratti dal testo della revisione con regole
  documentate in `build.js`; tre testi ambigui hanno i valori espliciti.
- 161 nazioni non hanno un simbolo documentabile con questo metodo, soprattutto
  fuori dall'Europa: restano con il segnaposto e il motivo. Fra queste 16 Stati in guerra
  nel 1444.
- Le classi A–D dicono che cosa documenta il file, non se il simbolo è giusto: 3 simboli
  in classe A, nessuno approvato da una persona.

**Disegni dello studio Figma.** Una decisione di `review.js` può avere `figma: {file_url, page, frame, node, png, svg, blazon,
rationale, prompt, alternatives}` per uno stemma generato con l'AI di Figma nel file «AETERNUM — HERALDRY STUDIO». I file
in `assets/heraldry/` vanno esportati e ripuliti prima, con `figma_export_clean.js`. `build.js` scrive
`found_via: "figma_ai"` con `figma_file_url`, `figma_page`, `figma_frame`, `figma_node`, `figma_alternatives`,
`generation_tool`, `generation_model`, `generation_prompt`, `generation_date`, `design_rationale` e le condizioni dei
Figma AI Terms in `license_status`. Il controllo e i test rifiutano due casi:
- un disegno Figma senza file, nodo o prompt;
- un disegno Figma dichiarato «ricostruzione documentata» o «verificato» senza la revisione di una persona.
Dettagli in [PHASE_2_12_2_FIGMA_STUDIO.md](reports/gui/PHASE_2_12_2_FIGMA_STUDIO.md).

## Emblemi originali AETERNUM (Priorità 2)

Per ogni nazione della campagna senza simbolo storico, `build.js` disegna con `scripts/heraldry/originals.js` un
emblema **originale**, `assets/heraldry/<id>/original.{png,svg}`.

**Registro.** `found_via: "aeternum_original"`, `design_type: "ai_original"`, stato storico `NON_VERIFICATO`, certezza
bassa, nessuna fonte storica, ruolo `state`. Una bandiera originale ha il tipo d'insegna `original_banner`.

**Disegno.** Le regole sono in testa allo script:
- la forma segue la tradizione dei simboli del tipo di Stato;
- il colore è quello dello Stato sulla mappa;
- la figura è geometrica astratta.

**Regole del sistema:**
- un simbolo storico, anche solo della casa regnante, viene sempre prima di un originale (`primary_symbol`);
- quando una decisione accetta un simbolo storico per una nazione, il suo originale non viene più disegnato;
- il controllo `heraldry.original` rifiuta un originale con stato documentato, fonti storiche, un altro tipo di disegno o
  un ruolo diverso; un'insegna `original_banner` fuori da un originale;
- l'avvertenza `heraldry.no_emblem` segnala una nazione che non mostra niente;
- la classe documentaria di un originale è **O**, fuori dalla scala A–D.

**Revisione.** Una persona può:
- approvarlo **come emblema del gioco**: diventa `verified`, mai `VERIFICATO_STORICAMENTE`;
- rifiutarlo: torna l'insegna provvisoria;
- chiedere una ricerca.

La pagina di revisione è `scripts/heraldry/p2_review_page.js`. Dettagli in
[PHASE_P2_MISSING_EMBLEMS.md](reports/heraldry/PHASE_P2_MISSING_EMBLEMS.md).
