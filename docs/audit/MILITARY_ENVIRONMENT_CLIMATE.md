# AETERNUM — P1.4.3 / E3.1 + E3.2: climatologia, valichi, costa, ghiacci, fasce e mappa fisica (3 novembre 2026)

Nessuna meccanica usa questi dati: movimento, IA, battaglie, assedi, economia e salvataggi sono invariati. Non esiste `environment.json`. E3.3 è al §12, E3.4 ai §13-14, la chiusura di E3 al §15; E4 non è iniziata.

**Convenzioni:** [M] misurato sull'importazione reale; [V] letto su una fonte ufficiale; [T] verificato da un test; [S] stima; [I] interpretazione; [NV] non verificato.

## Stato

| Parte | Stato |
|---|---|
| Valichi documentati | **fatto** su dati reali: 15 valichi, 4 sostituiscono la stima automatica |
| Distanza dalla costa | **fatta** su dati reali, 2.934 province; dal §10 tre misure distinte, il Caspio è un mare chiuso |
| Groenlandia e ghiacci | **fatto** su dati reali |
| Fasce altimetriche | **fatte** su dati reali |
| Mappa fisica | **verificata nel gioco** sul renderer OpenGL reale: vedi §10 |
| Climatologia | **fatta su dati reali con CHELSA V2.1, al posto di ERA5-Land: vedi §11** |
| Modello stagionale | **fatto; formule classificate, nomi corretti: vedi §14** |
| Clima storico | **anomalie reali ModE-RA in archivio separato, modalità Constrained: vedi §13 e §14** |

*Superato dal §11: la fonte è ora CHELSA V2.1, pubblica e senza token. Le §1 e §10.4 descrivono il percorso ERA5-Land abbandonato; nessun dato ERA5-Land è mai stato scaricato.*

**Il blocco di E3.1:** il Climate Data Store richiede un token personale. L'invio anonimo risponde 401 [M], e su questa macchina non c'è nessuna credenziale CDS. Serve che tu:
1. crei un account su cds.climate.copernicus.eu;
2. accetti la licenza del dataset nella sua pagina;
3. scriva `key: <token>` in `%USERPROFILE%\.cdsapirc`;
4. lanci `scripts/fetch_era5_land.ps1`, poi `aeternum_import environment`.

Allora il clima di tutte le province era «mancante», non zero.

## 1. E3.1: climatologia ERA5-Land

### Verifiche preliminari

| Voce | Esito | Fonte |
|---|---|---|
| Prodotto | `reanalysis-era5-land-monthly-means`: `monthly_averaged_reanalysis` e `monthly_averaged_reanalysis_by_hour_of_day` | schema pubblico delle API CDS [V] |
| Variabili | `2m_temperature`, `total_precipitation` | schema CDS [V] |
| Unità | temperatura in K; precipitazione in **m al giorno** nelle medie mensili (× 1000 = mm/giorno) | documentazione ECMWF [V] |
| Copertura temporale | dal 1950 al presente; il periodo 1991–2020 è interamente coperto | catalogo CDS [V] |
| Griglia | 0,1° regolare; oceani mascherati | documentazione ECMWF [V] |
| Longitudini | lo schema dà un riquadro 0–360 | catalogo CDS [V] |
| Licenza | CC-BY-4.0, attribuzione obbligatoria | catalogo CDS [V] |
| Formato | GRIB o NetCDF | schema CDS [V] |
| Problemi noti | le accumulate mensili sono errate da settembre 2022 a febbraio 2024: fuori dal periodo usato | documentazione ECMWF [V] |

**Formato scelto: GRIB.** NetCDF4 è HDF5 e richiederebbe una libreria nuova. Ho scritto un lettore GRIB minimo (`src/geodata/grib.*`, edizioni 1 e 2, griglia regolare, impacchettamento semplice).
- **Verifica su un file ERA5 reale pubblico** (campione del progetto ecmwf/cfgrib): 160 messaggi letti, griglia e valori corretti [T].
- Quel controllo ha trovato un difetto che il mio scrittore sintetico nascondeva: ECMWF riempie di zeri lo spazio fra i messaggi.
- **Non verificato:** il campione è ERA5, non ERA5-Land. Se il CDS consegna ERA5-Land con una compressione diversa, il lettore rifiuta il file con il motivo, senza inventare valori.

### Temperatura minima e massima

Il prodotto mensile **non contiene minime e massime**. Le alternative:

| Metodo | Cosa dà | Download |
|---|---|---|
| **Scelto:** ciclo medio per ora del giorno, ogni 3 ore | ora più fredda e più calda del ciclo medio del mese | circa 15 GB [S] |
| Statistiche giornaliere (`derived-era5-land-daily-statistics`) | media delle vere minime e massime giornaliere | circa 110 GB [S] |

**Attenzione a non confondere:** `low` e `high` **non sono le temperature estreme giornaliere**. Sono gli estremi di un ciclo medio di 30 anni: sottostimano l'escursione reale di un giorno qualsiasi e non dicono nulla dei valori estremi. I nomi nel codice e nei commenti lo dichiarano. Il passo di 3 ore li attenua ulteriormente [I].

### Dimensioni e tempi [S]
- **Download:** circa 18 GB (12 × 300 MB di medie mensili + 12 × 1,2 GB per ora del giorno). Spazio libero verificato: 165 GB [M]. Lo script controlla di nuovo prima di partire.
- **Tempo:** la coda del CDS non è prevedibile, tipicamente ore [NV].
- **Importazione:** circa 15–25 minuti in più [S, non misurato su dati reali].

### Metodo
1. Ogni cella ETOPO di terra (30″) cade su una cella ERA5-Land (0,1°): la pipeline registra quanto pesa ogni cella per ogni **provincia e classe di terreno**. Sono 5 gruppi: provincia intera, pianura, collina, altopiano, montagna.
2. Per ogni mese: media dei 30 anni sulle celle in uso, poi media pesata per area. Una cella conta solo se ha tutti i 12 mesi.
3. Valori conservati: media, ora più fredda, ora più calda (decimi di °C), precipitazione (decimi di mm/giorno). Un gruppo assente non occupa spazio e non vale zero [T].
4. **Tutto o niente:** un file mancante, troncato, con un anno in meno, in un'altra griglia, in °C invece che K o con un mese fuori posto lascia l'intera climatologia mancante, con il motivo nel rapporto [T].
5. **Province senza cella propria:** la cella di terra più vicina entro 15 km dal punto etichetta, marcata «derivata». Oltre, «mancante»: mai un clima attraverso il mare aperto [T].

### Correzione con la quota: **non applicata**
Una correzione uniforme (per esempio 6,5 °C/km) richiede la quota del modello ERA5-Land, che non è fra queste variabili, e una verifica del gradiente che oggi non posso fare. La applicherei senza averla provata, quindi non c'è.

**Conseguenza da valutare sui dati reali:** una cella ERA5-Land è larga circa 9 km. Dentro una cella tutte le classi hanno lo stesso valore, e le differenze fra valle e cresta emergono solo fra celle diverse. Quanto la distinzione per classi sia utile nelle Alpi si potrà misurare solo con i dati.

**Köppen-Geiger 2018** resta la classificazione di supporto in `environment.aeenv`. La versione 2023 non è stata introdotta.

**Sono clima moderno:** 1991–2020, non il 1444–1821.

## 2. E3.2: valichi storici

**File:** `data/geo/mountain_passes.json`. Conserva nome, coordinate, quota documentata, fonte, attendibilità, province collegate e ruolo.

**Regole:**
- **Il file dichiara le province.** L'importazione non assegna mai un valico per vicinanza: controlla soltanto che il collegamento esista, che le coordinate siano entro 5 km dal confine condiviso (le linee 1:10m sbagliano di circa 1 km) e che GLO-90 nel punto concordi entro 150 m [T].
- **La quota documentata prevale solo se** il valico è pertinente, ha ruolo «passaggio più basso del confine» e attendibilità almeno media [T].
- **I confini non sono stati modificati.** L'altezza si legge con `world::link_passage`; la stima automatica di E2 resta nel database.
- **Ruolo e attendibilità** sono giudizi miei, non affermazioni delle fonti.

**Risultati [M]:**

