# Editor dei confini

L'editor è una modalità del gioco: si modificano le **geometrie ufficiali**
(`data/world/provinces/<set>/provinces.geojson`) direttamente sulla mappa,
sopra un riferimento geografico reale, e il salvataggio passa dagli stessi
controlli e dalla stessa storia di revisione degli strumenti a riga di comando
([provinces.md](provinces.md)). QGIS resta un'alternativa per lavori che
l'editor non copre (§9).

> Un poligono valido non è un confine giusto. L'editor aiuta a seguire dati
> reali; la correttezza geografica la giudica una persona, quella storica solo
> le fonti storiche.

## 1. Avvio

```powershell
scripts\fetch_istat.ps1            # una volta: riferimenti ISTAT (scaricati, verificati, convertiti)
build\release\bin\aeternum.exe --author github:<utente> --edit aosta --reference regioni
```

Oppure, nel gioco: clic su una provincia, poi **E**. Senza `--author` si può
modificare ma non salvare. Opzioni: `--edit ID`, `--author WHO`,
`--reference regioni|province|comuni`, `--editor-script FILE` (§8).

## 2. Comandi

| Azione | Comando |
|---|---|
| Selezionare la provincia da modificare | clic dentro la provincia |
| Spostare un vertice | trascinarlo; **Alt** = solo questa provincia (altrimenti si spostano anche i vicini che condividono il vertice) |
| Aggiungere un vertice | **Ctrl+clic** su un lato (anche nei vicini che condividono il lato) |
| Eliminare il vertice selezionato | **Canc** (Alt: solo questa provincia); un anello non scende sotto 3 vertici |
| Nuova parte (isola, exclave) | **P**, clic sui vertici, **Invio** |
| Eliminare una parte | **X** con il cursore dentro la parte |
| Nuova provincia | **N**, clic sui vertici, **Invio**, poi id e nome |
| Riferimento sotto la mappa | **L** (nessuno → regioni → province → comuni) |
| Adottare il riferimento sotto il cursore | **T** (la geometria diventa `modern_reference`, §5) |
| Rigenerare le bozze automatiche intorno | **G** |
| Validare la provincia e le vicine (incrementale, solo segnalazioni) | **V** |
| Aggancio ai vertici dei vicini e del riferimento | **Q** (attivo di default, 8 px) |
| Annulla / ripeti | **Ctrl+Z** / **Ctrl+Y** |
| Salvare | **Ctrl+S**, poi una nota (cosa e perché) |
| Ricaricare dal disco (scarta) | **Ctrl+R** due volte |
| Sbloccare una provincia `verified` | **U**, poi scrivere `SBLOCCA` |
| Uscire | **E** o **Esc** (con modifiche non salvate chiede conferma) |
| Navigare | trascinare la mappa, rotella, frecce: come nel gioco |

Il pannello a destra mostra id, nome, tipo, stato, metodo e tipo di geometria,
le fonti della geometria con licenza e revisione lette dal registro, vertici,
parti e fori, il vertice selezionato, le **modifiche non salvate**, il
riferimento e l'unità sotto il cursore, l'autore e gli ultimi messaggi (errori
in rosso). Le linee scure sono i confini attuali di tutto il set (anche quelli
non ancora salvati); il colore di riempimento è quello dell'ultima importazione.

## 3. Salvataggio, ricarica, versioni

- **Ctrl+S** esegue i controlli minimi (id mancanti, duplicati o dismessi,
  geometrie vuote, anelli con meno di 3 vertici, coordinate non finite o fuori
  da ±180/±90, province verificate cambiate senza sblocco). Se uno fallisce non
  scrive nulla.
- Prima di scrivere copia il file attuale in
  `data/world/provinces/<set>/backups/provinces-AAAAMMGG-hhmmss.geojson.bak`
  (mai sovrascritta; ignorata da git). Poi registra le modifiche come
  `record-edits` (autore, nota, impronta, area, `tool: "aeternum editor"`;
  `verified` e `in_review` tornano `needs_revision`; le bozze automatiche
  toccate diventano `manual_corrected`) e scrive il file in modo atomico.
- Dopo il salvataggio il gioco **reimporta la mappa** (~1,5 s) e mostra le
  nuove forme. Il messaggio dice quali province sono state salvate e con che
  stato, quante bozze sono state rigenerate e il nome della copia.
