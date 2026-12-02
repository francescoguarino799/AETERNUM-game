# AETERNUM — P1.4.2 / E2: base geografica ambientale (2 novembre 2026)

E2 trasforma le fonti approvate in E1 in un database statico per le 2.934 province e i 7.103 collegamenti terrestri. **Nessuna meccanica lo usa ancora**:
- movimento, battaglie, assedi, economia, IA e salvataggi sono invariati;
- non c'è `environment.json`;
- non ci sono clima, fatica o perdite.

Riferimenti:
- tecnico (comandi, codice, formato del file): [docs/environment.md](../environment.md);
- scelta delle fonti: [MILITARY_ENVIRONMENT_DATA_AUDIT.md](MILITARY_ENVIRONMENT_DATA_AUDIT.md) e [MILITARY_ENVIRONMENT_DATA_SOURCES.md](MILITARY_ENVIRONMENT_DATA_SOURCES.md).

**Convenzioni:**
- **[M]** misurato sull'importazione reale;
- **[T]** verificato da un test;
- **[I]** interpretazione;
- **[D]** decisione di progetto di E2, motivata qui.

## Sintesi dei risultati (importazione reale del 2 novembre 2026) [M]

| | |
|---|---|
| Province elaborate | **2.934**, nell'ordine della mappa; 0 celle contese fra due province |
| Collegamenti elaborati | **7.103** (tutti i confini terrestri della mappa); 0 senza confine comune; 10.978.082 campioni di confine (uno ogni 100 m) |
| Quote | misurate 2.932, derivate 1 (Vaticano), mancanti 1 (Isole del Mar dei Coralli) |
| Terreno | derivato 2.930, mancante 4 (le 2 province antartiche, Vaticano, Isole del Mar dei Coralli) |
| Superficie WorldCover | misurata 2.922, mancante 12 (Antartide e isole fuori dal prodotto); copertura sotto il 90 % solo per 5 arcipelaghi oceanici |
| Clima Köppen | misurato 2.927, derivato da una cella entro 3 km 3, mancante 4 (isolotti e scogliere oceaniche) |
| Collegamenti montani | 571, con 668 tessere GLO-90 tutte lette; passaggio più basso misurato con GLO-90 su 568, derivato da ETOPO su 6.535 |
| Collegamenti che attraversano una catena | 541 |
| Fiumi | 2.744 tratte attraversano almeno un fiume, 2.175 con larghezza misurata; 627 confini seguono un fiume per almeno metà, 565 con larghezza misurata |
| Database | **723.898 byte**; due importazioni con ingressi identici danno file identici byte per byte (§9) |
| Durata | circa 6 minuti per un'importazione completa (CPU singola, release) |

### Confronto con i casi verificati in E1 (‰: pianura, collina, altopiano, montagna) [M]

| Provincia | E1 (estratto europeo) | E2 (globale) | Lettura |
|---|---|---|---|
| Soria | 0 / 60 / 580 / 360 | 0 / 62 / 588 / 350 | la Meseta resta un altopiano con sierre |
| Valladolid | 0 / 0 / 1000 / 0 | 0 / 0 / 1000 / 0 | altopiano |
| Tirolo | 0 / 140 / 0 / 860 | 0 / 140 / 3 / 857 | montagna |
| Kjustendil | 0 / 610 / 0 / 390 | 2 / 610 / 1 / 387 | altipiani balcanici: rilievo basso e montagna, non «tutto montagna» |
| Boumerdès (costa algerina) | 830 / 170 / 0 / 0 | 834 / 166 / 0 / 0 | la costa non è l'Atlante |
| Veliko Tărnovo | 710 / 280 / 0 / 0 | 715 / 283 / 0 / 2 | colline bulgare |
| Baviera | 560 / 170 / 230 / 40 | 559 / 172 / 230 / 39 | mista |
| Flevoland | 1000 / 0 / 0 / 0 | 1000 / 0 / 0 / 0 | pianura sotto il livello del mare (media −4 m) |

Le piccole differenze vengono da tre cambiamenti di E2: pesi d'area, cerchio di 7 km con al massimo 7 righe, mare escluso dal rilievo.