| Valico | Quota documentata | GLO-90 nel punto | Dal confine | Stima automatica | Esito |
|---|---:|---:|---:|---:|---|
| San Gottardo | 2.106 | 2.107 | 2,6 km | 1.862 | **prevale** |
| Gran San Bernardo | 2.469 | 2.466 | 1,1 km | 2.117 | **prevale** |
| Somport | 1.632 | 1.633 | 0,7 km | 1.486 | **prevale** |
| Piccolo San Bernardo | 2.188 | 2.190 | 0,6 km | 1.987 | **prevale** |
| Brennero | 1.370 | 1.373 | 1,0 km | 1.123 | percorso: la stima resta (Val Pusteria) |
| Resia | 1.507 | 1.509 | 1,1 km | 1.123 | percorso, stesso collegamento |
| Monginevro | 1.851 | 1.852 | 0,2 km | 1.699 | percorso; non verificato che sia il punto più basso |
| Sempione | 2.006 | 2.011 | 3,2 km | 1.040 | percorso: il confine scende più in basso |
| Spluga | 2.115 | 2.116 | 0,4 km | 650 | percorso, attendibilità bassa |
| Tenda | 1.870 | 1.857 | 1,1 km | 1.462 | percorso; quote discordanti (1.870, 1.871, 1.908) |
| Semmering | 980 | — | 0,1 km | 554 | percorso, attendibilità bassa |
| Roncisvalle | 1.057 | — | 3,7 km | 88 | percorso: il confine scende fino al mare |
| Le Perthus | 283 | 304 | 1,7 km | −33 | percorso, solo fonti secondarie |
| Dukla | 502 | — | 1,7 km | 420 | percorso, attendibilità bassa |
| Moncenisio | 2.083 | 2.087 | **7,2 km** | 1.745 | **non pertinente**: la stima resta |

**Lettura:**
- **Le quote documentate sono confermate dal DEM** entro pochi metri su quasi tutti i valichi: è la verifica più forte di questa fase, e conferma anche le coordinate.
- **Il Moncenisio non prevale.** Il controllo lo trova a 7 km dal confine moderno delle due province. Non ho forzato né la soglia né il collegamento. Resta dunque un collegamento con la stima troppo bassa (1.745 m).
- **Discordanze:** tutte le quote hanno fonti che differiscono; quella scelta e le altre sono scritte nel campo `source`. Sul Brennero: 1.370–1.375 m. La fonte svizzera HLS e Britannica non si aprono da qui (403) [NV].

**Non inseriti:** Pontebba (nessun valico verificato, solo la quota del paese), Shipka (quote da 1.090 a 1.195 m, uso nel periodo non verificato), Turchino (una fonte dice che fu preferito un altro passo), Camporosso (una sola fonte secondaria), Settimo e San Bernardino (interni ai Grigioni: nessun collegamento fra province a cui attaccarli), Cisa (province da verificare).

**Limite residuo:** le stime automatiche sui confini senza valico documentato restano quelle di E2: sistematicamente basse nelle catene.

## 3. Distanza dalla costa

*Questa sezione descrive E3.2, con una sola distanza. La misura attuale è al §10.3.*

**Metodo:** nessun dato nuovo. Coste dello strato terre 1:10m già nella mappa, più vicino con un albero k-d sulla sfera.

| Campo | Significato |
|---|---|
| `coastal` | la provincia tocca una zona di mare (dalla mappa) |
| `island` | almeno una parte è un'isola (dalla mappa) |
| `nearest_km` | dal suo punto più vicino al mare; 0 se costiera |
| `median_km` | metà dell'area è più vicina di così (griglia a 0,1°) |
| `mean_km` | media pesata per area |

Stato «derivato» per tutte le province [M]. Esempi [M]:

| Provincia | Più vicino / mediana (km) | Nota |
|---|---:|---|
| Lisbona | 0 / 8 | costiera |
| Mosca | 589 / 647 | interna |
| Tirolo | 104 / 204 | interna |
| Soria | 129 / 189 | interna |
| Tibet | 439 / 1.012 | interna |
| Atyrau | 0 / 157 | **costiera sul Caspio** |
| Svalbard | 0 / 8 | isola |

**La scelta sul Caspio:** conta come mare, perché nella mappa è una zona marina (`mar_caspio`). Per il clima non è l'oceano: in E3.3 la continentalità potrebbe doverlo escludere.

`island` vale anche per province continentali con isolette (Lisbona ne risulta): significa «ha parti insulari», non «è un'isola».

## 4. Groenlandia e ghiacci permanenti

**Valutazione preliminare della variante ETOPO «bed» (1,5 GB): non scaricata.**
- Differisce dalla superficie solo sotto le calotte di Groenlandia e Antartide [V, Guida ETOPO].
- Darebbe lo spessore del ghiaccio e il rilievo sottostante, che per un esercito in superficie non conta.
- Per sapere **dove** c'è ghiaccio basta WorldCover, che i dati già hanno.

**Metodo:** tre dati separati.
- **Quota della superficie:** invariata (ETOPO).
- **Copertura di ghiaccio:** cella per cella, dalla maggioranza dei pixel WorldCover «neve e ghiaccio» (`ice_cells`).
- **Morfologia:** su una cella di ghiaccio **senza rilievo** (≤ 300 m a 7 km) resta «non classificata», qualunque sia la quota. Con rilievo la cella resta montagna o collina: roccia e catene sotto o fra i ghiacciai.

**Risultati [M]:**

| Provincia | Prima: altopiano | Ora: altopiano | Ora: non classificato | Ghiaccio |
|---|---:|---:|---:|---:|
| Qaasuitsup | 760 ‰ | 4 ‰ | 760 ‰ | 880 ‰ |
| Sermersooq | 671 ‰ | 44 ‰ | 632 ‰ | 883 ‰ |
| Nationalparken | 692 ‰ | 13 ‰ | 689 ‰ | 841 ‰ |

- **Province interessate:** 25 ricevono la nota «superficie di ghiaccio»; in 14 le classi cambiano in modo visibile (Groenlandia, Islanda, Svalbard, Alaska, Nunavut, Patagonia, Arcangelo, Krasnojarsk).
- **Antartide:** invariata, terreno mancante. WorldCover non la copre.
- **Limite:** i margini di calotta con forte pendenza restano classificati (Sermersooq 151 ‰ montagna, in parte margine del ghiaccio) [I].

**Compatibilità con E2** (confronto campo per campo fra i due database) [M]:
- quote, superficie e clima invariati su 2.934 province;
- terreno cambiato in 14 province, note in 25;
- 3 collegamenti su 7.103 cambiati;
- formato invariato (versione 1); versione della pipeline `environment-4`.

**Motivazione della modifica al database E2:** il brief vieta di classificare la calotta come altopiano, e tenere due versioni del terreno in due file sarebbe stato peggio.

## 5. Fasce altimetriche