- Ripristino:
  ```
  scripts\provinces.ps1 backups --set italia_pilota
  scripts\provinces.ps1 restore --set italia_pilota --from data\world\provinces\italia_pilota\backups\<file>.bak
  ```
  `restore` controlla che la copia sia leggibile e, prima di sostituire, salva
  anche il file attuale. Le versioni precedenti restano anche nella storia git.
- Annulla/ripeti valgono fino al salvataggio; dopo, si torna indietro con le copie.

## 4. Dati di riferimento

| Dataset | Fonte | Licenza | Data | Sistema |
|---|---|---|---|---|
| Regioni, province e città metropolitane, comuni (generalizzati) | ISTAT, *Confini delle unità amministrative a fini statistici*, [Limiti01012026_g.zip](https://www.istat.it/storage/cartografia/confini_amministrativi/generalizzati/2026/Limiti01012026_g.zip) | CC BY 4.0 ([note legali](https://www.istat.it/note-legali/)), attribuzione obbligatoria | 1° gennaio 2026 | WGS84 UTM 32N (EPSG:32632, dal `.prj`) |
| Coste, isole, laghi, fiumi | Natural Earth 5.1.2 | pubblico dominio | 2022 | WGS84 |

Verifiche fatte il 23/10/2026: le tre pagine indicate sono raggiungibili; la
pagina «confini delle unità amministrative» elenca ancora il 2018, ma i file
2024, 2025 e 2026 esistono allo stesso percorso (HTTP 200); il 2026 è stato
scaricato (10 450 609 byte, SHA-256 nel manifest `data/reference/sources.json`
e nel registro). La licenza viene dalle note legali del sito (il titolo rimanda
alla 3.0 IT, il testo dice 4.0): un maintainer deve confermarlo. I confini
storici ISTAT 1861–1981 esistono ma non sono usati (troppo recenti per il 1444).
SITUAS è raggiungibile; non serve per le geometrie.

**Importazione.** `scripts/fetch_istat` scarica, verifica l'impronta, estrae in
`data/reference/raw/<id>/` (originali, mai modificati, non in git) e scrive copie
derivate in `data/reference/build/<id>/` con:

```
aeternum_provinces import-reference --shp FILE.shp --out FILE.geojson --source istat_confini_2026_g --id-field COD_REG --name-field DEN_REG
```

Il comando accetta solo fonti del registro non escluse, legge il `.prj` e
supporta **WGS84 geografico e WGS84 Transverse Mercator** (tutte le zone UTM);
ogni altro datum o proiezione viene rifiutato invece di essere convertito per
approssimazione. La conversione UTM→WGS84 usa la serie di Krüger (errore sub-
millimetrico nella zona, test contro valori UTM noti); nessuna semplificazione.
Il file derivato porta l'intestazione `aeternum_reference` (fonte, versione,
originale, sistema, trasformazione, data). Verifica: Valle d'Aosta
6,80–7,94 E, 45,47–45,99 N, 3 254 km².

Le geometrie del gioco sono in WGS84 lon/lat (EPSG:4326, ordine lon, lat come
RFC 7946), 7 decimali.

## 5. Moderno, storico, gioco

`geometry_source` dice che cosa la geometria pretende di essere:

| Valore | Significato | Fonti richieste |
|---|---|---|
| `generated_draft` | bozza automatica (Voronoi sulle coste) | coste |
| `gameplay_approximation` | disegnata o corretta a mano per il gioco (prima `manual_drawing`, ancora letto) | note obbligatorie |
| `modern_reference` | segue un confine amministrativo o cartografico moderno | una fonte `modern_*` del registro |
| `historical_reconstruction` | ricostruita da fonti storiche | almeno una fonte `historical*` |
| `adopted_dataset` | presa da un dataset storico registrato | almeno una fonte `historical*` |

**Una geometria moderna non è mai una ricostruzione del 1444.** Il validatore
blocca `historical_reconstruction` senza fonti storiche (Natural Earth e ISTAT
sono moderne), segnala per revisione una `modern_reference` approvata, e
`aeternum_provinces show` dice «storicamente verificata: sì» solo per una
ricostruzione storica approvata da una persona con fonti approvate e licenza
verificata. L'adozione di un riferimento (**T**) imposta `modern_reference`,
aggiunge la citazione (dataset, unità, `ref_id`, versione, data) e una nota di
incertezza; non tocca `boundary_status`.