**Fuori dall'Europa** (nuovo in E2):

| Provincia | Pianura | Collina | Altopiano | Montagna |
|---|---:|---:|---:|---:|
| Tibet | 0 | 0 | 115 | 885 |
| Oruro, Altiplano | 0 | 0 | 530 | 470 |
| Amhara | 0 | 46 | 227 | 727 |
| Groenlandia, Qaasuitsup | 72 | 127 | 760 | 41 |

La regola «sopra 2.500 m serve rilievo» rende altopiano l'Altiplano piatto e la calotta groenlandese. Il Tibet resta in gran parte montagna, perché il suo rilievo medio a 7 km è di 886 m.

**Distribuzione globale:**
- **Classe prevalente:** pianura in 1.782 province, montagna in 411, collina in 398, altopiano in 339.
- **Province miste:** 782 (27 %) non hanno nessuna classe sopra il 60 %.
- **Clima:** 1.018 province hanno almeno due classi Köppen sopra il 20 %.

## 1. Architettura geografica

```
data/geo/environment_sources.json     manifesto (versione, licenza, citazione, URL, SHA-256)
scripts/fetch_environment.{ps1,sh}    scarica e verifica; tessere dal piano; lock delle tessere
data/geo/raw/environment/             fonti scaricate (fuori dal repository)
aeternum_import environment           pipeline C++ nell'importatore esistente
  geodata/geotiff      lettore GeoTIFF a finestre (DEFLATE con stb, PackBits, predittori, panoramiche, file parziali)
  importer/environment rasterizzazione delle province, statistiche, confini, fiumi, validazione, rapporto
  world/environment    formato .aeenv, lettura con controlli
data/geo/build/environment.aeenv      database (generato)
data/geo/build/environment_report.txt rapporto leggibile
data/geo/build/environment_tiles.txt  piano delle tessere GLO-90 e WorldCover
```

**Scelte:**
- **[D] File separato da `world.aegeo`.**
  - Ho analizzato il formato attuale: `.aegeo` versione 5, con un'impronta che i salvataggi registrano.
  - Aggiungerci una sezione avrebbe cambiato l'impronta della mappa e quindi toccato i salvataggi, che il brief vieta.
  - `.aeenv` porta l'impronta della mappa per cui è costruito. Un test fallisce se le due non coincidono.
  - Non duplica geometrie: legge province e vicini da `world.aegeo`.
- **[D] Elaborazione a fasce.**
  - La macchina ha 16 GB di RAM con circa 3,7 GB liberi, e ETOPO globale a 30″ è 43.200 × 21.600 celle.
  - Il lettore legge ETOPO per righe dalle sue tessere 256 × 256. Tiene in memoria solo le 15 righe del rilievo a 7 km e una sola provincia per cella.
- **Nessuna dipendenza nuova:**
  - la decompressione DEFLATE usa il decodificatore zlib di `stb_image`, già nel repository, in una copia privata (`STB_IMAGE_STATIC`);
  - lo SHA-256 è quello del progetto, esteso alla lettura a flusso;
  - nessun GDAL o PROJ, né nel gioco né nell'importatore.
- **Determinismo:**
  - **valori interi:** le somme sono intere con pesi d'area interi (cos φ × 1000);
  - **ordine:** i file delle tessere sono ordinati per nome;
  - **impronta:** l'importatore calcola l'impronta degli ingressi dagli SHA-256 di tutti i file e dalla mappa;
  - **file:** ha una checksum FNV-1a.

## 2. Fonti utilizzate, licenze e attribuzioni