**Ogni provincia conserva 16 fasce** (‰ dell'area): limiti 0, 200, 400, 600, 800, 1.000, 1.250, 1.500, 1.750, 2.000, 2.500, 3.000, 3.500, 4.000, 5.000, 6.000 m.

**Quattro zone nominate** in `data/geo/elevation_zones.json`, calcolate dalle fasce al momento della lettura: **cambiare i limiti non richiede una nuova importazione**, purché cadano su un bordo di fascia [T].

| Zona | Limite attuale |
|---|---|
| fondovalle | fino a 800 m |
| quote intermedie | 800–1.500 m |
| alte quote | 1.500–2.500 m |
| alta montagna | oltre 2.500 m |

Questi limiti sono **una scelta di progetto da tarare**, senza una fonte; non portano nessuna regola di neve, gelo o movimento.

**Fondovalle relativo:** la quota assoluta non basta (Tibet: 998 ‰ «alta montagna», ma ha valli). Per questo c'è anche `valley_floor`: le celle entro 100 m dal punto più basso nel raggio di 7 km, dove il rilievo supera i 300 m.

| Provincia | Fondovalle | Intermedie | Alte | Alta montagna | Fondovalle relativo |
|---|---:|---:|---:|---:|---:|
| Tirolo | 67 | 313 | 485 | 135 | 49 |
| Soria | 5 | 964 | 31 | 0 | 95 |
| Tibet | 0 | 0 | 2 | 998 | 160 |
| Mosca | 1000 | 0 | 0 | 0 | 0 |

## 6. Architettura e file

**File separato `data/geo/build/climate.aeclim`, non dentro `environment.aeenv`:**

| Criterio | Motivo |
|---|---|
| Dimensione | la climatologia aggiungerà circa 0,9 MB [S]; `environment.aeenv` resta a 723.898 byte |
| Versionamento | i due formati evolvono separatamente; `climate.aeclim` registra l'impronta dell'altro |
| Compatibilità | il layout E2 non cambia (versione 1) |
| Aggiornabilità | una nuova climatologia non tocca terreno e confini |
| Prestazioni | chi non usa il clima non lo legge |

La costruzione resta una sola, `aeternum_import environment`: un'unica lettura di ETOPO alimenta entrambi i file, senza un secondo sistema. Nessuna dipendenza nuova.

**Dimensioni [M]:** `environment.aeenv` 723.898 byte; `climate.aeclim` 195.099 byte (senza climatologia, circa 1,1 MB con [S]); `physical_land.aetimg` 33,5 MB e `physical_sea.aetimg` 25,2 MB (generati, fuori dal repository, come le immagini precedenti).

**Durata:** circa 11 minuti a importazione [M], contro i circa 6–7 di E2.

## 7. Mappa fisica

**Analisi del sistema:** il gioco legge due immagini (`land.aetimg`, `sea.aetimg`) e lo shader le mescola al colore di base. Bastava generarle dai dati.

**Modifiche:**
- **Importazione:** `physical_land.aetimg` e `physical_sea.aetimg` dagli stessi dati di E2 ed E3. Se mancano, il gioco usa ancora le immagini Natural Earth.
- **`application.cpp`:** preferisce le immagini nuove.
- **`terrain_style.hpp`:** mappa fisica con colori al 92 % (erano 62 %) e senza il tratteggio delle catene, che veniva dai poligoni imprecisi di Natural Earth.
- **Shader:** toni meno pergamena sul colore del terreno, così il ghiaccio resta freddo; profondità marina letta dai dati.
- **Palette:** `data/geo/physical_palette.json`, modificabile. Un test verifica che due categorie non siano mai troppo vicine.

**Coerenza con i dati:**
- ogni pixel mescola le categorie nelle loro **quote reali**: una provincia mista resta mista, nessuna categoria minoritaria la colora tutta [T];
- **deserti:** clima Köppen BW, le montagne conservano la roccia;
- **ghiaccio e zone umide:** quote WorldCover; Antartide dalla regola della calotta;
- **alta montagna:** montagna oltre 3.000 m;
- **mare:** profondità reale ETOPO su scala a radice quadrata;
- **rilievo:** ombreggiatura calcolata dalle quote ETOPO, luce da nord-ovest;
- **nessuna vegetazione moderna:** foreste e coltivi non sono dipinti.

**Documentazione visiva:** `artifacts/environment-e3/physical_map/`, prima e dopo per mondo, Europa, Alpi, Penisola iberica, Nord Africa, Asia centrale, Scandinavia, Groenlandia.

*Superato dal §10: ora esistono screenshot reali.*

**Limite importante: non sono screenshot del gioco.** L'unica via per veri screenshot è l'eseguibile del gioco, che il brief vieta di avviare. Le anteprime applicano le stesse formule dello shader alle stesse immagini, in `physical_preview.js`, senza grana della pergamena, coste, laghi, fiumi ed etichette.

**Di conseguenza, non verificato:**
- **lo shader modificato non è mai stato compilato** dalla scheda grafica;
- la resa reale e la leggibilità ai vari zoom non sono viste;
- le altre modalità di mappa usano anch'esse l'ombreggiatura e la profondità nuove: non controllate.

**Limiti visibili nelle anteprime:** a forte zoom sulle Alpi l'immagine è sfocata (4096 px per il mondo, circa 10 km a pixel). Le colline si distinguono meno bene dalle montagne nelle catene basse.

## 8. Test

| Suite | Esito |
|---|---|
| ci | 794 su 794, di cui 1 saltato (clima reale, senza ERA5-Land) |
| release | 794 su 794, di cui 1 saltato (lo stesso) |

**Determinismo [M]:** due importazioni complete con ingressi identici danno file identici byte per byte.

| File | Byte | SHA-256 |
|---|---:|---|
| environment.aeenv | 723.898 | 9512c086… |
| climate.aeclim | 195.099 | 5a7746e3… |
| physical_land.aetimg | 33.554.452 | f5b8234d… |
| physical_sea.aetimg | 25.165.844 | 01b79128… |

La terza esecuzione riconosce che tutto è aggiornato e non ricostruisce.

Nuovi test per: lettore GRIB, anche su file danneggiati; formato; unità di misura; dati mancanti e incompleti; costa; isole; fasce; valichi e coerenza con i collegamenti; ghiaccio; immagini; determinismo. Quelli sulla climatologia reale saltano finché ERA5-Land non è scaricato.

## 9. Problemi residui

1. **ERA5-Land non scaricato:** serve il tuo token. Tutta la parte climatica è provata solo su dati sintetici.
2. **Min e max climatici** sono del ciclo medio, non giornalieri.
3. **Nessuna correzione con la quota:** da valutare sui dati reali.
4. **Moncenisio** non pertinente, e le stime automatiche senza valico restano basse.
5. ~~**Mappa mai vista nel gioco.**~~ Risolto al §10.
6. **Script `.sh`:** solo controllo di sintassi, manca `python3`. **`fetch_era5_land.ps1`:** provato fino al 401, nessun download reale.
7. **Passaggi negativi:** sui confini costieri il minimo può essere una cella di mare (Le Perthus −33 m).

## 10. E3.2-V: validazione reale

Il gioco è stato avviato solo per il rendering della mappa, in esecuzioni nascoste che si chiudono da sole. Renderer reale: OpenGL 3.3 su Intel UHD 770 [M].

### 10.1 Difetti trovati e corretti

| # | Difetto | Causa | Correzione |
|---|---|---|---|
| D1 | Nessun confine di provincia nella mappa fisica | esclusi nel disegno | tratto lieve `kPhysicalProvinceBorder`, tranne nel dettaglio grossolano |
| D2 | Alpi sfocate e a blocchi da vicino | rilievo a 4096 px; filtro bilineare | immagine di rilievo 8192×4096 e filtro B-spline nello shader |
| D3 | Rettangoli netti sul ghiaccio groenlandese, salto di 9 livelli su 255 [M] | `hash` col seno nel rumore dello shader, preesistente: l'arrotondamento spezza il rumore lungo le sue celle. Le immagini lì sono uniformi [M] | `hash` senza seno; salto scomparso [M]. Cambia anche la trama della pergamena in tutte le modalità, non la sua intensità |
| D4 | Livelli 206-208 del rilievo amplificati su terreno quasi piatto | quantizzazione a 8 bit | zona morta nello shader, solo con il rilievo fine |
| D5 | Il registro chiamava «Natural Earth» anche le immagini nuove | messaggio fisso | messaggio corretto |

La causa di D3 è un'interpretazione [I]: il difetto scompare cambiando solo l'`hash` [M], ma il meccanismo di arrotondamento non è stato osservato direttamente nel driver.

### 10.2 Risoluzione delle immagini

Memoria GPU stimata [S]: byte × 4/3 per le mipmap, che esistevano già. Non è misurata sul driver.

| Opzione | Dettaglio del rilievo | Memoria GPU, terra + mare + rilievo | Esito |
|---|---|---:|---|
| Prima: terra RGBA 4096 | 11,4 px/grado | 78 MB | sfocato oltre 100 px/grado |
| **Rilievo R8 8192 (scelta)** | 22,8 px/grado | **123 MB** | dettaglio doppio per +45 MB |
| Terra RGBA 8192 | 22,8 px/grado, colori inclusi | 212 MB | +134 MB: i colori non ne guadagnano quanto il rilievo |
| Rilievo R8 16384 | 45,5 px/grado | 257 MB | +179 MB, al limite delle immagini accettate |
| Tessere o caricamento per zoom | fino a 120 px/grado | variabile | rifiutato: 933 MB grezzi per un solo canale a 30", gestione asincrona nel renderer |

Nessun caricamento selettivo: a 8192 non serve. Avvio con 5 fotogrammi [M]: da 1,9-2,1 s a 2,1-2,2 s, tre esecuzioni per lato. Disco: +33,6 MB. L'importazione usa circa 168 MB in più durante la lettura di ETOPO [S].

### 10.3 Distanza dalla costa e Caspio

Tre misure distinte, da `.aeclim` versione 2, sui vertici dello strato `sea_zones`. In km, punto più vicino / mediana [M]:

| Provincia | Oceano | Acque aperte | Mare chiuso | Nota |
|---|---:|---:|---:|---|
| Lisbona | 0 / 8 | 0 / 8 | 4.544 / 4.582 | sull'oceano |
| Mosca | 2.266 / 2.309 | 589 / 647 | 1.254 / 1.290 | interna |
| Tirolo | 1.028 / 1.117 | 104 / 204 | 2.612 / 2.714 | vicina all'Adriatico, lontana dall'oceano |
| Soria | 427 / 497 | 129 / 189 | 3.882 / 3.953 | interna |
| Tibet | 2.332 / 2.781 | 439 / 1.012 | 2.236 / 3.095 | interna |
| **Atyrau** | **3.321 / 3.600** | **582 / 995** | **0 / 101** | **sul Caspio: prima risultava semplicemente costiera** |
| Svalbard | 0 / 152 | 0 / 8 | 3.397 / 3.781 | isole |

**Limite:** «oceano» segue le categorie della mappa. Il Golfo di Biscaglia è `gulf` e il Mare del Nord `sea`, quindi contano come acque aperte: il Tirolo dista 1.028 km dalla zona classificata oceano, non dalla costa atlantica in senso comune. Per la continentalità di E3.3 la misura utile sarà probabilmente «acque aperte», da decidere allora.

Il Caspio non è stato toccato: stessa zona, stessa categoria, stesso disegno.

### 10.4 ERA5-Land

**Climatologia: mancante.** Nessun dato scaricato, nessun token, nessun tentativo di accesso. `aeternum_import verify-era5` risponde 0 file su 24, codice 6 [M]. La procedura è in `docs/environment.md`, provata solo su dati sintetici.

### 10.5 Limiti grafici residui

1. **Colori a 11,4 px/grado:** i confini tra classi sono morbidi oltre 100 px/grado. Il rilievo a 300 px/grado resta sfumato: è più leggibile, non più nitido.
2. **Altopiani e deserti** hanno toni vicini: Meseta e Sahara si distinguono per saturazione, non per tinta. La distanza minima della palette è rispettata, ma resta il punto più debole.
3. **Colline e montagne** si confondono nelle catene basse.
4. **Vista del mondo:** i confini sono fitti in Europa, dove il dettaglio non è ancora quello grossolano.
5. **Rilievo nelle altre modalità:** cambia anche lì. Controllata la politica su Europa e Alpi; economia, religione ed evoluzione non viste.
6. **Nessun test automatico sul rendering:** la suite non crea contesti OpenGL. Shader e immagini sono verificati da queste esecuzioni reali, una sola scheda grafica.

### 10.6 Test e determinismo

| Suite | Passati | Falliti | Saltati | Totale |
|---|---:|---:|---:|---:|
| ci | 802 | 0 | 1 | 803 |
| release | 802 | 0 | 1 | 803 |

Saltato: `RealClimate.MonthlyClimateComparesRealPlaces`, che richiede ERA5-Land.

Due importazioni complete danno file identici byte per byte; la terza riconosce che tutto è aggiornato [M].

| File | Byte | SHA-256 |
|---|---:|---|
| environment.aeenv | 723.898 | 984d8cb5… |
| climate.aeclim | 218.571 | 56a3cb65… |
| physical_land.aetimg | 33.554.452 | f5b8234d… (invariato) |
| physical_relief.aetimg | 33.554.452 | 595d262b… |
| physical_sea.aetimg | 25.165.844 | 01b79128… (invariato) |

Screenshot reali, prima e dopo: `artifacts/environment-e3/screenshots/`.

## 11. Climatologia reale: CHELSA V2.1

Sostituisce ERA5-Land come fonte. Nessuna meccanica la usa. Metodo, unità e procedura di verifica: `docs/environment.md`.

**Fonte:** CHELSA-monthly V2.1. Karger, D. N., Brun, P., Zilker, F. (2025), EnviDat, doi:10.16904/envidat.686. Modello: Karger et al. (2017), Sci. Data 4, 170122. Dati CC0 1.0 [V]. Forzato da ERA5 secondo i metadati dei file [M], ma non è ERA5-Land.

**Acquisizione [M]:** 1.440 file di 1.440 (4 variabili, 30 anni, 12 mesi), senza account né token. Scaricati con HTTP Range solo intestazione e panoramiche fino a 2′: 26,3 GB invece di 235,9 GB, in 52 minuti con 8 connessioni.

**Risultati [M]:**

| Stato | Province |
|---|---:|
| Misurate, media spaziale | 2.932, di cui 1 in parte (Antartide, copertura 99,9 %) |
| Derivate, campionamento puntuale: la cella sotto il punto etichetta | 2 (Città del Vaticano, Isole del Mar dei Coralli) |
| Mancanti | 0 |

Medie 1991-2020 [M]:

| Provincia | Gennaio °C (min / max) | Luglio °C (min / max) | Pioggia annua | Gennaio / luglio mm |
|---|---|---|---:|---|
| Lisbona | 11,0 (8,3 / 13,7) | 20,5 (17,2 / 24,9) | 641 | 78,5 / 4,0 |
| Mosca | −7,0 (−9,8 / −4,9) | 19,1 (14,7 / 23,2) | 679 | 47,9 / 82,1 |
| Milano | 3,4 (−0,5 / 7,0) | 24,7 (18,6 / 29,2) | 926 | 50,4 / 55,5 |
| Padova | 2,5 (−1,9 / 6,3) | 23,1 (17,0 / 27,2) | 1.081 | 45,7 / 95,3 |
| Venezia, tutta | 0,7 (−3,7 / 3,9) | 20,3 (14,7 / 23,9) | 1.204 | 55,8 / 118,1 |
| Tirolo | −7,3 (−12,6 / −3,6) | 11,9 (5,9 / 16,2) | 1.475 | 83,3 / 191,9 |
| Grigioni | −9,1 (−14,6 / −5,6) | 10,9 (4,8 / 15,0) | 1.574 | 86,1 / 172,5 |
| Yakuzia | −33,9 (−36,2 / −30,3) | 14,6 (9,8 / 18,4) | 454 | 15,7 / 80,5 |
| Meghalaya | 14,0 (8,9 / 19,4) | 25,1 (22,1 / 27,0) | 4.031 | 14,3 / 790,6 |
| Antofagasta | 15,4 (9,2 / 21,8) | 8,1 (1,5 / 15,4) | 87 | 20,6 / 5,4 |

Quota dentro una provincia, luglio [M]: Venezia pianura 24,3 °C, montagna 13,9 °C; Bergamo pianura 24,5 °C, montagna 13,9 °C.

**Riproducibilità [M]:** due importazioni complete danno file identici byte per byte; la terza riconosce che tutto è aggiornato.

| File | Byte | SHA-256 |
|---|---:|---|
| environment.aeenv | 723.898 | 7c8ff736… |
| climate.aeclim | 1.322.505 | c61c7953… |
| physical_land.aetimg | 33.554.452 | f5b8234d… (invariato) |
| physical_relief.aetimg | 33.554.452 | 595d262b… (invariato) |
| physical_sea.aetimg | 25.165.844 | 01b79128… (invariato) |

**Limiti:**
1. **Risoluzione di elaborazione 2′ (circa 3,7 km); quella nativa di CHELSA è 30″ (circa 1 km).** Scelta confermata il 3 novembre 2026. Il dato a 30″ non è stato letto per intero. Province più piccole di una cella ne prendono il valore, mare costiero compreso.
2. **Difetto del dato originale al Polo Sud:** 350 valori impossibili in 5 file di `pr`, a sud di 89,9° S, esclusi. Vedi `docs/environment.md`. Non è stato segnalato agli autori.
3. **Antartide non validata:** 339 mm annui dal dato, un valore che non ho confrontato con una fonte indipendente.
4. **Fasce dei test:** ampie, attorno a normali climatiche note. Trovano unità, mesi o luoghi sbagliati, non errori di pochi decimi.
5. **Un clima moderno:** 1991-2020, non quello del 1444-1821.
6. **`tasmax` sotto `tas` o uguale:** 5 province-mese su 35.208, al massimo di 0,2 °C. Valori non toccati; vedi `docs/environment.md`.

## 12. E3.3: modello climatico stagionale

*In parte superato dal §14: giorni di gelo, fango e stress da calore sono stati ridefiniti come indicatori esplorativi, e il giudizio sui parametri è cambiato.*

Metodo, formule, unità e parametri: `docs/environment.md`. Nessuna meccanica usa il modello. Non è stata scaricata nessuna nuova serie di dati e non è stata aggiunta nessuna dipendenza.

### 12.1 Audit dell'architettura [M]

| Domanda | Risposta |
|---|---|
| Chi legge il clima | solo importatore e test. `src/sim`, `src/game` e `src/app` non includono `world/climate.hpp` |
| `climate.aeclim` | era versione 3: 2.934 province, 5 gruppi, 12 mesi di 4 variabili, costa, 16 fasce di area, valichi |
| Dipendenze | `world.aegeo` → `environment.aeenv` → `climate.aeclim`, tutti da `aeternum_import environment`. Il modello li legge, non li scrive |
| Tempo del motore | la simulazione avanza a giorni interi, 1444-1821 (`sim/clock.hpp`, `data/rules/time.json`); le regole economiche hanno anche passi mensili. Il clima è mensile |
| Stagioni nel codice | nessuna. `war_scene` e `military` citano l'attrito, che non dipende dal clima |
| Correzioni con la quota già applicate | nessuna nel codice. Il progetto P1.4.1 ne proponeva una fissa: annotato come superato |
| Dati sovrapposti | Köppen è solo in `.aeenv`; le 8 bande di `.aeenv` e le 16 fasce di `.aeclim` descrivono la stessa distribuzione; `surface.snow_ice` ed `ice_cells` misurano il ghiaccio in due modi. Innocui, ma da non sommare |
| ModE-RA | **non è nel progetto**: nessun file, nessun codice, nessuna voce nel registro. Solo citazioni nei documenti di audit |

**Una differenza dal brief:** ModE-RA non copre solo il 1444-1500. Copre il **1421-2008**; il 1444-1500 è il periodo in cui è l'unica fonte globale. La sua intestazione NetCDF dichiara 7.056 mesi, cioè 588 anni [M].

### 12.2 Un cambiamento ai dati: `.aeclim` versione 4

**Motivo:** una media provinciale non descrive le montagne. Innsbruck, a luglio, è sbagliata di 7,6 °C con la media del Tirolo e di 0,9 °C con la sua fascia.

**Che cosa si aggiunge:** i valori CHELSA stratificati per la quota ETOPO: 18.715 fasce in 2.932 province. Il file passa da 1,32 a 3,14 MB.

**Che cosa non cambia [M]:** tutti i valori della versione 3, confrontati campo per campo: province, gruppi, costa, fasce di area, valichi e fonti sono identici. `environment.aeenv` differisce solo in 16 byte, impronta e checksum. Le tre immagini fisiche hanno gli stessi hash. Download e `chelsa_monthly.lock` sono invariati.

**Riproducibilità [M]:** due importazioni complete danno file identici byte per byte; la terza riconosce che tutto è aggiornato.

| File | Byte | SHA-256 |
|---|---:|---|
| environment.aeenv | 723.898 | 3bd7f472… |
| climate.aeclim | 3.140.794 | 2c9e48fb… |

Questi hash sostituiscono i due di §11.

### 12.3 La quota: nessun secondo gradiente

CHELSA abbassa già la temperatura in quota con gradienti dinamici [V]. Il modello non aggiunge nulla: legge. Il gradiente si può però misurare dentro le province [M]:

| | °C per km |
|---|---:|
| Mediana mondiale, gennaio | 5,11 |
| Mediana mondiale, luglio (2.003 province) | 5,34 |
| Alpi, luglio | 5,26 |

Sono valori plausibili, sotto i 6,5 dell'atmosfera standard; il confronto con i 5-6 °C per km osservati sulle Alpi è a memoria [NV]. Una correzione aggiunta li porterebbe a circa 12 °C per km.

### 12.4 Validazione geografica

**Contro stazioni [M].** Le normali vengono dai riquadri climatici di Wikipedia in inglese, che citano i servizi nazionali; 1991-2020, Kiruna 2002-2021. Sono misure a terra, ma lette da una fonte secondaria. Scarto del modello in °C, fascia della stazione e media provinciale, e rapporto delle piogge:

| Stazione | Gennaio fascia / provincia | Luglio fascia / provincia | Pioggia modello / stazione | Tolleranza |
|---|---:|---:|---:|---:|
| Lisbona | −0,7 / −0,8 | −2,7 / −2,7 | 0,80 | 3 °C |
| Mosca | −0,8 / −0,8 | −0,5 / −0,6 | 0,95 | 3 °C |
| Innsbruck | 0,0 / −6,9 | −0,9 / −7,6 | 1,31 | 3 °C |
| Lione | −0,5 / −1,0 | −0,9 / −1,8 | 1,02 | 3 °C |
| Göteborg | −1,4 / −1,6 | −1,3 / −1,4 | 0,91 | 3 °C |
| Varsavia | −0,2 / −0,2 | −0,5 / −0,5 | 1,07 | 3 °C |
| Atene | −0,3 / −1,3 | −1,9 / −2,9 | 1,03 | 3 °C |
| Singapore | −0,7 / −0,7 | −0,9 / −0,9 | 1,13 | 3 °C |
| Riad | 0,6 / 0,7 | −0,6 / −0,7 | 0,91 | 7 °C |
| Kiruna | 1,7 / 1,7 | −0,2 / −0,1 | 1,68 | 7 °C |
| Manaus | −0,8 / −0,8 | −2,0 / −2,1 | 1,06 | 7 °C |
| Nuuk | −4,2 / −15,4 | −1,3 / −12,1 | 1,45 | 7 °C |
| Jakutsk | 2,1 / 3,0 | −6,5 / −5,3 | 1,51 | 7 °C |

Le stazioni urbane risultano più calde, come ci si aspetta. Quote di Lisbona, Innsbruck, Göteborg, Kiruna, Riad, Manaus, Nuuk, Varsavia, Atene e Singapore sono approssimate da me, non lette dalla pagina; la fascia è larga 200 m, e Nuuk e Jakutsk stanno in province enormi, quindi il confronto dice poco.

**Coppie [M]:**

| Confronto | Valore atteso | Ottenuto |
|---|---|---:|
| Lisbona − Mosca, gennaio | 15…21 °C (stazioni 18,0) | 18,0 |
| Lisbona − Mosca, luglio | 0…5 °C (stazioni 3,5) | 1,4 |
| Milano − Aosta, gennaio e luglio | almeno 8 °C | 12,2 e 13,2 |
| Vaucluse − Vallese, luglio | almeno 8 °C | 12,9 |
| Scania − Norrbotten, gennaio | 8…16 °C (Göteborg − Kiruna 13,2) | 11,0 |
| Attica − Masovia, gennaio | 8…14 °C (Atene − Varsavia 11,7) | 10,6 |
| Escursione annua Singapore / Riad | sotto 3 / sopra 15 °C | 1,6 / 20,8 |
| Pioggia annua Singapore / Riad | almeno 15 volte | 2.382 / 86 mm |
| Neve perenne Sermersooq / Murmansk | sì / no | sì / no |
| Mosca, fango gennaio / aprile / luglio / ottobre | nullo / massimo / basso / medio | 0,00 / 1,00 / 0,00 / 0,22 |
| Tirolo, 400-600 m contro 2.500-3.000 m, luglio | almeno 6 °C | controllato da un test |

**Su tutto il mondo [M]:**

| Controllo | Risultato |
|---|---|
| Mese più caldo nell'estate giusta | 1.410 su 1.416 a nord del tropico; 142 su 143 a sud |
| Classe Köppen principale uguale alla mappa di Beck 2018 | 2.595 su 2.930 (88,6 %) |
| Pianura più calda della montagna della stessa provincia, luglio | 1.398 su 1.411 |
| Escursione annua a 40-55° sotto 500 m, per distanza dalle acque aperte | 16,1 °C sotto 100 km; 21,5 fino a 500; 26,2 fino a 1.000; 33,1 oltre |
| Province confinanti, massima differenza gennaio o luglio | mediana 1,5 °C; 99 % sotto 13,1 °C |
| Salti non spiegati dalla quota (oltre 5 °C più 8 °C per km) | 0 su 4.285 fra province compatte; 88 su 7.103 in tutto, fra province enormi (Canada, Stati Uniti, Cina, Russia) |
| Ghiaccio di WorldCover oltre metà della provincia | 9 province, tutte con neve perenne nel modello |
| Neve perenne senza ghiaccio in WorldCover | 3: Antartide (2 voci) e Bouvet, dove WorldCover non dà ghiaccio; non un conflitto dimostrato |
| Fascia più bassa con neve perenne | 3.000 m nelle Alpi; 6.000 Tibet; 5.000 Ancash e Ladakh; 4.000 Pamir; 3.000 Columbia Britannica; 1.750 Nordland; 1.000 Islanda occidentale; nessuna in Kenya centrale |
| Suolo medio, oltre 1.500 mm annui / sotto 250 mm | 0,80 / 0,00 |
| Minima ≤ media ≤ massima | violata in 2 province-mese, già note (§11) |

**Difetto del modello trovato dalla validazione:** **evaporazione dai mesi gelati:** Kiev risultava in siccità a gennaio (0,71). **Corretto:** nessuna domanda sotto 0 °C. La stessa idea è in Thornthwaite.

Due errori corretti prima della prima misura, quindi non trovati dalla validazione: una fusione che avrebbe lasciato sempre metà del manto, risolta con la fusione completa da 8 °C, e una soglia Köppen raddoppiata. Le regole di Peel 2007 erano scritte a memoria; in E3.4 sono state confrontate con la tabella dell'articolo e sono corrette.

**Difetti rimasti:** in Sogn og Fjordane il modello non ha neve perenne, nonostante il Jostedalsbreen: il ghiacciaio dipende dalla neve abbondante su rilievi che la cella a 2′ non risolve. Il Nordland esce troppo alto. Il modello è meno affidabile sui ghiacciai marittimi.

**Sensibilità, parametro ±20 %:** variazione assoluta media per provincia-mese. Il parametro più influente sul fango è `wet_input_full_mm_per_day` (0,015), sulla siccità `soil_capacity_mm` (0,009), sul manto `all_rain_above_c` (0,9 mm), sul gelo `spread_per_range` (0,15 giorni). Il rapporto di `climate-model` le elenca tutte. In media pesano poco, ma la media comprende molte province dove quell'indice è sempre zero: non vuol dire che localmente siano trascurabili.

**Che cosa non è stato validato:**
- nessun conteggio reale di giorni di gelo, spessore del ghiaccio o giorni di neve: le pagine lette non riportavano i primi, e nessun dato è stato confrontato per gli altri;
- nessuna osservazione di fango, umidità del suolo o siccità: quegli indici sono solo plausibili;
- **gli intervalli dei test non sono ciechi:** quelli delle coppie derivano dalle stazioni, ma li ho scritti dopo aver visto i risultati. Non sono una previsione superata;
- Beck 2018 non è del tutto indipendente: anch'essa deriva da prodotti climatici.

### 12.5 Affidabilità

| Grandezza | Affidabilità | Perché |
|---|---|---|
| Temperature mensili, province compatte | alta | stazioni entro 3 °C, spesso entro 1 |
| Temperature per fascia, montagna | medio-alta | Innsbruck ottima; cella a 2′, senza aria fredda di valle |
| Pioggia mensile | media | rapporto 0,80-1,31 in province compatte; in quelle grandi e a nord fino a 1,68 |
| Mesi di gelo, classe climatica | medio-alta | deriva direttamente dalle temperature; 88,6 % con Beck |
| Neve perenne, linea delle nevi | media | giusta nelle Alpi e sulle calotte, non sui ghiacciai marittimi |
| Manto nevoso, fusione, suolo | media-bassa | schema pubblicato, parametri non tarati |
| Giorni di gelo, giorni molto caldi | bassa | dispersione non tarata |
| Ghiaccio su acqua | bassa | ordine di grandezza |
| Fango | bassa | scelta di progetto, senza osservazioni |
| Stress da calore | bassa | manca l'umidità |

### 12.6 Storia: solo progetto, niente implementato oltre un'interfaccia

Oggi ogni anno 1444-1821 ha il clima di riferimento 1991-2020, dichiarato come tale.

**ModE-RA verificato sulla fonte [V, M]:** paleo-rianalisi mensile, CC BY 4.0, anomalie rispetto al 1901-2000, celle di circa 1,8°, in NetCDF-3 classico e quindi leggibile senza HDF5. Cartella pubblica NCEI, senza account:

| File (in `ModE/ModE-RA/ensstat/`) | Byte |
|---|---:|
| `ModE-RA_ensmean_temp2_anom_wrt_1901-2000_1421-2008_mon.nc` | 520.294.712 |
| `ModE-RA_ensmean_totprec_anom_wrt_1901-2000_1421-2008_mon.nc` | 520.295.220 |
| `ModE-RA_ensstd_temp2_anom_wrt_1901-2000_1421-2008_mon.nc` | 520.294.068 |
| `ModE-RA_ensstd_totprec_anom_wrt_1901-2000_1421-2008_mon.nc` | 520.294.572 |

*Corretto in E3.4: `ModE-RAclim/` non è una climatologia, ma un esperimento di sensibilità. Non serve. Il metodo qui sotto è superato dal §13.*

**Metodo proposto, delta [I]:**
```
ΔT(anno, mese) = A(anno, mese) − media di A sul 1991-2008
T storica = T CHELSA 1991-2008 + ΔT
pioggia storica = pioggia CHELSA 1991-2008 · rapporto, limitato
```
- **Perché non valori assoluti:** ModE-RA contiene il bias del modello, e la climatologia dichiarata lo dice.
- **Baseline:** ModE-RA usa il 1901-2000 e finisce nel 2008; CHELSA qui è 1991-2020. Il periodo comune è il **1991-2008**: ModE-RA va riportato lì, e la media CHELSA 1991-2008 si ricalcola dai file già scaricati.
- **Risoluzione:** 1,8° è una cella per diverse province europee. L'anomalia è di grande scala, e il dettaglio resta quello di CHELSA.
- **Stesso `ΔT` per media, minima e massima:** un'assunzione, perché ModE-RA non ha minima e massima.
- **Dove non c'è segnale:** se lo spread dell'ensemble è grande rispetto all'anomalia, questa si dichiara assente e non si applica. La soglia va misurata sui dati.

**Periodi e strategia [V]:**

| Periodo | Dati assimilati da ModE-RA | Uso proposto |
|---|---|---|
| 1444-1657 | solo proxy e documenti | anomalie di temperatura stagionali, emisfero nord; precipitazione con cautela |
| 1658-1800 | più strumenti, soprattutto in Europa | anomalie mensili dove lo spread lo consente |
| Emisfero sud prima del 1800 | «sparse» | riferimento moderno, senza anomalia |
| 1800-1821 | più osservazioni | anomalie; attenzione al trend di precipitazione del XIX secolo nelle regioni secche, segnalato dagli autori |

**Piccola Era Glaciale:** nessuna penalità uniforme. Se ModE-RA mostra anni o regioni più freddi, entrano come anomalie di quegli anni e di quelle regioni; altrimenti non entra nulla.

**Che cosa esiste già:** `ClimateAnomaly` e il suo uso nel modello, provati solo con valori scritti a mano per verificarne l'aritmetica. **Non** esistono lettore NetCDF, file storico o anomalie reali.

### 12.7 Prima dell'uso nel gioco [progetto]

- **Giorni e mesi:** il motore è giornaliero, il clima mensile. Si potrà interpolare la temperatura attesa fra i centri dei mesi, senza mai generare eventi. Non implementato.
- **Determinismo:** i risultati vanno calcolati all'importazione e scritti in un file, così che la simulazione non dipenda dalle funzioni matematiche della macchina.
- **Quale valore per una provincia:** media provinciale o fascia dell'area abitata. La scelta spetta a E4.

### 12.8 Test

41 test nuovi in `tests/test_climate_model.cpp`: 17 di aritmetica e formato con mesi scritti a mano, 24 sui dati reali, che vengono saltati se questi mancano.

| Suite | Passati | Falliti | Saltati | Totale |
|---|---:|---:|---:|---:|
| ci | 858 | 0 | 0 | 858 |
| release | 858 | 0 | 0 | 858 |
| release senza il campione GRIB | 857 | 0 | 1 | 858 |

Il test saltato è `Grib.ReadsARealEra5FileWhenOneIsGiven`. `verify-chelsa` esce con 0; `aeternum_validate` dà 0 errori e 1 avviso, lo stesso di prima. Impronta dei risultati del modello: `30c6c1732bef3ec1`.

## 13. E3.4: clima storico da ModE-RA

*Le classi `Constrained`, `Weak` e `Simulation` con soglie 0,8 e 0,95 sono superate dal §14. I valori di anomalia e incertezza non sono cambiati.*

Metodo, formule e formato: `docs/environment.md`. Nessuna meccanica usa questi dati.

### 13.1 Stato di partenza [M]

SHA-256 prima e dopo: invariati `climate.aeclim` (`2c9e48fb…`), `environment.aeenv` (`3bd7f472…`), `world.aegeo` (`996bdd7a…`), le tre immagini fisiche e `chelsa_monthly.lock`. È cambiato solo `climate_model.json`, per la sezione `history` e per un parametro corretto (§13.6).

### 13.2 Acquisizione

| | |
|---|---|
| WDCC [V] | `ModE-RA_s14203-18501_ensanom`, 13,57 GiB, «registered users»: **il download richiede un account, non usato** |
| NOAA NCEI [V] | stessi nomi di file, cartella pubblica, indicata dal readme degli autori. 28 file da 520 MB corrispondono ai 13,57 GiB di WDCC [M]. Stesso prodotto per struttura e metadati; non ho potuto confrontare gli hash con WDCC |
| Scaricati [M] | 6 file, 3.121.761.812 byte: media e dispersione ModE-RA, dispersione ModE-Sim, per `temp2` e `totprec`. Nessun membro individuale |

Rispetto ai 2,08 GB previsti in E3.3 ho aggiunto i 2 file di dispersione di ModE-Sim: l'articolo definisce l'affidabilità con il loro rapporto.

**`verify-modera` [M]:** griglia uguale nei 6 file (ModE-Sim chiama `lat` e `lon` le dimensioni), unità dichiarate, 7.056 mesi, un solo passo anomalo dell'asse del tempo, l'ottobre 1582 del passaggio al calendario gregoriano (ModE-Sim usa il proleptico, senza quel salto), valori finiti. Media 1901-2000 per cella e mese: 99 % entro 0,059 K e 1,3 mm; massimo 0,135 K e 4,8 mm. Non è zero esatto, e ho scelto io la soglia del controllo (0,1 K e 2 mm sul 99 %).

### 13.3 Periodo comune 1991-2008 [M]

Anomalie di ModE-RA e CHELSA, ciascuna dalla propria media, sulle celle di ModE-RA:

| Regione | Celle-mese | T, correlazione | T, RMSE K | Pioggia, correlazione |
|---|---:|---:|---:|---:|
| Europa | 108.000 | 0,96 | 0,46 | 0,75 |
| Nord America | 244.944 | 0,84 | 1,11 | 0,58 |
| Asia a nord di 25° | 386.640 | 0,89 | 0,97 | 0,40 |
| Tropici | 512.352 | 0,60 | 0,56 | 0,30 |
| A sud dei tropici | 131.112 | 0,80 | 0,57 | 0,47 |
| Mondo | 1.991.520 | 0,77 | 0,97 | 0,33 |

**Non è una validazione indipendente:** CHELSA deriva da ERA5, e sia ERA5 sia ModE-RA assimilano osservazioni di quegli anni. Mostra che unità, mesi, griglia e raccordo sono giusti, non quanto sia affidabile il XVI secolo.

Media dell'anomalia 1991-2008 sulle terre: +0,62 K rispetto al 1901-2000. CHELSA 1991-2008 è 0,18 K sotto il 1991-2020: senza il raccordo la differenza finirebbe nei valori.

**Additivo o moltiplicativo [M].** Alla scala della cella i due metodi coincidono per costruzione: il mio primo confronto non provava nulla. Vanno confrontati nel trasferimento alla provincia, rispetto a CHELSA nella provincia (RMSE, mm al mese):

| Classe | Province-mese | Con ModE-RA: somma / fattore | Sorgente perfetta: somma / fattore | Negativi se sommati |
|---|---:|---:|---:|---:|
| Sotto 250 mm annui | 52.056 | 13,9 / 13,9 | 4,6 / 4,7 | 7.642 (15 %) |
| 250-1.500 mm | 401.976 | 35,1 / 35,1 | 15,9 / 14,8 | 8.308 |
| Oltre 1.500 mm | 179.712 | 80,5 / 81,1 | 37,0 / 33,0 | 1.771 |
| Almeno metà montagna | 70.848 | 48,5 / 48,8 | 26,0 / 23,8 | 905 |

«Sorgente perfetta» usa l'anomalia di CHELSA sulle stesse celle grossolane: isola l'errore del trasferimento. Con ModE-RA il fattore non è migliore, perché domina l'errore della fonte. La scelta del fattore si regge su due fatti: niente valori negativi, e un trasferimento migliore quando la fonte è buona. Fattori al limite (0 o 5): 0,9 % dei contributi di cella.

### 13.4 Continuità e confini [M]

| Controllo | Risultato |
|---|---|
| Cambio di set del modello, 1850/51: media delle terre su 20 anni | 0,069 K, sotto il 95° percentile degli altri anni (0,157 K) |
| Spread medio attorno al 1851 | 0,60 K prima, 0,58 K dopo |
| Differenza di anomalia fra province confinanti, 99 %, 4 mesi campione | 1,41 K bilineare, 1,63 K con la cella più vicina |
| Fattore di pioggia negativo | nessuno |
| Differenze fra fasce altimetriche | identiche al riferimento, verificato da un test |
| Costruzione ripetuta | file identici byte per byte, SHA-256 `28fca5ac…`, 165.674.773 byte |

Il controllo del 1850/51 riguarda la media delle terre: non esclude salti regionali.

### 13.5 Affidabilità nel tempo [M]

Quota di spread rimasta dopo l'assimilazione (temperatura), e quota di mesi `Simulation`:

| Regione | 1444-1499 | 1500-1657 | 1658-1800 | 1801-1850 | 1851-1900 | 1901-2008 |
|---|---:|---:|---:|---:|---:|---:|
| Europa | 0,90 (52 %) | 0,67 (6 %) | 0,49 (1 %) | 0,29 (0 %) | 0,18 (0 %) | 0,16 (0 %) |
| Nord America | 0,94 (70 %) | 0,93 (67 %) | 0,83 (39 %) | 0,53 (4 %) | 0,26 (0 %) | 0,18 (0 %) |
| Asia a nord di 25° | 0,97 (86 %) | 0,96 (73 %) | 0,91 (47 %) | 0,74 (13 %) | 0,46 (1 %) | 0,34 (0 %) |
| Tropici | 1,00 (99 %) | 0,99 (99 %) | 0,99 (94 %) | 0,94 (63 %) | 0,84 (21 %) | 0,79 (12 %) |
| A sud dei tropici | 1,00 (98 %) | 0,99 (94 %) | 0,98 (89 %) | 0,95 (69 %) | 0,62 (7 %) | 0,53 (4 %) |

**La conseguenza per il gioco è forte:** fra il 1444 e il 1800, fuori da Europa e in parte Nord America, le anomalie sono quasi solo il modello. Per la pioggia va peggio: in Europa la quota rimasta è 0,99 nel 1444-1499 e 0,79 nel 1658-1800.

### 13.6 Revisione delle formule di E3.3

La classificazione completa è in `docs/environment.md`.

**Correzioni, perché le fonti dicono altro:**
- **Giorni di metà mese:** avevo una lista mista scritta a memoria. Ora il 15 di ogni mese, come negli esempi FAO-56.
- **Ghiaccio su acqua:** da 1,7 a 2,45 cm per radice di grado-giorno (3,5 · 0,7). Il massimo di Mosca passa da 43 a 62 cm.
- **`ModE-RAclim`:** in §12.6 l'avevo descritto come climatologia, ed era sbagliato.

**Non corretti, perché non ho una fonte che dica altro:** `melt_fraction_max`, `soil_capacity_mm` e `direct_runoff_fraction` restano valori ricordati a memoria. Il brief chiede di non usarli così, e cambiarli senza fonte sarebbe peggio: sono classificati come non sufficientemente supportati.

### 13.7 Confronti storici [M]

**Non indipendenti:** ModE-RA assimila documenti e strumenti, e l'articolo non permette di escludere che includa queste serie. Sono un controllo della catena dal file alle province.

Anni documentati, Europa centrale (5-16° E, 45-52° N), rispetto al 1991-2020:

| Periodo | ΔT °C | Fattore pioggia | Spread °C | Spread rimasto |
|---|---:|---:|---:|---:|
| Estate 1816 | −4,48 | 1,20 | 0,22 | 0,15 |
| Gennaio 1709 | −5,63 | 1,31 | 0,60 | 0,30 |
| Estate 1540 | 0,07 | 0,82 | 0,56 | 0,30 |
| Estate 1789 | −2,71 | 1,15 | 0,25 | 0,17 |
| Luglio 1783 | −0,74 | 0,84 | 0,22 | 0,14 |
| Estate 1816, Asia tropicale | −0,97 | 0,72 | 0,57 | 0,98 |

La siccità del 1540 e l'estate umida del 1789 sono quelle discusse nell'articolo. L'ultima riga è il caso opposto: il segnale c'è, ma è quasi solo il modello.

**Central England Temperature** (Met Office, serie da stazioni), contro la media di 3 province inglesi; una verifica una tantum, con la serie non conservata nel progetto:

| Periodo | Correlazione mensile | RMSE °C | Dev. std modello / CET |
|---|---:|---:|---|
| 1659-1700 | 0,84 | 0,71 | 1,13 / 1,32 |
| 1701-1750 | 0,87 | 0,64 | 1,09 / 1,28 |
| 1751-1800 | 0,95 | 0,44 | 1,28 / 1,34 |
| 1801-1850 | 0,97 | 0,37 | 1,35 / 1,42 |
| 1851-1900 | 0,98 | 0,30 | 1,37 / 1,43 |
| 1901-1950 | 0,98 | 0,26 | 1,26 / 1,33 |
| 1951-2008 | 0,97 | 0,34 | 1,27 / 1,35 |

**Gli estremi sono smorzati**, rispetto al 1961-1990: gennaio 1684 −4,4 contro −6,8 °C; gennaio-febbraio 1740 −3,7 contro −6,0; gennaio 1709 −4,7 contro −5,3. Luglio 1783 +1,8 contro +2,8.

**Cautele:** l'Inghilterra è il caso più favorevole del mondo, e non vale per altri luoghi. Gli autori riportano inoltre, per la media europea preindustriale e rispetto a L2004, una correlazione di sole 0,27 sul 1659-1850: un altro metodo e un'altra scala temporale, ma un avvertimento utile.

### 13.8 Test

24 test nuovi in `tests/test_climate_history.cpp`: 12 sintetici, 12 sui dati reali, che vengono saltati se questi mancano.

| Suite | Passati | Falliti | Saltati | Totale |
|---|---:|---:|---:|---:|
| ci | 882 | 0 | 0 | 882 |
| release | 882 | 0 | 0 | 882 |
| release senza il campione GRIB | 881 | 0 | 1 | 882 |

Il test saltato è `Grib.ReadsARealEra5FileWhenOneIsGiven`. `verify-modera` e `verify-chelsa` escono con 0; `aeternum_validate` dà 0 errori e 1 avviso, lo stesso di prima. Impronta del modello stagionale dopo le correzioni: `c115d285184155c6`.

**Trovato dai test e corretto:** `source_cells` valeva 0 nelle province enormi. **Gli intervalli dei test sui dati reali non sono ciechi:** li ho scritti dopo aver visto i risultati.

## 14. E3.4: revisione conclusiva

Nessuna meccanica usa questi dati. I gruppi di formule e la classificazione sono in `docs/environment.md`.

### 14.1 Provenienza NOAA [V, M]

| Voce | Record NOAA 38239 | Pubblicazione e file |
|---|---|---|
| Identità | «ModE-RA Global Climate Reanalysis from 1421-2008 CE», doi:10.25921/e9ww-z810, versione 1.0, depositato il 14 giugno 2023 | L'articolo nomina NOAA e WDCC come archivi; il DOI citato è quello WDCC |
| Periodo | 1421-2008 CE | Uguale; 7.056 mesi nei file |
| Variabili | ricostruzioni di temperatura dell'aria e precipitazione | `temp2` K, `totprec` kg m⁻² s⁻¹ |
| Risoluzione | non indicata | T63, circa 1,8°; 192×96 nei file |
| Ensemble | non indicato | 20 membri; media, spread, minimo, massimo |
| Licenza | **nessuna: campi vuoti.** Chiede di citare pubblicazione, risorsa, DOI e data | CC BY 4.0 sul record WDCC dello stesso dataset |

**Differenze trovate:**
- il record NOAA cita l'articolo con il titolo «A 600-year long global monthly paleo-reanalysis of the Modern Era» e 8 autori; la versione pubblicata si intitola «ModE-RA: a global monthly paleo-reanalysis of the modern era 1421 to 2008» e ne ha 10. Nell'attribuzione uso quella pubblicata;
- l'articolo dice NetCDF-4, ma i file NOAA scaricati sono NetCDF-3;
- ModE-RA e ModE-Sim usano nomi di dimensione e calendari diversi.

**Non cercato:** l'uguaglianza con WDCC, che richiede un account e non pubblica hash. Gli SHA-256 locali sono in `data/geo/modera.lock`.

### 14.2 Confronto con USGS 2007-1088 [V, M]

Rapporto letto per intero dal PDF originale. Una correzione rispetto al §13: lo strumento di prima falliva, ma il file si scarica normalmente.

| Passo | Rapporto | Codice | Esito |
|---|---|---|---|
| Neve e pioggia | eq. 1-2 | uguale | conforme |
| `Train` | 3,3 °C | 3,3 | conforme |
| `Tsnow` | −10 sotto 1.000 m, −1 sopra | −1 ovunque | **diverso**, motivato |
| Deflusso diretto | eq. 3-4, 5 % | uguale | conforme |
| Fusione | eq. 5-6, massimo 0,5 | uguale fino a 3,3 °C, poi fino a 1 | **diverso**, motivato |
| PET | Hamon, eq. 7-8 | Hargreaves; Hamon disponibile | **diverso**, motivato |
| PET sotto 0 °C | Hamon resta positiva | zero | **diverso**, scelta di progetto |
| Riserva del suolo | eq. 9, `STC` 150 | uguale | conforme |
| Deflusso dal surplus | `rfactor` 0,5, il resto si conserva | **mancava** | **aggiunto** |

L'interfaccia con il valore predefinito di 200 mm è una figura: l'ho riportata dalla tua indicazione, senza leggerla. Il confronto numerico è in `docs/environment.md`.

**Una correzione:** in §12.4 attribuivo a Thornthwaite l'azzeramento della domanda sotto zero. Non ho letto Thornthwaite 1948, e il rapporto USGS non lo fa: è una scelta di progetto.

### 14.3 Indicatori ridefiniti

| Prima | Ora | Che cosa cambia |
|---|---|---|
| `frost_days`, `ice_days`, `hot_days` | `frost_potential`, `freeze_potential`, `hot_potential` | esposizione 0-1; tolti il conteggio di giorni, la distribuzione normale e `daily_spread` |
| `mud` | `soil`, `saturation_potential`, `mud_potential` | tre grandezze distinte; nessuna è transitabilità |
| `heat_stress` | `thermal_load` | solo aria; nessun valore fisiologico |
| `water_ice_cm` | `sea_ice_potential_cm`, `inland_ice_potential_cm`, `season_freezing_degree_days` | coefficienti 0,7 e 0,9 da casi diversi, non scambiati |

### 14.4 Modalità Constrained [M]

Quota dei mesi di temperatura con supporto relativamente elevato e con prevalenza del modello:

| Regione | 1444-1499 | 1500-1657 | 1658-1800 | 1801-1850 | 1851-1900 | 1901-2008 |
|---|---:|---:|---:|---:|---:|---:|
| Europa | 7 % / 32 % | 46 % / 1 % | 76 % / 0 % | 97 % / 0 % | 100 % / 0 % | 100 % / 0 % |
| Nord America | 3 % / 51 % | 5 % / 51 % | 21 % / 29 % | 69 % / 1 % | 96 % / 0 % | 99 % / 0 % |
| Asia a nord di 25° | 0 % / 65 % | 1 % / 44 % | 4 % / 20 % | 29 % / 3 % | 78 % / 0 % | 97 % / 0 % |
| Tropici | 0 % / 93 % | 0 % / 87 % | 0 % / 70 % | 1 % / 28 % | 12 % / 6 % | 21 % / 3 % |
| A sud dei tropici | 0 % / 94 % | 0 % / 82 % | 0 % / 72 % | 1 % / 42 % | 61 % / 3 % | 81 % / 2 % |
| Mondo | 2 % / 70 % | 13 % / 54 % | 22 % / 40 % | 34 % / 15 % | 52 % / 3 % | 61 % / 1 % |

**Conseguenza:** nel 1444-1499 quasi tutto il mondo resta sul riferimento moderno, l'Europa compresa per il 93 % dei mesi.

**I dati storici non sono cambiati [M]:** il blocco dei mesi di `climate_history.aehist` ha lo stesso SHA-256 (`0a649cf6…`) prima e dopo. Sono cambiati l'intestazione, con versione, limiti e citazione, e l'hash del file.

### 14.5 Test e riproducibilità [M]

12 test nuovi: 9 in `tests/test_climate_model.cpp`, 3 in `tests/test_climate_history.cpp`. Fra questi, le equazioni USGS riscritte a mano contro il modello e il valore 0,68 ricalcolato dalla distribuzione F. Sono sintetici, tranne quelli `Real*`.

| Suite | Passati | Falliti | Saltati | Totale |
|---|---:|---:|---:|---:|
| ci | 894 | 0 | 0 | 894 |
| release | 894 | 0 | 0 | 894 |
| release senza il campione GRIB | 893 | 0 | 1 | 894 |

Il test saltato è `Grib.ReadsARealEra5FileWhenOneIsGiven`. `verify-modera` e `verify-chelsa` escono con 0; `aeternum_validate` dà 0 errori e 1 avviso, lo stesso di prima. Due costruzioni di `climate_history.aehist` danno lo stesso file (165.674.944 byte, `29d0e637…`); due rapporti del modello sono identici. Impronta del modello: `e029013ee680e8fa`.

**Invariati [M]:** `climate.aeclim`, `environment.aeenv`, `world.aegeo`, le tre immagini fisiche e i due lock.

**Nessuna validazione indipendente:** il confronto con CET, gli anni documentati e il periodo 1991-2008 usano osservazioni che ModE-RA può avere assimilato.

### 14.6 Chiusura

E3.4 è conclusa dal punto di vista tecnico, il che **non** equivale all'approvazione delle fonti. Le decisioni del maintainer sono al §15.

## 15. Chiusura di E3 (4 novembre 2026)

**E3 è conclusa.** E4 non è iniziata e nessuna regola di gioco legge questi dati. Decisioni del maintainer:

| Oggetto | Decisione |
|---|---|
| `q < 0,68` | anomalia storica utilizzabile |
| `0,68 ≤ q < 0,99` | riferimento CHELSA |
| `q ≥ 0,99` | prevalentemente modellistico, riferimento CHELSA |
| CHELSA V2.1 | fonte approvata: CC0 1.0, dati doi:10.16904/envidat.686, citazioni di modello e dati separate |
| ModE-RA | fonte approvata: CC BY 4.0 documentata dal record WDCC, doi:10.26050/WDCC/ModE-RA_s14203-18501; distribuzione NOAA, studio 38239, versione 1.0, doi:10.25921/e9ww-z810; attribuzione completa a Valler et al. Il record NOAA non pubblica un campo di licenza autonomo |

**Soglie.** Sono convenzioni operative configurabili, non livelli di confidenza statistica. Il test F ha ispirato il valore 0,68, ma presuppone l'indipendenza fra gli ensemble, che non è pienamente soddisfatta: 0,68 non è una soglia di significatività dimostrata. Dati originali e anomalie restano conservati.

**Fonti.** L'approvazione riguarda la fonte e la sua licenza. Nel registro corrisponde allo stato `verified`, l'unico previsto per l'approvazione di una persona (`docs/data-sources-and-licensing.md`, §4). Non valida le formule ambientali. Restano validi i gradi di affidabilità di `docs/environment.md`, gli indicatori esplorativi e i limiti del §14.5 e della sezione «Limiti» di quel documento.

**Controllo di rilascio.** `aeternum_validate --release` resta bloccato da 11 altre fonti in uso e non approvate (erano 13). Non fanno parte di questa decisione.

**Verifiche [M].** Nessun dato è stato rigenerato. Sono cambiati solo registro, licenze, documenti e `tests/test_sources.cpp`, che segue le approvazioni.

| Suite | Passati | Falliti | Saltati | Totale |
|---|---:|---:|---:|---:|
| ci | 894 | 0 | 0 | 894 |
| release | 894 | 0 | 0 | 894 |
| release senza il campione GRIB | 893 | 0 | 1 | 894 |