## 6. Regole per confini plausibili

L'editor rende facile seguire i dati reali (riferimento sotto la mappa,
aggancio, adozione, confini condivisi che si muovono insieme) ma non decide la
suddivisione. Per chi disegna:

- seguire crinali, spartiacque, fiumi, coste e passi **quando** un confine
  storico li seguiva; un fiume o una catena possono attraversare uno Stato;
- partire da unità amministrative antiche o moderne come **riferimento**, non
  come confine automatico; non creare una provincia per comune;
- dimensioni diverse dove la storia lo richiede: più piccole dove il territorio
  era frammentato (Pianura padana, Toscana), più grandi in montagna o dove
  c'erano pochi centri; isole e stretti con province dedicate se servono al gioco;
- niente triangoli, punte sottili, dentellature senza ragione, isole tagliate;
- niente semplificazione automatica indiscriminata: la generalizzazione ISTAT è
  già adatta alla scala del gioco;
- ogni scelta nella nota del salvataggio e in `notes`; le incertezze nel claim
  di provenienza (`confidence`, `notes`).

## 7. Pilota italiana: analisi e correzione

`aeternum_provinces compare-reference --set italia_pilota --reference data/reference/build/istat_2026_g/province.geojson`
confronta ogni provincia con l'unità moderna che sovrappone di più (quota
della provincia e intersezione/unione). Risultato del 23/10/2026: le 45 bozze
Voronoi hanno IoU medio 0,43 con le province ISTAT (da 0,02 a 0,78; Savoia,
Nizza e Corsica escono in parte o del tutto dal territorio ISTAT). Problemi
evidenti delle bozze: confini rettilinei attraverso le Alpi e l'Appennino,
Venezia ridotta a un cuneo, l'Elba e l'arcipelago toscano assegnati alla
Corsica, le Pontine divise tra Roma e Napoli. Nessuna bozza ha una provenienza
storica.

> Aggiornamento (Fase 2.2, mondo): l'intera regione pilota è stata poi
> ricostruita da unità amministrative di Natural Earth ([world.md](world.md)),
> anche Aosta, per avere confini identici a quelli dei vicini; la storia della
> provincia conserva la correzione descritta qui sotto.

Corretta una provincia, **Aosta**, con l'editor (`--editor-script`, stessi
comandi della tastiera): adottato il confine ISTAT della Valle d'Aosta, ritagliato
sull'estensione e sulle terre Natural Earth; rigenerate le bozze vicine (Savoia,
Torino e le altre automatiche assorbono la terra lasciata libera); salvato con
nota; ricaricato. Risultato: 985 vertici, tutti sul confine ISTAT (distanza
massima 0 m), 3 254 km², IoU 1,00; `boundary_status` resta `draft`,
`generation_method` `manual`, `geometry_source` `modern_reference`, fonti
Natural Earth + ISTAT 2026 con versione; il validatore riporta 0 errori e
copertura completa. **Non è verificata storicamente**: il confine moderno segue
lo spartiacque della Dora Baltea e la stretta di Pont-Saint-Martin, plausibile
per la valle, ma i limiti del 1444 (ducato di Aosta, Savoia) vanno controllati
su fonti storiche. Screenshot: `docs/images/provinces/editor_aosta_before.png`,
`editor_aosta_after.png`, `editor_italy_after.png`.

## 8. Automazione

