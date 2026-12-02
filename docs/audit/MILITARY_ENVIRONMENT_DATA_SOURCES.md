# AETERNUM — E1: catalogo delle fonti geografiche e climatiche (2 novembre 2026)

Catalogo di riferimento per [MILITARY_ENVIRONMENT_DATA_AUDIT.md](MILITARY_ENVIRONMENT_DATA_AUDIT.md): URL ufficiali, licenze, attribuzioni e citazioni. **Nessun dato è stato integrato nel gioco.**

**Legenda:**
- **[V]** verificato: frase letta su una pagina o un documento ufficiale, citata testualmente;
- **[V-file]** verificato sul file scaricato (dimensione, SHA-256, intestazioni);
- **[S]** stima o calcolo;
- **[NV]** non verificabile: pagina non raggiungibile o fonte non ufficiale.

**Nota sul metodo:**
- Le pagine sono state lette il 2 novembre 2026, parte da me e parte da quattro ricerche parallele che hanno citato le frasi testuali.
- Le clausole HydroSHEDS e le licenze di GRWL e MERIT Hydro le ho rilette io.
- Le citazioni sono in lingua originale. Le interpretazioni giuridiche sono segnalate come tali: **non sono pareri legali**.

---

## 1. Altimetria

### ETOPO 2022 (NOAA NCEI) — scelta già approvata
- **URL:**
  - https://www.ncei.noaa.gov/products/etopo-global-relief-model
  - User Guide v1.2: https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/docs/1.2%20ETOPO%202022%20User%20Guide.pdf
  - record ISO: https://www.ncei.noaa.gov/access/metadata/landing-page/bin/iso?id=gov.noaa.ngdc.mgg.dem:etopo_2022
  - file: https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/data/
- **Licenza [V]:**
  - record ISO: «NOAA waives any potential copyright and related rights in these data worldwide through the Creative Commons Zero 1.0 Universal Public Domain Dedication (CC0-1.0).»
  - User Guide §4: «ETOPO tiles are freely available to use for all private, academic, or commercial purposes.»
  - ERDDAP (attributo `license`, già salvato nel prototipo in `etopo30_info.json`) [V-file]: «The data may be used and redistributed for free but is not intended for legal use».
- **Citazione richiesta [V]:** «NOAA National Centers for Environmental Information. 2022: ETOPO 2022 15 Arc-Second Global Relief Model. https://doi.org/10.25921/fd45-gt74».
- **Fonti a terra [V]** (User Guide §5): Copernicus DEM 30 m; FABDEM («Forest and Buildings Removed Copernicus DEM»); CUDEM per gli USA; BedMachine sotto le calotte.
- **Nota di rischio [interpretazione]:**
  - FABDEM, una delle fonti, è non commerciale (CC BY-NC-SA 4.0, §1.5), mentre NOAA rilascia ETOPO come CC0.
  - Vale la dichiarazione NOAA. Per prudenza consiglio di aggiungere ai crediti anche la nota Copernicus.

### Copernicus DEM GLO-30 / GLO-90 / EEA-10
- **URL:**
  - https://dataspace.copernicus.eu/explore-data/data-collections/copernicus-contributing-missions/collections-description/COP-DEM
  - licenza: https://dataspace.copernicus.eu/sites/default/files/media/files/2025-06/copernicus_contributing_mission_data_access_v2_cop_dem_licenses.pdf
  - https://registry.opendata.aws/copernicus-dem/
- **Licenza per GLO-30-F e GLO-90-F (download pubblico) [V]:**
  - art. 4: «reproduction; distribution; communication to the General Public; adaptation, modification and combination with other data and information»;
  - art. 5: «free of charge»;
  - nessuna esclusione dell'uso commerciale.
- **Obblighi [V]:**
  - art. 6(b), per i dati modificati: «produced using Copernicus WorldDEM™-90 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved»;
  - art. 6(c): «The organisations in charge of the Copernicus programme by law or by delegation do not incur any liability for any use of the Copernicus WorldDEM-90»;
  - art. 6(d): nessuna implicazione di approvazione ufficiale.
