# Ambiente geografico statico (E2)

Base geografica di province e collegamenti, preparata per il clima (E3) e il movimento (E4). In E2 **nessuna meccanica la usa**:
- movimento, battaglie, assedi, economia e IA sono invariati;
- il formato dei salvataggi è invariato.

Metodologia, risultati e limiti: [audit/MILITARY_ENVIRONMENT_GEOGRAPHY.md](audit/MILITARY_ENVIRONMENT_GEOGRAPHY.md) (E2) e [audit/MILITARY_ENVIRONMENT_CLIMATE.md](audit/MILITARY_ENVIRONMENT_CLIMATE.md) (E3: clima, valichi, costa, ghiacci, fasce, mappa fisica). Scelta delle fonti: [audit/MILITARY_ENVIRONMENT_DATA_AUDIT.md](audit/MILITARY_ENVIRONMENT_DATA_AUDIT.md).

## Comandi

```
scripts/fetch_environment.ps1 | .sh     ETOPO, Köppen, GRWL (SHA-256 nel manifesto)
aeternum_import environment             costruisce il database e scrive il piano delle tessere
scripts/fetch_environment.ps1 | .sh     tessere GLO-90 e WorldCover del piano (fissate nel lock)
aeternum_import environment             ricostruisce con le tessere
scripts/fetch_chelsa.ps1 | .sh          CHELSA V2.1 mensile: file pubblici, nessun account, 26,3 GB
aeternum_import verify-chelsa           controlla il download e fissa il lock
aeternum_import environment             aggiunge la climatologia
aeternum_import verify-chelsa           controlla anche i risultati per provincia
scripts/fetch_modera.ps1 | .sh          ModE-RA: 6 file NetCDF pubblici, 3,12 GB
aeternum_import verify-modera           controlla i file e fissa data/geo/modera.lock
aeternum_import climate-history         anomalie storiche delle province; i dati moderni non cambiano
```

- **Manifesto:** `data/geo/environment_sources.json` (versione, licenza, citazione, URL, SHA-256).
- **Tessere scaricate:** fissate in `data/geo/environment_tiles.lock` (nome, byte, SHA-256), controllate a ogni esecuzione dello script.
- **Fonti scaricate:** in `data/geo/raw/environment/` (fuori dal repository).
- **Prodotti:** in `data/geo/build/`, anch'essi generati e fuori dal repository:
  - `environment.aeenv`, il database;
  - `environment_report.txt`, il rapporto leggibile;
  - `environment_tiles.txt`, il piano;
  - `climate.aeclim`, climatologia, costa, distribuzione altimetrica, valichi;
  - `terrain/physical_land.aetimg`, `physical_sea.aetimg` e `physical_relief.aetimg`, le immagini della mappa fisica;
  - `chelsa_verify_report.txt`, il rapporto di `verify-chelsa`;
  - `climate_model_report.txt`, il rapporto di `climate-model`;
  - `climate_history.aehist` e `climate_history_report.txt`, le anomalie storiche e il loro rapporto.