`--editor-script FILE` esegue comandi dopo il caricamento (uno per riga,
`#` commento), con gli stessi percorsi del mouse e della tastiera:
`edit ID`, `unlock ID`, `layer NOME|none`, `view LON LAT PPD`, `snap on|off`,
`move LON LAT LON2 LAT2 [only]`, `insert LON LAT [only]`, `delete LON LAT [only]`,
`select LON LAT`, `adopt LON LAT`, `adopt-id REF_ID`, `regenerate`, `undo`,
`redo`, `save NOTA`, `reload`, `validate` (come il tasto **V**: validazione
incrementale della provincia e delle vicine, solo segnalazioni; vedi
[topology.md](topology.md)), `expect ID campo valore`; per la mappa politica `pick LON LAT`, `expect-state TAG|none`,
`tab N`, `close`, `owner PROVINCIA TAG|none`, `emblems on|off` (tasto C, [heraldry.md](heraldry.md)), `advance N`, `pause on|off`, `speed N`, `save NOME`, `load NOME`, `action ID` ([simulation.md](simulation.md)), `shot FILE` (vedi
[political-map.md](political-map.md)); `window W H` (dimensione della finestra); `mapmode physical|political|provinces|review|diagnostics|seas` (tasti 1-6),
`occupation on|off` (tratteggio delle province occupate), `mouse X Y` (movimento vero del mouse: suggerimenti),
`army ...` ([military.md](military.md)), `armies 3d|2d`, `gallery on|off` ([miniatures.md](miniatures.md)), `click X Y`, `wheel X Y [N]` (pressione e rotella vere attraverso `handle()`: barre, minimappa, pannello; [interface.md](interface.md)); per la schermata di selezione `start ...`
([start-screen.md](start-screen.md)); per il prototipo RmlUi
`rml on|off|reload|status`, `rml move|click|wheel X Y` e `rml move-at|click-at|wheel-at SELETTORE`, che mandano veri
eventi SDL a `handle()` ([rmlui-evaluation.md](rmlui-evaluation.md)). Con `--screenshot` si
ottiene l'immagine del risultato. Esempio (la correzione di Aosta):

```
edit aosta
layer regioni
adopt-id 2
expect aosta geometry_source modern_reference
regenerate
save Aosta: confine della regione ISTAT 2026 adottato come riferimento moderno
reload
```

## 9. Zone marittime

Dalla Fase 2.4 le zone marittime esistono (set `mari`, `docs/seas.md`): sono
generate da `aeternum_provinces generate --set mari`, importate e validate. Si
aprono nell'editor come le province (`--edit <id zona>`); una zona corretta a
mano non viene più rigenerata e la sua acqua è tolta alle altre. Dopo una
modifica: `aeternum_provinces navigation --write` e `validate`. Le zone di lago
non sono ancora supportate. Note che restano valide per il lavoro futuro:

- riferimenti da valutare e registrare prima dell'uso: Natural Earth
  `ne_10m_geography_marine_polys` (già scaricato, pubblico dominio: nomi e
  forme indicative di mari e golfi); *IHO S-23 Limits of Oceans and Seas*
  tramite Marine Regions (licenza da verificare); batimetria EMODnet (licenza
  da verificare); portolani e atlanti nautici storici per rotte e approdi;
- suddivisione per bacini e golfi riconoscibili (Tirreno, Adriatico, Ionio,
  Egeo come riferimenti, non come poligoni unici), stretti e canali dedicati
  (Messina, Bonifacio, Otranto), confini lungo linee tra promontori e isole,
  dimensioni leggibili sulla mappa, nessuna griglia;
- non confondere le zone di gioco con le acque territoriali moderne.

## 10. Limiti (per la Fase 2.3)

- I controlli dell'editor sono minimi: autointersezioni, sovrapposizioni,
  lacune e adiacenze si controllano con `aeternum_provinces validate` (già
  presente), ma il validatore topologico avanzato e il grafo di adiacenza sono
  la Fase 2.3. Il gioco reimporta anche se il validatore riporterebbe errori.
- Il riempimento delle province si aggiorna solo dopo il salvataggio.
- Non si disegnano ancora fori nuovi dall'editor (i fori esistenti si
  modificano): per un'enclave nuova si usa QGIS (*Aggiungi anello*).
- Una sola provincia alla volta per l'adozione di un riferimento; nessuna
  unione di più unità di riferimento in un passo (si può: adotta, poi **P**
  e aggancio).
- Il trascinamento con il mouse reale non è stato provato da uno script: i
  test usano le stesse funzioni (`begin_drag`/`drag_to`/`end_drag`), e una prova
  con messaggi Windows inviati alla finestra ha verificato tastiera, rotella,
  spostamento della mappa e selezione.
- Solo la regione pilota è nel formato ufficiale; 45 province su 46 sono bozze.