- **Limiti di accesso [V]:**
  - EEA-10 è «limited to a specific subset of users», quindi non è accessibile per noi;
  - GLO-30 ha alcune tessere «not yet released to the public»;
  - GLO-90 copre il mondo.

### SRTM GL1 v3 (NASA)
- **URL:** https://www.earthdata.nasa.gov/data/catalog/lpcloud-srtmgl1-003
- **Licenza [V]:** «openly shared, without restriction» e CC0 secondo la EOSDIS Data Use Guidance. Vincolo: nessuna approvazione NASA implicita.
- **Copertura [V]:** «all land between 60° N and 56° S».

### ASTER GDEM v3 (NASA/METI)
- **URL:** https://www.earthdata.nasa.gov/data/catalog/lpcloud-astgtm-003
- **Licenza [V]:** «openly shared, without restriction».
- **Dati [V]:** copertura 83° N – 83° S, 22.912 tessere, 387,9 GB.

### FABDEM (Fathom / Università di Bristol)
- **Licenza:**
  - articolo di Hawker et al. 2022 (https://iopscience.iop.org/article/10.1088/1748-9326/ac4d4f) [V]: «freely available for non-commercial use»;
  - CC BY-NC-SA 4.0 secondo un catalogo non ufficiale [NV];
  - la pagina ufficiale data.bris.ac.uk non ha risposto [NV].
- **Esito:** in ogni caso **non commerciale**.

### Riferimenti per la classificazione del rilievo (metodi, non dati)
- **Kapos et al. 2000 / UNEP-WCMC (2002)** [V], dai metadati FAO/ONU dell'indicatore SDG 15.4.2 (https://unstats.un.org/sdgs/metadata/files/Metadata-15-04-02.pdf), Tabella 1:
  - classe 1: ≥ 4.500 m;
  - classe 2: 3.500–4.500 m;
  - classe 3: 2.500–3.500 m;
  - classe 4: 1.500–2.500 m con pendenza ≥ 2°;
  - classe 5: 1.000–1.500 m con pendenza ≥ 5° oppure dislivello locale (raggio 7 km) > 300 m;
  - classe 6: 300–1.000 m con dislivello locale (raggio 7 km) > 300 m;
  - classe 7: aree interne isolate fino a 25 km².
  - Lo stesso documento dice che dal 2022 l'indicatore SDG usa le fasce di Körner et al. (2011).
- **Meybeck, Green & Vörösmarty 2001**, *Mountain Research and Development* 21(1): 34–45 [V] (PDF ICIMOD: https://lib.icimod.org/records/mcnt6-tw218):
  - rugosità = (quota massima − minima) in una cella di 30′ ÷ metà del lato della cella, in ‰;
  - pianure: rugosità < 5 ‰;
  - altipiani: quota media 500–6.000 m e rugosità 5–40 ‰;
  - montagne: quota media > 500 m e rugosità > 20 ‰ (sotto 2.000 m) o > 40 ‰ (sopra);
  - colline: 200–500 m e rugosità 20–160 ‰.
  - La matrice completa della Tabella 2 non è leggibile nell'estrazione [NV].
- **GMBA Mountain Inventory v2** (Snethlage et al. 2022, https://www.earthenv.org/mountains):
  - licenza [V]: «Creative Commons Attribution 4.0 International License»;
  - poligoni delle catene con nomi, fino a 10 livelli gerarchici;
  - circa 252–322 MB [V].

## 2. Copertura del suolo e vegetazione

### ESA WorldCover 2020 v100 / 2021 v200
- **URL:**
  - https://esa-worldcover.org/en/data-access
  - Product User Manual v2.0: https://esa-worldcover.s3.eu-central-1.amazonaws.com/v200/2021/docs/WorldCover_PUM_V2.0.pdf
  - https://zenodo.org/records/7254221
- **Licenza [V]:** «The WorldCover product is provided free of charge, without restriction of use. For the full license information see the Creative Commons Attribution 4.0 International License».
- **Attribuzione [V]:** «© ESA WorldCover project 2021 / Contains modified Copernicus Sentinel data (2021) processed by ESA WorldCover consortium».
- **Citazione [V]:** Zanaga et al. 2022, doi:10.5281/zenodo.7254221.
- **Avvertenza [V]:** «most changes between both maps are due to changes in the used algorithms». Le due versioni non sono un prodotto di cambiamento.

### Copertura del suolo storica (solo riferimento, nessuna è una mappa di foreste)

| Dataset | Che cosa dà | Periodo e risoluzione | Licenza |
|---|---|---|---|
| KK10 (Kaplan & Krumhardt 2011), https://doi.pangaea.de/10.1594/PANGAEA.871369 | solo la frazione di suolo usata dall'uomo | 8000 BP–1850, annuale, 5′ | CC BY 3.0 [V] |
| HYDE 3.2, doi 10.17026/dans-25g-gez3 | coltivi, pascoli, pascoli estensivi | ogni 100 anni fino al 1700 (il 1444 si interpola), poi ogni 10 anni | CC0-1.0 [V] |
| HYDE 3.3 | — | — | pagine bloccate [NV] |
| LUH2 v2h (Hurtt et al. 2020), https://luh.umd.edu/ | foresta primaria e secondaria (`primf`, `secdf`), maschera forestale `fstnf` | 850–2015, annuale, 0,25° | **licenza non trovata** [NV] |

## 3. Idrografia

### HydroSHEDS v1: HydroRIVERS e HydroBASINS
- **URL:**
  - https://www.hydrosheds.org/products/hydrorivers
  - https://www.hydrosheds.org/products/hydrobasins
  - licenza (Appendice A): https://data.hydrosheds.org/file/technical-documentation/HydroSHEDS_TechDoc_v1_4.pdf
- **Pagina di prodotto [V]:** «freely available for scientific, educational and commercial use».
- **Il contratto vero (Appendice A), riletto da me sul testo [V]:**
  - 2.1.2: si possono distribuire i dati «incorporated into any Derivative Works to End Users, subject to the terms and conditions of an end user license agreement with terms that are at least as protective of the Licensed Materials as are the terms of this License» e «In no event shall Licensee license or distribute the Licensed Materials as a stand-alone product»;
  - 2.1.3: «Licensee shall not decompile, reverse engineer, or disassemble the Licensed Materials… and shall include such restrictions in its license agreement with End Users»;
  - 3: WWF mantiene i diritti anche su «any modifications, extensions, or improvements»;
  - 7.1: revocabile «in the sole discretion of WWF»;
  - 10.7: registri con «the identity and address of each End User».
- **Valutazione [interpretazione]:**
  - è incompatibile con la redistribuzione in un progetto open source;
  - è problematico anche per un prodotto commerciale distribuito digitalmente.
- **Cosa ho fatto:** non ho scaricato i dati, perché scaricarli significa accettare il contratto.
- **HydroSHEDS v2** [V]: «Release of the data under a free license will begin in 2026». Da rivalutare all'uscita.

### Natural Earth 5.1.2 (fiumi, regioni, già nel progetto)
- **URL:**
  - https://www.naturalearthdata.com/about/terms-of-use/
  - manifesto locale: `data/geo/sources.json`
- **Licenza [V]:** «All versions of Natural Earth raster + vector map data found on this website are in the public domain.» / «Crediting the authors is unnecessary.»
- **Nota [V]:** la stessa pagina riporta la liberatoria di EC JRC per i fiumi europei (CCM 2.1) del supplemento `ne_10m_rivers_europe`, che il progetto **non** usa.

### GRWL — Global River Widths from Landsat (Allen & Pavelsky 2018)
- **URL:** https://zenodo.org/records/1297434 (doi 10.5281/zenodo.1297434)
- **Licenza [V]:** «Creative Commons Attribution 4.0 International». Citazione: Allen & Pavelsky (2018), *Science*.
- **File [V]:** `GRWL_summaryStats_V01.01.zip` di 43,2 MB, con 42.077 tratti e larghezza minima, mediana, media e massima [V-file].

### MERIT Hydro (Yamazaki et al. 2019)
- **URL:** https://global-hydrodynamics.github.io/MERIT_Hydro/
- **Licenza [V]:** doppia, «Creative Commons Attribution–NonCommercial 4.0 International (CC BY-NC 4.0)» oppure «Open Data Commons Open Database License (ODbL 1.0)», a scelta dell'utente.
- **Dati [V]:** 3″, area drenata (`upa`), larghezza (`wth`), direzioni di flusso.

## 4. Clima moderno

### Köppen-Geiger, Beck et al. 2018 — scelta già approvata
- **URL:**
  - https://doi.org/10.1038/sdata.2018.214
  - https://figshare.com/articles/dataset/Present_and_future_K_ppen-Geiger_climate_classification_maps_at_1-km_resolution/6396959
- **Licenza [V]** (API figshare): «CC BY 4.0».
- **Dati:**
  - periodo «present-day (1980–2016)», 30 classi [V];
  - `Beck_KG_V1.zip` di 70.961.149 byte [V-file];
  - `legend.txt` chiede di citare Beck et al. 2018 [V-file].

### Köppen-Geiger, Beck et al. 2023 (versione nuova)
- **URL:** https://api.figshare.com/v2/articles/21789074 e articolo *Scientific Data* 10:724.
- **Licenza [V]:** CC BY 4.0 per i dati; GPL v3 per il codice.
- **Periodi [V]:** «1901–1930, 1931–1960, 1961–1990, and 1991–2020», più gli scenari futuri.
- **Dati [V]:** 0,01°, 0,1°, 0,5° e 1°; versione 2 del 14 gennaio 2026, che corregge «a small calculation error».

### ERA5-Land (Copernicus Climate Change Service)
- **URL:**
  - https://cds.climate.copernicus.eu/datasets/reanalysis-era5-land
  - https://cds.climate.copernicus.eu/datasets/reanalysis-era5-land-monthly-means
- **Licenza [V]:** «This dataset is released for use under the CC-BY licence». Dal 2 luglio 2025 sostituisce la «License to use Copernicus Products».
- **Attribuzione [V]:** «clear and visible attribution to the Copernicus programme».
- **Dati [V]:** dal 1950, 0,1°, orario e medie mensili.

## 5. Clima storico

| Fonte | Tipo | Periodo | Risoluzione | Licenza |
|---|---|---|---|---|
| NOAA-CIRES-DOE 20CRv3, https://psl.noaa.gov/data/20thC_Rean/ | rianalisi | 1836–2015; **1806–1835 solo come estensione sperimentale** [V] | 75 km, ogni 3 ore, 80 membri [V] | NOAA PSL: «in the public domain, unless specifically annotated otherwise» [V]; per 20CR è richiesto un testo di ringraziamento [V] |
| ACRE, https://www.met-acre.org/ | programma di recupero di osservazioni (alimenta 20CR) | «the last 200-250 years» [V] | — | «freely available», nessuna licenza dichiarata [V] |
| **ModE-RA** (Valler et al. 2024), https://www.wdc-climate.de/ui/entry?acronym=ModE-RA_s14203-18501 | paleo-rianalisi mensile | **1421–2008** [V] | circa 1,8°, 20 membri, 133,29 GiB [V] | «Creative Commons Attribution 4.0 International» [V] |
| EKF400 v2.0 (Franke et al. 2017) | paleo-rianalisi mensile | 1602–2003 [V] | 2°, 102,75 GiB [V] | CC BY 4.0 [V] |
| Luterbacher et al. 2004 / Xoplaki et al. 2005 (NOAA NCEI paleo) | ricostruzione stagionale della temperatura | 1500–2004, Europa 25° W–40° E, 35–70° N [V] | stagionale | metadati con licenza `null`: **non chiara** [V] |
| Pauling et al. 2006 (NOAA NCEI paleo) | ricostruzione stagionale della precipitazione | 1500–2000, Europa [V] | 0,5°, stagionale [V] | licenza `null`: **non chiara** [V] |
| Old World Drought Atlas (Cook et al. 2015) | ricostruzione da anelli degli alberi | anni 0–2012 [V] | 0,5°, indice di siccità estiva (PDSI) [V] | licenza `null`: **non chiara** [V] |
| HadCET (Met Office) | osservazioni dirette (un punto, Inghilterra centrale) | mensile dal 1659, giornaliera dal 1772 [V] | — | «freely available for use under Open Government License» [V] |
| Euro-Climhist (Università di Berna) | documenti storici e osservazioni | dal Medioevo [V] | — | **esclusa**: «must not be used for commercial services… must not be given to third parties… must not be inserted into other databases» [V] |
| tambora.org | documenti storici | — | — | sito irraggiungibile [NV] |

**Politica NCEI** [V], PD-10-2-02: i dati prodotti da NOAA sono di pubblico dominio. Per i dati di terzi NCEI incoraggia CC0 o CC BY 4.0, ma non li impone. Le ricostruzioni con licenza `null` non sono quindi automaticamente CC0.

## 6. OpenStreetMap
- **URL:**
  - https://www.openstreetmap.org/copyright
  - https://opendatacommons.org/licenses/odbl/1-0/
  - https://osmfoundation.org/wiki/Licence/Community_Guidelines
  - https://osmfoundation.org/wiki/Licence/Attribution_Guidelines
- **Licenza [V]:** ODbL 1.0. «If you alter or build upon our data, you may distribute the result only under the same license.»
- **Sostanzialità [V]:** è insostanziale un'estrazione di «Less than 100 Features». È invece sostanziale l'estrazione sistematica di una categoria in un'area, e «we regard repeated small extractions as one big extraction».
- **Database derivato [V]:** ODbL §4.6 obbliga a offrire il database derivato oppure «the method of making the alterations… (such as an algorithm)».
- **Attribuzione [V]:** per i giochi può stare nello splash screen, nei crediti o in un menu.
- **Dati storici [V]:** `historic=*` riguarda elementi che «still exist or of which traces are observable»; non è una rete storica.

## 7. Strumenti offline (non distribuiti col gioco)

| Strumento | Licenza [V] | Effetto sui dati generati |
|---|---|---|
| GDAL | MIT. Alcuni binari includono dipendenze con licenze meno permissive [V] | nessuno |
| PROJ | X/MIT | nessuno |
| GEOS | LGPL 2.1 | nessuno, se non lo si distribuisce |
| QGIS | GPL v2+. «The act of running the Program is not restricted» [V] | nessuno per tabelle di numeri (interpretazione) |
| Rasterio | BSD 3-Clause; ruote Windows con GDAL incluso [V] | nessuno |
| Shapely | BSD 3-Clause; ruote con GEOS incluso [V] | nessuno |

Gli obblighi sui dati vengono dalle **fonti**, non dagli strumenti.

## 8. Attribuzioni da preparare se le fonti saranno approvate (testo da rivedere)
- **ETOPO 2022:** citazione DOI 10.25921/fd45-gt74.
- **Copernicus DEM GLO-90** (se usato per i passi):
  - la nota 6(b);
  - la frase 6(c).
- **Köppen-Geiger:** Beck et al. (2018) o (2023), CC BY 4.0.
- **ESA WorldCover** (se usato): l'attribuzione del §2.
- **GRWL** (se usato): Allen & Pavelsky (2018), CC BY 4.0.
- **ERA5-Land** (se usato): l'attribuzione Copernicus e il DOI 10.24381/cds.68d2bb30.
- **ModE-RA** (se usato): Valler et al. (2024), CC BY 4.0.
- **Natural Earth:** credito facoltativo («Made with Natural Earth»).