| Fonte | Uso in E2 | Licenza | Attribuzione da mostrare |
|---|---|---|---|
| ETOPO 2022 30″ surface (NOAA NCEI), 1.585.813.987 byte, SHA-256 `8630abc4…a9e2` | quote, rilievo, classi, profilo dei confini | CC0-1.0 | citazione richiesta: «NOAA National Centers for Environmental Information. 2022: ETOPO 2022 15 Arc-Second Global Relief Model. https://doi.org/10.25921/fd45-gt74» |
| Copernicus DEM GLO-90 (licenza GLO-90-F) | solo la quota del passaggio sui collegamenti montani | licenza Copernicus, gratuita | «produced using Copernicus WorldDEM-90 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved» + «The organisations in charge of the Copernicus programme by law or by delegation do not incur any liability for any use of the Copernicus WorldDEM-90» |
| ESA WorldCover 2021 v200, panoramica 4 | neve e ghiaccio, nudo, acqua, zone umide | CC BY 4.0 | «© ESA WorldCover project 2021 / Contains modified Copernicus Sentinel data (2021) processed by ESA WorldCover consortium» |
| Köppen-Geiger 2018 (Beck et al.), 1 km | classi climatiche di riferimento 1980–2016 | CC BY 4.0 | Beck, H.E. et al. (2018), *Scientific Data* 5:180214 |
| Natural Earth 5.1.2, fiumi 1:10m | tracciati dei fiumi | pubblico dominio | facoltativa |
| GRWL V01.01 (Allen e Pavelsky 2018) | larghezza misurata dei fiumi | CC BY 4.0 | Allen, G.H., Pavelsky, T.M. (2018), *Science* 361:585 |

- **Dove sono registrate:**
  - voci in `data/sources/registry.json`, in revisione: serve l'approvazione di un manutentore prima del rilascio;
  - riga in `ASSETS_LICENSES.md`;
  - uso di `stb_image` in `THIRD_PARTY.md`.
- **Esclusi come da decisione:** HydroRIVERS, HydroBASINS, OpenStreetMap, FABDEM.
- **Köppen 2023 v2:** non introdotto.

## 3. Metodologia di elaborazione

1. **Ingressi.**
   - ETOPO è obbligatorio: senza di esso l'importazione si ferma e non scrive nulla.
   - Ogni altra fonte assente o illeggibile lascia i suoi campi «mancanti» e compare nel rapporto.
   - Un file danneggiato è un errore se è ETOPO, altrimenti un avviso [T].
2. **Rasterizzazione delle province.**
   - Una scansione per righe di tutte le province insieme, con gli stessi anelli di `world.aegeo`.
   - Una cella appartiene alla provincia che ne contiene il centro.
   - Lo stesso codice serve per ETOPO, per le panoramiche di WorldCover e per il piano delle tessere a 0,1°.
3. **Per ogni cella ETOPO di terra** (cella dentro una provincia):
   - **quota:** intera, in metri;
   - **pendenza:** differenze centrali sulle celle di terra vicine;
   - **rilievo locale:** massimo meno minimo nel cerchio di 7 km (Kapos et al. 2000), calcolato **solo sulle celle di terra**;
   - **classe del terreno** (§4).
4. **Statistiche per provincia**, pesate per area (§5).
5. **Confini.**
   - **Confine comune:** i segmenti degli anelli di una provincia i cui due vertici appartengono anche all'altra. La partizione delle province condivide i vertici esatti, e nessun collegamento resta senza confine [M].
   - **Campioni:** uno ogni 100 m. Ogni campione prende quota e classe della sua cella ETOPO, e la quota GLO-90 sui collegamenti montani (§6).
6. **Fiumi.**
   - **Natural Earth:** solo `featurecla = River` (le linee mediane dei laghi no).
   - **GRWL:** solo `lakeFlag = 0`.
   - Dettagli al §7.
7. **Validazione.**
   - Le quote del terreno sommano a 1000.
   - Il database rilegge sé stesso con tutti i controlli del lettore prima di essere scritto.
   - Il rapporto riassume stati, eccezioni e campioni.

## 4. Classificazione del terreno

Le quattro classi dell'audit E1, cella per cella:

| Classe | Regola | Fonte |
|---|---|---|
| montagna | 1.000–1.500 m con pendenza ≥ 5° o rilievo a 7 km > 300 m (Kapos 5); 1.500–2.500 m con pendenza ≥ 2° (Kapos 4); **≥ 2.500 m con pendenza ≥ 5° o rilievo > 300 m** | Kapos et al. 2000 / UNEP-WCMC |
| collina | 300–1.000 m con rilievo a 7 km > 300 m | Kapos classe 6 |
| altopiano | non montagna né collina, quota ≥ 500 m | Meybeck et al. 2001: gli altipiani partono da 500 m |
| pianura | il resto | — |
| non classificato | cella senza quota valida; calotta antartica (§8) | — |