- **Impostazioni:** `data/geo/mountain_passes.json`, `data/geo/elevation_zones.json`, `data/geo/physical_palette.json`, `data/geo/climate_model.json`.
- **Codici di uscita di `aeternum_import environment`:**
  - 0 riuscita, oppure già aggiornato (si controlla l'impronta degli ingressi);
  - 1 errore, e allora nulla viene scritto;
  - 4 ETOPO assente;
  - 5 scritto, ma mancano tessere del piano o CHELSA (i valori relativi sono marcati come mancanti o derivati).
- **Codici di uscita di `aeternum_import verify-chelsa`:** 0 climatologia completa e coerente; 6 non completa, e allora resta dichiarata mancante.
- `aeternum_import cog-prefix FILE LIVELLO` stampa quanti byte iniziali di un Cloud Optimized GeoTIFF contengono la panoramica richiesta. Lo usano gli script per scaricare di WorldCover e di CHELSA solo il necessario.

## Climatologia CHELSA V2.1

**Fonte:** CHELSA-monthly V2.1, licenza dei dati CC0 1.0, approvata dal maintainer il 4 novembre 2026. Citazione dei dati: Karger, Brun, Zilker 2025, [doi:10.16904/envidat.686](https://www.doi.org/10.16904/envidat.686). Citazione del modello: Karger et al. 2017, *Scientific Data* 4, 170122, [doi:10.1038/sdata.2017.122](https://doi.org/10.1038/sdata.2017.122). La licenza del codice del modello è un'altra cosa, e quel codice qui non si usa. È forzato da ERA5 secondo i metadati dei file, ma è un prodotto a sé: non è ERA5-Land.

**Acquisizione:** i file sono Cloud Optimized GeoTIFF pubblici, in `os.unil.cloud.switch.ch/chelsa02/chelsa/global/monthly/`. Le panoramiche interne stanno all'inizio del file, quindi `fetch_chelsa` scarica con HTTP Range solo intestazione e panoramiche fino a quella da 2′. Riprende da dove si è interrotto.

**Risoluzione:** quella nativa di CHELSA è 30″, circa 1 km; quella di elaborazione qui è **2′, circa 3,7 km**, una scelta confermata. Il dato a 30″ non è stato scaricato né letto per intero.

| Livello | Celle | Risoluzione | 1.440 file | Scarto su una cella alpina rispetto al 30″ (RMS, luglio) |
|---|---:|---:|---:|---|
| 0 (nativo) | 43200×20880 | 30″, 0,9 km | 236 GB | — |
| 1 | 21600×10440 | 1′, 1,9 km | ~72 GB | 0,17 °C; 1,2 mm |
| **2 (elaborazione)** | **10800×5220** | **2′, 3,7 km** | **26,3 GB** | **0,27 °C; 2,3 mm** |
| 3 | 5400×2610 | 4′, 7,4 km | ~8 GB | 0,38 °C; 4,9 mm |

Lo scarto medio è nullo a tutti i livelli: le medie su una provincia ne risentono poco. Gli scarti sono misurati su una zona delle Alpi, non su tutto il globo.

**Unità:**
- `tas`, `tasmin`, `tasmax`: decimi di kelvin (scala 0,1 nei metadati) → °C;
- `pr`: kg m⁻² al mese, nessuna scala nei metadati; 1 kg/m² = 1 mm → mm al mese;
- `tasmin` e `tasmax` sono medie mensili dei minimi e dei massimi giornalieri, non estremi assoluti.

**Calcolo:** per ogni cella, media dei 30 anni 1991–2020 di ogni mese del calendario. Per ogni provincia, media delle celle pesata per l'area, sulla griglia delle province; anche per gruppo di terreno.

**Stati, per provincia:**
- **misurato (media spaziale):** media delle celle dentro la provincia. `coverage` dice la parte coperta, nel campo meno coperto;
- **derivato (campionamento puntuale):** provincia senza celle proprie sulla griglia a 30″: una sola cella a 2′, quella sotto il suo punto etichetta. È il suo luogo, non un vicino, ma non è una media;
- **mancante:** un mese o una variabile senza valori. Nessuna provincia prende il valore di un'altra.

| Stato | Province | Quali |
|---|---:|---|
| Misurato, copertura piena | 2.931 | |
| Misurato, copertura parziale | 1 | `ata_antarctica`, 99,9 % |
| Derivato | 2 | `vatican`, `coral_sea_islands` |
| Mancante | 0 | |

`verify-chelsa` riporta questa divisione e `RealClimate.EveryProvinceIsCoveredOrExplainedWithTwelveMonths` la controlla.

**Antartide:** i suoi valori, 339 mm annui compresi, vengono dal dato e non sono stati confrontati con una fonte indipendente. Lo stato «misurato» dice come sono calcolati, non che siano validati. La copertura sotto il 100 % resta nel file.

CHELSA arriva a 84° N e ha valori anche sul mare; una cella costiera a 2′ può includere mare.

**`tasmax` e `tas`:** sono prodotti separati. In 5 province-mese su 35.208, in Norvegia occidentale e alle Svalbard, `tasmax` è sotto `tas` o uguale, al massimo di 0,2 °C. I valori restano quelli del dato.

**Difetto noto del dato originale:** nei file `pr` di 2013-09, 2013-10, 2016-02, 2016-03 e 2016-05, tra 38,7° e 36,4° O circa e a sud di 89,9° S, una banda vale 44.564 a piena risoluzione, e la panoramica la eredita con valori fino a 33.563 e nelle celle vicine. Nei mesi adiacenti la stessa zona vale meno di 30 mm. Le righe a sud di 89,9° S non si leggono, per nessuna variabile: la copertura delle province antartiche scende di conseguenza, e nessun valore è sostituito. `verify-chelsa` riporta quanti valori impossibili ha ignorato lì; un valore impossibile altrove fa fallire la verifica.

## Verifica di CHELSA

`aeternum_import verify-chelsa` non usa rete né credenziali. Controlla:

| Controllo | Come |
|---|---|
| Tutti i file | i 1.440 di 4 variabili × 30 anni × 12 mesi |
| SHA-256 | calcolato per ogni file; confrontato con `data/geo/chelsa_monthly.lock` se esiste. Il fornitore non pubblica hash: il lock fissa ciò che è stato scaricato |
| Integrità | ogni tessera del livello decodificata |
| Identità | dai metadati del file: variabile, unità, scala, data, `CHELSA_V2.1` |
| Griglia | dimensioni, georeferenziazione, NoData 65535 |
| Unità | temperature entro 150-345 K; precipitazione entro 0-20.000 mm al mese |
| Risultati per provincia | da `climate.aeclim`: valori presenti, intervalli fisici, minima e massima attorno alla media, Lisbona e Mosca |

Il lock si scrive solo quando tutti i file passano.

> **Da E4.1 il movimento degli eserciti legge questi dati** ([military.md](military.md), «Ambiente e movimento»). Nessun altro sistema di gioco li usa.

## Modello climatico stagionale (E3.3)

Stima da dodici mesi di climatologia gelo, neve, acqua nel suolo, saturazione potenziale, carico termico e siccità. **Nessuna meccanica lo usa:** movimento, battaglie, assedi, logistica, economia e IA sono invariati. Risultati, validazione e proposta storica: [audit/MILITARY_ENVIRONMENT_CLIMATE.md](audit/MILITARY_ENVIRONMENT_CLIMATE.md), §12.

```
aeternum_import climate-model     scrive data/geo/build/climate_model_report.txt; non scrive altro
```

**Che cosa è:** lo stato atteso di un mese del calendario sotto la climatologia 1991-2020. **Che cosa non è:** il tempo di un giorno. Da dati mensili non si sa quale giorno ha nevicato, e il modello non inventa precipitazioni giornaliere, tempeste, nevicate o conteggi di giorni.

### Tre regole

1. **Nessun doppio conteggio.** CHELSA contiene già latitudine, quota, distanza dal mare e orografia: abbassa la temperatura con gradienti verticali dinamici e ridistribuisce la pioggia con vento e valli. Nessuno di questi fattori si riapplica ai valori. Distanza dall'acqua, Köppen e morfologia servono a validare e a descrivere; solo la morfologia entra in un indice esplorativo, `mud_potential`, e non tocca temperature né pioggia.
2. **La quota si legge, non si calcola.** Per un punto dentro una provincia si usano le celle CHELSA di quella fascia altimetrica (`ProvinceClimate::by_elevation`). Una fascia senza celle resta mancante: non si estrapola con un gradiente.
3. **Riferimento moderno e storia restano separati.** `SeasonalMonth::anomaly_applied` dice se un mese è stato modificato da una ricostruzione. Oggi è sempre falso: nel progetto non ci sono dati storici.

### Che cosa rappresenta ogni valore

| Livello | `ClimateBasis` | Province | Significato |
|---|---|---:|---|
| Media provinciale | `ProvinceMean` | 2.932 | media spaziale delle celle CHELSA a 2′; anche per gruppo di terreno |
| Campione puntuale | `PointSample` | 2 | una sola cella sotto il punto etichetta: `vatican`, `coral_sea_islands`. Nessuna fascia |
| Stima locale | `ElevationBin` | 18.715 fasce in 2.932 province | celle CHELSA stratificate per la quota ETOPO a 30″; nessun gradiente applicato |
| Mancante | `Missing` | 0 | un mese senza valore: tutto il risultato è mancante |

Dentro una cella a 2′ il rilievo non è risolto, quindi una stima locale resta una media su circa 3,7 km. `valley_floor` è solo descrittivo: non corregge temperature, e le sacche di aria fredda notturna non sono rappresentate, un limite che gli autori di CHELSA dichiarano per `tasmin`.

### Formule

`T`, `Tmin`, `Tmax` in °C, `P` in mm al mese, `d` giorni del mese. `rampa(x, a, b)` vale 0 sotto `a`, 1 sopra `b`, lineare in mezzo. Febbraio vale 28,25 giorni. Il calcolo gira sul calendario finché un anno finisce come è iniziato, quindi non dipende da un mese di partenza né dall'emisfero.

**Classi:**
- **Validata:** formula letta sulla fonte e implementata come scritta.
- **Valore tipico:** letto sulla fonte, ma tarato altrove; non è universale.
- **Esplorativa:** scelta di progetto. Utile per confrontare luoghi e mesi; non è una misura e non è una meccanica validata.

| Formula | Fonte | Variabili | Parametri | Unità | Grado | Limiti |
|---|---|---|---|---|---|---|
| Neve e pioggia: `Psnow = P·(Train − T)/(Train − Tsnow)`, 100 % sotto `Tsnow`, 0 sopra `Train` | McCabe e Markstrom 2007, eq. 1-2 | T, P | `Train` 3,3; `Tsnow` −1 °C | mm | **Validata** la formula; `Train` **valore tipico**; `Tsnow` **esplorativa** | Sul rapporto: −10 °C sotto 1.000 m e −1 °C sopra, da stazioni idrometriche USA. Qui −1 ovunque: confronto sotto |
| Accumulo: `pack += Psnow` | stessa, testo | Psnow | massimo 1.000 mm, di progetto | mm d'acqua | **Validata**, il massimo **esplorativo** | Il massimo serve alle calotte, che altrimenti crescerebbero senza fine |
| Fusione: `SMF = (T − Tsnow)/(Train − Tsnow)·meltmax`, `SM = pack·SMF` | stessa, eq. 5-6 | T, pack | `meltmax` 0,5 | frazione; mm | **Validata** fino a `Train`; `meltmax` **valore tipico** | Oltre `Train` il rapporto resta a 0,5; qui sale fino a 1 a 8 °C, **esplorativo**: confronto sotto |
| Deflusso diretto: `DRO = Prain·drofrac` | stessa, eq. 3-4 | Prain | `drofrac` 0,05 | mm | **Validata**, valore **tipico** | Uguale ovunque |
| Riserva del suolo: se `W < PET` perde `abs(W − PET)·ST/STC`; altrimenti si riempie, l'eccesso oltre `STC` è surplus | stessa, eq. 9 e testo | `W` = pioggia rimasta + fusa | `STC` 150 mm | mm; quota 0-1 | **Validata**, `STC` **valore tipico** | Nel testo estratto l'eq. 9 si può leggere come riserva residua, ed è la lettura usata: letta come acqua prelevabile supererebbe la domanda. Il rapporto dice che 150 mm «funziona per la maggior parte dei luoghi»; l'interfaccia del programma propone 200 mm. Niente suolo reale, falda, permafrost; privo di senso sulle calotte |
| Deflusso dal surplus: `RO = S·rfactor`, il resto passa al mese dopo | stessa, testo | S | `rfactor` 0,5 | mm | **Validata**, valore **tipico** | |
| PET in uso, Hargreaves: `0,0023·Ra·(T + 17,8)·√(Tmax − Tmin)` | FAO-56 eq. 52 | T, Tmin, Tmax, latitudine | come da fonte | mm al giorno × `d` | **Validata** | Sovrastima in clima umido (18,9 % in uno studio italiano). Azzerata con `T ≤ 0`: **esplorativo**, una scelta di progetto |
| PET di riferimento, Hamon: `13,97·d·D²·Wt`, `Wt = 4,95·e^(0,062·T)/100` | McCabe e Markstrom 2007, eq. 7-8 | T, latitudine | come da fonte | mm al mese | **Validata**, disponibile, non in uso | Nonostante il nome «Thornthwaite» del programma, il rapporto calcola la PET con Hamon. `D` da FAO-56 eq. 34 |
| `Ra` | FAO-56 eq. 20-25 | latitudine, giorno | 0,0820; 0,408 | mm al giorno | **Validata** | Giorno: il 15 del mese |
| Classi Köppen principali | Peel et al. 2007, tabella 1 | dodici mesi di T e P | soglie della fonte | A-E | **Validata** | 88,6 % di accordo con Beck 2018, che non è indipendente del tutto |
| Siccità: `1 − AET/PET` | deriva dal bilancio; il rapporto chiama `PET − AET` il deficit | AET, PET | domanda minima 5 mm | 0-1 | **Esplorativa** la forma; il deficit è **validato** | Dipende dalla PET e da `STC` |
| Mesi secchi consecutivi | di progetto | AET, PET | metà della domanda | mesi | **Esplorativa** | |
| Persistenza del freddo: mesi con `T < 0` | conteggio diretto | T | nessuno | mesi | **Validata** come conteggio di medie mensili | Dice dei mesi, non dei giorni |
| `frost_potential`, `freeze_potential`: `1 − rampa(Tmin o Tmax, −4, 4)` | di progetto | Tmin, Tmax | margine 4 °C | 0-1 | **Esplorativa** | **Non è un conteggio di giorni.** Da dati mensili non si ricostruiscono frequenze giornaliere; la versione precedente in giorni è stata tolta |
| `saturation_potential`: `rampa(suolo, 0,5, 1)·rampa((pioggia + fusa − PET)/d, 0, 3)·rampa(T, −2, 3)` | di progetto | bilancio, T | vedi file | 0-1 | **Esplorativa** | Umidità potenziale: `soil` è l'acqua del bilancio, questa aggiunge l'acqua in arrivo e il disgelo |
| `mud_potential`: `saturation_potential·terreno` | di progetto | come sopra, terreno | 1; 0,8; 0,9; 0,5 | 0-1 | **Esplorativa** | **Non è fango osservato né transitabilità:** mancano suolo, drenaggio e distribuzione della pioggia nel mese |
| `thermal_load`: `rampa(Tmax, 30, 40)`; `hot_potential`: `rampa(Tmax, 32, 38)` | di progetto | Tmax | vedi file | 0-1 | **Esplorativa** | **Carico termico dell'aria, non indice fisiologico:** mancano umidità, vento, radiazione. Singapore ne esce quasi a zero |
| Gradi-giorno di gelo: `d·max(0, −T)`, sommati nella stagione fredda | definizione di Frederking 2019, eq. 3, ma da medie mensili | T | nessuno | °C·giorno | **Validata** la definizione | Sottostima dove il gelo si alterna |
| `sea_ice_potential_cm`: `3,5·0,7·√S` | Frederking 2019, eq. 4 con il coefficiente di Michel; dati artici | S | 2,45 | cm | **Valore tipico**, solo per ghiaccio marino | Dati artici; a Resolute 0,75. Calcolato con l'aria della provincia: **non** è una stima per un mare specifico |
| `inland_ice_potential_cm`: `3,5·0,9·√S` | Frederking 2019: migliore adattamento a **un solo lago**, Baker Lake | S | 3,15 | cm | **Esplorativa** | Un lago, con poca neve. Non vale per fiumi; la neve conta quanto i gradi-giorno. I due coefficienti non si scambiano |

**Le stagioni** nascono da queste grandezze, non da un calendario. Inverno: `frost_potential`, quota nevosa, manto, persistenza, ghiaccio potenziale. Primavera: fusione, suolo, `saturation_potential`. Estate: `thermal_load`, siccità, mesi secchi. Autunno: pioggia, suolo che risale, `saturation_potential`.

### Confronto con il bilancio USGS

`usgs_reference_params` riproduce il bilancio del rapporto; un test lo confronta con le equazioni riscritte a mano. **La configurazione in uso non è stata sostituita.** Rispetto a questa [M]:

| | In uso | USGS, `Tsnow` −1 | USGS, `Tsnow` −10 sotto 1.000 m |
|---|---:|---:|---:|
| PET annua, rapporto con quella in uso | 1 | 0,81 | 0,81 |
| Province con neve perenne | 13 | 33 | 22 |
| di cui con meno di un decimo di ghiaccio in WorldCover | 3 | 17 | 9 |
| Mosca, manto a luglio | 0 mm | 13,9 mm | 4,0 mm |
| Mosca, manto ad aprile | 38 mm | 111 mm | 32 mm |
| Mosca, quota nevosa di marzo (media circa −1,5 °C) | 1,00 | 1,00 | 0,36 |
| Vallese, fascia più bassa con neve perenne | 3.000 m | 2.000 m | 2.000 m |

**Perché resta la configurazione in uso:**
- il limite di fusione a 0,5 lascia neve in piena estate, comprensibile in un modello tarato sui deflussi ma sbagliato per un indice di copertura;
- `Tsnow` = −10 °C è stato tarato su deflussi negli Stati Uniti; come fase delle precipitazioni contrasta con Jennings et al. 2018, che osserva il 50 % di neve a 1,0 °C in media;
- Hargreaves usa `Tmin` e `Tmax`, che CHELSA fornisce e Hamon ignora.

Sono motivi di progetto, non una dimostrazione: nessuna delle due configurazioni è tarata qui, e il confronto usa solo WorldCover e la plausibilità. Il limite delle nevi vicino ai 3.000 m nelle Alpi è un valore ricordato [NV].

### Parametri

Stanno in `data/geo/climate_model.json`, l'unico file di configurazione del modello: **un `environment.json` generale non serve**, sarebbe un doppione di manifesto, zone e tavolozza. Cambiarli non richiede una nuova importazione. **Nessun parametro è calibrato sui dati di questo progetto.** Le classi sono nella tabella qui sopra.

`data/geo/climate_stations.json` contiene le normali di stazione usate solo per il confronto.

### Limiti

- **Un mese medio, non un anno reale:** gli inverni eccezionali non ci sono, e la media dei minimi non è l'estremo.
- **Vicino a 0 °C** la neve è incerta: una media mensile non vede l'alternanza di gelo e disgelo.
- **Il suolo è un secchio uguale ovunque:** niente tessitura, permafrost, falda o drenaggio reale. Sulle calotte il suolo non significa nulla.
- **Il carico termico ignora l'umidità:** non descrive il caldo percepito.
- **Province enormi:** la media nasconde gradienti di migliaia di chilometri.
- **Determinismo:** identico a parità di binario. Usa `exp`, `sin`, `cos`, `tan` e `acos`: prima di entrare nella simulazione va scritto nei file di dati, non ricalcolato sulla macchina del giocatore.

## Clima storico (E3.4)

Differenze mensili 1421-2008 dalla climatologia moderna, in un archivio separato. **Nessuna meccanica le usa, e `climate.aeclim` non cambia.**

**Fonte:** ModE-RA (Valler et al. 2024, *Scientific Data* 11, 36, doi:10.1038/s41597-023-02733-8), set 1420-3 e 1850-1, dati doi:10.26050/WDCC/ModE-RA_s14203-18501, CC BY 4.0, approvata dal maintainer il 4 novembre 2026. Il record NOAA non pubblica un campo di licenza autonomo: la licenza è documentata dal record WDCC. L'approvazione riguarda la fonte e la sua licenza: non valida le formule ambientali e non rende la ricostruzione un'osservazione. Griglia T63, 192×96, circa 1,8°.

**Distribuzione usata:** NOAA NCEI Paleoclimatology, studio 38239, versione 1.0, doi:10.25921/e9ww-z810, [pagina dello studio](https://www.ncei.noaa.gov/access/paleo-search/study/38239), letto il 3 novembre 2026. L'articolo indica NOAA e WDCC come i due archivi; su WDCC il download richiede un account. Non esistono hash ufficiali pubblicati da confrontare: `modera.lock` fissa gli SHA-256 locali. I 6 file (3.121.761.812 byte) sono fissati in `data/geo/modera.lock`, fuori dal repository in `data/geo/raw/environment/modera/`: media e dispersione dell'ensemble ModE-RA, e dispersione di ModE-Sim, il suo prior, per `temp2` (K) e `totprec` (kg m⁻² s⁻¹). Sono NetCDF-3, anche se l'articolo dice NetCDF-4: `src/geodata/netcdf.*` li legge senza librerie. `ModE-RAclim` è un esperimento di sensibilità, non una climatologia, e non si usa.

### Raccordo

ModE-RA è un'anomalia dal 1901-2000 e contiene i bias del modello; CHELSA è un valore assoluto del 1991-2020. I valori assoluti non si sommano. Il periodo comune è il 1991-2008. Per ogni cella `c` di ModE-RA e mese del calendario `m`, con `A` l'anomalia di ModE-RA e `C` CHELSA sulla stessa cella:

```
ΔT(c, anno, m) = [A(c, anno, m) − media A(c, 1991-2008, m)] + [media C(c, 1991-2008, m) − media C(c, 1991-2020, m)]
T storica      = T CHELSA 1991-2020 (provincia o fascia, m) + ΔT

F(c, anno, m)  = limite(1 + [P(c, anno, m) − media P(c, 1991-2008, m)] / max(media C(c, 1991-2008, m), 10 mm), 0, 5) · livello
livello        = max(media C 1991-2008, 10 mm) / max(media C 1991-2020, 10 mm)
pioggia storica = pioggia CHELSA 1991-2020 (provincia o fascia, m) · F
```

`P` è `totprec` · 86.400 · giorni del mese, in mm. La pioggia è un **fattore** perché:
- non può diventare negativa: sommati, i millimetri lo diventerebbero nel 15 % delle province-mese aride;
- conserva il disegno di CHELSA: la stessa anomalia pesa di più dove piove di più, e a parità di sorgente l'errore scende (§13 dell'audit);
- il denominatore è almeno 10 mm al mese, quindi nei deserti il rapporto non esplode. Il prezzo è che lì l'anomalia è smorzata.

**Quota:** lo stesso ΔT e lo stesso F valgono per tutta la provincia, gruppi e fasce compresi. Le differenze fra fasce restano esattamente quelle di CHELSA, e non c'è nessun gradiente aggiunto.

### Trasferimento alle province

Ogni cella a 2′ di una provincia prende le anomalie per interpolazione bilineare fra le 4 celle di ModE-RA attorno, pesate per l'area. Il risultato è una tabella di pesi provincia per cella: un campo liscio, senza gradini ai bordi delle celle. **Questo non crea dettaglio:** la risoluzione resta circa 1,8°, e province vicine hanno quasi la stessa anomalia. La scritta è nel file (`resolution`), e `source_cells` dice quante celle raggiungono ogni provincia.

### Incertezza e modalità Constrained

| Grandezza | Che cos'è |
|---|---|
| `temperature_spread`, `rain_spread` | dispersione dell'ensemble di ModE-RA, media pesata fra le celle. È un limite superiore per la media di una provincia. Non è l'errore vero: gli autori notano che lo spread è un po' troppo grande in molte regioni |
| `*_remaining` | `q = σ(ModE-RA) / σ(ModE-Sim)`, per cella e mese, poi media pesata sulla provincia |
| `HistoryEra` | 1421-1657 solo proxy e documenti; 1658-1850 primi strumenti, set 1420-3; 1851-2008 set 1850-1 |
| `rain_trend_warning` | XIX secolo: gli autori segnalano un trend nelle regioni aride e negli oceani tropicali |

**Che cosa dice `q`.** Gli autori: «A value of one indicates no information added by data assimilation and a value of 0 would indicate that no ensemble spread is left». L'articolo chiama la grandezza anche «ModE-Sim/ModE-RA», ma quella descrizione vale solo per `ModE-RA/ModE-Sim`, che è quanto si calcola qui.

- **Può indicare il supporto osservativo, non misurarlo.** Dice dove l'assimilazione ha ridotto la dispersione. Dipende anche dagli errori assunti per le osservazioni e dalla localizzazione.
- **Non è una probabilità di errore**, e uno spread piccolo non prova che il valore sia giusto.
- **Gli autori non propongono soglie o classi.** Consigliano di guardare lo spread e le differenze da ModE-Sim. Il conteggio vero delle osservazioni sta nell'archivio di feedback, non scaricato.

**Le soglie 0,8 e 0,95 di E3.4 sono state tolte:** erano arbitrarie. Le classi attuali sono una **convenzione operativa configurabile**, approvata dal maintainer il 4 novembre 2026 (`history` in `data/geo/climate_model.json`). **Non sono livelli di confidenza statistica:**

| Classe | Criterio | Origine | Uso nella modalità Constrained |
|---|---|---|---|
| Supporto relativamente elevato (`RelativelyHigh`) | `q < 0,68` | test F unilaterale al 5 % su due varianze di 20 membri: `F(19,19) = 2,17`, `√(1/2,17) = 0,68`, ricalcolato in un test | anomalia applicata |
| Supporto misto (`Mixed`) | fra le due | | riferimento moderno |
| Prevalentemente modellistica (`ModelDominated`) | `q ≥ 0,99` | «1 = nessuna informazione aggiunta», meno la risoluzione di archiviazione | riferimento moderno |

**Perché resta una convenzione:** il test F ha solo ispirato il valore 0,68, che non è una soglia di significatività dimostrata. Il test presuppone campioni indipendenti, mentre i due ensemble condividono i membri e vengono uno dall'altro; `q` di una provincia è una media di celle; 5 % è una scelta abituale. Il confronto avviene su `q` conservato in centesimi: 0,68 e 0,99 esatti ricadono nella classe superiore.

**Modalità Constrained, predefinita.** `year_anomaly(storia, provincia, anno)` restituisce solo i mesi e le variabili `RelativelyHigh`. Gli altri restano sul riferimento CHELSA e lo dichiarano (`anomaly_applied` falso): non vengono interpolati né inventati. Anomalie e incertezza restano sempre nel file, anche dove la modalità non le usa. Temperatura e pioggia si valutano separatamente.

### Formato `.aehist` (versione 2, little-endian)

```
magic "AEHIS\0\r\n" | u32 versione | u64 impronta | u64 impronta del climate.aeclim di riferimento
u64 n fonti, come in .aeenv | str baseline | str risoluzione | str citazione
i32 primo anno | i32 ultimo anno | f64 limite del supporto relativamente elevato | f64 limite della prevalenza del modello
u64 n province: str id | u16 celle della fonte
province × mesi, 8 byte ciascuno: i16 ΔT (centesimi di °C) | i16 F (millesimi) | u8 spread T (ventesimi di °C)
  | u8 spread pioggia (centesimi del riferimento) | u8 spread rimasto T | u8 spread rimasto pioggia (centesimi; 255 assente)
u64 FNV-1a di tutti i byte precedenti
```

`str` è una lunghezza u32 seguita dai byte. 2.934 province × 7.056 mesi fanno 165.674.944 byte. Il file è generato e nessun salvataggio lo contiene. Il lettore rifiuta versione diversa, checksum errato, conteggi sbagliati e fattori negativi.

### Limiti

- **Variabilità secolare:** viene dalla risposta del modello alle forzanti, non dalle osservazioni. ModE-RA è adatto dalla scala intra-annuale alla multidecennale, secondo gli autori. Quindi non è una misura diretta della Piccola Era Glaciale.
- **Dettaglio mensile:** l'assimilazione lavora a semestri, ottobre-marzo e aprile-settembre.
- **Estremi smorzati:** la media dell'ensemble attenua i picchi. Gennaio 1684 in Inghilterra centrale: −4,4 °C contro −6,8 °C misurati, rispetto al 1961-1990.
- **Riferimento moderno:** ΔT è relativo a un clima già caldo, quindi quasi tutto il passato è negativo: è il riscaldamento recente, non una penalità.
- **Geografia moderna:** CHELSA fissa neve e forma del clima al 1991-2020; le anomalie spostano livello e pioggia, non la struttura spaziale fine.
- **Con la modalità Constrained** ogni luogo può alternare mesi con anomalia e mesi di riferimento, e gran parte del mondo prima del 1800 resta sul clima moderno. La coerenza fra mesi vicini non è garantita.
- **Un anno è isolato:** il modello stagionale ripete l'anno con la sua anomalia fino all'equilibrio, quindi non porta neve o acqua da un anno al successivo.

## Previsioni per le campagne (E4.4.1)

`LegTimeModel::forecast_day` dà ciò che ci si può attendere in una provincia in un giorno: le medie
mensili del clima di riferimento, interpolate a metà mese, **senza l'anomalia di quell'anno**. Serve alla
pianificazione dell'IA (`season_outlook`, `season_plan`), che prima leggeva le date future con
`thermal_day` e conosceva quindi in anticipo gli inverni anomali. `thermal_day` resta ciò che avviene
davvero. Non esiste alcuna previsione meteorologica giornaliera: il dato è mensile. Umidità e vento non
sono usati e gli archivi `hurs` e `sfcWind` non sono stati scaricati. Resta letta dall'anno reale la sola
durezza del terreno (`harshness_permille`) nella stima dei costi futuri di trasporto.

## Assedi (E4.5)

`siege_pace_permille` legge la durezza del luogo (terreno, stagione, altitudine di E4.1) e le severità di freddo e caldo di E4.3, con la fatica degli assedianti: rallenta
il lavoro e non aggiunge perdite climatiche proprie. La guarnigione usa la stessa severità solo per il combustibile richiesto. Le decisioni dell'IA sulla Corona non usano previsioni meteo.

## Previsione degli assedi per l'IA (E4.5.1 del consolidamento)

`siege_outlook` calcola giorno per giorno, dal clima di riferimento e mai dall'anno che sarà: ritmo di terreno, stagione e fatica, perdite per freddo e caldo, grano del luogo diviso tra guarnigione e assedianti, provviste trasportate. L'IA parte se la città cade prima del collasso e a un prezzo proporzionato al suo valore; altrimenti chiama rinforzi, aspetta una stagione migliore o cambia obiettivo. Nessun mese è vietato per regola. Ogni mese riesamina anche gli assedi in corso.

## Quanto pesa la previsione (fase E4.5.2 del consolidamento)

La previsione degli assedi è accurata, ma il suo peso reale resta limitato: la fame ha un tetto del 5% al mese e il controllo stagionale di E4.4 ferma molte campagne prima. Misure: [MILITARY_LOGISTICS_E452.md](audit/MILITARY_LOGISTICS_E452.md).

## Codice

| Parte | File |
|---|---|
| Lettore GeoTIFF: tessere, strisce, DEFLATE (con `stb`, già presente), PackBits, predittori 2 e 3, panoramiche, file parziali | `src/geodata/geotiff.*`, `src/geodata/inflate.cpp` |
| Polilinee nel lettore di shapefile (GRWL) | `src/geodata/shapefile.*` |
| Formato `.aeenv`, lettura con controlli | `src/world/environment.*` |
| Pipeline | `src/importer/environment.*` |
| SHA-256 a flusso (file oltre 1 GB) | `src/provinces/sha256.*` |
| Lettore GRIB (edizioni 1 e 2, griglia regolare, impacchettamento semplice). L'importazione non lo usa più; resta con `scripts/fetch_era5_land.*` per il percorso ERA5-Land abbandonato | `src/geodata/grib.*` |
| Formato `.aeclim`, zone altimetriche, passaggio di un collegamento | `src/world/climate.*` |
| Climatologia CHELSA, costa, valichi, immagini | `src/importer/climate.*` |
| Modello stagionale | `src/world/seasonal_climate.*` |
| Lettore NetCDF classico | `src/geodata/netcdf.*` |
| Archivio storico | `src/world/climate_history.*` |
| Raccordo CHELSA e ModE-RA | `src/importer/climate_history.*` |
| Validazione del modello | `src/importer/climate_validation.*` |
| Test | `tests/test_environment.cpp`, `tests/test_climate_model.cpp`, `tests/test_climate_history.cpp` |

Il gioco non legge raster e non usa librerie GIS: in E3 ed E4 leggerà solo `environment.aeenv`.

## Formato `.aeenv` (versione 1, little-endian)

```
magic "AEENV\0\r\n" | u32 versione | u64 impronta degli ingressi | u64 impronta di world.aegeo
u64 n fonti,      per fonte:      str id | str versione | str licenza | str identità (SHA-256) | u8 presente
u64 n fiumi,      per fiume:      str nome | u8 scalerank di Natural Earth
u64 n province,   per provincia (nell'ordine di WorldMap::provinces):
  str id
  quote:      u8 stato | u8 fonte | u16 copertura ‰ | u32 celle | 8×i16 media, min, max, p10, p25, p50, p75, p90
              | 8×u16 fasce ‰ | u16 rilievo medio a 7 km (m) | u16 pendenza media (centesimi di grado)
  terreno:    u8 stato | u8 fonte | 5×u16 ‰ pianura, collina, altopiano, montagna, non classificato
  superficie: u8 stato | u8 fonte | u16 copertura ‰ | 4×u16 ‰ neve e ghiaccio, nudo, acqua, zone umide
  clima:      u8 stato | u8 fonte | u16 copertura ‰ | 3×u8 classi Köppen | 3×u16 ‰ | u8 classi ≥ 10 % | u8 confidenza %
  u32 note (eccezioni documentate)
u64 n collegamenti, per collegamento (a < b, indici di provincia):
  u16 a | u16 b
  confine:    u8 stato | u8 fonte | u16 campioni | u16 copertura GLO-90 ‰ | u32 lunghezza (m)
              | i16 passaggio più basso | i16 mediana | i16 massimo | 2×i32 punto (microgradi) | i16 salita da a | i16 salita da b
  rilievo:    u8 stato | u16 ‰ montagna | u16 ‰ collina | u8 classe del passaggio | u8 attraversa una catena
  2 × fiume (attraversato dalla tratta, lungo il confine):
              u8 stato della presenza | u8 numero | u16 fiume | u16 ‰ del confine | u8 stato della larghezza | u16 larghezza (m)
u64 FNV-1a di tutti i byte precedenti
```

- `str` è una lunghezza u32 seguita dai byte.
- **Il lettore rifiuta:**
  - magic o versione diversi, checksum errato;
  - file troncato o byte in eccesso;
  - conteggi più grandi del file, indici fuori intervallo;
  - collegamenti doppi o con `a >= b`, identificativi duplicati;
  - quote del terreno che non sommano a 1000 (se il dato non è mancante), percentuali sopra 1000.
- **Stati:** 0 mancante, 1 stimato, 2 derivato, 3 misurato. Un valore mancante **non è uno zero**: lo stato dice che manca.

### Compatibilità
- `.aeenv` è un file separato da `world.aegeo`. Aggiungerlo alla mappa avrebbe cambiato l'impronta di `world.aegeo`, che i salvataggi registrano.
- Registra l'impronta della mappa per cui è stato costruito. Il test `RealEnvironment.EveryProvinceOnceInTheOrderOfTheMap` fallisce se la mappa è cambiata dopo l'importazione.
- Una versione nuova del formato cambierà `kEnvironmentFormatVersion`: il lettore rifiuta le altre con il motivo.

## Formato `.aeclim` (versione 4, little-endian)

```
magic "AECLM\0\r\n" | u32 versione | u64 impronta | u64 impronta di environment.aeenv
u64 n fonti, come in .aeenv
u64 n province, nell'ordine della mappa:
  str id | u8 stato del clima | u16 copertura ‰
  se il clima non è mancante, 5 gruppi (provincia, pianura, collina, altopiano, montagna):
    u16 quota ‰; se non è zero, 12 mesi di 4×i16: media, media dei minimi giornalieri, media dei massimi giornalieri (decimi di °C), precipitazione (decimi di mm al mese)
  e poi u8 n fasce altimetriche con valori, in ordine crescente: u8 fascia | 12 mesi come sopra
  u8 bit (1 insulare, 2 sull'oceano, 4 su acque aperte, 8 su un mare chiuso)
  3 volte, per oceano, acque aperte, mare chiuso: u8 stato | u16 più vicino (km) | u16 mediana (km)
  u8 stato delle quote | 16×u16 fasce ‰ | u16 fondovalle ‰ | u16 celle di ghiaccio ‰
u64 n valichi: str id | str nome | 2×f64 lon, lat | i16 quota | u8 ruolo | u8 attendibilità | str fonte | str nota
  | i32 collegamento | 2×u16 province | i32 distanza dal confine (m) | i16 GLO-90 nel punto | u8 bit (1 pertinente, 2 prevale)
u64 FNV-1a di tutti i byte precedenti
```

La versione 1 aveva una sola distanza dal mare, che trattava il Caspio come l'oceano; la 2 aveva la precipitazione in mm al giorno; la 3 non aveva le fasce. Il lettore le rifiuta, e basta rifare l'importazione. Il file è generato e nessun salvataggio lo contiene.

**Le tre distanze** (`world::CoastDistance`):
- **oceano:** le zone che la mappa classifica `ocean`;
- **acque aperte:** oceano e mari collegati, cioè ogni zona non `isolated`;
- **mare chiuso:** le zone `isolated`, oggi solo `mar_caspio`.

Il Caspio resta nella geografia e nella mappa. `coastal()` vale per qualunque acqua; per la continentalità si deve scegliere una delle tre misure.

Il passaggio di un collegamento si legge con `world::link_passage`: il valico documentato che prevale, oppure la stima automatica di `.aeenv`.