**Due correzioni motivate rispetto all'audit E1:**
- **[D] Sopra 2.500 m serve rilievo.**
  - Kapos classifica come montagna ogni cella oltre 2.500 m, per un criterio bioclimatico.
  - Il brief chiede di non confondere quota elevata e montagna. Un altopiano alto e piatto (Altiplano, ghiaccio della Groenlandia) diventerebbe montagna solo per la quota.
  - Sopra 2.500 m applico quindi lo stesso controllo di rilievo della classe 5 di Kapos. Sotto i 2.500 m le regole sono quelle di E1.
- **[D] Il fondale marino non è rilievo.**
  - In E1 il dislivello a 7 km includeva le celle di mare (quote negative di ETOPO): una costa vicina a un fondale profondo risultava «rugosa».
  - In E2 il cerchio considera solo celle di terra, così una costa rocciosa non diventa montagna.
  - Il test lo verifica con una costa piatta a 400 m accanto a un mare profondo 3.000 m: resta pianura [T].

**Catene montuose: proprietà del collegamento, non della provincia.** Un collegamento «attraversa una catena» quando valgono entrambe le condizioni:
- almeno metà dei campioni del confine cade in celle di montagna;
- anche il passaggio più basso è una cella di montagna, cioè non esiste una valle che la aggiri.

Nessuna provincia riceve un'appartenenza a una catena.

## 5. Statistiche provinciali

| Campo | Contenuto |
|---|---|
| quote | media, minima, massima, percentili 10, 25, 50, 75, 90 (m) |
| distribuzione | quota del territorio in 8 fasce: < 200, 200–500, 500–1.000, 1.000–1.500, 1.500–2.500, 2.500–3.500, 3.500–4.500, ≥ 4.500 m (limiti di Meybeck e Kapos) |
| rilievo | rilievo medio a 7 km (m), pendenza media |
| terreno | ‰ di pianura, collina, altopiano, montagna, non classificato (somma 1000) |
| superficie | copertura WorldCover ‰ dell'area; ‰ della parte coperta in neve e ghiaccio (70), nudo o vegetazione rada (60), acqua permanente (80), zone umide (90, 95) |
| clima | prime 3 classi Köppen con ‰, numero di classi ≥ 10 %, confidenza media della mappa, copertura |
| qualità | stato e fonte di ogni gruppo, celle, copertura, note sulle eccezioni |

- **Pesi:** ogni cella pesa in proporzione alla sua area (cos φ). In una provincia che va da 50° a 70° di latitudine, le celle settentrionali non contano come quelle meridionali.
- **Aree moderne:** le quote di superficie e di clima descrivono il presente (2021; 1980–2016), con la fonte registrata. **Le foreste non sono importate.**

## 6. Dati dei collegamenti

| Campo | Contenuto |
|---|---|
| confine | lunghezza, numero di campioni, quota del passaggio più basso e suo punto, mediana e massimo del confine, salita dalla mediana di ciascuna provincia |
| qualità del confine | fonte del punto più basso (GLO-90 misurato oppure ETOPO derivato) e quota dei campioni con GLO-90 |
| rilievo | ‰ del confine in montagna e in collina, classe del passaggio più basso, attraversamento di una catena |
| fiume attraversato | fiumi tagliati dalla linea fra i due punti etichetta (la tratta di un esercito): numero, il più largo con la larghezza GRWL, oppure, senza larghezza, il più importante sulle carte |
| fiume lungo il confine | il fiume entro 3 km dal maggior numero di campioni del confine, ‰ del confine che segue, larghezza GRWL mediana |

- **Passaggio più basso «plausibile»:** il minimo della mediana mobile di 3 campioni lungo il confine. Un singolo pixel anomalo, per esempio un buco del modello di superficie, non diventa un valico. Non è la media delle due province.
- **[D] GLO-90 solo sui collegamenti montani.**
  - È montano un collegamento il cui passaggio più basso a 30″ cade in una cella di montagna. Solo lì una sella stretta può essere mal stimata; un passaggio di valle è già misurato.
  - GLO-90 copre le celle di montagna e collina di quei confini.
  - La prima versione (ogni confine con colline) chiedeva 5.236 tessere, circa 20 GB. Con questa regola sono 668, circa 3 GB, in linea con la stima di E1.
- **Presenza, larghezza, importanza e qualità restano separate:**
  - la presenza (derivata dai tracciati di Natural Earth) esiste anche senza larghezza;
  - la larghezza è solo misurata (GRWL entro 3 km);
  - lo `scalerank` di Natural Earth è conservato come importanza cartografica, mai come larghezza;
  - nessuna larghezza è inventata, e nessuna penalità di attraversamento o regola di congelamento è introdotta.

## 7. Provenienza

Ogni gruppo di valori ha uno stato e la fonte (indice nella tabella delle fonti, con versione, licenza e SHA-256):

| Stato | Uso in E2 |
|---|---|
| misurato | statistiche delle celle della provincia o dei campioni del confine; larghezza GRWL abbinata; passaggio più basso da GLO-90 |
| derivato | classi del terreno (regola su dati misurati); passaggio più basso da ETOPO 30″; presenza dei fiumi; quota o clima presi da una cella vicina (§8) |
| stimato | nessun valore in E2 |
| mancante | nessun dato utilizzabile: i campi del gruppo non hanno significato e **non valgono zero** |

## 8. Gestione dei dati mancanti

Regole del brief, applicate così:
1. **Dati validi nella provincia:** si usano quelli, con stato misurato.
2. **Provincia più piccola di una cella ETOPO:**
   - si usa la cella sotto il suo punto etichetta, che si sovrappone alla provincia stessa, con stato «derivato» e nota;
   - una cella a quota ≤ 0 (mare dominante) non dice nulla su un'isoletta, quindi la quota resta «mancante»;
   - le classi del terreno restano «mancanti», perché il rilievo di una provincia sotto la cella non è definito.
3. **Clima senza celle classificate nella provincia:** si cerca la cella di terra classificata più vicina entro **3 km** dal punto etichetta (stato «derivato», nota). Oltre i 3 km il clima resta «mancante»: nessuna classe continentale viene trasferita a un'isola lontana [T].
4. **Antartide** (continente `antarctica`):
   - le quote sono misurate (superficie del ghiaccio);
   - il terreno è «mancante» con la nota «calotta»: una superficie di ghiaccio non è un terreno;
   - il clima è usato solo se la mappa lo classifica.
5. **WorldCover senza dati sulla provincia** (tessera assente o area fuori dal prodotto): superficie «mancante», mai zero [T]. Con dati parziali le quote sono riferite alla sola parte coperta, la cui misura è registrata.
6. **Tessere del piano non scaricate:** il rapporto le elenca, e i valori restano derivati da ETOPO o mancanti.

**Eccezioni dell'importazione reale** (anche nel rapporto) [M]:

| Provincia | Eccezione | Esito |
|---|---|---|
| `ata_antarctica`, `ata_antarctica_ata_99` | calotta | quote misurate (superficie del ghiaccio), terreno mancante, clima misurato (EF ed ET nella mappa di Beck), superficie mancante (WorldCover non copre l'Antartide) |
| `vatican` | più piccola di una cella | quota derivata (35 m) dalla cella sotto il punto etichetta; clima Csa da una cella entro 3 km; terreno mancante |
| `coral_sea_islands` | più piccola di una cella | quota mancante (la cella è mare); clima Am da una cella entro 3 km |
| `nzl_tokelau` | nessuna cella classificata da Köppen | clima Af da una cella entro 3 km |
| `ashmore_and_cartier_islands`, `spratly_is`, `col_colombia_col_99`, `ven_venezuela_ven_99` | nessuna cella classificata entro 3 km | clima **mancante**: non si trasferisce un clima continentale a scogliere oceaniche |

## 9. Dimensione del database

| Parte | Byte | Note |
|---|---:|---|
| 2.934 province | circa 316.000 | circa 108 byte l'una: identificativo, 8 quote, 8 fasce, rilievo, 5 classi, 4 superfici, 3 classi climatiche, stati, fonti, note |
| 7.103 collegamenti | 404.871 | 57 byte l'uno |
| 1.072 nomi di fiumi | circa 14.000 | — |
| intestazione, 6 fonti, checksum | circa 1.000 | — |
| **Totale** | **723.898** | — |

**Rispetto alla stima di E1** (circa 0,5 MB; 115 byte a provincia, 24 a collegamento):
- Le province sono in linea con la stima.
- I collegamenti occupano il doppio. Ogni collegamento porta due registrazioni dei fiumi (attraversato e lungo il confine), il punto del passaggio più basso (8 byte) e le due salite. Era la richiesta del brief: presenza, larghezza, importanza e qualità tenute separate.
- **Alternative, non adottate:**
  - togliere il punto del passaggio (−57 KB), che però serve a verificare i valichi e servirà alla mappa;
  - comprimere il file (−50 % stimato), che aggiunge complessità al lettore per meno di 1 MB.

Il gioco distribuirebbe 0,7 MB contro gli 82 MB di `world.aegeo`, e **nessun raster**.

**Fonti scaricate per l'importazione:**

| Fonte | Dimensione | Nota |
|---|---|---|
| ETOPO | 1,59 GB | — |
| Köppen | 71 MB (archivio) | — |
| GRWL | 43 MB | — |
| GLO-90 | 3,0 GB | 668 tessere |
| WorldCover | 1,2 GB | 2.599 prefissi fino alla panoramica 4, contro circa 117 GB delle tessere intere; 851 tessere non esistono (mare) |
| **Totale** | **circa 6 GB** | 171 GB liberi verificati prima del download |

**Determinismo** [M]:
- Due importazioni complete con ingressi identici hanno dato file identici: SHA-256 `8bc5a63795bca592056cddaab91af57757436770a482b5f5567dc5431b607392`, versione `environment-3`. Il controllo era già riuscito prima della correzione WorldCover (§10, punto 1).
- L'importazione successiva riconosce l'impronta e non ricostruisce.
- L'ordine dei file nelle cartelle non conta: sono ordinati per nome, e un test aggiunge file estranei e cambia l'ordine di scrittura [T].

## 10. Limiti e problemi residui

1. **Difetti trovati e corretti durante E2** (registrati per trasparenza):
   - **Rasterizzazione per tessera.** WorldCover scartava i lati delle province a est o a ovest della tessera, e la parità della scansione si rompeva: 1.555 province risultavano coperte meno del 90 %.
     - Correzione: per ogni tessera si tengono tutti i lati delle province che la raggiungono.
     - Ora solo 5 arcipelaghi oceanici restano sotto il 90 %.
     - Test reso preciso: una provincia a cavallo del bordo dell'unica tessera ha circa metà copertura.
   - **Impronta.** Non cambiava con il codice della pipeline: un'importazione dichiarò «aggiornato» un database costruito dal codice vecchio.
     - Correzione: la versione della pipeline (`environment-2`) è nell'impronta e va aggiornata a ogni cambiamento dell'uscita.
   - **Download.** Un trasferimento interrotto poteva risultare «200», e 12 tessere GLO-90 tronche entrarono nel lock. L'importatore le ha rifiutate e ha tenuto ETOPO.
     - Correzione: lo script controlla che ogni tessera contenga tutti i blocchi del livello usato (`cog-prefix`), e rimuove dal lock e riscarica quelle incomplete.
   - **Percentili sotto −500 m.** Il test sui dati reali ha trovato `ven_venezuela_ven_99`, un'unità di Natural Earth che giace su un fondale a circa −629 m. L'istogramma delle quote parte da −500 m, quindi la mediana risultava più alta del massimo.
     - Correzione: i percentili sono tenuti fra il minimo e il massimo misurati, che restano esatti.
     - Versione della pipeline `environment-3`.
2. **Il passaggio più basso è sistematicamente più basso del valico reale** sui confini alpini [M]:

   | Collegamento | Calcolato | Valico noto più basso del crinale | Scarto |
   |---|---:|---|---:|
   | Uri–Ticino | 1.862 m | San Gottardo 2.106 m | −244 |
   | Vallese–Aosta | 2.117 m | Gran San Bernardo 2.469 m | −352 |
   | Huesca–Pirenei Atlantici | 1.486 m | Somport 1.632 m | −146 |
   | Savoia–Torino | 1.745 m | Moncenisio 2.083 m | −338 |

   - **Causa [I]:** i confini delle province sono quelli 1:10m di Natural Earth, generalizzati di circa 1 km. Il tracciato scende sui fianchi delle valli, e la quota misurata sul tracciato è quella della valle, non del crinale.
   - GLO-90 misura bene ciò che sta sotto la linea; è la linea a non stare sul crinale.
   - **Rimedi possibili, da decidere per E4:**
     - (a) un corridoio di circa 1 km attorno al confine, con il passaggio come minimo del massimo locale;
     - (b) una tabella di valichi storici documentati, con fonte, per i collegamenti principali;
     - (c) confini più precisi nelle catene.

   Non ho introdotto una correzione senza decisione.
3. **Il passaggio più basso non è sempre il valico storico.** Per esempio, sul confine Tirolo–Verona è la Val Pusteria (1.123 m), non il Brennero, perché anche lì il confine scende.
4. **Coperture moderne.**
   - WorldCover descrive il 2021: i laghi artificiali, i polder e le bonifiche successive al 1444 sono inclusi o mancano. Esempio: Flevoland ha il 40,6 % di acqua, una parte dell'IJsselmeer chiusa nel 1932.
   - Köppen descrive il 1980–2016.
   - Entrambi sono marcati con la fonte e vanno presentati come riferimento moderno.
5. **Ghiacci.**
   - La calotta groenlandese è classificata come terreno di superficie (altopiano). Solo l'Antartide è esclusa per regola.
   - Per escludere anche la Groenlandia servirebbe la variante ETOPO «bed» (altri 1,5 GB) o una regola su WorldCover neve e ghiaccio.
6. **Kapos 6 come «collina».** La classe 6 di Kapos è il livello più basso delle montagne; qui è «collina». È una scelta di nomenclatura dell'audit E1, che nel movimento (E4) andrà tarata.
7. **Fiumi.**
   - **Larghezza mancante sulla maggior parte delle tratte:** 4.928 tratte su 7.103 non hanno una larghezza GRWL. Di queste, 4.359 non attraversano alcun fiume di Natural Earth; 569 lo attraversano ma senza una centrale GRWL entro 3 km (fiumi stretti sotto circa 30 m, o tratti assenti in GRWL). Restano «mancanti».
   - **Abbinamento per vicinanza:** fino a 3 km. Presso le confluenze può prendere la larghezza dell'affluente.
   - **Navigabilità e guadi:** non esistono come dati.
8. **Antimeridiano.** Le tratte che attraversano l'antimeridiano non sono controllate per i fiumi (0 nel mondo attuale).
9. **Script Bash.** `fetch_environment.sh` ha superato il controllo di sintassi (`bash -n`), ma non è stato eseguito qui: richiede `python3`, assente su questa macchina, come gli altri script `.sh` del progetto. La versione PowerShell è quella eseguita.

## 11. Decisioni per E3

1. **Clima stagionale:** Köppen 2018 come classe di riferimento, più una climatologia mensile (ERA5-Land, decisione D5 di E1, non ancora approvata) oppure formule sulla sola classe?
2. **Valichi** (§10, punto 2): quale rimedio usare per il passaggio più basso prima che E4 lo usi nel movimento.
3. **Groenlandia:** escludere la calotta dal terreno (ETOPO «bed») oppure accettarla come altopiano.
4. **Distanza dalla costa** per la continentalità: da calcolare in E3 sulla stessa griglia (non fa parte di E2).
5. **Uso delle fasce di quota** per neve e gelo: E3 userà le fasce provinciali (distribuzione) o solo il 90° percentile?
